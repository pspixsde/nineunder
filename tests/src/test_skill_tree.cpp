#include "kit_math.hpp"
#include "skill_tree.hpp"
#include "tuning.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <deque>
#include <filesystem>
#include <map>

namespace {

const std::filesystem::path kSourceDir{NU_TEST_SOURCE_DIR};

nine::SkillTree shippedTree() {
    nine::SkillTree tree;
    std::vector<std::string> warnings;
    std::string error;
    REQUIRE(nine::loadSkillTree(kSourceDir / "assets/data/skill_tree.json", tree, warnings, error));
    for (const std::string& w : warnings) {
        INFO(w);
        CHECK(false);
    }
    return tree;
}

nine::Tuning shippedTuning() {
    nine::Tuning t;
    std::vector<std::string> warnings;
    std::string error;
    REQUIRE(nine::loadTuning(kSourceDir / "assets/data/tuning.json", t, warnings, error));
    return t;
}

/// Minor nodes on the shortest path from the origin to `target` (not counting the target).
int minorsBefore(const nine::SkillTree& tree, int target) {
    std::vector<int> dist(tree.nodes.size(), -1);
    std::deque<int> open{tree.origin};
    dist[static_cast<size_t>(tree.origin)] = 0;
    while (!open.empty()) {
        const int at = open.front();
        open.pop_front();
        for (const int n : tree.nodes[static_cast<size_t>(at)].neighbours) {
            if (dist[static_cast<size_t>(n)] < 0) {
                dist[static_cast<size_t>(n)] = dist[static_cast<size_t>(at)] + 1;
                open.push_back(n);
            }
        }
    }
    return dist[static_cast<size_t>(target)] - 1;
}

const char* kSmallTree = R"({
  "branches": [{"id": "pyre", "name": "Pyre", "color": [255, 146, 52]}],
  "nodes": [
    {"id": "origin", "kind": "origin", "pos": [0, 0]},
    {"id": "a", "kind": "minor", "branch": "pyre", "links": ["origin"],
     "effects": [{"key": "player.fireball.damage", "pct": 10}, {"key": "player.clipSize", "add": 1}]},
    {"id": "b", "kind": "minor", "branch": "pyre", "links": ["a"],
     "effects": [{"key": "player.fireball.damage", "pct": 10, "label": "Damage"}],
     "desc": "Now {player.fireball.damage} a shot."},
    {"id": "m", "kind": "major", "branch": "pyre", "links": ["b"], "effects": [{"flag": "kindling"}]}
  ]
})";

nine::SkillTree smallTree() {
    nine::SkillTree tree;
    std::vector<std::string> warnings;
    std::string error;
    REQUIRE(nine::parseSkillTree(kSmallTree, tree, warnings, error));
    CHECK(warnings.empty());
    return tree;
}

} // namespace

TEST_CASE("skill tree: the shipped tree loads cleanly and has the reviewed shape") {
    const nine::SkillTree tree = shippedTree();
    int minors = 0;
    int majors = 0;
    for (const nine::SkillNode& n : tree.nodes) {
        minors += n.kind == nine::SkillNodeKind::Minor ? 1 : 0;
        majors += n.kind == nine::SkillNodeKind::Major ? 1 : 0;
    }
    CHECK(minors == 20);
    CHECK(majors == 8);
    // Four branches out of the centre (PLAYTEST #17: more than two directions).
    CHECK(tree.nodes[static_cast<size_t>(tree.origin)].neighbours.size() == 4);
}

