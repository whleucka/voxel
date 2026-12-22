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

`--title main|worlds|multiplayer|settings` takes a picture of the title screen
instead. It shows the default settings, the scenic seed and two made-up worlds
(in `saves/shot-title`), never yours; `--wait` is the time the scene behind it
gets to load.

```bash
./bin/app --shot title.png --title main --size 1280x720 --wait 8
```

`--gallery animals|enemies|people|hands` draws a whole set side by side on a
plain backdrop (no world), for checking models: `--spin` turns them all, and
`--swing` poses the hands. A wide `--size` suits `hands`.

```bash
./bin/app --shot animals.png --gallery animals --spin 35 --size 1500x1200
```

## The engine

- Greedy meshing with frustum culling, multi-threaded chunk generation and deterministic, seeded worldgen.
- Sky and block lighting, shadow mapping, and transparent and cut-out blocks.
- A Dear ImGui debug panel (F12).
