#include "d1/audio/mixer.h"

#include "d1/audio/music.h"
#include "d1/audio/sound.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace d1::audio {
namespace {

constexpr float half_pi = std::numbers::pi_v<float> * 0.5f;

// Metres per second. Only used by doppler, and only when it is switched on.
constexpr float speed_of_sound = 343.0f;

// A pitch of zero would freeze a voice on one sample for ever, and a negative
// one would walk backwards off the front of the buffer. Sixteen octaves in
// either direction is far past anything musical and keeps the step finite.
constexpr float min_pitch = 1.0f / 64.0f;
constexpr float max_pitch = 64.0f;

float sanitise(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}

}  // namespace

// ---------------------------------------------------------------------------
// The four rules, as functions. See the note in mixer.h about why they are not
// lines inside the mixing loop.
// ---------------------------------------------------------------------------

float attenuation_for(Attenuation model, float distance, float min_distance, float max_distance,
                      float rolloff) {
    // A NaN position is silent rather than infectious. One NaN sample added
    // into the output buffer would otherwise stay there, and a NaN that
    // reaches a sound card is a sound nobody wants to hear twice.
    if (!std::isfinite(distance)) return 0.0f;

    min_distance = std::max(sanitise(min_distance, 1.0f), 1e-4f);
    max_distance = std::max(sanitise(max_distance, 1.0f), min_distance);
    rolloff      = std::max(sanitise(rolloff, 1.0f), 0.0f);

    const float d = std::clamp(distance, min_distance, max_distance);

    switch (model) {
        case Attenuation::None:
            return 1.0f;

        case Attenuation::Inverse:
            // Halves at every doubling of distance, which is what sound does.
            // Note that this never reaches zero: at the defaults a source
            // 10 km away is still at -54 dB. max_distance is where the
            // attenuation stops changing, not where the sound stops.
            return min_distance / (min_distance + rolloff * (d - min_distance));

        case Attenuation::Linear: {
            // A straight line to real silence, which Inverse cannot do.
            const float span = max_distance - min_distance;
            if (span <= 0.0f) return 1.0f;
            return std::clamp(1.0f - rolloff * (d - min_distance) / span, 0.0f, 1.0f);
        }
    }
    return 1.0f;
}

void pan_gains(PanLaw law, float pan, float& left, float& right) {
    pan = std::clamp(sanitise(pan, 0.0f), -1.0f, 1.0f);
    const float t = (pan + 1.0f) * 0.5f;

    // pi/2 rounded to a float is 4.37e-08 *larger* than the real thing, so
    // cos(1.0f * half_pi) is -4.37e-08 rather than zero — a gain that is
    // slightly negative, which is a channel played back with its phase
    // inverted. Inaudible at that size and wrong at any size, and it is one
    // rounding away from being worse: the compromise law takes a square root
    // of the product below, and a negative there is a NaN rather than a quiet
    // mistake. Clamping the two curves is what makes that unreachable instead
    // of unlikely.
    const float cosine = std::clamp(std::cos(t * half_pi), 0.0f, 1.0f);
    const float sine   = std::clamp(std::sin(t * half_pi), 0.0f, 1.0f);

    switch (law) {
        case PanLaw::Linear:
            left  = 1.0f - t;
            right = t;
            return;

        case PanLaw::EqualPower:
            left  = cosine;
            right = sine;
            return;

        case PanLaw::Compromise:
            // The geometric mean of the other two. Measured at 1.51 dB of
            // variation across the sweep in stereo and 1.51 dB summed to
            // mono, against 3.01/0.00 and 0.00/3.01 for the two it averages.
            left  = std::sqrt((1.0f - t) * cosine);
            right = std::sqrt(t * sine);
            return;
    }
    left  = 1.0f;
    right = 1.0f;
}

float pan_for_position(const Listener& listener, Vec3 source) {
    const Vec3  to  = source - listener.position;
    const float len = length(to);
    // Written as `!(len > x)` rather than `len <= x` so that a NaN — which
    // compares false against everything — takes this branch instead of
    // falling through into the division.
    if (!(len > 1e-6f)) return 0.0f;

    const Vec3  right_raw = cross(listener.forward, listener.up);
    const float right_len = length(right_raw);
    if (!(right_len > 1e-6f)) return 0.0f;  // forward and up parallel: no left or right exists

    const Vec3 dir   = to * (1.0f / len);
    const Vec3 right = right_raw * (1.0f / right_len);
    return std::clamp(dot(dir, right), -1.0f, 1.0f);
}

