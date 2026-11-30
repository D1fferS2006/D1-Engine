// examples/05_texture/main.cpp
//
// Step 5b — textures, render targets, and the payoff for reversed-Z.
//
// The scene is a checkered ground, a textured cube close to the camera, and two
// large banners twenty kilometres away with one metre between them. It is drawn
// twice, into two render targets that differ in exactly one thing: how they
// store depth.
//
//   Left    24-bit fixed-point depth, conventional Z — what a window gives you,
//           and what almost every tutorial sets up
//   Right   32-bit floating-point depth, reversed Z — what this engine uses
//
// Watch the two banners. The orange one is a metre nearer than the grey one and
// is drawn second, so it should cover it. On the right it does. On the left the
// grey one wins, because at twenty kilometres a 24-bit depth buffer cannot tell
// one metre from nothing — a whole metre is four thousandths of a single depth
// step there — so the two land on the same value and the one drawn first keeps
// the pixel. The arithmetic is at the bottom of this file.
//
// That comparison is the reason this example exists in the shape it does.
// The design notes and gfx/depth.h have both claimed since step 4 that reversed-Z
// needs a floating-point depth buffer to be worth anything, and until render
// targets existed there was no way to show it.
//
// It also exercises everything else step 5 added: a texture generated in
// memory, uploaded, mipmapped and tiled thousands of times; two Framebuffers;
// and Mesh and Material, which is why there is no glDrawElements in this file
// and nothing here has to remember an index count or a texture unit.

#include "d1/core/clock.h"
#include "d1/core/file.h"
#include "d1/core/log.h"
#include "d1/gfx/buffer.h"
#include "d1/gfx/depth.h"
#include "d1/gfx/framebuffer.h"
#include "d1/gfx/gl_debug.h"
#include "d1/gfx/material.h"
#include "d1/gfx/mesh.h"
#include "d1/gfx/render_state.h"
#include "d1/gfx/shader.h"
#include "d1/gfx/texture.h"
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

constexpr int   window_width  = 1360;
constexpr int   window_height = 720;
constexpr float near_plane    = 0.1f;
constexpr float far_plane     = 50000.0f;  // only the conventional projection needs one

struct Vertex {
    d1::Vec3 position;
    d1::Vec2 uv;
};
static_assert(sizeof(Vertex) == 20, "Vertex has padding in it, so the layout below would lie");

d1::gfx::VertexLayout vertex_layout() {
    d1::gfx::VertexLayout layout;
    layout.add(0, d1::gfx::AttribType::Vec3).add(1, d1::gfx::AttribType::Vec2);
    return layout;
}

// ------------------------------------------------------------- the texture

// A checkerboard with a little noise in it, generated rather than loaded —
// loading a PNG needs an image decoder, which is a dependency and a separate
// decision. Nothing about Texture2D cares where the pixels came from.
std::vector<std::uint8_t> checkerboard(int size, int squares) {
    std::vector<std::uint8_t> pixels(static_cast<size_t>(size) * static_cast<size_t>(size) * 4);

    const int square = size / squares;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const bool light = ((x / square) + (y / square)) % 2 == 0;

            // A faint gradient within each square, so mipmapping has something
            // to average and flat colour does not hide the filtering.
            const int shade = ((x % square) + (y % square)) / 3;

            const std::uint8_t value =
                light ? static_cast<std::uint8_t>(200 - shade) : static_cast<std::uint8_t>(60 + shade);

            const size_t i = (static_cast<size_t>(y) * static_cast<size_t>(size) +
                              static_cast<size_t>(x)) * 4;
            pixels[i + 0] = value;
            pixels[i + 1] = static_cast<std::uint8_t>(value * 0.94f);
            pixels[i + 2] = static_cast<std::uint8_t>(value * 0.85f);
            pixels[i + 3] = 255;
        }
    }
    return pixels;
}

// -------------------------------------------------------------- the meshes

