// tests/math/noise_test.cpp
//
// Noise is judged by eye, but the things that make it *usable* are testable:
// it must be deterministic, smooth, centred on zero, and it must actually
// reach the range it claims. A noise function that quietly only spans half its
// stated range makes every terrain built on it flat.

#include "d1/core/random.h"
#include "d1/math/noise.h"
#include "tests/test.h"

using namespace d1;

D1_TEST(noise_is_deterministic) {
    // Not a nicety. A world generated from a seed has to come back identical,
    // and a bug in generated terrain has to be reproducible.
    CHECK_EQ(perlin_2d(Vec2{ 3.7f, -2.1f }, 5), perlin_2d(Vec2{ 3.7f, -2.1f }, 5));
    CHECK_EQ(simplex_3d(Vec3{ 1.5f, 9.2f, -4.0f }, 7), simplex_3d(Vec3{ 1.5f, 9.2f, -4.0f }, 7));
    CHECK_EQ(worley_2d(Vec2{ -8.3f, 0.5f }, 2), worley_2d(Vec2{ -8.3f, 0.5f }, 2));
    CHECK_EQ(value_noise_3d(Vec3{ 0.1f, 0.2f, 0.3f }), value_noise_3d(Vec3{ 0.1f, 0.2f, 0.3f }));
}

D1_TEST(noise_seeds_give_different_fields) {
    int differences = 0;
    for (int i = 0; i < 50; ++i) {
        const Vec2 p{ float(i) * 0.37f, float(i) * -0.21f };
        if (perlin_2d(p, 1) != perlin_2d(p, 2)) ++differences;
    }
    CHECK_GT(differences, 45);
}

D1_TEST(noise_handles_negative_coordinates) {
    // The trap: int() truncates toward zero, so int(-0.5f) is 0 when the cell
    // containing -0.5 is -1. Getting it wrong mirrors the whole field about the
    // origin, which looks plausible until something spans it.
    for (int i = 1; i <= 200; ++i) {
        const float t = float(i) * 0.037f;
        CHECK(!nearly_equal(perlin_2d(Vec2{ t, 0.3f }), perlin_2d(Vec2{ -t, 0.3f }), 1e-6f));
    }
    // And it still behaves down there: smooth, in range, not constant.
    float lowest = 1.0f;
    float highest = -1.0f;
    for (int i = 0; i < 400; ++i) {
        const float v = perlin_2d(Vec2{ -100.0f + float(i) * 0.13f, -55.5f });
        lowest = min(lowest, v);
        highest = max(highest, v);
    }
    CHECK_LT(lowest, -0.3f);
    CHECK_GT(highest, 0.3f);
}

D1_TEST(noise_is_smooth) {
    // The whole point. Nearby points must give nearby values, or it is static
    // rather than noise.
    Random rng(3);
    for (int i = 0; i < 20000; ++i) {
        const Vec2 p{ rng.range(-100, 100), rng.range(-100, 100) };
        const Vec2 q = p + Vec2{ 0.001f, 0.001f };
        CHECK_LT(std::fabs(perlin_2d(p) - perlin_2d(q)), 0.02f);
        CHECK_LT(std::fabs(value_noise_2d(p) - value_noise_2d(q)), 0.02f);
        CHECK_LT(std::fabs(simplex_2d(p) - simplex_2d(q)), 0.02f);
        CHECK_LT(std::fabs(worley_2d(p) - worley_2d(q)), 0.02f);
    }
}

D1_TEST(noise_perlin_is_zero_at_every_lattice_point) {
    // A sharp check that the gradients are right: gradient noise is the dot
    // product of a direction with an offset, and at a lattice point that offset
    // is zero. It is also *why* perlin has no blocky look — the extremes fall
    // between the lattice points, not on them.
    for (int x = -6; x <= 6; ++x) {
        for (int y = -6; y <= 6; ++y) {
            CHECK_NEAR(perlin_2d(Vec2{ float(x), float(y) }), 0.0f, 1e-5);
            for (int z = -2; z <= 2; ++z) {
                CHECK_NEAR(perlin_3d(Vec3{ float(x), float(y), float(z) }), 0.0f, 1e-5);
            }
        }
    }
}

