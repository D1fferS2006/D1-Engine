// d1/math/noise.h
//
// What it does: produces numbers that look random but vary *smoothly* — so
// nearby points give nearby values, and the result reads as terrain, cloud,
// wood grain or wave rather than as static.
//
// Why plain random numbers will not do: Random gives independent values, and a
// heightmap built from independent values is noise in the television sense — a
// field of spikes with nothing connecting them. Noise functions give the
// opposite: a value that wanders, with structure at every scale. That is what
// makes procedural anything possible.
//
// Four kinds, and they are genuinely different tools:
//
//   value    lattice values, smoothly interpolated. The simplest, and it shows:
//            the underlying grid is faintly visible. Cheap, fine for detail.
//   perlin   gradient noise. Each lattice point gets a direction rather than a
//            value, which removes most of the grid look. The default choice.
//   simplex  Perlin's own replacement for perlin. Fewer corners to visit, no
//            directional bias, and it scales to higher dimensions better.
//   worley   distance to the nearest of a scattered set of points. Completely
//            unlike the others — it makes cells, cracks, scales and stone.
//
// And the fractal combinations, which is where the character comes from. One
// octave of perlin is a smooth blur; six octaves at halving amplitude is a
// mountain range. fbm, ridged and turbulence are three ways of stacking them.
//
// How it connects: includes easing.h for the fade curve, and vec.h. Terrain,
// the ocean surface, clouds, scattering and texture generation all start here.
//
// Everything is **seeded and deterministic**: the same coordinates and seed
// give the same value on every machine and every run, forever. That is not a
// nicety — a world generated from a seed has to come back identical, and a bug
// in generated terrain has to be reproducible.
//
// Range: perlin, simplex and value noise return roughly -1..1 and are scaled
// so they reach near both ends. fbm returns -1..1; ridged and turbulence
// return 0..1; worley returns a distance from 0 upward. Each says so below.

#pragma once

#include "d1/math/easing.h"
#include "d1/math/scalar.h"
#include "d1/math/vec.h"

#include <cstdint>

namespace d1 {
namespace noise_detail {

// A well-known integer bit-mixer. Deterministic, identical on every compiler,
// and much better distributed than anything hand-rolled — which matters,
// because visible patterns in the hash become visible patterns in the terrain.
constexpr uint32_t mix(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

constexpr uint32_t hash2(int x, int y, uint32_t seed) {
    uint32_t h = mix(seed ^ 0x9e3779b9U);
    h = mix(h ^ (uint32_t(x) * 0x9e3779b1U));
    h = mix(h ^ (uint32_t(y) * 0x85ebca6bU));
    return h;
}

constexpr uint32_t hash3(int x, int y, int z, uint32_t seed) {
    uint32_t h = mix(seed ^ 0x9e3779b9U);
    h = mix(h ^ (uint32_t(x) * 0x9e3779b1U));
    h = mix(h ^ (uint32_t(y) * 0x85ebca6bU));
    h = mix(h ^ (uint32_t(z) * 0xc2b2ae35U));
    return h;
}

// 0..1 from the top bits, which are the best mixed.
constexpr float to_unit(uint32_t h) { return float(h >> 8) * (1.0f / 16777216.0f); }

// std::floor returns a float and int() truncates toward zero, which is wrong
// for negatives: int(-0.5f) is 0, but the lattice cell containing -0.5 is -1.
// Getting this wrong makes the noise mirror itself about the origin.
constexpr int floor_to_int(float x) {
    const int i = int(x);
    return x < float(i) ? i - 1 : i;
}

// Eight evenly spaced directions. Perlin's original used four diagonals; eight
// costs nothing and removes a faint bias along the axes.
inline Vec2 gradient_2d(uint32_t h) {
    constexpr float s = 0.70710678f;  // sqrt(2)/2
    constexpr Vec2 table[8] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 },
                                { s, s }, { -s, s }, { s, -s }, { -s, -s } };
    return table[h & 7u];
}

// Perlin's twelve: the midpoints of a cube's edges. They are deliberately not
// the cube's corners — corner gradients cluster along the diagonals and leave
// a visible bias.
inline Vec3 gradient_3d(uint32_t h) {
    constexpr Vec3 table[12] = {
        { 1, 1, 0 }, { -1, 1, 0 }, { 1, -1, 0 }, { -1, -1, 0 },
        { 1, 0, 1 }, { -1, 0, 1 }, { 1, 0, -1 }, { -1, 0, -1 },
        { 0, 1, 1 }, { 0, -1, 1 }, { 0, 1, -1 }, { 0, -1, -1 } };
    return table[h % 12u];
}

// Scale factors that bring each function's raw output to about -1..1.
//
// Only the 2D perlin one is derived rather than measured: with unit gradients
// its exact maximum is sqrt(2)/2, so sqrt(2) is the right factor and the clamp
// in perlin_2d only ever guards against float rounding at that boundary. The
// other three are set from the extremes actually observed over two million
// samples, because their theoretical maxima are reached so rarely that
// normalizing by them would leave everything washed out. The range tests assert
// both halves of the claim: nothing exceeds 1, and the noise still reaches
// near it.
inline constexpr float perlin_2d_scale  = 1.4142f;
inline constexpr float perlin_3d_scale  = 0.9700f;
inline constexpr float simplex_2d_scale = 99.0f;
inline constexpr float simplex_3d_scale = 32.0f;

}  // namespace noise_detail

