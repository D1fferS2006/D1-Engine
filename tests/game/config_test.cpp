// Tests for d1/game/config.h — settings that survive a restart.
//
// The format underneath is tested in save_file_test.cpp and is not re-tested
// here. What is left is the *policy*, which is the only reason this class
// exists separately, and every one of its four rules is a decision that could
// be made the other way:
//
//   - a missing file is a first run, not a failure
//   - one bad line loses that line, not the file
//   - a key this build does not know is kept and written back
//   - reading a setting declares it, so the file documents itself
//
// Each of those gets a test. Nothing here checks that set() then get() returns
// the value.

#include "tests/test.h"

#include "d1/core/file.h"
#include "d1/core/log.h"
#include "d1/game/config.h"

#include <filesystem>
#include <string>

using d1::Vec2;
using d1::game::Config;

namespace {

struct QuietLog {
    d1::LogLevel previous = d1::log_min_level();
    QuietLog() { d1::log_set_min_level(d1::LogLevel::Off); }
    ~QuietLog() { d1::log_set_min_level(previous); }
};

class Sandbox {
public:
    explicit Sandbox(const char* name)
        : root_(std::filesystem::temp_directory_path() / ("d1_config_test_" + std::string(name))) {
        std::filesystem::remove_all(root_);
        std::filesystem::create_directories(root_);
    }
    ~Sandbox() { std::filesystem::remove_all(root_); }

    Sandbox(const Sandbox&)            = delete;
    Sandbox& operator=(const Sandbox&) = delete;

    std::filesystem::path path_of(const char* name) const { return root_ / name; }

private:
    std::filesystem::path root_;
};

}  // namespace

// A first run: the file is not there, nothing is wrong, and every default
// comes back. This is the difference between a config and a save, and getting
// it wrong means a new player sees an error on startup.
D1_TEST(config_treats_a_missing_file_as_a_first_run) {
    Sandbox sandbox("missing");
    Config  cfg = Config::load(sandbox.path_of("settings.txt"));

    CHECK_EQ(cfg.bad_lines(), 0);
    CHECK_EQ(cfg.get_float("audio", "volume", 0.8f), 0.8f);
    CHECK_EQ(cfg.get_bool("window", "fullscreen", false), false);
    CHECK_EQ(cfg.get_int("game", "difficulty", 2), 2LL);
    CHECK_EQ(cfg.get_string("player", "name", "nobody"), std::string("nobody"));
}

// Reading a setting declares it, which is what makes the written file list
// every setting the game has rather than only the ones somebody changed. It is
// also the surprise in this class — a getter that writes — so it is pinned
// down here in both directions: dirty() reports it, and the file shows it.
D1_TEST(config_records_the_default_it_handed_back) {
    Sandbox sandbox("declare");
    Config  cfg = Config::load(sandbox.path_of("settings.txt"));

    CHECK(!cfg.dirty());
    CHECK(!cfg.has("audio", "volume"));

    CHECK_EQ(cfg.get_float("audio", "volume", 0.8f), 0.8f);

    CHECK(cfg.dirty());
    CHECK(cfg.has("audio", "volume"));

    // Asked a second time it is no longer a default — it is what was recorded.
    CHECK_EQ(cfg.get_float("audio", "volume", 0.1f), 0.8f);

    REQUIRE(cfg.save());
    std::optional<std::string> text = d1::read_text_file(sandbox.path_of("settings.txt"));
    REQUIRE(text.has_value());
    CHECK(text->find("[audio]") != std::string::npos);
    CHECK(text->find("volume = 0.8") != std::string::npos);
}

