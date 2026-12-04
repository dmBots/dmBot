#include <atomic>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdint>
#include <iostream>

#include "common/cli.hpp"
#include "dmc/app/control_loop.hpp"
#include "dmc/app/motor_system.hpp"

namespace {

std::atomic<bool> g_running{true};
constexpr double kPi = 3.14159265358979323846;

void on_signal(int) { g_running.store(false); }

}  // namespace

int main(int argc, char** argv) {
    using namespace dmc;

    dm_public::Options options;
    if (!dm_public::parse_args(argc, argv, options)) {
        dm_public::print_usage(argv[0]);
        return 1;
    }

    if (options.check) {
        std::cout << "libdmc " << DMC_VERSION_STRING
                  << " loaded via headers; --check does not open hardware\n";
        return 0;
    }

    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);

    driver::MotorConfig motor;
    std::string error;
    if (!dm_public::parse_motor_spec(options.motor, motor, error)) {
        std::cerr << error << "\n";
        return 1;
    }
    motor.mode = driver::ControlMode::Mit;

    app::SystemConfig config = dm_public::make_config(options, motor);
    app::MotorSystem system(std::move(config));

    auto status = system.initialize();
    if (!status) {
        std::cerr << "initialize: " << status.message << "\n";
        return 1;
    }
    status = system.enable_all();
    if (!status) {
        std::cerr << "enable: " << status.message << "\n";
        system.shutdown();
        return 1;
    }

    if (!g_running.load()) {
        system.disable_all();
        system.shutdown();
        return 0;
    }

    std::cout << "running MIT sine: backend=" << options.backend
              << " amp=" << options.amplitude
              << " freq=" << options.frequency
              << " kp=" << options.kp << " kd=" << options.kd << "\n";

    const auto start = std::chrono::steady_clock::now();
    app::ControlLoop::Config loop_config;
    loop_config.rate_hz = options.rate;
    app::ControlLoop loop(loop_config);

    loop.run([&](const app::ControlLoop::Tick& tick) {
        const double elapsed =
            std::chrono::duration<double>(std::chrono::steady_clock::now() -
                                          start)
                .count();
        if (!g_running.load() || elapsed >= options.duration) {
            loop.stop();
            return;
        }

        const double omega = 2.0 * kPi * options.frequency;
        driver::MitCommand command;
        command.kp = static_cast<float>(options.kp);
        command.kd = static_cast<float>(options.kd);
        command.position =
            static_cast<float>(options.amplitude * std::sin(omega * elapsed));
        command.velocity = static_cast<float>(options.amplitude * omega *
                                              std::cos(omega * elapsed));
        command.torque = 0.0f;

        status = system.set_command("motor", command);
        if (!status) {
            std::cerr << "set_command: " << status.message << "\n";
            loop.stop();
            return;
        }
        status = system.send();
        if (!status) {
            std::cerr << "send: " << status.message << "\n";
            loop.stop();
            return;
        }

        if (tick.index % 100 == 0) {
            dm_public::print_status("motor", system.state("motor"));
        }
    });

    system.disable_all();
    system.shutdown();
    return 0;
}
