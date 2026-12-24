#include "camera_feel.hpp"

#include "nu/core/time.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>

namespace {

using namespace nine;
constexpr float kDt = nu::kFixedDt;

/// The most any part of the picture turned or opened from one tick to the next, and how far it ever went.
struct Motion {
    float step = 0.0f;
    float turn = 0.0f;
    float fov = 0.0f;
};

Motion follow(const ViewOffset& a, const ViewOffset& b, Motion m) {
    m.step = std::max({m.step, std::abs(b.pitch - a.pitch), std::abs(b.yaw - a.yaw), std::abs(b.roll - a.roll)});
    m.turn = std::max({m.turn, std::abs(b.pitch), std::abs(b.yaw), std::abs(b.roll)});
    m.fov = std::max(m.fov, std::abs(b.fov - a.fov));
    return m;
}

} // namespace

TEST_CASE("camera feel: an ultimate into a crowd at the Wardens stays readable") {
    const FeelTuning feel;
    CameraFeel cam;
    HitPacer pacer;
    Motion all;
    Motion firing; // after the eruption has died down
    ViewOffset last;
    int stopped = 0;
    float hitstop = 0.0f;
    for (int tick = 0; tick < 600; ++tick) {
        cam.hold();
        cam.step(kDt, tick < 30 ? -7.0f : std::max(0.0f, 13.0f - 0.3f * static_cast<float>(tick - 30)), feel);
        pacer.step(kDt);
        const ViewOffset now = cam.view(1.0f, feel);
        all = follow(last, now, all);
        if (tick > 120) {
            firing = follow(last, now, firing);
            stopped += hitstop > 0.0f ? 1 : 0;
        }
        last = now;
        hitstop = std::max(0.0f, hitstop - kDt);
        if (tick == 30) {
            cam.shake(1.0f);
        }
        if (tick > 30 && tick % 8 == 0) {
            for (int hits = 0; hits < 3; ++hits) { // three shots land in the same tick
                const HitWeight w = pacer.hit(false, feel);
                cam.kick(w.kick);
                hitstop = std::max(hitstop, w.hitstop);
            }
        }
        if (tick % 45 == 0) {
            cam.shake(feel.shakeSlam); // an axe
        }
        if (tick % 80 == 0) {
            cam.shake(feel.shakeSlam * 0.7f); // a reload
        }
    }
    CHECK(all.step < 1.2f);
    CHECK(all.fov < 2.5f);
    CHECK(all.turn < feel.shakeDegrees + 0.5f);
    CHECK(firing.step < 0.35f);
    CHECK(firing.turn < 0.9f);
    CHECK(static_cast<float>(stopped) / 480.0f < 0.16f); // the world hardly ever stands still
}

TEST_CASE("camera feel: everything settles back to nothing") {
    const FeelTuning feel;
    CameraFeel cam;
    for (int i = 0; i < 50; ++i) {
        cam.kick(feel.cameraKickHeavy);
        cam.shake(1.0f);
        cam.hold();
        cam.step(kDt, 13.0f, feel);
        CHECK(cam.view(1.0f, feel).fov <= 14.0f); // however much comes together
    }
    for (int i = 0; i < 180; ++i) {
        cam.hold();
        cam.step(kDt, 0.0f, feel);
    }
    const ViewOffset v = cam.view(1.0f, feel);
    CHECK(std::abs(v.pitch) < 0.001f);
    CHECK(v.yaw == 0.0f);
    CHECK(v.roll == 0.0f);
    CHECK(std::abs(v.fov) < 0.01f);
}

TEST_CASE("camera feel: a heavy blow still dips as deep as its number, over a few ticks") {
    const FeelTuning feel;
    CameraFeel cam;
    cam.kick(feel.cameraKickHeavy);
    float deepest = 0.0f;
    for (int i = 0; i < 20; ++i) {
        cam.hold();
        const float before = cam.view(1.0f, feel).pitch;
        cam.step(kDt, 0.0f, feel);
        CHECK(cam.view(0.0f, feel).pitch == doctest::Approx(before)); // no seam between ticks
        deepest = std::min(deepest, cam.view(1.0f, feel).pitch);
    }
    CHECK(deepest < -0.85f * feel.cameraKickHeavy);
    CHECK(deepest > -1.05f * feel.cameraKickHeavy);
}

