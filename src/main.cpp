#include "roguelike.hpp"

#include <cstdlib>
#include <iostream>

int main(int argc, char** argv) {
    int turns = 250;
    if (argc >= 3 && std::string(argv[1]) == "--bot") {
        turns = std::atoi(argv[2]);
    }
    rlg::GameState state;
    state.new_game(2026ULL);
    rlg::run_headless_bot(state, turns);
    std::cout << rlg::render_ansi_frame(state, true);
    return 0;
}
