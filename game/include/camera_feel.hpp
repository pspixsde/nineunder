#pragma once

// How blows reach the picture: shake, the dip of a hit or a step, the view opening up, and the third-person
// camera's own ease over stairs and past walls. None of it ever turns the aim. Everything ramps, and nothing
// adds up without end, so a long ultimate in a crowd stays readable. No GPU / window code: shared with nu_tests.

#include "tuning.hpp"

namespace nine {

/// Degrees added to one drawn frame.
struct ViewOffset {
    float pitch = 0.0f;
    float yaw = 0.0f;
    float roll = 0.0f;
    float fov = 0.0f;
};

class CameraFeel {
public:
    void reset() { *this = CameraFeel{}; }
    /// `strength` 0..1. A weaker shake under a stronger one is lost: they do not add up.
    void shake(float strength);
    /// Dips the view by `degrees` at its deepest, then lets it back. Dips do not add up either.
    void kick(float degrees);
    /// Start of a tick: what the picture eases from (view()).
    void hold();
    /// `widen`: how far the view should open (closes in below 0), degrees.
    void step(float dt, float widen, const FeelTuning& feel);
    /// `alpha`: how far the drawn frame is between hold() and the last step().
    [[nodiscard]] ViewOffset view(float alpha, const FeelTuning& feel) const;
    [[nodiscard]] float widen() const { return now_.widen; }

private:
    struct State {
        float level = 0.0f; ///< Shake as drawn: follows `shake_`.
        float dip = 0.0f;   ///< Kick as drawn: follows `kick_`.
        float widen = 0.0f;
    };
    State now_{};
    State held_{};
    float shake_ = 0.0f;
    float kick_ = 0.0f;
    float time_ = 0.0f; ///< Of the current shake.
};

/// What one hit does to the world and the picture.
struct HitWeight {
    float hitstop = 0.0f; ///< Seconds.
    float kick = 0.0f;    ///< Degrees.
};

/// Gives each hit its weight. A heavy blow always lands in full; light ones that come faster than
/// `feel.hitGap` (the ultimate) soften, and do not stop the world again.
class HitPacer {
public:
    void step(float dt);
    [[nodiscard]] HitWeight hit(bool heavy, const FeelTuning& feel);

private:
    float sinceHit_ = 1.0e3f;
    float sinceStop_ = 1.0e3f;
    float sinceHeavy_ = 1.0e3f;
};

/// Metres the camera still hangs behind his height, so that a stair is a glide and not a hop.
class CameraRise {
public:
    void hold() { held_ = lag_; }
    void step(float height, float dt);
    [[nodiscard]] float lag() const { return lag_; }
    [[nodiscard]] float lag(float alpha) const { return held_ + (lag_ - held_) * alpha; }

private:
    float lag_ = 0.0f;
    float held_ = 0.0f;
    float height_ = 0.0f;
    bool known_ = false;
};

/// How far back the camera may sit. Never through a wall: it starts in before one gets in the way, and jumps
/// only if nothing announced it. Out again only when the way has stayed clear for a moment, so a row of
/// columns does not pump it.
class CameraReach {
public:
    static constexpr float kLookAhead = 0.35f; ///< Seconds.
    /// What `free` metres in `seconds` from now allow already: he grows evenly in the picture on the way in.
    [[nodiscard]] static float early(float free, float wanted, float seconds);
    void hold() { held_ = reach_; }
    /// `free`: metres clear behind the pivot, at least `wanted` if nothing is in the way. `coming`: the
    /// least of early() over the way ahead; it pulls, where `free` holds.
    void step(float free, float wanted, float dt, float coming = 1.0e6f);
    [[nodiscard]] float reach() const { return reach_; }
    [[nodiscard]] float held() const { return held_; }

private:
    float reach_ = 1.0e6f;
    float held_ = 1.0e6f;
    float wait_ = 0.0f;
};

} // namespace nine
