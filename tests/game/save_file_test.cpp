// Tests for d1/game/save_file.h — the named text format under saves and
// config.
//
// What is tested here, and why these and not others. The format is a parser, so
// it is squarely in "test what has a right answer and what a picture cannot
// check". Three things get the weight:
//
//   1. **The numbers the measurement decided.** Step 20b chose text because a
//      float survives it exactly, and chose named-over-positional because a
//      save outlives the game's field list. Both claims are asserted here, so a
//      later change cannot quietly undo a decision that was expensive to reach.
//   2. **Every guard and seam.** The malformed value, the missing key, the
//      unterminated section, the empty key, the value that is *almost* a
//      number, the last line without a newline, the \r from Windows.
//   3. **Round trips as properties**, over generated input rather than a
//      handful of examples — a quoting rule is exactly the kind of thing that
//      is right for every case somebody thought of and wrong for the one they
//      did not.
//
// Deliberately not tested: that set() followed by get() returns the value, on
// its own, for each of six types. That is a test of the compiler.

#include "tests/test.h"

#include "d1/core/file.h"
#include "d1/core/log.h"
#include "d1/game/save_file.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <limits>
#include <random>
#include <string>
#include <vector>

using d1::Vec2;
using d1::Vec3;
using d1::game::SaveFile;
using d1::game::SaveWriter;
using d1::game::Section;
using d1::game::quote_value;
using d1::game::unquote_value;

namespace {

struct QuietLog {
    d1::LogLevel previous = d1::log_min_level();
    QuietLog() { d1::log_set_min_level(d1::LogLevel::Off); }
    ~QuietLog() { d1::log_set_min_level(previous); }
};

// A directory of its own per test, so one failing test cannot leave the next
// one reading yesterday's file.
class Sandbox {
public:
    explicit Sandbox(const char* name)
        : root_(std::filesystem::temp_directory_path() / ("d1_save_test_" + std::string(name))) {
        std::filesystem::remove_all(root_);
        std::filesystem::create_directories(root_);
    }
    ~Sandbox() { std::filesystem::remove_all(root_); }

    Sandbox(const Sandbox&)            = delete;
    Sandbox& operator=(const Sandbox&) = delete;

    std::filesystem::path path_of(const char* name) const { return root_ / name; }
    const std::filesystem::path& root() const { return root_; }

private:
    std::filesystem::path root_;
};

// Writes one key, reads it straight back. The shortest path through the whole
// format, used by the round-trip properties below.
template <typename T>
std::string round_trip_text(T value) {
    SaveWriter w;
    w.begin("s");
    w.set("k", value);
    return w.text();
}

float read_back_float(float value) {
    std::string             text = round_trip_text(value);
    std::optional<SaveFile> file = SaveFile::from_text(text);
    if (!file) return std::numeric_limits<float>::quiet_NaN();
    const Section* s = file->find("s");
    if (!s) return std::numeric_limits<float>::quiet_NaN();
    return s->get_float("k", -12345.0f);
}

}  // namespace

// ------------------------------------------------- the measured decisions

// The claim that chose text over binary: a float written by this format and
// read back is the *identical* float, not a close one. The probe ran
// 2,000,000 values; this runs 200,000 of each population, which is the same
// statement at a price the suite can pay every run.
D1_TEST(save_file_round_trips_every_float_exactly) {
    std::mt19937                                 rng(20250919);
    std::uniform_int_distribution<std::uint32_t> any_bits(0, 0xFFFFFFFFu);
    std::uniform_real_distribution<float>        world(-100000.0f, 100000.0f);

    int wrong_bits = 0;
    for (int i = 0; i < 200000; ++i) {
        std::uint32_t b = any_bits(rng);
        float         f;
        std::memcpy(&f, &b, sizeof f);
        if (std::isnan(f)) continue;   // compared separately below
        if (read_back_float(f) != f) ++wrong_bits;
    }
    CHECK_EQ(wrong_bits, 0);

    int wrong_world = 0;
    for (int i = 0; i < 200000; ++i) {
        float f = world(rng);
        if (read_back_float(f) != f) ++wrong_world;
    }
    CHECK_EQ(wrong_world, 0);
}

