#pragma once

// What is under Scoriath's feet, tick by tick: ground, nothing, or ink that has hold of him. Pure state, no drawing
// (tested in test_footing.cpp). The clips: player_animator.cpp; the ink round his legs: ink_fx.cpp.

#include "tuning.hpp"

namespace nine {

struct FootingInput {
    bool onGround = true;
    float verticalSpeed = 0.0f; ///< m/s, up.
    float clearance = 0.0f;     ///< Metres from his soles down to the ground.
    float inkEdge = 0.0f;       ///< Metres to the nearest shore of the pool he stands in; 0 = not in one.
    bool moving = false;
    bool dashing = false;
    bool held = false; ///< Something else owns his body (the finisher): the ink lets go.
};

class PlayerFooting {
public:
    void reset() { *this = PlayerFooting{}; }
    void step(float dt, const FootingInput& in, const PlayerTuning& tuning);

    [[nodiscard]] bool airborne() const { return airborne_; }
    /// 0..1: how hard he came down this very tick; 0 if he did not.
    [[nodiscard]] float landed() const { return landed_; }
    /// 0..1: how far the ink has his legs at all (eased in from the shore).
    [[nodiscard]] float inInk() const { return ink_; }
    /// 0..1: how much further it has drawn him down since he stepped in.
    [[nodiscard]] float sunk() const { return sunk_; }
    /// He tore himself out with a dash this very tick.
    [[nodiscard]] bool brokeFree() const { return brokeFree_; }
    /// 1 = legs dripping with it, 0 = dry.
    [[nodiscard]] float wet() const { return wet_; }
    /// Metres his model stands below the ground.
    [[nodiscard]] float sink() const;
    /// Move speed multiplier from all of it.
    [[nodiscard]] float speed(const PlayerTuning& tuning) const;

private:
    bool airborne_ = false;
    float airTime_ = 0.0f;
    float fallSpeed_ = 0.0f; ///< Fastest of this fall, m/s.
    float landed_ = 0.0f;
    float stagger_ = 0.0f; ///< Left of a landing, 0..1.
    float ink_ = 0.0f;
    float sunk_ = 0.0f;
    float wet_ = 0.0f;
    bool brokeFree_ = false;
};

/// A step up or down is taken in one tick. This is how far what is drawn of him still lags behind it (m, + above his
/// feet), so that he rises onto it instead of popping up. Slopes are left alone: his feet would sink into them.
class StepEase {
public:
    void reset() { lag_ = 0.0f; }
    /// He `rose` so far in this tick while he `moved` so far across.
    void step(float dt, float rose, float moved, bool onGround);
    [[nodiscard]] float lag() const { return lag_; }

private:
    float lag_ = 0.0f;
};

} // namespace nine
