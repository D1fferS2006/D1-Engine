// examples/03_math/main.cpp
//
// The maths library, doing things you can look at. There is no renderer yet,
// so the screen is a grid of characters — which turns out to be enough to
// prove the whole transform chain works, because a cube drawn through
// model -> view -> projection either looks like a cube or it does not.
//
// Run it:  ./build/debug/examples/03_math/03_math

#include "d1/core/log.h"
#include "d1/math/dvec.h"
#include "d1/math/curve.h"
#include "d1/math/easing.h"
#include "d1/math/intersect.h"
#include "d1/math/mat.h"
#include "d1/math/noise.h"
#include "d1/math/transform.h"

#include <cstdio>
#include <span>
#include <string>
#include <vector>

using namespace d1;

namespace {

void heading(const char* title) {
    std::printf("\n\033[1m== %s ==\033[0m\n\n", title);
}

// -------------------------------------------------------------- a tiny canvas

// A character grid with enough of a drawing API to show a shape.
//
// keep_aspect matters because a terminal character is about twice as tall as it
// is wide. Without correcting for that, a circle comes out as an ellipse and a
// cube looks stretched. Shapes that should look like themselves ask for it;
// something filling an arbitrary box does not.
class Canvas {
public:
    Canvas(int width, int height, bool keep_aspect = false)
        : width_(width), height_(height), keep_aspect_(keep_aspect),
          cells_(size_t(width * height), ' ') {}

    void plot(int x, int y, char c) {
        if (x < 0 || y < 0 || x >= width_ || y >= height_) return;
        cells_[size_t(y * width_ + x)] = c;
    }

    // Takes a point in normalised device coordinates — the -1..1 box the
    // projection matrix produces — and puts it on the grid. This is the same
    // viewport transform a real renderer does, just to characters.
    void plot_ndc(Vec2 ndc, char c) {
        const float centre_x = float(width_ - 1) * 0.5f;
        const float centre_y = float(height_ - 1) * 0.5f;

        float scale_x = centre_x;
        float scale_y = centre_y;
        if (keep_aspect_) {
            // One unit across needs twice as many columns as rows to cover the
            // same distance on screen.
            scale_y = min(centre_y, centre_x * 0.5f);
            scale_x = scale_y * 2.0f;
        }

        plot(int(centre_x + ndc.x * scale_x), int(centre_y - ndc.y * scale_y), c);
    }

    void line_ndc(Vec2 a, Vec2 b, char c) {
        const int steps = int(length(b - a) * float(width_)) + 1;
        for (int i = 0; i <= steps; ++i) plot_ndc(lerp(a, b, float(i) / float(steps)), c);
    }

