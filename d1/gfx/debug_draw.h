// d1/gfx/debug_draw.h
//
// What it does: draws lines. Boxes, spheres, rays, axes, grids and camera
// frustums, all as wireframe, queued up during a frame and drawn in one go at
// the end of it.
//
// Why it exists: almost everything that goes wrong in a 3D engine is invisible.
// A bounding box in the wrong place, a ray pointing somewhere unexpected, a
// normal facing inward, a frustum culling things it should not — none of them
// produce an error, and all of them are obvious the moment you can see the
// shape the code thinks it has. Printing the numbers does not work, because
// nobody can picture nine floats.
//
// `examples/07_camera` is the case that made this the first thing in step 8.
// Freezing the frustum and flying out of it draws the culling volume in
// *missing cubes*, which works but has to be explained. Drawn as twelve lines
// it needs no explanation at all.
//
// **This is ours, not ImGui's.** The engine's debug *UI* — windows, sliders,
// plots — is Dear ImGui's job, and everything a player sees is `d1/ui/`. But
// lines in the world are rendering, and the rule in README.md is that if it
// affects how a game looks, we wrote it. It also means debug draw works with no
// dependency at all, which is why it is here before ImGui rather than after.
//
// How to use it: queue during the frame, flush once.
//
//     debug.box(bounds, { 1, 0, 0 });
//     debug.sphere(hit_sphere, { 0, 1, 0 });
//     debug.flush(camera);      // draws everything and empties the queue
//
// Queuing costs a few vector pushes and no GL calls, so it is cheap enough to
// leave in a loop over a scene. One buffer upload and one draw call happen at
// the flush, however many shapes were queued.
//
// How it connects: needs gfx/Shader, gfx/Mesh and a Camera. Takes its shapes
// from math/shapes.h, so anything the engine can describe, it can draw.

#pragma once

#include "d1/gfx/camera.h"
#include "d1/gfx/material.h"
#include "d1/gfx/mesh.h"
#include "d1/gfx/render_state.h"
#include "d1/gfx/shader.h"
#include "d1/math/mat.h"
#include "d1/math/quat.h"
#include "d1/math/shapes.h"
#include "d1/math/vec.h"

#include <cstddef>
#include <vector>

namespace d1::gfx {

struct DebugVertex {
    Vec3 position;
    Vec3 colour;
};

class DebugDraw {
public:
    // Builds the shader and the buffer. Needs a GL context. False means the
    // shader would not compile, which is reported through the log.
    bool create();

    // ---- queuing: none of these touch OpenGL ----

    void line(Vec3 from, Vec3 to, Vec3 colour);

    void box(const AABB& bounds, Vec3 colour);
    void box(const OBB& bounds, Vec3 colour);

    // `segments` is how many straight pieces each ring is cut into. Three rings
    // are drawn, one down each axis, which is enough to read as a sphere
    // without being enough to hide what is behind it.
    void sphere(const Sphere& ball, Vec3 colour, int segments = 24);

    void capsule(const Capsule& capsule, Vec3 colour, int segments = 16);

    // Rays are infinite and screens are not, so this one needs a length.
    void ray(const Ray& ray, float length, Vec3 colour);

    void triangle(const Triangle& tri, Vec3 colour);

    // Red, green and blue down X, Y and Z — the convention every tool uses, so
    // "which way is this thing facing" is answered at a glance.
    void axes(Vec3 origin, Quat rotation, float size = 1.0f);
    void axes(const Mat4& transform, float size = 1.0f);

    // A ground plane to judge distance and scale against.
    void grid(float extent, float spacing, Vec3 colour);

    // The camera's own volume, as twelve lines.
    //
    // It takes a **copy of a camera** rather than a Frustum because six planes
    // do not remember whether they came from a perspective or an orthographic
    // projection, and the two are drawn differently — a wedge against a box.
    // Copying a Camera is cheap, and it is also how a *frozen* frustum gets
    // drawn after the live camera has moved on.
    //
    // `distance` is where to stop drawing, and it is not optional: this
    // engine's perspective projection has its far plane at infinity, so there
    // is no far end to find. Unprojecting the far clip corners returns points a
    // million metres away, which is a clamp rather than a corner.
    void frustum(const Camera& camera, float distance, Vec3 colour);

    // ---- drawing ----

    // Draws everything queued and empties the queue. One upload, one draw call.
    void flush(const Camera& camera);

    void clear();

    // How it is drawn. The default tests depth, so a line behind a wall is
    // hidden by it — which is usually what you want, because a debug shape that
    // ignores the world cannot be judged against it. Set `depth_test` to
    // `Always` for the times you need to see a shape through solid geometry.
    RenderState state = opaque_state();

    size_t queued_lines() const { return vertices_.size() / 2; }

    // The queued vertices, two per line. Public because it is what makes the
    // shape generation testable without a window, and there is nothing to
    // protect.
    const std::vector<DebugVertex>& vertices() const { return vertices_; }

    bool ok() const { return shader_.ok(); }

private:
    std::vector<DebugVertex> vertices_;
    Shader                   shader_;
    Mesh                     mesh_;
    size_t                   capacity_ = 0;
};

}  // namespace d1::gfx
