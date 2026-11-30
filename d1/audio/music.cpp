#include "d1/audio/music.h"

#include "d1/core/file.h"
#include "d1/core/log.h"

#include <algorithm>
#include <cmath>

namespace d1::audio {
namespace {

// How much of the file is read per decode call. 16 KB is a handful of
// milliseconds of audio and keeps the per-pump work small and even, which
// matters because this runs on the thread that also has to draw a frame.
constexpr int64_t decode_chunk_bytes = 16 * 1024;

// The header is at the front. Four kilobytes is far more than any WAV needs
// before its data chunk, and reading a fixed prefix is what lets a
// four-minute file be opened without reading a four-minute file.
constexpr std::streamsize header_probe_bytes = 4096;

}  // namespace

MusicStream::~MusicStream() { close(); }

bool MusicStream::open(const std::filesystem::path& path, int output_rate, bool loop,
                       float buffer_seconds) {
    close();

    if (output_rate <= 0) {
        log_warn("music: {} Hz is not an output rate", output_rate);
        return false;
    }

    file_.open(path, std::ios::binary);
    if (!file_) {
        log_warn("music: cannot open {}", asset_label(path));
        return false;
    }

    std::vector<std::byte> probe(static_cast<size_t>(header_probe_bytes));
    file_.read(reinterpret_cast<char*>(probe.data()), header_probe_bytes);
    probe.resize(static_cast<size_t>(file_.gcount()));
    file_.clear();  // a file shorter than the probe sets eofbit, which is fine

    const std::optional<WavInfo> info = wav_parse(probe);
    if (!info) {
        log_warn("music: {} is not a WAV this engine streams", asset_label(path));
        file_.close();
        return false;
    }

    // How long the file really is, against what its header claims. A data
    // chunk that over-promises is common in files written by a crashed
    // recorder, and trusting it would read past the end for ever.
    file_.seekg(0, std::ios::end);
    const std::streamoff file_end = file_.tellg();

    info_       = *info;
    path_       = path;
    data_begin_ = static_cast<std::streamoff>(info_.data_offset);
    data_end_   = std::min(file_end, data_begin_ + static_cast<std::streamoff>(info_.data_bytes));

    if (data_end_ <= data_begin_) {
        log_warn("music: {} has no samples in it", asset_label(path));
        file_.close();
        return false;
    }

    output_rate_ = output_rate;
    ratio_       = static_cast<double>(info_.sample_rate) / static_cast<double>(output_rate);
    loop_        = loop;
    ended_       = false;

    const auto ring_frames = static_cast<size_t>(
        std::max(1024.0f, buffer_seconds * static_cast<float>(output_rate)));
    ring_.reset(ring_frames * 2);

    decoded_.clear();
    src_pos_        = 0.0;
    frames_decoded_ = 0;
    underruns_      = 0;
    raw_.assign(static_cast<size_t>(decode_chunk_bytes), std::byte{});

    file_.clear();
    file_.seekg(data_begin_, std::ios::beg);

    log_info("music: {} — {:.1f} s, {} ch, {} Hz -> {} Hz, {:.0f} ms buffered",
             asset_label(path), duration_seconds(), info_.channels, info_.sample_rate, output_rate_,
             static_cast<double>(buffer_capacity_frames()) * 1000.0 / output_rate_);
    return true;
}

void MusicStream::close() {
    if (file_.is_open()) file_.close();
    file_.clear();
    decoded_.clear();
    decoded_.shrink_to_fit();
    ring_.clear();
    info_           = WavInfo{};
    src_pos_        = 0.0;
    frames_decoded_ = 0;
    ended_          = false;
    underruns_      = 0;
    path_.clear();
}

double MusicStream::duration_seconds() const {
    if (!file_.is_open() || info_.sample_rate <= 0) return 0.0;
    const int64_t frames =
        static_cast<int64_t>(data_end_ - data_begin_) / std::max(1, info_.bytes_per_frame());
    return static_cast<double>(frames) / static_cast<double>(info_.sample_rate);
}

double MusicStream::position_seconds() const {
    if (info_.sample_rate <= 0) return 0.0;
    return static_cast<double>(frames_decoded_) / static_cast<double>(info_.sample_rate);
}

void MusicStream::restart() {
    if (!file_.is_open()) return;
    file_.clear();
    file_.seekg(data_begin_, std::ios::beg);
    frames_decoded_ = 0;
    ended_          = false;
    // decoded_ and src_pos_ are deliberately left alone: whatever is still in
    // them belongs to the end of the track and should be heard before the
    // beginning arrives. That is also what makes a loop seamless.
}

int64_t MusicStream::decode_more(int64_t frames) {
    if (!file_.is_open()) return 0;

    const int per_frame = info_.bytes_per_frame();
    if (per_frame <= 0) return 0;

    const std::streamoff here      = file_.tellg();
    const std::streamoff remaining = data_end_ - here;
    if (remaining <= 0) return 0;

    // Every term of this is already a whole number of frames except the last,
    // and `remaining` can only fail to be one at the very end of the data —
    // where the next read returns nothing and the stream restarts or ends, so
    // the file position is never left mid-frame in a way anything can hear.
    //
    // There was a `want_bytes -= want_bytes % per_frame` here to enforce that.
    // Mutation testing removed it and nothing noticed, and writing the test
    // that should have noticed is what showed why: the line could not fire.
    // Deleted rather than covered, the same answer step 16 reached about a
    // guard on a zero-width span.
    int64_t want_bytes = frames * per_frame;
    want_bytes         = std::min<int64_t>(want_bytes, decode_chunk_bytes);
    want_bytes         = std::min<int64_t>(want_bytes, static_cast<int64_t>(remaining));
    if (want_bytes <= 0) return 0;

    if (raw_.size() < static_cast<size_t>(want_bytes)) raw_.resize(static_cast<size_t>(want_bytes));
    file_.read(reinterpret_cast<char*>(raw_.data()), want_bytes);
    const auto got_bytes = static_cast<int64_t>(file_.gcount());
    if (got_bytes <= 0) return 0;

    const int64_t got_frames = got_bytes / per_frame;
    if (got_frames <= 0) return 0;

    const size_t before = decoded_.size();
    decoded_.resize(before + static_cast<size_t>(got_frames * info_.channels));
    const int64_t decoded = wav_decode(info_, std::span<const std::byte>(raw_.data(),
                                                                        static_cast<size_t>(got_bytes)),
                                       got_frames, decoded_.data() + before);
    decoded_.resize(before + static_cast<size_t>(decoded * info_.channels));

    frames_decoded_ += decoded;
    return decoded;
}

void MusicStream::compact() {
    const auto drop = static_cast<int64_t>(src_pos_);
    if (drop <= 0) return;

    const size_t samples = static_cast<size_t>(drop * info_.channels);
    if (samples >= decoded_.size()) {
        decoded_.clear();
    } else {
        decoded_.erase(decoded_.begin(), decoded_.begin() + static_cast<std::ptrdiff_t>(samples));
    }
    src_pos_ -= static_cast<double>(drop);
}

int MusicStream::pump() {
    if (!file_.is_open()) return 0;

    const int channels = info_.channels;
    int       produced = 0;

    // Scratch for one run of output frames. Static-sized rather than grown,
    // so a pump after the first allocates nothing.
    constexpr int run_frames = 1024;
    float         out[run_frames * 2];

    for (;;) {
        const size_t space_frames = ring_.space() / 2;
        if (space_frames == 0) break;

        compact();

        const auto have_frames = static_cast<int64_t>(decoded_.size()) / channels;

        // An early-out, not the safety check. What actually keeps the read of
        // `j + 1` in bounds is `can_make <= 0` below, which cannot be positive
        // unless there is a frame after the one being read — a mutation that
        // changed this 2 to a 1 was caught by nothing, and rightly so, because
        // it changes nothing. It is here because deciding to decode before
        // computing a ratio is cheaper than after.
        if (have_frames - static_cast<int64_t>(src_pos_) < 2) {
            const int64_t added = decode_more(decode_chunk_bytes / std::max(1, info_.bytes_per_frame()));
            if (added > 0) continue;

            if (!loop_) {
                ended_ = true;
                break;
            }
            restart();
            // A file with no readable samples would spin here for ever
            // otherwise: restart, decode nothing, restart again.
            if (decode_more(decode_chunk_bytes / std::max(1, info_.bytes_per_frame())) <= 0) {
                ended_ = true;
                break;
            }
            continue;
        }

        // How many output frames the decoded material can supply, leaving the
        // final frame in place as the one interpolation leans on.
        const double usable   = static_cast<double>(have_frames - 1) - src_pos_;
        auto         can_make = static_cast<int64_t>(usable / ratio_);
        if (can_make <= 0) {
            if (decode_more(decode_chunk_bytes / std::max(1, info_.bytes_per_frame())) > 0) continue;
            if (!loop_) {
                ended_ = true;
                break;
            }
            restart();
            if (decode_more(decode_chunk_bytes / std::max(1, info_.bytes_per_frame())) <= 0) {
                ended_ = true;
                break;
            }
            continue;
        }

        auto n = static_cast<int>(std::min<int64_t>({ can_make, run_frames,
                                                      static_cast<int64_t>(space_frames) }));
        if (n <= 0) break;

        for (int i = 0; i < n; ++i) {
            const auto  j = static_cast<int64_t>(src_pos_);
            const auto  t = static_cast<float>(src_pos_ - static_cast<double>(j));
            const auto* a = &decoded_[static_cast<size_t>(j * channels)];
            const auto* b = &decoded_[static_cast<size_t>((j + 1) * channels)];

            float l = 0.0f, r = 0.0f;
            if (channels == 1) {
                l = r = a[0] + (b[0] - a[0]) * t;
            } else {
                // More than two channels takes the first two. A game's music
                // is not 5.1, and guessing a downmix matrix for one that is
                // would be inventing an art direction.
                l = a[0] + (b[0] - a[0]) * t;
                r = a[1] + (b[1] - a[1]) * t;
            }

            out[i * 2]     = l;
            out[i * 2 + 1] = r;
            src_pos_ += ratio_;
        }

        ring_.write(out, static_cast<size_t>(n) * 2);
        produced += n;
    }

    return produced;
}

int MusicStream::read(float* out, int frames) {
    if (out == nullptr || frames <= 0) return 0;

    const auto wanted = static_cast<size_t>(frames) * 2;
    const size_t got  = ring_.read(out, wanted);

    if (got < wanted) {
        // Silence rather than whatever was in the caller's buffer. A starved
        // stream should go quiet, not repeat the last block.
        std::fill(out + got, out + wanted, 0.0f);
        // Running dry at the natural end of a track is not an underrun, it is
        // the end of the track.
        if (!ended_) ++underruns_;
    }
    return static_cast<int>(got / 2);
}

}  // namespace d1::audio