// The values that are not ordinary numbers, which is where a format usually
// loses one. -0 matters because a velocity of -0 and one of +0 are different
// bit patterns and a sign that flips on reload is a bug nobody can find.
D1_TEST(save_file_round_trips_the_awkward_floats) {
    const float zero      = 0.0f;
    const float minus_zero = -0.0f;
    CHECK_EQ(read_back_float(zero), 0.0f);
    CHECK(!std::signbit(read_back_float(zero)));
    CHECK_EQ(read_back_float(minus_zero), 0.0f);
    CHECK(std::signbit(read_back_float(minus_zero)));

    CHECK(std::isinf(read_back_float(std::numeric_limits<float>::infinity())));
    CHECK(read_back_float(std::numeric_limits<float>::infinity()) > 0.0f);
    CHECK(std::isinf(read_back_float(-std::numeric_limits<float>::infinity())));
    CHECK(read_back_float(-std::numeric_limits<float>::infinity()) < 0.0f);
    CHECK(std::isnan(read_back_float(std::numeric_limits<float>::quiet_NaN())));

    CHECK_EQ(read_back_float(std::numeric_limits<float>::denorm_min()),
             std::numeric_limits<float>::denorm_min());
    CHECK_EQ(read_back_float(std::numeric_limits<float>::min()),
             std::numeric_limits<float>::min());
    CHECK_EQ(read_back_float(std::numeric_limits<float>::max()),
             std::numeric_limits<float>::max());
}

// The claim that chose named over positional. A file written before a field
// existed must still load, with the new field taking its default and every old
// one exact — and the order the fields were written in must not matter. This
// is the whole argument for the format's shape.
D1_TEST(save_file_survives_the_games_fields_changing) {
    // Written by an older build: no "shield" key, and the keys in an order
    // nothing promised.
    const char* older =
        "[player]\n"
        "health = 42.5\n"
        "position = 1.5 -2.25\n"
        "name = Ada\n";

    std::optional<SaveFile> file = SaveFile::from_text(older);
    REQUIRE(file.has_value());
    const Section* p = file->find("player");
    REQUIRE(p != nullptr);

    CHECK_EQ(p->get_float("health", 0.0f), 42.5f);
    CHECK_EQ(p->get_vec2("position", {}).x, 1.5f);
    CHECK_EQ(p->get_vec2("position", {}).y, -2.25f);
    CHECK_EQ(p->get_string("name", ""), std::string("Ada"));

    // The field this build added since. Absent, so the default stands, and
    // absent is silent — it is the normal case, not a damaged file.
    CHECK_EQ(p->get_float("shield", 100.0f), 100.0f);
    CHECK(!p->has("shield"));

    // The same keys written in a different order read identically.
    const char* shuffled =
        "[player]\n"
        "name = Ada\n"
        "position = 1.5 -2.25\n"
        "health = 42.5\n";
    std::optional<SaveFile> other = SaveFile::from_text(shuffled);
    REQUIRE(other.has_value());
    const Section* q = other->find("player");
    REQUIRE(q != nullptr);
    CHECK_EQ(q->get_float("health", 0.0f), 42.5f);
    CHECK_EQ(q->get_string("name", ""), std::string("Ada"));
}

// ------------------------------------------------------------- the quoting

// The quoting rule as a property rather than as examples: whatever goes in
// comes back, for strings built out of exactly the characters that break a
// line-based format.
D1_TEST(save_file_round_trips_any_string) {
    std::mt19937 rng(4242);
    // The alphabet is deliberately nasty: quotes, backslashes, newlines,
    // carriage returns, tabs, spaces, '=' and '[' and '#', which are the
    // format's own punctuation.
    const std::string alphabet = "ab \t\n\r\"\\=[]#;0.-+";
    std::uniform_int_distribution<int> len(0, 12);
    std::uniform_int_distribution<std::size_t> pick(0, alphabet.size() - 1);

    int wrong = 0;
    for (int i = 0; i < 20000; ++i) {
        std::string value;
        int         n = len(rng);
        for (int c = 0; c < n; ++c) value.push_back(alphabet[pick(rng)]);

        if (unquote_value(quote_value(value)) != value) ++wrong;

        // ...and through a whole file, which is the path that actually
        // matters: a value containing a newline must not become two lines.
        SaveWriter w;
        w.begin("s");
        w.set("k", value);
        std::optional<SaveFile> file = SaveFile::from_text(w.text());
        if (!file) { ++wrong; continue; }
        const Section* s = file->find("s");
        if (!s || s->get_string("k", "<missing>") != value) ++wrong;
    }
    CHECK_EQ(wrong, 0);
}

