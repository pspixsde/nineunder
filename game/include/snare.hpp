#pragma once

// The Wardens' chain snare: three chains on a ring, each with an iron ball at its end. One of them leaves his axe in
// the ground, whirls the snare over his head and throws it at Scoriath when he stays out of reach. Caught in it, he
// stands bound until he bursts the chains. The beats of the throw are SNARE_* in chr_warden/moves.py, those of the
// bonds BOUND_* in chr_scoriath/molten/moves.py. No GPU / window code: shared with nu_tests. GameApp's side is in
// game_snare.cpp.

#include "enemy.hpp"

#include "nu/math/math.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace nine {

// The throw, in seconds into the `snare` clip.
inline constexpr float kSnarePlant = 0.34f; ///< His axe is stuck in the stone, on its own...
inline constexpr float kSnareDraw = 0.52f;  ///< ...the chain comes off his hip...
inline constexpr float kSnareWhirl = 0.78f; ///< ...runs round over his head...
inline constexpr float kSnareLoose = 1.52f; ///< ...and flies.
inline constexpr float kSnareTake = 2.06f;  ///< He has the axe in his fist again.
inline constexpr float kSnareSeconds = 2.65f;

inline constexpr float kSnareGravity = 9.0f;
inline constexpr float kSnareTurn = 0.44f;   ///< Radians it may leave him to either side of where he faces.
inline constexpr float kSnareApart = 0.8f;   ///< Seconds he lets him stay out of reach before he thinks of it.
inline constexpr float kSnareGrace = 0.4f;   ///< Free again, for so long nothing of theirs lands on him.

// How it is made, in metres. Must match assets/source/env/kit_snare.py.
inline constexpr int kSnareArms = 3;
inline constexpr int kSnareArmLinks = 7;
inline constexpr float kSnareLink = 0.15f; ///< From one link to the next.
inline constexpr float kSnareBall = 0.17f; ///< Radius.

/// How often it has gone round over his head: slowly first, at the end as fast as it is to fly.
[[nodiscard]] inline float snareTurns(float time) {
    const float u = std::clamp((time - kSnareDraw) / (kSnareLoose - kSnareDraw), 0.0f, 1.0f);
    return 2.6f * (0.3f * u + 0.7f * u * u);
}

// The bonds, in seconds since they closed.
inline constexpr float kBoundWrapped = 0.20f; ///< The chains have run round him and lie tight.
inline constexpr std::array<float, 2> kBoundStrains{0.52f, 0.92f}; ///< He throws himself against them...
inline constexpr float kBoundBurst = 1.34f;   ///< ...and they burst.
inline constexpr float kBoundFree = 1.62f;    ///< He is himself again (the clip is fading out).

/// 0..1: how much of his heat the `k`th link about him has taken up.
[[nodiscard]] inline float linkHeat(size_t k) {
    return 0.62f + 0.38f * std::sin(2.4f * static_cast<float>(k));
}

struct Bonds {
    float time = -1.0f;                   ///< Seconds since they closed; < 0: none.
    nu::Vec3 front{0.0f, 0.0f, 1.0f};     ///< Where he faced then: they hold him to it.
    nu::Vec3 from{0.0f, 0.0f, 1.0f};      ///< The way it flew.

    [[nodiscard]] bool active() const { return time >= 0.0f; }
    /// They are on him, not in pieces.
    [[nodiscard]] bool tight() const { return active() && time < kBoundBurst; }
};

/// The velocity that brings a snare from `hand` to someone at `target` who keeps on at `walk`, no faster than
/// `fastest`. It does not follow him: from here on it is his to get out of the way of. `front`: he throws no farther
/// than kSnareTurn to either side of it.
[[nodiscard]] inline nu::Vec3 throwSnare(const nu::Vec3& hand, const nu::Vec3& target, nu::Vec3 walk, float fastest, const nu::Vec3& front, float speed) {
    walk.y = 0.0f;
    if (const float pace = glm::length(walk); pace > fastest) {
        walk *= fastest / pace;
    }
    const nu::Vec3 to{target.x - hand.x, 0.0f, target.z - hand.z};
    // |to + walk * t| = speed * t
    const float a = speed * speed - glm::dot(walk, walk);
    const float b = glm::dot(to, walk);
    const float c = glm::dot(to, to);
    const float t = std::max(0.05f, a > 1.0f ? (b + std::sqrt(b * b + a * c)) / a : std::sqrt(c) / speed);
    const nu::Vec3 meet = to + walk * t;
    const float facing = std::atan2(front.x, front.z);
    const float off = std::remainder(std::atan2(meet.x, meet.z) - facing, 6.2831853f);
    const float yaw = facing + std::clamp(off, -kSnareTurn, kSnareTurn);
    return {speed * std::sin(yaw), (target.y - hand.y) / t + 0.5f * kSnareGravity * t, speed * std::cos(yaw)};
}

/// Seconds until he has to himself what a snare takes from him: 0 when nothing holds him and nothing flies.
[[nodiscard]] inline float snaredFor(const Bonds& bonds, bool flying) {
    return bonds.active() ? std::max(0.0f, kBoundFree - bonds.time) : flying ? kBoundFree : 0.0f;
}

/// May a blow that lands in `contact` seconds start? Never on someone who stands bound: only once he has had
/// kSnareGrace to get away. While the brother still whirls the snare (`looseIn` seconds; < 0: he does not), it has to
/// land before the throw.
[[nodiscard]] inline bool mayStrikeSnared(float contact, float heldFor, float looseIn) {
    if (looseIn >= 0.0f && contact > looseIn) {
        return false;
    }
    return heldFor <= 0.0f || contact >= heldFor + kSnareGrace;
}

/// Seconds until his snare flies; negative when he is not about to throw one.
[[nodiscard]] inline float snareLooseIn(const WardenState& w) {
    return w.snareTime >= 0.0f && w.snareTime < kSnareLoose ? kSnareLoose - w.snareTime : -1.0f;
}

/// Ends the throw, wherever he is in it.
inline void dropSnare(WardenState& w) {
    w.snareTime = -1.0f;
}

} // namespace nine
