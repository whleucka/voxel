#!/usr/bin/env python3
"""Draw the icons for non-block items into res/item_atlas.png.

The atlas is 512x512 with 32 px tiles (16x16). Material items fill its left
half, eight to a row, in ItemId order: tile (i % 8, i // 8) (see
src/item/item.cpp). Nothing here is random, so running this again produces the
same image; it redraws the whole atlas. The shading is in pixel_art.py.

The same picture is the icon and, given thickness, the item in the hand and on
the ground. Tools run from the lower left (the grip, about pixel 6, 25) to the
upper right.

Requires Pillow. Usage: python3 tools/gen_item_placeholders.py
"""

import math
from pathlib import Path

from PIL import Image

from pixel_art import (TILE, blank, both, curve, cut, dots, flat, inside, join, mirror, mixed, oval,
                       poly, ramp, rect, sculpt, stack, stroke)

SIZE = 512
COLS = 8  # tiles to a row: the atlas grew taller, so items kept their tiles
OUT = Path(__file__).resolve().parent.parent / "res" / "item_atlas.png"

# Colours used in more than one place.
WOOD, STONE, COPPER, IRON = (166, 118, 68), (138, 138, 146), (216, 118, 62), (206, 210, 220)
RUBY, EMERALD, DIAMOND, GOLD = (222, 40, 66), (46, 192, 98), (92, 216, 232), (244, 198, 52)
HANDLE, LEATHER, BARK = (146, 100, 56), (104, 66, 44), (122, 84, 50)
LEAF, CREAM, BONE = (84, 168, 60), (250, 246, 234), (236, 230, 210)
CRUST = (208, 142, 68)


# ─── Raw materials ───────────────────────────────────────────────────────

def lump(colour, glint):
    """A broken rock: faces meeting at hard edges."""
    def draw():
        t = ramp(colour)
        out = poly((4, 17), (7, 9), (14, 5), (22, 6), (27, 12), (27, 20), (22, 26), (12, 27), (6, 24))
        img = sculpt(out, t, 2.5)
        faces = [(t[4], [(7, 11), (14, 7), (17, 13), (10, 17)]),
                 (t[3], [(14, 7), (21, 8), (25, 13), (17, 13)]),
                 (t[2], [(17, 13), (25, 13), (25, 20), (19, 22)]),
                 (t[1], [(19, 22), (25, 20), (21, 25), (13, 25)]),
                 (t[2], [(6, 18), (10, 17), (13, 25), (7, 23)]),
                 (t[3], [(10, 17), (17, 13), (19, 22), (13, 25)])]
        for c, pts in faces:
            img = inside(img, flat(poly(*pts), c))
        return dots(img, glint, (10, 12), (11, 11), (12, 11), (11, 12), (18, 10), (13, 19), (14, 18))
    return draw


def raw_ore(colour):
    """A knobbly nugget, still with some of its stone."""
    def draw():
        rock = sculpt(poly((3, 19), (6, 10), (13, 5), (23, 6), (29, 15), (27, 24), (17, 28), (6, 26)),
                      (128, 126, 132), 5)
        t = ramp(colour)
        for cx, cy, r in ((20, 21, 4.4), (10, 18.5, 4.4), (17, 10.5, 4.8), (25, 14, 2.9), (13, 25, 2.4)):
            rock = stack(rock, sculpt(oval(cx, cy, r, r * 0.9), t, r))
        return rock
    return draw


def gem(outline, facets, colour, sparkle):
    """A cut stone. Each facet is a tone of the ramp and its corners."""
    def draw():
        t = ramp(colour)
        img = sculpt(poly(*outline), t, 1.5)
        for tone, pts in facets:
            img = inside(img, flat(poly(*pts), t[tone]))
        x, y = sparkle
        return dots(img, (255, 255, 255), (x, y), (x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1))
    return draw


DIAMOND_CUT = gem(
    [(9, 5), (22, 5), (29, 13), (15.5, 28), (2, 13)],
    [(4, [(9, 5), (4, 13), (11, 13)]), (5, [(9, 5), (15.5, 5), (11, 13)]), (4, [(15.5, 5), (20, 13), (11, 13)]),
     (3, [(15.5, 5), (22, 5), (20, 13)]), (2, [(22, 5), (28, 13), (20, 13)]),
     (4, [(3, 13), (11, 13), (15.5, 28)]), (3, [(11, 13), (20, 13), (15.5, 28)]),
     (1, [(20, 13), (29, 13), (15.5, 28)])], DIAMOND, (9, 9))
EMERALD_CUT = gem(
    [(11, 3), (20, 3), (25, 8), (25, 23), (20, 28), (11, 28), (6, 23), (6, 8)],
    [(4, [(11, 3), (20, 3), (18, 9), (13, 9)]), (5, [(6, 8), (11, 3), (13, 9), (11, 11)]),
     (4, [(6, 8), (11, 11), (11, 20), (6, 23)]), (3, [(20, 3), (25, 8), (20, 11), (18, 9)]),
     (2, [(25, 8), (25, 23), (20, 20), (20, 11)]), (1, [(25, 23), (20, 28), (18, 22), (20, 20)]),
     (1, [(11, 28), (20, 28), (18, 22), (13, 22)]), (2, [(6, 23), (11, 28), (13, 22), (11, 20)]),
     (3, [(12, 10), (19, 10), (19, 21), (12, 21)]), (4, [(12, 10), (18, 10), (12, 18)])], EMERALD, (10, 8))