// A value is left bare whenever bare survives, because the file is meant to be
// opened by a person. This is the readability half of the rule, and it is what
// a mutation making quote_value() quote everything would break.
D1_TEST(save_file_leaves_ordinary_values_unquoted) {
    CHECK_EQ(quote_value("Ada"), std::string("Ada"));
    CHECK_EQ(quote_value("a b c"), std::string("a b c"));
    CHECK_EQ(quote_value("1.5"), std::string("1.5"));
    CHECK_EQ(quote_value("he said \"hi\""), std::string("he said \"hi\""));
    CHECK_EQ(quote_value("C:\\games"), std::string("C:\\games"));

    // ...and quotes exactly the five things that do not survive bare.
    CHECK_EQ(quote_value(""), std::string("\"\""));
    CHECK_EQ(quote_value(" leading"), std::string("\" leading\""));
    CHECK_EQ(quote_value("trailing "), std::string("\"trailing \""));
    CHECK_EQ(quote_value("two\nlines"), std::string("\"two\\nlines\""));
    CHECK_EQ(quote_value("\"quoted\""), std::string("\"\\\"quoted\\\"\""));
}

// An escape the format does not define keeps both of its characters. The
// alternative — dropping the backslash — loses data out of a file silently,
// which is the one thing a save format must never do.
D1_TEST(save_file_keeps_an_escape_it_does_not_know) {
    CHECK_EQ(unquote_value("\"a\\qb\""), std::string("a\\qb"));
    // A backslash at the very end of a quoted value has nothing after it.
    CHECK_EQ(unquote_value("\"ab\\\""), std::string("ab\\"));
}

// A hand-written file can contain a value the writer would never produce, and
// a single quote character is the one that lands exactly on the unquoting
// rule's length check. Found by a mutation escaping: the round-trip property
// above only ever feeds unquote_value what quote_value wrote, so no test in
// the suite had ever handed it a lone quote.
D1_TEST(save_file_unquotes_what_a_person_typed_by_hand) {
    // One quote. Not a quoted value -- a value that is a quote.
    CHECK_EQ(unquote_value("\""), std::string("\""));
    // Two is an empty quoted value, which is the shortest thing that is one.
    CHECK_EQ(unquote_value("\"\""), std::string(""));
    // Opened and not closed, and closed and not opened: neither is quoted.
    CHECK_EQ(unquote_value("\"unfinished"), std::string("\"unfinished"));
    CHECK_EQ(unquote_value("unopened\""), std::string("unopened\""));

    // ...and through a whole file, which is how it would actually arrive.
    std::optional<SaveFile> file = SaveFile::from_text("[s]\nk = \"\nj = \"\"\n");
    REQUIRE(file.has_value());
    REQUIRE(file->find("s") != nullptr);
    CHECK_EQ(file->find("s")->get_string("k", "<fallback>"), std::string("\""));
    CHECK_EQ(file->find("s")->get_string("j", "<fallback>"), std::string(""));
}

// -------------------------------------------------------------- the parser

D1_TEST(save_file_reads_sections_comments_and_repeats) {
    const char* text =
        "# a comment, ignored\n"
        "version = 3\n"                 // before any section: the preamble
        "\n"
        "[window]\n"
        "  size = 1280 720  \n"          // whitespace around everything
        "fullscreen = false\n"
        "\n"
        "[enemy]\n"
        "at = 1 2\n"
        "[enemy]\n"
        "at = 3 4\n";

    std::optional<SaveFile> file = SaveFile::from_text(text);
    REQUIRE(file.has_value());

    CHECK_EQ(file->preamble().get_int("version", 0), 3LL);
    CHECK_EQ(file->section_count(), std::size_t(3));
    CHECK_EQ(file->count("enemy"), std::size_t(2));
    CHECK_EQ(file->count("nothing"), std::size_t(0));

    const Section* w = file->find("window");
    REQUIRE(w != nullptr);
    CHECK_EQ(w->get_vec2("size", {}).x, 1280.0f);
    CHECK_EQ(w->get_bool("fullscreen", true), false);

    // find() gives the first; the walk gives both, in file order.
    std::vector<float> xs;
    for (const Section& s : file->sections())
        if (s.name() == "enemy") xs.push_back(s.get_vec2("at", {}).x);
    REQUIRE_EQ(xs.size(), std::size_t(2));
    CHECK_EQ(xs[0], 1.0f);
    CHECK_EQ(xs[1], 3.0f);
}

