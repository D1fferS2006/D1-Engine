// tests/audio/wav_test.cpp
//
// A file parser is the one kind of code in this engine that reads bytes it did
// not write, so these tests are in two halves.
//
// The first half checks that a well-formed file is read correctly, and it
// checks the *numbers* rather than the shape: every PCM width has a known
// conversion to float — silence at 128 for unsigned 8-bit, the top of the
// range being one step short of +1 for the signed ones — and getting a shift
// or a divisor wrong gives a file that plays, quietly or loudly or inverted,
// rather than one that fails.
//
// The second half feeds it files that are wrong: truncated, mislabelled,
// claiming more data than they hold, carrying a compression scheme in a WAV
// extension. Every one of those has to be refused or clamped rather than
// believed, and under the debug preset Address Sanitizer is what proves that
// "never reads past the span it was given" is true rather than intended.

#include "d1/audio/wav.h"
#include "tests/test.h"

#include <cstdint>
#include <cstring>
#include <vector>

using d1::audio::wav_decode;
using d1::audio::wav_frames_in;
using d1::audio::WavFormat;
using d1::audio::WavInfo;
using d1::audio::wav_parse;
using d1::audio::wav_sample_bytes;

namespace {

// A WAV builder, so the tests read as "a 16-bit stereo file with these
// samples" rather than as a table of hex.
struct WavBuilder {
    std::vector<std::byte> bytes;

    void put_u8(uint8_t v) { bytes.push_back(static_cast<std::byte>(v)); }
    void put_u16(uint16_t v) {
        put_u8(static_cast<uint8_t>(v & 0xFF));
        put_u8(static_cast<uint8_t>(v >> 8));
    }
    void put_u32(uint32_t v) {
        put_u16(static_cast<uint16_t>(v & 0xFFFF));
        put_u16(static_cast<uint16_t>(v >> 16));
    }
    void put_tag(const char* tag) {
        for (int i = 0; i < 4; ++i) put_u8(static_cast<uint8_t>(tag[i]));
    }
    void put_bytes(const std::vector<std::byte>& data) {
        bytes.insert(bytes.end(), data.begin(), data.end());
    }
};

// Builds a complete file. `format_code` and `bits` are passed through rather
// than derived, so a test can construct a deliberately wrong one.
std::vector<std::byte> make_wav(uint16_t format_code, uint16_t channels, uint32_t rate,
                                uint16_t bits, const std::vector<std::byte>& data,
                                uint32_t declared_data_bytes = 0xFFFFFFFFu,
                                bool     with_list_chunk     = false) {
    WavBuilder fmt;
    fmt.put_u16(format_code);
    fmt.put_u16(channels);
    fmt.put_u32(rate);
    fmt.put_u32(rate * channels * bits / 8);                 // byte rate
    fmt.put_u16(static_cast<uint16_t>(channels * bits / 8));  // block align
    fmt.put_u16(bits);

    WavBuilder out;
    out.put_tag("RIFF");
    out.put_u32(0);  // deliberately a lie: nothing should read this
    out.put_tag("WAVE");

    if (with_list_chunk) {
        // An odd-length chunk before the data, which is what catches a walk
        // that forgets the pad byte: the next tag lands one byte late and
        // "data" is never found.
        out.put_tag("LIST");
        out.put_u32(5);
        for (int i = 0; i < 5; ++i) out.put_u8(static_cast<uint8_t>('a' + i));
        out.put_u8(0);  // the pad
    }

    out.put_tag("fmt ");
    out.put_u32(static_cast<uint32_t>(fmt.bytes.size()));
    out.put_bytes(fmt.bytes);

    out.put_tag("data");
    out.put_u32(declared_data_bytes == 0xFFFFFFFFu ? static_cast<uint32_t>(data.size())
                                                   : declared_data_bytes);
    out.put_bytes(data);
    return out.bytes;
}

std::vector<std::byte> bytes_of_s16(const std::vector<int16_t>& values) {
    std::vector<std::byte> out;
    for (int16_t v : values) {
        const auto u = static_cast<uint16_t>(v);
        out.push_back(static_cast<std::byte>(u & 0xFF));
        out.push_back(static_cast<std::byte>(u >> 8));
    }
    return out;
}

}  // namespace

// ---------------------------------------------------------------------------
// Files that are right
// ---------------------------------------------------------------------------

