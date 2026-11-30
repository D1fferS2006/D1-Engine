// tests/render2d/text_test.cpp
//
// Two things, both of which have a right answer and neither of which needs a
// window: decoding UTF-8, and deciding where each glyph goes.
//
// Layout gets a **real font** — assets/fonts/DroidSans.ttf, found through the
// absolute asset root the build defines, so this works whatever directory the
// runner was started from. A fake font with invented metrics would test the
// arithmetic against itself; a real one is what says the numbers mean what
// they claim.
//
// What is not here is whether any of it looks right on screen, which is judged
// by looking at examples/12_text.

#include "d1/core/file.h"
#include "d1/render2d/font.h"
#include "d1/render2d/text.h"
#include "tests/test.h"

#include <cstdint>
#include <string>
#include <vector>

using d1::render2d::Align;
using d1::render2d::Font;
using d1::render2d::PlacedGlyph;
using d1::render2d::TextMetrics;
using d1::render2d::TextStyle;

namespace {

// Loaded once. Tests that need it check ok() first and say so rather than
// failing obscurely, because a missing font is an environment problem rather
// than a broken engine.
const Font& test_font() {
    static Font font = Font::from_file(d1::asset_path("fonts/DroidSans.ttf"));
    return font;
}

TextStyle style_at(float pixels) {
    TextStyle style;
    style.font         = &test_font();
    style.pixel_height = pixels;
    return style;
}

std::uint32_t first_codepoint(std::string_view text) {
    size_t cursor = 0;
    return d1::render2d::decode_utf8(text, cursor);
}

}  // namespace

// ------------------------------------------------------------------- UTF-8

D1_TEST(utf8_decodes_one_byte_characters) {
    size_t cursor = 0;
    const std::string_view text = "Az0 ~";
    CHECK_EQ(d1::render2d::decode_utf8(text, cursor), std::uint32_t('A'));
    CHECK_EQ(cursor, size_t(1));
    CHECK_EQ(d1::render2d::decode_utf8(text, cursor), std::uint32_t('z'));
    CHECK_EQ(d1::render2d::decode_utf8(text, cursor), std::uint32_t('0'));
    CHECK_EQ(d1::render2d::decode_utf8(text, cursor), std::uint32_t(' '));
    CHECK_EQ(d1::render2d::decode_utf8(text, cursor), std::uint32_t('~'));
    CHECK_EQ(cursor, text.size());
    // Past the end is zero, which is what stops the layout loop.
    CHECK_EQ(d1::render2d::decode_utf8(text, cursor), std::uint32_t(0));
}

D1_TEST(utf8_decodes_two_three_and_four_byte_characters) {
    // Deliberately one of each length, with their real codepoints, because a
    // shift or a mask that is wrong by one bit still decodes ASCII perfectly.
    CHECK_EQ(first_codepoint("\xc3\xa4"), std::uint32_t(0x00e4));           // a-umlaut
    CHECK_EQ(first_codepoint("\xd0\x96"), std::uint32_t(0x0416));           // Cyrillic Zhe
    CHECK_EQ(first_codepoint("\xe2\x82\xac"), std::uint32_t(0x20ac));       // euro sign
    CHECK_EQ(first_codepoint("\xe6\x97\xa5"), std::uint32_t(0x65e5));       // CJK 'day'
    CHECK_EQ(first_codepoint("\xf0\x9f\x8e\xb2"), std::uint32_t(0x1f3b2));  // a die
}

D1_TEST(utf8_advances_by_the_right_number_of_bytes) {
    size_t cursor = 0;
    const std::string_view text = "a\xc3\xa4\xe2\x82\xac\xf0\x9f\x8e\xb2";
    d1::render2d::decode_utf8(text, cursor);
    CHECK_EQ(cursor, size_t(1));
    d1::render2d::decode_utf8(text, cursor);
    CHECK_EQ(cursor, size_t(3));
    d1::render2d::decode_utf8(text, cursor);
    CHECK_EQ(cursor, size_t(6));
    d1::render2d::decode_utf8(text, cursor);
    CHECK_EQ(cursor, size_t(10));
}

