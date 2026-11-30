// tests/game/scene_stack_test.cpp
//
// The scene stack has no window in it, which is the whole reason it is worth
// testing: what it does is ordering and lifetime, and both are invisible in a
// picture. Every scene here records what it was told, in order, so a test
// asserts a *sequence* rather than a count -- the lesson SpriteBatch's
// queued_sprites() and ui::Context's rect_of() both arrived at, one step apart.

#include "d1/game/scene_stack.h"
#include "tests/test.h"

#include <string>
#include <vector>

using d1::game::Scene;
using d1::game::SceneStack;

namespace {

// Everything every scene in this file did, in the order it happened. One log
// rather than one per scene, because what is being checked is which scene ran
// before which.
struct Log {
    std::vector<std::string> events;

    void add(std::string text) { events.push_back(std::move(text)); }

    std::string joined() const {
        std::string out;
        for (const std::string& e : events) {
            if (!out.empty()) out += ' ';
            out += e;
        }
        return out;
    }

    void clear() { events.clear(); }
};

// A scene that writes its name and what happened into the shared log.
Scene recording(Log& log, std::string name) {
    return Scene{
        .name         = name,
        .on_enter     = [&log, name] { log.add(name + ":enter"); },
        .on_exit      = [&log, name] { log.add(name + ":exit"); },
        .on_pause     = [&log, name] { log.add(name + ":pause"); },
        .on_resume    = [&log, name] { log.add(name + ":resume"); },
        .update       = [&log, name](float) { log.add(name + ":update"); },
        .fixed_update = [&log, name](float) { log.add(name + ":fixed"); },
        .draw         = [&log, name](float) { log.add(name + ":draw"); },
    };
}

}  // namespace

// The reason this is a stack and not a pointer. A pause menu covers the game:
// the world stops updating and keeps being drawn, and neither scene knows
// anything about the other.
D1_TEST(scene_stack_a_pause_overlay_draws_the_world_and_does_not_run_it) {
    Log        log;
    SceneStack stack;

    stack.push(recording(log, "game"));
    stack.update(0.016f);
    CHECK_EQ(log.joined(), "game:enter game:update");

    Scene pause      = recording(log, "pause");
    pause.draw_below = true;    // the world stays visible
    // update_below is left false, which is what "paused" means
    stack.push(std::move(pause));

    log.clear();
    stack.update(0.016f);
    stack.draw(0.0f);

    // The game was paused rather than exited, it did not update, and it was
    // drawn *before* the menu so the menu is on top.
    CHECK_EQ(log.joined(),
             "game:pause pause:enter pause:update game:draw pause:draw");
    CHECK_EQ(stack.size(), 2u);
    CHECK_EQ(stack.updating_count(), 1u);
    CHECK_EQ(stack.drawing_count(), 2u);

    log.clear();
    stack.pop();
    stack.update(0.016f);
    CHECK_EQ(log.joined(), "pause:exit game:resume game:update");
}

// The seam the whole deferral exists for. A scene that pops itself from inside
// its own update is asking to be destroyed mid-call: the stack would erase the
// std::function that is running and the capture it is reading goes with it.
// Under Address Sanitizer, getting this wrong is a use-after-free rather than
// a wrong answer.
D1_TEST(scene_stack_a_scene_may_pop_itself_from_inside_its_own_update) {
    Log         log;
    SceneStack  stack;
    int         updates = 0;

    Scene self{ .name    = "self",
                .on_exit = [&log] { log.add("self:exit"); },
                .update  = [&](float) {
                    ++updates;
                    log.add("self:update");
                    stack.pop();          // while this very callback is running
                } };
    stack.push(std::move(self));

    stack.update(0.016f);
    CHECK_EQ(updates, 1);
    CHECK_EQ(stack.size(), 1u);        // still here: the pop is pending
    CHECK(stack.has_pending());

    stack.update(0.016f);              // the boundary carries it out
    CHECK_EQ(updates, 1);              // and it was not updated again
    CHECK_EQ(stack.size(), 0u);
    CHECK_EQ(log.joined(), "self:update self:exit");
}

// Pushing from inside a callback is the same rule, and the one that would
// otherwise grow the vector while a loop walks it.
D1_TEST(scene_stack_a_push_from_inside_a_callback_lands_on_the_next_frame) {
    Log        log;
    SceneStack stack;

    Scene opener{ .name   = "opener",
                  .update = [&](float) {
                      log.add("opener:update");
                      if (stack.size() == 1) stack.push(recording(log, "child"));
                  } };
    stack.push(std::move(opener));

    stack.update(0.016f);
    CHECK_EQ(log.joined(), "opener:update");   // the child has not entered yet
    CHECK_EQ(stack.size(), 1u);

    log.clear();
    stack.update(0.016f);
    // The child enters at the boundary and updates; the opener does not,
    // because the child does not set update_below. The opener is paused too,
    // but it was built without an on_pause, so nothing is logged for it —
    // which is the point of every callback being optional.
    CHECK_EQ(log.joined(), "child:enter child:update");
    CHECK_EQ(stack.size(), 2u);
}

