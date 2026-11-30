#version 460 core

// Debug lines carry their own colour per vertex, so one draw call can hold a
// red bounding box, a green ray and a white frustum without swapping anything
// between them. That is what lets the whole frame's debug shapes be one buffer
// upload and one draw.

layout(location = 0) in vec3 a_position;
layout(location = 1) in vec3 a_colour;

uniform mat4 u_view_projection;

out vec3 v_colour;

void main() {
    v_colour    = a_colour;
    gl_Position = u_view_projection * vec4(a_position, 1.0);
}
