#include "d1/core/random.h"

namespace d1 {

// PCG32, by Melissa O'Neill. A plain multiply-and-add sequence, whose output
// is then scrambled by an xor-shift and a rotate — the scrambling is what
// makes a very simple generator produce good numbers.
uint32_t Random::next_u32() {
    const uint64_t old = state_;
    state_ = old * 6364136223846793005ULL + inc_;

    const uint32_t xorshifted = static_cast<uint32_t>(((old >> 18u) ^ old) >> 27u);
    const uint32_t rot        = static_cast<uint32_t>(old >> 59u);
    return (xorshifted >> rot) | (xorshifted << ((~rot + 1u) & 31u));
}

void Random::seed_with(uint64_t seed) {
    state_ = 0u;
    inc_   = (seed << 1u) | 1u;  // the increment must be odd
    next_u32();
    state_ += seed;
    next_u32();
}

float Random::next_float() {
    // 24 bits is exactly the precision a float's mantissa holds, so every
    // value produced is distinct and evenly spaced.
    return static_cast<float>(next_u32() >> 8) * (1.0f / 16777216.0f);
}

double Random::next_double() {
    const uint64_t hi = static_cast<uint64_t>(next_u32()) << 21;
    const uint64_t lo = static_cast<uint64_t>(next_u32()) >> 11;
    return static_cast<double>(hi ^ lo) * (1.0 / 9007199254740992.0);
}

float Random::range(float lo, float hi) {
    return lo + next_float() * (hi - lo);
}

int Random::range_int(int lo, int hi) {
    if (hi <= lo) return lo;
    const uint32_t span = static_cast<uint32_t>(hi - lo) + 1u;
    // Modulo skews the distribution very slightly toward the low end. The bias
    // is around one part in four billion divided by the span: invisible for a
    // game, and not worth a rejection loop here.
    return lo + static_cast<int>(next_u32() % span);
}

bool Random::chance(float probability) {
    return next_float() < probability;
}

}  // namespace d1