RUBY_CUT = gem(
    [(15.5, 3), (26, 9), (26, 21), (15.5, 28), (5, 21), (5, 9)],
    [(5, [(15.5, 3), (5, 9), (10, 12), (15.5, 9)]), (3, [(15.5, 3), (26, 9), (21, 12), (15.5, 9)]),
     (4, [(5, 9), (10, 12), (10, 19), (5, 21)]), (2, [(26, 9), (26, 21), (21, 19), (21, 12)]),
     (2, [(5, 21), (10, 19), (15.5, 22), (15.5, 28)]), (1, [(26, 21), (15.5, 28), (15.5, 22), (21, 19)]),
     (3, [(15.5, 9), (21, 12), (21, 19), (15.5, 22), (10, 19), (10, 12)]),
     (4, [(15.5, 9), (10, 12), (10, 18), (18, 10)])], RUBY, (11, 9))


def wool():
    t = [(142, 142, 164), (190, 190, 208), (216, 216, 228), (236, 236, 242), (247, 247, 250), (255, 255, 255)]
    puffs = [(10, 9, 5), (18, 7, 5.5), (24, 13, 5), (24, 21, 5), (17, 24, 5.5), (9, 22, 5.2), (6, 15, 5)]
    img = sculpt(join(oval(15, 15, 9), *[oval(*p) for p in puffs]), t, 3)
    for x, y in ((11, 11), (19, 11), (15, 17), (22, 18), (10, 20)):  # curls
        img = inside(img, flat(cut(oval(x, y, 3), oval(x - 0.8, y - 0.9, 2.6)), t[1]))
        img = inside(img, flat(oval(x - 0.6, y - 0.8, 1.1), t[5]))
    return img


def leaf(points, colour=LEAF):
    return sculpt(poly(*points), colour, 2, shine=False)


def berries():
    img = stack(flat(stroke(curve([(16, 5), (13, 9), (10, 15)]), 1.4), (86, 62, 34)),
                flat(stroke(curve([(16, 5), (19, 9), (21, 14)]), 1.4), (86, 62, 34)),
                leaf([(15, 6), (19, 2), (27, 3), (24, 8), (19, 9)]))
    for cx, cy in ((21, 17), (9, 18), (15.5, 23)):
        img = stack(img, sculpt(oval(cx, cy, 5.8), (206, 38, 92), 5.8))
        img = dots(img, (255, 220, 234), (int(cx) - 2, int(cy) - 3), (int(cx) - 3, int(cy) - 2))
    return img


def shell():
    fan = poly((15.5, 27), (10, 25), (3, 15), (4, 9), (9, 5), (15.5, 3), (22, 5), (27, 9), (28, 15), (21, 25))
    t = ramp((246, 188, 166))
    img = sculpt(fan, t, 4)
    for x, y in ((4, 12), (8, 6), (13, 4), (18, 4), (23, 6), (27, 12)):  # ribs
        img = inside(img, flat(stroke([(15.5, 25), (x, y)], 1), t[2]))
    for x, y in ((6, 9), (11, 5), (15.5, 4)):
        img = inside(img, flat(stroke([(14.5, 20), (x, y)], 1), t[5]))
    return stack(img, sculpt(poly((10, 24), (21, 24), (19, 28), (12, 28)), (226, 150, 134), 2))


def petals():
    img = blank()
    for i in range(5):
        a = math.radians(-90 + 72 * i)
        c, s = math.cos(a), math.sin(a)
        p = sculpt(oval(15.5 + 7.6 * c, 15.8 + 7.6 * s, 5.8), (244, 140, 184), 5)
        p = inside(p, flat(stroke([(15.5 + 3 * c, 15.8 + 3 * s), (15.5 + 8 * c, 15.8 + 8 * s)], 1.2), (214, 84, 146)))
        img = stack(img, p)
    return stack(img, sculpt(oval(15.5, 15.8, 3.8), GOLD, 3))


def stick(a, b, width=4.0):
    t = ramp(HANDLE)
    img = sculpt(stroke([a, b], width), t, 2)
    for f in (0.3, 0.62):  # knots
        x, y = round(a[0] + (b[0] - a[0]) * f), round(a[1] + (b[1] - a[1]) * f)
        img = dots(img, t[1], (x, y), (x + 1, y - 1))
    return img


def sticks():
    twig = sculpt(stroke([(9, 15), (6, 11)], 3), HANDLE, 2)
    return stack(stick((13, 28), (26, 9)), twig, stick((4, 23), (17, 4)))


def ingot(colour):
    def draw():
        t = ramp(colour)
        img = flat(poly((8, 9), (26, 9), (30, 15), (30, 19), (22, 25), (2, 25), (1, 20)), t[0])
        img = stack(img, flat(poly((9, 10), (25, 10), (22, 17), (4, 17)), t[4]),      # top
                    flat(poly((3, 19), (21, 19), (21, 24), (3, 24)), t[3]),            # front
                    flat(poly((26, 11), (29, 16), (29, 18), (23, 23), (23, 18)), t[1]),  # end
                    flat(poly((11, 12), (22, 12), (20, 15), (9, 15)), t[3]),           # the pressed panel
                    flat(stroke([(9, 15), (20, 15)], 1), t[5]),
                    flat(stroke([(4, 18), (22, 18)], 1), t[5]),
                    flat(rect(3, 23, 21, 24), t[2]))
        return dots(img, t[5], (5, 20), (6, 20), (5, 21))
    return draw


# ─── Tools ───────────────────────────────────────────────────────────────
# In TIERS order; (head colour, what the sword's guard is made of).
TIERS = [(WOOD, (126, 86, 48)), (STONE, (122, 112, 106)), (COPPER, (164, 84, 44)), (IRON, (138, 144, 160)),
         (RUBY, GOLD), (EMERALD, GOLD), (DIAMOND, GOLD)]