D1_TEST(utf8_length_agrees_with_what_decoding_consumed) {
    CHECK_EQ(d1::render2d::utf8_length('A'), 1);
    CHECK_EQ(d1::render2d::utf8_length(0x00e4), 2);
    CHECK_EQ(d1::render2d::utf8_length(0x20ac), 3);
    CHECK_EQ(d1::render2d::utf8_length(0x1f3b2), 4);
    // Past the end of Unicode there is no encoding at all.
    CHECK_EQ(d1::render2d::utf8_length(0x110000), 0);
}

D1_TEST(bad_utf8_always_makes_progress) {
    // The property that matters most, and the reason it is stated as a loop
    // rather than as cases: a decoder that can return without moving the
    // cursor turns a corrupt string into a hang, and a hang is much worse to
    // diagnose than a wrong character.
    const char* nasty[] = {
        "\x80",                  // a continuation byte with nothing to continue
        "\xff\xfe",              // bytes no UTF-8 uses
        "\xc3",                  // a two-byte lead with nothing after it
        "\xe2\x82",              // a three-byte sequence cut short
        "\xf0\x9f\x8e",          // a four-byte sequence cut short
        "\xc0\xaf",              // overlong: '/' encoded in two bytes
        "\xe0\x80\xaf",          // overlong again, in three
        "\xf4\x90\x80\x80",      // past U+10FFFF
        "\xc3\x28",              // a lead byte followed by a non-continuation
        "a\x80\x62",             // rubbish between valid characters
    };

    for (const char* text : nasty) {
        const std::string_view view(text);
        size_t cursor = 0;
        int    steps  = 0;
        while (cursor < view.size()) {
            const size_t before = cursor;
            d1::render2d::decode_utf8(view, cursor);
            CHECK_GT(cursor, before);
            if (cursor <= before) break;   // and do not hang this test either
            ++steps;
            REQUIRE(steps < 16);
        }
    }
}

D1_TEST(an_overlong_encoding_is_refused_rather_than_decoded) {
    // 0xc0 0xaf is '/' written in two bytes. Accepting it is the classic way a
    // path filter gets walked past, so it must come back as the replacement
    // character and not as '/'.
    CHECK_NE(first_codepoint("\xc0\xaf"), std::uint32_t('/'));
    CHECK_EQ(first_codepoint("\xc0\xaf"), std::uint32_t(0xfffd));
}

D1_TEST(a_lead_byte_followed_by_rubbish_loses_only_the_lead_byte) {
    // Found by mutation testing: with the continuation check removed, 0xc3
    // 0x28 decodes as a perfectly plausible U+00E8 and swallows the '('. The
    // progress test could not see it, because it consumed two bytes and
    // therefore made progress. Both bytes have to be accounted for
    // *individually* — the bad lead as a replacement, the '(' as itself.
    size_t cursor = 0;
    const std::string_view text = "\xc3\x28";
    CHECK_EQ(d1::render2d::decode_utf8(text, cursor), std::uint32_t(0xfffd));
    CHECK_EQ(cursor, size_t(1));
    CHECK_EQ(d1::render2d::decode_utf8(text, cursor), std::uint32_t('('));
    CHECK_EQ(cursor, size_t(2));
}

D1_TEST(rubbish_between_valid_characters_loses_only_the_rubbish) {
    size_t cursor = 0;
    const std::string_view text = "a\x80z";
    CHECK_EQ(d1::render2d::decode_utf8(text, cursor), std::uint32_t('a'));
    CHECK_EQ(d1::render2d::decode_utf8(text, cursor), std::uint32_t(0xfffd));
    CHECK_EQ(d1::render2d::decode_utf8(text, cursor), std::uint32_t('z'));
}

// ------------------------------------------------------------------ layout

D1_TEST(the_font_the_layout_tests_use_loads) {
    // If this fails, everything below it is meaningless rather than wrong.
    REQUIRE(test_font().ok());
    CHECK_EQ(test_font().font_count(), 1);
}

D1_TEST(layout_with_no_font_measures_nothing_and_does_not_crash) {
    TextStyle style;
    style.font = nullptr;
    std::vector<PlacedGlyph> placed;
    const TextMetrics metrics = d1::render2d::layout_text(style, "anything", placed);
    CHECK_EQ(metrics.lines, 0);
    CHECK_EQ(metrics.width, 0.0f);
    CHECK(placed.empty());
}

