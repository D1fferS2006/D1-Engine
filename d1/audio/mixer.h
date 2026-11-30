// d1/audio/mixer.h
//
// What it does: keeps track of everything that is currently making a sound,
// and turns that into the stream of numbers a speaker wants. Voices, volume
// groups, panning, distance, pitch and music, all summed into one block of
// interleaved stereo float.
//
// Why it exists, and why it has no threads in it: a sound card does not ask
// politely. It interrupts, on its own thread, every few milliseconds, and it
// wants the next block of samples *now* — a callback that waits for anything
// is a gap in the sound. That is a genuinely hard place to write code, so the
// hard part is kept to one file, [platform/audio_device.h](../platform/audio_device.h),
// and this one has none of it. There is no lock here, no atomic, no thread and
// no SDL: a Mixer is an ordinary object whose render() you can call in a test,
// on a buffer, and then look at every number that came out. Everything with an
// opinion about sound lives here where it can be checked; everything with an
// opinion about threads lives there.
//
// How a game uses it: it does not. A game holds an `AudioDevice` and calls
// `play()` on that. This is the part the device drives.
//
// ---------------------------------------------------------------------------
// What was measured before this was written, and what each number decided
// ---------------------------------------------------------------------------
//
// **A gain that changes between blocks is a click, and the ramp is not
// optional.** A 220 Hz sine at 48 kHz steps at most 0.0288 between neighbouring
// samples. Cutting its gain from 1 to 0 at a block boundary makes one step of
// 0.99995 — **35x** the largest step the waveform itself ever takes, which is
// an edge, and an edge is a click across the whole spectrum. Spreading the
// same change across the 512 samples of one block brings the worst step to
// 0.0288, or **1.00x** natural. So every gain here is a pair: where it is, and
// where it is going, interpolated per sample. This is also why `stop()` does
// not stop — it asks for a gain of zero and the voice ends one block later.
//
// **The pan law had two right answers and neither was the obvious one.**
// Panning by `1-t` and `t` keeps the *sum* constant and the *power* is 3.01 dB
// down in the middle, so a sound sweeping across the screen dips as it passes
// the centre. The textbook fix is `cos`/`sin`, which holds power exactly
// constant — measured at 0.00e+00 dB of variation, because it is an identity
// rather than an approximation. But that is only true for two speakers heard
// apart. Summed into one — which is what a mono device does, and this
// machine's default playback device reports **one channel** — the two feeds
// are the same signal, so they add as amplitudes and equal-power panning is
// **+3.01 dB** in the middle instead. Each law is perfect in one world and
// 3 dB wrong in the other. The geometric mean of the two is 1.51 dB out in
// both, which is the best available for a game that does not know what it is
// being played on, so that is the default. All three are here, because a game
// that *does* know can have the exact one.
//
// **Linear interpolation, and the cheaper case is the common one.** A voice
// reads its source at a fractional step, which is how both "44.1 kHz file on a
// 48 kHz device" and "play this a fifth higher" are spelled. Catmull-Rom is
// the better interpolator and was measured rather than assumed: it costs
// 4.50 ns a sample against linear's 2.09, which is 23 voices against 50 at one
// per cent of a frame, and it **overshoots** — reading a full-scale square
// wave back at +1.20 dB, because four-point splines are not blends of their
// neighbours and can leave their range. Linear cannot; it is always between
// the two samples it sits between. What linear costs is a top-octave roll-off
// (-0.95 dB at 8 kHz) and an alias floor that rises from -62 dB at 1 kHz to
// -26 dB at 8 kHz. And the case that suffers most — a file whose rate is not
// the device's — is one `AudioDevice::load_wav()` converts away at load, after
// which the step is exactly 1.0, no interpolation happens at all, and the
// sample is a straight copy at 1.34 ns.
//
// **The cursor is a double, and that is not a free choice.** A voice's
// position is in source frames and advances by a fraction forever. Driven for
// one hour of a 1.3 s loop, a `float` cursor ends up **25,021 frames** from
// where it should be — because a float near 10 million can only step in whole
// frames, so it stops being able to advance at all. A double ends up 0.000165
// frames out, which is 3.4 nanoseconds. (An integer frame plus a fraction is
// exact, and is written down here in case a reason to want that ever appears.)
//
// **Voices sum, so headroom is real.** Eight full-scale sounds with unrelated
// frequencies peak at 7.49, not at 1.0 — peak grows with the number of voices
// while loudness grows with its square root. The mixer therefore clamps at the
// end and counts what it clamped, so `clipped_samples()` can say "turn
// something down" rather than leaving a game to wonder why loud passages
// buzz.
//
// How it connects: reads [Sound](sound.h) and [MusicStream](music.h), uses
// `math/vec.h` for positions, and is driven by
// [platform/AudioDevice](../platform/audio_device.h). It includes nothing from
// `platform/`, `gfx/` or `world/`, so a test builds one with no window, no
// device and no sound card.

