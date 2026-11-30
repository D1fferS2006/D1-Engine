// tests/audio/mixer_test.cpp
//
// The mixer is the one part of the audio system with no threads in it, which
// is the whole reason it is a separate object: render() can be called on a
// buffer and every number that came out can be looked at. So these tests look
// at samples rather than at counts — step 15b's lesson, and step 17's, applied
// before either could bite again.
//
// Several of them assert numbers that were *measured* in the scratchpad before
// any of this was written, rather than numbers read back off the
// implementation:
//
//   - the pan laws are checked against the power identities that decided them
//     (3.01 dB, 0.00 dB, 1.51 dB), in both the stereo and the summed-to-mono
//     case, because each law is right in one and wrong in the other;
//   - the gain ramp is checked against the click it exists to prevent — a
//     stop with no ramp steps by a full scale, and with one it steps by 1/N;
//   - the cursor is checked against a closed form after millions of frames,
//     which is where the float version was 25,021 frames adrift.

#include "d1/audio/mixer.h"
#include "d1/audio/sound.h"
#include "tests/test.h"

#include <cmath>
#include <limits>
#include <vector>

using d1::Vec3;
using d1::audio::attenuation_for;
using d1::audio::Attenuation;
using d1::audio::Bus;
using d1::audio::Listener;
using d1::audio::Mixer;
using d1::audio::pan_for_position;
using d1::audio::pan_gains;
using d1::audio::PanLaw;
using d1::audio::PlayDesc;
using d1::audio::Sound;
using d1::audio::doppler_ratio;
using d1::audio::VoiceId;

namespace {

// Every sample the same value, so what comes out of the mixer is the gain and
// nothing else. Most of the tests below want exactly that.
Sound constant_sound(float value, int64_t frames, int channels = 1, int rate = 48000) {
    std::vector<float> samples(static_cast<size_t>(frames * channels), value);
    return Sound::from_samples(std::move(samples), channels, rate);
}

// A ramp from 0 to 1 across the sound, for checking where a cursor has got to
// by looking at the sample it produced.
Sound ramp_sound(int64_t frames, int rate = 48000) {
    std::vector<float> samples(static_cast<size_t>(frames));
    for (int64_t i = 0; i < frames; ++i)
        samples[static_cast<size_t>(i)] = static_cast<float>(i) / static_cast<float>(frames);
    return Sound::from_samples(std::move(samples), 1, rate);
}

float max_step(const std::vector<float>& block, int channel) {
    float worst = 0.0f;
    for (size_t i = 2; i < block.size(); i += 2)
        worst = std::max(worst, std::abs(block[i + static_cast<size_t>(channel)] -
                                         block[i - 2 + static_cast<size_t>(channel)]));
    return worst;
}

}  // namespace

// ---------------------------------------------------------------------------
// Distance
// ---------------------------------------------------------------------------

D1_TEST(attenuation_inverse_halves_at_every_doubling) {
    // The defining property of the model, and the reason it is the default:
    // it is what sound actually does.
    for (float d = 1.0f; d < 100.0f; d *= 2.0f) {
        const float near_gain = attenuation_for(Attenuation::Inverse, d, 1.0f, 1000.0f, 1.0f);
        const float far_gain = attenuation_for(Attenuation::Inverse, d * 2.0f, 1.0f, 1000.0f, 1.0f);
        CHECK_NEAR(far_gain / near_gain, 0.5, 0.02);
    }
}

D1_TEST(attenuation_is_full_inside_min_distance) {
    for (float d : { 0.0f, 0.1f, 0.5f, 1.0f }) {
        CHECK_NEAR(attenuation_for(Attenuation::Inverse, d, 1.0f, 100.0f, 1.0f), 1.0, 1e-6);
        CHECK_NEAR(attenuation_for(Attenuation::Linear, d, 1.0f, 100.0f, 1.0f), 1.0, 1e-6);
    }
}

D1_TEST(attenuation_inverse_never_reaches_silence) {
    // The trap worth knowing about: max_distance is where the attenuation
    // stops getting worse, not where the sound stops. A game that wants real
    // silence at a range has to use Linear.
    const float at_max = attenuation_for(Attenuation::Inverse, 100.0f, 1.0f, 100.0f, 1.0f);
    const float far    = attenuation_for(Attenuation::Inverse, 100000.0f, 1.0f, 100.0f, 1.0f);
    CHECK_GT(at_max, 0.0f);
    CHECK_NEAR(far, at_max, 1e-9);
    CHECK_NEAR(at_max, 1.0 / 100.0, 1e-6);

    CHECK_NEAR(attenuation_for(Attenuation::Linear, 100.0f, 1.0f, 100.0f, 1.0f), 0.0, 1e-6);
    CHECK_NEAR(attenuation_for(Attenuation::Linear, 1e9f, 1.0f, 100.0f, 1.0f), 0.0, 1e-6);
}

D1_TEST(attenuation_none_ignores_distance_entirely) {
    CHECK_NEAR(attenuation_for(Attenuation::None, 0.0f, 1.0f, 10.0f, 1.0f), 1.0, 1e-9);
    CHECK_NEAR(attenuation_for(Attenuation::None, 1e6f, 1.0f, 10.0f, 1.0f), 1.0, 1e-9);
}

D1_TEST(attenuation_rolloff_steepens_the_fall) {
    const float gentle = attenuation_for(Attenuation::Inverse, 10.0f, 1.0f, 1000.0f, 0.5f);
    const float normal = attenuation_for(Attenuation::Inverse, 10.0f, 1.0f, 1000.0f, 1.0f);
    const float steep  = attenuation_for(Attenuation::Inverse, 10.0f, 1.0f, 1000.0f, 4.0f);
    CHECK_GT(gentle, normal);
    CHECK_GT(normal, steep);

    // A rolloff of zero is "distance does nothing", which has to be reachable
    // without switching model.
    CHECK_NEAR(attenuation_for(Attenuation::Inverse, 500.0f, 1.0f, 1000.0f, 0.0f), 1.0, 1e-6);
}

