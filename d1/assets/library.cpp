#include "d1/assets/library.h"

#include "d1/core/log.h"
#include "d1/platform/audio_device.h"

#include <utility>

namespace d1::assets {

std::optional<gfx::TextureFormat> texture_format_for(int channels) {
    switch (channels) {
        case 1: return gfx::TextureFormat::R8;
        case 2: return gfx::TextureFormat::RG8;
        case 4: return gfx::TextureFormat::RGBA8;
        default: return std::nullopt;
    }
}

Library::Library() {
    images.set_loader([](const std::filesystem::path& file,
                         std::vector<std::filesystem::path>&) { return Image::from_file(file); });

    textures.set_loader([this](const std::filesystem::path&              file,
                               std::vector<std::filesystem::path>&) -> std::optional<gfx::Texture2D> {
        const std::optional<gfx::TextureFormat> format = texture_format_for(texture_options.channels);
        if (!format) {
            log_error("assets: {} channels has no texture format; use 1, 2 or 4",
                      texture_options.channels);
            return std::nullopt;
        }

        const std::optional<Image> image = Image::from_file(file, texture_options.channels);
        if (!image) return std::nullopt;

        gfx::Texture2D texture = gfx::Texture2D::from_pixels(
            gfx::TextureDesc{ .width      = image->width(),
                              .height     = image->height(),
                              .format     = *format,
                              .min_filter = texture_options.min_filter,
                              .mag_filter = texture_options.mag_filter,
                              .wrap_s     = texture_options.wrap_s,
                              .wrap_t     = texture_options.wrap_t,
                              .swizzle    = texture_options.swizzle,
                              .mipmaps    = texture_options.mipmaps },
            image->pixels().data());
        if (!texture.ok()) return std::nullopt;
        return texture;
    });

    // The key is the stem, and both halves are reported as read, so saving
    // either one rebuilds the program. A shader that fails to compile leaves
    // the previous one in place twice over: gfx::Shader keeps its last working
    // program, and the registry keeps the previous Shader.
    shaders.set_loader([](const std::filesystem::path&        file,
                          std::vector<std::filesystem::path>& reads) -> std::optional<gfx::Shader> {
        std::filesystem::path vertex   = file;
        std::filesystem::path fragment = file;
        vertex += ".vert";
        fragment += ".frag";
        reads.push_back(vertex);
        reads.push_back(fragment);

        gfx::Shader shader = gfx::Shader::from_files(vertex, fragment);
        if (!shader.ok()) return std::nullopt;
        return shader;
    });

    fonts.set_loader([](const std::filesystem::path& file,
                        std::vector<std::filesystem::path>&) -> std::optional<render2d::Font> {
        render2d::Font font = render2d::Font::from_file(file);
        if (!font.ok()) return std::nullopt;
        return font;
    });

    // sounds is deliberately left without a loader until set_audio_device().
}

Library::~Library() = default;

void Library::set_audio_device(AudioDevice* device) {
    device_ = device;

    // Anything already loaded was loaded against the old device, and stopping
    // it needs that device. Clearing here runs the old retire function while
    // it is still the right one.
    sounds.clear();

    if (!device) {
        sounds.set_loader({});
        sounds.set_retire({});
        return;
    }

    sounds.set_loader([device](const std::filesystem::path& file,
                               std::vector<std::filesystem::path>&) {
        // load_wav() rather than Sound::from_wav_file(): it also converts to
        // the device's sample rate, which turns per-sample interpolation in
        // the mixer into a step of exactly 1.0. See audio_device.h.
        return device->load_wav(file);
    });

    // The reason this registry needs a device at all. A reload replaces the
    // samples a playing voice is reading, on another thread; stop_sound()
    // takes the sound out of the mixer and waits for the audio thread to
    // confirm, so by the time the replacement happens nothing is reading it.
    sounds.set_retire([device](audio::Sound& sound) { device->stop_sound(sound); });
}

int Library::reload_changed() {
    int reloaded = 0;
    reloaded += images.reload_changed();
    reloaded += textures.reload_changed();
    reloaded += shaders.reload_changed();
    reloaded += fonts.reload_changed();
    reloaded += sounds.reload_changed();
    return reloaded;
}

void Library::set_poll_interval(double seconds) {
    images.set_poll_interval(seconds);
    textures.set_poll_interval(seconds);
    shaders.set_poll_interval(seconds);
    fonts.set_poll_interval(seconds);
    sounds.set_poll_interval(seconds);
}

void Library::clear() {
    sounds.clear();
    textures.clear();
    shaders.clear();
    fonts.clear();
    images.clear();
}

}  // namespace d1::assets
