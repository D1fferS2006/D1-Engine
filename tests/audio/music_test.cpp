// tests/audio/music_test.cpp
//
// A music stream is the one place in `audio/` where two threads meet, so what
// is worth checking is the seam rather than the sound: does pump() put in
// exactly what read() takes out, at the right rate, in the right order, and
// what happens at the two moments that are easy to get wrong — the end of the
// file and the wrap of a loop.
//
// These run both ends on one thread, which is legal — the restriction is one
// producer and one consumer, not two threads — and is what makes the
// arithmetic checkable at all. The ordering itself is checked in
// tests/core/spsc_ring_test.cpp, where it belongs.

#include "d1/audio/mixer.h"
#include "d1/audio/music.h"
#include "tests/test.h"

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

using d1::audio::Mixer;
using d1::audio::MusicStream;

namespace {

std::filesystem::path temp_path(const char* name) {
    return std::filesystem::temp_directory_path() / name;
}

// Writes a minimal 16-bit PCM WAV. Returns false if the disk said no, so a
// test can bail rather than assert about a file that was never written.
bool write_wav(const std::filesystem::path& path, int rate, int channels,
               const std::vector<int16_t>& samples) {
    std::ofstream file(path, std::ios::binary);
    if (!file) return false;

    auto put_u32 = [&](uint32_t v) {
        for (int i = 0; i < 4; ++i) file.put(static_cast<char>((v >> (i * 8)) & 0xFF));
    };
    auto put_u16 = [&](uint16_t v) {
        for (int i = 0; i < 2; ++i) file.put(static_cast<char>((v >> (i * 8)) & 0xFF));
    };

    const auto data_bytes = static_cast<uint32_t>(samples.size() * sizeof(int16_t));

    file.write("RIFF", 4);
    put_u32(36 + data_bytes);
    file.write("WAVE", 4);
    file.write("fmt ", 4);
    put_u32(16);
    put_u16(1);
    put_u16(static_cast<uint16_t>(channels));
    put_u32(static_cast<uint32_t>(rate));
    put_u32(static_cast<uint32_t>(rate * channels * 2));
    put_u16(static_cast<uint16_t>(channels * 2));
    put_u16(16);
    file.write("data", 4);
    put_u32(data_bytes);
    for (int16_t s : samples) put_u16(static_cast<uint16_t>(s));
    return static_cast<bool>(file);
}

// A ramp, so where in the file a sample came from can be read off its value.
std::vector<int16_t> ramp_samples(int count) {
    std::vector<int16_t> out(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i)
        out[static_cast<size_t>(i)] = static_cast<int16_t>(i * 16384 / std::max(1, count));
    return out;
}

}  // namespace

D1_TEST(music_opens_a_wav_and_reports_what_it_is) {
    const auto path = temp_path("d1_music_open.wav");
    REQUIRE(write_wav(path, 22050, 1, ramp_samples(22050)));

    MusicStream stream;
    REQUIRE(stream.open(path, 48000));
    CHECK(stream.is_open());
    CHECK_EQ(stream.output_rate(), 48000);
    CHECK_NEAR(stream.duration_seconds(), 1.0, 1e-3);
    CHECK(stream.looping());
    CHECK(!stream.finished());
    CHECK_EQ(stream.underruns(), 0);

    stream.close();
    CHECK(!stream.is_open());
    std::filesystem::remove(path);
}

D1_TEST(music_refuses_what_it_cannot_play) {
    MusicStream stream;
    CHECK(!stream.open("/nonexistent/track.wav", 48000));

    const auto junk = temp_path("d1_music_junk.wav");
    {
        std::ofstream file(junk, std::ios::binary);
        REQUIRE(static_cast<bool>(file));
        for (int i = 0; i < 200; ++i) file.put('x');
    }
    CHECK(!stream.open(junk, 48000));
    std::filesystem::remove(junk);

    // A valid header with no samples behind it.
    const auto empty = temp_path("d1_music_empty.wav");
    REQUIRE(write_wav(empty, 44100, 1, {}));
    CHECK(!stream.open(empty, 48000));
    std::filesystem::remove(empty);

    // And a sane file at a nonsense output rate.
    const auto good = temp_path("d1_music_rate.wav");
    REQUIRE(write_wav(good, 44100, 1, ramp_samples(1000)));
    CHECK(!stream.open(good, 0));
    CHECK(!stream.open(good, -48000));
    std::filesystem::remove(good);
}

