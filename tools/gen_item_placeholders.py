#!/usr/bin/env python3
"""Generate placeholder icons for non-block items into res/item_atlas.png.

The atlas is 512x512 with 32 px tiles (16x16). Material items fill its left
half, eight to a row, in ItemId order: tile (i % 8, i // 8) (see src/item/item.cpp). Shapes and colours are fixed, so running
this again produces the same image. Replace tiles with real art at any time;
nothing in the code depends on what they look like.

Requires Pillow. Usage: python3 tools/gen_item_placeholders.py
"""

import math
from pathlib import Path

from PIL import Image, ImageDraw

TILE = 32
SIZE = 512
COLS = 8  # tiles to a row: the atlas grew taller, so items kept their tiles
OUT = Path(__file__).resolve().parent.parent / "res" / "item_atlas.png"

# Outline points on a 32x32 tile.
GEM = [(16, 3), (27, 12), (16, 29), (5, 12)]
LUMP = [(7, 12), (12, 6), (21, 6), (27, 12), (26, 23), (18, 27), (9, 25), (5, 18)]
NUGGET = [(6, 16), (10, 9), (18, 7), (25, 11), (27, 19), (21, 25), (11, 25)]

# (shape, fill, outline, highlight) per material, in ItemId order.
MATERIALS = [
    (LUMP,   (40, 40, 44),    (12, 12, 14),  (80, 80, 88)),     # Coal
    (GEM,    (110, 230, 240), (30, 120, 140), (220, 255, 255)), # Diamond
    (GEM,    (60, 200, 100),  (20, 100, 50),  (170, 255, 190)), # Emerald
    (GEM,    (220, 40, 60),   (110, 10, 25),  (255, 160, 170)), # Ruby
    (NUGGET, (200, 170, 140), (110, 90, 70),  (240, 220, 200)), # Raw Iron
    (NUGGET, (240, 200, 50),  (140, 100, 10), (255, 240, 150)), # Raw Gold
    (NUGGET, (210, 110, 60),  (120, 55, 25),  (250, 180, 130)), # Raw Copper
]


def tile_image(shape, fill, outline, highlight):
    img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    draw.polygon(shape, fill=fill + (255,), outline=outline + (255,))
    # A small highlight near the top-left so the shape reads as solid.
    xs = [p[0] for p in shape]
    ys = [p[1] for p in shape]
    hx = min(xs) + (max(xs) - min(xs)) // 3
    hy = min(ys) + (max(ys) - min(ys)) // 3
    draw.rectangle([hx, hy, hx + 2, hy + 2], fill=highlight + (255,))
    return img


def wool():
    img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    puffs = [(10, 13, 7), (17, 10, 8), (23, 14, 7), (12, 20, 7), (20, 20, 8)]
    for x, y, r in puffs:  # outline pass, then fill pass
        d.ellipse([x - r - 1, y - r - 1, x + r + 1, y + r + 1], fill=(150, 150, 160, 255))
    for x, y, r in puffs:
        d.ellipse([x - r, y - r, x + r, y + r], fill=(245, 245, 250, 255))
    d.rectangle([13, 11, 15, 13], fill=(255, 255, 255, 255))
    return img


def berries():
    img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.polygon([(16, 4), (24, 7), (18, 11)], fill=(60, 160, 70, 255))  # leaf
    for x, y in [(11, 15), (20, 15), (15, 22)]:
        d.ellipse([x - 6, y - 6, x + 6, y + 6], fill=(110, 20, 60, 255))
        d.ellipse([x - 5, y - 5, x + 5, y + 5], fill=(200, 40, 90, 255))
        d.rectangle([x - 3, y - 3, x - 2, y - 2], fill=(255, 190, 210, 255))
    return img


def shell():
    img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.pieslice([4, 4, 28, 30], 200, 340, fill=(250, 215, 190, 255), outline=(170, 120, 100, 255))
    for x in (8, 12, 16, 20, 24):  # ridges fanning from the hinge
        d.line([(16, 17), (x, 7)], fill=(215, 160, 140, 255))
    d.rectangle([13, 16, 19, 20], fill=(230, 180, 160, 255), outline=(170, 120, 100, 255))
    return img