float doppler_ratio(const Listener& listener, Vec3 source_position, Vec3 source_velocity,
                    float factor) {
    if (!(factor > 0.0f)) return 1.0f;

    const Vec3  to  = source_position - listener.position;
    const float len = length(to);
    if (!(len > 1e-6f)) return 1.0f;

    const Vec3 dir = to * (1.0f / len);

    // dir points from the listener toward the source, so a positive component
    // of the source's velocity along it means moving away.
    const float away    = dot(source_velocity, dir) * factor;
    const float chasing = dot(listener.velocity, dir) * factor;

    float numerator   = speed_of_sound + chasing;
    float denominator = speed_of_sound + away;

    // A source moving away faster than sound makes the denominator zero or
    // negative, and a game will do that by accident the first time something
    // teleports. Clamping here is what stops a teleport becoming a negative
    // playback step that walks off the front of the buffer.
    if (!(denominator > 1.0f)) denominator = 1.0f;
    if (!(numerator > 0.0f)) numerator = 0.0f;

    return std::clamp(numerator / denominator, 0.25f, 4.0f);
}

// ---------------------------------------------------------------------------
// Mixer
// ---------------------------------------------------------------------------

Mixer::Mixer(int sample_rate, int max_voices)
    : sample_rate_(std::max(1, sample_rate)), max_voices_(std::max(1, max_voices)) {
    inv_rate_ = 1.0 / static_cast<double>(sample_rate_);
    voices_.reserve(static_cast<size_t>(max_voices_));
    for (float& v : bus_volume_) v = 1.0f;
}

Mixer::Voice* Mixer::find(VoiceId id) {
    if (id == 0) return nullptr;
    for (Voice& v : voices_)
        if (v.id == id) return &v;
    return nullptr;
}

const Mixer::Voice* Mixer::find(VoiceId id) const {
    if (id == 0) return nullptr;
    for (const Voice& v : voices_)
        if (v.id == id) return &v;
    return nullptr;
}

void Mixer::remove_at(size_t index) {
    // Swap-removal, like every other flat array in this engine. Voices carry
    // no meaningful order: they are summed, and addition does not care.
    voices_[index] = voices_.back();
    voices_.pop_back();
}

bool Mixer::play(VoiceId id, const Sound& sound, const PlayDesc& desc) {
    if (id == 0) return false;
    if (sound.empty() || sound.sample_rate() <= 0 || sound.channels() <= 0) return false;
    if (static_cast<int>(voices_.size()) >= max_voices_) return false;

    Voice v;
    v.id     = id;
    v.sound  = &sound;
    v.cursor = 0.0;

    v.volume = std::max(0.0f, sanitise(desc.volume, 1.0f));
    v.pitch  = std::clamp(sanitise(desc.pitch, 1.0f), min_pitch, max_pitch);
    v.pan    = std::clamp(sanitise(desc.pan, 0.0f), -1.0f, 1.0f);
    v.loop   = desc.loop;
    v.bus    = (desc.bus == Bus::Count) ? Bus::Sfx : desc.bus;

    v.positional   = desc.positional;
    v.position     = desc.position;
    v.velocity     = desc.velocity;
    v.attenuation  = desc.attenuation;
    v.min_distance = std::max(1e-4f, sanitise(desc.min_distance, 1.0f));
    v.max_distance = std::max(v.min_distance, sanitise(desc.max_distance, 500.0f));
    v.rolloff      = std::max(0.0f, sanitise(desc.rolloff, 1.0f));

    // A voice starts at its target gain rather than ramping up to it. The
    // ramp exists to stop a *change* clicking; ramping the start instead
    // would soften every attack, and an attack is most of what a game sound
    // effect is.
    v.fresh = true;

    voices_.push_back(v);
    return true;
}

bool Mixer::stop(VoiceId id) {
    Voice* v = find(id);
    if (!v) return false;
    v->stopping = true;
    return true;
}

bool Mixer::stop_now(VoiceId id) {
    for (size_t i = 0; i < voices_.size(); ++i) {
        if (voices_[i].id == id) {
            remove_at(i);
            return true;
        }
    }
    return false;
}