D1_TEST(music_buffer_is_sized_in_time_not_in_frames) {
    const auto path = temp_path("d1_music_buffer.wav");
    REQUIRE(write_wav(path, 48000, 1, ramp_samples(48000)));

    MusicStream stream;
    REQUIRE(stream.open(path, 48000, true, 0.25f));
    // Rounded up to a power of two and one slot spent, so "at least" rather
    // than "exactly" is the honest check.
    CHECK_GE(stream.buffer_capacity_frames(), 12000);
    CHECK_LT(stream.buffer_capacity_frames(), 48000);

    std::filesystem::remove(path);
}

D1_TEST(music_pump_fills_and_read_drains) {
    const auto path = temp_path("d1_music_pump.wav");
    REQUIRE(write_wav(path, 48000, 1, ramp_samples(48000)));

    MusicStream stream;
    REQUIRE(stream.open(path, 48000, false, 0.1f));

    CHECK_EQ(stream.buffered_frames(), 0);
    const int filled = stream.pump();
    CHECK_GT(filled, 0);
    CHECK_EQ(stream.buffered_frames(), filled);

    std::vector<float> out(512 * 2, -5.0f);
    CHECK_EQ(stream.read(out.data(), 512), 512);
    CHECK_EQ(stream.buffered_frames(), filled - 512);
    CHECK_EQ(stream.underruns(), 0);

    // Mono in, stereo out, the same value on both sides.
    for (int i = 0; i < 512; ++i)
        CHECK_NEAR(out[static_cast<size_t>(i) * 2], out[static_cast<size_t>(i) * 2 + 1], 1e-9);

    std::filesystem::remove(path);
}

D1_TEST(music_read_with_nothing_buffered_is_silence_and_an_underrun) {
    const auto path = temp_path("d1_music_starve.wav");
    REQUIRE(write_wav(path, 48000, 1, ramp_samples(48000)));

    MusicStream stream;
    REQUIRE(stream.open(path, 48000, true, 0.1f));

    std::vector<float> out(256 * 2, 9.0f);
    CHECK_EQ(stream.read(out.data(), 256), 0);  // nobody pumped
    // Silence rather than whatever was in the caller's buffer: a starved
    // stream should go quiet, not repeat.
    for (float s : out) CHECK_NEAR(s, 0.0, 1e-9);
    CHECK_EQ(stream.underruns(), 1);

    stream.clear_underruns();
    CHECK_EQ(stream.underruns(), 0);

    CHECK_EQ(stream.read(nullptr, 100), 0);
    CHECK_EQ(stream.read(out.data(), 0), 0);
    CHECK_EQ(stream.read(out.data(), -3), 0);

    std::filesystem::remove(path);
}

D1_TEST(music_converts_the_sample_rate_on_the_way_through) {
    // Half the output rate in, so one second of file has to become one second
    // of output — twice as many frames.
    const auto path = temp_path("d1_music_rate_conv.wav");
    REQUIRE(write_wav(path, 24000, 1, ramp_samples(24000)));

    MusicStream stream;
    REQUIRE(stream.open(path, 48000, false, 2.0f));

    int total = 0;
    for (int i = 0; i < 100; ++i) total += stream.pump();

    // One second of a 24 kHz file is 48,000 frames at 48 kHz. The last frame
    // or two are held back as the one interpolation leans on, so this is a
    // near rather than an exact equality.
    CHECK_NEAR(static_cast<double>(total), 48000.0, 4.0);

    std::filesystem::remove(path);
}

