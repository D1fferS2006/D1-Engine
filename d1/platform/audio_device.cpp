#include "d1/platform/audio_device.h"

#include "d1/audio/music.h"
#include "d1/audio/sound.h"
#include "d1/core/log.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstring>

namespace d1 {
namespace {

// Interleaved stereo float is what the mixer produces and what we hand SDL.
// SDL converts to whatever the hardware actually wants, including the mono
// downmix this machine's default device asks for.
constexpr int mix_channels   = 2;
constexpr int bytes_per_frame = static_cast<int>(sizeof(float)) * mix_channels;

}  // namespace

AudioDevice::AudioDevice(const AudioDeviceDesc& desc)
    : block_frames_(std::clamp(desc.block_frames, 32, 8192)),
      max_voices_(std::max(1, desc.max_voices)),
      mixer_(48000, std::max(1, desc.max_voices)),
      commands_(static_cast<size_t>(std::max(16, desc.command_capacity))),
      live_ids_(static_cast<size_t>(std::max(1, desc.max_voices))) {
    // InitSubSystem rather than Init, because Window may already have started
    // SDL and each subsystem is reference counted. Note the matching hazard:
    // Window's destructor calls SDL_Quit(), which shuts *everything* down, so
    // an AudioDevice has to be destroyed before the Window it shares a
    // program with. Declaring it after the window is enough — locals are
    // destroyed in reverse.
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        log_error("audio: SDL could not start the audio subsystem: {}", SDL_GetError());
        return;
    }

    // What the hardware would prefer. Matching it means SDL has no resampling
    // to do on the way out, which is free quality for one query.
    SDL_AudioSpec device_spec{};
    int           device_buffer_frames = 0;
    if (SDL_GetAudioDeviceFormat(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &device_spec,
                                 &device_buffer_frames)) {
        device_channels_    = device_spec.channels;
        device_sample_rate_ = device_spec.freq;
    }

    sample_rate_ = desc.sample_rate > 0 ? desc.sample_rate
                                        : (device_sample_rate_ > 0 ? device_sample_rate_ : 48000);

    // Rebuilt rather than constructed in the initialiser list, because the
    // rate it needs is only known once SDL has been asked. Nothing is playing
    // yet, so this is a plain assignment of a fresh object.
    mixer_ = audio::Mixer(sample_rate_, max_voices_);
    // Before the device is resumed, so the audio thread never allocates.
    mixer_.prepare(block_frames_);

    SDL_AudioSpec spec{};
    spec.format   = SDL_AUDIO_F32;
    spec.channels = mix_channels;
    spec.freq     = sample_rate_;

    stream_ =
        SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, audio_callback, this);
    if (stream_ == nullptr) {
        log_error("audio: could not open the default playback device: {}", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return;
    }

    block_.assign(static_cast<size_t>(block_frames_) * mix_channels, 0.0f);

    SDL_ResumeAudioStreamDevice(stream_);

    log_info("audio: {} via {} — mixing {} Hz stereo in {}-frame blocks ({:.1f} ms)", device_name(),
             driver_name(), sample_rate_, block_frames_,
             1000.0 * block_frames_ / static_cast<double>(sample_rate_));
    if (device_sample_rate_ > 0) {
        log_info("audio: the device itself wants {} Hz, {} channel{}", device_sample_rate_,
                 device_channels_, device_channels_ == 1 ? "" : "s");
    }
}

AudioDevice::~AudioDevice() {
    if (stream_ != nullptr) {
        // Guarantees the callback is not running, and will not start again,
        // before anything this object owns goes away.
        SDL_DestroyAudioStream(stream_);
        stream_ = nullptr;
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
    }
}

const char* AudioDevice::driver_name() const {
    const char* name = SDL_GetCurrentAudioDriver();
    return name != nullptr ? name : "no driver";
}

const char* AudioDevice::device_name() const {
    if (stream_ == nullptr) return "no device";
    const char* name = SDL_GetAudioDeviceName(SDL_GetAudioStreamDevice(stream_));
    return name != nullptr ? name : "default device";
}

// ---------------------------------------------------------------------------
// Loading
// ---------------------------------------------------------------------------

