#include "d1/gfx/texture.h"

#include "d1/core/log.h"

#include <glad/gl.h>

#include <utility>

namespace d1::gfx {
namespace {

// The three things OpenGL wants for a format: how it is stored on the GPU, and
// — for uploads — how the bytes being handed over are arranged.
struct FormatInfo {
    GLenum internal_format = GL_RGBA8;  // how the GPU keeps it
    GLenum pixel_format    = GL_RGBA;   // how uploaded bytes are ordered
    GLenum pixel_type      = GL_UNSIGNED_BYTE;
};

FormatInfo info_of(TextureFormat format) {
    switch (format) {
        case TextureFormat::R8:       return { GL_R8, GL_RED, GL_UNSIGNED_BYTE };
        case TextureFormat::RG8:      return { GL_RG8, GL_RG, GL_UNSIGNED_BYTE };
        case TextureFormat::RGBA8:    return { GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE };
        case TextureFormat::SRGB8A8:  return { GL_SRGB8_ALPHA8, GL_RGBA, GL_UNSIGNED_BYTE };
        case TextureFormat::R16F:     return { GL_R16F, GL_RED, GL_FLOAT };
        case TextureFormat::RGBA16F:  return { GL_RGBA16F, GL_RGBA, GL_FLOAT };
        case TextureFormat::R32F:     return { GL_R32F, GL_RED, GL_FLOAT };
        case TextureFormat::RGBA32F:  return { GL_RGBA32F, GL_RGBA, GL_FLOAT };
        case TextureFormat::Depth16:  return { GL_DEPTH_COMPONENT16, GL_DEPTH_COMPONENT, GL_FLOAT };
        case TextureFormat::Depth24:  return { GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT, GL_FLOAT };
        case TextureFormat::Depth32F: return { GL_DEPTH_COMPONENT32F, GL_DEPTH_COMPONENT, GL_FLOAT };
    }
    return {};
}

GLenum gl_wrap(Wrap wrap) {
    switch (wrap) {
        case Wrap::Repeat:         return GL_REPEAT;
        case Wrap::MirroredRepeat: return GL_MIRRORED_REPEAT;
        case Wrap::ClampToEdge:    return GL_CLAMP_TO_EDGE;
    }
    return GL_REPEAT;
}

// The minification filter is the one that has to know about mipmaps: without
// them GL_LINEAR reads the full-size image at every distance, which is the
// shimmering this is meant to avoid. GL_LINEAR_MIPMAP_LINEAR is trilinear —
// blended within a level and between the two levels either side.
GLenum gl_min_filter(Filter filter, bool mipmaps) {
    if (!mipmaps) return filter == Filter::Nearest ? GL_NEAREST : GL_LINEAR;
    return filter == Filter::Nearest ? GL_NEAREST_MIPMAP_NEAREST : GL_LINEAR_MIPMAP_LINEAR;
}

}  // namespace

bool is_depth_format(TextureFormat format) {
    return format == TextureFormat::Depth16 || format == TextureFormat::Depth24 ||
           format == TextureFormat::Depth32F;
}

int mip_levels(int width, int height) {
    int size   = width > height ? width : height;
    int levels = 1;
    while (size > 1) {
        size /= 2;
        ++levels;
    }
    return levels;
}

Texture2D Texture2D::create(const TextureDesc& desc) {
    Texture2D texture;

    if (desc.width <= 0 || desc.height <= 0) {
        log_error("texture created with a size of {}x{}", desc.width, desc.height);
        return texture;
    }

    texture.width_       = desc.width;
    texture.height_      = desc.height;
    texture.format_      = desc.format;
    texture.has_mipmaps_ = desc.mipmaps;

    const FormatInfo info   = info_of(desc.format);
    const int        levels = desc.mipmaps ? mip_levels(desc.width, desc.height) : 1;

    glCreateTextures(GL_TEXTURE_2D, 1, &texture.id_);

    // glTextureStorage2D rather than glTexImage2D: it allocates every level at
    // once and fixes the size and format for good. Immutable storage is not a
    // restriction worth minding — a texture that changes size is a new texture
    // — and it lets the driver stop re-checking completeness on every use.
    glTextureStorage2D(texture.id_, levels, info.internal_format, desc.width, desc.height);

    glTextureParameteri(texture.id_, GL_TEXTURE_MIN_FILTER,
                        static_cast<GLint>(gl_min_filter(desc.min_filter, desc.mipmaps)));
    glTextureParameteri(texture.id_, GL_TEXTURE_MAG_FILTER,
                        desc.mag_filter == Filter::Nearest ? GL_NEAREST : GL_LINEAR);
    glTextureParameteri(texture.id_, GL_TEXTURE_WRAP_S, static_cast<GLint>(gl_wrap(desc.wrap_s)));
    glTextureParameteri(texture.id_, GL_TEXTURE_WRAP_T, static_cast<GLint>(gl_wrap(desc.wrap_t)));

    if (desc.swizzle == Swizzle::RedAsAlpha) {
        // The shader asks for rgba and gets (1, 1, 1, red). Nothing else in
        // the pipeline has to know this texture has one channel.
        const GLint mask[4] = { GL_ONE, GL_ONE, GL_ONE, GL_RED };
        glTextureParameteriv(texture.id_, GL_TEXTURE_SWIZZLE_RGBA, mask);
    }

    return texture;
}

Texture2D Texture2D::from_pixels(const TextureDesc& desc, const void* pixels) {
    Texture2D texture = create(desc);
    if (!texture.ok()) return texture;

    texture.upload(pixels);
    if (desc.mipmaps) texture.generate_mipmaps();
    return texture;
}

Texture2D::~Texture2D() { destroy(); }

Texture2D::Texture2D(Texture2D&& other) noexcept
    : id_(std::exchange(other.id_, 0)),
      width_(std::exchange(other.width_, 0)),
      height_(std::exchange(other.height_, 0)),
      format_(other.format_),
      has_mipmaps_(other.has_mipmaps_) {}

Texture2D& Texture2D::operator=(Texture2D&& other) noexcept {
    if (this == &other) return *this;
    destroy();
    id_          = std::exchange(other.id_, 0);
    width_       = std::exchange(other.width_, 0);
    height_      = std::exchange(other.height_, 0);
    format_      = other.format_;
    has_mipmaps_ = other.has_mipmaps_;
    return *this;
}

void Texture2D::destroy() {
    if (id_ != 0) glDeleteTextures(1, &id_);
    id_     = 0;
    width_  = 0;
    height_ = 0;
}

void Texture2D::upload(const void* pixels) {
    if (id_ == 0 || pixels == nullptr) return;

    const FormatInfo info = info_of(format_);

    // Rows are assumed tightly packed. OpenGL's default is to expect each row
    // padded to a multiple of four bytes, which silently skews any image whose
    // row length is not — a three-byte-per-pixel image of odd width, most often.
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTextureSubImage2D(id_, 0, 0, 0, width_, height_, info.pixel_format, info.pixel_type,
                        pixels);
}

void Texture2D::upload_region(int x, int y, int width, int height, const void* pixels,
                              int source_row_pixels) {
    if (id_ == 0 || pixels == nullptr || width <= 0 || height <= 0) return;

    if (x < 0 || y < 0 || x + width > width_ || y + height > height_) {
        log_error("texture region {},{} {}x{} does not fit in {}x{}", x, y, width, height, width_,
                  height_);
        return;
    }

    const FormatInfo info = info_of(format_);
    // Tightly packed rows, for the reason upload() gives above — and it
    // matters more here, because a region is usually an odd size. A glyph 17
    // pixels wide in a one-channel atlas is exactly the case that breaks.
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    // And this is how a region cut out of a bigger image is read correctly.
    // Without it, only the first row of such a source lands where it should
    // and the rest is whatever followed it in memory.
    if (source_row_pixels > 0) glPixelStorei(GL_UNPACK_ROW_LENGTH, source_row_pixels);
    glTextureSubImage2D(id_, 0, x, y, width, height, info.pixel_format, info.pixel_type, pixels);
    if (source_row_pixels > 0) glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
}

void Texture2D::generate_mipmaps() {
    if (id_ == 0) return;
    if (!has_mipmaps_) {
        log_warn("generate_mipmaps on a texture created without TextureDesc::mipmaps — there are "
                 "no levels to fill");
        return;
    }
    glGenerateTextureMipmap(id_);
}

void Texture2D::bind(unsigned unit) const { glBindTextureUnit(unit, id_); }

}  // namespace d1::gfx
