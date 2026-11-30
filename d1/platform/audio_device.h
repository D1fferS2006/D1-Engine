// d1/platform/audio_device.h
//
// What it does: opens the machine's sound output, and is the thing a game
// actually calls to make a noise.
//
// Why it exists: this is the boundary, in the same sense
// [Window](window.h) is. SDL appears here and nowhere else in the audio path,
// the operating system's audio thread is created here and nowhere else, and
// every atomic in the whole system is in this file and
// [core/SpscRing](../core/spsc_ring.h). Above it, [Mixer](../audio/mixer.h) is
// an ordinary single-threaded object you can call render() on in a test.
//
// ---------------------------------------------------------------------------
// The one hard thing, and how it is handled
// ---------------------------------------------------------------------------
//
// A sound card does not ask politely. Every few milliseconds it calls a
// function of ours on a thread of its own and wants the next block of samples
// straight away. That callback may not wait for anything — not a lock, not an
// allocation, not a file — because everything it waits for is a hole in the
// sound.
//
// So the game thread never touches the mixer. It writes a small record into a
// lock-free queue, and the callback reads that queue at the top of every
// block. The alternative was to share the mixer under SDL's audio lock, and
// **taking a lock on the game thread is safe** — it is the audio thread that
// must not wait. It is just not free, and the cost is all in the tail:
// measured over 20,000 hand-offs on the real device, a lock/unlock pair cost
// 0.095 us on average, 0.101 us at the 99th percentile, and **839 us at
// worst**, because the worst case is arriving just as a callback starts and
// waiting for all of it. A queue push cost 0.043 us and 14.6 us at worst. A
// frame at 60 fps is 16,667 us, so the average is noise and the tail is a
// dropped frame.
//
// The lock is still used, in exactly two places, and on purpose: `stop_sound()`
// and `stop_all()` have to be *finished* when they return, because what
// happens next is a game freeing the samples the audio thread was reading.
// There, a worst case of 839 us during a level teardown is the right trade,
// and a queue would have needed a protocol to wait on anyway.
//
// **Sounds are converted to the device's rate when they are loaded**, by
// `load_wav()`, and that is worth doing rather than skipping. A voice whose
// source rate differs from the device's is read at a fractional step and
// interpolated, which costs 2.09 ns a sample and leaves an alias floor rising
// to -26 dB by 8 kHz; converted once at load, the step is exactly 1.0, the
// read is a straight copy at 1.34 ns, and nothing is interpolated at all
// unless a game asks for a pitch change — where a little softness is what it
// asked for. SDL's resampler does the conversion, which is a better one than
// the mixer could afford per sample.
//
// How to use it:
//
//     AudioDevice audio;
//     if (!audio.ok()) return 1;                  // the log says why
//
//     std::optional<Sound> blip = audio.load_wav(asset_path("audio/blip.wav"));
//     const VoiceId engine = audio.play(*loop, { .loop = true, .positional = true });
//
//     while (running) {
//         audio.set_listener({ .position = camera.position() });
//         audio.set_position(engine, ship.position);
//         audio.update();                         // once a frame, pumps music
//     }
//
// How it connects: owns an [audio::Mixer](../audio/mixer.h) and drives it;
// [Sound](../audio/sound.h) and [MusicStream](../audio/music.h) are what it is
// given to play. Nothing above needs to know SDL exists, and no SDL type
// appears in this header — architectural rule 6, the same forward-declaration
// trick window.h uses.

#pragma once

#include "d1/audio/mixer.h"
#include "d1/core/spsc_ring.h"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

struct SDL_AudioStream;

namespace d1 {

namespace audio {
class MusicStream;
class Sound;
}  // namespace audio

struct AudioDeviceDesc {
    // Zero asks the device what it would prefer, which is the rate at which
    // nothing has to be resampled on the way out.
    int sample_rate = 0;

    // A hard ceiling. Past this, play() returns 0 and says so in the log
    // rather than letting the audio thread grow a vector.
    int max_voices = 64;

    // How many commands can be in flight between the two threads at once. A
    // game pushing ten a frame at 60 fps would have to stall for a second and
    // a half to fill the default.
    int command_capacity = 1024;

    // How many frames the mixer produces per call. This is not the device's
    // buffer — SDL decides that — it is the size of the chunk the mix is done
    // in, which is also the length of every gain ramp. 512 frames is 10.7 ms
    // at 48 kHz.
    int block_frames = 512;
};

class AudioDevice {
public:
    explicit AudioDevice(const AudioDeviceDesc& desc = {});
    ~AudioDevice();

