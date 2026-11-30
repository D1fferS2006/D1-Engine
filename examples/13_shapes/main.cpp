// examples/13_shapes/main.cpp
//
// Step 13 - shapes, and the one key that shows why they are not triangles.
//
// The top of the window is the gallery: circles, rectangles, rounded and
// rotated ones, lines, capsules, a polyline and two polygons, filled and
// outlined. All of it is **one draw call**, which the panel shows.
//
// The bottom is the argument. Two circles the same size: the left one is
// `circle()`, whose edge the shader works out per pixel, and the right one is
// `polygon()` given points around a circle - which is exactly what the
// tessellated design would have drawn. At rest they look the same.
//
// Then press **Z** and hold it. The view zooms into the pair, and the two come
// apart: the left edge stays one pixel soft no matter how far in you go,
// because the shader divides the distance by fwidth and gets pixels; the right
// one turns into the polygon it always was, and its edges are hard, because a
// triangulated fill has no field to anti-alias against. **[** and **]** change
// how many sides it has, so you can find the count where it stops being a
// circle at 1:1 - and then zoom in and watch that count stop being enough.
//
// That is the whole measurement of this step made visible. Matching the left
// edge cost the right one about 100x the vertices, and it still has to be
// rebuilt every time the zoom changes.
//
// **M** strokes the polygon's outline in its own colour, which is the documented
// way to soften a triangulated fill. It costs one more call into the same
// batch and covers the staircase.
//
// Controls:  Z X zoom | [ ] polygon sides | S stroke width | M soften polygon
//            R rotate | F1 panel | Esc quit
//
// The console works here and in the terminal you launched from, so this can be
// driven with nobody in front of the window:
//
//     printf 'stats\nzoom 8\nstats\nquit\n' | ./13_shapes
//
// Feed it a line at a time with a gap, though - `stats` reports what the last
// frame did, and a whole script delivered into one frame reports the state
// before any of it took effect.

#include "d1/core/clock.h"
#include "d1/core/console.h"
#include "d1/core/file.h"
#include "d1/core/log.h"
#include "d1/core/profiler.h"
#include "d1/gfx/gl_debug.h"
#include "d1/math/mat.h"
#include "d1/math/scalar.h"
#include "d1/platform/action_map.h"
#include "d1/platform/debug_ui.h"
#include "d1/platform/input.h"
#include "d1/platform/terminal.h"
#include "d1/platform/window.h"
#include "d1/render2d/font.h"
#include "d1/render2d/glyph_atlas.h"
#include "d1/render2d/shape_renderer.h"
#include "d1/render2d/sprite_batch.h"
#include "d1/render2d/text.h"

#include <imgui.h>

#include <glad/gl.h>

#include <array>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <format>
#include <string>
#include <vector>

namespace {

using d1::Vec2;
using d1::Vec4;
using d1::render2d::ShapeStyle;

// Shapes are laid out in window pixels, so at zoom 1 one unit is one pixel and
// the shape matrix and the label matrix are the same matrix. That matters more
// than it sounds: the labels are drawn in screen space, and a layout in some
// other fixed "world" size would slide out from under them the moment a window
// manager took a few pixels for its title bar.
//
// The point of the zoom is that nothing about the shapes changes when one unit
// stops being one pixel.
Vec2 comparison_centre(float width, float height) { return { width * 0.5f, height - 220.0f }; }

struct Tweak {
    float zoom          = 1.0f;
    int   sides         = 12;
    float stroke        = 3.0f;
    bool  soften_polygon = false;
    float rotation      = 0.0f;
    bool  spinning      = true;

