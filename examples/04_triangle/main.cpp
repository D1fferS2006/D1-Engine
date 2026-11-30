// examples/04_triangle/main.cpp
//
// Step 4 — shaders, and the first thing drawn in the window rather than the
// terminal.
//
// The window is split in two.
//
//   Left   a triangle with no vertex buffer behind it at all: the corners live
//          in the vertex shader and gl_VertexID picks one. Its fragment shader,
//          assets/shaders/flat.frag, hot reloads — edit it while this is
//          running, save, and the colours change. Break it and the errors print
//          with the file and line, while what is on screen keeps working.
//
//   Right  the same trick, now with step 3's maths doing the work: a model, a
//          view and a reversed-Z projection matrix multiplied on the CPU and
//          handed over as one uniform. Two triangles, one 2 metres away and one
//          200 kilometres away and scaled up to match, so the near one crosses
//          in front of the far one and the depth test has something to prove.
//
// Before the window opens, the program checks the depth setup against
// arithmetic rather than against how it looks — see verify_reversed_z() below.
// Reversed-Z is three settings that all fail silently, and "it looked fine" is
// exactly how a wrong one survives until something much later goes strange.

#include "d1/core/clock.h"
#include "d1/core/file.h"
#include "d1/core/log.h"
#include "d1/gfx/depth.h"
#include "d1/gfx/gl_debug.h"
#include "d1/gfx/shader.h"
#include "d1/math/mat.h"
#include "d1/platform/window.h"

#include <glad/gl.h>

#include <cmath>

