#version 460 core

// The same vertex-less trick as flat.vert, but the corners are in world units
// and a matrix puts them on screen. u_mvp is projection * view * model, built
// on the CPU in that order, which is right to left: model first, then view,
// then projection.

uniform mat4 u_mvp;

const vec3 corners[3] = vec3[3](
    vec3(-1.0, -0.6, 0.0),
    vec3( 1.0, -0.6, 0.0),
    vec3( 0.0,  1.0, 0.0));

out float v_shade;

void main() {
    v_shade = 0.65 + 0.35 * float(gl_VertexID) * 0.5;
    gl_Position = u_mvp * vec4(corners[gl_VertexID], 1.0);
}
