#include "cutscene.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

/// 0 at `from`, 1 at `to`, eased at both ends.
float ramp(float from, float to, float t) {
    const float x = std::clamp((t - from) / (to - from), 0.0f, 1.0f);
    return x * x * x * (x * (x * 6.0f - 15.0f) + 10.0f);
}

/// 1 around a cut at `at`: into black before it, out of it after.
float blackAround(float at, float t) {
    return t < at ? std::clamp(1.0f - (at - t) / kSceneFade, 0.0f, 1.0f) : std::clamp(1.0f - (t - at) / (kSceneFade * 1.4f), 0.0f, 1.0f);
}

constexpr float kStopFrom = 14.0f; // he slows ...
constexpr float kStopAt = 15.8f;   // ... and stands

} // namespace

ShotPose lookFrom(const nu::Vec3& eye, const nu::Vec3& target, float fov) {
    const nu::Vec3 dir = glm::normalize(target - eye);
    return {eye, glm::degrees(std::atan2(dir.z, dir.x)), glm::degrees(std::asin(std::clamp(dir.y, -1.0f, 1.0f))), fov};
}

ShotPose mixPose(const ShotPose& a, const ShotPose& b, float t) {
    ShotPose out;
    out.eye = glm::mix(a.eye, b.eye, t);
    out.yaw = a.yaw + std::remainder(b.yaw - a.yaw, 360.0f) * t;
    out.pitch = glm::mix(a.pitch, b.pitch, t);
    out.fov = glm::mix(a.fov, b.fov, t);
    return out;
}

float bridgeDown(float t) {
    const float u = std::clamp((t - kBridgeLetsGo) / (kBridgeLandsAt - kBridgeLetsGo), 0.0f, 1.0f);
    const float after = std::clamp((t - kBridgeLandsAt) / 0.45f, 0.0f, 1.0f);
    return u * u * (0.35f + 0.65f * u * u) - 0.022f * std::sin(after * 3.14159265f); // it tips slowly, then drops
}

CutsceneFrame bridgeSceneFrame(float t, const nu::Vec3& hinge, const nu::Vec3& across) {
    CutsceneFrame f;
    f.own = t < kSceneFade ? 1.0f : 0.0f;
    f.bars = 1.0f - f.own;
    f.black = std::max(blackAround(kSceneFade, t), ramp(kBridgeLength - kSceneFade, kBridgeLength, t));
    const nu::Vec3 up{0.0f, 1.0f, 0.0f};
    const nu::Vec3 side = glm::cross(across, up);
    const float in = std::clamp(t / kBridgeLength, 0.0f, 1.0f); // from between the braziers, up at it, then over it
    const float down = ramp(kBridgeLetsGo + 0.5f, kBridgeLandsAt + 0.3f, t);
    const nu::Vec3 eye = hinge - across * (15.5f - 2.5f * in) - side * 2.6f + up * (1.5f + 0.9f * down);
    f.pose = lookFrom(eye, hinge + glm::mix(up * 8.2f, across * 12.0f + up * 1.6f, down), glm::mix(62.0f, 50.0f, down));
    f.title = std::min(ramp(kBridgeLandsAt + 0.25f, kBridgeLandsAt + 1.0f, t), 1.0f);
    f.titleY = 0.70f;
    return f;
}

float emergeTime(float t, bool second) {
    return std::clamp(t - kSceneFade - (second ? kTwinBehind : 0.0f), 0.0f, kEmergeSeconds);
}

CutsceneFrame denSceneFrame(float t, const nu::Vec3& mouth, const nu::Vec3& facing) {
    CutsceneFrame f;
    f.own = t < kSceneFade ? 1.0f : 0.0f;
    f.bars = 1.0f - f.own;
    f.black = std::max(blackAround(kSceneFade, t), ramp(kDenLength - kSceneFade, kDenLength, t));
    const nu::Vec3 side{facing.z, 0.0f, -facing.x};
    const nu::Vec3 up{0.0f, 1.0f, 0.0f};
    const float free = kSceneFade + kEmergeBreaks[1];
    const float in = ramp(kSceneFade, kSceneFade + kEmergeHook, t); // low, and closer, until they have hold of the chains
    const float back = ramp(free - 0.1f, free + 3.2f, t);           // then out of their way
    const nu::Vec3 eye = mouth + facing * (10.6f - 2.0f * in + 4.6f * back) + side * (1.5f - 0.7f * in - 1.6f * back) + up * (1.15f + 0.35f * back);
    f.pose = lookFrom(eye, mouth + up * (2.5f + 0.45f * in - 0.75f * back) + facing * (2.0f * back), glm::mix(46.0f, 43.0f, in));
    f.title = ramp(free + 0.5f, free + 1.3f, t);
    f.titleY = 0.76f;
    return f;
}

