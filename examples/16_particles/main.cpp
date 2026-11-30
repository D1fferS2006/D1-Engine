// examples/16_particles/main.cpp
//
// Step 16 - particles, and four decisions you can switch off to see.
//
// Five emitters run across the top: **fire, smoke, sparks, rain and an
// explosion**. They are the presets in `render2d/particles2d.h`, unchanged, so
// what is on screen is what a game gets for one line. Under them is the part
// this example exists for - four toggles, each turning off one thing the
// measurements decided, so the wrong version can be looked at rather than
// described.
//
// **B: birth placement.** Drag the mouse and the tracer emitter follows it.
// With sub-frame placement on it draws a line. Press B and every particle born
// in a frame starts where the frame *ended* instead, and the line becomes rows
// of beads with gaps between them - which is the 0-and-5-pixels measurement
// from the header, made visible by moving the emitter fast. **This is the
// clearest one: hold the mouse moving and tap B.**
//
// **N: the naive rate.** Press N and emission becomes `int(rate * dt)`. Every
// emitter whose rate is below the frame rate stops dead, because a rate of 59 a
// second at 60 fps is int(0.983), which is zero - and since this example runs
// at several hundred frames a second with vsync off, that is *all six of them*:
// the screen empties. Cap the frame rate and they come back one at a time as
// each rate overtakes it, which is the other half of the point - the bug's
// severity depends on how fast the machine is, so it would have looked fine on
// a slow one and broken on a fast one.
//
// **D: linear drag.** Press D and drag becomes `v *= (1 - drag * dt)`. At 60 fps
// the difference is a few percent and hard to see, so the example also has
// **F to halve the simulated frame rate**: at 15 fps the linear form is wrong
// by enough to see, and with the drag slider past 15 it sends particles
// *backwards*, which is what a negative multiplier does.
//
// **A: draw order.** Press A and the emitters draw in alpha rather than
// additive blending, which is the mode where the swap-removal order could
// matter. It is here to be looked at honestly: the churn measured 0.06% of
// pairs a frame, and you cannot see it. That is the point - the alarming
// number (49% out of birth order) was static and invisible.
//
// The panel has the whole of one emitter's settings as sliders, so an effect
// can be built by dragging rather than by editing this file. **Tab** cycles
// which emitter it edits.
//
// The textures are two circles drawn in code - a soft blob and a hard dot - so
// the example needs no asset and no image loader, which arrives at step 19.
//
// Controls:  MOUSE-DRAG the tracer | SPACE explode | B birth placement
//            N naive rate | D linear drag | A alpha blending | F frame rate
//            Tab which emitter the panel edits | R reseed | C clear
//            P pause | F1 panel | Esc quit
//
// The console works here and in the terminal you launched from:
//
//     printf 'stats\nnaive on\nstats\nquit\n' | ./16_particles
//
// ...but feed those a second apart, or every line lands in the same frame and
// `stats` reports the frame before the change.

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
#include "d1/render2d/sprite_batch.h"
#include "d1/render2d/text.h"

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
using d1::render2d::EmitterSettings;
using d1::render2d::EmitShape;
using d1::render2d::Particle;
using d1::render2d::ParticleEmitter;

// ---------------------------------------------------------------------------
// Two textures, drawn in code.

constexpr int blob_size = 64;

// A soft round blob: opaque in the middle, fading to nothing at the rim. This
// is what nearly every 2D particle is, and drawing it here rather than loading
// it keeps the example free of an asset — and of step 19's image loader.
std::vector<std::uint32_t> blob_pixels(float hardness) {
    std::vector<std::uint32_t> pixels(static_cast<size_t>(blob_size * blob_size));
    const float                middle = static_cast<float>(blob_size - 1) * 0.5f;

    for (int y = 0; y < blob_size; ++y) {
        for (int x = 0; x < blob_size; ++x) {
            const float dx = (static_cast<float>(x) - middle) / middle;
            const float dy = (static_cast<float>(y) - middle) / middle;
            const float r  = std::sqrt(dx * dx + dy * dy);

            // 1 in the middle, 0 at the rim, with `hardness` deciding how
            // quickly it gets there — 1 is a soft cloud, 8 is nearly a dot.
            float a = d1::saturate(1.0f - r);
            a       = std::pow(a, hardness);

            const auto alpha = static_cast<std::uint32_t>(d1::saturate(a) * 255.0f + 0.5f);
            // RGBA8, little-endian: alpha is the top byte. White, so the
            // particle's own colour is what shows.
            pixels[static_cast<size_t>(y * blob_size + x)] = (alpha << 24) | 0x00ffffffu;
        }
    }
    return pixels;
}