D1_TEST(music_a_non_looping_stream_finishes_and_says_so) {
    const auto path = temp_path("d1_music_once.wav");
    REQUIRE(write_wav(path, 48000, 1, ramp_samples(1000)));

    MusicStream stream;
    REQUIRE(stream.open(path, 48000, false, 0.5f));

    for (int i = 0; i < 10; ++i) stream.pump();
    CHECK(!stream.finished());  // the ring still holds it

    std::vector<float> out(2048);
    int                drained = 0;
    for (int i = 0; i < 50 && !stream.finished(); ++i) {
        drained += stream.read(out.data(), 1024);
        stream.pump();
    }
    CHECK(stream.finished());
    CHECK_NEAR(static_cast<double>(drained), 1000.0, 4.0);

    // Running out at the natural end of a track is not an underrun; it is the
    // end of the track, and a game that logged it as a fault would be wrong.
    CHECK_EQ(stream.underruns(), 0);

    std::filesystem::remove(path);
}

D1_TEST(music_a_looping_stream_never_finishes) {
    const auto path = temp_path("d1_music_loop.wav");
    REQUIRE(write_wav(path, 48000, 1, ramp_samples(500)));  // very short, many laps

    MusicStream stream;
    REQUIRE(stream.open(path, 48000, true, 0.2f));

    std::vector<float> out(2048);
    int                total = 0;
    for (int i = 0; i < 40; ++i) {
        stream.pump();
        total += stream.read(out.data(), 1024);
    }
    CHECK(!stream.finished());
    CHECK_GT(total, 20000);          // far more than the file holds
    CHECK_EQ(stream.underruns(), 0);  // and it kept up the whole way

    std::filesystem::remove(path);
}

D1_TEST(music_an_unpumped_stream_starves_rather_than_repeating) {
    const auto path = temp_path("d1_music_unpumped.wav");
    REQUIRE(write_wav(path, 48000, 1, ramp_samples(48000)));

    MusicStream stream;
    REQUIRE(stream.open(path, 48000, true, 0.05f));
    stream.pump();

    std::vector<float> out(4096);
    int                reads = 0;
    while (stream.buffered_frames() > 0 && reads < 100) {
        stream.read(out.data(), 2048);
        ++reads;
    }
    stream.read(out.data(), 2048);
    CHECK_GT(stream.underruns(), 0);

    std::filesystem::remove(path);
}

D1_TEST(music_restart_goes_back_to_the_beginning) {
    const auto path = temp_path("d1_music_restart.wav");
    REQUIRE(write_wav(path, 48000, 1, ramp_samples(8000)));

    MusicStream stream;
    REQUIRE(stream.open(path, 48000, false, 0.05f));

    std::vector<float> out(4096);
    for (int i = 0; i < 4; ++i) {
        stream.pump();
        stream.read(out.data(), 1024);
    }
    CHECK_GT(stream.position_seconds(), 0.0);

    stream.restart();
    CHECK_NEAR(stream.position_seconds(), 0.0, 1e-9);
    CHECK(!stream.finished());

    std::filesystem::remove(path);
}

D1_TEST(music_keeps_a_stereo_file_in_stereo) {
    const auto path = temp_path("d1_music_stereo.wav");

    // Left at half scale, right at minus half scale, for every frame.
    std::vector<int16_t> samples;
    for (int i = 0; i < 2000; ++i) {
        samples.push_back(16384);
        samples.push_back(-16384);
    }
    REQUIRE(write_wav(path, 48000, 2, samples));

    MusicStream stream;
    REQUIRE(stream.open(path, 48000, false, 0.1f));
    stream.pump();

    std::vector<float> out(512 * 2);
    REQUIRE(stream.read(out.data(), 512) > 0);
    for (int i = 0; i < 400; ++i) {
        CHECK_NEAR(out[static_cast<size_t>(i) * 2], 0.5, 1e-3);
        CHECK_NEAR(out[static_cast<size_t>(i) * 2 + 1], -0.5, 1e-3);
    }

    std::filesystem::remove(path);
}

// ---------------------------------------------------------------------------
// The mixer's side of it
// ---------------------------------------------------------------------------

