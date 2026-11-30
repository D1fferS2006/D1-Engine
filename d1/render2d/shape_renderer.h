// d1/render2d/shape_renderer.h
//
// What it does: draws circles, rectangles, rounded rectangles, lines and
// polygons — filled or outlined, anti-aliased, at any zoom.
//
// Why it exists: every example so far has wanted a shape and faked one.
// `12_text` draws its panels and its wrap line by stretching a one-pixel white
// texture, `11_sprites` did the same for its backdrop, and neither can draw a
// circle at all. A stretched texel is fine for an axis-aligned rectangle and
// nothing else.
//
// **The edge is computed per pixel, not built out of triangles.** That was the
// design question of this step and it was settled by measurement, not taste.
// The alternative was to tessellate — a circle becomes a fan, a smooth edge
// becomes a ring of fading triangles — which has one real attraction: no new
// shader, so shapes would batch together with sprites and text into a single
// draw call. Three measurements killed it:
//
//   - **Matching this edge costs about 100x the vertices.** Against ground
//     truth (a 200-pixel circle, 32x32 supersampled), the field below is off
//     by at most 0.044 of a pixel's coverage using **four** vertices. A fan
//     needs **385** to reach 0.048, and a one-pixel outline needs 384 and
//     still never gets there — it plateaus at 0.082 against this one's 0.074.
//   - **A flush costs 4.3 us**, fitted over 1 to 256 flushes. That is what
//     being a second batch actually costs, and it is worth knowing that the
//     plan expected 0.63 us: that figure, from step 11, is the marginal cost
//     of an extra *draw call inside* a flush, not of a flush. Seven times out.
//   - **So the trade is 4.3 us against 22.** Drawing the same picture both
//     ways, with the fan's segment count chosen per radius so it is not being
//     over-tessellated, the fan is 1.3x slower at ten small circles and 6.1x
//     slower at two hundred medium ones — 0.716 ms against 0.117 ms, and 936
//     KB a frame of vertices against 78 KB. Staying in one batch saves one
//     flush and costs five to a hundred and forty times that.
//
// So shapes are their own shader and their own batch. They do **not** merge
// with sprites or text; they merge with each other, and a frame of a thousand
// shapes is one draw call.
//
// **Every shape here is a rounded box.** One distance function does all of it:
//
//     circle radius R    box = (0, 0)          radius = R
//     rounded rect       box = half size - c   radius = c
//     plain rect         box = half size       radius = 0
//     line, thickness t  box = (half length,0) radius = t/2
//
// which is why there is one shader with no branches over shape type, and why a
// zero-length line comes out as a dot without a special case. A polygon is the
// exception — it has no closed-form field, so it arrives triangulated and its
// triangles are drawn solid. See `polygon()` for what that costs.
//
// **Anti-aliasing is in pixels, not in units**, because the shader divides the
// distance by `fwidth`. That is what makes the edge exactly one pixel wide
// whether the shape is drawn at 1:1 under `ortho_2d()` or through a camera
// zoomed 50x in or out — a tessellated circle would have to be rebuilt for
// every zoom to manage the same thing. The quads are expanded to fit that band
// using [pixels_per_unit()](#pixels_per_unit), which is why `flush()` wants to
// know the viewport.
//
// How to use it — queue during the frame, flush once, like SpriteBatch and
// [gfx/DebugDraw](../gfx/debug_draw.h):
//
//     ShapeRenderer shapes;
//     shapes.create();
//     // ... each frame:
//     shapes.circle({ 100.0f, 80.0f }, 24.0f, { .colour = red, .layer = 2 });
//     shapes.rect({ 200.0f, 80.0f }, { 120.0f, 40.0f },
//                 { .colour = blue }, 8.0f);          // rounded corners
//     shapes.line({ 0.0f, 0.0f }, { 50.0f, 50.0f }, 2.0f, { .stroke = 0 });
//     shapes.flush(ortho_2d(float(width), float(height)), width, height);
//
// Unlike SpriteBatch this takes a method per shape rather than one `draw()`
// over a struct. Five shapes with five different parameter sets do not share a
// sensible struct, and `circle(centre, radius)` says what it draws where a
// `Shape` with a `box` and a `radius` and an unused `points` range would not.
//
// **Ordering works exactly as it does for sprites**: `layer` first, then the
// order things were queued, with the same clamped -256..255 range and the same
// counting sort. Shapes and sprites cannot merge, so a frame that interleaves
// them alternates flushes — at 4.3 us each that is affordable, and it is
// deliberately visible in the calling code rather than hidden.

