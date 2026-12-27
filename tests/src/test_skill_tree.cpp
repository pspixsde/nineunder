#include "kit_math.hpp"
#include "skill_tree.hpp"
#include "tuning.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <deque>
#include <filesystem>
#include <map>
#include <set>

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
    {"id": "a", "kind": "minor", "cost": 1, "branch": "pyre", "links": ["origin"],
     "effects": [{"key": "player.fireball.damage", "pct": 10}, {"key": "player.clipSize", "add": 1}]},
    {"id": "b", "kind": "minor", "cost": 1, "branch": "pyre", "links": ["a"],
     "effects": [{"key": "player.fireball.damage", "pct": 10, "label": "Damage"}],
     "desc": "Now {player.fireball.damage} a shot."},
    {"id": "m", "kind": "major", "cost": 1, "branch": "pyre", "links": ["b"], "effects": [{"flag": "kindling"}]}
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

TEST_CASE("skill tree: every node has its picture, and every minor says what it gives") {
    const nine::SkillTree tree = shippedTree();
    CHECK(tree.passive.icon >= 0);
    std::set<int> emblems;
    for (const nine::SkillNode& n : tree.nodes) {
        INFO(n.id);
        CHECK(n.icon >= 0);
        if (n.kind == nine::SkillNodeKind::Minor) {
            CHECK(n.mark >= 0);
            CHECK(!nine::skillGain(n).empty());
        } else {
            CHECK(emblems.insert(n.icon).second); // no two majors look the same
        }
    }
    const auto gain = [&](const char* id) { return nine::skillGain(tree.nodes[static_cast<size_t>(tree.find(id))]); };
    CHECK(gain("pyre_coals") == "+18%");
    CHECK(gain("pyre_clip") == "+2");
    CHECK(gain("ward_thick") == "+15%"); // a fraction
    CHECK(gain("magma_longflow") == "+3 / +1.5 m");
    CHECK(gain("ash_breath") == "\xE2\x88\x92" "1.25 s");
}

TEST_CASE("skill tree: no node crowds another or stands on a link that isn't its own") {
    const nine::SkillTree tree = shippedTree();
    for (size_t i = 0; i < tree.nodes.size(); ++i) {
        const nu::Vec2 a = tree.nodes[i].pos;
        for (size_t j = i + 1; j < tree.nodes.size(); ++j) {
            INFO(tree.nodes[i].id << " and " << tree.nodes[j].id);
            CHECK(glm::length(tree.nodes[j].pos - a) >= 1.3f);
        }
        for (const int to : tree.nodes[i].neighbours) {
            const nu::Vec2 way = tree.nodes[static_cast<size_t>(to)].pos - a;
            for (size_t k = 0; k < tree.nodes.size(); ++k) {
                if (k == i || k == static_cast<size_t>(to)) {
                    continue;
                }
                const nu::Vec2 off = tree.nodes[k].pos - a;
                const float t = std::clamp(glm::dot(off, way) / glm::dot(way, way), 0.0f, 1.0f);
                INFO(tree.nodes[i].id << " to " << tree.nodes[static_cast<size_t>(to)].id << " past " << tree.nodes[k].id);
                CHECK(glm::length(off - way * t) >= 0.9f);
            }
        }
    }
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
        CHECK(before == 2); // the first power is never far (BALANCE.md -> Progression)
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
    nine::RunState run = nine::newRunState(100.0f);
    const int a = tree.find("a");
    const int b = tree.find("b");
    const int m = tree.find("m");
    CHECK(nine::checkSkillUnlock(tree, a, run) == nine::SkillUnlock::NoNox);
    run.nox = 2;
    CHECK(nine::checkSkillUnlock(tree, b, run) == nine::SkillUnlock::NotLinked);
    CHECK(nine::unlockSkill(tree, a, run) == nine::SkillUnlock::Ok);
    CHECK(run.nox == 1);
    CHECK(nine::checkSkillUnlock(tree, a, run) == nine::SkillUnlock::Owned);
    CHECK(nine::unlockSkill(tree, b, run) == nine::SkillUnlock::Ok);
    CHECK(nine::checkSkillUnlock(tree, m, run) == nine::SkillUnlock::NoPureNox); // majors cost Pure Nox
    run.pureNox = 1;
    CHECK(nine::unlockSkill(tree, m, run) == nine::SkillUnlock::Ok);
    CHECK(run.pureNox == 0);
    CHECK(nine::skillFlags(tree, run.skills)[static_cast<size_t>(nine::SkillFlag::Kindling)]);
    CHECK(nine::checkSkillUnlock(tree, tree.origin, run) == nine::SkillUnlock::NotANode);
}

