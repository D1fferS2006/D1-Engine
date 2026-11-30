// d1/gfx/mesh.h
//
// What it does: a piece of geometry that owns everything it needs — its
// vertices, its indices, and the description tying them together — and knows
// how to draw itself.
//
// Why it exists: Buffer and VertexArray are the right pieces and the wrong
// amount of typing. Drawing one shape means keeping three objects alive in
// step, remembering how many indices there were and what size they are, and
// getting glDrawElements' arguments right every time. None of that is a
// decision; it is bookkeeping, and bookkeeping is what a type is for.
//
// The difference it makes at a call site is four lines becoming one:
//
//     mesh.bind();                                         →   mesh.draw();
//     glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_SHORT, nullptr);
//
// A Mesh owns its buffers, unlike VertexArray which only points at them. That
// is the trade: a VertexArray can share one buffer between several
// descriptions, and a Mesh cannot, in exchange for there being nothing to keep
// alive by hand.
//
// How it connects: Material is the other half — this is the shape, that is how
// it looks. render3d/MeshGen will produce these; assets/Model will load them.

#pragma once

#include "d1/gfx/buffer.h"
#include "d1/gfx/vertex_array.h"

#include <cstddef>
#include <cstdint>
#include <span>

namespace d1::gfx {

// What the vertices are read as. Triangles is nearly always the answer;
// strips save memory on long connected surfaces, and the line and point modes
// are mostly for debug drawing.
enum class Primitive {
    Triangles,
    TriangleStrip,
    Lines,
    LineStrip,
    Points,
};

struct MeshDesc {
    const void* vertices     = nullptr;  // may be null to allocate without filling
    size_t      vertex_bytes = 0;
    int         vertex_count = 0;        // how many, which indices cannot tell us

    VertexLayout layout;

    const void* indices     = nullptr;  // null for a mesh drawn without them
    size_t      index_count = 0;
    IndexType   index_type  = IndexType::U16;

    Primitive   primitive = Primitive::Triangles;
    BufferUsage usage     = BufferUsage::Static;
};

class Mesh {
public:
    Mesh() = default;

    static Mesh create(const MeshDesc& desc);

    Mesh(Mesh&&) noexcept            = default;
    Mesh& operator=(Mesh&&) noexcept = default;
    Mesh(const Mesh&)                = delete;
    Mesh& operator=(const Mesh&)     = delete;

    bool ok() const { return array_.ok(); }

    // Binds and issues the draw — glDrawElements or glDrawArrays, whichever
    // this mesh was built for.
    void draw() const;

    // Replaces the vertex data of a mesh built with BufferUsage::Dynamic or
    // Stream. The new data must be no longer than what was allocated, and
    // `count` is how many vertices are now live — a particle system's buffer
    // is allocated once at its maximum and drawn with however many exist.
    void update_vertices(const void* data, size_t bytes, int count);

    int       vertex_count() const { return vertex_count_; }
    int       index_count() const { return index_count_; }
    bool      indexed() const { return index_count_ > 0; }
    Primitive primitive() const { return primitive_; }

    const VertexArray& array() const { return array_; }

private:
    Buffer      vertices_;
    Buffer      indices_;
    VertexArray array_;
    int         vertex_count_ = 0;
    int         index_count_  = 0;
    IndexType   index_type_   = IndexType::U16;
    Primitive   primitive_    = Primitive::Triangles;
};

// The two forms call sites actually want. Hand them a vector or an array and
// the byte counts follow, so a wrong sizeof cannot quietly truncate anything.
//
//     Mesh cube = make_mesh(std::span<const Vertex>(vertices), layout,
//                           std::span<const std::uint16_t>(indices));
template <typename V>
Mesh make_mesh(std::span<const V> vertices, const VertexLayout& layout,
               std::span<const std::uint16_t> indices,
               Primitive primitive = Primitive::Triangles) {
    return Mesh::create({ .vertices     = vertices.data(),
                          .vertex_bytes = vertices.size_bytes(),
                          .vertex_count = static_cast<int>(vertices.size()),
                          .layout       = layout,
                          .indices      = indices.data(),
                          .index_count  = indices.size(),
                          .index_type   = IndexType::U16,
                          .primitive    = primitive });
}

template <typename V>
Mesh make_mesh(std::span<const V> vertices, const VertexLayout& layout,
               Primitive primitive = Primitive::Triangles) {
    return Mesh::create({ .vertices     = vertices.data(),
                          .vertex_bytes = vertices.size_bytes(),
                          .vertex_count = static_cast<int>(vertices.size()),
                          .layout       = layout,
                          .primitive    = primitive });
}

}  // namespace d1::gfx
