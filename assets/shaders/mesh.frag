#version 460 core

// Hot reloads like every other shader here — edit, save, watch it change.

in  vec4 v_colour;
out vec4 frag_colour;

void main() {
    frag_colour = v_colour;
}
