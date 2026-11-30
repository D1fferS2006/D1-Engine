#version 460 core

// This is the hot-reload file. Change a number below, save, and the window
// updates without the program restarting. Break it on purpose and the errors
// print with this filename and line number, while the last version that
// worked stays on screen.

in  vec3 v_tint;
out vec4 frag_colour;

uniform float u_time;

void main() {
    float pulse = 0.5 + 0.5 * sin(u_time * 2.0);
    vec3  colour = v_tint * (0.55 + 0.45 * pulse);

    frag_colour = vec4(colour, 1.0);
}
