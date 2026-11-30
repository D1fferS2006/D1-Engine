#include "d1/gfx/vertex_array.h"

#include "d1/core/assert.h"
#include "d1/core/log.h"
#include "d1/gfx/buffer.h"

#include <glad/gl.h>

#include <utility>

namespace d1::gfx {
namespace {

// How OpenGL is told to read one attribute: how many components, what they
// are, whether 0..255 should arrive as 0..1, and whether it stays an integer
// in the shader rather than being converted to float.
struct AttribFormat {
    int    components = 1;
    GLenum type       = GL_FLOAT;
    bool   normalized = false;
    bool   integer    = false;
};

AttribFormat format_of(AttribType type) {
    switch (type) {
        case AttribType::Float:      return { 1, GL_FLOAT, false, false };
        case AttribType::Vec2:       return { 2, GL_FLOAT, false, false };
        case AttribType::Vec3:       return { 3, GL_FLOAT, false, false };
        case AttribType::Vec4:       return { 4, GL_FLOAT, false, false };
        case AttribType::Int:        return { 1, GL_INT, false, true };
        case AttribType::IVec2:      return { 2, GL_INT, false, true };
        case AttribType::IVec3:      return { 3, GL_INT, false, true };
        case AttribType::IVec4:      return { 4, GL_INT, false, true };
        case AttribType::UByte4Norm: return { 4, GL_UNSIGNED_BYTE, true, false };
    }
    return {};
}

}  // namespace

size_t attribute_size(AttribType type) {
    switch (type) {
        case AttribType::Float:      return 4;
        case AttribType::Vec2:       return 8;
        case AttribType::Vec3:       return 12;
        case AttribType::Vec4:       return 16;
        case AttribType::Int:        return 4;
        case AttribType::IVec2:      return 8;
        case AttribType::IVec3:      return 12;
        case AttribType::IVec4:      return 16;
        case AttribType::UByte4Norm: return 4;
    }
    return 0;
}

size_t index_size(IndexType type) { return type == IndexType::U16 ? 2 : 4; }

VertexLayout& VertexLayout::add(int location, AttribType type) {
    attributes.push_back({ location, type, stride });
    stride += attribute_size(type);
    return *this;
}

// ------------------------------------------------------------- VertexArray

VertexArray VertexArray::create() {
    VertexArray array;
    glCreateVertexArrays(1, &array.id_);
    return array;
}

VertexArray::~VertexArray() { destroy(); }

VertexArray::VertexArray(VertexArray&& other) noexcept
    : id_(std::exchange(other.id_, 0)),
      has_indices_(other.has_indices_),
      index_type_(other.index_type_) {}

VertexArray& VertexArray::operator=(VertexArray&& other) noexcept {
    if (this == &other) return *this;
    destroy();
    id_          = std::exchange(other.id_, 0);
    has_indices_ = other.has_indices_;
    index_type_  = other.index_type_;
    return *this;
}

void VertexArray::destroy() {
    if (id_ != 0) glDeleteVertexArrays(1, &id_);
    id_ = 0;
}

void VertexArray::set_vertex_buffer(const Buffer& buffer, const VertexLayout& layout,
                                    unsigned binding) {
    D1_ASSERT(id_ != 0, "setting a vertex buffer on a vertex array that was never created");

    if (buffer.type() != BufferType::Vertex) {
        log_error("set_vertex_buffer was given a buffer that is not a vertex buffer");
        return;
    }
    if (layout.stride == 0) {
        log_error("set_vertex_buffer was given a layout with no attributes in it");
        return;
    }

    // One call says where the data is and how far apart vertices are; the rest
    // describe the attributes reading from it. Splitting those two is what
    // lets several layouts share one buffer, and one layout be re-pointed at a
    // different buffer without re-describing it.
    glVertexArrayVertexBuffer(id_, binding, buffer.id(), 0,
                              static_cast<GLsizei>(layout.stride));

    for (const VertexAttribute& attribute : layout.attributes) {
        const AttribFormat format = format_of(attribute.type);
        const GLuint       index  = static_cast<GLuint>(attribute.location);

        glEnableVertexArrayAttrib(id_, index);

        // Integer attributes go through a different call. Sending them through
        // the float one converts them to float on the way in, and then an
        // `in int` in the shader reads rubbish — with no error anywhere.
        if (format.integer) {
            glVertexArrayAttribIFormat(id_, index, format.components, format.type,
                                       static_cast<GLuint>(attribute.offset));
        } else {
            glVertexArrayAttribFormat(id_, index, format.components, format.type,
                                      format.normalized ? GL_TRUE : GL_FALSE,
                                      static_cast<GLuint>(attribute.offset));
        }

        glVertexArrayAttribBinding(id_, index, binding);
    }
}

void VertexArray::set_index_buffer(const Buffer& buffer, IndexType type) {
    D1_ASSERT(id_ != 0, "setting an index buffer on a vertex array that was never created");

    if (buffer.type() != BufferType::Index) {
        log_error("set_index_buffer was given a buffer that is not an index buffer");
        return;
    }

    glVertexArrayElementBuffer(id_, buffer.id());
    has_indices_ = true;
    index_type_  = type;
}

void VertexArray::bind() const { glBindVertexArray(id_); }

}  // namespace d1::gfx