TEST_CASE("skill tree: the call to spend Nox follows what can be bought") {
    const nine::SkillTree tree = smallTree();
    nine::RunState run = nine::newRunState(100.0f);
    const auto call = [&] { return nine::skillCall(tree, run).call; };
    CHECK(call() == nine::SkillCall::None);
    run.nox = 2;
    CHECK(call() == nine::SkillCall::Nox);
    CHECK(nine::skillCall(tree, run).inReach > 0);
    run.pureNox = 1; // held, but nothing linked to a major yet
    CHECK(call() == nine::SkillCall::PurePath);
    run.nox = 0; // and no way to get there
    CHECK(call() == nine::SkillCall::None);
    run.nox = 2;
    CHECK(nine::unlockSkill(tree, tree.find("a"), run) == nine::SkillUnlock::Ok);
    CHECK(nine::unlockSkill(tree, tree.find("b"), run) == nine::SkillUnlock::Ok);
    CHECK(call() == nine::SkillCall::PureReady);
    CHECK(nine::unlockSkill(tree, tree.find("m"), run) == nine::SkillUnlock::Ok);
    CHECK(call() == nine::SkillCall::None);
    run.pureNox = 5; // no major left to spend it on
    CHECK(call() == nine::SkillCall::None);
}

TEST_CASE("skill tree: descriptions show live numbers") {
    const nine::SkillTree tree = smallTree();
    nine::Tuning t;
    t.player.fireball.damage = 36.5f;
    CHECK(nine::describeSkill(tree.nodes[static_cast<size_t>(tree.find("b"))].desc, t) == "Now 36.5 a shot.");
    CHECK(nine::formatTuningValue(t, "player.clipSize") == "6");
    CHECK(nine::formatTuningValue(t, "no.such.key") == "?");
    t.finisher.healFraction = 0.15f;
    CHECK(nine::describeSkill("{finisher.healFraction%}% back", t) == "15% back");
    t.finisher.houndHealFraction = 0.025f;
    CHECK(nine::describeSkill("{finisher.houndHealFraction%}%", t) == "2.5%");
}

TEST_CASE("skill tree: every shipped node has a name and a description that fills in") {
    const nine::SkillTree tree = shippedTree();
    const nine::Tuning t = shippedTuning();
    for (const nine::SkillNode& n : tree.nodes) {
        INFO(n.id);
        CHECK(!n.name.empty());
        const std::string text = nine::describeSkill(n.desc, t);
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
        {"id": "x", "kind": "minor", "cost": 1, "links": ["origin", "nowhere"], "effects": [{"key": "bogus.key", "pct": 5}, {"flag": "flying"}]},
        {"id": "lonely", "kind": "minor"}
    ]})",
                                 tree, warnings, error));
    CHECK(warnings.size() == 5); // unknown key, unknown flag, broken link, no cost, unreachable node
    CHECK(tree.nodes[2].cost == 1);
    CHECK(tree.nodes[1].effects.empty());
    CHECK_FALSE(nine::parseSkillTree(R"({"nodes": [{"id": "a"}]})", tree, warnings, error)); // no origin
}

namespace {

/// What a minor is worth (BALANCE.md -> Skills): how much better its number gets, in percent, times how much
/// of a fight that number is.
float worthOf(const nine::SkillNode& node, const nine::Tuning& base, const nine::SkillTree& tree) {
    nine::SkillTreeState only;
    only.owned = {node.id};
    const nine::Tuning t = nine::applySkillEffects(base, tree, only);
    const auto more = [](float before, float after) { return 100.0f * (after / before - 1.0f); };
    const auto sooner = [](float before, float after) { return 100.0f * (before / after - 1.0f); };
    const auto wave = [](const nine::Tuning& x) {
        return x.abilities.lavaWave.range * 0.5f * (x.abilities.lavaWave.startWidth + x.abilities.lavaWave.endWidth);
    };
    const auto& a = base.abilities;
    const auto& b = t.abilities;
    return more(nine::sustainedFire(base), nine::sustainedFire(t)) + more(base.player.maxHp, t.player.maxHp) +
           0.5f * more(a.ultimate.fireballDamage, b.ultimate.fireballDamage) + 0.5f * sooner(a.ultimate.cooldown, b.ultimate.cooldown) +
           0.5f * sooner(a.lavaWave.cooldown, b.lavaWave.cooldown) + 0.4f * more(a.lavaWave.damage, b.lavaWave.damage) +
           0.25f * more(wave(base), wave(t)) + 0.4f * sooner(a.dash.cooldown, b.dash.cooldown) +
           0.4f * more(a.dash.duration, b.dash.duration) + 0.2f * more(a.scorch.duration, b.scorch.duration) +
           0.2f * more(a.scorch.dps, b.scorch.dps) + 0.5f * more(a.barrier.absorbFraction, b.barrier.absorbFraction) +
           0.5f * sooner(a.barrier.cooldown, b.barrier.cooldown) + 0.3f * more(a.barrier.duration, b.barrier.duration);
}

} // namespace