// The seams of a line-based reader: the last line with no newline after it,
// Windows line endings, an empty file, a value containing the separator.
D1_TEST(save_file_handles_the_line_seams) {
    // No trailing newline — the loop's exit condition, and the most common way
    // a hand-written parser loses the last record.
    std::optional<SaveFile> no_newline = SaveFile::from_text("[s]\nk = 7");
    REQUIRE(no_newline.has_value());
    REQUIRE(no_newline->find("s") != nullptr);
    CHECK_EQ(no_newline->find("s")->get_int("k", 0), 7LL);

    // CRLF, which is what the same file looks like after a round trip through
    // a Windows editor.
    std::optional<SaveFile> crlf = SaveFile::from_text("[s]\r\nk = 7\r\nname = Ada\r\n");
    REQUIRE(crlf.has_value());
    REQUIRE(crlf->find("s") != nullptr);
    CHECK_EQ(crlf->find("s")->get_int("k", 0), 7LL);
    CHECK_EQ(crlf->find("s")->get_string("name", ""), std::string("Ada"));

    // Empty, and nothing but blank lines and comments.
    std::optional<SaveFile> empty = SaveFile::from_text("");
    REQUIRE(empty.has_value());
    CHECK_EQ(empty->section_count(), std::size_t(0));
    std::optional<SaveFile> blanks = SaveFile::from_text("\n\n# hello\n   \n");
    REQUIRE(blanks.has_value());
    CHECK_EQ(blanks->section_count(), std::size_t(0));

    // The first '=' separates; the rest belongs to the value.
    std::optional<SaveFile> eq = SaveFile::from_text("[s]\nformula = a = b = c\n");
    REQUIRE(eq.has_value());
    REQUIRE(eq->find("s") != nullptr);
    CHECK_EQ(eq->find("s")->get_string("formula", ""), std::string("a = b = c"));

    // '#' starts a comment at the start of a line only, so a value may contain
    // one without being quoted.
    std::optional<SaveFile> hash = SaveFile::from_text("[s]\ncolour = red#5\n");
    REQUIRE(hash.has_value());
    REQUIRE(hash->find("s") != nullptr);
    CHECK_EQ(hash->find("s")->get_string("colour", ""), std::string("red#5"));
}

// A key written twice: the line further down wins, which is what a person
// editing a file by appending to it expects.
D1_TEST(save_file_lets_the_last_spelling_of_a_key_win) {
    std::optional<SaveFile> file = SaveFile::from_text("[s]\nk = 1\nk = 2\nk = 3\n");
    REQUIRE(file.has_value());
    REQUIRE(file->find("s") != nullptr);
    CHECK_EQ(file->find("s")->get_int("k", 0), 3LL);
    // All three lines are still there for a config writing itself back.
    CHECK_EQ(file->find("s")->pairs().size(), std::size_t(3));
}

// ------------------------------------------------------------- the guards

// Strict refuses the whole file, because half a loaded world is worse than a
// refused one. Each of the three unusable shapes of line is checked.
D1_TEST(save_file_strict_refuses_a_broken_line) {
    QuietLog quiet;
    CHECK(!SaveFile::from_text("[s]\nk = 1\n[unterminated\n").has_value());
    CHECK(!SaveFile::from_text("[s]\nthis line has no equals sign\n").has_value());
    CHECK(!SaveFile::from_text("[s]\n = 5\n").has_value());
    CHECK(!SaveFile::from_text("[s]\n   = 5\n").has_value());
}

