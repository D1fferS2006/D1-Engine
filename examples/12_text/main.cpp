// examples/12_text/main.cpp
//
// Step 12 - text, and the atlas filling up in front of you.
//
// **The panel at the bottom right is the atlas itself.** It is an ordinary
// texture, so it can be drawn as a sprite, and that is the whole point of this
// example: you can watch glyphs land in it. Press R to empty it and the screen
// keeps its text while the atlas refills from nothing, one character at a time,
// as each is asked for again.
//
// **Type.** Whatever you type appears on the bottom line, and any character
// the atlas has not seen before is rasterised and packed the moment it is
// needed. Nothing was declared up front: no character set, no list of sizes.
// Try an accent or some Cyrillic - DroidSans has both - and watch a new glyph
// appear in the atlas the first time it is drawn and never again.
//
// **The size ladder down the middle is one atlas, not seven.** The same word at
// 8, 12, 16, 24, 32, 48 and 64 pixels, all sharing one texture, which is what
// lets every piece of text on this screen be part of the same draw call. Bake
// an atlas per size and that is seven textures and seven batch breaks.
//
// **[ and ] drag the wrap width**, drawn as a white line so the wrap is visible
// rather than implied. A word never gets cut in half: it moves down whole, and
// a word wider than the whole column overflows rather than vanishing.
//
// **A** cycles the alignment of the wrapped paragraph, left, centre, right.
//
// Controls:  type to add text | R empty the atlas | [ ] wrap width
//            A alignment | S bigger/smaller ladder | F1 panel | Esc quit
//
// Driven from the terminal, which is how the numbers below were checked:
//
//     printf 'reset\nstats\ntype Grusse\nstats\nquit\n' | ./12_text

#include "d1/core/clock.h"
#include "d1/core/console.h"
#include "d1/core/file.h"
#include "d1/core/log.h"
#include "d1/core/profiler.h"
#include "d1/gfx/depth.h"
#include "d1/gfx/gl_debug.h"
#include "d1/gfx/render_state.h"
#include "d1/gfx/texture.h"
#include "d1/math/mat.h"
#include "d1/math/scalar.h"
#include "d1/platform/action_map.h"
#include "d1/platform/debug_ui.h"
#include "d1/platform/input.h"
#include "d1/platform/terminal.h"
#include "d1/platform/window.h"
#include "d1/render2d/font.h"
#include "d1/render2d/glyph_atlas.h"
#include "d1/render2d/sprite_batch.h"
#include "d1/render2d/text.h"

#include <imgui.h>

#include <glad/gl.h>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace {

using d1::render2d::Align;
using d1::render2d::TextStyle;

// The paragraph the wrapping demonstration wraps. Long enough to break several
// times at a narrow width, and it contains one deliberately over-long word so
// the overflow case is on screen rather than only in a test.
constexpr const char* paragraph =
    "Wrapping is only worth anything if every line it makes actually fits the width it was "
    "given. A word is moved down whole rather than cut, and one that is wider than the column "
    "itself - incomprehensibilities, say - overflows instead of disappearing.";

constexpr const char* ladder_word = "Hamburgefons";

// The sizes the ladder shows, all out of one atlas.
constexpr std::array<float, 7> ladder_sizes = { 8.0f, 12.0f, 16.0f, 24.0f, 32.0f, 48.0f, 64.0f };

const char* name_of(Align align) {
    switch (align) {
        case Align::Left: return "left";
        case Align::Centre: return "centre";
        default: return "right";
    }
}

struct Tweak {
    float wrap_width  = 420.0f;
    Align align       = Align::Left;
    float ladder_bias = 1.0f;     // multiplies every size in the ladder
    bool  show_atlas  = true;
    std::string typed = "type here - accents and Cyrillic work: \xc3\xa4 \xc3\xb6 \xd0\x96";

    // Read back after each frame, so the panel reports what happened rather
    // than what was asked for.
    size_t draw_calls = 0;
    size_t sprites    = 0;
    size_t glyphs     = 0;
    int    atlas_size = 0;
    int    growths    = 0;
    float  occupancy  = 0.0f;
};

struct Commands {
    Tweak*                     tweak = nullptr;
    d1::Console*               console = nullptr;
    d1::Window*                window  = nullptr;
    d1::DebugUI*               ui      = nullptr;
    d1::render2d::GlyphAtlas*  atlas   = nullptr;
};

