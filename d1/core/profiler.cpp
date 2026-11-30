#include "d1/core/profiler.h"

#include "d1/core/clock.h"

#include <cstring>

namespace d1 {

void Profiler::begin_frame() {
    scopes_.clear();
    open_.clear();
    frame_start_seconds_ = now_seconds();
    in_frame_            = true;
}

void Profiler::end_frame() {
    // Close anything left open rather than carrying it into the next frame. A
    // scope left open is a bug in the caller, but losing every later
    // measurement because of it would hide the thing being looked for.
    while (!open_.empty()) pop();

    frame_ms_ = (now_seconds() - frame_start_seconds_) * 1000.0;
    in_frame_ = false;

    history_[static_cast<size_t>(history_cursor_)] = static_cast<float>(frame_ms_);
    history_cursor_ = (history_cursor_ + 1) % static_cast<int>(history_length);
}

void Profiler::push(const char* name) {
    if (!enabled_ || name == nullptr) return;

    // Scopes are found by name so that the same one entered twice in a frame
    // accumulates instead of appearing twice. There are tens of these, not
    // thousands, so a linear search is cheaper than anything that would
    // replace it — and it keeps the whole class readable.
    size_t index = scopes_.size();
    for (size_t i = 0; i < scopes_.size(); ++i) {
        if (scopes_[i].name == name || std::strcmp(scopes_[i].name, name) == 0) {
            index = i;
            break;
        }
    }
    if (index == scopes_.size()) {
        scopes_.push_back({ name, static_cast<int>(open_.size()), 0, 0.0, 0.0 });
    }

    open_.push_back({ index, now_seconds() });
}

void Profiler::pop() {
    // Deliberately **not** checking enabled_ here, only whether anything is
    // open. Switching the profiler off is a thing a console command does, and
    // it happens mid-frame with scopes already on the stack. If pop() refused
    // to run while disabled, those scopes would never come off — and
    // end_frame()'s "close whatever is still open" loop would spin forever.
    // Found by a mutation that turned into a hang rather than a failure.
    //
    // A scope that was pushed while enabled is therefore always popped, and a
    // pop with nothing open is ignored, which covers the other direction.
    if (open_.empty()) return;

    const OpenScope open = open_.back();
    open_.pop_back();

    const double elapsed_ms = (now_seconds() - open.start_seconds) * 1000.0;

    ProfileScope& scope = scopes_[open.index];
    scope.inclusive_ms += elapsed_ms;
    scope.calls += 1;

    // Whatever this scope took, its parent spent inside it. That is the whole
    // of how self time works: a parent's own cost is what is left after its
    // children are taken out, and it is why the self times add up to the frame
    // rather than counting the nested time once per level.
    if (!open_.empty()) scopes_[open_.back().index].child_ms += elapsed_ms;
}

}  // namespace d1