// Lenient keeps everything that made sense and counts what it dropped, which
// is the config policy. The good keys on both sides of the damage survive.
D1_TEST(save_file_lenient_skips_a_broken_line_and_counts_it) {
    QuietLog quiet;
    SaveFile file = SaveFile::from_text_lenient(
        "[s]\n"
        "before = 1\n"
        "nonsense line\n"
        "after = 2\n"
        "[unterminated\n"
        "still_in_s = 3\n");

    CHECK_EQ(file.bad_lines(), 2);
    REQUIRE(file.find("s") != nullptr);
    CHECK_EQ(file.find("s")->get_int("before", 0), 1LL);
    CHECK_EQ(file.find("s")->get_int("after", 0), 2LL);
    // The unterminated header was skipped, so what followed stayed in [s]
    // rather than vanishing into a section that was never opened.
    CHECK_EQ(file.find("s")->get_int("still_in_s", 0), 3LL);

    // A clean file reports nothing dropped, through either door.
    CHECK_EQ(SaveFile::from_text_lenient("[s]\nk = 1\n").bad_lines(), 0);
    std::optional<SaveFile> strict = SaveFile::from_text("[s]\nk = 1\n");
    REQUIRE(strict.has_value());
    CHECK_EQ(strict->bad_lines(), 0);
}

// A value that is present and does not parse is a damaged file, not a missing
// key: it falls back, and it is not silent. The separate half of that rule —
// that a *missing* key is silent — is what the schema-change test above
// covers.
D1_TEST(save_file_falls_back_on_a_value_that_does_not_parse) {
    QuietLog quiet;
    std::optional<SaveFile> file = SaveFile::from_text(
        "[s]\n"
        "number = twelve\n"
        "flag = maybe\n"
        "pair = 1 2 3\n"
        "triple = 1 2\n"
        "whole = 1.5x\n"
        "empty =\n");
    REQUIRE(file.has_value());
    const Section* s = file->find("s");
    REQUIRE(s != nullptr);

    CHECK_EQ(s->get_float("number", -1.0f), -1.0f);
    CHECK_EQ(s->get_int("number", -1), -1LL);
    CHECK_EQ(s->get_bool("flag", true), true);
    CHECK_EQ(s->get_bool("flag", false), false);

    // Too many components and too few are both wrong, not "take the first two".
    CHECK_EQ(s->get_vec2("pair", Vec2{ 9.0f, 9.0f }).x, 9.0f);
    CHECK_EQ(s->get_vec3("triple", Vec3{ 9.0f, 9.0f, 9.0f }).x, 9.0f);

    // A number followed by anything is not a number. Without this, a typo in a
    // hand-edited config silently becomes a value.
    CHECK_EQ(s->get_float("whole", -1.0f), -1.0f);

    // Present but empty is present, and does not parse as a number.
    CHECK(s->has("empty"));
    CHECK_EQ(s->get_float("empty", -1.0f), -1.0f);
    CHECK_EQ(s->get_string("empty", "fallback"), std::string(""));
}

// Both spellings of a bool, because a person hand-editing a config writes 1
// about as often as true.
D1_TEST(save_file_reads_both_spellings_of_a_bool) {
    std::optional<SaveFile> file =
        SaveFile::from_text("[s]\na = true\nb = false\nc = 1\nd = 0\n");
    REQUIRE(file.has_value());
    const Section* s = file->find("s");
    REQUIRE(s != nullptr);
    CHECK_EQ(s->get_bool("a", false), true);
    CHECK_EQ(s->get_bool("b", true), false);
    CHECK_EQ(s->get_bool("c", false), true);
    CHECK_EQ(s->get_bool("d", true), false);
}

// A section name may be empty or odd, and a lookup for something that is not
// there answers rather than crashing.
D1_TEST(save_file_answers_for_things_that_are_not_there) {
    std::optional<SaveFile> file = SaveFile::from_text("[]\nk = 1\n[s]\n");
    REQUIRE(file.has_value());
    CHECK(file->find("nothing") == nullptr);
    CHECK_EQ(file->count("nothing"), std::size_t(0));

    // A section with a header and no keys is a section.
    const Section* s = file->find("s");
    REQUIRE(s != nullptr);
    CHECK_EQ(s->pairs().size(), std::size_t(0));
    CHECK_EQ(s->get_float("anything", 5.0f), 5.0f);
    CHECK(!s->has("anything"));

    // An empty header is its own section, not the preamble.
    const Section* unnamed = file->find("");
    REQUIRE(unnamed != nullptr);
    CHECK_EQ(unnamed->get_int("k", 0), 1LL);
    CHECK_EQ(file->preamble().pairs().size(), std::size_t(0));
}