void Mixer::stop_all() { voices_.clear(); }

int Mixer::stop_sound(const Sound& sound) {
    int removed = 0;
    for (size_t i = 0; i < voices_.size();) {
        if (voices_[i].sound == &sound) {
            remove_at(i);
            ++removed;
        } else {
            ++i;
        }
    }
    return removed;
}

bool Mixer::set_volume(VoiceId id, float volume) {
    Voice* v = find(id);
    if (!v) return false;
    v->volume = std::max(0.0f, sanitise(volume, v->volume));
    return true;
}

bool Mixer::set_pitch(VoiceId id, float pitch) {
    Voice* v = find(id);
    if (!v) return false;
    v->pitch = std::clamp(sanitise(pitch, v->pitch), min_pitch, max_pitch);
    return true;
}

bool Mixer::set_pan(VoiceId id, float pan) {
    Voice* v = find(id);
    if (!v) return false;
    v->pan = std::clamp(sanitise(pan, v->pan), -1.0f, 1.0f);
    return true;
}

bool Mixer::set_position(VoiceId id, Vec3 position) {
    Voice* v = find(id);
    if (!v) return false;
    v->position = position;
    return true;
}

bool Mixer::set_velocity(VoiceId id, Vec3 velocity) {
    Voice* v = find(id);
    if (!v) return false;
    v->velocity = velocity;
    return true;
}

bool Mixer::set_looping(VoiceId id, bool loop) {
    Voice* v = find(id);
    if (!v) return false;
    v->loop = loop;
    return true;
}

bool Mixer::set_paused(VoiceId id, bool paused) {
    Voice* v = find(id);
    if (!v) return false;
    v->paused = paused;
    return true;
}

bool Mixer::is_playing(VoiceId id) const { return find(id) != nullptr; }

VoiceId Mixer::voice_id_at(int index) const {
    if (index < 0 || index >= static_cast<int>(voices_.size())) return 0;
    return voices_[static_cast<size_t>(index)].id;
}

MusicStream* Mixer::music_slot(int index) const {
    if (index < 0 || index > 1) return nullptr;
    return music_[index].stream;
}

float Mixer::music_gain() const { return music_[current_music_].gain; }

float Mixer::outgoing_music_gain() const {
    const MusicSlot& other = music_[1 - current_music_];
    return other.stream != nullptr ? other.gain : 0.0f;
}

double Mixer::playback_position(VoiceId id) const {
    const Voice* v = find(id);
    if (!v || !v->sound || v->sound->sample_rate() <= 0) return -1.0;
    return v->cursor / static_cast<double>(v->sound->sample_rate());
}

void Mixer::set_bus_volume(Bus bus, float volume) {
    if (bus == Bus::Count) return;
    bus_volume_[static_cast<int>(bus)] = std::max(0.0f, sanitise(volume, 1.0f));
}

float Mixer::bus_volume(Bus bus) const {
    if (bus == Bus::Count) return 0.0f;
    return bus_volume_[static_cast<int>(bus)];
}

void Mixer::set_listener(const Listener& listener) { listener_ = listener; }

void Mixer::prepare(int max_frames) {
    if (max_frames <= 0) return;
    music_scratch_.assign(static_cast<size_t>(max_frames) * 2, 0.0f);
}

void Mixer::set_doppler_factor(float factor) {
    doppler_factor_ = std::max(0.0f, sanitise(factor, 0.0f));
}

int Mixer::take_clipped_samples() {
    const int n    = clipped_total_;
    clipped_total_ = 0;
    return n;
}

