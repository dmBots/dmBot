#include "dmc/driver/damiao_motor.hpp"

#include <utility>

namespace dmc::driver {

DamiaoMotor::DamiaoMotor(MotorConfig config)
    : config_(std::move(config)),
      limits_(config_.limits.value_or(default_limits(config_.type))),
      mode_(config_.mode) {}

void DamiaoMotor::update_feedback(const protocol::Feedback& feedback,
                                  std::uint64_t now) {
    std::lock_guard<std::mutex> lock(mutex_);
    data_.position = feedback.position;
    data_.velocity = feedback.velocity;
    data_.torque = feedback.torque;
    data_.error = feedback.error;
    data_.timestamp_ns = now;
    ++data_.rx_count;
    data_.valid = true;
}

MotorState DamiaoMotor::state(std::uint64_t now) const {
    MotorState output;
    std::lock_guard<std::mutex> lock(mutex_);
    output.position = data_.position;
    output.velocity = data_.velocity;
    output.torque = data_.torque;
    output.error = data_.error;
    output.timestamp_ns = data_.timestamp_ns;
    output.rx_count = data_.rx_count;
    output.valid = data_.valid;

    if (data_.valid && now >= data_.timestamp_ns) {
        output.age_ms = static_cast<std::uint32_t>(
            (now - data_.timestamp_ns) / 1'000'000ULL);
    }
    output.online = output.valid && output.age_ms <= config_.rx_timeout_ms;
    return output;
}

}  // namespace dmc::driver
