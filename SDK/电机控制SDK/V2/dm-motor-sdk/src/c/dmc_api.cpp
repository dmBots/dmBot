#include "dmc_c/dmc.h"

#include <chrono>
#include <cstring>
#include <exception>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "dmc/app/motor_system.hpp"
#include "dmc/core/log.hpp"
#include "dmc/driver/damiao_types.hpp"
#include "dmc/transport/transport_config.hpp"
#include "dmc/version.h"

/* ---------------------------------------------------------------------------
 * 与 C++ 枚举的数值必须逐一对齐，否则 Python 传进来的 int 会静默错位。
 * 任何一侧改动都会在这里编译期失败。
 * ------------------------------------------------------------------------- */
#define DMC_ERR_ASSERT(cpp, c)                                                \
    static_assert(static_cast<int32_t>(dmc::ErrorCode::cpp) == (c),            \
                  "dmc ErrorCode drift: " #cpp)

DMC_ERR_ASSERT(Ok, DMC_OK);
DMC_ERR_ASSERT(InvalidArgument, DMC_ERR_INVALID_ARGUMENT);
DMC_ERR_ASSERT(NotOpen, DMC_ERR_NOT_OPEN);
DMC_ERR_ASSERT(DeviceNotFound, DMC_ERR_DEVICE_NOT_FOUND);
DMC_ERR_ASSERT(Timeout, DMC_ERR_TIMEOUT);
DMC_ERR_ASSERT(WouldBlock, DMC_ERR_WOULD_BLOCK);
DMC_ERR_ASSERT(BusOff, DMC_ERR_BUS_OFF);
DMC_ERR_ASSERT(Io, DMC_ERR_IO);
DMC_ERR_ASSERT(Unsupported, DMC_ERR_UNSUPPORTED);
DMC_ERR_ASSERT(Protocol, DMC_ERR_PROTOCOL);
DMC_ERR_ASSERT(State, DMC_ERR_STATE);
DMC_ERR_ASSERT(Reentrant, DMC_ERR_REENTRANT);
DMC_ERR_ASSERT(Internal, DMC_ERR_INTERNAL);

#undef DMC_ERR_ASSERT

#define DMC_MODE_ASSERT(cpp, c)                                               \
    static_assert(static_cast<int32_t>(dmc::driver::ControlMode::cpp) == (c),  \
                  "dmc ControlMode drift: " #cpp)

DMC_MODE_ASSERT(Mit, DMC_MODE_MIT);
DMC_MODE_ASSERT(PosVel, DMC_MODE_POS_VEL);
DMC_MODE_ASSERT(Vel, DMC_MODE_VEL);
DMC_MODE_ASSERT(PosForce, DMC_MODE_POS_FORCE);

#undef DMC_MODE_ASSERT

#define DMC_TYPE_ASSERT(cpp, c)                                               \
    static_assert(static_cast<int32_t>(dmc::driver::MotorType::cpp) == (c),    \
                  "dmc MotorType drift: " #cpp)

DMC_TYPE_ASSERT(DM3507, DMC_MOTOR_DM3507);
DMC_TYPE_ASSERT(DM4310, DMC_MOTOR_DM4310);
DMC_TYPE_ASSERT(DM4310_48V, DMC_MOTOR_DM4310_48V);
DMC_TYPE_ASSERT(DM4340, DMC_MOTOR_DM4340);
DMC_TYPE_ASSERT(DM4340_48V, DMC_MOTOR_DM4340_48V);
DMC_TYPE_ASSERT(DM6006, DMC_MOTOR_DM6006);
DMC_TYPE_ASSERT(DM6248P, DMC_MOTOR_DM6248P);
DMC_TYPE_ASSERT(DM8006, DMC_MOTOR_DM8006);
DMC_TYPE_ASSERT(DM8009, DMC_MOTOR_DM8009);
DMC_TYPE_ASSERT(DM10010L, DMC_MOTOR_DM10010L);
DMC_TYPE_ASSERT(DM10010, DMC_MOTOR_DM10010);
DMC_TYPE_ASSERT(DMH3510, DMC_MOTOR_DMH3510);
DMC_TYPE_ASSERT(DMH6215, DMC_MOTOR_DMH6215);
DMC_TYPE_ASSERT(DMS3519, DMC_MOTOR_DMS3519);
DMC_TYPE_ASSERT(DMG6220, DMC_MOTOR_DMG6220);
DMC_TYPE_ASSERT(Count, DMC_MOTOR_COUNT);

#undef DMC_TYPE_ASSERT

#define DMC_REG_ASSERT(cpp, c)                                                \
    static_assert(static_cast<int32_t>(dmc::driver::Reg::cpp) == (c),          \
                  "dmc Reg drift: " #cpp)

DMC_REG_ASSERT(UV_Value, DMC_REG_UV_VALUE);
DMC_REG_ASSERT(KT_Value, DMC_REG_KT_VALUE);
DMC_REG_ASSERT(OT_Value, DMC_REG_OT_VALUE);
DMC_REG_ASSERT(OC_Value, DMC_REG_OC_VALUE);
DMC_REG_ASSERT(ACC, DMC_REG_ACC);
DMC_REG_ASSERT(DEC, DMC_REG_DEC);
DMC_REG_ASSERT(MAX_SPD, DMC_REG_MAX_SPD);
DMC_REG_ASSERT(MST_ID, DMC_REG_MST_ID);
DMC_REG_ASSERT(ESC_ID, DMC_REG_ESC_ID);
DMC_REG_ASSERT(TIMEOUT, DMC_REG_TIMEOUT);
DMC_REG_ASSERT(CTRL_MODE, DMC_REG_CTRL_MODE);
DMC_REG_ASSERT(Damp, DMC_REG_DAMP);
DMC_REG_ASSERT(Inertia, DMC_REG_INERTIA);
DMC_REG_ASSERT(hw_ver, DMC_REG_HW_VER);
DMC_REG_ASSERT(sw_ver, DMC_REG_SW_VER);
DMC_REG_ASSERT(SN, DMC_REG_SN);
DMC_REG_ASSERT(NPP, DMC_REG_NPP);
DMC_REG_ASSERT(Rs, DMC_REG_RS);
DMC_REG_ASSERT(LS, DMC_REG_LS);
DMC_REG_ASSERT(Flux, DMC_REG_FLUX);
DMC_REG_ASSERT(Gr, DMC_REG_GR);
DMC_REG_ASSERT(PMAX, DMC_REG_PMAX);
DMC_REG_ASSERT(VMAX, DMC_REG_VMAX);
DMC_REG_ASSERT(TMAX, DMC_REG_TMAX);
DMC_REG_ASSERT(I_BW, DMC_REG_I_BW);
DMC_REG_ASSERT(KP_ASR, DMC_REG_KP_ASR);
DMC_REG_ASSERT(KI_ASR, DMC_REG_KI_ASR);
DMC_REG_ASSERT(KP_APR, DMC_REG_KP_APR);
DMC_REG_ASSERT(KI_APR, DMC_REG_KI_APR);
DMC_REG_ASSERT(OV_Value, DMC_REG_OV_VALUE);
DMC_REG_ASSERT(GREF, DMC_REG_GREF);
DMC_REG_ASSERT(Deta, DMC_REG_DETA);
DMC_REG_ASSERT(V_BW, DMC_REG_V_BW);
DMC_REG_ASSERT(IQ_c1, DMC_REG_IQ_C1);
DMC_REG_ASSERT(VL_c1, DMC_REG_VL_C1);
DMC_REG_ASSERT(can_br, DMC_REG_CAN_BR);
DMC_REG_ASSERT(sub_ver, DMC_REG_SUB_VER);
DMC_REG_ASSERT(u_off, DMC_REG_U_OFF);
DMC_REG_ASSERT(v_off, DMC_REG_V_OFF);
DMC_REG_ASSERT(k1, DMC_REG_K1);
DMC_REG_ASSERT(k2, DMC_REG_K2);
DMC_REG_ASSERT(m_off, DMC_REG_M_OFF);
DMC_REG_ASSERT(dir, DMC_REG_DIR);
DMC_REG_ASSERT(p_m, DMC_REG_P_M);
DMC_REG_ASSERT(xout, DMC_REG_XOUT);

#undef DMC_REG_ASSERT

namespace {

using dmc::ErrorCode;
using dmc::Status;

void set_status(dmc_status_t* status, int32_t code, const char* message) {
    if (status == nullptr) {
        return;
    }
    status->code = code;
    const char* text = (message != nullptr) ? message : "";
    std::strncpy(status->message, text, sizeof(status->message) - 1);
    status->message[sizeof(status->message) - 1] = '\0';
}

void set_ok(dmc_status_t* status) {
    if (status == nullptr) {
        return;
    }
    status->code = DMC_OK;
    status->message[0] = '\0';
}

int32_t fail(dmc_status_t* status, ErrorCode code, const std::string& message) {
    const auto value = static_cast<int32_t>(code);
    set_status(status, value, message.c_str());
    return value;
}

int32_t finish(dmc_status_t* status, const Status& result) {
    if (result.ok()) {
        set_ok(status);
        return DMC_OK;
    }
    return fail(status, result.code, result.message);
}

int32_t null_argument(dmc_status_t* status, const char* what) {
    return fail(status, ErrorCode::InvalidArgument,
                std::string("null ") + what);
}

/// 把 status 里已经写好的错误码取回来当返回值，保证"返回值"和"status.code"
/// 永远一致（调用方只看其中一个都不会被误导）。
int32_t failed_code(const dmc_status_t* status) {
    if (status != nullptr && status->code != DMC_OK) {
        return status->code;
    }
    return DMC_ERR_INVALID_ARGUMENT;
}

dmc::transport::TransportConfig to_transport(const dmc_device_desc_t& desc) {
    dmc::transport::TransportConfig config;
    config.backend = (desc.backend == DMC_BACKEND_DMCAN)
                         ? dmc::transport::Backend::Dmcan
                         : dmc::transport::Backend::SocketCan;
    if (desc.interface != nullptr) {
        config.interface = desc.interface;
    }
    if (desc.serial != nullptr) {
        config.serial = desc.serial;
    }
    if (desc.channel_mask != 0) {
        config.channel_mask = desc.channel_mask;
    }
    if (desc.nominal_bitrate != 0) {
        config.nominal_bitrate = desc.nominal_bitrate;
    }
    if (desc.data_bitrate != 0) {
        config.data_bitrate = desc.data_bitrate;
    }
    config.fd = desc.fd != 0;
    config.brs = desc.brs != 0;
    config.enable_termination = desc.enable_termination != 0;
    config.persist_config = desc.persist_config != 0;
    config.low_latency = desc.low_latency != 0;
    if (desc.bitrate_settle_ms != 0) {
        config.bitrate_settle_ms = desc.bitrate_settle_ms;
    }
    config.rx_priority = desc.rx_priority;
    return config;
}

dmc::driver::MotorConfig to_motor(const dmc_motor_desc_t& desc) {
    dmc::driver::MotorConfig config;
    config.name = (desc.name != nullptr) ? desc.name : "";
    config.type = static_cast<dmc::driver::MotorType>(desc.type);
    config.mode = static_cast<dmc::driver::ControlMode>(desc.mode);
    config.can_id = desc.can_id;
    config.master_id = desc.master_id;
    if (desc.has_limits != 0) {
        config.limits = dmc::driver::LimitParam{desc.q_max, desc.dq_max,
                                                desc.tau_max};
    }
    if (desc.rx_timeout_ms != 0) {
        config.rx_timeout_ms = desc.rx_timeout_ms;
    }
    return config;
}

bool valid_mode(int32_t mode) {
    return mode == DMC_MODE_MIT || mode == DMC_MODE_POS_VEL ||
           mode == DMC_MODE_VEL || mode == DMC_MODE_POS_FORCE;
}

bool valid_type(int32_t type) {
    return type >= 0 && type < DMC_MOTOR_COUNT;
}

dmc::driver::Command to_command(const dmc_command_t& command) {
    switch (command.mode) {
    case DMC_MODE_MIT:
        return dmc::driver::MitCommand{command.u.mit.kp, command.u.mit.kd,
                                       command.u.mit.position,
                                       command.u.mit.velocity,
                                       command.u.mit.torque};
    case DMC_MODE_POS_VEL:
        return dmc::driver::PosVelCommand{command.u.pos_vel.position,
                                          command.u.pos_vel.velocity};
    case DMC_MODE_VEL:
        return dmc::driver::VelCommand{command.u.vel.velocity};
    case DMC_MODE_POS_FORCE:
        return dmc::driver::PosForceCommand{command.u.pos_force.position,
                                            command.u.pos_force.velocity_limit,
                                            command.u.pos_force.current_limit};
    default:
        return dmc::driver::VelCommand{0.0f};
    }
}

void copy_state(const dmc::driver::MotorState& source, dmc_motor_state_t* out) {
    out->position = source.position;
    out->velocity = source.velocity;
    out->torque = source.torque;
    out->rx_count = source.rx_count;
    out->age_ms = source.age_ms;
    out->error = source.error;
    out->timestamp_ns = source.timestamp_ns;
    out->valid = source.valid ? 1 : 0;
    out->online = source.online ? 1 : 0;
}

}  // namespace

struct dmc_system {
    dmc::app::MotorSystem system;
    std::vector<std::string> names;
    std::unordered_set<std::string> name_set;
    bool initialized = false;

    explicit dmc_system(dmc::app::SystemConfig config)
        : system(std::move(config)) {}
};

namespace {

dmc_system* checked_any(dmc_system_t* system, dmc_status_t* status) {
    if (system == nullptr) {
        null_argument(status, "system");
        return nullptr;
    }
    return system;
}

/// 除 initialize() / shutdown() 之外的接口都要求已经 initialize()：
/// 设备没打开时排队的命令无处可去，明确报 State 比让上层以为"发成功了"安全。
dmc_system* checked(dmc_system_t* system, dmc_status_t* status) {
    if (checked_any(system, status) == nullptr) {
        return nullptr;
    }
    if (!system->initialized) {
        fail(status, ErrorCode::State, "system not initialized");
        return nullptr;
    }
    return system;
}

const char* checked_motor(const dmc_system* system, const char* motor,
                          dmc_status_t* status) {
    if (motor == nullptr) {
        null_argument(status, "motor name");
        return nullptr;
    }
    if (system->name_set.find(motor) == system->name_set.end()) {
        fail(status, ErrorCode::InvalidArgument,
             std::string("unknown motor: ") + motor);
        return nullptr;
    }
    return motor;
}

}  // namespace

/* ---------------------------------------------------------------------------
 * 版本与自检
 * ------------------------------------------------------------------------- */

extern "C" {

const char* dmc_version_string(void) { return DMC_VERSION_STRING; }

int dmc_check_version(uint32_t header_version) {
    const uint32_t library = DMC_VERSION_INT;
    const uint32_t header_major = (header_version >> 16) & 0xFFu;
    const uint32_t header_minor = (header_version >> 8) & 0xFFu;
    const uint32_t library_major = (library >> 16) & 0xFFu;
    const uint32_t library_minor = (library >> 8) & 0xFFu;
    return (header_major == library_major && library_minor >= header_minor) ? 1
                                                                            : 0;
}

int32_t dmc_abi_check(size_t status_size, size_t device_desc_size,
                      size_t motor_desc_size, size_t command_size,
                      size_t motor_state_size, size_t bus_diag_size,
                      size_t transport_stats_size, dmc_status_t* status) {
    struct Entry {
        const char* name;
        size_t given;
        size_t expected;
    };
    const Entry entries[] = {
        {"dmc_status_t", status_size, sizeof(dmc_status_t)},
        {"dmc_device_desc_t", device_desc_size, sizeof(dmc_device_desc_t)},
        {"dmc_motor_desc_t", motor_desc_size, sizeof(dmc_motor_desc_t)},
        {"dmc_command_t", command_size, sizeof(dmc_command_t)},
        {"dmc_motor_state_t", motor_state_size, sizeof(dmc_motor_state_t)},
        {"dmc_bus_diagnostics_t", bus_diag_size, sizeof(dmc_bus_diagnostics_t)},
        {"dmc_transport_stats_t", transport_stats_size,
         sizeof(dmc_transport_stats_t)},
    };
    for (const auto& entry : entries) {
        if (entry.given != entry.expected) {
            return fail(status, ErrorCode::InvalidArgument,
                        std::string("ABI mismatch on ") + entry.name +
                            ": binding=" + std::to_string(entry.given) +
                            " library=" + std::to_string(entry.expected));
        }
    }
    set_ok(status);
    return DMC_OK;
}

/* ---------------------------------------------------------------------------
 * 日志
 * ------------------------------------------------------------------------- */

void dmc_set_log_level(int32_t level) {
    int32_t clamped = level;
    if (clamped < 0) {
        clamped = 0;
    }
    if (clamped > 5) {
        clamped = 5;
    }
    dmc::log::set_level(static_cast<dmc::log::Level>(clamped));
}

int32_t dmc_log_level(void) {
    return static_cast<int32_t>(dmc::log::level());
}

/* ---------------------------------------------------------------------------
 * 生命周期
 * ------------------------------------------------------------------------- */

dmc_system_t* dmc_system_create(const dmc_device_desc_t* devices,
                                size_t device_count,
                                const dmc_motor_desc_t* motors,
                                size_t motor_count, dmc_status_t* status) {
    if (devices == nullptr || device_count == 0) {
        fail(status, ErrorCode::InvalidArgument, "at least one device required");
        return nullptr;
    }
    if (motors == nullptr || motor_count == 0) {
        fail(status, ErrorCode::InvalidArgument, "at least one motor required");
        return nullptr;
    }

    try {
        dmc::app::SystemConfig config;
        config.devices.resize(device_count);
        for (size_t i = 0; i < device_count; ++i) {
            config.devices[i].transport = to_transport(devices[i]);
        }

        std::unordered_set<std::string> seen;
        std::vector<std::string> names;
        names.reserve(motor_count);

        for (size_t i = 0; i < motor_count; ++i) {
            const dmc_motor_desc_t& desc = motors[i];
            if (desc.name == nullptr || desc.name[0] == '\0') {
                fail(status, ErrorCode::InvalidArgument,
                     "motor[" + std::to_string(i) + "] name must not be empty");
                return nullptr;
            }
            if (!seen.insert(desc.name).second) {
                fail(status, ErrorCode::InvalidArgument,
                     std::string("duplicate motor name: ") + desc.name);
                return nullptr;
            }
            if (desc.device_index < 0 ||
                static_cast<size_t>(desc.device_index) >= device_count) {
                fail(status, ErrorCode::InvalidArgument,
                     "motor[" + std::to_string(i) +
                         "] device_index out of range");
                return nullptr;
            }
            if (desc.channel < 0 || desc.channel > 255) {
                fail(status, ErrorCode::InvalidArgument,
                     "motor[" + std::to_string(i) + "] channel out of range");
                return nullptr;
            }
            if (!valid_type(desc.type)) {
                fail(status, ErrorCode::InvalidArgument,
                     "motor[" + std::to_string(i) + "] unknown motor type");
                return nullptr;
            }
            if (!valid_mode(desc.mode)) {
                fail(status, ErrorCode::InvalidArgument,
                     "motor[" + std::to_string(i) + "] unknown control mode");
                return nullptr;
            }

            auto& device = config.devices[static_cast<size_t>(desc.device_index)];
            dmc::app::ChannelConfig* channel = nullptr;
            for (auto& candidate : device.channels) {
                if (static_cast<int32_t>(candidate.channel) == desc.channel) {
                    channel = &candidate;
                    break;
                }
            }
            if (channel == nullptr) {
                device.channels.push_back(dmc::app::ChannelConfig{});
                channel = &device.channels.back();
                channel->channel = static_cast<std::uint8_t>(desc.channel);
            }
            channel->motors.push_back(to_motor(desc));
            names.emplace_back(desc.name);
        }

        auto* wrapper = new dmc_system(std::move(config));
        wrapper->names = std::move(names);
        wrapper->name_set.insert(wrapper->names.begin(), wrapper->names.end());
        set_ok(status);
        return wrapper;
    } catch (const std::exception& error) {
        fail(status, ErrorCode::Internal,
             std::string("dmc_system_create failed: ") + error.what());
        return nullptr;
    } catch (...) {
        fail(status, ErrorCode::Internal, "dmc_system_create failed");
        return nullptr;
    }
}

void dmc_system_destroy(dmc_system_t* system) {
    if (system == nullptr) {
        return;
    }
    system->system.shutdown();
    delete system;
}

int32_t dmc_system_initialize(dmc_system_t* system, dmc_status_t* status) {
    if (checked_any(system, status) == nullptr) {
        return failed_code(status);
    }
    try {
        const Status result = system->system.initialize();
        system->initialized = result.ok();
        return finish(status, result);
    } catch (const std::exception& error) {
        system->initialized = false;
        return fail(status, ErrorCode::Internal,
                    std::string("initialize failed: ") + error.what());
    } catch (...) {
        system->initialized = false;
        return fail(status, ErrorCode::Internal, "initialize failed");
    }
}

int32_t dmc_system_enable_all(dmc_system_t* system, dmc_status_t* status) {
    if (checked(system, status) == nullptr) {
        return failed_code(status);
    }
    try {
        return finish(status, system->system.enable_all());
    } catch (...) {
        return fail(status, ErrorCode::Internal, "enable_all failed");
    }
}

int32_t dmc_system_disable_all(dmc_system_t* system, dmc_status_t* status) {
    if (checked(system, status) == nullptr) {
        return failed_code(status);
    }
    try {
        return finish(status, system->system.disable_all());
    } catch (...) {
        return fail(status, ErrorCode::Internal, "disable_all failed");
    }
}

int32_t dmc_system_shutdown(dmc_system_t* system, dmc_status_t* status) {
    if (checked_any(system, status) == nullptr) {
        return failed_code(status);
    }
    system->system.shutdown();
    system->initialized = false;
    set_ok(status);
    return DMC_OK;
}

/* ---------------------------------------------------------------------------
 * 控制
 * ------------------------------------------------------------------------- */

int32_t dmc_system_set_command(dmc_system_t* system, const char* motor,
                               const dmc_command_t* command,
                               dmc_status_t* status) {
    if (checked(system, status) == nullptr) {
        return failed_code(status);
    }
    if (checked_motor(system, motor, status) == nullptr) {
        return DMC_ERR_INVALID_ARGUMENT;
    }
    if (command == nullptr) {
        return null_argument(status, "command");
    }
    if (!valid_mode(command->mode)) {
        return fail(status, ErrorCode::InvalidArgument, "unknown control mode");
    }
    try {
        return finish(status,
                      system->system.set_command(motor, to_command(*command)));
    } catch (...) {
        return fail(status, ErrorCode::Internal, "set_command failed");
    }
}

int32_t dmc_system_send(dmc_system_t* system, dmc_status_t* status) {
    if (checked(system, status) == nullptr) {
        return failed_code(status);
    }
    try {
        return finish(status, system->system.send());
    } catch (...) {
        return fail(status, ErrorCode::Internal, "send failed");
    }
}

int32_t dmc_system_state(const dmc_system_t* system, const char* motor,
                         dmc_motor_state_t* out, dmc_status_t* status) {
    if (system == nullptr) {
        return null_argument(status, "system");
    }
    if (checked_motor(system, motor, status) == nullptr) {
        return DMC_ERR_INVALID_ARGUMENT;
    }
    if (out == nullptr) {
        return null_argument(status, "out");
    }
    const dmc::driver::MotorState state = system->system.state(motor);
    copy_state(state, out);
    set_ok(status);
    return DMC_OK;
}

int32_t dmc_system_is_online(const dmc_system_t* system, const char* motor,
                             int32_t* out, dmc_status_t* status) {
    if (system == nullptr) {
        return null_argument(status, "system");
    }
    if (checked_motor(system, motor, status) == nullptr) {
        return DMC_ERR_INVALID_ARGUMENT;
    }
    if (out == nullptr) {
        return null_argument(status, "out");
    }
    *out = system->system.is_online(motor) ? 1 : 0;
    set_ok(status);
    return DMC_OK;
}

int32_t dmc_system_set_mode(dmc_system_t* system, const char* motor,
                            int32_t mode, uint32_t timeout_ms,
                            dmc_status_t* status) {
    if (checked(system, status) == nullptr) {
        return failed_code(status);
    }
    if (checked_motor(system, motor, status) == nullptr) {
        return DMC_ERR_INVALID_ARGUMENT;
    }
    if (!valid_mode(mode)) {
        return fail(status, ErrorCode::InvalidArgument, "unknown control mode");
    }
    try {
        const auto cpp_mode = static_cast<dmc::driver::ControlMode>(mode);
        return finish(status,
                      system->system.set_mode(
                          motor, cpp_mode,
                          std::chrono::milliseconds(timeout_ms)));
    } catch (...) {
        return fail(status, ErrorCode::Internal, "set_mode failed");
    }
}

int32_t dmc_system_set_zero(dmc_system_t* system, const char* motor,
                            dmc_status_t* status) {
    if (checked(system, status) == nullptr) {
        return failed_code(status);
    }
    if (checked_motor(system, motor, status) == nullptr) {
        return DMC_ERR_INVALID_ARGUMENT;
    }
    try {
        return finish(status, system->system.set_zero(motor));
    } catch (...) {
        return fail(status, ErrorCode::Internal, "set_zero failed");
    }
}

int32_t dmc_system_refresh(dmc_system_t* system, const char* motor,
                           dmc_status_t* status) {
    if (checked(system, status) == nullptr) {
        return failed_code(status);
    }
    if (checked_motor(system, motor, status) == nullptr) {
        return DMC_ERR_INVALID_ARGUMENT;
    }
    try {
        return finish(status, system->system.refresh(motor));
    } catch (...) {
        return fail(status, ErrorCode::Internal, "refresh failed");
    }
}

/* ---------------------------------------------------------------------------
 * 参数
 * ------------------------------------------------------------------------- */

int32_t dmc_system_read_param(dmc_system_t* system, const char* motor,
                              int32_t reg, uint32_t timeout_ms, uint32_t* out,
                              dmc_status_t* status) {
    if (checked(system, status) == nullptr) {
        return failed_code(status);
    }
    if (checked_motor(system, motor, status) == nullptr) {
        return DMC_ERR_INVALID_ARGUMENT;
    }
    if (out == nullptr) {
        return null_argument(status, "out");
    }
    try {
        const auto cpp_reg = static_cast<dmc::driver::Reg>(reg);
        const auto result = system->system.read_param(
            motor, cpp_reg, std::chrono::milliseconds(timeout_ms));
        if (!result.ok()) {
            return finish(status, result.status);
        }
        *out = result.value;
        set_ok(status);
        return DMC_OK;
    } catch (...) {
        return fail(status, ErrorCode::Internal, "read_param failed");
    }
}

int32_t dmc_system_write_param(dmc_system_t* system, const char* motor,
                               int32_t reg, uint32_t bits, uint32_t timeout_ms,
                               dmc_status_t* status) {
    if (checked(system, status) == nullptr) {
        return failed_code(status);
    }
    if (checked_motor(system, motor, status) == nullptr) {
        return DMC_ERR_INVALID_ARGUMENT;
    }
    try {
        const auto cpp_reg = static_cast<dmc::driver::Reg>(reg);
        return finish(status,
                      system->system.write_param(
                          motor, cpp_reg, bits,
                          std::chrono::milliseconds(timeout_ms)));
    } catch (...) {
        return fail(status, ErrorCode::Internal, "write_param failed");
    }
}

/* ---------------------------------------------------------------------------
 * 诊断
 * ------------------------------------------------------------------------- */

size_t dmc_system_motor_count(const dmc_system_t* system) {
    return (system != nullptr) ? system->names.size() : 0;
}

int32_t dmc_system_motor_name(const dmc_system_t* system, size_t index,
                              const char** out, dmc_status_t* status) {
    if (system == nullptr) {
        return null_argument(status, "system");
    }
    if (out == nullptr) {
        return null_argument(status, "out");
    }
    if (index >= system->names.size()) {
        return fail(status, ErrorCode::InvalidArgument,
                    "motor index out of range");
    }
    *out = system->names[index].c_str();
    set_ok(status);
    return DMC_OK;
}

size_t dmc_system_transport_count(const dmc_system_t* system) {
    if (system == nullptr) {
        return 0;
    }
    return system->system.diagnostics().transports.size();
}

int32_t dmc_system_transport_stats(const dmc_system_t* system, size_t index,
                                   dmc_transport_stats_t* out,
                                   dmc_status_t* status) {
    if (system == nullptr) {
        return null_argument(status, "system");
    }
    if (out == nullptr) {
        return null_argument(status, "out");
    }
    const auto diagnostics = system->system.diagnostics();
    if (index >= diagnostics.transports.size()) {
        return fail(status, ErrorCode::InvalidArgument,
                    "transport index out of range");
    }
    const auto& source = diagnostics.transports[index];
    out->tx_frames = source.tx_frames;
    out->tx_errors = source.tx_errors;
    out->rx_frames = source.rx_frames;
    out->rx_dropped = source.rx_dropped;
    out->bus_errors = source.bus_errors;
    set_ok(status);
    return DMC_OK;
}

size_t dmc_system_bus_count(const dmc_system_t* system) {
    if (system == nullptr) {
        return 0;
    }
    return system->system.diagnostics().buses.size();
}

int32_t dmc_system_bus_diagnostics(const dmc_system_t* system, size_t index,
                                   dmc_bus_diagnostics_t* out,
                                   dmc_status_t* status) {
    if (system == nullptr) {
        return null_argument(status, "system");
    }
    if (out == nullptr) {
        return null_argument(status, "out");
    }
    const auto diagnostics = system->system.diagnostics();
    if (index >= diagnostics.buses.size()) {
        return fail(status, ErrorCode::InvalidArgument, "bus index out of range");
    }
    const auto& source = diagnostics.buses[index];
    out->rx_frames = source.rx_frames;
    out->rx_feedback = source.rx_feedback;
    out->rx_unknown = source.rx_unknown;
    out->rx_bad = source.rx_bad;
    out->tx_frames = source.tx_frames;
    out->tx_errors = source.tx_errors;
    out->param_replies = source.param_replies;
    out->param_timeouts = source.param_timeouts;
    set_ok(status);
    return DMC_OK;
}

}  /* extern "C" */
