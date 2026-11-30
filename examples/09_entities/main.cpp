// examples/09_entities/main.cpp
//
// Step 9 — entities and components, and the one property that makes them worth
// having: **a handle to something that has been destroyed reports that it is
// gone, instead of pointing at whatever took its place.**
//
// Nothing on screen is a class. Every drifting cube is an id with a few
// components hung off it, and every behaviour below is a loop over one
// component type that knows nothing about the others:
//
//   movement   walks Velocity, moves the Transform it finds
//   lifetime   walks Lifetime, destroys whatever runs out
//   hunting    walks Hunter, each of which holds the EntityId of a cube it is
//              chasing — and those cubes are expiring the whole time
//
// **The hunters are the demonstration.** A hunter's target dies constantly, and
// the line it draws to that target never once points at the wrong cube. It is
// not being told when its prey dies; it asks `scene.alive(target)` and is told
// no, even after that exact slot has been handed to a brand-new cube. The
// counter in the panel — "targets lost" — is how often that has already saved
// it. With raw pointers every one of those would have been a dangling read.
//
// Fly with WASD, Tab grabs the mouse, F1 shows the panel, Esc quits. Console
// commands work in the window and in the terminal you launched this from:
// `spawn 200`, `kill 100`, `hunters 8`, `wipe`.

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

#include <imgui.h>

#include <glad/gl.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <vector>

namespace {

// ---------------------------------------------------------------------------
// The components. Plain structs, none of which the engine has ever heard of.

struct Transform {
    d1::Vec3 position;
    float    scale = 1.0f;
};

struct Velocity {
    d1::Vec3 value;
};

struct Tint {
    d1::Vec3 colour;
};

struct Lifetime {
    float left  = 1.0f;
    float total = 1.0f;
};

// A component holding a reference to another entity — the case that is a
// dangling pointer in any design that uses pointers.
struct Hunter {
    d1::EntityId target;
    float        speed = 6.0f;
    int          lost  = 0;      // how many targets have died out from under it
};

constexpr float field_half = 40.0f;

// ---------------------------------------------------------------------------
// Geometry, the same cube and checkerboard as step 8.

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
            const std::uint8_t value = light ? 225 : 110;
            const size_t       i =
                (static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x)) * 4;
            pixels[i + 0] = value;
            pixels[i + 1] = static_cast<std::uint8_t>(static_cast<float>(value) * 0.95f);
            pixels[i + 2] = static_cast<std::uint8_t>(static_cast<float>(value) * 0.88f);
            pixels[i + 3] = 255;
        }
    }
    return pixels;
}

// ---------------------------------------------------------------------------
// Spawning. Note that "a drifting cube" is not a type — it is four components,
// and a hunter is the same thing with a fifth.

d1::EntityId spawn_drifter(d1::Scene& scene, d1::Random& rng) {
    const d1::EntityId e = scene.spawn();

    scene.add(e, Transform{ { rng.range(-field_half, field_half), rng.range(1.5f, 18.0f),
                              rng.range(-field_half, field_half) },
                            rng.range(0.5f, 1.4f) });
    scene.add(e, Velocity{ { rng.range(-4.0f, 4.0f), rng.range(-1.2f, 1.2f),
                             rng.range(-4.0f, 4.0f) } });
    scene.add(e, Tint{ { rng.range(0.35f, 0.9f), rng.range(0.35f, 0.8f), rng.range(0.5f, 1.0f) } });

    const float life = rng.range(4.0f, 14.0f);
    scene.add(e, Lifetime{ life, life });
    return e;
}

// Any live drifter that is not itself a hunter. Returns an invalid id when
// there is nothing to hunt, which the caller has to handle — so the "no target"
// case is written down rather than assumed away.
d1::EntityId pick_target(d1::Scene& scene, d1::Random& rng) {
    d1::ComponentStore<Transform>&  transforms = scene.store<Transform>();
    const std::span<const d1::EntityId> candidates = transforms.entities();
    if (candidates.empty()) return {};

    for (int attempt = 0; attempt < 8; ++attempt) {
        const size_t pick = static_cast<size_t>(
            rng.range_int(0, static_cast<int>(candidates.size()) - 1));
        const d1::EntityId e = candidates[pick];
        if (!scene.has<Hunter>(e)) return e;
    }
    return {};
}