#pragma once

#include "d1/math/vec.h"

#include <cstdint>
#include <vector>

namespace d1::audio {

class Sound;
class MusicStream;

// A handle to something that is playing. Zero is "no voice", and an id is
// never reused, so a handle to a sound that finished long ago is simply not
// found rather than quietly controlling whatever took its slot. At a thousand
// sounds a second, 64 bits runs out in 585 million years.
using VoiceId = uint64_t;

// Volume groups. Every voice belongs to one, every bus is scaled by Master,
// and that is the whole hierarchy — a tree of buses is what a mixing desk
// needs and a game does not. `Count` is the number of them, not one of them.
enum class Bus {
    Master,
    Music,
    Sfx,
    Ui,
    Count,
};

inline constexpr int bus_count = static_cast<int>(Bus::Count);

// How a mono voice is placed between the two speakers. See the note above for
// what each one costs and where.
enum class PanLaw {
    Linear,      // constant sum: correct summed to mono, -3.01 dB in the middle in stereo
    EqualPower,  // constant power: correct in stereo, +3.01 dB in the middle summed to mono
    Compromise,  // the geometric mean of the two: 1.51 dB out in both, and the default
};

// How a positional voice gets quieter with distance.
enum class Attenuation {
    None,     // position still pans it, but distance does nothing
    Inverse,  // halves every time the distance doubles, like the real thing
    Linear,   // a straight line to actual silence at max_distance
};

// Where the ears are. The engine's coordinate convention, the same one
// gfx/Camera uses: -Z is forward and +Y is up, so `right` is forward x up.
//
// A 2D game sets position from the camera, leaves forward and up alone, and
// puts its sources at z = 0 — the maths then reduces to panning by how far
// left or right of centre a thing is, which is what a 2D game wanted.
struct Listener {
    Vec3 position{ 0.0f, 0.0f, 0.0f };
    Vec3 forward{ 0.0f, 0.0f, -1.0f };
    Vec3 up{ 0.0f, 1.0f, 0.0f };

    // Only read when doppler is switched on, which it is not by default.
    Vec3 velocity{ 0.0f, 0.0f, 0.0f };
};

// Everything decided at the moment a sound starts. Designated initializers
// make the call sites read as prose:
//
//     device.play(explosion, { .volume = 0.8f, .positional = true,
//                              .position = blast_at });
struct PlayDesc {
    float volume = 1.0f;
    float pitch  = 1.0f;   // 2.0 is an octave up and twice as fast
    bool  loop   = false;
    Bus   bus    = Bus::Sfx;

    // Used when positional is false. -1 is hard left, +1 hard right. For a
    // stereo source this is a balance — it turns one side down rather than
    // moving the sound — because a stereo recording is already placed.
    float pan = 0.0f;

    // When true, pan and distance come from `position` against the listener
    // instead, and a stereo source is summed to mono first: a sound coming
    // from somewhere has one place to come from.
    bool        positional  = false;
    Vec3        position{ 0.0f, 0.0f, 0.0f };
    Vec3        velocity{ 0.0f, 0.0f, 0.0f };  // only read when doppler is on
    Attenuation attenuation = Attenuation::Inverse;

    // Closer than min_distance is full volume; past max_distance nothing
    // changes any further. Note what that means for Inverse: max_distance is
    // where attenuation *stops*, not where sound does — at the defaults a
    // voice 10 km away is still playing at -54 dB. Linear is the model that
    // reaches real silence.
    float min_distance = 1.0f;
    float max_distance = 500.0f;
    float rolloff      = 1.0f;  // higher is a faster fall-off
};

// What one frame of the mix cost, for a debug overlay to show. Cheap enough
// to keep always.
struct MixStats {
    int   active_voices  = 0;
    int   frames_mixed   = 0;
    float peak           = 0.0f;  // largest absolute sample before clamping
    int   clipped_samples = 0;    // how many had to be clamped
};

class Mixer {
public:
    // `sample_rate` is the device's, and everything played is stepped into it.
    // `max_voices` is a hard ceiling rather than a hint: a fixed budget is
    // what keeps a runaway game from making the audio thread allocate.
    explicit Mixer(int sample_rate, int max_voices = 64);

