// d1/gfx/framebuffer.h
//
// What it does: a place to draw that is not the window. The result lands in a
// texture, which the next draw can read.
//
// Why it exists: almost everything that makes a scene look finished is a second
// pass over the first one. Bloom, tone mapping, depth of field, a shadow map, a
// reflection, a mirror, a minimap, a picking buffer — every one of them is
// "render this somewhere else, then use it." Without render targets the only
// output a frame has is the window, and none of that is possible.
//
// It is also where reversed-Z finally pays. A window's depth buffer is
// fixed-point, and reversing a fixed-point buffer changes nothing — the
// precision is spread evenly either way. A render target can ask for
// Depth32F, and *that* is where near-the-camera precision and an infinite far
// plane stop being a convention and start being the reason distant geometry
// does not z-fight. See gfx/depth.h.
//
// How it connects: holds Texture2Ds, which a shader samples afterwards. The
// post-processing and shadow systems are built entirely out of these.

#pragma once

#include "d1/gfx/texture.h"

namespace d1::gfx {

struct FramebufferDesc {
    int width  = 0;
    int height = 0;

    // What the colour goes into. RGBA16F is the one to pick when the scene is
    // brighter than white somewhere and will be tone-mapped afterwards.
    TextureFormat colour = TextureFormat::RGBA8;
    bool          has_colour = true;

    // Depth32F is the default on purpose — see the note above about reversed-Z.
    TextureFormat depth     = TextureFormat::Depth32F;
    bool          has_depth = true;

    // Render targets are read back with a shader that samples exactly the
    // rectangle it drew, so anything outside it is a mistake rather than
    // something to tile. ClampToEdge makes that mistake look like a stretched
    // edge instead of the opposite side of the image.
    Filter filter = Filter::Linear;
};

class Framebuffer {
public:
    Framebuffer() = default;

    static Framebuffer create(const FramebufferDesc& desc);

    ~Framebuffer();

    Framebuffer(Framebuffer&& other) noexcept;
    Framebuffer& operator=(Framebuffer&& other) noexcept;
    Framebuffer(const Framebuffer&)            = delete;
    Framebuffer& operator=(const Framebuffer&) = delete;

    // False if it was never created, or if the driver rejected the combination
    // of attachments. The reason is logged either way.
    bool ok() const { return id_ != 0 && complete_; }

    // Draws go here from now on, and the viewport is set to its size — those
    // two always belong together, and forgetting the second is how a pass ends
    // up drawn into one corner of a target.
    void bind() const;

    // Back to the window. The size has to be given because a framebuffer has no
    // way to know what the window is now.
    static void bind_default(int width, int height);

    // The textures drawn into. Valid only while the Framebuffer is alive.
    const Texture2D& colour_texture() const { return colour_; }
    const Texture2D& depth_texture() const { return depth_; }

    int      width() const { return width_; }
    int      height() const { return height_; }
    unsigned id() const { return id_; }

private:
    void destroy();

    unsigned  id_       = 0;
    int       width_    = 0;
    int       height_   = 0;
    bool      complete_ = false;
    Texture2D colour_;
    Texture2D depth_;
};

}  // namespace d1::gfx
