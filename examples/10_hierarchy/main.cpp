// examples/10_hierarchy/main.cpp
//
// Step 10a — parenting. One entity attached to another, so that moving the
// parent moves everything hanging off it.
//
// There are two things to look at, and they are the same mechanism:
//
//   A solar system   the hub turns; planets are parented to the hub, moons are
//                    parented to planets. Nothing tells a moon to go round the
//                    sun — it goes round its planet, and its planet goes round
//                    the hub, and that is already an orbit within an orbit
//   A jointed arm    five segments, each parented to the one before it, each
//                    turning a little. Rotating the base swings the whole arm;
//                    rotating the tip moves only the tip
//
// **Press D to detach a planet from the hub.** It keeps its local transform, so
// it stops orbiting and sits wherever that puts it — and its moons carry on
// going round *it*, because their parent did not change. That is the clearest
// way to see that a hierarchy is a chain of relative transforms and not a list
// of absolute ones.
//
// **Press X to destroy the hub.** Everything attached to it goes too, however
// deep. A ship's turrets are part of the ship.
//
// White lines are drawn from each child to its parent, so the structure is
// visible rather than implied.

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
#include "d1/world/hierarchy.h"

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
// Components of this example's own. The engine has never heard of these either.

struct Spin {
    float speed = 1.0f;          // radians per second about the local Y axis
    float angle = 0.0f;
};

struct Look {
    d1::Vec3 colour{ 1.0f, 1.0f, 1.0f };
    float    size = 1.0f;
};

// ---------------------------------------------------------------------------
// Geometry: one cube, same as the last two examples.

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

std::vector<std::uint8_t> checkerboard(int size, int squares) {
    std::vector<std::uint8_t> pixels(static_cast<size_t>(size) * static_cast<size_t>(size) * 4);
    const int square = size / squares;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const bool         light = ((x / square) + (y / square)) % 2 == 0;
            const std::uint8_t value = light ? 235 : 150;
            const size_t       i =
                (static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x)) * 4;
            pixels[i + 0] = value;
            pixels[i + 1] = static_cast<std::uint8_t>(static_cast<float>(value) * 0.96f);
            pixels[i + 2] = static_cast<std::uint8_t>(static_cast<float>(value) * 0.90f);
            pixels[i + 3] = 255;
        }
    }
    return pixels;
}

// ---------------------------------------------------------------------------

struct World {
    d1::EntityId              hub;
    std::vector<d1::EntityId> planets;
    std::vector<d1::EntityId> arm;
};