D1_TEST(attenuation_survives_nonsense_input) {
    // A NaN position is one bad frame of game logic away, and a NaN that
    // reaches the output buffer stays there — every later multiply preserves
    // it. Silence is the only safe answer.
    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK_NEAR(attenuation_for(Attenuation::Inverse, nan, 1.0f, 100.0f, 1.0f), 0.0, 1e-9);
    CHECK_NEAR(attenuation_for(Attenuation::Linear, nan, 1.0f, 100.0f, 1.0f), 0.0, 1e-9);

    // An infinite distance is finite arithmetic and must not produce a NaN.
    const float inf = std::numeric_limits<float>::infinity();
    const float g   = attenuation_for(Attenuation::Inverse, inf, 1.0f, 100.0f, 1.0f);
    CHECK(std::isfinite(g));

    // min beyond max, a zero min, a negative rolloff: all reachable from a
    // config file, none allowed to divide by zero.
    CHECK(std::isfinite(attenuation_for(Attenuation::Inverse, 5.0f, 100.0f, 1.0f, 1.0f)));
    CHECK(std::isfinite(attenuation_for(Attenuation::Inverse, 5.0f, 0.0f, 100.0f, 1.0f)));
    CHECK(std::isfinite(attenuation_for(Attenuation::Linear, 5.0f, 1.0f, 1.0f, 1.0f)));
    CHECK(std::isfinite(attenuation_for(Attenuation::Inverse, 5.0f, 1.0f, 100.0f, -3.0f)));
}

// ---------------------------------------------------------------------------
// The pan laws, against the measurements that chose them
// ---------------------------------------------------------------------------

D1_TEST(pan_laws_hit_the_ends_exactly) {
    for (PanLaw law : { PanLaw::Linear, PanLaw::EqualPower, PanLaw::Compromise }) {
        float l = -1.0f, r = -1.0f;
        pan_gains(law, -1.0f, l, r);
        CHECK_NEAR(l, 1.0, 1e-5);
        CHECK_NEAR(r, 0.0, 1e-5);

        pan_gains(law, 1.0f, l, r);
        CHECK_NEAR(l, 0.0, 1e-5);
        CHECK_NEAR(r, 1.0, 1e-5);
    }
}

D1_TEST(pan_law_linear_holds_the_sum_and_loses_3dB_of_power) {
    // Measured before the code existed: linear panning is exactly right when
    // the two channels are summed into one speaker, and 3.01 dB down in the
    // middle when they are heard apart.
    double worst_power = 1e9;
    for (int k = -100; k <= 100; ++k) {
        float l = 0.0f, r = 0.0f;
        pan_gains(PanLaw::Linear, k / 100.0f, l, r);
        CHECK_NEAR(static_cast<double>(l) + r, 1.0, 1e-5);  // the sum is constant
        worst_power = std::min(worst_power, static_cast<double>(l) * l + static_cast<double>(r) * r);
    }
    CHECK_NEAR(10.0 * std::log10(worst_power), -3.01, 0.01);
}

D1_TEST(pan_law_equal_power_holds_the_power_and_gains_3dB_in_mono) {
    double worst_power = 1e9, best_power = -1e9;
    double worst_sum = 1e9, best_sum = -1e9;
    for (int k = -100; k <= 100; ++k) {
        float l = 0.0f, r = 0.0f;
        pan_gains(PanLaw::EqualPower, k / 100.0f, l, r);

        const double power = static_cast<double>(l) * l + static_cast<double>(r) * r;
        worst_power        = std::min(worst_power, power);
        best_power         = std::max(best_power, power);

        const double summed = (static_cast<double>(l) + r) * (static_cast<double>(l) + r);
        worst_sum           = std::min(worst_sum, summed);
        best_sum            = std::max(best_sum, summed);
    }
    // Exactly flat in stereo — it is cos^2 + sin^2, an identity rather than
    // an approximation.
    CHECK_NEAR(10.0 * std::log10(best_power / worst_power), 0.0, 1e-4);
    // And 3.01 dB *up* in the middle once the two are summed, which is what
    // this machine's one-channel default device does.
    CHECK_NEAR(10.0 * std::log10(best_sum / worst_sum), 3.01, 0.01);
}

D1_TEST(pan_law_compromise_is_1_51_dB_out_in_both_worlds) {
    // The reason it is the default: neither playback situation is right, and
    // neither is more than half as wrong as the alternative laws are in the
    // one they lose.
    double worst_power = 1e9, best_power = -1e9;
    double worst_sum = 1e9, best_sum = -1e9;
    for (int k = -100; k <= 100; ++k) {
        float l = 0.0f, r = 0.0f;
        pan_gains(PanLaw::Compromise, k / 100.0f, l, r);

        const double power = static_cast<double>(l) * l + static_cast<double>(r) * r;
        worst_power        = std::min(worst_power, power);
        best_power         = std::max(best_power, power);

        const double summed = (static_cast<double>(l) + r) * (static_cast<double>(l) + r);
        worst_sum           = std::min(worst_sum, summed);
        best_sum            = std::max(best_sum, summed);
    }
    CHECK_NEAR(10.0 * std::log10(best_power / worst_power), 1.51, 0.02);
    CHECK_NEAR(10.0 * std::log10(best_sum / worst_sum), 1.51, 0.02);
}

D1_TEST(pan_gains_stay_in_range_and_are_never_both_zero) {
    for (PanLaw law : { PanLaw::Linear, PanLaw::EqualPower, PanLaw::Compromise }) {
        for (int k = -120; k <= 120; ++k) {  // deliberately past the ends
            float l = 0.0f, r = 0.0f;
            pan_gains(law, k / 100.0f, l, r);
            CHECK(l >= 0.0f && l <= 1.0f);
            CHECK(r >= 0.0f && r <= 1.0f);
            CHECK_GT(l + r, 0.5f);
        }
    }

    // A NaN pan centres rather than silencing.
    float l = 0.0f, r = 0.0f;
    pan_gains(PanLaw::Compromise, std::numeric_limits<float>::quiet_NaN(), l, r);
    CHECK_NEAR(l, r, 1e-6);
    CHECK_GT(l, 0.0f);
}

// ---------------------------------------------------------------------------
// Placing a sound in the world
// ---------------------------------------------------------------------------