void Mixer::target_gains(const Voice& voice, float& left, float& right) const {
    // The master bus scales every other bus. A voice that is *on* the master
    // bus must not therefore be scaled by it twice.
    float gain = voice.volume * bus_volume_[static_cast<int>(voice.bus)];
    if (voice.bus != Bus::Master) gain *= bus_volume_[static_cast<int>(Bus::Master)];

    float pan = voice.pan;

    if (voice.positional) {
        const float distance = length(voice.position - listener_.position);
        gain *= attenuation_for(voice.attenuation, distance, voice.min_distance,
                                voice.max_distance, voice.rolloff);
        pan = pan_for_position(listener_, voice.position);

        // Inside min_distance the pan collapses toward the centre. Without
        // this, a source passing through the listener's own position flips
        // from hard left to hard right between two frames, because direction
        // is all that panning looks at and direction reverses instantly there.
        pan *= std::clamp(distance / voice.min_distance, 0.0f, 1.0f);
    }

    const bool stereo_source = voice.sound != nullptr && voice.sound->channels() >= 2;

    if (stereo_source && !voice.positional) {
        // Balance rather than pan: a stereo recording is already placed, so
        // the useful control is "turn one side down", and it must not make
        // the sound quieter when it is left in the middle.
        left  = gain * std::min(1.0f, 1.0f - pan);
        right = gain * std::min(1.0f, 1.0f + pan);
    } else {
        float pl = 1.0f, pr = 1.0f;
        pan_gains(pan_law_, pan, pl, pr);
        left  = gain * pl;
        right = gain * pr;
    }
}

bool Mixer::render_voice(Voice& v, float* out, int frames) {
    const Sound&  sound  = *v.sound;
    const int64_t total  = sound.frame_count();
    const int     ch     = sound.channels();
    const float*  src    = sound.samples().data();

    float target_l = 0.0f, target_r = 0.0f;
    target_gains(v, target_l, target_r);

    // Stopping and pausing are the same thing to the ramp: go to zero. What
    // differs is what happens afterwards.
    if (v.stopping || v.paused) {
        target_l = 0.0f;
        target_r = 0.0f;
    }

    if (v.fresh) {
        v.gain_l = target_l;
        v.gain_r = target_r;
        v.fresh  = false;
    }

    // A paused voice that has already faded out holds its place and produces
    // nothing. It is still alive: resuming it carries on from here.
    if (v.paused && v.gain_l == 0.0f && v.gain_r == 0.0f) return false;

    const float inv_frames = 1.0f / static_cast<float>(frames);
    const float delta_l    = (target_l - v.gain_l) * inv_frames;
    const float delta_r    = (target_r - v.gain_r) * inv_frames;

    double step = static_cast<double>(sound.sample_rate()) * inv_rate_ * static_cast<double>(v.pitch);
    if (v.positional && doppler_factor_ > 0.0f) {
        step *= static_cast<double>(
            doppler_ratio(listener_, v.position, v.velocity, doppler_factor_));
    }
    if (!(step > 0.0) || !std::isfinite(step)) step = 1.0;

    float gain_l   = v.gain_l;
    float gain_r   = v.gain_r;
    bool  finished = false;

    for (int i = 0; i < frames; ++i) {
        if (v.cursor >= static_cast<double>(total)) {
            if (!v.loop) {
                finished = true;
                break;
            }
            v.cursor = std::fmod(v.cursor, static_cast<double>(total));
        }

        const auto  j = static_cast<int64_t>(v.cursor);
        const auto  t = static_cast<float>(v.cursor - static_cast<double>(j));
        // The frame after this one, which linear interpolation leans on. At
        // the very end it wraps for a looping voice — which is what makes the
        // seam between the last frame and the first one smooth — and is held
        // for one that is about to finish.
        const int64_t k = (j + 1 < total) ? j + 1 : (v.loop ? 0 : j);

        float l = 0.0f, r = 0.0f;
        if (ch == 1) {
            const float a = src[j];
            const float b = src[k];
            l = r = a + (b - a) * t;
        } else {
            const float al = src[j * ch];
            const float ar = src[j * ch + 1];
            const float bl = src[k * ch];
            const float br = src[k * ch + 1];
            l              = al + (bl - al) * t;
            r              = ar + (br - ar) * t;
        }

        // A sound coming from somewhere has one place to come from, so a
        // stereo source played positionally is summed first and then placed.
        if (v.positional && ch >= 2) {
            const float mono = (l + r) * 0.5f;
            l = mono;
            r = mono;
        }

        out[i * 2] += l * gain_l;
        out[i * 2 + 1] += r * gain_r;

        gain_l += delta_l;
        gain_r += delta_r;
        v.cursor += step;
    }

    v.gain_l = gain_l;
    v.gain_r = gain_r;

    // The ramp always completes within one block, so a voice asked to stop
    // has reached silence by here and can go.
    if (v.stopping) finished = true;
    return finished;
}