namespace {

constexpr float near_plane = 0.1f;    // metres
constexpr float near_dist  = 2.0f;    // the near triangle
constexpr float far_dist   = 200000.0f;  // the far one: 200 km
constexpr float far_scale  = 60000.0f;   // scaled up so it still subtends an angle

// Reversed-Z maps the near plane to depth 1 and distance to depth 0, and the
// depth of a point straight ahead is exactly near_plane / distance. That is
// what makes this checkable: if glClipControl had not taken, the same point
// would read 0.525 instead of 0.05, because the depth would still be mapped
// from -1..1 into 0..1 instead of arriving as 0..1 already.
float expected_depth(float distance) { return near_plane / distance; }

// Draws one triangle from scene.vert. No buffer is bound, and none is needed —
// glDrawArrays says "run three vertices" and the shader invents them.
void draw_triangle(d1::gfx::Shader& shader, const d1::Mat4& mvp, d1::Vec3 colour) {
    shader.set("u_mvp", mvp);
    shader.set("u_colour", colour);
    shader.bind();
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

float depth_at(int x, int y) {
    float depth = 0.0f;
    glReadPixels(x, y, 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, &depth);
    return depth;
}

// Renders three throwaway frames and reads the depth buffer back, so the three
// reversed-Z settings are confirmed by number before anything is judged by eye.
// Nothing here reaches the screen: the buffers are never swapped.
bool verify_reversed_z(d1::gfx::Shader& scene, const d1::Mat4& view_projection, int width,
                       int height) {
    const int cx = width / 2;
    const int cy = height / 2;

    const d1::Mat4 near_model = d1::mat4_translation({ 0.0f, 0.0f, -near_dist });
    const d1::Mat4 far_model =
        d1::mat4_translation({ 0.0f, 0.0f, -far_dist }) * d1::mat4_scale(far_scale);

    glViewport(0, 0, width, height);
    glEnable(GL_DEPTH_TEST);

    // 1. The near triangle alone.
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    draw_triangle(scene, view_projection * near_model, { 1.0f, 1.0f, 1.0f });
    const float near_depth = depth_at(cx, cy);

    // 2. The far one alone.
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    draw_triangle(scene, view_projection * far_model, { 1.0f, 1.0f, 1.0f });
    const float far_depth = depth_at(cx, cy);

    // 3. Both, near first. If the depth test is inside out, the far one — drawn
    //    second and 200 km away — wins the pixel.
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    draw_triangle(scene, view_projection * near_model, { 1.0f, 1.0f, 1.0f });
    draw_triangle(scene, view_projection * far_model, { 1.0f, 1.0f, 1.0f });
    const float both_depth = depth_at(cx, cy);

    const float want_near = expected_depth(near_dist);
    const float want_far  = expected_depth(far_dist);

    d1::log_info("reversed-Z check: {:.0f} m reads {:.6f} (expected {:.6f})", near_dist,
                 near_depth, want_near);
    d1::log_info("reversed-Z check: {:.0f} m reads {:.8f} (expected {:.8f})", far_dist, far_depth,
                 want_far);

    bool ok = true;
    if (!d1::nearly_equal(near_depth, want_near, 0.001f)) {
        d1::log_error("depth at {} m is {:.6f}, not {:.6f} - reversed-Z is not set up correctly",
                      near_dist, near_depth, want_near);
        ok = false;
    }
    // The far value is a few hundred-thousandths, so it is checked for being
    // the right order of magnitude rather than to a fixed tolerance.
    if (far_depth <= 0.0f || far_depth > want_near * 0.01f) {
        d1::log_error("depth at {} m is {:.8f}, which is not near zero - the far plane is wrong",
                      far_dist, far_depth);
        ok = false;
    }
    if (!d1::nearly_equal(both_depth, near_depth, 0.001f)) {
        d1::log_error("the far triangle overwrote the near one (depth {:.6f}) - glDepthFunc is "
                      "the wrong way round",
                      both_depth);
        ok = false;
    }

    if (ok) d1::log_info("reversed-Z check: all three settings confirmed");
    return ok;
}

}  // namespace

int main() {
    d1::Window window({ .title = "d1 - 04 triangle", .width = 1280, .height = 720 });
    if (!window.ok()) return 1;

    d1::gfx::print_gl_info();
    d1::gfx::enable_debug_output();
    d1::gfx::enable_reversed_z();

    // Core profile refuses to draw with no vertex array bound, even when there
    // are no vertices to describe. One empty object satisfies that; step 5 is
    // where this becomes a real VertexArray with a layout in it.
    GLuint empty_vao = 0;
    glCreateVertexArrays(1, &empty_vao);
    glBindVertexArray(empty_vao);

    d1::gfx::Shader flat  = d1::gfx::Shader::from_files(d1::asset_path("shaders/flat.vert"),
                                                        d1::asset_path("shaders/flat.frag"));
    d1::gfx::Shader scene = d1::gfx::Shader::from_files(d1::asset_path("shaders/scene.vert"),
                                                        d1::asset_path("shaders/scene.frag"));
    if (!flat.ok() || !scene.ok()) {
        d1::log_error("a shader did not build - nothing to draw");
        return 1;
    }

    const int   half_width = window.width() / 2;
    const float aspect     = static_cast<float>(half_width) / static_cast<float>(window.height());

    // Right to left: the projection is applied last, so it is written first.
    const d1::Mat4 projection = d1::perspective(d1::radians(60.0f), aspect, near_plane);
    const d1::Mat4 view       = d1::look_at({ 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, -1.0f });
    const d1::Mat4 view_projection = projection * view;

    verify_reversed_z(scene, view_projection, window.width(), window.height());

    d1::log_info("edit assets/shaders/flat.frag and save - the left triangle will change");

    d1::FrameTimer timer;
    while (!window.should_close()) {
        window.poll_events();
        timer.begin_frame();

        flat.reload_if_changed();
        scene.reload_if_changed();

        const float time = static_cast<float>(timer.total());

        glViewport(0, 0, window.width(), window.height());
        glClearColor(0.07f, 0.08f, 0.11f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // ---- left: the shader-only triangle, no matrices, no geometry ----
        glViewport(0, 0, half_width, window.height());
        glDisable(GL_DEPTH_TEST);
        flat.set("u_time", time);
        flat.bind();
        glDrawArrays(GL_TRIANGLES, 0, 3);

        // ---- right: two triangles 100,000 times apart in distance ----
        glViewport(half_width, 0, half_width, window.height());
        glEnable(GL_DEPTH_TEST);

        // Drawn first, and 200 km away. If it ends up in front of the near one,
        // the depth test is the wrong way round.
        const d1::Mat4 far_model = d1::mat4_translation({ 0.0f, 0.0f, -far_dist }) *
                                   d1::mat4_rotation_z(time * 0.15f) * d1::mat4_scale(far_scale);
        draw_triangle(scene, view_projection * far_model, { 0.85f, 0.45f, 0.20f });

        // Two metres away, sweeping side to side across the far one. The sweep
        // is deliberately small: at 2 m, a 60-degree field of view over half
        // the window only reaches about a metre either side before the
        // triangle is clipped away at the edge.
        const d1::Mat4 near_model =
            d1::mat4_translation({ 0.5f * std::sin(time * 0.7f), 0.0f, -near_dist }) *
            d1::mat4_rotation_y(time * 0.9f) * d1::mat4_scale(0.55f);
        draw_triangle(scene, view_projection * near_model, { 0.35f, 0.60f, 0.95f });

        window.swap();
    }

    glDeleteVertexArrays(1, &empty_vao);
    return 0;
}
