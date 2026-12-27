// Arena II in the running game: the ink fall drops him into Velmora's Comb. A nest hangs at the end of each of its three
// branches; once all are destroyed the way to Velmora opens, and once she is dead the storm is gone and its drop is the way on.
// A menu or a new run takes him out again. Both levels stay built; what the rest of the game calls "the map" is swapped (LevelWorld).
#include "game_app.hpp"

#include "game_constants.hpp"

#include "nu/core/log.hpp"
#include "nu/core/paths.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <utility>

namespace nine {
namespace {

constexpr float kDropReach = 26.0f; ///< Nowhere this near the hall's middle can he fall but into the drop.
constexpr float kDropFalls = 4.0f;  ///< Metres under its rim: he has jumped.

} // namespace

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
    if (!inComb()) { // the first time
        buildCombMap();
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
    resetJourney();
    comb_.reset(character().position());
    restartWorldLoops();
    showBanner("VELMORA'S COMB", "", 3.5f);
    NU_GAME_INFO("He falls into Arena II: level {}, {:.0f} HP, {} skills", run_.level, run_.hp, run_.skills.owned.size());
    beginWake(comb_.spawnYaw());
    screenFade_ = 1.0f;
}

/// Who and what is in it: its places, its husks (map_data.hpp) and the ground they stand on.
void GameApp::buildCombMap() {
    arenaMap_ = ArenaMap{};
    if (!loadArenaMap(nu::Paths::resolveData("maps/arena_ii.json"), arenaMap_)) {
        NU_LOG_WARN("Arena II has no places and nobody in it");
    }
    arenaMap_.arena = 2;
    arenaMap_.waves.clear();
    arenaMap_.spawnPoint = {comb_.spawn().x, 0.0f, comb_.spawn().y};
    const nu::Vec3 at{kCombAt.x, 0.0f, kCombAt.y};
    for (MapPlace& p : arenaMap_.places) {
        p.position += at;
    }
    arena_.island.field = comb_.ground();
    terrain_.build(arenaMap_, comb_.ground());
    for (MapObject& o : arenaMap_.objects) {
        o.position += at;
        o.position.y = terrain_.surfaceHeight(o.position);
    }
    rebuildMapCollisions();
    bakeNavGrid();
}

int GameApp::nestsLeft() const {
    return static_cast<int>(std::count_if(enemies_.begin(), enemies_.end(), [](const Enemy& e) { return e.type == EnemyType::Nest && e.alive && e.place >= 0; }));
}

void GameApp::updateCombWay() {
    CombWay& way = encounter_.comb;
    if (screen_ != AppScreen::Playing || way.open) {
        return;
    }
    const int left = nestsLeft();
    way.nests = std::max(way.nests, left);
    const int down = way.nests - left;
    if (down == way.down) {
        return;
    }
    way.down = down;
    NU_GAME_INFO("Nests destroyed: {} of {}", down, way.nests);
    if (left > 0) {
        char sub[32];
        std::snprintf(sub, sizeof(sub), "%d of %d", down, way.nests);
        showBanner("A NEST IS DESTROYED", sub, 3.0f);
        return;
    }
    openWayToQueen();
}

void GameApp::openWayToQueen() {
    encounter_.comb.open = true;
    comb_.setSeal(false);
    cameraFeel_.shake(0.5f);
    sounds_.play(Sfx::GateOpen);
    sounds_.playAt(Sfx::NestBurst, comb_.sealAt());
    showBanner("THE WAY TO VELMORA IS OPEN", "It leads out of the main hall", 4.5f);
    NU_GAME_INFO("The way to Velmora opens");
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
            if (inComb()) {
                endRun();
            } else {
                enterComb();
            }
        }
    }
}

/// Velmora is dead: the drop is the way on, once he looks down and jumps (LORE.md).
void GameApp::updateDrop() {
    const nu::Vec3 at = character().position();
    const float under = terrain_.surfaceHeight(at) - (at.y - kPlayerFootOffset);
    const bool overDrop = glm::length(nu::Vec2{at.x, at.z} - kCombAt) < kDropReach;
    if (comb_.still() && overDrop) {
        if (fallTime_ < 0.0f && at.y - kPlayerFootOffset < -kDropFalls) {
            NU_GAME_INFO("He jumps into the drop");
            fallTime_ = 0.0f;
        }
    } else if (fallTime_ < 0.0f && under > 6.0f) {
        character().setPosition(spawnPosition()); // never strand him under the hive
    }
}

void GameApp::endRun() {
    NU_GAME_INFO("The run is over: level {}", run_.level);
    fallTime_ = -1.0f;
    runOver_ = 0.0f;
    enterMainMenu();
    screenFade_ = 1.0f;
}

} // namespace nine
