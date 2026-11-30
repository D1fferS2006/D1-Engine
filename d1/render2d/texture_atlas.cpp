#include "d1/render2d/texture_atlas.h"

#include "d1/core/log.h"

namespace d1::render2d {

namespace {

// The whole texture, as the answer to a question that had no valid one.
Vec4 whole_texture() {
    return Vec4{ 0.0f, 0.0f, 1.0f, 1.0f };
}

}  // namespace

TextureAtlas TextureAtlas::from_grid(int texture_width, int texture_height, int cell_width,
                                     int cell_height) {
    TextureAtlas atlas;
    atlas.width_  = texture_width;
    atlas.height_ = texture_height;

    if (cell_width <= 0 || cell_height <= 0) {
        log_error("atlas grid needs positive cells, got {}x{}", cell_width, cell_height);
        return atlas;
    }

    // Integer division on purpose: a cell that would hang off the edge is not
    // a cell. See the header.
    atlas.columns_ = texture_width / cell_width;
    atlas.rows_    = texture_height / cell_height;
    if (atlas.columns_ <= 0 || atlas.rows_ <= 0) {
        atlas.columns_ = 0;
        atlas.rows_    = 0;
        return atlas;
    }

    atlas.regions_.reserve(static_cast<size_t>(atlas.columns_) *
                           static_cast<size_t>(atlas.rows_));
    for (int row = 0; row < atlas.rows_; ++row) {
        for (int column = 0; column < atlas.columns_; ++column) {
            atlas.regions_.push_back({ column * cell_width, row * cell_height, cell_width,
                                       cell_height });
        }
    }
    return atlas;
}

TextureAtlas TextureAtlas::from_grid(const gfx::Texture2D& texture, int cell_width,
                                     int cell_height) {
    TextureAtlas atlas = from_grid(texture.width(), texture.height(), cell_width, cell_height);
    atlas.texture_     = &texture;
    return atlas;
}

TextureAtlas TextureAtlas::from_texture(const gfx::Texture2D& texture) {
    TextureAtlas atlas;
    atlas.texture_ = &texture;
    atlas.width_   = texture.width();
    atlas.height_  = texture.height();
    atlas.columns_ = 1;
    atlas.rows_    = 1;
    atlas.regions_.push_back({ 0, 0, atlas.width_, atlas.height_ });
    return atlas;
}

TextureAtlas TextureAtlas::from_size(int texture_width, int texture_height) {
    TextureAtlas atlas;
    atlas.width_  = texture_width;
    atlas.height_ = texture_height;
    return atlas;
}

void TextureAtlas::set_texture(const gfx::Texture2D& texture) {
    if (texture.width() != width_ || texture.height() != height_) {
        log_error("atlas was laid out for {}x{} but the texture is {}x{}, so every uv is wrong",
                  width_, height_, texture.width(), texture.height());
    }
    texture_ = &texture;
}

int TextureAtlas::add(const AtlasRegion& region) {
    regions_.push_back(region);
    // Adding by hand means this is no longer a grid, and saying it is 1xN
    // would be a lie a game could act on.
    columns_ = 0;
    rows_    = 0;
    return static_cast<int>(regions_.size()) - 1;
}

Vec4 TextureAtlas::uv(int index) const {
    if (index < 0 || index >= count() || width_ <= 0 || height_ <= 0) return whole_texture();

    const AtlasRegion& r = regions_[static_cast<size_t>(index)];
    const float        w = static_cast<float>(width_);
    const float        h = static_cast<float>(height_);

    // Half a texel in from each edge, which is the centre of the first and
    // last texel the region covers. A one-texel-wide region collapses to a
    // single point, which is correct: there is only one texel to sample.
    return Vec4{ (static_cast<float>(r.x) + 0.5f) / w,
                 (static_cast<float>(r.y) + 0.5f) / h,
                 (static_cast<float>(r.x + r.width) - 0.5f) / w,
                 (static_cast<float>(r.y + r.height) - 0.5f) / h };
}

Vec4 TextureAtlas::uv_exact(int index) const {
    if (index < 0 || index >= count() || width_ <= 0 || height_ <= 0) return whole_texture();

    const AtlasRegion& r = regions_[static_cast<size_t>(index)];
    const float        w = static_cast<float>(width_);
    const float        h = static_cast<float>(height_);

    return Vec4{ static_cast<float>(r.x) / w,
                 static_cast<float>(r.y) / h,
                 static_cast<float>(r.x + r.width) / w,
                 static_cast<float>(r.y + r.height) / h };
}

const AtlasRegion& TextureAtlas::region(int index) const {
    static const AtlasRegion nothing{};
    if (index < 0 || index >= count()) return nothing;
    return regions_[static_cast<size_t>(index)];
}

}  // namespace d1::render2d
