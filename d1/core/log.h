// d1/core/log.h
//
// What it does: prints messages at four levels — trace, info, warn, error —
// with the level in front and a colour to match.
//
// Why it exists: so there is exactly one place that decides where engine
// output goes. Today that is the terminal. Later it is also the in-game
// console and a log file, and nothing that calls these functions has to know.
//
// How it connects: everything in the engine logs. This file depends on
// nothing, which is why it is first.

#pragma once

#include <format>
#include <string_view>
#include <utility>

namespace d1 {

enum class LogLevel { Trace, Info, Warn, Error, Off };

void     log_set_min_level(LogLevel level);  // anything below this is dropped
LogLevel log_min_level();
void     log_set_colour(bool enabled);       // turn off when piping to a file

// The one function that actually writes. The helpers below format, then call it.
void log_message(LogLevel level, std::string_view text);

// std::format_string is what makes "{}" checked at compile time: if the braces
// and the arguments disagree, that is a build error rather than a surprise at
// runtime. The level test happens before formatting, so a message that will be
// thrown away costs nothing to not print.
template <typename... Args>
void log_trace(std::format_string<Args...> fmt, Args&&... args) {
    if (LogLevel::Trace < log_min_level()) return;
    log_message(LogLevel::Trace, std::format(fmt, std::forward<Args>(args)...));
}
template <typename... Args>
void log_info(std::format_string<Args...> fmt, Args&&... args) {
    if (LogLevel::Info < log_min_level()) return;
    log_message(LogLevel::Info, std::format(fmt, std::forward<Args>(args)...));
}
template <typename... Args>
void log_warn(std::format_string<Args...> fmt, Args&&... args) {
    if (LogLevel::Warn < log_min_level()) return;
    log_message(LogLevel::Warn, std::format(fmt, std::forward<Args>(args)...));
}
template <typename... Args>
void log_error(std::format_string<Args...> fmt, Args&&... args) {
    if (LogLevel::Error < log_min_level()) return;
    log_message(LogLevel::Error, std::format(fmt, std::forward<Args>(args)...));
}

}  // namespace d1
