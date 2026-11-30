#include "d1/assets/image.h"

#include "d1/core/file.h"
#include "d1/core/log.h"

#include "stb/stb_image.h"

#include <cstring>
#include <utility>

namespace d1::assets {
namespace {

// stb_image reports its last failure through a global string, and that string
// is sometimes empty — a PNG truncated inside its compressed data comes back
// as a null pointer and no reason at all. A log line reading "failed:" with
// nothing after it is worse than no log line, so there is a fallback.
const char* failure_reason() {
    const char* reason = stbi_failure_reason();
    return (reason && *reason) ? reason : "no reason given";
}

bool valid_channel_count(int channels) {
    return channels >= 0 && channels <= 4;
}

}  // namespace

const std::uint8_t* Image::pixel(int x, int y) const {
    if (x < 0 || y < 0 || x >= width_ || y >= height_) return nullptr;
    const std::size_t index =
        (static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) + static_cast<std::size_t>(x))
        * static_cast<std::size_t>(channels_);
    return pixels_.data() + index;
}

std::optional<Image> Image::from_memory(std::span<const std::byte> bytes, int channels) {
    if (!valid_channel_count(channels)) {
        log_error("image: {} channels asked for; it must be 0, 1, 2, 3 or 4", channels);
        return std::nullopt;
    }
    if (bytes.empty()) {
        log_error("image: no bytes to decode");
        return std::nullopt;
    }
    // stb_image takes an int length. A file larger than 2 GB is not a thing
    // this engine will meet, but the cast is the kind that goes wrong quietly.
    if (bytes.size() > static_cast<std::size_t>(INT32_MAX)) {
        log_error("image: {} bytes is larger than the decoder can address", bytes.size());
        return std::nullopt;
    }

    int width = 0, height = 0, in_file = 0;
    // The input is read and not written — confirmed against a copy before this
    // was written — so a const span is safe to hand over.
    stbi_uc* decoded = stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(bytes.data()),
                                             static_cast<int>(bytes.size()), &width, &height,
                                             &in_file, channels);
    if (!decoded) {
        log_error("image: {}", failure_reason());
        return std::nullopt;
    }

    const int out_channels = channels != 0 ? channels : in_file;

    Image image;
    image.width_           = width;
    image.height_          = height;
    image.channels_        = out_channels;
    image.source_channels_ = in_file;

    const std::size_t count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height)
                              * static_cast<std::size_t>(out_channels);
    image.pixels_.resize(count);
    std::memcpy(image.pixels_.data(), decoded, count);
    stbi_image_free(decoded);

    return image;
}

std::optional<Image> Image::from_file(const std::filesystem::path& path, int channels) {
    // The bytes come through core/file.h rather than stb_image's own file
    // support, which this build switches off entirely. One place handles a
    // missing file, one place logs it, and the decoder never sees a path.
    const std::optional<std::vector<std::byte>> bytes = read_binary_file(path);
    if (!bytes) return std::nullopt;  // read_binary_file already said why

    std::optional<Image> image = from_memory(*bytes, channels);
    if (!image) log_error("image: {} could not be decoded", asset_label(path));
    return image;
}

std::optional<Image> Image::from_pixels(std::vector<std::uint8_t> pixels, int width, int height,
                                        int channels) {
    if (width <= 0 || height <= 0 || channels < 1 || channels > 4) {
        log_error("image: {}x{} at {} channels is not an image", width, height, channels);
        return std::nullopt;
    }

    const std::size_t expected = static_cast<std::size_t>(width) * static_cast<std::size_t>(height)
                                 * static_cast<std::size_t>(channels);
    if (pixels.size() != expected) {
        log_error("image: {}x{} at {} channels needs {} bytes, got {}", width, height, channels,
                  expected, pixels.size());
        return std::nullopt;
    }

    Image image;
    image.pixels_          = std::move(pixels);
    image.width_           = width;
    image.height_          = height;
    image.channels_        = channels;
    image.source_channels_ = 0;
    return image;
}

}  // namespace d1::assets