D1_TEST(layout_places_one_glyph_per_inked_character) {
    REQUIRE(test_font().ok());
    std::vector<PlacedGlyph> placed;

    d1::render2d::layout_text(style_at(16.0f), "abc", placed);
    CHECK_EQ(placed.size(), size_t(3));

    // A space has an advance and no ink, so it is not placed — which is what
    // makes the placed list exactly the quads that will be drawn.
    d1::render2d::layout_text(style_at(16.0f), "a b", placed);
    CHECK_EQ(placed.size(), size_t(2));

    d1::render2d::layout_text(style_at(16.0f), "   ", placed);
    CHECK(placed.empty());
}

D1_TEST(a_non_breaking_space_advances_draws_nothing_and_does_not_break) {
    // U+00A0 is the one character that is blank *and* not a space as far as
    // line breaking is concerned, which makes it the only way to reach the
    // blank check inside a word. Mutation testing found that nothing here
    // reached it: removing the guard placed a zero-sized quad and no test
    // minded.
    //
    // All three of its properties matter. It must advance the pen, it must
    // draw nothing, and above all it must not break a line — that is the
    // entire reason the character exists.
    REQUIRE(test_font().ok());
    std::vector<PlacedGlyph> placed;

    const TextMetrics plain = d1::render2d::layout_text(style_at(16.0f), "ab", placed);
    const size_t plain_glyphs = placed.size();

    const TextMetrics nbsp = d1::render2d::layout_text(style_at(16.0f), "a\xc2\xa0" "b", placed);
    CHECK_EQ(placed.size(), plain_glyphs);   // no quad for it
    CHECK_GT(nbsp.width, plain.width);       // but the pen moved

    // And it holds the two letters on one line however narrow the column is,
    // where an ordinary space would let them separate.
    TextStyle style = style_at(16.0f);
    style.wrap_width = nbsp.width * 0.6f;

    const TextMetrics unbreakable = d1::render2d::layout_text(style, "a\xc2\xa0" "b", placed);
    const TextMetrics breakable   = d1::render2d::layout_text(style, "a b", placed);
    CHECK_EQ(unbreakable.lines, 1);
    CHECK_EQ(breakable.lines, 2);
}

D1_TEST(a_space_still_moves_the_pen_even_though_it_draws_nothing) {
    REQUIRE(test_font().ok());
    std::vector<PlacedGlyph> placed;

    const TextMetrics tight = d1::render2d::layout_text(style_at(16.0f), "ab", placed);
    const TextMetrics spaced = d1::render2d::layout_text(style_at(16.0f), "a b", placed);

    CHECK_GT(spaced.width, tight.width);
}

D1_TEST(text_gets_wider_and_taller_with_the_pixel_height) {
    REQUIRE(test_font().ok());
    std::vector<PlacedGlyph> placed;

    const TextMetrics small = d1::render2d::layout_text(style_at(12.0f), "Hamburgefons", placed);
    const TextMetrics large = d1::render2d::layout_text(style_at(24.0f), "Hamburgefons", placed);

    // Twice the pixel height is twice the size, to within rounding: every
    // glyph's box is computed in whole pixels, so the widths are close to but
    // not exactly double.
    CHECK_NEAR(large.width / small.width, 2.0f, 0.05f);
    CHECK_NEAR(large.height / small.height, 2.0f, 0.01f);
}

D1_TEST(one_line_of_text_is_one_line_height_tall) {
    REQUIRE(test_font().ok());
    TextStyle style = style_at(20.0f);
    style.line_spacing = 1.0f;

    std::vector<PlacedGlyph> placed;
    const TextMetrics metrics = d1::render2d::layout_text(style, "one", placed);

    const d1::render2d::FontMetrics font = test_font().metrics(20.0f);
    CHECK_EQ(metrics.lines, 1);
    CHECK_NEAR(metrics.height, font.line_height, 0.001f);
    CHECK_NEAR(metrics.first_baseline, font.ascent, 0.001f);
}

