// examples/05_geometry/main.cpp
//
// Step 5a — geometry that lives on the GPU.
//
// Step 4's triangles had no vertices: their corners were constants inside the
// shader, picked apart by gl_VertexID. That is a fine way to draw one triangle
// and no way at all to draw a model. Here the data is where it belongs.
//
//   The cube   eight corners in a vertex buffer, thirty-six indices in an index
//              buffer. Drawn with glDrawElements, so each corner is stored once
//              and the twelve triangles refer to them by number. Two attributes
//              per vertex, and deliberately not the same kind: the position is
//              three floats, the colour is four bytes that arrive in the shader
//              as 0..1. That is 16 bytes a vertex instead of 28.
//
//   The ribbon the same layout, but its vertices are rewritten every frame
//              through Buffer::update — the case a static buffer cannot serve,
//              and what every particle system and sprite batch is built on.
//
// Both are drawn with one shader, and it still hot reloads: edit
// assets/shaders/mesh.frag while this is running.

#include "d1/core/clock.h"
#include "d1/core/file.h"
#include "d1/core/log.h"
#include "d1/gfx/buffer.h"
#include "d1/gfx/depth.h"
#include "d1/gfx/gl_debug.h"
#include "d1/gfx/shader.h"
#include "d1/gfx/vertex_array.h"
#include "d1/math/mat.h"
#include "d1/platform/window.h"

#include <glad/gl.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

namespace {

// 16 bytes: twelve for the position, four for the colour. The static_assert is
// not decoration — VertexLayout computes offsets by adding up attribute sizes,
// which is only the truth if the compiler packed the struct the same way.
struct Vertex {
    d1::Vec3     position;
    std::uint8_t colour[4];
};
static_assert(sizeof(Vertex) == 16, "Vertex has padding in it, so the layout below would lie");

d1::gfx::VertexLayout vertex_layout() {
    d1::gfx::VertexLayout layout;
    layout.add(0, d1::gfx::AttribType::Vec3)         // a_position
          .add(1, d1::gfx::AttribType::UByte4Norm);  // a_colour
    return layout;
}

// ------------------------------------------------------------------ the cube

// Eight corners. The colour is the position: a corner at (-1,-1,-1) is black,
// the one at (1,1,1) is white, and the six between them are the primaries.
std::array<Vertex, 8> cube_vertices() {
    std::array<Vertex, 8> vertices{};
    int i = 0;
    for (int z = -1; z <= 1; z += 2) {
        for (int y = -1; y <= 1; y += 2) {
            for (int x = -1; x <= 1; x += 2) {
                const d1::Vec3 corner{ static_cast<float>(x), static_cast<float>(y),
                                       static_cast<float>(z) };
                vertices[static_cast<size_t>(i)] = {
                    corner,
                    { static_cast<std::uint8_t>((x + 1) * 127),
                      static_cast<std::uint8_t>((y + 1) * 127),
                      static_cast<std::uint8_t>((z + 1) * 127), 255 }
                };
                ++i;
            }
        }
    }
    return vertices;
}

// Twelve triangles over those eight corners, each wound counter-clockwise seen
// from outside — which is what a later back-face culling step relies on. It
// costs nothing to get right now and is tedious to fix afterwards. Corner
// numbering follows the loop above: bit 0 is x, bit 1 is y, bit 2 is z.
// Each face is its four corners walked round the perimeter, then split as
// (a,b,c) and (a,c,d). Splitting a quad down one diagonal in the first triangle
// and the other in the second leaves a gap and an overlap, which is what the
// first version of this list did — and it looked like a bite taken out of the
// cube rather than like a winding error.
constexpr std::array<std::uint16_t, 36> cube_indices = {
    4, 5, 7, 4, 7, 6,  // front  (z = +1)
    1, 0, 2, 1, 2, 3,  // back   (z = -1)
    0, 4, 6, 0, 6, 2,  // left   (x = -1)
    5, 1, 3, 5, 3, 7,  // right  (x = +1)
    6, 7, 3, 6, 3, 2,  // top    (y = +1)
    0, 1, 5, 0, 5, 4,  // bottom (y = -1)
};

// ---------------------------------------------------------------- the ribbon

constexpr int ribbon_segments = 96;
constexpr int ribbon_vertices = (ribbon_segments + 1) * 2;  // two rows, drawn as a strip

// Rewritten from scratch every frame. Nothing here is clever — the point is
// that a buffer can be handed new contents cheaply enough to do it at 60 Hz.
void fill_ribbon(std::vector<Vertex>& out, float time) {
    out.clear();
    for (int i = 0; i <= ribbon_segments; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(ribbon_segments);
        const float x = d1::lerp(-2.2f, 2.2f, t);
        const float wave = 0.28f * std::sin(x * 2.4f - time * 2.2f) +
                           0.12f * std::sin(x * 5.7f + time * 1.3f);

        const std::uint8_t r = static_cast<std::uint8_t>(120 + 120 * std::sin(t * 6.0f + time));
        const std::uint8_t g = static_cast<std::uint8_t>(140 + 90 * std::sin(t * 4.0f - time));
        const std::uint8_t b = 220;

        out.push_back({ { x, wave + 0.16f, 0.0f }, { r, g, b, 255 } });
        out.push_back({ { x, wave - 0.16f, 0.0f }, { r, g, b, 255 } });
    }
}

}  // namespace

