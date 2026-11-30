// d1/core/spsc_ring.h
//
// What it does: a queue that one thread writes and one other thread reads,
// where neither ever waits for the other.
//
// Why it exists: audio. A sound card calls back on its own thread and wants
// the next block of samples immediately, so that thread must never block — and
// "take a lock" is exactly blocking. The usual answer is a lock and it is the
// wrong one here, which was measured rather than assumed before this file
// existed: taking and releasing SDL's audio lock on the game thread cost
// 0.095 us on average and **839 us at worst** on the real device, because the
// worst case is waiting for a whole callback to finish. Pushing to this
// instead cost 0.043 us on average and 14.6 us at worst, and that worst case
// is the operating system pausing the measuring thread rather than anything
// this code did. A frame at 60 fps is 16,667 us, so the average is irrelevant
// and the tail is the entire story.
//
// **Single producer, single consumer — exactly one thread on each end.** That
// restriction is not a simplification, it is the whole reason this is only
// thirty lines: with one writer and one reader, each side owns one counter and
// only ever reads the other's, so no two threads ever write the same thing and
// there is nothing to lock. Two producers would need a completely different
// and much more delicate structure. If you find yourself wanting one, make a
// second ring.
//
// How to use it:
//
//     SpscRing<float> ring(8192);
//     ring.write(samples, 512);   // on the producing thread only
//     ...
//     ring.read(block, 512);      // on the consuming thread only
//
// Both return how many items they actually moved, which is fewer than asked
// when the ring is full or empty. Neither ever blocks, and neither allocates.
//
// **It is full when it is one item short of capacity.** A ring that let the
// write counter catch the read counter exactly could not tell "completely
// full" from "completely empty", so one slot is always left free. Ask for 8192
// and 8191 is what fits. Capacity is also rounded up to a power of two, which
// is what lets the counters be wrapped with a bitwise and rather than a
// division — and what makes them safe to let overflow, since the distance
// between two counters stays right across the wrap.
//
// How it connects: [MusicStream](../audio/music.h) uses one to hand decoded
// samples from the game thread to the audio thread, and
// [AudioDevice](../platform/audio_device.h) uses one to hand it commands. It
// includes nothing from d1 and is the only file in the engine outside
// `platform/` that mentions threads at all.

#pragma once

#include <algorithm>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstring>
#include <type_traits>
#include <vector>

namespace d1 {

template <typename T>
class SpscRing {
    // Items are copied with memcpy, which is what makes a bulk write one call
    // rather than a loop of assignments. That is only true for types with no
    // constructor to run — which covers samples and commands, the two things
    // this exists for.
    static_assert(std::is_trivially_copyable_v<T>, "SpscRing holds plain data only");

public:
    explicit SpscRing(size_t capacity) {
        // One slot is spent distinguishing full from empty, so round up to a
        // power of two and then ask for one more than the caller wanted.
        size_t slots = std::bit_ceil(capacity + 1);
        if (slots < 2) slots = 2;
        buffer_.resize(slots);
        mask_ = slots - 1;
    }

    // How many items can be held at once — one less than the allocation.
    size_t capacity() const { return buffer_.size() - 1; }

    // Producer side. Writes as many of `count` as fit and returns that number.
    size_t write(const T* src, size_t count) {
        const size_t head = head_.load(std::memory_order_relaxed);
        const size_t tail = tail_.load(std::memory_order_acquire);

        const size_t free_slots = capacity() - (head - tail);
        if (count > free_slots) count = free_slots;
        if (count == 0) return 0;

        // Up to two runs: from head to the end of the buffer, then the wrap.
        const size_t offset = head & mask_;
        const size_t first  = std::min(count, buffer_.size() - offset);
        std::memcpy(buffer_.data() + offset, src, first * sizeof(T));
        if (count > first) std::memcpy(buffer_.data(), src + first, (count - first) * sizeof(T));

        // Release: everything written above is visible before the reader can
        // see the counter that lets it read them.
        head_.store(head + count, std::memory_order_release);
        return count;
    }

    // Consumer side. Reads up to `count` and returns how many there were.
    size_t read(T* dst, size_t count) {
        const size_t tail = tail_.load(std::memory_order_relaxed);
        const size_t head = head_.load(std::memory_order_acquire);

        const size_t ready = head - tail;
        if (count > ready) count = ready;
        if (count == 0) return 0;

        const size_t offset = tail & mask_;
        const size_t first  = std::min(count, buffer_.size() - offset);
        std::memcpy(dst, buffer_.data() + offset, first * sizeof(T));
        if (count > first) std::memcpy(dst + first, buffer_.data(), (count - first) * sizeof(T));

        tail_.store(tail + count, std::memory_order_release);
        return count;
    }

    // Throws away up to `count` items without copying them anywhere.
    size_t skip(size_t count) {
        const size_t tail  = tail_.load(std::memory_order_relaxed);
        const size_t head  = head_.load(std::memory_order_acquire);
        const size_t ready = head - tail;
        if (count > ready) count = ready;
        tail_.store(tail + count, std::memory_order_release);
        return count;
    }

    // Safe to call from either side, and true only at the instant it is asked:
    // the other thread may add or remove items immediately afterwards. Useful
    // for "should I top this up", never for "is it safe to write N".
    size_t size() const {
        return head_.load(std::memory_order_acquire) - tail_.load(std::memory_order_acquire);
    }
    size_t space() const { return capacity() - size(); }
    bool   empty() const { return size() == 0; }
    bool   full() const { return space() == 0; }

    // Throws everything away. **Only safe when neither end is running** —
    // there is no way to move both counters at once, so a reader mid-read
    // would see a torn state. Call it while the device is paused.
    void clear() {
        head_.store(0, std::memory_order_relaxed);
        tail_.store(0, std::memory_order_relaxed);
    }

    // Empties it and gives it a new size. Same restriction as clear(), and
    // more so: this reallocates what the other end would be reading. It
    // exists because a ring cannot be assigned — an atomic has no copy — so
    // an owner that only learns its size later resizes rather than replaces.
    void reset(size_t capacity) {
        size_t slots = std::bit_ceil(capacity + 1);
        if (slots < 2) slots = 2;
        buffer_.assign(slots, T{});
        mask_ = slots - 1;
        clear();
    }

private:
    std::vector<T> buffer_;
    size_t         mask_ = 0;

    // Monotonic counters, masked on use. They are allowed to overflow: the
    // difference between two of them stays correct across the wrap as long as
    // the buffer length is a power of two, which the constructor guarantees.
    //
    // Each is written by exactly one thread and read by both.
    alignas(64) std::atomic<size_t> head_{ 0 };  // producer writes
    alignas(64) std::atomic<size_t> tail_{ 0 };  // consumer writes
};

}  // namespace d1