// apply_pending() is public, and a scene calling it from inside update() would
// erase entries from the vector update() is walking. While a visit runs it
// does nothing at all, and the change lands where it was always going to.
D1_TEST(scene_stack_applying_changes_from_inside_a_callback_is_ignored_not_obeyed) {
    Log        log;
    SceneStack stack;
    int        updates = 0;

    Scene meddler{ .name   = "meddler",
                   .update = [&](float) {
                       ++updates;
                       stack.pop();
                       stack.apply_pending();   // must not take effect here
                       CHECK_EQ(stack.size(), 1u);
                   } };
    stack.push(std::move(meddler));

    stack.update(0.016f);
    CHECK_EQ(updates, 1);
    CHECK(stack.has_pending());
    CHECK_EQ(stack.size(), 1u);

    stack.update(0.016f);
    CHECK_EQ(stack.size(), 0u);
    (void)log;
}

// Each scene's flag admits the one below it, and reading it off the wrong
// scene is the difference between a menu that shows the world and one that
// hides it. Three deep, so the walk has somewhere to stop.
D1_TEST(scene_stack_each_scene_admits_the_one_below_it) {
    Log        log;
    SceneStack stack;

    stack.push(recording(log, "a"));
    Scene b = recording(log, "b");
    b.draw_below   = true;
    b.update_below = true;
    stack.push(std::move(b));
    Scene c = recording(log, "c");
    c.draw_below = true;      // sees b, and b sees a
    stack.push(std::move(c));
    stack.apply_pending();

    CHECK_EQ(stack.size(), 3u);
    CHECK_EQ(stack.drawing_count(), 3u);
    // c does not set update_below, so the walk stops at c -- b's own flag is
    // never consulted, because nothing admitted b in the first place.
    CHECK_EQ(stack.updating_count(), 1u);

    log.clear();
    stack.draw(0.5f);
    CHECK_EQ(log.joined(), "a:draw b:draw c:draw");   // bottom-up

    log.clear();
    stack.update(0.016f);
    CHECK_EQ(log.joined(), "c:update");

    // Turn c's update_below on and b's rule starts being read.
    stack.top()->update_below = true;
    CHECK_EQ(stack.updating_count(), 3u);
    log.clear();
    stack.fixed_update(0.016f);
    CHECK_EQ(log.joined(), "a:fixed b:fixed c:fixed");
}

// The bound on the walk, which nothing had exercised: every test above left
// the bottom scene's flags alone, and setting them is perfectly legal — a game
// may set draw_below on everything and never think about it. One step past the
// bottom and the count exceeds the stack, `size - count` underflows a size_t,
// and *nothing* is drawn at all. Found by mutation.
D1_TEST(scene_stack_the_bottom_scene_setting_its_flags_cannot_overrun_the_count) {
    Log        log;
    SceneStack stack;

    Scene bottom      = recording(log, "bottom");
    bottom.draw_below   = true;     // there is nothing below it to admit
    bottom.update_below = true;
    stack.push(std::move(bottom));

    Scene top      = recording(log, "top");
    top.draw_below   = true;
    top.update_below = true;
    stack.push(std::move(top));
    stack.apply_pending();

    // Two scenes, so at most two of anything.
    CHECK_EQ(stack.size(), 2u);
    CHECK_EQ(stack.drawing_count(), 2u);
    CHECK_EQ(stack.updating_count(), 2u);

    log.clear();
    stack.draw(0.0f);
    CHECK_EQ(log.joined(), "bottom:draw top:draw");

    // And with one scene, which is the smallest the walk can be asked for.
    SceneStack single;
    Scene only      = recording(log, "only");
    only.draw_below = true;
    single.push(std::move(only));
    single.apply_pending();
    CHECK_EQ(single.drawing_count(), 1u);
    log.clear();
    single.draw(0.0f);
    CHECK_EQ(log.joined(), "only:draw");
}

// on_enter fires after the push and on_exit before the pop, so **both see the
// scene on the stack**. That symmetry is what lets either one call top() or
// size() and get an answer that includes itself. Nothing checked it, and a
// mutation that exited the scene after removing it passed.
D1_TEST(scene_stack_enter_and_exit_both_see_the_scene_on_the_stack) {
    SceneStack  stack;
    std::size_t size_at_enter = 0;
    std::size_t size_at_exit  = 0;
    std::string top_at_enter;
    std::string top_at_exit;

    Scene watcher{
        .name     = "watcher",
        .on_enter = [&] {
            size_at_enter = stack.size();
            if (stack.top()) top_at_enter = stack.top()->name;
        },
        .on_exit = [&] {
            size_at_exit = stack.size();
            if (stack.top()) top_at_exit = stack.top()->name;
        },
    };

    stack.push(std::move(watcher));
    stack.apply_pending();
    CHECK_EQ(size_at_enter, 1u);
    CHECK_EQ(top_at_enter, std::string("watcher"));

    stack.pop();
    stack.apply_pending();
    CHECK_EQ(size_at_exit, 1u);
    CHECK_EQ(top_at_exit, std::string("watcher"));
    CHECK(stack.empty());
}