int main() {
    d1::Window window({ .title = "d1 - 05 geometry", .width = 1280, .height = 720 });
    if (!window.ok()) return 1;

    d1::gfx::print_gl_info();
    d1::gfx::enable_debug_output();
    d1::gfx::enable_reversed_z();
    glEnable(GL_DEPTH_TEST);

    // Back-face culling: a triangle whose corners run clockwise on screen is
    // facing away, so it is thrown away before it is drawn. Half a closed
    // mesh's triangles are always facing away, so this is close to free.
    //
    // It is on here for a second reason — it makes a winding mistake *visible*.
    // With culling off, a face wound the wrong way round still draws and looks
    // fine until something depends on the direction. With it on, that face
    // simply is not there. Step 5b's RenderState is where this stops being a
    // loose glEnable.
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);

    d1::gfx::Shader shader = d1::gfx::Shader::from_files(d1::asset_path("shaders/mesh.vert"),
                                                         d1::asset_path("shaders/mesh.frag"));
    if (!shader.ok()) return 1;

    const d1::gfx::VertexLayout layout = vertex_layout();
    d1::log_info("vertex layout: {} attributes, stride {} bytes", layout.attributes.size(),
                 layout.stride);

    // ---- the cube: uploaded once, never touched again ----
    const std::array<Vertex, 8> corners = cube_vertices();

    const d1::gfx::Buffer cube_vbo =
        d1::gfx::make_buffer(d1::gfx::BufferType::Vertex, std::span<const Vertex>(corners));
    const d1::gfx::Buffer cube_ibo = d1::gfx::make_buffer(
        d1::gfx::BufferType::Index, std::span<const std::uint16_t>(cube_indices));

    d1::gfx::VertexArray cube = d1::gfx::VertexArray::create();
    cube.set_vertex_buffer(cube_vbo, layout);
    cube.set_index_buffer(cube_ibo, d1::gfx::IndexType::U16);

    // ---- the ribbon: allocated once at full size, rewritten every frame ----
    std::vector<Vertex> ribbon_data;
    ribbon_data.reserve(ribbon_vertices);

    d1::gfx::Buffer ribbon_vbo(d1::gfx::BufferType::Vertex, nullptr,
                               sizeof(Vertex) * ribbon_vertices, d1::gfx::BufferUsage::Stream);

    d1::gfx::VertexArray ribbon = d1::gfx::VertexArray::create();
    ribbon.set_vertex_buffer(ribbon_vbo, layout);

    d1::log_info("cube: {} bytes of vertices + {} bytes of indices; ribbon: {} bytes rewritten "
                 "every frame",
                 cube_vbo.size(), cube_ibo.size(), ribbon_vbo.size());
    d1::log_info("edit assets/shaders/mesh.frag and save - both shapes will change");

    const float aspect = static_cast<float>(window.width()) / static_cast<float>(window.height());
    const d1::Mat4 projection = d1::perspective(d1::radians(60.0f), aspect, 0.1f);
    const d1::Mat4 view       = d1::look_at({ 0.0f, 0.5f, 3.6f }, { 0.0f, 0.0f, 0.0f });
    const d1::Mat4 view_projection = projection * view;

    d1::FrameTimer timer;
    while (!window.should_close()) {
        window.poll_events();
        timer.begin_frame();
        shader.reload_if_changed();

        const float time = static_cast<float>(timer.total());

        glViewport(0, 0, window.width(), window.height());
        glClearColor(0.07f, 0.08f, 0.11f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        shader.bind();
        glEnable(GL_CULL_FACE);

        // The cube, turning on two axes so every face comes round.
        const d1::Mat4 cube_model = d1::mat4_translation({ 0.0f, 0.72f, 0.0f }) *
                                    d1::mat4_rotation_y(time * 0.7f) *
                                    d1::mat4_rotation_x(time * 0.43f) * d1::mat4_scale(0.62f);
        shader.set("u_mvp", view_projection * cube_model);
        cube.bind();
        glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(cube_indices.size()), GL_UNSIGNED_SHORT,
                       nullptr);

        // The ribbon: new vertices every frame, straight into the same buffer.
        fill_ribbon(ribbon_data, time);
        ribbon_vbo.update(ribbon_data.data(), ribbon_data.size() * sizeof(Vertex));

        // A ribbon is a surface with no inside, so "facing away" is meaningless
        // for it — culling would make half of it vanish as it waves.
        glDisable(GL_CULL_FACE);
        shader.set("u_mvp", view_projection * d1::mat4_translation({ 0.0f, -0.85f, 0.0f }));
        ribbon.bind();
        glDrawArrays(GL_TRIANGLE_STRIP, 0, static_cast<GLsizei>(ribbon_data.size()));

        window.swap();
    }
    return 0;
}
