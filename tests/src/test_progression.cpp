#include "breakables.hpp"
#include "map_data.hpp"
#include "progression.hpp"
#include "skill_tree.hpp"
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

// BALANCE.md -> Progression: check the skill budget before the boss.
TEST_CASE("progression: Arena I pace with the shipped tuning.json and map") {
    const nine::Tuning t = shippedTuning();
    nine::ArenaMap map;
    REQUIRE(nine::loadArenaMap(kSourceDir / "assets/maps/arena_i.json", map));
    const int impXp = t.enemies[static_cast<size_t>(nine::EnemyType::Imp)].xp;
    const int houndXp = t.enemies[static_cast<size_t>(nine::EnemyType::Hellhound)].xp;
    const int bruteXp = t.enemies[static_cast<size_t>(nine::EnemyType::Brute)].xp;

    nine::RunState run = nine::newRunState(t.player.maxHp);
    std::vector<int> levelAfterPlace; // cleared one after the other
    int extra = 0;                    // Imps in husks that no wave needs
    for (size_t i = 0; i < map.places.size(); ++i) {
        int xp = 0;
        for (const nine::MapObject& obj : map.objects) {
            if (nine::placeAt(map, obj.position) == static_cast<int>(i)) {
                extra += obj.kind == nine::MapObjectKind::Husk && obj.variant == nine::kHuskFull ? 1 : 0;
                xp += obj.kind == nine::MapObjectKind::Imp         ? impXp
                      : obj.kind == nine::MapObjectKind::Hellhound ? houndXp
                      : obj.kind == nine::MapObjectKind::Brute     ? bruteXp
                                                                   : 0;
            }
        }
        for (const nine::WaveSpec& wave : map.places[i].waves) {
            xp += wave.imps * impXp + wave.hellhounds * houndXp + wave.brutes * bruteXp;
            extra -= wave.imps;
        }
        (void)nine::addXp(run, xp, t.economy);
        levelAfterPlace.push_back(run.level);
    }

    const std::vector<int> expected{1, 2, 3, 4, 5, 7, 7, 9};
    CHECK(levelAfterPlace == expected);
    CHECK(run.nox == 16);
    CHECK(run.pureNox == 3);
    CHECK(run.xp == 45);
    // Breaking every husk on the way is worth a level, not a build.
    nine::RunState curious = run;
    CHECK(extra == 16);
    (void)nine::addXp(curious, extra * impXp, t.economy);
    CHECK(curious.level == run.level + 1);
    // Neither does breaking everything there is, and with both he still comes to the den without a fourth Pure Nox.
    int scraps = 0;
    for (const nine::MapObject& obj : map.objects) {
        scraps += nine::breakableXp(obj.kind, obj.variant, t.breakables);
    }
    CHECK(scraps == 179);
    nine::RunState thorough = run;
    (void)nine::addXp(thorough, scraps, t.economy);
    CHECK(thorough.level == run.level + 1);
    (void)nine::addXp(thorough, extra * impXp, t.economy);
    CHECK(thorough.pureNox == run.pureNox);
    const int wardenXp = t.enemies[static_cast<size_t>(nine::EnemyType::Warden)].xp;
    (void)nine::addXp(run, 2 * wardenXp, t.economy);
    CHECK(run.level == 12); // the boss pays a major power
    CHECK(run.xp == 35);
    CHECK(run.nox == 22);
    CHECK(run.pureNox == 4);
}

