#version 460 core

in  vec2 v_uv;
out vec4 frag_colour;

// A sampler is set to a texture *unit number*, not to a texture:
// shader.set("u_texture", 0) then texture.bind(0).
uniform sampler2D u_texture;
uniform vec3      u_tint;

void main() {
    frag_colour = vec4(texture(u_texture, v_uv).rgb * u_tint, 1.0);
}
