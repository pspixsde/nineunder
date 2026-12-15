#include "kit_math.hpp"

#include <doctest/doctest.h>

#include <cmath>

namespace {

float yawOf(const nu::Vec3& v) {
    return std::atan2(v.x, v.z);
}

} // namespace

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
