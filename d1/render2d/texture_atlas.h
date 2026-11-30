// d1/render2d/texture_atlas.h
//
// What it does: turns "cell 7 of this sprite sheet" into the four texture
// coordinates a quad needs.
//
// Why it exists: a sprite batch can only merge draws that share a texture, so
// how many textures a frame touches decides how fast it is. One sheet holding
// a hundred sprites is one texture; a hundred separate images are a hundred
// batch breaks. Packing them is therefore not a space optimisation, it is
// *the* optimisation — measured at 57x on this machine.
//
// That makes the atlas half of step 11 rather than a nicety, and it means the
// interesting part is a few lines of arithmetic: which texels a cell covers,
// and where exactly inside them to sample.
//
// **The half-texel inset is the whole reason this is not a one-liner.** A
// region covering texels 0..15 of a 32-wide texture does *not* run from u=0 to
// u=16/32. OpenGL puts texel centres at (i + 0.5) / width, so u = 16/32 lands
// exactly on the boundary between texel 15 and texel 16 — and with linear
// filtering, sampling a boundary averages the texels either side of it. Texel
// 16 belongs to the *next* sprite, so the right-hand column of every sprite
// comes out half-mixed with its neighbour. That is the bleeding you see as a
// one-pixel seam of the wrong colour along a sprite's edge.
//
// So uv() insets by half a texel, landing on the centres of the first and last
// texels of the region. uv_exact() does not, for the cases where that is
// wanted: a region that covers the whole texture, or a sheet drawn with
// Filter::Nearest at exactly 1:1, where no averaging happens anyway.
//
// **Regions are in pixels from the top-left**, which is how every sprite sheet
// is drawn and described, and v increases *downward* through the rows as they
// were uploaded. Pair that with math/mat.h's ortho_2d(), whose y also points
// down, and a sheet comes out the right way up with no flipping anywhere.
//
// How to use it:
//
//     TextureAtlas sheet = TextureAtlas::from_grid(texture, 16, 16);
//     batch.draw({ .texture = sheet.texture(),
//                  .centre  = { 100.0f, 100.0f },
//                  .size    = { 64.0f, 64.0f },
//                  .uv_rect = sheet.uv(7) });
//
// How it connects: produces the `uv_rect` a render2d::Sprite carries, and
// optionally holds a pointer to the gfx::Texture2D the regions are in so a
// game can hand both to the batcher together.
//
// **The size is a number here, not a texture.** An atlas is built from a width
// and a height, and attaching the texture is separate — `from_grid(texture,
// ...)` is a convenience that reads the size off one. That is deliberate and it
// is the same reasoning that keeps OpenGL out of gfx::Camera: with the
// arithmetic separated from the GL object, every one of these lines is tested
// with no window and no driver. It is also what an asset pipeline wants, since
// it knows a sheet's layout before the pixels ever reach the GPU.
//
// **Loading the image is not here.** An atlas built from separate PNG files
// needs image decoding, which stb_image is since step 19 — and a packer, which
// only makes sense once there are images to pack. Naming regions belongs with
// the asset registry for the same reason. What is here is the part every one of
// those needs underneath: a texture, its sub-rectangles, and their uvs.

#pragma once

#include "d1/gfx/texture.h"
#include "d1/math/vec.h"

#include <vector>

namespace d1::render2d {

// One sub-rectangle of a texture, in pixels from the top-left of the image as
// it was uploaded.
struct AtlasRegion {
    int x      = 0;
    int y      = 0;
    int width  = 0;
    int height = 0;
};

class TextureAtlas {
public:
    TextureAtlas() = default;

    // Equal cells, left to right and then top to bottom, which is what a
    // sprite sheet is. Cells that would hang off the right or bottom edge are
    // not added, so a 30x30 sheet with 16x16 cells gives one cell rather than
    // four, three of which would sample past the edge.
    static TextureAtlas from_grid(int texture_width, int texture_height, int cell_width,
                                  int cell_height);

    // The same, taking the size off a texture and attaching it. What a game
    // calls; the form above is what it calls through to.
    static TextureAtlas from_grid(const gfx::Texture2D& texture, int cell_width,
                                  int cell_height);

    // One region covering everything. The form for a sprite that has a texture
    // of its own, so a game can treat both the same way.
    static TextureAtlas from_texture(const gfx::Texture2D& texture);

    // Empty, for a sheet whose cells are not a uniform grid. Regions are then
    // added by hand.
    static TextureAtlas from_size(int texture_width, int texture_height);

    // Attaches the texture the regions are in. Logs if its size is not the
    // size the atlas was built for, because every uv is already wrong by then
    // and this is the only place that can notice.
    void set_texture(const gfx::Texture2D& texture);

    // Appends and returns its index. Regions are not checked against each
    // other — overlapping them is legal and is how a sheet shares pixels
    // between two sprites on purpose.
    int add(const AtlasRegion& region);

    // The texture coordinates for a region, inset by half a texel so linear
    // filtering cannot reach into the neighbouring region. This is the one to
    // use. An index outside the atlas returns the whole texture, which draws
    // something obviously wrong rather than reading past the end of a vector.
    Vec4 uv(int index) const;

    // The same without the inset: the region's exact edges. Right for a region
    // that covers the whole texture, and for Filter::Nearest at 1:1.
    Vec4 uv_exact(int index) const;

    const AtlasRegion& region(int index) const;

    int  count() const { return static_cast<int>(regions_.size()); }
    bool empty() const { return regions_.empty(); }

    // How many cells a from_grid() atlas made in each direction. Zero for an
    // atlas built any other way — a game walking a sheet by row and column
    // wants these, and computing them from count() alone is not possible.
    int columns() const { return columns_; }
    int rows() const { return rows_; }

    // The texture these regions are in. This is what goes into a Sprite, and
    // the atlas does not own it: the texture must outlive the atlas.
    const gfx::Texture2D* texture() const { return texture_; }

    int texture_width() const { return width_; }
    int texture_height() const { return height_; }

private:
    const gfx::Texture2D*    texture_ = nullptr;
    int                      width_   = 0;
    int                      height_  = 0;
    int                      columns_ = 0;
    int                      rows_    = 0;
    std::vector<AtlasRegion> regions_;
};

}  // namespace d1::render2d
