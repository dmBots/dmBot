#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <iostream>

#include "common/cli.hpp"
#include "dmc/app/control_loop.hpp"
#include "dmc/app/motor_system.hpp"

namespace {

std::atomic<bool> g_running{true};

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

    const auto mode = driver::control_mode_from_string(options.mode);
    if (!mode) {
        std::cerr << "invalid mode: " << options.mode << "\n";
        return 1;
    }
    if (*mode != driver::ControlMode::Vel) {
        std::cerr << "velocity_tracking requires --mode vel\n";
        return 1;
    }

    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);

    driver::MotorConfig motor;
    std::string error;
    if (!dm_public::parse_motor_spec(options.motor, motor, error)) {
        std::cerr << error << "\n";
        return 1;
    }
    motor.mode = driver::ControlMode::Vel;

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

    std::cout << "running: backend=" << options.backend
              << " motor=" << options.motor << " target=" << options.target
              << " rate=" << options.rate << "Hz\n";

    const auto start = std::chrono::steady_clock::now();
    const auto print_every = static_cast<std::uint64_t>(
        options.rate > 10.0 ? options.rate / 10.0 : 1.0);

    app::ControlLoop::Config loop_config;
    loop_config.rate_hz = options.rate;
    app::ControlLoop loop(loop_config);

    loop.run([&](const app::ControlLoop::Tick& tick) {
        if (!g_running.load() ||
            std::chrono::duration<double>(std::chrono::steady_clock::now() -
                                          start)
                    .count() >= options.duration) {
            loop.stop();
            return;
        }

        const driver::VelCommand command{static_cast<float>(options.target)};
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

        if (tick.index % print_every == 0) {
            dm_public::print_status("motor", system.state("motor"));
        }
    });

    const auto loop_stats = loop.stats();
    std::cout << "loop: ticks=" << loop_stats.ticks
              << " misses=" << loop_stats.misses
              << " max_jitter_us=" << loop_stats.max_jitter_us << "\n";

    system.disable_all();
    system.shutdown();
    return 0;
}
