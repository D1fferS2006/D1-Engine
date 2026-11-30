// tests/core/console_test.cpp
//
// Registering, parsing, dispatching, history and completion are all plain data,
// so every one of them tests with no window and no ImGui. That was the reason
// for putting them in core/ and leaving only the drawing to platform/.
//
// The parser gets most of the attention here, because it is the part with edge
// cases: quoted arguments, empty arguments, tabs, and a line that is nothing
// but spaces. Each of those is something a person will type by accident within
// a day of the console existing.

#include "d1/core/console.h"
#include "tests/test.h"

#include <string>

using d1::Console;

namespace {

// A command that records what it was handed, so dispatch can be checked rather
// than assumed.
struct Recorder {
    int                      calls = 0;
    std::vector<std::string> argv;
};

void record(void* user, int argc, const char* const* argv) {
    Recorder& r = *static_cast<Recorder*>(user);
    ++r.calls;
    r.argv.clear();
    for (int i = 0; i < argc; ++i) r.argv.push_back(argv[i]);
}

}  // namespace

// ------------------------------------------------------------------ parsing

D1_TEST(a_line_splits_on_whitespace) {
    const std::vector<std::string> parts = Console::split("spawn goblin 3");
    REQUIRE_EQ(parts.size(), size_t(3));
    CHECK_EQ(parts[0], std::string("spawn"));
    CHECK_EQ(parts[1], std::string("goblin"));
    CHECK_EQ(parts[2], std::string("3"));
}

D1_TEST(runs_of_spaces_and_tabs_do_not_make_empty_arguments) {
    const std::vector<std::string> parts = Console::split("  spawn \t\t goblin   ");
    REQUIRE_EQ(parts.size(), size_t(2));
    CHECK_EQ(parts[0], std::string("spawn"));
    CHECK_EQ(parts[1], std::string("goblin"));
}

D1_TEST(a_blank_line_produces_no_arguments) {
    CHECK_EQ(Console::split("").size(), size_t(0));
    CHECK_EQ(Console::split("      ").size(), size_t(0));
    CHECK_EQ(Console::split("\t").size(), size_t(0));
}

D1_TEST(quotes_keep_spaces_inside_one_argument) {
    const std::vector<std::string> parts = Console::split("say \"hello there\" 3");
    REQUIRE_EQ(parts.size(), size_t(3));
    CHECK_EQ(parts[1], std::string("hello there"));
    CHECK_EQ(parts[2], std::string("3"));
}

D1_TEST(an_empty_quoted_argument_still_counts) {
    // "" is a real argument — a handler counting argc must see it, or clearing
    // a string value becomes impossible to type.
    const std::vector<std::string> parts = Console::split("set name \"\"");
    REQUIRE_EQ(parts.size(), size_t(3));
    CHECK_EQ(parts[2], std::string(""));
}

D1_TEST(an_unclosed_quote_takes_the_rest_of_the_line) {
    // Rather than dropping it. Someone will forget the closing quote, and
    // losing their argument silently is worse than taking it literally.
    const std::vector<std::string> parts = Console::split("say \"hello there");
    REQUIRE_EQ(parts.size(), size_t(2));
    CHECK_EQ(parts[1], std::string("hello there"));
}

// --------------------------------------------------------------- dispatching

D1_TEST(running_a_command_calls_it_with_its_own_name_first) {
    Console  console;
    Recorder recorder;
    console.add_command("spawn", "spawn <name> [count]", &record, &recorder);

    CHECK(console.run("spawn goblin 3"));
    REQUIRE_EQ(recorder.calls, 1);
    REQUIRE_EQ(recorder.argv.size(), size_t(3));
    // argv[0] is the command, as in main() — so one handler shared by two names
    // can tell which it was called as.
    CHECK_EQ(recorder.argv[0], std::string("spawn"));
    CHECK_EQ(recorder.argv[1], std::string("goblin"));
}

D1_TEST(command_names_ignore_case) {
    Console  console;
    Recorder recorder;
    console.add_command("Spawn", "", &record, &recorder);

    CHECK(console.run("SPAWN x"));
    CHECK(console.run("spawn x"));
    CHECK_EQ(recorder.calls, 2);
}

D1_TEST(an_unknown_command_says_so_rather_than_failing_silently) {
    Console console;
    const size_t before = console.lines().size();

    CHECK(!console.run("teleprot 3 4"));   // a typo, which is the normal case

    CHECK_GT(console.lines().size(), before);
    const std::string last(console.lines().back());
    CHECK(last.find("unknown command") != std::string::npos);
    CHECK(last.find("teleprot") != std::string::npos);
}