D1_TEST(wav_reads_a_plain_16_bit_mono_header) {
    const std::vector<std::byte> file =
        make_wav(1, 1, 44100, 16, bytes_of_s16({ 0, 1000, -1000, 32767 }));

    const auto info = wav_parse(file);
    REQUIRE(info.has_value());
    CHECK(info->format == WavFormat::PcmS16);
    CHECK_EQ(info->channels, 1);
    CHECK_EQ(info->sample_rate, 44100);
    CHECK_EQ(info->frame_count, int64_t{ 4 });
    CHECK_EQ(info->bytes_per_sample(), 2);
    CHECK_EQ(info->bytes_per_frame(), 2);
    CHECK_NEAR(info->duration_seconds(), 4.0 / 44100.0, 1e-9);
}

D1_TEST(wav_frame_count_counts_frames_not_samples) {
    // The mistake this catches is the one that makes a stereo file play at
    // double speed: four numbers in a stereo file are two frames.
    const std::vector<std::byte> file = make_wav(1, 2, 48000, 16, bytes_of_s16({ 0, 0, 0, 0 }));
    const auto                   info = wav_parse(file);
    REQUIRE(info.has_value());
    CHECK_EQ(info->channels, 2);
    CHECK_EQ(info->bytes_per_frame(), 4);
    CHECK_EQ(info->frame_count, int64_t{ 2 });
}

D1_TEST(wav_decodes_16_bit_to_the_right_numbers) {
    const std::vector<std::byte> file =
        make_wav(1, 1, 8000, 16, bytes_of_s16({ 0, 16384, -16384, 32767, -32768 }));
    const auto info = wav_parse(file);
    REQUIRE(info.has_value());

    float       out[5] = {};
    const auto  data   = wav_sample_bytes(*info, file);
    REQUIRE_EQ(wav_decode(*info, data, 5, out), int64_t{ 5 });

    CHECK_NEAR(out[0], 0.0, 1e-7);
    CHECK_NEAR(out[1], 0.5, 1e-7);
    CHECK_NEAR(out[2], -0.5, 1e-7);
    // The signed widths divide by 32768, so the top of the range is one step
    // short of +1 and the bottom reaches exactly -1. Dividing by 32767
    // instead would put the maximum at exactly 1.0 and the minimum past -1.
    CHECK_NEAR(out[3], 32767.0 / 32768.0, 1e-7);
    CHECK_NEAR(out[4], -1.0, 1e-7);
}

D1_TEST(wav_decodes_unsigned_8_bit_around_128) {
    std::vector<std::byte> data;
    for (uint8_t v : { 128, 255, 0, 192 }) data.push_back(static_cast<std::byte>(v));

    const std::vector<std::byte> file = make_wav(1, 1, 8000, 8, data);
    const auto                   info = wav_parse(file);
    REQUIRE(info.has_value());
    CHECK(info->format == WavFormat::PcmU8);

    float out[4] = {};
    REQUIRE_EQ(wav_decode(*info, wav_sample_bytes(*info, file), 4, out), int64_t{ 4 });

    // Silence is 128, not 0 — the one width where reading it as signed gives
    // a loud square wave instead of silence.
    CHECK_NEAR(out[0], 0.0, 1e-6);
    CHECK_NEAR(out[1], 127.0 / 128.0, 1e-6);
    CHECK_NEAR(out[2], -1.0, 1e-6);
    CHECK_NEAR(out[3], 0.5, 1e-6);
}

D1_TEST(wav_decodes_24_bit_including_negatives) {
    // Three bytes, little-endian, signed. Assembling them in the low bits of
    // a 32-bit integer instead of the high ones does not sign-extend, and
    // every negative sample comes back as a large positive one — which sounds
    // like violent distortion and looks like a working parser in a test that
    // only uses positive values.
    std::vector<std::byte> data;
    auto                   put24 = [&](int32_t v) {
        const auto u = static_cast<uint32_t>(v);
        data.push_back(static_cast<std::byte>(u & 0xFF));
        data.push_back(static_cast<std::byte>((u >> 8) & 0xFF));
        data.push_back(static_cast<std::byte>((u >> 16) & 0xFF));
    };
    put24(0);
    put24(4194304);   // +0.5
    put24(-4194304);  // -0.5
    put24(-8388608);  // -1.0, the most negative value

    const std::vector<std::byte> file = make_wav(1, 1, 8000, 24, data);
    const auto                   info = wav_parse(file);
    REQUIRE(info.has_value());
    CHECK(info->format == WavFormat::PcmS24);
    CHECK_EQ(info->bytes_per_sample(), 3);

    float out[4] = {};
    REQUIRE_EQ(wav_decode(*info, wav_sample_bytes(*info, file), 4, out), int64_t{ 4 });
    CHECK_NEAR(out[0], 0.0, 1e-7);
    CHECK_NEAR(out[1], 0.5, 1e-7);
    CHECK_NEAR(out[2], -0.5, 1e-7);
    CHECK_NEAR(out[3], -1.0, 1e-7);
}