TEST_CASE("skill tree: a minor costs what it is worth, 1 Nox for every 5 %") {
    const nine::SkillTree tree = shippedTree();
    const nine::Tuning base = shippedTuning();
    std::set<int> prices;
    for (const nine::SkillNode& n : tree.nodes) {
        if (n.kind != nine::SkillNodeKind::Minor) {
            continue;
        }
        INFO(n.id);
        prices.insert(n.cost);
        const bool behaviour = std::any_of(n.effects.begin(), n.effects.end(), [](const nine::SkillEffect& e) { return e.isFlag; });
        if (behaviour) {
            CHECK(n.cost == 2); // Directional Dash, Barrier Reload: judged, not computed
            continue;
        }
        const float worth = worthOf(n, base, tree);
        INFO(worth);
        CHECK(std::abs(worth / 5.0f - static_cast<float>(n.cost)) <= 0.6f);
    }
    CHECK(prices == std::set<int>{2, 3, 4});
}

TEST_CASE("skill tree: majors cost 1 Pure Nox near the heart and 2 at the end of a branch") {
    const nine::SkillTree tree = shippedTree();
    std::map<std::string, std::vector<int>> byBranch;
    for (size_t i = 0; i < tree.nodes.size(); ++i) {
        const nine::SkillNode& n = tree.nodes[i];
        if (n.kind == nine::SkillNodeKind::Major) {
            INFO(n.id);
            CHECK(n.cost == (minorsBefore(tree, static_cast<int>(i)) == 2 ? 1 : 2));
            byBranch[n.branch].push_back(n.cost);
        }
    }
    for (auto& [branch, costs] : byBranch) {
        INFO(branch);
        std::sort(costs.begin(), costs.end());
        CHECK(costs == std::vector<int>{1, 2});
    }
}

TEST_CASE("skill tree: he comes with a passive, and it fills in") {
    const nine::SkillTree tree = shippedTree();
    CHECK(!tree.passive.name.empty());
    CHECK(tree.passive.action == "finisher");
    const std::string text = nine::describeSkill(tree.passive.desc, shippedTuning());
    CHECK(text.find("30%") != std::string::npos);
    CHECK(text.find("15%") != std::string::npos);
    CHECK(text.find('{') == std::string::npos);
    CHECK(text.find('?') == std::string::npos);
}

// A skill that costs something must be felt (BALANCE.md -> Skills): what adds damage or HP takes a shot off a
// kill or a blow onto his life.
TEST_CASE("skill tree: every damage and HP minor moves a breakpoint, and the tooltip says which") {
    const nine::SkillTree tree = shippedTree();
    const nine::Tuning base = shippedTuning();
    for (const char* id : {"pyre_coals", "pyre_heat", "bridge_searing", "magma_hide", "magma_basalt"}) {
        INFO(id);
        nine::SkillTreeState only;
        only.owned = {id};
        const auto lines = nine::skillPayoffs(base, nine::applySkillEffects(base, tree, only));
        CHECK(std::any_of(lines.begin(), lines.end(), [](const std::string& l) {
            return l.find("fireballs") != std::string::npos || l.find("shots") != std::string::npos || l.find("blows") != std::string::npos;
        }));
    }
    CHECK(nine::skillPayoffs(base, base).empty());
    nine::SkillTreeState coals;
    coals.owned = {"pyre_coals"};
    const auto lines = nine::skillPayoffs(base, nine::applySkillEffects(base, tree, coals));
    CHECK(std::find(lines.begin(), lines.end(), "Hellhound: 6 -> 5 fireballs") != lines.end());
}

TEST_CASE("skill tree: all minors together keep the fight's shape") {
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
    const float ult = t.abilities.ultimate.fireballDamage;
    const auto hp = [&](nine::EnemyType type) { return t.enemies[static_cast<size_t>(type)].maxHp; };
    const float imp = hp(nine::EnemyType::Imp);
    const float hound = hp(nine::EnemyType::Hellhound);
    CHECK(nine::hitsToKill(imp, d) == 4);
    CHECK(nine::hitsToKill(hound, d) == 5);
    CHECK(nine::hitsToKill(hp(nine::EnemyType::Brute), d) == 10);
    CHECK(nine::hitsToKill(imp - q, d) == 1);
    CHECK(q < imp); // still never a kill on its own
    CHECK(nine::hitsToKill(imp, ult) == 3);
    CHECK(nine::hitsToKill(hound, ult) == 4);
    // The passive must stay in reach however he is built: some number of plain hits leaves an Imp weak, not dead.
    const float weak = t.finisher.healthFraction * imp;
    for (const float hit : {base.player.fireball.damage, d, base.abilities.ultimate.fireballDamage, ult}) {
        const float left = imp - static_cast<float>(nine::hitsToKill(imp, hit) - 1) * hit;
        INFO(hit);
        CHECK(left <= weak);
    }
    // And nothing is pushed below a sane floor.
    CHECK(t.abilities.dash.cooldown >= 3.0f);
    CHECK(t.abilities.barrier.cooldown >= 10.0f);
    CHECK(t.abilities.barrier.duration / t.abilities.barrier.cooldown < 0.5f);
    CHECK(t.abilities.lavaWave.cooldown >= 5.0f);
    CHECK(t.player.reloadDuration >= 1.0f);
}
