#include "roguelike.hpp"

#include <cassert>
#include <iostream>

static void test_dungeon_bfs_connectivity_across_seeds() {
    for (uint64_t seed : {101ULL, 2026ULL, 9999ULL}) {
        rlg::DungeonMap map(44, 26);
        map.generate(seed);
        assert(map.rooms.size() >= 2U);
        assert(map.verify_full_connectivity());
    }
}

static void test_fov_shadowcasting_and_astar_routing() {
    rlg::DungeonMap map(12, 9);
    for (int y = 1; y < 8; y++) {
        for (int x = 1; x < 11; x++) {
            map.set_tile(x, y, rlg::Tile::Floor);
        }
    }
    // Pillar wall blocking sight and forcing A* detour
    for (int y = 2; y <= 6; y++) {
        map.set_tile(5, y, rlg::Tile::Wall);
    }

    rlg::VisibilityGrid grid(12, 9);
    rlg::compute_shadowcast_fov(map, {3, 4}, 8, grid);
    assert(grid.is_visible(4, 4));
    assert(!grid.is_visible(7, 4));  // shadowed behind pillar at x=5

    auto path = rlg::find_path_astar(map, {3, 4}, {7, 4});
    assert(!path.empty() && path.back() == (rlg::Coord{7, 4}));
    for (const auto& step : path) {
        assert(map.is_walkable(step.x, step.y));
    }
}

static void test_250_turn_deterministic_bot_and_saves() {
    rlg::GameState a;
    a.new_game(2026ULL);
    rlg::run_headless_bot(a, 250);
    assert(a.turn_count >= 250 || a.game_over);

    std::string ansi = rlg::render_ansi_frame(a, true);
    assert(ansi.find("Turn:") != std::string::npos);

    rlg::GameState b;
    b.new_game(2026ULL);
    rlg::run_headless_bot(b, 250);
    assert(a.turn_count == b.turn_count);
    assert(a.score == b.score);
    assert(a.player().pos == b.player().pos);

    std::string save_blob = a.serialize_save();
    rlg::GameState loaded;
    assert(loaded.deserialize_save(save_blob));
    assert(loaded.turn_count == a.turn_count && loaded.score == a.score);
    assert(loaded.player().pos == a.player().pos);

    save_blob[10] ^= 1;
    assert(!loaded.deserialize_save(save_blob));
}

int main() {
    test_dungeon_bfs_connectivity_across_seeds();
    test_fov_shadowcasting_and_astar_routing();
    test_250_turn_deterministic_bot_and_saves();
    std::cout << "cpp-roguelike-game: 3/3 suites passed\n";
    return 0;
}
