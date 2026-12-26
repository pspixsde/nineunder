#include "body_contact.hpp"
#include "player_body.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace {
using namespace nine;
using nu::Vec2;

constexpr float kTick = 1.0f / 60.0f;
constexpr float kBrute = 0.96f + kPlayerCapsuleRadius;
constexpr float kWarden = 1.25f + kPlayerCapsuleRadius;
constexpr float kImp = 0.55f + kPlayerCapsuleRadius;
const BodyTuning kTuning{};

BodyContact heavy(Vec2 at, float reach = kBrute) {
    return {at, reach, true};
}

float angleAt(Vec2 p) {
    return std::atan2(p.y, p.x);
}
} // namespace

TEST_CASE("Bodies: he runs up to a heavy one, stops against it without a tremor, and slides round it if he is off its middle") {
    for (const float speed : {7.0f, 10.0f}) {
        Vec2 at{0.0f, -4.0f};
        const std::vector<BodyContact> brute{heavy({0.0f, 0.0f})};
        for (int i = 0; i < 180; ++i) {
            const Vec2 v = walkAmong(at, {0.0f, speed}, brute, kTuning, kTick);
            at += v * kTick;
            REQUIRE(glm::length(at) > kBrute - 1.0e-3f);
            if (i > 90) {
                CHECK(glm::length(v) < 1.0e-2f);
            }
        }
        CHECK(glm::length(at) < kBrute + 0.02f);

        at = {0.4f, -4.0f};
        for (int i = 0; i < 180; ++i) {
            at += walkAmong(at, {0.0f, speed}, brute, kTuning, kTick) * kTick;
            REQUIRE(glm::length(at) > kBrute - 1.0e-3f);
        }
        CHECK(at.y > 2.0f); // past it
    }
}

TEST_CASE("Bodies: neither a Brute nor a Warden can be circled faster than it turns") {
    for (const auto& [reach, turnRate] : {std::pair{kBrute, 150.0f}, std::pair{kWarden, 160.0f}}) {
        Vec2 at{0.0f, -reach};
        const std::vector<BodyContact> body{heavy({0.0f, 0.0f}, reach)};
        float turned = 0.0f;
        for (int i = 0; i < 60; ++i) {
            const Vec2 in = -glm::normalize(at);
            const float before = angleAt(at);
            at += walkAmong(at, glm::normalize(Vec2{-in.y, in.x} + 0.4f * in) * 7.0f, body, kTuning, kTick) * kTick;
            turned += std::abs(std::remainder(angleAt(at) - before, 6.2831853f));
        }
        CHECK(turned < glm::radians(turnRate));
        CHECK(turned > glm::radians(0.5f * turnRate)); // but he does get round
    }
}

TEST_CASE("Bodies: he walks away from a heavy one at full speed") {
    const std::vector<BodyContact> brute{heavy({0.0f, 0.0f})};
    const Vec2 v = walkAmong({0.0f, -kBrute}, {0.0f, -7.0f}, brute, kTuning, kTick);
    CHECK(glm::length(v) == doctest::Approx(7.0f));
}

TEST_CASE("Bodies: found inside a heavy one he is eased out, never thrown") {
    for (const Vec2 start : {Vec2{0.0f, 0.0f}, Vec2{0.3f, 0.1f}, Vec2{-1.2f, 0.4f}}) {
        Vec2 at = start;
        const std::vector<BodyContact> warden{heavy({0.0f, 0.0f}, kWarden)};
        for (int i = 0; i < 90; ++i) {
            const Vec2 v = walkAmong(at, Vec2{0.0f}, warden, kTuning, kTick);
            CHECK(glm::length(v) <= kTuning.easeSpeed + 1.0e-3f);
            at += v * kTick;
        }
        CHECK(glm::length(at) > kWarden - 0.05f);
    }
}

TEST_CASE("Bodies: between two Wardens he is stopped, not shaken, and can always back out") {
    const std::vector<BodyContact> pair{heavy({-1.5f, 0.0f}, kWarden), heavy({1.5f, 0.0f}, kWarden)};
    Vec2 at{0.05f, -4.0f};
    Vec2 last{0.0f};
    for (int i = 0; i < 240; ++i) {
        const Vec2 v = walkAmong(at, {0.0f, 7.0f}, pair, kTuning, kTick);
        at += v * kTick;
        if (i > 180) {
            CHECK(glm::distance(v, last) < 0.05f);
        }
        last = v;
        REQUIRE(at.y < 0.0f);
    }
    for (int i = 0; i < 30; ++i) {
        at += walkAmong(at, {0.0f, -7.0f}, pair, kTuning, kTick) * kTick;
    }
    CHECK(at.y < -3.0f);
}

TEST_CASE("Bodies: no swarm holds him, even one that cannot step aside") {
    std::vector<BodyContact> ring;
    for (int i = 0; i < 12; ++i) {
        const float a = 0.5236f * static_cast<float>(i);
        ring.push_back({Vec2{std::cos(a), std::sin(a)}, kImp, false});
        ring.push_back({Vec2{std::cos(a), std::sin(a)} * 1.8f, kImp, false});
    }
    for (const bool stuck : {true, false}) {
        std::vector<BodyContact> imps = ring;
        Vec2 at{0.0f};
        for (int i = 0; i < 60; ++i) {
            const Vec2 v = walkAmong(at, {7.0f, 0.0f}, imps, kTuning, kTick);
            CHECK(v.x >= 7.0f * kTuning.lightSlow - 1.0e-3f);
            at += v * kTick;
            for (BodyContact& imp : imps) {
                imp.at += stuck ? Vec2{0.0f} : giveWay(imp, at, v, kTuning, kTick);
            }
        }
        CHECK(at.x > 4.5f);
        if (!stuck) { // and those in his way were pushed out of it, not run over
            for (const BodyContact& imp : imps) {
                CHECK(glm::distance(imp.at, at) > 0.55f * kImp);
            }
        }
    }
}

TEST_CASE("Bodies: a light one goes aside, a heavy one only takes back its own steps") {
    const BodyContact imp{{0.02f, 0.6f}, kImp, false};
    const Vec2 aside = giveWay(imp, {0.0f, 0.0f}, {0.0f, 7.0f}, kTuning, kTick);
    CHECK(std::abs(aside.x) > aside.y); // more to the side than ahead of him
    CHECK(aside.y > 0.0f);
    CHECK(glm::length(aside) <= kTuning.shoveSpeed * kTick + 1.0e-4f);
    CHECK(glm::length(giveWay(imp, {0.0f, 0.0f}, {0.0f, 26.0f}, kTuning, kTick)) <= 26.0f * kTick + 1.0e-4f);
    CHECK(giveWay(imp, {0.0f, -1.0f}, {0.0f, 7.0f}, kTuning, kTick) == Vec2{0.0f}); // out of reach

    // A Brute that walks into him with his back to a wall comes to a halt instead of crushing him.
    BodyContact brute = heavy({0.0f, 3.0f});
    for (int i = 0; i < 240; ++i) {
        brute.at.y -= 2.4f * kTick;
        brute.at += giveWay(brute, {0.0f, 0.0f}, {0.0f, 0.0f}, kTuning, kTick);
    }
    CHECK(brute.at.y > kBrute - 0.35f);

    // The same spot, and him standing still: it still knows a way.
    CHECK(glm::length(giveWay(heavy({0.0f, 0.0f}), {0.0f, 0.0f}, {0.0f, 0.0f}, kTuning, kTick)) > 0.0f);
    CHECK(isHeavy(0.4f, kTuning));
    CHECK_FALSE(isHeavy(1.0f, kTuning));
}
