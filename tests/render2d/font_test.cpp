// tests/render2d/font_test.cpp
//
// Font is a wrapper over stb_truetype, so most of what could be wrong here is
// a misunderstanding of what the library's numbers mean rather than a mistake
// in arithmetic. These assertions are therefore mostly about *definitions* —
// what a pixel height is, which way a descent points, where a glyph's box is
// measured from — because getting one of those backwards renders text that
// looks almost right, which is the hardest kind of wrong to see.
//
// A real font, no window, no GL.

#include "d1/core/file.h"
#include "d1/render2d/font.h"
#include "tests/test.h"

#include <cstdint>
#include <vector>

using d1::render2d::Font;
using d1::render2d::FontMetrics;
using d1::render2d::GlyphMetrics;

namespace {

const Font& test_font() {
    static Font font = Font::from_file(d1::asset_path("fonts/DroidSans.ttf"));
    return font;
}

}  // namespace

D1_TEST(a_default_font_is_not_ok_and_answers_harmlessly) {
    // A Font that was never loaded must not be a trap: everything about it
    // still has to be callable, because the failure will be noticed at the
    // call site rather than at construction.
    Font font;
    CHECK(!font.ok());
    CHECK_EQ(font.font_count(), 0);
    CHECK_EQ(font.glyph_index('A'), 0);

    const FontMetrics metrics = font.metrics(16.0f);
    CHECK_EQ(metrics.scale, 0.0f);
    CHECK_EQ(metrics.line_height, 0.0f);

    const GlyphMetrics glyph = font.glyph_metrics(0, 1.0f);
    CHECK_EQ(glyph.advance, 0.0f);
    CHECK(glyph.blank());

    CHECK_EQ(font.kerning(1, 2, 1.0f), 0.0f);
    font.rasterise(0, 1.0f, nullptr, 0, 0, 0);   // must not touch the null
}

D1_TEST(rubbish_is_not_a_font) {
    // Sixteen bytes of nothing. stb_truetype should refuse it rather than
    // believing it, and a refused font must report itself refused.
    const std::vector<std::uint8_t> nonsense(16, 0x41);
    Font font = Font::from_memory(nonsense.data(), nonsense.size());
    CHECK(!font.ok());

    Font empty = Font::from_memory(nullptr, 0);
    CHECK(!empty.ok());
}

D1_TEST(the_test_font_loads) {
    REQUIRE(test_font().ok());
    CHECK_EQ(test_font().font_count(), 1);
    CHECK_GT(test_font().data().size(), size_t(1000));
}

D1_TEST(a_pixel_height_is_ascent_to_descent) {
    // The definition that everything else rests on, and the one most likely to
    // be assumed wrongly: `metrics(24)` means the top of the tallest letter to
    // the bottom of the lowest tail spans 24 pixels. The other plausible
    // reading — the em size — is larger by the line gap, and every line of
    // text would then sit slightly too close to the one above.
    REQUIRE(test_font().ok());

    for (const float pixels : { 8.0f, 12.0f, 16.0f, 24.0f, 48.0f, 96.0f }) {
        const FontMetrics metrics = test_font().metrics(pixels);
        CHECK_NEAR(metrics.ascent - metrics.descent, pixels, 0.001f);
    }
}

D1_TEST(the_descent_points_downward) {
    // Negative, because it is measured from the baseline in the same direction
    // as the ascent. A positive descent would put every tail above the line.
    REQUIRE(test_font().ok());
    const FontMetrics metrics = test_font().metrics(16.0f);

    CHECK_GT(metrics.ascent, 0.0f);
    CHECK_LT(metrics.descent, 0.0f);
    CHECK_GE(metrics.line_gap, 0.0f);
}

D1_TEST(line_height_is_ascent_to_descent_plus_the_gap) {
    REQUIRE(test_font().ok());
    const FontMetrics metrics = test_font().metrics(20.0f);
    CHECK_NEAR(metrics.line_height, metrics.ascent - metrics.descent + metrics.line_gap, 0.001f);

    // This font declares no line gap at all, which is why TextStyle has a
    // line_spacing multiplier: at 1.0 the lines would touch exactly.
    CHECK_NEAR(metrics.line_gap, 0.0f, 0.001f);
    CHECK_NEAR(metrics.line_height, 20.0f, 0.001f);
}

