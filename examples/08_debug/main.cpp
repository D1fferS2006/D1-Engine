// examples/08_debug/main.cpp
//
// Step 8b — Dear ImGui on top of the engine, and the two things a debug layer
// is actually for: seeing numbers that change, and changing numbers to see what
// happens.
//
// Fly with WASD and the mouse (Tab grabs it). **F1 shows and hides the panel.**
//
// It opens with nothing but a frame counter in the corner, because a debug
// layer that is in the way is a debug layer you switch off and stop using. One
// key brings back one window with three tabs — Stats, Console, Profiler — and
// the same key makes it go away again. The counter stays either way, so that
// "the UI is hidden" and "the program has frozen" never look the same.
//
//   Stats        frames per second and a rolling plot of frame time. The plot
//                matters more than the number: a steady 144 and a 144 that
//                stutters look identical as a single figure and obvious as a
//                graph
//   Camera       the field of view and near plane, live. Dragging the near
//                plane from 0.1 to 5 and watching the world clip away is the
//                fastest way to understand what it does
//   Debug draw   toggles for the wireframe from step 8a, over the same scene
//   Picking      click a cube to select it — **unless the cursor is over the
//                panel**, which is what DebugUI::wants_mouse() is for. Drag a
//                slider that sits in front of a cube and the cube must not be
//                selected. Getting that wrong is why debug UIs have a
//                reputation for firing the player's gun when you move a slider
//
// **The console also works in the terminal you launched this from.** Type
// `help` there and press enter; output comes back in the same place. That is
// Console::set_echo_to_log() sending output out and platform/TerminalInput
// reading lines in, and it means this example can be driven with nobody in
// front of the window — pipe a list of commands at it and read the log:
//
//     printf 'panel on\nselect 3\nquit\n' | ./08_debug
//
// `panel` and `quit` exist only for that. From the window the key and the mouse
// are right there; from a terminal they are the only way to do either.
//
// The ImGui calls below are ImGui's own, not ours behind a wrapper. That is
// deliberate: d1::DebugUI sets the thing up and gets out of the way, so
// everything you already know about ImGui applies unchanged.

#include "d1/core/clock.h"
#include "d1/core/console.h"
#include "d1/core/profiler.h"
#include "d1/core/file.h"
#include "d1/core/log.h"
#include "d1/gfx/camera.h"
#include "d1/gfx/camera_controller.h"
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
#include "d1/platform/debug_ui.h"
#include "d1/platform/input.h"
#include "d1/platform/terminal.h"
#include "d1/platform/window.h"

#include <imgui.h>

#include <glad/gl.h>

#include <array>
#include <cstddef>
#include <string>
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

struct Block {
    d1::AABB bounds;
    d1::Vec3 tint;
};

// What the console commands are allowed to touch. One of these is handed to
// every command as its `user` pointer, which is the whole of what a void*
// replaces: no templates, no std::function, one cast at the top of each
// handler.
struct Tweakables {
    float  fov_degrees = 65.0f;
    float  near_plane  = 0.1f;
    bool   culling_on  = true;
    bool   show_boxes  = false;
    bool   show_grid   = false;
    bool   boxes_on_top = false;
    int    selected    = -1;

    d1::gfx::FlyController* fly      = nullptr;
    d1::Profiler*           profiler = nullptr;
    d1::Console*            console  = nullptr;
    d1::Window*             window   = nullptr;
    d1::DebugUI*            ui       = nullptr;
    size_t                  block_count = 0;
};

// A tiny helper, because every command wants "on", "off" or "toggle".
bool parse_switch(const char* word, bool current) {
    const std::string_view value(word);
    if (value == "on" || value == "1" || value == "true") return true;
    if (value == "off" || value == "0" || value == "false") return false;
    return !current;   // anything else toggles, which is what people type
}

void cmd_fov(void* user, int argc, const char* const* argv) {
    Tweakables& t = *static_cast<Tweakables*>(user);
    if (argc < 2) {
        t.console->print(std::format("fov is {:.0f} degrees", t.fov_degrees));
        return;
    }
    t.fov_degrees = d1::clamp(std::strtof(argv[1], nullptr), 20.0f, 120.0f);
    t.console->print(std::format("fov set to {:.0f} degrees", t.fov_degrees));
}

void cmd_teleport(void* user, int argc, const char* const* argv) {
    Tweakables& t = *static_cast<Tweakables*>(user);
    if (argc < 4) {
        t.console->print("teleport needs three numbers: teleport <x> <y> <z>");
        return;
    }
    t.fly->position = { std::strtof(argv[1], nullptr), std::strtof(argv[2], nullptr),
                        std::strtof(argv[3], nullptr) };
    t.console->print(std::format("moved to ({:.1f}, {:.1f}, {:.1f})", t.fly->position.x,
                                 t.fly->position.y, t.fly->position.z));
}

