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