bool parse_switch(const char* text, bool current) {
    const std::string value(text);
    if (value == "on" || value == "1" || value == "true") return true;
    if (value == "off" || value == "0" || value == "false") return false;
    return !current;
}

void cmd_wrap(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    if (argc >= 2) {
        c.tweak->wrap_width = d1::clamp(static_cast<float>(std::atof(argv[1])), 40.0f, 1200.0f);
    }
    c.console->print(std::format("wrap width {:.0f} px", c.tweak->wrap_width));
}

void cmd_align(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    if (argc >= 2) {
        const std::string value(argv[1]);
        if (value == "left") c.tweak->align = Align::Left;
        else if (value == "centre" || value == "center") c.tweak->align = Align::Centre;
        else if (value == "right") c.tweak->align = Align::Right;
    }
    c.console->print(std::format("align {}", name_of(c.tweak->align)));
}

void cmd_size(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    if (argc >= 2) {
        c.tweak->ladder_bias = d1::clamp(static_cast<float>(std::atof(argv[1])), 0.25f, 4.0f);
    }
    c.console->print(std::format("ladder x{:.2f} - every size in the ladder, so new sizes mean "
                                 "new glyphs",
                                 c.tweak->ladder_bias));
}

void cmd_type(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    std::string joined;
    for (int i = 1; i < argc; ++i) {
        if (i > 1) joined += ' ';
        joined += argv[i];
    }
    c.tweak->typed = joined;
    c.console->print(std::format("typed \"{}\"", joined));
}

void cmd_reset(void* user, int, const char* const*) {
    Commands& c = *static_cast<Commands*>(user);
    c.atlas->clear();
    c.console->print("atlas emptied - it refills as each glyph is asked for again");
}

void cmd_atlas(void* user, int argc, const char* const* argv) {
    Commands& c        = *static_cast<Commands*>(user);
    c.tweak->show_atlas = argc >= 2 ? parse_switch(argv[1], c.tweak->show_atlas)
                                    : !c.tweak->show_atlas;
    c.console->print(std::format("atlas preview {}", c.tweak->show_atlas ? "shown" : "hidden"));
}

void cmd_stats(void* user, int, const char* const*) {
    Commands& c = *static_cast<Commands*>(user);
    c.console->print(std::format("{} glyphs in a {}x{} atlas ({} growths, {:.0f}% full), "
                                 "{} sprites in {} draw calls",
                                 c.tweak->glyphs, c.tweak->atlas_size, c.tweak->atlas_size,
                                 c.tweak->growths, double(c.tweak->occupancy) * 100.0,
                                 c.tweak->sprites, c.tweak->draw_calls));
}

void cmd_panel(void* user, int argc, const char* const* argv) {
    Commands& c   = *static_cast<Commands*>(user);
    const bool on = argc >= 2 ? parse_switch(argv[1], c.ui->visible()) : !c.ui->visible();
    c.ui->set_visible(on);
    c.console->print(std::format("debug panel {}", on ? "shown" : "hidden"));
}

void cmd_quit(void* user, int, const char* const*) {
    Commands& c = *static_cast<Commands*>(user);
    c.console->print("closing");
    c.window->request_close();
}

}  // namespace

