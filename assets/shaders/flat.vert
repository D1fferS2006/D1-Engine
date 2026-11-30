#version 460 core

// No vertex buffer anywhere. A three-vertex draw runs this three times with
// gl_VertexID set to 0, 1 and 2, and each run picks its own corner out of the
// constant below. Step 5 rebuilds this triangle out of a real GPU buffer;
// until then it keeps this step about shaders and nothing else.

const vec2 corners[3] = vec2[3](
    vec2(-0.75, -0.65),
    vec2( 0.75, -0.65),
    vec2( 0.00,  0.75));

out vec3 v_tint;

void main() {
    // The tint is computed rather than read out of a `const vec3 tints[3]`,
    // which is the obvious way to write it and is a driver bug on this machine:
    // a const vec3 array indexed by gl_VertexID and passed out as a varying
    // corrupts the *next* program's draw calls on Zink/NVK. Do not tidy this
    // back into an array without
    // checking that first — llvmpipe renders both spellings correctly, so the
    // array version looks fine right up until it is run on the real GPU.
    const float slot = float(gl_VertexID);
    v_tint = vec3(0.95 - 0.55 * slot * 0.5,
                  0.30 + 0.45 * slot * 0.5,
                  0.35 + 0.50 * slot * 0.5);

    // z = 1.0 is the NEAR plane here, not the far one: this engine uses
    // reversed-Z and clears the depth buffer to 0.0, which means "infinitely
    // far". The z = 0.0 that every tutorial writes would sit behind the
    // cleared depth and this triangle would never appear. See gfx/depth.h.
    gl_Position = vec4(corners[gl_VertexID], 1.0, 1.0);
}
