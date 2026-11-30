// d1/gfx/vertex_array.h
//
// What it does: tells the GPU how to read a buffer. A Buffer is a featureless
// block of bytes; a VertexArray is the note attached to it saying "every 32
// bytes is one vertex, the first 12 are a position, the next 12 a normal, the
// last 8 a texture coordinate."
//
// Why it exists: that description is six OpenGL calls per attribute, each
// taking an untyped size, an enum and a byte offset, and getting any one of
// them wrong produces geometry that is merely *wrong* rather than an error.
// VertexLayout computes the offsets and the stride from the order attributes
// are listed, which removes the arithmetic that is easiest to get wrong.
//
// The other half is indices. Drawing a cube from raw triangles means storing
// each of its eight corners three times; with an index buffer the corners are
// stored once and the triangles refer to them by number. That is a third of
// the memory and, more importantly, a third of the vertex shader runs.
//
// A VertexArray does **not** own the buffers it points at. It refers to them,
// so they have to outlive it. Mesh, which owns both together, is the type most
// code should reach for once it exists.
//
// How it connects: Buffer holds the bytes, Shader consumes the attributes at
// the locations named here — `location` matches `layout(location = N)` in the
// vertex shader, and nothing checks that they agree, so they are a contract
// between two files.

#pragma once

#include <cstddef>
#include <vector>

namespace d1::gfx {

class Buffer;

// What one attribute of a vertex is. The names are the GLSL names on purpose:
// AttribType::Vec3 in the layout is `in vec3` in the shader.
enum class AttribType {
    Float,
    Vec2,
    Vec3,
    Vec4,
    Int,
    IVec2,
    IVec3,
    IVec4,
    // Four bytes read as a colour: 0..255 arrives in the shader as 0..1. A
    // vec4 of colour costs 16 bytes; this costs 4 and looks identical.
    UByte4Norm,
};

// Bytes one attribute occupies in a vertex.
size_t attribute_size(AttribType type);

struct VertexAttribute {
    int        location = 0;  // matches layout(location = N) in the vertex shader
    AttribType type     = AttribType::Float;
    size_t     offset   = 0;  // bytes from the start of the vertex
};

// Built by listing attributes in the order they appear in the vertex struct.
// Offsets and stride follow from that order, so there is no arithmetic to get
// wrong — and no way for the layout to disagree with itself.
//
//     struct Vertex { Vec3 position; Vec3 colour; };
//     VertexLayout layout;
//     layout.add(0, AttribType::Vec3).add(1, AttribType::Vec3);
//     // stride is now 24, and colour sits at offset 12
//
// It assumes the struct is packed in that order with no padding, which is true
// of any struct of floats. A struct that mixes sizes can pad, and the
// static_assert pattern in the examples is how that is caught.
struct VertexLayout {
    std::vector<VertexAttribute> attributes;
    size_t                       stride = 0;

    // Appends at the next free offset and grows the stride. Returns *this so
    // the calls can be chained.
    VertexLayout& add(int location, AttribType type);
};

enum class IndexType {
    U16,  // up to 65,535 vertices — enough for most single meshes, half the memory
    U32,
};

size_t index_size(IndexType type);

class VertexArray {
public:
    VertexArray() = default;

    // `create` rather than a constructor that makes the GL object, so that a
    // VertexArray can be declared before there is a context to create it in.
    static VertexArray create();

    ~VertexArray();

    VertexArray(VertexArray&& other) noexcept;
    VertexArray& operator=(VertexArray&& other) noexcept;
    VertexArray(const VertexArray&)            = delete;
    VertexArray& operator=(const VertexArray&) = delete;

    bool ok() const { return id_ != 0; }

    // Attaches a vertex buffer and the description of what is in it. `binding`
    // lets several buffers feed one vertex — positions in one, everything else
    // in another — which matters for a shadow pass that only reads positions.
    void set_vertex_buffer(const Buffer& buffer, const VertexLayout& layout,
                           unsigned binding = 0);

    // Attaches an index buffer. After this, draw with glDrawElements rather
    // than glDrawArrays.
    void set_index_buffer(const Buffer& buffer, IndexType type);

    void bind() const;

    IndexType index_type() const { return index_type_; }
    bool      has_indices() const { return has_indices_; }
    unsigned  id() const { return id_; }

private:
    void destroy();

    unsigned  id_          = 0;
    bool      has_indices_ = false;
    IndexType index_type_  = IndexType::U32;
};

}  // namespace d1::gfx
