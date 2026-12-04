#pragma once

#include <cstdint>
#include <string>

namespace dmc::transport {

enum class Backend { SocketCan, Dmcan };

struct TransportConfig {
    Backend backend = Backend::SocketCan;

    // socketcan
    std::string interface = "can0";

    // dmcan
    std::string serial;                 ///< 空 = 第一台在线设备
    std::uint32_t channel_mask = 0xFFFFFFFFu;

    std::uint32_t nominal_bitrate = 1'000'000;
    std::uint32_t data_bitrate = 5'000'000;
    bool fd = true;
    bool brs = true;

    // dmcan 设备侧配置
    bool enable_termination = true;    ///< 软件 120Ω，要求通道已使能且硬件支持
    bool persist_config = false;       ///< 是否把通道配置写入设备 flash
    bool low_latency = true;           ///< dmcan 发送档位：延迟优先
    std::uint32_t bitrate_settle_ms = 1300;  ///< 等固件重载位定时

    // 通用
    int rx_priority = 0;               ///< >0 尝试实时优先级；Linux SCHED_FIFO，Windows 忽略
};

}  // namespace dmc::transport