// **A layer sorts within this renderer and says nothing about another one.**
// `ShapeRenderer` and `SpriteBatch` each sort their own queue, so when a
// program uses both — which anything with shapes and text does — what decides
// whether the text lands on top of a panel is **which flush() ran last**, not
// which layer number was larger. The engine's own answer is *shapes first,
// then text*: `ui::Context` has flushed them in that order since step 17, once
// per window layer. Step 20a's example was written the other way round and the
// picture said so at once — a heading came out nearly invisible under its own
// panel, and a sprite was painted across the frame counter.

#pragma once

#include "d1/gfx/buffer.h"
#include "d1/gfx/render_state.h"
#include "d1/gfx/shader.h"
#include "d1/gfx/vertex_array.h"
#include "d1/math/mat.h"
#include "d1/math/vec.h"

#include <cstdint>
#include <span>
#include <vector>

namespace d1::gfx {
class Camera;
}

namespace d1::render2d {

// Shapes share the sprite layer range and the sprite ordering rule, so that
// "layer 3" means the same thing whichever renderer drew it.
inline constexpr int shape_min_layer = -256;
inline constexpr int shape_max_layer = 255;
inline constexpr int shape_layer_count = shape_max_layer - shape_min_layer + 1;

// How wide the anti-aliased band is, in pixels, and therefore how far past the
// shape its quad has to reach. One pixel of band needs half a pixel each side;
// the rest is slack, because a quad one pixel too big costs a few transparent
// fragments and a quad one pixel too small cuts the edge off visibly.
inline constexpr float shape_aa_pixels = 2.0f;

// What every shape call takes.
struct ShapeStyle {
    Vec4 colour{ 1.0f, 1.0f, 1.0f, 1.0f };

    // Lower draws first. Clamped to shape_min_layer..shape_max_layer, the same
    // as a sprite's, because a dropped shape is harder to notice than a
    // misplaced one.
    int layer = 0;

    // Outline width, in the same units as the shape. **Zero or less fills it**
    // — which means the default is filled, and `.stroke = 1.0f` outlines. A
    // stroke straddles the edge, half either side, so a stroked circle of
    // radius 10 with a stroke of 2 runs from radius 9 to radius 11.
    float stroke = 0.0f;
};

// What one corner becomes on the GPU.
//
// `local` is the corner in the shape's own frame — unrotated, centred on the
// shape — and it is the only one of these that varies across a shape. The
// other three describe the shape itself and are the same at every corner,
// which is why the shader takes them `flat`: no interpolation, and the
// fragment shader reads exactly what was written.
struct ShapeVertex {
    Vec2          position;  // where the corner goes, after rotation
    Vec2          local;     // the same corner in the shape's own frame
    Vec2          box;       // half-extent of the straight part
    float         radius;    // corner radius
    float         stroke;    // < 0 fills
    std::uint32_t colour;
};
static_assert(sizeof(ShapeVertex) == 36, "the vertex layout in the .cpp assumes this is packed");

// One shape, as queued, before it is anything on the GPU.
//
// The rounded-box fields describe every shape except a polygon. A polygon has
// no closed-form distance field, so it is triangulated by `polygon()` and
// lands here as a range in the batch's corner list instead — `triangles`
// being non-zero is what says to read those rather than these.
struct QueuedShape {
    Vec2  centre{ 0.0f, 0.0f };
    float rotation = 0.0f;
    Vec2  box{ 0.0f, 0.0f };
    float radius = 0.0f;

