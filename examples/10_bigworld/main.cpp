// examples/10_bigworld/main.cpp
//
// Step 10c - floating origin, and the problem it exists to solve, made visible.
//
// **Press N to switch the floating origin off.** That is the whole example.
// With it on, everything is steady. With it off, positions are narrowed from
// double to float in world space, and past a few hundred kilometres from the
// origin the world begins to shudder - not because anything is moving, but
// because a float can no longer tell one position from the next one along.
//
// Use the "teleport" buttons to jump the camera 1 km, 100 km, 1000 km and
// 10,000 km from the world origin, then toggle N at each. At 1 km there is no
// difference at all. At 1000 km the naive version visibly grinds. At 10,000 km
// it snaps between positions a metre apart, because a float's smallest step out
// there IS about a metre.
//
// The numbers behind it, measured before any of this was written:
//
//     distance from origin   smallest float step
//            100 m              0.000008 m
//         10,000 m              0.000977 m
//      1,000,000 m              0.0625 m       <- a centimetre is already gone
//     10,000,000 m              1.0 m
//
// Nothing here is a trick of the renderer. The grid of markers is at fixed
// world positions the entire time; only the way those positions reach a float
// changes.
//
// Fly with WASD (hold Shift to go fast), Tab grabs the mouse, F1 the panel.

#include "d1/core/clock.h"
#include "d1/core/console.h"
#include "d1/core/file.h"
#include "d1/core/log.h"
#include "d1/core/profiler.h"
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
#include "d1/math/mat.h"
#include "d1/platform/action_map.h"
#include "d1/platform/debug_ui.h"
#include "d1/platform/input.h"
#include "d1/platform/terminal.h"
#include "d1/platform/window.h"
#include "d1/world/floating_origin.h"

#include <imgui.h>

#include <glad/gl.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <vector>

namespace {

struct Marker {
    d1::DVec3 world;
    d1::Vec3  colour;
    float     size = 1.0f;
};

struct Vertex {
    d1::Vec3 position;
    d1::Vec2 uv;
};
static_assert(sizeof(Vertex) == 20, "Vertex has padding in it, so the layout below would lie");

constexpr std::array<std::uint16_t, 6> quad_indices = { 0, 1, 2, 0, 2, 3 };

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

std::vector<std::uint8_t> flat_pixels() {
    std::vector<std::uint8_t> pixels(4 * 4 * 4, 240);
    for (size_t i = 3; i < pixels.size(); i += 4) pixels[i] = 255;
    return pixels;
}

// A lattice of markers around a point, so that "is it steady?" has something to
// be steady against. Awkward fractional offsets on purpose: round numbers are
// exactly representable in a float and would hide the very problem being shown.
std::vector<Marker> lattice_around(d1::DVec3 centre) {
    std::vector<Marker> markers;
    for (int z = -6; z <= 6; ++z) {
        for (int x = -6; x <= 6; ++x) {
            for (int y = 0; y <= 2; ++y) {
                const double fx = static_cast<double>(x) * 7.0 + 0.31415926535;
                const double fy = static_cast<double>(y) * 6.0 - 4.2718281828;
                const double fz = static_cast<double>(z) * 7.0 - 0.57721566490;
                const bool   axis = (x == 0 || z == 0);
                markers.push_back(Marker{ centre + d1::DVec3{ fx, fy, fz },
                                          axis ? d1::Vec3{ 1.0f, 0.8f, 0.3f }
                                               : d1::Vec3{ 0.45f, 0.6f, 0.85f },
                                          axis ? 0.9f : 0.6f });
            }
        }
    }
    return markers;
}

struct Tweak {
    bool   naive         = false;
    double rebase_metres = 2000.0;
    int    teleport      = 0;
};

struct Commands {
    d1::Console*        console = nullptr;
    d1::DebugUI*        ui      = nullptr;
    d1::Window*         window  = nullptr;
    Tweak*              tweak   = nullptr;
    d1::DVec3*          camera_world = nullptr;
    d1::FloatingOrigin* space        = nullptr;
    d1::gfx::FlyController* fly      = nullptr;
    std::vector<Marker>*    markers  = nullptr;
};

void cmd_panel(void* user, int, const char* const*) {
    Commands& c = *static_cast<Commands*>(user);
    c.ui->toggle_visible();
    c.console->print(c.ui->visible() ? "panel shown" : "panel hidden");
}

void cmd_naive(void* user, int, const char* const*) {
    Commands& c = *static_cast<Commands*>(user);
    c.tweak->naive = !c.tweak->naive;
    c.console->print(c.tweak->naive ? "floating origin OFF - narrowing world positions to float"
                                    : "floating origin ON");
}

void cmd_quit(void* user, int, const char* const*) {
    Commands& c = *static_cast<Commands*>(user);
    c.console->print("closing");
    c.window->set_mouse_captured(false);
    c.window->request_close();
}

const char* const place_names[] = { "1 km out", "100 km out", "1000 km out", "10,000 km out" };
constexpr double  place_distances[] = { 1.0e3, 1.0e5, 1.0e6, 1.0e7 };

std::vector<Marker> lattice_around(d1::DVec3 centre);

void go_to(Commands& c, int which) {
    *c.camera_world = d1::DVec3{ place_distances[which] + 0.31415926535, 3.0, 0.57721566490 };
    c.space->set_origin(*c.camera_world);
    c.fly->position = c.space->to_local(*c.camera_world);
    *c.markers      = lattice_around(*c.camera_world);
    c.console->print(std::format("teleported: {}", place_names[which]));
}

void cmd_teleport(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    const int which = argc >= 2 ? std::atoi(argv[1]) : 0;
    if (which < 0 || which > 3) {
        c.console->print("teleport 0..3  (1 km, 100 km, 1000 km, 10,000 km)");
        return;
    }
    go_to(c, which);
}

}  // namespace