D1_TEST(noise_fills_the_range_it_claims) {
    // Both halves matter. Exceeding the range breaks anything that trusts it;
    // falling short of it quietly flattens every terrain built on top.
    Random rng(11);
    float perlin_lo = 1.0f, perlin_hi = -1.0f;
    float simplex_lo = 1.0f, simplex_hi = -1.0f;
    float value_lo = 1.0f, value_hi = -1.0f;
    float perlin3_lo = 1.0f, perlin3_hi = -1.0f;
    float simplex3_lo = 1.0f, simplex3_hi = -1.0f;
    double perlin_sum = 0.0;

    const int samples = 120000;
    for (int i = 0; i < samples; ++i) {
        const Vec2 p{ rng.range(-500, 500), rng.range(-500, 500) };
        const Vec3 q{ rng.range(-200, 200), rng.range(-200, 200), rng.range(-200, 200) };

        const float perlin = perlin_2d(p);
        perlin_lo = min(perlin_lo, perlin);
        perlin_hi = max(perlin_hi, perlin);
        perlin_sum += double(perlin);

        simplex_lo = min(simplex_lo, simplex_2d(p));
        simplex_hi = max(simplex_hi, simplex_2d(p));
        value_lo = min(value_lo, value_noise_2d(p));
        value_hi = max(value_hi, value_noise_2d(p));
        perlin3_lo = min(perlin3_lo, perlin_3d(q));
        perlin3_hi = max(perlin3_hi, perlin_3d(q));
        simplex3_lo = min(simplex3_lo, simplex_3d(q));
        simplex3_hi = max(simplex3_hi, simplex_3d(q));
    }

    // Nothing escapes.
    CHECK_GE(perlin_lo, -1.0f);   CHECK_LE(perlin_hi, 1.0f);
    CHECK_GE(simplex_lo, -1.0f);  CHECK_LE(simplex_hi, 1.0f);
    CHECK_GE(value_lo, -1.0f);    CHECK_LE(value_hi, 1.0f);
    CHECK_GE(perlin3_lo, -1.0f);  CHECK_LE(perlin3_hi, 1.0f);
    CHECK_GE(simplex3_lo, -1.0f); CHECK_LE(simplex3_hi, 1.0f);

    // And everything still reaches most of the way to both ends.
    //
    // The 3D perlin bound is looser on purpose, and it is not a weaker
    // function: an extreme needs every surrounding gradient to line up, and a
    // 3D cell has eight corners to a square's four, so extremes are simply
    // rarer per sample. Measured over this many samples it reaches about 0.83;
    // over two million it reaches 0.95. The bound is set to what this sample
    // count actually supports rather than to what looks tidy.
    CHECK_LT(perlin_lo, -0.9f);   CHECK_GT(perlin_hi, 0.9f);
    CHECK_LT(simplex_lo, -0.9f);  CHECK_GT(simplex_hi, 0.9f);
    CHECK_LT(value_lo, -0.9f);    CHECK_GT(value_hi, 0.9f);
    CHECK_LT(perlin3_lo, -0.8f);  CHECK_GT(perlin3_hi, 0.8f);
    CHECK_LT(simplex3_lo, -0.9f); CHECK_GT(simplex3_hi, 0.9f);

    // Centred on zero. A bias would tilt every heightmap built on it.
    CHECK_NEAR(perlin_sum / double(samples), 0.0, 0.01);
}

D1_TEST(noise_worley_returns_a_distance) {
    Random rng(5);
    for (int i = 0; i < 20000; ++i) {
        const Vec2 p{ rng.range(-50, 50), rng.range(-50, 50) };
        const float d = worley_2d(p);
        CHECK_GE(d, 0.0f);
        CHECK_LE(d, 1.3f);  // measured maximum is about 1.17

        // The second-nearest feature can never be nearer than the nearest, and
        // the nearest has to agree with the plain function.
        const Vec2 pair = worley_f1f2_2d(p);
        CHECK_GE(pair.y, pair.x - 1e-5f);
        CHECK_NEAR(pair.x, d, 1e-5);
    }
    for (int i = 0; i < 2000; ++i) {
        const Vec3 p{ rng.range(-30, 30), rng.range(-30, 30), rng.range(-30, 30) };
        CHECK_GE(worley_3d(p), 0.0f);
        CHECK_LE(worley_3d(p), 1.5f);
    }
}