// A flat quad on the ground, `half` units out from the origin in x and z.
//
// The order of the corners is what makes it face *upward*. Walked the other way
// round the two triangles have a normal of -Y, which is correct geometry facing
// the wrong direction — and with culling on, a ground plane that simply is not
// there. Checking the cross product beats looking for it on screen.
std::array<Vertex, 4> ground_quad(float half) {
    return { { { { -half, 0.0f, half }, { 0.0f, 0.0f } },
               { { half, 0.0f, half }, { 1.0f, 0.0f } },
               { { half, 0.0f, -half }, { 1.0f, 1.0f } },
               { { -half, 0.0f, -half }, { 0.0f, 1.0f } } } };
}

// A quad standing up in the XY plane, facing +Z — the banners in the distance.
// Same winding rule as the ground: cross(edge1, edge2) has to point at the
// viewer, which here means +Z.
std::array<Vertex, 4> wall_quad(float half_w, float half_h) {
    return { { { { -half_w, -half_h, 0.0f }, { 0.0f, 0.0f } },
               { { half_w, -half_h, 0.0f }, { 1.0f, 0.0f } },
               { { half_w, half_h, 0.0f }, { 1.0f, 1.0f } },
               { { -half_w, half_h, 0.0f }, { 0.0f, 1.0f } } } };
}

constexpr std::array<std::uint16_t, 6> quad_indices = { 0, 1, 2, 0, 2, 3 };

// Six faces, four vertices each. A cube needs 24 rather than 8 as soon as it is
// textured: a corner belongs to three faces and needs a different texture
// coordinate in each, and a vertex can only carry one of anything.
std::vector<Vertex> textured_cube() {
    struct Face {
        d1::Vec3 origin, u, v;
    };
    // cross(u, v) points out of the cube for every one of these, which is what
    // makes the winding below come out counter-clockwise from outside.
    const std::array<Face, 6> faces = { {
        { { 1.0f, -1.0f, -1.0f }, { 0.0f, 2.0f, 0.0f }, { 0.0f, 0.0f, 2.0f } },    // +x
        { { -1.0f, -1.0f, 1.0f }, { 0.0f, 2.0f, 0.0f }, { 0.0f, 0.0f, -2.0f } },   // -x
        { { -1.0f, 1.0f, 1.0f }, { 2.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, -2.0f } },    // +y
        { { -1.0f, -1.0f, -1.0f }, { 2.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 2.0f } },   // -y
        { { -1.0f, -1.0f, 1.0f }, { 2.0f, 0.0f, 0.0f }, { 0.0f, 2.0f, 0.0f } },    // +z
        { { 1.0f, -1.0f, -1.0f }, { -2.0f, 0.0f, 0.0f }, { 0.0f, 2.0f, 0.0f } },   // -z
    } };

    std::vector<Vertex> vertices;
    vertices.reserve(24);
    for (const Face& face : faces) {
        vertices.push_back({ face.origin, { 0.0f, 0.0f } });
        vertices.push_back({ face.origin + face.u, { 1.0f, 0.0f } });
        vertices.push_back({ face.origin + face.u + face.v, { 1.0f, 1.0f } });
        vertices.push_back({ face.origin + face.v, { 0.0f, 1.0f } });
    }
    return vertices;
}

std::vector<std::uint16_t> cube_indices() {
    std::vector<std::uint16_t> indices;
    indices.reserve(36);
    for (std::uint16_t face = 0; face < 6; ++face) {
        const std::uint16_t base = static_cast<std::uint16_t>(face * 4);
        for (std::uint16_t i : quad_indices) indices.push_back(static_cast<std::uint16_t>(base + i));
    }
    return indices;
}

// ----------------------------------------------------------- the two depths

