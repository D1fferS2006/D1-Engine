// examples/14_animation/main.cpp
//
// Step 14 - tweens, timelines and sprite animation, which are three different
// answers to "make this happen over time".
//
// **Top: what a curve is worth.** Nine dots travel the same distance in the
// same time, each on a different easing curve, and the only difference between
// them is one enum. Press **Space** and watch them leave together and arrive
// apart. This is the highest ratio of "how a game feels" to "lines of code"
// anywhere in the engine, and it is worth seeing side by side once.
//
// **Middle: a timeline.** A panel slides in, a title fades behind it, three
// buttons stagger, and a flash fires at the exact moment the panel lands. That
// is four tweens and a callback on one clock, which is what a `Timeline` is
// for - the hard part of a menu appearing is never the motion, it is the word
// "then". **F** skips it, which is a `finish()`: every track lands on its final
// value and the callback that had not fired still does, because half a menu is
// worse than no animation.
//
// **Bottom: a sprite sheet.** Sixteen procedurally drawn cells, three clips,
// and a frame event that counts every time the hand passes the top. **L**
// cycles Once, Repeat and PingPong; watch the frame number in the panel bounce
// rather than wrap on the third one. **[** and **]** change the frame rate
// without changing anything else, which is what `fps` being data rather than
// code means.
//
// The three are deliberately not one system. A tween moves a number, a timeline
// arranges several of them in time, and an animator picks a picture - and
// nothing in the engine makes you use all three to get one of them.
//
// Controls:  Space replay | F skip the timeline | 1 2 3 clip | L loop mode
//            P pause | [ ] frame rate | F1 panel | Esc quit
//
// The console works here and in the terminal you launched from:
//
//     printf 'stats\nloop pingpong\nstats\nquit\n' | ./14_animation

#include "d1/anim/animator2d.h"
#include "d1/anim/timeline.h"
#include "d1/anim/tween.h"
#include "d1/core/clock.h"
#include "d1/core/console.h"
#include "d1/core/file.h"
#include "d1/core/log.h"
#include "d1/core/profiler.h"
#include "d1/gfx/gl_debug.h"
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
#include "d1/render2d/shape_renderer.h"
#include "d1/render2d/sprite_batch.h"
#include "d1/render2d/text.h"
#include "d1/render2d/texture_atlas.h"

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

using d1::Easing;
using d1::Vec2;
using d1::Vec4;
using d1::anim::Loop;

constexpr int cell    = 32;   // one sprite-sheet frame, in pixels
constexpr int columns = 4;
constexpr int sheet   = cell * columns;

// The nine curves the top row races. Every family's ease-out, plus linear to
// measure them against, because "slow at the end" means nothing until you have
// seen the thing that is not.
struct Curve { Easing easing; const char* name; };
const Curve curves[] = {
    { Easing::Linear,     "Linear" },
    { Easing::OutQuad,    "OutQuad" },
    { Easing::OutCubic,   "OutCubic" },
    { Easing::OutQuint,   "OutQuint" },
    { Easing::OutSine,    "OutSine" },
    { Easing::OutExpo,    "OutExpo" },
    { Easing::OutBack,    "OutBack" },
    { Easing::OutElastic, "OutElastic" },
    { Easing::OutBounce,  "OutBounce" },
};
constexpr int curve_count = int(sizeof(curves) / sizeof(curves[0]));

const char* name_of(Loop loop) {
    switch (loop) {
        case Loop::Once: return "Once";
        case Loop::Repeat: return "Repeat";
        case Loop::PingPong: return "PingPong";
    }
    return "?";
}

