#include "map_data.hpp"
#include "progression.hpp"
#include "tuning.hpp"

#include <doctest/doctest.h>

#include <filesystem>

namespace {

const std::filesystem::path kSourceDir{NU_TEST_SOURCE_DIR};

nine::Tuning shippedTuning() {
    nine::Tuning t;
    std::vector<std::string> warnings;
    std::string error;
    REQUIRE(nine::loadTuning(kSourceDir / "assets/data/tuning.json", t, warnings, error));
    return t;
}

} // namespace

TEST_CASE("progression: the XP curve") {
    const nine::EconomyTuning e; // 40 + 10 per level
    CHECK(nine::xpToNextLevel(1, e) == 40);
    CHECK(nine::xpToNextLevel(2, e) == 50);
    CHECK(nine::xpToNextLevel(3, e) == 60);
    CHECK(nine::totalXpForLevel(1, e) == 0);
    CHECK(nine::totalXpForLevel(2, e) == 40);
    CHECK(nine::totalXpForLevel(4, e) == 150);
    CHECK(nine::totalXpForLevel(5, e) == 220);
}

TEST_CASE("progression: Nox every level, Pure Nox every third") {
    const nine::EconomyTuning e;
    CHECK(nine::levelReward(2, e).nox == 2);
    CHECK(nine::levelReward(2, e).pureNox == 0);
    CHECK(nine::levelReward(3, e).pureNox == 1);
    CHECK(nine::levelReward(4, e).pureNox == 0);
    CHECK(nine::levelReward(6, e).pureNox == 1);
}

TEST_CASE("progression: addXp carries over and can cross several levels") {
    const nine::EconomyTuning e;
    nine::RunState run = nine::newRunState(100.0f);
    nine::ProgressionGain g = nine::addXp(run, 39, e);
    CHECK(g.levels == 0);
    CHECK(run.level == 1);
    g = nine::addXp(run, 1, e);
    CHECK(g.levels == 1);
    CHECK(run.level == 2);
    CHECK(run.xp == 0);
    CHECK(run.nox == 2);

    g = nine::addXp(run, 50 + 60 + 5, e); // to level 4, 5 into it
    CHECK(g.levels == 2);
    CHECK(g.nox == 4);
    CHECK(g.pureNox == 1);
    CHECK(run.level == 4);
    CHECK(run.xp == 5);
    CHECK(run.nox == 6);
    CHECK(run.pureNox == 1);
}

// BALANCE.md -> Progression: a full Arena I run is level 4 with 6 Nox and 1 Pure Nox, so it buys
// the two minors in front of a major, the major, and more. If a wave or a number changes and this
// fails, re-plan the curve on paper first.
TEST_CASE("progression: Arena I pace with the shipped tuning.json and map") {
    const nine::Tuning t = shippedTuning();
    nine::ArenaMap map;
    REQUIRE(nine::loadArenaMap(kSourceDir / "assets/maps/arena_i.json", map));
    const int impXp = t.enemies[static_cast<size_t>(nine::EnemyType::Imp)].xp;
    const int houndXp = t.enemies[static_cast<size_t>(nine::EnemyType::Hellhound)].xp;
    const int bruteXp = t.enemies[static_cast<size_t>(nine::EnemyType::Brute)].xp;

    nine::RunState run = nine::newRunState(t.player.maxHp);
    std::vector<int> levelAfterWave;
    int placed = 0;
    for (const nine::MapObject& obj : map.objects) {
        placed += obj.kind == nine::MapObjectKind::Imp ? impXp : obj.kind == nine::MapObjectKind::Hellhound ? houndXp : 0;
    }
    (void)nine::addXp(run, placed, t.economy);
    levelAfterWave.push_back(run.level);
    for (const nine::WaveSpec& wave : map.waves) {
        (void)nine::addXp(run, wave.imps * impXp + wave.hellhounds * houndXp + wave.brutes * bruteXp, t.economy);
        levelAfterWave.push_back(run.level);
    }

    REQUIRE(levelAfterWave.size() == 3);
    CHECK(levelAfterWave[0] == 2); // a level per wave early on
    CHECK(levelAfterWave[1] == 3); // the first Pure Nox: a major for wave 3
    CHECK(levelAfterWave[2] == 4);
    CHECK(run.nox == 6);
    CHECK(run.pureNox == 1);
    // Two minors lead to every major (skill_tree.json), so the run can afford one major.
    CHECK(run.nox >= 2 * t.economy.minorSkillCost);
    CHECK(run.pureNox >= t.economy.majorSkillCost);
}
