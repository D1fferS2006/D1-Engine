// d1/render2d/font.h
//
// What it does: turns a `.ttf` file into numbers and small grey bitmaps. How
// wide is this letter, how far below the line does it hang, how much closer
// does it sit to the one before it, and what shape is it.
//
// Why it exists: a font file holds *outlines* — quadratic curves describing
// each letter. Nothing can draw a curve directly, so something has to decide
// which pixels are inside it and how dark each edge pixel should be. That is
// rasterising, and it is the one job in this step handed to a library:
// [stb_truetype](../../third_party/stb/stb_truetype.h), by the dependency
// policy's own test, since writing a TrueType interpreter teaches this project
// nothing it needs. Everything above this file — the atlas, the layout, the
// drawing — is ours.
//
// **There is no OpenGL in here at all**, and no file loading either beyond
// reading bytes. A Font is a byte buffer plus the questions you can ask of it,
// so all of it is tested with no window, the same split that keeps OpenGL out
// of gfx::Camera and a keyboard out of the camera controllers.
//
// How to use it:
//
//     Font font = Font::from_file(asset_path("fonts/DroidSans.ttf"));
//     const FontMetrics m = font.metrics(16.0f);        // ascent, descent, line height
//     const int glyph = font.glyph_index('A');          // look the codepoint up once
//     const GlyphMetrics g = font.glyph_metrics(glyph, m.scale);
//
// **Sizes are in pixels from ascent to descent**, not em sizes. `metrics(16)`
// gives a font whose tallest letter to lowest tail spans exactly 16 pixels,
// because that is how `stbtt_ScaleForPixelHeight` is defined — measured and
// confirmed rather than assumed, since the other plausible definition differs
// by the line gap and would make every line overlap slightly.
//
// **A glyph index is not a codepoint.** Looking up 'A' in the font's character
// map is a search; doing it once and passing the index around afterwards is
// why `glyph_index()` is separate from everything that takes one.
//
// How it connects: [GlyphAtlas](glyph_atlas.h) asks it to rasterise, and
// [text.h](text.h) asks it for advances and kerning. Nothing else should need
// it directly.
//
// **A caveat worth knowing, from the library's own header:** stb_truetype does
// no range checking on the offsets inside a font file, so a deliberately
// corrupt font can make it read arbitrary memory. For fonts shipped with a
// game that is fine. A game that ever loads a font from somewhere a player
// controls — a mod, a download — needs something else, or a sandbox.

#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string_view>
#include <vector>

namespace d1::render2d {

// Everything about a font at one pixel size that does not depend on which
// character you are asking about.
struct FontMetrics {
    float scale       = 0.0f;  // multiply the font's internal units by this
    float ascent      = 0.0f;  // above the baseline, positive
    float descent     = 0.0f;  // below the baseline, **negative**
    float line_gap    = 0.0f;  // the font's own suggested extra leading
    float line_height = 0.0f;  // ascent - descent + line_gap
};

// One character at one size. The box is measured from the **baseline**, with y
// growing downward, so `box_y0` is negative for anything that reaches above
// the line — which is almost everything.
struct GlyphMetrics {
    float advance = 0.0f;  // how far the pen moves afterwards
    int   box_x0  = 0;
    int   box_y0  = 0;
    int   box_x1  = 0;
    int   box_y1  = 0;

    int width() const { return box_x1 - box_x0; }
    int height() const { return box_y1 - box_y0; }

    // True for a space, which has an advance and no shape. The atlas must not
    // try to allocate a rectangle for one — measured, and a real case rather
    // than an error.
    bool blank() const { return width() <= 0 || height() <= 0; }
};

class Font {
public:
    Font();
    ~Font();

    Font(Font&&) noexcept;
    Font& operator=(Font&&) noexcept;
    Font(const Font&)            = delete;
    Font& operator=(const Font&) = delete;

    // Reads the file and takes ownership of the bytes. Failure is logged and
    // reports `ok() == false` rather than throwing, as everywhere else here.
    static Font from_file(const std::filesystem::path& path);

    // For a font already in memory — embedded in the executable, or loaded by
    // something else. The bytes are copied, because stb_truetype reads from
    // them for the lifetime of the font and a caller's buffer going out of
    // scope would be a use-after-free with no visible cause.
    static Font from_memory(const std::uint8_t* data, size_t bytes);

    bool ok() const;

    // How many fonts are packed into the file. Almost always one; a `.ttc`
    // collection holds several.
    int font_count() const;

    FontMetrics metrics(float pixel_height) const;

    // The font's own index for a character, or 0 — which is the "missing
    // glyph" box — if it has none. Look it up once and keep it.
    int glyph_index(std::uint32_t codepoint) const;

    GlyphMetrics glyph_metrics(int glyph, float scale) const;

    // How much closer the second glyph sits to the first. Usually zero or
    // negative, and zero for every pair in a font with no kerning table.
    float kerning(int first, int second, float scale) const;

    // Draws the glyph into `out`, one byte of coverage per pixel, `width` by
    // `height` with `stride` bytes between rows. The size wanted is whatever
    // `glyph_metrics().width()` and `height()` said; anything else crops.
    void rasterise(int glyph, float scale, std::uint8_t* out, int width, int height,
                   int stride) const;

    // The bytes, in case something else needs them. Owned here.
    const std::vector<std::uint8_t>& data() const { return data_; }

private:
    // stbtt_fontinfo by pointer, so stb_truetype.h stays out of this header
    // and out of everything that includes it.
    struct Info;

    std::vector<std::uint8_t> data_;
    std::unique_ptr<Info>     info_;
};

}  // namespace d1::render2d
