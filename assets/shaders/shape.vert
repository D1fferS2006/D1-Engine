#version 460 core

// Every shape carries its own field in its vertices, which is what lets a
// thousand different circles, rectangles and lines be one buffer upload and one
// draw call. Nothing per-shape arrives as a uniform: a uniform would have to be
// set between shapes, and that is the cost this system exists to avoid.

layout(location = 0) in vec2 a_position;  // where the corner goes, after rotation
layout(location = 1) in vec2 a_local;     // the same corner in the shape's own frame
layout(location = 2) in vec2 a_box;       // half-extent of the straight part
layout(location = 3) in float a_radius;   // corner radius
layout(location = 4) in float a_stroke;   // < 0 fills
layout(location = 5) in vec4 a_colour;    // UByte4Norm: 0..255 arrives here as 0..1

uniform mat4 u_view_projection;

// Only the local position varies across a shape. The three that describe the
// shape itself are flat, so they are not interpolated and the fragment shader
// reads exactly the numbers that were written.
out vec2 v_local;
flat out vec2 v_box;
flat out float v_radius;
flat out float v_stroke;
flat out vec4 v_colour;

void main() {
    v_local  = a_local;
    v_box    = a_box;
    v_radius = a_radius;
    v_stroke = a_stroke;
    v_colour = a_colour;

    // z is 0 and stays 0. Shape order is decided on the CPU by the layer sort,
    // so depth testing is off for this pass and there is nothing here for the
    // engine's reversed-Z convention to apply to.
    gl_Position = u_view_projection * vec4(a_position, 0.0, 1.0);
}