int main() {
    d1::Window window({ .title           = "d1 - 12 text",
                        .width           = 1280,
                        .height          = 720,
                        .vsync           = false,
                        .close_on_escape = false });
    if (!window.ok()) return 1;

    d1::gfx::print_gl_info();
    d1::gfx::enable_debug_output();
    d1::gfx::enable_reversed_z();

    d1::DebugUI ui;
    if (!ui.create(window)) return 1;

    d1::render2d::SpriteBatch batch;
    if (!batch.create()) return 1;

    // 256 to start, so the atlas visibly grows almost immediately rather than
    // beginning big enough that nothing ever happens. A game would start
    // bigger; the default is 256 for exactly this reason.
    d1::render2d::GlyphAtlas atlas;
    if (!atlas.create(256)) return 1;

    d1::render2d::Font font = d1::render2d::Font::from_file(d1::asset_path("fonts/DroidSans.ttf"));
    if (!font.ok()) {
        d1::log_error("no font, nothing to show");
        return 1;
    }

    // One white pixel, for the solid rectangles this example draws: the panel
    // behind the atlas preview, and the line marking the wrap width. It is a
    // second texture, so it costs one extra draw call - which the panel shows.
    const std::uint32_t white_pixel = 0xffffffffu;
    const d1::gfx::Texture2D white  = d1::gfx::Texture2D::from_pixels(
        { .width = 1, .height = 1, .format = d1::gfx::TextureFormat::RGBA8 }, &white_pixel);

    d1::Input     input;
    d1::ActionMap actions;
    actions.bind("wrap_narrower", d1::Key::LeftBracket);
    actions.bind("wrap_wider", d1::Key::RightBracket);
    actions.bind("cycle_align", d1::Key::A);
    actions.bind("reset_atlas", d1::Key::R);
    actions.bind("bigger", d1::Key::S);
    actions.bind("toggle_debug_ui", d1::Key::F1);
    actions.bind("quit", d1::Key::Escape);

    // Typing goes into the bottom line, which is what makes new glyphs arrive
    // while you watch. The engine only reports text when this is on.
    window.set_text_input(true);

    d1::log_info("controls:  type to add text | R empty the atlas | [ ] wrap width");
    d1::log_info("           A alignment | S ladder size | F1 panel | Esc quit");
    d1::log_info("watch the atlas panel, bottom right, as you type");

    Tweak    tweak;
    Commands commands;
    d1::Console console;
    commands.tweak   = &tweak;
    commands.console = &console;
    commands.window  = &window;
    commands.ui      = &ui;
    commands.atlas   = &atlas;

    console.add_command("wrap", "wrap [px] - the wrap width", &cmd_wrap, &commands);
    console.add_command("align", "align [left|centre|right]", &cmd_align, &commands);
    console.add_command("size", "size [x] - scale the ladder, so new sizes need new glyphs",
                        &cmd_size, &commands);
    console.add_command("type", "type <text> - set the bottom line", &cmd_type, &commands);
    console.add_command("reset", "reset - empty the atlas and let it refill", &cmd_reset,
                        &commands);
    console.add_command("atlas", "atlas [on|off] - the atlas preview", &cmd_atlas, &commands);
    console.add_command("stats", "stats - glyphs, atlas size, growths, draw calls", &cmd_stats,
                        &commands);
    console.add_command("panel", "panel [on|off] - the debug panel, same as F1", &cmd_panel,
                        &commands);
    console.add_command("quit", "quit - close the example", &cmd_quit, &commands);
    console.print("'reset' then 'stats' shows the atlas refilling from nothing.");
    console.set_echo_to_log(true);

    d1::TerminalInput terminal;
    terminal.create();

    d1::Profiler   profiler;
    d1::FrameTimer timer;
    std::array<float, 180> frame_ms{};
    int                    frame_cursor = 0;

    // Reused every frame, so drawing text allocates nothing after the first.
    std::vector<d1::render2d::PlacedGlyph> scratch;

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
            // Typed characters land in the line at the bottom. This is the
            // path that makes a never-before-seen glyph get rasterised.
            const std::string_view text = input.text();
            if (!text.empty()) tweak.typed += text;
            if (input.pressed(d1::Key::Backspace) && !tweak.typed.empty()) {
                // Back off whole UTF-8 characters, not bytes, or deleting an
                // accent leaves half of it behind and the line stops decoding.
                size_t cut = tweak.typed.size() - 1;
                while (cut > 0 && (static_cast<unsigned char>(tweak.typed[cut]) & 0xc0) == 0x80) {
                    --cut;
                }
                tweak.typed.resize(cut);
            }

            if (input.down(d1::Key::LeftBracket)) tweak.wrap_width -= 240.0f * dt;
            if (input.down(d1::Key::RightBracket)) tweak.wrap_width += 240.0f * dt;
            tweak.wrap_width = d1::clamp(tweak.wrap_width, 40.0f, width - 380.0f);

            if (actions.pressed(input, "cycle_align")) {
                tweak.align = tweak.align == Align::Left    ? Align::Centre
                            : tweak.align == Align::Centre  ? Align::Right
                                                            : Align::Left;
                d1::log_info("align {}", name_of(tweak.align));
            }
            if (actions.pressed(input, "reset_atlas")) {
                atlas.clear();
                d1::log_info("atlas emptied - watch it refill");
            }
            if (actions.pressed(input, "bigger")) {
                tweak.ladder_bias = tweak.ladder_bias >= 1.9f ? 0.5f : tweak.ladder_bias + 0.5f;
                d1::log_info("ladder x{:.2f} - new sizes mean new glyphs", tweak.ladder_bias);
            }
        }

        glViewport(0, 0, window.width(), window.height());
        d1::gfx::clear({ 0.07f, 0.075f, 0.09f });

        // ---- a helper for the solid rectangles ----
        const auto rectangle = [&](d1::Vec2 top_left, d1::Vec2 size, d1::Vec4 colour, int layer) {
            batch.draw({ .texture = &white,
                         .centre  = { top_left.x + size.x * 0.5f, top_left.y + size.y * 0.5f },
                         .size    = size,
                         .colour  = colour,
                         .layer   = layer });
        };

        // ---- the wrapped paragraph, and the line it wraps at ----
        {
            D1_PROFILE(profiler, "paragraph");

            TextStyle heading{ .font = &font, .pixel_height = 22.0f,
                               .colour = { 0.95f, 0.85f, 0.45f, 1.0f }, .layer = 2 };
            d1::render2d::draw_text(batch, atlas, heading, { 32.0f, 24.0f },
                                    "wrapping, alignment, kerning", scratch);

            TextStyle body{ .font = &font, .pixel_height = 17.0f,
                            .colour = { 0.88f, 0.9f, 0.94f, 1.0f }, .layer = 2 };
            body.wrap_width   = tweak.wrap_width;
            body.align        = tweak.align;
            body.line_spacing = 1.35f;

            const d1::Vec2    origin{ 32.0f, 70.0f };
            const auto metrics = d1::render2d::draw_text(batch, atlas, body, origin, paragraph,
                                                         scratch);

            // The wrap width, as a line rather than a number - "the text did
            // not reach the edge" and "the text is broken" look identical
            // otherwise. Same reasoning as the deadzone box in 07_camera_modes.
            rectangle({ origin.x + tweak.wrap_width, origin.y - 6.0f },
                      { 1.0f, metrics.height + 12.0f }, { 1.0f, 1.0f, 1.0f, 0.35f }, 1);

            // And the block the metrics claim, so a wrong measurement is
            // visible as a box that does not fit its own text.
            rectangle({ origin.x - 6.0f, origin.y - 6.0f },
                      { metrics.width + 12.0f, metrics.height + 12.0f },
                      { 0.16f, 0.2f, 0.28f, 0.55f }, 0);

            TextStyle caption{ .font = &font, .pixel_height = 13.0f,
                               .colour = { 0.55f, 0.6f, 0.68f, 1.0f }, .layer = 2 };
            d1::render2d::draw_text(
                batch, atlas, caption, { origin.x, origin.y + metrics.height + 14.0f },
                std::format("{} lines, {:.0f} x {:.0f} px, wrap {:.0f}, align {}", metrics.lines,
                            double(metrics.width), double(metrics.height),
                            double(tweak.wrap_width), name_of(tweak.align)),
                scratch);
        }

        // ---- the size ladder: one atlas, seven sizes ----
        {
            D1_PROFILE(profiler, "ladder");
            float y = 330.0f;
            for (const float base : ladder_sizes) {
                const float pixels = base * tweak.ladder_bias;
                TextStyle   style{ .font = &font, .pixel_height = pixels,
                                   .colour = { 0.8f, 0.92f, 1.0f, 1.0f }, .layer = 2 };
                const auto  metrics = d1::render2d::draw_text(batch, atlas, style, { 32.0f, y },
                                                              ladder_word, scratch);

                TextStyle label{ .font = &font, .pixel_height = 12.0f,
                                 .colour = { 0.5f, 0.55f, 0.62f, 1.0f }, .layer = 2 };
                d1::render2d::draw_text(batch, atlas, label,
                                        { 32.0f + metrics.width + 12.0f,
                                          y + metrics.first_baseline - 9.0f },
                                        std::format("{:.0f} px", double(pixels)), scratch);

                y += metrics.height + 6.0f;
            }
        }

        // ---- what you typed ----
        {
            D1_PROFILE(profiler, "typed");
            TextStyle style{ .font = &font, .pixel_height = 26.0f,
                             .colour = { 0.6f, 1.0f, 0.75f, 1.0f }, .layer = 2 };
            const float y = height - 54.0f;
            rectangle({ 24.0f, y - 10.0f }, { width - 48.0f, 46.0f },
                      { 0.1f, 0.14f, 0.12f, 0.7f }, 1);
            d1::render2d::draw_text(batch, atlas, style, { 32.0f, y }, tweak.typed, scratch);
        }

        // ---- the atlas, drawn as what it is ----
        if (tweak.show_atlas) {
            D1_PROFILE(profiler, "atlas preview");

            const float side  = 300.0f;
            const d1::Vec2 at{ width - side - 32.0f, 330.0f };

            // A dark panel behind it, because the atlas is coverage on
            // transparency and would otherwise be white text on the scene.
            rectangle({ at.x - 8.0f, at.y - 8.0f }, { side + 16.0f, side + 16.0f },
                      { 0.02f, 0.03f, 0.05f, 0.92f }, 3);

            batch.draw({ .texture = atlas.texture(),
                         .centre  = { at.x + side * 0.5f, at.y + side * 0.5f },
                         .size    = { side, side },
                         .colour  = { 0.75f, 0.95f, 1.0f, 1.0f },
                         .layer   = 4 });

            TextStyle label{ .font = &font, .pixel_height = 14.0f,
                             .colour = { 0.6f, 0.7f, 0.8f, 1.0f }, .layer = 5 };
            d1::render2d::draw_text(
                batch, atlas, label, { at.x, at.y - 30.0f },
                std::format("the atlas itself: {}x{}, {} glyphs, {} growths",
                            atlas.size(), atlas.size(), atlas.glyph_count(), atlas.growths()),
                scratch);
        }

        {
            D1_PROFILE(profiler, "flush");
            batch.flush(d1::ortho_2d(width, height));
        }

        tweak.draw_calls = batch.last_draw_calls();
        tweak.sprites    = batch.last_sprites();
        tweak.glyphs     = atlas.glyph_count();
        tweak.atlas_size = atlas.size();
        tweak.growths    = atlas.growths();
        tweak.occupancy  = atlas.occupancy();

        if (ui.visible()) {
            ImGui::SetNextWindowSize(ImVec2(520, 440), ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowPos(ImVec2(16, 16), ImGuiCond_FirstUseEver);
            ImGui::Begin("d1 debug");
            if (ImGui::BeginTabBar("##tabs")) {
                if (ImGui::BeginTabItem("Text")) {
                    ImGui::Text("%.0f fps   %.2f ms", timer.fps(),
                                static_cast<double>(dt) * 1000.0);
                    ImGui::PlotLines("##frametime", frame_ms.data(),
                                     static_cast<int>(frame_ms.size()), frame_cursor,
                                     "frame time (ms)", 0.0f, 25.0f, ImVec2(0, 60));

                    ImGui::SeparatorText("the atlas");
                    ImGui::Text("size        %d x %d", tweak.atlas_size, tweak.atlas_size);
                    ImGui::Text("glyphs      %zu", tweak.glyphs);
                    ImGui::Text("growths     %d", tweak.growths);
                    ImGui::Text("occupancy   %.0f%%", double(tweak.occupancy) * 100.0);
                    if (ImGui::Button("empty it (R)")) atlas.clear();

                    ImGui::SeparatorText("what it cost to draw");
                    ImGui::Text("sprites     %zu", tweak.sprites);
                    ImGui::Text("draw calls  %zu", tweak.draw_calls);
                    ImGui::TextDisabled("all the text is one call; the solid rectangles");
                    ImGui::TextDisabled("are a second texture and so a second call");

                    ImGui::SeparatorText("layout");
                    ImGui::SliderFloat("wrap width", &tweak.wrap_width, 40.0f, width - 380.0f,
                                       "%.0f px");
                    ImGui::SliderFloat("ladder size", &tweak.ladder_bias, 0.25f, 4.0f, "x%.2f");
                    ImGui::Checkbox("show the atlas", &tweak.show_atlas);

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
