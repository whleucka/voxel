"""Numpy twin of lavaColor() in assets/shaders/block.frag, to try out a change
to lava's look without the game: keep the two in step.

Renders the top of a 6x4-block pool and a 6x2 wall (shaded as a side face)
at 0, 4 and 8 seconds, side by side.

    python tools/lava_preview.py out.png
"""
import sys

import numpy as np
from PIL import Image

PX = 16  # pixels per block


def fract(x):
    return x - np.floor(x)


def hash2(x, y):
    # lavaHash: an integer hash of the lattice point (floats lose precision
    # far from the origin, and a float hash shows the lattice in lines).
    with np.errstate(over="ignore"):
        qx = x.astype(np.int64).astype(np.uint32) * np.uint32(1597334673)
        qy = y.astype(np.int64).astype(np.uint32) * np.uint32(3812015801)
        n = (qx ^ qy) * np.uint32(1597334673)
    return n.astype(np.float64) / 4294967295.0


def vnoise(x, y):
    ix, iy = np.floor(x), np.floor(y)
    fx, fy = x - ix, y - iy
    ux, uy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
    a = hash2(ix, iy)
    b = hash2(ix + 1, iy)
    c = hash2(ix, iy + 1)
    d = hash2(ix + 1, iy + 1)
    return (a + (b - a) * ux) * (1 - uy) + (c + (d - c) * ux) * uy


def fbm(x, y):
    # 3 octaves, rotated between them so the lattice doesn't show.
    v, a = 0.0, 0.5
    for _ in range(3):
        v = v + a * vnoise(x, y)
        x, y = 1.6 * x + 1.2 * y + 17.0, -1.2 * x + 1.6 * y + 9.0
        a *= 0.5
    return v / 0.875


def smoothstep(e0, e1, v):
    t = np.clip((v - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)


def mix(a, b, t):
    return a + (b - a) * t[..., None]


def lava(fx, fy, t, side):
    # Snap to the block's pixel grid: it reads as pixel art like the rest.
    qx = (np.floor(fx * PX) + 0.5) / PX
    qy = (np.floor(fy * PX) + 0.5) / PX
    if side:
        qy = qy + t * 0.3  # pours down a wall
    else:
        qx, qy = qx - t * 0.045, qy - t * 0.03  # creeps across a pool
    # Warp: the crust is carried on something thick, so it bends as it goes.
    wx = fbm(qx * 0.45 + t * 0.03, qy * 0.45)
    wy = fbm(qx * 0.45 + 5.2, qy * 0.45 - t * 0.025)
    px, py = qx + wx * 1.6, qy + wy * 1.6
    crust_n = fbm(px * 1.15, py * 1.15)
    heat_n = fbm(px * 1.9 + 3.1 + t * 0.06, py * 1.9 - 1.7)

    molten_lo = np.array([0.62, 0.11, 0.02])
    molten_mid = np.array([0.88, 0.30, 0.04])
    molten_hi = np.array([1.00, 0.62, 0.14])
    white = np.array([1.00, 0.90, 0.48])
    c = mix(molten_lo, molten_mid, smoothstep(0.25, 0.55, heat_n))
    c = mix(c, molten_hi, smoothstep(0.55, 0.80, heat_n))
    pulse = 0.5 + 0.5 * np.sin(t * 1.4 + qx * 0.9 + qy * 0.7)
    c = mix(c, white, smoothstep(0.74, 0.92, heat_n) * (0.55 + 0.45 * pulse))
    # Crust: dark plates where crust_n is high, a bright seam just around them.
    rim = smoothstep(0.48, 0.54, crust_n) * (1 - smoothstep(0.54, 0.58, crust_n))
    c = mix(c, molten_hi, rim * 0.6)
    crust = smoothstep(0.56, 0.60, crust_n)
    dark = mix(np.array([0.30, 0.06, 0.03]), np.array([0.16, 0.035, 0.03]),
               smoothstep(0.60, 0.78, crust_n))
    c = mix(c, dark, crust)
    # A little grain per pixel, like the hand-drawn tiles have.
    grain = hash2(np.floor(fx * PX) + 7, np.floor(fy * PX) + 13)
    return c * (0.94 + 0.12 * grain)[..., None]


def render(w, h, t, side, shade=1.0):
    ys, xs = np.mgrid[0:h * PX, 0:w * PX]
    fx = (xs + 0.5) / PX
    fy = (h * PX - ys - 0.5) / PX if side else (ys + 0.5) / PX
    c = lava(fx, fy, t, side) * shade
    img = (np.clip(c, 0, 1) * 255).astype(np.uint8)
    return Image.fromarray(img).resize((w * PX * 4, h * PX * 4), Image.NEAREST)


if __name__ == "__main__":
    out_path = sys.argv[1]
    times = [0.0, 4.0, 8.0]
    tops = [render(6, 4, t, False) for t in times]
    sides = [render(6, 2, t, True, 0.80) for t in times]
    W = tops[0].width
    H = tops[0].height + sides[0].height
    out = Image.new("RGB", (W * 3 + 40, H), (30, 30, 30))
    for i in range(3):
        out.paste(tops[i], (i * (W + 20), 0))
        out.paste(sides[i], (i * (W + 20), tops[0].height))
    out.save(out_path)