// ------------------------------------------------------------- value noise
//
// A random value at every lattice point, smoothly blended between. The
// underlying grid stays faintly visible, which is why this is not the default —
// but it is the cheapest of the four and perfectly good for fine detail laid
// over something else.

inline float value_noise_2d(Vec2 p, uint32_t seed = 0) {
    using namespace noise_detail;
    const int x0 = floor_to_int(p.x);
    const int y0 = floor_to_int(p.y);
    const float fx = smootherstep(p.x - float(x0));
    const float fy = smootherstep(p.y - float(y0));

    const float v00 = to_unit(hash2(x0, y0, seed));
    const float v10 = to_unit(hash2(x0 + 1, y0, seed));
    const float v01 = to_unit(hash2(x0, y0 + 1, seed));
    const float v11 = to_unit(hash2(x0 + 1, y0 + 1, seed));

    const float bottom = lerp(v00, v10, fx);
    const float top = lerp(v01, v11, fx);
    return lerp(bottom, top, fy) * 2.0f - 1.0f;  // 0..1 becomes -1..1
}

inline float value_noise_3d(Vec3 p, uint32_t seed = 0) {
    using namespace noise_detail;
    const int x0 = floor_to_int(p.x);
    const int y0 = floor_to_int(p.y);
    const int z0 = floor_to_int(p.z);
    const float fx = smootherstep(p.x - float(x0));
    const float fy = smootherstep(p.y - float(y0));
    const float fz = smootherstep(p.z - float(z0));

    const auto corner = [&](int dx, int dy, int dz) {
        return to_unit(hash3(x0 + dx, y0 + dy, z0 + dz, seed));
    };

    const float front = lerp(lerp(corner(0, 0, 0), corner(1, 0, 0), fx),
                             lerp(corner(0, 1, 0), corner(1, 1, 0), fx), fy);
    const float back = lerp(lerp(corner(0, 0, 1), corner(1, 0, 1), fx),
                            lerp(corner(0, 1, 1), corner(1, 1, 1), fx), fy);
    return lerp(front, back, fz) * 2.0f - 1.0f;
}

// ------------------------------------------------------------------ perlin
//
// The insight that made procedural graphics work. Rather than a value at each
// lattice point, each gets a random *direction*; the noise at a point is how
// far along each neighbour's direction it sits, blended. The result is zero at
// every lattice point, which is what removes the blocky look value noise has.

inline float perlin_2d(Vec2 p, uint32_t seed = 0) {
    using namespace noise_detail;
    const int x0 = floor_to_int(p.x);
    const int y0 = floor_to_int(p.y);
    const float dx = p.x - float(x0);
    const float dy = p.y - float(y0);
    const float fx = smootherstep(dx);
    const float fy = smootherstep(dy);

    const auto corner = [&](int ix, int iy, float ox, float oy) {
        return dot(gradient_2d(hash2(x0 + ix, y0 + iy, seed)), Vec2{ dx - ox, dy - oy });
    };

    const float bottom = lerp(corner(0, 0, 0.0f, 0.0f), corner(1, 0, 1.0f, 0.0f), fx);
    const float top = lerp(corner(0, 1, 0.0f, 1.0f), corner(1, 1, 1.0f, 1.0f), fx);
    return clamp(lerp(bottom, top, fy) * perlin_2d_scale, -1.0f, 1.0f);
}