def petals():
    img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    for x, y in [(16, 8), (24, 14), (21, 23), (11, 23), (8, 14)]:
        d.ellipse([x - 6, y - 6, x + 6, y + 6], fill=(235, 130, 175, 255), outline=(170, 70, 120, 255))
    d.ellipse([12, 12, 20, 20], fill=(255, 220, 90, 255))
    return img


def sticks():
    img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    for (x0, y0, x1, y1) in [(5, 24, 17, 5), (15, 28, 27, 10)]:  # two twigs, apart
        d.line([(x0, y0), (x1, y1)], fill=(70, 48, 26, 255), width=4)
        d.line([(x0, y0), (x1, y1)], fill=(160, 116, 70, 255), width=2)
        d.point((x1, y1), fill=(210, 176, 124, 255))
    d.line([(11, 15), (15, 15)], fill=(70, 48, 26, 255), width=2)  # a side twig
    return img


def ingot(fill, dark, light):
    def draw():
        img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
        d = ImageDraw.Draw(img)
        # A bar seen from above at an angle: a top face and a darker front.
        d.polygon([(6, 14), (12, 9), (27, 9), (21, 14)], fill=light + (255,), outline=dark + (255,))
        d.polygon([(6, 14), (21, 14), (21, 22), (6, 22)], fill=fill + (255,), outline=dark + (255,))
        d.polygon([(21, 14), (27, 9), (27, 17), (21, 22)], fill=dark + (255,), outline=dark + (255,))
        d.line([(8, 16), (14, 16)], fill=light + (255,))
        return img
    return draw


def charcoal():
    return tile_image(LUMP, (58, 44, 36), (20, 14, 10), (110, 90, 74))


# Tools: a wooden handle and a head in the tier's colours (fill, dark edge).
TIERS = [
    ((166, 122, 74), (96, 66, 36)),     # wood
    ((136, 136, 142), (72, 72, 78)),    # stone
    ((214, 120, 64), (118, 58, 26)),    # copper
    ((216, 216, 222), (112, 112, 120)), # iron
    ((222, 44, 66), (110, 12, 28)),     # ruby
    ((60, 204, 104), (20, 100, 50)),    # emerald
    ((112, 232, 242), (30, 120, 140)),  # diamond
]
HANDLE, HANDLE_DARK = (150, 106, 62), (74, 50, 26)


def handle(d, a, b):
    d.line([a, b], fill=HANDLE_DARK + (255,), width=4)
    d.line([a, b], fill=HANDLE + (255,), width=2)


# Tools are drawn pixel by pixel on a 16x16 grid (each shown as 2x2), so they
# stay crisp and chunky at any size, in the hand or in a slot. The handle runs
# from the lower left to the upper right; the head is painted over it.
#   o: the head's outline   l: its lit edge   f: its colour   s: its shade
PICKAXE_HEAD = """
................
.....oooooo.....
....ollllllooo..
.....oooofffllo.
.........offflo.
..........oofso.
...........ofso.
...........ofso.
...........ofso.
...........ofo..
............o...
"""
AXE_HEAD = """
................
......ooo.......
.....ollfoo.....
....ollfffffo...
....olfffffffo..
....olfffffffo..
....ollffoooo...
.....ollo.......
......oo........
"""
SHOVEL_HEAD = """
...........oooo.
..........olllfo
.........olllffo
.........ollffso
.........olffsso
.........offsso.
..........oooo..
"""
HOE_HEAD = """
................
................
......oooooo....
.....olllllffo..
.....offooosfo..
.....ooo...oo...
"""
SWORD_BLADE = """
.............ooo
............olfo
...........olfso
..........olfso.
.........olfso..
........olfso...
.......olfso....
..oo..olfso.....
..ofoolfso......
...offfso.......
....offo........
.....offo.......
......offo......
.......oo.......
"""


def mixed(a, b, t):
    return tuple(round(x + (y - x) * t) for x, y in zip(a, b))


