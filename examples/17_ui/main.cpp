// examples/17_ui/main.cpp
//
// Step 17 - the interface a player sees, drawn with our own renderers.
//
// **Nothing on screen here is Dear ImGui except the F1 developer panel.** That
// is the whole point of the step: the pause menu, the HUD, the options screen
// and the focus ring are all `d1::ui`, drawn with `ShapeRenderer` and `Text`.
// Press F1 and the difference is visible in one window - ImGui's own styling
// beside ours, on the same frame.
//
// **Press T and the entire UI restyles.** Dark, light, and two that are three
// assignments away from dark: one with a different accent colour and rounder
// corners, one chunky with square edges. Nothing about the widgets changes -
// they all read `ui::Theme`, which is plain data. That is what "can I change
// how the menu looks with simple functions" means in practice.
//
// **Press Tab, or use a gamepad.** The focus ring moves through every widget,
// Enter or A activates it, and the arrow keys or the d-pad move by geometry.
// The linear order is what makes it complete: directional movement alone
// strands widgets in about 1% of layouts, which is measured in `ui/layout.h`
// rather than assumed. Tab can always reach everything.
//
// **Resize the window.** The HUD's four corners stay pinned to their own
// corners, the pause menu stays centred, and nothing drifts - the anchoring
// was checked over 50,000 random resizes before it was written.
//
// **Press L to see the boxes.** Every widget's rectangle, drawn over the top.
// A layout that is wrong looks exactly like a layout that is right until you
// can see them, which is why that switch lives in the UI rather than here.
//
// The scene behind is step 16's particles, so the UI has something live to sit
// over - a menu that only looks right on a flat colour is a menu that has not
// been checked.
//
// **The chunky theme on a short window shows the overflow rule.** A container
// too small for its contents runs past its edge rather than squashing them,
// which is a decision `ui/layout.h` records rather than an accident: a squashed
// button looks like a design choice and an overflowing one obviously does not.
// Make the window tall enough and it fits; the real answer for a screen with
// more in it than fits is a scroll view, which step 17 deliberately left out.
//
// Controls:  ESC pause | TAB focus | ARROWS/DPAD move | ENTER/A activate
//            T theme | L layout boxes | F1 developer panel | Q quit
//
// The console works here and in the terminal you launched from:
//
//     printf 'screen options\ntheme light\nstats\nquit\n' | ./17_ui
//
// ...but feed those a second apart, or every line lands in the same frame.

#include "d1/core/clock.h"
#include "d1/core/console.h"
#include "d1/core/file.h"
#include "d1/core/log.h"
#include "d1/core/profiler.h"
#include "d1/core/random.h"
#include "d1/gfx/gl_debug.h"
#include "d1/gfx/render_state.h"
#include "d1/gfx/texture.h"
#include "d1/math/mat.h"
#include "d1/math/scalar.h"
#include "d1/math/track.h"
#include "d1/platform/action_map.h"
#include "d1/platform/debug_ui.h"
#include "d1/platform/input.h"
#include "d1/platform/terminal.h"
#include "d1/platform/window.h"
#include "d1/render2d/font.h"
#include "d1/render2d/glyph_atlas.h"
#include "d1/render2d/particles2d.h"
#include "d1/render2d/shape_renderer.h"
#include "d1/render2d/sprite_batch.h"
#include "d1/render2d/text.h"
#include "d1/ui/context.h"

#include <imgui.h>

#include <glad/gl.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <string>
#include <vector>

namespace {

using d1::Vec2;
using d1::Vec4;

// ---------------------------------------------------------------------------
// Four themes, three of them a few assignments from the first.

enum class Skin { Dark, Light, Neon, Chunky, Count };

const char* const skin_names[] = { "dark", "light", "neon", "chunky" };

d1::ui::Theme theme_for(Skin skin) {
    switch (skin) {
        case Skin::Light:
            return d1::ui::light_theme();

        case Skin::Neon: {
            // Three assignments and a fourth for the ring. This is the answer
            // to "can I restyle it with simple functions" - nothing here knows
            // what a button is.
            d1::ui::Theme theme  = d1::ui::dark_theme();
            theme.accent         = { 0.95f, 0.25f, 0.55f, 1.0f };
            theme.accent_hover   = { 1.00f, 0.42f, 0.68f, 1.0f };
            theme.corner_radius  = 16.0f;
            theme.panel_radius   = 20.0f;
            theme.focus_ring     = { 0.35f, 1.00f, 0.85f, 1.0f };
            theme.panel          = { 0.08f, 0.05f, 0.12f, 0.97f };
            theme.panel_border   = { 0.55f, 0.20f, 0.60f, 1.0f };
            return theme;
        }

        case Skin::Chunky: {
            d1::ui::Theme theme  = d1::ui::dark_theme();
            theme.corner_radius  = 0.0f;
            theme.panel_radius   = 0.0f;
            theme.control_height = 44.0f;
            theme.text_size      = 20.0f;
            theme.title_size     = 30.0f;
            theme.padding        = 16.0f;
            theme.spacing        = 9.0f;
            theme.border         = 3.0f;
            theme.accent         = { 0.95f, 0.72f, 0.15f, 1.0f };
            return theme;
        }

        case Skin::Dark:
        case Skin::Count:
            break;
    }
    return d1::ui::dark_theme();
}

// ---------------------------------------------------------------------------

enum class Screen { Playing, Paused, Options, Confirm };

struct Game {
    Screen screen = Screen::Playing;
    Skin   skin   = Skin::Dark;