D1_TEST(pan_for_position_uses_the_listener_own_axes) {
    Listener listener;  // at the origin, facing -Z, +Y up

    CHECK_NEAR(pan_for_position(listener, Vec3{ 10.0f, 0.0f, 0.0f }), 1.0, 1e-5);
    CHECK_NEAR(pan_for_position(listener, Vec3{ -10.0f, 0.0f, 0.0f }), -1.0, 1e-5);
    CHECK_NEAR(pan_for_position(listener, Vec3{ 0.0f, 0.0f, -10.0f }), 0.0, 1e-5);  // ahead
    CHECK_NEAR(pan_for_position(listener, Vec3{ 0.0f, 0.0f, 10.0f }), 0.0, 1e-5);   // behind
    CHECK_NEAR(pan_for_position(listener, Vec3{ 0.0f, 10.0f, 0.0f }), 0.0, 1e-5);   // above

    // Distance does not change which side it is on: a sound to the right is
    // to the right whether it is one metre or a thousand away.
    CHECK_NEAR(pan_for_position(listener, Vec3{ 0.001f, 0.0f, 0.0f }), 1.0, 1e-5);
    CHECK_NEAR(pan_for_position(listener, Vec3{ 10000.0f, 0.0f, 0.0f }), 1.0, 1e-5);

    // Turning the listener moves the world, not the source.
    listener.forward = Vec3{ 1.0f, 0.0f, 0.0f };
    CHECK_NEAR(pan_for_position(listener, Vec3{ 10.0f, 0.0f, 0.0f }), 0.0, 1e-5);
    CHECK_NEAR(pan_for_position(listener, Vec3{ 0.0f, 0.0f, 10.0f }), 1.0, 1e-5);
}

D1_TEST(pan_for_position_is_centred_where_there_is_no_direction) {
    Listener listener;
    listener.position = Vec3{ 3.0f, 4.0f, 5.0f };

    // A source at the listener's exact position has no direction at all.
    CHECK_NEAR(pan_for_position(listener, listener.position), 0.0, 1e-9);

    // forward parallel to up: there is no left or right to speak of, and the
    // cross product that would define one is zero.
    listener.forward = Vec3{ 0.0f, 1.0f, 0.0f };
    listener.up      = Vec3{ 0.0f, 1.0f, 0.0f };
    CHECK_NEAR(pan_for_position(listener, Vec3{ 100.0f, 0.0f, 0.0f }), 0.0, 1e-9);

    const float nan = std::numeric_limits<float>::quiet_NaN();
    Listener    sane;
    CHECK_NEAR(pan_for_position(sane, Vec3{ nan, nan, nan }), 0.0, 1e-9);
}

D1_TEST(doppler_is_off_unless_it_is_asked_for) {
    Listener listener;
    CHECK_NEAR(doppler_ratio(listener, Vec3{ 0.0f, 0.0f, -10.0f }, Vec3{ 0.0f, 0.0f, -300.0f }, 0.0f),
               1.0, 1e-9);
}

D1_TEST(doppler_raises_an_approaching_source_and_lowers_a_receding_one) {
    Listener listener;
    const Vec3 source{ 0.0f, 0.0f, -10.0f };  // ten metres ahead

    // Moving toward the listener is +Z from there.
    const float approaching = doppler_ratio(listener, source, Vec3{ 0.0f, 0.0f, 30.0f }, 1.0f);
    const float receding    = doppler_ratio(listener, source, Vec3{ 0.0f, 0.0f, -30.0f }, 1.0f);
    CHECK_GT(approaching, 1.0f);
    CHECK_LT(receding, 1.0f);

    // Against the physics: 343 / (343 - 30) for a source closing at 30 m/s.
    CHECK_NEAR(approaching, 343.0 / (343.0 - 30.0), 1e-4);
    CHECK_NEAR(receding, 343.0 / (343.0 + 30.0), 1e-4);

    // Sideways motion changes nothing, because only the component along the
    // line between the two ends matters.
    CHECK_NEAR(doppler_ratio(listener, source, Vec3{ 300.0f, 0.0f, 0.0f }, 1.0f), 1.0, 1e-5);
}

D1_TEST(doppler_scales_with_the_factor_and_matches_the_measured_cents) {
    Listener   listener;
    const Vec3 source{ 0.0f, 0.0f, -10.0f };

    // The number the proof produced: 3 m/s is 15.2 cents, which is on the
    // edge of being noticed at all. That is why the default factor is zero.
    const float ratio = doppler_ratio(listener, source, Vec3{ 0.0f, 0.0f, 3.0f }, 1.0f);
    CHECK_NEAR(1200.0 * std::log2(static_cast<double>(ratio)), 15.2, 0.2);

    // Half the factor is less than half the cents, but monotonic, which is
    // all a dial has to be.
    const float half = doppler_ratio(listener, source, Vec3{ 0.0f, 0.0f, 3.0f }, 0.5f);
    CHECK_GT(ratio, half);
    CHECK_GT(half, 1.0f);
}

D1_TEST(doppler_survives_a_source_moving_faster_than_sound) {
    // A game will do this the first time something teleports, and the
    // unguarded formula divides by zero and then goes negative — which as a
    // playback step means walking backwards off the front of the buffer.
    Listener   listener;
    const Vec3 source{ 0.0f, 0.0f, -10.0f };

    for (float speed : { 343.0f, 400.0f, 10000.0f, 1e9f }) {
        const float away = doppler_ratio(listener, source, Vec3{ 0.0f, 0.0f, -speed }, 1.0f);
        const float into = doppler_ratio(listener, source, Vec3{ 0.0f, 0.0f, speed }, 1.0f);
        CHECK(std::isfinite(away));
        CHECK(std::isfinite(into));
        CHECK_GT(away, 0.0f);
        CHECK_GT(into, 0.0f);
    }
}

// ---------------------------------------------------------------------------
// Voices: starting, stopping, and handles that have gone stale
// ---------------------------------------------------------------------------

D1_TEST(mixer_play_and_stop_track_what_is_alive) {
    Mixer       mixer(48000);
    const Sound sound = constant_sound(1.0f, 4800);

    CHECK_EQ(mixer.active_voices(), 0);
    CHECK(mixer.play(1, sound, {}));
    CHECK_EQ(mixer.active_voices(), 1);
    CHECK(mixer.is_playing(1));
    CHECK(!mixer.is_playing(2));

    CHECK(mixer.play(2, sound, {}));
    CHECK_EQ(mixer.active_voices(), 2);

    CHECK(mixer.stop_now(1));
    CHECK(!mixer.is_playing(1));
    CHECK(mixer.is_playing(2));
    CHECK_EQ(mixer.active_voices(), 1);

    // A handle used twice, and a handle that was never anything.
    CHECK(!mixer.stop_now(1));
    CHECK(!mixer.stop_now(999));
    CHECK(!mixer.set_volume(1, 0.5f));
    CHECK(!mixer.set_pitch(999, 2.0f));
    CHECK_LT(mixer.playback_position(999), 0.0);
}

