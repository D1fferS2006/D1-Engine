// d1/gfx/buffer.h
//
// What it does: holds a block of bytes in GPU memory — vertices, indices, or
// values a shader reads in bulk.
//
// Why it exists: everything drawn from here on is drawn out of one of these.
// Raw OpenGL buffers are a handle you must remember to delete, reached through
// a "bind it, then talk about whatever is bound" rule that makes every function
// silently depend on what the last one did. This wraps both away: the handle
// frees itself, and every call names the buffer it acts on.
//
// Direct State Access is the reason the second half of that is possible.
// glCreateBuffers and glNamedBufferData take the buffer as an argument, so
// nothing here binds anything, and no function can be broken by whatever ran
// before it. That is a GL 4.5 feature and is one of the three things this
// engine asks 4.6 for.
//
// How it connects: VertexArray describes how a Buffer's bytes are laid out;
// Mesh will own a pair of them. Uniform and storage buffers are the same
// object with a different type — the GPU does not care what is in them, only
// what a draw call says they are.

#pragma once

#include <cstddef>
#include <span>

namespace d1::gfx {

// What the buffer is for. This is not a property of the memory — the same
// bytes could be read as vertices or as anything else — it only sets the
// target the buffer is first bound to, which is what tells the driver how to
// place it.
enum class BufferType {
    Vertex,   // per-vertex data: positions, normals, colours
    Index,    // which vertices a triangle uses, so a shared corner is stored once
    Uniform,  // a block of values every invocation of a shader reads
    Storage,  // large read/write data for compute shaders
};

// How often the contents will change. A hint, not a rule: getting it wrong
// costs performance and never correctness.
enum class BufferUsage {
    Static,   // uploaded once, drawn many times — most geometry
    Dynamic,  // rewritten every few frames
    Stream,   // rewritten every frame and drawn once, like a sprite batch
};

class Buffer {
public:
    Buffer() = default;

    // Creates and fills in one step. `data` may be null to allocate without
    // filling, which is what a buffer written every frame wants.
    Buffer(BufferType type, const void* data, size_t bytes,
           BufferUsage usage = BufferUsage::Static);

    ~Buffer();

    // Owns a GPU allocation, so it moves and does not copy — two objects
    // believing they own one buffer would free it twice.
    Buffer(Buffer&& other) noexcept;
    Buffer& operator=(Buffer&& other) noexcept;
    Buffer(const Buffer&)            = delete;
    Buffer& operator=(const Buffer&) = delete;

    bool ok() const { return id_ != 0; }

    // Overwrites part of the contents. The buffer must already be at least
    // offset + bytes long; this never grows it.
    void update(const void* data, size_t bytes, size_t offset = 0);

    // Replaces the contents from the start, having first told the driver that
    // what was there is not wanted. That second part is the whole point: a
    // buffer the GPU may still be reading from cannot be written to until it
    // has finished, so a plain update() on a buffer rewritten every frame can
    // wait on last frame's draw. Orphaning it first — handing the allocation
    // back and asking for another — lets the driver give us fresh memory
    // immediately and free the old one when the draw using it retires.
    //
    // Measured on this machine, 1.53 MB of sprite vertices a frame:
    // update() 1.08 ms, update_discard() 0.70 ms. Keeps the buffer's size, so
    // whatever a VertexArray was told about it stays true.
    void update_discard(const void* data, size_t bytes);

    // Throws the contents away and allocates a new size. Used when a
    // per-frame buffer needs to hold more than it did last frame.
    void resize(size_t bytes, BufferUsage usage);

    size_t     size() const { return size_; }
    BufferType type() const { return type_; }
    unsigned   id() const { return id_; }  // the raw GL name

private:
    void destroy();

    unsigned    id_    = 0;
    size_t      size_  = 0;
    BufferType  type_  = BufferType::Vertex;
    BufferUsage usage_ = BufferUsage::Static;
};

// The form most call sites want: hand it a vector or an array and it works out
// the byte count itself, so a wrong sizeof cannot silently truncate the upload.
//
//     const std::vector<Vertex> vertices = ...;
//     Buffer vbo = make_buffer(BufferType::Vertex, std::span<const Vertex>(vertices));
template <typename T>
Buffer make_buffer(BufferType type, std::span<const T> data,
                   BufferUsage usage = BufferUsage::Static) {
    return Buffer(type, data.data(), data.size_bytes(), usage);
}

}  // namespace d1::gfx
