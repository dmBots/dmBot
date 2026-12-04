#pragma once

#include <functional>
#include <string>

namespace dmc::log {

enum class Level { Trace = 0, Debug, Info, Warn, Error, Off };

using Handler = std::function<void(Level, const std::string&)>;

void set_level(Level level) noexcept;
Level level() noexcept;

/// 替换默认的 stderr 输出。传空函数恢复默认。
void set_handler(Handler handler);

void write(Level level, const std::string& message);

inline void info(const std::string& message) { write(Level::Info, message); }
inline void warn(const std::string& message) { write(Level::Warn, message); }
inline void error(const std::string& message) { write(Level::Error, message); }

}  // namespace dmc::log
