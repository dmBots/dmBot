#include <cmath>
#include <cstring>
#include <iostream>

#include "dmc/driver/damiao_protocol.hpp"

namespace {

int g_failures = 0;

#define CHECK(condition)                                                     \
    do {                                                                     \
        if (!(condition)) {                                                  \
            std::cerr << __FILE__ << ":" << __LINE__                         \
                      << " CHECK failed: " #condition "\n";                  \
            ++g_failures;                                                    \
        }                                                                    \
    } while (0)

using dmc::driver::ControlMode;
using dmc::driver::LimitParam;
using dmc::driver::MitCommand;
using dmc::driver::PosForceCommand;
using dmc::driver::PosVelCommand;
using dmc::driver::Reg;
using dmc::driver::VelCommand;
using dmc::driver::protocol::encode_enable;
using dmc::driver::protocol::encode_mit;
using dmc::driver::protocol::encode_pos_force;
using dmc::driver::protocol::encode_pos_vel;
using dmc::driver::protocol::encode_read_param;
using dmc::driver::protocol::encode_vel;
using dmc::transport::CanFrame;

void test_mit_zero() {
    const LimitParam limits{12.5f, 30.0f, 10.0f};
    const MitCommand command{};
    const CanFrame frame = encode_mit(0x01, limits, command);

    CHECK(frame.id == 0x001);
    CHECK(frame.dlc == 8);
    const std::uint8_t expected[8] = {0x7F, 0xFF, 0x7F, 0xF0,
                                      0x00, 0x00, 0x07, 0xFF};
    CHECK(std::memcmp(frame.data.data(), expected, 8) == 0);
}

void test_mit_clamp() {
    const LimitParam limits{12.5f, 30.0f, 10.0f};
    MitCommand command;
    command.position = 1000.0f;  // 超量程
    const CanFrame frame = encode_mit(0x01, limits, command);
    CHECK(frame.data[0] == 0xFF);
    CHECK(frame.data[1] == 0xFF);
}

void test_velocity() {
    const VelCommand command{0.5f};
    const CanFrame frame = encode_vel(0x01, command);
    CHECK(frame.id == 0x201);
    CHECK(frame.dlc == 4);
    const std::uint8_t expected[4] = {0x00, 0x00, 0x00, 0x3F};
    CHECK(std::memcmp(frame.data.data(), expected, 4) == 0);
}

void test_pos_vel() {
    PosVelCommand command;
    command.position = 1.0f;
    command.velocity = -2.0f;
    const CanFrame frame = encode_pos_vel(0x02, command);
    CHECK(frame.id == 0x102);
    CHECK(frame.dlc == 8);
    const std::uint8_t expected[8] = {0x00, 0x00, 0x80, 0x3F,
                                      0x00, 0x00, 0x00, 0xC0};
    CHECK(std::memcmp(frame.data.data(), expected, 8) == 0);
}

void test_enable() {
    const CanFrame frame = encode_enable(0x01, ControlMode::Vel);
    CHECK(frame.id == 0x201);
    for (int i = 0; i < 7; ++i) {
        CHECK(frame.data[static_cast<std::size_t>(i)] == 0xFF);
    }
    CHECK(frame.data[7] == 0xFC);
}

/// 手册 7.5 力位混控：p_des 浮点 + v_des(×100) + i_des(×10000)，后两者 u16 小端。
void test_pos_force() {
    PosForceCommand command;
    command.position = 1.5f;
    command.velocity_limit = 12.34f;   // ×100 → 1234 = 0x04D2
    command.current_limit = 0.5f;      // ×10000 → 5000 = 0x1388

    const CanFrame frame = encode_pos_force(0x03, command);
    CHECK(frame.id == 0x303);
    CHECK(frame.dlc == 8);

    const std::uint8_t expected[8] = {0x00, 0x00, 0xC0, 0x3F,   // 1.5f
                                      0xD2, 0x04,               // 1234 LE
                                      0x88, 0x13};              // 5000 LE
    CHECK(std::memcmp(frame.data.data(), expected, 8) == 0);
}

void test_pos_force_clamp() {
    PosForceCommand command;
    command.position = 0.0f;
    command.velocity_limit = 200.0f;   // > 100 rad/s → 10000
    command.current_limit = 2.0f;      // > 1.0 标幺 → 10000

    const CanFrame high = encode_pos_force(0x01, command);
    CHECK(high.data[4] == 0x10 && high.data[5] == 0x27);  // 10000 LE
    CHECK(high.data[6] == 0x10 && high.data[7] == 0x27);

    command.velocity_limit = -5.0f;    // 负数 → 0
    command.current_limit = std::nanf("");
    const CanFrame low = encode_pos_force(0x01, command);
    CHECK(low.data[4] == 0 && low.data[5] == 0);
    CHECK(low.data[6] == 0 && low.data[7] == 0);

    // 四舍五入而不是截断：0.999 rad/s → 99.9 → 100
    command.velocity_limit = 0.999f;
    command.current_limit = 0.0f;
    const CanFrame rounded = encode_pos_force(0x01, command);
    CHECK(rounded.data[4] == 100 && rounded.data[5] == 0);
}

void test_read_param_16bit_id() {
    const CanFrame request = encode_read_param(0x1F, Reg::CTRL_MODE);
    CHECK(request.id == 0x7FF);
    CHECK(request.dlc == 8);
    CHECK(request.data[0] == 0x1F);
    CHECK(request.data[1] == 0x00);
    CHECK(request.data[2] == 0x33);
    CHECK(request.data[3] == 0x0A);

    CanFrame reply;
    reply.id = 0x7FF;
    reply.dlc = 8;
    reply.data[0] = 0x1F;
    reply.data[1] = 0x00;
    reply.data[2] = 0x33;
    reply.data[3] = 0x0A;
    reply.data[4] = 0x78;
    reply.data[5] = 0x56;
    reply.data[6] = 0x34;
    reply.data[7] = 0x12;

    const auto decoded = dmc::driver::protocol::decode_param_reply(reply);
    CHECK(decoded.has_value());
    if (decoded) {
        CHECK(decoded->can_id == 0x1F);
        CHECK(decoded->raw == 0x12345678u);
        CHECK(decoded->rid == Reg::CTRL_MODE);
        CHECK(!decoded->is_float);
    }
}

void test_feedback() {
    CanFrame frame;
    frame.id = 0x10;
    frame.dlc = 8;
    frame.data[0] = 0x00;
    frame.data[1] = 0x7F;
    frame.data[2] = 0xFF;
    frame.data[3] = 0x7F;
    frame.data[4] = 0xF7;
    frame.data[5] = 0xFF;

    const LimitParam limits{12.5f, 30.0f, 10.0f};
    const auto decoded = dmc::driver::protocol::decode_feedback(frame, limits);
    CHECK(decoded.has_value());
    if (decoded) {
        CHECK(std::fabs(decoded->position) < 2e-2f);
        CHECK(std::fabs(decoded->velocity) < 2e-2f);
        CHECK(std::fabs(decoded->torque) < 2e-2f);
        CHECK(decoded->error == 0);
    }

    frame.data[0] = 0x10;
    const auto with_error =
        dmc::driver::protocol::decode_feedback(frame, limits);
    CHECK(with_error.has_value());
    if (with_error) {
        CHECK(with_error->error == 1);
    }
}

void test_register_types() {
    CHECK(dmc::driver::is_uint32_register(Reg::MST_ID));
    CHECK(dmc::driver::is_uint32_register(Reg::CTRL_MODE));
    CHECK(dmc::driver::is_uint32_register(Reg::SN));
    CHECK(dmc::driver::is_uint32_register(Reg::can_br));
    CHECK(!dmc::driver::is_uint32_register(Reg::PMAX));
    CHECK(!dmc::driver::is_uint32_register(Reg::UV_Value));
}

}  // namespace

int main() {
    test_mit_zero();
    test_mit_clamp();
    test_velocity();
    test_pos_vel();
    test_pos_force();
    test_pos_force_clamp();
    test_enable();
    test_read_param_16bit_id();
    test_feedback();
    test_register_types();

    if (g_failures == 0) {
        std::cout << "protocol tests passed\n";
        return 0;
    }
    std::cerr << g_failures << " protocol check(s) failed\n";
    return 1;
}