TEST_CASE("skill tree: every major is at least two minors out, and each branch has one at two") {
    const nine::SkillTree tree = shippedTree();
    std::map<std::string, int> nearest;
    for (size_t i = 0; i < tree.nodes.size(); ++i) {
        const nine::SkillNode& n = tree.nodes[i];
        if (n.kind != nine::SkillNodeKind::Major) {
            continue;
        }
        const int before = minorsBefore(tree, static_cast<int>(i));
        INFO(n.id);
        CHECK(before >= 2);
        CHECK(!n.effects.empty());
        nearest[n.branch] = nearest.contains(n.branch) ? std::min(nearest[n.branch], before) : before;
    }
    CHECK(nearest.size() == 4);
    for (const auto& [branch, before] : nearest) {
        INFO(branch);
        CHECK(before == 2); // a run reaches a major with the Nox of level 2 (BALANCE.md -> Progression)
    }
}

TEST_CASE("skill tree: effects add percentages on the base, then flat amounts") {
    const nine::SkillTree tree = smallTree();
    nine::Tuning base;
    base.player.fireball.damage = 30.0f;
    base.player.clipSize = 6;
    nine::SkillTreeState state;
    state.owned = {"a", "b"};
    const nine::Tuning t = nine::applySkillEffects(base, tree, state);
    CHECK(t.player.fireball.damage == doctest::Approx(36.0f)); // +10 % +10 % = +20 % of 30, not 30 * 1.1 * 1.1
    CHECK(t.player.clipSize == 7);
    state.owned = {"missing"};
    CHECK(nine::applySkillEffects(base, tree, state).player.fireball.damage == 30.0f);
}

TEST_CASE("skill tree: a node needs a bought neighbour and the right currency") {
    const nine::SkillTree tree = smallTree();
    const nine::EconomyTuning e;
    nine::RunState run = nine::newRunState(100.0f);
    const int a = tree.find("a");
    const int b = tree.find("b");
    const int m = tree.find("m");
    CHECK(nine::checkSkillUnlock(tree, a, run, e) == nine::SkillUnlock::NoNox);
    run.nox = 2;
    CHECK(nine::checkSkillUnlock(tree, b, run, e) == nine::SkillUnlock::NotLinked);
    CHECK(nine::unlockSkill(tree, a, run, e) == nine::SkillUnlock::Ok);
    CHECK(run.nox == 1);
    CHECK(nine::checkSkillUnlock(tree, a, run, e) == nine::SkillUnlock::Owned);
    CHECK(nine::unlockSkill(tree, b, run, e) == nine::SkillUnlock::Ok);
    CHECK(nine::checkSkillUnlock(tree, m, run, e) == nine::SkillUnlock::NoPureNox); // majors cost Pure Nox
    run.pureNox = 1;
    CHECK(nine::unlockSkill(tree, m, run, e) == nine::SkillUnlock::Ok);
    CHECK(run.pureNox == 0);
    CHECK(nine::skillFlags(tree, run.skills)[static_cast<size_t>(nine::SkillFlag::Kindling)]);
    CHECK(nine::checkSkillUnlock(tree, tree.origin, run, e) == nine::SkillUnlock::NotANode);
}

TEST_CASE("skill tree: the call to spend Nox follows what can be bought") {
    const nine::SkillTree tree = smallTree();
    const nine::EconomyTuning e;
    nine::RunState run = nine::newRunState(100.0f);
    const auto call = [&] { return nine::skillCall(tree, run, e).call; };
    CHECK(call() == nine::SkillCall::None);
    run.nox = 2;
    CHECK(call() == nine::SkillCall::Nox);
    CHECK(nine::skillCall(tree, run, e).inReach > 0);
    run.pureNox = 1; // held, but nothing linked to a major yet
    CHECK(call() == nine::SkillCall::PurePath);
    run.nox = 0; // and no way to get there
    CHECK(call() == nine::SkillCall::None);
    run.nox = 2;
    CHECK(nine::unlockSkill(tree, tree.find("a"), run, e) == nine::SkillUnlock::Ok);
    CHECK(nine::unlockSkill(tree, tree.find("b"), run, e) == nine::SkillUnlock::Ok);
    CHECK(call() == nine::SkillCall::PureReady);
    CHECK(nine::unlockSkill(tree, tree.find("m"), run, e) == nine::SkillUnlock::Ok);
    CHECK(call() == nine::SkillCall::None);
    run.pureNox = 5; // no major left to spend it on
    CHECK(call() == nine::SkillCall::None);
}