D1_TEST(mixer_refuses_the_ids_and_sounds_that_cannot_work) {
    Mixer       mixer(48000);
    const Sound sound = constant_sound(1.0f, 100);
    const Sound empty;

    CHECK(!mixer.play(0, sound, {}));   // zero means "no voice"
    CHECK(!mixer.play(1, empty, {}));   // nothing to play
    CHECK_EQ(mixer.active_voices(), 0);
}

D1_TEST(mixer_honours_its_voice_ceiling) {
    // A fixed budget is what stops a runaway game making the audio thread
    // allocate, which is the other thing a callback must never do.
    Mixer       mixer(48000, 4);
    const Sound sound = constant_sound(1.0f, 100);

    for (VoiceId id = 1; id <= 4; ++id) CHECK(mixer.play(id, sound, {}));
    CHECK(!mixer.play(5, sound, {}));
    CHECK_EQ(mixer.active_voices(), 4);

    CHECK(mixer.stop_now(2));
    CHECK(mixer.play(5, sound, {}));
}

D1_TEST(mixer_stop_sound_removes_every_voice_on_it) {
    // This is what makes freeing a Sound safe, so "every" is the contract.
    Mixer       mixer(48000);
    const Sound doomed  = constant_sound(1.0f, 100);
    const Sound keeper = constant_sound(0.5f, 100);

    CHECK(mixer.play(1, doomed, {}));
    CHECK(mixer.play(2, keeper, {}));
    CHECK(mixer.play(3, doomed, {}));
    CHECK(mixer.play(4, doomed, {}));

    CHECK_EQ(mixer.stop_sound(doomed), 3);
    CHECK_EQ(mixer.active_voices(), 1);
    CHECK(mixer.is_playing(2));

    mixer.stop_all();
    CHECK_EQ(mixer.active_voices(), 0);
}

D1_TEST(mixer_voice_id_at_reports_the_live_set) {
    // AudioDevice publishes this for the game thread to read, so a slot past
    // the end has to answer 0 rather than whatever is in the vector.
    Mixer       mixer(48000, 8);
    const Sound sound = constant_sound(1.0f, 100);
    CHECK(mixer.play(7, sound, {}));
    CHECK(mixer.play(9, sound, {}));

    CHECK_EQ(mixer.voice_id_at(0), VoiceId{ 7 });
    CHECK_EQ(mixer.voice_id_at(1), VoiceId{ 9 });
    CHECK_EQ(mixer.voice_id_at(2), VoiceId{ 0 });
    CHECK_EQ(mixer.voice_id_at(-1), VoiceId{ 0 });
    CHECK_EQ(mixer.voice_id_at(1000), VoiceId{ 0 });
}

// ---------------------------------------------------------------------------
// What actually comes out
// ---------------------------------------------------------------------------

D1_TEST(mixer_with_nothing_playing_produces_silence) {
    Mixer              mixer(48000);
    std::vector<float> out(128, 7.0f);  // deliberately dirty
    mixer.render(out.data(), 64);
    for (float s : out) CHECK_NEAR(s, 0.0, 1e-9);
    CHECK_NEAR(mixer.stats().peak, 0.0, 1e-9);
    CHECK_EQ(mixer.stats().active_voices, 0);
}

D1_TEST(mixer_render_overwrites_rather_than_adds) {
    // Called every block into the same buffer, so leftovers from the last one
    // must not survive — which is a mistake that sounds like a stuck note.
    Mixer       mixer(48000);
    const Sound sound = constant_sound(1.0f, 1000);
    mixer.set_pan_law(PanLaw::Linear);
    CHECK(mixer.play(1, sound, { .volume = 1.0f }));

    std::vector<float> out(128, 99.0f);
    mixer.render(out.data(), 64);
    for (float s : out) CHECK_NEAR(s, 0.5, 1e-5);
}

D1_TEST(mixer_pan_puts_the_gain_where_the_law_says) {
    Mixer       mixer(48000);
    const Sound sound = constant_sound(1.0f, 1000);
    mixer.set_pan_law(PanLaw::Linear);

    CHECK(mixer.play(1, sound, { .pan = -1.0f }));
    std::vector<float> out(64);
    mixer.render(out.data(), 32);
    CHECK_NEAR(out[0], 1.0, 1e-5);  // all left
    CHECK_NEAR(out[1], 0.0, 1e-5);

    mixer.stop_all();
    CHECK(mixer.play(2, sound, { .pan = 1.0f }));
    mixer.render(out.data(), 32);
    CHECK_NEAR(out[0], 0.0, 1e-5);
    CHECK_NEAR(out[1], 1.0, 1e-5);
}

D1_TEST(mixer_volume_and_buses_multiply_and_master_is_applied_once) {
    Mixer       mixer(48000);
    const Sound sound = constant_sound(1.0f, 1000);
    mixer.set_pan_law(PanLaw::Linear);  // 0.5 each side at centre

    mixer.set_bus_volume(Bus::Master, 0.5f);
    mixer.set_bus_volume(Bus::Sfx, 0.5f);
    CHECK(mixer.play(1, sound, { .volume = 0.5f, .bus = Bus::Sfx }));

    std::vector<float> out(64);
    mixer.render(out.data(), 32);
    CHECK_NEAR(out[0], 0.5 * 0.5 * 0.5 * 0.5, 1e-6);

    // A voice on the master bus itself must not be scaled by master twice,
    // which is the bug that makes the master fader behave like a square law.
    mixer.stop_all();
    CHECK(mixer.play(2, sound, { .volume = 1.0f, .bus = Bus::Master }));
    mixer.render(out.data(), 32);
    CHECK_NEAR(out[0], 0.5 * 0.5, 1e-6);
}

