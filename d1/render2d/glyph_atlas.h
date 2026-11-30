// d1/render2d/glyph_atlas.h
//
// What it does: keeps every glyph anyone has asked for in one texture, and
// tells you where each one is. Ask for a character at a size, get back a uv
// rectangle and the numbers needed to place it.
//
// Why it exists: for the same reason [TextureAtlas](texture_atlas.h) does. A
// batch can only merge draws that share a texture, so a page of text is one
// draw call if every letter is in one texture and one draw call *per letter*
// if they are not. That is the 57x measured in step 11, and text is where it
// matters most — a paragraph is hundreds of quads.
//
// **Glyphs arrive on demand, and the atlas grows.** Nothing is declared up
// front: no character set, no list of sizes. The first time something asks for
// 'ä' at 19 pixels it is rasterised and packed, and every frame after that it
// is a lookup. When the texture fills, it doubles and everything is repacked.
// The alternative — baking a declared character range at load — is simpler
// and fails the first time a game shows a name it did not anticipate.
//
// **Packing is shelves, and first fit, because best fit measurably gained
// nothing.** Rows of a fixed height, filled left to right; a glyph takes the
// first shelf it fits on, and opens a new one below if none does. Best fit —
// picking the shelf that wastes the least height — was written, measured and
// deleted: occupancy came out identical at 82% for one text size, 72% for two
// and 62% for a spread of eight to forty-eight pixels. Glyphs of one size are
// nearly one height, so the first shelf that fits usually *is* the best one.
//
// **One channel, read as white.** A glyph is coverage — how much of each pixel
// the letter covers — so the texture is `R8`, an eighth of the memory of RGBA.
// It is created with `Swizzle::RedAsAlpha`, which makes a shader see
// `(1, 1, 1, coverage)`, so [SpriteBatch](sprite_batch.h)'s ordinary shader
// draws text with no special case anywhere and text batches together with
// sprites.
//
// How to use it — normally through [text.h](text.h) rather than directly:
//
//     GlyphAtlas atlas;
//     atlas.create();
//     const Glyph* g = atlas.glyph(font, 16.0f, U'A');
//     if (g != nullptr) {
//         batch.draw({ .texture = atlas.texture(), .uv_rect = g->uv, ... });
//     }
//
// How it connects: asks [Font](font.h) to rasterise, hands uv rectangles to
// [SpriteBatch](sprite_batch.h), and is driven by [text.h](text.h). The packer
// below has no OpenGL in it and is tested on its own.

#pragma once

#include "d1/gfx/texture.h"
#include "d1/math/vec.h"
#include "d1/render2d/font.h"

#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

namespace d1::render2d {

// ---------------------------------------------------------------------------
// The packer. No OpenGL, no textures, no fonts — rectangles and arithmetic.

struct PackedRect {
    int x      = 0;
    int y      = 0;
    int width  = 0;
    int height = 0;
};

// One row of the atlas: a y, a height fixed by whatever opened it, and how far
// along it is already filled.
struct Shelf {
    int y      = 0;
    int height = 0;
    int cursor = 0;
};

class ShelfPacker {
public:
    void reset(int width, int height);

    // False when it will not fit at this size, which is the caller's cue to
    // grow and repack rather than an error. A width or height of zero is also
    // false: a space has no bitmap, and allocating nothing is not a placement.
    bool place(int width, int height, PackedRect& out);

    int width() const { return width_; }
    int height() const { return height_; }
    int used_height() const { return used_height_; }
    int shelf_count() const { return static_cast<int>(shelves_.size()); }

    // How much of the atlas is inside a placed rectangle, 0..1. Only useful
    // for looking at; nothing here decides anything by it.
    float occupancy() const;

private:
    int                width_       = 0;
    int                height_      = 0;
    int                used_height_ = 0;
    long long          placed_area_ = 0;
    std::vector<Shelf> shelves_;
};

// ---------------------------------------------------------------------------

// Where a glyph is in the texture, and how to put it on screen. `offset` is
// from the pen position on the baseline to the top-left of the quad, and its y
// is normally negative because most of a letter is above the line.
struct Glyph {
    Vec4  uv{};             // in the atlas texture, half-texel inset
    Vec2  size{};           // in pixels, as rasterised
    Vec2  offset{};         // baseline pen to the quad's top-left
    float advance = 0.0f;   // how far the pen moves afterwards
    int   index   = 0;      // the font's own glyph index, for kerning
    bool  blank   = false;  // a space: an advance and nothing to draw
};

class GlyphAtlas {
public:
    GlyphAtlas() = default;

    // Needs a GL context. `initial_size` is a side length in pixels and
    // doubles when full, so it is a starting point rather than a limit.
    bool create(int initial_size = 256, int max_size = 4096);

    bool ok() const { return texture_.ok(); }

    // The glyph, rasterising and packing it if this is the first time anyone
    // has asked. Null only if the font is unusable or the atlas has hit
    // `max_size` and cannot grow — at which point the log says so once.
    //
    // The pointer stays valid until `clear()`: an unordered_map keeps
    // references to its elements alive across insertion and rehashing, so
    // asking for more glyphs cannot move this one.
    const Glyph* glyph(const Font& font, float pixel_height, std::uint32_t codepoint);

    const gfx::Texture2D* texture() const { return &texture_; }

    int    size() const { return size_; }
    size_t glyph_count() const { return glyphs_.size(); }
    int    growths() const { return growths_; }
    float  occupancy() const { return packer_.occupancy(); }

    // Throws every cached glyph away and starts again at the current size.
    // Nothing needs this in a game; it is here so the example can show the
    // atlas filling up from empty.
    void clear();

private:
    // A glyph is identified by which font, what size, and which character.
    // Two fonts of the same size share this atlas, which is the point.
    struct Key {
        const Font*   font       = nullptr;
        std::uint32_t pixel_bits = 0;   // the float's bits, so 16.0 and 16.0 agree exactly
        std::uint32_t codepoint  = 0;

        bool operator==(const Key&) const = default;
    };

    struct KeyHash {
        size_t operator()(const Key& key) const;
    };

    bool grow();
    bool insert(const Font& font, float pixel_height, std::uint32_t codepoint, const Key& key,
                const Glyph*& out);

    gfx::Texture2D            texture_;
    std::vector<std::uint8_t> pixels_;   // the whole atlas, CPU side, one byte a pixel
    ShelfPacker               packer_;

    std::unordered_map<Key, Glyph, KeyHash> glyphs_;

    // What each glyph was packed as, so growth can repack and blit without
    // rasterising anything again.
    struct Placed {
        Key        key;
        PackedRect rect;
    };
    std::vector<Placed> placed_;

    int  size_     = 0;
    int  max_size_ = 0;
    int  growths_  = 0;
    bool full_     = false;   // hit max_size; logged once rather than every glyph
};

}  // namespace d1::render2d
