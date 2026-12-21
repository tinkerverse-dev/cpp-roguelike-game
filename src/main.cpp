#include "roguelike.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    int turns = 250;
    if (argc == 2) {
        std::string arg = argv[1];
        if (arg == "-h" || arg == "--help") {
            std::cout << "Usage: roguelike [--bot <turns>]\n";
            return 0;
        }
        std::cerr << "Invalid argument: " << arg << "\n";
        return 1;
    } else if (argc == 3) {
        if (std::string(argv[1]) != "--bot") {
            std::cerr << "Unknown option: " << argv[1] << "\n";
            return 1;
        }
        char* end = nullptr;
        long val = std::strtol(argv[2], &end, 10);
        if (end == argv[2] || *end != '\0' || val < 0 || val > 100000) {
            std::cerr << "Invalid turn count: " << argv[2] << "\n";
            return 1;
        }
        turns = static_cast<int>(val);
    } else if (argc > 3) {
        std::cerr << "Usage: roguelike [--bot <turns>]\n";
        return 1;
    }

    rlg::GameState state;
    state.new_game(2026ULL);
    rlg::run_headless_bot(state, turns);
    std::cout << rlg::render_ansi_frame(state, true);
    return 0;
}