def tool(art, top, fill, dark, grip=False):
    """A tool's tile: its handle up to column `top`, then `art` over it."""
    colours = {"o": dark, "f": fill, "l": mixed(fill, (255, 255, 255), 0.5),
               "s": mixed(fill, dark, 0.45)}

    def draw():
        small = Image.new("RGBA", (16, 16), (0, 0, 0, 0))

        def put(x, y, colour):
            if 0 <= x < 16 and 0 <= y < 16:
                small.putpixel((x, y), colour + (255,))

        for i in range(1, top + 1):  # a lit edge and a shaded one
            put(i, 15 - i, HANDLE)
            put(i + 1, 15 - i, HANDLE)
        for i in range(1, top + 1):  # a thin shadow down the underside
            put(i + 1, 16 - i, HANDLE_DARK)
        put(0, 15, HANDLE_DARK)
        put(1, 15, HANDLE_DARK)
        if grip:  # a shovel's crosswise grip
            for i in range(4):
                put(i, 12 + i, HANDLE_DARK)
        for y, row in enumerate(art.strip("\n").split("\n")):
            for x, c in enumerate(row):
                if c in colours:
                    put(x, y, colours[c])
        return small.resize((TILE, TILE), Image.NEAREST)

    return draw


def pickaxe(fill, dark):
    return tool(PICKAXE_HEAD, 12, fill, dark)


def axe(fill, dark):
    return tool(AXE_HEAD, 13, fill, dark)


def shovel(fill, dark):
    return tool(SHOVEL_HEAD, 10, fill, dark, grip=True)


def sword(fill, dark):
    return tool(SWORD_BLADE, 4, fill, dark)


TOOLS = [make(*t) for make in (pickaxe, axe, shovel, sword) for t in TIERS]


# ─── Farming ─────────────────────────────────────────────────────────────

def hoe(fill, dark):
    return tool(HOE_HEAD, 13, fill, dark)


def seeds(colour, dark):
    def draw():
        img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
        d = ImageDraw.Draw(img)
        for x, y in [(10, 12), (18, 9), (22, 17), (13, 20), (19, 24), (8, 22)]:
            d.ellipse([x - 3, y - 2, x + 3, y + 2], fill=colour + (255,), outline=dark + (255,))
        return img
    return draw


def wheat_bundle():
    img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    for x in (10, 14, 18, 22):  # stalks, fanned out and tied
        d.line([(16, 28), (x, 8)], fill=(196, 160, 60, 255), width=2)
        d.ellipse([x - 3, 3, x + 3, 12], fill=(226, 190, 80, 255), outline=(160, 120, 30, 255))
    d.line([(12, 21), (20, 21)], fill=(120, 80, 30, 255), width=2)
    return img


def bread():
    img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.ellipse([3, 9, 29, 25], fill=(200, 130, 56, 255), outline=(120, 70, 24, 255))
    for x in (10, 16, 22):  # scores across the crust
        d.line([(x - 2, 13), (x + 2, 20)], fill=(236, 190, 120, 255), width=2)
    return img


def carrot():
    img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.polygon([(6, 28), (12, 11), (21, 14)], fill=(236, 122, 36, 255), outline=(176, 80, 20, 255))
    for dx in (-3, 0, 3):
        d.line([(16, 12), (22 + dx, 3)], fill=(70, 160, 60, 255), width=2)
    return img


def strawberry():
    img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.polygon([(6, 12), (26, 12), (16, 29)], fill=(220, 34, 50, 255), outline=(140, 16, 30, 255))
    d.ellipse([6, 9, 26, 19], fill=(220, 34, 50, 255))
    for x, y in [(11, 14), (16, 16), (21, 14), (14, 21), (18, 21), (16, 25)]:
        d.point((x, y), fill=(255, 220, 120, 255))
    d.polygon([(10, 9), (16, 4), (22, 9), (16, 12)], fill=(70, 160, 60, 255))
    return img