    std::uint32_t first_corner = 0;  // into the batch's corner list, 3 per triangle
    std::uint32_t triangles    = 0;  // 0 means this is a rounded box

    float         stroke = -1.0f;    // < 0 fills
    std::uint32_t colour = 0xFFFFFFFFu;
    int           layer  = 0;
};

// ---------------------------------------------------------------------------
// The decisions, as plain functions. No OpenGL, no state, no window — so all
// of this is tested without a context, the same split as SpriteBatch.

// The signed distance from `p` to a box of half-extent `b` with corners
// rounded by `r`, negative inside. The whole renderer is this function: the
// shader computes it per pixel, and everything below computes how much room it
// needs. Both spellings are the same six operations, which is the point —
// there is one formula and two places that agree about it.
float rounded_box_distance(Vec2 p, Vec2 box, float radius);

// How many pixels one unit of world space covers under this matrix and
// viewport — the larger of the two axes when they disagree.
//
// It exists because the anti-aliased band is one pixel wide and the quad has
// to contain it. At 1:1 under ortho_2d() this is 1 and the margin is a pixel;
// zoomed out to a tenth, one pixel is ten units and a quad expanded by one
// unit would cut the band off — which is exactly when aliasing is ugliest.
float pixels_per_unit(const Mat4& view_projection, int viewport_width, int viewport_height);

// How far past `box + radius` a shape's quad has to reach: the stroke sticks
// out by half its width, and the anti-aliased band by shape_aa_pixels.
float shape_margin(float stroke, float pixels_per_unit_value);

// What each shape call *amounts to*, once it is a rounded box. Split out from
// the methods below so that the clamping and the degenerate cases can be
// checked with no GL context — the same split that puts write_quad() beside
// SpriteBatch rather than inside it.
//
// These do not police their arguments; the methods do. A circle of radius zero
// described here is a circle of radius zero, where `ShapeRenderer::circle()`
// declines to queue it.
QueuedShape make_circle(Vec2 centre, float radius, const ShapeStyle& style);
QueuedShape make_rect(Vec2 centre, Vec2 size, const ShapeStyle& style,
                      float corner_radius = 0.0f, float rotation = 0.0f);
QueuedShape make_line(Vec2 from, Vec2 to, float thickness, const ShapeStyle& style);

// Sorts in place by layer, keeping shapes within a layer in the order they
// were queued. The same counting sort as sprites, for the same reasons.
void sort_shapes_by_layer(std::vector<QueuedShape>& shapes, std::vector<QueuedShape>& scratch);

// The four corners of one rounded-box shape, in the same winding as a sprite's
// quad. `margin` comes from shape_margin() and pushes every corner outward.
void write_shape_quad(const QueuedShape& shape, float margin, ShapeVertex out[4]);

// Breaks a simple polygon into triangles by ear clipping, writing three
// indices into `points` per triangle. Handles clockwise and counter-clockwise
// input, and concave outlines.
//
// **It always terminates and it never lies about how many triangles it made.**
// A self-intersecting outline has no ear-clipping answer at all, so rather
// than loop forever looking for one it gives up and fans the rest from one
// corner — wrong-looking, bounded, and never a hang. A polygon of n points
// yields at most n - 2 triangles; fewer means points were collinear or
// repeated and were dropped.
void triangulate_polygon(std::span<const Vec2> points, std::vector<std::uint32_t>& out_indices);

// Twice the signed area, positive when the points wind counter-clockwise in a
// y-up frame. Under ortho_2d(), whose y points down, the sign reads the other
// way — which matters to nobody here, because the triangulator only uses it to
// decide which way round to walk.
float polygon_area2(std::span<const Vec2> points);

// ---------------------------------------------------------------------------

class ShapeRenderer {
public:
    ShapeRenderer() = default;