void Mixer::render_music(float* out, int frames) {
    const auto needed = static_cast<size_t>(frames) * 2;
    if (music_scratch_.size() < needed) music_scratch_.resize(needed);

    const float bus = bus_volume_[static_cast<int>(Bus::Music)] *
                      bus_volume_[static_cast<int>(Bus::Master)];

    for (MusicSlot& slot : music_) {
        if (slot.stream == nullptr) continue;

        slot.stream->read(music_scratch_.data(), frames);

        // Where the crossfade will have reached by the end of this block.
        float fade_end = slot.gain + slot.rate * static_cast<float>(frames);
        fade_end       = (slot.rate >= 0.0f) ? std::min(fade_end, slot.target)
                                             : std::max(fade_end, slot.target);

        const float end_gain = fade_end * bus;
        if (slot.fresh) {
            slot.applied = end_gain;
            slot.fresh   = false;
        }

        float       gain  = slot.applied;
        const float delta = (end_gain - gain) / static_cast<float>(frames);

        for (int i = 0; i < frames; ++i) {
            out[i * 2] += music_scratch_[static_cast<size_t>(i) * 2] * gain;
            out[i * 2 + 1] += music_scratch_[static_cast<size_t>(i) * 2 + 1] * gain;
            gain += delta;
        }

        slot.applied = end_gain;
        slot.gain    = fade_end;

        // A track that has faded out, or one that has simply run out, is let
        // go here rather than by whoever asked for the change — so that the
        // last block it is in is a block it was actually heard in.
        if (slot.target == 0.0f && slot.gain <= 0.0f) slot.stream = nullptr;
        else if (slot.stream->finished()) slot.stream = nullptr;
    }
}

void Mixer::set_music(MusicStream* stream, float fade_seconds) {
    if (music_[current_music_].stream == stream) return;

    const bool  instant    = !(fade_seconds > 0.0f);
    const float fade_frames =
        std::max(1.0f, sanitise(fade_seconds, 1.5f) * static_cast<float>(sample_rate_));

    MusicSlot& outgoing = music_[current_music_];
    outgoing.target     = 0.0f;
    outgoing.rate       = instant ? 0.0f : -1.0f / fade_frames;
    if (instant) {
        outgoing.gain    = 0.0f;
        outgoing.applied = 0.0f;
        outgoing.stream  = nullptr;
    }

    // The other slot is where the new track goes. If a crossfade was already
    // running, whatever was fading out in there is dropped — two slots hold
    // two tracks, and a third change inside the fade has nowhere to put one.
    current_music_      = 1 - current_music_;
    MusicSlot& incoming = music_[current_music_];
    incoming.stream     = stream;
    incoming.gain       = instant ? 1.0f : 0.0f;
    incoming.target     = 1.0f;
    incoming.rate       = instant ? 0.0f : 1.0f / fade_frames;
    incoming.applied    = 0.0f;
    incoming.fresh      = instant;
}

void Mixer::render(float* out, int frames) {
    if (out == nullptr || frames <= 0) return;

    std::fill(out, out + static_cast<size_t>(frames) * 2, 0.0f);
    stats_.frames_mixed = frames;

    render_music(out, frames);

    for (size_t i = 0; i < voices_.size();) {
        if (render_voice(voices_[i], out, frames)) remove_at(i);
        else ++i;
    }
    stats_.active_voices = static_cast<int>(voices_.size());

    // One pass over the finished block: measure it, and keep it inside the
    // range a device can represent. Eight full-scale voices peak at 7.49, so
    // this is not a theoretical case.
    float peak    = 0.0f;
    int   clipped = 0;
    const auto total = static_cast<size_t>(frames) * 2;
    for (size_t i = 0; i < total; ++i) {
        float s = out[i];
        // A single NaN reaching the device is a sound nobody wants to hear,
        // and it would survive every later multiply.
        if (!std::isfinite(s)) s = 0.0f;

        const float magnitude = std::abs(s);
        if (magnitude > peak) peak = magnitude;

        if (s > 1.0f) {
            s = 1.0f;
            ++clipped;
        } else if (s < -1.0f) {
            s = -1.0f;
            ++clipped;
        }
        out[i] = s;
    }

    stats_.peak            = peak;
    stats_.clipped_samples = clipped;
    clipped_total_ += clipped;
}

}  // namespace d1::audio
