#version 460 core

layout(location = 0) in vec3 a_position;
layout(location = 1) in vec2 a_uv;

uniform mat4 u_mvp;
uniform vec2 u_uv_scale;  // how many times the texture repeats across the surface

out vec2 v_uv;

void main() {
    v_uv        = a_uv * u_uv_scale;
    gl_Position = u_mvp * vec4(a_position, 1.0);
}
