#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>

#include "dmc/transport/factory.hpp"

namespace {

bool parse_mask(const std::string& text, std::uint32_t& value) {
    try {
        std::size_t used = 0;
        const unsigned long parsed = std::stoul(text, &used, 0);
        if (used != text.size() || parsed > 0xFFFFFFFFul) {
            return false;
        }
        value = static_cast<std::uint32_t>(parsed);
        return true;
    } catch (...) {
        return false;
    }
}

}  // namespace

int main(int argc, char** argv) {
    using namespace dmc;

    transport::TransportConfig config;
    bool termination = false;

    for (int i = 1; i < argc; ++i) {
        const std::string key = argv[i];
        if (key == "--help" || key == "-h") {
            std::cout
                << "usage: " << argv[0] << " [options]\n"
                << "  --backend socketcan|dmcan   default socketcan\n"
                << "  --interface can0\n"
                << "  --sn <serial>\n"
                << "  --channel-mask 0x1         dmcan channels, default 0x1\n"
                << "  --termination              enable dmcan software 120ohm\n"
                << "  --settle-ms 1300           dmcan bitrate settle time\n";
            return 0;
        }
        if (i + 1 >= argc) {
            std::cerr << "missing value for " << key << "\n";
            return 1;
        }
        const std::string value = argv[++i];
        if (key == "--backend") {
            if (value == "socketcan") {
                config.backend = transport::Backend::SocketCan;
            } else if (value == "dmcan") {
                config.backend = transport::Backend::Dmcan;
            } else {
                std::cerr << "invalid backend: " << value << "\n";
                return 1;
            }
        } else if (key == "--interface") {
            config.interface = value;
        } else if (key == "--sn") {
            config.serial = value;
        } else if (key == "--channel-mask") {
            if (!parse_mask(value, config.channel_mask)) {
                std::cerr << "invalid channel mask\n";
                return 1;
            }
        } else if (key == "--termination") {
            termination = true;
        } else if (key == "--settle-ms") {
            try {
                config.bitrate_settle_ms =
                    static_cast<std::uint32_t>(std::stoul(value));
            } catch (...) {
                return 1;
            }
        } else {
            std::cerr << "unknown option: " << key << "\n";
            return 1;
        }
    }

    config.enable_termination = termination;
    config.persist_config = false;

    // 没有电机时也允许检查：不注册 RX handler，收到的帧会被丢弃。
    auto created = transport::create_transport(config);
    if (!created) {
        std::cerr << "create_transport: " << created.status.message << "\n";
        return 1;
    }

    auto& device = *created.value;
    const auto status = device.open();
    if (!status) {
        std::cerr << "open: " << status.message << "\n";
        return 1;
    }

    const auto info = device.info();
    std::cout << "opened: " << info.name
              << " channels=" << info.channel_count
              << " fd=" << (info.supports_fd ? "yes" : "no") << "\n";

    const auto stats = device.stats();
    std::cout << "stats: tx=" << stats.tx_frames
              << " tx_err=" << stats.tx_errors
              << " rx=" << stats.rx_frames
              << " rx_drop=" << stats.rx_dropped
              << " bus_err=" << stats.bus_errors << "\n";

    device.close();
    device.clear_rx_handlers();
    std::cout << "closed\n";
    return 0;
}
