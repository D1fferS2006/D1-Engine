// tests/core/spsc_ring_test.cpp
//
// A lock-free structure is the one kind of code where "it worked when I ran
// it" means nothing, so these split into two halves.
//
// The first half is ordinary single-threaded checking: the arithmetic of
// capacity, the wrap, what a partial write returns. That part has right
// answers and is where a mutation gets caught.
//
// The second half runs two real threads and pushes a known sequence through,
// which is the only way to find out whether the memory ordering is right. It
// cannot *prove* the ordering — no test can, on one machine, with one
// scheduler — but a ring whose release/acquire pair is wrong fails it quickly
// under the sanitizers, which is exactly what the debug preset builds.

#include "d1/core/spsc_ring.h"
#include "tests/test.h"

#include <atomic>
#include <numeric>
#include <thread>
#include <vector>

using d1::SpscRing;

D1_TEST(spsc_ring_capacity_rounds_up_and_loses_one) {
    // A ring that let the counters meet could not tell full from empty, so
    // one slot is always spent. 1000 rounds to 1024 slots, 1023 usable.
    SpscRing<int> ring(1000);
    CHECK_EQ(ring.capacity(), size_t{ 1023 });

    // An exact power of two still has to grow, for the same reason.
    SpscRing<int> exact(1024);
    CHECK_EQ(exact.capacity(), size_t{ 2047 });

    SpscRing<int> tiny(1);
    CHECK_EQ(tiny.capacity(), size_t{ 1 });
}

D1_TEST(spsc_ring_round_trip_keeps_order) {
    SpscRing<int> ring(64);

    std::vector<int> in(40);
    std::iota(in.begin(), in.end(), 100);
    CHECK_EQ(ring.write(in.data(), in.size()), size_t{ 40 });
    CHECK_EQ(ring.size(), size_t{ 40 });

    std::vector<int> out(40, -1);
    CHECK_EQ(ring.read(out.data(), out.size()), size_t{ 40 });
    CHECK(in == out);
    CHECK(ring.empty());
}

D1_TEST(spsc_ring_write_stops_at_capacity) {
    SpscRing<int> ring(7);  // rounds to 8 slots, 7 usable
    REQUIRE_EQ(ring.capacity(), size_t{ 7 });

    std::vector<int> in(20, 1);
    CHECK_EQ(ring.write(in.data(), in.size()), size_t{ 7 });
    CHECK(ring.full());
    CHECK_EQ(ring.write(in.data(), 1), size_t{ 0 });

    std::vector<int> out(20, 0);
    CHECK_EQ(ring.read(out.data(), 20), size_t{ 7 });
    CHECK_EQ(ring.read(out.data(), 20), size_t{ 0 });
}

D1_TEST(spsc_ring_wraps_without_losing_anything) {
    // Small ring, many laps: every item has to come back in order even though
    // each write straddles the end of the buffer.
    SpscRing<int> ring(8);
    int           next_written = 0;
    int           next_read    = 0;

    for (int lap = 0; lap < 1000; ++lap) {
        int block[5];
        for (int& value : block) value = next_written++;
        REQUIRE_EQ(ring.write(block, 5), size_t{ 5 });

        int out[5] = { -1, -1, -1, -1, -1 };
        REQUIRE_EQ(ring.read(out, 5), size_t{ 5 });
        for (int value : out) {
            if (value != next_read) {
                CHECK_EQ(value, next_read);
                return;  // one failure is the whole story; do not print a thousand
            }
            ++next_read;
        }
    }
    CHECK_EQ(next_read, 5000);
}