D1_TEST(wav_decodes_32_bit_integer) {
    std::vector<std::byte> data;
    auto                   put32 = [&](int32_t v) {
        const auto u = static_cast<uint32_t>(v);
        for (int i = 0; i < 4; ++i) data.push_back(static_cast<std::byte>((u >> (i * 8)) & 0xFF));
    };
    put32(0);
    put32(1073741824);   // +0.5
    put32(-2147483647 - 1);  // -1.0

    const std::vector<std::byte> file = make_wav(1, 1, 8000, 32, data);
    const auto                   info = wav_parse(file);
    REQUIRE(info.has_value());
    CHECK(info->format == WavFormat::PcmS32);

    float out[3] = {};
    REQUIRE_EQ(wav_decode(*info, wav_sample_bytes(*info, file), 3, out), int64_t{ 3 });
    CHECK_NEAR(out[0], 0.0, 1e-7);
    CHECK_NEAR(out[1], 0.5, 1e-7);
    CHECK_NEAR(out[2], -1.0, 1e-7);
}

D1_TEST(wav_decodes_float_samples_unchanged) {
    std::vector<std::byte> data;
    auto                   putf = [&](float f) {
        uint32_t bits = 0;
        std::memcpy(&bits, &f, sizeof bits);
        for (int i = 0; i < 4; ++i) data.push_back(static_cast<std::byte>((bits >> (i * 8)) & 0xFF));
    };
    putf(0.0f);
    putf(0.25f);
    putf(-0.75f);
    // Float files are allowed to exceed full scale, and nothing here should
    // quietly clamp them — that is the mixer's decision, at the end.
    putf(1.5f);

    const std::vector<std::byte> file = make_wav(3, 1, 8000, 32, data);
    const auto                   info = wav_parse(file);
    REQUIRE(info.has_value());
    CHECK(info->format == WavFormat::Float32);

    float out[4] = {};
    REQUIRE_EQ(wav_decode(*info, wav_sample_bytes(*info, file), 4, out), int64_t{ 4 });
    CHECK_NEAR(out[0], 0.0, 1e-9);
    CHECK_NEAR(out[1], 0.25, 1e-9);
    CHECK_NEAR(out[2], -0.75, 1e-9);
    CHECK_NEAR(out[3], 1.5, 1e-9);
}

D1_TEST(wav_keeps_stereo_interleaved_in_order) {
    // Left and right swapped is the classic off-by-one in an interleaved
    // reader, and it is inaudible on most material.
    const std::vector<std::byte> file =
        make_wav(1, 2, 8000, 16, bytes_of_s16({ 16384, -16384, 8192, -8192 }));
    const auto info = wav_parse(file);
    REQUIRE(info.has_value());

    float out[4] = {};
    REQUIRE_EQ(wav_decode(*info, wav_sample_bytes(*info, file), 2, out), int64_t{ 2 });
    CHECK_NEAR(out[0], 0.5, 1e-6);    // frame 0 left
    CHECK_NEAR(out[1], -0.5, 1e-6);   // frame 0 right
    CHECK_NEAR(out[2], 0.25, 1e-6);   // frame 1 left
    CHECK_NEAR(out[3], -0.25, 1e-6);  // frame 1 right
}

D1_TEST(wav_skips_an_odd_length_chunk_and_its_pad_byte) {
    // Chunks are padded to an even length and the pad is not counted in the
    // size. A walk that forgets it lands one byte inside the next tag, where
    // nothing matches, and reports "no data chunk" on a perfectly good file.
    const std::vector<std::byte> file =
        make_wav(1, 1, 22050, 16, bytes_of_s16({ 100, 200 }), 0xFFFFFFFFu, true);

    const auto info = wav_parse(file);
    REQUIRE(info.has_value());
    CHECK_EQ(info->sample_rate, 22050);
    CHECK_EQ(info->frame_count, int64_t{ 2 });
}