TEST_CASE("hit pacer: ordinary fire lands in full, rapid fire softens, a pack of blows stops the world once") {
    const FeelTuning feel;
    HitPacer pacer;
    const auto wait = [&](float seconds) { pacer.step(seconds); };
    HitWeight w = pacer.hit(false, feel);
    CHECK(w.kick == feel.cameraKickLight);
    CHECK(w.hitstop == feel.hitstopLight);
    wait(0.32f); // his normal fire
    w = pacer.hit(false, feel);
    CHECK(w.kick == feel.cameraKickLight);
    CHECK(w.hitstop == feel.hitstopLight);
    wait(0.12f); // the ultimate's
    w = pacer.hit(false, feel);
    CHECK(w.kick < 0.5f * feel.cameraKickLight);
    CHECK(w.hitstop == 0.0f);
    w = pacer.hit(true, feel);
    CHECK(w.kick == feel.cameraKickHeavy);
    CHECK(w.hitstop == feel.hitstopHeavy);
    wait(0.05f); // the same dash meets the next one
    w = pacer.hit(true, feel);
    CHECK(w.kick < 0.5f * feel.cameraKickHeavy);
    CHECK(w.hitstop == 0.0f);
    wait(0.32f);
    w = pacer.hit(true, feel);
    CHECK(w.kick == feel.cameraKickHeavy);
    CHECK(w.hitstop == feel.hitstopHeavy);
}

TEST_CASE("camera rise: a stair is a glide") {
    CameraRise rise;
    rise.step(1.0f, kDt);
    CHECK(rise.lag() == 0.0f);
    float eye = 1.0f;
    float hop = 0.0f;
    for (int i = 0; i < 60; ++i) {
        const float height = i < 5 ? 1.0f : 1.32f; // one riser
        rise.hold();
        rise.step(height, kDt);
        hop = std::max(hop, std::abs(height + rise.lag() - eye));
        eye = height + rise.lag();
    }
    CHECK(hop < 0.08f);
    CHECK(eye == doctest::Approx(1.32f).epsilon(0.001));
    rise.step(5.0f, kDt); // put somewhere else
    CHECK(rise.lag() == 0.0f);
}

TEST_CASE("camera reach: a column seen coming is a pull, not a jump") {
    for (const float seenAt : {CameraReach::kLookAhead, 0.25f}) { // the second: he sets off right beside it
        CAPTURE(seenAt);
        CameraReach reach;
        float at = 6.0f;
        float step = 0.0f;
        for (int i = 60; i >= 0; --i) { // the column is behind him at i = 0
            const float t = static_cast<float>(i) * kDt;
            const float coming = t <= seenAt ? CameraReach::early(2.4f, 6.0f, t) : 1.0e6f;
            reach.step(i == 0 ? 2.4f : 1.0e6f, 6.0f, kDt, coming);
            const float now = std::min(6.0f, reach.reach());
            step = std::max(step, at - now);
            at = now;
        }
        CHECK(at == doctest::Approx(2.4f));
        CHECK(step < 0.45f);
    }
}

TEST_CASE("camera reach: in at once, out only when the way stays clear") {
    CameraReach reach;
    reach.step(1.0e6f, 6.0f, kDt);
    CHECK(reach.reach() > 6.0f);
    reach.step(2.0f, 6.0f, kDt);
    CHECK(reach.reach() == 2.0f);
    for (int column = 0; column < 4; ++column) { // columns going by, a gap of six ticks between them
        for (int i = 0; i < 6; ++i) {
            reach.step(1.0e6f, 6.0f, kDt);
            CHECK(reach.reach() == 2.0f);
        }
        reach.step(1.9f, 6.0f, kDt);
        reach.step(2.0f, 6.0f, kDt);
        CHECK(reach.reach() == doctest::Approx(1.9f));
        reach = CameraReach{};
        reach.step(2.0f, 6.0f, kDt);
    }
    float before = reach.reach();
    for (int i = 0; i < 180; ++i) {
        reach.step(1.0e6f, 6.0f, kDt);
        CHECK(reach.reach() >= before);
        before = reach.reach();
    }
    CHECK(reach.reach() > 6.0f);
}
