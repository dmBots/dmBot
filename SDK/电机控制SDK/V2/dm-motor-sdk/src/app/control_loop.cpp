#include "dmc/app/control_loop.hpp"

#include <algorithm>
#include <thread>

#include "dmc/core/log.hpp"

#if defined(__linux__)
#include <pthread.h>
#include <sched.h>
#elif defined(_WIN32)
#include <windows.h>
#include <mmsystem.h>
#endif

namespace dmc::app {
namespace {

void update_max(std::atomic<std::uint64_t>& target, std::uint64_t value) {
    std::uint64_t current = target.load(std::memory_order_relaxed);
    while (value > current &&
           !target.compare_exchange_weak(current, value,
                                         std::memory_order_relaxed)) {
    }
}

void try_realtime(const ControlLoop::Config& config) {
#if defined(__linux__)
    if (!config.realtime || config.priority <= 0) {
        return;
    }
    sched_param param{};
    param.sched_priority = config.priority;
    if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &param) != 0) {
        log::warn("SCHED_FIFO request failed; continuing with normal scheduling");
    }
#elif defined(_WIN32)
    if (!config.realtime || config.priority <= 0) {
        return;
    }
    if (!SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL)) {
        log::warn("SetThreadPriority request failed; continuing with normal scheduling");
    }
#else
    (void)config;
#endif
}

}  // namespace

ControlLoop::ControlLoop(Config config) : config_(config) {}

void ControlLoop::run(const std::function<void(const Tick&)>& tick) {
    using clock = std::chrono::steady_clock;

    if (!tick) {
        return;
    }
    if (config_.rate_hz <= 0.0) {
        config_.rate_hz = 1.0;
    }

    try_realtime(config_);

#if defined(_WIN32)
    // Windows 默认定时器粒度约 15.6 ms；1 ms 让 sleep_until 能支撑 1 kHz 循环。
    timeBeginPeriod(1);
#endif

    running_.store(true, std::memory_order_relaxed);
    const auto period = std::chrono::duration_cast<clock::duration>(
        std::chrono::duration<double>(1.0 / config_.rate_hz));

    auto next = clock::now();
    std::uint64_t index = 0;
    while (running_.load(std::memory_order_relaxed)) {
        tick(Tick{index, next});
        ticks_.fetch_add(1, std::memory_order_relaxed);
        if (!running_.load(std::memory_order_relaxed)) {
            break;
        }

        next += period;
        const auto now = clock::now();
        if (now > next) {
            misses_.fetch_add(1, std::memory_order_relaxed);
            update_max(max_jitter_us_,
                       static_cast<std::uint64_t>(
                           std::chrono::duration_cast<std::chrono::microseconds>(
                               now - next)
                               .count()));
            next = now;
        } else {
            std::this_thread::sleep_until(next);
            const auto wake = clock::now();
            if (wake > next) {
                update_max(max_jitter_us_,
                           static_cast<std::uint64_t>(
                               std::chrono::duration_cast<std::chrono::microseconds>(
                                   wake - next)
                                   .count()));
            }
        }
        ++index;
    }
    running_.store(false, std::memory_order_relaxed);
#if defined(_WIN32)
    timeEndPeriod(1);
#endif
}

ControlLoop::Stats ControlLoop::stats() const noexcept {
    Stats output;
    output.ticks = ticks_.load(std::memory_order_relaxed);
    output.misses = misses_.load(std::memory_order_relaxed);
    output.max_jitter_us = max_jitter_us_.load(std::memory_order_relaxed);
    return output;
}

}  // namespace dmc::app