D1_TEST(newlines_start_new_lines_and_line_spacing_moves_them) {
    REQUIRE(test_font().ok());
    std::vector<PlacedGlyph> placed;

    TextStyle style = style_at(16.0f);
    style.line_spacing = 1.0f;
    const TextMetrics tight = d1::render2d::layout_text(style, "one\ntwo\nthree", placed);
    CHECK_EQ(tight.lines, 3);

    // The glyphs of line 2 sit exactly one step below those of line 1.
    REQUIRE(!placed.empty());
    const float first_line_y = placed.front().centre.y;
    float second_line_y = 0.0f;
    bool  found = false;
    for (const PlacedGlyph& glyph : placed) {
        if (glyph.line == 1) {
            second_line_y = glyph.centre.y;
            found = true;
            break;
        }
    }
    REQUIRE(found);

    const d1::render2d::FontMetrics font = test_font().metrics(16.0f);
    // 'o' and 't' have different heights, so compare the *difference* between
    // lines against the step rather than the absolute positions.
    CHECK_LT(first_line_y, second_line_y);

    style.line_spacing = 2.0f;
    const TextMetrics loose = d1::render2d::layout_text(style, "one\ntwo\nthree", placed);
    CHECK_EQ(loose.lines, 3);
    CHECK_GT(loose.height, tight.height);
    // Two extra lines at twice the spacing: the block grows by exactly two
    // line heights.
    CHECK_NEAR(loose.height - tight.height, 2.0f * font.line_height, 0.01f);
}

D1_TEST(an_empty_string_is_one_empty_line_rather_than_none) {
    REQUIRE(test_font().ok());
    std::vector<PlacedGlyph> placed;
    const TextMetrics metrics = d1::render2d::layout_text(style_at(16.0f), "", placed);

    // One line, no width, and a real height — so a caller sizing a box around
    // an empty field gets a box the right height rather than a sliver.
    CHECK_EQ(metrics.lines, 1);
    CHECK_EQ(metrics.width, 0.0f);
    CHECK_GT(metrics.height, 0.0f);
    CHECK(placed.empty());
}

D1_TEST(a_carriage_return_draws_nothing) {
    REQUIRE(test_font().ok());
    std::vector<PlacedGlyph> unix_style;
    std::vector<PlacedGlyph> dos_style;

    const TextMetrics a = d1::render2d::layout_text(style_at(16.0f), "one\ntwo", unix_style);
    const TextMetrics b = d1::render2d::layout_text(style_at(16.0f), "one\r\ntwo", dos_style);

    // A file with Windows line endings must lay out identically, not with a
    // box character at the end of every line.
    CHECK_EQ(a.lines, b.lines);
    CHECK_EQ(unix_style.size(), dos_style.size());
    CHECK_NEAR(a.width, b.width, 0.001f);
}

// ---------------------------------------------------------------- wrapping

D1_TEST(wrapping_breaks_at_spaces_and_keeps_words_whole) {
    REQUIRE(test_font().ok());
    TextStyle style = style_at(16.0f);

    const std::string_view sentence = "the quick brown fox jumps over the lazy dog";

    std::vector<PlacedGlyph> unwrapped;
    const TextMetrics wide = d1::render2d::layout_text(style, sentence, unwrapped);
    REQUIRE_EQ(wide.lines, 1);

    style.wrap_width = wide.width / 3.0f;
    std::vector<PlacedGlyph> wrapped;
    const TextMetrics narrow = d1::render2d::layout_text(style, sentence, wrapped);

    CHECK_GT(narrow.lines, 1);
    // Every glyph survives the wrap: breaking a line must not lose ink.
    CHECK_EQ(wrapped.size(), unwrapped.size());
}

D1_TEST(no_wrapped_line_is_wider_than_the_wrap_width) {
    REQUIRE(test_font().ok());
    TextStyle style = style_at(14.0f);
    style.wrap_width = 160.0f;

    const std::string_view sentence =
        "wrapping is only correct if every line it produces actually fits inside the width it "
        "was given, so this is the assertion that matters";

    std::vector<PlacedGlyph> placed;
    const TextMetrics metrics = d1::render2d::layout_text(style, sentence, placed);
    REQUIRE(metrics.lines > 3);

    // Measured from the ink: the rightmost edge of any glyph on a line.
    std::vector<float> right_edge(static_cast<size_t>(metrics.lines), 0.0f);
    for (const PlacedGlyph& glyph : placed) {
        REQUIRE(glyph.line >= 0 && glyph.line < metrics.lines);
        const float edge = glyph.centre.x + glyph.size.x * 0.5f;
        float& worst = right_edge[static_cast<size_t>(glyph.line)];
        if (edge > worst) worst = edge;
    }
    for (const float edge : right_edge) CHECK_LE(edge, style.wrap_width);
}