std::optional<audio::Sound> AudioDevice::convert(const audio::Sound& sound) const {
    if (sound.empty() || sound.sample_rate() <= 0) return std::nullopt;
    if (sound.sample_rate() == sample_rate_) return sound;

    SDL_AudioSpec src{};
    src.format   = SDL_AUDIO_F32;
    src.channels = sound.channels();
    src.freq     = sound.sample_rate();

    SDL_AudioSpec dst = src;
    dst.freq          = sample_rate_;

    Uint8* out_bytes = nullptr;
    int    out_len   = 0;
    const auto in_len =
        static_cast<int>(sound.samples().size() * sizeof(float));

    if (!SDL_ConvertAudioSamples(&src, reinterpret_cast<const Uint8*>(sound.samples().data()),
                                 in_len, &dst, &out_bytes, &out_len)) {
        log_warn("audio: SDL could not resample {} Hz to {} Hz ({}), falling back to ours",
                 sound.sample_rate(), sample_rate_, SDL_GetError());
        return sound.resampled_to(sample_rate_);
    }

    std::vector<float> samples(static_cast<size_t>(out_len) / sizeof(float));
    std::memcpy(samples.data(), out_bytes, samples.size() * sizeof(float));
    SDL_free(out_bytes);

    return audio::Sound::from_samples(std::move(samples), sound.channels(), sample_rate_);
}

std::optional<audio::Sound> AudioDevice::load_wav(const std::filesystem::path& path) {
    std::optional<audio::Sound> sound = audio::Sound::from_wav_file(path);
    if (!sound) return std::nullopt;
    if (!ok() || sound->sample_rate() == sample_rate_) return sound;
    return convert(*sound);
}

// ---------------------------------------------------------------------------
// The game thread
// ---------------------------------------------------------------------------

void AudioDevice::push(const Command& command) {
    if (stream_ == nullptr) return;
    if (commands_.write(&command, 1) != 1) dropped_.fetch_add(1, std::memory_order_relaxed);
}

audio::VoiceId AudioDevice::play(const audio::Sound& sound, const audio::PlayDesc& desc) {
    if (stream_ == nullptr || sound.empty()) return 0;

    // Only the consumer frees space, so a queue the producer just found room
    // in still has room a line later. Checking first means a dropped command
    // is reported as "no voice" rather than as a handle that controls nothing.
    if (commands_.full()) {
        dropped_.fetch_add(1, std::memory_order_relaxed);
        return 0;
    }

    const audio::VoiceId id = next_id_.fetch_add(1, std::memory_order_relaxed);

    Command command;
    command.kind  = Command::Kind::Play;
    command.id    = id;
    command.sound = &sound;
    command.desc  = desc;
    push(command);
    return id;
}

void AudioDevice::stop(audio::VoiceId id) {
    Command command;
    command.kind = Command::Kind::Stop;
    command.id   = id;
    push(command);
}

void AudioDevice::stop_now(audio::VoiceId id) {
    Command command;
    command.kind = Command::Kind::StopNow;
    command.id   = id;
    push(command);
}

void AudioDevice::set_volume(audio::VoiceId id, float volume) {
    Command command;
    command.kind  = Command::Kind::SetVolume;
    command.id    = id;
    command.value = volume;
    push(command);
}

void AudioDevice::set_pitch(audio::VoiceId id, float pitch) {
    Command command;
    command.kind  = Command::Kind::SetPitch;
    command.id    = id;
    command.value = pitch;
    push(command);
}

void AudioDevice::set_pan(audio::VoiceId id, float pan) {
    Command command;
    command.kind  = Command::Kind::SetPan;
    command.id    = id;
    command.value = pan;
    push(command);
}

void AudioDevice::set_position(audio::VoiceId id, Vec3 position) {
    Command command;
    command.kind = Command::Kind::SetPosition;
    command.id   = id;
    command.vec  = position;
    push(command);
}

void AudioDevice::set_velocity(audio::VoiceId id, Vec3 velocity) {
    Command command;
    command.kind = Command::Kind::SetVelocity;
    command.id   = id;
    command.vec  = velocity;
    push(command);
}

void AudioDevice::set_looping(audio::VoiceId id, bool loop) {
    Command command;
    command.kind = Command::Kind::SetLooping;
    command.id   = id;
    command.flag = loop;
    push(command);
}

void AudioDevice::set_paused(audio::VoiceId id, bool paused_state) {
    Command command;
    command.kind = Command::Kind::SetPaused;
    command.id   = id;
    command.flag = paused_state;
    push(command);
}