D1_TEST(metrics_scale_linearly_with_the_pixel_height) {
    REQUIRE(test_font().ok());
    const FontMetrics small = test_font().metrics(16.0f);
    const FontMetrics large = test_font().metrics(32.0f);

    CHECK_NEAR(large.scale / small.scale, 2.0f, 0.0001f);
    CHECK_NEAR(large.ascent / small.ascent, 2.0f, 0.0001f);
}

D1_TEST(a_nonsense_pixel_height_gives_nothing_rather_than_infinity) {
    REQUIRE(test_font().ok());
    for (const float bad : { 0.0f, -1.0f, -100.0f }) {
        const FontMetrics metrics = test_font().metrics(bad);
        CHECK_EQ(metrics.scale, 0.0f);
        CHECK_EQ(metrics.line_height, 0.0f);
    }
}

D1_TEST(known_characters_have_glyphs_and_unknown_ones_do_not) {
    REQUIRE(test_font().ok());

    CHECK_NE(test_font().glyph_index('A'), 0);
    CHECK_NE(test_font().glyph_index('z'), 0);
    CHECK_NE(test_font().glyph_index(' '), 0);
    // DroidSans covers Latin, Greek and Cyrillic, which is why it is the font
    // the example uses to show the atlas filling on demand.
    CHECK_NE(test_font().glyph_index(0x00e4), 0);   // a-umlaut
    CHECK_NE(test_font().glyph_index(0x0416), 0);   // Cyrillic Zhe

    // Glyph 0 is the "missing glyph" box, and that is what a character the
    // font has never heard of comes back as.
    CHECK_EQ(test_font().glyph_index(0x1f3b2), 0);  // a die, not in this font
}

D1_TEST(a_space_has_an_advance_and_no_shape) {
    // The case the packer has to refuse. Measured before any of this was
    // written, and worth an assertion because it is the one glyph whose box is
    // legitimately empty.
    REQUIRE(test_font().ok());
    const FontMetrics  metrics = test_font().metrics(32.0f);
    const GlyphMetrics space   = test_font().glyph_metrics(test_font().glyph_index(' '),
                                                           metrics.scale);

    CHECK(space.blank());
    CHECK_EQ(space.width(), 0);
    CHECK_EQ(space.height(), 0);
    CHECK_GT(space.advance, 0.0f);
}

D1_TEST(a_letter_has_a_shape_and_its_box_is_measured_from_the_baseline) {
    REQUIRE(test_font().ok());
    const FontMetrics  metrics = test_font().metrics(32.0f);
    const GlyphMetrics capital = test_font().glyph_metrics(test_font().glyph_index('A'),
                                                           metrics.scale);

    CHECK(!capital.blank());
    CHECK_GT(capital.width(), 0);
    CHECK_GT(capital.height(), 0);
    CHECK_GT(capital.advance, 0.0f);

    // y grows downward and the box is measured from the baseline, so a capital
    // letter — entirely above the line — has a negative top and a bottom at or
    // just above zero. Getting this backwards draws every line of text one
    // line too high.
    CHECK_LT(capital.box_y0, 0);
    CHECK_LE(capital.box_y1, 1);
}

D1_TEST(a_descender_reaches_below_the_baseline) {
    // 'g' hangs below the line where 'x' does not. If the box were measured
    // from anywhere else, this would not hold.
    REQUIRE(test_font().ok());
    const FontMetrics metrics = test_font().metrics(48.0f);

    const GlyphMetrics g = test_font().glyph_metrics(test_font().glyph_index('g'), metrics.scale);
    const GlyphMetrics x = test_font().glyph_metrics(test_font().glyph_index('x'), metrics.scale);

    CHECK_GT(g.box_y1, 0);        // below the baseline
    CHECK_LE(x.box_y1, 1);        // sits on it
    CHECK_GT(g.box_y1, x.box_y1);
}

D1_TEST(a_glyph_gets_bigger_with_the_scale) {
    REQUIRE(test_font().ok());
    const GlyphMetrics small =
        test_font().glyph_metrics(test_font().glyph_index('W'), test_font().metrics(16.0f).scale);
    const GlyphMetrics large =
        test_font().glyph_metrics(test_font().glyph_index('W'), test_font().metrics(64.0f).scale);

    CHECK_GT(large.width(), small.width() * 3);
    CHECK_NEAR(large.advance / small.advance, 4.0f, 0.01f);
}

