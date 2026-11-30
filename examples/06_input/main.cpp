// examples/06_input/main.cpp
//
// Step 6 — input, and the loop that keeps simulation and rendering apart.
//
// Fly around with WASD and the mouse, or with a gamepad if one is plugged in.
// Tab releases the mouse so you can get to your other windows; Esc quits.
//
// The two cubes are the other half of the example. Both are simulated by the
// same code at the same fixed **fifteen steps a second**, deliberately slow
// enough to see. The difference is only in how they are drawn:
//
//   Left    drawn where the last simulation step left it. It visibly steps,
//           because it is being shown fifteen positions a second on a screen
//           asking for sixty
//   Right   drawn between the last two steps, using how far through the current
//           step the frame happens to fall. Same fifteen steps a second, and it
//           looks smooth
//
// That is what a fixed timestep costs and what interpolation buys back. The
// fixed part is not optional for anything with physics in it: a simulation
// advanced by whatever the frame time happened to be gives a different result
// on a fast machine than a slow one, so the same jump clears the same gap on
// one computer and not the other. core/FrameTimer is what splits the two
// apart — step_fixed() to advance, alpha() to draw between.

#include "d1/core/clock.h"
#include "d1/core/file.h"
#include "d1/core/log.h"
#include "d1/gfx/depth.h"
#include "d1/gfx/gl_debug.h"
#include "d1/gfx/material.h"
#include "d1/gfx/mesh.h"
#include "d1/gfx/shader.h"
#include "d1/gfx/texture.h"
#include "d1/math/mat.h"
#include "d1/platform/action_map.h"
#include "d1/platform/input.h"
#include "d1/platform/window.h"

#include <glad/gl.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

namespace {

constexpr float simulation_hz = 15.0f;  // slow on purpose, so stepping is visible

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

// Wound so the two triangles face up. Checked with a cross product rather than
// by looking, which is how the last two of these went wrong.
std::array<Vertex, 4> ground_quad(float half) {
    return { { { { -half, 0.0f, half }, { 0.0f, 0.0f } },
               { { half, 0.0f, half }, { 1.0f, 0.0f } },
               { { half, 0.0f, -half }, { 1.0f, 1.0f } },
               { { -half, 0.0f, -half }, { 0.0f, 1.0f } } } };
}

constexpr std::array<std::uint16_t, 6> quad_indices = { 0, 1, 2, 0, 2, 3 };

std::vector<Vertex> textured_cube() {
    struct Face {
        d1::Vec3 origin, u, v;
    };
    const std::array<Face, 6> faces = { {
        { { 1.0f, -1.0f, -1.0f }, { 0.0f, 2.0f, 0.0f }, { 0.0f, 0.0f, 2.0f } },
        { { -1.0f, -1.0f, 1.0f }, { 0.0f, 2.0f, 0.0f }, { 0.0f, 0.0f, -2.0f } },
        { { -1.0f, 1.0f, 1.0f }, { 2.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, -2.0f } },
        { { -1.0f, -1.0f, -1.0f }, { 2.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 2.0f } },
        { { -1.0f, -1.0f, 1.0f }, { 2.0f, 0.0f, 0.0f }, { 0.0f, 2.0f, 0.0f } },
        { { 1.0f, -1.0f, -1.0f }, { -2.0f, 0.0f, 0.0f }, { 0.0f, 2.0f, 0.0f } },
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

std::vector<std::uint8_t> checkerboard(int size, int squares) {
    std::vector<std::uint8_t> pixels(static_cast<size_t>(size) * static_cast<size_t>(size) * 4);
    const int square = size / squares;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const bool light = ((x / square) + (y / square)) % 2 == 0;
            const std::uint8_t value = light ? 205 : 70;
            const size_t i =
                (static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x)) * 4;
            pixels[i + 0] = value;
            pixels[i + 1] = static_cast<std::uint8_t>(value * 0.95f);
            pixels[i + 2] = static_cast<std::uint8_t>(value * 0.87f);
            pixels[i + 3] = 255;
        }
    }
    return pixels;
}

// ------------------------------------------------------------- the camera

// Yaw turns about Y, pitch about the camera's own right. Held as two angles
// rather than as a quaternion so that "don't let the player look past straight
// up" is a clamp rather than a special case — the reason nearly every
// first-person camera is written this way.
struct FlyCamera {
    d1::Vec3 position{ 0.0f, 2.2f, 9.0f };
    float    yaw   = 0.0f;  // 0 looks down -Z, the engine's forward
    float    pitch = 0.0f;

