// tests/audio/sound_test.cpp
//
// Sound is mostly a buffer with a label, so most of what is worth checking is
// the arithmetic around its edges: what a trailing half-frame does to the
// indexing, and whether resampling lands where it should.
//
// The resampling test checks against an analytic sine rather than against a
// finer version of itself, which is the rule the scratchpad proof used — and
// it asserts a *bound* taken from that proof rather than a number read off
// the implementation, so the test would still be right if the interpolation
// were replaced with a better one.

#include "d1/audio/sound.h"
#include "tests/test.h"

#include <cmath>
#include <numbers>
#include <vector>

using d1::audio::Sound;

namespace {

constexpr double pi = std::numbers::pi;

Sound sine_sound(double frequency, int rate, int64_t frames) {
    std::vector<float> samples(static_cast<size_t>(frames));
    for (int64_t i = 0; i < frames; ++i) {
        samples[static_cast<size_t>(i)] = static_cast<float>(
            std::sin(2.0 * pi * frequency * static_cast<double>(i) / static_cast<double>(rate)));
    }
    return Sound::from_samples(std::move(samples), 1, rate);
}

}  // namespace

D1_TEST(sound_from_samples_reports_frames_not_samples) {
    Sound stereo = Sound::from_samples(std::vector<float>(200, 0.5f), 2, 44100);
    CHECK_EQ(stereo.channels(), 2);
    CHECK_EQ(stereo.sample_rate(), 44100);
    CHECK_EQ(stereo.frame_count(), int64_t{ 100 });
    CHECK_NEAR(stereo.duration_seconds(), 100.0 / 44100.0, 1e-9);
    CHECK(!stereo.empty());
}

D1_TEST(sound_drops_a_trailing_partial_frame) {
    // Seven numbers is three stereo frames and a stray one. Keeping the stray
    // would make `frame f channel c` read past the end on the last frame.
    Sound odd = Sound::from_samples(std::vector<float>(7, 1.0f), 2, 48000);
    CHECK_EQ(odd.frame_count(), int64_t{ 3 });
    CHECK_EQ(odd.samples().size(), size_t{ 6 });
}

D1_TEST(sound_rejects_impossible_shapes) {
    CHECK(Sound::from_samples(std::vector<float>(100, 0.0f), 0, 48000).empty());
    CHECK(Sound::from_samples(std::vector<float>(100, 0.0f), -2, 48000).empty());
    CHECK(Sound::from_samples(std::vector<float>(100, 0.0f), 1, 0).empty());
    CHECK(Sound::from_samples(std::vector<float>(100, 0.0f), 1, -44100).empty());

    const Sound none;
    CHECK(none.empty());
    CHECK_EQ(none.frame_count(), int64_t{ 0 });
    CHECK_NEAR(none.duration_seconds(), 0.0, 1e-12);  // and does not divide by zero
    CHECK_NEAR(none.peak(), 0.0, 1e-12);
}

D1_TEST(sound_peak_finds_the_largest_magnitude_either_way_up) {
    Sound quiet = Sound::from_samples({ 0.1f, -0.3f, 0.2f, -0.05f }, 1, 48000);
    CHECK_NEAR(quiet.peak(), 0.3, 1e-6);

    // Float files are allowed past full scale, and peak() is how a game finds
    // out before the mixer clamps it.
    Sound hot = Sound::from_samples({ 0.5f, -2.5f, 1.0f }, 1, 48000);
    CHECK_NEAR(hot.peak(), 2.5, 1e-6);
}

D1_TEST(sound_resampling_to_the_same_rate_changes_nothing) {
    const Sound original  = sine_sound(440.0, 44100, 1000);
    const Sound unchanged = original.resampled_to(44100);
    CHECK_EQ(unchanged.frame_count(), original.frame_count());
    CHECK_EQ(unchanged.sample_rate(), 44100);
    for (size_t i = 0; i < original.samples().size(); ++i)
        CHECK_NEAR(unchanged.samples()[i], original.samples()[i], 1e-9);
}

D1_TEST(sound_resampling_keeps_the_duration_and_the_waveform) {
    // 44.1 kHz to 48 kHz, the conversion nearly every loaded file needs.
    const Sound original  = sine_sound(440.0, 44100, 44100);  // one second
    const Sound converted = original.resampled_to(48000);

    CHECK_EQ(converted.sample_rate(), 48000);
    CHECK_NEAR(converted.duration_seconds(), original.duration_seconds(), 1e-3);

    // Against the analytic sine at the new rate, not against a finer version
    // of our own answer. The proof measured linear interpolation at 68.9 dB
    // of signal-to-noise for a 440 Hz tone at this ratio; anything above
    // 40 dB is under the noise of the material itself, so that is the bound.
    double signal = 0.0, error = 0.0;
    for (int64_t i = 0; i < converted.frame_count(); ++i) {
        const double ideal =
            std::sin(2.0 * pi * 440.0 * static_cast<double>(i) / 48000.0);
        const double got = converted.samples()[static_cast<size_t>(i)];
        signal += ideal * ideal;
        error += (got - ideal) * (got - ideal);
    }
    const double snr_db = 10.0 * std::log10(signal / error);
    CHECK_GT(snr_db, 40.0);
}

D1_TEST(sound_resampling_downward_keeps_the_duration_too) {
    const Sound original  = sine_sound(200.0, 48000, 48000);
    const Sound converted = original.resampled_to(22050);
    CHECK_EQ(converted.sample_rate(), 22050);
    CHECK_NEAR(converted.duration_seconds(), 1.0, 1e-3);
    CHECK_LT(converted.frame_count(), original.frame_count());
}

D1_TEST(sound_resampling_refuses_nonsense_and_survives_tiny_inputs) {
    const Sound original = sine_sound(440.0, 44100, 1000);
    CHECK_EQ(original.resampled_to(0).sample_rate(), 44100);
    CHECK_EQ(original.resampled_to(-48000).sample_rate(), 44100);

    // A one-frame sound has no successor to interpolate toward, which is the
    // read-past-the-end this guards.
    const Sound single = Sound::from_samples({ 0.5f }, 1, 44100);
    const Sound up     = single.resampled_to(48000);
    for (float s : up.samples()) CHECK_NEAR(s, 0.5, 1e-6);

    const Sound empty;
    CHECK(empty.resampled_to(48000).empty());
}

D1_TEST(sound_resampling_keeps_channels_interleaved) {
    // The failure this catches is left and right swapping, or bleeding into
    // each other, which a mono test cannot see.
    std::vector<float> interleaved(2000);
    for (size_t i = 0; i < interleaved.size(); i += 2) {
        interleaved[i]     = 1.0f;
        interleaved[i + 1] = -1.0f;
    }
    const Sound original  = Sound::from_samples(std::move(interleaved), 2, 44100);
    const Sound converted = original.resampled_to(48000);

    CHECK_EQ(converted.channels(), 2);
    for (size_t i = 0; i + 1 < converted.samples().size(); i += 2) {
        CHECK_NEAR(converted.samples()[i], 1.0, 1e-5);
        CHECK_NEAR(converted.samples()[i + 1], -1.0, 1e-5);
    }
}

D1_TEST(sound_from_wav_memory_refuses_rubbish) {
    const std::vector<std::byte> junk(128, std::byte{ 0x41 });
    CHECK(!Sound::from_wav_memory(junk).has_value());
    CHECK(!Sound::from_wav_memory({}).has_value());
}

D1_TEST(sound_from_wav_file_refuses_a_file_that_is_not_there) {
    CHECK(!Sound::from_wav_file("/nonexistent/definitely/not/a/sound.wav").has_value());
}