D1_TEST(wav_reads_the_extensible_wrapper) {
    // WAVE_FORMAT_EXTENSIBLE hides the real format code in the first two
    // bytes of a GUID at the end of the fmt chunk. Rejecting it would reject
    // ordinary files written by ordinary tools.
    WavBuilder fmt;
    fmt.put_u16(0xFFFE);
    fmt.put_u16(1);
    fmt.put_u32(48000);
    fmt.put_u32(48000 * 2);
    fmt.put_u16(2);
    fmt.put_u16(16);
    fmt.put_u16(22);     // cbSize
    fmt.put_u16(16);     // valid bits
    fmt.put_u32(0x4);    // channel mask
    fmt.put_u16(1);      // the real format code, PCM, at byte 24
    fmt.put_u16(0);
    for (int i = 0; i < 12; ++i) fmt.put_u8(0);  // the rest of the GUID

    const std::vector<std::byte> data = bytes_of_s16({ 16384, -16384 });

    WavBuilder out;
    out.put_tag("RIFF");
    out.put_u32(0);
    out.put_tag("WAVE");
    out.put_tag("fmt ");
    out.put_u32(static_cast<uint32_t>(fmt.bytes.size()));
    out.put_bytes(fmt.bytes);
    out.put_tag("data");
    out.put_u32(static_cast<uint32_t>(data.size()));
    out.put_bytes(data);

    const auto info = wav_parse(out.bytes);
    REQUIRE(info.has_value());
    CHECK(info->format == WavFormat::PcmS16);
    CHECK_EQ(info->sample_rate, 48000);

    float samples[2] = {};
    REQUIRE_EQ(wav_decode(*info, wav_sample_bytes(*info, out.bytes), 2, samples), int64_t{ 2 });
    CHECK_NEAR(samples[0], 0.5, 1e-6);
}

// ---------------------------------------------------------------------------
// Files that are wrong
// ---------------------------------------------------------------------------

D1_TEST(wav_refuses_things_that_are_not_wav_files) {
    const std::vector<std::byte> empty;
    CHECK(!wav_parse(empty).has_value());

    std::vector<std::byte> junk(64, std::byte{ 0x7F });
    CHECK(!wav_parse(junk).has_value());

    // Right length, right first tag, wrong second one — an AVI, say.
    std::vector<std::byte> avi = make_wav(1, 1, 8000, 16, bytes_of_s16({ 0, 0 }));
    avi[8]                     = static_cast<std::byte>('A');
    avi[9]                     = static_cast<std::byte>('V');
    avi[10]                    = static_cast<std::byte>('I');
    avi[11]                    = static_cast<std::byte>(' ');
    CHECK(!wav_parse(avi).has_value());
}

D1_TEST(wav_refuses_compressed_formats_by_name) {
    // The important part is that these are *refused*. Reading an ADPCM file
    // as if it were PCM produces a full-scale burst of noise, which is the
    // single worst thing a sound engine can do to somebody wearing headphones.
    for (uint16_t code : { uint16_t{ 0x0002 }, uint16_t{ 0x0006 }, uint16_t{ 0x0007 },
                           uint16_t{ 0x0011 }, uint16_t{ 0x0055 } }) {
        const std::vector<std::byte> file =
            make_wav(code, 1, 44100, 16, bytes_of_s16({ 0, 0, 0, 0 }));
        CHECK(!wav_parse(file).has_value());
    }
}

D1_TEST(wav_refuses_widths_it_cannot_convert) {
    const std::vector<std::byte> data(32, std::byte{});
    CHECK(!wav_parse(make_wav(1, 1, 44100, 4, data)).has_value());    // 4-bit PCM
    CHECK(!wav_parse(make_wav(1, 1, 44100, 12, data)).has_value());   // 12-bit
    CHECK(!wav_parse(make_wav(3, 1, 44100, 64, data)).has_value());   // 64-bit float
}

D1_TEST(wav_refuses_impossible_headers) {
    const std::vector<std::byte> data(32, std::byte{});
    CHECK(!wav_parse(make_wav(1, 0, 44100, 16, data)).has_value());    // no channels
    CHECK(!wav_parse(make_wav(1, 64, 44100, 16, data)).has_value());   // absurdly many
    CHECK(!wav_parse(make_wav(1, 1, 0, 16, data)).has_value());        // no sample rate
    CHECK(!wav_parse(make_wav(1, 1, 5000000, 16, data)).has_value());  // 5 MHz
}

D1_TEST(wav_refuses_a_file_with_no_data_chunk) {
    WavBuilder fmt;
    fmt.put_u16(1);
    fmt.put_u16(1);
    fmt.put_u32(44100);
    fmt.put_u32(88200);
    fmt.put_u16(2);
    fmt.put_u16(16);

    WavBuilder out;
    out.put_tag("RIFF");
    out.put_u32(0);
    out.put_tag("WAVE");
    out.put_tag("fmt ");
    out.put_u32(static_cast<uint32_t>(fmt.bytes.size()));
    out.put_bytes(fmt.bytes);

    CHECK(!wav_parse(out.bytes).has_value());
}

