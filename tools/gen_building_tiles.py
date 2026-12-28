#!/usr/bin/env python3
"""Draw the building-block tiles into rows 2 and up of res/block_atlas.png.

A few cells of the hand-painted rows 0 and 1 are drawn here too (PAINTED_ROWS).

The atlas is 512x512 with 32 px tiles (16x16). The tiles listed in TILES
below fill it in order from row 2, sixteen to a row (see cell());
inc/block/block_data.hpp points each block at its cell. Every tile is drawn from a fixed seed, so running this again
produces the same image.

Only empty cells are written. Pass --force to redraw cells that already hold
art (for example after tweaking a colour here), which overwrites any
hand-painted version. --only NAME... draws just the named tiles (such as
glow_crystal), over whatever their cells hold. With --png-dir DIR, each tile is also saved as
DIR/<name>.png, which tools/png_to_xcf.py turns into the GIMP sources in
assets/blocks/.

Requires Pillow. Usage: python3 tools/gen_building_tiles.py [--force] [--only NAME...] [--png-dir DIR]
"""

import argparse
import math
import random
from pathlib import Path

from PIL import Image, ImageDraw

from pixel_art import (blank, curve, cut, dots, flat, inside, join, mixed, oval, poly, ramp, rect,
                       sculpt, stack, stroke)

TILE = 32
ROW = 2
ATLAS = Path(__file__).resolve().parent.parent / "res" / "block_atlas.png"


def clamp(v):
    return max(0, min(255, int(v)))


def shade(rgb, d):
    return tuple(clamp(c + d) for c in rgb)


def new_tile():
    return Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))


def pixels(img):
    px = img.load()
    assert px is not None
    return px


def planks(base, rng):
    """Four boards with grain, dark seams and staggered butt joints."""
    img = new_tile()
    px = pixels(img)
    for board in range(4):
        y0 = board * 8
        tone = shade(base, rng.randint(-10, 10))
        joint = rng.randint(6, 26)
        for y in range(y0, y0 + 8):
            streak = rng.randint(-6, 6)
            for x in range(TILE):
                d = streak + rng.randint(-4, 4)
                if rng.random() < 0.06:
                    d -= 14  # a knot or a fleck of darker grain
                c = shade(tone, d)
                if y == y0 + 7:
                    c = shade(base, -45)  # seam under the board
                elif y == y0:
                    c = shade(tone, 14)  # lit top edge
                if x == joint:
                    c = shade(base, -40)
                px[x, y] = c + (255,)
    return img


