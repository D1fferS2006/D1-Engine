// tests/test.h
//
// What it does: lets any file say "here is a test", and gives the runner a
// list of every test in the program without anybody maintaining that list.
//
// Why it exists: a wrong sign in a matrix multiply is invisible. Nothing
// crashes; something just renders sideways three steps later, and by then the
// maths is the last place anyone looks. Tests catch that at the moment it is
// written, which is the only cheap moment.
//
// Why not doctest or Catch2: both are excellent and both were declined. The
// one genuinely clever thing they do is print *both* values from REQUIRE(a==b)
// without being told them, and that trick is built on expression templates —
// the exact kind of abstraction this project bans. CHECK_EQ(a, b) gets the
// same printout by simply taking both values, at the cost of five more
// characters of typing and no cleverness at all.
//
// How it connects: nothing in d1/ includes this. It goes the other way — test
// files include this and the engine, and the runner finds them by itself.
//
// How to write one:
//
//     D1_TEST(stale_handle_is_rejected) {
//         d1::SlotMap<int> map;
//         d1::Handle h = map.insert(7);
//         map.remove(h);
//         CHECK(map.get(h) == nullptr);
//     }
//
// CHECK_* records the failure and carries on, so one run reports every broken
// thing rather than only the first. REQUIRE_* records it and returns from the
// test, for when carrying on would just crash — a null pointer about to be
// dereferenced, or a vector about to be indexed past its end.
//
// Not thread safe, on purpose. Tests run one after another in one thread.

#pragma once

#include <format>
#include <string_view>

namespace d1::test {

using TestFn = void (*)();

// Registering happens in a global object's constructor, which runs before
// main(). That is the whole trick: a test file names no list, the runner
// includes no test file, and yet the runner knows every test in the binary.
struct Registration {
    Registration(const char* name, TestFn fn);
};

// A tolerance that suits float maths. Comparing floats with == is almost
// always wrong — 0.1f + 0.2f is not 0.3f in any binary float format, and a
// matrix multiply accumulates error at every step.
inline constexpr double eps = 1e-5;

// True when a and b differ by no more than tolerance. NaN is near nothing,
// including itself, which is the answer we want.
bool within(double a, double b, double tolerance);

// Called by every CHECK_* and REQUIRE_*, pass or fail, so the summary can say
// how much was actually verified. A test that runs and checks nothing looks
// identical to a passing one without this.
void record_check();

void report_failure(const char* file, int line, std::string_view expression,
                    std::string_view detail);

// Runs everything, prints the report, returns the number of failed tests.
// A single argument that is not a flag filters by substring:
//     ./d1_tests slot_map      only tests with "slot_map" in the name
//     ./d1_tests --no-colour   plain output, for piping to a file
int run_all(int argc, char** argv);

}  // namespace d1::test

// --------------------------------------------------------------------------
// Defining a test.
//
// The two statics are why a test file needs no header of its own and no entry
// anywhere: the declaration lets the registration name the function, the
// registration puts it on the list, and the definition follows the macro.

#define D1_TEST(name)                                              \
    static void d1_test_fn_##name();                               \
    static const ::d1::test::Registration d1_test_reg_##name(      \
        #name, &d1_test_fn_##name);                                \
    static void d1_test_fn_##name()

// --------------------------------------------------------------------------
// The machinery behind CHECK_* and REQUIRE_*. Three internal macros, and the
// only difference between a CHECK and a REQUIRE is what gets pasted into
// `on_fail` — nothing, or `return`.

