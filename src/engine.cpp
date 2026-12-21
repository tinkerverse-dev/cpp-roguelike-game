#include "roguelike.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <sstream>

namespace rlg {

namespace {

uint32_t hash_str(const std::string& s) {
    uint32_t h = 2166136261U;
    for (unsigned char c : s) {
        h ^= c;
        h *= 16777619U;
    }
    return h;
}

std::string default_item_name(ItemKind k) {
    switch (k) {
        case ItemKind::Sword: return "Iron Blade";
        case ItemKind::Shield: return "Oak Shield";
        case ItemKind::Potion: return "Healing Herb";
    }
    return "Item";
}

bool parse_hex8(const std::string& s, uint32_t& out) {
    std::string trimmed = s;
    if (!trimmed.empty() && trimmed.back() == '\n') {
        trimmed.pop_back();
    }
    if (trimmed.size() != 8U) {
        return false;
    }
    uint32_t val = 0U;
    for (char ch : trimmed) {
        val <<= 4;
        if (ch >= '0' && ch <= '9') {
            val |= static_cast<uint32_t>(ch - '0');
        } else if (ch >= 'A' && ch <= 'F') {
            val |= static_cast<uint32_t>(10 + (ch - 'A'));
        } else if (ch >= 'a' && ch <= 'f') {
            val |= static_cast<uint32_t>(10 + (ch - 'a'));
        } else {
            return false;
        }
    }
    out = val;
    return true;
}

}  // namespace

void GameState::new_game(uint64_t world_seed, int width, int height) {
    seed = world_seed;
    turn_count = 0;
    score = 0;
    weapon_bonus = 0;
    armor_bonus = 0;
    game_over = false;
    victory = false;
    log.clear();
    floor_items.clear();
    inventory.clear();

    map = DungeonMap(width, height);
    map.generate(world_seed);
    fov = VisibilityGrid(map.width(), map.height());

    actors.clear();
    actors.push_back({0, true, '@', "Hero", map.player_spawn, 36, 36, 6, 2, 100, 0, AiBehavior::Chase, true, 1});

    std::mt19937_64 rng(world_seed ^ 0x5555AAAA11112222ULL);
    int next_id = 1;
    for (size_t i = 1U; i < map.rooms.size(); i++) {
        Coord c = map.rooms[i].center();
        if (i % 3U == 1U) {
            actors.push_back({next_id++, false, 'g', "Goblin", c, 12, 12, 4, 0, 100, 0, AiBehavior::Chase, true, 1});
        } else if (i % 3U == 2U) {
            actors.push_back({next_id++, false, 'a', "Archer", c, 10, 10, 3, 0, 90, 0, AiBehavior::Ranged, true, -1});
        } else {
            actors.push_back({next_id++, false, 'o', "Guard", c, 16, 16, 5, 1, 80, 0, AiBehavior::Patrol, true, 1});
        }

        if (rng() % 2U == 0U) {
            Coord ic{map.rooms[i].x + 1, map.rooms[i].y + 1};
            if (!map.is_walkable(ic.x, ic.y)) ic = c;
            if (i == 1U) {
                floor_items.push_back({next_id++, ItemKind::Sword, "Iron Blade", 3, ic});
            } else if (i == 2U) {
                floor_items.push_back({next_id++, ItemKind::Shield, "Oak Shield", 2, ic});
            } else {
                floor_items.push_back({next_id++, ItemKind::Potion, "Healing Herb", 12, ic});
            }
        }
    }

    recompute_fov();
    log.push_back("Entered the subterranean crypt.");
}

void GameState::recompute_fov() {
    if (!actors.empty()) {
        compute_shadowcast_fov(map, player().pos, 8, fov);
    }
}

static Actor* actor_at(std::vector<Actor>& actors, Coord p) {
    for (auto& a : actors) {
        if (a.alive && a.pos == p) return &a;
    }
    return nullptr;
}

bool GameState::step_player_move(int dx, int dy) {
    if (game_over || actors.empty() || !player().alive) return false;
    Coord target{player().pos.x + dx, player().pos.y + dy};
    if (!map.is_walkable(target.x, target.y)) {
        return false;
    }

    if (Actor* mob = actor_at(actors, target); mob != nullptr && !mob->is_player) {
        int atk = player().base_atk + weapon_bonus;
        int dmg = std::max(1, atk - mob->base_def);
        mob->hp -= dmg;
        if (mob->hp <= 0) {
            mob->hp = 0;
            mob->alive = false;
            score += 25;
            log.push_back("Defeated " + mob->name + ".");
        } else {
            log.push_back("Hit " + mob->name + " for " + std::to_string(dmg) + ".");
        }
    } else {
        player().pos = target;
        for (size_t i = 0U; i < floor_items.size();) {
            if (floor_items[i].pos == target) {
                Item it = floor_items[i];
                floor_items.erase(floor_items.begin() + static_cast<std::ptrdiff_t>(i));
                if (it.kind == ItemKind::Sword) {
                    weapon_bonus = std::max(weapon_bonus, it.power);
                } else if (it.kind == ItemKind::Shield) {
                    armor_bonus = std::max(armor_bonus, it.power);
                } else {
                    inventory.push_back(it);
                }
                score += 10;
                log.push_back("Picked up " + it.name + ".");
            } else {
                i++;
            }
        }
        if (map.get_tile(target.x, target.y) == Tile::StairsDown) {
            turn_count++;
            score += 100;
            victory = true;
            game_over = true;
            recompute_fov();
            log.push_back("Descended the stairs to victory.");
            return true;
        }
    }

    turn_count++;
    recompute_fov();
    advance_world_turns();
    return true;
}

void GameState::step_player_use_potion() {
    if (game_over || actors.empty() || !player().alive) return;
    for (size_t i = 0U; i < inventory.size(); i++) {
        if (inventory[i].kind == ItemKind::Potion) {
            player().hp = std::min(player().max_hp, player().hp + inventory[i].power);
            inventory.erase(inventory.begin() + static_cast<std::ptrdiff_t>(i));
            turn_count++;
            advance_world_turns();
            return;
        }
    }
}

void GameState::advance_world_turns() {
    for (size_t i = 1U; i < actors.size(); i++) {
        Actor& mob = actors[i];
        if (!mob.alive || game_over) continue;
        mob.energy += mob.speed;
        if (mob.energy < 100) continue;
        mob.energy -= 100;

        int dist = std::abs(mob.pos.x - player().pos.x) + std::abs(mob.pos.y - player().pos.y);
        bool sees_player = fov.is_visible(mob.pos.x, mob.pos.y);

        if (dist == 1) {
            int dmg = std::max(1, mob.base_atk - (player().base_def + armor_bonus));
            player().hp -= dmg;
            if (player().hp <= 0) {
                player().hp = 0;
                player().alive = false;
                game_over = true;
                log.push_back("Fallen to " + mob.name + ".");
                break;
            }
            continue;
        }

        if (mob.behavior == AiBehavior::Ranged && sees_player && dist <= 5) {
            int dmg = std::max(1, mob.base_atk - 1 - armor_bonus);
            player().hp = std::max(0, player().hp - dmg);
            if (player().hp == 0) {
                player().alive = false;
                game_over = true;
                break;
            }
            continue;
        }

        if ((mob.behavior == AiBehavior::Chase || mob.behavior == AiBehavior::Ranged) && sees_player) {
            auto path = find_path_astar(map, mob.pos, player().pos, 256);
            if (!path.empty() && actor_at(actors, path[0]) == nullptr) {
                mob.pos = path[0];
            }
        } else if (mob.behavior == AiBehavior::Patrol) {
            Coord step{mob.pos.x + mob.patrol_dir, mob.pos.y};
            if (map.is_walkable(step.x, step.y) && actor_at(actors, step) == nullptr) {
                mob.pos = step;
            } else {
                mob.patrol_dir = -mob.patrol_dir;
            }
        }
    }
}

std::string GameState::serialize_save() const {
    if (actors.empty()) {
        return {};
    }
    std::ostringstream ss;
    ss << "RLK1 " << seed << " " << turn_count << " " << score << " "
       << weapon_bonus << " " << armor_bonus << " "
       << map.width() << " " << map.height() << " "
       << static_cast<int>(game_over) << " " << static_cast<int>(victory) << "\n";
    ss << player().pos.x << " " << player().pos.y << " " << player().hp << " " << player().max_hp << "\n";
    ss << actors.size() << "\n";
    for (const auto& a : actors) {
        ss << a.id << " " << static_cast<int>(a.is_player) << " " << static_cast<int>(a.glyph) << " "
           << a.pos.x << " " << a.pos.y << " " << a.hp << " " << static_cast<int>(a.alive) << " "
           << a.energy << " " << a.patrol_dir << "\n";
    }
    ss << floor_items.size() << "\n";
    for (const auto& it : floor_items) {
        ss << it.id << " " << static_cast<int>(it.kind) << " " << it.power << " "
           << it.pos.x << " " << it.pos.y << "\n";
    }
    ss << inventory.size() << "\n";
    for (const auto& it : inventory) {
        ss << it.id << " " << static_cast<int>(it.kind) << " " << it.power << "\n";
    }
    const size_t total_cells = static_cast<size_t>(map.width()) * static_cast<size_t>(map.height());
    const size_t exp_bytes = (total_cells + 7U) / 8U;
    static constexpr char HEX[] = "0123456789ABCDEF";
    std::string exp_hex;
    exp_hex.reserve(exp_bytes * 2U);
    for (size_t b = 0U; b < exp_bytes; b++) {
        uint8_t byte_val = 0U;
        for (size_t bit = 0U; bit < 8U; bit++) {
            size_t idx = b * 8U + bit;
            if (idx < fov.explored.size() && fov.explored[idx] != 0U) {
                byte_val |= static_cast<uint8_t>(1U << bit);
            }
        }
        exp_hex.push_back(HEX[(byte_val >> 4) & 0x0FU]);
        exp_hex.push_back(HEX[byte_val & 0x0FU]);
    }
    ss << "EXP " << exp_hex << "\n";
    std::string payload = ss.str();
    uint32_t csum = hash_str(payload);
    char tail[32];
    std::snprintf(tail, sizeof(tail), "CHK %08X\n", csum);
    return payload + tail;
}

bool GameState::deserialize_save(const std::string& blob) {
    size_t chk_pos = blob.rfind("CHK ");
    if (chk_pos == std::string::npos) return false;
    std::string payload = blob.substr(0U, chk_pos);
    std::string chk_line = blob.substr(chk_pos + 4U);
    uint32_t expected_chk = 0U;
    if (!parse_hex8(chk_line, expected_chk) || hash_str(payload) != expected_chk) {
        return false;
    }

    std::istringstream iss(payload);
    std::string hdr;
    uint64_t s_seed = 0;
    int t_cnt = 0, sc = 0, wb = 0, ab = 0, mw = 0, mh = 0, go = 0, vic = 0;
    if (!(iss >> hdr >> s_seed >> t_cnt >> sc >> wb >> ab >> mw >> mh >> go >> vic) || hdr != "RLK1") {
        return false;
    }
    if (mw < 5 || mh < 5 || mw > 512 || mh > 512 || t_cnt < 0 || sc < 0 || wb < 0 || ab < 0) {
        return false;
    }
    if ((go != 0 && go != 1) || (vic != 0 && vic != 1)) {
        return false;
    }

    GameState tmp;
    tmp.new_game(s_seed, mw, mh);
    tmp.turn_count = t_cnt;
    tmp.score = sc;
    tmp.weapon_bonus = wb;
    tmp.armor_bonus = ab;
    tmp.game_over = (go != 0);
    tmp.victory = (vic != 0);

    int px = 0, py = 0, php = 0, pmhp = 0;
    size_t acount = 0U;
    if (!(iss >> px >> py >> php >> pmhp >> acount) || acount != tmp.actors.size()) {
        return false;
    }
    if (!tmp.map.in_bounds(px, py) || pmhp <= 0 || php < 0 || php > pmhp) {
        return false;
    }
    for (size_t i = 0U; i < acount; i++) {
        int id = 0, isp = 0, g = 0, ax = 0, ay = 0, hp = 0, alive = 0, en = 0, pdir = 1;
        if (!(iss >> id >> isp >> g >> ax >> ay >> hp >> alive >> en >> pdir)) return false;
        if (!tmp.map.in_bounds(ax, ay) || hp < 0 || (alive != 0 && alive != 1)) return false;
        if (isp != (i == 0U ? 1 : 0)) return false;
        int cap_hp = (i == 0U) ? pmhp : tmp.actors[i].max_hp;
        if (hp > cap_hp || (alive == 1 && hp == 0) || (alive == 0 && hp > 0)) return false;
        tmp.actors[i].pos = {ax, ay};
        tmp.actors[i].hp = hp;
        tmp.actors[i].alive = (alive != 0);
        tmp.actors[i].energy = en;
        tmp.actors[i].patrol_dir = (pdir >= 0) ? 1 : -1;
    }
    if (tmp.actors[0].pos.x != px || tmp.actors[0].pos.y != py || tmp.actors[0].hp != php) {
        return false;
    }

    size_t fcount = 0U;
    if (!(iss >> fcount) || fcount > 1024U) return false;
    tmp.floor_items.clear();
    for (size_t i = 0U; i < fcount; i++) {
        int id = 0, k = 0, pwr = 0, ix = 0, iy = 0;
        if (!(iss >> id >> k >> pwr >> ix >> iy)) return false;
        if (k < 0 || k > 2 || !tmp.map.in_bounds(ix, iy)) return false;
        ItemKind kind = static_cast<ItemKind>(k);
        tmp.floor_items.push_back({id, kind, default_item_name(kind), pwr, {ix, iy}});
    }

    size_t icount = 0U;
    if (!(iss >> icount) || icount > 1024U) return false;
    tmp.inventory.clear();
    for (size_t i = 0U; i < icount; i++) {
        int id = 0, k = 0, pwr = 0;
        if (!(iss >> id >> k >> pwr)) return false;
        if (k < 0 || k > 2) return false;
        ItemKind kind = static_cast<ItemKind>(k);
        tmp.inventory.push_back({id, kind, default_item_name(kind), pwr, {0, 0}});
    }

    std::string exp_tag, exp_hex;
    if (!(iss >> exp_tag >> exp_hex) || exp_tag != "EXP") {
        return false;
    }
    const size_t total_cells = static_cast<size_t>(mw) * static_cast<size_t>(mh);
    const size_t exp_bytes = (total_cells + 7U) / 8U;
    if (exp_hex.size() != exp_bytes * 2U) {
        return false;
    }
    auto hex_nibble = [](char ch, uint8_t& out) -> bool {
        if (ch >= '0' && ch <= '9') { out = static_cast<uint8_t>(ch - '0'); return true; }
        if (ch >= 'A' && ch <= 'F') { out = static_cast<uint8_t>(10 + (ch - 'A')); return true; }
        if (ch >= 'a' && ch <= 'f') { out = static_cast<uint8_t>(10 + (ch - 'a')); return true; }
        return false;
    };
    std::fill(tmp.fov.explored.begin(), tmp.fov.explored.end(), 0U);
    for (size_t b = 0U; b < exp_bytes; b++) {
        uint8_t hi = 0U, lo = 0U;
        if (!hex_nibble(exp_hex[b * 2U], hi) || !hex_nibble(exp_hex[b * 2U + 1U], lo)) {
            return false;
        }
        uint8_t byte_val = static_cast<uint8_t>((hi << 4) | lo);
        for (size_t bit = 0U; bit < 8U; bit++) {
            size_t idx = b * 8U + bit;
            if (idx < total_cells && ((byte_val >> bit) & 1U) != 0U) {
                tmp.fov.explored[idx] = 1U;
            }
        }
    }

    std::string extra;
    if (iss >> extra) {
        return false;
    }

    tmp.player().pos = {px, py};
    tmp.player().hp = php;
    tmp.player().max_hp = pmhp;
    tmp.recompute_fov();
    *this = std::move(tmp);
    return true;
}

void run_headless_bot(GameState& state, int max_turns) {
    if (state.actors.empty() || max_turns <= 0) {
        return;
    }
    static constexpr int DX[4] = {1, -1, 0, 0};
    static constexpr int DY[4] = {0, 0, 1, -1};

    for (int t = 0; t < max_turns && !state.game_over; t++) {
        if (state.player().hp <= state.player().max_hp / 2 && !state.inventory.empty()) {
            state.step_player_use_potion();
            continue;
        }

        // 1. Attack adjacent monster if present
        bool acted = false;
        for (int k = 0; k < 4; k++) {
            Coord nb{state.player().pos.x + DX[k], state.player().pos.y + DY[k]};
            for (size_t i = 1U; i < state.actors.size(); i++) {
                if (state.actors[i].alive && state.actors[i].pos == nb) {
                    acted = state.step_player_move(DX[k], DY[k]);
                    break;
                }
            }
            if (acted) break;
        }
        if (acted) continue;

        // 2. Navigate toward nearest floor item or nearest unexplored tile via A*
        Coord goal = state.map.stairs_pos;
        if (!state.floor_items.empty()) {
            goal = state.floor_items.front().pos;
        } else {
            bool found_unexplored = false;
            for (int y = 1; y < state.map.height() - 1 && !found_unexplored; y++) {
                for (int x = 1; x < state.map.width() - 1; x++) {
                    if (state.map.is_walkable(x, y) && !state.fov.is_explored(x, y)) {
                        goal = {x, y};
                        found_unexplored = true;
                        break;
                    }
                }
            }
            if (!found_unexplored) {
                for (size_t i = 1U; i < state.actors.size(); i++) {
                    if (state.actors[i].alive) {
                        goal = state.actors[i].pos;
                        break;
                    }
                }
            }
        }

        auto path = find_path_astar(state.map, state.player().pos, goal, 1024);
        if (!path.empty()) {
            int dx = path[0].x - state.player().pos.x;
            int dy = path[0].y - state.player().pos.y;
            acted = state.step_player_move(dx, dy);
        }
        if (!acted) {
            for (int k = 0; k < 4; k++) {
                if (state.step_player_move(DX[k], DY[k])) {
                    acted = true;
                    break;
                }
            }
        }
        if (!acted) {
            state.turn_count++;
            state.advance_world_turns();
        }
    }
}

}  // namespace rlg
