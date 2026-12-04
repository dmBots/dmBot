#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace dmc::transport {

/// 归一化 CAN/CAN FD 帧。传输层只认这个结构，不认识任何电机语义。
struct CanFrame {
    static constexpr std::size_t kMaxData = 64;

    std::uint32_t id = 0;                 ///< 11/29 位 ID，不含标志位
    std::uint64_t timestamp_ns = 0;       ///< 0 = 未知；dmcan 设备时基与主机不同，不保证可比
    std::uint8_t channel = 0;             ///< 逻辑通道
    std::uint8_t dlc = 0;                 ///< 有效字节数 0..64，不是 CAN DLC 编码
    bool extended = false;
    bool fd = false;
    bool brs = false;
    bool rtr = false;
    std::array<std::uint8_t, kMaxData> data{};
};

}  // namespace dmc::transport
