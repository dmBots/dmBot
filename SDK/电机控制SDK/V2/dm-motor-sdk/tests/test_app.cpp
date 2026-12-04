#include <cstring>
#include <iostream>
#include <memory>

#include "dmc/app/motor_system.hpp"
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

}  // namespace

int main() {
    using namespace dmc;

    auto mock = std::make_shared<test::MockTransport>();

    app::SystemConfig config;
    app::DeviceConfig device;
    device.transport.backend = transport::Backend::SocketCan;
    device.transport.interface = "mock";

    app::ChannelConfig channel;
    channel.channel = 0;

    driver::MotorConfig motor;
    motor.name = "joint1";
    motor.type = driver::MotorType::DM4310;
    motor.mode = driver::ControlMode::Vel;
    motor.can_id = 0x01;
    motor.master_id = 0x10;
    channel.motors.push_back(motor);

    device.channels.push_back(channel);
    config.devices.push_back(device);

    app::MotorSystem system(
        std::move(config), [mock](const transport::TransportConfig&) {
            return Result<std::shared_ptr<transport::ICanTransport>>(
                std::static_pointer_cast<transport::ICanTransport>(mock));
        });

    CHECK(system.initialize().ok());
    CHECK(system.enable_all().ok());

    CHECK(system.set_command("joint1", driver::VelCommand{0.5f}).ok());
    CHECK(system.send().ok());
    CHECK(!mock->sent.empty());

    CHECK(!system.state("joint1").valid);

    transport::CanFrame feedback;
    feedback.id = 0x10;
    feedback.dlc = 8;
    feedback.data[0] = 0x00;
    feedback.data[1] = 0x7F;
    feedback.data[2] = 0xFF;
    feedback.data[3] = 0x7F;
    feedback.data[4] = 0xF7;
    feedback.data[5] = 0xFF;
    mock->inject(feedback);

    const auto state = system.state("joint1");
    CHECK(state.valid);
    CHECK(system.is_online("joint1"));

    const auto diagnostics = system.diagnostics();
    CHECK(diagnostics.buses.size() == 1);
    CHECK(diagnostics.transports.size() == 1);

    system.shutdown();
    CHECK(!mock->is_open());
    CHECK(!system.state("joint1").valid);

    if (g_failures == 0) {
        std::cout << "app tests passed\n";
        return 0;
    }
    std::cerr << g_failures << " app check(s) failed\n";
    return 1;
}
