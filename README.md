# cpp-roguelike-game

A turn-based terminal roguelike game and deterministic simulation engine written in pure C++20 STL. It combines BSP + cellular cavern dungeon generation with BFS connectivity guarantees, recursive shadowcasting Field of View with fog-of-war memory, A* enemy pathfinding, an energy-based turn scheduler, equipment/inventory progression, checksummed save/load snapshots, and an ANSI terminal UI paired with a headless bot driver for automated CI testing.

## Features

- Procedural BSP room layout merged with cellular automata pockets and BFS connectivity verification
- Symmetric 8-octant shadowcasting FOV and explored-tile fog-of-war persistence
- A* shortest-path navigation and monster behaviors (`Patrol`, `Chase`, `Ranged`)
- Energy scheduler (`100` threshold per turn), inventory items, and melee/ranged combat
- Safe checksummed text save/load format (`RLK1`)
- ANSI color terminal renderer and deterministic headless simulation driver (`run_headless_bot`)

## Build and Test

```sh
make all
./build/roguelike --bot 250
make test
make sanitize
```

## License

MIT
