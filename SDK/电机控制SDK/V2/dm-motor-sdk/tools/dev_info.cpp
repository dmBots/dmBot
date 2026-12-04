#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>

#if defined(__linux__)
#include <net/if.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#if defined(DMC_WITH_DMCAN)
#include <dmcan/dmcan.h>
#endif

namespace {

#if defined(__linux__)
void print_socketcan(const std::string& interface) {
    const unsigned index = if_nametoindex(interface.c_str());
    if (index == 0) {
        std::cout << "socketcan " << interface << ": not found\n";
        return;
    }

    bool up = false;
    const int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (fd >= 0) {
        ifreq ifr{};
        std::strncpy(ifr.ifr_name, interface.c_str(), IFNAMSIZ - 1);
        if (::ioctl(fd, SIOCGIFFLAGS, &ifr) == 0) {
            up = (ifr.ifr_flags & IFF_UP) != 0;
        }
        ::close(fd);
    }
    std::cout << "socketcan " << interface << ": index=" << index
              << " state=" << (up ? "UP" : "DOWN") << "\n";
    if (!up) {
        std::cout << "  hint: sudo ip link set " << interface
                  << " up type can bitrate 1000000 dbitrate 5000000 fd on\n";
    }
}
#else
void print_socketcan(const std::string& interface) {
    std::cout << "socketcan " << interface << ": not supported on this platform\n";
}
#endif

#if defined(DMC_WITH_DMCAN)
const char* type_name(dmcan_device_type_t type) {
    switch (type) {
    case USB2CANFD_S: return "USB2CANFD_S";
    case USB2CANFD_D: return "USB2CANFD_D";
    case LINKX4C: return "LINKX4C";
    case UNKNOWN: return "UNKNOWN";
    }
    return "UNKNOWN";
}

void print_dmcan() {
    dmcan_context* context = nullptr;
    dmcan_context_create(&context);
    if (context == nullptr) {
        std::cout << "dmcan: context create failed\n";
        return;
    }

    dmcan_print_version(context);
    const int count = dmcan_find_devices(context);
    std::cout << "dmcan: " << count << " device handle(s) in table\n";
    for (int i = 0; i < count; ++i) {
        dmcan_device_handle* device = nullptr;
        if (!dmcan_device_get(context, &device, i) || device == nullptr) {
            continue;
        }
        bool present = false;
        if (!dmcan_device_is_present(device, &present) || !present) {
            continue;
        }

        dmcan_device_type_t type = UNKNOWN;
        int pid = 0;
        int vid = 0;
        unsigned char* serial = nullptr;
        dmcan_device_get_info(device, &type, &pid, &vid, &serial);

        std::cout << "  [" << i << "] " << type_name(type)
                  << " sn=" << (serial != nullptr
                                    ? reinterpret_cast<char*>(serial)
                                    : "")
                  << " vid=0x" << std::hex << vid << " pid=0x" << pid
                  << std::dec;

        dmcan_firmware_info_t firmware{};
        if (dmcan_device_get_firmware_info(device, &firmware)) {
            char buffer[160]{};
            (void)dmcan_firmware_info_to_string(&firmware, buffer,
                                                sizeof(buffer));
            std::cout << " firmware=" << buffer;
        }
        std::cout << "\n";
    }

    dmcan_context_destroy(context);
}
#else
void print_dmcan() {
    std::cout << "dmcan: backend not built (DMC_WITH_DMCAN=OFF)\n";
}
#endif

}  // namespace

int main(int argc, char** argv) {
    std::string backend = "all";
    std::string interface = "can0";

    for (int i = 1; i < argc; ++i) {
        const std::string key = argv[i];
        if (key == "--help" || key == "-h") {
            std::cout << "usage: " << argv[0]
                      << " [--backend all|socketcan|dmcan] [--interface can0]\n";
            return 0;
        }
        if (i + 1 >= argc) {
            std::cerr << "missing value for " << key << "\n";
            return 1;
        }
        const std::string value = argv[++i];
        if (key == "--backend") {
            backend = value;
        } else if (key == "--interface") {
            interface = value;
        } else {
            std::cerr << "unknown option: " << key << "\n";
            return 1;
        }
    }

    if (backend == "all" || backend == "socketcan") {
        print_socketcan(interface);
    }
    if (backend == "all" || backend == "dmcan") {
        print_dmcan();
    }
    return 0;
}