def along(ox, oy):
    """Points measured up the tool from (ox, oy), and out to its upper left."""
    r = math.sqrt(0.5)
    return lambda a, p: (ox + (a - p) * r, oy - (a + p) * r)


def shaft(x, y):
    """The handle, from the grip to (x, y), with a wrapped end."""
    img = sculpt(stroke([(3, 28), (x, y)], 4.2), HANDLE, 2)
    at = along(3, 28)
    for a in (2, 5, 8):  # leather wound round the grip
        img = inside(img, flat(stroke([at(a, -2), at(a + 1.2, 2)], 1.5), LEATHER))
    return img


def binding(x, y):
    """The cord that ties a head on."""
    at = along(x, y)
    return sculpt(stroke([at(0, -2), at(0, 2)], 3), (196, 160, 104), 2)


def pickaxe(colour, _):
    head = poly(*curve([(5, 7), (12, 3), (20, 2), (26, 5), (29, 11), (28, 19), (24, 26)]),
                *curve([(22, 25), (23, 18), (21, 11.5), (19.5, 10), (13, 8), (6, 9)]))
    return lambda: stack(shaft(24, 7), sculpt(head, colour, 2.6), binding(22.5, 8.5))


def axe(colour, _):
    at = along(21, 11)
    edge = curve([at(6, 6.5), at(3.5, 10), at(-1, 12), at(-6, 11.5), at(-9.5, 8.5)])

    def draw():
        head = sculpt(poly(at(3.5, -2.5), at(3.5, 2), *edge, at(-4, 4), at(-3.5, -2.5)), colour, 2.2)
        inner = [(x + 1.1, y + 1.1) for x, y in edge[3:-3]]
        head = inside(head, flat(stroke(inner, 1.3), ramp(colour)[5]))  # the ground edge
        return stack(shaft(26, 5), head)
    return draw


def shovel(colour, _):
    at = along(19, 12)

    def draw():
        t = ramp(colour)
        blade = sculpt(poly(at(-1, 3.5), at(0.5, 5.2), at(6.5, 5.2), at(10, 3.6), at(12.6, 0), at(10, -3.6),
                            at(6.5, -5.2), at(0.5, -5.2), at(-1, -3.5)), t, 3)
        blade = inside(blade, flat(stroke([at(-1, 0), at(6, 0)], 1.6), t[1]))
        blade = inside(blade, flat(stroke([at(0, 1.4), at(6, 1.4)], 1), t[5]))
        return stack(shaft(18, 13), blade, sculpt(stroke([at(-3.5, 0), at(-0.5, 0)], 5), t, 2))
    return draw


def sword(colour, guard):
    at = along(10, 21)

    def draw():
        t = ramp(colour)
        img = sculpt(poly(at(0, 2.9), at(22, 2.9), at(27, 0), at(22, -2.9), at(0, -2.9)), t, 1)
        # Two flats meeting at a ridge: the upper one catches the light.
        img = inside(img, flat(poly(at(-1, 3), at(23, 3), at(27, 0), at(-1, 0)), t[4]))
        img = inside(img, flat(poly(at(-1, 0), at(27, 0), at(23, -3), at(-1, -3)), t[2]))
        img = inside(img, flat(stroke([at(1, 0.2), at(21, 0.2)], 1), t[3]))
        img = inside(img, flat(stroke([at(13, 1.5), at(20, 1.5)], 1), t[5]))
        grip = sculpt(stroke([at(-9, 0), at(-1, 0)], 4), LEATHER, 2)
        for a in (-7, -4.5):
            grip = inside(grip, flat(stroke([at(a, -2), at(a + 1, 2)], 1), ramp(LEATHER)[4]))
        return stack(img, grip, sculpt(stroke([at(0, -6.2), at(-1, 0), at(0, 6.2)], 4.2), guard, 2),
                     sculpt(oval(*at(-9.6, 0), 2.3), guard, 2.3))
    return draw


def hoe(colour, _):
    at = along(22, 10)
    head = join(poly(at(2.5, -2.5), at(2.5, 9), at(-1.5, 9), at(-1.5, -2.5)),
                poly(at(4, 7.5), at(3, 12), at(-9, 13), at(-9, 9.5), at(-2, 7.5)))
    return lambda: stack(shaft(25.5, 5.5), sculpt(head, colour, 2.2))


TOOLS = [make(*t) for make in (pickaxe, axe, shovel, sword) for t in TIERS]


# ─── Fishing ─────────────────────────────────────────────────────────────

def fishing_rod():
    img = sculpt(stroke([(3, 28), (24, 4)], 4, 2.2), HANDLE, 2)
    img = stack(img, sculpt(stroke([(3, 28), (8, 22.3)], 4.6), (70, 72, 84), 2),       # cork grip
                sculpt(oval(12, 21.5, 3), (170, 176, 190), 3),                          # reel
                flat(stroke(curve([(24, 4), (27, 9), (27, 17)]), 1), (236, 238, 244)))  # line
    bob = sculpt(oval(26.5, 21, 3.8), (244, 244, 246), 3.5)
    return stack(img, both_halves(bob, (224, 48, 48), 20))


def both_halves(img, colour, y):
    """Recolour what's above row y, keeping the shape's shading."""
    top = sculpt(img.getchannel("A"), colour, 3.5)
    top.paste((0, 0, 0, 0), (0, y + 1, TILE, TILE))
    return stack(img, top)


# (body, belly, fin)
FISH = [((118, 146, 116), (206, 214, 184), (158, 180, 136)),  # Pebblefish
        ((244, 138, 38), (255, 214, 120), (252, 200, 50)),    # Sunfin
        ((44, 74, 158), (92, 214, 226), (84, 236, 236))]      # Glowfin


