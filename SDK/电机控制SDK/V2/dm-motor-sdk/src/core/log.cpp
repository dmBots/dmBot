#include "dmc/core/log.hpp"

#include <atomic>
#include <iostream>
#include <mutex>

namespace dmc::log {
namespace {

std::atomic<Level> g_level{Level::Info};
std::mutex g_mutex;
Handler g_handler;

const char* level_name(Level level) noexcept {
    switch (level) {
    case Level::Trace: return "trace";
    case Level::Debug: return "debug";
    case Level::Info: return "info";
    case Level::Warn: return "warn";
    case Level::Error: return "error";
    case Level::Off: return "off";
    }
    return "?";
}

}  // namespace

void set_level(Level level) noexcept { g_level.store(level, std::memory_order_relaxed); }

Level level() noexcept { return g_level.load(std::memory_order_relaxed); }

void set_handler(Handler handler) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_handler = std::move(handler);
}

void write(Level level, const std::string& message) {
    if (level < g_level.load(std::memory_order_relaxed) || level == Level::Off) {
        return;
    }

    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_handler) {
        g_handler(level, message);
        return;
    }
    std::cerr << "[dmc][" << level_name(level) << "] " << message << '\n';
}

}  // namespace dmc::log