void cmd_culling(void* user, int argc, const char* const* argv) {
    Tweakables& t = *static_cast<Tweakables*>(user);
    t.culling_on  = argc >= 2 ? parse_switch(argv[1], t.culling_on) : !t.culling_on;
    t.console->print(std::format("culling {}", t.culling_on ? "on" : "off"));
}

// The two commands that exist because of the terminal. Driving the example from
// the window makes them pointless — the key and the mouse are right there — and
// driving it from a terminal makes them the only way to do either.
void cmd_panel(void* user, int argc, const char* const* argv) {
    Tweakables& t = *static_cast<Tweakables*>(user);
    const bool  now = argc >= 2 ? parse_switch(argv[1], t.ui->visible()) : !t.ui->visible();
    t.ui->set_visible(now);
    t.console->print(std::format("debug panel {}", now ? "shown" : "hidden"));
}

void cmd_quit(void* user, int, const char* const*) {
    Tweakables& t = *static_cast<Tweakables*>(user);
    t.console->print("closing");
    t.window->set_mouse_captured(false);
    t.window->request_close();
}

void cmd_boxes(void* user, int argc, const char* const* argv) {
    Tweakables& t = *static_cast<Tweakables*>(user);
    t.show_boxes  = argc >= 2 ? parse_switch(argv[1], t.show_boxes) : !t.show_boxes;
    t.console->print(std::format("bounding boxes {}", t.show_boxes ? "on" : "off"));
}

void cmd_profiler(void* user, int argc, const char* const* argv) {
    Tweakables& t = *static_cast<Tweakables*>(user);
    const bool on = argc >= 2 ? parse_switch(argv[1], t.profiler->enabled())
                              : !t.profiler->enabled();
    t.profiler->set_enabled(on);
    t.console->print(std::format("profiling {} - compare the frame time either way", on ? "on" : "off"));
}

void cmd_select(void* user, int argc, const char* const* argv) {
    Tweakables& t = *static_cast<Tweakables*>(user);
    if (argc < 2) {
        t.console->print(std::format("selected is {}", t.selected));
        return;
    }
    const int index = std::atoi(argv[1]);
    if (index < -1 || index >= static_cast<int>(t.block_count)) {
        t.console->print(std::format("there are only {} cubes (0..{}), or -1 for none",
                                     t.block_count, t.block_count - 1));
        return;
    }
    t.selected = index;
    t.console->print(std::format("selected cube {}", index));
}

std::vector<Block> build_scene() {
    std::vector<Block> blocks;
    for (int z = 0; z < 12; ++z) {
        for (int x = 0; x < 12; ++x) {
            const float n = d1::simplex_2d({ static_cast<float>(x) * 0.3f,
                                             static_cast<float>(z) * 0.3f });
            const float h = 1.0f + (n * 0.5f + 0.5f) * 4.0f;
            const d1::Vec3 centre{ static_cast<float>(x) * 6.0f - 33.0f, h,
                                   static_cast<float>(z) * 6.0f - 33.0f };
            const d1::Vec3 half{ 1.2f, h, 1.2f };
            blocks.push_back({ { centre - half, centre + half },
                               { 0.4f + 0.4f * (n * 0.5f + 0.5f), 0.5f, 0.7f } });
        }
    }
    return blocks;
}

}  // namespace

