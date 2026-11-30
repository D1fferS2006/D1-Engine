// examples/07_camera/main.cpp
//
// Step 7a — the camera, and the three things a game asks of one that a bare
// matrix cannot answer.
//
// The scene is a field of 256 cubes. Fly with WASD and the mouse, exactly as in
// 06_input — except that nothing here computes a view matrix, an aspect ratio
// or a projection. The camera does, and this file only tells it where to be.
//
//   Left click   picks the cube under the cursor, using ray_from_screen. The
//                ray goes to raycast() from math/intersect.h and the nearest
//                hit wins. The picked cube turns white and grows a marker
//   The marker   is placed with world_to_screen, which is the opposite
//                direction: a world position turned into a pixel. Fly past the
//                cube and turn around — the marker vanishes the moment the cube
//                is behind you rather than reappearing mirrored on the far side
//                of the screen, which is what forgetting to check w looks like
//   F            freezes the culling frustum where it stands. Fly away and the
//                world is cut off along six invisible planes: everything the
//                frozen camera could not see has stopped being drawn. That is
//                frustum culling made visible, which it otherwise never is —
//                the whole point of it is that you cannot tell
//   C            turns culling off, so the count in the terminal goes back to
//                256 and the frozen slice fills in again
//   O            switches between perspective and orthographic. The same scene,
//                the same camera, the same picking — distance simply stops
//                making things smaller
//
// The mouse starts **free**, so the cursor is yours and clicking picks straight
// away. Tab grabs it for mouse-look, and Tab again gives it back; while it is
// grabbed the crosshair at the centre of the screen is what picks. The arrow
// keys turn the camera either way, so there is always a way to look around
// without giving up the cursor. Esc quits.

#include "d1/core/clock.h"
#include "d1/core/file.h"
#include "d1/core/log.h"
#include "d1/gfx/camera.h"
#include "d1/gfx/debug_draw.h"
#include "d1/gfx/depth.h"
#include "d1/gfx/gl_debug.h"
#include "d1/gfx/material.h"
#include "d1/gfx/mesh.h"
#include "d1/gfx/render_state.h"
#include "d1/gfx/shader.h"
#include "d1/gfx/texture.h"
#include "d1/math/intersect.h"
#include "d1/math/mat.h"
#include "d1/math/noise.h"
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

constexpr int   grid_side    = 16;      // 16 x 16 cubes
constexpr float grid_spacing = 7.0f;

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

constexpr std::array<std::uint16_t, 6> quad_indices = { 0, 1, 2, 0, 2, 3 };

std::array<Vertex, 4> ground_quad(float half) {
    return { { { { -half, 0.0f, half }, { 0.0f, 0.0f } },
               { { half, 0.0f, half }, { 1.0f, 0.0f } },
               { { half, 0.0f, -half }, { 1.0f, 1.0f } },
               { { -half, 0.0f, -half }, { 0.0f, 1.0f } } } };
}

// A quad in the XY plane running 0..1, for drawing in screen space.
std::array<Vertex, 4> screen_quad() {
    return { { { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f } },
               { { 1.0f, 0.0f, 0.0f }, { 1.0f, 0.0f } },
               { { 1.0f, 1.0f, 0.0f }, { 1.0f, 1.0f } },
               { { 0.0f, 1.0f, 0.0f }, { 0.0f, 1.0f } } } };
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

// ------------------------------------------------------------------ the scene

// A cube is where it is, how big it is, and what colour. The AABB is what both
// culling and picking actually work on — neither ever looks at the mesh.
struct Box {
    d1::AABB bounds;
    d1::Vec3 tint;
};

