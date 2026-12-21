#include "roguelike.hpp"

#include <algorithm>
#include <cmath>
#include <queue>

namespace rlg {

bool VisibilityGrid::is_visible(int x, int y) const {
    if (x < 0 || x >= width || y < 0 || y >= height) return false;
    return visible[static_cast<size_t>(y * width + x)] != 0U;
}

bool VisibilityGrid::is_explored(int x, int y) const {
    if (x < 0 || x >= width || y < 0 || y >= height) return false;
    return explored[static_cast<size_t>(y * width + x)] != 0U;
}

namespace {

constexpr int OCTANT_MULT[4][8] = {
    {1, 0, 0, -1, -1, 0, 0, 1},
    {0, 1, -1, 0, 0, -1, 1, 0},
    {0, 1, 1, 0, 0, -1, -1, 0},
    {1, 0, 0, 1, -1, 0, 0, -1},
};

void cast_light(const DungeonMap& map, VisibilityGrid& grid, Coord origin, int row,
                float start_slope, float end_slope, int radius, size_t oct) {
    if (start_slope < end_slope) return;
    int radius2 = radius * radius;
    float next_start = start_slope;

    for (int i = row; i <= radius; i++) {
        bool blocked = false;
        int dy = -i;
        for (int dx = -i; dx <= 0; dx++) {
            float l_slope = (static_cast<float>(dx) - 0.5f) / (static_cast<float>(dy) + 0.5f);
            float r_slope = (static_cast<float>(dx) + 0.5f) / (static_cast<float>(dy) - 0.5f);
            if (start_slope < r_slope) continue;
            if (end_slope > l_slope) break;

            int mx = origin.x + dx * OCTANT_MULT[0][oct] + dy * OCTANT_MULT[1][oct];
            int my = origin.y + dx * OCTANT_MULT[2][oct] + dy * OCTANT_MULT[3][oct];
            if (dx * dx + dy * dy <= radius2 && map.in_bounds(mx, my)) {
                size_t idx = static_cast<size_t>(my * grid.width + mx);
                grid.visible[idx] = 1U;
                grid.explored[idx] = 1U;
            }

            if (blocked) {
                if (map.is_opaque(mx, my)) {
                    next_start = r_slope;
                } else {
                    blocked = false;
                    start_slope = next_start;
                }
            } else if (map.is_opaque(mx, my) && i < radius) {
                blocked = true;
                cast_light(map, grid, origin, i + 1, start_slope, l_slope, radius, oct);
                next_start = r_slope;
            }
        }
        if (blocked) break;
    }
}

}  // namespace

void compute_shadowcast_fov(const DungeonMap& map, Coord origin, int radius, VisibilityGrid& grid) {
    if (grid.width != map.width() || grid.height != map.height()) {
        grid = VisibilityGrid(map.width(), map.height());
    }
    std::fill(grid.visible.begin(), grid.visible.end(), 0U);
    if (radius < 0) {
        return;
    }
    if (map.in_bounds(origin.x, origin.y)) {
        size_t oidx = static_cast<size_t>(origin.y * grid.width + origin.x);
        grid.visible[oidx] = 1U;
        grid.explored[oidx] = 1U;
    }
    if (radius == 0) {
        return;
    }
    for (size_t oct = 0U; oct < 8U; oct++) {
        cast_light(map, grid, origin, 1, 1.0f, 0.0f, radius, oct);
    }
}

std::vector<Coord> find_path_astar(const DungeonMap& map, Coord start, Coord goal, int max_steps) {
    if (start == goal || max_steps <= 0 ||
        !map.in_bounds(start.x, start.y) || !map.in_bounds(goal.x, goal.y) ||
        !map.is_walkable(start.x, start.y) || !map.is_walkable(goal.x, goal.y)) {
        return {};
    }
    const int w = map.width();
    const int h = map.height();
    const size_t n = static_cast<size_t>(w) * static_cast<size_t>(h);

    std::vector<int> g_score(n, 1'000'000);
    std::vector<int> came_from(n, -1);
    std::vector<uint8_t> closed(n, 0U);

    struct Node {
        int f;
        int idx;
        bool operator>(const Node& o) const { return (f != o.f) ? (f > o.f) : (idx > o.idx); }
    };
    auto manhattan = [](Coord a, Coord b) -> int {
        return std::abs(a.x - b.x) + std::abs(a.y - b.y);
    };

    std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;
    int s_idx = start.y * w + start.x;
    int g_idx = goal.y * w + goal.x;
    g_score[static_cast<size_t>(s_idx)] = 0;
    open.push({manhattan(start, goal), s_idx});

    static constexpr int DX[4] = {1, -1, 0, 0};
    static constexpr int DY[4] = {0, 0, 1, -1};
    int expansions = 0;

    while (!open.empty() && expansions < max_steps) {
        Node cur = open.top();
        open.pop();
        if (cur.idx == g_idx) {
            std::vector<Coord> path;
            int step = g_idx;
            while (step != -1 && step != s_idx) {
                path.push_back({step % w, step / w});
                step = came_from[static_cast<size_t>(step)];
            }
            std::reverse(path.begin(), path.end());
            return path;
        }
        if (closed[static_cast<size_t>(cur.idx)]) continue;
        closed[static_cast<size_t>(cur.idx)] = 1U;
        expansions++;

        int cx = cur.idx % w;
        int cy = cur.idx / w;
        for (int k = 0; k < 4; k++) {
            int nx = cx + DX[k];
            int ny = cy + DY[k];
            if (!map.is_walkable(nx, ny)) continue;
            int n_idx = ny * w + nx;
            int cand_g = g_score[static_cast<size_t>(cur.idx)] + 1;
            if (cand_g < g_score[static_cast<size_t>(n_idx)]) {
                g_score[static_cast<size_t>(n_idx)] = cand_g;
                came_from[static_cast<size_t>(n_idx)] = cur.idx;
                open.push({cand_g + manhattan({nx, ny}, goal), n_idx});
            }
        }
    }
    return {};
}

}  // namespace rlg
