// d1/core/random.h
//
// What it does: produces random numbers from a seed.
//
// Why it exists, and why not std::mt19937: the standard library's generators
// are large, slow to seed, and — the part that matters — not guaranteed to
// produce the same sequence across compilers. This one is PCG32, about fifteen
// lines of arithmetic, and identical everywhere.
//
// Seeded matters more than it sounds. The same seed always gives the same
// sequence, which turns "it only crashes sometimes" into a bug that can be
// reproduced on demand.
//
// How it connects: particles, procedural generation, AI variation, and any
// test that wants to be deterministic.

#pragma once

#include <cstdint>

namespace d1 {

class Random {
public:
    explicit Random(uint64_t seed = 0x853c49e6748fea9bULL) { seed_with(seed); }

    void seed_with(uint64_t seed);

    uint32_t next_u32();
    float    next_float();   // [0, 1)
    double   next_double();  // [0, 1)

    float range(float lo, float hi);
    int   range_int(int lo, int hi);  // inclusive at both ends
    bool  chance(float probability);  // probability in 0..1

private:
    uint64_t state_ = 0;
    uint64_t inc_   = 1;
};

}  // namespace d1
