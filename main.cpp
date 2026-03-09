#include "game.h"
#include "uci.h"
#include <string>

int main(int argc, char* argv[]) {
    // Run in UCI mode when --uci flag is passed (used by the Python GUI)
    if (argc > 1 && std::string(argv[1]) == "--uci") {
        UCI uci;
        uci.run();
        return 0;
    }
    // Normal terminal game
    Game game;
    game.run();
    return 0;
}