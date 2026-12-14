#include "game_app.hpp"

#include "nu/core/log.hpp"

int main(int argc, char** argv) {
    nine::GameApp app;
    return app.run(argc, argv);
}