    // What the options screen actually drives, so the widgets are wired to
    // something rather than being a picture of widgets.
    float master_volume = 0.7f;
    float music_volume  = 0.4f;
    float difficulty    = 1.0f;
    bool  fullscreen    = false;
    bool  vsync         = false;
    bool  show_hud      = true;

    // The pretend game underneath.
    float health  = 0.78f;
    float energy  = 0.45f;
    int   score   = 0;
    float elapsed = 0.0f;

    // Filled in each frame so `stats` reports what happened.
    size_t widgets   = 0;
    size_t tracked   = 0;
    double ui_ms     = 0.0;
    bool   show_boxes = false;
};

struct Commands {
    Game*           game    = nullptr;
    d1::Console*    console = nullptr;
    d1::Window*     window  = nullptr;
    d1::DebugUI*    ui      = nullptr;
    d1::ui::Context* menu   = nullptr;
};

bool parse_switch(const char* text, bool current) {
    const std::string value(text);
    if (value == "on" || value == "1" || value == "true") return true;
    if (value == "off" || value == "0" || value == "false") return false;
    return !current;
}

void cmd_screen(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    if (argc > 1) {
        const std::string which(argv[1]);
        if (which == "playing") c.game->screen = Screen::Playing;
        else if (which == "paused") c.game->screen = Screen::Paused;
        else if (which == "options") c.game->screen = Screen::Options;
        else if (which == "confirm") c.game->screen = Screen::Confirm;
    }
    const char* names[] = { "playing", "paused", "options", "confirm" };
    c.console->print(std::format("screen {}", names[static_cast<int>(c.game->screen)]));
}

void cmd_theme(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    if (argc > 1) {
        for (int i = 0; i < static_cast<int>(Skin::Count); ++i)
            if (std::string(argv[1]) == skin_names[i]) c.game->skin = static_cast<Skin>(i);
    } else {
        c.game->skin = static_cast<Skin>((static_cast<int>(c.game->skin) + 1) %
                                         static_cast<int>(Skin::Count));
    }
    c.menu->set_theme(theme_for(c.game->skin));
    c.console->print(std::format("theme {}", skin_names[static_cast<int>(c.game->skin)]));
}

void cmd_boxes(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    c.game->show_boxes = argc > 1 ? parse_switch(argv[1], c.game->show_boxes)
                                  : !c.game->show_boxes;
    c.menu->set_show_layout(c.game->show_boxes);
    c.console->print(c.game->show_boxes ? "layout boxes on" : "layout boxes off");
}

void cmd_stats(void* user, int, const char* const*) {
    Commands& c = *static_cast<Commands*>(user);
    const char* names[] = { "playing", "paused", "options", "confirm" };
    c.console->print(std::format(
        "{} widgets, {} tracked, ui {:.3f} ms, screen {}, theme {}, focus {}",
        c.game->widgets, c.game->tracked, c.game->ui_ms,
        names[static_cast<int>(c.game->screen)], skin_names[static_cast<int>(c.game->skin)],
        c.menu->focused() != d1::ui::no_id ? "yes" : "none"));
}

void cmd_panel(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    c.ui->set_visible(argc > 1 ? parse_switch(argv[1], c.ui->visible()) : !c.ui->visible());
    c.console->print(c.ui->visible() ? "panel on" : "panel off");
}

void cmd_quit(void* user, int, const char* const*) {
    static_cast<Commands*>(user)->window->request_close();
}

// ---------------------------------------------------------------------------
// A soft blob for the scene behind, drawn in code like step 16's.

constexpr int blob_size = 64;

d1::gfx::Texture2D make_blob() {
    std::vector<std::uint32_t> pixels(static_cast<size_t>(blob_size * blob_size));
    const float                middle = static_cast<float>(blob_size - 1) * 0.5f;

    for (int y = 0; y < blob_size; ++y)
        for (int x = 0; x < blob_size; ++x) {
            const float dx = (static_cast<float>(x) - middle) / middle;
            const float dy = (static_cast<float>(y) - middle) / middle;
            const float a  = std::pow(d1::saturate(1.0f - std::sqrt(dx * dx + dy * dy)), 1.8f);
            const auto alpha = static_cast<std::uint32_t>(d1::saturate(a) * 255.0f + 0.5f);
            pixels[static_cast<size_t>(y * blob_size + x)] = (alpha << 24) | 0x00ffffffu;
        }

    return d1::gfx::Texture2D::from_pixels({ .width      = blob_size,
                                             .height     = blob_size,
                                             .format     = d1::gfx::TextureFormat::RGBA8,
                                             .min_filter = d1::gfx::Filter::Linear,
                                             .mag_filter = d1::gfx::Filter::Linear,
                                             .wrap_s     = d1::gfx::Wrap::ClampToEdge,
                                             .wrap_t     = d1::gfx::Wrap::ClampToEdge },
                                           pixels.data());
}

}  // namespace

