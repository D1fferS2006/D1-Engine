#include "d1/gfx/framebuffer.h"

#include "d1/core/log.h"

#include <glad/gl.h>

#include <utility>

namespace d1::gfx {
namespace {

const char* status_name(GLenum status) {
    switch (status) {
        case GL_FRAMEBUFFER_COMPLETE:                      return "complete";
        case GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT:         return "incomplete attachment";
        case GL_FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT: return "no attachments";
        case GL_FRAMEBUFFER_INCOMPLETE_DRAW_BUFFER:        return "incomplete draw buffer";
        case GL_FRAMEBUFFER_INCOMPLETE_READ_BUFFER:        return "incomplete read buffer";
        case GL_FRAMEBUFFER_UNSUPPORTED:                   return "unsupported combination";
        case GL_FRAMEBUFFER_INCOMPLETE_MULTISAMPLE:        return "multisample mismatch";
        default:                                           return "unknown";
    }
}

}  // namespace

Framebuffer Framebuffer::create(const FramebufferDesc& desc) {
    Framebuffer target;

    if (desc.width <= 0 || desc.height <= 0) {
        log_error("framebuffer created with a size of {}x{}", desc.width, desc.height);
        return target;
    }
    if (!desc.has_colour && !desc.has_depth) {
        log_error("framebuffer created with neither a colour nor a depth attachment");
        return target;
    }

    target.width_  = desc.width;
    target.height_ = desc.height;

    glCreateFramebuffers(1, &target.id_);

    if (desc.has_colour) {
        target.colour_ = Texture2D::create({ .width      = desc.width,
                                             .height     = desc.height,
                                             .format     = desc.colour,
                                             .min_filter = desc.filter,
                                             .mag_filter = desc.filter,
                                             .wrap_s     = Wrap::ClampToEdge,
                                             .wrap_t     = Wrap::ClampToEdge,
                                             .mipmaps    = false });
        glNamedFramebufferTexture(target.id_, GL_COLOR_ATTACHMENT0, target.colour_.id(), 0);
    } else {
        // A depth-only target — a shadow map. Both have to be told explicitly,
        // or the framebuffer is incomplete for having a colour buffer it was
        // never given.
        glNamedFramebufferDrawBuffer(target.id_, GL_NONE);
        glNamedFramebufferReadBuffer(target.id_, GL_NONE);
    }

    if (desc.has_depth) {
        if (!is_depth_format(desc.depth)) {
            log_error("framebuffer depth attachment was given a colour format");
            return target;
        }
        target.depth_ = Texture2D::create({ .width      = desc.width,
                                            .height     = desc.height,
                                            .format     = desc.depth,
                                            // Nearest: depth is a measurement, and blending two
                                            // depths produces a distance nothing is actually at.
                                            .min_filter = Filter::Nearest,
                                            .mag_filter = Filter::Nearest,
                                            .wrap_s     = Wrap::ClampToEdge,
                                            .wrap_t     = Wrap::ClampToEdge,
                                            .mipmaps    = false });
        glNamedFramebufferTexture(target.id_, GL_DEPTH_ATTACHMENT, target.depth_.id(), 0);
    }

    const GLenum status = glCheckNamedFramebufferStatus(target.id_, GL_FRAMEBUFFER);
    target.complete_    = (status == GL_FRAMEBUFFER_COMPLETE);
    if (!target.complete_) {
        log_error("framebuffer {}x{} is not usable: {}", desc.width, desc.height,
                  status_name(status));
    }

    return target;
}

Framebuffer::~Framebuffer() { destroy(); }

Framebuffer::Framebuffer(Framebuffer&& other) noexcept
    : id_(std::exchange(other.id_, 0)),
      width_(std::exchange(other.width_, 0)),
      height_(std::exchange(other.height_, 0)),
      complete_(std::exchange(other.complete_, false)),
      colour_(std::move(other.colour_)),
      depth_(std::move(other.depth_)) {}

Framebuffer& Framebuffer::operator=(Framebuffer&& other) noexcept {
    if (this == &other) return *this;
    destroy();
    id_       = std::exchange(other.id_, 0);
    width_    = std::exchange(other.width_, 0);
    height_   = std::exchange(other.height_, 0);
    complete_ = std::exchange(other.complete_, false);
    colour_   = std::move(other.colour_);
    depth_    = std::move(other.depth_);
    return *this;
}

void Framebuffer::destroy() {
    if (id_ != 0) glDeleteFramebuffers(1, &id_);
    id_       = 0;
    complete_ = false;
}

void Framebuffer::bind() const {
    glBindFramebuffer(GL_FRAMEBUFFER, id_);
    glViewport(0, 0, width_, height_);
}

void Framebuffer::bind_default(int width, int height) {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
}

}  // namespace d1::gfx