def watering_can():
    img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    copper, dark = (214, 120, 64), (118, 58, 26)
    d.line([(20, 18), (29, 9)], fill=dark + (255,), width=3)       # spout
    d.rectangle([27, 6, 30, 10], fill=dark + (255,))               # rose
    d.rectangle([5, 12, 21, 27], fill=copper + (255,), outline=dark + (255,))
    d.arc([7, 4, 19, 18], 180, 360, fill=dark + (255,), width=2)    # handle
    d.line([(7, 16), (19, 16)], fill=(246, 170, 120, 255))
    return img


FARMING = ([hoe(*t) for t in TIERS] +
           [seeds((214, 196, 120), (130, 110, 50)),   # wheat
            seeds((236, 150, 70), (150, 80, 30)),     # carrot
            seeds((240, 220, 160), (190, 60, 60)),    # strawberry
            wheat_bundle, bread, carrot, strawberry, watering_can])


def fishing_rod():
    img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    handle(d, (4, 28), (24, 5))
    d.line([(4, 28), (8, 24)], fill=(60, 60, 64, 255), width=4)  # grip
    d.line([(24, 5), (27, 20)], fill=(230, 230, 236, 255))      # the line
    d.ellipse([24, 19, 30, 25], fill=(220, 40, 40, 255))        # bobber
    d.rectangle([24, 22, 30, 25], fill=(245, 245, 245, 255))
    return img


# Fish: a body, a tail and an eye, in the species' colours (body, dark, fin).
# Cooked fish are the same shape, browned, with grill marks.
FISH = [
    ((126, 150, 120), (64, 80, 62), (170, 186, 150)),  # Pebblefish
    ((244, 140, 40), (150, 70, 10), (255, 214, 60)),   # Sunfin
    ((36, 60, 130), (14, 24, 64), (90, 240, 240)),     # Glowfin
]
COOKED = ((176, 112, 58), (96, 56, 24), (214, 160, 96))


def fish(body, dark, fin, cooked=False):
    def draw():
        img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
        d = ImageDraw.Draw(img)
        b, k, f = COOKED if cooked else (body, dark, fin)
        d.polygon([(22, 16), (30, 9), (30, 23)], fill=f + (255,), outline=k + (255,))  # tail
        d.ellipse([3, 9, 25, 23], fill=b + (255,), outline=k + (255,))
        d.polygon([(11, 10), (16, 5), (19, 10)], fill=f + (255,))  # top fin
        if cooked:
            for x in (10, 15, 20):
                d.line([(x, 11), (x - 3, 21)], fill=k + (255,), width=2)
        else:
            for x, y in [(13, 18), (17, 14), (20, 18)]:  # spots
                d.point((x, y), fill=f + (255,))
        d.rectangle([7, 14, 8, 15], fill=(10, 10, 10, 255))
        return img
    return draw


def soggy_boot():
    img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    boot = [(9, 4), (19, 4), (19, 18), (28, 21), (28, 27), (6, 27), (7, 18)]
    d.polygon(boot, fill=(104, 84, 56, 255), outline=(52, 40, 24, 255))
    d.line([(6, 25), (28, 25)], fill=(52, 40, 24, 255), width=2)  # sole
    d.rectangle([9, 4, 19, 7], fill=(80, 62, 40, 255))
    for x, y in [(23, 10), (26, 6), (24, 3)]:  # drips
        d.ellipse([x - 1, y - 1, x + 1, y + 2], fill=(90, 160, 230, 255))
    return img


def treasure_key():
    img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    gold, dark, light = (232, 186, 56, 255), (140, 100, 20, 255), (255, 236, 150, 255)
    d.ellipse([3, 3, 15, 15], fill=gold, outline=dark)        # the bow
    d.ellipse([7, 7, 11, 11], fill=(0, 0, 0, 0), outline=dark)
    d.line([(13, 13), (27, 27)], fill=dark, width=5)          # the shaft
    d.line([(13, 13), (27, 27)], fill=gold, width=3)
    d.line([(22, 22), (19, 25)], fill=dark, width=4)          # teeth
    d.line([(25, 25), (22, 28)], fill=dark, width=4)
    d.point((6, 6), fill=light)
    d.point((7, 5), fill=light)
    return img


