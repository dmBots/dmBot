#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>

namespace dmc::app {

/// 固定周期循环：绝对时间调度，避免累计漂移。
class ControlLoop {
public:
    struct Config {
        double rate_hz = 1000.0;
        int priority = 0;        ///< >0 尝试实时优先级（Linux SCHED_FIFO / Windows TIME_CRITICAL）
        bool realtime = false;
    };

    struct Tick {
        std::uint64_t index = 0;
        std::chrono::steady_clock::time_point deadline;
    };

    struct Stats {
        std::uint64_t ticks = 0;
        std::uint64_t misses = 0;
        std::uint64_t max_jitter_us = 0;
    };

    explicit ControlLoop(Config config);

    /// 阻塞运行，直到 stop()。
    void run(const std::function<void(const Tick&)>& tick);

    void stop() noexcept { running_.store(false, std::memory_order_relaxed); }
    bool running() const noexcept {
        return running_.load(std::memory_order_relaxed);
    }

    Stats stats() const noexcept;

private:
    Config config_;
    std::atomic<bool> running_{false};
    std::atomic<std::uint64_t> ticks_{0};
    std::atomic<std::uint64_t> misses_{0};
    std::atomic<std::uint64_t> max_jitter_us_{0};
};

}  // namespace dmc::app