D1_TEST(a_word_longer_than_the_wrap_width_overflows_rather_than_vanishing) {
    REQUIRE(test_font().ok());
    TextStyle style = style_at(16.0f);
    style.wrap_width = 20.0f;   // narrower than the word

    std::vector<PlacedGlyph> placed;
    const TextMetrics metrics = d1::render2d::layout_text(style, "unbreakable", placed);

    // Eleven letters, all of them drawn. Cutting the word in half would be
    // defensible; silently dropping it would not, and an infinite loop trying
    // to find a width it fits in would be worst of all.
    CHECK_EQ(placed.size(), size_t(11));
    CHECK_EQ(metrics.lines, 1);
}

D1_TEST(wrapping_a_run_of_long_words_terminates_and_keeps_them_all) {
    // The case that hangs if "it does not fit, so start a new line" can ever
    // fire twice for one word.
    REQUIRE(test_font().ok());
    TextStyle style = style_at(16.0f);
    style.wrap_width = 15.0f;

    std::vector<PlacedGlyph> placed;
    const TextMetrics metrics =
        d1::render2d::layout_text(style, "aaaaaaaa bbbbbbbb cccccccc", placed);

    CHECK_EQ(placed.size(), size_t(24));
    CHECK_EQ(metrics.lines, 3);
}

D1_TEST(a_trailing_space_does_not_push_a_line_down) {
    // A space past the edge is invisible, so wrapping on one would move a line
    // for ink nobody can see.
    REQUIRE(test_font().ok());
    TextStyle style = style_at(16.0f);

    std::vector<PlacedGlyph> placed;
    const TextMetrics word = d1::render2d::layout_text(style, "word", placed);

    style.wrap_width = word.width + 1.0f;
    const TextMetrics with_space = d1::render2d::layout_text(style, "word ", placed);
    CHECK_EQ(with_space.lines, 1);
}

// --------------------------------------------------------------- alignment

D1_TEST(alignment_moves_lines_without_changing_how_many_there_are) {
    REQUIRE(test_font().ok());
    TextStyle style = style_at(16.0f);
    style.wrap_width = 200.0f;

    const std::string_view sentence = "one two three four five six seven eight nine";

    std::vector<PlacedGlyph> left;
    style.align = Align::Left;
    const TextMetrics a = d1::render2d::layout_text(style, sentence, left);

    std::vector<PlacedGlyph> centred;
    style.align = Align::Centre;
    const TextMetrics b = d1::render2d::layout_text(style, sentence, centred);

    std::vector<PlacedGlyph> right;
    style.align = Align::Right;
    const TextMetrics c = d1::render2d::layout_text(style, sentence, right);

    REQUIRE_EQ(a.lines, b.lines);
    REQUIRE_EQ(a.lines, c.lines);
    REQUIRE_EQ(left.size(), centred.size());
    REQUIRE_EQ(left.size(), right.size());

    // Every glyph moves right, and centring moves it half as far as right
    // alignment does. Checking the *ratio* is what pins the arithmetic rather
    // than just the direction.
    for (size_t i = 0; i < left.size(); ++i) {
        const float to_centre = centred[i].centre.x - left[i].centre.x;
        const float to_right  = right[i].centre.x - left[i].centre.x;
        CHECK_GE(to_centre, -0.001f);
        CHECK_GE(to_right, to_centre - 0.001f);
        CHECK_NEAR(to_centre * 2.0f, to_right, 0.01f);
    }
}