void AudioDevice::set_bus_volume(audio::Bus bus, float volume) {
    Command command;
    command.kind  = Command::Kind::SetBusVolume;
    command.bus   = bus;
    command.value = volume;
    push(command);
}

void AudioDevice::set_listener(const audio::Listener& listener) {
    Command command;
    command.kind     = Command::Kind::SetListener;
    command.listener = listener;
    push(command);
}

void AudioDevice::set_pan_law(audio::PanLaw law) {
    Command command;
    command.kind  = Command::Kind::SetPanLaw;
    command.value = static_cast<float>(static_cast<int>(law));
    push(command);
}

void AudioDevice::set_doppler_factor(float factor) {
    Command command;
    command.kind  = Command::Kind::SetDopplerFactor;
    command.value = factor;
    push(command);
}

void AudioDevice::play_music(audio::MusicStream& stream, float fade_seconds) {
    if (stream_ == nullptr) return;

    // Fill the ring before the mixer is told about it, or the first block of
    // the new track is silence — which on a crossfade is a dip rather than a
    // fade.
    stream.pump();
    pending_music_ = &stream;

    Command command;
    command.kind  = Command::Kind::SetMusic;
    command.music = &stream;
    command.value = fade_seconds;
    push(command);
}

void AudioDevice::stop_music(float fade_seconds) {
    pending_music_ = nullptr;

    Command command;
    command.kind  = Command::Kind::SetMusic;
    command.music = nullptr;
    command.value = fade_seconds;
    push(command);
}

void AudioDevice::stop_sound(const audio::Sound& sound) {
    if (stream_ == nullptr) return;

    // The lock, deliberately, and only here. What follows this call is a game
    // freeing those samples, so the audio thread has to be finished with them
    // by the time this returns — which a queued command cannot promise.
    SDL_LockAudioStream(stream_);

    // While the lock is held the audio thread is not running, so the game
    // thread is temporarily the queue's only consumer. Draining it here
    // matters: a Play command still in flight would otherwise start a voice on
    // the sound we are in the middle of removing.
    Command command;
    while (commands_.read(&command, 1) == 1) apply(command);

    mixer_.stop_sound(sound);
    publish();
    SDL_UnlockAudioStream(stream_);
}

void AudioDevice::stop_all() {
    if (stream_ == nullptr) return;
    SDL_LockAudioStream(stream_);

    Command command;
    while (commands_.read(&command, 1) == 1) apply(command);

    mixer_.stop_all();
    publish();
    SDL_UnlockAudioStream(stream_);
}

void AudioDevice::update() {
    if (stream_ == nullptr) return;

    // At most three: the two the mixer can hold during a crossfade, and one
    // just asked for whose command may not have been drained yet.
    audio::MusicStream* streams[3] = {
        published_music_[0].load(std::memory_order_acquire),
        published_music_[1].load(std::memory_order_acquire),
        pending_music_,
    };

    for (int i = 0; i < 3; ++i) {
        if (streams[i] == nullptr) continue;
        bool already_done = false;
        for (int j = 0; j < i; ++j)
            if (streams[j] == streams[i]) already_done = true;
        if (!already_done) streams[i]->pump();
    }
}

int AudioDevice::read_monitor(float* out, int frames) {
    if (out == nullptr || frames <= 0) return 0;

    // Take everything the audio thread has produced since the last call, and
    // keep only the newest end of it. A waveform that is half a second behind
    // is worse than one that skipped, and only this thread touches the read
    // counter, so draining is the consumer's way of making room.
    monitor_scratch_.resize(monitor_.capacity());
    const size_t got = monitor_.read(monitor_scratch_.data(), monitor_scratch_.size());
    if (got == 0) return 0;

    const size_t wanted = static_cast<size_t>(frames) * mix_channels;
    const size_t keep   = std::min(wanted, got);
    std::memcpy(out, monitor_scratch_.data() + (got - keep), keep * sizeof(float));
    return static_cast<int>(keep / mix_channels);
}

bool AudioDevice::is_playing(audio::VoiceId id) const {
    if (id == 0) return false;

    // Handed out but not yet seen by the audio thread. Ids come from one
    // counter in issue order, so anything above the last one applied is still
    // in the queue.
    if (id > last_started_id_.load(std::memory_order_acquire)) return true;

    for (const std::atomic<uint64_t>& slot : live_ids_) {
        if (slot.load(std::memory_order_acquire) == id) return true;
    }
    return false;
}

