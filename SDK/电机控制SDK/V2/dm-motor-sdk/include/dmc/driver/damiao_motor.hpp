#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>

#include "dmc/driver/damiao_protocol.hpp"
#include "dmc/driver/damiao_types.hpp"

namespace dmc::driver {

struct MotorConfig {
    std::string name;
    MotorType type = MotorType::DM4310;
    ControlMode mode = ControlMode::Mit;
    std::uint16_t can_id = 0x01;
    std::uint16_t master_id = 0x11;
    std::optional<LimitParam> limits;  ///< 不填用型号默认表
    std::uint32_t rx_timeout_ms = 20;  ///< 超过该时间没有反馈视为 offline
};

struct MotorState {
    float position = 0.0f;
    float velocity = 0.0f;
    float torque = 0.0f;
    std::uint8_t error = 0;
    std::uint64_t timestamp_ns = 0;
    std::uint32_t rx_count = 0;
    std::uint32_t age_ms = 0;
    bool valid = false;
    bool online = false;
};

class DamiaoMotor {
public:
    explicit DamiaoMotor(MotorConfig config);

    const MotorConfig& config() const noexcept { return config_; }
    const LimitParam& limits() const noexcept { return limits_; }
    void set_limits(const LimitParam& limits) noexcept { limits_ = limits; }

    ControlMode mode() const noexcept { return mode_.load(std::memory_order_relaxed); }
    void set_mode(ControlMode mode) noexcept {
        mode_.store(mode, std::memory_order_relaxed);
    }

    void update_feedback(const protocol::Feedback& feedback,
                         std::uint64_t now_ns);

    MotorState state(std::uint64_t now_ns) const;

private:
    struct Data {
        float position = 0.0f;
        float velocity = 0.0f;
        float torque = 0.0f;
        std::uint8_t error = 0;
        std::uint64_t timestamp_ns = 0;
        std::uint32_t rx_count = 0;
        bool valid = false;
    };

    MotorConfig config_;
    LimitParam limits_;
    std::atomic<ControlMode> mode_;

    mutable std::mutex mutex_;
    Data data_{};
};

}  // namespace dmc::driver