// A sprite sheet, drawn in code so the example needs no art. Sixteen 32x32
// cells in a 4x4 grid:
//
//   0-7   a hand sweeping round a dial, which loops
//   8-11  a burst that grows and fades, which plays once
//   12-15 a colour ramp, which is clearest as a ping-pong
std::vector<std::uint32_t> draw_sheet() {
    std::vector<std::uint32_t> pixels(size_t(sheet) * sheet, 0u);

    const auto put = [&](int frame, int x, int y, std::uint32_t colour) {
        if (x < 0 || y < 0 || x >= cell || y >= cell) return;
        const int ox = (frame % columns) * cell;
        const int oy = (frame / columns) * cell;
        pixels[size_t(oy + y) * sheet + size_t(ox + x)] = colour;
    };
    const auto rgba = [](int r, int g, int b, int a) {
        return std::uint32_t(r) | std::uint32_t(g) << 8 | std::uint32_t(b) << 16
             | std::uint32_t(a) << 24;
    };
    const auto disc = [&](int frame, float cx, float cy, float radius, std::uint32_t colour) {
        for (int y = 0; y < cell; ++y) {
            for (int x = 0; x < cell; ++x) {
                const float dx = float(x) + 0.5f - cx;
                const float dy = float(y) + 0.5f - cy;
                if (dx * dx + dy * dy <= radius * radius) put(frame, x, y, colour);
            }
        }
    };

    const float middle = float(cell) * 0.5f;

    // 0-7: the dial. A ring, and a hand pointing somewhere different each frame.
    for (int f = 0; f < 8; ++f) {
        for (int y = 0; y < cell; ++y) {
            for (int x = 0; x < cell; ++x) {
                const float dx = float(x) + 0.5f - middle;
                const float dy = float(y) + 0.5f - middle;
                const float r  = std::sqrt(dx * dx + dy * dy);
                if (r > 12.0f && r < 14.0f) put(f, x, y, rgba(60, 80, 110, 255));
            }
        }
        const float angle = 6.28318530718f * float(f) / 8.0f - 1.5707963f;
        for (float t = 0.0f; t < 11.0f; t += 0.25f) {
            const int x = int(middle + std::cos(angle) * t);
            const int y = int(middle + std::sin(angle) * t);
            // Three pixels wide, so the hand is visible at 1:1 as well as
            // magnified.
            put(f, x, y, rgba(120, 220, 255, 255));
            put(f, x + 1, y, rgba(120, 220, 255, 255));
            put(f, x, y + 1, rgba(120, 220, 255, 255));
        }
        disc(f, middle, middle, 2.5f, rgba(255, 255, 255, 255));
    }

    // 8-11: a burst that grows and fades. Plays once and stops.
    for (int f = 8; f < 12; ++f) {
        const float step  = float(f - 8);
        const int   alpha = int(255.0f - step * 55.0f);
        disc(f, middle, middle, 4.0f + step * 3.5f, rgba(255, 190, 90, alpha));
        disc(f, middle, middle, 2.0f + step * 2.0f, rgba(255, 240, 200, alpha));
    }

    // 12-15: a ramp, which makes a ping-pong obvious — it goes up and comes
    // back down rather than snapping.
    for (int f = 12; f < 16; ++f) {
        const float step   = float(f - 12) / 3.0f;
        const int   height = int(6.0f + step * 20.0f);
        for (int y = cell - height; y < cell - 3; ++y) {
            for (int x = 6; x < cell - 6; ++x) {
                put(f, x, y, rgba(int(90 + step * 150.0f), 220, int(200 - step * 90.0f), 255));
            }
        }
    }

    return pixels;
}

struct Tweak {
    int   clip_index = 0;
    Loop  loop       = Loop::Repeat;
    float fps        = 8.0f;
    bool  paused     = false;

    int    footsteps  = 0;
    int    flashes    = 0;
    float  flash_left = 0.0f;
    size_t shapes     = 0;
    size_t draw_calls = 0;
};

struct Commands {
    Tweak*                  tweak     = nullptr;
    d1::Console*            console   = nullptr;
    d1::Window*             window    = nullptr;
    d1::DebugUI*            ui        = nullptr;
    d1::anim::Animator2D*   animator  = nullptr;
    d1::anim::Timeline*     timeline  = nullptr;
    bool*                   replay    = nullptr;
};

