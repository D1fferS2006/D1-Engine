#version 460 core

in  float v_shade;
out vec4  frag_colour;

uniform vec3 u_colour;

void main() {
    frag_colour = vec4(u_colour * v_shade, 1.0);
}
