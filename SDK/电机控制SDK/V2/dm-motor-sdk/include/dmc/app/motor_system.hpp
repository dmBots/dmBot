#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "dmc/core/status.hpp"
#include "dmc/driver/damiao_bus.hpp"
#include "dmc/driver/damiao_types.hpp"
#include "dmc/transport/transport.hpp"
#include "dmc/transport/transport_config.hpp"

namespace dmc::app {

struct ChannelConfig {
    std::uint8_t channel = 0;
    std::vector<driver::MotorConfig> motors;
};

struct DeviceConfig {
    transport::TransportConfig transport;
    std::vector<ChannelConfig> channels;
};

struct SystemConfig {
    std::vector<DeviceConfig> devices;
};

struct SystemDiagnostics {
    std::vector<driver::BusDiagnostics> buses;
    std::vector<transport::TransportStats> transports;
};

/// 应用层门面：组合 transport + bus + motor，负责生命周期和命令分发。
///
/// 典型顺序：
///   MotorSystem sys(cfg);
///   sys.initialize();   // 打开后端、注册接收
///   sys.enable_all();   // 显式使能
///   sys.set_command("joint1", driver::VelCommand{0.5f});
///   sys.send();
///   sys.state("joint1");
///   sys.shutdown();
class MotorSystem {
public:
    /// 自定义后端注入点；为空时使用 dmc::transport::create_transport()。
    using TransportFactory = std::function<Result<std::shared_ptr<transport::ICanTransport>>(
        const transport::TransportConfig&)>;

    explicit MotorSystem(SystemConfig config, TransportFactory factory = {});
    ~MotorSystem();

    MotorSystem(const MotorSystem&) = delete;
    MotorSystem& operator=(const MotorSystem&) = delete;

    Status initialize();
    Status enable_all();
    Status disable_all();
    void shutdown() noexcept;

    Status set_command(const std::string& motor, const driver::Command& command);
    Status send();

    Status set_mode(const std::string& motor, driver::ControlMode mode,
                    std::chrono::milliseconds timeout =
                        std::chrono::milliseconds(200));
    Status set_zero(const std::string& motor);
    Status refresh(const std::string& motor);

    driver::MotorState state(const std::string& motor) const;
    bool is_online(const std::string& motor) const;

    Result<std::uint32_t> read_param(
        const std::string& motor, driver::Reg reg,
        std::chrono::milliseconds timeout = std::chrono::milliseconds(50));
    Status write_param(const std::string& motor, driver::Reg reg,
                       std::uint32_t bits,
                       std::chrono::milliseconds timeout =
                           std::chrono::milliseconds(50));

    SystemDiagnostics diagnostics() const;

private:
    struct MotorEntry {
        driver::DamiaoBus* bus = nullptr;
        driver::DamiaoMotor* motor = nullptr;
    };

    SystemConfig config_;
    std::vector<std::shared_ptr<transport::ICanTransport>> transports_;
    std::vector<std::unique_ptr<driver::DamiaoBus>> buses_;
    std::unordered_map<std::string, MotorEntry> motor_index_;

    TransportFactory transport_factory_;
    bool initialized_ = false;
    bool enabled_ = false;
};

}  // namespace dmc::app