D1_TEST(a_blank_line_is_not_an_error) {
    Console console;
    CHECK(console.run(""));
    CHECK(console.run("   "));
    CHECK_EQ(console.history().size(), size_t(0));   // and is not remembered
}

D1_TEST(registering_a_name_twice_replaces_it) {
    Console  console;
    Recorder first, second;
    console.add_command("go", "", &record, &first);
    console.add_command("go", "", &record, &second);

    console.run("go");
    CHECK_EQ(first.calls, 0);
    CHECK_EQ(second.calls, 1);
}

D1_TEST(a_command_can_be_removed) {
    Console  console;
    Recorder recorder;
    console.add_command("go", "", &record, &recorder);
    CHECK(console.run("go"));

    CHECK(console.remove_command("go"));
    CHECK(!console.run("go"));
    CHECK(!console.remove_command("go"));   // and removing it twice is not a crash
    CHECK_EQ(recorder.calls, 1);
}

D1_TEST(help_is_there_from_the_start) {
    // A console whose commands cannot be listed is one you have to read the
    // source to use.
    Console console;
    CHECK_EQ(console.commands().size(), size_t(2));   // help and clear
    CHECK(console.run("help"));
    CHECK_GT(console.lines().size(), size_t(1));

    console.clear();
    CHECK_EQ(console.lines().size(), size_t(0));
}

// -------------------------------------------------------------- the output

D1_TEST(the_output_is_capped_so_a_loop_cannot_eat_memory) {
    Console console;
    for (size_t i = 0; i < Console::max_output_lines * 2; ++i) console.print("spam");

    CHECK_EQ(console.lines().size(), Console::max_output_lines);
    // The newest are what survive — the oldest scroll away, as in any terminal.
    CHECK_EQ(std::string(console.lines().back()), std::string("spam"));
}

// -------------------------------------------------------------- the history

D1_TEST(history_records_what_was_run_and_not_repeats) {
    Console console;
    console.run("help");
    console.run("help");     // the same line twice in a row
    console.run("clear");

    REQUIRE_EQ(console.history().size(), size_t(2));
    CHECK_EQ(std::string(console.history()[0]), std::string("help"));
    CHECK_EQ(std::string(console.history()[1]), std::string("clear"));
}

D1_TEST(walking_back_through_history_and_out_the_other_side) {
    Console console;
    console.run("help");
    console.run("clear");

    // Up goes to the newest first, which is what every shell does.
    CHECK_EQ(std::string(console.recall(-1)), std::string("clear"));
    CHECK_EQ(std::string(console.recall(-1)), std::string("help"));
    CHECK_EQ(std::string(console.recall(-1)), std::string("help"));   // stops at the oldest

    CHECK_EQ(std::string(console.recall(1)), std::string("clear"));
    // Walking forward past the newest gives a blank line back, rather than
    // sticking on the last command — which is how you get out of the history.
    CHECK_EQ(std::string(console.recall(1)), std::string(""));
}

D1_TEST(running_a_command_puts_you_back_at_the_end_of_the_history) {
    Console console;
    console.run("help");
    console.run("clear");
    console.recall(-1);
    console.recall(-1);      // now somewhere in the middle

    console.run("help");     // typing something resets where you are
    CHECK_EQ(std::string(console.recall(-1)), std::string("help"));
}

D1_TEST(history_is_capped_too) {
    Console console;
    console.add_command("x", "", [](void*, int, const char* const*) {}, nullptr);
    for (size_t i = 0; i < Console::max_history + 10; ++i) {
        console.run("x " + std::to_string(i));
    }
    CHECK_EQ(console.history().size(), Console::max_history);
}

// ------------------------------------------------------------- completion

D1_TEST(tab_completes_to_the_longest_shared_prefix) {
    Console console;
    console.add_command("spawn", "", &record, nullptr);
    console.add_command("spawn_many", "", &record, nullptr);
    console.add_command("speed", "", &record, nullptr);

    // sp -> spe? No: spawn, spawn_many and speed share only "sp".
    CHECK_EQ(console.complete("sp"), std::string("sp"));
    // spa -> both spawn commands share "spawn".
    CHECK_EQ(console.complete("spa"), std::string("spawn"));
    // A unique prefix completes the whole thing.
    CHECK_EQ(console.complete("spe"), std::string("speed"));
}

D1_TEST(completing_something_that_matches_nothing_changes_nothing) {
    Console console;
    CHECK_EQ(console.complete("zzz"), std::string("zzz"));
    CHECK_EQ(console.complete(""), std::string(""));
}