    // Filled in after each flush, so the panel and `stats` report what
    // happened rather than what was queued.
    size_t shapes     = 0;
    size_t vertices   = 0;
    size_t draw_calls = 0;
    size_t text_calls = 0;
};

struct Commands {
    Tweak*       tweak   = nullptr;
    d1::Console* console = nullptr;
    d1::Window*  window  = nullptr;
    d1::DebugUI* ui      = nullptr;
};

bool parse_switch(const char* text, bool current) {
    const std::string value(text);
    if (value == "on" || value == "1" || value == "true") return true;
    if (value == "off" || value == "0" || value == "false") return false;
    return !current;
}

void cmd_zoom(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    if (argc > 1) c.tweak->zoom = d1::clamp(float(std::atof(argv[1])), 0.2f, 64.0f);
    c.console->print(std::format("zoom x{:.2f}", double(c.tweak->zoom)));
}

void cmd_sides(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    if (argc > 1) c.tweak->sides = std::clamp(std::atoi(argv[1]), 3, 512);
    c.console->print(std::format("the polygon has {} sides", c.tweak->sides));
}

void cmd_stroke(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    if (argc > 1) c.tweak->stroke = d1::clamp(float(std::atof(argv[1])), 0.5f, 20.0f);
    c.console->print(std::format("stroke {:.1f}", double(c.tweak->stroke)));
}

void cmd_soften(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    c.tweak->soften_polygon =
        argc > 1 ? parse_switch(argv[1], c.tweak->soften_polygon) : !c.tweak->soften_polygon;
    c.console->print(c.tweak->soften_polygon ? "the polygon's outline is stroked"
                                             : "the polygon is left hard-edged");
}

void cmd_spin(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    c.tweak->spinning = argc > 1 ? parse_switch(argv[1], c.tweak->spinning) : !c.tweak->spinning;
    c.console->print(c.tweak->spinning ? "spinning" : "stopped");
}

void cmd_stats(void* user, int, const char* const*) {
    Commands& c = *static_cast<Commands*>(user);
    c.console->print(std::format("{} shapes, {} vertices, {} draw call for all of them; "
                                 "text and labels are {} more. zoom x{:.2f}, {} sides",
                                 c.tweak->shapes, c.tweak->vertices, c.tweak->draw_calls,
                                 c.tweak->text_calls, double(c.tweak->zoom), c.tweak->sides));
}

void cmd_panel(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    c.ui->set_visible(argc > 1 ? parse_switch(argv[1], c.ui->visible()) : !c.ui->visible());
    c.console->print(c.ui->visible() ? "panel on" : "panel off");
}

void cmd_quit(void* user, int, const char* const*) {
    static_cast<Commands*>(user)->window->request_close();
}

// A regular polygon, which is how this example draws the tessellated circle it
// is arguing against. Nothing in the engine builds these — a caller with a
// polygon already has its points.
std::vector<Vec2> regular_polygon(Vec2 centre, float radius, int sides) {
    std::vector<Vec2> points;
    points.reserve(size_t(sides));
    for (int i = 0; i < sides; ++i) {
        const float a = 6.28318530718f * float(i) / float(sides) - 1.5707963f;
        points.push_back({ centre.x + radius * std::cos(a), centre.y + radius * std::sin(a) });
    }
    return points;
}

std::vector<Vec2> star(Vec2 centre, float outer, float inner, int points_count) {
    std::vector<Vec2> points;
    for (int i = 0; i < points_count * 2; ++i) {
        const float a = 6.28318530718f * float(i) / float(points_count * 2) - 1.5707963f;
        const float r = (i % 2 == 0) ? outer : inner;
        points.push_back({ centre.x + r * std::cos(a), centre.y + r * std::sin(a) });
    }
    return points;
}

// The zoomed view: the same layout, seen from closer in, drifting from the
// middle of the window toward the pair at the bottom as it goes.
//
// At zoom 1 this is exactly ortho_2d(width, height) — the interpolation is
// zero, the centre is the middle of the window, and the shapes land on the
// same pixels the labels were placed at. That equality is what keeps the
// captions attached to what they caption.
d1::Mat4 zoomed_view(float zoom, float width, float height) {
    const Vec2  focus = comparison_centre(width, height);
    const float toward = 1.0f - 1.0f / zoom;   // 0 at rest, approaching 1 as it zooms in
    const float cx = d1::lerp(width * 0.5f, focus.x, toward);
    const float cy = d1::lerp(height * 0.5f, focus.y, toward);

    const float half_w = width * 0.5f / zoom;
    const float half_h = height * 0.5f / zoom;
    return d1::ortho(cx - half_w, cx + half_w, cy + half_h, cy - half_h, -1.0f, 1.0f);
}

}  // namespace