inline float perlin_3d(Vec3 p, uint32_t seed = 0) {
    using namespace noise_detail;
    const int x0 = floor_to_int(p.x);
    const int y0 = floor_to_int(p.y);
    const int z0 = floor_to_int(p.z);
    const float dx = p.x - float(x0);
    const float dy = p.y - float(y0);
    const float dz = p.z - float(z0);
    const float fx = smootherstep(dx);
    const float fy = smootherstep(dy);
    const float fz = smootherstep(dz);

    const auto corner = [&](int ix, int iy, int iz) {
        return dot(gradient_3d(hash3(x0 + ix, y0 + iy, z0 + iz, seed)),
                   Vec3{ dx - float(ix), dy - float(iy), dz - float(iz) });
    };

    const float front = lerp(lerp(corner(0, 0, 0), corner(1, 0, 0), fx),
                             lerp(corner(0, 1, 0), corner(1, 1, 0), fx), fy);
    const float back = lerp(lerp(corner(0, 0, 1), corner(1, 0, 1), fx),
                            lerp(corner(0, 1, 1), corner(1, 1, 1), fx), fy);
    return clamp(lerp(front, back, fz) * perlin_3d_scale, -1.0f, 1.0f);
}

// ----------------------------------------------------------------- simplex
//
// Perlin's own replacement for perlin noise, and better in three ways: it
// visits three corners in 2D rather than four (and four in 3D rather than
// eight), it has no directional bias along the axes, and the cost grows far
// more slowly with dimension.
//
// The trick is the grid. A square grid skewed into triangles means the cell
// containing a point is found with a comparison rather than by checking every
// corner, and triangles have no preferred direction the way squares do.

inline float simplex_2d(Vec2 p, uint32_t seed = 0) {
    using namespace noise_detail;
    constexpr float skew = 0.3660254f;    // (sqrt(3) - 1) / 2
    constexpr float unskew = 0.2113249f;  // (3 - sqrt(3)) / 6

    // Skew the point into a grid where the simplices are right triangles.
    const float s = (p.x + p.y) * skew;
    const int i = floor_to_int(p.x + s);
    const int j = floor_to_int(p.y + s);

    // And back, to get the offset from the cell's first corner.
    const float t = float(i + j) * unskew;
    const float x0 = p.x - (float(i) - t);
    const float y0 = p.y - (float(j) - t);

    // Which of the two triangles in this cell: lower or upper.
    const int i1 = x0 > y0 ? 1 : 0;
    const int j1 = x0 > y0 ? 0 : 1;

    const float x1 = x0 - float(i1) + unskew;
    const float y1 = y0 - float(j1) + unskew;
    const float x2 = x0 - 1.0f + 2.0f * unskew;
    const float y2 = y0 - 1.0f + 2.0f * unskew;

    // Each corner contributes within a circle of influence and nothing outside
    // it, which is why only three corners are ever needed.
    const auto contribution = [&](float ox, float oy, int ix, int iy) {
        float falloff = 0.5f - ox * ox - oy * oy;
        if (falloff <= 0.0f) return 0.0f;
        falloff *= falloff;
        return falloff * falloff * dot(gradient_2d(hash2(ix, iy, seed)), Vec2{ ox, oy });
    };

    const float total = contribution(x0, y0, i, j) + contribution(x1, y1, i + i1, j + j1) +
                        contribution(x2, y2, i + 1, j + 1);
    return clamp(total * simplex_2d_scale, -1.0f, 1.0f);
}