D1_TEST(mixer_bus_volume_reads_back_and_rejects_the_sentinel) {
    Mixer mixer(48000);
    mixer.set_bus_volume(Bus::Music, 0.25f);
    CHECK_NEAR(mixer.bus_volume(Bus::Music), 0.25, 1e-6);

    // Count is how many there are, not one of them.
    mixer.set_bus_volume(Bus::Count, 0.5f);
    CHECK_NEAR(mixer.bus_volume(Bus::Count), 0.0, 1e-9);

    // Negative and NaN volumes come from config files.
    mixer.set_bus_volume(Bus::Ui, -2.0f);
    CHECK_NEAR(mixer.bus_volume(Bus::Ui), 0.0, 1e-9);
    mixer.set_bus_volume(Bus::Ui, std::numeric_limits<float>::quiet_NaN());
    CHECK(std::isfinite(mixer.bus_volume(Bus::Ui)));
}

D1_TEST(mixer_sums_voices_rather_than_replacing_them) {
    Mixer       mixer(48000);
    const Sound sound = constant_sound(0.25f, 1000);
    mixer.set_pan_law(PanLaw::Linear);

    for (VoiceId id = 1; id <= 3; ++id) CHECK(mixer.play(id, sound, {}));

    std::vector<float> out(64);
    mixer.render(out.data(), 32);
    CHECK_NEAR(out[0], 3.0 * 0.25 * 0.5, 1e-5);
}

D1_TEST(mixer_a_finished_sound_frees_its_voice) {
    Mixer       mixer(48000);
    const Sound sound = constant_sound(1.0f, 100);
    CHECK(mixer.play(1, sound, {}));

    std::vector<float> out(512);
    mixer.render(out.data(), 64);  // 64 of the 100 frames
    CHECK(mixer.is_playing(1));

    mixer.render(out.data(), 64);  // runs out partway through
    CHECK(!mixer.is_playing(1));
    CHECK_EQ(mixer.active_voices(), 0);

    // The part after the end is silence, not the last sample held.
    CHECK_NEAR(out[100], 0.0, 1e-9);
}

// ---------------------------------------------------------------------------
// The gain ramp, against the click it exists to prevent
// ---------------------------------------------------------------------------

D1_TEST(mixer_first_block_starts_at_full_gain_rather_than_fading_in) {
    // Ramping the *start* would soften every attack, and an attack is most of
    // what a game sound effect is.
    Mixer       mixer(48000);
    const Sound sound = constant_sound(1.0f, 10000);
    mixer.set_pan_law(PanLaw::Linear);
    CHECK(mixer.play(1, sound, {}));

    std::vector<float> out(1024);
    mixer.render(out.data(), 512);
    CHECK_NEAR(out[0], 0.5, 1e-5);
    CHECK_NEAR(out[1022], 0.5, 1e-5);
}

D1_TEST(mixer_a_volume_change_ramps_across_exactly_one_block) {
    Mixer       mixer(48000);
    const Sound sound = constant_sound(1.0f, 100000);
    mixer.set_pan_law(PanLaw::Linear);
    CHECK(mixer.play(1, sound, {}));

    constexpr int      frames = 512;
    std::vector<float> out(static_cast<size_t>(frames) * 2);
    mixer.render(out.data(), frames);  // settles at 0.5

    CHECK(mixer.set_volume(1, 0.0f));
    mixer.render(out.data(), frames);

    // Starts where it was and arrives at the new value by the end of the
    // block, one step at a time.
    CHECK_NEAR(out[0], 0.5, 1e-5);
    CHECK_NEAR(out[static_cast<size_t>(frames - 1) * 2], 0.5 / frames, 1e-5);

    // And the block after it is simply the new value.
    mixer.render(out.data(), frames);
    CHECK_NEAR(out[0], 0.0, 1e-6);
}

D1_TEST(mixer_stop_ramps_down_and_stop_now_does_not) {
    // The measurement this encodes: an abrupt gain change steps by a full
    // scale, 35x the largest step the waveform itself takes, and a ramped one
    // steps by 1/N of that.
    constexpr int      frames = 512;
    std::vector<float> out(static_cast<size_t>(frames) * 2);

    {
        Mixer       mixer(48000);
        const Sound sound = constant_sound(1.0f, 100000);
        mixer.set_pan_law(PanLaw::Linear);
        CHECK(mixer.play(1, sound, {}));
        mixer.render(out.data(), frames);

        CHECK(mixer.stop(1));
        mixer.render(out.data(), frames);

        CHECK_NEAR(out[0], 0.5, 1e-5);
        CHECK_NEAR(out[static_cast<size_t>(frames - 1) * 2], 0.5 / frames, 1e-5);
        // Within one block, every step is the same small one.
        CHECK_NEAR(max_step(out, 0), 0.5 / frames, 1e-6);

        // The voice is gone once the ramp has finished.
        CHECK(!mixer.is_playing(1));
    }

    {
        Mixer       mixer(48000);
        const Sound sound = constant_sound(1.0f, 100000);
        mixer.set_pan_law(PanLaw::Linear);
        CHECK(mixer.play(1, sound, {}));
        mixer.render(out.data(), frames);
        const float last = out[static_cast<size_t>(frames - 1) * 2];

        CHECK(mixer.stop_now(1));
        mixer.render(out.data(), frames);

        // The step across the block boundary is the whole gain at once —
        // 256 times the ramped one, which is what a click is.
        CHECK_NEAR(out[0], 0.0, 1e-9);
        CHECK_NEAR(last, 0.5, 1e-5);
        CHECK_GT(last / (0.5f / frames), 100.0f);
    }
}

D1_TEST(mixer_pausing_fades_out_and_holds_its_place) {
    Mixer       mixer(48000);
    const Sound sound = ramp_sound(100000);
    mixer.set_pan_law(PanLaw::Linear);
    CHECK(mixer.play(1, sound, {}));

    constexpr int      frames = 256;
    std::vector<float> out(static_cast<size_t>(frames) * 2);
    mixer.render(out.data(), frames);

    CHECK(mixer.set_paused(1, true));
    mixer.render(out.data(), frames);   // fades out over this block
    const double paused_at = mixer.playback_position(1);

    mixer.render(out.data(), frames);   // and now produces nothing at all
    for (float s : out) CHECK_NEAR(s, 0.0, 1e-9);

    // Still alive, and still exactly where it was.
    CHECK(mixer.is_playing(1));
    CHECK_NEAR(mixer.playback_position(1), paused_at, 1e-12);

    CHECK(mixer.set_paused(1, false));
    mixer.render(out.data(), frames);
    CHECK_GT(mixer.playback_position(1), paused_at);
}

