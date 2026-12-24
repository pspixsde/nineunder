#include "camera_feel.hpp"

#include "nu/core/time.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

constexpr float kShakeRise = 35.0f; // 1/s: full strength within four ticks or so
constexpr float kDipRise = 30.0f;
constexpr float kDipFall = 12.0f;
constexpr float kDipPeak = 0.604f;       // how much of a kick is ever seen, at those two rates and 60 Hz
constexpr float kShakeWiden = 3.5f;      // degrees the ground jumps at him at full strength
constexpr float kWidenPerSecond = 90.0f; // the eruption opens the view fast, but over several frames
constexpr float kFovMin = -7.0f;
constexpr float kFovMax = 14.0f;
constexpr float kSoftest = 0.25f; // what is left of a hit on top of another
constexpr float kRiseRate = 13.0f;
constexpr float kRiseMax = 0.35f;  // metres
constexpr float kRiseJump = 0.6f;  // more than a step in one tick: he was placed there
constexpr float kReachWait = 0.2f; // seconds
constexpr float kReachOut = 5.0f;
constexpr float kReachIn = 4.5f; // 1/s, at most, for what is only coming

float follow(float rate, float dt) {
    return 1.0f - std::exp(-rate * dt);
}

} // namespace

void CameraFeel::shake(float strength) {
    shake_ = std::max(shake_, std::clamp(strength, 0.0f, 1.0f));
}

void CameraFeel::kick(float degrees) {
    kick_ = std::max(kick_, degrees / kDipPeak);
}

void CameraFeel::hold() {
    held_ = now_;
}

void CameraFeel::step(float dt, float widen, const FeelTuning& feel) {
    shake_ = std::max(0.0f, shake_ - feel.shakeFade * dt);
    now_.level = shake_ > now_.level ? now_.level + (shake_ - now_.level) * follow(kShakeRise, dt) : shake_;
    time_ = now_.level > 0.0f ? time_ + dt : 0.0f;

    now_.dip += (kick_ - now_.dip) * follow(kDipRise, dt);
    kick_ *= std::exp(-kDipFall * dt);

    const float rate = std::abs(widen) > std::abs(now_.widen) ? 14.0f : 6.0f;
    const float most = kWidenPerSecond * dt;
    now_.widen += std::clamp((widen - now_.widen) * std::min(1.0f, dt * rate), -most, most);
}

ViewOffset CameraFeel::view(float alpha, const FeelTuning& feel) const {
    const auto mix = [alpha](float a, float b) { return a + (b - a) * alpha; };
    const float level = mix(held_.level, now_.level);
    const float punch = level * level;
    const float t = std::max(0.0f, time_ - (1.0f - alpha) * nu::kFixedDt);
    // Slow enough to read as weight: 4 to 7 swings a second.
    const auto wave = [t](float a, float b, float phase) {
        return 0.62f * std::sin(t * a + phase) + 0.38f * std::sin(t * b + phase * 2.3f);
    };
    const float amount = punch * feel.shakeDegrees;
    ViewOffset v;
    v.pitch = amount * wave(27.0f, 43.0f, 0.4f) - mix(held_.dip, now_.dip);
    v.yaw = amount * 0.7f * wave(24.0f, 41.0f, 2.1f);
    v.roll = amount * 0.8f * wave(21.0f, 37.0f, 4.2f);
    v.fov = std::clamp(mix(held_.widen, now_.widen) + kShakeWiden * punch, kFovMin, kFovMax);
    return v;
}

void HitPacer::step(float dt) {
    sinceHit_ += dt;
    sinceStop_ += dt;
    sinceHeavy_ += dt;
}

HitWeight HitPacer::hit(bool heavy, const FeelTuning& feel) {
    HitWeight w;
    const float gap = std::max(feel.hitGap, 1.0e-3f);
    if (heavy && sinceHeavy_ >= gap) {
        w = {feel.hitstopHeavy, feel.cameraKickHeavy};
        sinceStop_ = sinceHeavy_ = 0.0f;
    } else if (heavy) { // one dash through a pack is one blow, not five
        w.kick = feel.cameraKickHeavy * std::clamp(sinceHeavy_ / gap, kSoftest, 1.0f);
    } else {
        w.kick = feel.cameraKickLight * std::clamp(sinceHit_ / gap, kSoftest, 1.0f);
        if (sinceStop_ >= gap) {
            w.hitstop = feel.hitstopLight;
            sinceStop_ = 0.0f;
        }
    }
    sinceHit_ = 0.0f;
    return w;
}

void CameraRise::step(float height, float dt) {
    const float rose = known_ ? height - height_ : 0.0f;
    height_ = height;
    known_ = true;
    if (std::abs(rose) > kRiseJump) {
        lag_ = held_ = 0.0f;
        return;
    }
    lag_ = std::clamp((lag_ - rose) * (1.0f - follow(kRiseRate, dt)), -kRiseMax, kRiseMax);
}

float CameraReach::early(float free, float wanted, float seconds) {
    return free >= wanted ? free : free * std::pow(wanted / free, seconds / kLookAhead);
}

void CameraReach::step(float free, float wanted, float dt, float coming) {
    if (coming < wanted) {
        free = std::min(free, std::max(coming, std::min(reach_, wanted) * std::exp(-kReachIn * dt)));
    }
    if (free < reach_ && free < wanted) {
        reach_ = free;
        wait_ = kReachWait;
        return;
    }
    if (reach_ >= wanted) {
        reach_ = 1.0e6f; // nothing holds it
        return;
    }
    if (wait_ > 0.0f) {
        wait_ -= dt;
        return;
    }
    reach_ += (std::min(free, wanted) - reach_) * std::min(1.0f, dt * kReachOut);
    if (free >= wanted && reach_ >= wanted - 0.01f) {
        reach_ = 1.0e6f;
    }
}

} // namespace nine