void AudioDevice::pause() {
    if (stream_ != nullptr) SDL_PauseAudioStreamDevice(stream_);
}

void AudioDevice::resume() {
    if (stream_ != nullptr) SDL_ResumeAudioStreamDevice(stream_);
}

bool AudioDevice::paused() const {
    return stream_ != nullptr && SDL_AudioStreamDevicePaused(stream_);
}

// ---------------------------------------------------------------------------
// The audio thread
// ---------------------------------------------------------------------------

void AudioDevice::audio_callback(void* userdata, SDL_AudioStream* stream, int additional_amount,
                                 int /*total_amount*/) {
    static_cast<AudioDevice*>(userdata)->fill(stream, additional_amount);
}

void AudioDevice::apply(const Command& command) {
    using Kind = Command::Kind;
    switch (command.kind) {
        case Kind::Play:
            if (command.sound != nullptr) mixer_.play(command.id, *command.sound, command.desc);
            // Published whether or not the voice started: a play refused for
            // want of a free voice is finished, not pending, and leaving this
            // behind would make is_playing() true for it for ever.
            last_started_id_.store(command.id, std::memory_order_release);
            break;
        case Kind::Stop: mixer_.stop(command.id); break;
        case Kind::StopNow: mixer_.stop_now(command.id); break;
        case Kind::SetVolume: mixer_.set_volume(command.id, command.value); break;
        case Kind::SetPitch: mixer_.set_pitch(command.id, command.value); break;
        case Kind::SetPan: mixer_.set_pan(command.id, command.value); break;
        case Kind::SetPosition: mixer_.set_position(command.id, command.vec); break;
        case Kind::SetVelocity: mixer_.set_velocity(command.id, command.vec); break;
        case Kind::SetLooping: mixer_.set_looping(command.id, command.flag); break;
        case Kind::SetPaused: mixer_.set_paused(command.id, command.flag); break;
        case Kind::SetBusVolume: mixer_.set_bus_volume(command.bus, command.value); break;
        case Kind::SetListener: mixer_.set_listener(command.listener); break;
        case Kind::SetPanLaw:
            mixer_.set_pan_law(static_cast<audio::PanLaw>(static_cast<int>(command.value)));
            break;
        case Kind::SetDopplerFactor: mixer_.set_doppler_factor(command.value); break;
        case Kind::SetMusic: mixer_.set_music(command.music, command.value); break;
    }
}

void AudioDevice::fill(SDL_AudioStream* stream, int additional_bytes) {
    if (additional_bytes <= 0) return;

    // Everything the game asked for since the last block, in one go and at
    // the top, so that a block is mixed from one consistent state rather than
    // changing halfway through.
    Command command;
    while (commands_.read(&command, 1) == 1) apply(command);

    int remaining = additional_bytes / bytes_per_frame;
    while (remaining > 0) {
        const int frames = std::min(remaining, block_frames_);
        mixer_.render(block_.data(), frames);

        // Keep a copy for anything that wants to draw the output. Whatever
        // does not fit is simply dropped: making room would mean moving the
        // read counter, and that counter belongs to the other thread. Since
        // read_monitor() empties the whole ring every time it is called, a
        // full one means nobody is looking, and it clears the moment somebody
        // does.
        monitor_.write(block_.data(), static_cast<size_t>(frames) * mix_channels);

        if (!SDL_PutAudioStreamData(stream, block_.data(),
                                    frames * bytes_per_frame)) {
            underruns_.fetch_add(1, std::memory_order_relaxed);
            break;
        }
        remaining -= frames;
    }

    publish();
}

void AudioDevice::publish() {
    const int active = mixer_.active_voices();

    for (int i = 0; i < max_voices_; ++i) {
        const audio::VoiceId id = i < active ? mixer_.voice_id_at(i) : 0;
        live_ids_[static_cast<size_t>(i)].store(id, std::memory_order_release);
    }

    active_voices_.store(active, std::memory_order_release);
    peak_.store(mixer_.stats().peak, std::memory_order_release);
    clipped_.fetch_add(mixer_.take_clipped_samples(), std::memory_order_acq_rel);

    published_music_[0].store(mixer_.music_slot(0), std::memory_order_release);
    published_music_[1].store(mixer_.music_slot(1), std::memory_order_release);
}

}  // namespace d1
