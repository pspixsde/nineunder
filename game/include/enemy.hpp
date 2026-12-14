#pragma once

// General enemy: one `Enemy` struct for every kind, and an `EnemyArchetype` table that says
// how each kind fights (stats, speeds, ranges, attack, sounds). The Imp is the first archetype;
// the Hellhound joins in v0.10 (PLAYTEST #7).

#include "sound_bank.hpp"

#include "nu/math/math.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace nine {

enum class EnemyType : uint8_t {
    Imp,
    Count
};

/// How an archetype attacks once its wind-up completes.
enum class EnemyAttack : uint8_t {
    RangedSpit ///< Lobbed ink spit at the player's chest.
};

enum class EnemyAiState {
    Roam,       ///< Wandering near home, not yet aware of him.
    Chase,      ///< Closing in along a path.
    Engage,     ///< In range: holding distance and attacking when it can.
    Reposition  ///< In range but blocked (no shot): walking to a spot that has one.
};

struct EnemyArchetype {
    const char* id = "imp";     ///< Key in tuning.json and logs.
    const char* name = "Imp";   ///< Shown to the player.
    EnemyAttack attack = EnemyAttack::RangedSpit;

    float maxHp = 360.0f;
    float bodyRadius = 0.55f;   ///< Hit volume and prop separation.
    float halfHeight = 0.9f;    ///< Hit volume is 2 * halfHeight tall from the feet.
    float aggroRadius = 16.0f;  ///< Default; a map object can override it.

    float roamSpeed = 1.7f;
    float chaseSpeed = 4.6f;
    float retreatSpeed = 2.1f;
    float desiredRange = 7.5f;
    float attackRange = 11.0f;
    float repositionDelay = 0.5f; ///< Ranged: seconds without a clear shot before it moves for one.

    float attackInterval = 1.35f;  ///< After the wind-up completes.
    float windupDuration = 0.45f;
    float windupFlashDuration = 0.45f;
    float firstAttackDelay = 0.6f; ///< Placed in the map.
    float risenAttackDelay = 1.2f; ///< Risen from the ink.
    float riseDuration = 0.7f;     ///< Climbing out of an ink pool (untouchable).

    float attackDamage = 40.0f;
    float projectileSpeed = 24.0f;
    float projectileGravity = 16.0f;
    float projectileRadius = 0.22f;

    Sfx windupSfx = Sfx::ImpWindup;
    Sfx attackSfx = Sfx::ImpSpit;
    Sfx deathSfx = Sfx::ImpDeath;
};

using EnemyArchetypes = std::array<EnemyArchetype, static_cast<size_t>(EnemyType::Count)>;

/// The built-in archetypes (the values `v0.7.1` shipped with).
[[nodiscard]] inline EnemyArchetypes defaultEnemyArchetypes() {
    EnemyArchetypes a{};
    a[static_cast<size_t>(EnemyType::Imp)] = EnemyArchetype{};
    return a;
}

struct Enemy {
    EnemyType type = EnemyType::Imp;
    nu::Vec3 position{18.0f, 0.0f, 14.0f};
    nu::Vec3 spawnPosition{18.0f, 0.0f, 14.0f};
    nu::Vec3 roamTarget{18.0f, 0.0f, 14.0f};
    float hp = 360.0f;
    float maxHp = 360.0f;
    float aggroRadius = 16.0f;
    bool alive = true;
    bool aggroed = false;
    float hitFlashTimer = 0.0f;
    float windupFlashTimer = 0.0f;
    float windupTimer = 0.0f;
    bool windingUp = false;
    float attackCooldown = 0.0f;
    float roamRetargetTimer = 0.0f;
    float scorchDpsAccum = 0.0f;
    float burnDpsAccum = 0.0f;
    EnemyAiState ai = EnemyAiState::Roam;
    float riseTimer = 0.0f; ///< > 0 while climbing out of an ink pool (inactive, untouchable)
    std::vector<float> burnStacks{};

    // Navigation (navigation.hpp): the path being walked and where it leads.
    std::vector<nu::Vec2> path{};
    size_t pathIndex = 0;
    nu::Vec2 pathGoal{};
    bool pathReached = false; ///< The path ends at the goal (false: only as close as it gets).
    float repathTimer = 0.0f;
    float yaw = 0.0f;         ///< Facing, radians about +Y (0 faces +Z).

    // Line of sight (ranged): can its shot reach him from here? Checked a few times a second.
    bool hasShot = false;
    float losTimer = 0.0f;
    float noShotTime = 0.0f;
    // Repositioning: a spot with a clear shot that it is walking to.
    bool hasVantage = false;
    nu::Vec2 vantage{};
    nu::Vec3 vantageFor{};    ///< His position when the spot was picked.
    float vantageRetry = 0.0f;
    float strafeTimer = 0.0f;
    float strafeSign = 0.0f;  ///< -1 / 0 / +1: sidestep while holding range.
};

} // namespace nine