def fish(kind, cooked):
    body, belly, fin = FISH[kind]
    if cooked:  # browned, with a little of its own colour left
        body, belly, fin = (mixed(c, (182, 108, 50), 0.78) for c in (body, belly, fin))

    def draw():
        t = ramp(body)
        shape = poly(*curve([(2, 17), (7, 11), (13, 9), (19, 11), (24, 16)]),
                     *curve([(24, 17), (19, 22), (13, 24), (7, 22), (2, 17)]))
        img = stack(sculpt(poly((21, 16.5), (28, 8), (30, 9), (28, 16.5), (30, 24), (28, 25)), fin, 2),       # tail
                    sculpt(poly((9, 11), (14, 4), (19, 6), (19, 13)), fin, 2),           # fins
                    sculpt(poly((12, 21), (18, 21), (18, 26), (15, 26)), fin, 2), sculpt(shape, t, 5))
        img = inside(img, flat(both(shape, poly((2, 18), (12, 20), (24, 17.5), (18, 26), (6, 26))), belly))
        if cooked:
            for x in (11, 15, 19):
                img = inside(img, flat(stroke([(x + 1, 11), (x - 1, 20)], 1.5), t[0]))
        else:
            for x, y in ((12, 13), (15, 15), (18, 13), (19, 16), (15, 12), (12, 16)):  # scales
                img = dots(img, t[4], (x, y), (x, y + 1))
        img = inside(img, flat(stroke(curve([(9, 12), (10.5, 16), (9, 20)]), 1), t[1]))  # gill
        img = stack(img, flat(rect(5, 14, 6, 15), (20, 20, 28)))
        return dots(img, (255, 255, 255), (5, 14))
    return draw


def soggy_boot():
    t = ramp((112, 86, 58))
    img = sculpt(poly((8, 6), (18, 6), (18, 16), (26, 19), (28, 25), (6, 25), (7, 16)), t, 3.5)
    img = stack(img, sculpt(poly((6, 3), (20, 4), (19, 9), (7, 8)), (140, 112, 78), 2),
                sculpt(rect(5, 24, 28, 28), (66, 54, 48), 2))
    for y in (12, 15, 18):  # laces
        img = inside(img, flat(stroke([(13, y), (17, y - 1)], 1), (216, 200, 160)))
    img = inside(img, flat(stroke([(9, 21), (13, 24)], 2.2), (86, 132, 62)))  # weed
    for x, y in ((24, 4), (27, 12)):  # drips
        img = stack(img, sculpt(join(rect(x - 1, y, x + 2, y + 3), rect(x, y - 2, x + 1, y + 4)),
                                (92, 170, 240), 2))
    return img


# ─── Things to place ─────────────────────────────────────────────────────

def treasure_key():
    t = ramp(GOLD)
    bow_ = cut(join(oval(9, 9, 6.6), oval(9, 9, 6.6)), oval(9, 9, 2.4))
    at = lambda s, o: (13 + (s - o) * 0.7071, 13 + (s + o) * 0.7071)
    teeth = join(stroke([at(17, 0), at(17, -5)], 3), stroke([at(12, 0), at(12, -4)], 3))
    img = stack(sculpt(join(teeth, stroke([at(-1, 0), at(19, 0)], 4)), t, 2), sculpt(bow_, t, 2.4),
                sculpt(stroke([at(0.5, -2), at(0.5, 2)], 3), t, 2))
    return img


def wooden_door():
    t = ramp(WOOD)
    img = sculpt(rect(7, 1, 24, 30), t, 1.5)
    for x in (12, 19):  # boards
        img = inside(img, flat(rect(x, 2, x, 29), t[1]))
        img = inside(img, flat(rect(x + 1, 2, x + 1, 29), t[4]))
    img = stack(img, sculpt(rect(9, 4, 22, 14), (126, 86, 48), 2), flat(rect(11, 6, 20, 12), (142, 206, 236)),
                flat(poly((11, 10), (15, 6), (17, 6), (11, 12)), (222, 244, 252)),
                flat(join(rect(15, 6, 16, 12), rect(11, 9, 20, 9)), (92, 60, 32)))
    for y in (18, 26):  # iron straps
        img = inside(img, flat(rect(8, y, 23, y), (96, 98, 108)))
        img = inside(img, flat(rect(8, y + 1, 23, y + 1), (62, 62, 72)))
    return stack(img, sculpt(rect(19, 20, 22, 23), GOLD, 2))


# The colours of the coloured blocks.
BED_COLOURS = [(236, 236, 232), (214, 46, 46), (240, 132, 30), (246, 214, 46),
               (84, 184, 60), (48, 104, 220), (142, 66, 196), (244, 140, 190)]


def bed(colour):
    def draw():
        t = ramp(colour)
        img = stack(sculpt(rect(26, 21, 29, 28), BARK, 2), sculpt(rect(2, 21, 5, 28), BARK, 2),  # legs
                    sculpt(rect(1, 5, 5, 25), BARK, 2),                                          # headboard
                    sculpt(rect(4, 20, 30, 24), BARK, 2),                                        # frame
                    sculpt(rect(27, 14, 30, 24), BARK, 2),                                       # footboard
                    sculpt(rect(5, 16, 27, 21), (226, 222, 214), 2),                             # mattress
                    sculpt(poly((5, 13), (11, 12), (12, 17), (5, 18)), (248, 248, 252), 3))      # pillow
        quilt = sculpt(poly((11, 13), (13, 12), (28, 12), (28, 22), (11, 22)), t, 3)
        for x in (17, 22):  # quilting
            quilt = inside(quilt, flat(rect(x, 13, x, 21), t[2]))
        quilt = inside(quilt, flat(rect(12, 13, 13, 21), mixed(colour, (255, 255, 255), 0.72)))  # turned down
        return stack(img, quilt)
    return draw