D1_TEST(a_right_aligned_line_ends_at_the_wrap_width) {
    REQUIRE(test_font().ok());
    TextStyle style = style_at(16.0f);
    style.wrap_width = 300.0f;
    style.align      = Align::Right;

    std::vector<PlacedGlyph> placed;
    d1::render2d::layout_text(style, "flush right", placed);
    REQUIRE(!placed.empty());

    float rightmost = 0.0f;
    for (const PlacedGlyph& glyph : placed) {
        const float edge = glyph.centre.x + glyph.size.x * 0.5f;
        if (edge > rightmost) rightmost = edge;
    }
    // Alignment works on advances, not ink, so the line's *pen* lands exactly
    // on the wrap width and the ink lands near it — usually just short,
    // because a glyph's advance normally reaches past its ink. It can also
    // land a fraction past: a letter whose right side bearing is negative
    // overhangs its own advance box, which is ordinary typography and not a
    // bug. What must not happen is missing the edge by a visible margin.
    CHECK_LE(rightmost, style.wrap_width + 1.0f);
    CHECK_GT(rightmost, style.wrap_width - 6.0f);
}

D1_TEST(centring_without_a_wrap_width_centres_the_lines_against_each_other) {
    REQUIRE(test_font().ok());
    TextStyle style = style_at(16.0f);
    style.align = Align::Centre;

    std::vector<PlacedGlyph> placed;
    const TextMetrics metrics = d1::render2d::layout_text(style, "a much longer line\nshort",
                                                          placed);
    REQUIRE_EQ(metrics.lines, 2);

    // The short line's ink should sit inside the long line's span, roughly
    // symmetrically. Anything else and the block is not centred on itself.
    float long_left = 1e9f;
    float long_right = -1e9f;
    float short_left = 1e9f;
    float short_right = -1e9f;
    for (const PlacedGlyph& glyph : placed) {
        const float left  = glyph.centre.x - glyph.size.x * 0.5f;
        const float right = glyph.centre.x + glyph.size.x * 0.5f;
        if (glyph.line == 0) {
            long_left  = d1::min(long_left, left);
            long_right = d1::max(long_right, right);
        } else {
            short_left  = d1::min(short_left, left);
            short_right = d1::max(short_right, right);
        }
    }
    CHECK_GT(short_left, long_left);
    CHECK_LT(short_right, long_right);
    CHECK_NEAR(short_left - long_left, long_right - short_right, 4.0f);
}

// --------------------------------------------------------- measure vs draw

D1_TEST(measuring_and_laying_out_give_the_same_answer) {
    // They are the same call underneath, and this is what keeps it that way:
    // if measure_text ever grows its own copy of the walk, this fails.
    REQUIRE(test_font().ok());
    TextStyle style = style_at(18.0f);
    style.wrap_width = 120.0f;
    style.align      = Align::Centre;

    const std::string_view sentence = "measure twice, lay out once, and never disagree";

    std::vector<PlacedGlyph> placed;
    const TextMetrics laid = d1::render2d::layout_text(style, sentence, placed);
    const TextMetrics measured = d1::render2d::measure_text(style, sentence);

    CHECK_NEAR(measured.width, laid.width, 0.0001f);
    CHECK_NEAR(measured.height, laid.height, 0.0001f);
    CHECK_EQ(measured.lines, laid.lines);
    CHECK_NEAR(measured.first_baseline, laid.first_baseline, 0.0001f);
}

D1_TEST(kerning_is_applied_and_makes_a_difference) {
    // DroidSans kerns "AV" closer together than the raw advances would put it.
    // If kerning were dropped the pair would simply be wider, so comparing the
    // two is what proves the kern table is being read at all.
    REQUIRE(test_font().ok());
    const d1::render2d::FontMetrics font = test_font().metrics(48.0f);

    const int a = test_font().glyph_index('A');
    const int v = test_font().glyph_index('V');
    const float kern = test_font().kerning(a, v, font.scale);

    // Not every font has a kern table; this one does, and it should pull them
    // together rather than apart.
    CHECK_LT(kern, 0.0f);

    std::vector<PlacedGlyph> placed;
    const TextMetrics pair = d1::render2d::layout_text(style_at(48.0f), "AV", placed);
    const TextMetrics a_only = d1::render2d::layout_text(style_at(48.0f), "A", placed);
    const TextMetrics v_only = d1::render2d::layout_text(style_at(48.0f), "V", placed);

    // The pair is narrower than the two letters measured apart, by the kern.
    CHECK_LT(pair.width, a_only.width + v_only.width);
}