D1_TEST(wav_refuses_data_before_fmt) {
    // Without the format there is no way to know what the samples are, and
    // guessing 16-bit stereo is how a file plays as noise.
    WavBuilder out;
    out.put_tag("RIFF");
    out.put_u32(0);
    out.put_tag("WAVE");
    out.put_tag("data");
    out.put_u32(4);
    for (int i = 0; i < 4; ++i) out.put_u8(0);

    CHECK(!wav_parse(out.bytes).has_value());
}

D1_TEST(wav_clamps_a_data_chunk_that_claims_more_than_it_has) {
    // A download cut short, or a recorder that crashed before rewriting its
    // header. The part that arrived should play; nothing should read past the
    // end of the buffer, which Address Sanitizer is what actually proves.
    const std::vector<std::byte> real = bytes_of_s16({ 1000, 2000, 3000, 4000 });
    const std::vector<std::byte> file = make_wav(1, 1, 44100, 16, real, 4'000'000);

    const auto info = wav_parse(file);
    REQUIRE(info.has_value());

    // The header's claim is kept as the header's claim...
    CHECK_EQ(info->data_bytes, size_t{ 4'000'000 });
    // ...and the frame count is what is really there.
    CHECK_EQ(info->frame_count, int64_t{ 4 });

    const auto data = wav_sample_bytes(*info, file);
    CHECK_EQ(data.size(), size_t{ 8 });

    float out[100] = {};
    CHECK_EQ(wav_decode(*info, data, 100, out), int64_t{ 4 });
    CHECK_NEAR(out[0], 1000.0 / 32768.0, 1e-6);
    // Everything past what was decoded is left alone rather than zeroed, so
    // the caller's own initialisation is what decides it.
    CHECK_NEAR(out[4], 0.0, 1e-9);
}

D1_TEST(wav_handles_a_truncated_fmt_chunk) {
    WavBuilder out;
    out.put_tag("RIFF");
    out.put_u32(0);
    out.put_tag("WAVE");
    out.put_tag("fmt ");
    out.put_u32(16);
    out.put_u16(1);
    out.put_u16(1);  // and then the file simply stops
    CHECK(!wav_parse(out.bytes).has_value());
}

D1_TEST(wav_decode_refuses_a_null_destination_and_a_short_source) {
    const std::vector<std::byte> file = make_wav(1, 1, 8000, 16, bytes_of_s16({ 1, 2, 3, 4 }));
    const auto                   info = wav_parse(file);
    REQUIRE(info.has_value());
    const auto data = wav_sample_bytes(*info, file);

    CHECK_EQ(wav_decode(*info, data, 4, nullptr), int64_t{ 0 });
    CHECK_EQ(wav_decode(*info, data, 0, nullptr), int64_t{ 0 });
    CHECK_EQ(wav_decode(*info, data, -5, nullptr), int64_t{ 0 });

    // Asking for more than the span holds gives what the span holds.
    float out[10] = {};
    CHECK_EQ(wav_decode(*info, data.subspan(0, 4), 10, out), int64_t{ 2 });
}

D1_TEST(wav_frames_in_counts_whole_frames_only) {
    const std::vector<std::byte> file = make_wav(1, 2, 8000, 16, bytes_of_s16({ 0, 0, 0, 0 }));
    const auto                   info = wav_parse(file);
    REQUIRE(info.has_value());

    CHECK_EQ(wav_frames_in(*info, 0), int64_t{ 0 });
    CHECK_EQ(wav_frames_in(*info, 3), int64_t{ 0 });  // less than one frame
    CHECK_EQ(wav_frames_in(*info, 4), int64_t{ 1 });
    CHECK_EQ(wav_frames_in(*info, 7), int64_t{ 1 });  // a partial frame is not a frame
    CHECK_EQ(wav_frames_in(*info, 8), int64_t{ 2 });
}

D1_TEST(wav_sample_bytes_is_empty_when_the_data_offset_is_past_the_end) {
    const std::vector<std::byte> file = make_wav(1, 1, 8000, 16, bytes_of_s16({ 1, 2 }));
    auto                         info = wav_parse(file);
    REQUIRE(info.has_value());

    // Not something the parser can produce, but something a caller can hand
    // back after keeping an info and losing the bytes it came from.
    info->data_offset = file.size() + 100;
    CHECK(wav_sample_bytes(*info, file).empty());
}