def boat():
    t = ramp(WOOD)
    hull = poly((1, 13), (30, 13), (27, 21), (22, 26), (9, 26), (4, 21))
    img = stack(sculpt(poly((3, 11), (28, 11), (29, 15), (2, 15)), (96, 64, 36), 2), sculpt(hull, t, 4))
    for y in (17, 21):
        img = inside(img, flat(rect(2, y, 29, y), t[1]))
        img = inside(img, flat(rect(2, y + 1, 29, y + 1), t[4]))
    img = stack(img, sculpt(rect(1, 12, 30, 15), (196, 148, 92), 2))
    oar = stack(sculpt(stroke([(11, 3), (21, 22)], 2.8), (206, 168, 112), 2),
                sculpt(stroke([(20.5, 21), (23, 27)], 5.4), (206, 168, 112), 2))
    return stack(img, oar)


# ─── Farming and food ────────────────────────────────────────────────────

def seeds(colour, tip):
    def draw():
        t = ramp(colour)
        img = blank()
        for x, y, turn in ((9, 9, 1), (19, 7, -1), (25, 15, 1), (14, 16, -1), (7, 21, -1), (21, 24, 1), (13, 26, 1)):
            s = sculpt(stroke([(x - 1.6, y + 1.6 * turn), (x + 1.6, y - 1.6 * turn)], 5, 4), t, 3)
            img = stack(img, dots(s, tip, (x + 1, y - turn), (x + 2, y - 2 * turn)))
        return img
    return draw


def wheat_bundle():
    straw, grain = (214, 174, 74), (240, 198, 82)
    img = blank()
    for x, y in ((5, 9), (26, 9), (10, 5), (21, 5), (15.5, 3)):
        img = stack(img, sculpt(stroke([(15.5, 22), (x, y + 6)], 3), straw, 2))
    skirt = sculpt(poly((12, 20), (19, 20), (23, 30), (8, 30)), straw, 3)
    for x in (10, 13, 18, 21):
        skirt = inside(skirt, flat(stroke([(15.5 + (x - 15.5) * 0.5, 22), (x, 30)], 1), ramp(straw)[1]))
    img = stack(img, skirt)
    for x, y in ((5, 9), (26, 9), (10, 6), (21, 6), (15.5, 4)):
        lean = (x - 15.5) * 0.18
        ear = sculpt(stroke([(x - lean, y + 6), (x + lean * 0.6, y - 1)], 5, 3), grain, 3)
        for k in (0, 3, 6):
            ear = dots(ear, ramp(grain)[1], (round(x), y + k - 1), (round(x) - 1, y + k), (round(x) + 1, y + k))
        img = stack(img, ear)
    return stack(img, sculpt(rect(11, 20, 20, 23), (176, 62, 48), 2))


def bread():
    t = ramp(CRUST)
    img = sculpt(poly(*curve([(2, 20), (4, 13), (11, 9), (20, 8), (28, 12), (30, 19), (26, 24), (15, 26), (5, 25), (2, 20)])),
                 t, 6)
    for x in (8, 14, 20):  # slashes, with pale crumb showing
        img = inside(img, flat(stroke([(x, 12), (x + 4, 19)], 3), t[1]))
        img = inside(img, flat(stroke([(x + 0.6, 12), (x + 4.2, 18)], 1.8), (250, 220, 160)))
    return img


def carrot():
    t = ramp((244, 126, 34))
    img = blank()
    for pts in ([(20, 12), (17, 6), (18, 1)], [(20, 12), (24, 6), (29, 3)], [(20, 12), (27, 11), (30, 13)]):
        img = stack(img, sculpt(stroke(curve(pts), 3, 4), LEAF, 2))
    root = sculpt(poly(*curve([(15, 9), (21, 9), (23, 15), (17, 22), (9, 27), (3, 29), (5, 22), (10, 14), (15, 9)])), t, 4.5)
    for a, b in (((12, 13), (15, 15)), ((17, 19), (20, 18)), ((8, 19), (11, 21)), ((12, 24), (14, 23))):
        root = inside(root, flat(stroke([a, b], 1), t[1]))
    return stack(img, root)


def strawberry():
    t = ramp((226, 40, 54))
    img = sculpt(poly(*curve([(15.5, 7), (23, 6), (28, 11), (26, 19), (15.5, 29), (5, 19), (3, 11), (8, 6), (15.5, 7)])), t, 6)
    for x, y in ((8, 13), (14, 13), (20, 13), (25, 13), (11, 17), (17, 17), (22, 18), (14, 21), (19, 22), (16, 25), (9, 20)):
        img = dots(dots(img, (255, 226, 130), (x, y)), t[1], (x, y + 1))
    cap = join(*[poly((15.5, 5), (x - 2, y - 2), (x, y), (x + 3, y - 1)) for x, y in ((6, 10), (13, 12), (19, 12), (25, 9))],
               poly((8, 5), (15, 3), (24, 5), (20, 9), (12, 9)))
    return stack(img, sculpt(cap, LEAF, 2, shine=False), sculpt(stroke([(15.5, 5), (18, 1)], 2.6), LEAF, 2))