d1::gfx::Texture2D make_blob(float hardness) {
    const std::vector<std::uint32_t> pixels = blob_pixels(hardness);
    return d1::gfx::Texture2D::from_pixels({ .width      = blob_size,
                                             .height     = blob_size,
                                             .format     = d1::gfx::TextureFormat::RGBA8,
                                             .min_filter = d1::gfx::Filter::Linear,
                                             .mag_filter = d1::gfx::Filter::Linear,
                                             .wrap_s     = d1::gfx::Wrap::ClampToEdge,
                                             .wrap_t     = d1::gfx::Wrap::ClampToEdge },
                                           pixels.data());
}

// ---------------------------------------------------------------------------
// The four switches, and the deliberately wrong code behind them.
//
// These live in the example rather than in the engine, because the engine has
// no reason to carry a worse version of itself. What it does carry is the
// pieces they are made of: `emit_count` and `motion_step` are free functions
// precisely so an example can put something else in their place.

struct Wrong {
    bool naive_rate       = false;  // int(rate * dt)
    bool end_of_frame     = false;  // every particle born where the frame ended
    bool linear_drag      = false;  // v *= (1 - drag * dt)
    bool alpha_everywhere = false;  // no additive blending anywhere
};

// A second emitter, written the way the first guesses would have written it.
// It exists only so the two can run side by side.
class NaiveEmitter {
public:
    void create(const EmitterSettings& settings, int capacity, std::uint64_t seed) {
        settings_ = settings;
        capacity_ = static_cast<size_t>(std::max(1, capacity));
        particles_.clear();
        particles_.reserve(capacity_);
        rng_.seed_with(seed);
    }

    EmitterSettings&       settings() { return settings_; }
    const EmitterSettings& settings() const { return settings_; }

    void set_position(Vec2 position) { position_ = position; }
    void warp_to(Vec2 position) { position_ = previous_ = position; }
    void clear() { particles_.clear(); }
    size_t alive() const { return particles_.size(); }

    void update(float dt, const Wrong& wrong) {
        if (!(dt > 0.0f)) {
            previous_ = position_;
            return;
        }

        for (size_t i = 0; i < particles_.size();) {
            Particle& p = particles_[i];
            p.age += dt;
            if (p.age >= p.lifetime) {
                particles_[i] = particles_.back();
                particles_.pop_back();
                continue;
            }

            if (wrong.linear_drag && settings_.drag > 0.0f) {
                // The familiar form, and the one that reverses.
                p.velocity += settings_.gravity * dt;
                p.velocity = p.velocity * (1.0f - settings_.drag * dt);
                p.position += p.velocity * dt;
            } else {
                d1::render2d::advance_particle(
                    p, d1::render2d::motion_step(settings_.gravity, settings_.drag, dt));
                p.age -= dt;   // advance_particle ages it too, and it was aged above
            }
            p.rotation += p.spin * dt;
            ++i;
        }

        int due = 0;
        if (wrong.naive_rate) {
            // The whole of the mistake: no fraction is carried, so anything
            // under one particle a frame is zero particles a frame, forever.
            due = static_cast<int>(settings_.rate * dt);
        } else {
            accumulator_ += settings_.rate * dt;
            due = static_cast<int>(accumulator_);
            accumulator_ -= static_cast<float>(due);
        }

        const float before = accumulator_ - settings_.rate * dt;
        for (int i = 0; i < due; ++i) {
            if (particles_.size() >= capacity_) break;

            Particle p = d1::render2d::spawn_particle(settings_, rng_);
            if (wrong.end_of_frame) {
                // Everything born this frame lands where the emitter finished
                // it, which is what makes beads out of a stream.
                p.position += position_;
            } else {
                const float f = d1::render2d::emit_fraction(d1::saturate(before), settings_.rate,
                                                            dt, i);
                p.position += d1::lerp(previous_, position_, f);
            }
            particles_.push_back(p);
        }

        previous_ = position_;
    }

