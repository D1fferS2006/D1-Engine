// d1/core/event.h
//
// What it does: holds a list of callbacks and calls them all when something
// happens.
//
// Why it exists: so the thing that detects an event doesn't need to know who
// cares about it. A door announces that it opened; the audio system, the quest
// log and the achievement tracker each subscribed, and the door knows none of
// them.
//
// How it connects: built on SlotMap, so unsubscribing is safe even if the
// handle is kept around after the fact.
//
// Known limitation: subscribing or unsubscribing from *inside* a callback
// while emit() is running is not safe yet — the listener list is being walked
// at the time. Worth fixing with a deferred queue if it ever actually bites.

#pragma once

#include "d1/core/slot_map.h"

#include <functional>
#include <utility>

namespace d1 {

template <typename... Args>
class Event {
public:
    using Callback = std::function<void(Args...)>;

    Handle subscribe(Callback callback) { return listeners_.insert(std::move(callback)); }
    bool   unsubscribe(Handle handle)   { return listeners_.remove(handle); }

    size_t listener_count() const { return listeners_.size(); }
    void   clear()                { listeners_.clear(); }

    void emit(Args... args) {
        listeners_.for_each([&](Handle, Callback& callback) { callback(args...); });
    }

private:
    SlotMap<Callback> listeners_;
};

}  // namespace d1