// ---------------------------------------------------------------------------
// The cursor
// ---------------------------------------------------------------------------

D1_TEST(mixer_pitch_moves_the_cursor_at_the_right_speed) {
    Mixer       mixer(48000);
    const Sound sound = constant_sound(1.0f, 480000);  // ten seconds

    CHECK(mixer.play(1, sound, { .pitch = 2.0f }));
    std::vector<float> out(2048);
    mixer.render(out.data(), 1024);
    // Twice the pitch consumes twice the source in the same wall time.
    CHECK_NEAR(mixer.playback_position(1), 2048.0 / 48000.0, 1e-9);

    mixer.stop_all();
    CHECK(mixer.play(2, sound, { .pitch = 0.5f }));
    mixer.render(out.data(), 1024);
    CHECK_NEAR(mixer.playback_position(2), 512.0 / 48000.0, 1e-9);
}

D1_TEST(mixer_a_rate_mismatch_is_the_same_mechanism_as_pitch) {
    Mixer       mixer(48000);
    const Sound sound = constant_sound(1.0f, 480000, 1, 24000);  // half the device rate

    CHECK(mixer.play(1, sound, {}));
    std::vector<float> out(2048);
    mixer.render(out.data(), 1024);

    // 1024 output frames at 48 kHz is 512 source frames at 24 kHz, which is
    // the same 1024/48000 seconds of sound.
    CHECK_NEAR(mixer.playback_position(1), 512.0 / 24000.0, 1e-9);
    CHECK_NEAR(mixer.playback_position(1), 1024.0 / 48000.0, 1e-9);
}

D1_TEST(mixer_a_looping_cursor_does_not_drift) {
    // The measurement behind the double: driven for an hour, a float cursor
    // ended up 25,021 frames from where it should be, because a float near
    // ten million cannot step by less than a whole frame. This runs a shorter
    // stretch and checks against the closed form rather than against itself.
    Mixer       mixer(48000);
    const auto  loop_frames = int64_t{ 57330 };  // 1.3 s at 44.1 kHz
    const Sound sound       = constant_sound(1.0f, loop_frames, 1, 44100);

    CHECK(mixer.play(1, sound, { .loop = true }));

    std::vector<float> out(2048);
    constexpr int64_t  blocks = 4000;  // 4.1 million output frames, ~85 s
    for (int64_t b = 0; b < blocks; ++b) mixer.render(out.data(), 1024);

    const double step     = 44100.0 / 48000.0;
    const double expected = std::fmod(static_cast<double>(blocks * 1024) * step,
                                      static_cast<double>(loop_frames));
    const double got      = mixer.playback_position(1) * 44100.0;

    CHECK_NEAR(got, expected, 1e-3);
    CHECK(mixer.is_playing(1));
}

D1_TEST(mixer_a_loop_reads_across_its_own_seam) {
    // At the last frame the interpolation has to reach back to frame 0, or
    // every lap has one sample of the wrong thing in it. With a ramp source
    // the seam is a full-scale edge, so getting it wrong is visible in the
    // numbers rather than merely audible.
    Mixer       mixer(48000);
    const Sound sound = ramp_sound(10, 48000);  // 0.0, 0.1, ... 0.9
    mixer.set_pan_law(PanLaw::Linear);

    CHECK(mixer.play(1, sound, { .loop = true }));

    std::vector<float> out(200);
    mixer.render(out.data(), 100);

    // Ten frames in, the cursor is back at 0 and the sample is 0 again.
    for (int lap = 0; lap < 10; ++lap) {
        CHECK_NEAR(out[static_cast<size_t>(lap * 10) * 2], 0.0, 1e-6);
        CHECK_NEAR(out[static_cast<size_t>(lap * 10 + 9) * 2], 0.9 * 0.5, 1e-6);
    }
    CHECK(mixer.is_playing(1));
}

D1_TEST(mixer_interpolates_between_frames_rather_than_snapping) {
    // Half a frame into a ramp should be halfway between two of its values.
    // Nearest-neighbour reading gives one of them exactly, which is the
    // difference this catches.
    Mixer       mixer(48000);
    const Sound sound = ramp_sound(1000, 24000);  // half the device rate: step 0.5
    mixer.set_pan_law(PanLaw::Linear);

    CHECK(mixer.play(1, sound, {}));
    std::vector<float> out(8);
    mixer.render(out.data(), 4);

    // Source frames 0, 0.5, 1.0, 1.5 of a ramp whose step is 1/1000.
    CHECK_NEAR(out[0], 0.0, 1e-6);
    CHECK_NEAR(out[2], 0.5 * 0.0005, 1e-6);
    CHECK_NEAR(out[4], 0.5 * 0.001, 1e-6);
    CHECK_NEAR(out[6], 0.5 * 0.0015, 1e-6);
}

// ---------------------------------------------------------------------------
// Positional voices
// ---------------------------------------------------------------------------

D1_TEST(mixer_a_positional_voice_gets_quieter_with_distance) {
    Mixer       mixer(48000);
    const Sound sound = constant_sound(1.0f, 100000);
    mixer.set_pan_law(PanLaw::Linear);

    std::vector<float> out(64);

    // Straight ahead, so panning is centred and only distance matters.
    CHECK(mixer.play(1, sound, { .positional = true, .position = Vec3{ 0.0f, 0.0f, -1.0f } }));
    mixer.render(out.data(), 32);
    const double near_sum = static_cast<double>(out[0]) + out[1];

    mixer.stop_all();
    CHECK(mixer.play(2, sound, { .positional = true, .position = Vec3{ 0.0f, 0.0f, -10.0f } }));
    mixer.render(out.data(), 32);
    const double far_sum = static_cast<double>(out[0]) + out[1];

    CHECK_NEAR(far_sum / near_sum, 0.1, 0.01);  // inverse distance, ten times as far
}