    int sample_rate() const { return sample_rate_; }
    int max_voices() const { return max_voices_; }

    // --------------------------------------------------------------- voices

    // Starts `sound` under the id the caller chose. Ids come from outside so
    // that AudioDevice can hand one back to the game before this mixer has
    // seen the command — see the queue note in audio_device.h. Returns false
    // if every voice is busy or the sound is empty; the id is then dead and
    // every call taking it will say so.
    //
    // **The sound must outlive the voice.** Only a pointer is kept.
    bool play(VoiceId id, const Sound& sound, const PlayDesc& desc);

    // Asks a voice to finish: its gain ramps to zero across the next block and
    // the voice is freed after it. That is 10.7 ms at a 512-frame block, and
    // it is the difference between a sound ending and a sound clicking.
    bool stop(VoiceId id);

    // Ends a voice now, click and all. For a teardown where nothing is going
    // to be heard again anyway.
    bool stop_now(VoiceId id);

    void stop_all();

    // Every voice playing this particular sound, so its memory can be freed.
    // Immediate, for the same reason: the samples are about to go away.
    int stop_sound(const Sound& sound);

    bool set_volume(VoiceId id, float volume);
    bool set_pitch(VoiceId id, float pitch);
    bool set_pan(VoiceId id, float pan);
    bool set_position(VoiceId id, Vec3 position);
    bool set_velocity(VoiceId id, Vec3 velocity);
    bool set_looping(VoiceId id, bool loop);
    bool set_paused(VoiceId id, bool paused);

    bool is_playing(VoiceId id) const;
    int  active_voices() const { return static_cast<int>(voices_.size()); }

    // The id in slot `index`, or 0 when there is nothing there. Voices are
    // swap-removed, so a slot holds a different voice from one block to the
    // next and this is not a stable identity — it exists so AudioDevice can
    // publish the whole live set for the game thread to read without waiting.
    VoiceId voice_id_at(int index) const;

    // How far through its source a voice is, in seconds. Negative when the id
    // is not playing, which is distinguishable from 0.0 at the very start.
    double playback_position(VoiceId id) const;

    // ----------------------------------------------------------------- buses

    void  set_bus_volume(Bus bus, float volume);
    float bus_volume(Bus bus) const;

    // --------------------------------------------------------------- the ears

    void            set_listener(const Listener& listener);
    const Listener& listener() const { return listener_; }

    void   set_pan_law(PanLaw law) { pan_law_ = law; }
    PanLaw pan_law() const { return pan_law_; }

    // Zero — the default — switches doppler off entirely. One is physical.
    // Anything between scales it, which a 2D game wants: at 3 m/s the real
    // shift is 15 cents, which is on the edge of being noticed at all.
    void  set_doppler_factor(float factor);
    float doppler_factor() const { return doppler_factor_; }

    // ---------------------------------------------------------------- music

    // Starts `stream` on the music bus, fading out whatever was playing and
    // fading this in over `fade_seconds`. A null stream fades to silence.
    // Passing the stream that is already playing does nothing rather than
    // restarting it.
    void set_music(MusicStream* stream, float fade_seconds = 1.5f);

    MusicStream* music() const { return music_[current_music_].stream; }
    bool         music_is_crossfading() const { return music_[1 - current_music_].stream != nullptr; }

    // Either of the two slots by index, for AudioDevice to publish so that
    // update() knows which streams still need pumping. Which slot is which
    // changes with every crossfade, so this is for pumping and for nothing
    // else — the two below are what a game or a test should ask.
    MusicStream* music_slot(int index) const;

    // The track that is coming in or already playing, 0..1.
    float music_gain() const;

    // The one on its way out, which is 0 unless a crossfade is running.
    float outgoing_music_gain() const;

    // ---------------------------------------------------------------- output

    // Sizes the internal scratch for blocks of up to `max_frames`, so that
    // render() never allocates. **Call this before the device starts**: the
    // first render() would otherwise allocate on the audio thread, which is
    // the other thing a callback must not do. render() still grows the
    // scratch if it is handed a bigger block than promised, because a wrong
    // allocation is better than a buffer overrun.
    void prepare(int max_frames);

    // Mixes `frames` frames of interleaved stereo into `out`, which must have
    // room for frames * 2 floats. Overwrites rather than adds.
    void render(float* out, int frames);

    const MixStats& stats() const { return stats_; }