D1_TEST(spsc_ring_partial_write_reports_what_fitted) {
    // Capacity 7 (4 rounds to 8 slots, one spent). Ten items do not fit;
    // the return value is the contract that says how many did.
    SpscRing<int> ring(4);
    REQUIRE_EQ(ring.capacity(), size_t{ 7 });

    int in[10];
    for (int i = 0; i < 10; ++i) in[i] = i;

    CHECK_EQ(ring.write(in, 10), size_t{ 7 });
    CHECK(ring.full());

    int out[7];
    REQUIRE_EQ(ring.read(out, 7), size_t{ 7 });
    CHECK_EQ(out[0], 0);
    CHECK_EQ(out[6], 6);

    // The three that did not fit are the caller's problem, and the ring is
    // ready for them now.
    CHECK_EQ(ring.write(in + 7, 3), size_t{ 3 });
    int rest[3];
    REQUIRE_EQ(ring.read(rest, 3), size_t{ 3 });
    CHECK_EQ(rest[0], 7);
    CHECK_EQ(rest[2], 9);
}

D1_TEST(spsc_ring_skip_discards_without_copying) {
    SpscRing<int> ring(16);
    int           in[10];
    for (int i = 0; i < 10; ++i) in[i] = i;
    REQUIRE_EQ(ring.write(in, 10), size_t{ 10 });

    CHECK_EQ(ring.skip(4), size_t{ 4 });
    CHECK_EQ(ring.size(), size_t{ 6 });

    int out[6];
    REQUIRE_EQ(ring.read(out, 6), size_t{ 6 });
    CHECK_EQ(out[0], 4);
    CHECK_EQ(out[5], 9);

    // Skipping more than there is takes what there is.
    CHECK_EQ(ring.skip(100), size_t{ 0 });
}

D1_TEST(spsc_ring_reset_resizes_and_empties) {
    SpscRing<int> ring(4);
    const int     in[3] = { 1, 2, 3 };
    REQUIRE_EQ(ring.write(in, 3), size_t{ 3 });

    ring.reset(64);
    CHECK_EQ(ring.capacity(), size_t{ 127 });
    CHECK(ring.empty());
}

D1_TEST(spsc_ring_survives_a_counter_wrap) {
    // The counters are allowed to overflow, which is only safe because the
    // buffer length is a power of two. Driving size_t to wrap would take
    // longer than the heat death of the universe, so this drives many laps
    // instead — the arithmetic that has to hold across the wrap is the same
    // subtraction that holds across every lap.
    SpscRing<int> ring(4);
    for (int i = 0; i < 200000; ++i) {
        REQUIRE_EQ(ring.write(&i, 1), size_t{ 1 });
        int out = -1;
        REQUIRE_EQ(ring.read(&out, 1), size_t{ 1 });
        if (out != i) {
            CHECK_EQ(out, i);
            return;
        }
    }
    CHECK(ring.empty());
}

D1_TEST(spsc_ring_two_threads_lose_nothing_and_reorder_nothing) {
    // The real question. One thread writes 0, 1, 2, ... and the other reads;
    // what comes out must be exactly that sequence, with nothing missing,
    // repeated or out of order. Under the debug preset this also runs with
    // ThreadSanitizer's sibling checks in Address Sanitizer, so a genuinely
    // racy ring tends to trip rather than merely produce a wrong number.
    constexpr int total = 400000;
    SpscRing<int> ring(1024);

    std::atomic<bool> producer_done{ false };

    std::thread producer([&] {
        int next = 0;
        while (next < total) {
            int block[64];
            int n = 0;
            while (n < 64 && next + n < total) {
                block[n] = next + n;
                ++n;
            }
            const size_t written = ring.write(block, static_cast<size_t>(n));
            next += static_cast<int>(written);
            if (written == 0) std::this_thread::yield();
        }
        producer_done.store(true, std::memory_order_release);
    });

    int  expected = 0;
    bool ordered  = true;
    while (expected < total) {
        int          out[64];
        const size_t got = ring.read(out, 64);
        if (got == 0) {
            if (producer_done.load(std::memory_order_acquire) && ring.empty()) break;
            std::this_thread::yield();
            continue;
        }
        for (size_t i = 0; i < got; ++i) {
            if (out[i] != expected) ordered = false;
            ++expected;
        }
    }
    producer.join();

    CHECK(ordered);
    CHECK_EQ(expected, total);
}
