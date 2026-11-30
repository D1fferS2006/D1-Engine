#version 460 core

// Every sprite carries its own texture coordinates and its own colour, which is
// what lets thousands of different-looking sprites be one buffer upload and one
// draw call. Nothing per-sprite arrives as a uniform: a uniform would have to
// be set between sprites, and setting anything between sprites is exactly the
// cost this whole system exists to avoid.

layout(location = 0) in vec2 a_position;
layout(location = 1) in vec2 a_uv;
layout(location = 2) in vec4 a_colour;   // UByte4Norm: 0..255 arrives here as 0..1

uniform mat4 u_view_projection;

out vec2 v_uv;
out vec4 v_colour;

void main() {
    v_uv     = a_uv;
    v_colour = a_colour;

    // z is 0 and stays 0. Sprite order is decided on the CPU by the layer sort,
    // so depth testing is off for this pass and there is nothing here for the
    // engine's reversed-Z convention to apply to.
    gl_Position = u_view_projection * vec4(a_position, 0.0, 1.0);
}