// Builds the sun, its planets and their moons. Note how little of this is about
// orbits: a moon is placed a short way from its planet and that is all. The
// orbiting is what the hierarchy does with it.
World build_world(d1::Scene& scene, d1::Random& rng) {
    World world;

    world.hub = scene.spawn();
    scene.add(world.hub, d1::LocalTransform{});
    scene.add(world.hub, Spin{ 0.25f, 0.0f });
    scene.add(world.hub, Look{ { 1.0f, 0.85f, 0.35f }, 2.6f });

    for (int p = 0; p < 6; ++p) {
        const float radius = 9.0f + static_cast<float>(p) * 6.0f;

        // A pivot that only turns. Separating "the thing that spins" from "the
        // thing that is drawn" is what lets each planet have its own orbit
        // speed without its own cube wobbling.
        const d1::EntityId pivot = scene.spawn();
        scene.add(pivot, d1::LocalTransform{});
        scene.add(pivot, Spin{ rng.range(0.15f, 0.7f) * (p % 2 == 0 ? 1.0f : -1.0f), 0.0f });
        d1::set_parent(scene, pivot, world.hub);

        const d1::EntityId planet = scene.spawn();
        scene.add(planet, d1::LocalTransform{ { .position = { radius, 0.0f, 0.0f } } });
        scene.add(planet, Spin{ rng.range(0.5f, 2.0f), 0.0f });
        scene.add(planet, Look{ { rng.range(0.3f, 0.9f), rng.range(0.4f, 0.9f),
                                  rng.range(0.5f, 1.0f) },
                                rng.range(0.9f, 1.7f) });
        d1::set_parent(scene, planet, pivot);
        world.planets.push_back(planet);

        const int moons = rng.range_int(0, 3);
        for (int m = 0; m < moons; ++m) {
            const d1::EntityId moon_pivot = scene.spawn();
            scene.add(moon_pivot, d1::LocalTransform{});
            scene.add(moon_pivot, Spin{ rng.range(1.0f, 3.5f), 0.0f });
            d1::set_parent(scene, moon_pivot, planet);

            const d1::EntityId moon = scene.spawn();
            scene.add(moon, d1::LocalTransform{
                                { .position = { 2.6f + static_cast<float>(m) * 1.5f, 0.0f, 0.0f } } });
            scene.add(moon, Look{ { 0.75f, 0.78f, 0.85f }, 0.45f });
            d1::set_parent(scene, moon, moon_pivot);
        }
    }

    // The jointed arm: five segments, each attached to the one before it.
    d1::EntityId previous = scene.spawn();
    scene.add(previous, d1::LocalTransform{ { .position = { 0.0f, 0.0f, -34.0f } } });
    scene.add(previous, Look{ { 0.9f, 0.35f, 0.45f }, 1.1f });
    world.arm.push_back(previous);

    for (int i = 1; i < 6; ++i) {
        const d1::EntityId segment = scene.spawn();
        scene.add(segment, d1::LocalTransform{ { .position = { 0.0f, 3.2f, 0.0f } } });
        scene.add(segment, Spin{ 0.0f, 0.0f });   // driven by the slider
        scene.add(segment, Look{ { 0.9f, 0.45f + static_cast<float>(i) * 0.08f, 0.4f },
                                 1.1f - static_cast<float>(i) * 0.12f });
        d1::set_parent(scene, segment, previous);
        world.arm.push_back(segment);
        previous = segment;
    }
    return world;
}

struct Tweak {
    bool  paused       = false;
    bool  show_links   = true;
    float time_scale   = 1.0f;
    float arm_bend     = 0.35f;
    int   detached     = 0;
    int   destroyed    = 0;
};

struct Commands {
    d1::Scene*   scene   = nullptr;
    d1::Console* console = nullptr;
    World*       world   = nullptr;
    Tweak*       tweak   = nullptr;
    d1::DebugUI* ui      = nullptr;
    d1::Window*  window  = nullptr;
};

// Detaching keeps the local transform, so the planet stops orbiting and sits
// where that transform puts it — while its own moons carry on, because their
// parent did not change.
void detach_one(d1::Scene& scene, World& world, d1::Console& console, Tweak& tweak) {
    for (d1::EntityId planet : world.planets) {
        if (!scene.alive(planet)) continue;
        const d1::EntityId pivot = d1::parent_of(scene, planet);
        if (!pivot.valid()) continue;

        d1::clear_parent(scene, planet);
        ++tweak.detached;
        console.print("detached a planet - it keeps its LOCAL transform, so it stops orbiting. "
                      "Its moons carry on going round it.");
        return;
    }
    console.print("nothing left to detach");
}

void cmd_detach(void* user, int, const char* const*) {
    Commands& c = *static_cast<Commands*>(user);
    detach_one(*c.scene, *c.world, *c.console, *c.tweak);
}

void cmd_destroy_hub(void* user, int, const char* const*) {
    Commands& c = *static_cast<Commands*>(user);
    if (!c.scene->alive(c.world->hub)) {
        c.console->print("the hub is already gone");
        return;
    }
    const size_t gone = d1::destroy_tree(*c.scene, c.world->hub);
    c.tweak->destroyed += static_cast<int>(gone);
    c.console->print(std::format("destroyed the hub and {} entities with it - anything still "
                                 "on screen was detached first", gone));
}

void cmd_rebuild(void* user, int, const char* const*) {
    Commands& c = *static_cast<Commands*>(user);
    c.scene->clear();
    d1::Random rng(4242);
    *c.world = build_world(*c.scene, rng);
    c.tweak->detached  = 0;
    c.tweak->destroyed = 0;
    c.console->print("rebuilt");
}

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

}  // namespace

