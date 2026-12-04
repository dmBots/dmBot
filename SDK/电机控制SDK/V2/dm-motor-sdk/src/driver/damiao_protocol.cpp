#include "dmc/driver/damiao_protocol.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace dmc::driver::protocol {
namespace {

std::uint16_t float_to_uint(float value, float min, float max,
                            unsigned bits) noexcept {
    if (std::isnan(value)) {
        value = 0.0f;
    }
    if (value < min) {
        value = min;
    }
    if (value > max) {
        value = max;
    }

    const float span = max - min;
    if (span <= 0.0f) {
        return 0;
    }
    const float normalized = (value - min) / span;
    const std::uint32_t levels = (1u << bits) - 1u;
    return static_cast<std::uint16_t>(normalized * static_cast<float>(levels));
}

float uint_to_float(std::uint16_t value, float min, float max,
                    unsigned bits) noexcept {
    const float span = max - min;
    if (span <= 0.0f) {
        return min;
    }
    const float levels = static_cast<float>((1u << bits) - 1u);
    return (static_cast<float>(value) / levels) * span + min;
}

void put_float(transport::CanFrame& frame, std::size_t offset, float value) {
    std::memcpy(frame.data.data() + offset, &value, sizeof(float));
}

/// 物理量 → 无符号 16 位定点：负数/NaN 归零，超上限截断，四舍五入。
/// 力位混控的 v_des / i_des 都是这种"放大 N 倍的无符号定点"。
std::uint16_t scale_u16(float value, float scale,
                        std::uint16_t maximum) noexcept {
    if (!(value > 0.0f)) {  // 同时挡住 NaN
        return 0;
    }
    const float scaled = value * scale;
    if (scaled >= static_cast<float>(maximum)) {
        return maximum;
    }
    return static_cast<std::uint16_t>(scaled + 0.5f);
}

void put_u16_le(transport::CanFrame& frame, std::size_t offset,
                std::uint16_t value) {
    frame.data[offset] = static_cast<std::uint8_t>(value & 0xFF);
    frame.data[offset + 1] = static_cast<std::uint8_t>((value >> 8) & 0xFF);
}

}  // namespace

transport::CanFrame encode_mit(std::uint16_t can_id, const LimitParam& limits,
                              const MitCommand& command) {
    const std::uint16_t q =
        float_to_uint(command.position, -limits.q_max, limits.q_max, 16);
    const std::uint16_t dq =
        float_to_uint(command.velocity, -limits.dq_max, limits.dq_max, 12);
    const std::uint16_t kp = float_to_uint(command.kp, 0.0f, 500.0f, 12);
    const std::uint16_t kd = float_to_uint(command.kd, 0.0f, 5.0f, 12);
    const std::uint16_t tau =
        float_to_uint(command.torque, -limits.tau_max, limits.tau_max, 12);

    transport::CanFrame frame;
    frame.id = static_cast<std::uint16_t>(
        can_id + static_cast<std::uint16_t>(ControlMode::Mit));
    frame.dlc = 8;
    frame.data[0] = static_cast<std::uint8_t>((q >> 8) & 0xFF);
    frame.data[1] = static_cast<std::uint8_t>(q & 0xFF);
    frame.data[2] = static_cast<std::uint8_t>(dq >> 4);
    frame.data[3] = static_cast<std::uint8_t>(((dq & 0x0F) << 4) |
                                              ((kp >> 8) & 0x0F));
    frame.data[4] = static_cast<std::uint8_t>(kp & 0xFF);
    frame.data[5] = static_cast<std::uint8_t>(kd >> 4);
    frame.data[6] = static_cast<std::uint8_t>(((kd & 0x0F) << 4) |
                                              ((tau >> 8) & 0x0F));
    frame.data[7] = static_cast<std::uint8_t>(tau & 0xFF);
    return frame;
}

transport::CanFrame encode_pos_vel(std::uint16_t can_id,
                                   const PosVelCommand& command) {
    transport::CanFrame frame;
    frame.id = static_cast<std::uint16_t>(
        can_id + static_cast<std::uint16_t>(ControlMode::PosVel));
    frame.dlc = 8;
    put_float(frame, 0, command.position);
    put_float(frame, 4, command.velocity);
    return frame;
}

transport::CanFrame encode_vel(std::uint16_t can_id,
                               const VelCommand& command) {
    transport::CanFrame frame;
    frame.id = static_cast<std::uint16_t>(
        can_id + static_cast<std::uint16_t>(ControlMode::Vel));
    frame.dlc = 4;
    put_float(frame, 0, command.velocity);
    return frame;
}

transport::CanFrame encode_pos_force(std::uint16_t can_id,
                                     const PosForceCommand& command) {
    transport::CanFrame frame;
    frame.id = static_cast<std::uint16_t>(
        can_id + static_cast<std::uint16_t>(ControlMode::PosForce));
    frame.dlc = 8;

    // 手册 7.5：p_des 是 4 字节浮点；v_des = rad/s × 100，i_des = 标幺 × 10000，
    // 后两者都是无符号 16 位、低位在前。
    put_float(frame, 0, command.position);
    put_u16_le(frame, 4, scale_u16(command.velocity_limit, 100.0f, 10000));
    put_u16_le(frame, 6, scale_u16(command.current_limit, 10000.0f, 10000));
    return frame;
}

