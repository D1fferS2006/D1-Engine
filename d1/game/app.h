// d1/game/app.h
//
// What it does: owns the things every program built on this engine opens with
// — a window, a GL context, a frame clock, input, a console, the developer UI —
// and runs the frame around them.
//
// Why it exists, with the number that settled it: **the twenty-three examples
// in this repository open with a median of 85 lines before their first frame,
// and the same lines keep appearing.** A window and its `ok()` check in 21 of
// them, `enable_debug_output()` in 21, `print_gl_info()` in 20, a `FrameTimer`
// in 19, an `ActionMap` in 17, a `Console` and a `TerminalInput` in 14, a
// `DebugUI` in 11, the same 180-frame timing ring in 12. That is not a guess at
// what a game needs; it is what everything written here so far actually wrote
// out by hand, and it is the whole argument for this file.
//
// **It does not take the loop away from you.** Every example so far writes its
// own `while (!window.should_close())`, and there is no reason to stop them —
// so there are two doors into the same machinery:
//
//     while (app.begin_frame()) {              // your own loop, your own order
//         if (app.actions().pressed(app.input(), "jump")) ...
//         while (app.step_fixed()) physics.step(app.fixed_dt());
//         draw(app.alpha());
//         app.end_frame();
//     }
//
//     return app.run(scenes);                  // or hand it a SceneStack
//
// `run()` is written in terms of the first form and is about fifteen lines. If
// it ever stops fitting a game, that game writes the loop out and loses
// nothing.
//
// **The engine owns the switch, the game owns the key** — step 8d's rule, and
// this file bends it exactly once and says so. `platform::DebugUI` still has no
// opinion about which key shows it; `AppDesc::debug_ui_key` does, and defaults
// to F1 because 13 of 23 examples bound F1 to it by hand. That is not the same
// softening: `game/` is the layer whose entire job is to have the opinions the
// layers below refuse to have, and the field can be set to anything, or to
// `Key::Unknown` to turn it off. Nothing below `game/` gained a default key.
//
// **What it deliberately does not own:** a renderer, an asset library, or
// anything that decides how a game looks. A `SpriteBatch` appears in 9 of 23
// examples and a `Font` in 8 — real, but not universal, and a 3D game wants
// neither. Those stay in the game, where the game can pick. This owns the
// platform and the frame, and stops.
//
// How it connects: [`core/clock.h`](../core/clock.h)'s `FrameTimer` does the
// timing, including the spiral-of-death guard, so none of that arithmetic is
// repeated here. [`scene_stack.h`](scene_stack.h) is what `run()` drives.

#pragma once

#include "d1/core/clock.h"
#include "d1/core/console.h"
#include "d1/math/vec.h"
#include "d1/platform/action_map.h"
#include "d1/platform/debug_ui.h"
#include "d1/platform/input.h"
#include "d1/platform/terminal.h"
#include "d1/platform/window.h"

#include <array>
#include <cstddef>
#include <span>

namespace d1::game {

class SceneStack;

struct AppDesc {
    WindowDesc window;

    // The simulation step handed to fixed_update(). 1/60 is what physics
    // wants; a game with none of it can leave this alone and never call
    // step_fixed().
    double fixed_dt = 1.0 / 60.0;

    // Cleared at the top of every frame, before anything is drawn. Set
    // `clear_each_frame` to false for a program that draws its own background
    // over the whole window anyway.
    Vec3 clear_colour{ 0.05f, 0.06f, 0.08f };
    bool clear_each_frame = true;

    // Reversed-Z, architecture rule 3. Off by default because a 2D program has
    // no depth to reverse; every 3D one wants it.
    bool reversed_z = false;

    // Each of these is a thing the examples opened with. Off is allowed, and
    // the accessor still exists — a console nobody created simply has no
    // commands run through it.
    bool debug_ui     = true;
    bool console      = true;
    bool terminal     = true;   // console commands typed at the launching shell
    bool print_gl_info = true;

    // Shows and hides the developer UI. See the note above about why this one
    // key lives here and not in platform/. Key::None turns it off.
    Key debug_ui_key = Key::F1;   // Key::Unknown turns it off

    // run() stops when the scene stack empties. The alternative is a program
    // that keeps drawing nothing, which is never what was meant.
    bool quit_when_empty = true;
};

class App {
public:
    // Opens the window, makes the GL context current and builds everything the
    // description asked for. Constructed rather than `create()`d, because this
    // is the object that *makes* the GL context rather than one that needs an
    // existing one — the same split that makes `Window` and `AudioDevice`
    // construct-and-check while `SpriteBatch` and `DebugUI` have a create().
    explicit App(const AppDesc& desc = {});
    ~App();

    App(const App&)            = delete;
    App& operator=(const App&) = delete;

    // False when the window or the developer UI could not be built. The log
    // says which; a caller should return from main().
    bool ok() const { return ok_; }

    // ---- the frame ------------------------------------------------------

    // Polls input and events, advances the clock, drains any console lines
    // typed at the terminal, and opens the developer UI's frame. Returns false
    // when the window was closed or quit was asked for, so it reads as a
    // `while` condition.
    bool begin_frame();

    // Closes the developer UI's frame and presents. Pair it with every
    // begin_frame() that returned true.
    void end_frame();

    // The whole loop, for a game that does not want to write one:
    // update, the fixed steps, draw, present — around a SceneStack. Returns 0,
    // so `return app.run(scenes);` is a complete main().
    int run(SceneStack& scenes);

    // ---- time -----------------------------------------------------------

    float dt() const { return static_cast<float>(timer_.delta()); }
    float fixed_dt() const { return static_cast<float>(timer_.fixed_dt()); }

    // 0..1, how far the current moment sits between the last two fixed steps.
    float alpha() const { return static_cast<float>(timer_.alpha()); }

    // `while (app.step_fixed()) physics.step(app.fixed_dt());`
    bool step_fixed() { return timer_.step_fixed(); }

    // ---- stopping -------------------------------------------------------

    void request_quit() { quit_ = true; }
    bool quitting() const { return quit_ || window_.should_close(); }

    // ---- the pieces -----------------------------------------------------

    Window&     window() { return window_; }
    Input&      input() { return input_; }
    ActionMap&  actions() { return actions_; }
    Console&    console() { return console_; }
    DebugUI&    debug_ui() { return debug_ui_; }
    FrameTimer& timer() { return timer_; }

    float aspect() const;

    // The last 180 frames in milliseconds, oldest first, for a plot. Twelve of
    // the examples kept exactly this by hand.
    std::span<const float> frame_times() const;

    // How many frames begin_frame() has returned true for.
    long long frame_count() const { return frames_; }

private:
    void register_commands();

    AppDesc    desc_;
    Window     window_;   // constructed first after desc_; see the ctor
    Input      input_;
    ActionMap  actions_;
    Console    console_;
    DebugUI    debug_ui_;
    TerminalInput terminal_;
    FrameTimer timer_;

    std::array<float, 180> frame_ms_{};
    std::size_t            frame_cursor_ = 0;
    long long              frames_       = 0;
    bool                   quit_         = false;
    bool                   ok_           = false;
};

}  // namespace d1::game