def watering_can():
    t = ramp(COPPER)
    img = stack(sculpt(stroke([(19, 21), (27, 9)], 4), t, 2),                                  # spout
                sculpt(poly((22, 7), (28, 3), (31, 9), (27, 12)), t, 2),                       # rose
                sculpt(cut(oval(11, 9, 7.2, 7), oval(11, 9, 4.6, 4.6)), t, 2),                 # handle
                sculpt(poly((3, 11), (20, 11), (21, 28), (2, 28)), t, 5))
    img = inside(img, flat(rect(2, 14, 21, 14), t[1]))
    img = inside(img, flat(rect(2, 15, 21, 15), t[4]))
    img = inside(img, flat(rect(2, 25, 21, 25), t[1]))
    return dots(img, t[1], (26, 7), (28, 6), (28, 9))


def compost():
    t = ramp((96, 66, 42))
    img = sculpt(poly(*curve([(2, 26), (6, 18), (12, 13), (19, 12), (25, 18), (29, 26), (15, 28), (2, 26)])), t, 5)
    for x, y in ((9, 20), (15, 16), (21, 21), (12, 25), (24, 25), (18, 25)):
        img = dots(img, t[1], (x, y), (x + 1, y), (x, y + 1))
        img = dots(img, t[4], (x - 2, y), (x - 1, y - 1))
    img = dots(img, (240, 236, 220), (13, 21), (14, 21), (22, 24), (7, 24))          # eggshell
    img = dots(img, (226, 126, 50), (18, 20), (19, 20), (10, 23), (11, 23))          # carrot ends
    return stack(img, sculpt(stroke([(16, 14), (16, 8)], 2.6), LEAF, 2),
                 leaf([(16, 9), (9, 8), (7, 3), (13, 4)]), leaf([(16, 9), (17, 4), (24, 1), (23, 7)]))


def mushroom_stew():
    bowl = sculpt(poly((1, 14), (30, 14), (27, 22), (21, 28), (10, 28), (4, 22)), (152, 102, 58), 5)
    img = stack(bowl, sculpt(oval(15.5, 13.5, 14.8, 5.6), (176, 122, 72), 2), flat(oval(15.5, 14, 12.2, 3.8), (206, 142, 86)))
    img = stack(img, flat(stroke([(7, 13), (12, 11.6)], 1), (238, 190, 130)))
    for x, y, c in ((11, 11, (214, 48, 48)), (20, 12, (178, 130, 88))):  # mushrooms, bobbing
        img = stack(img, sculpt(rect(x - 1, y + 1, x + 2, y + 4), CREAM, 2),
                    sculpt(both(oval(x + 0.5, y + 1, 4.6, 5), rect(0, 0, 31, y + 1)), c, 3))
    img = dots(img, (255, 244, 236), (10, 9), (13, 10))
    return dots(img, LEAF, (15, 16), (16, 16), (24, 14), (7, 15))


def berry_cookie():
    t = ramp((220, 160, 92))
    img = sculpt(oval(15.5, 16, 12.8, 12.4), t, 5)
    for x, y in ((8, 17), (15, 7), (22, 20), (17, 14), (12, 25), (24, 12)):
        img = dots(img, t[2], (x, y), (x + 1, y))
    for x, y in ((10, 11), (20, 9), (14, 19), (22, 16), (18, 24), (8, 21)):
        img = stack(img, sculpt(oval(x, y, 2.5), (170, 40, 120), 2.5))
        img = dots(img, (255, 190, 226), (x - 1, y - 1))
    return img


EGG_TONES = [(150, 118, 92), (208, 178, 146), (232, 208, 178), (248, 232, 208), (255, 244, 228), (255, 255, 250)]


def egg():
    img = sculpt(poly(*curve([(15.5, 3), (22, 8), (25, 17), (22, 25), (15.5, 28), (9, 25), (6, 17), (9, 8), (15.5, 3)])),
                 EGG_TONES, 9)
    return dots(img, (206, 166, 126), (18, 11), (13, 20), (20, 19), (16, 24), (17, 24), (21, 14), (11, 15))


def fried_egg():
    t = [(170, 150, 136), (214, 206, 204), (234, 232, 232), (250, 250, 250), (255, 255, 255), (255, 255, 255)]
    white = poly(*curve([(3, 15), (6, 7), (14, 4), (22, 5), (28, 11), (27, 18), (29, 24), (21, 28), (13, 26), (5, 25), (3, 15)]))
    return stack(sculpt(white, t, 3.5), sculpt(oval(15, 14.5, 6), (252, 178, 36), 5.5))


def milk():
    glass = [(92, 128, 150), (160, 196, 214), (196, 222, 234), (222, 240, 248), (240, 250, 254), (255, 255, 255)]
    body = poly((12, 6), (19, 6), (19, 10), (24, 14), (24, 28), (7, 28), (7, 14), (12, 10))
    img = sculpt(body, glass, 3)
    img = inside(img, flat(poly((8, 15), (23, 15), (23, 27), (8, 27)), (252, 252, 250)))
    img = inside(img, flat(rect(20, 15, 22, 27), (218, 222, 236)))
    img = inside(img, flat(rect(9, 13, 21, 14), (232, 240, 246)))
    img = inside(img, flat(rect(9, 16, 9, 24), (196, 224, 240)))
    img = stack(img, sculpt(rect(11, 2, 20, 7), (66, 130, 206), 2))
    return img


def pancakes():
    img = sculpt(oval(15.5, 25, 15, 4.6), (226, 232, 240), 2)  # plate
    for y in (22, 18, 14):
        img = stack(img, sculpt(join(oval(15.5, y, 12.4, 4.8), oval(15.5, y + 1.6, 12.4, 4.8)), (206, 134, 62), 3))
    img = stack(img, flat(oval(15.5, 13, 10.4, 3.4), (240, 188, 108)))
    syrup = join(oval(15.5, 12.8, 7.6, 2.6), stroke([(10, 13), (8.5, 21)], 2.6), stroke([(20, 13), (21.5, 24)], 2.6))
    return stack(img, sculpt(syrup, (150, 72, 24), 2.4, outline=False),
                 sculpt(poly((12, 7), (18, 6), (20, 11), (13, 12.5)), (255, 226, 104), 2))


