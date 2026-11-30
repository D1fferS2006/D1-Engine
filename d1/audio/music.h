// d1/audio/music.h
//
// What it does: plays a long piece of audio off the disk a little at a time,
// so that a four-minute track costs a few hundred kilobytes of memory instead
// of forty megabytes.
//
// Why it is not a [Sound](sound.h): because the two want opposite things. A
// footstep is played fifty times a second from a dozen voices at once and is
// thirty kilobytes, so decoding it once and keeping it is obviously right. A
// music track is played once, from one voice, and is a thousand times bigger.
// One type covering both means either music is loaded into memory whole — the
// mistake this split exists to prevent — or every gunshot pays for machinery
// it never uses.
//
// **Where the work happens is the whole design.** Reading a file means asking
// the operating system for something, which can take any amount of time it
// likes, and the audio thread is the one thread in the program that cannot
// wait for anything. So the file is never touched from there. Instead:
//
//   - `pump()` runs on the **game thread**, once a frame. It reads the next
//     stretch of the file, decodes it, converts it to the device's sample rate
//     and to stereo, and puts the result in a ring.
//   - `read()` runs on the **audio thread**, from inside the mixer. It copies
//     out of that ring and does nothing else. No file, no decode, no
//     conversion, no allocation, no lock.
//
// That makes the buffer the thing that has to be right, and it was sized
// against a number rather than a feeling: the game thread not running is
// exactly what a frame hitch is, so the ring has to hold more audio than the
// longest stall you intend to survive. Step 16 sized its emission policy
// against 250 ms, and stereo float at 48 kHz is 375 KB a second, so the
// default here is **half a second — 187 KB** — which rides out twice that
// hitch and is a rounding error beside the 4 MB step 15 refused to spend on a
// tilemap. `underruns()` counts the times it was not enough, so this is a
// number a game can check rather than guess at.
//
// The other consequence: a stream that nobody pumps goes silent. That is not
// a failure mode to be defended against, it is the same contract as every
// other `update()` in the engine.
//
// Formats: WAV, for now, for the reason set out in [wav.h](wav.h) — it is the
// one audio container that needs no decoder. OGG did **not** arrive with
// `assets/` at step 19, which took stb_image and nothing else; it is still
// planned and it still arrives *here*, behind this same interface, so nothing
// above this file changes when it does.
//
// How to use it:
//
//     MusicStream track;
//     track.open(asset_path("audio/theme.wav"), device.sample_rate());
//     device.play_music(track, 2.0f);   // two-second crossfade
//     ...
//     while (running) { device.update(); }   // this is what pumps it
//
// How it connects: [wav.h](wav.h) reads the bytes it decodes,
// [core/SpscRing](../core/spsc_ring.h) is the hand-off, and
// [Mixer](mixer.h) is the only thing that calls read(). The Mixer itself has
// no threads in it; this file is where `audio/` touches two of them, and it
// touches them in exactly one place.

#pragma once

#include "d1/audio/wav.h"
#include "d1/core/spsc_ring.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

namespace d1::audio {

class MusicStream {
public:
    MusicStream() = default;
    ~MusicStream();

    // A stream owns a file handle and a buffer two threads are looking at.
    // Copying one would mean two objects believing they own both.
    MusicStream(const MusicStream&)            = delete;
    MusicStream& operator=(const MusicStream&) = delete;

    // Opens `path` and prepares to deliver stereo at `output_rate`. Returns
    // false and logs why if the file is missing or is not a WAV this engine
    // reads. `buffer_seconds` is how long a stall the ring can ride out.
    //
    // **Do not call this while the stream is playing.** Stop it at the device
    // first; the audio thread is reading the ring this replaces.
    bool open(const std::filesystem::path& path, int output_rate, bool loop = true,
              float buffer_seconds = 0.5f);

    void close();
    bool is_open() const { return file_.is_open(); }

    // ----------------------------------------------------- the game thread

    // Tops the ring up. Returns how many frames were added. Call once a
    // frame; calling it more often is harmless and adds nothing when full.
    int pump();

    // Back to the beginning. Safe to call while playing: the decoder jumps,
    // and what is already in the ring plays out first.
    void restart();

    void set_looping(bool loop) { loop_ = loop; }
    bool looping() const { return loop_; }

    // ---------------------------------------------------- the audio thread

    // Copies `frames` frames of interleaved stereo into `out` and returns how
    // many were actually available. Anything short is filled with silence, so
    // `out` is always fully written. Never touches the file.
    int read(float* out, int frames);

    // ------------------------------------------------------------ reporting

    double duration_seconds() const;

    // Where the *decoder* has reached, which is ahead of what is being heard
    // by however much is sitting in the ring. Exact enough for a progress
    // bar, wrong for anything that has to line up with a beat.
    double position_seconds() const;

    int buffered_frames() const { return static_cast<int>(ring_.size() / 2); }
    int buffer_capacity_frames() const { return static_cast<int>(ring_.capacity() / 2); }

    // How many times read() found less than it asked for. Non-zero means the
    // game thread stalled for longer than the buffer covers, or nothing is
    // calling pump().
    int  underruns() const { return underruns_; }
    void clear_underruns() { underruns_ = 0; }

    // True once the file has run out and the ring has drained, for a stream
    // that is not looping. The mixer drops a stream that says this.
    bool finished() const { return ended_ && ring_.size() == 0; }

    int  output_rate() const { return output_rate_; }
    const std::filesystem::path& path() const { return path_; }

private:
    // Appends up to `frames` source frames to decoded_. Returns how many were
    // read, which is 0 at the end of the file.
    int64_t decode_more(int64_t frames);

    // Drops the part of decoded_ that src_pos_ has already passed.
    void compact();

    std::filesystem::path path_;
    std::ifstream         file_;
    WavInfo               info_;

    int    output_rate_ = 48000;
    double ratio_       = 1.0;  // source frames per output frame
    bool   loop_        = true;
    bool   ended_       = false;

    // Where the next byte comes from, and where the data ends. Kept rather
    // than asked of the stream, because seeking to find out is a system call.
    std::streamoff data_begin_ = 0;
    std::streamoff data_end_   = 0;

    // Decoded source-rate frames waiting to be resampled, and the fractional
    // read position within them. A double for the same reason the mixer's
    // cursor is one.
    std::vector<float> decoded_;
    double             src_pos_ = 0.0;

    // Raw file bytes, reused every pump so that decoding allocates nothing
    // after the first call.
    std::vector<std::byte> raw_;

    // Output-rate stereo frames, handed from the game thread to the audio
    // thread. Two floats per frame.
    SpscRing<float> ring_{ 2 };

    int64_t frames_decoded_ = 0;  // since the last restart, for position
    int     underruns_      = 0;
};

}  // namespace d1::audio