def bricks(brick, mortar, rng, w=16, h=8, bevel=False):
    """A running bond: rows of bricks, every other row shifted by half."""
    img = new_tile()
    px = pixels(img)
    for row in range(TILE // h):
        y0 = row * h
        shift = (w // 2) * (row % 2)
        for col in range(-1, TILE // w + 1):
            x0 = col * w + shift
            tone = shade(brick, rng.randint(-14, 14))
            for y in range(y0, y0 + h):
                for x in range(x0, x0 + w):
                    if not 0 <= x < TILE:
                        continue
                    edge_x = x == x0 + w - 1
                    edge_y = y == y0 + h - 1
                    if edge_x or edge_y:
                        c = shade(mortar, rng.randint(-6, 6))
                    else:
                        c = shade(tone, rng.randint(-8, 8))
                        if bevel and (x == x0 or y == y0):
                            c = shade(c, 22)
                        elif bevel and (x == x0 + w - 2 or y == y0 + h - 2):
                            c = shade(c, -22)
                    px[x, y] = c + (255,)
    return img


def glass(rng):
    """A pale frame round a clear pane, with two glints across it.

    The pane is alpha 0 and everything drawn is alpha 255, so the cutout
    test in block.vert keeps the frame and drops the pane cleanly."""
    img = new_tile()
    px = pixels(img)
    frame = (196, 226, 236)
    for y in range(TILE):
        for x in range(TILE):
            if x < 2 or y < 2 or x > TILE - 3 or y > TILE - 3:
                d = 24 if (x < 1 or y < 1) else rng.randint(-6, 6)
                px[x, y] = shade(frame, d) + (255,)
    for start, length in ((6, 7), (11, 4)):
        for i in range(length):
            x, y = start + i, start + 12 - i - (start // 2)
            if 2 <= x < TILE - 2 and 2 <= y < TILE - 2:
                px[x, y] = (240, 250, 255, 255)
    return img


def colour(base, rng):
    """A flat, bright block with soft noise and a bevelled edge."""
    img = new_tile()
    px = pixels(img)
    for y in range(TILE):
        for x in range(TILE):
            c = shade(base, rng.randint(-5, 5))
            if x == 0 or y == 0:
                c = shade(c, 28)
            elif x == TILE - 1 or y == TILE - 1:
                c = shade(c, -36)
            elif x == 1 or y == 1:
                c = shade(c, 12)
            elif x == TILE - 2 or y == TILE - 2:
                c = shade(c, -16)
            px[x, y] = c + (255,)
    return img


def crystal(rng):
    """Glowing shards growing up from the bottom edge of a clear tile.

    Everything round the shards is alpha 0, so the cutout test in block.vert
    leaves only the shards. A crystal hanging from a ceiling shows this tile
    upside down (chunk_mesh.cpp), so the shards always grow out of the rock."""
    img = new_tile()
    draw = ImageDraw.Draw(img)
    # (base x, height, half width, lean, colour): back to front.
    shards = [
        (5, 14, 2, -2, (110, 225, 240)),
        (27, 13, 2, 2, (200, 150, 250)),
        (8, 18, 3, -3, (150, 110, 240)),
        (24, 16, 3, 3, (150, 110, 240)),
        (19, 23, 4, 1, (110, 225, 240)),
        (12, 27, 4, -1, (120, 235, 250)),
    ]
    by = TILE - 1
    for bx, h, w, lean, colour in shards:
        tip = (bx + lean, by - h)
        left = [(bx - w, by), (bx - w + lean, by - h + w + 1), tip, (bx, by)]
        right = [(bx, by), tip, (bx + w + lean, by - h + w + 1), (bx + w, by)]
        draw.polygon(left, fill=shade(colour, -35) + (255,))
        draw.polygon(right, fill=colour + (255,))
        draw.line([(bx, by - 1), tip], fill=(235, 250, 255, 255))
    return img


def crystal_end(rng):
    """The tips of the shards seen end-on: a few gems on a clear tile.

    The top and bottom faces of a glow crystal; see crystal()."""
    img = new_tile()
    draw = ImageDraw.Draw(img)
    # (centre x, centre y, radius, colour)
    gems = [
        (10, 11, 5, (120, 235, 250)),
        (22, 9, 3, (200, 150, 250)),
        (21, 22, 5, (150, 110, 240)),
        (8, 24, 3, (110, 225, 240)),
    ]
    for cx, cy, r, colour in gems:
        diamond = [(cx, cy - r), (cx + r, cy), (cx, cy + r), (cx - r, cy)]
        draw.polygon(diamond, fill=shade(colour, -35) + (255,))
        draw.polygon([(cx, cy - r), (cx + r, cy), (cx, cy)], fill=colour + (255,))
        draw.point((cx, cy), fill=(235, 250, 255, 255))
    return img


def table_top(rng):
    """A worktop: oak boards inside a darker frame, scored with a three-by-three grid."""
    img = planks((166, 128, 82), rng)
    frame = cut(rect(0, 0, 31, 31), rect(4, 4, 27, 27))
    img = stack(img, sculpt(frame, (112, 76, 42), 2))
    for i in (8, 13, 18, 23):
        img = stack(img, flat(join(rect(i, 8, i, 23), rect(8, i, 23, i)), (92, 60, 34)))
    for i in (9, 14, 19):
        img = stack(img, flat(rect(9, i, 22, i), (196, 156, 104)))
        for x in (13, 18):
            img = dots(img, (92, 60, 34), (x, i))
    return img


def table_side(rng):
    """Boards with legs at the corners, and a hammer and a saw hung on them."""
    img = planks((150, 114, 72), rng)
    frame = cut(rect(0, 0, 31, 31), rect(4, 6, 27, 31))
    img = stack(img, sculpt(frame, (112, 76, 42), 2), flat(rect(4, 6, 27, 6), (70, 46, 30)))
    steel = (188, 194, 206)
    img = stack(img, sculpt(rect(8, 12, 11, 28), (176, 120, 64), 2),       # hammer
                sculpt(poly((5, 9), (13, 9), (15, 11), (13, 13), (5, 13)), (150, 156, 170), 2))
    blade = sculpt(poly((18, 14), (25, 14), (25, 28), (22, 28)), steel, 1.5)
    for i, y in enumerate(range(16, 28, 2)):                                # its teeth
        blade.putpixel((18 + (i * 2 + 1) // 3, y), (0, 0, 0, 0))
    grip = cut(rect(17, 8, 26, 14), rect(20, 10, 23, 11))
    return stack(img, blade, sculpt(grip, (164, 74, 50), 2))


def furnace_body(rng):
    """Rough stone blocks: the furnace's top and the frame round its mouth."""
    img = bricks((122, 122, 126), (78, 78, 82), rng, w=8, h=8, bevel=True)
    return img


def furnace_top(rng):
    img = furnace_body(rng)
    px = pixels(img)
    for y in range(10, 22):  # a grate over the fire
        for x in range(10, 22):
            px[x, y] = (40, 38, 40, 255) if (x + y) % 3 else (70, 66, 64, 255)
    return img


def furnace_side(rng, lit):
    img = furnace_body(rng)
    px = pixels(img)
    # The mouth: an arch in the lower half, dark inside, embers when lit.
    for y in range(14, 28):
        for x in range(7, 25):
            dx = (x - 15.5) / 9.0
            if y < 20 and dx * dx + ((y - 20) / 6.0) ** 2 > 1.0:
                continue
            edge = y == 14 or x in (7, 24) or y == 27
            if edge:
                px[x, y] = (60, 58, 60, 255)
            elif not lit:
                px[x, y] = shade((24, 22, 24), rng.randint(-4, 4)) + (255,)
            else:
                heat = (y - 14) / 13.0  # hotter at the bottom
                flick = rng.randint(-20, 20)
                px[x, y] = (clamp(230 + flick * 0.3), clamp(90 + 140 * heat + flick),
                            clamp(20 + 40 * heat), 255)
    return img


def chest_wood(base, frame, rng):
    """Boards inside a darker frame: the body of a chest."""
    img = planks(base, rng)
    px = pixels(img)
    for y in range(TILE):
        for x in range(TILE):
            if x < 2 or y < 2 or x > TILE - 3 or y > TILE - 3:
                px[x, y] = shade(frame, rng.randint(-6, 6) + (12 if x == 0 or y == 0 else 0)) + (255,)
    return img


def chest_top(rng):
    return chest_wood((150, 112, 66), (86, 58, 30), rng)


def chest_side(rng):
    img = chest_wood((150, 112, 66), (86, 58, 30), rng)
    draw = ImageDraw.Draw(img)
    draw.rectangle([2, 11, 29, 12], fill=(70, 46, 22, 255))       # the lid's edge
    draw.rectangle([13, 9, 18, 16], fill=(168, 168, 176, 255))    # latch
    draw.rectangle([13, 9, 18, 9], fill=(214, 214, 222, 255))
    draw.rectangle([15, 13, 16, 14], fill=(60, 60, 66, 255))
    return img


GOLD, GOLD_DARK, GOLD_LIGHT = (222, 176, 52), (140, 100, 20), (255, 228, 120)


def gold_bands(img, horizontal):
    """Gold straps across a treasure chest."""
    px = pixels(img)
    for i in range(TILE):
        for b in (5, 26):
            for w in range(3):
                x, y = (i, b + w) if horizontal else (b + w, i)
                px[x, y] = (GOLD_LIGHT if w == 0 else GOLD if w == 1 else GOLD_DARK) + (255,)


def treasure_top(rng):
    img = chest_wood((84, 50, 30), (44, 26, 14), rng)
    gold_bands(img, horizontal=False)
    return img


def treasure_side(rng):
    img = chest_wood((84, 50, 30), (44, 26, 14), rng)
    gold_bands(img, horizontal=False)
    draw = ImageDraw.Draw(img)
    draw.rectangle([2, 11, 29, 12], fill=(36, 20, 10, 255))       # the lid's edge
    draw.rectangle([11, 9, 20, 19], fill=GOLD + (255,), outline=GOLD_DARK + (255,))  # lock plate
    draw.rectangle([12, 10, 19, 10], fill=GOLD_LIGHT + (255,))
    draw.ellipse([14, 12, 17, 15], fill=(30, 18, 8, 255))         # keyhole
    draw.rectangle([15, 15, 16, 17], fill=(30, 18, 8, 255))
    return img


def lamp(rng):
    """Four glowing panes in a dark iron frame, brightest in the middle."""
    img = new_tile()
    px = pixels(img)
    iron = (58, 52, 50)
    for y in range(TILE):
        for x in range(TILE):
            bar = x < 3 or y < 3 or x > TILE - 4 or y > TILE - 4
            bar = bar or 15 <= x <= 16 or 15 <= y <= 16
            if bar:
                c = shade(iron, rng.randint(-6, 6))
                if x in (0, 15) or y in (0, 15):
                    c = shade(c, 18)
            else:
                dist = abs(x - 15.5) + abs(y - 15.5)
                glow = 255 - dist * 3.2
                c = (clamp(glow + 10), clamp(glow * 0.86), clamp(glow * 0.42 + 20))
                c = shade(c, rng.randint(-5, 5))
            px[x, y] = c + (255,)
    return img


DOOR_WOOD = (150, 116, 74)  # oak planks


def door_face(rng, top):
    """Upright boards in a frame, strapped with iron: a window up top, a handle lower down.

    The window is alpha 0 (like glass, the cutout test drops it), so you can
    see out of a closed door."""
    img = new_tile()
    px = pixels(img)
    for x in range(TILE):
        tone = shade(DOOR_WOOD, (x // 8 % 2) * 8 - 4)
        for y in range(TILE):
            c = shade(tone, rng.randint(-5, 5))
            if x % 8 == 0:
                c = shade(DOOR_WOOD, -40)  # seam between boards
            elif x % 8 == 1:
                c = shade(tone, 16)        # and the next board's lit edge
            if x < 3 or x > TILE - 4 or (y < 3 and top) or (y > TILE - 4 and not top):
                c = shade(DOOR_WOOD, -24 + rng.randint(-4, 4))  # the frame
                if x in (0, TILE - 3) or (y == 0 and top):
                    c = shade(DOOR_WOOD, -4)
                elif x in (2, TILE - 1) or (y == 2 and top):
                    c = shade(DOOR_WOOD, -48)
            px[x, y] = c + (255,)
    iron = (104, 108, 122)
    strap = 26 if top else 20
    img = stack(img, sculpt(rect(1, strap, 30, strap + 3), iron, 2))
    img = dots(img, (206, 212, 224), *[(x, strap + 1) for x in (4, 12, 20, 27)])
    px = pixels(img)
    if top:
        img = stack(img, sculpt(rect(6, 6, 25, 23), shade(DOOR_WOOD, -30), 2))
        px = pixels(img)
        for y in range(8, 22):
            for x in range(8, 24):
                if x in (15, 16) or y in (14, 15):  # the bars
                    px[x, y] = shade(DOOR_WOOD, -58 if x == 16 or y == 15 else -30) + (255,)
                else:
                    px[x, y] = (0, 0, 0, 0)
    else:
        # A brass handle on an iron plate, on the side away from the hinge.
        img = stack(img, sculpt(rect(21, 1, 27, 12), iron, 2), sculpt(rect(19, 4, 25, 7), (240, 190, 62), 2))
    return img


def door_edge(rng):
    """The panel's thin edges: end grain, darker than its faces."""
    img = new_tile()
    px = pixels(img)
    for y in range(TILE):
        for x in range(TILE):
            px[x, y] = shade(DOOR_WOOD, -16 + rng.randint(-6, 6)) + (255,)
    return img


def bed_frame(rng):
    """The bed's wooden frame: dark boards running along it."""
    img = new_tile()
    px = pixels(img)
    wood = (120, 84, 50)
    for y in range(TILE):
        tone = shade(wood, ((y // 8) % 2) * 8 - 4)
        for x in range(TILE):
            c = shade(tone, rng.randint(-5, 5))
            if y % 8 == 0:
                c = shade(wood, -34)  # seam between boards
            px[x, y] = c + (255,)
    return img


def bed_pillow(rng):
    """A plump white pillow, puffed in the middle and creased at the edges."""
    img = new_tile()
    px = pixels(img)
    for y in range(TILE):
        for x in range(TILE):
            dx, dy = abs(x - 15.5) / 15.5, abs(y - 15.5) / 15.5
            puff = 1.0 - max(dx, dy) ** 3
            c = shade((214, 214, 218), puff * 34 + rng.randint(-3, 3))
            if x in (0, TILE - 1) or y in (0, TILE - 1):
                c = shade((214, 214, 218), -40)
            px[x, y] = c + (255,)
    return img


def blanket(base, rng):
    """A quilted blanket in one colour.

    Plain all over: the top face isn't turned with the bed, so a band at one
    edge would sit on a different side for each facing."""
    img = new_tile()
    px = pixels(img)
    for y in range(TILE):
        for x in range(TILE):
            c = shade(base, rng.randint(-5, 5))
            if (x % 8 == 4 and y % 2 == 0) or (y % 8 == 4 and x % 2 == 0):
                c = shade(base, -26)  # quilting stitches
            px[x, y] = c + (255,)
    return img


# ─── Farming ─────────────────────────────────────────────────────────────

FARMLAND_DRY = (150, 108, 70)
FARMLAND_WET = (92, 62, 40)


def farmland_top(base):
    """Tilled soil: rounded ridges and furrows running across, darker once wet."""
    def draw(rng):
        img = new_tile()
        px = pixels(img)
        rise = (12, 24, 14, 4, -6, -20, -38, -22)
        for y in range(TILE):
            for x in range(TILE):
                crumb = rng.choice((-16, 14)) if rng.random() < 0.09 else 0
                px[x, y] = shade(base, rise[y % 8] + crumb + rng.randint(-4, 4)) + (255,)
        return img
    return draw


def farmland_side(base):
    """The hand-painted dirt, under a tilled crust that hangs over it a little."""
    def draw(rng):
        img = tile_at(2, 0)
        px = pixels(img)
        hang = [rng.choice((4, 5, 5, 6, 7)) for _ in range(12)]
        for x in range(TILE):
            depth = hang[x // 3]
            for y in range(depth + 1):
                c = shade(base, (20 if y == 0 else 4) + rng.randint(-8, 8))
                px[x, y] = (shade(base, -42) if y == depth else c) + (255,)
        return img
    return draw


def crop_top(rng):
    """All clear: a crop is only seen from the side."""
    return new_tile()


def soft(colour):
    """A ramp whose outline is only a deep shade of the colour itself: a plant
    is many thin parts, and black round each would read as soot."""
    t = ramp(colour)
    return [mixed(colour, (16, 26, 30), 0.52), mixed(colour, (16, 30, 34), 0.34)] + t[2:]


def blade(points, width, colour, tip=1.0):
    """A blade of grass or a stem: lit down its left side, no outline."""
    t = soft(colour)
    pts = curve(points, 6)
    lit = [(x - 0.5, y) for x, y in pts]
    return stack(flat(stroke(pts, width, tip), t[1]), flat(stroke(lit, width - 1, 0.8), t[4 if width > 2 else 3]))


def frond(x, y, dx, dy, colour, fat=3.4):
    """A pointed leaf from (x, y) out to (x + dx, y + dy)."""
    n = math.hypot(dx, dy)
    ox, oy = -dy / n * fat / 2, dx / n * fat / 2
    mx, my = x + dx * 0.45, y + dy * 0.45
    return sculpt(poly((x, y), (mx + ox, my + oy), (x + dx, y + dy), (mx - ox, my - oy)), soft(colour), 2, shine=False)


def wheat(stage):
    """Wheat: thin green shoots that grow tall and turn gold with ears of grain."""
    def draw_tile(rng):
        img = new_tile()
        height = [7, 13, 19, 23][stage]
        green, gold = (96, 176, 58), (218, 176, 68)
        for i, x in enumerate((4, 9, 14, 19, 24, 28)):
            h = height - (i * 3 % 5)
            lean = (-1, 1, 0, -1, 1, 0)[i]
            stem = gold if stage == 3 else shade(green, rng.randint(-14, 10))
            y = TILE - 1 - h
            img = stack(img, blade([(x, 32), (x, 24 if h > 8 else 29), (x + lean, y)], 2, stem))
            if stage in (1, 2):
                img = stack(img, blade([(x, 26), (x + 3 - i % 2 * 6, 21)], 2, green))
            if stage >= 2:  # an ear of grain, green until ripe
                ear = (240, 200, 88) if stage == 3 else (168, 200, 88)
                e = sculpt(stroke([(x + lean, y + 5), (x + lean, y - 2)], 4.4, 3), soft(ear), 2.5)
                e = dots(e, soft(ear)[1], *[(x + lean + k % 2, y - 1 + k * 2) for k in range(4)])
                img = stack(img, e)
                if stage == 3:  # its beard
                    img = stack(img, flat(rect(x + lean, max(0, y - 6), x + lean, y - 4), (236, 206, 120)))
        return img
    return draw_tile


def carrot(stage):
    """Carrots: feathery green tops, with orange shoulders showing once ripe."""
    def draw_tile(rng):
        img = new_tile()
        height = [6, 11, 16, 19][stage]
        for i, x in enumerate((6, 16, 26)):
            base = 26 if stage == 3 else 32
            top = TILE - height
            if stage == 3:
                img = stack(img, sculpt(poly((x - 4, 27), (x - 2, 25), (x + 2, 25), (x + 4, 27), (x + 3, 34), (x - 3, 34)),
                                        soft((244, 128, 36)), 3))
            for lean in (-4, 4, 0):
                green = shade((78, 168, 62), rng.randint(-12, 12))
                tip = (x + lean, top + abs(lean) // 2 + i % 2)
                img = stack(img, blade([(x, base), (x + lean * 0.3, (base + tip[1]) / 2), tip], 2, green))
                if stage:
                    for f in (0.45, 0.75):  # feathering
                        fx, fy = x + lean * f, base + (tip[1] - base) * f
                        img = stack(img, flat(stroke([(fx - 2, fy - 1), (fx, fy + 0.5), (fx + 2, fy - 1)], 1), soft(green)[4]))
        return img
    return draw_tile


def strawberry(stage):
    """Strawberries: a low leafy bush, then white flowers, then red berries."""
    def draw_tile(rng):
        img = new_tile()
        reach = [5, 8, 11, 12][stage]
        for i, x in enumerate((5, 26, 11, 21, 16)):
            for side in (-1, 1, 0):
                y = 31 - reach + abs(side) * 3 + i % 3
                green = shade((66, 152, 58), rng.randint(-16, 12))
                img = stack(img, blade([(x, 32), (x + side * 3, y)], 1.4, shade(green, -20)),
                            sculpt(oval(x + side * 3.4, y, 3 if stage else 2.2, 2.4 if stage else 1.8), soft(green), 2.4, shine=False))
        if stage == 2:
            for x, y in ((7, 19), (18, 17), (26, 21)):
                img = stack(img, bloom(x, y, 3.4, (250, 250, 244), (250, 204, 60), 5))
        if stage == 3:
            for x, y in ((6, 24), (15, 27), (25, 23), (20, 21)):
                berry = sculpt(poly((x - 3, y - 2), (x, y - 3), (x + 3, y - 2), (x + 2.5, y + 1), (x, y + 4), (x - 2.5, y + 1)),
                               soft((230, 40, 54)), 3)
                berry = dots(berry, (255, 224, 130), (x - 1, y), (x + 1, y + 1))
                img = stack(img, berry, flat(rect(x - 1, y - 3, x + 1, y - 3), (120, 196, 84)))
        return img
    return draw_tile


def tall_grass(rng):
    """Blades of grass leaning this way and that, the tall ones behind."""
    img = new_tile()
    for back in (True, False):
        for x in range(3 if back else 1, TILE - 1, 5):
            h = rng.randint(17, 25) if back else rng.randint(9, 16)
            lean = rng.choice((-5, -3, 3, 5))
            green = shade((74, 142, 52) if back else (104, 180, 66), rng.randint(-10, 10))
            img = stack(img, blade([(x, 32), (x + lean * 0.2, 32 - h * 0.6), (x + lean, 32 - h)], 2.8, green, 0.9))
    return img


def bloom(cx, cy, r, petal, centre, petals, ragged=False):
    """An open flower: a ring of petals round a centre."""
    t = soft(petal)
    size = r * (0.62 if petals <= 5 else 0.44)
    img = blank()
    if petals <= 5 and r > 4:  # broad petals: one shape, creased where they meet
        spokes = [math.radians(-90 + 72 * i) for i in range(5)]
        img = sculpt(join(*[oval(cx + r * 0.56 * math.cos(a), cy + r * 0.56 * math.sin(a), r * 0.52) for a in spokes]),
                     t[:3] + [t[3], mixed(t[3], t[4], 0.6), t[4]], 2.4)
        for a in spokes:
            b = a + math.radians(36)
            img = inside(img, flat(stroke([(cx, cy), (cx + r * 0.8 * math.cos(b), cy + r * 0.8 * math.sin(b))], 1), t[1]))
            img = inside(img, flat(stroke([(cx + r * 0.5 * math.cos(a), cy + r * 0.5 * math.sin(a)),
                                           (cx + r * 0.7 * math.cos(a), cy + r * 0.7 * math.sin(a))], 1), t[4]))
        petals = 0
    for i in range(petals):
        a = math.radians(-90 + 360 / petals * i)
        x, y = cx + (r - size) * math.cos(a), cy + (r - size) * math.sin(a)
        img = stack(img, sculpt(oval(x, y, size), t, size + 0.5))
        if ragged:
            img = stack(img, flat(rect(round(cx + r * math.cos(a)), round(cy + r * math.sin(a)),
                                       round(cx + r * math.cos(a)), round(cy + r * math.sin(a))), t[4]))
    x, y = round(cx), round(cy)
    img = stack(img, flat(rect(x - 1, y - 1, x + (1 if r > 4 else 0), y + (1 if r > 4 else 0)), centre))
    return dots(img, shade(centre, 40), (x - 1, y - 1))


def flower(petal, centre, kind="round"):
    """Three stems with leaves and a bloom on each: round, a daisy, a ragged
    cornflower, a tulip cup, a spike, or two big hibiscus."""
    def draw_tile(rng):
        img = new_tile()
        stem = (74, 156, 58)
        heads = ((9, 13), (23, 9), (16, 19)) if kind != "big" else ((11, 9), (21, 19))
        for i, (x, y) in enumerate(heads):
            foot = 16 + (x - 16) * 0.55
            img = stack(img, blade([(foot, 32), ((foot + x) / 2, 25), (x, y)], 2.4, stem, 1.6))
            side = -1 if x < 16 else 1
            img = stack(img, frond(foot, 30, side * (7 if i < 2 else -6), -7 + i, stem, 3.6))
        for i, (x, y) in enumerate(heads):
            if kind == "tulip":
                cup = sculpt(poly((x - 4, y - 5), (x - 2, y - 3), (x, y - 6), (x + 2, y - 3), (x + 4, y - 5),
                                  (x + 4, y + 1), (x + 2, y + 4), (x - 2, y + 4), (x - 4, y + 1)), soft(petal), 4)
                img = stack(img, inside(cup, flat(rect(x, y - 3, x, y + 2), soft(petal)[2])))
            elif kind == "spike":
                for k in range(6):
                    w = 1.6 + min(k, 3) * 0.4
                    img = stack(img, sculpt(oval(x + (k % 2 - 0.5), y - 6 + k * 2.2, w), soft(shade(petal, 12 - k * 5)), 2))
            elif kind == "big":
                b = bloom(x, y, 9, petal, shade(petal, -70), 5)
                img = stack(img, b, flat(stroke([(x, y), (x + 3, y - 4)], 1.6), centre))
            elif kind == "daisy":
                img = stack(img, bloom(x, y, 5.2, petal, centre, 8))
            else:
                img = stack(img, bloom(x, y, 5.6 if kind == "round" else 5, petal, centre, 6 if kind == "ragged" else 5, kind == "ragged"))
        return img
    return draw_tile


def fern(rng):
    """Arching fronds, each a rib with leaflets either side that shorten to its tip."""
    img = new_tile()
    for tip, bend in (((3, 13), (8, 12)), ((29, 14), (24, 12)), ((8, 5), (12, 13)), ((24, 6), (20, 14)), ((16, 9), (15, 20))):
        green = shade((58, 142, 66), rng.randint(-14, 14))
        t = soft(green)
        rib = curve([(16, 32), bend, tip], 8)
        for i in range(3, len(rib) - 1, 2):
            x, y = rib[i]
            w = 1 + 3.4 * (1 - i / len(rib))
            img = stack(img, flat(stroke([(x - w, y - 1), (x, y + 0.6)], 1.2), t[4]),
                        flat(stroke([(x + w, y - 1), (x, y + 0.6)], 1.2), t[2]))
        img = stack(img, flat(stroke(rib, 1.3, 0.9), t[1]))
    return img


def mushroom(cap, spots):
    def draw_tile(rng):
        img = new_tile()
        for x, y, w in ((22, 21, 5.4), (11, 15, 8.4)):
            stem = sculpt(poly((x - w * 0.24, y), (x + w * 0.24, y), (x + w * 0.34, 33), (x - w * 0.34, 33)),
                          soft((238, 226, 204)), 2.5)
            dome = poly(*curve([(x - w, y + 1), (x - w * 0.8, y - w * 0.6), (x, y - w), (x + w * 0.8, y - w * 0.6), (x + w, y + 1)]),
                        (x + w * 0.6, y + 2.4), (x - w * 0.6, y + 2.4))
            img = stack(img, stem, sculpt(dome, soft(cap), 5))
            if spots:
                for dx, dy in ((-0.45, -0.3), (0.1, -0.62), (0.5, -0.2)):
                    sx, sy = round(x + dx * w), round(y + dy * w)
                    big = int(w > 6)
                    img = inside(img, flat(rect(sx, sy, sx + big, sy + big), (255, 248, 238)))
        return img
    return draw_tile


def dead_bush(rng):
    """Dry, bare twigs, forking as they go up."""
    img = new_tile()
    for tip, fork in (((4, 14), (3, 21)), ((28, 13), (29, 21)), ((11, 6), (6, 9)), ((21, 7), (26, 8)), ((16, 11), (18, 5))):
        brown = shade((156, 112, 66), rng.randint(-14, 12))
        mid = (16 + (tip[0] - 16) * 0.55, 32 + (tip[1] - 32) * 0.55)
        img = stack(img, blade([(16, 32), mid, tip], 2.6, brown, 1), blade([mid, fork], 1.7, brown))
    return img


def berry_bush(ripe):
    """A round bush built up leaf by leaf, dark at the back; berries when ripe."""
    def draw_tile(rng):
        rng = random.Random("berry_bush")  # the same bush, picked or not
        img = sculpt(poly(*curve([(4, 31), (2, 22), (6, 13), (15, 9), (25, 12), (30, 21), (28, 31), (4, 31)])),
                     soft((40, 98, 48)), 6, shine=False)
        spots = [(x + rng.randint(-1, 1), y + rng.randint(-1, 1)) for y in range(12, 31, 4)
                 for x in range(4 + (y // 4 % 2) * 3, 30, 6)]
        for x, y in spots:
            if (x - 16) ** 2 / 190 + (y - 21) ** 2 / 130 > 1:
                continue
            green = shade((62, 140, 56), (21 - y) * 2 + rng.randint(-8, 8))
            img = stack(img, sculpt(oval(x, y, 3.3, 2.5), soft(green), 2.6, shine=False))
        if ripe:
            for x, y in ((9, 16), (18, 13), (24, 19), (14, 22), (6, 24), (21, 26), (12, 28)):
                img = stack(img, sculpt(oval(x, y, 2.5), soft((222, 36, 82)), 2.6))
                img = dots(img, (255, 206, 218), (x - 1, y - 1))
        return img
    return draw_tile


def shells(rng):
    """A few seashells lying on the sand, at the bottom of the tile."""
    img = new_tile()
    for x, w, c in ((7, 5, (248, 226, 204)), (26, 4, (236, 232, 222)), (17, 5.4, (244, 170, 156))):
        t = soft(c)
        s = sculpt(poly((x - 1.5, 32), (x - w, 27), (x - w * 0.6, 32 - w * 1.6), (x, 31 - w * 1.7),
                        (x + w * 0.6, 32 - w * 1.6), (x + w, 27), (x + 1.5, 32)), t, 3)
        for k in (-0.55, 0, 0.55):
            s = inside(s, flat(stroke([(x, 31), (x + k * w, 33 - w * 1.6)], 1), t[1]))
        img = stack(img, s)
    return img


def cactus_side(rng):
    """Rounded ribs, lit from the left, with a tuft of spines down each."""
    img = new_tile()
    px = pixels(img)
    green = (74, 152, 66)
    rib = (-46, -6, 14, 26, 14, 2, -10, -26)
    for y in range(TILE):
        for x in range(TILE):
            px[x, y] = shade(green, rib[x % 8] + rng.randint(-4, 4)) + (255,)
    for col in range(4):
        for y in range(3 + col % 2 * 4, TILE, 8):
            x = col * 8 + 4
            px[x, y] = (255, 250, 220, 255)
            for dx, dy in ((-1, -1), (1, -1), (0, 1)):
                px[x + dx, (y + dy) % TILE] = (224, 214, 164, 255)
            px[x, (y + 2) % TILE] = shade(green, -34) + (255,)
    return img


def cactus_top(rng):
    """The ribs run in to the middle, where the spines crowd together."""
    img = new_tile()
    px = pixels(img)
    green = (84, 162, 72)
    for y in range(TILE):
        for x in range(TILE):
            dx, dy = x - 15.5, y - 15.5
            far = max(abs(dx), abs(dy))
            wave = math.cos(math.atan2(dy, dx) * 8)
            d = 18 if wave > 0.3 else 0 if wave > -0.5 else -26
            if far > 14:
                d = -40
            elif far < 4:
                d = 30
            px[x, y] = shade(green, d + rng.randint(-4, 4)) + (255,)
    return dots(img, (255, 250, 220), (15, 13), (18, 15), (13, 16), (16, 18), (15, 5), (26, 15), (5, 16), (16, 26),
                (8, 8), (23, 8), (8, 23), (23, 23))


def coral(base, rng):
    """Packed polyps, each a raised ring round a dark mouth. It tiles: the
    pattern runs off one edge and on at the other."""
    points = []
    while len(points) < 15:
        p = (rng.uniform(0, TILE), rng.uniform(0, TILE))
        if all(wrapped(p, q) > 6.2 for q in points):
            points.append(p)
    t = soft(base)
    img = new_tile()
    px = pixels(img)
    for y in range(TILE):
        for x in range(TILE):
            near = sorted((wrapped((x, y), p), p) for p in points)
            d, (cx, cy) = near[0]
            ox, oy = (x - cx + 16) % 32 - 16, (y - cy + 16) % 32 - 16
            if d < 1:
                c = t[2]
            elif near[1][0] - d < 1.1:
                c = t[1]
            elif d < 3.4:
                c = t[5] if ox + oy < -2 else t[4] if ox + oy < 1 else t[3]
            else:
                c = t[3] if ox + oy < 0 else t[2]
            px[x, y] = shade(c, rng.randint(-4, 4)) + (255,)
    return img


def wrapped(p, q):
    """The distance between two points of a tile that repeats."""
    return math.hypot(*((a - b + 16) % 32 - 16 for a, b in zip(p, q)))


def torch(rng):
    """A stick with a flame on top, in the middle of a clear tile."""
    img = stack(sculpt(rect(14, 13, 17, 31), (156, 106, 58), 2), sculpt(rect(13, 12, 18, 16), (74, 58, 54), 2))
    fire = [(214, 78, 20), (240, 112, 24), (250, 148, 32), (255, 184, 50), (255, 214, 90), (255, 240, 160)]
    img = stack(img, sculpt(poly(*curve([(12, 10), (13, 6), (16, 1), (17, 5), (19.5, 8), (18.5, 12), (15.5, 14), (12, 10)])), fire, 3))
    return stack(img, flat(poly((14, 10), (15.5, 6), (17, 9), (16.5, 12), (14.5, 12)), (255, 244, 176)),
                 flat(rect(15, 10, 16, 11), (255, 255, 236)))


def ladder(rng):
    """Two wooden rails with four rungs, clear between them."""
    img = new_tile()
    px = pixels(img)
    wood, dark = (150, 108, 62), (104, 72, 40)

    def plank(x0, y0, x1, y1):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                edge = x in (x0, x1) or y in (y0, y1)
                base = dark if edge else wood
                px[x, y] = shade(base, rng.randint(-8, 8)) + (255,)

    for y in (3, 11, 19, 27):
        plank(5, y, 26, y + 2)
    plank(3, 0, 7, 31)
    plank(24, 0, 28, 31)
    return img


TNT_RED = (200, 46, 40)
TNT_PAPER = (232, 224, 204)
# "TNT" in a 5-high pixel font, drawn at 2x across the side's paper band.
TNT_LETTERS = {
    "T": ["###", ".#.", ".#.", ".#.", ".#."],
    "N": ["#..#", "##.#", "#.##", "#..#", "#..#"],
}


def tnt_sticks(px, rng, y0, y1):
    """Red sticks side by side, with dark seams between them."""
    for y in range(y0, y1):
        for x in range(TILE):
            seam = x % 8 == 0
            px[x, y] = shade(TNT_RED, rng.randint(-10, 6) - (46 if seam else 0)) + (255,)


def tnt_side(rng):
    """Red sticks with a paper band round the middle saying TNT."""
    img = new_tile()
    px = pixels(img)
    tnt_sticks(px, rng, 0, TILE)
    for y in range(10, 22):
        for x in range(TILE):
            edge = y in (10, 21)
            px[x, y] = shade(TNT_PAPER, rng.randint(-8, 4) - (40 if edge else 0)) + (255,)
    x0 = 4
    for ch in "TNT":
        for row, line in enumerate(TNT_LETTERS[ch]):
            for col, on in enumerate(line):
                if on != "#":
                    continue
                for dy in range(2):
                    for dx in range(2):
                        px[x0 + col * 2 + dx, 11 + row * 2 + dy] = (36, 30, 28, 255)
        x0 += len(TNT_LETTERS[ch][0]) * 2 + 2
    return img


def tnt_ends(rng, dim):
    """The round ends of the sticks, four by four."""
    img = flat(rect(0, 0, 31, 31), shade(TNT_RED, -96))
    for y in range(4, TILE, 8):
        for x in range(4, TILE, 8):
            img = stack(img, sculpt(poly((x - 2, y - 4), (x + 1, y - 4), (x + 3, y - 2), (x + 3, y + 1), (x + 1, y + 3),
                                         (x - 2, y + 3), (x - 4, y + 1), (x - 4, y - 2)), shade(TNT_RED, dim), 2),
                        flat(rect(x - 1, y - 1, x, y), shade(TNT_PAPER, dim - 24)))
    return img


def tnt_top(rng):
    """The sticks' ends seen from above, with the fuse curling out of the middle."""
    img = stack(tnt_ends(rng, 0), sculpt(oval(15.5, 15.5, 5.5), (74, 64, 62), 3),
                sculpt(stroke(curve([(15, 16), (18, 12), (22, 13), (23, 9)]), 2.6), (224, 212, 184), 2))
    return stack(img, flat(rect(23, 8, 24, 9), (255, 196, 70)))


def tnt_bottom(rng):
    """The sticks' ends from below: no fuse."""
    return tnt_ends(rng, -14)


def cake_top(rng):
    """White icing with a piped edge and five strawberries."""
    icing = (250, 245, 240)
    img = new_tile()
    px = pixels(img)
    for y in range(TILE):
        for x in range(TILE):
            px[x, y] = shade(icing, rng.randint(-5, 2)) + (255,)
    for i in range(2, TILE, 4):  # the piping
        for x, y in ((i, 1.5), (i, 29.5), (1.5, i), (29.5, i)):
            img = stack(img, sculpt(oval(x, y, 2.4), [(214, 168, 176), (232, 196, 202), (246, 214, 220), (252, 230, 234),
                                                      (255, 242, 244), (255, 255, 255)], 2.4))
    for x, y in ((9, 10), (22, 9), (10, 22), (23, 22), (16, 16)):
        img = stack(img, flat(oval(x + 1, y + 1, 3), (226, 212, 210)), sculpt(oval(x, y, 3.2), soft((226, 38, 54)), 3.2))
        img = dots(img, (255, 214, 130), (x + 1, y), (x - 1, y + 1))
    return img


def cake_side(cut_open):
    """Icing dripping down over the sponge; cut shows the layers inside. The
    cake is low, so its side squeezes the whole tile: detail here is tall."""
    def draw_tile(rng):
        img = new_tile()
        px = pixels(img)
        sponge = (244, 208, 138) if cut_open else (222, 168, 98)
        drip = (12, 14, 15, 14, 11, 9, 9, 10)
        for y in range(TILE):
            for x in range(TILE):
                edge = 7 if cut_open else drip[x % 8] + (3 if x // 8 % 2 else 0)
                if y < edge:
                    c = shade((250, 245, 240), -20 if y >= edge - 2 and not cut_open else 0)
                elif y < edge + 2:
                    c = shade(sponge, -44)
                elif cut_open and 16 <= y < 19:
                    c = (252, 246, 236)
                elif 19 <= y < 23:
                    c = (222, 46, 70) if y < 21 else (180, 30, 58)
                else:
                    c = shade(sponge, rng.choice((-22, 0, 0, 0, 0, 12)))
                    if y > 28:
                        c = shade(c, -26)
                px[x, y] = shade(c, rng.randint(-4, 3)) + (255,)
        return img
    return draw_tile


def lava(rng):
    """Molten rock: dark crust drifting on red, orange and yellow-hot seams.

    Wraps at every edge (noise on a torus), since the shader slides it across
    whole faces and greedy-meshed runs of lava.
    """

    img = new_tile()
    px = pixels(img)

    def wrapped_noise(cells, seed):
        # Value noise on a cells x cells lattice that repeats every tile.
        r = random.Random(seed)
        grid = [[r.random() for _ in range(cells)] for _ in range(cells)]

        def at(x, y):
            fx, fy = x * cells / TILE, y * cells / TILE
            x0, y0 = int(fx), int(fy)
            tx, ty = fx - x0, fy - y0
            tx, ty = tx * tx * (3 - 2 * tx), ty * ty * (3 - 2 * ty)
            a = grid[y0 % cells][x0 % cells]
            b = grid[y0 % cells][(x0 + 1) % cells]
            c = grid[(y0 + 1) % cells][x0 % cells]
            d = grid[(y0 + 1) % cells][(x0 + 1) % cells]
            return (a + (b - a) * tx) * (1 - ty) + (c + (d - c) * tx) * ty

        return at

    seed = rng.random()
    octaves = [(wrapped_noise(4, seed), 0.55), (wrapped_noise(8, seed + 1), 0.30),
               (wrapped_noise(16, seed + 2), 0.15)]
    ramp = [(0.00, (70, 14, 8)), (0.30, (138, 28, 10)), (0.55, (214, 64, 14)),
            (0.75, (248, 136, 28)), (0.90, (255, 206, 72)), (1.00, (255, 240, 160))]
    for y in range(TILE):
        for x in range(TILE):
            v = sum(f(x, y) * w for f, w in octaves)
            # Ridges: the hot seams run where the noise crosses its middle.
            v = 1.0 - abs(v - 0.5) * 2.0
            v = max(0.0, min(1.0, math.pow(v, 2.6) + rng.uniform(-0.03, 0.03)))
            for (a, ca), (b, cb) in zip(ramp, ramp[1:]):
                if v <= b:
                    t = (v - a) / (b - a)
                    px[x, y] = tuple(clamp(ca[i] + (cb[i] - ca[i]) * t) for i in range(3)) + (255,)
                    break
    return img


def obsidian(rng):
    """Volcanic glass: near black, with purple sheen in glassy chips."""
    img = new_tile()
    px = pixels(img)
    base = (22, 16, 34)
    for y in range(TILE):
        for x in range(TILE):
            px[x, y] = shade(base, rng.randint(-5, 5)) + (255,)
    draw = ImageDraw.Draw(img)
    # Glassy chips: small slanted shards, a lit edge on each.
    for _ in range(9):
        cx, cy = rng.randint(0, TILE - 1), rng.randint(0, TILE - 1)
        w, h = rng.randint(3, 7), rng.randint(2, 4)
        tone = rng.choice([(48, 30, 74), (62, 38, 96), (36, 26, 58)])
        pts = [(cx, cy), (cx + w, cy + 1), (cx + w - 1, cy + h), (cx - 1, cy + h - 1)]
        draw.polygon(pts, fill=tone + (255,))
        draw.line([(cx, cy), (cx + w, cy + 1)], fill=(120, 90, 170, 255))
    for _ in range(14):  # bright specks
        px[rng.randint(0, TILE - 1), rng.randint(0, TILE - 1)] = (150, 120, 200, 255)
    return img


def water_fall(rng):
    """Falling water: the water tile, streaked top to bottom. block.frag scrolls
    it down the sides of falling water, so the streaks wrap round."""
    atlas = Image.open(ATLAS).convert("RGBA")
    img = atlas.crop((7 * TILE, 0, 8 * TILE, TILE))  # the water tile
    px = pixels(img)
    # Smear each column a little downward, so the ripples read as streaks.
    for x in range(TILE):
        col = [px[x, y] for y in range(TILE)]
        for y in range(TILE):
            a, b = col[y], col[(y - 1) % TILE]
            px[x, y] = tuple((a[i] * 2 + b[i]) // 3 for i in range(3)) + (153,)
    # Pale streaks, wrapping top to bottom, and a few bright flecks of foam.
    for _ in range(14):
        x = rng.randint(0, TILE - 1)
        y0, n = rng.randint(0, TILE - 1), rng.randint(5, 14)
        lift = rng.randint(18, 40)
        for k in range(n):
            r, g, b, _ = px[x, (y0 + k) % TILE]
            fade = 1.0 - abs(k - n / 2) / (n / 2 + 1)
            d = int(lift * fade)
            px[x, (y0 + k) % TILE] = (clamp(r + d), clamp(g + d), clamp(b + d // 3), 153)
    for _ in range(10):
        x, y = rng.randint(0, TILE - 1), rng.randint(0, TILE - 1)
        px[x, y] = (196, 214, 250, 170)
    return img


# ─── Enchanting table ────────────────────────────────────────────────────
# Obsidian underneath, a purple cloth with a gold hem on top, and the glow
# crystal's own colours set into both.

CLOTH = (112, 54, 166)
CRYSTAL_CYAN, CRYSTAL_VIOLET = (120, 235, 250), (150, 110, 240)
CRYSTAL_PINK, CRYSTAL_GLINT = (200, 150, 250), (235, 250, 255)


def glow(px, cx, cy, radius, colour, strength):
    """Tint the pixels round (cx, cy) towards `colour`, fading with distance."""
    for y in range(TILE):
        for x in range(TILE):
            k = strength * (1.0 - (abs(x - cx) + abs(y - cy)) / radius)
            if k > 0:
                r, g, b, a = px[x, y]
                px[x, y] = tuple(clamp(c + (t - c) * k) for c, t in zip((r, g, b), colour)) + (a,)


def gem(px, cx, cy, r, light, dark):
    """A cut diamond centred between pixels: (cx, cy) is its top left middle one.

    Lit from the top left, so the four facets step from `light` to `dark`."""
    for y in range(cy - r + 1, cy + r + 1):
        for x in range(cx - r + 1, cx + r + 1):
            dx = cx - x if x <= cx else x - cx - 1
            dy = cy - y if y <= cy else y - cy - 1
            if dx + dy > r - 1:
                continue
            left, top = x <= cx, y <= cy
            c = light if left and top else dark if not (left or top) else shade(light, -30)
            if dx + dy == r - 1:
                c = shade(c, -38)  # the cut edge
            px[x, y] = c + (255,)


def enchanting_top(rng):
    """A purple cloth on an obsidian slab, a glowing crystal set in the middle."""
    img = obsidian(rng)
    px = pixels(img)
    for y in range(TILE):
        for x in range(TILE):
            edge = min(x, y, TILE - 1 - x, TILE - 1 - y)  # distance in from the rim
            if edge == 0:
                px[x, y] = shade((62, 38, 96), 22 if x == 0 or y == 0 else 0) + (255,)
            elif edge == 3:
                px[x, y] = shade(GOLD, rng.randint(-8, 8) + (26 if x == 3 or y == 3 else -18)) + (255,)
            elif edge > 3:
                px[x, y] = shade(CLOTH, rng.randint(-5, 5) - (22 if edge == 4 else 0)) + (255,)
    for y in range(TILE):  # a diamond of crystal thread inlaid round it
        for x in range(TILE):
            if abs(x - 15.5) + abs(y - 15.5) == 11:
                px[x, y] = shade(CRYSTAL_PINK, -8) + (255,)
    glow(px, 15.5, 15.5, 15.0, (170, 190, 255), 0.85)
    gem(px, 15, 15, 7, CRYSTAL_CYAN, CRYSTAL_VIOLET)
    for x, y in ((13, 12), (13, 13), (14, 12)):
        px[x, y] = CRYSTAL_GLINT + (255,)
    # A little stone at each corner of the cloth.
    for cx, cy in ((7, 7), (23, 7), (7, 23), (23, 23)):
        gem(px, cx, cy, 2, CRYSTAL_PINK, CRYSTAL_VIOLET)
        px[cx, cy] = CRYSTAL_GLINT + (255,)
    return img


def enchanting_side(rng):
    """The cloth hanging over an obsidian body, a small crystal in a niche.

    The cloth's points repeat every 16 px, so it runs on round the corners."""
    img = obsidian(rng)
    px = pixels(img)
    # The two legs and the foot: lighter glass, standing proud of the middle.
    for y in range(TILE):
        for x in range(TILE):
            leg = x < 5 or x > TILE - 6
            if leg or y > TILE - 5:
                d = rng.randint(-4, 4)
                c = shade((44, 30, 68), d)
                if x in (0, TILE - 5) or y == TILE - 4:
                    c = shade((96, 70, 142), d)  # lit edge
                elif x in (4, TILE - 1) or y == TILE - 1:
                    c = shade((14, 10, 24), d)
                px[x, y] = c + (255,)
    for y in range(TILE - 4):  # a plain carved recess between them
        for x in range(5, TILE - 5):
            px[x, y] = shade((18, 12, 28), rng.randint(-3, 3)) + (255,)
    # The cloth: a band with two points hanging from it, hemmed in gold.
    for x in range(TILE):
        drop = 9 + max(0, 5 - abs(x % 16 - 7.5) // 1)
        drop = int(drop)
        for y in range(drop + 3):
            if y < 2:
                c = shade(CLOTH, 42 if y == 0 else 20)  # the fold over the edge
            elif y < drop:
                c = shade(CLOTH, rng.randint(-5, 5))
            elif y < drop + 2:
                c = shade(GOLD, 24 if y == drop else -30)
            else:
                c = (12, 8, 22)  # its shadow on the stone
            px[x, y] = c + (255,)
    for cx in (7, 23):
        gem(px, cx, 6, 2, CRYSTAL_CYAN, CRYSTAL_VIOLET)
    glow(px, 15.5, 21.5, 11.0, (130, 120, 255), 0.75)
    gem(px, 15, 21, 5, CRYSTAL_CYAN, CRYSTAL_VIOLET)
    px[14, 19] = px[13, 20] = px[14, 20] = CRYSTAL_GLINT + (255,)
    return img


# (file name, drawing) in row-2 order, matching block_data.hpp.
def bamboo(rng):
    """A stalk of bamboo up the middle, ringed at its nodes, a leaf off one.
    Drawn as a plant (four planes in a #), one makes a little clump."""
    img = new_tile()
    d = ImageDraw.Draw(img)
    green, dark, light = (118, 168, 58), (74, 116, 36), (170, 210, 100)
    x0, x1 = 13, 18
    d.rectangle([x0, 0, x1, TILE - 1], fill=green + (255,))
    d.line([(x0, 0), (x0, TILE - 1)], fill=dark + (255,))           # shaded edge
    d.line([(x0 + 2, 0), (x0 + 2, TILE - 1)], fill=light + (255,))   # shine
    for y in (3, 13, 23):                                            # nodes
        d.rectangle([x0 - 1, y, x1 + 1, y + 1], fill=dark + (255,))
    # A leaf or two off the nodes, this way and that.
    for y, side in ((13, 1), (23, -1)):
        if rng.random() < 0.8:
            tip = (16 + side * 12, y - 6)
            base = (x1 + 1 if side > 0 else x0 - 1, y)
            d.polygon([base, tip, (base[0] + side * 4, y + 1)],
                      fill=shade((84, 150, 50), rng.randint(-10, 10)) + (255,))
    return img


def lily_pad(rng):
    """A round leaf seen from above, a wedge cut out to its middle, veined."""
    green = (74, 150, 58)
    t = soft(green)
    img = sculpt(cut(oval(15.5, 15.5, 13.5), poly((16, 17), (13, -2), (25, -2))), t, 2.5, shine=False)
    for a in range(-20, 210, 38):
        x, y = math.cos(math.radians(a)), math.sin(math.radians(a))
        img = inside(img, flat(stroke([(16, 17), (16 + 11 * x, 17 + 10 * y)], 1), t[4]))
        img = inside(img, flat(stroke([(17 + 3 * x, 18 + 3 * y), (17 + 9 * x, 18 + 9 * y)], 1), t[2]))
    return dots(img, t[5], (8, 9), (9, 8), (7, 11))


def recoloured(col, row, hue, sat=1.0, val=1.0):
    """Atlas cell (col, row) with its greens turned to `hue` (degrees), so
    a new tile keeps a hand-painted one's pixels. Other colours (a grass
    side's dirt) stay as they are."""
    import colorsys

    def draw(_rng):
        src = Image.open(ATLAS).convert("RGBA").crop(
            (col * TILE, row * TILE, (col + 1) * TILE, (row + 1) * TILE))
        out = new_tile()
        for y in range(TILE):
            for x in range(TILE):
                r, g, b, a = src.getpixel((x, y))
                if g > r + 8 and g > b:  # green
                    _, s, v = colorsys.rgb_to_hsv(r / 255, g / 255, b / 255)
                    r2, g2, b2 = colorsys.hsv_to_rgb(hue / 360, min(1.0, s * sat), min(1.0, v * val))
                    r, g, b = clamp(r2 * 255), clamp(g2 * 255), clamp(b2 * 255)
                out.putpixel((x, y), (r, g, b, a))
        return out
    return draw


def tile_at(col, row):
    """A copy of a tile already in the atlas: the hand-painted ones, to build on."""
    atlas = Image.open(ATLAS).convert("RGBA")
    return atlas.crop((col * TILE, row * TILE, (col + 1) * TILE, (row + 1) * TILE))


def retoned(col, row, tones):
    """A hand-painted tile in other colours: its darkest pixel takes the first
    of `tones`, its lightest the last."""
    img = tile_at(col, row)
    px = pixels(img)
    grey = {(x, y): sum(px[x, y][:3]) / 3 for x in range(TILE) for y in range(TILE)}
    lo, hi = min(grey.values()), max(grey.values())
    for at, v in grey.items():
        f = (v - lo) / (hi - lo) * (len(tones) - 1)
        i = min(int(f), len(tones) - 2)
        px[at] = mixed(tones[i], tones[i + 1], f - i) + (255,)
    return img


def pine_log(rng):
    """The oak's bark, darker and redder."""
    return retoned(13, 0, [(40, 26, 24), (74, 50, 36), (104, 72, 48), (134, 98, 66)])


def cherry_log(rng):
    """The oak's bark in plum, banded with a cherry's pale dashes."""
    img = retoned(13, 0, [(46, 30, 38), (76, 52, 58), (102, 74, 78), (134, 104, 104)])
    for x, y, w in ((2, 4, 5), (18, 7, 6), (9, 13, 4), (25, 16, 5), (4, 21, 6), (17, 25, 5), (11, 30, 3)):
        img = stack(img, flat(rect(x, y, x + w, y), (176, 142, 136)), flat(rect(x, y + 1, x + w, y + 1), (54, 36, 44)))
    return img


def log_top(bark, wood):
    """The oak's rings with another bark round them and other wood inside."""
    def draw(rng):
        rings = retoned(14, 0, [shade(wood, -64), shade(wood, -34), wood, shade(wood, 22)])
        rim = pixels(retoned(13, 0, bark))
        px = pixels(rings)
        for y in range(TILE):
            for x in range(TILE):
                if min(x, y, 31 - x, 31 - y) < 2:
                    px[x, y] = rim[x, y]
        return rings
    return draw


def palm_log(rng):
    """Pale fibres up the trunk, ringed where old fronds came away."""
    img = new_tile()
    px = pixels(img)
    base = (198, 164, 104)
    fibre = [rng.choice((-22, -8, 0, 8, 18)) for _ in range(TILE)]
    for y in range(TILE):
        ring = (y + 0) % 16
        for x in range(TILE):
            d = fibre[(x + (y // 16) * 11) % TILE] + rng.randint(-4, 4)
            sag = (ring + (1 if x % 11 in (4, 5, 6) else 0)) % 16
            d = {0: -66, 1: 30, 2: 18, 14: -14, 15: -34}.get(sag, d)
            px[x, y] = shade(base, d + rng.randint(-4, 4)) + (255,)
    return img


def ore(colour, kind):
    """Lumps, nuggets or cut stones set into the hand-painted stone."""
    def draw(rng):
        img = tile_at(3, 0)
        t = ramp(colour)
        flip_x, flip_y, turn = (rng.random() < 0.5 for _ in range(3))
        for x, y, r in ((7, 6, 3.6), (22, 5, 2.8), (15, 14, 4.2), (27, 16, 3), (5, 20, 3), (20, 25, 3.8), (10, 27, 2.6)):
            x, y = (y, x) if turn else (x, y)
            x, y = 31 - x if flip_x else x, 31 - y if flip_y else y
            if kind == "gem":
                shape = poly((x - r * 0.6, y - r), (x + r * 0.6, y - r), (x + r, y - r * 0.2), (x + r * 0.2, y + r),
                             (x - r * 0.2, y + r), (x - r, y - r * 0.2))
            elif kind == "coal":
                shape = poly((x - r, y - 1), (x - 1, y - r), (x + r, y - r * 0.6), (x + r, y + r * 0.6), (x, y + r), (x - r, y + r * 0.7))
            else:
                shape = join(oval(x - r * 0.3, y, r * 0.8, r * 0.75), oval(x + r * 0.5, y + r * 0.3, r * 0.6))
            img = stack(img, sculpt(shape, t, 2.4 if kind == "gem" else r))
            if kind == "copper":  # going green in places
                img = stack(img, flat(rect(x, y + 1, x + 1, y + 2), (72, 178, 146)))
                img = dots(img, (124, 214, 182), (x, y + 1))
            if kind == "gem" and r > 2.9:
                img = dots(img, t[1], (x + 1, y + 1), (x + 1, y), (x, y + 2))
                img = dots(img, (255, 255, 255), (x - 1, y - 1))
        return img
    return draw


# Tiles in the hand-painted rows (0 and 1) that are drawn here all the same,
# from the painted stone and oak: (name, cell, how).
PAINTED_ROWS = [
    ("pine_log",               (15, 0), pine_log),
    ("pine_log_top",           (0, 1),  log_top([(40, 26, 24), (74, 50, 36), (104, 72, 48)], (166, 120, 74))),
    ("palm_log",               (2, 1),  palm_log),
    ("coal_ore",               (5, 1),  ore((54, 54, 66), "coal")),
    ("gold_ore",               (6, 1),  ore((246, 200, 56), "nugget")),
    ("diamond_ore",            (7, 1),  ore((92, 216, 232), "gem")),
    ("iron_ore",               (8, 1),  ore((222, 176, 146), "nugget")),
    ("emerald_ore",            (9, 1),  ore((46, 196, 98), "gem")),
    ("ruby_ore",               (10, 1), ore((226, 42, 68), "gem")),
    ("copper_ore",             (11, 1), ore((220, 122, 66), "copper")),
    ("cherry_blossom_log",     (13, 1), cherry_log),
    ("cherry_blossom_log_top", (14, 1), log_top([(46, 30, 38), (76, 52, 58), (102, 74, 78)], (190, 134, 116))),
]


TILES = [
    ("oak_planks",    lambda r: planks((150, 116, 74), r)),
    ("pine_planks",   lambda r: planks((104, 72, 40), r)),
    ("palm_planks",   lambda r: planks((210, 180, 132), r)),
    ("cherry_planks", lambda r: planks((186, 112, 104), r)),
    ("bricks",        lambda r: bricks((168, 72, 54), (200, 192, 180), r)),
    ("stone_bricks",  lambda r: bricks((128, 130, 130), (82, 84, 86), r,
                                       h=16, bevel=True)),
    ("glass",         glass),
    ("white_block",   lambda r: colour((236, 236, 232), r)),
    ("red_block",     lambda r: colour((214, 46, 46), r)),
    ("orange_block",  lambda r: colour((240, 132, 30), r)),
    ("yellow_block",  lambda r: colour((246, 214, 46), r)),
    ("green_block",   lambda r: colour((84, 184, 60), r)),
    ("blue_block",    lambda r: colour((48, 104, 220), r)),
    ("purple_block",  lambda r: colour((142, 66, 196), r)),
    ("pink_block",    lambda r: colour((244, 140, 190), r)),
    ("lamp",          lamp),
    # Row 3
    ("glow_crystal",  crystal),
    ("crafting_table_top",  table_top),
    ("crafting_table_side", table_side),
    ("furnace_top",         furnace_top),
    ("furnace_side",        lambda r: furnace_side(r, False)),
    ("furnace_lit_side",    lambda r: furnace_side(r, True)),
    ("chest_top",           chest_top),
    ("chest_side",          chest_side),
    ("treasure_chest_top",  treasure_top),
    ("treasure_chest_side", treasure_side),
    ("door_bottom",         lambda r: door_face(r, False)),
    ("door_top",            lambda r: door_face(r, True)),
    ("door_edge",           door_edge),
    ("bed_frame",           bed_frame),
    ("bed_pillow",          bed_pillow),
    # Row 4 from the third blanket on; the colours of the coloured blocks.
    ("bed_white",           lambda r: blanket((226, 226, 222), r)),
    ("bed_red",             lambda r: blanket((214, 46, 46), r)),
    ("bed_orange",          lambda r: blanket((240, 132, 30), r)),
    ("bed_yellow",          lambda r: blanket((246, 214, 46), r)),
    ("bed_green",           lambda r: blanket((84, 184, 60), r)),
    ("bed_blue",            lambda r: blanket((48, 104, 220), r)),
    ("bed_purple",          lambda r: blanket((142, 66, 196), r)),
    ("bed_pink",            lambda r: blanket((244, 140, 190), r)),
    ("glow_crystal_end",    crystal_end),
    # Farming (block/crop.hpp): soil, then each crop's four stages.
    ("farmland_dry_top",    farmland_top(FARMLAND_DRY)),
    ("farmland_wet_top",    farmland_top(FARMLAND_WET)),
    ("farmland_dry_side",   farmland_side(FARMLAND_DRY)),
    ("farmland_wet_side",   farmland_side(FARMLAND_WET)),
    ("crop_top",            crop_top),
] + [(f"wheat_{i}", wheat(i)) for i in range(4)] + [
    (f"carrot_{i}", carrot(i)) for i in range(4)] + [
    (f"strawberry_{i}", strawberry(i)) for i in range(4)] + [
    # Wild plants (block/plant.hpp order), then the blocks after them.
    ("tall_grass",          tall_grass),
    ("poppy",               flower((214, 40, 40), (40, 30, 20))),
    ("buttercup",           flower((250, 214, 40), (230, 150, 30))),
    ("cornflower",          flower((74, 118, 238), (40, 44, 130), "ragged")),
    ("pink_tulip",          flower((244, 140, 190), (0, 0, 0), "tulip")),
    ("daisy",               flower((250, 250, 246), (246, 200, 40), "daisy")),
    ("lavender",            flower((150, 100, 210), (0, 0, 0), "spike")),
    ("hibiscus",            flower((244, 120, 36), (250, 220, 80), "big")),
    ("fern",                fern),
    ("red_mushroom",        mushroom((210, 40, 40), True)),
    ("brown_mushroom",      mushroom((150, 106, 72), False)),
    ("dead_bush",           dead_bush),
    ("berry_bush",          berry_bush(True)),
    ("berry_bush_bare",     berry_bush(False)),
    ("shells",              shells),
    ("cactus_top",          cactus_top),
    ("cactus_side",         cactus_side),
    ("pink_coral",          lambda r: coral((236, 120, 170), r)),
    ("blue_coral",          lambda r: coral((60, 120, 226), r)),
    ("yellow_coral",        lambda r: coral((236, 200, 60), r)),
    ("torch",               torch),
    ("cake_top",            cake_top),
    ("cake_side",           cake_side(False)),
    ("cake_cut",            cake_side(True)),
    ("sandstone_bricks",    lambda r: bricks((214, 196, 140), (176, 154, 100), r)),
    ("snow_bricks",         lambda r: bricks((236, 242, 248), (190, 204, 220), r,
                                             h=16, bevel=True)),
    ("ladder",              ladder),
    ("tnt_side",            tnt_side),
    ("tnt_top",             tnt_top),
    ("tnt_bottom",          tnt_bottom),
    ("lava",                lava),
    ("obsidian",            obsidian),
    ("water_fall",          water_fall),
    # The savanna: grass and oak leaves, sun-dried.
    ("dry_grass_top",       recoloured(0, 0, 52, sat=1.25, val=1.0)),
    ("dry_grass_side",      recoloured(1, 0, 52, sat=1.25, val=1.0)),
    ("acacia_leaf",         recoloured(12, 0, 78, sat=0.8, val=1.0)),
    # The bamboo forest and the swamp.
    ("bamboo",              bamboo),
    ("lily_pad",            lily_pad),
    ("enchanting_table_top",  enchanting_top),
    ("enchanting_table_side", enchanting_side),
]


def cell(index):
    """The atlas cell (col, row) of TILES[index]."""
    return index % 16, ROW + index // 16


def all_tiles():
    """(name, cell, how) for every tile drawn here."""
    return PAINTED_ROWS + [(name, cell(i), draw) for i, (name, draw) in enumerate(TILES)]


def is_empty(atlas, col, row):
    box = atlas.crop((col * TILE, row * TILE, (col + 1) * TILE, (row + 1) * TILE))
    return box.getchannel("A").getbbox() is None


def main():
    ap = argparse.ArgumentParser(description="Draw the building-block tiles.")
    ap.add_argument("--force", action="store_true", help="redraw cells that hold art")
    ap.add_argument("--only", nargs="+", metavar="NAME",
                    help="draw just these tiles, over any art in their cells")
    ap.add_argument("--png-dir", type=Path, help="also save each tile here")
    args = ap.parse_args()

    atlas = Image.open(ATLAS).convert("RGBA")
    if args.png_dir:
        args.png_dir.mkdir(parents=True, exist_ok=True)
    seeds = {name: f"{name}:{i}" for i, (name, _) in enumerate(TILES)}
    for name, (col, row), draw in all_tiles():
        if args.only and name not in args.only:
            continue
        tile = draw(random.Random(seeds.get(name, name)))
        if args.png_dir:
            tile.save(args.png_dir / f"{name}.png")
        if not (args.force or args.only) and not is_empty(atlas, col, row):
            print(f"skip {name}: cell ({col}, {row}) already has art")
            continue
        atlas.paste(tile, (col * TILE, row * TILE))
        print(f"drew {name} at ({col}, {row})")
    atlas.save(ATLAS)


if __name__ == "__main__":
    main()
