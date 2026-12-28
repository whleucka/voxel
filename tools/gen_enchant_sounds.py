#!/usr/bin/env python3
"""Make the enchanting sounds: the shimmer when an item is enchanted, the icy
tinkle when Frost takes hold of a creature, and the zap when Storm's lightning
jumps to one.

Writes assets/sound-effects/enchant/shimmer_000.ogg .. shimmer_002.ogg,
chill_000.ogg .. chill_002.ogg and zap_000.ogg .. zap_002.ogg. Every sound
comes from a fixed seed, so running this again makes the same sounds (the
Ogg files' bytes still differ: use --only to leave the others alone); change
the numbers below and run it to tweak them. Nothing recorded, so there's no
licence to credit.

Requires numpy and ffmpeg (for the Ogg Vorbis encoding).
Usage: python3 tools/gen_enchant_sounds.py [--only shimmer|chill|zap]
"""

import argparse
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from gen_tnt_sounds import RATE, lowpass, normalise, write_ogg  # noqa: E402
from gen_xp_sounds import add, bell, note  # noqa: E402

OUT = Path(__file__).resolve().parent.parent / "assets" / "sound-effects" / "enchant"

# Climbs, in semitones above C5: all from C's pentatonic scale, so they agree
# with the level-up tune (in C), which can play at the same moment.
CLIMBS = ((0, 4, 7, 9, 12, 16), (-5, 0, 4, 7, 9, 12), (-3, 0, 2, 7, 12, 19))


def crystal(freq, seconds, decay):
    """A chime with a slow shimmer in it: two bells a few beats apart."""
    return 0.6 * bell(freq, seconds, decay) + 0.4 * bell(freq + 4.5, seconds, decay)


def shimmer(variant):
    """Crystal chimes climbing to a held one, over a soft warm glow. No horns
    and no big chord: levelling up is the larger moment."""
    rng = np.random.default_rng(300 + variant)
    seconds = 1.4
    out = np.zeros(int(RATE * seconds))
    t = np.arange(len(out)) / RATE
    climb = CLIMBS[variant]
    for i, s in enumerate(climb[:-1]):
        add(out, i * 0.075 + rng.uniform(0.0, 0.008), crystal(note(s), 0.7, 6.5) * (0.5 + 0.06 * i))
    top = (len(climb) - 1) * 0.075
    add(out, top, crystal(note(climb[-1]), seconds - top, 3.6))
    # The glow: plain low tones, swelling in as the chimes climb.
    glow = sum(np.sin(2.0 * np.pi * note(s) * t) * level for s, level in ((-12, 0.3), (-5, 0.22), (0, 0.15)))
    out += glow * np.clip(t / 0.25, 0.0, 1.0) * np.exp(-t * 2.4)
    # A few quiet glints in the tail.
    for i in range(5):
        s = int(rng.choice((12, 14, 16, 19, 21)))
        add(out, top + 0.12 + i * 0.09 + rng.uniform(0.0, 0.03), bell(note(s), 0.4, 11.0) * 0.16 * (1.0 - i / 7.0))
    out *= np.clip((seconds - t) / 0.35, 0.0, 1.0)
    return normalise(out, (0.65, 0.77, 0.65)[variant])  # the second is deeper: level them


def chill(variant):
    """Ice taking hold: a scatter of tiny glassy ticks tumbling down in pitch,
    over a fine crackle. Pitched between a punch's thud and a slash's swish."""
    rng = np.random.default_rng(400 + variant)
    seconds = 0.4 + 0.03 * variant
    n = int(RATE * seconds)
    t = np.arange(n) / RATE
    out = np.zeros(n)
    count = 7 + variant
    for i in range(count):
        along = i / (count - 1)
        freq = 2500.0 * 2.0 ** (-0.9 * along) * rng.uniform(0.93, 1.07)
        start = 0.24 * along ** 1.3 + rng.uniform(0.0, 0.012)
        tick = bell(freq, 0.16, rng.uniform(26.0, 38.0))
        add(out, start, tick * (1.0 - 0.45 * along) * rng.uniform(0.75, 1.0))
    # The crackle: sparse clicks, kept to the middle of the range.
    clicks = (rng.random(n) < 0.006) * rng.uniform(-1.0, 1.0, n) * np.exp(-t * 11.0)
    clicks = lowpass(lowpass(clicks, 3000.0), 3000.0)
    clicks -= lowpass(clicks, 900.0)
    out += clicks * 3.0
    return normalise(out * np.clip((seconds - t) / 0.06, 0.0, 1.0), 0.7)


def spark(rng, top, seconds):
    """One jump of a spark: a buzzy chirp diving from `top` Hz, with a short
    crack of noise on its front."""
    n = int(RATE * seconds)
    t = np.arange(n) / RATE
    freq = top * (0.24 + 0.76 * np.exp(-t * 38.0))
    phase = 2.0 * np.pi * np.cumsum(freq) / RATE
    chirp = sum(np.sin(k * phase) / k ** 1.2 for k in range(1, 6))
    # Broken up unevenly, about 95 times a second: the "zzt".
    buzz = np.sin(2.0 * np.pi * 95.0 * t + 1.5 * lowpass(rng.standard_normal(n), 60.0) * 12.0)
    chirp *= 0.55 + 0.45 * np.tanh(3.0 * buzz)
    crack = rng.standard_normal(n) * np.exp(-t * 90.0)
    crack -= lowpass(crack, 700.0)
    envelope = np.clip(t / 0.0015, 0.0, 1.0) * np.clip((seconds - t) / 0.02, 0.0, 1.0)
    return (chirp * np.exp(-t * 20.0) + 0.8 * crack) * envelope


# When each spark jumps (seconds), the pitch it dives from (Hz) and its level.
ZAPS = (((0.0, 2300.0, 1.0), (0.075, 1700.0, 0.6), (0.125, 2600.0, 0.4)),
        ((0.0, 2000.0, 1.0), (0.055, 2500.0, 0.65), (0.14, 1800.0, 0.4)),
        ((0.0, 2500.0, 1.0), (0.09, 2100.0, 0.6), (0.13, 1600.0, 0.45), (0.18, 2300.0, 0.3)))

ZAP_PEAKS = (0.7, 0.65, 0.7)  # levels the three


def zap(variant):
    """A cartoon spark: a quick bright crack that stutters two or three times
    as it dies. Diving buzzes, where Frost's chill is clean glassy ticks."""
    rng = np.random.default_rng(500 + variant)
    seconds = 0.3 + 0.02 * variant
    out = np.zeros(int(RATE * seconds))
    for start, top, level in ZAPS[variant]:
        add(out, start, spark(rng, top, 0.14) * level)
    # Squashed, so it's as loud as the chill without a taller peak, then
    # rounded off on top, so two at once don't get harsh.
    out = np.tanh(3.5 * normalise(out, 1.0))
    out = lowpass(lowpass(out, 5500.0), 7000.0)
    return normalise(out - lowpass(out, 150.0), ZAP_PEAKS[variant])


SOUNDS = {"shimmer": shimmer, "chill": chill, "zap": zap}


def main():
    parser = argparse.ArgumentParser(description="Make the enchanting sounds.")
    parser.add_argument("--only", choices=SOUNDS, help="make just this sound's files")
    only = parser.parse_args().only
    OUT.mkdir(parents=True, exist_ok=True)
    for name, make in SOUNDS.items():
        if only in (None, name):
            for i in range(3):
                write_ogg(make(i), OUT / f"{name}_{i:03d}.ogg")


if __name__ == "__main__":
    main()
