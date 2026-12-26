#include "player_footing.hpp"

#include <doctest/doctest.h>

#include <cmath>

namespace {
using namespace nine;

constexpr float kTick = 1.0f / 60.0f;

/// Off a ledge `height` metres up and down to the ground. Returns how hard he landed.
float drop(PlayerFooting& footing, float height) {
    const PlayerTuning tuning{};
    float speed = 0.0f;
    float y = height;
    while (y > 0.0f) {
        speed += 18.0f * kTick;
        y -= speed * kTick;
        footing.step(kTick, {.onGround = false, .verticalSpeed = -speed, .clearance = y}, tuning);
        CHECK(footing.landed() == 0.0f);
    }
    footing.step(kTick, {}, tuning);
    return footing.landed();
}

} // namespace

TEST_CASE("Footing: a step is not a fall, a ledge is") {
    PlayerFooting footing;
    CHECK(drop(footing, 0.4f) == 0.0f);
    const float low = drop(footing, 1.2f);
    CHECK(low > 0.3f);
    const float high = drop(footing, 3.0f);
    CHECK(high > low);
    CHECK(high <= 1.0f);
    footing.step(kTick, {}, PlayerTuning{});
    CHECK(footing.landed() == 0.0f); // once per landing
}

TEST_CASE("Footing: he rises onto a step instead of popping up, and stands on a slope as he is") {
    StepEase ease;
    const float moved = 7.0f * kTick;
    ease.step(kTick, 0.3f, moved, true);
    CHECK(ease.lag() < -0.15f); // still nearly where he was
    for (int i = 0; i < 20; ++i) {
        ease.step(kTick, 0.0f, moved, true);
    }
    CHECK(std::abs(ease.lag()) < 0.01f);
    for (int i = 0; i < 60; ++i) {
        ease.step(kTick, 0.75f * moved, moved, true); // the steepest stair
        CHECK(std::abs(ease.lag()) < 0.01f);
    }
    ease.step(kTick, -0.3f, moved, true);
    CHECK(ease.lag() > 0.15f);
    ease.reset();
    ease.step(kTick, -0.3f, moved, false); // that is a fall
    CHECK(ease.lag() == 0.0f);
}

TEST_CASE("Footing: a hard landing costs a moment, not more") {
    const PlayerTuning tuning{};
    PlayerFooting footing;
    drop(footing, 3.0f);
    CHECK(footing.speed(tuning) < 0.8f);
    CHECK(footing.speed(tuning) > 0.2f);
    for (float t = 0.0f; t < tuning.landSlowSeconds + 2.0f * kTick; t += kTick) {
        footing.step(kTick, {}, tuning);
    }
    CHECK(footing.speed(tuning) == doctest::Approx(1.0f));
}

TEST_CASE("Footing: ink takes hold from the shore inward, draws him down, and a dash tears him out") {
    const PlayerTuning tuning{};
    PlayerFooting footing;
    const auto stand = [&](float seconds, FootingInput in) {
        for (float t = 0.0f; t < seconds; t += kTick) {
            footing.step(kTick, in, tuning);
        }
    };
    stand(0.6f, {.inkEdge = 0.15f, .moving = true});
    const float shallow = footing.sink();
    CHECK(shallow > 0.0f);
    stand(0.6f, {.inkEdge = 1.0f, .moving = true});
    CHECK(footing.sink() > 2.0f * shallow);
    CHECK(footing.speed(tuning) <= tuning.inkPoolSlow + 0.05f);
    const float before = footing.speed(tuning);
    stand(tuning.inkSinkSeconds, {.inkEdge = 1.0f});
    CHECK(footing.sunk() == doctest::Approx(1.0f));
    CHECK(footing.speed(tuning) < before);

    footing.step(kTick, {.inkEdge = 1.0f, .dashing = true}, tuning);
    CHECK(footing.brokeFree());
    CHECK(footing.sunk() == 0.0f);
    footing.step(kTick, {.inkEdge = 1.0f, .dashing = true}, tuning);
    CHECK_FALSE(footing.brokeFree());

    stand(1.0f, {.moving = true});
    CHECK(footing.sink() < 0.01f);
    CHECK(footing.wet() > 0.4f);
    CHECK(footing.speed(tuning) > 0.98f);
}