int main() {
    d1::Window window({ .title           = "d1 - 08 debug",
                        .width           = 1280,
                        .height          = 720,
                        .close_on_escape = false });
    if (!window.ok()) return 1;

    d1::gfx::print_gl_info();
    d1::gfx::enable_debug_output();
    d1::gfx::enable_reversed_z();

    d1::DebugUI ui;
    if (!ui.create(window)) return 1;

    d1::gfx::DebugDraw debug;
    if (!debug.create()) return 1;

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

    d1::gfx::VertexLayout layout;
    layout.add(0, d1::gfx::AttribType::Vec3).add(1, d1::gfx::AttribType::Vec2);

    const std::array<Vertex, 4>      ground_data = ground_quad(300.0f);
    const std::vector<Vertex>        cube_data   = unit_cube();
    const std::vector<std::uint16_t> cube_idx    = cube_indices();

    const d1::gfx::Mesh ground = d1::gfx::make_mesh(
        std::span<const Vertex>(ground_data), layout, std::span<const std::uint16_t>(quad_indices));
    const d1::gfx::Mesh cube = d1::gfx::make_mesh(std::span<const Vertex>(cube_data), layout,
                                                  std::span<const std::uint16_t>(cube_idx));

    d1::gfx::Material ground_material(&shader);
    ground_material.set("u_uv_scale", d1::Vec2{ 150.0f, 150.0f });
    ground_material.set("u_tint", d1::Vec3{ 0.42f, 0.45f, 0.52f });
    ground_material.set_texture("u_texture", &checker);

    d1::gfx::Material block_material(&shader);
    block_material.set("u_uv_scale", d1::Vec2{ 1.0f, 2.0f });
    block_material.set("u_tint", d1::axis::one);
    block_material.set_texture("u_texture", &checker);

    d1::ActionMap actions;
    actions.bind_axis("move_right", d1::Key::A, d1::Key::D);
    actions.bind_axis("move_forward", d1::Key::S, d1::Key::W);
    actions.bind_axis("move_up", d1::Key::LeftCtrl, d1::Key::Space);
    actions.bind("sprint", d1::Key::LeftShift);
    actions.bind("pick", d1::MouseButton::Left);
    actions.bind("toggle_mouse", d1::Key::Tab);
    actions.bind("toggle_debug_ui", d1::Key::F1);
    actions.bind("quit", d1::Key::Escape);

    d1::log_info("controls: WASD move | Tab grab the mouse | click a cube | Esc quit");
    d1::log_info("F1 shows and hides the debug panel");

    const std::vector<Block> scene = build_scene();

    d1::gfx::Camera camera;
    camera.set_perspective(d1::radians(65.0f), 0.1f);

    d1::gfx::FlyController fly;
    fly.position   = { 0.0f, 12.0f, 50.0f };
    fly.look.pitch = d1::radians(-12.0f);

    d1::Profiler profiler;
    d1::Console  console;

    d1::ConsoleWindow  console_window;
    d1::ProfilerWindow profiler_window;

    Tweakables tweak;
    tweak.fly         = &fly;
    tweak.profiler    = &profiler;
    tweak.console     = &console;
    tweak.window      = &window;
    tweak.ui          = &ui;
    tweak.block_count = scene.size();

    console.add_command("fov", "fov [degrees] - field of view", &cmd_fov, &tweak);
    console.add_command("teleport", "teleport <x> <y> <z>", &cmd_teleport, &tweak);
    console.add_command("culling", "culling [on|off] - frustum culling", &cmd_culling, &tweak);
    console.add_command("boxes", "boxes [on|off] - wireframe bounds", &cmd_boxes, &tweak);
    console.add_command("profiler", "profiler [on|off] - timing on or off", &cmd_profiler, &tweak);
    console.add_command("select", "select <index|-1> - pick a cube by number", &cmd_select, &tweak);
    console.add_command("panel", "panel [on|off] - the debug panel, same as F1", &cmd_panel, &tweak);
    console.add_command("quit", "quit - close the example", &cmd_quit, &tweak);
    console.print("type 'help' for the command list. Tab completes, up and down recall.");

    // The console, in the terminal as well as in the window: output mirrored
    // out through the log, and commands typed in. Without this the example can
    // only be driven by somebody sitting in front of the window.
    console.set_echo_to_log(true);

    d1::TerminalInput terminal;
    terminal.create();

    // A rolling window of frame times. One number tells you the average; the
    // shape tells you whether it is smooth, which is the thing you actually
    // care about.
    std::array<float, 180> frame_ms{};
    int                    frame_cursor = 0;

    d1::Input      input;
    d1::FrameTimer timer;
    window.set_mouse_captured(false);

    // The engine's own default is visible — this example opens clean instead,
    // so that what you see first is the scene rather than the tooling.
    ui.set_visible(false);

    while (!window.should_close()) {
        profiler.begin_frame();
        {
            D1_PROFILE(profiler, "events");
            input.begin_frame();
            window.poll_events(input);
            timer.begin_frame();
            shader.reload_if_changed();
        }

        // Whatever was typed at the terminal since the last frame. A while
        // rather than an if: several lines can arrive in one go, and each call
        // hands back one of them.
        {
            D1_PROFILE(profiler, "terminal");
            std::string typed;
            while (terminal.poll_line(typed)) console.run(typed);
        }

        const float dt = static_cast<float>(timer.delta());
        frame_ms[static_cast<size_t>(frame_cursor)] = dt * 1000.0f;
        frame_cursor = (frame_cursor + 1) % static_cast<int>(frame_ms.size());

        ui.begin();

        if (actions.pressed(input, "quit")) {
            window.set_mouse_captured(false);
            window.request_close();
        }
        // Not gated on wants_keyboard(), unlike the others below. F1 is the way
        // out, and a way out that stops working once a text field has focus is
        // not a way out.
        if (actions.pressed(input, "toggle_debug_ui")) {
            ui.toggle_visible();
            d1::log_info("debug panel {}", ui.visible() ? "shown" : "hidden");
        }

        // Typing into a debug field must not also fly the camera away.
        if (actions.pressed(input, "toggle_mouse") && !ui.wants_keyboard()) {
            window.set_mouse_captured(!window.mouse_captured());
            // Written down because it is otherwise invisible: while the mouse
            // is captured the panel must be completely inert, and the only way
            // to check that from outside is to say so here.
            d1::log_info("mouse {} | panel input is {}",
                         window.mouse_captured() ? "GRABBED" : "free",
                         window.mouse_captured() ? "OFF (the panel should ignore you)"
                                                 : "ON (the panel works normally)");
        }

        // ---- the camera ----
        d1::gfx::CameraInput camera_input;
        if (!ui.wants_keyboard()) {
            camera_input.move   = actions.axis2(input, "move_right", "move_forward");
            camera_input.lift   = actions.axis(input, "move_up");
            camera_input.sprint = actions.down(input, "sprint");
        }
        if (window.mouse_captured()) camera_input.look_pixels = input.mouse_delta();

        {
            // Braced. Left open, this scope runs to the end of the loop body and
            // "camera" reports the whole frame as its inclusive time — true, and
            // a lie about what it measures. Easy to miss until the profiler has
            // a tab of its own.
            D1_PROFILE(profiler, "camera");
            fly.update(camera, camera_input, dt);
            if (fly.position.y < 0.5f) {
                fly.position.y = 0.5f;
                camera.set_position(fly.position);
            }
            camera.set_viewport(window.width(), window.height());
            camera.set_fov_y(d1::radians(tweak.fov_degrees));
            camera.set_near_plane(tweak.near_plane);
        }

        // ---- picking, and the question that makes it behave ----
        //
        // A click that lands on the panel belongs to the panel. Without this
        // check, dragging a slider that happens to sit in front of a cube also
        // selects the cube.
        // Say out loud when a click is swallowed by the panel, because "nothing
        // happened" is exactly what a broken pick looks like too.
        if (actions.pressed(input, "pick") && ui.wants_mouse()) {
            d1::log_info("click went to the panel, not the world - wants_mouse() was true");
        }
        if (actions.pressed(input, "pick") && !ui.wants_mouse()) {
            D1_PROFILE(profiler, "picking");
            const d1::Vec2 aim = window.mouse_captured()
                                     ? d1::Vec2{ static_cast<float>(window.width()) * 0.5f,
                                                 static_cast<float>(window.height()) * 0.5f }
                                     : input.mouse_position();
            const d1::Ray ray = camera.ray_from_screen(aim);

            tweak.selected            = -1;
            float best_distance = 0.0f;
            for (size_t i = 0; i < scene.size(); ++i) {
                const d1::RayHit hit = d1::raycast(ray, scene[i].bounds);
                if (hit && (tweak.selected < 0 || hit.distance < best_distance)) {
                    tweak.selected      = static_cast<int>(i);
                    best_distance = hit.distance;
                }
            }
            d1::log_info("click went to the world ({}) - {}",
                         window.mouse_captured() ? "crosshair" : "cursor",
                         tweak.selected >= 0 ? std::format("picked cube {}", tweak.selected)
                                       : std::string("hit nothing"));
        }

        // ---- the panel ----
        //
        // One window with tabs, not three windows. Three of them covered the
        // scene they were there to explain, and no arrangement of them left
        // room to fly around in. Tabs cost one click to switch and give the
        // whole rest of the screen back.
        //
        // The fps overlay is drawn further down, outside this block, because it
        // is the one thing F1 does not hide.
        D1_PROFILE(profiler, "debug ui");
        if (ui.visible()) {
            ImGui::SetNextWindowSize(ImVec2(520, 460), ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowPos(ImVec2(16, 16), ImGuiCond_FirstUseEver);
            ImGui::Begin("d1 debug");
            if (ImGui::BeginTabBar("##tabs")) {
                if (ImGui::BeginTabItem("Stats")) {

                    // ImGui::Text is printf-style, so every float argument is promoted to
                    // double on its way through the varargs. -Wdouble-promotion is right to
                    // say so, and the cast is how you say "yes, I meant that" — see the
                    // warnings policy in CMakeLists.txt.
                    ImGui::Text("%.0f fps   %.2f ms", timer.fps(), static_cast<double>(dt) * 1000.0);
                    ImGui::PlotLines("##frametime", frame_ms.data(), static_cast<int>(frame_ms.size()),
                                     frame_cursor, "frame time (ms)", 0.0f, 25.0f, ImVec2(0, 60));

                    ImGui::SeparatorText("camera");
                    ImGui::SliderFloat("fov", &tweak.fov_degrees, 20.0f, 120.0f, "%.0f deg");
                    ImGui::SliderFloat("near plane", &tweak.near_plane, 0.01f, 8.0f, "%.2f m");
                    ImGui::Text("at (%.1f, %.1f, %.1f)", static_cast<double>(camera.position().x),
                                static_cast<double>(camera.position().y),
                                static_cast<double>(camera.position().z));
                    if (ImGui::Button("reset")) {
                        fly.position   = { 0.0f, 12.0f, 50.0f };
                        fly.look.yaw   = 0.0f;
                        fly.look.pitch = d1::radians(-12.0f);
                        tweak.fov_degrees    = 65.0f;
                        tweak.near_plane     = 0.1f;
                    }

                    ImGui::SeparatorText("debug draw");
                    ImGui::Checkbox("bounding boxes", &tweak.show_boxes);
                    ImGui::Checkbox("draw them through walls", &tweak.boxes_on_top);
                    ImGui::Checkbox("ground grid", &tweak.show_grid);

                    ImGui::SeparatorText("culling");
                    ImGui::Checkbox("frustum culling", &tweak.culling_on);

                    ImGui::EndTabItem();
                }

                // draw_contents() is the same widgets as the standalone console and
                // profiler windows, with no window around them. That is the whole
                // reason it exists: one body, two places to put it.
                if (ImGui::BeginTabItem("Console")) {
                    console_window.draw_contents(console);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Profiler")) {
                    profiler_window.draw_contents(profiler);
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
            ImGui::End();
        }

        // Always, whether the panel is up or not.
        d1::fps_overlay(timer.fps(), static_cast<double>(dt) * 1000.0);

        // ---- drawing ----
        D1_PROFILE(profiler, "draw");
        glViewport(0, 0, window.width(), window.height());
        d1::gfx::clear({ 0.07f, 0.08f, 0.11f });

        ground_material.set("u_mvp", camera.view_projection());
        ground_material.apply();
        ground.draw();

        const d1::Frustum frustum = camera.frustum();
        int               drawn   = 0;
        {
        D1_PROFILE(profiler, "cubes");
        for (size_t i = 0; i < scene.size(); ++i) {
            const Block& block = scene[i];
            if (tweak.culling_on && !d1::overlaps(frustum, block.bounds)) continue;
            ++drawn;

            const d1::Vec3 centre = (block.bounds.min + block.bounds.max) * 0.5f;
            const d1::Vec3 half   = (block.bounds.max - block.bounds.min) * 0.5f;
            const bool     chosen = static_cast<int>(i) == tweak.selected;

            block_material.set("u_tint", chosen ? d1::Vec3{ 1.0f, 0.95f, 0.8f } : block.tint);
            block_material.set("u_mvp", camera.view_projection() * d1::mat4_translation(centre) *
                                            d1::mat4_scale(half));
            block_material.apply();
            cube.draw();

            if (tweak.show_boxes) debug.box(block.bounds, { 0.3f, 0.8f, 1.0f });
        }
        }
        if (tweak.selected >= 0) {
            debug.box(scene[static_cast<size_t>(tweak.selected)].bounds, { 0.2f, 1.0f, 0.4f });
        }
        if (tweak.show_grid) debug.grid(60.0f, 6.0f, { 0.3f, 0.32f, 0.38f });

        debug.state.depth_test =
            tweak.boxes_on_top ? d1::gfx::DepthTest::Always : d1::gfx::DepthTest::Greater;
        {
            D1_PROFILE(profiler, "debug lines");
            debug.flush(camera);
        }

        // The UI goes on last, so it sits on top of the world rather than
        // being drawn over by it.
        {
            D1_PROFILE(profiler, "imgui render");
            ui.end();
        }
        {
            D1_PROFILE(profiler, "swap");
            window.swap();
        }

        (void)drawn;
        profiler.end_frame();
    }

    // Explicit, though the destructor would do it: the window must outlive the
    // UI, and saying so here makes the order obvious rather than implied by
    // where the two happen to be declared.
    ui.destroy();
    return 0;
}