D1_TEST(this_font_kerns_and_the_scale_is_applied_to_it) {
    REQUIRE(test_font().ok());
    const int a = test_font().glyph_index('A');
    const int v = test_font().glyph_index('V');

    const float small = test_font().kerning(a, v, test_font().metrics(16.0f).scale);
    const float large = test_font().kerning(a, v, test_font().metrics(32.0f).scale);

    // "AV" pulls together, so the kern is negative — and it doubles with the
    // size, which is what says the scale reached it.
    CHECK_LT(small, 0.0f);
    CHECK_NEAR(large / small, 2.0f, 0.0001f);

    // A pair with nothing to say about each other kerns by zero.
    CHECK_EQ(test_font().kerning(a, a, test_font().metrics(16.0f).scale), 0.0f);
}

D1_TEST(rasterising_puts_ink_in_the_buffer) {
    // The one thing here that is not a definition: that asking for a glyph's
    // pixels actually produces some. A glyph rendered entirely blank is what a
    // wrong scale or a wrong glyph index looks like.
    REQUIRE(test_font().ok());
    const FontMetrics  metrics = test_font().metrics(32.0f);
    const int          index   = test_font().glyph_index('B');
    const GlyphMetrics glyph   = test_font().glyph_metrics(index, metrics.scale);
    REQUIRE(!glyph.blank());

    const int width  = glyph.width();
    const int height = glyph.height();
    std::vector<std::uint8_t> pixels(static_cast<size_t>(width) * static_cast<size_t>(height), 0);
    test_font().rasterise(index, metrics.scale, pixels.data(), width, height, width);

    int inked = 0;
    int solid = 0;
    for (const std::uint8_t pixel : pixels) {
        if (pixel > 0) ++inked;
        if (pixel == 255) ++solid;
    }
    // A 'B' at 32 pixels covers a good part of its box, and some of it fully.
    CHECK_GT(inked, width * height / 6);
    CHECK_GT(solid, 0);

    // And some of the box is empty, or the glyph is a filled rectangle and
    // something is very wrong.
    CHECK_LT(inked, width * height);
}

D1_TEST(rasterising_writes_at_the_stride_it_was_given) {
    // The atlas rasterises straight into the middle of a much wider image, so
    // the stride argument is load-bearing: get it wrong and every glyph is
    // sheared diagonally across the atlas.
    REQUIRE(test_font().ok());
    const FontMetrics  metrics = test_font().metrics(24.0f);
    const int          index   = test_font().glyph_index('H');
    const GlyphMetrics glyph   = test_font().glyph_metrics(index, metrics.scale);
    REQUIRE(!glyph.blank());

    constexpr int stride = 64;
    REQUIRE(glyph.width() < stride);

    std::vector<std::uint8_t> image(static_cast<size_t>(stride)
                                        * static_cast<size_t>(glyph.height() + 2),
                                    0);
    // Offset by one row and one column, as the atlas would.
    std::uint8_t* destination = image.data() + static_cast<size_t>(stride) + 1;
    test_font().rasterise(index, metrics.scale, destination, glyph.width(), glyph.height(),
                          stride);

    // The first row is untouched, because the glyph began on the second.
    for (int x = 0; x < stride; ++x) CHECK_EQ(image[static_cast<size_t>(x)], std::uint8_t(0));

    // Nothing landed past the glyph's own width on any row it did write.
    for (int y = 0; y < glyph.height(); ++y) {
        for (int x = 1 + glyph.width(); x < stride; ++x) {
            CHECK_EQ(image[static_cast<size_t>(y + 1) * stride + static_cast<size_t>(x)],
                     std::uint8_t(0));
        }
    }
}

D1_TEST(a_font_from_memory_owns_its_bytes) {
    // stb_truetype reads from the font's bytes for as long as the font lives,
    // so borrowing a caller's buffer would be a use-after-free with nothing
    // visible to point at. The copy is what stops that, and this is what says
    // the copy happens.
    REQUIRE(test_font().ok());

    Font copy;
    {
        std::vector<std::uint8_t> bytes = test_font().data();
        copy = Font::from_memory(bytes.data(), bytes.size());
        REQUIRE(copy.ok());
        bytes.assign(bytes.size(), 0xff);   // scribble over the source
    }

    // Still usable, and still the same font.
    CHECK(copy.ok());
    CHECK_NE(copy.glyph_index('A'), 0);
    CHECK_NEAR(copy.metrics(16.0f).line_height, test_font().metrics(16.0f).line_height, 0.0001f);
}