def wooden_door():
    img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    wood, dark, light = (150, 116, 74, 255), (80, 58, 32, 255), (190, 152, 104, 255)
    d.rectangle([8, 2, 23, 29], fill=wood, outline=dark)
    d.line([(15, 3), (15, 28)], fill=dark)                     # seam between boards
    d.rectangle([11, 5, 20, 13], fill=(150, 210, 236, 255), outline=dark)  # window
    d.line([(15, 5), (15, 13)], fill=dark)
    d.line([(11, 9), (20, 9)], fill=dark)
    d.rectangle([19, 17, 21, 19], fill=(226, 182, 70, 255))    # handle
    d.line([(9, 3), (9, 28)], fill=light)
    return img


BED_COLOURS = [(236, 236, 232), (214, 46, 46), (240, 132, 30), (246, 214, 46),
               (84, 184, 60), (48, 104, 220), (142, 66, 196), (244, 140, 190)]


def bed(colour):
    def draw():
        img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
        d = ImageDraw.Draw(img)
        wood, dark = (120, 84, 50, 255), (64, 42, 22, 255)
        blanket = colour + (255,)
        edge = tuple(max(0, c - 70) for c in colour) + (255,)
        d.rectangle([3, 8, 7, 26], fill=wood, outline=dark)    # headboard
        d.rectangle([3, 18, 28, 24], fill=wood, outline=dark)  # frame
        d.rectangle([26, 18, 28, 27], fill=wood, outline=dark) # foot leg
        d.rectangle([3, 24, 5, 27], fill=wood, outline=dark)   # head leg
        d.rectangle([8, 12, 13, 17], fill=(240, 240, 244, 255), outline=(150, 150, 160, 255))  # pillow
        d.rectangle([13, 13, 28, 18], fill=blanket, outline=edge)  # blanket
        d.line([(14, 14), (27, 14)], fill=tuple(min(255, c + 40) for c in colour) + (255,))
        return img
    return draw


def boat():
    img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    wood, dark, light = (158, 114, 68, 255), (82, 56, 30, 255), (196, 150, 98, 255)
    d.polygon([(2, 14), (29, 14), (25, 25), (7, 25)], fill=wood, outline=dark)  # hull
    d.line([(4, 19), (27, 19)], fill=dark)                                         # plank seam
    d.line([(3, 15), (28, 15)], fill=light)                                        # gunwale
    d.rectangle([9, 11, 12, 14], fill=dark)                                       # seats
    d.rectangle([19, 11, 22, 14], fill=dark)
    d.line([(14, 6), (22, 24)], fill=dark, width=2)                               # oar
    d.rectangle([20, 22, 24, 27], fill=light, outline=dark)
    return img


def compost():
    img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.ellipse([4, 12, 28, 28], fill=(88, 62, 38, 255), outline=(44, 30, 16, 255))  # a heap
    for x, y in [(10, 17), (16, 15), (21, 19), (13, 22), (19, 24), (24, 22)]:
        d.ellipse([x - 2, y - 1, x + 2, y + 1], fill=(92, 140, 50, 255))           # leaf bits
    d.line([(16, 12), (14, 6)], fill=(60, 120, 40, 255), width=2)                   # a sprout
    d.ellipse([10, 3, 16, 8], fill=(80, 160, 60, 255))
    return img


def mushroom_stew():
    img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.pieslice([3, 6, 29, 30], 0, 180, fill=(150, 104, 62, 255), outline=(80, 52, 26, 255))  # bowl
    d.ellipse([5, 13, 27, 21], fill=(176, 120, 76, 255))                                    # stew
    d.ellipse([9, 14, 14, 18], fill=(210, 50, 44, 255))                                     # mushroom bits
    d.ellipse([17, 15, 22, 19], fill=(206, 170, 128, 255))
    return img


