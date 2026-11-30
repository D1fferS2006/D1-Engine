// d1/gfx/texture.h
//
// What it does: holds an image in GPU memory and describes how a shader is
// allowed to read it — what happens between the pixels, what happens past the
// edges, and whether smaller copies exist for when it is far away.
//
// Why it exists: a texture is not just the pixels. The same image with the
// wrong filter is a blurry mess or a shimmering one, and with the wrong wrap
// mode has a seam down one side. Those settings are six calls that are easy to
// forget and produce artefacts rather than errors, so they are part of creating
// one here rather than something to remember afterwards.
//
// **Mipmaps** are the setting worth understanding. A texture drawn smaller than
// its own resolution has more pixels than the screen has room for, so the GPU
// picks some and drops the rest — and which ones it picks changes as the camera
// moves, which is what makes distant detail crawl and sparkle. Mipmaps are the
// same image pre-shrunk to half, quarter, eighth and so on; the GPU reads the
// size that matches, and the crawling stops. They cost a third more memory and
// are almost always worth it.
//
// How it connects: Framebuffer renders *into* one of these rather than onto the
// screen. Material will hold several and bind them to the units a shader reads.
// Loading one from a PNG belongs to assets/, not here — this is the GPU side.

#pragma once

#include <cstddef>

namespace d1::gfx {

// What one pixel is. The depth formats exist so that a Framebuffer can hold a
// depth buffer as a texture and a shader can read it afterwards.
enum class TextureFormat {
    R8,        // one channel, 8 bits — masks, height fields
    RG8,       // two — normal maps that reconstruct the third channel
    RGBA8,     // the normal case
    SRGB8A8,   // RGBA8 whose colour channels are sRGB and are converted to
               // linear when read. What a colour texture from an artist is
    R16F,      // half-float, one channel
    RGBA16F,   // half-float colour — high dynamic range
    R32F,
    RGBA32F,
    Depth16,
    Depth24,   // the fixed-point depth a window gives you
    Depth32F,  // floating point, and what reversed-Z needs to earn its precision
};

bool is_depth_format(TextureFormat format);

// How the GPU reads between pixels.
enum class Filter {
    Nearest,  // the nearest pixel, hard edges — pixel art, and data textures
    Linear,   // blended between the four nearest
};

// How the channels a shader reads map to the channels actually stored. A
// one-channel texture is read as `(r, 0, 0, 1)` by default, which is almost
// never what a one-channel texture is *for*: a coverage mask — a glyph, a
// stencil, a distance field — wants to come out white with the coverage in
// alpha, so that blending does the right thing and no special shader is
// needed. That is one GL call at creation, and it is why text can be drawn by
// the ordinary sprite shader.
enum class Swizzle {
    None,        // r, g, b, a exactly as stored
    RedAsAlpha,  // (1, 1, 1, r) — a mask read as white, its coverage in alpha
};

// What happens outside 0..1.
enum class Wrap {
    Repeat,          // tiles
    MirroredRepeat,  // tiles, flipped each time, so tile seams never meet
    ClampToEdge,     // the edge pixel is stretched outward — what a render target wants
};

struct TextureDesc {
    int           width  = 0;
    int           height = 0;
    TextureFormat format = TextureFormat::RGBA8;

    Filter min_filter = Filter::Linear;  // used when drawn smaller than itself
    Filter mag_filter = Filter::Linear;  // used when drawn larger

    Wrap wrap_s = Wrap::Repeat;  // horizontally
    Wrap wrap_t = Wrap::Repeat;  // vertically

    Swizzle swizzle = Swizzle::None;

    // Allocates the smaller copies. They still have to be filled — either by
    // generate_mipmaps() after uploading, or by uploading each level.
    bool mipmaps = false;
};

// How many mip levels an image of this size has, counting the full-size one.
// Halving until a side reaches 1: a 256x256 texture has 9, and a 1x1 has 1.
int mip_levels(int width, int height);

class Texture2D {
public:
    Texture2D() = default;

    // Allocates without filling. The contents are undefined until uploaded or
    // rendered into — which is exactly what a render target wants.
    static Texture2D create(const TextureDesc& desc);

    // Allocates and fills in one step, from tightly packed pixels matching the
    // format. Generates mipmaps if the description asked for them.
    static Texture2D from_pixels(const TextureDesc& desc, const void* pixels);

    ~Texture2D();

    Texture2D(Texture2D&& other) noexcept;
    Texture2D& operator=(Texture2D&& other) noexcept;
    Texture2D(const Texture2D&)            = delete;
    Texture2D& operator=(const Texture2D&) = delete;

    bool ok() const { return id_ != 0; }

    // Replaces the whole of level 0. `pixels` must hold width * height pixels
    // of the format this was created with.
    void upload(const void* pixels);

    // Replaces a rectangle of level 0. `x` and `y` are row and column indices
    // into the texture's own storage — so y = 0 is the first row of whatever
    // `upload()` was last handed, and a uv of v = 0 samples that same row.
    //
    // For an atlas filled a little at a time this is the difference between
    // uploading one glyph and uploading the whole texture again.
    //
    // **`source_row_pixels` is how far apart the rows of `pixels` are**, and
    // getting it wrong is a bug worth describing because it is invisible in
    // the code. Zero means tightly packed: row 1 begins `width` pixels after
    // row 0, which is what a standalone image looks like. Anything else means
    // the region is a window onto a *larger* image — a glyph rasterised
    // straight into the middle of an atlas, say — and then the rows are that
    // image's width apart, not the region's.
    //
    // Left at zero for a windowed source, this reads `width * height` bytes
    // straight off the pointer: row 0 is the region, and every row after it is
    // whatever happened to follow in memory.
    void upload_region(int x, int y, int width, int height, const void* pixels,
                       int source_row_pixels = 0);

    // Fills every smaller level from level 0. Cheap, and done on the GPU.
    void generate_mipmaps();

    // Makes it readable by a shader as `unit`. A sampler uniform is set to the
    // unit *number* — set("u_texture", 0) for unit 0 — not to the texture.
    void bind(unsigned unit) const;

    int           width() const { return width_; }
    int           height() const { return height_; }
    TextureFormat format() const { return format_; }
    unsigned      id() const { return id_; }

private:
    void destroy();

    unsigned      id_     = 0;
    int           width_  = 0;
    int           height_ = 0;
    TextureFormat format_ = TextureFormat::RGBA8;
    bool          has_mipmaps_ = false;
};

}  // namespace d1::gfx
