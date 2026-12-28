#!/usr/bin/env python3
"""Make the enchanting sounds: the shimmer when an item is enchanted, and the
icy tinkle when Frost takes hold of a creature.

Writes assets/sound-effects/enchant/shimmer_000.ogg .. shimmer_002.ogg and
chill_000.ogg .. chill_002.ogg. Every sound comes from a fixed seed, so
running this again makes the same files; change the numbers below and run it
to tweak them. Nothing recorded, so there's no licence to credit.

Requires numpy and ffmpeg (for the Ogg Vorbis encoding).
Usage: python3 tools/gen_enchant_sounds.py
"""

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


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    for i in range(3):
        write_ogg(shimmer(i), OUT / f"shimmer_{i:03d}.ogg")
    for i in range(3):
        write_ogg(chill(i), OUT / f"chill_{i:03d}.ogg")


if __name__ == "__main__":
    main()
