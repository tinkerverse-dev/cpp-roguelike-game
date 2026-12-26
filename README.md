# cpp-roguelike-game

[![CI](https://github.com/tinkerverse-dev/cpp-roguelike-game/actions/workflows/ci.yml/badge.svg)](https://github.com/tinkerverse-dev/cpp-roguelike-game/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

A turn-based terminal roguelike engine and deterministic headless simulation driver written in pure C++20 STL. It pairs BSP + cellular cavern dungeon generation (verified by BFS connectivity) with 8-octant recursive shadowcasting FOV, fog-of-war memory, A* monster pathfinding, an energy-based turn scheduler, equipment/inventory progression, FNV-1a checksummed `RLK1` save/load snapshots, and an ANSI terminal renderer.

## Architecture

```text
  DungeonMap::generate(seed) ---> BSP rooms + corridors + cellular erosion
                                           |
                                           v (BFS full-connectivity check)
  +-------------------------------------------------------------------+
  |                          GameState Loop                           |
  |  Player Move / Attack / Pickup / Potion / StairsDown (victory)    |
  |        |                                                          |
  |        v                                                          |
  |  compute_shadowcast_fov() ---> VisibilityGrid (visible+explored)  |
  |        |                                                          |
  |        v                                                          |
  |  advance_world_turns()    ---> Energy >= 100: A* Chase / Ranged / |
  |                                Patrol AI & melee combat           |
  +-------------------------------------------------------------------+
           |                                      |
           v                                      v
  render_ansi_frame(color)              serialize_save() / deserialize_save()
  (ANSI or plain ASCII HUD)             (RLK1 text format + FNV-1a CHK)
```

## Module Layout

- `include/roguelike.hpp`: `DungeonMap`, `VisibilityGrid`, `Actor`, `Item`, `GameState`, bot driver, and ANSI renderer APIs
- `src/dungeon.cpp`: BSP room partitioning, corridor carving, organic wall erosion, and BFS connectivity check
- `src/fov_path.cpp`: 8-octant recursive shadowcasting FOV and bounded 4-neighbor A* shortest-path search
- `src/engine.cpp`: combat, item pickup/potions, death/victory transitions, energy scheduler, `RLK1` save codec, and `run_headless_bot`
- `src/ansi_ui.cpp`: ANSI color / plain ASCII map and status HUD renderer
- `src/main.cpp`: CLI entrypoint (`--bot <turns>` with argument validation)
- `tests/test_main.cpp`: 8 unit tests covering dungeon connectivity, FOV symmetry/blocking, A* detours/bounds, combat/items/death/victory, 250-turn replay determinism, and `RLK1` save rejection

## Build, Run, and Test

```sh
make all
./build/roguelike --bot 250
make test
make sanitize
```

Sample HUD line:

```text
HP: 23/36 | ATK: +0 | DEF: +0 | Turn: 250 | Score: 155
```

## Design Trade-offs

- **Headless ANSI rendering and deterministic bot driver**: avoiding `ncurses`/SDL keeps the build zero-dependency and lets full multi-hundred-turn simulations run repeatably under ASan/UBSan in CI.
- **Cross-platform `RLK1` saves**: dungeon generation uses an unbiased integer range helper over `std::mt19937_64` (avoiding `std::uniform_int_distribution` differences between `libc++` and `libstdc++`), and saves persist dynamic actor, item, inventory, and explored fog-of-war bitmask state with atomic FNV-1a validation.
- **4-neighbor orthogonal movement**: restricting A* and combat to cardinal steps keeps corridor navigation predictable and matches the BFS connectivity model.

## License

MIT