struct Stats {
    int   spawned         = 0;
    int   expired         = 0;
    int   targets_lost    = 0;
    float spawn_per_second = 40.0f;
    bool  show_links      = true;
    bool  paused          = false;
};

struct Commands {
    d1::Scene*   scene   = nullptr;
    d1::Console* console = nullptr;
    d1::Random*  rng     = nullptr;
    Stats*       stats   = nullptr;
    d1::DebugUI* ui      = nullptr;
    d1::Window*  window  = nullptr;
};

// Both exist for the terminal. From the window, F1 and Esc are right there.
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

void cmd_spawn(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    const int n = argc >= 2 ? std::atoi(argv[1]) : 100;
    for (int i = 0; i < n; ++i) {
        spawn_drifter(*c.scene, *c.rng);
        ++c.stats->spawned;
    }
    c.console->print(std::format("spawned {} - {} entities now", n, c.scene->size()));
}

void cmd_kill(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    int       remaining = argc >= 2 ? std::atoi(argv[1]) : 50;

    // Destroying the entity currently being visited is safe — the walk runs
    // backwards for exactly this reason.
    c.scene->each<Lifetime>([&](d1::EntityId e, Lifetime&) {
        if (remaining > 0 && c.scene->destroy(e)) --remaining;
    });
    c.console->print(std::format("killed some - {} entities left", c.scene->size()));
}

void cmd_hunters(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    const int n = argc >= 2 ? std::atoi(argv[1]) : 4;
    for (int i = 0; i < n; ++i) {
        const d1::EntityId e = spawn_drifter(*c.scene, *c.rng);
        c.scene->add(e, Hunter{ pick_target(*c.scene, *c.rng), c.rng->range(5.0f, 11.0f), 0 });
        c.scene->add(e, Tint{ { 1.0f, 0.85f, 0.35f } });
        c.scene->remove<Lifetime>(e);   // hunters are not on a clock
        if (Transform* t = c.scene->get<Transform>(e)) t->scale = 1.6f;
    }
    c.console->print(std::format("{} hunters added", n));
}

void cmd_wipe(void* user, int, const char* const*) {
    Commands& c = *static_cast<Commands*>(user);
    c.scene->clear();
    c.console->print("scene cleared - every entity and every component");
}

}  // namespace