int main() {
    d1::Window window({ .title           = "d1 - 17 ui",
                        .width           = 1280,
                        .height          = 720,
                        .vsync           = false,
                        .close_on_escape = false });
    if (!window.ok()) return 1;

    d1::gfx::print_gl_info();
    d1::gfx::enable_debug_output();

    d1::DebugUI debug_ui;
    if (!debug_ui.create(window)) return 1;

    d1::render2d::ShapeRenderer shapes;
    if (!shapes.create()) return 1;

    d1::render2d::SpriteBatch batch;
    if (!batch.create(4096)) return 1;

    d1::render2d::GlyphAtlas atlas;
    if (!atlas.create(1024)) return 1;

    d1::render2d::Font font = d1::render2d::Font::from_file(d1::asset_path("fonts/DroidSans.ttf"));
    if (!font.ok()) {
        d1::log_error("no font, so no interface");
        return 1;
    }

    d1::ui::Context menu;
    if (!menu.create(&shapes, &batch, &atlas, &font)) return 1;

    // The scene behind, so the UI is judged over something live.
    const d1::gfx::Texture2D  blob = make_blob();
    d1::render2d::ParticleEmitter sparks;
    {
        d1::render2d::EmitterSettings settings = d1::render2d::spark_settings();
        settings.texture = &blob;
        settings.rate    = 90.0f;
        sparks.create(settings, 4000, 7);
    }

    d1::Input     input;
    d1::ActionMap actions;
    actions.bind("pause", d1::Key::Escape);
    actions.bind("theme", d1::Key::T);
    actions.bind("boxes", d1::Key::L);
    actions.bind("toggle_debug_ui", d1::Key::F1);
    actions.bind("quit", d1::Key::Q);

    d1::log_info("controls:  ESC pause | TAB focus | ARROWS/DPAD move | ENTER/A activate");
    d1::log_info("           T theme | L layout boxes | F1 developer panel | Q quit");
    d1::log_info("everything but the F1 panel is d1::ui, drawn with our own renderers");

    Game        game;
    Commands    commands;
    d1::Console console;
    commands.game    = &game;
    commands.console = &console;
    commands.window  = &window;
    commands.ui      = &debug_ui;
    commands.menu    = &menu;

    console.add_command("screen", "screen [playing|paused|options|confirm]", &cmd_screen,
                        &commands);
    console.add_command("theme", "theme [dark|light|neon|chunky] - restyle the whole UI",
                        &cmd_theme, &commands);
    console.add_command("boxes", "boxes [on|off] - draw every widget's rectangle", &cmd_boxes,
                        &commands);
    console.add_command("stats", "stats - what the last frame's UI did", &cmd_stats, &commands);
    console.add_command("panel", "panel [on|off] - the ImGui developer panel, same as F1",
                        &cmd_panel, &commands);
    console.add_command("quit", "quit - close the example", &cmd_quit, &commands);
    console.print("'screen options' then 'theme neon' is the point of this step in two commands.");
    console.set_echo_to_log(true);

    d1::TerminalInput terminal;
    terminal.create();

    d1::Profiler   profiler;
    d1::FrameTimer timer;
    std::array<float, 180> frame_ms{};
    int                    frame_cursor = 0;

    debug_ui.set_visible(false);
    menu.set_theme(theme_for(game.skin));

    d1::Random rng(4242);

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

        debug_ui.begin();

        // ---- keys the game owns, which the UI may take away ----
        if (actions.pressed(input, "toggle_debug_ui")) debug_ui.toggle_visible();

        if (!debug_ui.wants_keyboard() && !menu.wants_keyboard()) {
            if (actions.pressed(input, "quit")) window.request_close();
        }
        if (!debug_ui.wants_keyboard()) {
            if (actions.pressed(input, "pause")) {
                game.screen = game.screen == Screen::Playing ? Screen::Paused : Screen::Playing;
                menu.clear_focus();
            }
            if (actions.pressed(input, "theme")) {
                game.skin = static_cast<Skin>((static_cast<int>(game.skin) + 1) %
                                              static_cast<int>(Skin::Count));
                menu.set_theme(theme_for(game.skin));
                d1::log_info("theme {}", skin_names[static_cast<int>(game.skin)]);
            }
            if (actions.pressed(input, "boxes")) {
                game.show_boxes = !game.show_boxes;
                menu.set_show_layout(game.show_boxes);
            }
        }

        // ---- the pretend game ----
        if (game.screen == Screen::Playing) {
            game.elapsed += dt;
            game.health = 0.55f + 0.35f * std::sin(game.elapsed * 0.7f);
            game.energy = 0.5f + 0.4f * std::sin(game.elapsed * 1.3f + 1.0f);
            if (rng.chance(dt * 4.0f)) game.score += rng.range_int(1, 25);
        }

        sparks.set_position({ width * 0.5f, height * 0.75f });
        sparks.settings().rate = game.screen == Screen::Playing ? 90.0f : 20.0f;
        sparks.update(dt);

        glViewport(0, 0, window.width(), window.height());
        d1::gfx::clear({ 0.05f, 0.06f, 0.08f });

        const d1::Mat4 view = d1::ortho_2d(width, height);

        // ---- the scene, drawn before the UI so the UI is over it ----
        {
            D1_PROFILE(profiler, "scene");
            sparks.draw(batch);
            batch.flush(view, sparks.blend());
        }

        // ---- the interface ----
        {
            D1_PROFILE(profiler, "ui");
            const auto started = std::chrono::steady_clock::now();

            menu.begin(input, { width, height }, dt);

            // The HUD: four panels, one in each corner, so a resize shows the
            // anchoring doing its job.
            if (game.show_hud && game.screen == Screen::Playing) {
                menu.begin_panel({ .anchor = d1::ui::Anchor::TopLeft, .margin = { 20.0f, 20.0f },
                                   .size = { 260.0f, 0.0f } });
                menu.label("HEALTH", { .dim = true });
                menu.progress(game.health);
                menu.label("ENERGY", { .dim = true });
                menu.progress(game.energy);
                menu.end_panel();

                menu.begin_panel({ .anchor = d1::ui::Anchor::TopRight, .margin = { 20.0f, 20.0f } });
                menu.label(std::format("SCORE  {}", game.score));
                menu.end_panel();

                menu.begin_panel({ .anchor = d1::ui::Anchor::BottomLeft,
                                   .margin = { 20.0f, 20.0f } });
                menu.label(std::format("{:.0f}:{:02.0f}", std::floor(game.elapsed / 60.0f),
                                       std::fmod(game.elapsed, 60.0f)),
                           { .dim = true });
                menu.end_panel();

                menu.begin_panel({ .anchor = d1::ui::Anchor::BottomRight,
                                   .margin = { 20.0f, 20.0f } });
                menu.label("ESC to pause", { .dim = true });
                menu.end_panel();
            }

            if (game.screen == Screen::Paused) {
                menu.begin_panel({ .anchor = d1::ui::Anchor::Centre, .size = { 360.0f, 0.0f },
                                   .title = "Paused", .dim_behind = true });
                if (menu.button("Resume")) { game.screen = Screen::Playing; menu.clear_focus(); }
                if (menu.button("Options")) { game.screen = Screen::Options; menu.clear_focus(); }
                menu.separator();
                if (menu.button("Quit")) { game.screen = Screen::Confirm; menu.clear_focus(); }
                menu.end_panel();
            }

            if (game.screen == Screen::Options) {
                menu.begin_panel({ .anchor = d1::ui::Anchor::Centre, .size = { 460.0f, 0.0f },
                                   .title = "Options", .dim_behind = true });

                menu.label("AUDIO", { .dim = true });
                menu.slider("Master", game.master_volume, 0.0f, 1.0f);
                menu.slider("Music", game.music_volume, 0.0f, 1.0f);
                menu.separator();

                menu.label("DISPLAY", { .dim = true });
                menu.toggle("Fullscreen", game.fullscreen);
                menu.toggle("VSync", game.vsync);
                menu.toggle("Show HUD", game.show_hud);
                menu.separator();

                menu.label("GAME", { .dim = true });
                menu.slider("Difficulty", game.difficulty, 0.0f, 3.0f);
                // Disabled, to show what one looks like: dimmed, unfocusable,
                // and never answering true.
                menu.toggle("Cheats (needs a save)", game.vsync, { .enabled = false });
                menu.separator();

                menu.begin_row();
                if (menu.button("Back")) { game.screen = Screen::Paused; menu.clear_focus(); }
                menu.spacer();
                if (menu.button("Defaults")) {
                    game.master_volume = 0.7f;
                    game.music_volume  = 0.4f;
                    game.difficulty    = 1.0f;
                }
                menu.end_row();
                menu.end_panel();
            }

            if (game.screen == Screen::Confirm) {
                // A popup layer, which is the case that needs more than one
                // flush: its background must cover the panel's own label.
                menu.begin_panel({ .anchor = d1::ui::Anchor::Centre, .size = { 340.0f, 0.0f },
                                   .title = "Quit?", .dim_behind = true,
                                   .window = d1::ui::Window::Popup });
                menu.label("Any unsaved progress is lost.", { .dim = true });
                menu.begin_row();
                if (menu.button("Cancel")) { game.screen = Screen::Paused; menu.clear_focus(); }
                if (menu.button("Quit")) window.request_close();
                menu.end_row();
                menu.end_panel();
            }

            // Always visible, bottom centre, so the theme switch is findable
            // without reading this file.
            menu.begin_panel({ .anchor = d1::ui::Anchor::BottomRight,
                               .margin = { 20.0f, 20.0f } });
            menu.label(std::format("T: {}   L: boxes   TAB: focus",
                                   skin_names[static_cast<int>(game.skin)]),
                       { .dim = true });
            menu.end_panel();

            menu.end();

            game.widgets = menu.widgets();
            game.tracked = menu.tracked();
            game.ui_ms   = std::chrono::duration<double, std::milli>(
                               std::chrono::steady_clock::now() - started)
                               .count();
        }

        {
            D1_PROFILE(profiler, "ui flush");
            menu.flush(view, window.width(), window.height());
        }

        // ---- the developer panel, which is the one thing here that is ImGui ----
        if (debug_ui.visible()) {
            ImGui::Begin("developer");
            ImGui::Text("this window is Dear ImGui");
            ImGui::Text("everything else is d1::ui");
            ImGui::Separator();
            ImGui::Text("%zu widgets, %zu tracked", game.widgets, game.tracked);
            ImGui::Text("ui build %.3f ms", game.ui_ms);
            ImGui::Text("focus: %s", menu.focused() != d1::ui::no_id ? "on a widget" : "none");
            ImGui::Text("wants mouse: %s, keys: %s", menu.wants_mouse() ? "yes" : "no",
                        menu.wants_keyboard() ? "yes" : "no");
            ImGui::Separator();

            int skin = static_cast<int>(game.skin);
            if (ImGui::Combo("theme", &skin, skin_names, static_cast<int>(Skin::Count))) {
                game.skin = static_cast<Skin>(skin);
                menu.set_theme(theme_for(game.skin));
            }
            if (ImGui::Checkbox("layout boxes", &game.show_boxes))
                menu.set_show_layout(game.show_boxes);

            // The theme is plain data, so a slider can drive it directly.
            d1::ui::Theme& theme = menu.theme();
            ImGui::SliderFloat("corner radius", &theme.corner_radius, 0.0f, 30.0f);
            ImGui::SliderFloat("control height", &theme.control_height, 20.0f, 70.0f);
            ImGui::SliderFloat("padding", &theme.padding, 0.0f, 40.0f);
            ImGui::SliderFloat("spacing", &theme.spacing, 0.0f, 30.0f);
            ImGui::ColorEdit4("accent", &theme.accent.x);

            if (ImGui::BeginTabBar("tabs")) {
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
            debug_ui.end();
        }
        {
            D1_PROFILE(profiler, "swap");
            window.swap();
        }
        profiler.end_frame();
    }

    debug_ui.destroy();
    return 0;
}
