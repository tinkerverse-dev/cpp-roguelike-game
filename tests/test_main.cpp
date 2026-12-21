#include "roguelike.hpp"

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {

int g_tests_run = 0;

void require(bool cond, const char* expr, int line) {
    if (!cond) {
        std::cerr << "FAIL at line " << line << ": " << expr << "\n";
        std::exit(1);
    }
}

#define CHECK(cond) require((cond), #cond, __LINE__)

uint32_t fnv1a_str(const std::string& s) {
    uint32_t h = 2166136261U;
    for (unsigned char c : s) {
        h ^= c;
        h *= 16777619U;
    }
    return h;
}

std::string resign_save(const std::string& payload) {
    char tail[32];
    std::snprintf(tail, sizeof(tail), "CHK %08X\n", fnv1a_str(payload));
    return payload + tail;
}

void test_dungeon_bsp_cellular_connectivity_across_seeds() {
    for (uint64_t seed : {1ULL, 101ULL, 777ULL, 2026ULL, 4242ULL, 9999ULL}) {
        rlg::DungeonMap map(44, 26);
        map.generate(seed);
        CHECK(map.rooms.size() >= 2U);
        CHECK(map.verify_full_connectivity());
        CHECK(map.is_walkable(map.player_spawn.x, map.player_spawn.y));
        CHECK(map.get_tile(map.stairs_pos.x, map.stairs_pos.y) == rlg::Tile::StairsDown);
    }

    // Small/invalid dimensions clamp safely to 5x5 without overflow and keep spawn distinct from stairs.
    rlg::DungeonMap tiny(2, -4);
    CHECK(tiny.width() == 5 && tiny.height() == 5);
    tiny.generate(42ULL);
    CHECK(tiny.verify_full_connectivity());
    CHECK(tiny.player_spawn != tiny.stairs_pos);
    CHECK(tiny.get_tile(tiny.player_spawn.x, tiny.player_spawn.y) == rlg::Tile::Floor);
    CHECK(tiny.get_tile(tiny.stairs_pos.x, tiny.stairs_pos.y) == rlg::Tile::StairsDown);
}

void test_shadowcast_fov_symmetry_wall_blocking_and_bounds() {
    rlg::DungeonMap map(15, 11);
    for (int y = 1; y < 10; y++) {
        for (int x = 1; x < 14; x++) {
            map.set_tile(x, y, rlg::Tile::Floor);
        }
    }
    // Central pillar wall at x=7, y=3..7.
    for (int y = 3; y <= 7; y++) {
        map.set_tile(7, y, rlg::Tile::Wall);
    }

    rlg::VisibilityGrid g1(15, 11);
    rlg::compute_shadowcast_fov(map, {4, 5}, 6, g1);
    CHECK(g1.is_visible(4, 5));
    CHECK(g1.is_visible(6, 5));
    CHECK(g1.is_visible(7, 5));   // wall face itself is visible
    CHECK(!g1.is_visible(9, 5));  // shadowed behind pillar
    CHECK(!g1.is_visible(12, 5)); // beyond radius

    // Symmetry check in open space: (4,5) sees (6,2) iff (6,2) sees (4,5).
    CHECK(g1.is_visible(6, 2));
    rlg::VisibilityGrid g2(15, 11);
    rlg::compute_shadowcast_fov(map, {6, 2}, 6, g2);
    CHECK(g2.is_visible(4, 5));

    // Fog-of-war explored memory persists when origin moves away.
    rlg::compute_shadowcast_fov(map, {12, 5}, 3, g1);
    CHECK(!g1.is_visible(4, 5));
    CHECK(g1.is_explored(4, 5));

    // Mismatched grid auto-resizes and negative radius clears visibility safely.
    rlg::VisibilityGrid mismatch(2, 2);
    rlg::compute_shadowcast_fov(map, {4, 5}, -1, mismatch);
    CHECK(mismatch.width == 15 && mismatch.height == 11 && !mismatch.is_visible(4, 5));
}

void test_astar_pathfinding_detour_unreachable_and_bounds() {
    rlg::DungeonMap map(12, 9);
    for (int y = 1; y < 8; y++) {
        for (int x = 1; x < 11; x++) {
            map.set_tile(x, y, rlg::Tile::Floor);
        }
    }
    // Partial wall forces detour around y=1 or y=7.
    for (int y = 2; y <= 6; y++) {
        map.set_tile(5, y, rlg::Tile::Wall);
    }

    auto path = rlg::find_path_astar(map, {3, 4}, {7, 4});
    CHECK(!path.empty() && path.back() == (rlg::Coord{7, 4}));
    rlg::Coord prev{3, 4};
    for (const auto& step : path) {
        CHECK(map.is_walkable(step.x, step.y));
        int manhattan = std::abs(step.x - prev.x) + std::abs(step.y - prev.y);
        CHECK(manhattan == 1);
        prev = step;
    }

    // Seal off column x=5 completely -> unreachable target returns empty path.
    map.set_tile(5, 1, rlg::Tile::Wall);
    map.set_tile(5, 7, rlg::Tile::Wall);
    CHECK(rlg::find_path_astar(map, {3, 4}, {7, 4}).empty());

    // Start==goal, out-of-bounds start/goal, wall start, and max_steps<=0 return empty safely.
    CHECK(rlg::find_path_astar(map, {3, 4}, {3, 4}).empty());
    CHECK(rlg::find_path_astar(map, {-1, -1}, {7, 4}).empty());
    CHECK(rlg::find_path_astar(map, {3, 4}, {99, 99}).empty());
    CHECK(rlg::find_path_astar(map, {0, 0}, {3, 4}).empty());
    CHECK(rlg::find_path_astar(map, {3, 4}, {4, 4}, 0).empty());
}

void test_combat_items_inventory_and_potion_bounds() {
    rlg::GameState gs;
    gs.new_game(2026ULL, 16, 12);
    gs.map = rlg::DungeonMap(16, 12);
    for (int y = 1; y < 11; y++) {
        for (int x = 1; x < 15; x++) {
            gs.map.set_tile(x, y, rlg::Tile::Floor);
        }
    }
    gs.fov = rlg::VisibilityGrid(16, 12);
    gs.actors.clear();
    gs.floor_items.clear();
    gs.inventory.clear();

    gs.actors.push_back({0, true, '@', "Hero", {3, 5}, 20, 36, 6, 2, 100, 0, rlg::AiBehavior::Chase, true, 1});
    gs.actors.push_back({1, false, 'g', "Goblin", {7, 5}, 10, 10, 4, 1, 100, 0, rlg::AiBehavior::Chase, true, 1});

    gs.floor_items.push_back({10, rlg::ItemKind::Sword, "Iron Blade", 4, {4, 5}});
    gs.floor_items.push_back({11, rlg::ItemKind::Shield, "Oak Shield", 3, {5, 5}});
    gs.floor_items.push_back({12, rlg::ItemKind::Potion, "Healing Herb", 25, {6, 5}});
    gs.recompute_fov();

    // Pick up sword (+4 ATK), shield (+3 DEF), potion.
    CHECK(gs.step_player_move(1, 0));  // to (4,5) sword
    CHECK(gs.weapon_bonus == 4 && gs.score == 10);
    CHECK(gs.step_player_move(1, 0));  // to (5,5) shield
    CHECK(gs.armor_bonus == 3 && gs.score == 20);
    // Goblin may have stepped onto (6,5) toward player; move/attack until goblin dies.
    int guard = 0;
    while (gs.actors[1].alive && guard < 10) {
        int dx = (gs.actors[1].pos.x > gs.player().pos.x) ? 1 : -1;
        CHECK(gs.step_player_move(dx, 0));
        guard++;
    }
    CHECK(!gs.actors[1].alive && gs.actors[1].hp == 0);
    CHECK(gs.score >= 45);

    // Step onto potion tile if not yet picked up, then drink and verify HP caps at max_hp.
    if (gs.inventory.empty() && !gs.floor_items.empty()) {
        gs.player().pos = {gs.floor_items[0].pos.x - 1, gs.floor_items[0].pos.y};
        CHECK(gs.step_player_move(1, 0));
    }
    CHECK(gs.inventory.size() == 1U);
    gs.player().hp = 30;
    gs.step_player_use_potion();
    CHECK(gs.inventory.empty() && gs.player().hp == gs.player().max_hp);

    // Using potion with empty inventory does not advance turn.
    int turns_before = gs.turn_count;
    gs.step_player_use_potion();
    CHECK(gs.turn_count == turns_before);
}

void test_death_and_victory_state_bounds() {
    // 1. Player death prevents further movement and potion revival.
    rlg::GameState death_gs;
    death_gs.new_game(101ULL, 12, 10);
    death_gs.map = rlg::DungeonMap(12, 10);
    for (int y = 1; y < 9; y++) {
        for (int x = 1; x < 11; x++) {
            death_gs.map.set_tile(x, y, rlg::Tile::Floor);
        }
    }
    death_gs.fov = rlg::VisibilityGrid(12, 10);
    death_gs.actors.clear();
    death_gs.actors.push_back({0, true, '@', "Hero", {5, 5}, 1, 36, 2, 0, 100, 0, rlg::AiBehavior::Chase, true, 1});
    death_gs.actors.push_back({1, false, 'g', "Brute", {6, 5}, 50, 50, 10, 0, 100, 0, rlg::AiBehavior::Chase, true, 1});
    death_gs.inventory.push_back({2, rlg::ItemKind::Potion, "Healing Herb", 12, {0, 0}});
    death_gs.recompute_fov();

    // Attack Brute -> Brute counter-attacks and kills Hero.
    CHECK(death_gs.step_player_move(1, 0));
    CHECK(death_gs.game_over && !death_gs.victory);
    CHECK(!death_gs.player().alive && death_gs.player().hp == 0);
    CHECK(!death_gs.step_player_move(-1, 0));
    death_gs.step_player_use_potion();
    CHECK(death_gs.player().hp == 0 && !death_gs.player().alive);

    // 2. Stepping onto StairsDown triggers victory and ends the run.
    rlg::GameState win_gs;
    win_gs.new_game(101ULL, 12, 10);
    win_gs.map = rlg::DungeonMap(12, 10);
    for (int y = 1; y < 9; y++) {
        for (int x = 1; x < 11; x++) {
            win_gs.map.set_tile(x, y, rlg::Tile::Floor);
        }
    }
    win_gs.map.set_tile(6, 5, rlg::Tile::StairsDown);
    win_gs.fov = rlg::VisibilityGrid(12, 10);
    win_gs.actors.clear();
    win_gs.actors.push_back({0, true, '@', "Hero", {5, 5}, 36, 36, 6, 2, 100, 0, rlg::AiBehavior::Chase, true, 1});
    win_gs.recompute_fov();

    CHECK(win_gs.step_player_move(1, 0));
    CHECK(win_gs.victory && win_gs.game_over && win_gs.score == 100);
    CHECK(!win_gs.step_player_move(-1, 0));
}

void test_250_turn_deterministic_replay_invariance() {
    // Verify deterministic replay across 250 turns (or until game_over) on multiple seeds.
    for (uint64_t seed : {2026ULL, 4242ULL}) {
        rlg::GameState a;
        a.new_game(seed);
        rlg::run_headless_bot(a, 250);
        CHECK(a.turn_count >= 250 || a.game_over);

        rlg::GameState b;
        b.new_game(seed);
        rlg::run_headless_bot(b, 250);

        CHECK(a.turn_count == b.turn_count);
        CHECK(a.score == b.score);
        CHECK(a.game_over == b.game_over && a.victory == b.victory);
        CHECK(a.player().pos == b.player().pos && a.player().hp == b.player().hp);
        CHECK(a.serialize_save() == b.serialize_save());
        CHECK(rlg::render_ansi_frame(a, true) == rlg::render_ansi_frame(b, true));
    }
}

void test_save_rlk1_roundtrip_and_rejection() {
    // Run 120 turns so floor items are cleared and bot relies on fog-of-war explored memory.
    rlg::GameState orig;
    orig.new_game(2026ULL);
    rlg::run_headless_bot(orig, 120);

    std::string blob = orig.serialize_save();
    rlg::GameState loaded;
    CHECK(loaded.deserialize_save(blob));
    CHECK(loaded.fov.explored == orig.fov.explored);
    CHECK(loaded.serialize_save() == blob);

    // Continuing bot 40 more turns from loaded state matches uninterrupted orig bit-for-bit!
    rlg::GameState cont_orig = orig;
    rlg::run_headless_bot(cont_orig, 40);
    rlg::run_headless_bot(loaded, 40);
    CHECK(cont_orig.turn_count == loaded.turn_count);
    CHECK(cont_orig.score == loaded.score);
    CHECK(cont_orig.player().pos == loaded.player().pos);
    CHECK(cont_orig.serialize_save() == loaded.serialize_save());

    // Snapshot loaded state before negative deserialization tests (must stay untouched!).
    std::string intact_before = loaded.serialize_save();

    // 1. Payload byte flip.
    std::string bad_byte = blob;
    bad_byte[8] ^= 1;
    CHECK(!loaded.deserialize_save(bad_byte));

    // 2. Trailing garbage after checksum.
    CHECK(!loaded.deserialize_save(blob + "EXTRA"));

    // 3. Truncated blob.
    CHECK(!loaded.deserialize_save(blob.substr(0U, blob.size() / 2U)));

    // 4. Wrong format version (RLK2) even with valid recomputed checksum.
    size_t chk_pos = blob.rfind("CHK ");
    std::string payload = blob.substr(0U, chk_pos);
    std::string wrong_ver = payload;
    wrong_ver[3] = '2';
    CHECK(!loaded.deserialize_save(resign_save(wrong_ver)));

    // 5. Out-of-bounds map dimensions (mw=9999) with valid recomputed checksum.
    std::string bad_dims = "RLK1 2026 0 0 0 0 9999 26 0 0\n1 1 36 36\n1\n0 1 64 1 1 36 1 0 1\n0\n0\nEXP 00\n";
    CHECK(!loaded.deserialize_save(resign_save(bad_dims)));

    // 6. Missing or corrupted EXP explored bitmask rejected cleanly even with valid checksum.
    size_t exp_pos = payload.rfind("EXP ");
    CHECK(exp_pos != std::string::npos);
    std::string no_exp = payload.substr(0U, exp_pos);
    CHECK(!loaded.deserialize_save(resign_save(no_exp)));
    std::string bad_exp = payload;
    bad_exp[exp_pos + 4U] = 'Z';
    CHECK(!loaded.deserialize_save(resign_save(bad_exp)));

    // Existing GameState must remain completely intact after all rejected loads.
    CHECK(loaded.serialize_save() == intact_before);

    // Uninitialized default-constructed GameState must not crash on render/save/bot.
    rlg::GameState uninit;
    CHECK(uninit.serialize_save().empty());
    rlg::run_headless_bot(uninit, 10);
    std::string empty_frame = rlg::render_ansi_frame(uninit, false);
    CHECK(empty_frame.find("HP: 0/0") != std::string::npos);
}

void test_ansi_ui_color_and_plain_rendering() {
    rlg::GameState gs;
    gs.new_game(2026ULL);
    std::string colored = rlg::render_ansi_frame(gs, true);
    std::string plain = rlg::render_ansi_frame(gs, false);

    CHECK(colored.find("\x1b[") != std::string::npos);
    CHECK(colored.find("HP:") != std::string::npos && colored.find("Turn:") != std::string::npos);
    CHECK(plain.find('\x1b') == std::string::npos);
    CHECK(plain.find('@') != std::string::npos);
    CHECK(plain.find("Score:") != std::string::npos);
}

#define RUN_TEST(fn)                                       \
    do {                                                   \
        fn();                                              \
        g_tests_run++;                                     \
        std::cout << "  [PASS] " << #fn << "\n";           \
    } while (false)

}  // namespace

int main() {
    RUN_TEST(test_dungeon_bsp_cellular_connectivity_across_seeds);
    RUN_TEST(test_shadowcast_fov_symmetry_wall_blocking_and_bounds);
    RUN_TEST(test_astar_pathfinding_detour_unreachable_and_bounds);
    RUN_TEST(test_combat_items_inventory_and_potion_bounds);
    RUN_TEST(test_death_and_victory_state_bounds);
    RUN_TEST(test_250_turn_deterministic_replay_invariance);
    RUN_TEST(test_save_rlk1_roundtrip_and_rejection);
    RUN_TEST(test_ansi_ui_color_and_plain_rendering);
    std::cout << "cpp-roguelike-game: " << g_tests_run << "/" << g_tests_run << " tests passed\n";
    return 0;
}
