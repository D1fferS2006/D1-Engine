// examples/10_spatial/main.cpp
//
// Step 10b - the spatial grid, and the one decision it asks you to make.
//
// Thousands of cubes drift about. A probe sphere follows the camera and lights
// up everything inside it; the panel times that query against checking every
// single cube, every frame, and shows both numbers.
//
// **The cell size slider is the point of this example.** The measured rule is
// that a query visits every cell it overlaps whether or not anything is in it,
// so the cell should be about the size of a typical query. Drag the slider well
// below the probe radius and watch "cells per query" climb into the thousands
// while the speedup collapses - eventually past 1x, where the grid is costing
// more than it saves. Drag it back up and it recovers. Nothing about the world
// changed; only the relationship between the cell and the question being asked.
//
// F to freeze the camera's frustum and fly out of it, as in 07_camera - the
// grid then culls against the frozen one, so you can see what it is keeping.
//
// Fly with WASD, Tab grabs the mouse, F1 shows the panel, Esc quits.

#include "d1/core/clock.h"
#include "d1/core/console.h"
#include "d1/core/file.h"
#include "d1/core/log.h"
#include "d1/core/profiler.h"
#include "d1/core/random.h"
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
#include "d1/world/scene.h"
#include "d1/world/spatial.h"

#include <imgui.h>

#include <glad/gl.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <vector>

namespace {

struct Body {
    d1::Vec3 position;
    d1::Vec3 velocity;
    float    half = 0.6f;
};

constexpr float field = 260.0f;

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
    std::vector<std::uint8_t> pixels(4 * 4 * 4, 235);
    for (size_t i = 3; i < pixels.size(); i += 4) pixels[i] = 255;
    return pixels;
}

d1::AABB bounds_of(const Body& body) {
    const d1::Vec3 half{ body.half, body.half, body.half };
    return d1::AABB{ body.position - half, body.position + half };
}

struct Tweak {
    float cell_size    = 24.0f;
    float probe_radius = 20.0f;
    int   body_count   = 4000;
    bool  paused       = false;
    bool  frozen       = false;
    bool  show_cells   = false;
    bool  cull         = true;
};

struct Commands {
    d1::Console* console = nullptr;
    d1::DebugUI* ui      = nullptr;
    d1::Window*  window  = nullptr;
    Tweak*       tweak   = nullptr;
};

void cmd_panel(void* user, int, const char* const*) {
    Commands& c = *static_cast<Commands*>(user);
    c.ui->toggle_visible();
    c.console->print(c.ui->visible() ? "panel shown" : "panel hidden");
}

void cmd_quit(void* user, int, const char* const*) {
    Commands& c = *static_cast<Commands*>(user);
    c.console->print("closing");
    c.window->set_mouse_captured(false);
    c.window->request_close();
}

void cmd_cell(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    if (argc >= 2) c.tweak->cell_size = static_cast<float>(std::atof(argv[1]));
    c.console->print(std::format("cell size {:.1f}", static_cast<double>(c.tweak->cell_size)));
}

}  // namespace