D1_TEST(noise_fractals_stay_in_their_stated_ranges) {
    Random rng(13);
    for (int i = 0; i < 20000; ++i) {
        const Vec2 p{ rng.range(-200, 200), rng.range(-200, 200) };

        const float f = fbm_2d(p, FractalSettings{ .octaves = 6 });
        CHECK_GE(f, -1.0f);
        CHECK_LE(f, 1.0f);

        // These two fold the noise, so they are one-sided by construction.
        const float t = turbulence_2d(p, FractalSettings{ .octaves = 5 });
        CHECK_GE(t, 0.0f);
        CHECK_LE(t, 1.0f);

        const float r = ridged_2d(p, FractalSettings{ .octaves = 5 });
        CHECK_GE(r, 0.0f);
        CHECK_LE(r, 1.0f);
    }
}

D1_TEST(noise_more_octaves_add_detail_without_changing_the_shape) {
    // The broad shape has to survive the extra octaves: they are meant to add
    // detail to the same landscape, not replace it with a different one.
    Random rng(21);
    double agreement = 0.0;
    const int samples = 4000;
    for (int i = 0; i < samples; ++i) {
        const Vec2 p{ rng.range(-100, 100), rng.range(-100, 100) };
        const float one = fbm_2d(p, FractalSettings{ .octaves = 1 });
        const float six = fbm_2d(p, FractalSettings{ .octaves = 6 });
        if ((one > 0.0f) == (six > 0.0f)) agreement += 1.0;
    }
    CHECK_GT(agreement / double(samples), 0.7);
}

D1_TEST(noise_octaves_add_detail_relative_to_the_amplitude_they_leave) {
    // Measuring this naively gets the wrong answer, and the wrong answer is
    // interesting. The raw size of a small step barely changes with octaves,
    // because fbm divides by the total amplitude: adding octaves moves energy
    // out of the base layer into the fine ones rather than piling it on top.
    // So the field gets *quieter* overall even as it gains detail.
    //
    // The honest measure is therefore step size relative to the field's own
    // spread, and that does rise with every octave added.
    const auto measure = [](int octaves, double& spread, double& step) {
        Random rng(21);
        double sum = 0.0, sum_squares = 0.0, roughness = 0.0;
        const int samples = 4000;
        for (int i = 0; i < samples; ++i) {
            const Vec2 p{ rng.range(-100, 100), rng.range(-100, 100) };
            const float v = fbm_2d(p, FractalSettings{ .octaves = octaves });
            sum += v;
            sum_squares += double(v) * v;
            roughness += std::fabs(
                v - fbm_2d(p + Vec2{ 0.05f, 0.0f }, FractalSettings{ .octaves = octaves }));
        }
        const double mean = sum / samples;
        spread = std::sqrt(sum_squares / samples - mean * mean);
        step = roughness / samples;
    };

    double spread_one, step_one, spread_six, step_six;
    measure(1, spread_one, step_one);
    measure(6, spread_six, step_six);

    // Quieter overall...
    CHECK_LT(spread_six, spread_one);
    // ...but more detail per unit of amplitude. Measured: about 0.12 against 0.21.
    CHECK_GT(step_six / spread_six, (step_one / spread_one) * 1.3);
}

D1_TEST(noise_fractal_settings_do_what_they_say) {
    Random rng(77);
    float rough = 0.0f;
    float smooth = 0.0f;
    for (int i = 0; i < 2000; ++i) {
        const Vec2 p{ rng.range(-100, 100), rng.range(-100, 100) };
        const Vec2 q = p + Vec2{ 0.05f, 0.0f };
        // A higher gain keeps more of each fine octave, so the result is
        // rougher at the same number of octaves.
        rough += std::fabs(fbm_2d(p, { .octaves = 5, .gain = 0.8f }) -
                           fbm_2d(q, { .octaves = 5, .gain = 0.8f }));
        smooth += std::fabs(fbm_2d(p, { .octaves = 5, .gain = 0.2f }) -
                            fbm_2d(q, { .octaves = 5, .gain = 0.2f }));
    }
    CHECK_GT(rough, smooth);

    // Zero octaves is a degenerate request, not a crash or a divide by zero.
    CHECK_EQ(fbm_2d(Vec2{ 1, 2 }, { .octaves = 0 }), 0.0f);
    CHECK_EQ(ridged_2d(Vec2{ 1, 2 }, { .octaves = 0 }), 0.0f);
}
