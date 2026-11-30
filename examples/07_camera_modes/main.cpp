// examples/07_camera_modes/main.cpp
//
// Step 7b — the three camera controllers, over one scene, switched live.
//
//   1  FLY           go anywhere, including straight up. Forward means where
//                    you are looking, so flying while pitched up climbs. What a
//                    level editor or a debug camera uses
//   2  FIRST PERSON  walking. Your eyes are 1.7 m off the ground and stay
//                    there. Look at the sky, hold forward, and you walk forward
//                    instead of taking off — that one difference is the whole
//                    of what separates this from flying
//   3  ORBIT         circle the tall pillar in the middle and always face it.
//                    The mouse swings you around it; the wheel moves you closer
//                    and further. A model viewer or a strategy camera
//
// Tab grabs the mouse for looking, Tab again gives the cursor back. Shift
// sprints. Esc quits.
//
// **The point of this example is the twenty lines under "the bindings".** No
// controller in the engine reads a keyboard: each is handed plain numbers — how
// far to move, how far to turn, whether to sprint — and this file is where key
// bindings become those numbers. Swap that block for a replay file or an AI and
// the controllers never notice. It is also why they are all tested with no
// window at all.

#include "d1/core/clock.h"
#include "d1/core/file.h"
#include "d1/core/log.h"
#include "d1/gfx/camera.h"
#include "d1/gfx/camera_controller.h"
#include "d1/gfx/depth.h"
#include "d1/gfx/gl_debug.h"
#include "d1/gfx/material.h"
#include "d1/gfx/mesh.h"
#include "d1/gfx/render_state.h"
#include "d1/gfx/shader.h"
#include "d1/gfx/texture.h"
#include "d1/math/intersect.h"
#include "d1/math/mat.h"
#include "d1/math/shapes.h"
#include "d1/platform/action_map.h"
#include "d1/platform/input.h"
#include "d1/platform/window.h"

#include <glad/gl.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace {

struct Vertex {
    d1::Vec3 position;
    d1::Vec2 uv;
};
static_assert(sizeof(Vertex) == 20, "Vertex has padding in it, so the layout below would lie");

constexpr std::array<std::uint16_t, 6> quad_indices = { 0, 1, 2, 0, 2, 3 };

d1::gfx::VertexLayout vertex_layout() {
    d1::gfx::VertexLayout layout;
    layout.add(0, d1::gfx::AttribType::Vec3).add(1, d1::gfx::AttribType::Vec2);
    return layout;
}

std::array<Vertex, 4> ground_quad(float half) {
    return { { { { -half, 0.0f, half }, { 0.0f, 0.0f } },
               { { half, 0.0f, half }, { 1.0f, 0.0f } },
               { { half, 0.0f, -half }, { 1.0f, 1.0f } },
               { { -half, 0.0f, -half }, { 0.0f, 1.0f } } } };
}

std::vector<Vertex> unit_cube() {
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
            const bool         light = ((x / square) + (y / square)) % 2 == 0;
            const std::uint8_t value = light ? 210 : 80;
            const size_t       i =
                (static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x)) * 4;
            pixels[i + 0] = value;
            pixels[i + 1] = static_cast<std::uint8_t>(value * 0.95f);
            pixels[i + 2] = static_cast<std::uint8_t>(value * 0.88f);
            pixels[i + 3] = 255;
        }
    }
    return pixels;
}

// A pillar: somewhere to stand next to, so that walking, flying and orbiting
// feel different rather than all being "moving through empty space".
struct Pillar {
    d1::Vec3 centre;
    d1::Vec3 half;
    d1::Vec3 tint;
};

std::vector<Pillar> build_scene() {
    std::vector<Pillar> pillars;

    // The thing orbit circles, in the middle.
    pillars.push_back({ { 0.0f, 6.0f, 0.0f }, { 1.6f, 6.0f, 1.6f }, { 0.95f, 0.75f, 0.35f } });

    // A ring around it, at eye-catching heights, plus a low wall to walk past.
    for (int i = 0; i < 12; ++i) {
        const float angle  = static_cast<float>(i) * (6.2831853f / 12.0f);
        const float radius = 26.0f;
        const float height = 2.0f + static_cast<float>(i % 4) * 2.2f;
        pillars.push_back({ { std::sin(angle) * radius, height, std::cos(angle) * radius },
                            { 1.2f, height, 1.2f },
                            { 0.35f + 0.04f * static_cast<float>(i), 0.45f, 0.72f } });
    }
    for (int i = 0; i < 8; ++i) {
        pillars.push_back({ { -40.0f + static_cast<float>(i) * 5.0f, 0.9f, -14.0f },
                            { 2.4f, 0.9f, 0.6f },
                            { 0.5f, 0.55f, 0.5f } });
    }
    return pillars;
}

