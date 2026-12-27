// Arena II in the running game: the ink fall drops him into Velmora's Comb, and a menu or a new run takes him out again.
// Both levels stay built; what the rest of the game calls "the map" is swapped (LevelWorld).
#include "game_app.hpp"

#include "game_constants.hpp"

#include "nu/core/log.hpp"

#include <algorithm>
#include <chrono>
#include <utility>

namespace nine {

void GameApp::swapLevel() {
    LevelWorld& w = otherLevel_;
    std::swap(arenaMap_, w.map);
    std::swap(arena_, w.arena);
    std::swap(terrain_, w.terrain);
    std::swap(ground_, w.ground);
    std::swap(nav_, w.nav);
    std::swap(navObstacles_, w.navObstacles);
    std::swap(obstacles_, w.obstacles);
    std::swap(terrainBodies_, w.terrainBodies);
    std::swap(mapBodies_, w.mapBodies);
    std::swap(breakables_, w.breakables);
    std::swap(chainFloors_, w.chainFloors);
    std::swap(bridgeBodies_, w.bridgeBodies);
}

void GameApp::enterComb() {
    if (inComb()) {
        return;
    }
    fallTime_ = -1.0f;
    comb_.build(renderer(), physics(), envArt_);
    if (!comb_.built()) { // without its files the run ends here, as it used to
        enterMainMenu();
        return;
    }
    clearShards();
    swapLevel();
    if (!inComb()) { // the first time: there is nothing in it yet but the ground
        arenaMap_ = ArenaMap{};
        arenaMap_.arena = 2;
        arenaMap_.waves.clear();
        arenaMap_.spawnPoint = {comb_.spawn().x, 0.0f, comb_.spawn().y};
        arena_.island.field = comb_.ground();
        terrain_.build(arenaMap_, comb_.ground());
        bakeNavGrid();
    }
    // What he has earned comes with him: run_, his skills and his curses are left alone. Curses that lie in Arena I do not.
    cursePlay_.drops.clear();
    cursePlay_.closest = -1;
    cursePlay_.hold = -1.0f;
    cursePlay_.halt = 0.0f;
    cursePlay_.whirl.reset();
    cursePlay_.decoy.reset();
    cursePlay_.strikes.clear();
    cursePlay_.rings.clear();
    cursePlay_.links.clear();
    player_ = PlayerCombat{};
    refreshSkills(false);
    clearBoard(comb_.spawnYaw());
    encounter_ = EncounterState{};
    encounter_.valeLeft = 0.0f; // there is no vale here
    comb_.reset(character().position());
    restartWorldLoops();
    showBanner("VELMORA'S COMB", "", 3.5f);
    NU_GAME_INFO("He falls into Arena II: level {}, {:.0f} HP, {} skills", run_.level, run_.hp, run_.skills.owned.size());
    beginWake(comb_.spawnYaw());
    screenFade_ = 1.0f;
}

void GameApp::leaveComb() {
    fallTime_ = -1.0f;
    if (inComb()) {
        clearShards();
        swapLevel();
        character().setPosition(spawnPosition());
    }
}

void GameApp::updateFall(float dt) {
    // Into the ink fall: it closes over him, and then he is somewhere else.
    if (fallTime_ >= 0.0f) {
        fallTime_ += dt;
        if (fallTime_ >= kFallSeconds) {
            enterComb();
        }
    }
}

} // namespace nine
