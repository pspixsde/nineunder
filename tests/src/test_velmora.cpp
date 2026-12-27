#include "velmora.hpp"

#include "enemy.hpp"
#include "nu/assets/gltf_loader.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <string>

namespace {
using namespace nine;

constexpr std::array kMoves{QueenMove::Sleep, QueenMove::Wake, QueenMove::Idle, QueenMove::Roar, QueenMove::Slam, QueenMove::Sweep,
                            QueenMove::Pierce, QueenMove::Crush, QueenMove::Stomp, QueenMove::Snap, QueenMove::Storm, QueenMove::Drain,
                            QueenMove::Flinch, QueenMove::Stagger, QueenMove::Panic, QueenMove::Die};
} // namespace

TEST_CASE("every move of Velmora has its clips, as long as she takes for them") {
    const auto model = nu::loadGltf(std::filesystem::path(NU_TEST_SOURCE_DIR) / "assets/models/character/chr_velmora.glb");
    REQUIRE(model.has_value());
    for (const QueenMove move : kMoves) {
        for (const QueenPart part : {QueenPart::First, QueenPart::Middle, QueenPart::Last}) {
            for (const bool left : {true, false}) {
                const QueenClip clip = queenClip(move, part, left);
                CAPTURE(std::string{clip.name});
                const auto it = std::find_if(model->animations.begin(), model->animations.end(), [&](const nu::AnimationClip& c) { return c.name == clip.name; });
                REQUIRE(it != model->animations.end());
                CHECK(it->duration == doctest::Approx(clip.seconds).epsilon(0.03));
                CHECK(clip.hit < clip.seconds);
            }
        }
    }
    for (const std::string_view eye : kQueenEyeNames) {
        CAPTURE(std::string{eye});
        CHECK(model->skeleton.find("eye_" + std::string{eye}) >= 0);
    }
}

TEST_CASE("a scythe lands where it is meant to, and goes only so beyond") {
    const nu::Vec3 shoulder{2.46f, 8.28f, 8.56f};
    const nu::Vec3 tip{2.40f, -0.55f, 15.20f};
    for (const nu::Vec2 at : {nu::Vec2{2.0f, 15.0f}, nu::Vec2{6.0f, 16.0f}, nu::Vec2{-1.5f, 17.0f}, nu::Vec2{9.0f, 14.0f}}) {
        const nu::Vec3 want{at.x, -0.45f, at.y};
        CHECK(glm::length(queenLands(queenAim(shoulder, tip, want, true), shoulder, tip) - want) < 0.05f);
    }
    const nu::Vec3 beyond{0.0f, -0.45f, 40.0f};
    const nu::Vec3 lands = queenLands(queenAim(shoulder, tip, beyond, true), shoulder, tip);
    CHECK(lands.z < 26.0f);
    CHECK(lands.y == doctest::Approx(-0.45f).epsilon(0.05)); // short of it, but on the ground
    CHECK(aimWeight(QueenPart::First, 0.0f) == 0.0f);
    CHECK(aimWeight(QueenPart::First, 1.0f) == 1.0f);
    CHECK(aimWeight(QueenPart::Last, 1.0f) == 0.0f);
}

TEST_CASE("Velmora answers where he stands") {
    const VelmoraTuning t;
    QueenState s;
    s.move = QueenMove::Idle;
    QueenSense sense;
    sense.souls = 6;
    for (const float roll : {0.0f, 0.3f, 0.6f, 0.99f}) {
        sense.him = {0.0f, 10.5f};
        CHECK(nextQueenMove(s, sense, t, roll) == QueenMove::Snap);
        sense.him = {-5.5f, 13.0f};
        CHECK(nextQueenMove(s, sense, t, roll) == QueenMove::Stomp);
        sense.him = {3.0f, 20.0f};
        CHECK(isAimed(nextQueenMove(s, sense, t, roll)));
    }
    sense.scythes = false; // out of her reach: the lightning's business
    CHECK(nextQueenMove(s, sense, t, 0.5f) == QueenMove::Idle);
    sense.scythes = true;
    sense.hp = 0.6f;
    s.sinceDrain = t.drainEvery;
    CHECK(nextQueenMove(s, sense, t, 0.5f) == QueenMove::Drain);
    sense.souls = 0; // none left to drink from
    CHECK(nextQueenMove(s, sense, t, 0.5f) != QueenMove::Drain);
    s.sinceStorm = t.stormEvery;
    CHECK(nextQueenMove(s, sense, t, 0.5f) == QueenMove::Storm);
}

TEST_CASE("she lies open once her last eye is gone") {
    QueenState s;
    s.move = QueenMove::Idle;
    CHECK(s.eyes() == static_cast<int>(kQueenEyes));
    CHECK_FALSE(s.open());
    s.move = QueenMove::Stagger;
    CHECK(s.open());
    s.move = QueenMove::Idle;
    s.eyeOut.fill(1.0f);
    CHECK(s.blind());
    CHECK(s.open());
    s.sincePanic = 60.0f;
    CHECK(nextQueenMove(s, {}, {}, 0.5f) == QueenMove::Panic);
}

TEST_CASE("a shot meets a rod from any side") {
    const nu::Vec3 a{0.0f, 0.0f, 0.0f};
    const nu::Vec3 b{0.0f, 4.0f, 0.0f};
    const auto hit = rayHitsRod({5.0f, 2.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}, a, b, 1.0f);
    REQUIRE(hit);
    CHECK(*hit == doctest::Approx(4.0f));
    const auto cap = rayHitsRod({0.0f, 9.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, a, b, 1.0f);
    REQUIRE(cap);
    CHECK(*cap == doctest::Approx(4.0f));
    CHECK_FALSE(rayHitsRod({5.0f, 2.0f, 2.0f}, {-1.0f, 0.0f, 0.0f}, a, b, 1.0f));
    CHECK_FALSE(rayHitsRod({5.0f, 2.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, a, b, 1.0f));
    CHECK(rayHitsRod({0.2f, 2.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, a, b, 1.0f).value_or(9.0f) == 0.0f);
    CHECK(rodGap(a, b, {3.0f, 1.0f, -5.0f}, {3.0f, 1.0f, 5.0f}) == doctest::Approx(3.0f).epsilon(0.02));
}
