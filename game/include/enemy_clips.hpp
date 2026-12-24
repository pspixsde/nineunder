#pragma once

#include "enemy.hpp"

#include <span>
#include <string_view>

namespace nine {

// Lip socket in the Imp's bind pose, in glTF coordinates.
inline constexpr nu::Vec4 kImpLip{0.0f, 1.555f, 0.160f, 1.0f};
inline constexpr float kSpitRecoil = 0.4f;

// Hit half-heights at the scale the two heavy rigs were authored in.
[[nodiscard]] inline float enemyModelScale(const EnemyArchetype& arch) {
    if (arch.attack == EnemyAttack::MeleeSlam) {
        return arch.halfHeight / 1.25f;
    }
    return arch.attack == EnemyAttack::WardenAxe ? arch.halfHeight / 1.5f : 1.0f;
}

/// How each kind jumps down off a ledge. Its `leap` clip leaves the ground at `gather` and holds its last pose
/// until it lands; `land` is played over the seconds given here (chr_*/moves.py).
struct LeapTiming {
    float gather = 0.12f; ///< Seconds on the edge.
    float hop = 2.2f;     ///< m/s upwards as it goes.
    float land = 0.36f;
    float carry = 0.55f;  ///< Of its chase speed: how fast it goes on through the air...
    float clear = 1.6f;   ///< ...and the metres it gets away from where it stood at least, if there is room.
};
inline constexpr float kLeapSeconds = 0.8f; ///< Of the clip.

[[nodiscard]] constexpr LeapTiming leapTiming(EnemyType type) {
    return type == EnemyType::Hellhound ? LeapTiming{0.10f, 2.6f, 0.30f, 0.80f, 1.8f}
           : type == EnemyType::Brute   ? LeapTiming{0.34f, 1.2f, 0.85f, 0.45f, 2.7f}
                                        : LeapTiming{};
}

struct EnemyClipPhase {
    std::string_view name;
    float phase = 0.0f; ///< Normalised simulation time for one-shots.
    float rate = 1.0f;  ///< Signed playback rate for loops.
    bool loop = false;
};

[[nodiscard]] EnemyClipPhase enemyClipPhase(const Enemy& enemy, const EnemyArchetype& arch,
                                            float speed, bool retreat, float deathDuration, float sideSpeed = 0.0f);
[[nodiscard]] float corpseSinkPhase(float elapsed, float fall, float hold, float sink);
[[nodiscard]] bool anyEnemyAlive(std::span<const Enemy> enemies);

} // namespace nine