// A flat level in the XY plane, for the 2D camera. Genuinely 2D rather than a
// top-down look at the 3D scene, because that is what Follow2DController is for.
std::vector<Pillar> build_platforms() {
    std::vector<Pillar> blocks;
    for (int i = -14; i <= 14; ++i) {
        const float x = static_cast<float>(i) * 4.0f;
        const float y = static_cast<float>((i * 7) % 5) * 1.6f - 4.0f;
        blocks.push_back({ { x, y, 0.0f }, { 1.7f, 0.5f, 0.5f }, { 0.40f, 0.52f, 0.68f } });
    }
    for (int i = -6; i <= 6; ++i) {
        blocks.push_back({ { static_cast<float>(i) * 9.0f, 9.0f, 0.0f },
                           { 0.6f, 2.6f, 0.5f },
                           { 0.30f, 0.38f, 0.5f } });
    }
    return blocks;
}

// The thing the follow cameras follow. Moves relative to where the camera is
// pointing, which is what every third-person game does.
struct Character {
    d1::Vec3 position{ 0.0f, 0.0f, 18.0f };
    float    speed = 9.0f;

    void move(d1::Vec2 input, float camera_yaw, float dt) {
        const float len = d1::length(input);
        if (len > 1.0f) input = input / len;
        const d1::Vec3 forward{ -std::sin(camera_yaw), 0.0f, -std::cos(camera_yaw) };
        const d1::Vec3 right{ std::cos(camera_yaw), 0.0f, -std::sin(camera_yaw) };
        position = position + right * (input.x * speed * dt) + forward * (input.y * speed * dt);
    }
};

enum class Mode { Fly, FirstPerson, Orbit, Follow, Follow2D };

const char* name_of(Mode mode) {
    switch (mode) {
        case Mode::Fly:         return "FLY";
        case Mode::FirstPerson: return "FIRST PERSON";
        case Mode::Orbit:       return "ORBIT";
        case Mode::Follow:      return "FOLLOW (third person)";
        case Mode::Follow2D:    return "FOLLOW 2D (deadzone)";
    }
    return "?";
}

}  // namespace

