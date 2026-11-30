#version 460 core

// Real vertex attributes at last. These locations are the contract with
// VertexLayout::add(location, type) on the C++ side — nothing checks that the
// two agree, so they have to be read together.

layout(location = 0) in vec3 a_position;
layout(location = 1) in vec4 a_colour;

uniform mat4 u_mvp;

out vec4 v_colour;

void main() {
    v_colour    = a_colour;
    gl_Position = u_mvp * vec4(a_position, 1.0);
}