bool parse_switch(const char* text, bool current) {
    const std::string value(text);
    if (value == "on" || value == "1" || value == "true") return true;
    if (value == "off" || value == "0" || value == "false") return false;
    return !current;
}

const char* clip_names[] = { "dial", "burst", "ramp" };

void apply_clip(Tweak& tweak, d1::anim::Animator2D& animator) {
    const char* name = clip_names[tweak.clip_index];
    const d1::anim::Clip* existing = animator.clip(name);
    if (existing == nullptr) return;

    d1::anim::Clip updated = *existing;
    updated.fps  = tweak.fps;
    updated.loop = tweak.loop;
    animator.add_clip(name, updated);
    animator.play(name);
    animator.restart();
}

void cmd_replay(void* user, int, const char* const*) {
    Commands& c = *static_cast<Commands*>(user);
    *c.replay = true;
    c.console->print("replaying the timeline");
}

void cmd_finish(void* user, int, const char* const*) {
    Commands& c = *static_cast<Commands*>(user);
    c.timeline->finish();
    c.console->print("skipped to the end - every track landed, every callback fired");
}

void cmd_clip(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    if (argc > 1) {
        for (int i = 0; i < 3; ++i) {
            if (std::string(argv[1]) == clip_names[i]) c.tweak->clip_index = i;
        }
        apply_clip(*c.tweak, *c.animator);
    }
    c.console->print(std::format("clip {}", clip_names[c.tweak->clip_index]));
}

void cmd_loop(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    if (argc > 1) {
        const std::string value(argv[1]);
        if (value == "once") c.tweak->loop = Loop::Once;
        else if (value == "repeat") c.tweak->loop = Loop::Repeat;
        else if (value == "pingpong") c.tweak->loop = Loop::PingPong;
        apply_clip(*c.tweak, *c.animator);
    }
    c.console->print(std::format("loop {}", name_of(c.tweak->loop)));
}

void cmd_fps(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    if (argc > 1) {
        c.tweak->fps = d1::clamp(float(std::atof(argv[1])), 0.0f, 60.0f);
        apply_clip(*c.tweak, *c.animator);
    }
    c.console->print(std::format("{:.1f} frames a second", double(c.tweak->fps)));
}

void cmd_pause(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    c.tweak->paused = argc > 1 ? parse_switch(argv[1], c.tweak->paused) : !c.tweak->paused;
    c.animator->set_paused(c.tweak->paused);
    c.console->print(c.tweak->paused ? "paused" : "running");
}

void cmd_stats(void* user, int, const char* const*) {
    Commands& c = *static_cast<Commands*>(user);
    c.console->print(std::format(
        "clip {} ({}) at {:.1f} fps, frame {} of the sheet (local {}){}; "
        "{} footsteps, {} flashes; timeline {:.2f}/{:.2f}s{}",
        clip_names[c.tweak->clip_index], name_of(c.tweak->loop), double(c.tweak->fps),
        c.animator->frame(), c.animator->local_frame(),
        c.animator->finished() ? ", finished" : "", c.tweak->footsteps, c.tweak->flashes,
        double(c.timeline->time()), double(c.timeline->duration()),
        c.timeline->done() ? ", done" : ""));
}

void cmd_panel(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    c.ui->set_visible(argc > 1 ? parse_switch(argv[1], c.ui->visible()) : !c.ui->visible());
    c.console->print(c.ui->visible() ? "panel on" : "panel off");
}

void cmd_quit(void* user, int, const char* const*) {
    static_cast<Commands*>(user)->window->request_close();
}

}  // namespace