std::vector<Box> build_field() {
    std::vector<Box> boxes;
    boxes.reserve(static_cast<size_t>(grid_side) * static_cast<size_t>(grid_side));

    const float offset = (grid_side - 1) * grid_spacing * 0.5f;
    for (int z = 0; z < grid_side; ++z) {
        for (int x = 0; x < grid_side; ++x) {
            // Noise rather than a random number, so the field has shape to it
            // and looks the same every run — easier to describe a bug in.
            const float n = d1::simplex_2d({ static_cast<float>(x) * 0.21f,
                                             static_cast<float>(z) * 0.21f });
            const float height = 1.4f + (n * 0.5f + 0.5f) * 5.0f;

            const d1::Vec3 centre{ static_cast<float>(x) * grid_spacing - offset, height,
                                   static_cast<float>(z) * grid_spacing - offset };
            const d1::Vec3 half{ 1.1f, height, 1.1f };

            boxes.push_back({ d1::AABB{ centre - half, centre + half },
                              { 0.35f + 0.5f * (n * 0.5f + 0.5f), 0.45f,
                                0.75f - 0.35f * (n * 0.5f + 0.5f) } });
        }
    }
    return boxes;
}

}  // namespace

int main() {
    d1::Window window({ .title           = "d1 - 07 camera",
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

    // One white texel, so the screen-space marker can use the same shader as
    // everything else and take its colour from the tint alone.
    const std::array<std::uint8_t, 4> white_pixel = { 255, 255, 255, 255 };
    const d1::gfx::Texture2D          white =
        d1::gfx::Texture2D::from_pixels({ .width = 1, .height = 1 }, white_pixel.data());

    const d1::gfx::VertexLayout      layout      = vertex_layout();
    const std::array<Vertex, 4>      ground_data = ground_quad(900.0f);
    const std::array<Vertex, 4>      marker_data = screen_quad();
    const std::vector<Vertex>        cube_data   = unit_cube();
    const std::vector<std::uint16_t> cube_idx    = cube_indices();

    const d1::gfx::Mesh ground = d1::gfx::make_mesh(
        std::span<const Vertex>(ground_data), layout, std::span<const std::uint16_t>(quad_indices));
    const d1::gfx::Mesh marker = d1::gfx::make_mesh(
        std::span<const Vertex>(marker_data), layout, std::span<const std::uint16_t>(quad_indices));
    const d1::gfx::Mesh cube = d1::gfx::make_mesh(std::span<const Vertex>(cube_data), layout,
                                                  std::span<const std::uint16_t>(cube_idx));

    const auto make_material = [&](const d1::gfx::Texture2D& texture, d1::Vec2 uv_scale) {
        d1::gfx::Material material(&shader);
        material.set("u_uv_scale", uv_scale);
        material.set("u_tint", d1::axis::one);
        material.set_texture("u_texture", &texture);
        return material;
    };
    d1::gfx::Material ground_material = make_material(checker, { 450.0f, 450.0f });
    d1::gfx::Material cube_material   = make_material(checker, { 1.0f, 2.0f });
    d1::gfx::Material marker_material = make_material(white, { 1.0f, 1.0f });

    // The marker is drawn over the top of the scene, so it neither tests depth
    // nor writes it. Culling is off because a screen-space quad has no
    // meaningful facing.
    marker_material.state.depth_test  = d1::gfx::DepthTest::Off;
    marker_material.state.depth_write = false;
    marker_material.state.cull        = d1::gfx::CullMode::None;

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
    actions.bind("pick", d1::MouseButton::Left);
    actions.bind("pick", d1::GamepadButton::A);
    actions.bind("freeze_frustum", d1::Key::F);
    actions.bind("freeze_frustum", d1::GamepadButton::X);
    actions.bind("toggle_culling", d1::Key::C);
    actions.bind("toggle_projection", d1::Key::O);
    actions.bind("toggle_projection", d1::GamepadButton::Y);
    actions.bind("toggle_mouse", d1::Key::Tab);
    actions.bind("quit", d1::Key::Escape);
    actions.bind("quit", d1::GamepadButton::Back);

    d1::log_info("controls:  WASD move | mouse look | Space/Ctrl up and down | Shift sprint");
    d1::log_info("           left click pick | F freeze the culling frustum | C culling on/off");
    d1::log_info("           O perspective/orthographic | Esc quit");
    d1::log_info("the mouse starts FREE, so you can click cubes. Press Tab to grab it for looking.");

    const std::vector<Box> field = build_field();

    d1::gfx::Camera camera;
    camera.set_perspective(d1::radians(65.0f), 0.1f);
    camera.set_position({ 0.0f, 14.0f, 70.0f });

    // Held as two angles rather than as the camera's quaternion, because
    // "never look past straight up" is a clamp on a number and a special case
    // on a rotation. The camera is told the result; it does not hold angles.
    float yaw   = 0.0f;
    float pitch = d1::radians(-8.0f);

    d1::gfx::DebugDraw debug;
    if (!debug.create()) return 1;

    bool culling_on     = true;
    bool frustum_frozen = false;
    d1::Frustum frozen_frustum;

    // A copy of the whole camera, not just its six planes. Planes have
    // forgotten whether they came from a perspective or an orthographic
    // projection, and the two are drawn differently — a wedge against a box.
    d1::gfx::Camera frozen_camera;

    int  selected             = -1;   // index into `field`, or -1 for nothing
    bool marker_was_on_screen = false;

    d1::Input input;
    window.set_mouse_captured(false);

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
            d1::log_info("mouse {} | yaw {:.0f} deg | pitch {:.0f} deg",
                         window.mouse_captured() ? "GRABBED (it now turns the camera)"
                                                 : "free (cursor is back)",
                         d1::degrees(yaw), d1::degrees(pitch));
        }

        // ---- where the camera is ----
        if (window.mouse_captured()) {
            // Moving the mouse right turns the view right, which is a *negative*
            // turn about +Y: looking down -Z, a positive rotation about up
            // swings toward -X. The sign belongs here, at the input, rather
            // than hidden inside the rotation.
            yaw -= input.mouse_delta().x * 0.0026f;
            pitch -= input.mouse_delta().y * 0.0026f;
        }
        yaw -= actions.axis(input, "look_x") * 2.6f * dt;
        pitch += actions.axis(input, "look_y") * 2.6f * dt;
        pitch = d1::clamp(pitch, d1::radians(-89.0f), d1::radians(89.0f));

        camera.set_orientation(d1::quat_from_axis_y(yaw) * d1::quat_from_axis_x(pitch));

        const float     speed = actions.down(input, "sprint") ? 60.0f : 20.0f;
        const d1::Vec2  move  = actions.axis2(input, "move_right", "move_forward");
        const d1::Vec3  step  = camera.right() * (move.x * speed * dt) +
                               camera.forward() * (move.y * speed * dt) +
                               d1::axis::up * (actions.axis(input, "move_up") * speed * dt);
        d1::Vec3 position = camera.position() + step;
        position.y        = d1::max(position.y, 0.6f);
        camera.set_position(position);

        // The window can be resized at any time, and this is the only line
        // anywhere that has to care.
        camera.set_viewport(window.width(), window.height());

        // ---- the lens ----
        if (actions.pressed(input, "toggle_projection")) {
            if (camera.projection_mode() == d1::gfx::Projection::Perspective) {
                camera.set_orthographic(24.0f, 0.1f, 600.0f);
                d1::log_info("ORTHOGRAPHIC - flying forward and back will no longer change "
                             "how big anything looks. Only moving sideways changes the view");
            } else {
                camera.set_perspective(d1::radians(65.0f), 0.1f);
                d1::log_info("perspective");
            }
        }

        // ---- picking ----
        //
        // Captured, the cursor is not on screen and the crosshair in the middle
        // is what aims. Free, the cursor is. Both are just a pixel handed to
        // ray_from_screen, which is the whole point of the function.
        const d1::Vec2 aim = window.mouse_captured()
                                 ? d1::Vec2{ static_cast<float>(window.width()) * 0.5f,
                                             static_cast<float>(window.height()) * 0.5f }
                                 : input.mouse_position();

        if (actions.pressed(input, "pick")) {
            const d1::Ray ray = camera.ray_from_screen(aim);

            selected           = -1;
            float best_distance = 0.0f;
            for (size_t i = 0; i < field.size(); ++i) {
                const d1::RayHit hit = d1::raycast(ray, field[i].bounds);
                // Nearest wins. Without this the answer is whichever cube
                // happens to come first in the list, which is right about as
                // often as it is wrong.
                if (hit && (selected < 0 || hit.distance < best_distance)) {
                    selected      = static_cast<int>(i);
                    best_distance = hit.distance;
                }
            }
            if (selected >= 0) {
                d1::log_info("picked cube {} at {:.1f} m", selected, best_distance);
            } else {
                d1::log_info("nothing under the cursor");
            }
        }

        // ---- culling ----
        if (actions.pressed(input, "toggle_culling")) {
            culling_on = !culling_on;
            d1::log_info("culling {}", culling_on ? "on" : "off");
        }
        if (actions.pressed(input, "freeze_frustum")) {
            frustum_frozen = !frustum_frozen;
            if (frustum_frozen) {
                frozen_frustum = camera.frustum();
                frozen_camera  = camera;

                // Say how strong the effect will be, because it depends
                // entirely on where you were standing. Freeze looking at the
                // whole field and almost nothing vanishes; freeze down among
                // the cubes and most of the field does.
                int inside = 0;
                for (const Box& box : field) {
                    if (d1::overlaps(frozen_frustum, box.bounds)) ++inside;
                }
                const int outside = static_cast<int>(field.size()) - inside;
                d1::log_info("frustum FROZEN: {} of {} cubes are inside the wedge you can see from "
                             "here. Fly up and back - the other {} will stay invisible",
                             inside, field.size(), outside);
                if (outside < 60) {
                    d1::log_info("  (that wedge covers nearly the whole field, so only {} cubes "
                                 "will vanish. Unfreeze, fly DOWN among the cubes, and freeze "
                                 "again for a far clearer slice)",
                                 outside);
                }
            } else {
                d1::log_info("frustum following the camera again");
            }
        }

        // Pulled out once, here, rather than inside the loop over the scene.
        const d1::Frustum cull_frustum = frustum_frozen ? frozen_frustum : camera.frustum();

        // ---- drawing ----
        glViewport(0, 0, window.width(), window.height());

        // Not glClear directly: the marker at the end of the last frame turned
        // depth writing off to draw over the scene, and a clear with depth
        // writing masked silently does nothing. gfx::clear() is exactly this
        // mistake made unmakeable — see the note on it in gfx/render_state.h.
        d1::gfx::clear({ 0.07f, 0.08f, 0.11f });

        ground_material.set("u_tint", d1::Vec3{ 0.42f, 0.45f, 0.52f });
        ground_material.set("u_mvp", camera.view_projection());
        ground_material.apply();
        ground.draw();

        int drawn = 0;
        for (size_t i = 0; i < field.size(); ++i) {
            const Box& box = field[i];
            if (culling_on && !d1::overlaps(cull_frustum, box.bounds)) continue;
            ++drawn;

            const d1::Vec3 centre = (box.bounds.min + box.bounds.max) * 0.5f;
            const d1::Vec3 half   = (box.bounds.max - box.bounds.min) * 0.5f;

            const bool is_selected = static_cast<int>(i) == selected;
            cube_material.set("u_tint", is_selected ? d1::Vec3{ 1.0f, 0.98f, 0.85f } : box.tint);
            cube_material.set("u_mvp",
                              camera.view_projection() * d1::mat4_translation(centre) *
                                  d1::mat4_scale(half));
            cube_material.apply();
            cube.draw();
        }

        // ---- the culling volume, drawn as lines ----
        //
        // This is the whole reason debug draw came before the rest of the debug
        // layer. Frozen, the wedge you are flying out of stops being something
        // to infer from missing cubes and becomes twelve lines you can look at.
        if (frustum_frozen) {
            debug.frustum(frozen_camera, 150.0f, { 1.0f, 0.85f, 0.2f });
            debug.axes(frozen_camera.position(), frozen_camera.orientation(), 3.0f);
        }

        // And what picking actually tested against — the box, not the cube.
        if (selected >= 0) {
            debug.box(field[static_cast<size_t>(selected)].bounds, { 0.2f, 1.0f, 0.4f });
        }

        debug.flush(camera);

        // ---- the marker, which is world_to_screen run backwards ----
        //
        // Screen space is pixels from the top-left, the same convention the
        // camera reports and the mouse arrives in, so ortho_2d() draws directly
        // in the numbers world_to_screen hands back — no flip anywhere.
        const d1::Mat4 screen_projection = d1::ortho_2d(static_cast<float>(window.width()),
                                                        static_cast<float>(window.height()));

        const auto draw_marker = [&](d1::Vec2 at, float size, d1::Vec3 tint) {
            marker_material.set("u_tint", tint);
            marker_material.set("u_mvp",
                                screen_projection *
                                    d1::mat4_translation({ at.x - size * 0.5f, at.y - size * 0.5f,
                                                           0.0f }) *
                                    d1::mat4_scale({ size, size, 1.0f }));
            marker_material.apply();
            marker.draw();
        };

        if (selected >= 0) {
            const d1::AABB& bounds = field[static_cast<size_t>(selected)].bounds;
            const d1::Vec3  top{ (bounds.min.x + bounds.max.x) * 0.5f, bounds.max.y + 1.5f,
                                (bounds.min.z + bounds.max.z) * 0.5f };

            d1::Vec3 screen;
            // The return value is the whole point. Turn around and this goes
            // false, and the marker is simply not drawn — rather than being
            // drawn mirrored through the centre of the screen, which is what
            // dividing by a negative w does and what it looks like when nobody
            // checks.
            // Three states, not two. world_to_screen answering "true" only means
            // the cube is somewhere in front of the camera — it can still be far
            // off to the side, with a pixel well outside the window. Reporting
            // that as "visible" would be a half-truth, and the confusing kind.
            const bool in_front = camera.world_to_screen(top, screen);
            const bool on_glass = in_front && screen.x >= 0.0f &&
                                  screen.x <= static_cast<float>(window.width()) &&
                                  screen.y >= 0.0f &&
                                  screen.y <= static_cast<float>(window.height());
            if (on_glass) {
                draw_marker({ screen.x, screen.y }, 14.0f, { 1.0f, 0.85f, 0.2f });
            }
            if (on_glass != marker_was_on_screen) {
                if (on_glass) {
                    d1::log_info("marker VISIBLE at pixel ({:.0f}, {:.0f})", screen.x, screen.y);
                } else if (in_front) {
                    d1::log_info("marker off the EDGE - the cube is still in front of you, but too "
                                 "far to the side to fit on screen");
                } else {
                    d1::log_info("marker HIDDEN - the cube is behind you, so there is no pixel to "
                                 "put it on at all");
                }
                marker_was_on_screen = on_glass;
            }
        }

        if (window.mouse_captured()) {
            draw_marker({ static_cast<float>(window.width()) * 0.5f,
                          static_cast<float>(window.height()) * 0.5f },
                        6.0f, { 0.95f, 0.95f, 0.95f });
        }

        window.swap();

        if (timer.total() - last_report > 1.0) {
            last_report = timer.total();
            d1::log_trace("{:.0f} fps | drawing {} of {} ({} skipped) | yaw {:.0f} pitch {:.0f} "
                          "| at ({:.0f}, {:.0f}, {:.0f}) | mouse {} | {}{}{}",
                          timer.fps(), drawn, field.size(),
                          static_cast<int>(field.size()) - drawn, d1::degrees(yaw),
                          d1::degrees(pitch), camera.position().x, camera.position().y,
                          camera.position().z, window.mouse_captured() ? "grabbed" : "free",
                          camera.projection_mode() == d1::gfx::Projection::Perspective
                              ? "perspective"
                              : "orthographic",
                          culling_on ? "" : " | culling off",
                          frustum_frozen ? " | frustum frozen" : "");
        }
    }
    return 0;
}