int main() {
    d1::Window window({ .title           = "d1 - 13 shapes",
                        .width           = 1280,
                        .height          = 720,
                        .vsync           = false,
                        .close_on_escape = false });
    if (!window.ok()) return 1;

    d1::gfx::print_gl_info();
    d1::gfx::enable_debug_output();

    d1::DebugUI ui;
    if (!ui.create(window)) return 1;

    d1::render2d::ShapeRenderer shapes;
    if (!shapes.create()) return 1;

    // Text and sprites are a different shader, so they are a second batch and a
    // second flush. That is the cost the measurement said was affordable — 4.3
    // us — and it is deliberately visible here rather than hidden.
    d1::render2d::SpriteBatch batch;
    if (!batch.create()) return 1;

    d1::render2d::GlyphAtlas atlas;
    if (!atlas.create(512)) return 1;

    d1::render2d::Font font = d1::render2d::Font::from_file(d1::asset_path("fonts/DroidSans.ttf"));
    if (!font.ok()) {
        d1::log_error("no font, so no labels");
        return 1;
    }

    d1::Input     input;
    d1::ActionMap actions;
    actions.bind("zoom_in", d1::Key::Z);
    actions.bind("zoom_out", d1::Key::X);
    actions.bind("fewer_sides", d1::Key::LeftBracket);
    actions.bind("more_sides", d1::Key::RightBracket);
    actions.bind("soften", d1::Key::M);
    actions.bind("spin", d1::Key::R);
    actions.bind("toggle_debug_ui", d1::Key::F1);
    actions.bind("quit", d1::Key::Escape);

    d1::log_info("controls:  Z X zoom | [ ] polygon sides | S stroke | M soften polygon");
    d1::log_info("           R spin | F1 panel | Esc quit");
    d1::log_info("hold Z: the left circle stays soft, the right one becomes a polygon");

    Tweak       tweak;
    Commands    commands;
    d1::Console console;
    commands.tweak   = &tweak;
    commands.console = &console;
    commands.window  = &window;
    commands.ui      = &ui;

    console.add_command("zoom", "zoom [x] - how far into the pair at the bottom", &cmd_zoom,
                        &commands);
    console.add_command("sides", "sides [n] - the tessellated circle's side count", &cmd_sides,
                        &commands);
    console.add_command("stroke", "stroke [px] - outline width", &cmd_stroke, &commands);
    console.add_command("soften", "soften [on|off] - stroke the polygon's outline", &cmd_soften,
                        &commands);
    console.add_command("spin", "spin [on|off] - the rotating rectangle", &cmd_spin, &commands);
    console.add_command("stats", "stats - shapes, vertices and draw calls last frame", &cmd_stats,
                        &commands);
    console.add_command("panel", "panel [on|off] - the debug panel, same as F1", &cmd_panel,
                        &commands);
    console.add_command("quit", "quit - close the example", &cmd_quit, &commands);
    console.print("'zoom 16' then 'stats' is the argument of this step in two commands.");
    console.set_echo_to_log(true);

    d1::TerminalInput terminal;
    terminal.create();

    d1::Profiler   profiler;
    d1::FrameTimer timer;
    std::array<float, 180> frame_ms{};
    int                    frame_cursor = 0;

    std::vector<d1::render2d::PlacedGlyph> glyph_scratch;

    ui.set_visible(false);

    while (!window.should_close()) {
        profiler.begin_frame();
        {
            D1_PROFILE(profiler, "events");
            input.begin_frame();
            window.poll_events(input);
            timer.begin_frame();
            std::string typed;
            while (terminal.poll_line(typed)) console.run(typed);
        }

        const float dt     = static_cast<float>(timer.delta());
        const float width  = static_cast<float>(window.width());
        const float height = static_cast<float>(window.height());
        frame_ms[static_cast<size_t>(frame_cursor)] = dt * 1000.0f;
        frame_cursor = (frame_cursor + 1) % static_cast<int>(frame_ms.size());

        ui.begin();

        if (actions.pressed(input, "quit")) window.request_close();
        if (actions.pressed(input, "toggle_debug_ui")) ui.toggle_visible();

        if (!ui.wants_keyboard()) {
            // Held rather than pressed: the zoom is a thing you lean on and
            // watch, not a step you take.
            if (input.down(d1::Key::Z)) tweak.zoom *= std::pow(6.0f, dt);
            if (input.down(d1::Key::X)) tweak.zoom /= std::pow(6.0f, dt);
            tweak.zoom = d1::clamp(tweak.zoom, 0.2f, 64.0f);

            if (actions.pressed(input, "fewer_sides")) tweak.sides = std::max(3, tweak.sides - 1);
            if (actions.pressed(input, "more_sides")) tweak.sides = std::min(512, tweak.sides + 1);

            if (input.down(d1::Key::S)) {
                tweak.stroke += (input.down(d1::Key::LeftShift) ? -6.0f : 6.0f) * dt;
                tweak.stroke = d1::clamp(tweak.stroke, 0.5f, 20.0f);
            }

            if (actions.pressed(input, "soften")) {
                tweak.soften_polygon = !tweak.soften_polygon;
                if (tweak.soften_polygon) d1::log_info("polygon outline stroked");
                else d1::log_info("polygon left hard-edged");
            }
            if (actions.pressed(input, "spin")) tweak.spinning = !tweak.spinning;
        }

        if (tweak.spinning) tweak.rotation += dt * 0.7f;

        glViewport(0, 0, window.width(), window.height());
        d1::gfx::clear({ 0.07f, 0.075f, 0.09f });

        // ------------------------------------------------------ the gallery
        {
            D1_PROFILE(profiler, "gallery");

            const Vec4 blue{ 0.35f, 0.62f, 0.95f, 1.0f };
            const Vec4 warm{ 0.98f, 0.72f, 0.35f, 1.0f };
            const Vec4 green{ 0.45f, 0.88f, 0.6f, 1.0f };
            const Vec4 pink{ 0.95f, 0.45f, 0.62f, 1.0f };

            const float y = 120.0f;

            // Circles, filled and stroked. A stroke straddles the edge, so
            // both of these have the same radius.
            shapes.circle({ 90.0f, y }, 44.0f, { .colour = blue, .layer = 1 });
            shapes.circle({ 200.0f, y }, 44.0f,
                          { .colour = blue, .layer = 1, .stroke = tweak.stroke });

            // A plain rectangle and a rounded one. The corner radius is the
            // same number the field uses; nothing is approximating it.
            shapes.rect({ 320.0f, y }, { 100.0f, 70.0f }, { .colour = warm, .layer = 1 });
            shapes.rect({ 450.0f, y }, { 100.0f, 70.0f }, { .colour = warm, .layer = 1 }, 22.0f);

            // Rotated, and stroked, to show that rotation is free: the field
            // is still evaluated in the shape's own upright frame.
            shapes.rect({ 580.0f, y }, { 100.0f, 70.0f },
                        { .colour = warm, .layer = 1, .stroke = tweak.stroke }, 14.0f,
                        tweak.rotation);

            // Asking for more rounding than a rectangle can hold gives a
            // capsule rather than a shape turned inside out.
            shapes.rect({ 710.0f, y }, { 110.0f, 56.0f }, { .colour = green, .layer = 1 },
                        999.0f);

            // Lines are capsules, so the caps are round and a zero-length one
            // is a dot — both fall out of the field rather than being cased.
            shapes.line({ 800.0f, y - 34.0f }, { 870.0f, y + 34.0f }, 6.0f,
                        { .colour = green, .layer = 1 });
            shapes.line({ 900.0f, y }, { 900.0f, y }, 16.0f, { .colour = green, .layer = 1 });

            // A polyline: one capsule per segment, so the joins are round and
            // need no mitring.
            const std::vector<Vec2> zigzag = { { 960.0f, y + 30.0f },  { 1000.0f, y - 30.0f },
                                               { 1040.0f, y + 30.0f }, { 1080.0f, y - 30.0f },
                                               { 1120.0f, y + 30.0f } };
            shapes.polyline(zigzag, 7.0f, false, { .colour = pink, .layer = 1 });

            // And the polygons: one concave, one a star, filled and outlined.
            const std::vector<Vec2> ell = { { 60.0f, 250.0f },  { 150.0f, 250.0f },
                                            { 150.0f, 285.0f }, { 95.0f, 285.0f },
                                            { 95.0f, 340.0f },  { 60.0f, 340.0f } };
            shapes.polygon(ell, { .colour = pink, .layer = 1 });

            const std::vector<Vec2> filled_star = star({ 280.0f, 295.0f }, 55.0f, 23.0f, 5);
            shapes.polygon(filled_star, { .colour = warm, .layer = 1 });
            if (tweak.soften_polygon) {
                // The documented way to soften a triangulated fill: stroke its
                // own outline in its own colour. One more call, same batch.
                shapes.polygon(filled_star, { .colour = warm, .layer = 2, .stroke = 1.5f });
            }

            const std::vector<Vec2> outlined_star = star({ 440.0f, 295.0f }, 55.0f, 23.0f, 5);
            shapes.polygon(outlined_star, { .colour = green, .layer = 1, .stroke = tweak.stroke });
        }

        // ------------------------------------------- the argument, at the bottom
        {
            D1_PROFILE(profiler, "comparison");

            // Nearly touching, deliberately. The zoom goes to the point
            // between them, so what fills the screen at x24 is the right edge
            // of one and the left edge of the other — which is the only place
            // the two approaches actually differ. Set them apart and zooming
            // in shows the empty gap.
            constexpr float radius = 110.0f;
            constexpr float apart  = 114.0f;
            const Vec2      focus = comparison_centre(width, height);
            const Vec4      field_colour{ 0.55f, 0.85f, 1.0f, 1.0f };
            const Vec4      fan_colour{ 1.0f, 0.68f, 0.45f, 1.0f };

            // Left: the field. Four vertices, and the edge is decided per pixel.
            shapes.circle({ focus.x - apart, focus.y }, radius,
                          { .colour = field_colour, .layer = 1 });

            // Right: the same circle as the tessellated design would have
            // drawn it — points around a circle, triangulated, hard-edged.
            // Turned half a segment, so a flat side faces the circle rather
            // than a corner: the fairest possible showing for the polygon.
            std::vector<Vec2> fan = regular_polygon({ focus.x + apart, focus.y }, radius,
                                                    tweak.sides);
            shapes.polygon(fan, { .colour = fan_colour, .layer = 1 });
            if (tweak.soften_polygon) {
                shapes.polygon(fan, { .colour = fan_colour, .layer = 2, .stroke = 1.5f });
            }
        }

        {
            D1_PROFILE(profiler, "shape flush");
            shapes.flush(zoomed_view(tweak.zoom, width, height), window.width(),
                         window.height());
        }

        tweak.shapes     = shapes.last_shapes();
        tweak.vertices   = shapes.last_vertices();
        tweak.draw_calls = shapes.last_draw_calls();

        // ------------------------------------------------------- the labels
        //
        // Screen space, not world space: these are a caption on the window,
        // not part of the scene, so the zoom leaves them where they are.
        {
            D1_PROFILE(profiler, "labels");
            using d1::render2d::TextStyle;

            const auto label = [&](Vec2 at, const std::string& text, float size = 14.0f,
                                   Vec4 colour = { 0.62f, 0.68f, 0.76f, 1.0f }) {
                TextStyle style{ .font = &font, .pixel_height = size, .colour = colour,
                                 .layer = 5 };
                d1::render2d::draw_text(batch, atlas, style, at, text, glyph_scratch);
            };

            label({ 32.0f, 24.0f }, "every shape here is one rounded box, and all of them are "
                                    "one draw call", 20.0f,
                  { 0.95f, 0.85f, 0.45f, 1.0f });

            if (tweak.zoom <= 1.01f) {
                label({ 52.0f, 186.0f }, "filled");
                label({ 160.0f, 186.0f }, "stroked");
                label({ 286.0f, 186.0f }, "rect");
                label({ 408.0f, 186.0f }, "rounded");
                label({ 540.0f, 186.0f }, "rotated");
                label({ 672.0f, 186.0f }, "capsule");
                label({ 806.0f, 186.0f }, "line, dot");
                label({ 966.0f, 186.0f }, "polyline");
                label({ 60.0f, 366.0f }, "concave polygon");
                label({ 238.0f, 366.0f }, "star, filled");
                label({ 398.0f, 366.0f }, "star, stroked");
            }

            const Vec2 focus = comparison_centre(width, height);
            label({ focus.x - 300.0f, focus.y + 132.0f }, "circle(): 4 vertices, edge per pixel",
                  16.0f, { 0.55f, 0.85f, 1.0f, 1.0f });
            label({ focus.x + 20.0f, focus.y + 132.0f },
                  std::format("polygon(): {} sides, {} vertices, hard edges", tweak.sides,
                              (tweak.sides - 2) * 3),
                  16.0f, { 1.0f, 0.68f, 0.45f, 1.0f });

            label({ 32.0f, height - 40.0f },
                  std::format("zoom x{:.2f}   -   hold Z and watch only one of them survive it",
                              double(tweak.zoom)),
                  16.0f, { 0.8f, 0.86f, 0.94f, 1.0f });
        }

        {
            D1_PROFILE(profiler, "text flush");
            batch.flush(d1::ortho_2d(width, height));
        }
        tweak.text_calls = batch.last_draw_calls();

        if (ui.visible()) {
            ImGui::SetNextWindowSize(ImVec2(480, 420), ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowPos(ImVec2(16, 60), ImGuiCond_FirstUseEver);
            ImGui::Begin("d1 debug");
            if (ImGui::BeginTabBar("##tabs")) {
                if (ImGui::BeginTabItem("Shapes")) {
                    ImGui::Text("%.0f fps   %.2f ms", timer.fps(),
                                static_cast<double>(dt) * 1000.0);
                    ImGui::PlotLines("##frametime", frame_ms.data(),
                                     static_cast<int>(frame_ms.size()), frame_cursor,
                                     "frame time (ms)", 0.0f, 25.0f, ImVec2(0, 60));

                    ImGui::SeparatorText("what it cost to draw");
                    ImGui::Text("shapes      %zu", tweak.shapes);
                    ImGui::Text("vertices    %zu", tweak.vertices);
                    ImGui::Text("draw calls  %zu", tweak.draw_calls);
                    ImGui::TextDisabled("every shape above is that one call;");
                    ImGui::TextDisabled("the labels are %zu more, being a", tweak.text_calls);
                    ImGui::TextDisabled("different shader and so a second batch");

                    ImGui::SeparatorText("the comparison");
                    ImGui::SliderFloat("zoom", &tweak.zoom, 0.2f, 64.0f, "x%.2f",
                                       ImGuiSliderFlags_Logarithmic);
                    ImGui::SliderInt("polygon sides", &tweak.sides, 3, 512);
                    ImGui::Text("the polygon costs %d vertices", (tweak.sides - 2) * 3);
                    ImGui::Text("the circle costs 4");
                    ImGui::Checkbox("stroke the polygon's outline (M)", &tweak.soften_polygon);

                    ImGui::SeparatorText("style");
                    ImGui::SliderFloat("stroke", &tweak.stroke, 0.5f, 20.0f, "%.1f px");
                    ImGui::Checkbox("spin the rotated one (R)", &tweak.spinning);

                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Console")) {
                    static d1::ConsoleWindow console_window;
                    console_window.draw_contents(console);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Profiler")) {
                    static d1::ProfilerWindow profiler_window;
                    profiler_window.draw_contents(profiler);
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
            ImGui::End();
        }

        d1::fps_overlay(timer.fps(), static_cast<double>(dt) * 1000.0);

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
