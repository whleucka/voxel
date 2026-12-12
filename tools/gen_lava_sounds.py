#!/usr/bin/env python3
"""Make lava's sounds: thick bubbles popping, and the hiss of lava hardening.

Writes assets/sound-effects/lava/pop_000.ogg .. pop_004.ogg and
hiss_000.ogg .. hiss_002.ogg. Every sound comes from a fixed seed, so running
this again makes the same files; change the numbers below and run it to
tweak them. Nothing recorded, so there's no licence to credit.

Requires numpy and ffmpeg (for the Ogg Vorbis encoding).
Usage: python3 tools/gen_lava_sounds.py
"""

import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from gen_tnt_sounds import RATE, lowpass, normalise, write_ogg  # noqa: E402

OUT = Path(__file__).resolve().parent.parent / "assets" / "sound-effects" / "lava"


def pop(seed):
    """A thick bubble breaking the surface: a low tone that rises as it
    bursts (a bubble's pitch climbs as it opens), over a soft wet plop."""
    rng = np.random.default_rng(100 + seed)
    seconds = 0.35
    n = int(RATE * seconds)
    t = np.arange(n) / RATE
    base = rng.uniform(140.0, 260.0)
    rise = rng.uniform(2.0, 3.2)  # how far the pitch climbs, as a ratio
    freq = base * (1.0 + (rise - 1.0) * (1.0 - np.exp(-t * 28.0)))
    tone = np.sin(2.0 * np.pi * np.cumsum(freq) / RATE) * np.exp(-t * rng.uniform(16.0, 24.0))
    # The plop: a dull burst of noise at the start.
    plop = lowpass(lowpass(rng.standard_normal(n), 700.0), 700.0) * np.exp(-t * 45.0) * 6.0
    # Sometimes a smaller bubble right after it.
    second = np.zeros(n)
    if seed % 2 == 0:
        start = int(RATE * rng.uniform(0.07, 0.12))
        t2 = t[: n - start]
        f2 = base * 1.6 * (1.0 + 1.2 * (1.0 - np.exp(-t2 * 35.0)))
        second[start:] = np.sin(2.0 * np.pi * np.cumsum(f2) / RATE) * np.exp(-t2 * 30.0) * 0.5
    attack = np.clip(t / 0.003, 0.0, 1.0)
    return normalise((tone + plop + second) * attack, 0.85)


def hiss(seed):
    """Lava meeting water, or something falling in: steam hissing out, with a
    crackle in it, dying away."""
    rng = np.random.default_rng(200 + seed)
    seconds = 1.3 + 0.2 * seed
    n = int(RATE * seconds)
    t = np.arange(n) / RATE
    noise = rng.standard_normal(n)
    steam = noise - lowpass(noise, 2500.0)       # high-passed: a hiss
    steam = lowpass(steam, 9000.0)               # not harsh at the very top
    steam *= np.exp(-t * (2.2 + 0.4 * seed)) * (1.0 + 0.25 * np.sin(2.0 * np.pi * 11.0 * t))
    crackle = lowpass((rng.random(n) < 0.004) * rng.uniform(0.4, 1.0, n), 4000.0) * 10.0
    crackle *= np.exp(-t * 3.0)
    attack = np.clip(t / 0.015, 0.0, 1.0)
    release = np.clip((seconds - t) / 0.1, 0.0, 1.0)
    return normalise((steam + crackle) * attack * release, 0.8)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    for i in range(5):
        write_ogg(pop(i), OUT / f"pop_{i:03d}.ogg")
    for i in range(3):
        write_ogg(hiss(i), OUT / f"hiss_{i:03d}.ogg")


if __name__ == "__main__":
    main()
