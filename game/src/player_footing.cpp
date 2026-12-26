#include "player_footing.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

constexpr float kLedge = 0.45f;       // m: less than this is a step, not a fall
constexpr float kAirDelay = 0.03f;    // s
constexpr float kSoftLanding = 2.5f;  // m/s
constexpr float kHardLanding = 10.5f; // m/s: about 3 m down
constexpr float kShore = 0.35f;       // m from the edge of a pool to where it has him fully
constexpr float kSinkInk = 0.32f;     // m: the moment he stands in it
constexpr float kSinkMore = 0.22f;    // m: as it draws him down
constexpr float kDrySeconds = 3.5f;
constexpr float kSlope = 0.85f;       // rise over run: steeper than any ramp or stair (he walks a stair as a ramp); more is a step
constexpr float kStepMost = 0.6f;     // m: more than that was no step
constexpr float kStepRate = 15.0f;    // 1/s
constexpr float kStepLag = 0.35f;     // m

float smooth(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float toward(float now, float want, float rate, float dt) {
    return now + (want - now) * (1.0f - std::exp(-rate * dt));
}

} // namespace

void PlayerFooting::step(float dt, const FootingInput& in, const PlayerTuning& tuning) {
    landed_ = 0.0f;
    brokeFree_ = false;
    stagger_ = std::max(0.0f, stagger_ - dt / std::max(tuning.landSlowSeconds, 0.01f));

    if (in.onGround) {
        if (airborne_) {
            landed_ = std::clamp(0.35f + 0.65f * (fallSpeed_ - kSoftLanding) / (kHardLanding - kSoftLanding), 0.35f, 1.0f);
            stagger_ = std::max(stagger_, landed_);
        }
        airborne_ = false;
        airTime_ = fallSpeed_ = 0.0f;
    } else {
        airTime_ += dt;
        fallSpeed_ = std::max(fallSpeed_, -in.verticalSpeed);
        airborne_ = airborne_ || (airTime_ > kAirDelay && in.clearance > kLedge);
    }

    const bool inside = in.inkEdge > 0.0f && !airborne_ && !in.held;
    if (in.dashing && ink_ > 0.35f && inside) { // the one way out of it that is quick
        brokeFree_ = sunk_ > 0.0f;
        sunk_ = 0.0f;
    }
    ink_ = toward(ink_, inside && !in.dashing ? smooth(in.inkEdge / kShore) : 0.0f, in.dashing || in.held ? 20.0f : 13.0f, dt);
    if (ink_ > 0.5f && inside && !in.dashing) {
        // Standing still it takes him quicker: every step wins a little of it back.
        sunk_ = std::min(1.0f, sunk_ + dt * (in.moving ? 0.6f : 1.4f) / std::max(tuning.inkSinkSeconds, 0.1f));
        wet_ = 1.0f;
    } else if (!inside) {
        sunk_ = std::max(0.0f, sunk_ - dt * 4.0f);
        wet_ = std::max(0.0f, wet_ - dt / kDrySeconds);
    }
}

void StepEase::step(float dt, float rose, float moved, bool onGround) {
    const float slope = kSlope * moved;
    if (onGround && std::abs(rose) > slope && std::abs(rose) < kStepMost) {
        lag_ = std::clamp(lag_ - std::copysign(std::abs(rose) - slope, rose), -kStepLag, kStepLag);
    }
    lag_ = toward(lag_, 0.0f, kStepRate, dt);
}

float PlayerFooting::sink() const {
    return ink_ * (kSinkInk + kSinkMore * smooth(sunk_));
}

float PlayerFooting::speed(const PlayerTuning& tuning) const {
    const float ink = tuning.inkPoolSlow + (tuning.inkSunkSlow - tuning.inkPoolSlow) * sunk_;
    return (1.0f + (ink - 1.0f) * ink_) * (1.0f - tuning.landSlow * stagger_);
}

} // namespace nine
