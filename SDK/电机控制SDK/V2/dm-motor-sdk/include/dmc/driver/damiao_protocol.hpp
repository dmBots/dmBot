#pragma once

#include <cstdint>
#include <optional>

#include "dmc/driver/damiao_types.hpp"
#include "dmc/transport/can_frame.hpp"

namespace dmc::driver::protocol {

/// 纯编解码：不持有状态、不做 IO，方便 golden 单测。

transport::CanFrame encode_mit(std::uint16_t can_id, const LimitParam& limits,
                              const MitCommand& command);
transport::CanFrame encode_pos_vel(std::uint16_t can_id,
                                   const PosVelCommand& command);
transport::CanFrame encode_vel(std::uint16_t can_id, const VelCommand& command);
transport::CanFrame encode_pos_force(std::uint16_t can_id,
                                     const PosForceCommand& command);

transport::CanFrame encode_enable(std::uint16_t can_id, ControlMode mode);
transport::CanFrame encode_disable(std::uint16_t can_id, ControlMode mode);
transport::CanFrame encode_set_zero(std::uint16_t can_id, ControlMode mode);
transport::CanFrame encode_refresh(std::uint16_t can_id);

transport::CanFrame encode_read_param(std::uint16_t can_id, Reg reg);
transport::CanFrame encode_write_param(std::uint16_t can_id, Reg reg,
                                       std::uint32_t bits);
transport::CanFrame encode_save_param(std::uint16_t can_id);

struct Feedback {
    float position = 0.0f;
    float velocity = 0.0f;
    float torque = 0.0f;
    std::uint8_t error = 0;
};

std::optional<Feedback> decode_feedback(const transport::CanFrame& frame,
                                        const LimitParam& limits) noexcept;

struct ParamReply {
    std::uint16_t can_id = 0;
    Reg rid = Reg::UV_Value;
    std::uint8_t command = 0;  ///< 0x33 / 0x55 / 0xAA
    std::uint32_t raw = 0;
    bool is_float = false;
};

std::optional<ParamReply> decode_param_reply(
    const transport::CanFrame& frame) noexcept;

/// 把 float 型寄存器的原始 4 字节按 IEEE-754 解释。
float bits_to_float(std::uint32_t bits) noexcept;
std::uint32_t float_to_bits(float value) noexcept;

}  // namespace dmc::driver::protocol