    void draw(d1::render2d::SpriteBatch& batch) const {
        for (const Particle& p : particles_)
            batch.draw(d1::render2d::particle_sprite(p, settings_));
    }

private:
    EmitterSettings       settings_;
    std::vector<Particle> particles_;
    d1::Random            rng_;
    Vec2                  position_{ 0.0f, 0.0f };
    Vec2                  previous_{ 0.0f, 0.0f };
    float                 accumulator_ = 0.0f;
    size_t                capacity_    = 0;
};

// ---------------------------------------------------------------------------

struct Show {
    Wrong wrong;

    bool  paused       = false;
    int   frame_divide = 1;   // 1 = every frame, 4 = a quarter of the frame rate
    int   edited       = 0;   // which emitter the panel drives
    float explosion_timer = 0.0f;

    // Filled in after each frame, so the panel and `stats` say what happened
    // rather than what was asked for.
    size_t alive       = 0;
    size_t dropped     = 0;
    size_t sprites     = 0;
    size_t draw_calls  = 0;
    double update_ms   = 0.0;
    double fps         = 0.0;
};

const char* const emitter_names[] = { "fire", "smoke", "sparks", "rain", "explosion", "tracer" };
constexpr int     emitter_count   = 6;

struct Commands {
    Show*                       show     = nullptr;
    d1::Console*                console  = nullptr;
    d1::Window*                 window   = nullptr;
    d1::DebugUI*                ui       = nullptr;
    std::array<ParticleEmitter, emitter_count>* emitters = nullptr;
};

bool parse_switch(const char* text, bool current) {
    const std::string value(text);
    if (value == "on" || value == "1" || value == "true") return true;
    if (value == "off" || value == "0" || value == "false") return false;
    return !current;
}

void cmd_naive(void* user, int argc, const char* const* argv) {
    Commands& c         = *static_cast<Commands*>(user);
    c.show->wrong.naive_rate = argc > 1 ? parse_switch(argv[1], c.show->wrong.naive_rate)
                                        : !c.show->wrong.naive_rate;
    c.console->print(c.show->wrong.naive_rate
                         ? "rate is int(rate * dt) - everything under 60/s has stopped"
                         : "rate carries its fraction between frames");
}

void cmd_birth(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    c.show->wrong.end_of_frame = argc > 1 ? parse_switch(argv[1], c.show->wrong.end_of_frame)
                                          : !c.show->wrong.end_of_frame;
    c.console->print(c.show->wrong.end_of_frame
                         ? "particles are born where the frame ended - move the tracer to see beads"
                         : "particles are born where they came due");
}

void cmd_drag(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    c.show->wrong.linear_drag = argc > 1 ? parse_switch(argv[1], c.show->wrong.linear_drag)
                                         : !c.show->wrong.linear_drag;
    c.console->print(c.show->wrong.linear_drag ? "drag is v *= (1 - k dt)"
                                               : "drag is the closed form");
}

void cmd_alpha(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    c.show->wrong.alpha_everywhere = argc > 1 ? parse_switch(argv[1], c.show->wrong.alpha_everywhere)
                                              : !c.show->wrong.alpha_everywhere;
    c.console->print(c.show->wrong.alpha_everywhere ? "everything is alpha blended"
                                                    : "the hot effects are additive");
}

