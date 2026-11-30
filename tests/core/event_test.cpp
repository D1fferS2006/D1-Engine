// tests/core/event_test.cpp
//
// Event is a list of callbacks built on SlotMap, so the interesting cases are
// the ones about who gets called and who stops getting called.

#include "d1/core/event.h"
#include "tests/test.h"

#include <string>

using d1::Event;
using d1::Handle;

D1_TEST(event_starts_with_no_listeners) {
    Event<> event;
    CHECK_EQ(event.listener_count(), 0u);
    event.emit();  // emitting into the void is fine, not a crash
}

D1_TEST(event_calls_a_listener) {
    Event<int> event;
    int seen = 0;
    event.subscribe([&](int value) { seen = value; });

    event.emit(11);
    CHECK_EQ(seen, 11);
}

D1_TEST(event_calls_every_listener) {
    Event<> event;
    int calls = 0;
    event.subscribe([&] { ++calls; });
    event.subscribe([&] { ++calls; });
    event.subscribe([&] { ++calls; });

    CHECK_EQ(event.listener_count(), 3u);
    event.emit();
    CHECK_EQ(calls, 3);
}

D1_TEST(event_passes_several_arguments) {
    Event<int, std::string> event;
    int number = 0;
    std::string text;
    event.subscribe([&](int n, std::string s) {
        number = n;
        text = std::move(s);
    });

    event.emit(5, "door opened");
    CHECK_EQ(number, 5);
    CHECK_EQ(text, "door opened");
}

D1_TEST(event_unsubscribe_stops_the_calls) {
    Event<> event;
    int kept = 0;
    int dropped = 0;
    event.subscribe([&] { ++kept; });
    const Handle handle = event.subscribe([&] { ++dropped; });

    event.emit();
    CHECK(event.unsubscribe(handle));
    event.emit();

    CHECK_EQ(event.listener_count(), 1u);
    CHECK_EQ(kept, 2);
    CHECK_EQ(dropped, 1);  // called once, before it left
}

D1_TEST(event_unsubscribing_twice_is_harmless) {
    Event<> event;
    const Handle handle = event.subscribe([] {});

    CHECK(event.unsubscribe(handle));
    // The handle is stale now. This is the SlotMap generation check earning its
    // keep: a second unsubscribe is a clean false, not a removal of whoever
    // took that slot next.
    CHECK(!event.unsubscribe(handle));
}

D1_TEST(event_unsubscribing_does_not_disturb_a_later_subscriber) {
    Event<> event;
    const Handle first = event.subscribe([] {});
    event.unsubscribe(first);

    int calls = 0;
    event.subscribe([&] { ++calls; });  // reuses the slot first just freed

    CHECK(!event.unsubscribe(first));   // must not remove the new one
    event.emit();
    CHECK_EQ(calls, 1);
}

D1_TEST(event_clear_removes_everyone) {
    Event<> event;
    int calls = 0;
    event.subscribe([&] { ++calls; });
    event.subscribe([&] { ++calls; });

    event.clear();
    event.emit();

    CHECK_EQ(event.listener_count(), 0u);
    CHECK_EQ(calls, 0);
}
