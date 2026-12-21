#pragma once

#include <cstdint>
#include <optional>
#include <random>
#include <string>
#include <vector>

namespace rlg {

struct Coord {
    int x{0};
    int y{0};
    bool operator==(const Coord& o) const { return x == o.x && y == o.y; }
    bool operator!=(const Coord& o) const { return !(*this == o); }
};

enum class Tile : uint8_t {
    Wall = 0,
    Floor = 1,
    StairsDown = 2
};

enum class ItemKind : uint8_t {
    Potion = 0,
    Sword = 1,
    Shield = 2
};

struct Item {
    int id{0};
    ItemKind kind{ItemKind::Potion};
    std::string name;
    int power{0};
    Coord pos{};
};

enum class AiBehavior : uint8_t {
    Patrol = 0,
    Chase = 1,
    Ranged = 2
};

struct Actor {
    int id{0};
    bool is_player{false};
    char glyph{'g'};
    std::string name;
    Coord pos{};
    int hp{20};
    int max_hp{20};
    int base_atk{4};
    int base_def{1};
    int speed{100};
    int energy{0};
    AiBehavior behavior{AiBehavior::Chase};
    bool alive{true};
    int patrol_dir{1};
};

struct Room {
    int x{0}, y{0}, w{0}, h{0};
    Coord center() const { return {x + w / 2, y + h / 2}; }
};

class DungeonMap {
public:
    DungeonMap(int w = 48, int h = 28);

    void generate(uint64_t seed);
    int width() const { return width_; }
    int height() const { return height_; }
    bool in_bounds(int x, int y) const { return x >= 0 && x < width_ && y >= 0 && y < height_; }
    Tile get_tile(int x, int y) const;
    void set_tile(int x, int y, Tile t);
    bool is_walkable(int x, int y) const;
    bool is_opaque(int x, int y) const { return !is_walkable(x, y); }
    bool verify_full_connectivity() const;

    std::vector<Room> rooms;
    Coord player_spawn{1, 1};
    Coord stairs_pos{1, 1};

private:
    int width_;
    int height_;
    std::vector<Tile> tiles_;
    void carve_room(const Room& r);
    void carve_corridor(Coord a, Coord b);
};

struct VisibilityGrid {
    int width{0};
    int height{0};
    std::vector<uint8_t> visible;
    std::vector<uint8_t> explored;

    VisibilityGrid() = default;
    VisibilityGrid(int w, int h)
        : width(w > 0 ? w : 0),
          height(h > 0 ? h : 0),
          visible(static_cast<size_t>(width) * static_cast<size_t>(height), 0U),
          explored(static_cast<size_t>(width) * static_cast<size_t>(height), 0U) {}

    bool is_visible(int x, int y) const;
    bool is_explored(int x, int y) const;
};

void compute_shadowcast_fov(const DungeonMap& map, Coord origin, int radius, VisibilityGrid& grid);
std::vector<Coord> find_path_astar(const DungeonMap& map, Coord start, Coord goal, int max_steps = 1024);

struct GameState {
    uint64_t seed{2026ULL};
    int turn_count{0};
    int score{0};
    DungeonMap map;
    VisibilityGrid fov;
    std::vector<Actor> actors;
    std::vector<Item> floor_items;
    std::vector<Item> inventory;
    int weapon_bonus{0};
    int armor_bonus{0};
    std::vector<std::string> log;
    bool game_over{false};
    bool victory{false};

    void new_game(uint64_t world_seed, int width = 44, int height = 26);
    void recompute_fov();
    Actor& player() { return actors[0]; }
    const Actor& player() const { return actors[0]; }
    bool step_player_move(int dx, int dy);
    void step_player_use_potion();
    void advance_world_turns();
    std::string serialize_save() const;
    bool deserialize_save(const std::string& blob);
};

void run_headless_bot(GameState& state, int max_turns);
std::string render_ansi_frame(const GameState& state, bool color = true);

}  // namespace rlg