int main() {
    d1::Window window({ .title           = "d1 - 07 camera modes",
                        .width           = 1280,
                        .height          = 720,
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
    const std::vector<Vertex>        cube_data   = unit_cube();
    const std::vector<std::uint16_t> cube_idx    = cube_indices();

    const d1::gfx::Mesh ground = d1::gfx::make_mesh(
        std::span<const Vertex>(ground_data), layout, std::span<const std::uint16_t>(quad_indices));
    const d1::gfx::Mesh cube = d1::gfx::make_mesh(std::span<const Vertex>(cube_data), layout,
                                                  std::span<const std::uint16_t>(cube_idx));

    d1::gfx::Material ground_material(&shader);
    ground_material.set("u_uv_scale", d1::Vec2{ 200.0f, 200.0f });
    ground_material.set("u_tint", d1::Vec3{ 0.42f, 0.45f, 0.52f });
    ground_material.set_texture("u_texture", &checker);

    d1::gfx::Material pillar_material(&shader);
    pillar_material.set("u_uv_scale", d1::Vec2{ 1.0f, 3.0f });
    pillar_material.set("u_tint", d1::axis::one);
    pillar_material.set_texture("u_texture", &checker);

    // ---- the bindings ----
    //
    // Named once, here. Nothing below this block mentions a key, and no
    // controller in the engine ever sees one.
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
    actions.bind_axis("zoom", d1::Key::Z, d1::Key::X);

    actions.bind("sprint", d1::Key::LeftShift);
    actions.bind("sprint", d1::GamepadButton::LeftShoulder);
    actions.bind("mode_fly", d1::Key::Num1);
    actions.bind("mode_walk", d1::Key::Num2);
    actions.bind("mode_orbit", d1::Key::Num3);
    actions.bind("mode_follow", d1::Key::Num4);
    actions.bind("mode_2d", d1::Key::Num5);
    actions.bind("shake", d1::Key::B);
    actions.bind("shake", d1::GamepadButton::B);
    actions.bind("next_mode", d1::GamepadButton::Y);
    actions.bind("toggle_mouse", d1::Key::Tab);
    actions.bind("quit", d1::Key::Escape);
    actions.bind("quit", d1::GamepadButton::Back);

    d1::log_info("controls:  1 fly | 2 first person | 3 orbit | 4 follow | 5 follow 2D");
    d1::log_info("           B shakes the camera, in any mode");
    d1::log_info("           WASD move | mouse look | Space/Ctrl up-down (fly) | Shift sprint");
    d1::log_info("           wheel or Z/X zoom (orbit) | Tab grab the mouse | Esc quit");

    const std::vector<Pillar> scene = build_scene();

    d1::gfx::Camera camera;
    camera.set_perspective(d1::radians(65.0f), 0.1f);

    d1::gfx::FlyController          fly;
    d1::gfx::FirstPersonController  walker;
    d1::gfx::OrbitController        orbit;
    d1::gfx::FollowController       follow;
    d1::gfx::Follow2DController     follow_2d;
    d1::gfx::ScreenShake            shake;

    Character                 character;
    const std::vector<Pillar> platforms = build_platforms();

    fly.position    = { 0.0f, 12.0f, 46.0f };
    fly.look.pitch  = d1::radians(-12.0f);
    walker.position = { 6.0f, 0.0f, 34.0f };
    orbit.target    = { 0.0f, 6.0f, 0.0f };   // the tall pillar in the middle
    orbit.distance  = 34.0f;
    orbit.look.pitch = d1::radians(-18.0f);

    follow.target     = character.position;
    follow.distance   = 7.0f;
    follow.look.pitch = d1::radians(-12.0f);
    follow.snap();

    follow_2d.deadzone = { 5.0f, 3.0f };
    follow_2d.snap();

    Mode mode = Mode::Fly;

    d1::Input input;
    window.set_mouse_captured(false);

    d1::Vec3 previous_position = camera.position();
    float    shown_speed       = 0.0f;

    d1::FrameTimer timer;
    double         last_report = 0.0;

    while (!window.should_close()) {
        input.begin_frame();
        window.poll_events(input);
        timer.begin_frame();
        shader.reload_if_changed();

        const float dt = static_cast<float>(timer.delta());

        if (actions.pressed(input, "quit")) {
            window.set_mouse_captured(false);
            window.request_close();
        }
        if (actions.pressed(input, "toggle_mouse")) {
            window.set_mouse_captured(!window.mouse_captured());
            d1::log_info("mouse {}", window.mouse_captured()
                                         ? "GRABBED (it now turns the camera)"
                                         : "free (cursor is back)");
        }

        // ---- picking a mode ----
        const Mode previous = mode;
        if (actions.pressed(input, "mode_fly")) mode = Mode::Fly;
        if (actions.pressed(input, "mode_walk")) mode = Mode::FirstPerson;
        if (actions.pressed(input, "mode_orbit")) mode = Mode::Orbit;
        if (actions.pressed(input, "mode_follow")) mode = Mode::Follow;
        if (actions.pressed(input, "mode_2d")) mode = Mode::Follow2D;
        if (actions.pressed(input, "shake")) {
            shake.add(0.6f);
            d1::log_info("shake - trauma now {:.2f}, fades over about {:.1f}s", shake.trauma,
                         shake.trauma / shake.decay_per_second);
        }
        if (actions.pressed(input, "next_mode")) {
            mode = mode == Mode::Fly          ? Mode::FirstPerson
                   : mode == Mode::FirstPerson ? Mode::Orbit
                   : mode == Mode::Orbit       ? Mode::Follow
                   : mode == Mode::Follow      ? Mode::Follow2D
                                               : Mode::Fly;
        }
        if (mode != previous) {
            // Carry the heading across, so switching mode turns you to face a
            // new direction only when the mode genuinely demands it. Without
            // this, every switch is a disorienting snap.
            const float yaw   = previous == Mode::Fly           ? fly.look.yaw
                                : previous == Mode::FirstPerson ? walker.look.yaw
                                : previous == Mode::Follow      ? follow.look.yaw
                                                                : orbit.look.yaw;
            fly.look.yaw = walker.look.yaw = orbit.look.yaw = follow.look.yaw = yaw;

            // Walking starts from wherever the camera's eyes were, put back on
            // the floor. Flying starts from where the eyes actually are.
            if (mode == Mode::FirstPerson) {
                walker.position = { camera.position().x, 0.0f, camera.position().z };
            } else if (mode == Mode::Fly) {
                fly.position = camera.position();
            } else if (mode == Mode::Follow) {
                // Snap, or the camera sweeps in from wherever the last mode
                // left it. This is exactly what snap() is for.
                follow.target = character.position;
                follow.snap();
            } else if (mode == Mode::Follow2D) {
                follow_2d.target = { character.position.x, character.position.y };
                follow_2d.snap();
            }
            d1::log_info(
                "mode {} - {}", name_of(mode),
                mode == Mode::Fly ? "Space and Ctrl fly you up and down"
                : mode == Mode::FirstPerson
                    ? "your eyes are 1.7 m up and stay there, whatever you look at"
                : mode == Mode::Orbit ? "the mouse circles the middle pillar, the wheel zooms"
                : mode == Mode::Follow
                    ? "WASD moves the GOLD CUBE; the camera trails it and lags behind on purpose"
                    : "WASD moves the cube; the camera does not budge until it leaves the white box");
        }

        // ---- key bindings become plain numbers ----
        //
        // This is the whole interface between input and the camera controllers.
        // Everything below works the same whether these numbers came from a
        // keyboard, a gamepad, a network packet or a test.
        d1::gfx::CameraInput camera_input;
        camera_input.move   = actions.axis2(input, "move_right", "move_forward");
        camera_input.lift   = actions.axis(input, "move_up");
        camera_input.sprint = actions.down(input, "sprint");
        // Two zoom fields, not one. Z/X is a key held down, so it is a rate.
        // The wheel reports notches that already happened this frame, so it is
        // not — scaling those by dt is what made a wheel click worth 8 cm.
        camera_input.zoom_rate  = actions.axis(input, "zoom");
        camera_input.zoom_steps = -input.wheel();   // wheel up pulls you closer
        if (window.mouse_captured()) camera_input.look_pixels = input.mouse_delta();
        camera_input.look_rate = actions.axis2(input, "look_x", "look_y");

        switch (mode) {
            case Mode::Fly:         fly.update(camera, camera_input, dt); break;
            case Mode::FirstPerson: walker.update(camera, camera_input, dt); break;
            case Mode::Orbit:       orbit.update(camera, camera_input, dt); break;

            case Mode::Follow:
                // In third person the movement keys drive the *character*, and
                // the mouse swings the camera around them.
                character.move(camera_input.move, follow.look.yaw, dt);
                character.position.y = 0.0f;
                follow.target        = character.position;
                follow.update(camera, camera_input, dt);
                break;

            case Mode::Follow2D:
                // A flat level in the XY plane: x is sideways, y is up.
                character.position.x += camera_input.move.x * character.speed * dt;
                character.position.y += camera_input.move.y * character.speed * dt;
                follow_2d.target = { character.position.x, character.position.y };
                follow_2d.update(camera, dt);
                break;
        }

        // The shake goes on top of whatever the controller decided, every
        // frame. Because the controller writes the position afresh each frame,
        // the shake never accumulates — it is a nudge, not a drift.
        shake.update(dt);
        shake.apply(camera);

        // Keep the fly camera above the floor. The controller has no idea there
        // is a floor — that is the game's business, and doing it here rather
        // than inside the controller is exactly why update() drives a camera
        // instead of owning one.
        // 2D wants a flat projection; everything else wants perspective.
        if (mode == Mode::Follow2D) {
            camera.set_orthographic(11.0f, 0.1f, 100.0f);
        } else if (camera.projection_mode() != d1::gfx::Projection::Perspective) {
            camera.set_perspective(d1::radians(65.0f), 0.1f);
        }

        if (mode == Mode::Fly && fly.position.y < 0.5f) {
            fly.position.y = 0.5f;
            camera.set_position(fly.position);
        }

        camera.set_viewport(window.width(), window.height());

        // How fast you are actually travelling, measured rather than assumed.
        // Holding W and holding W+D must read the same number: diagonal
        // movement is not faster than straight, which is hard to judge by eye
        // and obvious in metres per second.
        const float measured = dt > 0.0f ? d1::length(camera.position() - previous_position) / dt
                                         : 0.0f;
        shown_speed          = d1::damp(shown_speed, measured, 0.12f, dt);
        previous_position    = camera.position();

        // ---- drawing ----
        glViewport(0, 0, window.width(), window.height());
        d1::gfx::clear({ 0.07f, 0.08f, 0.11f });

        ground_material.set("u_mvp", camera.view_projection());
        ground_material.apply();
        ground.draw();

        const auto draw_box = [&](d1::Vec3 centre, d1::Vec3 half, d1::Vec3 tint) {
            pillar_material.set("u_tint", tint);
            pillar_material.set("u_mvp", camera.view_projection() * d1::mat4_translation(centre) *
                                             d1::mat4_scale(half));
            pillar_material.apply();
            cube.draw();
        };

        const d1::Frustum frustum = camera.frustum();

        if (mode == Mode::Follow2D) {
            // The flat level, the character, and — the point of this mode — the
            // deadzone drawn as a white outline. Without seeing the box, "the
            // camera did not move" is indistinguishable from "the camera is
            // broken".
            for (const Pillar& block : platforms) draw_box(block.centre, block.half, block.tint);
            draw_box({ character.position.x, character.position.y, 0.0f }, { 0.7f, 0.7f, 0.7f },
                     { 0.95f, 0.75f, 0.35f });

            const d1::Vec2 centre = follow_2d.position;
            const d1::Vec2 half   = follow_2d.deadzone;
            const float    thin   = 0.09f;
            const d1::Vec3 white{ 0.9f, 0.9f, 0.9f };
            draw_box({ centre.x, centre.y + half.y, 1.0f }, { half.x, thin, thin }, white);
            draw_box({ centre.x, centre.y - half.y, 1.0f }, { half.x, thin, thin }, white);
            draw_box({ centre.x - half.x, centre.y, 1.0f }, { thin, half.y, thin }, white);
            draw_box({ centre.x + half.x, centre.y, 1.0f }, { thin, half.y, thin }, white);

            window.swap();
            if (timer.total() - last_report > 1.0) {
                last_report = timer.total();
                const d1::Vec2 inside{ character.position.x - follow_2d.position.x,
                                       character.position.y - follow_2d.position.y };
                d1::log_trace("{:.0f} fps | {} | camera ({:.1f}, {:.1f}) | target is ({:.1f}, "
                              "{:.1f}) from centre, box is ({:.1f}, {:.1f}){}",
                              timer.fps(), name_of(mode), follow_2d.position.x,
                              follow_2d.position.y, inside.x, inside.y, follow_2d.deadzone.x,
                              follow_2d.deadzone.y,
                              shake.trauma > 0.0f ? std::format(" | shaking {:.2f}", shake.trauma)
                                                  : std::string());
            }
            continue;
        }

        if (mode == Mode::Follow) {
            draw_box(character.position + d1::Vec3{ 0.0f, 1.0f, 0.0f }, { 0.6f, 1.0f, 0.6f },
                     { 0.95f, 0.75f, 0.35f });
        }

        for (const Pillar& pillar : scene) {
            const d1::AABB bounds{ pillar.centre - pillar.half, pillar.centre + pillar.half };
            if (!d1::overlaps(frustum, bounds)) continue;

            pillar_material.set("u_tint", pillar.tint);
            pillar_material.set("u_mvp", camera.view_projection() *
                                             d1::mat4_translation(pillar.centre) *
                                             d1::mat4_scale(pillar.half));
            pillar_material.apply();
            cube.draw();
        }

        window.swap();

        if (timer.total() - last_report > 1.0) {
            last_report = timer.total();
            d1::log_trace("{:.0f} fps | {} | moving {:.1f} m/s | eyes at ({:.1f}, {:.1f}, {:.1f}) "
                          "| yaw {:.0f} pitch {:.0f}{}",
                          timer.fps(), name_of(mode), shown_speed, camera.position().x,
                          camera.position().y, camera.position().z,
                          d1::degrees(mode == Mode::Fly           ? fly.look.yaw
                                      : mode == Mode::FirstPerson ? walker.look.yaw
                                                                  : orbit.look.yaw),
                          d1::degrees(mode == Mode::Fly           ? fly.look.pitch
                                      : mode == Mode::FirstPerson ? walker.look.pitch
                                                                  : orbit.look.pitch),
                          mode == Mode::Orbit
                              ? std::format(" | {:.1f} m from the pillar", orbit.distance)
                          : mode == Mode::Follow
                              ? std::format(" | {:.1f} m behind, lagging {:.2f} m",
                                            follow.distance,
                                            d1::length(follow.target + follow.target_offset -
                                                       follow.aim))
                              : std::string());
        }
    }
    return 0;
}