TEST_CASE("skill tree: descriptions show live numbers") {
    const nine::SkillTree tree = smallTree();
    nine::Tuning t;
    t.player.fireball.damage = 36.5f;
    CHECK(nine::describeSkill(tree.nodes[static_cast<size_t>(tree.find("b"))], t) == "Now 36.5 a shot.");
    CHECK(nine::formatTuningValue(t, "player.clipSize") == "6");
    CHECK(nine::formatTuningValue(t, "no.such.key") == "?");
}

TEST_CASE("skill tree: every shipped node has a name and a description that fills in") {
    const nine::SkillTree tree = shippedTree();
    const nine::Tuning t = shippedTuning();
    for (const nine::SkillNode& n : tree.nodes) {
        INFO(n.id);
        CHECK(!n.name.empty());
        const std::string text = nine::describeSkill(n, t);
        CHECK(!text.empty());
        CHECK(text.find('{') == std::string::npos);
        CHECK(text.find('?') == std::string::npos); // "?" is what an unknown key formats to
    }
}

TEST_CASE("skill tree: broken files warn") {
    nine::SkillTree tree;
    std::vector<std::string> warnings;
    std::string error;
    REQUIRE(nine::parseSkillTree(R"({"nodes": [
        {"id": "origin", "kind": "origin"},
        {"id": "x", "kind": "minor", "links": ["origin", "nowhere"], "effects": [{"key": "bogus.key", "pct": 5}, {"flag": "flying"}]},
        {"id": "lonely", "kind": "minor"}
    ]})",
                                 tree, warnings, error));
    CHECK(warnings.size() == 4); // unknown key, unknown flag, broken link, unreachable node
    CHECK(tree.nodes[1].effects.empty());
    CHECK_FALSE(nine::parseSkillTree(R"({"nodes": [{"id": "a"}]})", tree, warnings, error)); // no origin
}

// Minors are small bumps (BALANCE.md -> Skills): even every minor in the tree at once must not
// move a hits-to-kill breakpoint of the stat model. Majors are where the big changes live.
TEST_CASE("skill tree: all minors together keep the stat model's breakpoints") {
    const nine::SkillTree tree = shippedTree();
    const nine::Tuning base = shippedTuning();
    nine::SkillTreeState all;
    for (const nine::SkillNode& n : tree.nodes) {
        if (n.kind == nine::SkillNodeKind::Minor) {
            all.owned.push_back(n.id);
        }
    }
    const nine::Tuning t = nine::applySkillEffects(base, tree, all);
    const float d = t.player.fireball.damage;
    const float q = t.abilities.lavaWave.damage;
    const nine::EnemyArchetype& imp = t.enemies[static_cast<size_t>(nine::EnemyType::Imp)];
    const nine::EnemyArchetype& hound = t.enemies[static_cast<size_t>(nine::EnemyType::Hellhound)];
    CHECK(d > base.player.fireball.damage);
    CHECK(nine::hitsToKill(imp.maxHp, d) == 4);
    CHECK(nine::hitsToKill(hound.maxHp, d) == 6);
    CHECK(nine::hitsToKill(imp.maxHp - q, d) == 2);
    CHECK(nine::hitsToKill(hound.maxHp - q, d) == 4);
    // Twelve hits leave room for one less: the Brute is the documented exception.
    CHECK(nine::hitsToKill(t.enemies[static_cast<size_t>(nine::EnemyType::Brute)].maxHp, d) == 11);
    // And nothing is pushed below a sane floor.
    CHECK(t.abilities.dash.cooldown >= 3.0f);
    CHECK(t.abilities.barrier.cooldown >= 10.0f);
    CHECK(t.player.reloadDuration >= 1.0f);
}
