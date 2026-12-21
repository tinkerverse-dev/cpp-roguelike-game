#include "roguelike.hpp"

#include <algorithm>
#include <queue>

namespace rlg {

DungeonMap::DungeonMap(int w, int h)
    : width_(std::max(5, w)),
      height_(std::max(5, h)),
      tiles_(static_cast<size_t>(width_) * static_cast<size_t>(height_), Tile::Wall) {}

Tile DungeonMap::get_tile(int x, int y) const {
    if (!in_bounds(x, y)) return Tile::Wall;
    return tiles_[static_cast<size_t>(y * width_ + x)];
}

void DungeonMap::set_tile(int x, int y, Tile t) {
    if (in_bounds(x, y)) {
        tiles_[static_cast<size_t>(y * width_ + x)] = t;
    }
}

bool DungeonMap::is_walkable(int x, int y) const {
    Tile t = get_tile(x, y);
    return t == Tile::Floor || t == Tile::StairsDown;
}

void DungeonMap::carve_room(const Room& r) {
    for (int y = r.y; y < r.y + r.h; y++) {
        for (int x = r.x; x < r.x + r.w; x++) {
            set_tile(x, y, Tile::Floor);
        }
    }
}

void DungeonMap::carve_corridor(Coord a, Coord b) {
    int x = a.x;
    int y = a.y;
    while (x != b.x) {
        set_tile(x, y, Tile::Floor);
        x += (b.x > x) ? 1 : -1;
    }
    while (y != b.y) {
        set_tile(x, y, Tile::Floor);
        y += (b.y > y) ? 1 : -1;
    }
    set_tile(b.x, b.y, Tile::Floor);
}

namespace {

// Deterministic unbiased integer range over std::mt19937_64 (identical across libc++ and libstdc++).
int rand_int(std::mt19937_64& rng, int lo, int hi) {
    if (hi <= lo) {
        return lo;
    }
    uint64_t span = static_cast<uint64_t>(hi - lo) + 1ULL;
    uint64_t limit = (UINT64_MAX / span) * span;
    uint64_t v = rng();
    while (v >= limit) {
        v = rng();
    }
    return lo + static_cast<int>(v % span);
}

void split_and_carve(int x, int y, int w, int h, int depth, std::mt19937_64& rng,
                     std::vector<Room>& rooms_out) {
    if (w < 4 || h < 4) {
        rooms_out.push_back({x, y, std::max(1, w), std::max(1, h)});
        return;
    }
    if (depth >= 3 || (w < 14 && h < 12)) {
        int rw = std::min(w - 2, rand_int(rng, 3, std::max(3, w - 3)));
        int rh = std::min(h - 2, rand_int(rng, 3, std::max(3, h - 3)));
        int rx = rand_int(rng, x + 1, std::max(x + 1, x + w - rw - 1));
        int ry = rand_int(rng, y + 1, std::max(y + 1, y + h - rh - 1));
        rooms_out.push_back({rx, ry, rw, rh});
        return;
    }
    bool split_h = (w > h) ? false : ((h > w) ? true : (rng() % 2 == 0));
    if (split_h && h >= 12) {
        int cut = rand_int(rng, 6, h - 6);
        split_and_carve(x, y, w, cut, depth + 1, rng, rooms_out);
        split_and_carve(x, y + cut, w, h - cut, depth + 1, rng, rooms_out);
    } else if (w >= 14) {
        int cut = rand_int(rng, 7, w - 7);
        split_and_carve(x, y, cut, h, depth + 1, rng, rooms_out);
        split_and_carve(x + cut, y, w - cut, h, depth + 1, rng, rooms_out);
    } else {
        rooms_out.push_back({x + 1, y + 1, std::max(3, w - 2), std::max(3, h - 2)});
    }
}

}  // namespace

void DungeonMap::generate(uint64_t seed) {
    tiles_.assign(static_cast<size_t>(width_) * static_cast<size_t>(height_), Tile::Wall);
    rooms.clear();
    std::mt19937_64 rng(seed);
    split_and_carve(1, 1, width_ - 2, height_ - 2, 0, rng, rooms);
    if (rooms.empty()) {
        rooms.push_back({1, 1, std::max(1, width_ - 2), std::max(1, height_ - 2)});
    }
    for (const auto& r : rooms) {
        carve_room(r);
    }
    for (size_t i = 1U; i < rooms.size(); i++) {
        carve_corridor(rooms[i - 1U].center(), rooms[i].center());
    }

    // Controlled cellular organic erosion keeping interior 1-tile safe border
    std::vector<Tile> copy = tiles_;
    for (int y = 2; y < height_ - 2; y++) {
        for (int x = 2; x < width_ - 2; x++) {
            if (get_tile(x, y) != Tile::Wall) continue;
            int adj_floors = 0;
            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    if (is_walkable(x + dx, y + dy)) adj_floors++;
                }
            }
            if (adj_floors >= 3 && (rng() % 5U == 0U)) {
                copy[static_cast<size_t>(y * width_ + x)] = Tile::Floor;
            }
        }
    }
    tiles_ = std::move(copy);

    player_spawn = rooms.front().center();
    stairs_pos = rooms.back().center();
    if (stairs_pos == player_spawn) {
        const Room& r = rooms.back();
        Coord alt{r.x + r.w - 1, r.y + r.h - 1};
        if (alt == player_spawn) {
            alt = {r.x, r.y};
        }
        stairs_pos = alt;
    }
    set_tile(player_spawn.x, player_spawn.y, Tile::Floor);
    set_tile(stairs_pos.x, stairs_pos.y, Tile::StairsDown);
}

bool DungeonMap::verify_full_connectivity() const {
    if (!is_walkable(player_spawn.x, player_spawn.y)) {
        return false;
    }
    size_t total_walkable = 0U;
    for (Tile t : tiles_) {
        if (t == Tile::Floor || t == Tile::StairsDown) total_walkable++;
    }
    std::vector<uint8_t> seen(tiles_.size(), 0U);
    std::queue<Coord> q;
    q.push(player_spawn);
    seen[static_cast<size_t>(player_spawn.y * width_ + player_spawn.x)] = 1U;
    size_t reached = 0U;
    static constexpr int DX[4] = {1, -1, 0, 0};
    static constexpr int DY[4] = {0, 0, 1, -1};

    while (!q.empty()) {
        Coord cur = q.front();
        q.pop();
        reached++;
        for (int k = 0; k < 4; k++) {
            int nx = cur.x + DX[k];
            int ny = cur.y + DY[k];
            if (in_bounds(nx, ny) && is_walkable(nx, ny)) {
                size_t idx = static_cast<size_t>(ny * width_ + nx);
                if (!seen[idx]) {
                    seen[idx] = 1U;
                    q.push({nx, ny});
                }
            }
        }
    }
    return reached == total_walkable;
}

}  // namespace rlg