// replace() is a pop and a push, and the callbacks have to say so -- the
// outgoing scene exits rather than pausing, and nothing resumes in between.
D1_TEST(scene_stack_replace_exits_the_old_scene_rather_than_pausing_it) {
    Log        log;
    SceneStack stack;

    stack.push(recording(log, "menu"));
    stack.apply_pending();
    log.clear();

    stack.replace(recording(log, "game"));
    stack.apply_pending();

    CHECK_EQ(log.joined(), "menu:exit game:enter");
    CHECK_EQ(stack.size(), 1u);
    REQUIRE(stack.top() != nullptr);
    CHECK_EQ(stack.top()->name, std::string("game"));

    // Replacing on an empty stack is a push, not an error.
    SceneStack empty;
    empty.replace(recording(log, "only"));
    empty.apply_pending();
    CHECK_EQ(empty.size(), 1u);
}

// clear() unwinds top-down, so every scene's on_exit runs and each one sees a
// stack that still contains it.
D1_TEST(scene_stack_clear_exits_everything_from_the_top_down) {
    Log        log;
    SceneStack stack;

    stack.push(recording(log, "a"));
    stack.push(recording(log, "b"));
    stack.push(recording(log, "c"));
    stack.apply_pending();
    log.clear();

    stack.clear();
    stack.apply_pending();

    // Top-down, and each pop resumes the one it uncovered on the way.
    CHECK_EQ(log.joined(), "c:exit b:resume b:exit a:resume a:exit");
    CHECK(stack.empty());
    CHECK_EQ(stack.updating_count(), 0u);
    CHECK_EQ(stack.drawing_count(), 0u);
}

// Several requests in one frame are one queue, applied in the order they were
// made -- not collapsed, not reordered.
D1_TEST(scene_stack_applies_several_changes_in_the_order_they_were_asked_for) {
    Log        log;
    SceneStack stack;

    stack.push(recording(log, "a"));
    stack.push(recording(log, "b"));
    stack.pop();
    stack.push(recording(log, "c"));

    stack.apply_pending();
    CHECK_EQ(log.joined(), "a:enter a:pause b:enter b:exit a:resume a:pause c:enter");
    CHECK_EQ(stack.size(), 2u);
    CHECK_EQ(stack.top()->name, std::string("c"));
    CHECK(!stack.has_pending());
}

// Everything an empty or half-built stack can be asked. Each of these is a
// place where reaching into an empty vector would look like it worked.
D1_TEST(scene_stack_answers_safely_when_there_is_nothing_in_it) {
    SceneStack stack;

    CHECK(stack.empty());
    CHECK_EQ(stack.size(), 0u);
    CHECK(stack.top() == nullptr);
    CHECK(static_cast<const SceneStack&>(stack).top() == nullptr);
    CHECK(stack.at(0) == nullptr);
    CHECK_EQ(stack.updating_count(), 0u);
    CHECK_EQ(stack.drawing_count(), 0u);

    // None of these may reach into the vector.
    stack.pop();
    stack.apply_pending();
    stack.update(0.016f);
    stack.fixed_update(0.016f);
    stack.draw(0.0f);
    CHECK(stack.empty());

    // A scene with no callbacks at all is legal -- a loading screen that only
    // waits, or a placeholder.
    stack.push(Scene{ .name = "silent" });
    stack.update(0.016f);
    stack.draw(0.0f);
    CHECK_EQ(stack.size(), 1u);
    REQUIRE(stack.at(0) != nullptr);
    CHECK_EQ(stack.at(0)->name, std::string("silent"));
    CHECK(stack.at(1) == nullptr);
}

// A scene that pops itself from on_enter is the shortest-lived thing the stack
// can be asked to hold, and the place where applying changes recursively would
// iterate a vector while it grew.
D1_TEST(scene_stack_a_scene_that_leaves_during_on_enter_is_carried_out_next_boundary) {
    Log        log;
    SceneStack stack;

    Scene flash{ .name     = "flash",
                 .on_enter = [&] { log.add("flash:enter"); stack.pop(); },
                 .on_exit  = [&] { log.add("flash:exit"); } };
    stack.push(std::move(flash));

    stack.apply_pending();
    CHECK_EQ(log.joined(), "flash:enter");
    CHECK_EQ(stack.size(), 1u);     // the pop it asked for is queued
    CHECK(stack.has_pending());

    stack.apply_pending();
    CHECK_EQ(log.joined(), "flash:enter flash:exit");
    CHECK(stack.empty());
}

// The fixed step reaches the same scenes as update, and is called once per
// step rather than once per frame -- so a frame with three steps runs a
// scene's fixed_update three times and its update once.
D1_TEST(scene_stack_fixed_update_reaches_the_same_scenes_as_update) {
    Log        log;
    SceneStack stack;

    stack.push(recording(log, "world"));
    stack.apply_pending();
    log.clear();

    stack.update(0.016f);
    for (int i = 0; i < 3; ++i) stack.fixed_update(1.0f / 60.0f);

    CHECK_EQ(log.joined(), "world:update world:fixed world:fixed world:fixed");
}