int main() {
    d1::Window window({ .title           = "d1 - 10 spatial",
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
    actions.bind("freeze", d1::Key::F);
    actions.bind("quit", d1::Key::Escape);

    d1::gfx::Camera camera;
    camera.set_perspective(d1::radians(65.0f), 0.5f);
    d1::gfx::FlyController fly;
    fly.position   = { 0.0f, 40.0f, 180.0f };
    fly.look.pitch = d1::radians(-12.0f);
    fly.speed = 40.0f;

    Tweak tweak;

    // The world. Entities live in a Scene; the grid is an index over them, not
    // a second copy of them.
    d1::Scene  scene;
    d1::Random rng(31415);
    std::vector<d1::EntityId> ids;
    std::vector<Body>         bodies;

    auto populate = [&](int count) {
        scene.clear();
        ids.clear();
        bodies.clear();
        for (int i = 0; i < count; ++i) {
            ids.push_back(scene.spawn());
            bodies.push_back(Body{ { rng.range(-field, field), rng.range(-60.0f, 60.0f),
                                     rng.range(-field, field) },
                                   { rng.range(-6.0f, 6.0f), rng.range(-2.0f, 2.0f),
                                     rng.range(-6.0f, 6.0f) },
                                   rng.range(0.4f, 1.1f) });
        }
    };
    populate(tweak.body_count);

    d1::SpatialGrid grid(tweak.cell_size);

    d1::Profiler profiler;
    d1::Console  console;
    d1::ConsoleWindow  console_window;
    d1::ProfilerWindow profiler_window;

    Commands commands{ &console, &ui, &window, &tweak };
    console.add_command("cell", "cell <size> - the grid cell size", &cmd_cell, &commands);
    console.add_command("panel", "panel - show or hide the debug panel", &cmd_panel, &commands);
    console.add_command("quit", "quit - close the example", &cmd_quit, &commands);
    console.print("drag the cell size slider and watch the speedup change. 'help' lists commands.");
    console.set_echo_to_log(true);

    d1::TerminalInput terminal;
    terminal.create();
    d1::log_info("controls: WASD fly | Tab grab mouse | F freeze frustum | F1 panel | Esc quit");

    std::array<float, 180> frame_ms{};
    int                    frame_cursor = 0;

    std::vector<d1::EntityId> near_probe;
    std::vector<d1::EntityId> visible;
    std::vector<bool>         highlighted;

    double grid_us = 0.0, brute_us = 0.0;
    size_t brute_hits = 0;
    size_t cells_per_query = 0;
    d1::gfx::Camera frozen_camera;
    float       last_cell = tweak.cell_size;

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
        if (actions.pressed(input, "freeze") && !ui.wants_keyboard()) {
            tweak.frozen = !tweak.frozen;
            if (tweak.frozen) frozen_camera = camera;
        }

        {
            D1_PROFILE(profiler, "camera");
            d1::gfx::CameraInput camera_input;
            if (!ui.wants_keyboard()) {
                camera_input.move   = actions.axis2(input, "move_right", "move_forward");
                camera_input.lift   = actions.axis(input, "move_up");
                camera_input.sprint = actions.down(input, "sprint");
            }
            if (window.mouse_captured()) camera_input.look_pixels = input.mouse_delta();
            fly.update(camera, camera_input, dt);
            camera.set_viewport(window.width(), window.height());
        }

        const float step = tweak.paused ? 0.0f : dt;

        // ---- move everything, then refile it ----
        //
        // The grid is rebuilt from scratch each frame rather than updated. For
        // a world where most things move that is the honest option, and it is
        // what the timings below are measured against.
        {
            D1_PROFILE(profiler, "move + rebuild");
            if (tweak.cell_size != last_cell) {
                grid.set_cell_size(tweak.cell_size);
                last_cell = tweak.cell_size;
            }
            grid.clear();
            for (size_t i = 0; i < bodies.size(); ++i) {
                Body& body = bodies[i];
                body.position += body.velocity * step;
                if (body.position.x < -field || body.position.x > field) body.velocity.x = -body.velocity.x;
                if (body.position.y < -60.0f || body.position.y > 60.0f) body.velocity.y = -body.velocity.y;
                if (body.position.z < -field || body.position.z > field) body.velocity.z = -body.velocity.z;
                grid.insert(ids[i], bounds_of(body));
            }
        }

        // ---- the probe: what is near the camera ----
        const d1::Sphere probe{ camera.position(), tweak.probe_radius };
        {
            D1_PROFILE(profiler, "probe query");
            using Clock = std::chrono::steady_clock;

            const auto grid_start = Clock::now();
            grid.query(probe, near_probe);
            grid_us = std::chrono::duration<double, std::micro>(Clock::now() - grid_start).count();

            // The same question asked the slow way, for the comparison. A real
            // game would not do this; the example exists to show the gap.
            const auto brute_start = Clock::now();
            brute_hits = 0;
            for (const Body& body : bodies) {
                if (d1::overlaps(bounds_of(body), probe)) ++brute_hits;
            }
            brute_us = std::chrono::duration<double, std::micro>(Clock::now() - brute_start).count();

            // brute_hits is shown in the panel, and that is not decoration: an
            // unused result lets the optimiser delete the whole loop, and the
            // comparison this example exists for then reports 0.0 us against
            // nothing at all. It did, until this was noticed on screen.

            const d1::Vec3 radius{ probe.radius, probe.radius, probe.radius };
            cells_per_query = grid.cells_spanned(
                d1::AABB{ probe.center - radius, probe.center + radius });
        }

        highlighted.assign(bodies.size(), false);
        for (d1::EntityId id : near_probe) {
            for (size_t i = 0; i < ids.size(); ++i) {
                if (ids[i] == id) { highlighted[i] = true; break; }
            }
        }

        // ---- culling ----
        const d1::Frustum culling_frustum =
            tweak.frozen ? frozen_camera.frustum() : camera.frustum();
        {
            D1_PROFILE(profiler, "cull");
            const float reach = field + 80.0f;
            grid.query(culling_frustum,
                       d1::AABB{ { -reach, -reach, -reach }, { reach, reach, reach } }, visible);
        }

        // ---- the panel ----
        D1_PROFILE(profiler, "debug ui");
        if (ui.visible()) {
            ImGui::SetNextWindowSize(ImVec2(560, 520), ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowPos(ImVec2(16, 16), ImGuiCond_FirstUseEver);
            ImGui::Begin("d1 debug");
            if (ImGui::BeginTabBar("##tabs")) {
                if (ImGui::BeginTabItem("Spatial")) {
                    ImGui::Text("%.0f fps   %.2f ms", timer.fps(),
                                static_cast<double>(dt) * 1000.0);
                    ImGui::PlotLines("##frametime", frame_ms.data(),
                                     static_cast<int>(frame_ms.size()), frame_cursor,
                                     "frame time (ms)", 0.0f, 25.0f, ImVec2(0, 60));

                    ImGui::SeparatorText("the grid");
                    ImGui::Text("%zu entities in %zu occupied cells", grid.size(),
                                grid.occupied_cells());
                    ImGui::Text("probe found %zu", near_probe.size());
                    ImGui::Text("frustum kept %zu of %zu", visible.size(), bodies.size());

                    ImGui::SeparatorText("the measurement");
                    ImGui::Text("cells visited per probe query: %zu", cells_per_query);
                    ImGui::Text("grid  %8.1f us", grid_us);
                    ImGui::Text("brute %8.1f us  (found %zu, same answer)", brute_us,
                                brute_hits);
                    const double speedup = grid_us > 0.0 ? brute_us / grid_us : 0.0;
                    if (speedup >= 1.0) {
                        ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.5f, 1.0f), "speedup %.1fx", speedup);
                    } else {
                        ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f),
                                           "speedup %.2fx - the grid is now COSTING you", speedup);
                    }

                    ImGui::SeparatorText("the one decision");
                    ImGui::SliderFloat("cell size", &tweak.cell_size, 2.0f, 80.0f, "%.1f");
                    ImGui::SliderFloat("probe radius", &tweak.probe_radius, 5.0f, 60.0f, "%.1f");
                    ImGui::TextWrapped(
                        "A query visits every cell it overlaps, empty or not. Drag the cell "
                        "well below the probe radius and 'cells visited' climbs as the cube "
                        "of the ratio, taking the speedup with it. Put the cell near the "
                        "probe radius and it is at its best. That is the whole rule.");

                    ImGui::SeparatorText("controls");
                    ImGui::Checkbox("pause", &tweak.paused);
                    ImGui::SameLine();
                    ImGui::Checkbox("frustum culling (F freezes)", &tweak.cull);
                    ImGui::Checkbox("draw occupied cells near the probe", &tweak.show_cells);
                    ImGui::SliderInt("entities", &tweak.body_count, 200, 20000);
                    if (ImGui::Button("apply entity count")) populate(tweak.body_count);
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
            d1::gfx::clear({ 0.05f, 0.06f, 0.09f });

            const d1::Mat4 view_projection = camera.view_projection();

            auto draw_body = [&](size_t i, d1::Vec3 tint) {
                const Body& body = bodies[i];
                material.set("u_tint", tint);
                material.set("u_mvp", view_projection * d1::mat4_translation(body.position) *
                                          d1::mat4_scale(d1::Vec3{ body.half, body.half,
                                                                   body.half }));
                material.apply();
                cube.draw();
            };

            if (tweak.cull) {
                // Only what the grid handed back. This is the payoff: the
                // renderer never sees the rest.
                for (d1::EntityId id : visible) {
                    for (size_t i = 0; i < ids.size(); ++i) {
                        if (!(ids[i] == id)) continue;
                        draw_body(i, highlighted[i] ? d1::Vec3{ 1.0f, 0.85f, 0.3f }
                                                    : d1::Vec3{ 0.45f, 0.55f, 0.75f });
                        break;
                    }
                }
            } else {
                for (size_t i = 0; i < bodies.size(); ++i) {
                    draw_body(i, highlighted[i] ? d1::Vec3{ 1.0f, 0.85f, 0.3f }
                                                : d1::Vec3{ 0.45f, 0.55f, 0.75f });
                }
            }

            // The probe itself, and the cells it is asking about.
            debug.sphere(probe, { 1.0f, 0.8f, 0.25f });
            if (tweak.show_cells) {
                const d1::Vec3 r{ probe.radius, probe.radius, probe.radius };
                const d1::CellCoord lo = grid.cell_of(probe.center - r);
                const d1::CellCoord hi = grid.cell_of(probe.center + r);
                for (int32_t z = lo.z; z <= hi.z; ++z) {
                    for (int32_t y = lo.y; y <= hi.y; ++y) {
                        for (int32_t x = lo.x; x <= hi.x; ++x) {
                            debug.box(grid.bounds_of_cell({ x, y, z }), { 0.3f, 0.45f, 0.6f });
                        }
                    }
                }
            }
            if (tweak.frozen) debug.frustum(frozen_camera, 160.0f, { 0.4f, 1.0f, 0.5f });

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
