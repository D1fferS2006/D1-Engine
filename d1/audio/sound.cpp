#include "d1/audio/sound.h"

#include "d1/audio/wav.h"
#include "d1/core/file.h"
#include "d1/core/log.h"

#include <cmath>

namespace d1::audio {

Sound Sound::from_samples(std::vector<float> interleaved, int channels, int sample_rate) {
    Sound s;
    if (channels <= 0 || sample_rate <= 0) {
        log_warn("sound: {} channels at {} Hz is not a sound", channels, sample_rate);
        return s;
    }
    s.frames_ = static_cast<int64_t>(interleaved.size()) / channels;

    // A trailing partial frame would make frame f channel c read past the end
    // for the last f. Dropping it is better than carrying a size the indexing
    // does not agree with.
    interleaved.resize(static_cast<size_t>(s.frames_ * channels));

    s.samples_    = std::move(interleaved);
    s.channels_   = channels;
    s.sample_rate_ = sample_rate;
    return s;
}

std::optional<Sound> Sound::from_wav_memory(std::span<const std::byte> bytes) {
    const std::optional<WavInfo> info = wav_parse(bytes);
    if (!info) return std::nullopt;

    const std::span<const std::byte> data = wav_sample_bytes(*info, bytes);

    std::vector<float> samples(static_cast<size_t>(info->frame_count * info->channels));
    const int64_t      got = wav_decode(*info, data, info->frame_count, samples.data());
    samples.resize(static_cast<size_t>(got * info->channels));

    return from_samples(std::move(samples), info->channels, info->sample_rate);
}

std::optional<Sound> Sound::from_wav_file(const std::filesystem::path& path) {
    const std::optional<std::vector<std::byte>> bytes = read_binary_file(path);
    if (!bytes) {
        log_warn("sound: cannot read {}", asset_label(path));
        return std::nullopt;
    }
    std::optional<Sound> sound = from_wav_memory(*bytes);
    if (!sound) {
        log_warn("sound: {} is not a sound this engine plays", asset_label(path));
        return std::nullopt;
    }
    log_info("sound: {} — {:.2f} s, {} ch, {} Hz", asset_label(path), sound->duration_seconds(),
             sound->channels(), sound->sample_rate());
    return sound;
}

float Sound::peak() const {
    float p = 0.0f;
    for (float s : samples_) p = std::max(p, std::abs(s));
    return p;
}

Sound Sound::resampled_to(int sample_rate) const {
    if (sample_rate <= 0 || sample_rate_ <= 0 || frames_ == 0) return *this;
    if (sample_rate == sample_rate_) return *this;

    const double ratio = static_cast<double>(sample_rate_) / static_cast<double>(sample_rate);
    const auto   out_frames =
        static_cast<int64_t>(static_cast<double>(frames_) / ratio);

    std::vector<float> out(static_cast<size_t>(out_frames * channels_));
    for (int64_t n = 0; n < out_frames; ++n) {
        const double pos = static_cast<double>(n) * ratio;
        const auto   j   = static_cast<int64_t>(pos);
        const auto   t   = static_cast<float>(pos - static_cast<double>(j));

        for (int c = 0; c < channels_; ++c) {
            const float a = samples_[static_cast<size_t>(j * channels_ + c)];
            // The last frame has no successor to lean on; holding it is the
            // only answer that does not read past the end.
            const float b = (j + 1 < frames_)
                                ? samples_[static_cast<size_t>((j + 1) * channels_ + c)]
                                : a;
            out[static_cast<size_t>(n * channels_ + c)] = a + (b - a) * t;
        }
    }
    return from_samples(std::move(out), channels_, sample_rate);
}

}  // namespace d1::audio