void cmd_rate(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    if (argc > 2) {
        const int which = std::clamp(std::atoi(argv[1]), 0, emitter_count - 1);
        (*c.emitters)[static_cast<size_t>(which)].settings().rate =
            d1::clamp(static_cast<float>(std::atof(argv[2])), 0.0f, 20000.0f);
    }
    for (int i = 0; i < emitter_count; ++i)
        c.console->print(std::format("  {} {}: {:.0f}/s", i, emitter_names[i],
                                     double((*c.emitters)[static_cast<size_t>(i)].settings().rate)));
}

void cmd_fps(void* user, int argc, const char* const* argv) {
    Commands& c = *static_cast<Commands*>(user);
    if (argc > 1) c.show->frame_divide = std::clamp(std::atoi(argv[1]), 1, 8);
    c.console->print(std::format("simulating at 1/{} of the frame rate", c.show->frame_divide));
}

void cmd_explode(void* user, int, const char* const*) {
    Commands& c = *static_cast<Commands*>(user);
    (*c.emitters)[4].burst(320);
    c.show->explosion_timer = 0.0f;   // and restart the countdown from here
    c.console->print(std::format("boom - {} alive in the explosion",
                                 (*c.emitters)[4].alive()));
}

void cmd_clear(void* user, int, const char* const*) {
    Commands& c = *static_cast<Commands*>(user);
    for (ParticleEmitter& e : *c.emitters) e.clear();
    c.console->print("cleared");
}

void cmd_stats(void* user, int, const char* const*) {
    Commands& c = *static_cast<Commands*>(user);
    c.console->print(std::format(
        "{} alive, {} dropped, {} sprites in {} draw calls, update {:.3f} ms, {:.0f} fps  "
        "[rate {}, birth {}, drag {}, blending {}]",
        c.show->alive, c.show->dropped, c.show->sprites, c.show->draw_calls, c.show->update_ms,
        c.show->fps,
        c.show->wrong.naive_rate ? "naive" : "carried",
        c.show->wrong.end_of_frame ? "end-of-frame" : "sub-frame",
        c.show->wrong.linear_drag ? "linear" : "exact",
        c.show->wrong.alpha_everywhere ? "alpha" : "mixed"));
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
// Where the five demonstration emitters sit.

Vec2 slot_position(int index, float width, float height) {
    const float step = width / 6.0f;
    const float x    = step * (static_cast<float>(index) + 1.0f) - step * 0.5f + step * 0.5f;
    return { x, height * 0.62f };
}

}  // namespace

