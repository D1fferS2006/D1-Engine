#include "d1/core/assert.h"

#include <cstdlib>

namespace d1::detail {

void assert_failed(const char* file, int line, const char* expr,
                   std::string_view message) {
    if (message.empty()) {
        log_message(LogLevel::Error,
                    std::format("assertion failed: {}\n         at {}:{}", expr, file, line));
    } else {
        log_message(LogLevel::Error,
                    std::format("assertion failed: {}\n         {}\n         at {}:{}",
                                expr, message, file, line));
    }
    std::abort();
}

}  // namespace d1::detail
