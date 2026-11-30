// tests/test.cpp
//
// What it does: keeps the list of registered tests, runs them, and prints the
// report.
//
// Why it exists as its own file: main() lives next door in main.cpp, so this
// file is only the framework and has nothing to do with being a program.
//
// How it connects: test.h declares what is here; nothing else in the engine
// touches it.

#include "tests/test.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace d1::test {
namespace {

struct TestCase {
    const char* name;
    TestFn      fn;
};

// A function-local static, deliberately, not a plain global. Registration
// objects in other files run their constructors before main() in an order
// nobody controls, so a global vector might not be constructed yet when the
// first one tries to push into it. A function-local static is built the first
// time it is asked for — which is, by definition, early enough.
std::vector<TestCase>& registry() {
    static std::vector<TestCase> cases;
    return cases;
}

struct Failure {
    std::string location;
    std::string expression;
    std::string detail;
};

// Failures are collected rather than printed as they happen, so the runner can
// print the test's name with "ok" or "FAIL" in front of it and the failures
// underneath. Printing as we went would put the test's name after its own
// failures.
std::vector<Failure> g_failures;

long long g_checks = 0;
bool      g_colour = true;

// __FILE__ is an absolute path, because that is what CMake hands the compiler.
// D1_SOURCE_ROOT is the repo root with a trailing separator, so cutting it off
// turns a 60-character path into "tests/core/slot_map_test.cpp".
const char* short_path(const char* file) {
    const size_t root_length = std::strlen(D1_SOURCE_ROOT);
    if (std::strncmp(file, D1_SOURCE_ROOT, root_length) == 0) return file + root_length;
    return file;
}

const char* red()   { return g_colour ? "\033[31m" : ""; }
const char* green() { return g_colour ? "\033[32m" : ""; }
const char* dim()   { return g_colour ? "\033[2m"  : ""; }
const char* off()   { return g_colour ? "\033[0m"  : ""; }

}  // namespace

// The test's own file is not recorded here: every failure already carries the
// file and line of the check that failed, which is the line you actually want.
Registration::Registration(const char* name, TestFn fn) {
    registry().push_back(TestCase{ name, fn });
}

bool within(double a, double b, double tolerance) {
    // <= rather than <, so a tolerance of 0 still means "exactly equal".
    // Every comparison with NaN is false, so a NaN on either side fails here,
    // which is what we want: a NaN is not near anything.
    return std::fabs(a - b) <= tolerance;
}

void record_check() { ++g_checks; }

void report_failure(const char* file, int line, std::string_view expression,
                    std::string_view detail) {
    g_failures.push_back(Failure{ std::format("{}:{}", short_path(file), line),
                                  std::string(expression),
                                  std::string(detail) });
}

int run_all(int argc, char** argv) {
    const char* filter = nullptr;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--no-colour") == 0) {
            g_colour = false;
        } else {
            filter = argv[i];
        }
    }

    std::printf("\nd1 tests\n\n");

    int ran = 0;
    int failed = 0;

    for (const TestCase& test : registry()) {
        if (filter && std::strstr(test.name, filter) == nullptr) continue;
        ++ran;

        g_failures.clear();
        test.fn();

        if (g_failures.empty()) {
            std::printf("  %sok%s    %s\n", green(), off(), test.name);
            continue;
        }

        ++failed;
        std::printf("  %sFAIL%s  %s\n", red(), off(), test.name);
        for (const Failure& failure : g_failures) {
            std::printf("          %s%s%s\n", dim(), failure.location.c_str(), off());
            std::printf("          %s\n", failure.expression.c_str());
            if (!failure.detail.empty())
                std::printf("          %s%s%s\n", dim(), failure.detail.c_str(), off());
        }
    }

    if (ran == 0) {
        // Reporting success here would be a lie: a typo in the filter would
        // look exactly like a clean run.
        std::printf("  %sno tests matched%s%s\n\n", red(), off(),
                    filter ? "" : " — the binary has none registered");
        return 1;
    }

    std::printf("\n  %d %s, %d passed, %s%d failed%s, %lld checks\n\n",
                ran, ran == 1 ? "test" : "tests", ran - failed,
                failed ? red() : "", failed, failed ? off() : "", g_checks);

    // The exit status is the failure count, which makes it usable from a shell.
    // It is clamped because a process exit code is one byte: 256 failures would
    // otherwise come back as 0, and a catastrophic run would report success.
    return failed > 100 ? 100 : failed;
}

}  // namespace d1::test
