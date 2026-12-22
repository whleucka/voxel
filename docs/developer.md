# For developers

[Back to the docs](README.md)

## Testing

```bash
make test
```

This builds and runs the unit tests in `tests/` (doctest). They exercise the
game simulation directly and never open a window, so they also run in CI.

## Screenshots from the command line

```bash
./bin/app --shot out.png --hold "iron sword" --view front --swing 0.4
```

This opens a throwaway world (`saves/shot`, wiped each time, so your own worlds
are never touched) in a hidden window, sets the scene up, saves one picture and
quits. It's for checking how things look without playing: `--view` is `first`,
`behind` or `front`; `--hold` an item's name or number; `--swing` how far
through a swing (0 to 1); `--crouch`; `--spin` turns the figure (degrees) and
`--pitch` tilts where it looks; `--wait` is the seconds to let the world load
(default 4); `--size 900x700`; `--seed`; `--draw 0..1` shows a bow drawn that far; `--spawn skeleton` drops a creature three
blocks ahead (enemies that vanish by day make it an evening shot).

`--title main|worlds|multiplayer|settings|character` takes a picture of the title screen
instead. It shows the default settings, the scenic seed and two made-up worlds
(in `saves/shot-title`), never yours; `--wait` is the time the scene behind it
gets to load.

```bash
./bin/app --shot title.png --title main --size 1280x720 --wait 8
```

`--gallery animals|enemies|people|hands|hair|hair-helmet|accessories|outfits` draws a whole set
side by side on a plain backdrop (no world), for checking models: `--spin` turns them all, and
`--swing` poses the hands. A wide `--size` suits `hands`.

```bash
./bin/app --shot animals.png --gallery animals --spin 35 --size 1500x1200
```

`hair` shows every hair style, one column each, in this order: short, long,
ponytail, pigtails, bun, braids, curly, spiky, mohawk, bald. The rows are the
girl from the front and the back, then the boy from the front and the back.
`hair-helmet` is the same sheet under an iron helmet. `--spin 35` turns them
three-quarters on, which shows the shapes best.

```bash
./bin/app --shot hair.png --gallery hair --spin 35 --size 2500x1300
```

A look's default style, `auto`, is the figure's own hair, as it was before
there were styles; it has no column of its own.

`accessories` shows everything that can be worn, one column each, in this
order: bow, flower crown, cap, beanie, cat ears, cowboy hat, glasses, then the
earrings (hoops, pearls, hearts, gems). The rows are as for `hair`, with long
hair on the girl and short on the boy.

```bash
./bin/app --shot accessories.png --gallery accessories --spin 35 --size 3300x1300
```

`outfits` shows whole figures in every outfit, one column each, in this order:
classic, t-shirt, stripes, star, hoodie, overalls, dress, shorts, skirt, then
overalls over shorts and over a skirt. The rows are as for `hair`.
`outfits-armor` is the same sheet in a full set of iron.

```bash
./bin/app --shot outfits.png --gallery outfits --spin 35 --size 3300x2000
```

## The engine

- Greedy meshing with frustum culling, multi-threaded chunk generation and deterministic, seeded worldgen.
- Sky and block lighting, shadow mapping, and transparent and cut-out blocks.
- A Dear ImGui debug panel (F12).
