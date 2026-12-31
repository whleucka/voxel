# Grumblegrove

A family voxel survival game in C++20 and OpenGL (GLFW, GLM, Dear ImGui, miniaudio), played together on a home network.

## Commands

- `make -j$(nproc)` builds `bin/app`. `DEBUG=1` for a debug build.
- `make test -j$(nproc)` builds and runs the doctest suite in `tests/`.
- Run from the repo root (`./bin/app`): assets and `res/` load by relative path.
- New `.cpp` files in `src/` and `tests/` are picked up automatically.

## Map

Headers are in `inc/<area>/`, sources in `src/<area>/`.

- `sim/`: the game simulation (`game.cpp`, `game_villages.cpp`, `protocol.hpp`)
- `core/`: engine loop, session, settings, config, screenshot mode (`shot.cpp`), dedicated server (`server.cpp`)
- `render/`: renderer, entity renderer, first-person view (`viewmodel.cpp`), camera
- `entity/`: creature types and box models (`entity_type.cpp`), brains, spawner, player model
- `block/`, `item/`, `inventory/`: blocks, items, recipes, mining, farming
- `world/`, `chunk/`, `biome/`: worldgen, saves, meshing
- `net/`: LAN server, connection and wire format (`wire.hpp`)
- `npc/`: villagers, houses, dialogue, shops
- `ui/`, `audio/`, `journal/`, `progress/`, `vitals/`, `combat/`, `physics/`, `player/`, `util/`
- `assets/`: shaders, music, sound, block art (XCF). `res/`: the block and item atlases.
- `docs/`: one page per topic (start at `docs/README.md`). Update it when behaviour changes.

## Rules that are easy to break

- **Saves:** only edits are saved; terrain is regenerated from the seed. A change to generation needs a new version in `inc/world/worldgen_version.hpp`, with old versions unchanged. Golden hashes in the tests guard this; do not update them to make a test pass.
- **Block IDs** are a `uint8_t` stored in saves, and all of them are used (255 is the Enchanting Table). A new block needs wider IDs in chunks, saves and the wire format first.
- **Enchantments** (`Enchant` in `inc/item/item_stack.hpp`) are stored in saves by number: add new ones at the end.
- **Recipes** are indexed over the network: add new ones at the end.
- **Protocol:** bump `kProtocolVersion` in `inc/net/wire.hpp` when the wire format or anything guests must agree on changes. Everyone then has to update together.
- **Tests** must never open a window or touch GL.
- **CI** is pinned to `ubuntu-24.04` because a golden hash differs on 26.04.
- **Music and sound** must be free to ship (CC0 or CC BY) and credited in `CREDITS.md` and the docs.
- **Art:** block textures are partly hand-made. `tools/gen_building_tiles.py --force` draws over existing art; use `--only NAME`.

## Checking visuals

```bash
./bin/app --shot out.png --hold "iron sword" --view front
./bin/app --shot animals.png --gallery animals --spin 35 --size 1500x1200
```

Galleries: `animals`, `enemies`, `people`, `hands`, `held` (every item). More flags in `docs/developer.md`.

## Releases

- Commits follow Conventional Commits, such as `feat(npc): ...`.
- Releases are annotated `vX.Y.Z` tags with a GitHub release, run from a clean `main`.
- Notes: a short summary, then New, Better, Fixes and Notes (save compatibility and protocol).
