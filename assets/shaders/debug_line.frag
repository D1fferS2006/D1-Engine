#version 460 core

// No lighting, no texture, no fog. A debug line is meant to be read, not
// admired, and anything that changes its colour with the scene makes it harder
// to tell apart from the thing it is drawn over.

in  vec3 v_colour;
out vec4 frag_colour;

void main() {
    frag_colour = vec4(v_colour, 1.0);
}
