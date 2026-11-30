#include "d1/render2d/shape_renderer.h"

#include "d1/core/file.h"
#include "d1/core/log.h"
#include "d1/gfx/camera.h"
#include "d1/math/scalar.h"
#include "d1/render2d/sprite_batch.h"

#include <glad/gl.h>

#include <array>
#include <cmath>

namespace d1::render2d {
namespace {

gfx::VertexLayout shape_layout() {
    gfx::VertexLayout layout;
    layout.add(0, gfx::AttribType::Vec2)        // position
          .add(1, gfx::AttribType::Vec2)        // local
          .add(2, gfx::AttribType::Vec2)        // box
          .add(3, gfx::AttribType::Float)       // radius
          .add(4, gfx::AttribType::Float)       // stroke
          .add(5, gfx::AttribType::UByte4Norm); // colour
    return layout;
}

int bucket_of(int layer) {
    if (layer < shape_min_layer) return 0;
    if (layer > shape_max_layer) return shape_layer_count - 1;
    return layer - shape_min_layer;
}

// The same state a sprite draw wants, and for the same reasons: 2D order is
// the order the layer sort decided, so the depth buffer has no opinion, and a
// quad has no inside to cull.
gfx::RenderState shape_state(gfx::BlendMode blend) {
    gfx::RenderState state;
    state.depth_test  = gfx::DepthTest::Off;
    state.depth_write = false;
    state.cull        = gfx::CullMode::None;
    state.blend       = blend;
    return state;
}

// A polygon's triangles carry no distance field, so they are drawn as rounded
// boxes whose field says "deep inside" at every pixel. That is what this
// half-extent is for: one unit of local space against a billion means the
// distance is hugely negative everywhere on the triangle, coverage saturates
// at 1, and the shader needs no branch over shape type.
constexpr float solid_extent = 1.0e9f;

// Everything except a polygon ends up here: the fields that describe a rounded
// box, plus the style every call shares.
QueuedShape rounded_box_shape(Vec2 centre, float rotation, Vec2 box, float radius,
                              const ShapeStyle& style) {
    QueuedShape shape;
    shape.centre   = centre;
    shape.rotation = rotation;
    shape.box      = box;
    shape.radius   = radius;
    // Zero or less fills, which is what makes a default-constructed ShapeStyle
    // draw a solid shape. Stored as -1 so the shader has one test, not two.
    shape.stroke   = style.stroke > 0.0f ? style.stroke : -1.0f;
    shape.colour   = pack_colour(style.colour);
    shape.layer    = style.layer;
    return shape;
}

bool is_left_of(Vec2 a, Vec2 b, Vec2 p) {
    return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x) > 0.0f;
}

// Inside, or on an edge. Used by the ear test, where a point exactly on the
// triangle's boundary must count as inside — otherwise a repeated vertex looks
// like a valid ear and the clip produces a zero-area triangle.
bool in_triangle(Vec2 a, Vec2 b, Vec2 c, Vec2 p) {
    const float d0 = (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
    const float d1 = (c.x - b.x) * (p.y - b.y) - (c.y - b.y) * (p.x - b.x);
    const float d2 = (a.x - c.x) * (p.y - c.y) - (a.y - c.y) * (p.x - c.x);
    const bool has_negative = d0 < 0.0f || d1 < 0.0f || d2 < 0.0f;
    const bool has_positive = d0 > 0.0f || d1 > 0.0f || d2 > 0.0f;
    return !(has_negative && has_positive);
}

}  // namespace

// ---------------------------------------------------------------- decisions

float rounded_box_distance(Vec2 p, Vec2 box, float radius) {
    const float qx = std::fabs(p.x) - box.x;
    const float qy = std::fabs(p.y) - box.y;

    // Outside the straight part in at least one axis: the distance to the
    // nearest corner or edge, which is the length of the positive part of q.
    const float ox = qx > 0.0f ? qx : 0.0f;
    const float oy = qy > 0.0f ? qy : 0.0f;
    const float outside = std::sqrt(ox * ox + oy * oy);

    // Inside on both axes: the least distance to any edge, as a negative. The
    // two terms never both fire, which is why adding them works.
    const float inside = min(max(qx, qy), 0.0f);

    return outside + inside - radius;
}

float pixels_per_unit(const Mat4& view_projection, int viewport_width, int viewport_height) {
    // A point (x, y) leaves the matrix as column0 * x + column1 * y + column3,
    // so column 0 is how far clip space moves per unit of x and column 1 per
    // unit of y. Clip becomes pixels by halving and scaling by the viewport.
    const float half_w = static_cast<float>(viewport_width) * 0.5f;
    const float half_h = static_cast<float>(viewport_height) * 0.5f;

    const float ax = view_projection[0].x * half_w;
    const float ay = view_projection[0].y * half_h;
    const float bx = view_projection[1].x * half_w;
    const float by = view_projection[1].y * half_h;

    const float x_scale = std::sqrt(ax * ax + ay * ay);
    const float y_scale = std::sqrt(bx * bx + by * by);

    // The larger of the two. A non-uniform matrix would want a margin per axis;
    // taking the larger over-expands the quad on the narrow one, which costs a
    // few transparent fragments and never cuts an edge off.
    const float scale = max(x_scale, y_scale);

    // A degenerate matrix would otherwise divide by zero in shape_margin().
    return scale > 0.0f ? scale : 1.0f;
}

float shape_margin(float stroke, float pixels_per_unit_value) {
    const float half_stroke = stroke > 0.0f ? stroke * 0.5f : 0.0f;
    const float ppu = pixels_per_unit_value > 0.0f ? pixels_per_unit_value : 1.0f;
    return half_stroke + shape_aa_pixels / ppu;
}

void sort_shapes_by_layer(std::vector<QueuedShape>& shapes, std::vector<QueuedShape>& scratch) {
    if (shapes.size() < 2) return;

    // One extra bucket at the front, so the prefix sum turns counts into start
    // offsets without a separate shift. Same as SpriteBatch.
    std::array<int, static_cast<size_t>(shape_layer_count) + 1> counts{};
    for (const QueuedShape& shape : shapes) {
        ++counts[static_cast<size_t>(bucket_of(shape.layer)) + 1];
    }
    for (size_t bucket = 1; bucket < counts.size(); ++bucket) {
        counts[bucket] += counts[bucket - 1];
    }

    scratch.resize(shapes.size());
    for (const QueuedShape& shape : shapes) {
        const size_t bucket = static_cast<size_t>(bucket_of(shape.layer));
        scratch[static_cast<size_t>(counts[bucket]++)] = shape;
    }
    shapes.swap(scratch);
}

void write_shape_quad(const QueuedShape& shape, float margin, ShapeVertex out[4]) {
    // How far the quad reaches in the shape's own frame. The field is zero at
    // box + radius, so everything past that is margin: half a stroke, plus the
    // anti-aliased band.
    const float ex = shape.box.x + shape.radius + margin;
    const float ey = shape.box.y + shape.radius + margin;

    // The common case is worth its own path, for the same reason write_quad()
    // has one: no sin and cos of zero, thousands of times a frame. Taken once
    // here rather than inside the lambda, which would take them four times.
    const bool  turned = shape.rotation != 0.0f;
    const float cosine = turned ? std::cos(shape.rotation) : 1.0f;
    const float sine   = turned ? std::sin(shape.rotation) : 0.0f;

    const auto corner = [&](float dx, float dy) {
        if (!turned) return Vec2{ shape.centre.x + dx, shape.centre.y + dy };
        return Vec2{ shape.centre.x + dx * cosine - dy * sine,
                     shape.centre.y + dx * sine + dy * cosine };
    };

    // Position rotates; local does not. That is the whole trick behind rotation
    // costing nothing in the shader: the field is always evaluated in the
    // shape's own upright frame.
    out[0] = { corner(-ex, -ey), { -ex, -ey }, shape.box, shape.radius, shape.stroke, shape.colour };
    out[1] = { corner(ex, -ey), { ex, -ey }, shape.box, shape.radius, shape.stroke, shape.colour };
    out[2] = { corner(ex, ey), { ex, ey }, shape.box, shape.radius, shape.stroke, shape.colour };
    out[3] = { corner(-ex, ey), { -ex, ey }, shape.box, shape.radius, shape.stroke, shape.colour };
}

QueuedShape make_circle(Vec2 centre, float radius, const ShapeStyle& style) {
    // A circle is a rounded box with no straight part at all.
    return rounded_box_shape(centre, 0.0f, { 0.0f, 0.0f }, radius, style);
}

QueuedShape make_rect(Vec2 centre, Vec2 size, const ShapeStyle& style, float corner_radius,
                      float rotation) {
    // Negative sizes are taken as given rather than rejected: a sprite with a
    // negative size means "flipped", and a rectangle has no inside to turn out.
    const float half_w = std::fabs(size.x) * 0.5f;
    const float half_h = std::fabs(size.y) * 0.5f;

    // More rounding than the rectangle can hold would leave a negative straight
    // part, which the field reads as a shape turned inside out. Clamped, so
    // asking for it gives a capsule — the shape the caller probably meant — and
    // asking for it on a square gives a circle.
    const float radius = clamp(corner_radius, 0.0f, min(half_w, half_h));
    return rounded_box_shape(centre, rotation, { half_w - radius, half_h - radius }, radius,
                             style);
}

QueuedShape make_line(Vec2 from, Vec2 to, float thickness, const ShapeStyle& style) {
    const Vec2  delta  = to - from;
    const float length = std::sqrt(delta.x * delta.x + delta.y * delta.y);

    // A zero-length line is a dot, and needs no special case: the box has no
    // straight part left, so the field is a circle of the cap radius. What it
    // does need is a rotation that is not atan2(0, 0).
    const float rotation = length > 0.0f ? std::atan2(delta.y, delta.x) : 0.0f;

    return rounded_box_shape({ (from.x + to.x) * 0.5f, (from.y + to.y) * 0.5f }, rotation,
                             { length * 0.5f, 0.0f }, thickness * 0.5f, style);
}

float polygon_area2(std::span<const Vec2> points) {
    if (points.size() < 3) return 0.0f;
    float sum = 0.0f;
    for (size_t i = 0; i < points.size(); ++i) {
        const Vec2 a = points[i];
        const Vec2 b = points[(i + 1) % points.size()];
        sum += a.x * b.y - b.x * a.y;
    }
    return sum;
}

void triangulate_polygon(std::span<const Vec2> points, std::vector<std::uint32_t>& out_indices) {
    out_indices.clear();
    if (points.size() < 3) return;

    // Work counter-clockwise always, so the ear test below is one comparison
    // rather than two. A clockwise polygon is walked backwards instead of being
    // copied and reversed.
    const bool ccw = polygon_area2(points) > 0.0f;

    std::vector<std::uint32_t> remaining;
    remaining.reserve(points.size());
    for (size_t i = 0; i < points.size(); ++i) {
        remaining.push_back(static_cast<std::uint32_t>(ccw ? i : points.size() - 1 - i));
    }

    // Every pass either clips an ear or gives up, and clipping removes a point,
    // so this cannot run more than n times. The guard is not decoration: a
    // self-intersecting outline has no ear anywhere, and without it the search
    // below would circle forever rather than fail.
    size_t since_last_ear = 0;
    size_t at             = 0;
    while (remaining.size() > 3) {
        const size_t n    = remaining.size();
        const size_t prev = (at + n - 1) % n;
        const size_t next = (at + 1) % n;

        const Vec2 a = points[remaining[prev]];
        const Vec2 b = points[remaining[at]];
        const Vec2 c = points[remaining[next]];

        bool ear = is_left_of(a, b, c);   // convex corner, given counter-clockwise
        if (ear) {
            for (size_t i = 0; i < n && ear; ++i) {
                if (i == prev || i == at || i == next) continue;
                if (in_triangle(a, b, c, points[remaining[i]])) ear = false;
            }
        }

        if (ear) {
            out_indices.push_back(remaining[prev]);
            out_indices.push_back(remaining[at]);
            out_indices.push_back(remaining[next]);
            remaining.erase(remaining.begin() + static_cast<std::ptrdiff_t>(at));
            if (at >= remaining.size()) at = 0;
            since_last_ear = 0;
            continue;
        }

        at = next % remaining.size();
        if (++since_last_ear > n) {
            // No ear in a whole lap. The outline is not a simple polygon, so
            // there is no right answer to give; fan what is left from one
            // corner and stop. Wrong-looking beats hanging.
            for (size_t i = 1; i + 1 < remaining.size(); ++i) {
                out_indices.push_back(remaining[0]);
                out_indices.push_back(remaining[i]);
                out_indices.push_back(remaining[i + 1]);
            }
            return;
        }
    }

    out_indices.push_back(remaining[0]);
    out_indices.push_back(remaining[1]);
    out_indices.push_back(remaining[2]);
}

// ------------------------------------------------------------- the batcher

bool ShapeRenderer::create(int initial_capacity) {
    shader_ = gfx::Shader::from_files(asset_path("shaders/shape.vert"),
                                      asset_path("shaders/shape.frag"));
    if (!shader_.ok()) {
        log_error("shape renderer: shader failed to build, so nothing will be drawn");
        return false;
    }

    array_ = gfx::VertexArray::create();
    reserve_capacity(static_cast<size_t>(initial_capacity > 0 ? initial_capacity : 4));
    return ok();
}

void ShapeRenderer::reserve_capacity(size_t vertices) {
    capacity_ = vertices;

    // Both are Stream. The sprite batcher's index buffer is Static because its
    // quads are always four vertices in the same pattern; here a shape is four
    // vertices or three times however many triangles a polygon needed, and the
    // layer sort reorders them, so the pattern is different every frame.
    vertices_ = gfx::Buffer(gfx::BufferType::Vertex, nullptr,
                            capacity_ * sizeof(ShapeVertex), gfx::BufferUsage::Stream);

    // Worst case is a quad: four vertices spend six indices. Triangles spend
    // three per three, which is less.
    indices_ = gfx::Buffer(gfx::BufferType::Index, nullptr,
                           capacity_ * 2 * sizeof(std::uint32_t), gfx::BufferUsage::Stream);

    array_.set_vertex_buffer(vertices_, shape_layout());
    array_.set_index_buffer(indices_, gfx::IndexType::U32);
}

void ShapeRenderer::clear() {
    shapes_.clear();
    corners_.clear();
}

void ShapeRenderer::circle(Vec2 centre, float radius, const ShapeStyle& style) {
    if (radius <= 0.0f) return;
    shapes_.push_back(make_circle(centre, radius, style));
}

void ShapeRenderer::rect(Vec2 centre, Vec2 size, const ShapeStyle& style, float corner_radius,
                         float rotation) {
    if (size.x == 0.0f || size.y == 0.0f) return;
    shapes_.push_back(make_rect(centre, size, style, corner_radius, rotation));
}

void ShapeRenderer::line(Vec2 from, Vec2 to, float thickness, const ShapeStyle& style) {
    if (thickness <= 0.0f) return;
    shapes_.push_back(make_line(from, to, thickness, style));
}

void ShapeRenderer::polyline(std::span<const Vec2> points, float thickness, bool closed,
                             const ShapeStyle& style) {
    if (points.size() < 2 || thickness <= 0.0f) return;

    // A polyline is drawn as capsules rather than as one shape, so `stroke`
    // would mean "outline each capsule" — which is never what a caller wants
    // from a polyline. Thickness is the width; the style's stroke is ignored.
    ShapeStyle segment_style = style;
    segment_style.stroke     = 0.0f;

    for (size_t i = 0; i + 1 < points.size(); ++i) {
        line(points[i], points[i + 1], thickness, segment_style);
    }
    if (closed && points.size() > 2) {
        line(points.back(), points.front(), thickness, segment_style);
    }
}

void ShapeRenderer::polygon(std::span<const Vec2> points, const ShapeStyle& style) {
    if (points.size() < 3) return;

    if (style.stroke > 0.0f) {
        polyline(points, style.stroke, true, style);
        return;
    }

    std::vector<std::uint32_t> indices;
    triangulate_polygon(points, indices);
    if (indices.empty()) return;

    QueuedShape shape;
    shape.first_corner = static_cast<std::uint32_t>(corners_.size());
    shape.triangles    = static_cast<std::uint32_t>(indices.size() / 3);
    shape.stroke       = -1.0f;
    shape.colour       = pack_colour(style.colour);
    shape.layer        = style.layer;

    // The corners are copied out rather than kept as indices into the caller's
    // points, because the caller's span does not have to outlive the call —
    // and because a polygon is one queued shape, so its triangles cannot be
    // split across layers by the sort.
    for (std::uint32_t index : indices) corners_.push_back(points[index]);

    shapes_.push_back(shape);
}

void ShapeRenderer::flush(const gfx::Camera& camera, gfx::BlendMode blend) {
    flush(camera.view_projection(), camera.viewport_width(), camera.viewport_height(), blend);
}

void ShapeRenderer::flush(const Mat4& view_projection, int viewport_width, int viewport_height,
                          gfx::BlendMode blend) {
    last_draw_calls_ = 0;
    last_shapes_     = 0;
    last_vertices_   = 0;

    if (shapes_.empty() || !ok()) {
        clear();
        return;
    }

    sort_shapes_by_layer(shapes_, scratch_);

    // How much room the anti-aliased band needs, in the units the shapes were
    // described in. One number for the whole flush, because one matrix and one
    // viewport apply to all of it.
    const float ppu = pixels_per_unit(view_projection, viewport_width, viewport_height);

    size_t vertices = 0;
    for (const QueuedShape& shape : shapes_) {
        vertices += shape.triangles > 0 ? size_t(shape.triangles) * 3 : 4;
    }

    if (vertices > capacity_) {
        const size_t wanted = vertices * 2;
        reserve_capacity(wanted);
        log_trace("shape renderer: grew to {} vertices", wanted);
    }

    built_.clear();
    built_indices_.clear();
    built_.reserve(vertices);
    built_indices_.reserve(vertices * 2);

    for (const QueuedShape& shape : shapes_) {
        const auto first = static_cast<std::uint32_t>(built_.size());

        if (shape.triangles > 0) {
            // Solid triangles: no field, so every corner claims to be a
            // billion units inside a box, and the shader's coverage saturates.
            const size_t corner_count = size_t(shape.triangles) * 3;
            for (size_t i = 0; i < corner_count; ++i) {
                const Vec2 corner = corners_[shape.first_corner + i];
                built_.push_back({ corner, { 0.0f, 0.0f }, { solid_extent, solid_extent },
                                   0.0f, -1.0f, shape.colour });
                built_indices_.push_back(first + static_cast<std::uint32_t>(i));
            }
            continue;
        }

        ShapeVertex quad[4];
        write_shape_quad(shape, shape_margin(shape.stroke, ppu), quad);
        for (const ShapeVertex& vertex : quad) built_.push_back(vertex);

        std::uint32_t pattern[6];
        write_quad_indices(first, pattern);
        for (std::uint32_t index : pattern) built_indices_.push_back(index);
    }

    vertices_.update_discard(built_.data(), built_.size() * sizeof(ShapeVertex));
    indices_.update_discard(built_indices_.data(), built_indices_.size() * sizeof(std::uint32_t));

    gfx::apply(shape_state(blend));
    shader_.bind();
    shader_.set("u_view_projection", view_projection);
    array_.bind();
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(built_indices_.size()), GL_UNSIGNED_INT,
                   nullptr);

    last_draw_calls_ = 1;
    last_shapes_     = shapes_.size();
    last_vertices_   = built_.size();
    clear();
}

}  // namespace d1::render2d