D1_TEST(mixer_a_positional_voice_is_panned_by_where_it_is) {
    Mixer       mixer(48000);
    const Sound sound = constant_sound(1.0f, 100000);
    mixer.set_pan_law(PanLaw::Linear);

    std::vector<float> out(64);
    CHECK(mixer.play(1, sound,
                     { .positional  = true,
                       .position    = Vec3{ 100.0f, 0.0f, 0.0f },
                       .attenuation = Attenuation::None }));
    mixer.render(out.data(), 32);
    CHECK_NEAR(out[0], 0.0, 1e-6);  // nothing on the left
    CHECK_GT(out[1], 0.9f);
}

D1_TEST(mixer_a_source_on_top_of_the_listener_does_not_flip_sides) {
    // Direction is all panning looks at, and direction reverses instantly at
    // the listener's own position — so without the near-field collapse a
    // source walking through the listener jumps from hard left to hard right
    // between two frames.
    Mixer       mixer(48000);
    const Sound sound = constant_sound(1.0f, 100000);
    mixer.set_pan_law(PanLaw::Linear);

    std::vector<float> out(64);
    CHECK(mixer.play(1, sound,
                     { .positional   = true,
                       .position     = Vec3{ 0.001f, 0.0f, 0.0f },
                       .attenuation  = Attenuation::None,
                       .min_distance = 1.0f }));
    mixer.render(out.data(), 32);

    // Essentially on top of the listener: centred, not hard right.
    CHECK_NEAR(out[0], out[1], 0.01);

    // And at min_distance the pan is fully applied again.
    CHECK(mixer.set_position(1, Vec3{ 1.0f, 0.0f, 0.0f }));
    mixer.render(out.data(), 32);
    mixer.render(out.data(), 32);  // let the ramp settle
    CHECK_NEAR(out[0], 0.0, 1e-5);
    CHECK_GT(out[1], 0.9f);
}

D1_TEST(mixer_a_positional_stereo_source_is_summed_before_it_is_placed) {
    // A sound coming from somewhere has one place to come from. Left and
    // right are summed to mono and then panned, rather than each channel
    // being panned to its own side and the position doing nothing.
    Mixer mixer(48000);

    std::vector<float> interleaved(2000);
    for (size_t i = 0; i < interleaved.size(); i += 2) {
        interleaved[i]     = 1.0f;   // left
        interleaved[i + 1] = -1.0f;  // right
    }
    const Sound sound = Sound::from_samples(std::move(interleaved), 2, 48000);
    mixer.set_pan_law(PanLaw::Linear);

    std::vector<float> out(64);
    CHECK(mixer.play(1, sound,
                     { .positional  = true,
                       .position    = Vec3{ 100.0f, 0.0f, 0.0f },
                       .attenuation = Attenuation::None }));
    mixer.render(out.data(), 32);

    // +1 and -1 sum to silence. If the channels had been placed separately,
    // the right speaker would be carrying -1 at full volume.
    CHECK_NEAR(out[0], 0.0, 1e-6);
    CHECK_NEAR(out[1], 0.0, 1e-6);
}

D1_TEST(mixer_a_stereo_source_is_balanced_not_panned) {
    // Balance must not attenuate at the centre, which a pan law would: the
    // recording is already placed, so the control is "turn one side down".
    Mixer mixer(48000);

    std::vector<float> interleaved(2000);
    for (size_t i = 0; i < interleaved.size(); i += 2) {
        interleaved[i]     = 1.0f;
        interleaved[i + 1] = 1.0f;
    }
    const Sound sound = Sound::from_samples(std::move(interleaved), 2, 48000);

    std::vector<float> out(64);
    CHECK(mixer.play(1, sound, { .pan = 0.0f }));
    mixer.render(out.data(), 32);
    CHECK_NEAR(out[0], 1.0, 1e-6);  // full scale on both sides, no centre dip
    CHECK_NEAR(out[1], 1.0, 1e-6);

    mixer.stop_all();
    CHECK(mixer.play(2, sound, { .pan = -1.0f }));
    mixer.render(out.data(), 32);
    CHECK_NEAR(out[0], 1.0, 1e-6);  // left is untouched
    CHECK_NEAR(out[1], 0.0, 1e-6);  // right is gone
}

D1_TEST(mixer_a_nan_position_is_silent_rather_than_infectious) {
    Mixer       mixer(48000);
    const Sound sound = constant_sound(1.0f, 100000);
    const float nan   = std::numeric_limits<float>::quiet_NaN();

    CHECK(mixer.play(1, sound, { .positional = true, .position = Vec3{ nan, 0.0f, 0.0f } }));

    std::vector<float> out(64);
    mixer.render(out.data(), 32);
    for (float s : out) CHECK(std::isfinite(s));
    CHECK(std::isfinite(mixer.stats().peak));
}

// ---------------------------------------------------------------------------
// Headroom
// ---------------------------------------------------------------------------

D1_TEST(mixer_clamps_the_sum_and_says_how_often) {
    // Eight full-scale sounds peak at 7.49 in the measurement this comes
    // from. Something has to happen at the top, and a game has to be able to
    // find out that it did.
    Mixer       mixer(48000);
    const Sound sound = constant_sound(1.0f, 100000);
    mixer.set_pan_law(PanLaw::Linear);

    for (VoiceId id = 1; id <= 8; ++id) CHECK(mixer.play(id, sound, {}));

    std::vector<float> out(64);
    mixer.render(out.data(), 32);

    for (float s : out) CHECK_NEAR(s, 1.0, 1e-6);   // clamped, not wrapped
    CHECK_NEAR(mixer.stats().peak, 4.0, 1e-5);      // and the peak is the truth
    CHECK_EQ(mixer.stats().clipped_samples, 64);

    // Cumulative, so polling once a frame cannot miss a block.
    mixer.render(out.data(), 32);
    CHECK_EQ(mixer.take_clipped_samples(), 128);
    CHECK_EQ(mixer.take_clipped_samples(), 0);
}

D1_TEST(mixer_peak_is_measured_before_the_clamp) {
    Mixer       mixer(48000);
    const Sound quiet = constant_sound(0.25f, 1000);
    mixer.set_pan_law(PanLaw::Linear);
    CHECK(mixer.play(1, quiet, {}));

    std::vector<float> out(64);
    mixer.render(out.data(), 32);
    CHECK_NEAR(mixer.stats().peak, 0.125, 1e-6);
    CHECK_EQ(mixer.stats().clipped_samples, 0);
}

