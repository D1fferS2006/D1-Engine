#include "d1/audio/wav.h"

#include "d1/core/log.h"

#include <cstring>

namespace d1::audio {
namespace {

// Everything in a WAV is little-endian, including on a big-endian machine.
// Reading byte by byte rather than memcpy-ing an integer is what makes that
// true here rather than true by accident on x86.
uint16_t read_u16(const std::byte* p) {
    return static_cast<uint16_t>(static_cast<uint16_t>(p[0]) |
                                 (static_cast<uint16_t>(p[1]) << 8));
}

uint32_t read_u32(const std::byte* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

bool tag_is(const std::byte* p, const char (&tag)[5]) {
    return static_cast<unsigned char>(p[0]) == static_cast<unsigned char>(tag[0]) &&
           static_cast<unsigned char>(p[1]) == static_cast<unsigned char>(tag[1]) &&
           static_cast<unsigned char>(p[2]) == static_cast<unsigned char>(tag[2]) &&
           static_cast<unsigned char>(p[3]) == static_cast<unsigned char>(tag[3]);
}

// The two format codes we play, plus the wrapper that hides one of them.
constexpr uint16_t wave_format_pcm        = 0x0001;
constexpr uint16_t wave_format_ieee_float = 0x0003;
constexpr uint16_t wave_format_extensible = 0xFFFE;

// Sixteen channels is far past anything this engine mixes and still leaves
// bytes_per_frame nowhere near overflowing. The limit exists so a corrupt
// header cannot ask for an allocation the size of the machine.
constexpr int max_channels = 16;

const char* format_name(uint16_t code) {
    switch (code) {
        case 0x0002: return "MS ADPCM";
        case 0x0006: return "A-law";
        case 0x0007: return "mu-law";
        case 0x0011: return "IMA ADPCM";
        case 0x0031: return "GSM 6.10";
        case 0x0055: return "MP3 in a WAV container";
        default: return "an unrecognised format";
    }
}

std::optional<WavFormat> pcm_format_for(uint16_t code, uint16_t bits) {
    if (code == wave_format_ieee_float) {
        if (bits == 32) return WavFormat::Float32;
        return std::nullopt;  // 64-bit float exists and nothing writes it
    }
    if (code != wave_format_pcm) return std::nullopt;
    switch (bits) {
        case 8: return WavFormat::PcmU8;
        case 16: return WavFormat::PcmS16;
        case 24: return WavFormat::PcmS24;
        case 32: return WavFormat::PcmS32;
        default: return std::nullopt;
    }
}

}  // namespace

int WavInfo::bytes_per_sample() const {
    switch (format) {
        case WavFormat::PcmU8: return 1;
        case WavFormat::PcmS16: return 2;
        case WavFormat::PcmS24: return 3;
        case WavFormat::PcmS32: return 4;
        case WavFormat::Float32: return 4;
    }
    return 0;
}

std::optional<WavInfo> wav_parse(std::span<const std::byte> bytes) {
    // RIFF header: "RIFF", a size we do not trust, "WAVE".
    if (bytes.size() < 12) {
        log_warn("wav: {} bytes is too short to be a WAV file", bytes.size());
        return std::nullopt;
    }
    if (!tag_is(bytes.data(), "RIFF") || !tag_is(bytes.data() + 8, "WAVE")) {
        log_warn("wav: not a RIFF/WAVE file");
        return std::nullopt;
    }

    WavInfo info;
    bool    have_fmt = false;

    // Chunk walk. Offsets are kept in uint64 so that a chunk claiming four
    // billion bytes cannot wrap the cursor back into the buffer.
    uint64_t cursor = 12;
    while (cursor + 8 <= bytes.size()) {
        const std::byte* header = bytes.data() + cursor;
        const uint32_t   size   = read_u32(header + 4);
        const uint64_t   body   = cursor + 8;

        if (tag_is(header, "fmt ")) {
            // 16 bytes is the smallest legal fmt chunk; extensible adds more.
            if (size < 16 || body + 16 > bytes.size()) {
                log_warn("wav: fmt chunk is truncated");
                return std::nullopt;
            }
            const std::byte* f = bytes.data() + body;

            uint16_t       code     = read_u16(f);
            const uint16_t channels = read_u16(f + 2);
            const uint32_t rate     = read_u32(f + 4);
            const uint16_t bits     = read_u16(f + 14);

            // WAVE_FORMAT_EXTENSIBLE keeps the real code in the first two
            // bytes of a 16-byte GUID at the end of the chunk. Files written
            // by modern tools use it for anything above two channels, so
            // treating it as unsupported would reject ordinary files.
            if (code == wave_format_extensible) {
                if (size < 40 || body + 40 > bytes.size()) {
                    log_warn("wav: extensible fmt chunk is truncated");
                    return std::nullopt;
                }
                code = read_u16(f + 24);
            }

            const std::optional<WavFormat> format = pcm_format_for(code, bits);
            if (!format) {
                log_warn("wav: {} ({} bit) is not PCM — this reader handles "
                         "uncompressed WAV only",
                         format_name(code), bits);
                return std::nullopt;
            }
            if (channels < 1 || channels > max_channels) {
                log_warn("wav: {} channels is outside 1..{}", channels, max_channels);
                return std::nullopt;
            }
            if (rate == 0 || rate > 768000) {
                log_warn("wav: {} Hz is not a sample rate", rate);
                return std::nullopt;
            }

            info.format      = *format;
            info.channels    = channels;
            info.sample_rate = static_cast<int>(rate);
            have_fmt         = true;

        } else if (tag_is(header, "data")) {
            if (!have_fmt) {
                log_warn("wav: data chunk arrived before fmt");
                return std::nullopt;
            }
            info.data_offset = static_cast<size_t>(body);
            info.data_bytes  = size;

            // The header's claim, clamped to what is really here. A file cut
            // short mid-download plays the part that arrived instead of being
            // rejected, and never reads past the end of the buffer.
            const size_t available =
                body <= bytes.size() ? bytes.size() - static_cast<size_t>(body) : 0;
            const size_t usable = size < available ? size : available;
            info.frame_count    = static_cast<int64_t>(usable / static_cast<size_t>(info.bytes_per_frame()));
            return info;
        }

        // Chunks are padded to an even length, and the pad byte is not
        // counted in the size. Forgetting it puts the cursor one byte into
        // the next chunk's tag, where nothing matches and the walk quietly
        // finds no data chunk at all.
        cursor = body + size + (size & 1u);
    }

    log_warn("wav: no data chunk found");
    return std::nullopt;
}

std::span<const std::byte> wav_sample_bytes(const WavInfo& info, std::span<const std::byte> bytes) {
    if (info.data_offset >= bytes.size()) return {};
    const size_t available = bytes.size() - info.data_offset;
    const size_t usable    = info.data_bytes < available ? info.data_bytes : available;
    return bytes.subspan(info.data_offset, usable);
}

int64_t wav_frames_in(const WavInfo& info, size_t byte_count) {
    const int per_frame = info.bytes_per_frame();
    if (per_frame <= 0) return 0;
    return static_cast<int64_t>(byte_count / static_cast<size_t>(per_frame));
}

int64_t wav_decode(const WavInfo& info, std::span<const std::byte> src, int64_t frames,
                   float* dst) {
    if (frames <= 0 || dst == nullptr) return 0;

    const int64_t available = wav_frames_in(info, src.size());
    if (frames > available) frames = available;
    if (frames <= 0) return 0;

    const int64_t          samples = frames * info.channels;
    const std::byte* const p       = src.data();
    const int              width   = info.bytes_per_sample();

    switch (info.format) {
        case WavFormat::PcmU8:
            // Silence is 128, not 0 — the one PCM width that is unsigned.
            for (int64_t i = 0; i < samples; ++i)
                dst[i] = (static_cast<float>(static_cast<unsigned char>(p[i])) - 128.0f) / 128.0f;
            break;

        case WavFormat::PcmS16:
            for (int64_t i = 0; i < samples; ++i) {
                const auto v = static_cast<int16_t>(read_u16(p + i * width));
                dst[i]       = static_cast<float>(v) / 32768.0f;
            }
            break;

        case WavFormat::PcmS24:
            // No 24-bit integer type exists, so the three bytes are assembled
            // into the top of a 32-bit one and shifted down — which is what
            // sign-extends them. Building them in the low bits instead leaves
            // every negative sample looking like a large positive one.
            for (int64_t i = 0; i < samples; ++i) {
                const std::byte* b = p + i * width;
                const auto       v = static_cast<int32_t>(
                    (static_cast<uint32_t>(b[0]) << 8) | (static_cast<uint32_t>(b[1]) << 16) |
                    (static_cast<uint32_t>(b[2]) << 24));
                dst[i] = static_cast<float>(v >> 8) / 8388608.0f;
            }
            break;

        case WavFormat::PcmS32:
            for (int64_t i = 0; i < samples; ++i) {
                const auto v = static_cast<int32_t>(read_u32(p + i * width));
                dst[i]       = static_cast<float>(v) / 2147483648.0f;
            }
            break;

        case WavFormat::Float32:
            // Already float, but still assembled byte by byte: the bytes in
            // the file are little-endian and the span is not guaranteed to be
            // aligned for a float load.
            for (int64_t i = 0; i < samples; ++i) {
                const uint32_t bits = read_u32(p + i * width);
                float          f    = 0.0f;
                std::memcpy(&f, &bits, sizeof f);
                dst[i] = f;
            }
            break;
    }

    return frames;
}

}  // namespace d1::audio