int main() {
    d1::Window window({ .title           = "d1 - 09 entities",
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
    ground_material.set("u_tint", d1::Vec3{ 0.40f, 0.43f, 0.50f });
    ground_material.set_texture("u_texture", &checker);

    d1::gfx::Material cube_material(&shader);
    cube_material.set("u_uv_scale", d1::Vec2{ 1.0f, 1.0f });
    cube_material.set_texture("u_texture", &checker);

    d1::ActionMap actions;
    actions.bind_axis("move_right", d1::Key::A, d1::Key::D);
    actions.bind_axis("move_forward", d1::Key::S, d1::Key::W);
    actions.bind_axis("move_up", d1::Key::LeftCtrl, d1::Key::Space);
    actions.bind("sprint", d1::Key::LeftShift);
    actions.bind("toggle_mouse", d1::Key::Tab);
    actions.bind("toggle_debug_ui", d1::Key::F1);
    actions.bind("quit", d1::Key::Escape);

    d1::gfx::Camera camera;
    camera.set_perspective(d1::radians(65.0f), 0.1f);

    d1::gfx::FlyController fly;
    fly.position   = { 0.0f, 24.0f, 78.0f };
    fly.look.pitch = d1::radians(-14.0f);

    // ---- the world ----
    d1::Scene  scene;
    d1::Random rng(20260914);
    Stats      stats;

    for (int i = 0; i < 300; ++i) {
        spawn_drifter(scene, rng);
        ++stats.spawned;
    }
    for (int i = 0; i < 6; ++i) {
        const d1::EntityId e = spawn_drifter(scene, rng);
        scene.add(e, Hunter{ pick_target(scene, rng), rng.range(5.0f, 11.0f), 0 });
        scene.add(e, Tint{ { 1.0f, 0.85f, 0.35f } });
        scene.remove<Lifetime>(e);
        if (Transform* t = scene.get<Transform>(e)) t->scale = 1.6f;
    }

    d1::Profiler profiler;
    d1::Console  console;
    d1::ConsoleWindow  console_window;
    d1::ProfilerWindow profiler_window;

    Commands commands{ &scene, &console, &rng, &stats, &ui, &window };
    console.add_command("spawn", "spawn [n] - add drifting cubes", &cmd_spawn, &commands);
    console.add_command("kill", "kill [n] - destroy some of them", &cmd_kill, &commands);
    console.add_command("hunters", "hunters [n] - add cubes that chase others", &cmd_hunters,
                        &commands);
    console.add_command("wipe", "wipe - clear the whole scene", &cmd_wipe, &commands);
    console.add_command("panel", "panel - show or hide the debug panel, same as F1", &cmd_panel,
                        &commands);
    console.add_command("quit", "quit - close the example", &cmd_quit, &commands);
    console.print("type 'help' for commands. Try 'spawn 500' or 'hunters 20'.");
    console.set_echo_to_log(true);

    d1::TerminalInput terminal;
    terminal.create();

    d1::log_info("controls: WASD move | Tab grab the mouse | F1 panel | Esc quit");

    std::array<float, 180> frame_ms{};
    int                    frame_cursor = 0;
    float                  spawn_debt   = 0.0f;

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

        const float step = stats.paused ? 0.0f : dt;

        // ---- system: movement ----
        //
        // Walks Velocity tightly and asks for the Transform. That is the whole
        // pattern: one store walked in order, the rest looked up.
        {
            D1_PROFILE(profiler, "movement");
            scene.each<Velocity>([&](d1::EntityId e, Velocity& v) {
                Transform* t = scene.get<Transform>(e);
                if (t == nullptr) return;

                t->position += v.value * step;

                // Bounce off the edges of the field, so nothing wanders away.
                if (t->position.x < -field_half || t->position.x > field_half) v.value.x = -v.value.x;
                if (t->position.z < -field_half || t->position.z > field_half) v.value.z = -v.value.z;
                if (t->position.y < 1.0f || t->position.y > 24.0f) v.value.y = -v.value.y;
            });
        }

        // ---- system: lifetime ----
        //
        // Destroys the entity it is currently looking at. Safe because the walk
        // runs backwards — see ComponentStore::for_each.
        {
            D1_PROFILE(profiler, "lifetime");
            scene.each<Lifetime>([&](d1::EntityId e, Lifetime& life) {
                life.left -= step;
                if (life.left > 0.0f) {
                    // Shrink as it runs out, so dying is something you can see
                    // coming rather than a cube blinking out at random.
                    if (Transform* t = scene.get<Transform>(e)) {
                        const float fade = life.left / life.total;
                        t->scale = 0.3f + fade * 1.1f;
                    }
                    return;
                }
                scene.destroy(e);
                ++stats.expired;
            });
        }

        // ---- system: hunting — the point of the example ----
        {
            D1_PROFILE(profiler, "hunting");
            scene.each<Hunter>([&](d1::EntityId e, Hunter& hunter) {
                Transform* self = scene.get<Transform>(e);
                if (self == nullptr) return;

                // THE LINE THAT MATTERS. The target died some frames ago and its
                // slot may already belong to a completely different cube. A
                // pointer would be pointing at that cube — or at freed memory.
                // The handle simply reports dead.
                const Transform* target = scene.get<Transform>(hunter.target);
                if (target == nullptr) {
                    ++hunter.lost;
                    ++stats.targets_lost;
                    hunter.target = pick_target(scene, rng);
                    return;
                }

                const d1::Vec3 to_target = target->position - self->position;
                const float    distance  = d1::length(to_target);
                if (distance > 0.001f) {
                    self->position += (to_target / distance) * hunter.speed * step;
                }

                if (stats.show_links) {
                    debug.line(self->position, target->position, { 1.0f, 0.75f, 0.2f });
                }
            });
        }

        // ---- system: keep the population up ----
        if (!stats.paused) {
            spawn_debt += stats.spawn_per_second * dt;
            while (spawn_debt >= 1.0f) {
                spawn_debt -= 1.0f;
                spawn_drifter(scene, rng);
                ++stats.spawned;
            }
        }

        // ---- the panel ----
        D1_PROFILE(profiler, "debug ui");
        if (ui.visible()) {
            ImGui::SetNextWindowSize(ImVec2(520, 480), ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowPos(ImVec2(16, 16), ImGuiCond_FirstUseEver);
            ImGui::Begin("d1 debug");
            if (ImGui::BeginTabBar("##tabs")) {
                if (ImGui::BeginTabItem("Scene")) {
                    ImGui::Text("%.0f fps   %.2f ms", timer.fps(),
                                static_cast<double>(dt) * 1000.0);
                    ImGui::PlotLines("##frametime", frame_ms.data(),
                                     static_cast<int>(frame_ms.size()), frame_cursor,
                                     "frame time (ms)", 0.0f, 25.0f, ImVec2(0, 60));

                    ImGui::SeparatorText("entities");
                    ImGui::Text("%zu alive", scene.size());
                    ImGui::Text("spawned %d   expired %d", stats.spawned, stats.expired);

                    ImGui::SeparatorText("components");
                    ImGui::Text("Transform %zu", scene.count<Transform>());
                    ImGui::Text("Velocity  %zu", scene.count<Velocity>());
                    ImGui::Text("Lifetime  %zu", scene.count<Lifetime>());
                    ImGui::Text("Hunter    %zu", scene.count<Hunter>());

                    ImGui::SeparatorText("the point");
                    ImGui::Text("targets lost: %d", stats.targets_lost);
                    ImGui::TextWrapped(
                        "Each of those is a hunter whose prey was destroyed while it was "
                        "chasing it. With a raw pointer every one would have been a read of "
                        "freed memory, or of whatever entity took the slot. alive() caught "
                        "all of them.");

                    ImGui::SeparatorText("controls");
                    ImGui::Checkbox("draw hunter links", &stats.show_links);
                    ImGui::Checkbox("pause the world", &stats.paused);
                    ImGui::SliderFloat("spawns / second", &stats.spawn_per_second, 0.0f, 400.0f,
                                       "%.0f");
                    if (ImGui::Button("spawn 200")) {
                        for (int i = 0; i < 200; ++i) { spawn_drifter(scene, rng); ++stats.spawned; }
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("kill half")) {
                        size_t half = scene.size() / 2;
                        scene.each<Lifetime>([&](d1::EntityId e, Lifetime&) {
                            if (half > 0 && scene.destroy(e)) --half;
                        });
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

        // ---- drawing: one more system, walking Transform ----
        {
            D1_PROFILE(profiler, "draw");
            glViewport(0, 0, window.width(), window.height());
            d1::gfx::clear({ 0.06f, 0.07f, 0.10f });

            ground_material.set("u_mvp", camera.view_projection());
            ground_material.apply();
            ground.draw();

            const d1::Mat4 view_projection = camera.view_projection();
            scene.each<Transform>([&](d1::EntityId e, Transform& t) {
                const Tint* tint = scene.get<Tint>(e);
                cube_material.set("u_tint", tint != nullptr ? tint->colour : d1::axis::one);
                cube_material.set("u_mvp", view_projection *
                                               d1::mat4_translation(t.position) *
                                               d1::mat4_scale(d1::Vec3{ t.scale, t.scale, t.scale }));
                cube_material.apply();
                cube.draw();
            });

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
