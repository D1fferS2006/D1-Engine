// tests/gfx/shader_log_test.cpp
//
// Turning a driver's shader log into a compiler-style error is the one part of
// loading a shader that has a right answer, so it is the one part tested. No
// OpenGL context is needed: annotate_shader_log is pure string work.
//
// The Mesa cases below are not invented. They are the exact text this machine's
// driver produced (Mesa 26.1.8, Zink on NVK) when assets/shaders/flat.frag was
// broken on purpose, captured before these tests were written. The NVIDIA and
// AMD cases are the documented shapes of those vendors' logs, which is the best
// available until the engine is built on that hardware.

#include "d1/gfx/shader.h"
#include "tests/test.h"

#include <string>

namespace {

// Line 3 is the one the error cases point at.
const std::string source =
    "#version 460 core\n"
    "void main() {\n"
    "    frag_colour = vec4(colour 1.0);\n"
    "}\n";

bool contains(const std::string& haystack, std::string_view needle) {
    return haystack.find(needle) != std::string::npos;
}

}  // namespace

D1_TEST(shader_log_mesa_error_names_the_file_and_line) {
    // Captured verbatim from Mesa 26.1.8.
    const std::string log =
        "0:3(27): error: syntax error, unexpected FLOATCONSTANT, expecting ')' or ','\n";

    const std::string out = d1::gfx::annotate_shader_log(log, "shaders/flat.frag", source);

    CHECK(contains(out, "shaders/flat.frag:3: error: syntax error, unexpected FLOATCONSTANT"));

    // The source line is quoted back, numbered.
    CHECK(contains(out, "3 | frag_colour = vec4(colour 1.0);"));

    // The "0:3(27)" location has been consumed, not left in the message.
    CHECK(!contains(out, "0:3(27)"));
}

D1_TEST(shader_log_nvidia_form_is_understood) {
    // NVIDIA writes the line in brackets and gives no column.
    const std::string log = "0(3) : error C1035: assignment of incompatible types\n";

    const std::string out = d1::gfx::annotate_shader_log(log, "shaders/flat.frag", source);

    CHECK(contains(out, "shaders/flat.frag:3: error C1035: assignment of incompatible types"));
    CHECK(contains(out, "3 | frag_colour = vec4(colour 1.0);"));
}

D1_TEST(shader_log_amd_form_keeps_its_severity) {
    // AMD puts a severity in front of the location. Dropping it would lose the
    // only part of the line that says whether this stopped the compile.
    const std::string log = "ERROR: 0:3: 'colour' : undeclared identifier\n";

    const std::string out = d1::gfx::annotate_shader_log(log, "shaders/flat.frag", source);

    CHECK(contains(out, "shaders/flat.frag:3: ERROR: 'colour' : undeclared identifier"));
}

D1_TEST(shader_log_unrecognised_lines_survive_untouched) {
    // A summary line, and a line from no vendor seen here. Both must come out
    // the other side rather than being dropped or mangled.
    const std::string log = "3 errors generated.\nsomething nobody has parsed before\n";

    const std::string out = d1::gfx::annotate_shader_log(log, "shaders/flat.frag", source);

    CHECK(contains(out, "3 errors generated."));
    CHECK(contains(out, "something nobody has parsed before"));
    CHECK(!contains(out, "shaders/flat.frag:"));
}

D1_TEST(shader_log_reports_every_error_not_just_the_first) {
    const std::string log =
        "0:2(5): error: first problem\n"
        "0:3(9): error: second problem\n";

    const std::string out = d1::gfx::annotate_shader_log(log, "shaders/flat.frag", source);

    CHECK(contains(out, "shaders/flat.frag:2: error: first problem"));
    CHECK(contains(out, "shaders/flat.frag:3: error: second problem"));
    CHECK(contains(out, "2 | void main() {"));
    CHECK(contains(out, "3 | frag_colour = vec4(colour 1.0);"));
}

D1_TEST(shader_log_line_past_the_end_still_reports_the_message) {
    // A #line directive or a driver quirk can name a line that is not there.
    // The message is the valuable part and must not be lost with the excerpt.
    const std::string log = "0:99(1): error: off the end of the file\n";

    const std::string out = d1::gfx::annotate_shader_log(log, "shaders/flat.frag", source);

    CHECK(contains(out, "shaders/flat.frag:99: error: off the end of the file"));
    CHECK(!contains(out, "99 |"));
}

D1_TEST(shader_log_empty_in_empty_out) {
    CHECK_EQ(d1::gfx::annotate_shader_log("", "shaders/flat.frag", source), std::string());
    CHECK_EQ(d1::gfx::annotate_shader_log("\n\n  \n", "shaders/flat.frag", source), std::string());
}

D1_TEST(shader_log_has_no_trailing_newline) {
    // It goes straight into a log_error("...:\n{}") — a trailing newline there
    // prints as a blank line after every shader error.
    const std::string out =
        d1::gfx::annotate_shader_log("0:3(1): error: something\n", "shaders/flat.frag", source);

    REQUIRE(!out.empty());
    CHECK(out.back() != '\n');
}
