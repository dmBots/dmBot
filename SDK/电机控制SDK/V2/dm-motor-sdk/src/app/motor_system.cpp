#include "dmc/app/motor_system.hpp"

#include <set>
#include <utility>

#include "dmc/core/log.hpp"
#include "dmc/transport/factory.hpp"

namespace dmc::app {

MotorSystem::MotorSystem(SystemConfig config, TransportFactory factory)
    : config_(std::move(config)), transport_factory_(std::move(factory)) {}

MotorSystem::~MotorSystem() { shutdown(); }

Status MotorSystem::initialize() {
    if (initialized_) {
        return Status::error(ErrorCode::State, "MotorSystem already initialized");
    }
    if (config_.devices.empty()) {
        return Status::error(ErrorCode::InvalidArgument,
                             "no device configured");
    }

    // 先做纯配置校验，避免创建一半再回滚。
    std::set<std::string> names;
    for (const auto& device : config_.devices) {
        if (device.channels.empty()) {
            return Status::error(ErrorCode::InvalidArgument,
                                 "device has no channel configured");
        }
        for (const auto& channel : device.channels) {
            if (channel.motors.empty()) {
                return Status::error(ErrorCode::InvalidArgument,
                                     "channel has no motor configured");
            }
            for (const auto& motor : channel.motors) {
                if (motor.name.empty()) {
                    return Status::error(ErrorCode::InvalidArgument,
                                         "motor name must not be empty");
                }
                if (!names.insert(motor.name).second) {
                    return Status::error(ErrorCode::InvalidArgument,
                                         "duplicate motor name: " + motor.name);
                }
            }
        }
    }

    for (const auto& device : config_.devices) {
        // dmcan 默认只打开 ChannelConfig 里真正用到的通道；显式设置非全 1 的
        // channel_mask 时以用户配置为准。
        transport::TransportConfig transport_config = device.transport;
        if (transport_config.backend == transport::Backend::Dmcan &&
            transport_config.channel_mask == 0xFFFFFFFFu) {
            std::uint32_t mask = 0;
            for (const auto& channel : device.channels) {
                if (channel.channel < 32) {
                    mask |= (1u << channel.channel);
                }
            }
            if (mask != 0) {
                transport_config.channel_mask = mask;
            }
        }

        Result<std::shared_ptr<transport::ICanTransport>> created;
        if (transport_factory_) {
            created = transport_factory_(transport_config);
        } else {
            auto unique = transport::create_transport(transport_config);
            if (!unique) {
                shutdown();
                return unique.status;
            }
            created = Result<std::shared_ptr<transport::ICanTransport>>(
                std::shared_ptr<transport::ICanTransport>(
                    std::move(unique.value)));
        }
        if (!created) {
            shutdown();
            return created.status;
        }
        if (!created.value) {
            shutdown();
            return Status::error(ErrorCode::Internal,
                                 "transport factory returned null");
        }

        transports_.push_back(created.value);
        transport::ICanTransport& transport = *transports_.back();

        for (const auto& channel : device.channels) {
            auto bus = std::make_unique<driver::DamiaoBus>(
                transport, channel.channel, channel.motors);
            Status status = bus->initialize();
            if (!status) {
                shutdown();
                return status;
            }
            buses_.push_back(std::move(bus));
        }

        // 所有 bus 的 RX handler 都已注册，再启动接收。
        Status status = transport.open();
        if (!status) {
            shutdown();
            return status;
        }
    }

    // 建立 name -> bus 索引；顺序与上面的创建顺序一致。
    std::size_t bus_index = 0;
    for (const auto& device : config_.devices) {
        for (const auto& channel : device.channels) {
            driver::DamiaoBus* bus = buses_[bus_index++].get();
            for (const auto& motor : channel.motors) {
                motor_index_.emplace(motor.name, MotorEntry{bus, nullptr});
            }
        }
    }

    initialized_ = true;
    return Status::success();
}

Status MotorSystem::enable_all() {
    if (!initialized_) {
        return Status::error(ErrorCode::State, "MotorSystem not initialized");
    }

    for (auto& bus : buses_) {
        Status status = bus->enable_all();
        if (!status) {
            disable_all();
            return status;
        }
    }
    enabled_ = true;
    return Status::success();
}

Status MotorSystem::disable_all() {
    Status first_error = Status::success();
    for (auto& bus : buses_) {
        const Status status = bus->disable_all();
        if (!status && first_error.ok()) {
            first_error = status;
        }
    }
    enabled_ = false;
    return first_error;
}

void MotorSystem::shutdown() noexcept {
    if (enabled_) {
        disable_all();
    }

    // 先停接收（close 会 join RX 线程），再清 bus，避免回调访问已销毁对象。
    for (auto& transport : transports_) {
        if (transport) {
            transport->close();
            transport->clear_rx_handlers();
        }
    }

    buses_.clear();
    transports_.clear();
    motor_index_.clear();
    initialized_ = false;
    enabled_ = false;
}

Status MotorSystem::set_command(const std::string& motor,
                                const driver::Command& command) {
    const auto it = motor_index_.find(motor);
    if (it == motor_index_.end() || it->second.bus == nullptr) {
        return Status::error(ErrorCode::InvalidArgument,
                             "unknown motor: " + motor);
    }
    return it->second.bus->set_command(motor, command);
}

Status MotorSystem::send() {
    Status first_error = Status::success();
    for (auto& bus : buses_) {
        const Status status = bus->send();
        if (!status && first_error.ok()) {
            first_error = status;
        }
    }
    return first_error;
}

Status MotorSystem::set_mode(const std::string& motor, driver::ControlMode mode,
                             std::chrono::milliseconds timeout) {
    const auto it = motor_index_.find(motor);
    if (it == motor_index_.end() || it->second.bus == nullptr) {
        return Status::error(ErrorCode::InvalidArgument,
                             "unknown motor: " + motor);
    }
    return it->second.bus->set_mode(motor, mode, timeout);
}

Status MotorSystem::set_zero(const std::string& motor) {
    const auto it = motor_index_.find(motor);
    if (it == motor_index_.end() || it->second.bus == nullptr) {
        return Status::error(ErrorCode::InvalidArgument,
                             "unknown motor: " + motor);
    }
    return it->second.bus->set_zero(motor);
}

Status MotorSystem::refresh(const std::string& motor) {
    const auto it = motor_index_.find(motor);
    if (it == motor_index_.end() || it->second.bus == nullptr) {
        return Status::error(ErrorCode::InvalidArgument,
                             "unknown motor: " + motor);
    }
    return it->second.bus->refresh(motor);
}

driver::MotorState MotorSystem::state(const std::string& motor) const {
    const auto it = motor_index_.find(motor);
    if (it == motor_index_.end() || it->second.bus == nullptr) {
        return driver::MotorState{};
    }
    return it->second.bus->state(motor);
}

bool MotorSystem::is_online(const std::string& motor) const {
    return state(motor).online;
}

Result<std::uint32_t> MotorSystem::read_param(
    const std::string& motor, driver::Reg reg,
    std::chrono::milliseconds timeout) {
    const auto it = motor_index_.find(motor);
    if (it == motor_index_.end() || it->second.bus == nullptr) {
        return Status::error(ErrorCode::InvalidArgument,
                             "unknown motor: " + motor);
    }
    return it->second.bus->read_param(motor, reg, timeout);
}

Status MotorSystem::write_param(const std::string& motor, driver::Reg reg,
                                std::uint32_t bits,
                                std::chrono::milliseconds timeout) {
    const auto it = motor_index_.find(motor);
    if (it == motor_index_.end() || it->second.bus == nullptr) {
        return Status::error(ErrorCode::InvalidArgument,
                             "unknown motor: " + motor);
    }
    return it->second.bus->write_param(motor, reg, bits, timeout);
}

SystemDiagnostics MotorSystem::diagnostics() const {
    SystemDiagnostics output;
    output.buses.reserve(buses_.size());
    output.transports.reserve(transports_.size());
    for (const auto& bus : buses_) {
        output.buses.push_back(bus->diagnostics());
    }
    for (const auto& transport : transports_) {
        if (transport) {
            output.transports.push_back(transport->stats());
        }
    }
    return output;
}

}  // namespace dmc::app
