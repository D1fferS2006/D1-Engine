#version 460 core

in vec2 v_uv;
in vec4 v_colour;

out vec4 frag_colour;

// A sampler is set to a texture *unit number*, not to a texture:
// shader.set("u_texture", 0) then texture.bind(0).
uniform sampler2D u_texture;

void main() {
    // Multiplied, alpha included, so the vertex colour tints and fades at once:
    // white leaves the texture alone, grey darkens it, and an alpha below one
    // fades the whole sprite out.
    frag_colour = texture(u_texture, v_uv) * v_colour;

    // Fully transparent fragments still cost a blend and still write nothing
    // useful. Throwing them away is what stops a sheet's empty margins from
    // showing up as faint rectangles when several sprites overlap.
    if (frag_colour.a <= 0.0) discard;
}
