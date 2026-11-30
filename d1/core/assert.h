// d1/core/assert.h
//
// What it does: states something that must be true. If it isn't, the program
// stops right there and prints the condition, the file and the line.
//
// Why it exists: a bad value usually causes a crash somewhere far away from
// where it was actually introduced. An assert turns that into a stop at the
// scene of the crime, with the reason printed.
//
// How it connects: use D1_ASSERT everywhere; use D1_CHECK for the few places
// where being wrong is worse than being slow, because D1_CHECK also runs in
// release builds.

#pragma once

#include "d1/core/log.h"

#include <format>
#include <string_view>

namespace d1::detail {

[[noreturn]] void assert_failed(const char* file, int line, const char* expr,
                                std::string_view message = {});

}  // namespace d1::detail

// Always active, release builds included.
//   D1_CHECK(ptr != nullptr);
//   D1_CHECK(i < count, "index {} past end {}", i, count);
#define D1_CHECK(cond, ...)                                          \
    do {                                                             \
        if (!(cond)) {                                               \
            ::d1::detail::assert_failed(__FILE__, __LINE__, #cond    \
                __VA_OPT__(, ::std::format(__VA_ARGS__)));           \
        }                                                            \
    } while (0)

// Compiled out entirely in release builds.
#ifdef NDEBUG
    #define D1_ASSERT(...) ((void)0)
#else
    #define D1_ASSERT(...) D1_CHECK(__VA_ARGS__)
#endif
