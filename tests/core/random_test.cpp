// tests/core/random_test.cpp
//
// The property that matters is reproducibility: the same seed must give the
// same sequence, or "it only crashes sometimes" stays unreproducible forever.
// The rest is bounds checking.

#include "d1/core/random.h"
#include "tests/test.h"

using d1::Random;

D1_TEST(random_same_seed_gives_the_same_sequence) {
    Random a(12345);
    Random b(12345);
    for (int i = 0; i < 100; ++i) CHECK_EQ(a.next_u32(), b.next_u32());
}

D1_TEST(random_seed_with_resets_the_sequence) {
    Random r(999);
    const uint32_t first = r.next_u32();
    r.next_u32();
    r.next_u32();

    r.seed_with(999);
    CHECK_EQ(r.next_u32(), first);
}

D1_TEST(random_different_seeds_give_different_sequences) {
    Random a(1);
    Random b(2);

    // Any single draw could collide by chance; ten identical ones in a row
    // would mean the seed is being ignored.
    bool any_different = false;
    for (int i = 0; i < 10; ++i) {
        if (a.next_u32() != b.next_u32()) any_different = true;
    }
    CHECK(any_different);
}

D1_TEST(random_float_stays_in_unit_range) {
    Random r(7);
    for (int i = 0; i < 10000; ++i) {
        const float v = r.next_float();
        CHECK_GE(v, 0.0f);
        CHECK_LT(v, 1.0f);
    }
}

D1_TEST(random_double_stays_in_unit_range) {
    Random r(7);
    for (int i = 0; i < 10000; ++i) {
        const double v = r.next_double();
        CHECK_GE(v, 0.0);
        CHECK_LT(v, 1.0);
    }
}

D1_TEST(random_range_stays_within_bounds) {
    Random r(31337);
    for (int i = 0; i < 10000; ++i) {
        const float v = r.range(-5.0f, 2.5f);
        CHECK_GE(v, -5.0f);
        CHECK_LE(v, 2.5f);
    }
}

D1_TEST(random_range_int_is_inclusive_at_both_ends) {
    Random r(4);
    bool saw_low = false;
    bool saw_high = false;

    for (int i = 0; i < 10000; ++i) {
        const int v = r.range_int(1, 6);
        CHECK_GE(v, 1);
        CHECK_LE(v, 6);
        if (v == 1) saw_low = true;
        if (v == 6) saw_high = true;
    }

    // A die that never rolls a 6 is the classic off-by-one, and it is invisible
    // without this check.
    CHECK(saw_low);
    CHECK(saw_high);
}

D1_TEST(random_range_int_on_a_single_value) {
    Random r(8);
    for (int i = 0; i < 100; ++i) CHECK_EQ(r.range_int(3, 3), 3);
}

D1_TEST(random_chance_at_the_extremes_is_certain) {
    Random r(55);
    for (int i = 0; i < 1000; ++i) {
        CHECK(!r.chance(0.0f));
        CHECK(r.chance(1.0f));
    }
}

D1_TEST(random_chance_is_roughly_fair) {
    // Not a statistics test — just enough to catch a probability that is
    // inverted, ignored, or off by a factor.
    Random r(2024);
    int hits = 0;
    for (int i = 0; i < 10000; ++i) {
        if (r.chance(0.25f)) ++hits;
    }
    CHECK_GT(hits, 2200);
    CHECK_LT(hits, 2800);
}
