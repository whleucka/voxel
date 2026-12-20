#!/usr/bin/env python3
"""Make the levelling sounds: the level-up fanfare and the XP blip.

Writes assets/sound-effects/xp/levelup_000.ogg and gain_000.ogg. Both come
from a fixed seed, so running this again makes the same files; change the
numbers below and run it to tweak them. Nothing recorded, so there's no
licence to credit.

Requires numpy and ffmpeg (for the Ogg Vorbis encoding).
Usage: python3 tools/gen_xp_sounds.py
"""

import subprocess
import tempfile
import wave
from pathlib import Path

import numpy as np

RATE = 44100
OUT = Path(__file__).resolve().parent.parent / "assets" / "sound-effects" / "xp"


def normalise(x, peak=0.9):
    return x * (peak / max(1e-9, np.max(np.abs(x))))


def add(out, start, sound):
    """Mix `sound` into `out`, `start` seconds in."""
    i = int(RATE * start)
    n = min(len(sound), len(out) - i)
    out[i:i + n] += sound[:n]


def horn(freq, seconds, decay):
    """A bright, brassy note: a stack of harmonics, the high ones opening up
    just after the start, with a little vibrato once it's held."""
    n = int(RATE * seconds)
    t = np.arange(n) / RATE
    vibrato = 0.004 * np.clip((t - 0.2) * 4.0, 0.0, 1.0) * np.sin(2.0 * np.pi * 5.5 * t)
    phase = 2.0 * np.pi * np.cumsum(freq * (1.0 + vibrato)) / RATE
    opening = 1.0 - 0.7 * np.exp(-t * 30.0)
    y = np.zeros(n)
    for k in range(1, 9):
        y += np.sin(k * phase) * opening ** (k - 1) / k ** 1.3
    envelope = np.clip(t / 0.012, 0.0, 1.0) * np.exp(-t * decay)
    return y * envelope * np.clip((seconds - t) / 0.08, 0.0, 1.0)


def bell(freq, seconds, decay):
    """A small chime, for the sparkle."""
    n = int(RATE * seconds)
    t = np.arange(n) / RATE
    y = np.sin(2.0 * np.pi * freq * t) + 0.35 * np.sin(2.0 * np.pi * freq * 2.76 * t) * np.exp(-t * 20.0)
    envelope = np.clip(t / 0.003, 0.0, 1.0) * np.exp(-t * decay)
    return y * envelope * np.clip((seconds - t) / 0.03, 0.0, 1.0)


def note(semitones):
    """Hz, `semitones` above C5."""
    return 523.25 * 2.0 ** (semitones / 12.0)


def levelup():
    rng = np.random.default_rng(7)
    out = np.zeros(int(RATE * 1.8))
    # Da-da-da... up the chord.
    for i, s in enumerate((0, 4, 7)):
        add(out, i * 0.11, horn(note(s), 0.16, 4.0) * 0.8)
    # ...DAAA: the top of it, held, with the chord under it.
    for s, level in ((12, 1.0), (7, 0.5), (4, 0.45), (0, 0.4), (-12, 0.5)):
        add(out, 0.34, horn(note(s), 1.4, 1.7) * level)
    # Sparkle: chimes from a high pentatonic scale, climbing and fading.
    scale = (12, 14, 16, 19, 21, 24, 26, 28, 31, 33, 36)
    for i in range(22):
        s = scale[min(len(scale) - 1, i // 2 + int(rng.integers(0, 3)))]
        level = 0.3 * (1.0 - i / 28.0)
        add(out, 0.38 + i * 0.047 + rng.uniform(0.0, 0.015), bell(note(s), 0.35, 11.0) * level)
    out *= np.clip((len(out) / RATE - np.arange(len(out)) / RATE) / 0.25, 0.0, 1.0)
    return normalise(out)


def gain():
    """Two tiny chimes a fourth apart, soft-edged so a run of them stays easy
    on the ears."""
    out = np.zeros(int(RATE * 0.12))
    add(out, 0.0, bell(note(19), 0.05, 45.0) * 0.6)
    add(out, 0.035, bell(note(24), 0.085, 35.0))
    return normalise(out, 0.7)


def write_ogg(samples, path):
    pcm = (np.clip(samples, -1.0, 1.0) * 32767).astype("<i2")
    with tempfile.TemporaryDirectory() as tmp:
        wav_path = Path(tmp) / "out.wav"
        with wave.open(str(wav_path), "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(RATE)
            w.writeframes(pcm.tobytes())
        subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-i", str(wav_path),
                        "-c:a", "libvorbis", "-q:a", "4", str(path)], check=True)
    print(f"wrote {path}")


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    write_ogg(levelup(), OUT / "levelup_000.ogg")
    write_ogg(gain(), OUT / "gain_000.ogg")


if __name__ == "__main__":
    main()
