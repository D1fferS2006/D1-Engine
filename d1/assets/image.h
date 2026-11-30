// d1/assets/image.h
//
// What it does: turns the bytes of a PNG, JPEG or BMP into plain pixels in
// memory — a width, a height, and one byte per channel, tightly packed.
//
// Why it exists: an image file is compressed, and every format compresses
// differently. Decoding one is the same category of job as parsing a TrueType
// outline: tedious, solved, and invisible to how a game behaves — so by the
// dependency policy's own test it is handed to
// [stb_image](../../third_party/stb/stb_image.h), the sibling of the library
// [render2d::Font](../render2d/font.h) already uses. Everything above this
// file is ours.
//
// **There is no OpenGL in here**, which is the same split that keeps a window
// out of `gfx::Camera` and a texture out of `render2d::TextureAtlas`. An Image
// is pixels; uploading them to the GPU is what [library.h](library.h) does,
// and it means every line of this file is tested with no window open.
//
// Four things about the pixels that come out are worth knowing, because three
// of them go against the obvious guess and all four were measured rather than
// assumed:
//
// **The top row comes out first, and nothing is flipped.** The reflex is that
// OpenGL's texture origin is bottom-left and so an image needs turning over on
// the way in. Not here: [TextureAtlas](../render2d/texture_atlas.h) already
// committed 2D to v increasing *downward*, paired with `ortho_2d()`'s downward
// y, precisely so that a sheet comes out the right way up with no flipping
// anywhere. Flipping here would stand every sprite in the engine on its head.
//
// **Asking for fewer channels than the file has converts rather than selects.**
// A four-channel image asked for one channel does not hand back the red
// channel — it hands back the *brightness*, so pure red arrives as 76 rather
// than 255. That is right for turning a photograph grey and wrong for reading
// a mask packed into the red channel, which is the use that will look correct
// in the small and be subtly wrong everywhere.
//
// **Sixteen bits a channel are truncated to eight, silently.** 65535 becomes
// 255 and 32768 becomes 128. Nothing reports that precision was lost, so an
// image authored at 16 bits for a height field arrives as a staircase.
//
// **A corrupt file is not always refused.** stb_image does not verify PNG
// checksums, so a flipped byte can decode into wrong pixels rather than an
// error. Wrong pixels are visible; this is a note, not a hazard.
//
// How to use it:
//
//     std::optional<Image> img = Image::from_file(asset_path("textures/hero.png"));
//     if (!img) return;                     // the log says why
//     const uint8_t* top_left = img->pixel(0, 0);
//
// How it connects: `core/file.h` reads the bytes — there is no file handling
// in stb_image at all, because the vendored translation unit switches it off.
// [library.h](library.h) is what turns one of these into a `gfx::Texture2D`
// and keeps it. [GlyphAtlas](../render2d/glyph_atlas.h) builds the other kind
// of pixels, the ones a font rasterises, and does not go through here.

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <vector>

namespace d1::assets {

class Image {
public:
    Image() = default;

    // How many channels the pixels should come out as, whatever the file
    // holds. Four is the default because it is what a GPU texture wants and
    // what avoids a row-alignment rule that catches everyone once.
    static constexpr int rgba = 4;

    // Both log why and return nothing on a file that is missing, is not an
    // image, or is a format this build left out — see stb_image.cpp for which
    // three are compiled in and why the other six are not.
    //
    // `channels` may be 1, 2, 3 or 4. Zero means "however many the file has",
    // which is the only way to find out without decoding twice, and which
    // leaves the caller to handle all four cases.
    static std::optional<Image> from_file(const std::filesystem::path& path, int channels = rgba);
    static std::optional<Image> from_memory(std::span<const std::byte> bytes, int channels = rgba);

    // Pixels built rather than loaded — a generated texture, a test, a
    // one-pixel white image to tint. `pixels` must hold width * height *
    // channels bytes; anything else is rejected and logged.
    static std::optional<Image> from_pixels(std::vector<std::uint8_t> pixels, int width, int height,
                                            int channels);

    bool empty() const { return pixels_.empty(); }
    int  width() const { return width_; }
    int  height() const { return height_; }
    int  channels() const { return channels_; }

    // How many channels the file itself held, before any conversion. Zero for
    // an image that was built rather than decoded.
    int source_channels() const { return source_channels_; }

    // Row-major, top row first, tightly packed: pixel (x, y) channel c is
    // pixels()[(y * width() + x) * channels() + c].
    std::span<const std::uint8_t> pixels() const { return pixels_; }

    // The first byte of one pixel, or nullptr outside the image. Bounds are
    // checked here because reading one pixel past the right-hand edge is the
    // same arithmetic as reading the first pixel of the next row, which does
    // not crash and does not look wrong until it does.
    const std::uint8_t* pixel(int x, int y) const;

    std::size_t byte_size() const { return pixels_.size(); }

private:
    std::vector<std::uint8_t> pixels_;
    int                       width_           = 0;
    int                       height_          = 0;
    int                       channels_        = 0;
    int                       source_channels_ = 0;
};

}  // namespace d1::assets