// ---------------------------------------------------------------- writing

D1_TEST(save_file_writes_what_it_reads_back) {
    SaveWriter w;
    w.comment("a save file");
    w.begin("player");
    w.set("position", Vec2{ 1.5f, -2.5f });
    w.set("facing", Vec3{ 0.0f, 1.0f, 0.0f });
    w.set("health", 42.5f);
    w.set("lives", 3);
    w.set("seed", 9007199254740993LL);   // past what a double holds exactly
    w.set("alive", true);
    w.set("name", "Ada Lovelace");
    w.blank();
    w.begin("enemy");
    w.set("at", Vec2{ 10.0f, 20.0f });
    w.begin("enemy");
    w.set("at", Vec2{ 30.0f, 40.0f });

    std::optional<SaveFile> file = SaveFile::from_text(w.text());
    REQUIRE(file.has_value());
    const Section* p = file->find("player");
    REQUIRE(p != nullptr);

    CHECK_EQ(p->get_vec2("position", {}).x, 1.5f);
    CHECK_EQ(p->get_vec2("position", {}).y, -2.5f);
    CHECK_EQ(p->get_vec3("facing", {}).y, 1.0f);
    CHECK_EQ(p->get_float("health", 0.0f), 42.5f);
    CHECK_EQ(p->get_int("lives", 0), 3LL);
    CHECK_EQ(p->get_int("seed", 0), 9007199254740993LL);
    CHECK_EQ(p->get_bool("alive", false), true);
    CHECK_EQ(p->get_string("name", ""), std::string("Ada Lovelace"));
    CHECK_EQ(file->count("enemy"), std::size_t(2));

    // The comment is for the person reading the file and is not a key.
    CHECK(w.text().find("# a save file") != std::string::npos);
}

// ------------------------------------------------------- reading and writing

D1_TEST(save_file_writes_and_reads_a_real_file) {
    Sandbox sandbox("roundtrip");

    SaveWriter w;
    w.begin("player");
    w.set("health", 12.25f);
    REQUIRE(w.write(sandbox.path_of("game.d1save")));

    std::optional<SaveFile> file = SaveFile::from_file(sandbox.path_of("game.d1save"));
    REQUIRE(file.has_value());
    REQUIRE(file->find("player") != nullptr);
    CHECK_EQ(file->find("player")->get_float("health", 0.0f), 12.25f);

    // The temporary the atomic write used must not be left behind.
    CHECK(!std::filesystem::exists(sandbox.path_of("game.d1save.tmp")));

    // A file that is not there is a failure the caller can see, not an empty
    // save that silently loads nothing.
    QuietLog quiet;
    CHECK(!SaveFile::from_file(sandbox.path_of("no_such_file")).has_value());
}

// The point of the atomic write: the file at the path is never half of each.
// Writing a second time over the first leaves the *whole* second one, and a
// write that cannot happen at all leaves the first one untouched rather than
// truncated.
D1_TEST(save_file_write_replaces_a_file_whole_or_not_at_all) {
    Sandbox     sandbox("atomic");
    const auto  path = sandbox.path_of("settings.txt");

    SaveWriter first;
    first.begin("a");
    first.set("k", 1);
    REQUIRE(first.write(path));

    SaveWriter second;
    second.begin("b");
    second.set("k", 2);
    REQUIRE(second.write(path));

    std::optional<std::string> text = d1::read_text_file(path);
    REQUIRE(text.has_value());
    CHECK(text->find("[b]") != std::string::npos);
    CHECK(text->find("[a]") == std::string::npos);   // no remains of the first

    // A path in a directory that does not exist fails, says so, and leaves no
    // stray temporary anywhere.
    QuietLog quiet;
    SaveWriter third;
    third.begin("c");
    CHECK(!third.write(sandbox.root() / "no_such_dir" / "x.txt"));
    CHECK(!std::filesystem::exists(sandbox.root() / "no_such_dir"));

    // ...and the file that was already there is still the whole second one.
    std::optional<std::string> after = d1::read_text_file(path);
    REQUIRE(after.has_value());
    CHECK_EQ(*after, *text);
}