int main() {
    d1::Window window({ .title           = "d1 - 10 hierarchy",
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

    const std::vector<std::uint8_t> pixels = checkerboard(256, 4);
    const d1::gfx::Texture2D        checker =
        d1::gfx::Texture2D::from_pixels({ .width      = 256,
                                          .height     = 256,
                                          .min_filter = d1::gfx::Filter::Linear,
                                          .mag_filter = d1::gfx::Filter::Nearest,
                                          .mipmaps    = true },
                                        pixels.data());

    d1::gfx::VertexLayout layout;
    layout.add(0, d1::gfx::AttribType::Vec3).add(1, d1::gfx::AttribType::Vec2);

    const std::vector<Vertex>        cube_data = unit_cube();
    const std::vector<std::uint16_t> cube_idx  = cube_indices();
    const d1::gfx::Mesh cube = d1::gfx::make_mesh(std::span<const Vertex>(cube_data), layout,
                                                  std::span<const std::uint16_t>(cube_idx));

    d1::gfx::Material material(&shader);
    material.set("u_uv_scale", d1::Vec2{ 1.0f, 1.0f });
    material.set_texture("u_texture", &checker);

    d1::ActionMap actions;
    actions.bind_axis("move_right", d1::Key::A, d1::Key::D);
    actions.bind_axis("move_forward", d1::Key::S, d1::Key::W);
    actions.bind_axis("move_up", d1::Key::LeftCtrl, d1::Key::Space);
    actions.bind("sprint", d1::Key::LeftShift);
    actions.bind("toggle_mouse", d1::Key::Tab);
    actions.bind("toggle_debug_ui", d1::Key::F1);
    actions.bind("detach", d1::Key::D);
    actions.bind("destroy_hub", d1::Key::X);
    actions.bind("quit", d1::Key::Escape);

    d1::gfx::Camera camera;
    camera.set_perspective(d1::radians(60.0f), 0.1f);
    d1::gfx::FlyController fly;
    fly.position   = { 0.0f, 26.0f, 62.0f };
    fly.look.pitch = d1::radians(-22.0f);

    d1::Scene  scene;
    d1::Random rng(4242);
    World      world = build_world(scene, rng);
    Tweak      tweak;

    d1::Profiler profiler;
    d1::Console  console;
    d1::ConsoleWindow  console_window;
    d1::ProfilerWindow profiler_window;

    Commands commands{ &scene, &console, &world, &tweak, &ui, &window };
    console.add_command("detach", "detach - take one planet off the hub", &cmd_detach, &commands);
    console.add_command("destroy", "destroy - destroy the hub and everything under it",
                        &cmd_destroy_hub, &commands);
    console.add_command("rebuild", "rebuild - start the whole scene again", &cmd_rebuild,
                        &commands);
    console.add_command("panel", "panel - show or hide the debug panel", &cmd_panel, &commands);
    console.add_command("quit", "quit - close the example", &cmd_quit, &commands);
    console.print("D detaches a planet, X destroys the hub. 'help' lists commands.");
    console.set_echo_to_log(true);

    d1::TerminalInput terminal;
    terminal.create();
    d1::log_info("controls: WASD fly | Tab grab mouse | D detach | X destroy hub | F1 panel");

    std::array<float, 180> frame_ms{};
    int                    frame_cursor = 0;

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
        if (actions.pressed(input, "detach") && !ui.wants_keyboard() && !window.mouse_captured()) {
            detach_one(scene, world, console, tweak);
        }
        if (actions.pressed(input, "destroy_hub") && !ui.wants_keyboard()) {
            cmd_destroy_hub(&commands, 0, nullptr);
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

        const float step = tweak.paused ? 0.0f : dt * tweak.time_scale;

        // ---- system: spin. Writes LOCAL transforms only ----
        //
        // Nothing here knows about orbits or about parents. Each entity turns
        // about its own Y axis; the hierarchy turns that into orbits within
        // orbits on the next line.
        {
            D1_PROFILE(profiler, "spin");
            scene.each<Spin>([&](d1::EntityId e, Spin& spin) {
                spin.angle += spin.speed * step;
                if (d1::LocalTransform* local = scene.get<d1::LocalTransform>(e)) {
                    local->value.rotation = d1::quat_from_axis_y(spin.angle);
                }
            });

            // The arm bends by driving its segments' local rotation directly.
            for (size_t i = 1; i < world.arm.size(); ++i) {
                if (!scene.alive(world.arm[i])) continue;
                if (d1::LocalTransform* local = scene.get<d1::LocalTransform>(world.arm[i])) {
                    local->value.rotation = d1::quat_from_axis_z(tweak.arm_bend);
                }
            }
        }

        // ---- the one call that makes a hierarchy a hierarchy ----
        {
            D1_PROFILE(profiler, "hierarchy");
            d1::update_hierarchy(scene);
        }

        // ---- the panel ----
        D1_PROFILE(profiler, "debug ui");
        if (ui.visible()) {
            ImGui::SetNextWindowSize(ImVec2(520, 480), ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowPos(ImVec2(16, 16), ImGuiCond_FirstUseEver);
            ImGui::Begin("d1 debug");
            if (ImGui::BeginTabBar("##tabs")) {
                if (ImGui::BeginTabItem("Hierarchy")) {
                    ImGui::Text("%.0f fps   %.2f ms", timer.fps(),
                                static_cast<double>(dt) * 1000.0);
                    ImGui::PlotLines("##frametime", frame_ms.data(),
                                     static_cast<int>(frame_ms.size()), frame_cursor,
                                     "frame time (ms)", 0.0f, 25.0f, ImVec2(0, 60));

                    ImGui::SeparatorText("the scene");
                    ImGui::Text("%zu entities", scene.size());
                    ImGui::Text("Parent %zu   LocalTransform %zu   WorldTransform %zu",
                                scene.count<d1::Parent>(), scene.count<d1::LocalTransform>(),
                                scene.count<d1::WorldTransform>());

                    ImGui::SeparatorText("try it");
                    if (ImGui::Button("detach a planet (D)")) {
                        detach_one(scene, world, console, tweak);
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("destroy the hub (X)")) {
                        cmd_destroy_hub(&commands, 0, nullptr);
                    }
                    if (ImGui::Button("rebuild")) cmd_rebuild(&commands, 0, nullptr);
                    ImGui::Text("detached %d   destroyed %d", tweak.detached, tweak.destroyed);
                    ImGui::TextWrapped(
                        "Detaching keeps the LOCAL transform, so a planet stops orbiting and "
                        "sits where that puts it - while its own moons carry on going round "
                        "it, because their parent did not change.");

                    ImGui::SeparatorText("controls");
                    ImGui::Checkbox("pause", &tweak.paused);
                    ImGui::Checkbox("draw parent links", &tweak.show_links);
                    ImGui::SliderFloat("time scale", &tweak.time_scale, 0.0f, 4.0f, "%.2f");
                    ImGui::SliderFloat("arm bend", &tweak.arm_bend, -1.2f, 1.2f, "%.2f rad");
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
            d1::gfx::clear({ 0.04f, 0.05f, 0.08f });

            const d1::Mat4 view_projection = camera.view_projection();

            // The renderer reads WorldTransform and nothing else. It has no idea
            // any of this is parented — which is the point.
            scene.each<Look>([&](d1::EntityId e, Look& look) {
                const d1::WorldTransform* world_transform = scene.get<d1::WorldTransform>(e);
                if (world_transform == nullptr) return;

                material.set("u_tint", look.colour);
                material.set("u_mvp", view_projection * world_transform->matrix *
                                          d1::mat4_scale(d1::Vec3{ look.size, look.size,
                                                                   look.size }));
                material.apply();
                cube.draw();
            });

            if (tweak.show_links) {
                scene.each<d1::Parent>([&](d1::EntityId e, d1::Parent& parent) {
                    if (!scene.alive(parent.value)) return;
                    if (scene.get<d1::WorldTransform>(e) == nullptr) return;
                    if (scene.get<d1::WorldTransform>(parent.value) == nullptr) return;
                    debug.line(d1::world_position(scene, e),
                               d1::world_position(scene, parent.value),
                               { 0.55f, 0.6f, 0.75f });
                });
            }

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