transport::CanFrame encode_enable(std::uint16_t can_id, ControlMode mode) {
    transport::CanFrame frame;
    frame.id = static_cast<std::uint16_t>(
        can_id + static_cast<std::uint16_t>(mode));
    frame.dlc = 8;
    std::fill(frame.data.begin(), frame.data.begin() + 8, 0xFF);
    frame.data[7] = 0xFC;
    return frame;
}

transport::CanFrame encode_disable(std::uint16_t can_id, ControlMode mode) {
    transport::CanFrame frame = encode_enable(can_id, mode);
    frame.data[7] = 0xFD;
    return frame;
}

transport::CanFrame encode_set_zero(std::uint16_t can_id, ControlMode mode) {
    transport::CanFrame frame = encode_enable(can_id, mode);
    frame.data[7] = 0xFE;
    return frame;
}

transport::CanFrame encode_refresh(std::uint16_t can_id) {
    transport::CanFrame frame;
    frame.id = 0x7FF;
    frame.dlc = 4;
    frame.data[0] = static_cast<std::uint8_t>(can_id & 0xFF);
    frame.data[1] = static_cast<std::uint8_t>((can_id >> 8) & 0xFF);
    frame.data[2] = 0xCC;
    frame.data[3] = 0x00;
    return frame;
}

transport::CanFrame encode_read_param(std::uint16_t can_id, Reg reg) {
    transport::CanFrame frame;
    frame.id = 0x7FF;
    frame.dlc = 8;
    frame.data[0] = static_cast<std::uint8_t>(can_id & 0xFF);
    frame.data[1] = static_cast<std::uint8_t>((can_id >> 8) & 0xFF);
    frame.data[2] = 0x33;
    frame.data[3] = static_cast<std::uint8_t>(reg);
    return frame;
}

transport::CanFrame encode_write_param(std::uint16_t can_id, Reg reg,
                                       std::uint32_t bits) {
    transport::CanFrame frame;
    frame.id = 0x7FF;
    frame.dlc = 8;
    frame.data[0] = static_cast<std::uint8_t>(can_id & 0xFF);
    frame.data[1] = static_cast<std::uint8_t>((can_id >> 8) & 0xFF);
    frame.data[2] = 0x55;
    frame.data[3] = static_cast<std::uint8_t>(reg);
    frame.data[4] = static_cast<std::uint8_t>(bits & 0xFF);
    frame.data[5] = static_cast<std::uint8_t>((bits >> 8) & 0xFF);
    frame.data[6] = static_cast<std::uint8_t>((bits >> 16) & 0xFF);
    frame.data[7] = static_cast<std::uint8_t>((bits >> 24) & 0xFF);
    return frame;
}

transport::CanFrame encode_save_param(std::uint16_t can_id) {
    transport::CanFrame frame;
    frame.id = 0x7FF;
    frame.dlc = 8;
    frame.data[0] = static_cast<std::uint8_t>(can_id & 0xFF);
    frame.data[1] = static_cast<std::uint8_t>((can_id >> 8) & 0xFF);
    frame.data[2] = 0xAA;
    frame.data[3] = 0x01;
    return frame;
}

std::optional<Feedback> decode_feedback(const transport::CanFrame& frame,
                                        const LimitParam& limits) noexcept {
    if (frame.dlc < 6) {
        return std::nullopt;
    }

    const std::uint8_t* data = frame.data.data();
    const std::uint16_t q = static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(data[1]) << 8) | data[2]);
    const std::uint16_t dq = static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(data[3]) << 4) | (data[4] >> 4));
    const std::uint16_t tau = static_cast<std::uint16_t>(
        ((static_cast<std::uint16_t>(data[4]) & 0x0F) << 8) | data[5]);

    Feedback feedback;
    feedback.position = uint_to_float(q, -limits.q_max, limits.q_max, 16);
    feedback.velocity = uint_to_float(dq, -limits.dq_max, limits.dq_max, 12);
    feedback.torque = uint_to_float(tau, -limits.tau_max, limits.tau_max, 12);
    feedback.error = static_cast<std::uint8_t>(data[0] >> 4);
    return feedback;
}

std::optional<ParamReply> decode_param_reply(
    const transport::CanFrame& frame) noexcept {
    if (frame.dlc < 8) {
        return std::nullopt;
    }

    const std::uint8_t* data = frame.data.data();
    const std::uint8_t command = data[2];
    if (command != 0x33 && command != 0x55 && command != 0xAA) {
        return std::nullopt;
    }

    ParamReply reply;
    reply.can_id = static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(data[0]) |
        (static_cast<std::uint16_t>(data[1]) << 8));
    reply.rid = static_cast<Reg>(data[3]);
    reply.command = command;
    reply.raw = static_cast<std::uint32_t>(data[4]) |
                (static_cast<std::uint32_t>(data[5]) << 8) |
                (static_cast<std::uint32_t>(data[6]) << 16) |
                (static_cast<std::uint32_t>(data[7]) << 24);
    reply.is_float = !is_uint32_register(reply.rid);
    return reply;
}

float bits_to_float(std::uint32_t bits) noexcept {
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

std::uint32_t float_to_bits(float value) noexcept {
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

}  // namespace dmc::driver::protocol
