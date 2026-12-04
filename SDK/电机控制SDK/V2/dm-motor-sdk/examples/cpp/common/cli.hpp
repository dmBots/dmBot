#pragma once

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

#include "dmc/app/motor_system.hpp"
#include "dmc/driver/damiao_types.hpp"
#include "dmc/version.h"

namespace dm_public {

struct Options {
    std::string backend = "dmcan";  // dmcan（USB 模块）或 socketcan（板载 CAN）
    std::string interface = "can0";
    std::string serial;
    int channel = 0;
    std::string motor = "DM4310:0x01:0x11";
    std::string mode = "vel";
    double target = 0.0;       // 默认零速，先确认链路再给目标
    double rate = 1000.0;
    double duration = 2.0;
    double amplitude = 0.5;
    double frequency = 0.5;
    double kp = 10.0;
    double kd = 0.5;
    bool check = false;
};

inline void print_usage(const char* program) {
    std::cout
        << "usage: " << program << " [options]\n"
        << "  --backend dmcan|socketcan  default dmcan\n"
        << "  --interface can0           socketcan interface\n"
        << "  --sn <serial>              dmcan serial (empty = first)\n"
        << "  --channel N                dmcan channel, default 0\n"
        << "  --motor TYPE:CAN:MASTER    default DM4310:0x01:0x11\n"
        << "  --mode mit|pos_vel|vel|pos_force\n"
        << "  --target VALUE             velocity target, default 0\n"
        << "  --rate HZ                  default 1000\n"
        << "  --duration SEC             default 2\n"
        << "  --amplitude RAD            MIT sine amplitude, default 0.5\n"
        << "  --frequency HZ             MIT sine frequency, default 0.5\n"
        << "  --kp / --kd                MIT gains, default 10 / 0.5\n"
        << "  --check                    print SDK version, do not open device\n"
        << "  --version                  print SDK version\n";
}

inline bool parse_double(const std::string& text, double& value) {
    try {
        std::size_t used = 0;
        value = std::stod(text, &used);
        return used == text.size();
    } catch (...) {
        return false;
    }
}

inline bool parse_uint16(const std::string& text, std::uint16_t& value) {
    try {
        std::size_t used = 0;
        const int base = (text.rfind("0x", 0) == 0 || text.rfind("0X", 0) == 0)
                             ? 16
                             : 10;
        const unsigned long parsed = std::stoul(text, &used, base);
        if (used != text.size() || parsed > 0xFFFFu) {
            return false;
        }
        value = static_cast<std::uint16_t>(parsed);
        return true;
    } catch (...) {
        return false;
    }
}

inline bool parse_args(int argc, char** argv, Options& options) {
    for (int i = 1; i < argc; ++i) {
        const std::string key = argv[i];
        if (key == "--help" || key == "-h") {
            print_usage(argv[0]);
            std::exit(0);
        }
        if (key == "--version") {
            std::cout << DMC_VERSION_STRING << "\n";
            std::exit(0);
        }
        if (key == "--check") {
            options.check = true;
            continue;
        }
        if (i + 1 >= argc) {
            std::cerr << "missing value for " << key << "\n";
            return false;
        }
        const std::string value = argv[++i];

        if (key == "--backend") {
            if (value != "socketcan" && value != "dmcan") {
                std::cerr << "invalid backend: " << value << "\n";
                return false;
            }
            options.backend = value;
        } else if (key == "--interface") {
            options.interface = value;
        } else if (key == "--sn") {
            options.serial = value;
        } else if (key == "--channel") {
            try {
                options.channel = std::stoi(value);
            } catch (...) {
                return false;
            }
        } else if (key == "--motor") {
            options.motor = value;
        } else if (key == "--mode") {
            options.mode = value;
        } else if (key == "--target") {
            if (!parse_double(value, options.target)) return false;
        } else if (key == "--rate") {
            if (!parse_double(value, options.rate)) return false;
        } else if (key == "--duration") {
            if (!parse_double(value, options.duration)) return false;
        } else if (key == "--amplitude") {
            if (!parse_double(value, options.amplitude)) return false;
        } else if (key == "--frequency") {
            if (!parse_double(value, options.frequency)) return false;
        } else if (key == "--kp") {
            if (!parse_double(value, options.kp)) return false;
        } else if (key == "--kd") {
            if (!parse_double(value, options.kd)) return false;
        } else {
            std::cerr << "unknown option: " << key << "\n";
            return false;
        }
    }
    return true;
}

inline bool parse_motor_spec(const std::string& spec,
                             dmc::driver::MotorConfig& motor,
                             std::string& error) {
    const auto first = spec.find(':');
    const auto second = first == std::string::npos
                            ? std::string::npos
                            : spec.find(':', first + 1);
    if (first == std::string::npos || second == std::string::npos) {
        error = "motor spec must be TYPE:CAN:MASTER, e.g. DM4310:0x01:0x11";
        return false;
    }

    const std::string type = spec.substr(0, first);
    const std::string can = spec.substr(first + 1, second - first - 1);
    const std::string master = spec.substr(second + 1);

    const auto parsed_type = dmc::driver::motor_type_from_string(type);
    if (!parsed_type) {
        error = "unknown motor type: " + type;
        return false;
    }
    if (!parse_uint16(can, motor.can_id) ||
        !parse_uint16(master, motor.master_id)) {
        error = "invalid CAN id or master id in motor spec";
        return false;
    }

    motor.type = *parsed_type;
    return true;
}

inline dmc::app::SystemConfig make_config(const Options& options,
                                          dmc::driver::MotorConfig& motor) {
    dmc::app::SystemConfig config;
    dmc::app::DeviceConfig device;

    if (options.backend == "dmcan") {
        device.transport.backend = dmc::transport::Backend::Dmcan;
        device.transport.serial = options.serial;
    } else {
        device.transport.backend = dmc::transport::Backend::SocketCan;
        device.transport.interface = options.interface;
    }
    device.transport.fd = true;
    device.transport.brs = true;
    device.transport.nominal_bitrate = 1'000'000;
    device.transport.data_bitrate = 5'000'000;
    device.transport.enable_termination = true;

    motor.name = "motor";
    dmc::app::ChannelConfig channel;
    channel.channel = static_cast<std::uint8_t>(options.channel);
    channel.motors.push_back(motor);
    device.channels.push_back(std::move(channel));
    config.devices.push_back(std::move(device));
    return config;
}

inline void print_status(const char* tag, const dmc::driver::MotorState& state) {
    std::cout << tag << " pos=" << state.position
              << " vel=" << state.velocity << " tau=" << state.torque
              << " err=" << static_cast<int>(state.error)
              << " age_ms=" << state.age_ms
              << " online=" << (state.online ? "yes" : "no") << "\n";
}

}  // namespace dm_public
