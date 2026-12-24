#include "kit_math.hpp"
#include "tuning.hpp"

#include <doctest/doctest.h>

#include <cmath>
#include <filesystem>

namespace {

float yawOf(const nu::Vec3& v) {
    return std::atan2(v.x, v.z);
}

nine::Tuning shippedTuning() {
    nine::Tuning t;
    std::vector<std::string> warnings;
    std::string error;
    REQUIRE(nine::loadTuning(std::filesystem::path{NU_TEST_SOURCE_DIR} / "assets/data/tuning.json", t, warnings,
                             error));
    return t;
}

} // namespace

TEST_CASE("bendToward: the same in space, from any side") {
    const nu::Vec3 from = glm::normalize(nu::Vec3{0.3f, 0.5f, -1.0f});
    for (const nu::Vec3 to : {nu::Vec3{0, 9, 0}, nu::Vec3{-2, -1, 1}, -3.0f * from, from}) {
        const float before = std::acos(std::clamp(glm::dot(from, glm::normalize(to)), -1.0f, 1.0f));
        const nu::Vec3 bent = nine::bendToward(from, to, 0.4f);
        CHECK(glm::length(bent) == doctest::Approx(1.0f));
        CHECK(std::acos(std::clamp(glm::dot(bent, glm::normalize(to)), -1.0f, 1.0f)) == doctest::Approx(std::max(0.0f, before - 0.4f)).epsilon(0.01));
    }
}

TEST_CASE("rotateToward: turns by at most the cap, and reaches a target within it") {
    const nu::Vec3 north{0.0f, 0.0f, 1.0f};
    const nu::Vec3 east{1.0f, 0.0f, 0.0f};

    const nu::Vec3 capped = nine::rotateToward(north, east, glm::radians(30.0f));
    CHECK(yawOf(capped) == doctest::Approx(glm::radians(30.0f)).epsilon(1e-4));
    CHECK(glm::length(capped) == doctest::Approx(1.0f));
    CHECK(capped.y == 0.0f);

    const nu::Vec3 reached = nine::rotateToward(north, east, glm::radians(120.0f));
    CHECK(reached.x == doctest::Approx(1.0f));
    CHECK(reached.z == doctest::Approx(0.0f).epsilon(1e-5));

    // The short way round: from 170 deg to -170 deg is a 20 deg turn, not 340.
    const nu::Vec3 a{std::sin(glm::radians(170.0f)), 0.0f, std::cos(glm::radians(170.0f))};
    const nu::Vec3 b{std::sin(glm::radians(-170.0f)), 0.0f, std::cos(glm::radians(-170.0f))};
    const nu::Vec3 r = nine::rotateToward(a, b, glm::radians(25.0f));
    CHECK(glm::dot(r, b) == doctest::Approx(1.0f).epsilon(1e-4));

    // No target: keep going straight.
    CHECK(nine::rotateToward(north, nu::Vec3{0.0f}, 1.0f).z == doctest::Approx(1.0f));
}

TEST_CASE("lava wave: the width grows along the wave") {
    CHECK(nine::waveHalfWidth(0.0f, 2.4f, 5.0f) == doctest::Approx(1.2f));
    CHECK(nine::waveHalfWidth(1.0f, 2.4f, 5.0f) == doctest::Approx(2.5f));
    CHECK(nine::waveHalfWidth(0.5f, 2.4f, 5.0f) == doctest::Approx(1.85f));
    CHECK(nine::waveHalfWidth(2.0f, 2.4f, 5.0f) == doctest::Approx(2.5f)); // clamped
}

TEST_CASE("lava wave: a body is hit when the front passes it inside the width") {
    const nu::Vec3 origin{0.0f, 0.0f, 0.0f};
    const nu::Vec3 dir{0.0f, 0.0f, 1.0f};
    const float r = 0.5f;

    // On the centre line at 5 m: hit by the step that carries the front from 4 to 5 m.
    CHECK(nine::waveSweepHits(origin, dir, 4.0f, 5.0f, 2.0f, {0.0f, 0.0f, 5.0f}, r));
    // Not yet reached.
    CHECK_FALSE(nine::waveSweepHits(origin, dir, 2.0f, 3.0f, 2.0f, {0.0f, 0.0f, 5.0f}, r));
    // Already behind the front before this step.
    CHECK_FALSE(nine::waveSweepHits(origin, dir, 6.0f, 7.0f, 2.0f, {0.0f, 0.0f, 5.0f}, r));
    // To the side: inside the half-width plus the body, then outside it.
    CHECK(nine::waveSweepHits(origin, dir, 4.0f, 5.0f, 2.0f, {2.4f, 0.0f, 5.0f}, r));
    CHECK_FALSE(nine::waveSweepHits(origin, dir, 4.0f, 5.0f, 2.0f, {2.6f, 0.0f, 5.0f}, r));
    // Behind him.
    CHECK_FALSE(nine::waveSweepHits(origin, dir, 0.0f, 1.0f, 2.0f, {0.0f, 0.0f, -2.0f}, r));
    // Height is ignored here (the game checks it against the wave's ground).
    CHECK(nine::waveSweepHits(origin, dir, 4.0f, 5.0f, 2.0f, {0.0f, 3.0f, 5.0f}, r));
}

