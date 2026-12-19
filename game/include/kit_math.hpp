#pragma once

// Geometry and arithmetic behind Scoriath's kit (PLAYTEST #13, #16a, #24): steering the
// sprint-dash, the lava wave's sweep, and hits-to-kill for the stat model.
// No GPU / window code: shared with nu_tests.

#include "nu/math/math.hpp"

namespace nine {

/// One entry per accepted Q. Advance before processing new input at 60 Hz.
struct WaveWindup {
    nu::Vec3 dir;
    bool burns;
    int ticks = 9;

    [[nodiscard]] bool advance() { return ticks > 0 && --ticks == 0; }
};

inline constexpr float kReloadImpact = 22.0f / 40.0f; // recoil key in rig_and_export.py

[[nodiscard]] constexpr bool crossedReloadImpact(float before, float after) {
    return before < kReloadImpact && after >= kReloadImpact;
}

/// Turns the flat (x, z) direction `from` toward `to` by at most `maxRadians`. Both are taken
/// flat and normalised; the result is flat and unit length. A zero `to` keeps `from`.
[[nodiscard]] nu::Vec3 rotateToward(const nu::Vec3& from, const nu::Vec3& to, float maxRadians);

/// Half-width of the lava wave when its front is `t` (0..1) of the way along its range.
[[nodiscard]] float waveHalfWidth(float t, float startWidth, float endWidth);

/// Does a wave starting at `origin` along the flat unit `dir` reach a body of `radius` at
/// `point` while its front moves from `front0` to `front1` metres? The body is reached when the
/// front passes its near edge and it lies within `halfWidth` (plus its radius) of the centre line.
/// Height is not checked here.
[[nodiscard]] bool waveSweepHits(const nu::Vec3& origin, const nu::Vec3& dir, float front0, float front1,
                                 float halfWidth, const nu::Vec3& point, float radius);

/// Hits of `damage` needed to bring `hp` to zero (0 if damage <= 0).
[[nodiscard]] int hitsToKill(float hp, float damage);

} // namespace nine
