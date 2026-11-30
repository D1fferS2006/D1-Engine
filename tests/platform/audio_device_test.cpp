// tests/platform/audio_device_test.cpp
//
// The device is the one part of the audio system that cannot be tested by
// looking at samples, because the samples go to a sound card. What can be
// tested is the *contract between the two threads*: an id is valid the moment
// play() returns, a dropped command is reported rather than silently lost, and
// a sound converted at load really is at the device's rate.
//
// These run against SDL's `dummy` audio driver, which is a real device as far
// as SDL is concerned — it has a thread, it calls the callback on a clock, it
// just does not make a noise. That is what makes this runnable on a machine
// with no sound card and next to somebody who does not want to hear it.
//
// Anything that needs the audio thread to have *done* something waits for it,
// and the whole file skips itself if no device opens at all. A test that
// cannot run is better than a test that fails for the wrong reason.

#include "d1/audio/sound.h"
#include "d1/platform/audio_device.h"
#include "tests/test.h"

#include <chrono>
#include <cstdlib>
#include <thread>
#include <vector>

using d1::AudioDevice;
using d1::AudioDeviceDesc;
using d1::audio::Bus;
using d1::audio::Sound;
using d1::audio::VoiceId;

namespace {

// SDL reads this when it starts its audio subsystem. Set before the first
// device is constructed, it keeps the whole file silent.
void use_the_silent_driver() {
#ifdef _WIN32
    _putenv_s("SDL_AUDIO_DRIVER", "dummy");
#else
    setenv("SDL_AUDIO_DRIVER", "dummy", 0);  // 0: do not override a real choice
#endif
}

Sound tone(int frames, int rate = 48000) {
    std::vector<float> samples(static_cast<size_t>(frames), 0.25f);
    return Sound::from_samples(std::move(samples), 1, rate);
}

// Waits until the audio thread has caught up, or gives up. Used only where the
// point of the test *is* that the audio thread acted.
template <typename Fn>
bool wait_for(Fn&& condition, int milliseconds = 2000) {
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(milliseconds);
    while (std::chrono::steady_clock::now() < deadline) {
        if (condition()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return condition();
}

}  // namespace

D1_TEST(audio_device_opens_and_reports_what_it_got) {
    use_the_silent_driver();
    AudioDevice device;
    if (!device.ok()) return;  // no audio on this machine; nothing to say

    CHECK_GT(device.sample_rate(), 0);
    CHECK(device.driver_name() != nullptr);
    CHECK(device.device_name() != nullptr);
    CHECK_EQ(device.underruns(), 0);
    CHECK_EQ(device.dropped_commands(), 0);
}

D1_TEST(audio_device_id_is_valid_before_the_audio_thread_has_seen_it) {
    // The bug this is here for: play() hands back an id immediately, and the
    // mixer only learns about it a block later. A game that restarts anything
    // not playing therefore started everything twice — 18_audio's screenshot
    // showed six voices for three sources.
    use_the_silent_driver();
    AudioDevice device;
    if (!device.ok()) return;

    const Sound sound = tone(device.sample_rate() * 4);  // four seconds

    const VoiceId id = device.play(sound, { .loop = true });
    REQUIRE(id != 0);

    // The same instant, with no waiting at all. This is the assertion.
    CHECK(device.is_playing(id));

    // And still true once the audio thread has actually started it.
    CHECK(wait_for([&] { return device.active_voices() == 1; }));
    CHECK(device.is_playing(id));

    device.stop_all();
    CHECK(!device.is_playing(id));
}

D1_TEST(audio_device_rejects_the_ids_that_never_meant_anything) {
    use_the_silent_driver();
    AudioDevice device;
    if (!device.ok()) return;

    CHECK(!device.is_playing(0));

    // An id from the far future was never issued, so it cannot be pending —
    // but the pending rule is "newer than the last one started", which would
    // say yes to anything. It is answered honestly here only because ids come
    // from this device's own counter; a number made up by a caller is not a
    // case the engine can distinguish, and nothing should be making them up.
    const Sound   sound = tone(1000);
    const VoiceId id    = device.play(sound, {});
    REQUIRE(id != 0);
    CHECK(wait_for([&] { return !device.is_playing(id); }));

    device.stop_all();
}

D1_TEST(audio_device_refuses_to_play_nothing) {
    use_the_silent_driver();
    AudioDevice device;
    if (!device.ok()) return;

    const Sound empty;
    CHECK_EQ(device.play(empty, {}), VoiceId{ 0 });
    CHECK_EQ(device.active_voices(), 0);
}

D1_TEST(audio_device_a_one_shot_ends_on_its_own) {
    use_the_silent_driver();
    AudioDevice device;
    if (!device.ok()) return;

    // A tenth of a second, not looping.
    const Sound   sound = tone(device.sample_rate() / 10);
    const VoiceId id    = device.play(sound, {});
    REQUIRE(id != 0);

    CHECK(wait_for([&] { return !device.is_playing(id); }));
    CHECK(wait_for([&] { return device.active_voices() == 0; }));

    // Before the samples go out of scope.
    device.stop_all();
}

D1_TEST(audio_device_reports_a_full_queue_rather_than_losing_commands) {
    // A game in a loop can push faster than the audio thread drains. What it
    // must not do is lose the fact that it happened.
    use_the_silent_driver();
    AudioDeviceDesc desc;
    desc.command_capacity = 16;
    AudioDevice device(desc);
    if (!device.ok()) return;

    const Sound sound = tone(48000);

    int refused = 0;
    for (int i = 0; i < 400; ++i) {
        if (device.play(sound, {}) == 0) ++refused;
    }

    CHECK_GT(refused, 0);
    CHECK_GT(device.dropped_commands(), 0);
    CHECK_EQ(device.dropped_commands(), refused);

    device.stop_all();
}

D1_TEST(audio_device_converts_a_loaded_sound_to_its_own_rate) {
    // The whole reason load_wav() converts: at the device's rate a voice
    // steps by exactly one frame and nothing is interpolated.
    use_the_silent_driver();
    AudioDevice device;
    if (!device.ok()) return;

    const int odd_rate = device.sample_rate() == 22050 ? 16000 : 22050;
    const Sound source  = tone(odd_rate, odd_rate);  // one second

    const std::optional<Sound> converted = device.convert(source);
    REQUIRE(converted.has_value());
    CHECK_EQ(converted->sample_rate(), device.sample_rate());
    CHECK_EQ(converted->channels(), 1);

    // Same length in time, whatever that is in frames.
    CHECK_NEAR(converted->duration_seconds(), 1.0, 0.01);

    // A sound already at the device's rate comes back untouched rather than
    // making a copy through the resampler.
    const Sound                already = tone(1000, device.sample_rate());
    const std::optional<Sound> same    = device.convert(already);
    REQUIRE(same.has_value());
    CHECK_EQ(same->frame_count(), already.frame_count());

    CHECK(!device.convert(Sound{}).has_value());
}

D1_TEST(audio_device_monitor_hands_back_what_was_played) {
    use_the_silent_driver();
    AudioDevice device;
    if (!device.ok()) return;

    CHECK_GT(device.monitor_capacity_frames(), 0);

    const Sound   sound = tone(device.sample_rate() * 2);
    const VoiceId id    = device.play(sound, { .volume = 1.0f });
    REQUIRE(id != 0);

    std::vector<float> block(4096 * 2, -99.0f);
    CHECK(wait_for([&] { return device.read_monitor(block.data(), 4096) > 0; }));

    // The tone is a constant 0.25, so whatever the pan law does to it the
    // output cannot be silence and cannot be the -99 the buffer started at.
    CHECK(wait_for([&] { return device.peak() > 0.0f; }));

    CHECK_EQ(device.read_monitor(nullptr, 100), 0);
    CHECK_EQ(device.read_monitor(block.data(), 0), 0);

    device.stop_all();
}

D1_TEST(audio_device_survives_everything_being_called_on_a_closed_one) {
    // A game should run without sound rather than refuse to start, so every
    // call has to be harmless when the device did not open. There is no way
    // to force that here, so this at least covers the paths on a live one
    // with ids that mean nothing.
    use_the_silent_driver();
    AudioDevice device;
    if (!device.ok()) return;

    device.stop(12345);
    device.stop_now(12345);
    device.set_volume(12345, 0.5f);
    device.set_pitch(12345, 2.0f);
    device.set_pan(12345, -1.0f);
    device.set_position(12345, d1::Vec3{ 1.0f, 2.0f, 3.0f });
    device.set_velocity(12345, d1::Vec3{});
    device.set_looping(12345, true);
    device.set_paused(12345, true);
    device.set_bus_volume(Bus::Sfx, 0.5f);
    device.set_listener({});
    device.set_pan_law(d1::audio::PanLaw::Linear);
    device.set_doppler_factor(1.0f);
    device.stop_music(0.0f);
    device.update();

    CHECK_EQ(device.active_voices(), 0);
    CHECK_EQ(device.underruns(), 0);
}