#define D1_TEST_COND(cond, on_fail)                                     \
    do {                                                                \
        ::d1::test::record_check();                                     \
        if (!(cond)) {                                                  \
            ::d1::test::report_failure(__FILE__, __LINE__, #cond, {});  \
            on_fail;                                                    \
        }                                                               \
    } while (0)

// Both sides are evaluated exactly once, so CHECK_EQ(next(), 3) does not call
// next() twice — once for the test and once for the message.
//
// Held by value, not by reference. A reference here looks cheaper and is a
// trap: CHECK_EQ(make_matrix()[0], x) returns a reference *into* a temporary
// matrix, and binding that to a const& does not keep the matrix alive, so the
// comparison reads freed memory. Copying costs nothing worth having in a test
// and cannot dangle. The cost is that both sides must be copyable — use plain
// CHECK(a == b) for anything that is not.
#define D1_TEST_CMP(a, op, b, on_fail)                                       \
    do {                                                                     \
        ::d1::test::record_check();                                          \
        const auto d1_lhs = (a);                                             \
        const auto d1_rhs = (b);                                             \
        if (!(d1_lhs op d1_rhs)) {                                           \
            ::d1::test::report_failure(                                      \
                __FILE__, __LINE__, #a " " #op " " #b,                       \
                ::std::format("left = {}, right = {}", d1_lhs, d1_rhs));     \
            on_fail;                                                         \
        }                                                                    \
    } while (0)

#define D1_TEST_NEAR(a, b, tol, on_fail)                                     \
    do {                                                                     \
        ::d1::test::record_check();                                          \
        const double d1_lhs = (a);                                           \
        const double d1_rhs = (b);                                           \
        const double d1_tol = (tol);                                         \
        if (!::d1::test::within(d1_lhs, d1_rhs, d1_tol)) {                   \
            ::d1::test::report_failure(                                      \
                __FILE__, __LINE__, #a " ~= " #b,                            \
                ::std::format("left = {}, right = {}, off by {}, allowed {}",\
                              d1_lhs, d1_rhs, d1_lhs - d1_rhs, d1_tol));     \
            on_fail;                                                         \
        }                                                                    \
    } while (0)

// Approximate comparison for types that are not single numbers — vectors,
// quaternions, matrices, transforms. It calls an unqualified nearly_equal(a, b,
// tolerance), which argument-dependent lookup finds in namespace d1 for any
// engine type. Plain floats need a `using namespace d1;` in the test file, or
// just use CHECK_NEAR, which is what it is for.
#define D1_TEST_NEARLY(a, b, tol, on_fail)                                   \
    do {                                                                     \
        ::d1::test::record_check();                                          \
        const auto d1_lhs = (a);                                             \
        const auto d1_rhs = (b);                                             \
        if (!nearly_equal(d1_lhs, d1_rhs, tol)) {                            \
            ::d1::test::report_failure(                                      \
                __FILE__, __LINE__, #a " ~= " #b,                            \
                ::std::format("left = {}, right = {}, tolerance = {}",       \
                              d1_lhs, d1_rhs, tol));                         \
            on_fail;                                                         \
        }                                                                    \
    } while (0)

// --------------------------------------------------------------------------
// What tests actually call.
//
// The comparison macros print both values, so they need both sides to be
// formattable by std::format. Numbers, bools and strings already are; engine
// types get a std::formatter when they arrive. For anything else — a pointer
// against nullptr, say — use plain CHECK(a == b), which prints the expression.

#define CHECK(cond)             D1_TEST_COND(cond, (void)0)
#define CHECK_EQ(a, b)          D1_TEST_CMP(a, ==, b, (void)0)
#define CHECK_NE(a, b)          D1_TEST_CMP(a, !=, b, (void)0)
#define CHECK_LT(a, b)          D1_TEST_CMP(a, <,  b, (void)0)
#define CHECK_LE(a, b)          D1_TEST_CMP(a, <=, b, (void)0)
#define CHECK_GT(a, b)          D1_TEST_CMP(a, >,  b, (void)0)
#define CHECK_GE(a, b)          D1_TEST_CMP(a, >=, b, (void)0)
#define CHECK_NEAR(a, b, tol)   D1_TEST_NEAR(a, b, tol, (void)0)
#define CHECK_NEARLY_EQ(a, b, tol) D1_TEST_NEARLY(a, b, tol, (void)0)

#define REQUIRE(cond)           D1_TEST_COND(cond, return)
#define REQUIRE_EQ(a, b)        D1_TEST_CMP(a, ==, b, return)
#define REQUIRE_NEAR(a, b, tol) D1_TEST_NEAR(a, b, tol, return)
#define REQUIRE_NEARLY_EQ(a, b, tol) D1_TEST_NEARLY(a, b, tol, return)