D1_TEST(mixer_music_plays_on_the_music_bus) {
    const auto path = temp_path("d1_music_bus.wav");
    REQUIRE(write_wav(path, 48000, 1, std::vector<int16_t>(48000, 16384)));  // constant 0.5

    MusicStream stream;
    REQUIRE(stream.open(path, 48000, true, 0.5f));
    stream.pump();

    Mixer mixer(48000);
    mixer.set_music(&stream, 0.0f);  // instant
    CHECK(mixer.music() == &stream);

    std::vector<float> out(512 * 2);
    mixer.render(out.data(), 512);
    CHECK_NEAR(out[0], 0.5, 1e-3);

    // The music bus is what a settings screen turns down, and it has to
    // reach this rather than only the sound effects.
    mixer.set_bus_volume(d1::audio::Bus::Music, 0.5f);
    mixer.render(out.data(), 512);
    mixer.render(out.data(), 512);
    CHECK_NEAR(out[0], 0.25, 1e-3);

    mixer.set_music(nullptr, 0.0f);
    CHECK(mixer.music() == nullptr);

    std::filesystem::remove(path);
}

D1_TEST(mixer_crossfade_takes_the_time_it_was_asked_for) {
    const auto path_a = temp_path("d1_music_fade_a.wav");
    const auto path_b = temp_path("d1_music_fade_b.wav");
    REQUIRE(write_wav(path_a, 48000, 1, std::vector<int16_t>(48000 * 2, 16384)));
    REQUIRE(write_wav(path_b, 48000, 1, std::vector<int16_t>(48000 * 2, 16384)));

    MusicStream a, b;
    REQUIRE(a.open(path_a, 48000, true, 1.0f));
    REQUIRE(b.open(path_b, 48000, true, 1.0f));
    a.pump();
    b.pump();

    Mixer mixer(48000);
    mixer.set_music(&a, 0.0f);

    std::vector<float> out(512 * 2);
    mixer.render(out.data(), 512);
    CHECK_NEAR(mixer.music_gain(), 1.0, 1e-6);
    CHECK_NEAR(mixer.outgoing_music_gain(), 0.0, 1e-6);

    // One second of crossfade at 48 kHz is 94 blocks of 512.
    mixer.set_music(&b, 1.0f);
    CHECK(mixer.music_is_crossfading());

    for (int block = 0; block < 47; ++block) {
        a.pump();
        b.pump();
        mixer.render(out.data(), 512);
    }

    // Halfway: each should be about half way through its own ramp.
    const float incoming = mixer.music_gain();
    const float outgoing = mixer.outgoing_music_gain();
    CHECK_NEAR(incoming, 0.5, 0.05);
    CHECK_NEAR(outgoing, 0.5, 0.05);

    for (int block = 0; block < 60; ++block) {
        a.pump();
        b.pump();
        mixer.render(out.data(), 512);
    }

    // Finished: the new track is at full gain and the old one has been let go.
    CHECK_NEAR(mixer.music_gain(), 1.0, 1e-6);
    CHECK_NEAR(mixer.outgoing_music_gain(), 0.0, 1e-6);
    CHECK(!mixer.music_is_crossfading());
    CHECK(mixer.music() == &b);

    std::filesystem::remove(path_a);
    std::filesystem::remove(path_b);
}

D1_TEST(mixer_setting_the_same_music_again_does_nothing) {
    // Otherwise a game calling play_music() in its update loop restarts the
    // track sixty times a second, which is a very quiet, very confusing bug.
    const auto path = temp_path("d1_music_same.wav");
    REQUIRE(write_wav(path, 48000, 1, std::vector<int16_t>(48000, 16384)));

    MusicStream stream;
    REQUIRE(stream.open(path, 48000, true, 0.5f));
    stream.pump();

    Mixer mixer(48000);
    mixer.set_music(&stream, 0.0f);

    std::vector<float> out(512 * 2);
    mixer.render(out.data(), 512);

    mixer.set_music(&stream, 2.0f);
    CHECK(!mixer.music_is_crossfading());
    CHECK_NEAR(mixer.music_gain(), 1.0, 1e-6);

    std::filesystem::remove(path);
}

D1_TEST(mixer_music_slot_answers_out_of_range_with_nothing) {
    // AudioDevice publishes both slots so update() knows what to pump, and it
    // asks by index. Anything outside the two has to answer nothing rather
    // than read past the pair.
    Mixer mixer(48000);
    CHECK(mixer.music_slot(0) == nullptr);
    CHECK(mixer.music_slot(1) == nullptr);
    CHECK(mixer.music_slot(-1) == nullptr);
    CHECK(mixer.music_slot(2) == nullptr);
    CHECK_NEAR(mixer.music_gain(), 0.0, 1e-9);
    CHECK_NEAR(mixer.outgoing_music_gain(), 0.0, 1e-9);
}

