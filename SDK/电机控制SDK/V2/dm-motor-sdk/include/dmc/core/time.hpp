#pragma once

#include <chrono>
#include <cstdint>

namespace dmc {

/// 单调时钟纳秒值。库内所有时间戳/超时判断都用它，避免系统时间跳变。
inline std::uint64_t now_ns() noexcept {
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count());
}

}  // namespace dmc