inline float simplex_3d(Vec3 p, uint32_t seed = 0) {
    using namespace noise_detail;
    constexpr float skew = 1.0f / 3.0f;
    constexpr float unskew = 1.0f / 6.0f;

    const float s = (p.x + p.y + p.z) * skew;
    const int i = floor_to_int(p.x + s);
    const int j = floor_to_int(p.y + s);
    const int k = floor_to_int(p.z + s);

    const float t = float(i + j + k) * unskew;
    const float x0 = p.x - (float(i) - t);
    const float y0 = p.y - (float(j) - t);
    const float z0 = p.z - (float(k) - t);

    // Which of the six tetrahedra in this cell, decided by the ordering of the
    // three offsets. Ranking them is the 3D equivalent of the one comparison
    // the 2D version needs.
    int i1, j1, k1, i2, j2, k2;
    if (x0 >= y0) {
        if (y0 >= z0)      { i1 = 1; j1 = 0; k1 = 0; i2 = 1; j2 = 1; k2 = 0; }
        else if (x0 >= z0) { i1 = 1; j1 = 0; k1 = 0; i2 = 1; j2 = 0; k2 = 1; }
        else               { i1 = 0; j1 = 0; k1 = 1; i2 = 1; j2 = 0; k2 = 1; }
    } else {
        if (y0 < z0)       { i1 = 0; j1 = 0; k1 = 1; i2 = 0; j2 = 1; k2 = 1; }
        else if (x0 < z0)  { i1 = 0; j1 = 1; k1 = 0; i2 = 0; j2 = 1; k2 = 1; }
        else               { i1 = 0; j1 = 1; k1 = 0; i2 = 1; j2 = 1; k2 = 0; }
    }

    const auto contribution = [&](Vec3 offset, int ix, int iy, int iz) {
        float falloff = 0.6f - length_squared(offset);
        if (falloff <= 0.0f) return 0.0f;
        falloff *= falloff;
        return falloff * falloff * dot(gradient_3d(hash3(ix, iy, iz, seed)), offset);
    };

    const Vec3 o0{ x0, y0, z0 };
    const Vec3 o1{ x0 - float(i1) + unskew, y0 - float(j1) + unskew, z0 - float(k1) + unskew };
    const Vec3 o2{ x0 - float(i2) + 2.0f * unskew, y0 - float(j2) + 2.0f * unskew,
                   z0 - float(k2) + 2.0f * unskew };
    const Vec3 o3{ x0 - 1.0f + 3.0f * unskew, y0 - 1.0f + 3.0f * unskew,
                   z0 - 1.0f + 3.0f * unskew };

    const float total = contribution(o0, i, j, k) + contribution(o1, i + i1, j + j1, k + k1) +
                        contribution(o2, i + i2, j + j2, k + k2) +
                        contribution(o3, i + 1, j + 1, k + 1);
    return clamp(total * simplex_3d_scale, -1.0f, 1.0f);
}

// ------------------------------------------------------------------ worley
//
// Cellular noise, and the odd one out: instead of smoothing between lattice
// points it scatters one point into each cell and returns the distance to the
// nearest one. That makes cells rather than hills — scales, cracked mud, stone,
// reptile skin, the cracks in dry earth.
//
// Returns a distance, not a -1..1 value: 0 exactly at a feature point, rising
// to about 1.2 at the furthest a point can be from every feature. The mean is
// around 0.43, so treating it as 0..1 is close enough for most uses and wrong
// at the extremes.

inline float worley_2d(Vec2 p, uint32_t seed = 0) {
    using namespace noise_detail;
    const int cx = floor_to_int(p.x);
    const int cy = floor_to_int(p.y);

    float nearest = 4.0f;
    // The nearest feature point can be in any of the eight neighbouring cells,
    // never further, because each cell holds its point inside itself.
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            const uint32_t h = hash2(cx + dx, cy + dy, seed);
            const Vec2 feature{ float(cx + dx) + to_unit(h),
                                float(cy + dy) + to_unit(mix(h)) };
            nearest = min(nearest, distance_squared(p, feature));
        }
    }
    return std::sqrt(nearest);
}

// The nearest and second-nearest distances. Their difference is near zero
// exactly on the boundary between two cells, which is how the cracks between
// them get drawn: 1 - (f2 - f1) is a network of lines.
inline Vec2 worley_f1f2_2d(Vec2 p, uint32_t seed = 0) {
    using namespace noise_detail;
    const int cx = floor_to_int(p.x);
    const int cy = floor_to_int(p.y);

    float nearest = 8.0f;
    float second = 8.0f;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            const uint32_t h = hash2(cx + dx, cy + dy, seed);
            const Vec2 feature{ float(cx + dx) + to_unit(h),
                                float(cy + dy) + to_unit(mix(h)) };
            const float d = distance_squared(p, feature);
            if (d < nearest) {
                second = nearest;
                nearest = d;
            } else if (d < second) {
                second = d;
            }
        }
    }
    return Vec2{ std::sqrt(nearest), std::sqrt(second) };
}

