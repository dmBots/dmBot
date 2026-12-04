#include <chrono>
#include <cmath>
#include <cstring>
#include <iostream>

#include "dmc/driver/damiao_bus.hpp"
#include "mock_transport.hpp"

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
using dmc::driver::DamiaoBus;
using dmc::driver::MotorConfig;
using dmc::driver::MotorType;
using dmc::driver::PosVelCommand;
using dmc::driver::Reg;
using dmc::driver::VelCommand;
using dmc::test::MockTransport;
using dmc::transport::CanFrame;

MotorConfig make_motor(const char* name, ControlMode mode,
                       std::uint16_t can_id, std::uint16_t master_id) {
    MotorConfig config;
    config.name = name;
    config.type = MotorType::DM4310;
    config.mode = mode;
    config.can_id = can_id;
    config.master_id = master_id;
    return config;
}

int count_frames(const MockTransport& mock, std::uint32_t id,
                 std::uint8_t last_byte = 0, bool check_last = false) {
    int count = 0;
    for (const auto& frame : mock.sent) {
        if (frame.id != id) {
            continue;
        }
        if (check_last && frame.data[7] != last_byte) {
            continue;
        }
        ++count;
    }
    return count;
}

void test_enable_and_velocity() {
    MockTransport mock;
    DamiaoBus bus(mock, 0, {make_motor("motor", ControlMode::Vel, 0x01, 0x10)});
    CHECK(bus.initialize().ok());

    auto status = bus.enable_all(std::chrono::milliseconds(100));
    CHECK(status.ok());
    CHECK(mock.params[10] == 3);
    CHECK(count_frames(mock, 0x201, 0xFC, true) == 5);

    mock.sent.clear();
    status = bus.set_command("motor", VelCommand{0.5f});
    CHECK(status.ok());
    status = bus.send();
    CHECK(status.ok());
    CHECK(mock.sent.size() == 1);
    if (!mock.sent.empty()) {
        const CanFrame& frame = mock.sent.back();
        CHECK(frame.id == 0x201);
        CHECK(frame.dlc == 4);
        float velocity = 0.0f;
        std::memcpy(&velocity, frame.data.data(), sizeof(float));
        CHECK(std::fabs(velocity - 0.5f) < 1e-6f);
    }
}

void test_feedback() {
    MockTransport mock;
    DamiaoBus bus(mock, 0, {make_motor("motor", ControlMode::Vel, 0x01, 0x10)});
    CHECK(bus.initialize().ok());

    CanFrame feedback;
    feedback.id = 0x10;
    feedback.dlc = 8;
    feedback.data[0] = 0x00;
    feedback.data[1] = 0x7F;
    feedback.data[2] = 0xFF;
    feedback.data[3] = 0x7F;
    feedback.data[4] = 0xF7;
    feedback.data[5] = 0xFF;
    mock.inject(feedback);

    const auto state = bus.state("motor");
    CHECK(state.valid);
    CHECK(state.online);
    CHECK(state.rx_count == 1);
    CHECK(std::fabs(state.position) < 2e-2f);
    CHECK(std::fabs(state.velocity) < 2e-2f);
    CHECK(std::fabs(state.torque) < 2e-2f);
}

void test_16bit_can_id_param() {
    MockTransport mock;
    DamiaoBus bus(mock, 0, {make_motor("motor", ControlMode::Vel, 0x1F, 0x2F)});
    CHECK(bus.initialize().ok());

    const auto result =
        bus.read_param("motor", Reg::CTRL_MODE, std::chrono::milliseconds(50));
    CHECK(result.ok());
    CHECK(result.value == 0x12345678u);
}

void test_param_timeout() {
    MockTransport mock;
    mock.auto_ack = false;
    DamiaoBus bus(mock, 0, {make_motor("motor", ControlMode::Vel, 0x01, 0x10)});
    CHECK(bus.initialize().ok());

    const auto result =
        bus.read_param("motor", Reg::CTRL_MODE, std::chrono::milliseconds(20));
    CHECK(!result.ok());
    CHECK(result.status.code == dmc::ErrorCode::Timeout);
}

/// 回归：实测 DM4310 的参数应答直接回在 master_id 上，和反馈帧同 ID。
/// 如果 RX 先按反馈解析，应答会被当成"一条正常反馈"吞掉，参数事务必超时，
/// 表现为 master_id 配成真实值时 enable_all() 反而失败。
void test_param_reply_on_master_id() {
    MockTransport mock;
    mock.param_reply_id = 0x10;
    DamiaoBus bus(mock, 0, {make_motor("motor", ControlMode::Vel, 0x01, 0x10)});
    CHECK(bus.initialize().ok());

    const auto written = bus.write_param("motor", Reg::CTRL_MODE, 3,
                                         std::chrono::milliseconds(50));
    CHECK(written.ok());
    CHECK(mock.params[10] == 3);

    const auto read =
        bus.read_param("motor", Reg::CTRL_MODE, std::chrono::milliseconds(50));
    CHECK(read.ok());
    CHECK(read.value == 3);

    // 应答帧不能被计入反馈，也不能污染电机状态。
    const auto state = bus.state("motor");
    CHECK(!state.valid);
    CHECK(bus.diagnostics().rx_feedback == 0);
}

void test_mode_switch() {
    MockTransport mock;
    DamiaoBus bus(mock, 0, {make_motor("motor", ControlMode::Mit, 0x01, 0x10)});
    CHECK(bus.initialize().ok());

    const auto status =
        bus.set_mode("motor", ControlMode::PosVel, std::chrono::milliseconds(100));
    CHECK(status.ok());
    CHECK(mock.params[10] == 2);

    mock.sent.clear();
    CHECK(bus.set_command("motor", PosVelCommand{1.0f, 2.0f}).ok());
    CHECK(bus.send().ok());
    CHECK(mock.sent.size() == 1);
    if (!mock.sent.empty()) {
        CHECK(mock.sent.back().id == 0x101);
        CHECK(mock.sent.back().dlc == 8);
    }
}

void test_duplicate_master_id() {
    MockTransport mock;
    DamiaoBus bus(mock, 0,
                  {make_motor("a", ControlMode::Vel, 0x01, 0x10),
                   make_motor("b", ControlMode::Vel, 0x02, 0x10)});
    CHECK(!bus.initialize().ok());
}

void test_disable() {
    MockTransport mock;
    DamiaoBus bus(mock, 0, {make_motor("motor", ControlMode::Vel, 0x01, 0x10)});
    CHECK(bus.initialize().ok());
    CHECK(bus.disable_all().ok());
    CHECK(count_frames(mock, 0x201, 0xFD, true) == 5);
}

}  // namespace

int main() {
    test_enable_and_velocity();
    test_feedback();
    test_16bit_can_id_param();
    test_param_timeout();
    test_param_reply_on_master_id();
    test_mode_switch();
    test_duplicate_master_id();
    test_disable();

    if (g_failures == 0) {
        std::cout << "bus tests passed\n";
        return 0;
    }
    std::cerr << g_failures << " bus check(s) failed\n";
    return 1;
}