int main() {
    d1::Window window({ .title           = "d1 - 16 particles",
                        .width           = 1280,
                        .height          = 720,
                        .vsync           = false,
                        .close_on_escape = false });
    if (!window.ok()) return 1;

    d1::gfx::print_gl_info();
    d1::gfx::enable_debug_output();

    d1::DebugUI ui;
    if (!ui.create(window)) return 1;

    d1::render2d::SpriteBatch batch;
    if (!batch.create(8192)) return 1;

    d1::render2d::GlyphAtlas atlas;
    if (!atlas.create(512)) return 1;

    d1::render2d::Font font = d1::render2d::Font::from_file(d1::asset_path("fonts/DroidSans.ttf"));
    if (!font.ok()) {
        d1::log_error("no font, so no labels");
        return 1;
    }

    const d1::gfx::Texture2D soft = make_blob(1.6f);
    const d1::gfx::Texture2D hard = make_blob(6.0f);

    // ---- the emitters ----
    std::array<ParticleEmitter, emitter_count> emitters;

    auto with_texture = [](EmitterSettings settings, const d1::gfx::Texture2D* texture, int layer) {
        settings.texture = texture;
        settings.layer   = layer;
        return settings;
    };

    emitters[0].create(with_texture(d1::render2d::fire_settings(), &soft, 2), 4000, 1);
    emitters[1].create(with_texture(d1::render2d::smoke_settings(), &soft, 1), 4000, 2);
    emitters[2].create(with_texture(d1::render2d::spark_settings(), &hard, 2), 8000, 3);
    emitters[3].create(with_texture(d1::render2d::rain_settings(200.0f), &hard, 1), 4000, 4);
    emitters[4].create(with_texture(d1::render2d::explosion_settings(), &soft, 3), 4000, 5);

    // The tracer, which is the one you drag. Deliberately fast and dense, so
    // the difference between the two birth placements is a line against beads
    // rather than a subtlety.
    {
        EmitterSettings tracer;
        tracer.rate      = 240.0f;
        tracer.lifetime  = { 0.7f, 1.0f };
        tracer.speed     = { 0.0f, 12.0f };
        tracer.size      = { 7.0f, 11.0f };
        tracer.spread    = d1::tau;
        tracer.drag      = 2.0f;
        tracer.texture   = &hard;
        tracer.layer     = 4;
        tracer.blend     = d1::gfx::BlendMode::Additive;
        tracer.size_over_life = d1::from_to_track(1.0f, 0.1f);
        tracer.colour_over_life.add(0.0f, { 0.65f, 0.9f, 1.0f, 1.0f }, d1::Easing::OutQuad);
        tracer.colour_over_life.add(0.4f, { 0.35f, 0.65f, 1.0f, 0.8f });
        tracer.colour_over_life.add(1.0f, { 0.15f, 0.25f, 0.7f, 0.0f });
        emitters[5].create(tracer, 6000, 6);
    }

    // The same five, the way the first guesses would have built them. Only the
    // tracer's naive twin is ever drawn — the others exist so that switching
    // the rate off can show every one of them stopping.
    std::array<NaiveEmitter, emitter_count> naive;
    for (int i = 0; i < emitter_count; ++i)
        naive[static_cast<size_t>(i)].create(emitters[static_cast<size_t>(i)].settings(), 8000,
                                             static_cast<std::uint64_t>(100 + i));

    d1::Input     input;
    d1::ActionMap actions;
    actions.bind("explode", d1::Key::Space);
    actions.bind("naive", d1::Key::N);
    actions.bind("birth", d1::Key::B);
    actions.bind("drag", d1::Key::D);
    actions.bind("alpha", d1::Key::A);
    actions.bind("slower", d1::Key::F);
    actions.bind("cycle", d1::Key::Tab);
    actions.bind("reseed", d1::Key::R);
    actions.bind("clear", d1::Key::C);
    actions.bind("pause", d1::Key::P);
    actions.bind("toggle_debug_ui", d1::Key::F1);
    actions.bind("quit", d1::Key::Escape);

    d1::log_info("controls:  MOUSE-DRAG the tracer | SPACE explode | B birth placement");
    d1::log_info("           N naive rate | D linear drag | A alpha blending | F frame rate");
    d1::log_info("           Tab panel target | R reseed | C clear | P pause | F1 panel | Esc quit");
    d1::log_info("drag the mouse quickly and tap B: a line becomes rows of beads");

    Show        show;
    Commands    commands;
    d1::Console console;
    commands.show     = &show;
    commands.console  = &console;
    commands.window   = &window;
    commands.ui       = &ui;
    commands.emitters = &emitters;

    console.add_command("naive", "naive [on|off] - emit int(rate*dt), the mistake", &cmd_naive,
                        &commands);
    console.add_command("birth", "birth [on|off] - born at the end of the frame", &cmd_birth,
                        &commands);
    console.add_command("drag", "drag [on|off] - v *= (1 - k dt) instead of the closed form",
                        &cmd_drag, &commands);
    console.add_command("alpha", "alpha [on|off] - alpha blend everything", &cmd_alpha, &commands);
    console.add_command("rate", "rate [which] [n] - an emitter's rate", &cmd_rate, &commands);
    console.add_command("fps", "fps [1-8] - simulate at 1/n of the frame rate", &cmd_fps,
                        &commands);
    console.add_command("explode", "explode - set the explosion off now", &cmd_explode, &commands);
    console.add_command("clear", "clear - kill every particle", &cmd_clear, &commands);
    console.add_command("stats", "stats - what last frame did", &cmd_stats, &commands);
    console.add_command("panel", "panel [on|off] - the debug panel, same as F1", &cmd_panel,
                        &commands);
    console.add_command("quit", "quit - close the example", &cmd_quit, &commands);
    console.print("'naive on' then 'stats' is the first measurement of this step, in two commands.");
    console.set_echo_to_log(true);

    d1::TerminalInput terminal;
    terminal.create();

    d1::Profiler   profiler;
    d1::FrameTimer timer;
    std::array<float, 180> frame_ms{};
    int                    frame_cursor = 0;

    std::vector<d1::render2d::PlacedGlyph> glyph_scratch;

    ui.set_visible(false);

    Vec2  tracer_target{ 640.0f, 360.0f };
    float carried = 0.0f;   // for the divided frame rate
    int   frame_index = 0;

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
            if (actions.pressed(input, "naive")) {
                show.wrong.naive_rate = !show.wrong.naive_rate;
                if (show.wrong.naive_rate) d1::log_info("rate: int(rate * dt)");
                else d1::log_info("rate: carried");
            }
            if (actions.pressed(input, "birth")) {
                show.wrong.end_of_frame = !show.wrong.end_of_frame;
                if (show.wrong.end_of_frame) d1::log_info("birth: end of frame");
                else d1::log_info("birth: sub-frame");
            }
            if (actions.pressed(input, "drag")) {
                show.wrong.linear_drag = !show.wrong.linear_drag;
                if (show.wrong.linear_drag) d1::log_info("drag: v *= (1 - k dt)");
                else d1::log_info("drag: exact");
            }
            if (actions.pressed(input, "alpha")) show.wrong.alpha_everywhere =
                !show.wrong.alpha_everywhere;
            if (actions.pressed(input, "slower")) show.frame_divide =
                show.frame_divide >= 8 ? 1 : show.frame_divide * 2;
            if (actions.pressed(input, "cycle")) show.edited = (show.edited + 1) % emitter_count;
            if (actions.pressed(input, "pause")) show.paused = !show.paused;
            if (actions.pressed(input, "explode")) {
                emitters[4].burst(320);
                show.explosion_timer = 0.0f;
            }
            if (actions.pressed(input, "clear"))
                for (ParticleEmitter& e : emitters) e.clear();
            if (actions.pressed(input, "reseed")) {
                for (int i = 0; i < emitter_count; ++i)
                    emitters[static_cast<size_t>(i)].reseed(
                        static_cast<std::uint64_t>(frame_index * 31 + i));
            }
        }

        // ---- where things are ----
        for (int i = 0; i < 5; ++i) {
            const Vec2 at = slot_position(i, width, height);
            emitters[static_cast<size_t>(i)].set_position(at);
            naive[static_cast<size_t>(i)].set_position(at);
        }
        // Rain falls from above the window rather than from a slot.
        emitters[3].set_position({ width * 0.5f, -20.0f });
        emitters[3].settings().shape_size = { width * 0.5f, 4.0f };

        if (!ui.wants_mouse() && input.down(d1::MouseButton::Left))
            tracer_target = input.mouse_position();
        emitters[5].set_position(tracer_target);
        naive[5].set_position(tracer_target);

        // ---- the simulation ----
        //
        // The divided frame rate is a real reduction, not a scaled dt: the
        // simulation is stepped once every n frames with n frames' worth of
        // time, which is exactly what a slower machine does to it.
        {
            D1_PROFILE(profiler, "particles");
            const auto started = std::chrono::steady_clock::now();

            carried += show.paused ? 0.0f : dt;
            if (frame_index % show.frame_divide == 0) {
                const float step = carried;
                carried          = 0.0f;

                show.explosion_timer += step;
                if (show.explosion_timer >= 2.5f) {
                    show.explosion_timer = 0.0f;
                    emitters[4].burst(320);
                    naive[4].settings();   // the naive twin has no burst; it is the rate that is shown
                }

                for (int i = 0; i < emitter_count; ++i) {
                    if (show.wrong.naive_rate || show.wrong.end_of_frame ||
                        show.wrong.linear_drag) {
                        naive[static_cast<size_t>(i)].settings() =
                            emitters[static_cast<size_t>(i)].settings();
                        naive[static_cast<size_t>(i)].update(step, show.wrong);
                    } else {
                        emitters[static_cast<size_t>(i)].update(step);
                    }
                }

                // Whichever half is not being shown is emptied, so switching a
                // toggle does not leave a frozen copy of the other behind.
                if (show.wrong.naive_rate || show.wrong.end_of_frame || show.wrong.linear_drag) {
                    for (ParticleEmitter& e : emitters) e.clear();
                } else {
                    for (NaiveEmitter& e : naive) e.clear();
                }
            }

            show.update_ms = std::chrono::duration<double, std::milli>(
                                 std::chrono::steady_clock::now() - started)
                                 .count();
        }

        ++frame_index;

        glViewport(0, 0, window.width(), window.height());
        d1::gfx::clear({ 0.04f, 0.045f, 0.06f });

        const d1::Mat4 view = d1::ortho_2d(width, height);
        const bool     showing_wrong =
            show.wrong.naive_rate || show.wrong.end_of_frame || show.wrong.linear_drag;

        // ---- drawing, grouped by blend mode ----
        //
        // This is the grouping the header describes: SpriteBatch takes a blend
        // mode per flush, so everything alpha-blended is queued and flushed,
        // then everything additive. Two flushes, whatever the emitter count.
        size_t sprites = 0, calls = 0;
        {
            D1_PROFILE(profiler, "draw");

            for (int pass = 0; pass < 2; ++pass) {
                const d1::gfx::BlendMode mode =
                    pass == 0 ? d1::gfx::BlendMode::Alpha : d1::gfx::BlendMode::Additive;

                for (int i = 0; i < emitter_count; ++i) {
                    const auto& settings = emitters[static_cast<size_t>(i)].settings();
                    const auto  wanted   = show.wrong.alpha_everywhere ? d1::gfx::BlendMode::Alpha
                                                                       : settings.blend;
                    if (wanted != mode) continue;

                    if (showing_wrong) naive[static_cast<size_t>(i)].draw(batch);
                    else emitters[static_cast<size_t>(i)].draw(batch);
                }

                if (batch.queued() > 0) {
                    sprites += batch.queued();
                    batch.flush(view, mode);
                    calls += batch.last_draw_calls();
                }
            }
        }

        // ---- the labels ----
        {
            D1_PROFILE(profiler, "labels");
            using d1::render2d::TextStyle;

            const auto label = [&](Vec2 at, const std::string& text, float size = 14.0f,
                                   Vec4 colour = { 0.62f, 0.68f, 0.76f, 1.0f }) {
                TextStyle style{ .font = &font, .pixel_height = size, .colour = colour,
                                 .layer = 8 };
                d1::render2d::draw_text(batch, atlas, style, at, text, glyph_scratch);
            };

            label({ 28.0f, 20.0f },
                  "five effects, one file, and four decisions you can switch off", 20.0f,
                  { 0.95f, 0.85f, 0.45f, 1.0f });
            label({ 28.0f, 48.0f },
                  "drag the mouse for the tracer, then tap B - a line becomes beads");

            for (int i = 0; i < 5; ++i) {
                const Vec2 at = slot_position(i, width, height);
                label({ at.x - 34.0f, height * 0.62f + 40.0f }, emitter_names[i], 15.0f);
            }

            const Vec4 warn{ 0.98f, 0.55f, 0.4f, 1.0f };
            const Vec4 good{ 0.5f, 0.85f, 0.6f, 1.0f };
            float      y = height - 132.0f;

            const auto state = [&](const char* key, const char* what, bool broken,
                                   const char* broken_text, const char* fine_text) {
                label({ 28.0f, y },
                      std::format("[{}] {}: {}", key, what, broken ? broken_text : fine_text),
                      15.0f, broken ? warn : good);
                y += 22.0f;
            };
            state("N", "rate", show.wrong.naive_rate, "int(rate * dt) - anything under 60/s is dead",
                  "carries its fraction");
            state("B", "birth", show.wrong.end_of_frame, "at the end of the frame - beads",
                  "where it came due - a stream");
            state("D", "drag", show.wrong.linear_drag, "v *= (1 - k dt) - frame-rate dependent",
                  "closed form - exact at any rate");
            state("A", "blending", show.wrong.alpha_everywhere, "alpha everywhere",
                  "additive where it glows");
            label({ 28.0f, y },
                  std::format("[F] simulating at 1/{} of the frame rate{}", show.frame_divide,
                              show.paused ? "  [P] PAUSED" : ""),
                  15.0f, show.frame_divide > 1 ? warn : good);

            label({ width - 330.0f, 54.0f },
                  std::format("{} alive   {} sprites   {} draw calls   {:.3f} ms", show.alive,
                              sprites, calls, show.update_ms),
                  15.0f, { 0.8f, 0.85f, 0.95f, 1.0f });
        }
        batch.flush(view, d1::gfx::BlendMode::Alpha);

        // ---- counters ----
        show.alive = 0;
        show.dropped = 0;
        for (int i = 0; i < emitter_count; ++i) {
            show.alive += showing_wrong ? naive[static_cast<size_t>(i)].alive()
                                        : emitters[static_cast<size_t>(i)].alive();
            show.dropped += emitters[static_cast<size_t>(i)].dropped();
        }
        show.sprites    = sprites;
        show.draw_calls = calls;
        show.fps        = timer.fps();

        // ---- the panel ----
        if (ui.visible()) {
            ImGui::Begin("particles");

            ImGui::Text("%zu alive, %zu dropped", show.alive, show.dropped);
            ImGui::Text("%zu sprites in %zu draw calls", show.sprites, show.draw_calls);
            ImGui::Text("update %.3f ms", show.update_ms);
            ImGui::Separator();

            ImGui::Checkbox("naive rate (N)", &show.wrong.naive_rate);
            ImGui::Checkbox("born at end of frame (B)", &show.wrong.end_of_frame);
            ImGui::Checkbox("linear drag (D)", &show.wrong.linear_drag);
            ImGui::Checkbox("alpha everywhere (A)", &show.wrong.alpha_everywhere);
            ImGui::SliderInt("frame divide (F)", &show.frame_divide, 1, 8);
            ImGui::Separator();

            ImGui::Combo("editing", &show.edited, emitter_names, emitter_count);
            EmitterSettings& s = emitters[static_cast<size_t>(show.edited)].settings();

            ImGui::SliderFloat("rate", &s.rate, 0.0f, 2000.0f, "%.0f/s");
            ImGui::SliderFloat("lifetime min", &s.lifetime.min, 0.0f, 5.0f);
            ImGui::SliderFloat("lifetime max", &s.lifetime.max, 0.0f, 5.0f);
            ImGui::SliderFloat("speed min", &s.speed.min, 0.0f, 800.0f);
            ImGui::SliderFloat("speed max", &s.speed.max, 0.0f, 800.0f);
            ImGui::SliderFloat("size min", &s.size.min, 0.0f, 80.0f);
            ImGui::SliderFloat("size max", &s.size.max, 0.0f, 80.0f);
            ImGui::SliderFloat("aspect", &s.aspect, 0.05f, 4.0f);
            ImGui::SliderFloat("direction", &s.direction, -d1::pi, d1::pi);
            ImGui::SliderFloat("spread", &s.spread, 0.0f, d1::tau);
            ImGui::SliderFloat("gravity x", &s.gravity.x, -1000.0f, 1000.0f);
            ImGui::SliderFloat("gravity y", &s.gravity.y, -1000.0f, 1000.0f);
            ImGui::SliderFloat("drag", &s.drag, 0.0f, 30.0f);
            ImGui::Checkbox("radial velocity", &s.radial_velocity);

            if (ImGui::Button("burst 200")) emitters[static_cast<size_t>(show.edited)].burst(200);
            ImGui::SameLine();
            if (ImGui::Button("clear")) emitters[static_cast<size_t>(show.edited)].clear();

            ImGui::End();
        }

        if (ui.visible()) {
            ImGui::Begin("tools");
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
