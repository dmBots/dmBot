#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "dmc/core/status.hpp"
#include "dmc/driver/damiao_motor.hpp"
#include "dmc/driver/damiao_types.hpp"
#include "dmc/transport/transport.hpp"

namespace dmc::driver {

struct BusDiagnostics {
    std::uint64_t rx_frames = 0;
    std::uint64_t rx_feedback = 0;
    std::uint64_t rx_unknown = 0;
    std::uint64_t rx_bad = 0;
    std::uint64_t tx_frames = 0;
    std::uint64_t tx_errors = 0;
    std::uint64_t param_replies = 0;
    std::uint64_t param_timeouts = 0;
};

/// 一条逻辑通道上的达妙电机总线。
///
/// 线程约定：
///  - initialize() 必须在 transport.open() 之前调用；
///  - set_command()/send() 由同一个控制线程调用；
///  - state() 可从任意线程调用；
///  - RX 回调在传输层线程上执行，只解析和更新状态，不做阻塞操作。
class DamiaoBus {
public:
    DamiaoBus(transport::ICanTransport& transport, std::uint8_t channel,
              std::vector<MotorConfig> motors);
    ~DamiaoBus();

    DamiaoBus(const DamiaoBus&) = delete;
    DamiaoBus& operator=(const DamiaoBus&) = delete;

    Status initialize();

    Status enable_all(
        std::chrono::milliseconds timeout = std::chrono::milliseconds(200));
    Status disable_all();

    Status set_mode(const std::string& name, ControlMode mode,
                    std::chrono::milliseconds timeout =
                        std::chrono::milliseconds(200));
    Status set_zero(const std::string& name);
    Status refresh(const std::string& name);

    Status set_command(const std::string& name, const Command& command);
    Status send();

    MotorState state(const std::string& name) const;

    Result<std::uint32_t> read_param(
        const std::string& name, Reg reg,
        std::chrono::milliseconds timeout = std::chrono::milliseconds(50));
    Status write_param(const std::string& name, Reg reg, std::uint32_t bits,
                       std::chrono::milliseconds timeout =
                           std::chrono::milliseconds(50));

    BusDiagnostics diagnostics() const;
    std::uint8_t channel() const noexcept { return channel_; }

private:
    struct Slot {
        std::unique_ptr<DamiaoMotor> motor;
        transport::CanFrame pending;
        bool pending_valid = false;
    };

    struct PendingParam {
        Reg rid = Reg::UV_Value;
        std::promise<Result<std::uint32_t>> promise;
    };

    void on_frame(const transport::CanFrame& frame);
    bool handle_param_reply(const protocol::ParamReply& reply);

    DamiaoMotor* find_motor(const std::string& name) const;
    const Slot* find_slot(const std::string& name) const;

    Status ensure_mode(DamiaoMotor& motor, ControlMode mode,
                       std::chrono::milliseconds timeout);
    Status control_command(DamiaoMotor& motor, ControlMode mode,
                           std::uint8_t command);
    transport::ICanTransport& transport_;
    std::uint8_t channel_;
    std::vector<Slot> slots_;
    std::unordered_map<std::string, std::size_t> by_name_;
    std::unordered_map<std::uint16_t, std::size_t> by_master_id_;
    std::unordered_map<std::uint16_t, std::size_t> by_can_id_;

    bool initialized_ = false;
    mutable std::mutex param_mutex_;
    std::unordered_map<std::uint16_t, PendingParam> pending_params_;

    std::atomic<std::uint64_t> rx_frames_{0};
    std::atomic<std::uint64_t> rx_feedback_{0};
    std::atomic<std::uint64_t> rx_unknown_{0};
    std::atomic<std::uint64_t> rx_bad_{0};
    std::atomic<std::uint64_t> tx_frames_{0};
    std::atomic<std::uint64_t> tx_errors_{0};
    std::atomic<std::uint64_t> param_replies_{0};
    std::atomic<std::uint64_t> param_timeouts_{0};
};

}  // namespace dmc::driver