int main() {
    d1::Window window({ .title           = "d1 - 14 animation",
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

    d1::render2d::SpriteBatch batch;
    if (!batch.create()) return 1;

    d1::render2d::GlyphAtlas glyphs;
    if (!glyphs.create(512)) return 1;

    d1::render2d::Font font = d1::render2d::Font::from_file(d1::asset_path("fonts/DroidSans.ttf"));
    if (!font.ok()) {
        d1::log_error("no font, so no labels");
        return 1;
    }

    const std::vector<std::uint32_t> sheet_pixels = draw_sheet();
    const d1::gfx::Texture2D         sheet_texture = d1::gfx::Texture2D::from_pixels(
        { .width = sheet, .height = sheet, .format = d1::gfx::TextureFormat::RGBA8,
          .min_filter = d1::gfx::Filter::Nearest, .mag_filter = d1::gfx::Filter::Nearest },
        sheet_pixels.data());
    const d1::render2d::TextureAtlas atlas =
        d1::render2d::TextureAtlas::from_grid(sheet_texture, cell, cell);

    // ---- the animator ----
    d1::anim::Animator2D animator;
    animator.add_clip("dial", { .first_frame = 0, .frame_count = 8, .fps = 8.0f,
                                .loop = Loop::Repeat });
    animator.add_clip("burst", { .first_frame = 8, .frame_count = 4, .fps = 8.0f,
                                 .loop = Loop::Repeat });
    animator.add_clip("ramp", { .first_frame = 12, .frame_count = 4, .fps = 8.0f,
                                .loop = Loop::Repeat });

    Tweak tweak;
    // The event is on the clip, not on the animator, so it survives switching
    // away and back — and fires for the dial's frame 0 only, never for the
    // burst's.
    animator.on_frame("dial", 0, [&] { ++tweak.footsteps; });
    animator.play("dial");

    // ---- the racing tweens ----
    std::array<d1::anim::Tween<float>, curve_count> racers{};
    const auto start_race = [&] {
        for (int i = 0; i < curve_count; ++i) {
            racers[size_t(i)] = { .from = 0.0f, .to = 1.0f, .duration = 1.4f,
                                  .curve = curves[i].easing };
        }
    };
    start_race();

    // ---- the timeline ----
    float panel_x     = 0.0f;
    float title_alpha = 0.0f;
    std::array<float, 3> button_x{};
    d1::anim::Timeline intro;

    const auto build_intro = [&] {
        intro.clear();
        // The panel arrives, overshooting slightly, which is what OutBack is for.
        intro.append(0.45f, Easing::OutBack, [&](float t) { panel_x = d1::lerp(-340.0f, 0.0f, t); });
        // ...and the moment it lands, a flash. This is the callback that a
        // sequence of tweens cannot express on its own.
        intro.then([&] { ++tweak.flashes; tweak.flash_left = 0.25f; });
        // The title fades in behind it.
        intro.append(0.3f, Easing::OutCubic, [&](float t) { title_alpha = t; });
        // And three buttons, staggered, each starting before the last finishes —
        // which is `add` at an absolute time rather than `append`.
        const float buttons_at = intro.duration();
        for (int i = 0; i < 3; ++i) {
            intro.add(buttons_at + float(i) * 0.08f, 0.35f, Easing::OutBack, [&, i](float t) {
                button_x[size_t(i)] = d1::lerp(-200.0f, 0.0f, t);
            });
        }
    };
    build_intro();

    bool replay_requested = false;

    d1::Input     input;
    d1::ActionMap actions;
    actions.bind("replay", d1::Key::Space);
    actions.bind("skip", d1::Key::F);
    actions.bind("loop_mode", d1::Key::L);
    actions.bind("pause", d1::Key::P);
    actions.bind("slower", d1::Key::LeftBracket);
    actions.bind("faster", d1::Key::RightBracket);
    actions.bind("toggle_debug_ui", d1::Key::F1);
    actions.bind("quit", d1::Key::Escape);

    d1::log_info("controls:  Space replay | F skip the timeline | 1 2 3 clip | L loop mode");
    d1::log_info("           P pause | [ ] frame rate | F1 panel | Esc quit");
    d1::log_info("press Space: nine dots leave together and arrive apart");

    Commands    commands;
    d1::Console console;
    commands.tweak    = &tweak;
    commands.console  = &console;
    commands.window   = &window;
    commands.ui       = &ui;
    commands.animator = &animator;
    commands.timeline = &intro;
    commands.replay   = &replay_requested;

    console.add_command("replay", "replay - run the tweens and the timeline again", &cmd_replay,
                        &commands);
    console.add_command("finish", "finish - skip the timeline to its end", &cmd_finish, &commands);
    console.add_command("clip", "clip [dial|burst|ramp]", &cmd_clip, &commands);
    console.add_command("loop", "loop [once|repeat|pingpong]", &cmd_loop, &commands);
    console.add_command("fps", "fps [n] - the sheet's frame rate", &cmd_fps, &commands);
    console.add_command("pause", "pause [on|off]", &cmd_pause, &commands);
    console.add_command("stats", "stats - clip, frame, events and timeline position", &cmd_stats,
                        &commands);
    console.add_command("panel", "panel [on|off] - the debug panel, same as F1", &cmd_panel,
                        &commands);
    console.add_command("quit", "quit - close the example", &cmd_quit, &commands);
    console.print("'loop pingpong' then 'stats' a few times shows the frame bouncing.");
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
            if (actions.pressed(input, "replay")) replay_requested = true;
            if (actions.pressed(input, "skip")) intro.finish();
            if (actions.pressed(input, "pause")) {
                tweak.paused = !tweak.paused;
                animator.set_paused(tweak.paused);
            }
            if (actions.pressed(input, "loop_mode")) {
                tweak.loop = tweak.loop == Loop::Once     ? Loop::Repeat
                           : tweak.loop == Loop::Repeat   ? Loop::PingPong
                                                          : Loop::Once;
                apply_clip(tweak, animator);
                d1::log_info("loop {}", name_of(tweak.loop));
            }
            if (input.pressed(d1::Key::Num1)) { tweak.clip_index = 0; apply_clip(tweak, animator); }
            if (input.pressed(d1::Key::Num2)) { tweak.clip_index = 1; apply_clip(tweak, animator); }
            if (input.pressed(d1::Key::Num3)) { tweak.clip_index = 2; apply_clip(tweak, animator); }
            if (actions.pressed(input, "slower")) {
                tweak.fps = std::max(0.0f, tweak.fps - 1.0f);
                apply_clip(tweak, animator);
            }
            if (actions.pressed(input, "faster")) {
                tweak.fps = std::min(60.0f, tweak.fps + 1.0f);
                apply_clip(tweak, animator);
            }
        }

        if (replay_requested) {
            replay_requested = false;
            start_race();
            intro.restart();
            panel_x     = -340.0f;
            title_alpha = 0.0f;
            button_x.fill(-200.0f);
        }

        {
            D1_PROFILE(profiler, "advance");
            for (auto& racer : racers) racer.update(dt);
            intro.update(dt);
            animator.update(dt);
            tweak.flash_left = std::max(0.0f, tweak.flash_left - dt);
        }

        glViewport(0, 0, window.width(), window.height());
        d1::gfx::clear({ 0.07f, 0.075f, 0.09f });

        const Vec4 ink{ 0.82f, 0.88f, 0.95f, 1.0f };
        const Vec4 dim{ 0.45f, 0.5f, 0.58f, 1.0f };

        // ---------------------------------------------- the curves, racing
        {
            D1_PROFILE(profiler, "curves");
            const float left  = 200.0f;
            const float right = width - 90.0f;

            for (int i = 0; i < curve_count; ++i) {
                const float y = 74.0f + float(i) * 26.0f;
                // The track, so "it has not started" and "it has finished" are
                // different pictures rather than the same empty row.
                shapes.line({ left, y }, { right, y }, 2.0f,
                            { .colour = { 0.16f, 0.19f, 0.24f, 1.0f }, .layer = 0 });
                shapes.circle({ right, y }, 4.0f, { .colour = { 0.25f, 0.3f, 0.38f, 1.0f },
                                                    .layer = 0 });

                const float t = racers[size_t(i)].value();
                // OutBack and OutElastic leave 0..1 in the middle on purpose,
                // which is exactly what makes them read as alive — so the dot
                // is allowed past the end of its track.
                const float x = d1::lerp(left, right, t);
                shapes.circle({ x, y }, 8.0f,
                              { .colour = { 0.45f, 0.78f, 1.0f, 1.0f }, .layer = 2 });
            }
        }

        // ------------------------------------------------- the timeline
        {
            D1_PROFILE(profiler, "timeline");
            const float base_y = 330.0f;

            shapes.rect({ 190.0f + panel_x, base_y + 60.0f }, { 300.0f, 150.0f },
                        { .colour = { 0.13f, 0.16f, 0.22f, 0.95f }, .layer = 1 }, 12.0f);

            for (int i = 0; i < 3; ++i) {
                shapes.rect({ 190.0f + panel_x + button_x[size_t(i)], base_y + 52.0f + float(i) * 32.0f },
                            { 210.0f, 24.0f },
                            { .colour = { 0.25f, 0.42f, 0.62f, 1.0f }, .layer = 2 }, 6.0f);
            }

            if (tweak.flash_left > 0.0f) {
                const float strength = tweak.flash_left / 0.25f;
                shapes.circle({ 190.0f, base_y + 60.0f }, 40.0f + (1.0f - strength) * 120.0f,
                              { .colour = { 1.0f, 0.95f, 0.7f, strength * 0.5f }, .layer = 3,
                                .stroke = 4.0f });
            }
        }

        // ------------------------------------------------- the sprite sheet
        {
            D1_PROFILE(profiler, "sheet");
            const float sheet_y = 608.0f;

            // The whole sheet, so you can see which cell is being picked.
            const float preview = 160.0f;
            const Vec2  at{ width - preview - 60.0f, sheet_y - 70.0f };
            shapes.rect({ at.x + preview * 0.5f, at.y + preview * 0.5f },
                        { preview + 16.0f, preview + 16.0f },
                        { .colour = { 0.02f, 0.03f, 0.05f, 0.9f }, .layer = 0 }, 6.0f);
            batch.draw({ .texture = &sheet_texture,
                         .centre  = { at.x + preview * 0.5f, at.y + preview * 0.5f },
                         .size    = { preview, preview },
                         .layer   = 1 });

            // A box round the cell currently on screen.
            const int f  = animator.frame();
            const float step = preview / float(columns);
            shapes.rect({ at.x + (float(f % columns) + 0.5f) * step,
                          at.y + (float(f / columns) + 0.5f) * step },
                        { step, step },
                        { .colour = { 1.0f, 0.85f, 0.4f, 1.0f }, .layer = 2, .stroke = 2.0f });

            // And the frame itself, big.
            batch.draw({ .texture = &sheet_texture,
                         .centre  = { 150.0f, sheet_y },
                         .size    = { 128.0f, 128.0f },
                         .uv_rect = atlas.uv(f),
                         .layer   = 1 });
        }

        {
            D1_PROFILE(profiler, "shape flush");
            shapes.flush(d1::ortho_2d(width, height), window.width(), window.height());
        }
        tweak.shapes     = shapes.last_shapes();
        tweak.draw_calls = shapes.last_draw_calls();

        // ------------------------------------------------------- the labels
        {
            D1_PROFILE(profiler, "labels");
            using d1::render2d::TextStyle;
            const auto label = [&](Vec2 pos, const std::string& text, float size = 14.0f,
                                   Vec4 colour = { 0.62f, 0.68f, 0.76f, 1.0f }) {
                TextStyle style{ .font = &font, .pixel_height = size, .colour = colour,
                                 .layer = 5 };
                d1::render2d::draw_text(batch, glyphs, style, pos, text, glyph_scratch);
            };

            label({ 32.0f, 24.0f }, "one enum apart: nine curves, the same distance, the same time",
                  20.0f, { 0.95f, 0.85f, 0.45f, 1.0f });

            for (int i = 0; i < curve_count; ++i) {
                label({ 32.0f, 66.0f + float(i) * 26.0f }, curves[i].name, 14.0f,
                      racers[size_t(i)].done() ? dim : ink);
            }

            label({ 32.0f, 310.0f }, "a timeline: slide, then flash, then fade, then stagger",
                  17.0f, { 0.95f, 0.85f, 0.45f, 1.0f });

            // The title the timeline fades in, drawn at whatever alpha it has
            // reached — this is the tween's value doing the work, not a switch.
            label({ 190.0f + panel_x - 130.0f, 352.0f }, "MENU", 26.0f,
                  { 1.0f, 1.0f, 1.0f, title_alpha });

            label({ 32.0f, 470.0f },
                  std::format("clip \"{}\" ({}) at {:.0f} fps - sheet frame {}, local {}{}",
                              clip_names[tweak.clip_index], name_of(tweak.loop),
                              double(tweak.fps), animator.frame(), animator.local_frame(),
                              animator.finished() ? "  [finished]" : ""),
                  17.0f, { 0.95f, 0.85f, 0.45f, 1.0f });

            label({ 32.0f, 496.0f },
                  std::format("frame event on the dial's frame 0 has fired {} times", tweak.footsteps));

            label({ 32.0f, height - 40.0f },
                  "Space replay   F skip the timeline   1 2 3 clip   L loop   P pause   [ ] fps",
                  15.0f, { 0.8f, 0.86f, 0.94f, 1.0f });
        }

        {
            D1_PROFILE(profiler, "text flush");
            batch.flush(d1::ortho_2d(width, height));
        }

        if (ui.visible()) {
            ImGui::SetNextWindowSize(ImVec2(470, 430), ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowPos(ImVec2(760, 60), ImGuiCond_FirstUseEver);
            ImGui::Begin("d1 debug");
            if (ImGui::BeginTabBar("##tabs")) {
                if (ImGui::BeginTabItem("Animation")) {
                    ImGui::Text("%.0f fps   %.2f ms", timer.fps(),
                                static_cast<double>(dt) * 1000.0);
                    ImGui::PlotLines("##frametime", frame_ms.data(),
                                     static_cast<int>(frame_ms.size()), frame_cursor,
                                     "frame time (ms)", 0.0f, 25.0f, ImVec2(0, 60));

                    ImGui::SeparatorText("the timeline");
                    ImGui::Text("%.2f / %.2f s%s", double(intro.time()), double(intro.duration()),
                                intro.done() ? "   done" : "");
                    ImGui::Text("%zu tracks, %zu callbacks", intro.track_count(),
                                intro.callback_count());
                    if (ImGui::Button("replay (Space)")) replay_requested = true;
                    ImGui::SameLine();
                    if (ImGui::Button("skip (F)")) intro.finish();
                    ImGui::Text("the flash has fired %d times", tweak.flashes);

                    ImGui::SeparatorText("the sprite sheet");
                    if (ImGui::SliderFloat("fps", &tweak.fps, 0.0f, 30.0f, "%.0f")) {
                        apply_clip(tweak, animator);
                    }
                    if (ImGui::SliderInt("clip", &tweak.clip_index, 0, 2, clip_names[tweak.clip_index])) {
                        apply_clip(tweak, animator);
                    }
                    ImGui::Text("sheet frame %d, local %d", animator.frame(),
                                animator.local_frame());
                    ImGui::Text("finished: %s", animator.finished() ? "yes" : "no");
                    ImGui::Text("frame events fired: %d", tweak.footsteps);
                    if (ImGui::Checkbox("paused (P)", &tweak.paused)) {
                        animator.set_paused(tweak.paused);
                    }

                    ImGui::SeparatorText("drawn with");
                    ImGui::Text("%zu shapes in %zu draw call", tweak.shapes, tweak.draw_calls);
                    ImGui::TextDisabled("step 13 draws every dot, panel and button");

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