TEST_CASE("hitsToKill") {
    CHECK(nine::hitsToKill(130.0f, 34.0f) == 4);
    CHECK(nine::hitsToKill(136.0f, 34.0f) == 4); // exactly four
    CHECK(nine::hitsToKill(137.0f, 34.0f) == 5);
    CHECK(nine::hitsToKill(10.0f, 0.0f) == 0);
}

// The stat model's targets (BALANCE.md -> Stat model). If a tuning change breaks one of these,
// either the change is wrong or the model (and BALANCE.md) should change with it.
TEST_CASE("stat model: hits to kill with the shipped tuning.json") {
    const nine::Tuning t = shippedTuning();
    const float d = t.player.fireball.damage;
    const float q = t.abilities.lavaWave.damage;
    const float ult = t.abilities.ultimate.fireballDamage;
    const nine::EnemyArchetype& imp = t.enemies[static_cast<size_t>(nine::EnemyType::Imp)];
    const nine::EnemyArchetype& hound = t.enemies[static_cast<size_t>(nine::EnemyType::Hellhound)];
    const nine::EnemyArchetype& brute = t.enemies[static_cast<size_t>(nine::EnemyType::Brute)];

    SUBCASE("fireballs") {
        CHECK(nine::hitsToKill(imp.maxHp, d) == 4);   // fodder
        CHECK(nine::hitsToKill(hound.maxHp, d) == 6); // hunter
        CHECK(nine::hitsToKill(brute.maxHp, d) == 12); // two clips
    }
    SUBCASE("a lava wave and fireballs") {
        CHECK(nine::hitsToKill(imp.maxHp - q, d) == 2);
        CHECK(nine::hitsToKill(hound.maxHp - q, d) == 4);
        CHECK(nine::hitsToKill(brute.maxHp - q, d) == 10);
        CHECK(q < imp.maxHp); // Q softens, it doesn't kill on its own
    }
    SUBCASE("the ultimate") {
        CHECK(nine::hitsToKill(imp.maxHp, ult) == 3);
        CHECK(nine::hitsToKill(hound.maxHp, ult) == 5);
    }
    SUBCASE("enemy hits to kill Scoriath") {
        CHECK(nine::hitsToKill(t.player.maxHp, imp.attackDamage) == 14);
        CHECK(nine::hitsToKill(t.player.maxHp, hound.attackDamage) == 8);
        CHECK(nine::hitsToKill(t.player.maxHp, brute.attackDamage) == 5);
    }
    SUBCASE("one clip of fireballs kills a Hellhound with nothing to spare") {
        CHECK(static_cast<float>(t.player.clipSize) * d >= hound.maxHp);
    }
}

TEST_CASE("Lava Wave releases each Twin Flow cast after its own ticks") {
    nine::WaveWindup first{{1, 0, 0}, false, 9};
    for (int i = 0; i < 3; ++i) {
        CHECK_FALSE(first.advance());
    }
    nine::WaveWindup second{{0, 0, -1}, true, 9};
    for (int i = 1; i <= 10; ++i) {
        CHECK(first.advance() == (i == 6));
        CHECK(second.advance() == (i == 9));
    }
    CHECK(first.dir.x == 1.0f);
    CHECK(second.dir.z == -1.0f);
    CHECK_FALSE(first.burns);
    CHECK(second.burns);
}

TEST_CASE("Reload recoil crosses once even with a skipped frame or interrupted clip") {
    CHECK_FALSE(nine::crossedReloadImpact(.25f, .54f));
    CHECK(nine::crossedReloadImpact(.54f, .55f));
    CHECK(nine::crossedReloadImpact(.52f, .58f));
    CHECK_FALSE(nine::crossedReloadImpact(.55f, .58f));
    CHECK_FALSE(nine::crossedReloadImpact(.54f, 0.0f));
}