D1_TEST(mixer_render_ignores_a_call_it_cannot_serve) {
    Mixer              mixer(48000);
    std::vector<float> out(16, 5.0f);
    mixer.render(nullptr, 8);
    mixer.render(out.data(), 0);
    mixer.render(out.data(), -4);
    for (float s : out) CHECK_NEAR(s, 5.0, 1e-9);  // untouched
}

D1_TEST(mixer_setters_reject_values_that_would_break_the_step) {
    Mixer       mixer(48000);
    const Sound sound = constant_sound(1.0f, 100000);
    CHECK(mixer.play(1, sound, {}));

    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK(mixer.set_pitch(1, 0.0f));
    CHECK(mixer.set_pitch(1, -5.0f));
    CHECK(mixer.set_pitch(1, nan));
    CHECK(mixer.set_volume(1, nan));
    CHECK(mixer.set_pan(1, nan));

    std::vector<float> out(64);
    mixer.render(out.data(), 32);
    for (float s : out) CHECK(std::isfinite(s));

    // A zero or negative pitch would freeze or reverse the cursor; it is
    // clamped to something small and positive instead.
    CHECK_GT(mixer.playback_position(1), 0.0);
}

D1_TEST(mixer_a_wild_pitch_does_not_read_outside_the_sound) {
    // Address Sanitizer is the real assertion here: a step big enough to jump
    // past the end in one frame must still be caught by the bounds check.
    Mixer       mixer(48000);
    const Sound sound = constant_sound(1.0f, 64);

    CHECK(mixer.play(1, sound, { .pitch = 64.0f, .loop = true }));
    std::vector<float> out(2048);
    for (int i = 0; i < 20; ++i) mixer.render(out.data(), 1024);
    for (float s : out) CHECK(std::isfinite(s));
    CHECK(mixer.is_playing(1));
}

// ---------------------------------------------------------------------------
// The holes mutation testing found. Every one of these was written because
// breaking the code on purpose changed the sound and nothing above noticed.
// ---------------------------------------------------------------------------

D1_TEST(doppler_survives_both_ends_running_away_from_each_other) {
    // The first round of tests only moved the source, so the clamp on the
    // denominator could be deleted and everything still passed: the final
    // clamp on the ratio caught it. It does not catch the case where the
    // numerator is driven to zero as well — 0/0 is a NaN, and clamp() passes
    // a NaN straight through, because NaN compares false against both ends.
    Listener   listener;
    const Vec3 source{ 0.0f, 0.0f, -10.0f };

    for (float speed : { 343.0f, 400.0f, 1000.0f, 1e6f }) {
        // Listener fleeing along the line, source closing along it.
        listener.velocity = Vec3{ 0.0f, 0.0f, speed };
        const float ratio = doppler_ratio(listener, source, Vec3{ 0.0f, 0.0f, speed }, 1.0f);
        CHECK(std::isfinite(ratio));
        CHECK_GT(ratio, 0.0f);
    }

    // And the mirror image, both fleeing.
    listener.velocity = Vec3{ 0.0f, 0.0f, -1e6f };
    const float away  = doppler_ratio(listener, source, Vec3{ 0.0f, 0.0f, -1e6f }, 1.0f);
    CHECK(std::isfinite(away));
    CHECK_GT(away, 0.0f);
}

D1_TEST(mixer_a_loop_interpolates_across_its_seam_when_the_rates_differ) {
    // The first version of this test used a source at the device's own rate,
    // where the step is exactly 1.0 and the fractional part is always zero —
    // so the frame *after* the current one is never read, and a mutation that
    // stopped the seam wrapping changed nothing it could see. Interpolation
    // only happens when the rates differ.
    Mixer       mixer(48000);
    const Sound sound = ramp_sound(10, 24000);  // step 0.5, so every other frame is between two
    mixer.set_pan_law(PanLaw::Linear);

    CHECK(mixer.play(1, sound, { .loop = true }));

    std::vector<float> out(80);
    mixer.render(out.data(), 40);

    // Output frame 19 sits at source position 9.5 — halfway between the last
    // frame (0.9) and the first one it wraps to (0.0), so 0.45 before the pan
    // law halves it. Holding the last frame instead would give 0.9.
    CHECK_NEAR(out[19 * 2], 0.45 * 0.5, 1e-5);

    // And the same on the next lap, so this is the rule rather than the first
    // time round.
    CHECK_NEAR(out[39 * 2], 0.45 * 0.5, 1e-5);
}

D1_TEST(mixer_a_nan_in_the_samples_never_reaches_the_output) {
    // A NaN position was already tested and is caught earlier, by the
    // attenuation returning zero — so the guard at the end of render() was
    // never exercised. A float WAV is allowed to contain anything, and one
    // NaN sample survives every later multiply.
    Mixer mixer(48000);

    std::vector<float> samples(1000, 0.5f);
    samples[10]  = std::numeric_limits<float>::quiet_NaN();
    samples[500] = std::numeric_limits<float>::infinity();
    const Sound poisoned = Sound::from_samples(std::move(samples), 1, 48000);

    CHECK(mixer.play(1, poisoned, {}));

    std::vector<float> out(128);
    mixer.render(out.data(), 64);
    for (float s : out) CHECK(std::isfinite(s));
    CHECK(std::isfinite(mixer.stats().peak));
}

D1_TEST(mixer_a_pitch_too_small_to_advance_still_finishes) {
    // A pitch near zero makes the cursor advance by almost nothing, and the
    // voice occupies a slot for ever. The downstream guard only catches a
    // step that is zero, negative or not finite — a denormal step is all
    // three of "positive", "finite" and useless, so the clamp at play() is
    // what actually prevents it.
    Mixer       mixer(48000, 4);
    const Sound sound = constant_sound(1.0f, 4800);  // a tenth of a second

    CHECK(mixer.play(1, sound, { .pitch = 1e-30f }));

    // The clamp is 1/64, so a tenth of a second of source becomes 6.4 seconds
    // of output — 307,200 frames at 48 kHz, which is exactly 300 blocks of
    // 1024 and therefore exactly one frame short of finishing. 400 blocks is
    // past the end with room to spare, and unclamped the voice never ends at
    // all however long this runs.
    std::vector<float> out(2048);
    for (int block = 0; block < 400; ++block) mixer.render(out.data(), 1024);

    CHECK(!mixer.is_playing(1));
    CHECK_EQ(mixer.active_voices(), 0);
}