    // Every clamped sample since this was last called, and reset. The counter
    // is cumulative so that a debug overlay polling once a frame cannot miss
    // clipping that happened in a block it did not look at.
    int take_clipped_samples();

private:
    struct Voice {
        VoiceId      id    = 0;
        const Sound* sound = nullptr;

        // Position in source frames. A double, for the reason in the note at
        // the top of this file.
        double cursor = 0.0;

        float volume = 1.0f;
        float pitch  = 1.0f;
        float pan    = 0.0f;
        bool  loop   = false;
        bool  paused = false;
        Bus   bus    = Bus::Sfx;

        bool        positional  = false;
        Vec3        position{};
        Vec3        velocity{};
        Attenuation attenuation  = Attenuation::Inverse;
        float       min_distance = 1.0f;
        float       max_distance = 500.0f;
        float       rolloff      = 1.0f;

        // Where the per-sample ramp currently is. Set equal to the target when
        // a voice starts, so an attack is not softened; interpolated toward it
        // on every later block, so a change is not a click.
        float gain_l = 0.0f;
        float gain_r = 0.0f;
        bool  fresh  = true;   // first block: jump to the target rather than ramp

        // Asked to finish. One more block at a falling gain, then gone.
        bool stopping = false;
    };

    struct MusicSlot {
        MusicStream* stream = nullptr;
        float        gain   = 0.0f;  // where the crossfade currently is, 0..1
        float        target = 0.0f;
        float        rate   = 0.0f;  // crossfade per frame, signed; 0 means jump

        // The gain actually applied to the last sample, which is the
        // crossfade times the bus volume. Kept separately so that a bus
        // volume change ramps rather than steps, exactly like a voice.
        float applied = 0.0f;
        bool  fresh   = false;  // jump to the target instead of ramping
    };

    Voice*       find(VoiceId id);
    const Voice* find(VoiceId id) const;
    void         remove_at(size_t index);

    // Returns true when the voice has finished and should be removed.
    bool render_voice(Voice& voice, float* out, int frames);
    void render_music(float* out, int frames);

    // The two gains a voice's samples are multiplied by this block, before
    // ramping. Public in spirit — the tests reach it through pan_gains() and
    // attenuation_for() below, which exist because a rule that cannot be
    // called cannot be checked.
    void target_gains(const Voice& voice, float& left, float& right) const;

    int    sample_rate_ = 48000;
    int    max_voices_  = 64;
    double inv_rate_    = 1.0 / 48000.0;

    std::vector<Voice> voices_;
    float              bus_volume_[bus_count] = { 1.0f, 1.0f, 1.0f, 1.0f };

    Listener listener_;
    PanLaw   pan_law_        = PanLaw::Compromise;
    float    doppler_factor_ = 0.0f;

    MusicSlot music_[2];
    int       current_music_ = 0;

    MixStats stats_;
    int      clipped_total_ = 0;

    // Scratch for one block of music, so render() allocates nothing. Grown on
    // the first call and never again — an allocation on the audio thread is
    // the other thing a callback must not do.
    std::vector<float> music_scratch_;
};

// ---------------------------------------------------------------------------
// The two rules that decide how a positional voice sounds, as functions rather
// than as lines buried in the mixing loop.
//
// They are here because of what step 17 learned twice: a rule that is not
// callable is a rule no test can disagree with. `Context::rect_of()` and
// `SpriteBatch::queued_sprites()` were both added for that reason, and both
// immediately caught something. These two are the same shape.
// ---------------------------------------------------------------------------

// The gain a source at `distance` gets under one of the models. Clamped to
// min/max first, so calling it outside that range is defined.
float attenuation_for(Attenuation model, float distance, float min_distance, float max_distance,
                      float rolloff);

// The left and right multipliers for a mono source at `pan` in -1..1, under
// one of the three laws. The two are never both zero and never exceed one.
void pan_gains(PanLaw law, float pan, float& left, float& right);

// Where a positional source sits between the speakers, from the listener's
// own axes: -1 is fully to the listener's left. A source at the listener's
// exact position has no direction and answers 0, which is the centre.
float pan_for_position(const Listener& listener, Vec3 source);

// The pitch multiplier doppler asks for, given how fast each end is moving.
// Returns 1.0 when `factor` is zero. Clamped so that a source moving faster
// than sound — which a game will do by accident — cannot produce a negative
// or infinite step.
float doppler_ratio(const Listener& listener, Vec3 source_position, Vec3 source_velocity,
                    float factor);

}  // namespace d1::audio