D1_TEST(music_refills_after_being_drained_completely) {
    // What a frame hitch longer than the buffer leaves behind. The example
    // found this by stalling its own game thread for two seconds: the stream
    // ran dry, and then never came back. A looping stream has no end, so
    // "drained" must never be mistaken for "finished".
    const auto path = temp_path("d1_music_drain.wav");
    REQUIRE(write_wav(path, 48000, 1, std::vector<int16_t>(48000, 16384)));

    MusicStream stream;
    REQUIRE(stream.open(path, 48000, true, 0.1f));
    REQUIRE(stream.pump() > 0);

    // Drain it completely, the way a stalled game thread lets the audio
    // thread do.
    std::vector<float> out(4096);
    for (int i = 0; i < 40; ++i) stream.read(out.data(), 2048);
    CHECK_EQ(stream.buffered_frames(), 0);
    CHECK_GT(stream.underruns(), 0);

    // A looping stream is never finished, however empty it is.
    CHECK(!stream.finished());

    // And one pump brings it back.
    CHECK_GT(stream.pump(), 0);
    CHECK_GT(stream.buffered_frames(), 0);
    CHECK(!stream.finished());

    std::filesystem::remove(path);
}

D1_TEST(music_keeps_channels_aligned_when_the_data_length_is_not_whole_frames) {
    // A stereo 16-bit frame is four bytes. A data chunk whose length is not a
    // multiple of that — a file cut short mid-frame — must not leave the read
    // position half a frame along, because every frame after that has left
    // and right the wrong way round for the rest of the track.
    const auto path = temp_path("d1_music_oddlen.wav");

    std::vector<int16_t> samples;
    for (int i = 0; i < 1000; ++i) {
        samples.push_back(16384);   // left
        samples.push_back(-16384);  // right
    }
    REQUIRE(write_wav(path, 48000, 2, samples));

    // Chop two bytes off the end: half a frame.
    {
        std::error_code ec;
        const auto      size = std::filesystem::file_size(path, ec);
        REQUIRE(!ec);
        std::filesystem::resize_file(path, size - 2, ec);
        REQUIRE(!ec);
    }

    MusicStream stream;
    REQUIRE(stream.open(path, 48000, true, 0.2f));

    std::vector<float> out(1024 * 2);
    for (int i = 0; i < 8; ++i) {
        stream.pump();
        stream.read(out.data(), 1024);
    }

    // Left is +0.5 and right is -0.5 on every frame of this file, on every
    // lap. A half-frame slip swaps them.
    for (int i = 0; i < 1024; ++i) {
        if (out[static_cast<size_t>(i) * 2] < 0.0f) {
            CHECK_GT(out[static_cast<size_t>(i) * 2], 0.0f);
            break;  // one failure is the whole story
        }
    }

    std::filesystem::remove(path);
}

D1_TEST(music_believes_the_file_rather_than_its_header) {
    // A recorder that crashed leaves a data chunk claiming more than the file
    // holds. Trusting it makes duration_seconds() lie and leaves the decoder
    // reading past the end for ever.
    const auto path = temp_path("d1_music_overclaim.wav");
    REQUIRE(write_wav(path, 48000, 1, std::vector<int16_t>(48000, 16384)));  // one second

    const auto full_size = std::filesystem::file_size(path);
    {
        // Cut it in half without touching the header, so the header now
        // claims a second and the file holds half of one.
        std::error_code ec;
        std::filesystem::resize_file(path, full_size / 2, ec);
        REQUIRE(!ec);
    }

    MusicStream stream;
    REQUIRE(stream.open(path, 48000, true, 0.2f));

    // What is really there, not what was claimed.
    CHECK_NEAR(stream.duration_seconds(), 0.5, 0.02);

    // And it still loops rather than stalling at the phantom end.
    std::vector<float> out(1024 * 2);
    int                total = 0;
    for (int i = 0; i < 40; ++i) {
        stream.pump();
        total += stream.read(out.data(), 1024);
    }
    CHECK_GT(total, 20000);
    CHECK(!stream.finished());

    std::filesystem::remove(path);
}
