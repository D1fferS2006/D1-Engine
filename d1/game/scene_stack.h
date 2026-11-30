// d1/game/scene_stack.h
//
// What it does: keeps the screens a game is made of — a menu, the game itself,
// a pause overlay, an options panel — in a stack, and calls the right ones each
// frame.
//
// Why a stack rather than a current-screen pointer: **the pause menu**. Pausing
// does not replace the game, it covers it — the world stays where it was and is
// still drawn behind the menu. One pointer cannot express that without the
// menu knowing how to draw the thing underneath it, which is exactly the
// coupling a screen system exists to avoid. Two flags on a scene do express it,
// and that is the whole argument for the shape of this file.
//
// **A scene is a struct of callbacks, not a base class to inherit from.** The
// obvious design is `virtual void update()`, and the style rule bans
// inheritance hierarchies and RTTI. [`ui/context.h`](../ui/context.h) met the
// same wall at step 17 and wrote down what is left: a tagged union and a
// switch, which that same rule also excludes. So this is the third option —
// plain `std::function` members, the way [`anim/Timeline`](../anim/timeline.h)
// and [`assets/Registry`](../assets/registry.h) already hold a callback that
// carries state.
//
// **The stack does not own your scenes.** It holds the callbacks you gave it,
// and whatever those capture has to outlive the stack — the same arrangement
// as `render2d::TextureAtlas` holding a `const Texture2D*`, and the opposite of
// `assets::Registry`, which owns on purpose because its whole job is
// ownership. A scene is normally a plain struct living in `main()` or in the
// game object, which outlives everything anyway.
//
// **No callback takes an App.** A scene captures whatever it needs, so this
// file includes nothing from the engine at all and every line of it is tested
// with no window open — the same pressure that keeps OpenGL out of
// `gfx::Camera` and a texture out of `render2d::TextureAtlas`.
//
// **Every change is deferred to a frame boundary, and that is the one thing
// here that is not obvious.** A scene that calls `pop()` from inside its own
// `update()` is asking to be destroyed while it is still running: the stack
// would erase the `std::function` that is currently executing, and the capture
// it is reading goes with it. So `push()`, `pop()` and `replace()` record what
// was asked for and `apply_pending()` carries it out between frames, which is
// what `update()` and `draw()` below do around every visit. A scene may
// therefore pop itself on the frame it decides to, and nothing is freed under
// its feet.
//
// How to use it:
//
//     Gameplay game;
//     PauseMenu pause;
//
//     SceneStack scenes;
//     scenes.push({ .name   = "game",
//                   .update = [&](float dt) { game.update(dt); },
//                   .draw   = [&](float)    { game.draw(); } });
//
//     // ...and when Escape is pressed, from inside game.update():
//     scenes.push({ .name        = "pause",
//                   .draw        = [&](float) { pause.draw(); },
//                   .draw_below  = true });      // the world stays visible
//
// How it connects: [`game/app.h`](app.h) calls `update()`, `fixed_update()` and
// `draw()` on one of these once a frame, with the numbers its `FrameTimer`
// produced. Nothing else in the engine knows this file exists.

#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace d1::game {

// One screen. Every callback is optional: a scene that only draws leaves
// `update` empty, and a loading screen that only waits leaves `draw` empty.
//
// **Every member has an explicit default, and that is not decoration.** A
// designated initializer that skips a member of an aggregate without one warns
// under `-Wmissing-field-initializers`, which this project builds with — so a
// game writing `Scene{ .name = "x", .draw = ... }`, which is the normal way to
// write one, would produce five warnings per scene. Found by compiling the
// first real user of this struct, which is what an example is for.
struct Scene {
    // For logs, for a debug panel, and for finding a scene again by name. Not
    // required to be unique — nothing looks it up as a key.
    std::string name = {};

    // Called once when this scene arrives on the stack, and once when it
    // leaves. A scene that is pushed over is **not** exited: it is paused.
    std::function<void()> on_enter = nullptr;
    std::function<void()> on_exit  = nullptr;

    // Called when something is pushed on top of this one, and again when that
    // thing goes away. This is the pair that lets a game mute its music while a
    // menu is up without the menu knowing there is music.
    std::function<void()> on_pause  = nullptr;
    std::function<void()> on_resume = nullptr;

    // Real seconds since the last frame.
    std::function<void(float dt)> update = nullptr;

    // A fixed-size step, called zero or more times a frame. Where physics goes.
    std::function<void(float dt)> fixed_update = nullptr;

    // `alpha` is 0..1, how far the current moment sits between the last two
    // fixed steps — pass it on to whatever interpolates.
    std::function<void(float alpha)> draw = nullptr;

    // What the scene underneath this one still gets. Both default to false,
    // which is the full-screen case: a menu that has replaced the world has no
    // reason to keep running it. A pause overlay sets `draw_below` and leaves
    // `update_below` alone, which is what "paused" means.
    bool draw_below   = false;
    bool update_below = false;
};

class SceneStack {
public:
    SceneStack() = default;

    // ---- asking for a change -------------------------------------------
    //
    // None of these takes effect immediately. Each is recorded and carried out
    // at the next frame boundary, so a scene may ask from inside its own
    // callback without being destroyed mid-call. Several requests in one frame
    // are applied in the order they were made.

    void push(Scene scene);
    void pop();
    void replace(Scene scene);   // pop the top, then push this
    void clear();                // pop everything

    // True when at least one change is waiting. Mostly for tests and a debug
    // panel; a game does not need to look.
    bool has_pending() const { return !pending_.empty(); }

    // Carries out everything waiting, in order, firing on_enter / on_exit /
    // on_pause / on_resume as it goes. update() and draw() already call this,
    // so a game normally never does.
    //
    // **Does nothing while a scene callback is running.** Applying a change
    // there would erase entries from the vector update() or draw() is walking,
    // and the change was going to land at the next boundary anyway.
    void apply_pending();

    // ---- the frame ------------------------------------------------------

    // Applies anything pending, then calls update() from the bottom-most scene
    // that is reached up to the top. A scene is reached when every scene above
    // it has update_below set.
    void update(float dt);

    // The same walk, for the fixed step. Called once per fixed step, so a
    // frame with three steps calls this three times.
    void fixed_update(float dt);

    // Applies anything pending, then draws **bottom-up**, so the top scene is
    // drawn last and therefore on top. The visible set is found the same way,
    // through draw_below.
    void draw(float alpha);

    // ---- looking --------------------------------------------------------

    std::size_t size() const { return scenes_.size(); }
    bool        empty() const { return scenes_.empty(); }

    // The top scene, or nullptr on an empty stack.
    Scene*       top();
    const Scene* top() const;

    // Bottom to top, so index 0 is the oldest. nullptr when out of range.
    Scene*       at(std::size_t index);
    const Scene* at(std::size_t index) const;

    // How many scenes from the top get update() and draw() this frame, given
    // the flags currently set. Both are 0 on an empty stack. Worth having
    // because a game that does its own drawing wants to know, and because a
    // test can check the rule without watching what got called.
    std::size_t updating_count() const;
    std::size_t drawing_count() const;

private:
    struct Visit;
    friend struct Visit;

    enum class Change { Push, Pop, Replace, Clear };

    struct Pending {
        Change change;
        Scene  scene;   // only used by Push and Replace
    };

    void do_push(Scene scene);
    void do_pop();

    std::vector<Scene>   scenes_;
    std::vector<Pending> pending_;
    bool                 visiting_ = false;
};

}  // namespace d1::game