def berry_cookie():
    img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.ellipse([5, 5, 27, 27], fill=(214, 160, 96, 255), outline=(140, 92, 44, 255))
    for x, y in [(11, 11), (19, 10), (14, 19), (21, 20), (10, 17)]:
        d.ellipse([x - 2, y - 2, x + 2, y + 2], fill=(150, 40, 110, 255))
    return img


def egg():
    img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.ellipse([8, 4, 24, 29], fill=(246, 236, 214, 255), outline=(150, 128, 98, 255))  # shell
    d.ellipse([11, 8, 15, 14], fill=(255, 252, 244, 255))                               # shine
    d.ellipse([17, 18, 19, 20], fill=(214, 196, 164, 255))                              # speckles
    d.ellipse([12, 21, 14, 23], fill=(214, 196, 164, 255))
    return img


def fried_egg():
    img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.polygon([(5, 14), (9, 6), (18, 4), (26, 8), (28, 17), (24, 26), (14, 28), (6, 23)],
              fill=(252, 252, 246, 255), outline=(176, 168, 150, 255))                 # white
    d.ellipse([11, 10, 21, 20], fill=(250, 186, 32, 255), outline=(196, 120, 16, 255)) # yolk
    d.ellipse([13, 12, 16, 15], fill=(255, 230, 140, 255))                              # shine
    return img


def milk():
    img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.rectangle([13, 3, 19, 6], fill=(150, 110, 70, 255), outline=(90, 62, 34, 255))     # cork
    d.rectangle([12, 7, 20, 11], fill=(210, 232, 240, 255), outline=(120, 150, 165, 255)) # neck
    d.rounded_rectangle([7, 10, 25, 29], radius=4, fill=(250, 250, 248, 255),
                        outline=(120, 150, 165, 255))                                     # milk
    d.rectangle([10, 13, 12, 25], fill=(255, 255, 255, 255))                              # shine
    return img


def pancakes():
    img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    for y in (22, 17, 12):                                                                # a stack
        d.ellipse([3, y, 29, y + 8], fill=(226, 170, 92, 255), outline=(150, 96, 40, 255))
    d.ellipse([5, 12, 27, 18], fill=(236, 186, 110, 255))
    d.rectangle([13, 10, 19, 14], fill=(255, 236, 140, 255), outline=(200, 170, 60, 255))  # butter
    return img


def meat(cooked):
    """A drumstick: a meaty teardrop leaning to the top left, a bone out the bottom right."""
    def draw():
        img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
        d = ImageDraw.Draw(img)
        flesh, dark, light = (((156, 88, 44, 255), (86, 44, 18, 255), (200, 136, 80, 255)) if cooked
                              else ((214, 70, 78, 255), (120, 28, 38, 255), (246, 150, 150, 255)))
        bone, bone_dark = (246, 240, 226, 255), (140, 128, 108, 255)
        d.line([17, 17, 26, 26], fill=bone_dark, width=6)                          # bone
        d.line([17, 17, 26, 26], fill=bone, width=4)
        for x, y in ((28, 24), (24, 28)):                                          # its knuckle
            d.ellipse([x - 3, y - 3, x + 2, y + 2], fill=bone, outline=bone_dark)
        meat_outline = []                                                          # a teardrop on the diagonal
        for i in range(24):
            t = 2 * math.pi * i / 24
            u = 10.5 * math.cos(t)                                                 # along the bone
            v = 7.5 * math.sin(t) * (1 - 0.45 * max(0.0, math.cos(t)))             # across, thinner at the bone end
            meat_outline.append((12.5 + (u - v) * 0.7071, 12.5 + (u + v) * 0.7071))
        d.polygon(meat_outline, fill=flesh, outline=dark)                         # the meat
        d.line([(6, 15), (9, 19), (14, 20)], fill=dark, width=1)                   # shading
        d.line([(6, 9), (8, 6), (11, 5)], fill=light, width=2)                      # shine
        if cooked:
            d.line([(13, 7), (8, 12)], fill=dark, width=1)                         # crisp skin
            d.line([(17, 10), (11, 16)], fill=dark, width=1)
        return img
    return draw


# ─── Armor ───────────────────────────────────────────────────────────────

