#include "d1/core/log.h"

#include <cstdio>

namespace d1 {
namespace {

LogLevel g_min_level = LogLevel::Trace;
bool     g_colour    = true;

struct Style {
    const char* label;
    const char* colour;
    std::FILE*  stream;
};

Style style_for(LogLevel level) {
    switch (level) {
        case LogLevel::Trace: return { "trace", "\x1b[90m", stdout };  // grey
        case LogLevel::Info:  return { "info ", "\x1b[36m", stdout };  // cyan
        case LogLevel::Warn:  return { "warn ", "\x1b[33m", stderr };  // yellow
        case LogLevel::Error: return { "error", "\x1b[31m", stderr };  // red
        default:              return { "?????", "",         stdout };
    }
}

}  // namespace

void log_set_min_level(LogLevel level) { g_min_level = level; }
LogLevel log_min_level()               { return g_min_level; }
void log_set_colour(bool enabled)      { g_colour = enabled; }

void log_message(LogLevel level, std::string_view text) {
    if (g_min_level == LogLevel::Off || level < g_min_level) return;

    const Style s = style_for(level);
    // A string_view is not null-terminated, so it is printed with an explicit
    // length rather than %s.
    const int len = static_cast<int>(text.size());

    if (g_colour) {
        std::fprintf(s.stream, "%s[%s]\x1b[0m %.*s\n", s.colour, s.label, len, text.data());
    } else {
        std::fprintf(s.stream, "[%s] %.*s\n", s.label, len, text.data());
    }

    // Every message is flushed, not just the serious ones. Two reasons: if the
    // next thing the program does is crash, the message still has to arrive;
    // and stdout and stderr are buffered differently, so flushing only some of
    // them prints the log out of order the moment output is piped anywhere.
    // A log whose ordering lies is worse than a slow one.
    std::fflush(s.stream);
}

}  // namespace d1
