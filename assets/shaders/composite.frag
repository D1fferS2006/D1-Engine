#version 460 core

// The second pass: reads the texture the scene was drawn into, and darkens the
// corners. Trivial as an effect, and the point is what it proves — the frame
// is data now, not something that has already gone to the screen.

in  vec2 v_uv;
out vec4 frag_colour;

uniform sampler2D u_screen;
uniform float     u_vignette;

void main() {
    vec3  colour = texture(u_screen, v_uv).rgb;
    float edge   = distance(v_uv, vec2(0.5));

    colour *= mix(1.0, smoothstep(0.85, 0.30, edge), u_vignette);

    frag_colour = vec4(colour, 1.0);
}
