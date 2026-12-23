#pragma once

// General enemy: one `Enemy` struct for every kind, and an `EnemyArchetype` table that says
// how each kind fights (stats, speeds, ranges, attack, sounds): the Imp spits from range, the
// Hellhound (PLAYTEST #7) runs you down and lunges.

#include "sound_bank.hpp"

#include "nu/math/math.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace nine {

enum class EnemyType : uint8_t {
    Imp,
    Hellhound,
    Count
};

/// How an archetype attacks once its wind-up completes.
enum class EnemyAttack : uint8_t {
    RangedSpit, ///< Lobbed ink spit at the player's chest.
    MeleeLunge  ///< A short leap along a locked direction; bites once if he is in reach.
};

enum class EnemyAiState {
    Roam,       ///< Wandering near home, not yet aware of him.
    Chase,      ///< Closing in along a path.
    Engage,     ///< In range: holding distance and attacking when it can.
    Reposition, ///< In range but blocked (no shot): walking to a spot that has one.
    Lunge,      ///< Melee: mid-leap.
    Recover     ///< Melee: landing after a lunge, standing still (the punish window).
};

struct EnemyArchetype {
    const char* id = "imp";     ///< Key in tuning.json and logs.
    const char* name = "Imp";   ///< Shown to the player.
    const char* model = "models/character/chr_imp.glb";
    EnemyAttack attack = EnemyAttack::RangedSpit;

    float maxHp = 130.0f;       ///< Fodder: 4 fireballs (BALANCE.md stat model).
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

    float attackDamage = 46.0f; ///< Spit: 7.4 % of his HP, 14 to kill him.
    int xp = 10;                ///< Given on death: 2.5 per fireball it takes (BALANCE.md -> Progression).
    // RangedSpit
    float projectileSpeed = 32.0f;
    float projectileGravity = 16.0f;
    float projectileRadius = 0.16f;
    // MeleeLunge
    float lungeDistance = 5.0f;  ///< Metres covered by the leap.
    float lungeDuration = 0.28f;
    float lungeRecover = 0.7f;   ///< Standing still after landing.
    float biteRadius = 1.0f;     ///< Reach of the jaws from the head.
    float turnRate = 0.0f;       ///< Degrees per second it can turn; it runs where it faces. 0: turns freely.

    Sfx windupSfx = Sfx::ImpWindup;
    Sfx attackSfx = Sfx::ImpSpit;
    Sfx deathSfx = Sfx::ImpDeath;
};

using EnemyArchetypes = std::array<EnemyArchetype, static_cast<size_t>(EnemyType::Count)>;

/// The built-in archetypes (the values tuning.json ships with).
[[nodiscard]] inline EnemyArchetypes defaultEnemyArchetypes() {
    EnemyArchetypes a{};
    a[static_cast<size_t>(EnemyType::Imp)] = EnemyArchetype{};

    // Fast melee hunter with a long reach of awareness (PLAYTEST #7, Q6). Hunter tier in the
    // stat model (BALANCE.md, v0.11 #24): 6 fireballs; a bite is 13.5 % of his HP.
    EnemyArchetype& h = a[static_cast<size_t>(EnemyType::Hellhound)];
    h.id = "hellhound";
    h.name = "Hellhound";
    h.model = "models/character/chr_hellhound.glb";
    h.attack = EnemyAttack::MeleeLunge;
    h.maxHp = 200.0f;
    h.bodyRadius = 0.6f;
    h.halfHeight = 0.6f; // shoulder ~1.1 m
    h.aggroRadius = 26.0f;
    h.roamSpeed = 2.6f;
    h.chaseSpeed = 6.4f; // Scoriath runs 7: he can outrun it, not stand and shoot
    h.attackRange = 4.0f; // starts the wind-up
    h.attackInterval = 1.4f;
    h.windupDuration = 0.55f;
    h.windupFlashDuration = 0.55f;
    h.firstAttackDelay = 0.8f;
    h.risenAttackDelay = 1.0f;
    h.riseDuration = 0.7f;
    h.attackDamage = 84.0f;
    h.xp = 15; // 6 fireballs
    h.turnRate = 280.0f;
    h.windupSfx = Sfx::HellhoundGrowl;
    h.attackSfx = Sfx::HellhoundLunge;
    h.deathSfx = Sfx::HellhoundDeath;
    return a;
}

struct Enemy {
    EnemyType type = EnemyType::Imp;
    nu::Vec3 position{18.0f, 0.0f, 14.0f};
    nu::Vec3 spawnPosition{18.0f, 0.0f, 14.0f};
    nu::Vec3 roamTarget{18.0f, 0.0f, 14.0f};
    float hp = 130.0f;
    float maxHp = 130.0f;
    float aggroRadius = 16.0f;
    bool alive = true;
    bool aggroed = false;
    float deathTime = 0.0f; ///< Elapsed since death. Negative for enemies removed by dev commands.
    float staggerTimer = 0.0f;
    float staggerDuration = 0.0f;
    float spitTimer = 0.0f; ///< Recoil only. Does not delay the next attack.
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
    float finisherTime = -1.0f; ///< >= 0: into the `finished` clip, in Scoriath's grip and after (finisher.hpp).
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
    // Melee: which side it comes at him from, and the lunge in progress.
    float flankAngle = 0.0f;  ///< Radians off the straight line while it is still far.
    nu::Vec3 lungeDir{0.0f, 0.0f, 1.0f};
    float lungeTimer = 0.0f;
    float recoverTimer = 0.0f;
    bool lungeHit = false;
    // What has a turnRate has weight: it gathers speed, slows into a bend and slides out of a stop.
    float pace = 0.0f;        ///< Metres per second along its facing now.
    float yawRate = 0.0f;     ///< Radians per second it turns now (+ to its left).
    float lookYaw = 0.0f;     ///< Where its head turns to, radians off its facing. Presentation only.

    /// In his grip: it does nothing, and nothing but him moves or hurts it.
    [[nodiscard]] bool held() const { return alive && finisherTime >= 0.0f; }
};

} // namespace nine
