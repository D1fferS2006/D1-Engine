// d1/assets/library.h
//
// What it does: one registry per kind of asset, already wired up, plus the one
// call that hot-reloads all of them.
//
// Why it exists: [Registry](registry.h) is deliberately ignorant — it counts
// holders, watches files and rebuilds, and it does not know what a texture is.
// That is what lets it be tested with no window and no driver. The price is
// that somebody has to write the load function for each type, and for the five
// types this engine already has, that somebody should not be every game.
//
// **This is also the file that moved `assets/` up the dependency chain.** A
// registry of sounds has to call `audio::Sound::from_wav_file`, and a registry
// of fonts has to call `render2d::Font::from_file`, so the thing that owns
// loaded assets cannot be a sibling of the systems whose assets they are. The
// chain in README.md now reads `... → { render2d, render3d, physics, audio,
// anim } → assets → { world, ui } → ...`, and the rule it was protecting is
// kept a level finer instead: a 2D game includes this header and gets no 3D
// renderer, because there is nothing 3D in it yet and a `Model` registry will
// live in its own header when there is.
//
// Two of the five need more than a path, and both are worth knowing about:
//
// **Sounds need the audio device to be safe.** `audio::Sound`'s own header says
// it must outlive every voice playing it, because the mixer holds a plain
// pointer into its samples. Hot reload replaces exactly that. So the sound
// registry's retire function is `AudioDevice::stop_sound()`, which takes the
// sound out of the mixer and *waits* for the audio thread to confirm — and
// until set_audio_device() has been called, the sound registry has no loader
// at all rather than an unsafe one. A missing loader is a log line; a sound
// swapped under a playing voice is a read of freed memory on the audio thread.
//
// **Shaders are two files behind one name.** The key is the stem —
// `load("shaders/flat")` — and the loader reports `flat.vert` and `flat.frag`
// as the files it read, so saving either one reloads the program. That is the
// whole of what makes a shader special here: not the recompile, which every
// loader may fail at, but the second file.
//
// How to use it:
//
//     Library assets;
//     assets.set_audio_device(&device);              // before loading sounds
//
//     Asset<gfx::Texture2D> sheet = assets.textures.load("textures/tiles.png");
//     Asset<gfx::Shader>    flat  = assets.shaders.load("shaders/flat");
//
//     // once a frame
//     assets.reload_changed();
//
//     if (const gfx::Texture2D* t = assets.textures.get(sheet)) t->bind(0);
//
// **Texture settings are read at load time from `texture_options`.** A game
// with pixel art and photographs in it sets the field, loads, sets it back —
// there is no per-key override table, because the honest general answer is to
// hand the registry your own loader with `set_loader()`, which is three lines
// and can do anything.
//
// How it connects: [Image](image.h) decodes, `gfx::Texture2D` uploads, and
// this is the seam between them. Everything else here is a one-line call into
// the type that already knew how to load itself.

#pragma once

#include "d1/assets/image.h"
#include "d1/assets/registry.h"
#include "d1/audio/sound.h"
#include "d1/gfx/shader.h"
#include "d1/gfx/texture.h"
#include "d1/render2d/font.h"

#include <optional>

namespace d1 {
class AudioDevice;
}

namespace d1::assets {

// How a loaded image becomes a texture. Not a gfx::TextureDesc, because half
// of that — the width, the height and the format — is decided by the file.
struct TextureOptions {
    gfx::Filter  min_filter = gfx::Filter::Linear;
    gfx::Filter  mag_filter = gfx::Filter::Linear;
    gfx::Wrap    wrap_s     = gfx::Wrap::Repeat;
    gfx::Wrap    wrap_t     = gfx::Wrap::Repeat;
    gfx::Swizzle swizzle    = gfx::Swizzle::None;
    bool         mipmaps    = false;

    // What to decode to: 1 for a mask, 2 for a two-channel map, 4 for colour.
    // **Three is not available**, because there is no three-channel texture
    // format in gfx/texture.h — a GPU pads it to four anyway, so decoding to
    // four is what would have happened one level down.
    int channels = 4;
};

// The GPU format for a given channel count, or nothing for a count that has
// none. Separate from the loader so that the one part of this file with a
// right answer can be tested without a window.
//
// RGBA8 rather than SRGB8A8 for four channels, and that is a decision rather
// than an oversight: SRGB8A8 converts to linear when a shader reads it, and
// nothing in this engine converts back on the way out — no shader does the
// encode and nothing calls glEnable(GL_FRAMEBUFFER_SRGB). Reading linear and
// displaying it as if it were sRGB makes every midtone too dark. The format
// exists for the linear pipeline that a 3D renderer will want; picking it now
// would make 2D wrong to be ready for something that is not here.
std::optional<gfx::TextureFormat> texture_format_for(int channels);

class Library {
public:
    Library();
    ~Library();

    Library(const Library&)            = delete;
    Library& operator=(const Library&) = delete;

    Registry<Image>          images;
    Registry<gfx::Texture2D> textures;
    Registry<gfx::Shader>    shaders;
    Registry<render2d::Font> fonts;
    Registry<audio::Sound>   sounds;

    // Read when a texture is loaded, not when it is used, so changing this
    // affects the next load and not the ones already in memory — including
    // the ones a hot reload rebuilds, which read it again.
    TextureOptions texture_options;

    // Gives the sound registry its loader and its retire function. Until this
    // is called, loading a sound logs that there is no loader — see the note
    // above for why that is better than loading one unsafely. Passing nullptr
    // clears the registry and takes the loader away again, which is what a
    // device being shut down wants.
    void set_audio_device(AudioDevice* device);

    // Polls every watched file and rebuilds what changed. Returns how many
    // assets were rebuilt across all five registries.
    int reload_changed();

    // The poll interval for every registry, in seconds. See
    // Registry::set_poll_interval().
    void set_poll_interval(double seconds);

    // Retires and frees everything, in an order that matters: sounds first,
    // because stopping them needs the device, and textures and shaders before
    // the GL context they live in goes away.
    void clear();

private:
    AudioDevice* device_ = nullptr;
};

}  // namespace d1::assets