    AudioDevice(const AudioDevice&)            = delete;
    AudioDevice& operator=(const AudioDevice&) = delete;

    // False if the device could not be opened — no sound card, no audio
    // server, or SDL could not be initialised. A game should carry on without
    // sound rather than refuse to start, so every call below is harmless when
    // this is false.
    bool ok() const { return stream_ != nullptr; }

    int         sample_rate() const { return sample_rate_; }
    const char* driver_name() const;
    const char* device_name() const;

    // What SDL says the hardware itself wants, which is not necessarily what
    // we hand it — SDL converts. Worth showing in a debug overlay, because a
    // device that reports one channel is why a centred sound can be louder
    // than a panned one; see the pan law note in mixer.h.
    int device_channels() const { return device_channels_; }
    int device_sample_rate() const { return device_sample_rate_; }

    // ------------------------------------------------------------- loading

    // Loads a WAV and converts it to this device's sample rate, which is what
    // makes playing it a copy rather than an interpolation.
    std::optional<audio::Sound> load_wav(const std::filesystem::path& path);

    // The conversion on its own, for a sound that was generated rather than
    // loaded. Returns the sound unchanged when the rate already matches.
    std::optional<audio::Sound> convert(const audio::Sound& sound) const;

    // ------------------------------------------------------- the game thread

    // Starts a sound and returns a handle to it, immediately — the handle is
    // valid before the audio thread has even seen the request. Returns 0 if
    // the device is not open or the queue is full.
    //
    // **The sound must outlive the voice.** See stop_sound().
    audio::VoiceId play(const audio::Sound& sound, const audio::PlayDesc& desc = {});

    // Asks a voice to finish, with a one-block fade so it does not click.
    void stop(audio::VoiceId id);

    // Ends a voice at the next block boundary, click and all.
    void stop_now(audio::VoiceId id);

    void set_volume(audio::VoiceId id, float volume);
    void set_pitch(audio::VoiceId id, float pitch);
    void set_pan(audio::VoiceId id, float pan);
    void set_position(audio::VoiceId id, Vec3 position);
    void set_velocity(audio::VoiceId id, Vec3 velocity);
    void set_looping(audio::VoiceId id, bool loop);
    void set_paused(audio::VoiceId id, bool paused);

    void set_bus_volume(audio::Bus bus, float volume);
    void set_listener(const audio::Listener& listener);
    void set_pan_law(audio::PanLaw law);
    void set_doppler_factor(float factor);

    // Crossfades to `stream`, which must stay alive until something else
    // replaces it. Pumps it once here so that the first block is not silence.
    void play_music(audio::MusicStream& stream, float fade_seconds = 1.5f);
    void stop_music(float fade_seconds = 1.5f);

    // **Waits for the audio thread.** Both take SDL's audio lock, so they
    // have finished when they return and the samples can be freed. Use them
    // at a level teardown; do not use them per frame.
    void stop_sound(const audio::Sound& sound);
    void stop_all();

    // Once a frame. Tops up whatever music is playing — see music.h for why
    // that happens here rather than on the audio thread.
    void update();

    // True while the voice is alive.
    //
    // **Including before the audio thread has started it.** play() hands back
    // an id immediately and the mixer only sees the request a block later, so
    // a naive mirror lookup answers "no" for a sound that is about to play —
    // and a game that restarts anything not playing then starts it twice.
    // That is not hypothetical: it is what `18_audio` did, and the screenshot
    // showed six voices for three sources. An id newer than the last one the
    // audio thread has picked up is therefore reported as playing.
    //
    // Read from a mirror the audio thread publishes, so it costs a scan of at
    // most max_voices atomics and never waits for anything.
    bool is_playing(audio::VoiceId id) const;
    int  active_voices() const { return active_voices_.load(std::memory_order_acquire); }

    // Largest absolute sample in the last block mixed. Above 1.0 means the
    // output is being clamped.
    float peak() const { return peak_.load(std::memory_order_acquire); }

    // Every sample clamped since this was last called, then reset. Cumulative
    // so that polling once a frame cannot miss a block.
    int take_clipped_samples() { return clipped_.exchange(0, std::memory_order_acq_rel); }

