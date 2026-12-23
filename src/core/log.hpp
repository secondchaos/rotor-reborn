#pragma once
// Minimal logging to stderr with a severity prefix.
#include <format>
#include <string>
#include <string_view>

namespace rcsc::log {

enum class Level { Debug, Info, Warning, Error };

void write(Level level, std::string_view message);
void setMinimumLevel(Level level);

template <typename... Args>
void info(std::format_string<Args...> fmt, Args&&... args) {
    write(Level::Info, std::format(fmt, std::forward<Args>(args)...));
}
template <typename... Args>
void warn(std::format_string<Args...> fmt, Args&&... args) {
    write(Level::Warning, std::format(fmt, std::forward<Args>(args)...));
}
template <typename... Args>
void error(std::format_string<Args...> fmt, Args&&... args) {
    write(Level::Error, std::format(fmt, std::forward<Args>(args)...));
}
template <typename... Args>
void debug(std::format_string<Args...> fmt, Args&&... args) {
    write(Level::Debug, std::format(fmt, std::forward<Args>(args)...));
}

} // namespace rcsc::log
