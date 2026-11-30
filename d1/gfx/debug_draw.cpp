#include "d1/gfx/debug_draw.h"

#include "d1/core/file.h"
#include "d1/core/log.h"

#include <cmath>

namespace d1::gfx {
namespace {

constexpr size_t initial_capacity = 4096;   // vertices, so 2048 lines

VertexLayout debug_layout() {
    VertexLayout layout;
    layout.add(0, AttribType::Vec3).add(1, AttribType::Vec3);
    return layout;
}

// The eight corners of a box, in the order the edge table below expects:
// 0-3 are the bottom face and 4-7 the top, each running anticlockwise.
void box_edges(const Vec3 corners[8], std::vector<DebugVertex>& out, Vec3 colour) {
    static const int edges[12][2] = { { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 0 },
                                      { 4, 5 }, { 5, 6 }, { 6, 7 }, { 7, 4 },
                                      { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 } };
    for (const auto& edge : edges) {
        out.push_back({ corners[edge[0]], colour });
        out.push_back({ corners[edge[1]], colour });
    }
}

}  // namespace

bool DebugDraw::create() {
    shader_ = Shader::from_files(asset_path("shaders/debug_line.vert"),
                                 asset_path("shaders/debug_line.frag"));
    if (!shader_.ok()) {
        log_error("debug draw: shader failed to build, so nothing will be drawn");
        return false;
    }

    // The count given here is the *allocation*: Mesh refuses a zero count, and
    // flush() overwrites it with however many vertices are actually live before
    // anything is drawn.
    capacity_ = initial_capacity;
    mesh_     = Mesh::create({ .vertices     = nullptr,
                               .vertex_bytes = capacity_ * sizeof(DebugVertex),
                               .vertex_count = static_cast<int>(capacity_),
                               .layout       = debug_layout(),
                               .primitive    = Primitive::Lines,
                               .usage        = BufferUsage::Dynamic });

    // Lines have no facing and no inside, so culling them is meaningless.
    state.cull = CullMode::None;
    return mesh_.ok();
}

void DebugDraw::clear() {
    vertices_.clear();
}

// -------------------------------------------------------------------- shapes

void DebugDraw::line(Vec3 from, Vec3 to, Vec3 colour) {
    vertices_.push_back({ from, colour });
    vertices_.push_back({ to, colour });
}

void DebugDraw::box(const AABB& bounds, Vec3 colour) {
    const Vec3 lo = bounds.min;
    const Vec3 hi = bounds.max;
    const Vec3 corners[8] = { { lo.x, lo.y, lo.z }, { hi.x, lo.y, lo.z }, { hi.x, lo.y, hi.z },
                              { lo.x, lo.y, hi.z }, { lo.x, hi.y, lo.z }, { hi.x, hi.y, lo.z },
                              { hi.x, hi.y, hi.z }, { lo.x, hi.y, hi.z } };
    box_edges(corners, vertices_, colour);
}

void DebugDraw::box(const OBB& bounds, Vec3 colour) {
    // Same eight corners, but each offset is rotated into the box's own axes
    // first. Written as the sum of three signed half-extents so that no corner
    // is a special case.
    const Vec3 x = rotate(bounds.rotation, Vec3{ bounds.half_extents.x, 0.0f, 0.0f });
    const Vec3 y = rotate(bounds.rotation, Vec3{ 0.0f, bounds.half_extents.y, 0.0f });
    const Vec3 z = rotate(bounds.rotation, Vec3{ 0.0f, 0.0f, bounds.half_extents.z });

    const Vec3 corners[8] = {
        bounds.center - x - y - z, bounds.center + x - y - z,
        bounds.center + x - y + z, bounds.center - x - y + z,
        bounds.center - x + y - z, bounds.center + x + y - z,
        bounds.center + x + y + z, bounds.center - x + y + z,
    };
    box_edges(corners, vertices_, colour);
}

void DebugDraw::sphere(const Sphere& ball, Vec3 colour, int segments) {
    if (segments < 3) segments = 3;
    const float step = 6.2831853f / static_cast<float>(segments);

    // Three rings, one about each axis. Enough to read as a sphere, few enough
    // to see through.
    for (int i = 0; i < segments; ++i) {
        const float a = static_cast<float>(i) * step;
        const float b = static_cast<float>(i + 1) * step;

        const Vec3 xy_a{ std::cos(a), std::sin(a), 0.0f };
        const Vec3 xy_b{ std::cos(b), std::sin(b), 0.0f };
        const Vec3 xz_a{ std::cos(a), 0.0f, std::sin(a) };
        const Vec3 xz_b{ std::cos(b), 0.0f, std::sin(b) };
        const Vec3 yz_a{ 0.0f, std::cos(a), std::sin(a) };
        const Vec3 yz_b{ 0.0f, std::cos(b), std::sin(b) };

        line(ball.center + xy_a * ball.radius, ball.center + xy_b * ball.radius, colour);
        line(ball.center + xz_a * ball.radius, ball.center + xz_b * ball.radius, colour);
        line(ball.center + yz_a * ball.radius, ball.center + yz_b * ball.radius, colour);
    }
}

void DebugDraw::capsule(const Capsule& capsule, Vec3 colour, int segments) {
    sphere({ capsule.a, capsule.radius }, colour, segments);
    sphere({ capsule.b, capsule.radius }, colour, segments);

    // Four lines joining the caps, around the shaft.
    const Vec3 along = capsule.b - capsule.a;
    Vec3       side  = cross(along, axis::up);
    if (nearly_zero(length_squared(side), 1e-10f)) side = cross(along, axis::right);
    side            = normalize(side) * capsule.radius;
    const Vec3 other = normalize(cross(along, side)) * capsule.radius;

    for (const Vec3& offset : { side, -side, other, -other }) {
        line(capsule.a + offset, capsule.b + offset, colour);
    }
}

void DebugDraw::ray(const Ray& ray, float length, Vec3 colour) {
    line(ray.origin, ray_at(ray, length), colour);
}

void DebugDraw::triangle(const Triangle& tri, Vec3 colour) {
    line(tri.a, tri.b, colour);
    line(tri.b, tri.c, colour);
    line(tri.c, tri.a, colour);
}

void DebugDraw::axes(Vec3 origin, Quat rotation, float size) {
    line(origin, origin + rotate(rotation, axis::right) * size, { 1.0f, 0.25f, 0.25f });
    line(origin, origin + rotate(rotation, axis::up) * size, { 0.25f, 1.0f, 0.25f });
    line(origin, origin + rotate(rotation, axis::back) * size, { 0.35f, 0.45f, 1.0f });
}

void DebugDraw::axes(const Mat4& transform, float size) {
    Vec3 translation, scale;
    Quat rotation;
    decompose(transform, translation, rotation, scale);
    axes(translation, rotation, size);
}

void DebugDraw::grid(float extent, float spacing, Vec3 colour) {
    if (spacing <= 0.0f) return;
    for (float offset = -extent; offset <= extent + 1e-4f; offset += spacing) {
        line({ offset, 0.0f, -extent }, { offset, 0.0f, extent }, colour);
        line({ -extent, 0.0f, offset }, { extent, 0.0f, offset }, colour);
    }
}

void DebugDraw::frustum(const Camera& camera, float distance, Vec3 colour) {
    // Turn a distance in metres into the depth value that unprojects to it.
    // The two projections map depth differently, which is exactly why this
    // takes a Camera rather than a Frustum — six planes have forgotten which
    // kind they came from.
    const float near_plane = camera.near_plane();
    float       far_depth  = 0.0f;
    if (camera.projection_mode() == Projection::Perspective) {
        // Reversed-Z with an infinite far plane: depth = near / distance.
        far_depth = near_plane / max(distance, near_plane + 1e-4f);
    } else {
        // Orthographic depth is linear, near at 1 and far at 0.
        const float far_plane = camera.far_plane();
        far_depth = (far_plane - clamp(distance, near_plane, far_plane)) / (far_plane - near_plane);
    }

    const float width  = static_cast<float>(camera.viewport_width());
    const float height = static_cast<float>(camera.viewport_height());
    const Vec2  screen_corners[4] = {
        { 0.0f, 0.0f }, { width, 0.0f }, { width, height }, { 0.0f, height }
    };

    Vec3 corners[8];
    for (int i = 0; i < 4; ++i) {
        corners[i]     = camera.screen_to_world(screen_corners[i], 1.0f);
        corners[i + 4] = camera.screen_to_world(screen_corners[i], far_depth);
    }

    // Near face, far face, and the four lines joining them. Not box_edges(),
    // because these corners are already in face order rather than bottom/top.
    for (int i = 0; i < 4; ++i) {
        line(corners[i], corners[(i + 1) % 4], colour);
        line(corners[i + 4], corners[(i + 1) % 4 + 4], colour);
        line(corners[i], corners[i + 4], colour);
    }
}

// ------------------------------------------------------------------ drawing

void DebugDraw::flush(const Camera& camera) {
    if (vertices_.empty() || !shader_.ok()) {
        vertices_.clear();
        return;
    }

    // Grow rather than drop lines on the floor. A debug view that silently
    // stops drawing past some count is worse than a slow one, because the
    // missing shape looks like the bug you were chasing.
    if (vertices_.size() > capacity_) {
        capacity_ = vertices_.size() * 2;
        mesh_     = Mesh::create({ .vertices     = nullptr,
                                   .vertex_bytes = capacity_ * sizeof(DebugVertex),
                                   .vertex_count = static_cast<int>(capacity_),
                                   .layout       = debug_layout(),
                                   .primitive    = Primitive::Lines,
                                   .usage        = BufferUsage::Dynamic });
        log_trace("debug draw: grew to {} vertices", capacity_);
    }

    mesh_.update_vertices(vertices_.data(), vertices_.size() * sizeof(DebugVertex),
                          static_cast<int>(vertices_.size()));

    apply(state);
    shader_.bind();
    shader_.set("u_view_projection", camera.view_projection());
    mesh_.draw();

    vertices_.clear();
}

}  // namespace d1::gfx
