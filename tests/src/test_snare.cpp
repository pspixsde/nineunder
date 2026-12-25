#include "encounter.hpp"
#include "enemy_clips.hpp"
#include "game_math.hpp"
#include "player_body.hpp"
#include "snare.hpp"

#include <doctest/doctest.h>

#include <functional>

namespace {
using namespace nine;

const EnemyArchetype& warden() {
    static const EnemyArchetypes all = defaultEnemyArchetypes();
    return all[static_cast<size_t>(EnemyType::Warden)];
}

/// Throws one from `dist` metres at someone who runs at `before` until the throw and at `after(t)` from then on, in ticks
/// like updateSnares(). Does it catch him?
bool caught(float dist, const nu::Vec3& before, const std::function<nu::Vec3(float)>& after) {
    const auto& arch = warden();
    nu::Vec3 him{0.0f, kPlayerFootOffset, dist};
    nu::Vec3 at{0.0f, 3.6f, 0.9f};
    nu::Vec3 v = throwSnare(at, him + nu::Vec3{0.0f, 0.25f, 0.0f}, before, kPlayerRunSpeed, {0.0f, 0.0f, 1.0f}, arch.snareSpeed);
    constexpr float dt = 1.0f / 60.0f;
    for (float t = 0.0f; at.y > 0.0f && t < 3.0f; t += dt) {
        him += after(t) * dt;
        const nu::Vec3 from = at;
        v.y -= kSnareGravity * dt;
        at += v * dt;
        const nu::Vec3 step = at - from;
        const float len = glm::length(step);
        const nu::Vec3 feet = him - nu::Vec3{0.0f, kPlayerFootOffset + 0.5f * arch.snareRadius, 0.0f};
        const auto hit = rayHitsCapsule(from, step / len, feet, kPlayerCapsuleRadius + arch.snareRadius, kPlayerFootOffset + 0.5f * arch.snareRadius);
        if (hit && *hit <= len) {
            return true;
        }
    }
    return false;
}

TEST_CASE("A snare catches who stands or runs straight on, and misses who changes his mind once it flies") {
    const nu::Vec3 still{0.0f};
    const nu::Vec3 right{-kPlayerRunSpeed, 0.0f, 0.0f};
    for (const float dist : {warden().snareNear, 15.0f, warden().snareFar - 2.0f}) {
        CAPTURE(dist);
        CHECK(caught(dist, still, [&](float) { return still; }));
        CHECK(caught(dist, right, [&](float) { return right; }));
        CHECK(caught(dist, -right, [&](float) { return -right; }));
        // A quarter of a second to see it leave his hand.
        CHECK_FALSE(caught(dist, right, [&](float t) { return t < 0.25f ? right : -right; }));
        CHECK_FALSE(caught(dist, right, [&](float t) { return t < 0.15f ? right : still; }));
        CHECK_FALSE(caught(dist, still, [&](float t) { return t < 0.22f ? still : right; }));
    }
}

TEST_CASE("He throws a snare no farther round than his arm goes, and never past a dash's speed") {
    const nu::Vec3 front{0.0f, 0.0f, 1.0f};
    const nu::Vec3 v = throwSnare({0.0f, 3.0f, 0.0f}, {-20.0f, 1.0f, 0.0f}, nu::Vec3{0.0f}, 7.0f, front, 21.0f);
    CHECK(std::atan2(v.x, v.z) == doctest::Approx(-kSnareTurn));
    CHECK(glm::length(nu::Vec2{v.x, v.z}) == doctest::Approx(21.0f));
    const nu::Vec3 run = throwSnare({0.0f, 3.0f, 0.0f}, {0.0f, 1.0f, 15.0f}, {7.0f, 0.0f, 0.0f}, 7.0f, front, 21.0f);
    const nu::Vec3 dash = throwSnare({0.0f, 3.0f, 0.0f}, {0.0f, 1.0f, 15.0f}, {30.0f, 0.0f, 0.0f}, 7.0f, front, 21.0f);
    CHECK(glm::length(run - dash) < 1.0e-3f);
}

TEST_CASE("Nothing of theirs lands on him while he is bound, or right after") {
    Enemy enemy;
    enemy.type = EnemyType::Warden;
    Bonds bonds;
    CHECK(snaredFor(bonds, false) == 0.0f);
    CHECK(mayStrikeSnared(0.1f, 0.0f, -1.0f));
    for (float t = 0.0f; t < kBoundFree; t += 0.05f) {
        bonds.time = t;
        const float held = snaredFor(bonds, false);
        for (const bool enraged : {false, true}) {
            enemy.warden.enraged = enraged;
            for (const AxeBlow blow : {AxeBlow::Chop, AxeBlow::Sweep, AxeBlow::Backhand}) {
                const float land = secondsToLand(enemy, blow, warden());
                if (mayStrikeSnared(land, held, -1.0f)) {
                    CHECK(t + land >= kBoundFree + kSnareGrace - 1.0e-4f);
                }
            }
        }
    }
    CHECK(snaredFor(Bonds{}, true) == kBoundFree); // it may yet catch him
    CHECK_FALSE(mayStrikeSnared(1.4f, 0.0f, 0.8f)); // his brother's snare would come first
    CHECK(mayStrikeSnared(0.6f, 0.0f, 0.8f));
}

TEST_CASE("The beats of the snare follow each other, and an end to the throw ends it") {
    CHECK(kSnarePlant < kSnareDraw);
    CHECK(kSnareDraw < kSnareWhirl);
    CHECK(kSnareLoose - kSnareWhirl > 0.6f); // long enough over his head to be seen from across the arena
    CHECK(kSnareLoose < kSnareTake);
    CHECK(kSnareTake < kSnareSeconds);
    CHECK(kBoundWrapped < kBoundStrains[0]);
    CHECK(kBoundStrains[1] < kBoundBurst);
    CHECK(kBoundBurst < kBoundFree);
    CHECK(snareTurns(kSnareDraw) == 0.0f);
    CHECK(snareTurns(kSnareLoose) > 2.0f);

    Enemy enemy;
    enemy.type = EnemyType::Warden;
    CHECK(snareLooseIn(enemy.warden) < 0.0f);
    enemy.warden.snareTime = 0.5f;
    CHECK(snareLooseIn(enemy.warden) == doctest::Approx(kSnareLoose - 0.5f));
    CHECK(enemyClipPhase(enemy, warden(), 0.0f, false, 1.0f).name == "snare");
    enrageSurvivor(enemy);
    CHECK(enemy.warden.snareTime < 0.0f);
}
} // namespace
