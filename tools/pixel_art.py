"""Shared drawing for the tile generators: shapes shaded as pixel art.

Every shape is a mask (which pixels it covers), and sculpt() turns a mask into
shaded pixels: a dark outline, a rounded edge lit from the upper left, and a
handful of flat tones between. Drawing everything through it keeps one light
and one outline over all the art. Requires Pillow.
"""

import math

from PIL import Image, ImageChops, ImageDraw

TILE = 32
SS = 8  # masks are drawn this much bigger, then cut down to whole pixels


def mixed(a, b, t):
    return tuple(max(0, min(255, round(x + (y - x) * t))) for x, y in zip(a, b))


def ramp(base):
    """Six tones round a colour: outline, shadow, dim, base, light, shine.
    Shadows lean cool and lights lean warm."""
    cool, warm = (24, 14, 44), (255, 250, 222)
    gloss = min(1.0, 0.3 + max(base) / 255 * 0.8)  # dark things shine less
    return [mixed(base, cool, 0.74), mixed(base, cool, 0.46), mixed(base, cool, 0.22), tuple(base),
            mixed(base, warm, 0.36 * gloss), mixed(base, warm, 0.74 * gloss)]


def blank():
    return Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))


def _mask(paint):
    big = Image.new("L", (TILE * SS, TILE * SS), 0)
    paint(ImageDraw.Draw(big))
    return big.resize((TILE, TILE), Image.Resampling.BOX).point(lambda v: 255 if v >= 120 else 0)


def _up(points):
    return [((x + 0.5) * SS, (y + 0.5) * SS) for x, y in points]


def poly(*points):
    return _mask(lambda d: d.polygon(_up(points), fill=255))


def oval(cx, cy, rx, ry=None):
    ry = rx if ry is None else ry
    (x0, y0), (x1, y1) = _up([(cx - rx, cy - ry), (cx + rx, cy + ry)])
    return _mask(lambda d: d.ellipse([x0, y0, x1, y1], fill=255))


def curve(points, steps=10):
    """A smooth line through the points (Catmull-Rom)."""
    p = [points[0], *points, points[-1]]
    out = []
    for i in range(1, len(p) - 2):
        for s in range(steps):
            t = s / steps
            out.append(tuple(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t +
                                    (3 * b - a - 3 * c + d) * t ** 3)
                             for a, b, c, d in zip(p[i - 1], p[i], p[i + 1], p[i + 2])))
    return out + [points[-1]]


def stroke(points, width, end=None):
    """A line, `width` wide at its start and `end` wide at its end."""
    end = width if end is None else end

    def paint(d):
        n = len(points) - 1
        for i in range(n):
            (x0, y0), (x1, y1) = points[i], points[i + 1]
            steps = max(1, int(math.dist(points[i], points[i + 1]) * 4))
            for s in range(steps + 1):
                t = s / steps
                r = (width + (end - width) * (i + t) / n) / 2 * SS
                x, y = _up([(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t)])[0]
                d.ellipse([x - r, y - r, x + r, y + r], fill=255)
    return _mask(paint)


def rect(x0, y0, x1, y1):
    m = Image.new("L", (TILE, TILE), 0)
    ImageDraw.Draw(m).rectangle([x0, y0, x1, y1], fill=255)
    return m


def join(*masks):
    out = masks[0]
    for m in masks[1:]:
        out = ImageChops.lighter(out, m)
    return out


def cut(a, b):
    return ImageChops.subtract(a, b)


def both(a, b):
    return ImageChops.darker(a, b)


def mirror(img):
    return img.transpose(Image.Transpose.FLIP_LEFT_RIGHT)


def _depth(mask):
    """How far each pixel is from the outside, to about a pixel."""
    px = mask.load()
    n = TILE + 2
    d = [[0.0] * n for _ in range(n)]
    for y in range(TILE):
        for x in range(TILE):
            d[y + 1][x + 1] = 99.0 if px[x, y] else 0.0
    s = math.sqrt(2)
    for y in range(1, n - 1):
        for x in range(1, n - 1):
            d[y][x] = min(d[y][x], d[y][x - 1] + 1, d[y - 1][x] + 1, d[y - 1][x - 1] + s, d[y - 1][x + 1] + s)
    for y in range(n - 2, 0, -1):
        for x in range(n - 2, 0, -1):
            d[y][x] = min(d[y][x], d[y][x + 1] + 1, d[y + 1][x] + 1, d[y + 1][x + 1] + s, d[y + 1][x - 1] + s)
    return d


def sculpt(mask, tones, bevel=4.0, outline=True, shine=True):
    """Shade a mask. `bevel` is how far in its edge curves: small for a plate,
    large for a ball. Pass a colour or a ramp()."""
    if not isinstance(tones, list):
        tones = ramp(tones)
    d = _depth(mask)
    h = [[math.sqrt(max(0.0, 1 - (1 - min(v, bevel) / bevel) ** 2)) * bevel for v in row] for row in d]
    img = blank()
    out = img.load()
    for y in range(1, TILE + 1):
        for x in range(1, TILE + 1):
            if not d[y][x]:
                continue
            gx, gy = (h[y][x + 1] - h[y][x - 1]) / 2, (h[y + 1][x] - h[y - 1][x]) / 2
            lit = (0.5 * gx + 0.66 * gy + 0.74) / math.sqrt(gx * gx + gy * gy + 1)
            if outline and d[y][x] <= 1:
                # The outline eases off where the light falls on it.
                c = mixed(tones[0], tones[1], 0.6) if lit > 0.9 else tones[0]
            elif lit > 0.97 and shine:
                c = tones[5]
            else:
                c = tones[4] if lit > 0.84 else tones[3] if lit > 0.6 else tones[2] if lit > 0.3 else tones[1]
            out[x - 1, y - 1] = tuple(c) + (255,)
    return img


def flat(mask, colour):
    img = blank()
    img.paste(tuple(colour) + (255,), mask=mask)
    return img


def stack(*layers):
    img = blank()
    for layer in layers:
        img.alpha_composite(layer)
    return img


def dots(img, colour, *points):
    """Single pixels, only where there's already something to mark."""
    px = img.load()
    for x, y in points:
        if 0 <= x < TILE and 0 <= y < TILE and px[x, y][3]:
            px[x, y] = tuple(colour) + (255,)
    return img


def inside(img, layer):
    """`layer` kept to what `img` already covers, but not over its outline."""
    a = img.getchannel("A")
    core = blank().getchannel("A")
    d = _depth(a)
    px = core.load()
    for y in range(TILE):
        for x in range(TILE):
            px[x, y] = 255 if d[y + 1][x + 1] > 1 else 0
    clipped = blank()
    clipped.paste(layer, mask=both(core, layer.getchannel("A")))
    return stack(img, clipped)
