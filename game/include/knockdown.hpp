#pragma once

// The Warden's boot: Scoriath is caught as it comes, thrown off his feet, slides on his back, lies there and gets up
// again. The beats are KNOCK_* in chr_scoriath/molten/moves.py, in seconds from the blow. No GPU / window code:
// shared with nu_tests. GameApp's side is in game_wardens.cpp.

#include "nu/math/math.hpp"

#include <algorithm>

namespace nine {

inline constexpr float kKnockDown = 0.44f;  ///< His back strikes the ground...
inline constexpr float kKnockStill = 0.86f; ///< ...he has stopped sliding...
inline constexpr float kKnockRise = 1.08f;  ///< ...starts to get up...
inline constexpr float kKnockFree = 1.70f;  ///< ...and is himself again (the clip is fading out).
inline constexpr float kKnockMercy = 0.35f; ///< Seconds after it that nothing can hurt him yet.

struct Knockdown {
    nu::Vec3 dir{0.0f, 0.0f, 1.0f};
    float metres = 0.0f;
    float time = -1.0f; ///< Seconds since the blow; < 0: none.
    nu::Vec3 from{0.0f};

    [[nodiscard]] bool active() const { return time >= 0.0f; }
};

/// Metres per second, `time` after the blow: a flat, fast flight, then the stone brakes him, then nothing.
[[nodiscard]] inline float knockSpeed(const Knockdown& k) {
    constexpr float kFlight = 0.74f; // of the way
    if (k.time < 0.0f || k.time >= kKnockStill) {
        return 0.0f;
    }
    if (k.time < kKnockDown) {
        return k.metres * kFlight / kKnockDown;
    }
    constexpr float kSlide = kKnockStill - kKnockDown;
    return k.metres * (1.0f - kFlight) * 2.0f / kSlide * (1.0f - (k.time - kKnockDown) / kSlide);
}

/// 0..1: how far he lies along the ground, whatever its slope.
[[nodiscard]] inline float knockLying(float time) {
    return glm::smoothstep(kKnockDown - 0.12f, kKnockDown, time) * (1.0f - glm::smoothstep(kKnockRise + 0.05f, kKnockFree - 0.15f, time));
}

} // namespace nine
