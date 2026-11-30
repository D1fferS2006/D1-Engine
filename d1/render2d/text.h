// d1/render2d/text.h
//
// What it does: puts a string on screen. Works out where each letter goes,
// wraps at a width, aligns left, centre or right, and hands the whole thing to
// [SpriteBatch](sprite_batch.h) as quads.
//
// Why it exists: a glyph is a sprite whose uv rectangle came from a font, so
// almost everything text needs was already built. What is left is the part
// nobody else can do: deciding *where* each one goes. Advances, kerning,
// baselines, line breaks and alignment — the arithmetic between a string and a
// list of positions.
//
// **Measuring and drawing are the same walk.** `measure_text` and `draw_text`
// both call `layout_text` and differ only in what they do with the answer. That
// is deliberate: two separate implementations of "how wide is this string"
// drift, and when they drift, centred text sits slightly off and nothing looks
// broken enough to investigate.
//
// **Layout needs a Font and nothing else — no atlas, and therefore no OpenGL.**
// Every number it uses (advances, kerning, the box a glyph's ink occupies)
// comes from the font; the atlas only knows *where in a texture* a glyph was
// put, which is a drawing concern. Splitting it that way has three payoffs:
// the whole of layout is tested with a real font and no window, measuring a
// string costs nothing on the GPU and does not rasterise anything, and a game
// can lay out text before it has a window at all.
//
// How to use it:
//
//     TextStyle style{ .font = &font, .pixel_height = 18.0f };
//     draw_text(batch, atlas, style, { 40.0f, 40.0f }, "Hello");
//
//     style.wrap_width = 300.0f;
//     style.align      = Align::Centre;
//     const TextMetrics m = draw_text(batch, atlas, style, { 40.0f, 80.0f }, paragraph);
//
// **The position is the top-left of the text block**, not the baseline. A
// baseline is what the font cares about; the top-left is what a game laying out
// a screen cares about, and `TextMetrics::first_baseline` gives the other one
// for anything that needs it.
//
// **Sizes are pixels**, and text is drawn in whatever space the matrix handed
// to `SpriteBatch::flush` works in — `ortho_2d()` for pixels, which is what
// makes an 18-pixel font eighteen pixels tall.
//
// How it connects: layout needs a [Font](font.h) and nothing else. Drawing
// also needs a [GlyphAtlas](glyph_atlas.h) for the pixels and a
// [SpriteBatch](sprite_batch.h) to queue into.

#pragma once

#include "d1/math/vec.h"
#include "d1/render2d/font.h"
#include "d1/render2d/glyph_atlas.h"
#include "d1/render2d/sprite_batch.h"

#include <cstdint>
#include <string_view>
#include <vector>

namespace d1::render2d {

enum class Align {
    Left,
    Centre,
    Right,
};

struct TextStyle {
    const Font* font = nullptr;

    // Ascent to descent, in pixels. See Font: this is not an em size.
    float pixel_height = 16.0f;

    Vec4 colour{ 1.0f, 1.0f, 1.0f, 1.0f };
    int  layer = 0;

    // Multiplies the font's own line height. Many fonts — DroidSans among
    // them — declare a line gap of zero, so at 1.0 consecutive lines touch.
    // 1.2 is the usual typographic default and is why it is the default here.
    float line_spacing = 1.2f;

    // Wrap at this width, in pixels. Zero means never wrap, and then only
    // explicit newlines break a line. A single word longer than this gets a
    // line of its own and overflows it, rather than being cut in half.
    float wrap_width = 0.0f;

    Align align = Align::Left;
};

struct TextMetrics {
    float width  = 0.0f;  // the widest line
    float height = 0.0f;  // top of the first line to bottom of the last
    int   lines  = 0;

    // From the top of the block down to the first line's baseline. What to add
    // to a position if you have a baseline to sit on rather than a box to fill.
    float first_baseline = 0.0f;
};

// One glyph, placed, relative to the top-left of the block. `centre` and
// `size` are what a Sprite wants, so drawing is a loop with no arithmetic left
// in it — only the uv lookup, which is the one thing layout cannot know.
//
// A blank glyph — a space — is not placed at all, so this list is the ink.
struct PlacedGlyph {
    std::uint32_t codepoint = 0;
    Vec2          centre{};
    Vec2          size{};
    int           line = 0;
};

// ---------------------------------------------------------------------------
// The parts with no drawing in them.

// The next codepoint, advancing `cursor` past it. Invalid bytes come back as
// U+FFFD and advance by one, so a malformed string always makes progress — a
// decoder that can stand still turns a corrupt save file into a hang.
std::uint32_t decode_utf8(std::string_view text, size_t& cursor);

// How many bytes a codepoint's encoding takes, 1 to 4. Zero for a value no
// valid UTF-8 can hold.
int utf8_length(std::uint32_t codepoint);

// Where every glyph goes, relative to the top-left of the block. Fills `out`,
// replacing whatever was in it, and returns the block's measurements. Reads
// the font and touches nothing else.
TextMetrics layout_text(const TextStyle& style, std::string_view text,
                        std::vector<PlacedGlyph>& out);

// The measurements alone. Lays the text out and throws the placement away, so
// it agrees with drawing by construction. `scratch` is somewhere to put the
// glyphs it does not need, reusable across calls.
TextMetrics measure_text(const TextStyle& style, std::string_view text,
                         std::vector<PlacedGlyph>& scratch);

// The same without having to supply the scratch, for a call site that measures
// once rather than every frame.
TextMetrics measure_text(const TextStyle& style, std::string_view text);

// ---------------------------------------------------------------------------

// Lays the text out and queues it. `top_left` is the top-left corner of the
// block; the returned metrics describe what was drawn, so a caller can draw a
// background behind it or put something after it without measuring twice.
TextMetrics draw_text(SpriteBatch& batch, GlyphAtlas& atlas, const TextStyle& style, Vec2 top_left,
                      std::string_view text);

// The same, reusing a caller's scratch vector so that drawing text every frame
// allocates nothing.
TextMetrics draw_text(SpriteBatch& batch, GlyphAtlas& atlas, const TextStyle& style, Vec2 top_left,
                      std::string_view text, std::vector<PlacedGlyph>& scratch);

}  // namespace d1::render2d