    // Loads the shader and allocates the buffers. Needs a GL context, so it is
    // not the constructor — the same reason gfx/VertexArray has create().
    // `initial_capacity` is in vertices and grows by doubling.
    bool create(int initial_capacity = 4096);

    bool ok() const { return shader_.ok() && array_.ok(); }

    // --- the shapes ---------------------------------------------------------

    // A circle is a rounded box with no straight part at all.
    void circle(Vec2 centre, float radius, const ShapeStyle& style = {});

    // `corner_radius` is clamped to half the smaller side, so asking for more
    // rounding than the rectangle can hold gives a capsule rather than an
    // inside-out shape. `rotation` is radians about the centre, turning +x
    // toward +y — clockwise on screen under ortho_2d(), like a sprite's.
    void rect(Vec2 centre, Vec2 size, const ShapeStyle& style = {},
              float corner_radius = 0.0f, float rotation = 0.0f);

    // A capsule: `thickness` wide, with round caps, so the ends stick out by
    // half the thickness. A zero-length line is a dot of that diameter, which
    // falls out of the field rather than being special-cased.
    void line(Vec2 from, Vec2 to, float thickness, const ShapeStyle& style = {});

    // Filled when `style.stroke` is zero or less, and **its edges are hard**:
    // a triangulated fill has no distance field to anti-alias against. To
    // soften it, stroke the same outline in the same colour afterwards — one
    // extra call, and the capsules cover the staircase.
    //
    // With a stroke it draws the outline instead, as a closed polyline. Fewer
    // than three points draw nothing.
    void polygon(std::span<const Vec2> points, const ShapeStyle& style = {});

    // One capsule per segment, so joins are round and need no mitring. Two
    // overlapping capsules at a join blend twice where they overlap, which is
    // invisible at full alpha and shows as a brighter dot below it.
    void polyline(std::span<const Vec2> points, float thickness, bool closed = false,
                  const ShapeStyle& style = {});

    // --- drawing ------------------------------------------------------------

    // Sorts, builds, uploads and draws everything queued, then empties the
    // queue. The viewport is needed for the anti-aliasing margin — see
    // pixels_per_unit(). Everything queued becomes **one draw call**.
    void flush(const Mat4& view_projection, int viewport_width, int viewport_height,
               gfx::BlendMode blend = gfx::BlendMode::Alpha);

    // The same, for a camera, which knows its own viewport.
    void flush(const gfx::Camera& camera, gfx::BlendMode blend = gfx::BlendMode::Alpha);

    // Throws the queue away without drawing it.
    void clear();

    size_t queued() const { return shapes_.size(); }

    // What the last flush did. `draw_calls` is 0 or 1 and is here so that an
    // example can show the number rather than claim it.
    size_t last_draw_calls() const { return last_draw_calls_; }
    size_t last_shapes() const { return last_shapes_; }
    size_t last_vertices() const { return last_vertices_; }
    size_t capacity() const { return capacity_; }

private:
    void reserve_capacity(size_t vertices);

    gfx::Shader      shader_;
    gfx::Buffer      vertices_;
    gfx::Buffer      indices_;
    gfx::VertexArray array_;

    std::vector<QueuedShape>   shapes_;
    std::vector<QueuedShape>   scratch_;   // the counting sort's output half
    std::vector<Vec2>          corners_;   // triangulated polygons live here
    std::vector<ShapeVertex>   built_;
    std::vector<std::uint32_t> built_indices_;
    std::vector<std::uint32_t> scratch_indices_;

    size_t capacity_        = 0;
    size_t last_draw_calls_ = 0;
    size_t last_shapes_     = 0;
    size_t last_vertices_   = 0;
};

}  // namespace d1::render2d