def meat(cooked):
    def draw():
        t = ramp((166, 88, 40) if cooked else (222, 74, 82))
        bone_ = join(stroke([(19, 19), (26, 26)], 4), oval(28, 24.5, 2.6), oval(24.5, 28, 2.6))
        img = stack(sculpt(bone_, BONE, 2),
                    sculpt(poly(*curve([(3, 9), (8, 3), (16, 4), (22, 11), (23, 19), (19, 22), (11, 20), (4, 15), (3, 9)])), t, 6.5))
        if cooked:
            for x in (8, 12, 16):
                img = inside(img, flat(stroke([(x + 2, 6 + (x - 8) // 2), (x - 1, 14 + (x - 8) // 2)], 1.6), t[0]))
        else:
            img = inside(img, flat(stroke(curve([(7, 13), (12, 16), (18, 17)]), 1.5), (250, 186, 180)))  # fat
        return dots(img, t[5], (8, 7), (9, 6), (7, 8))
    return draw


FARMING = ([hoe(*t) for t in TIERS] +
           [seeds((218, 188, 104), (250, 236, 170)),   # wheat
            seeds((226, 134, 58), (255, 206, 140)),    # carrot
            seeds((214, 74, 78), (255, 212, 150)),     # strawberry
            wheat_bundle, bread, carrot, strawberry, watering_can])


# ─── Armor ───────────────────────────────────────────────────────────────
# Per material, in ItemId order; (plate, trim).
ARMOR_COLOURS = [(COPPER, (150, 78, 44)), (GOLD, (196, 128, 32)), (IRON, (132, 138, 154)),
                 (EMERALD, GOLD), (RUBY, GOLD), (DIAMOND, IRON)]


def helmet(plate, trim):
    shell_ = poly(*curve([(4, 19), (4, 12), (9, 5), (15.5, 3), (22, 5), (27, 12), (27, 19)]),
                  (27, 27), (20, 27), (20, 18), (11, 18), (11, 27), (4, 27))
    img = sculpt(shell_, plate, 4)
    img = inside(img, flat(rect(15, 3, 16, 14), ramp(plate)[4]))                          # ridge
    img = inside(img, flat(rect(17, 3, 17, 14), ramp(plate)[2]))
    img = stack(img, sculpt(rect(14, 16, 17, 23), trim, 2), sculpt(rect(3, 13, 28, 18), trim, 2))  # nose, brow
    return dots(img, ramp(trim)[5], (7, 15), (12, 15), (19, 15), (24, 15))


def chestplate(plate, trim):
    t = ramp(plate)
    body = poly((8, 5), (12, 5), (14, 9), (17, 9), (19, 5), (23, 5), (24, 15), (22, 28), (9, 28), (7, 15))
    img = sculpt(body, t, 4)
    img = inside(img, flat(stroke([(15.5, 10), (15.5, 27)], 1), t[1]))
    for y in (19, 23):  # the belly's bands
        img = inside(img, flat(stroke(curve([(8, y - 1), (15.5, y + 1), (23, y - 1)]), 1), t[1]))
        img = inside(img, flat(stroke(curve([(8, y), (15.5, y + 2), (23, y)]), 1), t[4]))
    pad = sculpt(poly(*curve([(1, 14), (2, 7), (6, 4), (10, 5), (10, 10), (8, 15), (1, 14)])), t, 4)
    img = stack(img, sculpt(rect(8, 26, 23, 29), trim, 2), pad, mirror(sculpt(pad.getchannel("A"), t, 4)))
    return stack(img, sculpt(poly((13, 11), (18, 11), (18, 15), (15.5, 18), (13, 15)), trim, 2))


def leggings(plate, trim):
    t = ramp(plate)
    leg = poly((6, 5), (15, 5), (15, 14), (13, 29), (5, 29))
    img = stack(sculpt(leg, t, 4), sculpt(mirror(leg), t, 4))
    for x in (9, 22):
        img = stack(img, sculpt(oval(x, 18.5, 3.6, 3), trim, 3))                           # knees
        img = inside(img, flat(rect(x - 4, 25, x + 4, 25), t[1]))
    img = stack(img, sculpt(rect(6, 2, 25, 7), trim, 2), sculpt(rect(13, 2, 18, 7), t, 2))  # belt
    return img


def gloves(plate, trim):
    t = ramp(plate)
    thumb = sculpt(stroke([(10, 19), (13.4, 14)], 4), t, 2)
    mitt = sculpt(poly((3, 22), (2, 11), (3, 6), (6, 4), (10, 5), (11.5, 10), (11.5, 22)), t, 3)
    for x in (5, 8):  # fingers
        mitt = inside(mitt, flat(rect(x, 5, x, 11), t[1]))
    mitt = inside(mitt, flat(rect(3, 13, 10, 13), t[1]))                                    # knuckles
    hand = stack(thumb, mitt, sculpt(poly((2, 20), (12, 20), (14, 28), (0, 28)), trim, 3))
    return stack(hand, mirror(hand))


def boots(plate, trim):
    def one(x, y):
        t = ramp(plate)
        b = sculpt(poly((x, y), (x + 9, y), (x + 9, y + 8), (x + 15, y + 10), (x + 17, y + 14), (x + 17, y + 16), (x, y + 16)),
                   t, 4)
        b = inside(b, flat(stroke([(x + 9, y + 8), (x + 6, y + 13)], 1), t[1]))
        return stack(b, sculpt(rect(x - 1, y - 1, x + 10, y + 3), trim, 2),
                     sculpt(rect(x, y + 14, x + 18, y + 17), trim, 2))
    return stack(one(12, 2), one(2, 12))


ARMOR = [lambda shape=shape, c=c: shape(*c) for c in ARMOR_COLOURS
         for shape in (helmet, chestplate, leggings, gloves, boots)]


# ─── Bows, and what creatures drop ───────────────────────────────────────

def feather():
    t = [(134, 126, 134), (196, 188, 192), (222, 216, 216), (242, 238, 232), (252, 250, 246), (255, 255, 255)]
    img = sculpt(poly(*curve([(7, 25), (7, 16), (14, 7), (27, 3), (27, 11), (20, 20), (12, 25), (7, 25)])), t, 5)
    for a, b in (((13, 19), (9, 17)), ((17, 15), (12, 11)), ((21, 10), (18, 6)), ((15, 18), (17, 21)), ((19, 13), (23, 15))):
        img = inside(img, flat(stroke([a, b], 1), t[1]))
    return stack(img, flat(stroke([(3, 29), (24, 6)], 1.4), (168, 140, 104)))


def bow():
    # Upright, the belly bulging to the right: held in the hand, the picture's
    # right is the way it points.
    limb = curve([(9, 2), (15, 4), (21, 10), (22.5, 15.5), (21, 21), (15, 27), (9, 29)])
    img = stack(flat(rect(9, 3, 9, 28), (238, 234, 222)), sculpt(stroke(limb, 4.2), WOOD, 2))
    img = stack(img, sculpt(stroke([(22.4, 12), (22.6, 15.5), (22.4, 19)], 5), LEATHER, 2.4))
    for p in ((9, 2.4), (9, 28.6)):  # horn tips
        img = stack(img, sculpt(oval(*p, 1.9), BONE, 2))
    for y in (8, 23):  # bindings
        img = inside(img, flat(stroke([(16, y), (21, y)], 1.4), (206, 60, 52)))
    return img


def arrow():
    t = [(134, 126, 134), (196, 188, 192), (222, 216, 216), (242, 238, 232), (252, 250, 246), (255, 255, 255)]
    at = along(5, 26)
    img = sculpt(stroke([at(0, 0), at(25, 0)], 3), (190, 146, 90), 2)
    for side in (1, -1):  # fletching
        img = stack(img, sculpt(poly(at(0, side), at(-2, side * 4.5), at(5, side * 4.5), at(9, side)), t, 2))
    return stack(img, sculpt(poly(at(23, 4), at(32, 0), at(23, -4), at(25, 0)), (176, 182, 196), 2))


def bone():
    shape = join(stroke([(9, 22), (22, 9)], 5), oval(5.5, 20.5, 3.3), oval(10.5, 25.5, 3.3), oval(20.5, 5.5, 3.3),
                 oval(25.5, 10.5, 3.3))
    img = sculpt(shape, BONE, 3)
    return dots(img, ramp(BONE)[1], (15, 17), (16, 16), (18, 15))


def bucket(full):
    def draw():
        t = ramp(IRON)
        bail = both(cut(oval(15.5, 14, 11.5, 11.5), oval(15.5, 14, 9, 9)), rect(0, 0, 31, 14))
        img = stack(sculpt(bail, t, 2),
                    sculpt(poly((4, 13), (27, 13), (24, 28), (20, 30), (11, 30), (7, 28)), t, 5))
        img = inside(img, flat(stroke([(6, 21), (15.5, 23), (25, 21)], 1), t[1]))   # a hoop round it
        img = inside(img, flat(stroke([(6, 22), (15.5, 24), (25, 22)], 1), t[4]))
        img = stack(img, sculpt(oval(15.5, 13.5, 13, 4.4), t, 2))                   # the rim
        if not full:
            img = inside(img, flat(oval(15.5, 13.5, 10.6, 2.6), t[0]))
            return inside(img, flat(oval(15.5, 14.8, 8.6, 1.4), t[1]))
        img = inside(img, flat(oval(15.5, 13.5, 10.6, 2.8), (52, 118, 214)))
        img = inside(img, flat(oval(15.5, 14.2, 8.4, 1.7), (84, 160, 240)))
        return dots(img, (214, 240, 255), (10, 13), (11, 13), (12, 13), (19, 14), (20, 14))
    return draw


# Every item, in ItemId order.
ITEMS = ([lump((62, 62, 74), (150, 150, 170)), DIAMOND_CUT, EMERALD_CUT, RUBY_CUT,
          raw_ore((222, 176, 146)), raw_ore(GOLD), raw_ore(COPPER),
          wool, berries, shell, petals, sticks, ingot(IRON), ingot(COPPER), ingot(GOLD),
          lump((84, 64, 52), (206, 120, 62))] +
         TOOLS + [fishing_rod] + [fish(k, cooked) for k in range(3) for cooked in (False, True)] +
         [soggy_boot, treasure_key, wooden_door] + [bed(c) for c in BED_COLOURS] + FARMING +
         [boat, compost, mushroom_stew, berry_cookie, egg, fried_egg, milk, pancakes, meat(False), meat(True)] +
         ARMOR + [feather, bow, arrow, bone, bucket(False), bucket(True)])


def main():
    atlas = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    for i, draw in enumerate(ITEMS):
        atlas.paste(draw(), ((i % COLS) * TILE, (i // COLS) * TILE))
    atlas.save(OUT)
    print(f"wrote {OUT}")


if __name__ == "__main__":
    main()
