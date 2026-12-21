#include "roguelike.hpp"

#include <sstream>

namespace rlg {

std::string render_ansi_frame(const GameState& state, bool color) {
    std::ostringstream out;
    for (int y = 0; y < state.map.height(); y++) {
        for (int x = 0; x < state.map.width(); x++) {
            bool vis = state.fov.is_visible(x, y);
            bool exp = state.fov.is_explored(x, y);
            if (!exp) {
                out << ' ';
                continue;
            }

            char ch = '#';
            const char* ansi = "\x1b[90m";
            Tile t = state.map.get_tile(x, y);
            if (t == Tile::Floor) {
                ch = '.';
                ansi = vis ? "\x1b[37m" : "\x1b[2;37m";
            } else if (t == Tile::StairsDown) {
                ch = '>';
                ansi = "\x1b[36m";
            }

            if (vis) {
                for (const auto& it : state.floor_items) {
                    if (it.pos.x == x && it.pos.y == y) {
                        ch = (it.kind == ItemKind::Potion) ? '!' : (it.kind == ItemKind::Sword ? '/' : '[');
                        ansi = "\x1b[33m";
                        break;
                    }
                }
                for (const auto& a : state.actors) {
                    if (a.alive && a.pos.x == x && a.pos.y == y) {
                        ch = a.glyph;
                        ansi = a.is_player ? "\x1b[1;32m" : "\x1b[1;31m";
                        break;
                    }
                }
            }
            if (color) out << ansi << ch << "\x1b[0m";
            else out << ch;
        }
        out << '\n';
    }
    int hp = state.actors.empty() ? 0 : state.player().hp;
    int max_hp = state.actors.empty() ? 0 : state.player().max_hp;
    out << "HP: " << hp << "/" << max_hp
        << " | ATK: +" << state.weapon_bonus
        << " | DEF: +" << state.armor_bonus
        << " | Turn: " << state.turn_count
        << " | Score: " << state.score << "\n";
    return out.str();
}

}  // namespace rlg
