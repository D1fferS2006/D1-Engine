// d1/audio/wav.h
//
// What it does: reads the header of a WAV file and turns its raw sample bytes
// into the interleaved float the mixer works in.
//
// Why it exists: every other file format in this engine is decoded by somebody
// else — stb_truetype rasterises glyphs, stb_image will decode PNGs, cgltf
// will parse models. WAV is the exception, and deliberately: it is not a codec
// at all. A WAV file is a four-byte tag, a chunk table, and then the samples,
// uncompressed, exactly as they will be played. There is nothing to decode.
// Writing it here costs about a hundred lines and buys two things a library
// would not: `audio/` needs no dependency to make a sound, and the *streaming*
// case falls out for free, because "where do the samples start and how wide is
// one" is the only question a music stream ever asks.
//
// Compressed formats are a different matter and are not here. OGG (stb_vorbis)
// and MP3 (dr_mp3) are real decoders, they were planned for
// later. Step 19 built `assets/` and took stb_image alone, so they are still
// ahead rather than behind — and they belong there, with the rest of the file
// loading, rather than here. Everything above this file is written against
// `Sound` and `MusicStream`, not against WAV, so that is an addition rather
// than a change.
//
// What is supported: PCM in unsigned 8-bit, signed 16-, 24- and 32-bit, and
// 32-bit float, in one or two channels. That is what every tool writes. What
// is not: A-law, mu-law, ADPCM and the rest of the WAVE_FORMAT zoo, which are
// compression schemes wearing a WAV extension — they are rejected by name
// rather than misread as PCM, because a misread one is a burst of noise at
// full volume and that is worth being careful about.
//
// How to use it:
//
//     const auto bytes = read_binary_file(asset_path("audio/blip.wav"));
//     const std::optional<WavInfo> info = wav_parse(*bytes);
//     std::vector<float> samples(info->frame_count * info->channels);
//     wav_decode(*info, wav_sample_bytes(*info, *bytes), info->frame_count,
//                samples.data());
//
// `wav_parse` deliberately does not need the samples to be present — it
// validates the structure up to the start of the data and reports where that
// is. Handing it the first few kilobytes of a file is enough, which is what
// lets [MusicStream](music.h) read a header without reading a four-minute
// track.
//
// How it connects: `core/file.h` reads the bytes; [Sound](sound.h) decodes all
// of them at once; [MusicStream](music.h) decodes a window at a time. Nothing
// here allocates, opens a file or knows what a device is.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace d1::audio {

// How one sample is stored in the file. The mixer only ever sees float; this
// says what has to be undone to get there.
enum class WavFormat {
    PcmU8,    // unsigned 8-bit, silence is 128
    PcmS16,   // signed 16-bit, the overwhelmingly common one
    PcmS24,   // signed 24-bit, three bytes per sample and no native type
    PcmS32,   // signed 32-bit
    Float32,  // already what we want
};

struct WavInfo {
    WavFormat format      = WavFormat::PcmS16;
    int       channels    = 0;
    int       sample_rate = 0;

    // Frames, not samples: one frame is one sample for every channel. A
    // stereo file of 1000 frames holds 2000 numbers.
    int64_t frame_count = 0;

    // Where the samples begin, and how many bytes of them the header claims.
    // The claim is the file's, not ours — a truncated file says more than it
    // has, which is why wav_sample_bytes() clamps rather than trusting it.
    size_t data_offset = 0;
    size_t data_bytes  = 0;

    int bytes_per_sample() const;
    int bytes_per_frame() const { return bytes_per_sample() * channels; }

    // Seconds. Zero-rate files are rejected by the parser, so this cannot
    // divide by zero.
    double duration_seconds() const {
        return static_cast<double>(frame_count) / static_cast<double>(sample_rate);
    }
};

// Reads the chunk table and stops at the start of the samples. Returns nothing
// if the bytes are not a WAV, if the format is one we do not play, or if the
// header is internally inconsistent. Never reads past the span it was given,
// whatever the file claims about its own size.
std::optional<WavInfo> wav_parse(std::span<const std::byte> bytes);

// The sample region of a file already in memory, clamped to what is actually
// there. A file whose data chunk claims more than the file holds gives a
// shorter span rather than a span into somebody else's memory.
std::span<const std::byte> wav_sample_bytes(const WavInfo& info, std::span<const std::byte> bytes);

// How many whole frames a span of sample bytes holds.
int64_t wav_frames_in(const WavInfo& info, size_t byte_count);

// Converts raw sample bytes to interleaved float in -1..1. `src` is sample
// bytes — the output of wav_sample_bytes(), or any window of it aligned to a
// frame boundary — and `dst` must have room for frames * info.channels floats.
//
// Returns the number of frames written, which is `frames` unless `src` is too
// short to hold that many, in which case it is what fitted. The rest of `dst`
// is not touched.
int64_t wav_decode(const WavInfo& info, std::span<const std::byte> src, int64_t frames, float* dst);

}  // namespace d1::audio
