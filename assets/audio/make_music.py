#!/usr/bin/env python3
"""Generates the two music loops that examples/18_audio crossfades between.

They are generated rather than found, for the same reason 18_audio's sound
effects are: the repository then carries no audio it did not make, the licence
question does not arise, and the files stay small. 16 kHz mono is deliberate —
it is a third of the device rate, so opening them also exercises the sample
rate conversion MusicStream does on its way to the ring.

Both loop cleanly: the last sample runs into the first, and the bar count
divides the length exactly.
"""

import math
import struct
import sys
from pathlib import Path

RATE = 16000


def write_wav(path, samples, rate=RATE):
    """16-bit mono PCM, the plainest WAV there is."""
    data = b"".join(struct.pack("<h", max(-32768, min(32767, int(s * 32767)))) for s in samples)
    with open(path, "wb") as f:
        f.write(b"RIFF")
        f.write(struct.pack("<I", 36 + len(data)))
        f.write(b"WAVEfmt ")
        f.write(struct.pack("<IHHIIHH", 16, 1, 1, rate, rate * 2, 2, 16))
        f.write(b"data")
        f.write(struct.pack("<I", len(data)))
        f.write(data)
    return len(data) + 44


def note(semitones_from_a4):
    return 440.0 * (2.0 ** (semitones_from_a4 / 12.0))


def envelope(t, duration, attack, release):
    if t < attack:
        return t / attack
    if t > duration - release:
        return max(0.0, (duration - t) / release)
    return 1.0


def pluck(buffer, start_s, duration, freq, gain, harmonics=3):
    """A soft plucked tone: a few harmonics under a fast attack and slow decay."""
    start = int(start_s * RATE)
    n = int(duration * RATE)
    for i in range(n):
        t = i / RATE
        env = envelope(t, duration, 0.008, duration * 0.75) ** 1.6
        value = 0.0
        for h in range(1, harmonics + 1):
            value += math.sin(2.0 * math.pi * freq * h * t) / (h * h)
        idx = (start + i) % len(buffer)
        buffer[idx] += value * env * gain


def bass(buffer, start_s, duration, freq, gain):
    """A rounded low tone — a sine with a little second harmonic for body."""
    start = int(start_s * RATE)
    n = int(duration * RATE)
    for i in range(n):
        t = i / RATE
        env = envelope(t, duration, 0.01, duration * 0.4)
        value = math.sin(2.0 * math.pi * freq * t) + 0.25 * math.sin(4.0 * math.pi * freq * t)
        idx = (start + i) % len(buffer)
        buffer[idx] += value * env * gain


def pad(buffer, start_s, duration, freqs, gain):
    """A held chord, slightly detuned so it does not sound like a test tone."""
    start = int(start_s * RATE)
    n = int(duration * RATE)
    for i in range(n):
        t = i / RATE
        env = envelope(t, duration, duration * 0.25, duration * 0.35)
        value = 0.0
        for k, f in enumerate(freqs):
            detune = 1.0 + 0.0015 * (k - len(freqs) / 2.0)
            value += math.sin(2.0 * math.pi * f * detune * t)
        idx = (start + i) % len(buffer)
        buffer[idx] += value / len(freqs) * env * gain


def normalise(buffer, target=0.7):
    peak = max(abs(s) for s in buffer) or 1.0
    return [s * target / peak for s in buffer]


def calm_track():
    """Six seconds, 80 bpm, A minor. Am - F - C - G, one bar each."""
    bar = 1.5
    length = int(bar * 4 * RATE)
    buf = [0.0] * length

    chords = [
        [note(0), note(3), note(7)],     # Am
        [note(-4), note(0), note(5)],    # F
        [note(3), note(7), note(12)],    # C
        [note(-2), note(2), note(7)],    # G
    ]
    roots = [note(-24), note(-28), note(-21), note(-26)]

    for b, (chord, root) in enumerate(zip(chords, roots)):
        t0 = b * bar
        pad(buf, t0, bar, chord, 0.45)
        bass(buf, t0, bar * 0.9, root, 0.5)
        # A slow arpeggio over the chord, four notes to the bar.
        for step in range(4):
            pluck(buf, t0 + step * bar / 4.0, bar / 3.0, chord[step % 3] * 2.0, 0.30)

    return normalise(buf, 0.62)


def tense_track():
    """Six seconds, 140 bpm, the same key a fifth down and much busier."""
    bar = 0.857
    length = int(bar * 7 * RATE)
    buf = [0.0] * length

    chords = [
        [note(-5), note(-1), note(2)],
        [note(-5), note(-1), note(2)],
        [note(-7), note(-3), note(0)],
        [note(-8), note(-4), note(-1)],
        [note(-5), note(-1), note(2)],
        [note(-10), note(-6), note(-3)],
        [note(-7), note(-3), note(0)],
    ]
    roots = [note(-29), note(-29), note(-31), note(-32), note(-29), note(-34), note(-31)]

    for b, (chord, root) in enumerate(zip(chords, roots)):
        t0 = b * bar
        pad(buf, t0, bar, chord, 0.30)
        # A driving eighth-note bass, which is most of what makes it tense.
        for step in range(4):
            bass(buf, t0 + step * bar / 4.0, bar / 4.5, root, 0.55)
        for step in range(8):
            pluck(buf, t0 + step * bar / 8.0, bar / 6.0, chord[step % 3] * 2.0, 0.22, harmonics=4)

    return normalise(buf, 0.62)


def main():
    out_dir = Path(sys.argv[1])
    out_dir.mkdir(parents=True, exist_ok=True)

    for name, samples in (("calm.wav", calm_track()), ("tense.wav", tense_track())):
        size = write_wav(out_dir / name, samples)
        seconds = len(samples) / RATE
        print(f"{name}: {seconds:.2f} s, {RATE} Hz mono, {size / 1024:.0f} KB")


if __name__ == "__main__":
    main()
