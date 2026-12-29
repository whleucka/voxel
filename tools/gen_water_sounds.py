#!/usr/bin/env python3
"""Make the splash of a bucket being filled or poured out.

Writes assets/sound-effects/water/splash_000.ogg .. splash_002.ogg. Every sound
comes from a fixed seed, so running this again makes the same sounds (the Ogg
files' bytes still differ); change the numbers below and run it to tweak them.
Nothing recorded, so there's no licence to credit.

Requires numpy and ffmpeg (for the Ogg Vorbis encoding).
Usage: python3 tools/gen_water_sounds.py
"""

import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from gen_tnt_sounds import RATE, lowpass, normalise, write_ogg  # noqa: E402
from gen_xp_sounds import add  # noqa: E402

OUT = Path(__file__).resolve().parent.parent / "assets" / "sound-effects" / "water"


def bubble(freq, seconds):
    """One "bloop": a short tone sliding up, as a bubble's does as it closes."""
    t = np.arange(int(RATE * seconds)) / RATE
    slide = freq * (1.0 + 0.7 * t / seconds)
    phase = 2.0 * np.pi * np.cumsum(slide) / RATE
    return np.sin(phase) * np.clip(t / 0.004, 0.0, 1.0) * np.exp(-t * 5.0 / seconds)


def splash(variant):
    """A soft wash of noise, with bubbles gurgling up through it."""
    rng = np.random.default_rng(600 + variant)
    seconds = 0.75
    n = int(RATE * seconds)
    t = np.arange(n) / RATE
    wash = rng.standard_normal(n)
    wash = lowpass(lowpass(wash, 2600.0), 3600.0)
    wash -= lowpass(wash, 350.0)
    wash *= 1.0 + 0.5 * normalise(lowpass(rng.standard_normal(n), 14.0), 1.0)  # uneven, like water
    out = normalise(wash * np.clip(t / 0.02, 0.0, 1.0) * np.exp(-t * 7.5), 0.55)
    for _ in range(11):
        start = 0.03 + 0.5 * rng.random() ** 1.4
        add(out, start, bubble(rng.uniform(320.0, 950.0), rng.uniform(0.05, 0.11)) *
            rng.uniform(0.15, 0.4) * (1.0 - start))
    return normalise(out * np.clip((seconds - t) / 0.15, 0.0, 1.0), 0.65)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    for i in range(3):
        write_ogg(splash(i), OUT / f"splash_{i:03d}.ogg")


if __name__ == "__main__":
    main()