# (fill, dark edge) material by material, in ItemId order; the tool tiers'
# colours where there is one, so armor matches tools.
ARMOR_COLOURS = [TIERS[2],                          # copper
                 ((245, 205, 60), (140, 100, 10)),  # gold
                 TIERS[3], TIERS[5], TIERS[4], TIERS[6]]  # iron, emerald, ruby, diamond


def shades(fill, dark):
    light = tuple((c + 2 * 255) // 3 if c > 150 else min(255, c + 80) for c in fill)
    shade = tuple((c + d) // 2 for c, d in zip(fill, dark))
    return fill + (255,), dark + (255,), light + (255,), shade + (255,)


def armor(shape):
    def make(fill, dark):
        def draw():
            img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
            shape(img, ImageDraw.Draw(img), *shades(fill, dark))
            return img
        return draw
    return make


def helmet(img, d, fill, dark, light, shade):
    # A dome with an open face between two cheek guards.
    d.polygon([(5, 25), (5, 13), (8, 8), (12, 5), (19, 5), (23, 8), (26, 13), (26, 25),
               (20, 25), (20, 17), (11, 17), (11, 25)], fill=fill, outline=dark)
    d.line([(6, 15), (25, 15)], fill=shade, width=2)  # brow band
    d.line([(8, 12), (9, 10), (13, 7)], fill=light, width=2)


def chestplate(img, d, fill, dark, light, shade):
    # Broad shoulders, a scooped neck and a narrower waist.
    d.polygon([(3, 7), (10, 4), (13, 8), (18, 8), (21, 4), (28, 7), (29, 14), (24, 15),
               (23, 28), (8, 28), (7, 15), (2, 14)], fill=fill, outline=dark)
    d.line([(15, 11), (15, 27)], fill=shade, width=2)
    d.line([(9, 23), (22, 23)], fill=shade)
    d.line([(5, 9), (9, 7)], fill=light, width=2)
    d.line([(10, 13), (10, 19)], fill=light, width=2)


def leggings(img, d, fill, dark, light, shade):
    # A belt over two long legs with a clear gap between them.
    d.polygon([(7, 3), (24, 3), (26, 29), (19, 29), (17, 14), (14, 14), (12, 29), (5, 29)],
              fill=fill, outline=dark)
    d.rectangle([7, 3, 24, 7], fill=shade, outline=dark)  # belt
    d.rectangle([14, 4, 17, 6], fill=light)               # buckle
    d.line([(10, 10), (8, 25)], fill=light, width=2)


def gloves(img, d, fill, dark, light, shade):
    # A pair of gauntlets, mirrored: mitt, thumb inward, flared cuff.
    hand = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
    h = ImageDraw.Draw(hand)
    h.polygon([(2, 9), (4, 6), (9, 6), (11, 9), (11, 16), (13, 13), (15, 15), (11, 22),
               (3, 22)], fill=fill, outline=dark)
    h.polygon([(2, 22), (12, 22), (13, 27), (1, 27)], fill=shade, outline=dark)  # cuff
    for x in (5, 8):
        h.line([(x, 7), (x, 11)], fill=dark)  # fingers
    h.line([(4, 14), (4, 19)], fill=light, width=2)
    img.alpha_composite(hand)
    img.alpha_composite(hand.transpose(Image.Transpose.FLIP_LEFT_RIGHT))


def boots(img, d, fill, dark, light, shade):
    # A pair seen from the side, toes pointing right, one behind the other.
    for x, y in ((11, 3), (2, 11)):
        d.polygon([(x, y), (x + 9, y), (x + 9, y + 9), (x + 17, y + 12), (x + 17, y + 17),
                   (x, y + 17)], fill=fill, outline=dark)
        d.rectangle([x, y, x + 9, y + 3], fill=shade, outline=dark)           # cuff
        d.rectangle([x, y + 14, x + 17, y + 17], fill=shade, outline=dark)    # sole
        d.line([(x + 3, y + 6), (x + 3, y + 11)], fill=light, width=2)


ARMOR = [armor(shape)(*colour) for colour in ARMOR_COLOURS
         for shape in (helmet, chestplate, leggings, gloves, boots)]


def feather():
    img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    vane, edge, quill = (244, 240, 230, 255), (150, 142, 128, 255), (196, 180, 150, 255)
    d.polygon([(6, 27), (8, 14), (17, 5), (27, 4), (26, 13), (18, 22)], fill=vane, outline=edge)
    d.line([(5, 28), (25, 6)], fill=quill, width=2)               # the quill
    d.line([(11, 21), (15, 17)], fill=edge)                        # barbs
    d.line([(15, 24), (20, 18)], fill=edge)
    d.line([(14, 13), (19, 10)], fill=edge)
    return img


def bow():
    # Upright, the belly bulging to the right: held in the hand, the picture's
    # right is the way it points.
    img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    wood, dark, string = (160, 112, 64, 255), (84, 54, 26, 255), (236, 232, 220, 255)
    arc = [(10, 2), (16, 6), (21, 12), (23, 16), (21, 20), (16, 26), (10, 30)]
    d.line(arc, fill=dark, width=5, joint="curve")
    d.line(arc, fill=wood, width=3, joint="curve")
    d.line([(10, 2), (10, 30)], fill=string[:3] + (255,), width=1)  # the string
    d.rectangle([20, 14, 24, 18], fill=dark)                         # the grip
    d.rectangle([21, 15, 23, 17], fill=(120, 80, 44, 255))
    return img


def arrow():
    img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.line([(6, 26), (24, 8)], fill=(70, 48, 26, 255), width=3)    # the shaft
    d.line([(6, 26), (24, 8)], fill=(176, 130, 80, 255), width=1)
    d.polygon([(22, 5), (28, 3), (26, 10), (24, 12)], fill=(150, 154, 162, 255),
              outline=(70, 72, 80, 255))                           # the head
    for off in (0, 3):                                               # the fletching
        d.polygon([(5 + off, 27 - off), (3 + off, 21 - off), (9 + off, 23 - off)],
                  fill=(244, 240, 230, 255), outline=(150, 142, 128, 255))
    return img


def bone():
    img = Image.new("RGBA", (TILE, TILE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    fill, edge = (238, 234, 218, 255), (140, 132, 112, 255)
    d.line([(8, 24), (24, 8)], fill=edge, width=6)                # the shaft
    d.line([(8, 24), (24, 8)], fill=fill, width=4)
    for cx, cy in ((6, 22), (10, 26), (22, 6), (26, 10)):           # the knobs
        d.ellipse([cx - 3, cy - 3, cx + 3, cy + 3], fill=fill, outline=edge)
    d.line([(12, 21), (21, 12)], fill=(255, 255, 250, 255), width=1)
    return img


FISHING = [fishing_rod] + [fish(*c, cooked=cooked) for c in FISH for cooked in (False, True)] + [soggy_boot]

# Animal products, crafted and smelted items, after the shape-based
# materials, in ItemId order.
DRAWN = [wool, berries, shell, petals, sticks,
         ingot((200, 200, 206), (110, 110, 118), (236, 236, 242)),   # iron
         ingot((214, 120, 64), (120, 60, 28), (246, 170, 120)),     # copper
         ingot((240, 200, 60), (150, 110, 20), (255, 236, 140)),    # gold
         charcoal] + TOOLS + FISHING + [treasure_key, wooden_door] + [bed(c) for c in BED_COLOURS] + FARMING + [boat] + [
         compost, mushroom_stew, berry_cookie, egg, fried_egg, milk, pancakes, meat(False), meat(True)] + ARMOR + [
         feather, bow, arrow, bone]


def main():
    atlas = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    tiles = [tile_image(*spec) for spec in MATERIALS] + [draw() for draw in DRAWN]
    cols = COLS
    for i, tile in enumerate(tiles):
        atlas.paste(tile, ((i % cols) * TILE, (i // cols) * TILE))
    atlas.save(OUT)
    print(f"wrote {OUT}")


if __name__ == "__main__":
    main()