inline float worley_3d(Vec3 p, uint32_t seed = 0) {
    using namespace noise_detail;
    const int cx = floor_to_int(p.x);
    const int cy = floor_to_int(p.y);
    const int cz = floor_to_int(p.z);

    float nearest = 9.0f;
    for (int dz = -1; dz <= 1; ++dz) {
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const uint32_t h = hash3(cx + dx, cy + dy, cz + dz, seed);
                const Vec3 feature{ float(cx + dx) + to_unit(h),
                                    float(cy + dy) + to_unit(mix(h)),
                                    float(cz + dz) + to_unit(mix(mix(h))) };
                nearest = min(nearest, distance_squared(p, feature));
            }
        }
    }
    return std::sqrt(nearest);
}

// --------------------------------------------------------------- fractals
//
// One octave of noise is a smooth blur. The character comes from stacking
// several, each at twice the frequency and half the amplitude of the last: the
// first gives the mountains, the next the ridges, the next the boulders, the
// next the gravel. This is what makes generated terrain look like terrain.
//
//   octaves     how many layers. Four is usually plenty; past eight the layers
//               are smaller than a pixel and cost without showing
//   lacunarity  how much finer each layer is than the last. 2.0 is standard
//   gain        how much quieter each layer is. 0.5 is standard; higher is
//               rougher, lower is smoother
//
// One surprise worth knowing before it costs an afternoon: adding octaves
// makes the result *quieter*, not louder. The sum is divided by the total
// amplitude to keep it in range, so extra octaves move energy out of the base
// layer and into the fine ones rather than piling it on top. Going from one
// octave to six drops the spread of the values by about 40%. Terrain built on
// it gets more detailed and flatter at the same time, so the height scale
// usually wants raising to compensate.

struct FractalSettings {
    int      octaves    = 4;
    float    lacunarity = 2.0f;
    float    gain       = 0.5f;
    uint32_t seed       = 0;
};

// Returns -1..1, though in practice it rarely passes about 0.7 in either
// direction: reaching the extreme would need every octave to peak at the same
// place, which almost never happens. Remap rather than assuming the full range
// if a heightmap needs to span exactly 0..1.
inline float fbm_2d(Vec2 p, const FractalSettings& settings = {}) {
    float sum = 0.0f;
    float amplitude = 1.0f;
    float total = 0.0f;
    for (int i = 0; i < settings.octaves; ++i) {
        sum += perlin_2d(p, settings.seed + uint32_t(i) * 0x9e37u) * amplitude;
        total += amplitude;
        p = p * settings.lacunarity;
        amplitude *= settings.gain;
    }
    return total > 0.0f ? sum / total : 0.0f;
}

inline float fbm_3d(Vec3 p, const FractalSettings& settings = {}) {
    float sum = 0.0f;
    float amplitude = 1.0f;
    float total = 0.0f;
    for (int i = 0; i < settings.octaves; ++i) {
        sum += perlin_3d(p, settings.seed + uint32_t(i) * 0x9e37u) * amplitude;
        total += amplitude;
        p = p * settings.lacunarity;
        amplitude *= settings.gain;
    }
    return total > 0.0f ? sum / total : 0.0f;
}

// Returns 0..1. Folding the noise at zero turns the smooth valleys into sharp
// creases, which is what clouds, smoke and fire are made of.
inline float turbulence_2d(Vec2 p, const FractalSettings& settings = {}) {
    float sum = 0.0f;
    float amplitude = 1.0f;
    float total = 0.0f;
    for (int i = 0; i < settings.octaves; ++i) {
        sum += std::fabs(perlin_2d(p, settings.seed + uint32_t(i) * 0x9e37u)) * amplitude;
        total += amplitude;
        p = p * settings.lacunarity;
        amplitude *= settings.gain;
    }
    return total > 0.0f ? saturate(sum / total) : 0.0f;
}

// Returns 0..1. The same fold turned upside down, so the creases point up
// instead of down — mountain ridges and eroded canyons rather than clouds.
inline float ridged_2d(Vec2 p, const FractalSettings& settings = {}) {
    float sum = 0.0f;
    float amplitude = 1.0f;
    float total = 0.0f;
    for (int i = 0; i < settings.octaves; ++i) {
        const float folded = 1.0f - std::fabs(perlin_2d(p, settings.seed + uint32_t(i) * 0x9e37u));
        sum += folded * folded * amplitude;
        total += amplitude;
        p = p * settings.lacunarity;
        amplitude *= settings.gain;
    }
    return total > 0.0f ? saturate(sum / total) : 0.0f;
}

}  // namespace d1
