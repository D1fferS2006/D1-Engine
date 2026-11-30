// d1/anim/animator2d.h
//
// What it does: turns elapsed time into which frame of a sprite sheet to draw,
// and tells you when the animation reaches a frame you care about.
//
// Why it exists: a walk cycle is six pictures and a frame rate, and the part
// that is easy to get wrong is none of that — it is what happens at the seam.
// Does a looping animation show its last frame twice? Does a frame event fire
// again when the loop comes round? Does an animation that takes 0.5 s survive
// a 2-second hitch, or does it skip its own "footstep here" callback? Those are
// the questions, and they have right answers.
//
// **There is no rendering in here.** It answers with an *index*; what that
// indexes is the caller's business:
//
//     Animator2D animator;
//     animator.add_clip("walk", { .first_frame = 0, .frame_count = 6, .fps = 12.0f });
//     animator.add_clip("hit",  { .first_frame = 6, .frame_count = 3, .fps = 18.0f,
//                                 .loop = Loop::Once });
//     animator.play("walk");
//     // ... each frame:
//     animator.update(dt);
//     batch.draw({ .texture = atlas.texture(), .uv_rect = atlas.uv(animator.frame()) });
//
// That is why it is here and not in `render2d/`: it needs no texture, no atlas
// and no batch, so it tests with no window — the same reasoning that keeps
// OpenGL out of `gfx::Camera`. It also means `anim/` and `render2d/` stay
// independent of each other, which [rule 1](../../README.md#six-architectural-rules) asks for and which
// putting this beside `SpriteBatch` would have broken for the sake of one enum.
//
// **Clips are named, frames are numbered.** `play("walk")` rather than
// `play(0, 6, 12.0f)`, because the second spreads the same three magic numbers
// across every call site. Naming the individual *frames* would mean teaching
// `TextureAtlas` about names, which is a bigger change than this step needs.
// Step 19's registry did not bring it either: that registry names whole assets
// by path, and naming the cells *inside* one is a sprite-sheet description
// format, which is a different thing and is still unwritten.

#pragma once

#include "d1/anim/tween.h"

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace d1::anim {

// One animation: a run of frames in a sheet, and how fast to go through them.
struct Clip {
    // Where it starts in whatever the caller is indexing, usually a
    // TextureAtlas.
    int first_frame = 0;

    // How many, counting the first. One is a still.
    int frame_count = 1;

    // Frames a second. Zero or less holds on the first frame forever rather
    // than dividing by zero — a paused animation is a reasonable thing to ask
    // for from data, and a crash is not.
    float fps = 12.0f;

    // Repeat by default: most sprite animations are idles and walks. Once is
    // for the ones that resolve — a hit, a death, a door.
    Loop loop = Loop::Repeat;
};

// ---------------------------------------------------------------------------
// The decisions, as plain functions. Tested directly, because every one of
// them is a seam where an off-by-one hides.

// Which frame of a clip, counting from 0, after `elapsed` seconds. The answer
// is in clip-local frames; add `first_frame` for a sheet index.
//
// **A looping clip shows each frame for exactly one interval, including the
// last.** The naive spelling wraps on `frame_count - 1` and gives the last
// frame half the screen time of the others, which reads as a stutter once a
// second and is invisible in a still.
int clip_frame(const Clip& clip, float elapsed);

// How long one pass takes: frame_count / fps. For PingPong a full round trip
// is nearly twice this — see `clip_period()`.
float clip_duration(const Clip& clip);

// How long before the frame sequence repeats itself exactly. The same as
// `clip_duration()` for Once and Repeat; for PingPong it is the round trip,
// which is **2 * frame_count - 2** frames rather than 2 * frame_count, because
// the two ends are not played twice.
float clip_period(const Clip& clip);

// Whether a Once clip has run out. Repeat and PingPong never do.
bool clip_finished(const Clip& clip, float elapsed);

// ---------------------------------------------------------------------------

class Animator2D {
public:
    // What to call when the animation arrives at a frame. `frame` is
    // clip-local, so it is the number you can count off the sheet.
    using FrameEvent = std::function<void()>;

    // Adding a name that already exists replaces it, so reloading a definition
    // from a file does not accumulate copies.
    void add_clip(std::string_view name, const Clip& clip);

    // True if the name was found. Playing the clip that is already playing
    // does **not** restart it — otherwise calling play("walk") every frame,
    // which is exactly how a state machine is written, would freeze the
    // animation on frame 0 forever. Use restart() to mean restart.
    bool play(std::string_view name);

    void restart();

    // Nothing moves while paused, including events.
    void set_paused(bool paused) { paused_ = paused; }
    bool paused() const { return paused_; }

    // Fires when the current clip reaches `frame`, once per pass over it, and
    // again the next time round for a looping clip. Events belong to the clip,
    // not to the animator, so "footstep on frame 2" survives switching away
    // and back.
    void on_frame(std::string_view clip_name, int frame, FrameEvent event);

    // Advances the clock and fires any events crossed. A dt large enough to
    // skip whole frames still fires every event in between, in order — a
    // loading hitch must not swallow a footstep, and more importantly must not
    // swallow the event that spawns the hitbox.
    void update(float dt);

    // The sheet index to draw: the clip's first_frame plus where it has got to.
    // Zero when nothing is playing.
    int frame() const;

    // Where it has got to within the clip, counting from 0.
    int local_frame() const;

    bool finished() const;
    bool playing() const { return current_ >= 0; }
    std::string_view current_clip() const;
    float elapsed() const { return elapsed_; }

    const Clip* clip(std::string_view name) const;
    size_t clip_count() const { return clips_.size(); }

private:
    struct Named {
        std::string name;
        Clip        clip;
    };

    struct Event {
        std::string name;    // which clip it belongs to
        int         frame = 0;
        FrameEvent  fire;
    };

    int find(std::string_view name) const;

    // Fires the events for every frame the clock entered in the half-open
    // span (from_step, to_step]. Split out because the wrap makes it the one
    // part of update() with anything to get wrong.
    void fire_events(long long from_step, long long to_step);

    std::vector<Named> clips_;
    std::vector<Event> events_;

    int       current_   = -1;    // index into clips_, or -1 for nothing
    float     elapsed_   = 0.0f;
    // Which frame tick the clock had reached last update, so that update()
    // knows which frames were entered since. Starts at -1 so that the first
    // update fires frame 0's events rather than skipping them.
    long long last_step_ = -1;
    bool      paused_    = false;
};

}  // namespace d1::anim