// The tree must ask for choices, not clicks (BALANCE.md -> Progression).
TEST_CASE("progression: Arena I pays for one branch or three powers, never the whole tree") {
    const nine::Tuning t = shippedTuning();
    nine::SkillTree tree;
    std::vector<std::string> warnings;
    std::string error;
    REQUIRE(nine::loadSkillTree(kSourceDir / "assets/data/skill_tree.json", tree, warnings, error));

    const int noxAtDen = 8 * t.economy.noxPerLevel; // level 9
    const int pureAtDen = 3;
    int nox = 0;
    int pure = 0;
    for (const nine::SkillBranch& b : tree.branches) {
        if (b.name.empty()) {
            continue;
        }
        // Follow one branch: buy the next node on it as soon as it can be paid for.
        std::vector<int> plan;
        int branchNox = 0;
        for (size_t i = 0; i < tree.nodes.size(); ++i) {
            if (tree.nodes[i].branch == b.id) {
                plan.push_back(static_cast<int>(i));
                branchNox += tree.nodes[i].kind == nine::SkillNodeKind::Minor ? tree.nodes[i].cost : 0;
            }
        }
        INFO(b.id);
        CHECK(plan.size() == 6);
        CHECK(branchNox <= noxAtDen);
        nine::RunState run = nine::newRunState(t.player.maxHp);
        int firstMajor = 0;
        int levelsWithPurchase = 0;
        while (run.level < 9) {
            (void)nine::addXp(run, nine::xpToNextLevel(run.level, t.economy), t.economy);
            bool bought = false;
            for (bool again = true; again;) {
                again = false;
                for (const int i : plan) {
                    if (nine::unlockSkill(tree, i, run) == nine::SkillUnlock::Ok) {
                        again = bought = true;
                        if (tree.nodes[static_cast<size_t>(i)].kind == nine::SkillNodeKind::Major && firstMajor == 0) {
                            firstMajor = run.level;
                        }
                    }
                }
            }
            levelsWithPurchase += bought ? 1 : 0;
        }
        CHECK(run.skills.owned.size() == 6); // both majors, right before the Wardens
        CHECK(firstMajor <= 4);
        CHECK(levelsWithPurchase <= 6); // of 8 level-ups
    }

    // The HUD must not send him to the tree at every level. He opens it only when called.
    const auto callsBeforeDen = [&](bool buys) {
        nine::RunState run = nine::newRunState(t.player.maxHp);
        nine::SkillCallSeen seen;
        std::vector<int> calls;
        while (run.level < 9) {
            (void)nine::addXp(run, nine::xpToNextLevel(run.level, t.economy), t.economy);
            if (nine::skillCall(tree, run, seen).call == nine::SkillCall::None) {
                continue;
            }
            calls.push_back(run.level);
            for (bool again = buys; again;) { // majors first, then whatever he can pay for
                again = false;
                for (const auto kind : {nine::SkillNodeKind::Major, nine::SkillNodeKind::Minor}) {
                    for (size_t i = 0; i < tree.nodes.size() && !again; ++i) {
                        again = tree.nodes[i].kind == kind && nine::unlockSkill(tree, static_cast<int>(i), run) == nine::SkillUnlock::Ok;
                    }
                }
            }
            seen = {run.nox, run.pureNox, nine::skillCall(tree, run).call};
        }
        return calls;
    };
    const std::vector<int> buying = callsBeforeDen(true);
    CAPTURE(buying);
    CHECK(buying == std::vector<int>{2, 3, 5, 7, 9});

    // Saving for a 4 Nox skill: the 2 Nox ones beside it do not call him back halfway.
    nine::RunState saver = nine::newRunState(t.player.maxHp);
    saver.skills.owned = {"pyre_hands", "pyre_clip"};
    saver.nox = 2;
    CHECK(nine::skillCall(tree, saver).inReach > 0);
    CHECK(nine::skillCall(tree, saver).call == nine::SkillCall::None);
    saver.nox = 4;
    CHECK(nine::skillCall(tree, saver).call == nine::SkillCall::Nox);
    // Left with a major open: he knows. More Pure Nox is news.
    saver.pureNox = 1;
    const nine::SkillCallSeen left{4, 1, nine::skillCall(tree, saver).call};
    CHECK(left.call == nine::SkillCall::PureReady);
    CHECK(nine::skillCall(tree, saver, left).call == nine::SkillCall::None);
    saver.pureNox = 2;
    CHECK(nine::skillCall(tree, saver, left).call == nine::SkillCall::PureReady);
    for (const nine::SkillNode& n : tree.nodes) {
        nox += n.kind == nine::SkillNodeKind::Minor ? n.cost : 0;
        pure += n.kind == nine::SkillNodeKind::Major ? n.cost : 0;
    }
    CHECK(nox >= 3 * noxAtDen);
    CHECK(pure >= 3 * pureAtDen);
}
