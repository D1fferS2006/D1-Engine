// d1/audio/sound.h
//
// What it does: holds a short sound, decoded, in memory, as the interleaved
// float the mixer reads.
//
// Why it exists: a gunshot, a footstep and a menu blip are played dozens of
// times a second, from many voices at once, and each one is a few dozen
// kilobytes. Decoding them once and keeping the samples is the obvious answer,
// and it is the wrong answer for music — a four-minute track is forty
// megabytes at this rate, and loading it before the first note is exactly the
// mistake that pretending both are one type leads to. Music is therefore a
// different type, [MusicStream](music.h), which never holds more than a second
// of itself at a time. Same data, different lifetime, two types.
//
// Float rather than the 16-bit integers the file almost certainly holds,
// because the mixer sums voices and then scales them, and doing that in
// integers means deciding where the headroom goes at every step. Four bytes a
// sample against two costs 8 MB for three minutes of stereo, which is a
// non-issue for the short sounds this type is for and is the whole reason the
// long ones stream instead.
//
// **A Sound must outlive every voice playing it.** The mixer holds a plain
// pointer into these samples — no reference counting, no handle table, because
// counting references on the audio thread is exactly the sort of bookkeeping
// that has to be lock-free to be safe there. The rule is one sentence and the
// engine gives you the tools to keep it: `AudioDevice::stop_sound()` takes a
// sound out of the mixer and waits for the audio thread to confirm, so a level
// teardown can free its sounds without a rule about ordering.
//
// How to use it:
//
//     std::optional<Sound> blip = Sound::from_wav_file(asset_path("audio/blip.wav"));
//     if (!blip) return;                    // the log says why
//     device.play(*blip, { .volume = 0.6f });
//
// Or built rather than loaded, which is how `18_audio` makes every sound it
// plays and how a test makes one without touching a disk:
//
//     std::vector<float> samples(4800);
//     for (int i = 0; i < 4800; ++i) samples[i] = std::sin(i * 0.1f);
//     Sound tone = Sound::from_samples(std::move(samples), 1, 48000);
//
// How it connects: [wav.h](wav.h) turns file bytes into these samples;
// `core/file.h` reads the bytes; [Mixer](mixer.h) reads the samples and knows
// nothing about where they came from. `AudioDevice::load_wav()` is the same
// thing as `from_wav_file()` plus a conversion to the device's sample rate —
// see [audio_device.h](../platform/audio_device.h) for why that is worth
// doing once at load rather than on every sample played.

#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace d1::audio {

class Sound {
public:
    Sound() = default;

    // Takes ownership of already-interleaved samples. Nothing is checked
    // about their values: a sound louder than full scale is legal here and
    // is the mixer's problem, which is where the headroom lives.
    static Sound from_samples(std::vector<float> interleaved, int channels, int sample_rate);

    // Both return nothing and log why on a file that is missing, is not a
    // WAV, or is a compressed one — see [wav.h](wav.h) for what is supported.
    static std::optional<Sound> from_wav_file(const std::filesystem::path& path);
    static std::optional<Sound> from_wav_memory(std::span<const std::byte> bytes);

    bool    empty() const { return frames_ == 0; }
    int     channels() const { return channels_; }
    int     sample_rate() const { return sample_rate_; }
    int64_t frame_count() const { return frames_; }

    double duration_seconds() const {
        return sample_rate_ > 0 ? static_cast<double>(frames_) / static_cast<double>(sample_rate_)
                                : 0.0;
    }

    // Interleaved: frame f channel c is samples()[f * channels() + c].
    std::span<const float> samples() const { return samples_; }

    // The largest absolute sample. Worth knowing before mixing sixteen of
    // them — see the headroom note in [mixer.h](mixer.h).
    float peak() const;

    // A copy at a different sample rate, or the same sound back when the rate
    // already matches. Linear interpolation, which is good enough here for
    // the same reason it is good enough in the mixer and is measured in the
    // same place; a game normally gets this by way of AudioDevice::load_wav(),
    // which uses SDL's better resampler instead.
    Sound resampled_to(int sample_rate) const;

private:
    std::vector<float> samples_;
    int                channels_    = 0;
    int                sample_rate_ = 0;
    int64_t            frames_      = 0;
};

}  // namespace d1::audio