float gateSceneLength(float gateOpenSeconds) {
    return kGateMoves + gateOpenSeconds + 1.3f;
}

CutsceneFrame gateSceneFrame(float t, const nu::Vec3& gate, float gateOpenSeconds) {
    const float end = gateSceneLength(gateOpenSeconds);
    CutsceneFrame f;
    f.own = t < kSceneFade ? 1.0f : 0.0f;
    f.bars = f.own > 0.0f ? 0.0f : 1.0f;
    f.black = std::max(blackAround(kSceneFade, t), std::clamp(1.0f - (end - t) / kSceneFade, 0.0f, 1.0f));
    f.titleY = 0.75f; // the line under it lies on the dark ground before the gate
    f.title = ramp(0.9f, 1.5f, t);
    const float s = std::clamp((t - kSceneFade) / (end - kSceneFade), 0.0f, 1.0f); // a slow, even push in
    f.pose = lookFrom(gate + glm::mix(nu::Vec3{-2.6f, 1.25f, 14.5f}, nu::Vec3{-1.5f, 1.75f, 11.0f}, s), gate + nu::Vec3{0.25f, 3.3f, 0.0f}, 48.0f);
    return f;
}

float valeWalkSpeed(float t, float cameAt) {
    return glm::mix(cameAt, kValeWalkSpeed, ramp(0.0f, 0.7f, t)) * (1.0f - ramp(kStopFrom, kStopAt, t));
}

float valeWalkLength() {
    return kValeWalkSpeed * (kStopFrom + kStopAt) * 0.5f; // the ramp is symmetric
}

float valeSceneLeft(float t) {
    if (t < kValeTruthCut) {
        return 1.0f - 0.14f * ramp(kValeFrontCut + 0.8f, kValeTruthCut + 0.8f, t); // the colour goes out of the grass
    }
    const float x = std::clamp((t - kValeTruthCut) / 6.6f, 0.0f, 1.0f);
    return 0.84f * (1.0f - x * (0.75f + 0.25f * x));
}

CutsceneFrame valeSceneFrame(float t, const nu::Vec3& feet, const nu::Vec3& frontFeet, bool swing) {
    CutsceneFrame f;
    const nu::Vec3 him{feet.x * 0.6f, 0.0f, feet.z};
    f.bars = ramp(0.0f, 0.9f, t) * (1.0f - ramp(kValeLength - 1.3f, kValeLength - 0.1f, t));
    if (t < kValeFrontCut) { // behind him, through the gate and out
        const float s = ramp(0.0f, kValeFrontCut + 1.5f, t);
        const nu::Vec3 eye = him + glm::mix(nu::Vec3{0.0f, 1.9f, 5.4f}, nu::Vec3{0.9f, 1.7f, 7.4f}, s);
        f.pose = lookFrom(eye, him + nu::Vec3{0.0f, 2.35f, -9.0f}, 52.0f);
        f.titleY = 0.17f; // in the open sky
        f.title = std::min(ramp(1.8f, 2.8f, t), 1.0f - ramp(kValeFrontCut - 1.1f, kValeFrontCut - 0.2f, t));
        if (swing) {
            f.own = 1.0f - ramp(0.0f, 1.5f, t);
        } else {
            f.own = t < kSceneFade ? 1.0f : 0.0f;
            f.black = blackAround(kSceneFade, t);
        }
    } else if (t < kValeTruthCut) { // he comes toward us; the first of it goes behind his back
        const float s = (t - kValeFrontCut) / (kValeTruthCut - kValeFrontCut);
        const nu::Vec3 eye = frontFeet + glm::mix(nu::Vec3{2.3f, 0.75f, -10.2f}, nu::Vec3{1.8f, 0.95f, -9.6f}, s);
        f.pose = lookFrom(eye, glm::mix(feet, frontFeet, 0.35f) + nu::Vec3{0.0f, 1.65f, 0.0f}, 44.0f);
    } else { // wide, from behind: the path was there all along, and where it goes
        const float s = ramp(kValeTruthCut - 2.0f, kValeLength, t);
        const nu::Vec3 eye = him + glm::mix(nu::Vec3{-1.2f, 2.4f, 9.0f}, nu::Vec3{-0.4f, 2.9f, 7.6f}, s);
        f.pose = lookFrom(eye, him + glm::mix(nu::Vec3{0.0f, 2.4f, -8.0f}, nu::Vec3{0.0f, 3.2f, -12.0f}, s), 54.0f);
        f.own = ramp(kValeLength - 1.8f, kValeLength, t);
    }
    return f;
}

} // namespace nine