// **Every** getter declares its default, not just the one the test above
// happened to use. Found by a mutation escaping: removing the recording from
// get_bool alone changed nothing any test could see, because the declaring
// rule was only ever checked through get_float. One test walking all five
// beats five tests covering one each.
D1_TEST(config_records_the_default_from_every_kind_of_getter) {
    Config cfg;

    CHECK_EQ(cfg.get_bool("s", "b", true), true);
    CHECK_EQ(cfg.get_int("s", "i", 7), 7LL);
    CHECK_EQ(cfg.get_float("s", "f", 1.5f), 1.5f);
    CHECK_EQ(cfg.get_string("s", "t", "hello"), std::string("hello"));
    CHECK_EQ(cfg.get_vec2("s", "v", Vec2{ 3.0f, 4.0f }).x, 3.0f);

    CHECK(cfg.has("s", "b"));
    CHECK(cfg.has("s", "i"));
    CHECK(cfg.has("s", "f"));
    CHECK(cfg.has("s", "t"));
    CHECK(cfg.has("s", "v"));
    CHECK(cfg.dirty());

    // Each was recorded as the format spells it, so a second read parses what
    // the first one wrote rather than falling back again.
    CHECK_EQ(cfg.get_bool("s", "b", false), true);
    CHECK_EQ(cfg.get_int("s", "i", 0), 7LL);
    CHECK_EQ(cfg.get_float("s", "f", 0.0f), 1.5f);
    CHECK_EQ(cfg.get_string("s", "t", ""), std::string("hello"));
    CHECK_EQ(cfg.get_vec2("s", "v", {}).y, 4.0f);

    // Five keys asked for, five lines recorded — not ten, and not four.
    REQUIRE(cfg.document().find("s") != nullptr);
    CHECK_EQ(cfg.document().find("s")->pairs().size(), std::size_t(5));
}

// A key this build has never heard of survives being loaded and written back.
// Two builds of a game share one file, and the older one must not delete the
// newer one's settings just by being run.
D1_TEST(config_keeps_settings_it_does_not_understand) {
    Sandbox sandbox("unknown");
    const auto path = sandbox.path_of("settings.txt");

    REQUIRE(d1::write_text_file(path,
                                "[audio]\n"
                                "volume = 0.5\n"
                                "reverb_from_a_newer_build = 0.25\n"
                                "[a_whole_section_we_never_ask_about]\n"
                                "k = v\n"));

    Config cfg = Config::load(path);
    CHECK_EQ(cfg.get_float("audio", "volume", 0.8f), 0.5f);
    cfg.set_float("audio", "volume", 0.75f);
    REQUIRE(cfg.save());

    Config again = Config::load(path);
    CHECK_EQ(again.get_float("audio", "volume", 0.0f), 0.75f);
    CHECK_EQ(again.get_float("audio", "reverb_from_a_newer_build", 0.0f), 0.25f);
    CHECK(again.has("a_whole_section_we_never_ask_about", "k"));
    CHECK_EQ(again.get_string("a_whole_section_we_never_ask_about", "k", ""), std::string("v"));
}

// One hand-broken line costs that line and nothing else. A config is edited by
// people, so it will be broken by people; losing every setting over a typo is
// not a defensible answer, and it is the opposite of what a save does.
D1_TEST(config_loses_only_the_line_that_was_broken) {
    QuietLog quiet;
    Sandbox  sandbox("broken");
    const auto path = sandbox.path_of("settings.txt");

    REQUIRE(d1::write_text_file(path,
                                "[audio]\n"
                                "volume = 0.5\n"
                                "this line is nonsense\n"
                                "music = 0.25\n"));

    Config cfg = Config::load(path);
    CHECK_EQ(cfg.bad_lines(), 1);
    CHECK_EQ(cfg.get_float("audio", "volume", 0.0f), 0.5f);
    CHECK_EQ(cfg.get_float("audio", "music", 0.0f), 0.25f);
}

// The two rules above combine into something neither of them says on its own,
// and REFERENCE.md claims it: a config damaged by hand **self-heals**. The
// broken line is skipped on load, and the setting it held is re-declared at
// its default by the first read — so the next save has it back, spelled
// correctly. Found by breaking the example's real config file on purpose;
// written down here because a claim in the prose that no test asserts is
// exactly what check 3 of the REFERENCE rules is for.
D1_TEST(config_heals_a_line_that_was_broken_by_hand) {
    QuietLog quiet;
    Sandbox  sandbox("selfheal");
    const auto path = sandbox.path_of("settings.txt");

    REQUIRE(d1::write_text_file(path,
                                "[game]\n"
                                "boxes 14  <- somebody deleted the equals sign\n"
                                "speed = 2.5\n"));

    {
        Config cfg = Config::load(path);
        CHECK_EQ(cfg.bad_lines(), 1);
        // The undamaged setting is untouched...
        CHECK_EQ(cfg.get_float("game", "speed", 1.0f), 2.5f);
        // ...and the damaged one comes back as its default rather than as
        // nothing at all.
        CHECK_EQ(cfg.get_int("game", "boxes", 14), 14LL);
        CHECK(cfg.dirty());
        REQUIRE(cfg.save());
    }

    // The file is now clean: the nonsense is gone, both settings are there,
    // and nothing is reported as unusable.
    Config healed = Config::load(path);
    CHECK_EQ(healed.bad_lines(), 0);
    CHECK_EQ(healed.get_int("game", "boxes", 99), 14LL);
    CHECK_EQ(healed.get_float("game", "speed", 0.0f), 2.5f);
    CHECK(!healed.dirty());
}

