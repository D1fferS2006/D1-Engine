#version 460 core

// One triangle large enough to cover the screen, built from nothing but the
// vertex index — no buffer, no vertex array contents. Three vertices give the
// corners (-1,-1), (3,-1) and (-1,3), and the part of it inside the screen is
// exactly the screen.
//
// A fullscreen *quad* would do the same job with two triangles and a seam down
// the diagonal where the GPU shades some pixels twice. One triangle has no seam.

out vec2 v_uv;

void main() {
    v_uv = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));

    // z = 1.0 is the near plane under reversed-Z. Depth testing is off for this
    // pass anyway, but writing 0.0 here would be a trap for the next person.
    gl_Position = vec4(v_uv * 2.0 - 1.0, 1.0, 1.0);
}
