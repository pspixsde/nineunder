#include "cutscene.hpp"

#include <doctest/doctest.h>

#include <algorithm>

using namespace nine;

TEST_CASE("gate scene: his own view, the gate, and black at the end") {
    const nu::Vec3 gate{0.0f, 0.0f, -33.0f};
    const float open = 3.0f;
    const float length = gateSceneLength(open);
    CHECK(length < 5.5f); // very short
    CHECK(kGateMoves + open < length - kSceneFade); // down before the picture leaves it

    const CutsceneFrame start = gateSceneFrame(0.0f, gate, open);
    CHECK(start.own == doctest::Approx(1.0f));
    CHECK(start.black == doctest::Approx(0.0f));
    CHECK(gateSceneFrame(kSceneFade, gate, open).black == doctest::Approx(1.0f)); // the cut is in the dark
    CHECK(gateSceneFrame(length, gate, open).black == doctest::Approx(1.0f));

    const CutsceneFrame mid = gateSceneFrame(2.0f, gate, open);
    CHECK(mid.own == doctest::Approx(0.0f));
    CHECK(mid.black == doctest::Approx(0.0f));
    CHECK(mid.pose.eye.z > gate.z + 5.0f); // from inside the arena, looking north
    CHECK(mid.pose.yaw == doctest::Approx(-90.0f).epsilon(0.2));
}

TEST_CASE("bridge scene: it slips a notch, is held, then falls, lands on time and lies still") {
    float before = 0.0f;
    float fastest = 0.0f;
    for (float t = 0.0f; t < kBridgeLandsAt - 0.02f; t += 1.0f / 60.0f) {
        const float down = bridgeDown(t);
        CHECK(down >= before - 0.002f);
        CHECK(down < 1.0f);
        fastest = std::max(fastest, down - before);
        before = down;
    }
    CHECK(fastest < 0.022f); // no jump anywhere
    CHECK(bridgeDown(kBridgeSlips) == doctest::Approx(0.0f));
    CHECK(bridgeDown(kBridgeLetsGo - 0.1f) == doctest::Approx(bridgeDown(kBridgeLetsGo - 0.4f)).epsilon(0.03));
    CHECK(bridgeDown(kBridgeLandsAt) > 0.985f);
    CHECK(bridgeDown(kBridgeLandsAt + 0.2f) < 0.999f); // it bounces
    CHECK(bridgeDown(kBridgeLength) == doctest::Approx(1.0f));
    const nu::Vec3 hinge{0.0f, 4.0f, 0.0f};
    const nu::Vec3 across{0.0f, 0.0f, -1.0f};
    CHECK(bridgeSceneFrame(kSceneFade, hinge, across).black == doctest::Approx(1.0f));
    CHECK(bridgeSceneFrame(kBridgeLength, hinge, across).black == doctest::Approx(1.0f));
    CHECK(bridgeSceneFrame(kBridgeCut + 0.1f, hinge, across).pose.eye.z < -20.0f); // the far bank
}

TEST_CASE("vale scene: the vale only ever goes, and is gone before he gets his view back") {
    float before = 1.0f;
    float walked = 0.0f;
    constexpr float kStep = 1.0f / 60.0f;
    for (float t = 0.0f; t <= kValeLength; t += kStep) {
        const float left = valeSceneLeft(t);
        CHECK(left <= before + 1.0e-5f);
        CHECK(before - left < 0.05f);
        before = left;
        walked += valeWalkSpeed(t) * kStep;
    }
    CHECK(valeSceneLeft(kValeFrontCut) == doctest::Approx(1.0f)); // whole while he walks into it
    CHECK(valeSceneLeft(kValeLength - 1.8f) == doctest::Approx(0.0f));
    CHECK(valeWalkSpeed(kValeLength) == doctest::Approx(0.0f));
    CHECK(walked == doctest::Approx(valeWalkLength()).epsilon(0.01));
    CHECK(valeWalkLength() < 26.0f); // short of the ink fall, and of the marker before it
    CHECK(valeWalkSpeed(0.0f, 7.0f) == doctest::Approx(7.0f)); // off a run
}

TEST_CASE("vale scene: starts and ends in his own camera") {
    const nu::Vec3 feet{0.0f, 0.0f, -40.0f};
    CHECK(valeSceneFrame(0.0f, feet, feet, true).own == doctest::Approx(1.0f));
    CHECK(valeSceneFrame(0.0f, feet, feet, true).bars == doctest::Approx(0.0f));
    CHECK(valeSceneFrame(kSceneFade, feet, feet, true).black == doctest::Approx(0.0f));  // it moves
    CHECK(valeSceneFrame(kSceneFade, feet, feet, false).black == doctest::Approx(1.0f)); // or cuts
    const CutsceneFrame end = valeSceneFrame(kValeLength, feet, feet, true);
    CHECK(end.own == doctest::Approx(1.0f));
    CHECK(end.bars == doctest::Approx(0.0f));
    CHECK(end.black == doctest::Approx(0.0f));
}

TEST_CASE("mixPose turns the short way round") {
    const ShotPose a{{}, 170.0f, 0.0f, 50.0f};
    const ShotPose b{{}, -170.0f, 10.0f, 60.0f};
    CHECK(mixPose(a, b, 0.5f).yaw == doctest::Approx(180.0f));
    CHECK(mixPose(a, b, 0.5f).pitch == doctest::Approx(5.0f));
    CHECK(mixPose(a, b, 0.0f).yaw == doctest::Approx(170.0f));
}

TEST_CASE("The Wardens are out, and their name on the picture, before the den's scene fades") {
    const nu::Vec3 mouth{46, 0, -3.5f};
    const nu::Vec3 out{-1, 0, 0};
    CHECK(emergeTime(0, false) == 0.0f);
    CHECK(emergeTime(kDenLength, false) == kEmergeSeconds);
    CHECK(emergeTime(kDenLength, true) == doctest::Approx(kEmergeSeconds));
    CHECK(emergeSpot(kEmergeSeconds, 1.0f).z > 3.0f); // past the block that keeps Scoriath out
    CHECK(emergeSpot(0.0f, 1.0f).z < -4.0f);          // in the dark
    CHECK(emergeSpot(kEmergeSeconds, 1.0f).x == doctest::Approx(-emergeSpot(kEmergeSeconds, -1.0f).x));
    CHECK(denSceneFrame(0, mouth, out).own == 1.0f);
    CHECK(denSceneFrame(kDenLength, mouth, out).black == 1.0f);
    const auto frame = denSceneFrame(kDenLength - 1.0f, mouth, out);
    CHECK(frame.pose.eye.x < mouth.x - 5.0f);
    CHECK(frame.title == 1.0f);
}