// The textbook OpenGL projection: depth runs -1 at the near plane to +1 at a
// far plane that has to exist. This is *not* what the engine uses — it is here
// so the left half of the screen has something to be worse than. The engine's
// version is d1::perspective() in math/mat.h.
d1::Mat4 conventional_perspective(float fov_y, float aspect, float near_p, float far_p) {
    const float f = 1.0f / std::tan(fov_y * 0.5f);
    return d1::mat4_from_columns(
        { f / aspect, 0.0f, 0.0f, 0.0f },
        { 0.0f, f, 0.0f, 0.0f },
        { 0.0f, 0.0f, (far_p + near_p) / (near_p - far_p), -1.0f },
        { 0.0f, 0.0f, (2.0f * far_p * near_p) / (near_p - far_p), 0.0f });
}

// The three settings that go with that projection. Raw GL rather than a
// function in gfx/, on purpose: this convention is not one the engine offers,
// and giving it a home would suggest it was a supported choice.
void use_conventional_depth() {
    glClipControl(GL_LOWER_LEFT, GL_NEGATIVE_ONE_TO_ONE);
    glClearDepth(1.0);  // 1 is "far" here, the opposite of reversed-Z
}

}  // namespace

int main() {
    d1::Window window(
        { .title = "d1 - 05 texture", .width = window_width, .height = window_height });
    if (!window.ok()) return 1;

    d1::gfx::print_gl_info();
    d1::gfx::enable_debug_output();

    d1::gfx::Shader textured = d1::gfx::Shader::from_files(
        d1::asset_path("shaders/textured.vert"), d1::asset_path("shaders/textured.frag"));
    d1::gfx::Shader composite = d1::gfx::Shader::from_files(
        d1::asset_path("shaders/composite.vert"), d1::asset_path("shaders/composite.frag"));
    if (!textured.ok() || !composite.ok()) return 1;

    // ---- the texture ----
    constexpr int texture_size = 256;
    const std::vector<std::uint8_t> pixels = checkerboard(texture_size, 8);

    const d1::gfx::Texture2D checker = d1::gfx::Texture2D::from_pixels(
        { .width      = texture_size,
          .height     = texture_size,
          .format     = d1::gfx::TextureFormat::RGBA8,
          .min_filter = d1::gfx::Filter::Linear,   // trilinear, because mipmaps are on
          .mag_filter = d1::gfx::Filter::Nearest,  // crisp squares close up
          .wrap_s     = d1::gfx::Wrap::Repeat,
          .wrap_t     = d1::gfx::Wrap::Repeat,
          .mipmaps    = true },
        pixels.data());
    if (!checker.ok()) return 1;

    d1::log_info("texture: {}x{}, {} mip levels, {} KB uploaded", checker.width(),
                 checker.height(), d1::gfx::mip_levels(texture_size, texture_size),
                 pixels.size() / 1024);

    // ---- the geometry ----
    //
    // Each of these owns its vertices, its indices and the description tying
    // them together, and knows how to draw itself. Nothing below has to keep
    // three objects alive in step or remember how many indices there were.
    const d1::gfx::VertexLayout layout = vertex_layout();

    const std::array<Vertex, 4>      ground_data = ground_quad(20000.0f);
    const std::array<Vertex, 4>      banner_data = wall_quad(5000.0f, 2600.0f);
    const std::vector<Vertex>        cube_data   = textured_cube();
    const std::vector<std::uint16_t> cube_idx    = cube_indices();

    const d1::gfx::Mesh ground = d1::gfx::make_mesh(
        std::span<const Vertex>(ground_data), layout, std::span<const std::uint16_t>(quad_indices));

    // The banners, twenty kilometres away. One metre between them is the whole
    // experiment: it is what the two depth buffers can and cannot tell apart.
    const d1::gfx::Mesh banner = d1::gfx::make_mesh(
        std::span<const Vertex>(banner_data), layout, std::span<const std::uint16_t>(quad_indices));

    const d1::gfx::Mesh cube = d1::gfx::make_mesh(std::span<const Vertex>(cube_data), layout,
                                                  std::span<const std::uint16_t>(cube_idx));

    // The composite pass needs a bound vertex array even though it reads no
    // vertices — core profile refuses to draw without one.
    const d1::gfx::VertexArray empty = d1::gfx::VertexArray::create();

    // ---- the two render targets ----
    const int half_width = window_width / 2;

    d1::gfx::Framebuffer fixed_depth =
        d1::gfx::Framebuffer::create({ .width  = half_width,
                                       .height = window_height,
                                       .colour = d1::gfx::TextureFormat::RGBA8,
                                       .depth  = d1::gfx::TextureFormat::Depth24 });
    d1::gfx::Framebuffer float_depth =
        d1::gfx::Framebuffer::create({ .width  = half_width,
                                       .height = window_height,
                                       .colour = d1::gfx::TextureFormat::RGBA8,
                                       .depth  = d1::gfx::TextureFormat::Depth32F });
    if (!fixed_depth.ok() || !float_depth.ok()) return 1;

    const float aspect = static_cast<float>(half_width) / static_cast<float>(window_height);

    const d1::Mat4 reversed_projection = d1::perspective(d1::radians(55.0f), aspect, near_plane);
    const d1::Mat4 conventional_projection =
        conventional_perspective(d1::radians(55.0f), aspect, near_plane, far_plane);

    d1::log_info("left:  24-bit fixed-point depth, conventional Z (far plane at {:.0f} m)",
                 far_plane);
    d1::log_info("right: 32-bit float depth, reversed Z (far plane at infinity)");
    d1::log_info("the orange banner is 1 m nearer than the grey one, 20 km away, and drawn "
                 "second - it should be in front");

    // ---- the materials ----
    //
    // One per surface. Each holds the shader, the texture, the constants that
    // never change, and the state it is drawn under; only the matrix is set per
    // frame. Applying one sets all of it, so no surface can inherit a value
    // from whatever was drawn before it.
    const auto make_material = [&](d1::Vec2 uv_scale, d1::Vec3 tint) {
        d1::gfx::Material material(&textured);
        material.set("u_uv_scale", uv_scale);
        material.set("u_tint", tint);
        material.set_texture("u_texture", &checker);
        return material;
    };

    d1::gfx::Material ground_material     = make_material({ 4000.0f, 4000.0f },
                                                          { 0.55f, 0.58f, 0.66f });
    d1::gfx::Material far_banner_material = make_material({ 6.0f, 3.0f },
                                                          { 0.62f, 0.66f, 0.72f });
    d1::gfx::Material near_banner_material = make_material({ 6.0f, 3.0f },
                                                           { 0.95f, 0.58f, 0.22f });
    d1::gfx::Material cube_material = make_material({ 1.0f, 1.0f }, { 0.70f, 0.85f, 1.0f });

    d1::gfx::Material screen_material(&composite);
    screen_material.set("u_vignette", 0.55f);
    screen_material.state.depth_test = d1::gfx::DepthTest::Off;
    screen_material.state.cull       = d1::gfx::CullMode::None;

    // Draws one surface: point its material at where it is, apply, draw.
    const auto draw = [](d1::gfx::Material& material, const d1::Mat4& mvp,
                         const d1::gfx::Mesh& mesh) {
        material.set("u_mvp", mvp);
        material.apply();
        mesh.draw();
    };

    d1::FrameTimer timer;
    while (!window.should_close()) {
        window.poll_events();
        timer.begin_frame();
        textured.reload_if_changed();
        composite.reload_if_changed();

        const float time = static_cast<float>(timer.total());

        // The camera drifts forward and back, so the distance at which the left
        // half falls apart is visible rather than something to take on trust.
        const float eye_z = 14.0f + 9.0f * std::sin(time * 0.25f);
        const d1::Mat4 view =
            d1::look_at({ 0.0f, 1.9f, eye_z }, { 0.0f, 1.1f, eye_z - 12.0f });

        const d1::Mat4 ground_model = d1::mat4_identity;

        // Two banners a metre apart. The grey one is drawn first and is further
        // away; the orange one is nearer and drawn second, so a depth buffer
        // that can tell them apart puts orange in front.
        // They overlap across the middle of the screen, which is the only part
        // of the picture the comparison is about — so nothing else is allowed
        // to sit in front of it.
        const d1::Mat4 far_banner_model =
            d1::mat4_translation({ -2500.0f, 3100.0f, -20000.0f });
        const d1::Mat4 near_banner_model =
            d1::mat4_translation({ 2500.0f, 2400.0f, -19999.0f });

        const d1::Mat4 cube_model = d1::mat4_translation({ -3.1f, 1.35f, eye_z - 7.0f }) *
                                    d1::mat4_rotation_y(time * 0.6f) *
                                    d1::mat4_rotation_x(time * 0.31f) * d1::mat4_scale(0.9f);

        // The whole scene, drawn with whichever projection the pass is using.
        // The only thing that changes between the two passes is the depth
        // comparison, and it changes because the convention does.
        const auto draw_scene = [&](const d1::Mat4& projection, d1::gfx::DepthTest test) {
            for (d1::gfx::Material* material : { &ground_material, &far_banner_material,
                                                 &near_banner_material, &cube_material }) {
                material->state.depth_test = test;
            }
            glClearColor(0.08f, 0.09f, 0.13f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

            const d1::Mat4 view_projection = projection * view;
            draw(ground_material, view_projection * ground_model, ground);
            draw(far_banner_material, view_projection * far_banner_model, banner);
            draw(near_banner_material, view_projection * near_banner_model, banner);
            draw(cube_material, view_projection * cube_model, cube);
        };

        // ---------- left: conventional Z into a fixed-point depth buffer ----------
        use_conventional_depth();
        fixed_depth.bind();
        draw_scene(conventional_projection, d1::gfx::DepthTest::Less);

        // ---------- right: reversed Z into a floating-point depth buffer ----------
        d1::gfx::enable_reversed_z();
        float_depth.bind();
        draw_scene(reversed_projection, d1::gfx::DepthTest::Greater);

        // ---------- both, side by side, through the composite pass ----------
        d1::gfx::Framebuffer::bind_default(window_width, window_height);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        empty.bind();

        glViewport(0, 0, half_width, window_height);
        screen_material.set_texture("u_screen", &fixed_depth.colour_texture());
        screen_material.apply();
        glDrawArrays(GL_TRIANGLES, 0, 3);

        glViewport(half_width, 0, half_width, window_height);
        screen_material.set_texture("u_screen", &float_depth.colour_texture());
        screen_material.apply();
        glDrawArrays(GL_TRIANGLES, 0, 3);

        window.swap();
    }
    return 0;
}

// Why the two halves differ, in numbers.
//
// A 24-bit fixed-point buffer holds 16.7 million distinct depths, and a
// conventional projection spends nearly all of them within a few metres of the
// camera, because what it stores is 1/z. How far apart two surfaces have to be
// at distance d before they land on different values works out as
//
//     one depth step  =  d² · (f - n) / (2^24 · f · n)
//
// which at d = 20 km, with n = 0.1 m and f = 50 km, is **238 metres**. The
// banners are one metre apart. That is four thousandths of a single step, so
// both land on the same depth, and GL_LESS gives the pixel to whichever was
// drawn first — the grey one, which is further away.
//
// Reversed-Z into a 32-bit float buffer stores near/z instead, and a float's
// precision scales with its own magnitude, which cancels the 1/z almost
// exactly. What is left is a roughly constant *relative* precision, and one
// step at the same distance is **2.4 millimetres**. A metre is 419 steps.
//
// That is the whole argument for the convention, and it is also why it was not
// demonstrable until this step: a window's depth buffer is fixed-point, so
// reversing it changes nothing at all. The convention needed a render target to
// become worth having.