int main() {
    d1::Window window({ .title           = "d1 - 10 bigworld",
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

    const std::vector<std::uint8_t> pixels = flat_pixels();
    const d1::gfx::Texture2D        flat =
        d1::gfx::Texture2D::from_pixels({ .width = 4, .height = 4 }, pixels.data());

    d1::gfx::VertexLayout layout;
    layout.add(0, d1::gfx::AttribType::Vec3).add(1, d1::gfx::AttribType::Vec2);
    const std::vector<Vertex>        cube_data = unit_cube();
    const std::vector<std::uint16_t> cube_idx  = cube_indices();
    const d1::gfx::Mesh cube = d1::gfx::make_mesh(std::span<const Vertex>(cube_data), layout,
                                                  std::span<const std::uint16_t>(cube_idx));

    d1::gfx::Material material(&shader);
    material.set("u_uv_scale", d1::Vec2{ 1.0f, 1.0f });
    material.set_texture("u_texture", &flat);

    d1::ActionMap actions;
    actions.bind_axis("move_right", d1::Key::A, d1::Key::D);
    actions.bind_axis("move_forward", d1::Key::S, d1::Key::W);
    actions.bind_axis("move_up", d1::Key::LeftCtrl, d1::Key::Space);
    actions.bind("sprint", d1::Key::LeftShift);
    actions.bind("toggle_mouse", d1::Key::Tab);
    actions.bind("toggle_debug_ui", d1::Key::F1);
    actions.bind("naive", d1::Key::N);
    actions.bind("quit", d1::Key::Escape);

    d1::gfx::Camera camera;
    camera.set_perspective(d1::radians(65.0f), 0.1f);
    d1::gfx::FlyController fly;
    fly.speed = 12.0f;

    Tweak tweak;

    // The camera's TRUE position, in double. The FlyController works in float,
    // near the origin, and its movement is added to this each frame -- which is
    // the pattern a big-world game uses: the controller never sees a big number.
    d1::DVec3 camera_world{ place_distances[0] + 0.31415926535, 3.0, 0.57721566490 };

    d1::FloatingOrigin space(tweak.rebase_metres);
    space.set_origin(camera_world);

    std::vector<Marker> markers = lattice_around(camera_world);

    d1::Profiler profiler;
    d1::Console  console;
    d1::ConsoleWindow  console_window;
    d1::ProfilerWindow profiler_window;

    Commands commands{ &console, &ui, &window, &tweak, &camera_world, &space, &fly, &markers };
    console.add_command("naive", "naive - turn the floating origin on or off", &cmd_naive,
                        &commands);
    console.add_command("teleport", "teleport 0..3 - 1 km, 100 km, 1000 km, 10,000 km out",
                        &cmd_teleport, &commands);
    console.add_command("panel", "panel - show or hide the debug panel", &cmd_panel, &commands);
    console.add_command("quit", "quit - close the example", &cmd_quit, &commands);
    console.print("press N (or type 'naive') to switch the floating origin off and watch.");
    console.set_echo_to_log(true);

    d1::TerminalInput terminal;
    terminal.create();
    d1::log_info("controls: WASD fly | Shift fast | N toggle floating origin | F1 panel | Esc");

    std::array<float, 180> frame_ms{};
    int                    frame_cursor = 0;
    uint64_t               last_rebase  = space.rebase_count();
    float                  since_rebase = 0.0f;

    d1::Input      input;
    d1::FrameTimer timer;
    window.set_mouse_captured(false);
    ui.set_visible(false);

    while (!window.should_close()) {
        profiler.begin_frame();
        {
            D1_PROFILE(profiler, "events");
            input.begin_frame();
            window.poll_events(input);
            timer.begin_frame();
            shader.reload_if_changed();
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
        if (actions.pressed(input, "toggle_debug_ui")) ui.toggle_visible();
        if (actions.pressed(input, "toggle_mouse") && !ui.wants_keyboard()) {
            window.set_mouse_captured(!window.mouse_captured());
        }
        if (actions.pressed(input, "naive") && !ui.wants_keyboard()) {
            cmd_naive(&commands, 0, nullptr);
        }

        // ---- the camera, in two parts ----
        //
        // The controller flies a small float position; whatever it moved by is
        // added to the true double one. A big-world game does exactly this: the
        // large number never reaches the code that does the turning.
        {
            D1_PROFILE(profiler, "camera");
            d1::gfx::CameraInput camera_input;
            if (!ui.wants_keyboard()) {
                camera_input.move   = actions.axis2(input, "move_right", "move_forward");
                camera_input.lift   = actions.axis(input, "move_up");
                camera_input.sprint = actions.down(input, "sprint");
            }
            if (window.mouse_captured()) camera_input.look_pixels = input.mouse_delta();

            const d1::Vec3 before = fly.position;
            fly.update(camera, camera_input, dt);
            const d1::Vec3 moved = fly.position - before;
            camera_world += d1::DVec3{ static_cast<double>(moved.x), static_cast<double>(moved.y),
                                       static_cast<double>(moved.z) };
            camera.set_viewport(window.width(), window.height());
        }

        // ---- the origin follows ----
        {
            D1_PROFILE(profiler, "rebase");
            space.set_rebase_distance(tweak.rebase_metres);
            if (space.follow(camera_world)) {
                // Everything expressed relative to the origin has to be
                // recomputed -- including the camera itself, which is why the
                // controller's own position is reset here.
                since_rebase = 0.0f;
            }
            // The camera is always placed relative to the current origin.
            fly.position = space.to_local(camera_world);
            camera.set_position(fly.position);
        }
        since_rebase += dt;
        if (space.rebase_count() != last_rebase) {
            last_rebase = space.rebase_count();
        }

        // ---- the panel ----
        D1_PROFILE(profiler, "debug ui");
        if (ui.visible()) {
            ImGui::SetNextWindowSize(ImVec2(560, 520), ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowPos(ImVec2(16, 16), ImGuiCond_FirstUseEver);
            ImGui::Begin("d1 debug");
            if (ImGui::BeginTabBar("##tabs")) {
                if (ImGui::BeginTabItem("Big world")) {
                    ImGui::Text("%.0f fps   %.2f ms", timer.fps(),
                                static_cast<double>(dt) * 1000.0);
                    ImGui::PlotLines("##frametime", frame_ms.data(),
                                     static_cast<int>(frame_ms.size()), frame_cursor,
                                     "frame time (ms)", 0.0f, 25.0f, ImVec2(0, 60));

                    ImGui::SeparatorText("where the camera really is");
                    const double out = d1::length(camera_world);
                    ImGui::Text("%.1f m from the world origin", out);
                    ImGui::Text("that is %.1f km, or %.3f Earth radii", out / 1000.0,
                                out / 6.371e6);
                    ImGui::Text("world x %.3f", camera_world.x);

                    ImGui::SeparatorText("the floating origin");
                    ImGui::Text("origin at %.1f m", d1::length(space.origin()));
                    ImGui::Text("camera is %.1f m from it", space.distance_from_origin(camera_world));
                    ImGui::Text("rebased %llu times (%.1f s ago)",
                                static_cast<unsigned long long>(space.rebase_count()),
                                static_cast<double>(since_rebase));

                    // The smallest step a float can take out here. This is the
                    // number that decides whether the naive version shudders.
                    const float as_float = static_cast<float>(out);
                    const float step     = std::nextafterf(as_float, 2e30f) - as_float;
                    ImGui::SeparatorText("why it matters");
                    ImGui::Text("a float's smallest step at this distance: %.6f m",
                                static_cast<double>(step));
                    if (step > 0.01f) {
                        ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.4f, 1.0f),
                                           "-> a centimetre of movement cannot be represented");
                    } else {
                        ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.5f, 1.0f),
                                           "-> fine detail still survives out here");
                    }

                    ImGui::SeparatorText("the switch");
                    if (ImGui::Checkbox("floating origin OFF (N)", &tweak.naive)) {}
                    ImGui::TextWrapped(
                        "With it off, each marker's double position is narrowed straight to "
                        "float. Nothing is moving; the shudder is the float running out of "
                        "digits. Teleport further out and it gets worse.");

                    ImGui::SeparatorText("teleport");
                    for (int i = 0; i < 4; ++i) {
                        if (i > 0) ImGui::SameLine();
                        if (ImGui::Button(place_names[i])) go_to(commands, i);
                    }

                    ImGui::SeparatorText("tuning");
                    float rebase = static_cast<float>(tweak.rebase_metres);
                    if (ImGui::SliderFloat("rebase distance (m)", &rebase, 50.0f, 50000.0f,
                                           "%.0f")) {
                        tweak.rebase_metres = static_cast<double>(rebase);
                    }
                    ImGui::EndTabItem();
                }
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
        d1::fps_overlay(timer.fps(), static_cast<double>(dt) * 1000.0);

        // ---- drawing ----
        {
            D1_PROFILE(profiler, "draw");
            glViewport(0, 0, window.width(), window.height());
            d1::gfx::clear({ 0.03f, 0.04f, 0.07f });

            const d1::Mat4 view_projection = camera.view_projection();
            for (const Marker& marker : markers) {
                // THE LINE THE WHOLE EXAMPLE IS ABOUT.
                //
                // Either subtract in double and then narrow (correct), or narrow
                // first and subtract in float (what everyone does by accident).
                d1::Vec3 local;
                if (tweak.naive) {
                    const d1::Vec3 marker_as_float{ static_cast<float>(marker.world.x),
                                                    static_cast<float>(marker.world.y),
                                                    static_cast<float>(marker.world.z) };
                    const d1::Vec3 origin_as_float{ static_cast<float>(space.origin().x),
                                                    static_cast<float>(space.origin().y),
                                                    static_cast<float>(space.origin().z) };
                    local = marker_as_float - origin_as_float;
                } else {
                    local = space.to_local(marker.world);
                }

                material.set("u_tint", marker.colour);
                material.set("u_mvp", view_projection * d1::mat4_translation(local) *
                                          d1::mat4_scale(d1::Vec3{ marker.size, marker.size,
                                                                   marker.size }));
                material.apply();
                cube.draw();
            }

            debug.axes(d1::mat4_identity, 6.0f);   // where the origin currently is
            debug.state.depth_test = d1::gfx::DepthTest::Greater;
            debug.flush(camera);
        }

        {
            D1_PROFILE(profiler, "imgui render");
            ui.end();
        }
        {
            D1_PROFILE(profiler, "swap");
            window.swap();
        }
        profiler.end_frame();
    }

    ui.destroy();
    return 0;
}
