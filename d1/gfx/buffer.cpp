#include "d1/gfx/buffer.h"

#include "d1/core/assert.h"
#include "d1/core/log.h"

#include <glad/gl.h>

#include <utility>

namespace d1::gfx {
namespace {

GLenum gl_usage(BufferUsage usage) {
    switch (usage) {
        case BufferUsage::Static:  return GL_STATIC_DRAW;
        case BufferUsage::Dynamic: return GL_DYNAMIC_DRAW;
        case BufferUsage::Stream:  return GL_STREAM_DRAW;
    }
    return GL_STATIC_DRAW;
}

}  // namespace

Buffer::Buffer(BufferType type, const void* data, size_t bytes, BufferUsage usage)
    : size_(bytes), type_(type), usage_(usage) {
    // glCreateBuffers, not glGenBuffers: the older call reserves a name and
    // leaves the object uncreated until something binds it, which is exactly
    // the hidden state DSA exists to remove.
    glCreateBuffers(1, &id_);
    glNamedBufferData(id_, static_cast<GLsizeiptr>(bytes), data, gl_usage(usage));

    // Note what is *not* here: no target, and no bind. With DSA a buffer never
    // has to be "the current one" to be filled, so BufferType is bookkeeping
    // for our side — VertexArray reads it to check it was handed the right
    // kind — rather than something OpenGL needs to be told.
}

Buffer::~Buffer() { destroy(); }

Buffer::Buffer(Buffer&& other) noexcept
    : id_(std::exchange(other.id_, 0)),
      size_(std::exchange(other.size_, 0)),
      type_(other.type_),
      usage_(other.usage_) {}

Buffer& Buffer::operator=(Buffer&& other) noexcept {
    if (this == &other) return *this;
    destroy();
    id_    = std::exchange(other.id_, 0);
    size_  = std::exchange(other.size_, 0);
    type_  = other.type_;
    usage_ = other.usage_;
    return *this;
}

void Buffer::destroy() {
    if (id_ != 0) glDeleteBuffers(1, &id_);
    id_   = 0;
    size_ = 0;
}

void Buffer::update(const void* data, size_t bytes, size_t offset) {
    D1_ASSERT(id_ != 0, "updating a buffer that was never created");

    // Writing past the end is undefined behaviour in GL and usually shows up
    // as corrupted geometry somewhere unrelated. Caught here instead.
    if (offset + bytes > size_) {
        log_error("buffer update of {} bytes at offset {} does not fit in {} bytes", bytes,
                  offset, size_);
        return;
    }
    if (bytes == 0) return;

    glNamedBufferSubData(id_, static_cast<GLintptr>(offset), static_cast<GLsizeiptr>(bytes), data);
}

void Buffer::update_discard(const void* data, size_t bytes) {
    D1_ASSERT(id_ != 0, "updating a buffer that was never created");

    if (bytes > size_) {
        log_error("buffer update of {} bytes does not fit in {} bytes", bytes, size_);
        return;
    }

    // Null is what orphans it. Same name, same size, so the VertexArray that
    // was told about this buffer is still correct; only the storage behind it
    // is new.
    glNamedBufferData(id_, static_cast<GLsizeiptr>(size_), nullptr, gl_usage(usage_));
    if (bytes == 0) return;
    glNamedBufferSubData(id_, 0, static_cast<GLsizeiptr>(bytes), data);
}

void Buffer::resize(size_t bytes, BufferUsage usage) {
    D1_ASSERT(id_ != 0, "resizing a buffer that was never created");

    // Passing null orphans the old allocation: the driver hands back fresh
    // memory rather than waiting for frames still reading the old contents.
    glNamedBufferData(id_, static_cast<GLsizeiptr>(bytes), nullptr, gl_usage(usage));
    size_  = bytes;
    usage_ = usage;
}

}  // namespace d1::gfx
