#version 460 core

in vec2 v_local;
flat in vec2 v_box;
flat in float v_radius;
flat in float v_stroke;
flat in vec4 v_colour;

out vec4 frag_colour;

// The signed distance to a box with rounded corners, negative inside. This one
// function is every shape the renderer draws: a circle is a box with no
// straight part, a line is a box that is long and thin, a rectangle is a box
// with no rounding. The C++ side computes the same thing in
// rounded_box_distance() to decide how big the quad has to be.
float rounded_box_distance(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

void main() {
    float d = rounded_box_distance(v_local, v_box, v_radius);

    // How much d changes between neighbouring pixels, so that d divided by it
    // is the distance to the edge measured *in pixels* rather than in the
    // units the shape was described in. That is what makes the anti-aliased
    // band exactly one pixel wide at any zoom, and what a tessellated edge
    // cannot do without being rebuilt every time the camera moves.
    //
    // Three details here, and two of them were wrong until the pixels were
    // read back off the GPU and compared against the field:
    //
    //   **length(), not fwidth().** fwidth is |dFdx| + |dFdy|, which is right
    //   only where an edge runs along an axis; on a 45-degree edge it
    //   overstates the slope by sqrt(2) and the band comes out 41% too soft.
    //   Measured, that was 0.13 of a pixel's coverage wrong all round a
    //   circle's diagonals, against 0.044 with this spelling.
    //
    //   **Taken before the abs() below, not after.** Afterwards it measures
    //   the crease that abs() folds into the middle of a stroke rather than
    //   the field's slope. Above about two pixels of stroke nothing shows,
    //   since the middle is saturated anyway — but on a hairline the crease
    //   *is* the stroke, and a 1px border came out as a ring of half-covered
    //   pixels, 0.35 wrong. A 1px border is the most ordinary thing a UI draws.
    //
    //   **The guard** is for the solid triangles a polygon becomes: their
    //   distance is the same at every pixel, so the gradient is 0 and this
    //   would be 0 / 0.
    float width = max(length(vec2(dFdx(d), dFdy(d))), 1e-6);

    // An outline is the filled shape's edge given a width: the distance to the
    // edge, without its sign, is itself a distance to a band half as wide
    // either side. One line, and it works for every shape above.
    if (v_stroke > 0.0) d = abs(d) - v_stroke * 0.5;

    float coverage = clamp(0.5 - d / width, 0.0, 1.0);

    frag_colour = vec4(v_colour.rgb, v_colour.a * coverage);

    // Fully transparent fragments still cost a blend and write nothing useful.
    // Most of a stroked shape's quad is exactly that.
    if (frag_colour.a <= 0.0) discard;
}
