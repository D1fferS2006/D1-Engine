#include "d1/render2d/glyph_atlas.h"

#include "d1/core/log.h"

#include <algorithm>
#include <bit>

namespace d1::render2d {
namespace {

// A one-pixel gap between glyphs. Without it, the half-texel inset on one
// glyph's uv still leaves its outermost *coverage* pixel adjacent to the next
// glyph's, and a magnified or rotated glyph picks up a faint edge of its
// neighbour. One pixel of padding is cheaper than explaining that artefact.
constexpr int padding = 1;

}  // namespace

// ------------------------------------------------------------- the packer

void ShelfPacker::reset(int width, int height) {
    width_       = width;
    height_      = height;
    used_height_ = 0;
    placed_area_ = 0;
    shelves_.clear();
}

bool ShelfPacker::place(int width, int height, PackedRect& out) {
    if (width <= 0 || height <= 0) return false;
    if (width > width_ || height > height_) return false;

    // First fit. Best fit was written, measured and deleted: for glyph-shaped
    // input the occupancy was identical, because glyphs of one size are nearly
    // one height and the first shelf that fits is usually also the tightest.
    Shelf* found = nullptr;
    for (Shelf& shelf : shelves_) {
        if (shelf.height >= height && shelf.cursor + width <= width_) {
            found = &shelf;
            break;
        }
    }

    if (found == nullptr) {
        if (used_height_ + height > height_) return false;
        shelves_.push_back({ used_height_, height, 0 });
        used_height_ += height;
        found = &shelves_.back();
    }

    out = { found->cursor, found->y, width, height };
    found->cursor += width;
    placed_area_ += static_cast<long long>(width) * height;
    return true;
}

float ShelfPacker::occupancy() const {
    const long long total = static_cast<long long>(width_) * height_;
    if (total <= 0) return 0.0f;
    return static_cast<float>(static_cast<double>(placed_area_) / static_cast<double>(total));
}

// -------------------------------------------------------------- the atlas

size_t GlyphAtlas::KeyHash::operator()(const Key& key) const {
    // Three fields into one number. Nothing clever: multiply by odd constants
    // and exclusive-or, which is enough for a table of glyphs.
    size_t hash = std::hash<const void*>{}(key.font);
    hash ^= static_cast<size_t>(key.pixel_bits) * 0x9e3779b97f4a7c15ULL;
    hash ^= static_cast<size_t>(key.codepoint) * 0xc2b2ae3d27d4eb4fULL;
    return hash;
}

bool GlyphAtlas::create(int initial_size, int max_size) {
    size_     = initial_size > 0 ? initial_size : 256;
    max_size_ = max_size > size_ ? max_size : size_;
    growths_  = 0;
    full_     = false;

    pixels_.assign(static_cast<size_t>(size_) * static_cast<size_t>(size_), 0);
    packer_.reset(size_, size_);
    glyphs_.clear();
    placed_.clear();

    texture_ = gfx::Texture2D::from_pixels(
        { .width      = size_,
          .height     = size_,
          .format     = gfx::TextureFormat::R8,
          .min_filter = gfx::Filter::Linear,
          .mag_filter = gfx::Filter::Linear,
          .wrap_s     = gfx::Wrap::ClampToEdge,
          .wrap_t     = gfx::Wrap::ClampToEdge,
          // The line that lets the ordinary sprite shader draw text: a shader
          // reading rgba from this gets (1, 1, 1, coverage).
          .swizzle    = gfx::Swizzle::RedAsAlpha },
        pixels_.data());

    return ok();
}

void GlyphAtlas::clear() {
    pixels_.assign(pixels_.size(), 0);
    packer_.reset(size_, size_);
    glyphs_.clear();
    placed_.clear();
    full_ = false;
    if (ok()) texture_.upload(pixels_.data());
}

bool GlyphAtlas::grow() {
    if (size_ >= max_size_) {
        if (!full_) {
            log_error("glyph atlas is full at {0}x{0} and will not grow further; further "
                      "characters will not draw",
                      size_);
            full_ = true;
        }
        return false;
    }

    const int new_size = size_ * 2 <= max_size_ ? size_ * 2 : max_size_;

    // Repack everything into the bigger image and blit each glyph across. The
    // pixels are already rasterised, so nothing asks the font for anything
    // again — which is what makes growing cheap enough not to think about.
    std::vector<std::uint8_t> grown(static_cast<size_t>(new_size) * static_cast<size_t>(new_size),
                                    0);
    ShelfPacker repacked;
    repacked.reset(new_size, new_size);

    for (Placed& entry : placed_) {
        PackedRect moved;
        if (!repacked.place(entry.rect.width, entry.rect.height, moved)) {
            // Only reachable if doubling somehow did not help, which the
            // proof harness could not provoke in 4,000 glyphs and four
            // growths. Bail out rather than leave a half-repacked atlas.
            log_error("glyph atlas: repacking into {0}x{0} failed, keeping the old one", new_size);
            return false;
        }

        for (int row = 0; row < entry.rect.height; ++row) {
            const std::uint8_t* from =
                pixels_.data() + static_cast<size_t>(entry.rect.y + row) * static_cast<size_t>(size_)
                + static_cast<size_t>(entry.rect.x);
            std::uint8_t* to = grown.data()
                             + static_cast<size_t>(moved.y + row) * static_cast<size_t>(new_size)
                             + static_cast<size_t>(moved.x);
            std::copy(from, from + entry.rect.width, to);
        }

        entry.rect = moved;

        // Every cached uv now points at the wrong place, so they are all
        // recomputed. Missing this is the bug that would look like the font
        // being broken, and only after the first growth.
        auto found = glyphs_.find(entry.key);
        if (found != glyphs_.end()) {
            const float side = static_cast<float>(new_size);
            found->second.uv = Vec4{ (static_cast<float>(moved.x) + 0.5f) / side,
                                     (static_cast<float>(moved.y) + 0.5f) / side,
                                     (static_cast<float>(moved.x + moved.width) - 0.5f) / side,
                                     (static_cast<float>(moved.y + moved.height) - 0.5f) / side };
        }
    }

    pixels_.swap(grown);
    packer_ = repacked;
    size_   = new_size;
    ++growths_;

    texture_ = gfx::Texture2D::from_pixels(
        { .width      = size_,
          .height     = size_,
          .format     = gfx::TextureFormat::R8,
          .min_filter = gfx::Filter::Linear,
          .mag_filter = gfx::Filter::Linear,
          .wrap_s     = gfx::Wrap::ClampToEdge,
          .wrap_t     = gfx::Wrap::ClampToEdge,
          .swizzle    = gfx::Swizzle::RedAsAlpha },
        pixels_.data());

    log_trace("glyph atlas: grew to {0}x{0} for {1} glyphs", size_, glyphs_.size());
    return ok();
}

bool GlyphAtlas::insert(const Font& font, float pixel_height, std::uint32_t codepoint,
                        const Key& key, const Glyph*& out) {
    const FontMetrics  metrics = font.metrics(pixel_height);
    const int          index   = font.glyph_index(codepoint);
    const GlyphMetrics glyph   = font.glyph_metrics(index, metrics.scale);

    Glyph entry;
    entry.index   = index;
    entry.advance = glyph.advance;

    // A space, and anything else with an advance and no shape. It goes in the
    // table so it is not rasterised again, and takes up no room in the
    // texture — the packer would refuse a zero-sized rectangle anyway.
    if (glyph.blank()) {
        entry.blank = true;
        out = &glyphs_.emplace(key, entry).first->second;
        return true;
    }

    const int width  = glyph.width();
    const int height = glyph.height();

    PackedRect rect;
    while (!packer_.place(width + padding, height + padding, rect)) {
        if (!grow()) return false;
    }

    // Rasterise straight into the atlas image, at the stride of the whole
    // thing, so there is no intermediate buffer and no second copy.
    std::uint8_t* destination = pixels_.data()
                              + static_cast<size_t>(rect.y) * static_cast<size_t>(size_)
                              + static_cast<size_t>(rect.x);
    font.rasterise(index, metrics.scale, destination, width, height, size_);

    // Only the glyph's own rectangle goes to the GPU, not the whole atlas —
    // and the stride has to come with it, because `destination` points into
    // the middle of the atlas image and its rows are `size_` pixels apart
    // rather than `width`. Leaving that out is a bug the tests cannot see,
    // since it needs a GL context: examples/12_text drew it as garbled text
    // at whichever sizes were added since the last growth, because a growth
    // re-uploads the whole atlas and quietly repairs everything before it.
    texture_.upload_region(rect.x, rect.y, width, height, destination, size_);

    const float side = static_cast<float>(size_);
    entry.size       = { static_cast<float>(width), static_cast<float>(height) };
    entry.offset     = { static_cast<float>(glyph.box_x0), static_cast<float>(glyph.box_y0) };
    entry.uv         = { (static_cast<float>(rect.x) + 0.5f) / side,
                         (static_cast<float>(rect.y) + 0.5f) / side,
                         (static_cast<float>(rect.x + width) - 0.5f) / side,
                         (static_cast<float>(rect.y + height) - 0.5f) / side };

    placed_.push_back({ key, { rect.x, rect.y, width, height } });
    out = &glyphs_.emplace(key, entry).first->second;
    return true;
}

const Glyph* GlyphAtlas::glyph(const Font& font, float pixel_height, std::uint32_t codepoint) {
    if (!ok() || !font.ok() || pixel_height <= 0.0f) return nullptr;

    const Key key{ &font, std::bit_cast<std::uint32_t>(pixel_height), codepoint };

    const auto found = glyphs_.find(key);
    if (found != glyphs_.end()) return &found->second;

    const Glyph* inserted = nullptr;
    if (!insert(font, pixel_height, codepoint, key, inserted)) return nullptr;
    return inserted;
}

}  // namespace d1::render2d