    // Commands dropped because the queue was full. Non-zero means a game is
    // pushing faster than the audio thread drains, which at any sane rate
    // means something is in a loop.
    int dropped_commands() const { return dropped_.load(std::memory_order_acquire); }

    // How many blocks the callback asked for and could not be given in full.
    // Should stay at zero; anything else is a hole in the sound.
    int underruns() const { return underruns_.load(std::memory_order_acquire); }

    // A copy of what was actually sent to the speakers, for drawing. Writes up
    // to `frames` frames of interleaved stereo into `out` and returns how many
    // there were; older frames are dropped rather than queued, so a game that
    // reads once a frame always sees the most recent sound rather than falling
    // steadily behind.
    //
    // This is the second thing the ring carries, after the command queue, and
    // it is here for the same reason: the audio thread cannot wait for a
    // drawing thread that may be busy for sixteen milliseconds.
    int read_monitor(float* out, int frames);

    // How many frames the monitor can hold — about a fifth of a second.
    int monitor_capacity_frames() const {
        return static_cast<int>(monitor_.capacity() / 2);
    }

    void pause();
    void resume();
    bool paused() const;

private:
    // One request from the game thread to the audio thread. Deliberately one
    // flat struct rather than a union: at 1,024 of them it costs about 150 KB,
    // which this machine will not notice, and the one thing code on this
    // boundary has to be is obvious.
    struct Command {
        enum class Kind : uint8_t {
            Play,
            Stop,
            StopNow,
            SetVolume,
            SetPitch,
            SetPan,
            SetPosition,
            SetVelocity,
            SetLooping,
            SetPaused,
            SetBusVolume,
            SetListener,
            SetPanLaw,
            SetDopplerFactor,
            SetMusic,
        };

        Kind           kind  = Kind::Stop;
        audio::VoiceId id    = 0;
        const audio::Sound*  sound = nullptr;
        audio::MusicStream*  music = nullptr;

        audio::PlayDesc desc;
        audio::Listener listener;

        float      value = 0.0f;
        audio::Bus bus   = audio::Bus::Sfx;
        bool       flag  = false;
        Vec3       vec{};
    };

    static void audio_callback(void* userdata, SDL_AudioStream* stream, int additional_amount,
                               int total_amount);

    // Everything below here runs on the audio thread.
    void fill(SDL_AudioStream* stream, int additional_bytes);
    void apply(const Command& command);
    void publish();

    void push(const Command& command);

    SDL_AudioStream* stream_ = nullptr;

    int sample_rate_  = 48000;
    int block_frames_ = 512;
    int max_voices_   = 64;

    int device_channels_    = 0;
    int device_sample_rate_ = 0;

    audio::Mixer mixer_;

    SpscRing<Command>  commands_;
    std::vector<float> block_;

    // The other direction: samples the audio thread has finished with, for
    // whoever wants to draw them. Overwritten rather than backed up when
    // nobody is reading — a drawing that is a second behind is worse than one
    // that skipped.
    SpscRing<float> monitor_{ 16384 };

    // Game-thread scratch for draining the monitor. A member rather than a
    // local so that drawing a waveform does not allocate every frame.
    std::vector<float> monitor_scratch_;

    // Handed out by the game thread, so a caller has an id before the audio
    // thread has seen the request. Never reused: at a thousand sounds a
    // second, 64 bits lasts 585 million years.
    std::atomic<uint64_t> next_id_{ 1 };

    // The id of the most recent Play the audio thread has actually applied.
    // Anything newer than this has been handed out but not started yet, which
    // is_playing() has to count as playing — see the note on it above.
    std::atomic<uint64_t> last_started_id_{ 0 };

    // What the audio thread publishes after every block, for the game thread
    // to read without waiting. One slot per voice, holding the id in it.
    std::vector<std::atomic<uint64_t>> live_ids_;
    std::atomic<int>                   active_voices_{ 0 };
    std::atomic<float>                 peak_{ 0.0f };
    std::atomic<int>                   clipped_{ 0 };
    std::atomic<int>                   dropped_{ 0 };
    std::atomic<int>                   underruns_{ 0 };

    // The music streams to pump in update(). Two are what the mixer can hold
    // during a crossfade; the third is one just asked for whose command the
    // audio thread may not have drained yet.
    std::atomic<audio::MusicStream*> published_music_[2] = {};
    audio::MusicStream*              pending_music_      = nullptr;
};

}  // namespace d1