    d1::Vec3 forward() const {
        return { std::sin(yaw) * std::cos(pitch), std::sin(pitch),
                 -std::cos(yaw) * std::cos(pitch) };
    }
    d1::Vec3 right() const { return { std::cos(yaw), 0.0f, std::sin(yaw) }; }

    d1::Mat4 view() const { return d1::look_at(position, position + forward()); }
};

// ---------------------------------------------------------- the simulation

// Advanced only inside step_fixed(), never per frame. Keeping the previous
// position is the whole of what interpolation needs.
struct Bouncer {
    float previous_height = 4.0f;
    float height          = 4.0f;
    float velocity        = 0.0f;

    void step(float dt) {
        previous_height = height;

        velocity += -12.0f * dt;
        height += velocity * dt;

        if (height < 1.0f) {
            height   = 1.0f;
            velocity = -velocity * 0.86f;   // a little energy lost each bounce
            if (std::fabs(velocity) < 1.2f) velocity = 7.4f;  // kick it going again
        }
    }

    // Where to draw it: `alpha` is how far the current frame falls between the
    // last two steps, so 0 is the previous step and 1 is the latest one.
    float draw_height(float alpha) const { return d1::lerp(previous_height, height, alpha); }
};

}  // namespace

int main() {
    d1::Window window({ .title           = "d1 - 06 input",
                        .width           = 1280,
                        .height          = 720,
                        // This example handles Esc itself, because it has to
                        // release the mouse on the way out.
                        .close_on_escape = false });
    if (!window.ok()) return 1;

    d1::gfx::print_gl_info();
    d1::gfx::enable_debug_output();
    d1::gfx::enable_reversed_z();

    d1::gfx::Shader shader = d1::gfx::Shader::from_files(
        d1::asset_path("shaders/textured.vert"), d1::asset_path("shaders/textured.frag"));
    if (!shader.ok()) return 1;

    const std::vector<std::uint8_t> pixels = checkerboard(256, 8);
    const d1::gfx::Texture2D        checker =
        d1::gfx::Texture2D::from_pixels({ .width      = 256,
                                          .height     = 256,
                                          .min_filter = d1::gfx::Filter::Linear,
                                          .mag_filter = d1::gfx::Filter::Nearest,
                                          .mipmaps    = true },
                                        pixels.data());

    const d1::gfx::VertexLayout      layout      = vertex_layout();
    const std::array<Vertex, 4>      ground_data = ground_quad(400.0f);
    const std::vector<Vertex>        cube_data   = textured_cube();
    const std::vector<std::uint16_t> cube_idx    = cube_indices();

    const d1::gfx::Mesh ground = d1::gfx::make_mesh(
        std::span<const Vertex>(ground_data), layout, std::span<const std::uint16_t>(quad_indices));
    const d1::gfx::Mesh cube = d1::gfx::make_mesh(std::span<const Vertex>(cube_data), layout,
                                                  std::span<const std::uint16_t>(cube_idx));

    const auto make_material = [&](d1::Vec2 uv_scale, d1::Vec3 tint) {
        d1::gfx::Material material(&shader);
        material.set("u_uv_scale", uv_scale);
        material.set("u_tint", tint);
        material.set_texture("u_texture", &checker);
        return material;
    };
    d1::gfx::Material ground_material = make_material({ 200.0f, 200.0f }, { 0.52f, 0.55f, 0.62f });
    d1::gfx::Material stepped_material = make_material({ 1.0f, 1.0f }, { 0.95f, 0.45f, 0.35f });
    d1::gfx::Material smooth_material  = make_material({ 1.0f, 1.0f }, { 0.40f, 0.80f, 0.55f });

    // ---- the bindings ----
    //
    // Every one of these is named once, here. Nothing below asks about a key.
    d1::ActionMap actions;
    actions.bind_axis("move_right", d1::Key::A, d1::Key::D);
    actions.bind_stick("move_right", d1::GamepadAxis::LeftX);
    actions.bind_axis("move_forward", d1::Key::S, d1::Key::W);
    actions.bind_stick("move_forward", d1::GamepadAxis::LeftY);
    actions.bind_axis("move_up", d1::Key::LeftCtrl, d1::Key::Space);
    actions.bind_axis("look_x", d1::Key::Left, d1::Key::Right);
    actions.bind_stick("look_x", d1::GamepadAxis::RightX);
    actions.bind_axis("look_y", d1::Key::Down, d1::Key::Up);
    actions.bind_stick("look_y", d1::GamepadAxis::RightY);

    actions.bind("sprint", d1::Key::LeftShift);
    actions.bind("sprint", d1::GamepadButton::LeftShoulder);
    actions.bind("toggle_mouse", d1::Key::Tab);
    actions.bind("toggle_mouse", d1::GamepadButton::Start);
    actions.bind("rumble", d1::Key::R);
    actions.bind("rumble", d1::GamepadButton::A);
    actions.bind("quit", d1::Key::Escape);
    actions.bind("quit", d1::GamepadButton::Back);

    d1::log_info("controls:  WASD move | mouse look | Space/Ctrl up and down | Shift sprint");
    d1::log_info("           Tab release the mouse | R rumble | Esc quit");
    d1::log_info("           a gamepad works for all of it - left stick moves, right stick looks");
    d1::log_info("simulation runs at {:.0f} Hz: the left cube is drawn where the last step left "
                 "it, the right one between steps",
                 simulation_hz);

    d1::Input input;
    window.set_mouse_captured(true);

    FlyCamera camera;
    Bouncer   bouncer;

    d1::FrameTimer timer(1.0 / static_cast<double>(simulation_hz));
    double         last_report = 0.0;

    while (!window.should_close()) {
        input.begin_frame();
        window.poll_events(input);
        timer.begin_frame();
        shader.reload_if_changed();

        if (actions.pressed(input, "quit")) {
            window.set_mouse_captured(false);
            window.request_close();
        }
        if (actions.pressed(input, "toggle_mouse")) {
            window.set_mouse_captured(!window.mouse_captured());
        }
        if (actions.pressed(input, "rumble")) {
            input.rumble(0.7f, 0.7f, 0.25f);
            d1::log_info("rumble (silent unless a pad with motors is connected)");
        }

        // ---- looking ----
        //
        // The mouse is a delta in pixels and the stick is a rate, so they are
        // scaled differently and added. A mouse that is not captured is not
        // looking around — it is being used to click on something else.
        const float dt = static_cast<float>(timer.delta());
        if (window.mouse_captured()) {
            camera.yaw += input.mouse_delta().x * 0.0026f;
            camera.pitch -= input.mouse_delta().y * 0.0026f;
        }
        camera.yaw += actions.axis(input, "look_x") * 2.6f * dt;
        camera.pitch += actions.axis(input, "look_y") * 2.6f * dt;

        // Stop just short of straight up and down: at exactly vertical the
        // forward vector and world up are parallel and there is no unique
        // right vector, which makes the view spin on its own.
        camera.pitch = d1::clamp(camera.pitch, d1::radians(-89.0f), d1::radians(89.0f));

        // ---- moving ----
        const float speed = actions.down(input, "sprint") ? 26.0f : 9.0f;
        const d1::Vec2 move = actions.axis2(input, "move_right", "move_forward");
        camera.position = camera.position + camera.right() * (move.x * speed * dt) +
                          camera.forward() * (move.y * speed * dt) +
                          d1::axis::up * (actions.axis(input, "move_up") * speed * dt);
        camera.position.y = d1::max(camera.position.y, 0.4f);

        // ---- the fixed-rate simulation ----
        //
        // This runs however many times it is owed, which is usually zero or
        // one and is two after a hitch. Rendering happens once, afterwards.
        while (timer.step_fixed()) {
            bouncer.step(static_cast<float>(timer.fixed_dt()));
        }
        const float alpha = static_cast<float>(timer.alpha());

        // ---- drawing ----
        const float aspect =
            static_cast<float>(window.width()) / static_cast<float>(window.height());
        const d1::Mat4 view_projection =
            d1::perspective(d1::radians(65.0f), aspect, 0.1f) * camera.view();

        glViewport(0, 0, window.width(), window.height());
        glClearColor(0.07f, 0.08f, 0.11f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        const auto draw = [&](d1::gfx::Material& material, const d1::Mat4& model,
                              const d1::gfx::Mesh& mesh) {
            material.set("u_mvp", view_projection * model);
            material.apply();
            mesh.draw();
        };

        draw(ground_material, d1::mat4_identity, ground);

        // Same simulation, drawn two different ways.
        draw(stepped_material,
             d1::mat4_translation({ -2.2f, bouncer.height, 0.0f }) * d1::mat4_scale(0.85f), cube);
        draw(smooth_material,
             d1::mat4_translation({ 2.2f, bouncer.draw_height(alpha), 0.0f }) *
                 d1::mat4_scale(0.85f),
             cube);

        window.swap();

        // A line a second, so the terminal says what the pad is doing without
        // needing text on screen — that arrives in step 12.
        if (timer.total() - last_report > 1.0) {
            last_report = timer.total();
            d1::log_trace("{:.0f} fps | {} gamepad(s) | camera ({:.1f}, {:.1f}, {:.1f})",
                          timer.fps(), input.gamepad_count(), camera.position.x,
                          camera.position.y, camera.position.z);
        }
    }
    return 0;
}
