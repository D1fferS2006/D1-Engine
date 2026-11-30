#include "d1/gfx/mesh.h"

#include "d1/core/log.h"

#include <glad/gl.h>

namespace d1::gfx {
namespace {

GLenum gl_primitive(Primitive primitive) {
    switch (primitive) {
        case Primitive::Triangles:     return GL_TRIANGLES;
        case Primitive::TriangleStrip: return GL_TRIANGLE_STRIP;
        case Primitive::Lines:         return GL_LINES;
        case Primitive::LineStrip:     return GL_LINE_STRIP;
        case Primitive::Points:        return GL_POINTS;
    }
    return GL_TRIANGLES;
}

}  // namespace

Mesh Mesh::create(const MeshDesc& desc) {
    Mesh mesh;

    if (desc.vertex_bytes == 0 || desc.vertex_count <= 0) {
        log_error("mesh created with no vertices");
        return mesh;
    }
    if (desc.layout.stride == 0) {
        log_error("mesh created with a layout that has no attributes in it");
        return mesh;
    }

    mesh.vertex_count_ = desc.vertex_count;
    mesh.primitive_    = desc.primitive;

    mesh.vertices_ = Buffer(BufferType::Vertex, desc.vertices, desc.vertex_bytes, desc.usage);
    mesh.array_    = VertexArray::create();
    mesh.array_.set_vertex_buffer(mesh.vertices_, desc.layout);

    if (desc.indices != nullptr && desc.index_count > 0) {
        mesh.index_count_ = static_cast<int>(desc.index_count);
        mesh.index_type_  = desc.index_type;
        mesh.indices_ = Buffer(BufferType::Index, desc.indices,
                               desc.index_count * index_size(desc.index_type), desc.usage);
        mesh.array_.set_index_buffer(mesh.indices_, desc.index_type);
    }

    return mesh;
}

void Mesh::draw() const {
    if (!array_.ok()) return;

    array_.bind();

    if (index_count_ > 0) {
        const GLenum type = index_type_ == IndexType::U16 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT;
        glDrawElements(gl_primitive(primitive_), index_count_, type, nullptr);
    } else {
        glDrawArrays(gl_primitive(primitive_), 0, vertex_count_);
    }
}

void Mesh::update_vertices(const void* data, size_t bytes, int count) {
    vertices_.update(data, bytes);
    vertex_count_ = count;
}

}  // namespace d1::gfx
