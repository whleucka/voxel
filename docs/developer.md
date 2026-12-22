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

## The engine

- Greedy meshing with frustum culling, multi-threaded chunk generation and deterministic, seeded worldgen.
- Sky and block lighting, shadow mapping, and transparent and cut-out blocks.
- A Dear ImGui debug panel (F12).