// Setting a value to what it already is does not dirty the config. A game that
// writes its settings only when something changed relies on this, and the
// obvious implementation — always assign, always dirty — gets it wrong.
D1_TEST(config_is_only_dirty_when_something_actually_changed) {
    Config cfg = Config::from_text("[audio]\nvolume = 0.5\n");
    CHECK(!cfg.dirty());

    cfg.set_float("audio", "volume", 0.5f);
    CHECK(!cfg.dirty());

    cfg.set_float("audio", "volume", 0.6f);
    CHECK(cfg.dirty());

    // A key that was already there is replaced rather than added twice, or the
    // file grows by one line every time a slider moves.
    CHECK_EQ(cfg.document().find("audio")->pairs().size(), std::size_t(1));
}

// Everything a config holds survives the trip to disk and back, including the
// string cases that would break a line-based format.
D1_TEST(config_round_trips_every_type_through_a_file) {
    Sandbox sandbox("types");
    const auto path = sandbox.path_of("settings.txt");

    {
        Config cfg = Config::load(path);
        cfg.set_header("d1 settings, written by the test");
        cfg.set_bool("window", "fullscreen", true);
        cfg.set_int("window", "monitor", 2);
        cfg.set_float("audio", "volume", 0.125f);
        cfg.set_vec2("window", "size", Vec2{ 1920.0f, 1080.0f });
        cfg.set_string("player", "name", "  Ada  ");      // edge spaces
        cfg.set_string("player", "motto", "two\nlines");  // a newline
        cfg.set_string("player", "empty", "");
        REQUIRE(cfg.save());
    }

    Config cfg = Config::load(path);
    CHECK_EQ(cfg.bad_lines(), 0);
    CHECK_EQ(cfg.get_bool("window", "fullscreen", false), true);
    CHECK_EQ(cfg.get_int("window", "monitor", 0), 2LL);
    CHECK_EQ(cfg.get_float("audio", "volume", 0.0f), 0.125f);
    CHECK_EQ(cfg.get_vec2("window", "size", {}).x, 1920.0f);
    CHECK_EQ(cfg.get_vec2("window", "size", {}).y, 1080.0f);
    CHECK_EQ(cfg.get_string("player", "name", ""), std::string("  Ada  "));
    CHECK_EQ(cfg.get_string("player", "motto", ""), std::string("two\nlines"));
    CHECK_EQ(cfg.get_string("player", "empty", "fallback"), std::string(""));

    // Nothing was declared by those reads, because all of them were there.
    CHECK(!cfg.dirty());

    std::optional<std::string> text = d1::read_text_file(path);
    REQUIRE(text.has_value());
    CHECK(text->find("# d1 settings, written by the test") != std::string::npos);
}

// save() with nowhere to write is a mistake worth reporting rather than a
// silent no-op, and save_as() is the way to write a config that was never
// loaded from anywhere.
D1_TEST(config_without_a_path_refuses_to_save_and_says_so) {
    QuietLog quiet;
    Sandbox  sandbox("nopath");

    Config cfg = Config::from_text("[audio]\nvolume = 0.5\n");
    CHECK(cfg.path().empty());
    CHECK(!cfg.save());

    CHECK(cfg.save_as(sandbox.path_of("elsewhere.txt")));
    Config back = Config::load(sandbox.path_of("elsewhere.txt"));
    CHECK_EQ(back.get_float("audio", "volume", 0.0f), 0.5f);
}
