#include "d1/game/scene_stack.h"

#include <utility>

namespace d1::game {

// Marks a visit for as long as it is alive, so apply_pending() knows not to
// change the vector a loop above it is walking. A guard object rather than two
// assignments, because a callback that throws or returns early must still
// clear it -- and because there are three loops that need the same thing.
struct SceneStack::Visit {
    explicit Visit(SceneStack& stack) : stack_(stack) { stack_.visiting_ = true; }
    ~Visit() { stack_.visiting_ = false; }
    Visit(const Visit&)            = delete;
    Visit& operator=(const Visit&) = delete;
    SceneStack& stack_;
};

namespace {

// Walks down from the top while each scene says the one below it still counts,
// and returns how many scenes from the bottom are reached. `flag` picks which
// of the two questions is being asked.
template <typename Fn>
std::size_t reached_from_top(const std::vector<Scene>& scenes, Fn flag) {
    if (scenes.empty()) return 0;

    std::size_t count = 1;
    // The top scene is always reached. From there, each scene lets the one
    // below it in — so the loop reads the flag on the scene above, never on
    // the scene being admitted. Getting that backwards is the difference
    // between a pause menu that shows the world and one that hides it.
    //
    // **It stops at 1, not at 0, and that bound is load-bearing.** The bottom
    // scene has nothing below it to admit, so reading its flag would add a
    // scene that is not there — and `size() - count` then underflows a size_t
    // into an enormous number, after which the visit loop runs zero times and
    // the whole stack silently stops drawing. Nothing exercised it until a
    // mutation walked one step further, because every test had left the bottom
    // scene's flags alone.
    for (std::size_t i = scenes.size(); i-- > 1;) {
        if (!flag(scenes[i])) break;
        ++count;
    }
    return count;
}

}  // namespace

void SceneStack::push(Scene scene) {
    pending_.push_back({ Change::Push, std::move(scene) });
}

void SceneStack::pop() {
    pending_.push_back({ Change::Pop, Scene{} });
}

void SceneStack::replace(Scene scene) {
    pending_.push_back({ Change::Replace, std::move(scene) });
}

void SceneStack::clear() {
    pending_.push_back({ Change::Clear, Scene{} });
}

void SceneStack::do_push(Scene scene) {
    // The scene being covered is paused, not exited. It is still on the stack
    // and will resume; a game that tore its level down here would have nothing
    // to come back to.
    if (!scenes_.empty() && scenes_.back().on_pause) scenes_.back().on_pause();

    scenes_.push_back(std::move(scene));
    if (scenes_.back().on_enter) scenes_.back().on_enter();
}

void SceneStack::do_pop() {
    if (scenes_.empty()) return;

    // on_exit runs while the scene is still on the stack. That mirrors
    // on_enter, which fires after the push — so **both callbacks see
    // themselves on the stack**, and either one may call top() or size() and
    // get an answer that includes itself. It is also why the callback is not
    // being destroyed while it runs.
    if (scenes_.back().on_exit) scenes_.back().on_exit();
    scenes_.pop_back();

    if (!scenes_.empty() && scenes_.back().on_resume) scenes_.back().on_resume();
}

void SceneStack::apply_pending() {
    // A scene callback may call this — it is a public function and nothing
    // stops it — and doing so from inside update() or draw() would erase
    // entries from the vector those are iterating, under their feet. So while
    // a visit is running this does nothing at all, and the change stays
    // pending for the boundary it was always going to land on.
    if (visiting_) return;

    // Taken by value and cleared first, because a callback fired below may ask
    // for another change — a scene whose on_enter immediately pops itself, for
    // instance. Those land in the now-empty pending_ and are carried out on the
    // next boundary rather than being spliced into the middle of this loop,
    // which would be iterating a vector while it grew.
    std::vector<Pending> changes;
    changes.swap(pending_);

    for (Pending& change : changes) {
        switch (change.change) {
            case Change::Push:
                do_push(std::move(change.scene));
                break;
            case Change::Pop:
                do_pop();
                break;
            case Change::Replace:
                do_pop();
                do_push(std::move(change.scene));
                break;
            case Change::Clear:
                while (!scenes_.empty()) do_pop();
                break;
        }
    }
}

void SceneStack::update(float dt) {
    apply_pending();

    const std::size_t count = updating_count();
    // Bottom-up, so a scene that pushes another during its update does not get
    // the new one called in the same frame -- the push is pending until the
    // next boundary, and `count` was read before any of this ran.
    const std::size_t first = scenes_.size() - count;
    const Visit       visit(*this);
    for (std::size_t i = first; i < scenes_.size(); ++i) {
        if (scenes_[i].update) scenes_[i].update(dt);
    }
}

void SceneStack::fixed_update(float dt) {
    apply_pending();

    const std::size_t count = updating_count();
    const std::size_t first = scenes_.size() - count;
    const Visit       visit(*this);
    for (std::size_t i = first; i < scenes_.size(); ++i) {
        if (scenes_[i].fixed_update) scenes_[i].fixed_update(dt);
    }
}

void SceneStack::draw(float alpha) {
    apply_pending();

    const std::size_t count = drawing_count();
    const std::size_t first = scenes_.size() - count;
    const Visit       visit(*this);
    // Bottom-up: the top scene draws last and so ends up on top. A pause menu
    // drawn before the world it covers is invisible, which is a bug that looks
    // like the menu never opened.
    for (std::size_t i = first; i < scenes_.size(); ++i) {
        if (scenes_[i].draw) scenes_[i].draw(alpha);
    }
}

Scene* SceneStack::top() {
    return scenes_.empty() ? nullptr : &scenes_.back();
}

const Scene* SceneStack::top() const {
    return scenes_.empty() ? nullptr : &scenes_.back();
}

Scene* SceneStack::at(std::size_t index) {
    return index < scenes_.size() ? &scenes_[index] : nullptr;
}

const Scene* SceneStack::at(std::size_t index) const {
    return index < scenes_.size() ? &scenes_[index] : nullptr;
}

std::size_t SceneStack::updating_count() const {
    return reached_from_top(scenes_, [](const Scene& s) { return s.update_below; });
}

std::size_t SceneStack::drawing_count() const {
    return reached_from_top(scenes_, [](const Scene& s) { return s.draw_below; });
}

}  // namespace d1::game