    void print() const {
        for (int y = 0; y < height_; ++y) {
            std::fputs("  ", stdout);
            std::fwrite(&cells_[size_t(y * width_)], 1, size_t(width_), stdout);
            std::fputc('\n', stdout);
        }
    }

private:
    int               width_;
    int               height_;
    bool              keep_aspect_;
    std::vector<char> cells_;
};

// -------------------------------------------------------------------- scalars

void show_scalars() {
    heading("Scalars: damping that does not depend on frame rate");

    std::printf("  A camera easing toward a target 100 units away, half-life 0.25 s.\n");
    std::printf("  Simulated at three frame rates for one second of real time:\n\n");

    for (int fps : { 30, 60, 240 }) {
        float value = 0.0f;
        for (int i = 0; i < fps; ++i) value = damp(value, 100.0f, 0.25f, 1.0f / float(fps));
        std::printf("    %3d fps -> %.4f\n", fps, double(value));
    }

    std::printf("\n  All three agree, so the game feels the same on any machine.\n");
    std::printf("  The naive `value += (target - value) * 0.1f` would give:\n\n");

    for (int fps : { 30, 60, 240 }) {
        float value = 0.0f;
        for (int i = 0; i < fps; ++i) value += (100.0f - value) * 0.1f;
        std::printf("    %3d fps -> %.4f\n", fps, double(value));
    }

    std::printf("\n  wrap(-10, 0, 360) = %.1f", double(wrap(-10.0f, 0.0f, 360.0f)));
    std::printf("      (fmod alone would say -10)\n");
    std::printf("  turning from 350 deg to 10 deg = %+.1f deg",
                double(degrees(angle_difference(radians(350.0f), radians(10.0f)))));
    std::printf("   (not -340)\n");
}

// -------------------------------------------------------------------- vectors

void show_vectors() {
    heading("Vectors: a ball bouncing off the walls with reflect()");

    Canvas canvas(68, 22);
    Vec2 position{ -0.9f, 0.6f };
    Vec2 velocity = normalize(Vec2{ 1.0f, -0.55f }) * 0.055f;

    for (int step = 0; step < 260; ++step) {
        position += velocity;

        // The wall normal points inward; reflect() does the rest. This is the
        // same call a 3D collision response makes.
        if (position.x < -1.0f) { position.x = -1.0f; velocity = reflect(velocity, axis2::right); }
        if (position.x > 1.0f)  { position.x = 1.0f;  velocity = reflect(velocity, -axis2::right); }
        if (position.y < -1.0f) { position.y = -1.0f; velocity = reflect(velocity, axis2::up); }
        if (position.y > 1.0f)  { position.y = 1.0f;  velocity = reflect(velocity, -axis2::up); }

        canvas.plot_ndc(position, step % 13 == 0 ? 'O' : '.');
    }
    canvas.print();

    const Vec3 v{ 3, 4, 0 };
    std::printf("\n  length(3,4,0) = %.1f", double(length(v)));
    std::printf("      speed never changes on a bounce\n");
    std::printf("  reflect((1,-1,0), up) = %s\n",
                std::format("{}", reflect(Vec3{1, -1, 0}, axis::up)).c_str());
    std::printf("  cross(right, up) = %s", std::format("{}", cross(axis::right, axis::up)).c_str());
    std::printf("   = back, so the engine is right-handed\n");
}

// ---------------------------------------------------------------- quaternions

void show_quaternions() {
    heading("Quaternions: turning to face something, and blending");

    const Quat facing = quat_identity;
    const Quat target = quat_look_rotation(normalize(Vec3{ 1.0f, 0.0f, -1.0f }));

    std::printf("  A turret starts facing %s and swings to face %s.\n",
                std::format("{}", forward_of(facing)).c_str(),
                std::format("{}", forward_of(target)).c_str());
    std::printf("  slerp turns at a constant rate; nlerp eases in the middle:\n\n");
    std::printf("       t     slerp angle   nlerp angle\n");

    for (int i = 0; i <= 5; ++i) {
        const float t = float(i) / 5.0f;
        std::printf("     %.1f     %8.3f deg   %8.3f deg\n", double(t),
                    double(degrees(angle_of(slerp(facing, target, t)))),
                    double(degrees(angle_of(nlerp(facing, target, t)))));
    }

    std::printf("\n  Gimbal lock, shown rather than described. Pitching straight up\n");
    std::printf("  makes yaw and roll the same axis, so only their sum survives:\n\n");

    const Vec3 went_in{ half_pi, radians(40.0f), radians(25.0f) };
    const Vec3 came_out = quat_to_euler(quat_from_euler(went_in));
    std::printf("    in  (pitch %.0f, yaw %.0f, roll %.0f)\n", double(degrees(went_in.x)),
                double(degrees(went_in.y)), double(degrees(went_in.z)));
    std::printf("    out (pitch %.0f, yaw %.0f, roll %.0f)  <- different numbers,\n",
                double(degrees(came_out.x)), double(degrees(came_out.y)),
                double(degrees(came_out.z)));
    std::printf("    ...but the same rotation: %s\n",
                same_rotation(quat_from_euler(came_out), quat_from_euler(went_in))
                    ? "confirmed" : "NO - something is wrong");
}

// ------------------------------------------------------- the transform chain

void show_cube() {
    heading("Matrices: a cube through model -> view -> projection");

    const Vec3 corners[8] = { {-1,-1,-1}, {1,-1,-1}, {1,1,-1}, {-1,1,-1},
                              {-1,-1, 1}, {1,-1, 1}, {1,1, 1}, {-1,1, 1} };
    const int edges[12][2] = { {0,1},{1,2},{2,3},{3,0}, {4,5},{5,6},{6,7},{7,4},
                               {0,4},{1,5},{2,6},{3,7} };

    const Mat4 view = look_at({ 2.6f, 2.0f, 3.4f }, { 0, 0, 0 });
    const Mat4 projection = perspective(radians(50.0f), 2.0f, 0.1f);

    for (float turn : { 0.0f, 0.6f, 1.2f }) {
        const Mat4 model = mat4_trs({ 0, 0, 0 }, quat_from_euler(0.25f, turn, 0.0f),
                                    splat3(1.0f));
        // Right to left: model puts it in the world, view puts the world in
        // front of the camera, projection flattens it onto the screen.
        const Mat4 mvp = projection * view * model;

        Canvas canvas(68, 20, true);
        for (const auto& edge : edges) {
            canvas.line_ndc(xy(transform_perspective(mvp, corners[edge[0]])),
                            xy(transform_perspective(mvp, corners[edge[1]])), '#');
        }
        for (Vec3 corner : corners) canvas.plot_ndc(xy(transform_perspective(mvp, corner)), '@');

        std::printf("  yaw %.1f rad\n", double(turn));
        canvas.print();
    }
}

// --------------------------------------------------------------- reversed-Z

void show_depth() {
    heading("Reversed-Z: why the far plane can sit at infinity");

    const Mat4 reversed = perspective(radians(60.0f), 1.777f, 0.1f);

    std::printf("  Depth values a point gets at increasing distance, with the\n");
    std::printf("  near plane at 0.1 m and no far plane at all:\n\n");
    std::printf("       distance        depth\n");

    for (float distance : { 0.1f, 1.0f, 10.0f, 1.0e3f, 1.0e6f, 1.0e9f }) {
        std::printf("    %12.1f m   %10.8f\n", double(distance),
                    double(transform_perspective(reversed, Vec3{ 0, 0, -distance }).z));
    }

    std::printf("\n  Near maps to 1 and distance falls toward 0 without ever\n");
    std::printf("  arriving, so nothing is ever too far away to draw. Floats are\n");
    std::printf("  densest near zero, which is now where the distant geometry is -\n");
    std::printf("  the reason this ordering beats the textbook one.\n");
}

// -------------------------------------------------------------- hierarchies

void show_transforms() {
    heading("Transforms: a moon orbiting a planet orbiting a star");

    Canvas canvas(68, 22, true);

    // Long enough for the planet to come all the way round: it turns at
    // 0.35 rad/s, and a full turn is 2*pi.
    for (int step = 0; step < 400; ++step) {
        const float time = float(step) * 0.05f;

        // Each body is positioned in its parent's space. Composing the
        // transforms is what turns that into a world position — the same walk
        // the scene hierarchy will do later.
        const Transform star{ .rotation = quat_from_axis_y(time * 0.35f) };
        const Transform planet{ .position = { 0.62f, 0, 0 },
                                .rotation = quat_from_axis_y(time * 1.7f) };
        const Transform moon{ .position = { 0.2f, 0, 0 } };

        const Transform planet_world = star * planet;
        const Transform moon_world   = planet_world * moon;

        canvas.plot_ndc(Vec2{ 0, 0 }, '*');
        canvas.plot_ndc(Vec2{ planet_world.position.x, planet_world.position.z }, 'O');
        canvas.plot_ndc(Vec2{ moon_world.position.x, moon_world.position.z }, '.');
    }

    canvas.print();
    std::printf("\n  * star    O planet's path    . moon's path\n");
    std::printf("  The moon never knows about the star - it is positioned relative\n");
    std::printf("  to the planet, and composing transforms does the rest.\n");
}

// ------------------------------------------------------------ large worlds

void show_large_world() {
    heading("Doubles: keeping precision 150 million km from the origin");

    const DVec3 ship{ 1.495978707e11, 0.0, 0.0 };   // one astronomical unit, in metres
    const DVec3 probe = ship + DVec3{ 0.01, 0.0, 0.0 };  // one centimetre away

    std::printf("  Two objects 1 cm apart, %.3e m from the world origin.\n\n",
                double(ship.x));

    std::printf("    in double, the gap measures   %.6f m\n", distance(ship, probe));
    std::printf("      (not exactly 0.01 - at this range one step of double\n");
    std::printf("       precision is about %.1e m, so that is as close as it gets)\n",
                ship.x * 2.22e-16);
    std::printf("    narrowed to float first, they are %s\n",
                to_float(ship) == to_float(probe) ? "the same point - the gap is gone"
                                                  : "still distinct");
    std::printf("    rebased around the ship, the gap is %s m\n",
                std::format("{}", to_local(probe, ship)).c_str());

    std::printf("\n  That is the floating origin: subtract in double where the\n");
    std::printf("  digits still exist, and only the small result becomes a float.\n");
    std::printf("  Everything after that point - physics, the GPU - is float.\n");
}

// --------------------------------------------------------- raycasting a scene

// One ray per character cell, against a handful of shapes, shaded by how much
// each surface faces the light. It is a renderer in forty lines, and it uses
// nothing but this folder — the camera basis, the ray tests, and a dot product
// for the lighting.
void show_raycasting() {
    heading("Intersections: a scene, one ray per character");

    const Sphere   ball{ { -1.15f, 0.62f, 0.2f }, 0.62f };
    const OBB      crate{ { 1.25f, 0.5f, -0.3f }, { 0.5f, 0.5f, 0.5f },
                          quat_from_axis_y(radians(28.0f)) };
    const Capsule  post = capsule_standing({ 0.15f, 0.0f, -1.9f }, 1.7f, 0.3f);
    const Plane    floor_plane{ axis::up, 0.0f };
    const Triangle ramp{ { -2.6f, 0.0f, 1.2f }, { -0.9f, 0.0f, 1.9f }, { -1.8f, 1.3f, 1.6f } };

    const Vec3 eye{ 1.2f, 1.15f, 3.5f };
    const Vec3 forward = normalize(Vec3{ -0.1f, 0.65f, -0.6f } - eye);
    const Vec3 right = normalize(cross(forward, axis::up));
    const Vec3 up = cross(right, forward);
    const Vec3 to_light = normalize(Vec3{ -0.5f, 1.0f, 0.7f });

    const int width = 78;
    const int height = 30;
    const float half_height = std::tan(radians(46.0f) * 0.5f);
    // Characters are about twice as tall as they are wide.
    const float half_width = half_height * (float(width) / (float(height) * 2.0f));

    // Darkest to brightest. The eye reads this as shading even though every
    // cell is a single character.
    const char* ramp_chars = " .:-=+*%#@";
    const int ramp_size = 10;

    std::string picture;
    for (int y = 0; y < height; ++y) {
        picture += "  ";
        for (int x = 0; x < width; ++x) {
            const float screen_x = ((float(x) + 0.5f) / float(width) * 2.0f - 1.0f) * half_width;
            const float screen_y = (1.0f - (float(y) + 0.5f) / float(height) * 2.0f) * half_height;
            const Ray ray{ eye, normalize(forward + right * screen_x + up * screen_y) };

            RayHit nearest{};
            float  tint = 1.0f;  // how bright the surface itself is

            const auto consider = [&](const RayHit& hit, float surface_tint) {
                if (!hit.hit) return;
                if (nearest.hit && hit.distance >= nearest.distance) return;
                nearest = hit;
                tint = surface_tint;
            };

            consider(raycast(ray, ball), 1.0f);
            consider(raycast(ray, crate), 0.85f);
            consider(raycast(ray, post), 0.95f);
            consider(raycast(ray, ramp), 0.75f);

            const RayHit ground = raycast(ray, floor_plane);
            if (ground.hit && ground.distance < 24.0f) {
                // A checkerboard, so the perspective is visible rather than
                // having to be taken on trust. Two units a square, because one
                // aliases into noise at this resolution.
                const bool light_square =
                    ((int(std::floor(ground.point.x * 0.5f)) +
                      int(std::floor(ground.point.z * 0.5f))) & 1) == 0;
                // Fading with distance keeps the floor from competing with the
                // objects standing on it, and gives the scene some depth.
                const float fade = saturate(1.0f - ground.distance / 20.0f);
                consider(ground, (light_square ? 0.42f : 0.2f) * fade);
            }

            if (!nearest.hit) {
                picture += ' ';
                continue;
            }

            // Lambert shading: how square-on the surface is to the light, plus
            // a little ambient so nothing is pure black.
            const float lit = saturate(dot(nearest.normal, to_light)) * 0.85f + 0.15f;
            const int shade = int(saturate(lit * tint) * float(ramp_size - 1) + 0.5f);
            picture += ramp_chars[shade];
        }
        picture += '\n';
    }
    std::fputs(picture.c_str(), stdout);

    std::printf("\n  A sphere, a rotated box, a capsule, a triangle and a checkered\n");
    std::printf("  plane. Every pixel is one raycast() and one dot product.\n");
}

// ------------------------------------------------------------------- culling

void show_culling() {
    heading("Frustum culling: what the camera can actually see");

    const Mat4 view = look_at({ 0.0f, 1.0f, 9.0f }, { 0.0f, 0.0f, 0.0f });
    const Mat4 projection = perspective(radians(40.0f), 1.6f, 0.2f);
    const Frustum frustum = frustum_from_matrix(projection * view);

    // A grid of boxes seen from above, so the frustum shows as a wedge.
    Canvas canvas(70, 24, true);
    int kept = 0;
    int total = 0;

    for (float z = 9.0f; z >= -13.0f; z -= 0.9f) {
        for (float x = -13.0f; x <= 13.0f; x += 0.75f) {
            const AABB item = aabb_from_center_size({ x, 0.0f, z }, splat3(0.55f));
            const bool visible = overlaps(frustum, item);
            ++total;
            if (visible) ++kept;
            canvas.plot_ndc(Vec2{ x / 14.0f, z / 14.0f }, visible ? '#' : '.');
        }
    }
    canvas.plot_ndc(Vec2{ 0.0f, 9.0f / 14.0f }, 'C');
    canvas.print();

    std::printf("\n  C is the camera at the top, looking down the screen. %d of %d kept;\n",
                kept, total);
    std::printf("  the other %d boxes are never transformed, submitted or drawn.\n",
                total - kept);
    std::printf("\n  The far edge of the wedge is open, not closed - perspective()\n");
    std::printf("  has no far plane, so distance alone never culls anything.\n");
}

// ------------------------------------------------ closest point on a triangle

void show_closest_point() {
    heading("Closest point: the seven regions around a triangle");

    const Triangle tri{ { -1.0f, -0.6f, 0.0f }, { 1.0f, -0.6f, 0.0f }, { 0.0f, 1.0f, 0.0f } };

    // Each cell is labelled by which part of the triangle is nearest to it.
    // The seven regions are why the routine is not simply "project and clamp".
    Canvas canvas(70, 26, true);
    for (int y = 0; y < 26; ++y) {
        for (int x = 0; x < 70; ++x) {
            const Vec2 ndc{ (float(x) + 0.5f) / 70.0f * 2.0f - 1.0f,
                            1.0f - (float(y) + 0.5f) / 26.0f * 2.0f };
            const Vec3 point{ ndc.x * 2.2f, ndc.y * 1.6f, 0.0f };
            const Vec3 nearest = closest_point_on_triangle(tri, point);

            char mark = '.';
            if (distance(nearest, point) < 1e-4f)            mark = '#';   // on the face
            else if (distance(nearest, tri.a) < 1e-4f)       mark = 'A';
            else if (distance(nearest, tri.b) < 1e-4f)       mark = 'B';
            else if (distance(nearest, tri.c) < 1e-4f)       mark = 'C';
            else {
                // Which edge owns it.
                const Vec3 weights = barycentric(tri, nearest);
                if (weights.z < 1e-3f)      mark = 'a';   // edge AB
                else if (weights.y < 1e-3f) mark = 'b';   // edge AC
                else                        mark = 'c';   // edge BC
            }
            canvas.plot(x, y, mark);
        }
    }
    canvas.print();

    std::printf("\n  # the triangle itself   A B C nearest a corner\n");
    std::printf("  a b c nearest an edge\n");
    std::printf("  Seven regions, seven different answers. Projecting onto the\n");
    std::printf("  plane and clamping gets the corner regions wrong, which is what\n");
    std::printf("  makes characters snag on the edges of ramps.\n");
}

// -------------------------------------------------------------------- easing

void show_easing() {
    heading("Easing: the same second, spent differently");

    std::printf("  Each row samples a curve at twenty evenly spaced moments and\n");
    std::printf("  marks where the value has got to. Bunched marks mean slow;\n");
    std::printf("  spread out means fast. That spacing is the whole idea.\n\n");

    const Easing shown[] = { Easing::Linear,   Easing::InQuad,   Easing::OutQuad,
                             Easing::InOutQuad, Easing::OutCubic, Easing::OutQuint,
                             Easing::InOutSine, Easing::OutExpo,  Easing::OutCirc,
                             Easing::OutBack,  Easing::OutElastic, Easing::OutBounce };

    // The track is wider than 0..1 so that back and elastic can show their
    // overshoot rather than being clipped at the ends.
    constexpr int track = 56;
    const auto column_for = [](float value) {
        return size_t(saturate((value + 0.25f) / 1.5f) * float(track - 1));
    };

    // A ruler, printed once, because a marker inside each row would just be
    // overwritten by the sample that every curve has at exactly 0 and 1.
    std::string ruler(track, ' ');
    ruler[column_for(0.0f)] = '|';
    ruler[column_for(1.0f)] = '|';
    std::printf("  %-14s %s\n", "", ruler.c_str());

    for (Easing curve : shown) {
        std::string row(track, ' ');
        for (int step = 0; step <= 20; ++step) {
            row[column_for(ease(curve, float(step) / 20.0f))] = 'o';
        }
        std::printf("  %-14s %s\n", name_of(curve), row.c_str());
    }

    std::string labels(track, ' ');
    labels[column_for(0.0f)] = '0';
    labels[column_for(1.0f)] = '1';
    std::printf("  %-14s %s\n", "", labels.c_str());

    std::printf("\n  out-back and out-elastic pass outside the 0 and 1 marks on\n");
    std::printf("  purpose - that overshoot is what reads as weight, and it is why\n");
    std::printf("  almost every good UI uses one of them.\n");

    // The three that leave the range, drawn properly.
    for (Easing curve : { Easing::OutBack, Easing::OutElastic, Easing::OutBounce }) {
        std::printf("\n  %s\n", name_of(curve));
        constexpr int rows = 9;
        constexpr int cols = 58;
        for (int r = 0; r < rows; ++r) {
            // The vertical axis runs from -0.4 to 1.4 so the overshoot fits.
            const float high = 1.4f - float(r) * (1.8f / float(rows - 1));
            const float low = high - (1.8f / float(rows - 1));
            std::printf("    ");
            for (int c = 0; c < cols; ++c) {
                const float value = ease(curve, float(c) / float(cols - 1));
                const bool on_curve = value <= high && value > low;
                const bool zero_line = 0.0f <= high && 0.0f > low;
                const bool one_line = 1.0f <= high && 1.0f > low;
                std::putchar(on_curve ? '#' : (one_line ? '-' : (zero_line ? '-' : ' ')));
            }
            std::putchar('\n');
        }
    }
}

// --------------------------------------------------------------------- curves

void show_curves() {
    heading("Splines: a smooth path through points you chose");

    const std::vector<Vec3> waypoints{ { -0.85f, -0.35f, 0 }, { -0.4f, 0.55f, 0 },
                                       { 0.1f, -0.5f, 0 },   { 0.55f, 0.45f, 0 },
                                       { 0.9f, -0.15f, 0 } };
    const std::span<const Vec3> path{ waypoints };

    Canvas canvas(72, 22, true);
    for (int i = 0; i <= 1200; ++i) {
        const Vec3 p = spline_at(path, float(i) / 1200.0f);
        canvas.plot_ndc(Vec2{ p.x, p.y }, '.');
    }
    for (Vec3 w : waypoints) canvas.plot_ndc(Vec2{ w.x, w.y }, 'O');
    canvas.print();

    std::printf("\n  O the points that were given, . the curve. A Catmull-Rom\n");
    std::printf("  passes through every one; a Bezier would be pulled toward them\n");
    std::printf("  and miss. That is why waypoints get this one.\n\n");

    // The trap worth showing rather than only warning about.
    std::printf("  The parameter is not distance. Stepping t evenly covers\n");
    std::printf("  different amounts of ground each time:\n\n    ");
    float shortest = 1e9f;
    float longest = 0.0f;
    for (int i = 0; i < 10; ++i) {
        const float covered = distance(spline_at(path, float(i) / 10.0f),
                                       spline_at(path, float(i + 1) / 10.0f));
        shortest = min(shortest, covered);
        longest = max(longest, covered);
        std::printf("%.3f ", double(covered));
    }
    std::printf("\n\n  Longest step is %.1fx the shortest, so anything driven by t\n",
                double(longest / shortest));
    std::printf("  alone lurches between waypoints. Total path length is %.3f.\n",
                double(spline_length(path)));
}

// ---------------------------------------------------------------------- noise

void show_noise() {
    heading("Noise: random, but smoothly");

    const char* ramp = " .:-=+*%#@";
    const auto draw = [&](const char* title, const char* note, auto sample, float scale) {
        std::printf("  %s\n", title);
        for (int y = 0; y < 15; ++y) {
            std::printf("    ");
            for (int x = 0; x < 72; ++x) {
                // Spanning the origin, so negative coordinates get exercised
                // too — that is where the floor-versus-truncate bug hides.
                const Vec2 p{ (float(x) - 36.0f) * scale, (float(y) - 7.0f) * scale * 2.0f };
                std::putchar(ramp[int(saturate(sample(p)) * 9.0f + 0.5f)]);
            }
            std::putchar('\n');
        }
        std::printf("    %s\n\n", note);
    };

    draw("value noise - the grid is faintly visible, which is why it is not the default",
         "one lattice value per cell, smoothly blended",
         [](Vec2 p) { return value_noise_2d(p) * 0.5f + 0.5f; }, 0.09f);

    draw("perlin - a direction per lattice point instead of a value",
         "zero at every lattice point, which is what removes the blockiness",
         [](Vec2 p) { return perlin_2d(p) * 0.5f + 0.5f; }, 0.09f);

    draw("fbm, six octaves - terrain",
         "the same field plus five finer, quieter copies of itself",
         [](Vec2 p) { return fbm_2d(p, FractalSettings{ .octaves = 6 }) * 0.5f + 0.5f; }, 0.09f);

    draw("ridged - mountain ridges and eroded canyons",
         "the noise folded at zero, so the valleys become sharp crests",
         [](Vec2 p) { return ridged_2d(p, FractalSettings{ .octaves = 5 }); }, 0.09f);

    draw("worley - cells, cracked earth, scales, stone",
         "distance to the nearest of a scattered set of points",
         [](Vec2 p) { return worley_2d(p); }, 0.12f);

    std::printf("  All of it is seeded and deterministic: the same coordinates and\n");
    std::printf("  seed give the same value on every machine, every run, forever.\n");
    std::printf("  A world grown from a seed comes back identical, and a bug in\n");
    std::printf("  generated terrain can be reproduced rather than hunted.\n");
}

}  // namespace

int main() {
    std::printf("\n\033[1md1 math - step 3b\033[0m\n");
    std::printf("  scalars, vectors, quaternions, matrices, transforms, doubles\n");

    show_scalars();
    show_vectors();
    show_quaternions();
    show_cube();
    show_depth();
    show_raycasting();
    show_culling();
    show_closest_point();
    show_transforms();
    show_large_world();
    show_easing();
    show_curves();
    show_noise();

    std::printf("\n");
    log_info("every value above came from d1/math - no other library involved");
    return 0;
}
