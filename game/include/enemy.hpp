#pragma once

// General enemy: one `Enemy` struct for every kind, and an `EnemyArchetype` table that says
// how each kind fights (stats, speeds, ranges, attack, sounds): the Imp spits from range, the
// Hellhound (PLAYTEST #7) runs you down and lunges, the Scavenger Brute minds his own business until he is provoked,
// then walks up and brings a coffin down. Swarmers fly at him out of a nest (swarm.hpp).

#include "map_data.hpp"
#include "navigation.hpp"
#include "scavenger.hpp"
#include "sound_bank.hpp"
#include "swarm.hpp"
#include "velmora.hpp"
#include "walking_sludge.hpp"

#include "nu/math/math.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace nine {

enum class EnemyType : uint8_t {
    Imp,
    Hellhound,
    Brute,
    Warden,
    Swarmer, ///< swarm.hpp
    Nest,    ///< It stands still; what comes out of it does not.
    Sludge, ///< Arena II (walking_sludge.hpp).
    Velmora, ///< Its ruler (velmora.hpp): she never leaves the wall.
    Count
};

/// How an archetype attacks once its wind-up completes.
enum class EnemyAttack : uint8_t {
    RangedSpit, ///< Lobbed ink spit at the player's chest.
    MeleeLunge, ///< A short leap along a locked direction; bites once if he is in reach.
    WardenAxe,  ///< Alternates an overhead chop and a sweep. A lone Warden swings back.
    MeleeSlam,  ///< A step along a locked direction and one blow where it ends, on all in its reach.
    AirDive,    ///< Swarmer: hangs back in the air, then flies at him and bites.
    None,       ///< The nest, and Velmora: they have rules of their own.
    Tentacle    ///< The walking sludge: from a ceiling far off, on the ground close by.
};

enum class EnemyAiState {
    Roam,       ///< Wandering near home, not yet aware of him.
    Chase,      ///< Closing in along a path.
    Engage,     ///< In range: holding distance and attacking when it can.
    Reposition, ///< In range but blocked (no shot): walking to a spot that has one.
    Lunge,      ///< Melee: mid-leap, or the slam on its way down.
    Recover     ///< Melee: after a lunge or slam, standing still (the punish window).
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
    float risenAttackDelay = 1.2f; ///< Come with a wave.
    float riseDuration = 0.7f;     ///< Imp: unfolding out of a husk (untouchable).
    float roamRadius = 6.0f;       ///< How far from home it wanders.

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
    // MeleeSlam: lungeDistance, lungeDuration and lungeRecover are its step, its fall and its recovery.
    float slamReach = 2.7f;      ///< Metres from its feet to the far end of what it swings.
    float slamRadius = 0.9f;     ///< Half the width of the blow.
    float slamStand = 2.3f;      ///< MeleeSlam: metres he keeps between his feet and Scoriath's when he strikes.
    float knockback = 1.0f;      ///< Part of a shove that moves it.
    float dropHeight = 6.0f;     ///< Highest ledge it jumps down from while it hunts him; 0: it keeps to the ramps.
    float turnRate = 0.0f;       ///< Degrees per second it can turn; it runs where it faces. 0: turns freely.
    // The Scavenger Brute (scavenger.hpp).
    bool neutral = false;        ///< Hunts him only once he has hurt it or broken something near it.
    float propHearing = 15.0f;   ///< Metres it hears a prop break from.
    float shieldRange = 6.0f;    ///< Shot at from here on out, he comes on behind his coffin...
    float shieldDrop = 4.5f;     ///< ...and takes it down this near, to strike with it...
    float shieldSeconds = 2.5f;  ///< ...or so long after the last shot that hit him.
    float shieldDamage = 0.25f;  ///< Part of a shot that gets through.
    float shieldSpeed = 3.0f;    ///< m/s behind it.

    // WardenAxe: the chop uses attackRange, attackDamage, windupDuration, slamReach and slamRadius.
    float sweepRange = 7.6f;  ///< He starts a sweep from here: the lunge carries him the rest.
    float sweepWindup = 0.55f;
    float sweepDamage = 105.0f;
    float sweepReach = 5.3f;
    float sweepLunge = 6.5f;  ///< Metres he throws himself forward at most.
    float kickRange = 2.9f;   ///< Closer than this he kicks, without a wind-up, and it always lands.
    float kickDamage = 30.0f;
    float kickShove = 7.5f;   ///< Metres Scoriath is thrown (knockdown.hpp).
    float kickInterval = 4.0f;
    float ringRadius = 5.4f;  ///< Where the one that is not pressing him circles.
    float strikeGap = 0.45f;  ///< Seconds between the blows of the two.
    // The chain snare (snare.hpp).
    float snareNear = 10.0f;  ///< Closer than this he does not throw it...
    float snareFar = 24.0f;   ///< ...nor farther.
    float snareSpeed = 21.0f;
    float snareRadius = 0.6f; ///< It catches whoever is this close to its middle.
    float snareDamage = 25.0f;
    float snareInterval = 9.0f; ///< Between two of his; his brother waits half of it.
    // His lantern.
    float guardRange = 9.0f;  ///< Farther off than this he raises it...
    float guardFar = 14.0f;   ///< ...but from beyond this he comes at a run first.
    float guardChance = 0.08f; ///< Per second, that he does so closer in.
    float guardSpeed = 1.4f;
    float guardSeconds = 5.0f;
    float guardAlone = 2.8f;  ///< So long his brother keeps off, out of the line of fire.
    float guardInterval = 8.0f;
    float lanternReach = 7.0f; ///< Shots at him bend towards it from here on.
    int lanternCharges = 9;
    float flameDamage = 30.0f;
    float flameSpeed = 15.5f;
    float flameTurn = 155.0f; ///< Degrees per second a flame can bend after him.
    float flameHunt = 0.75f;  ///< Seconds it goes after him; then it flies on straight.
    // The survivor.
    float enrageSpeed = 1.2f;
    float enrageWindup = 0.78f; ///< Of his wind-ups...
    float enrageRest = 0.55f;   ///< ...and of his recoveries and rests.
    float enrageHeal = 0.5f;    ///< His brother's fire brings him back up to this share of his HP.
    float enrageRefill = 1.6f;  ///< Seconds until the lantern has bred another flame.

    // Tentacle: attackRange, attackDamage and windupDuration are those of its strike from afar; its sweep has sweepWindup,
    // sweepDamage and sweepReach.
    float strikeReach = 17.0f;  ///< Metres the tentacle stretches to...
    float strikeRadius = 0.85f; ///< ...and how near its middle he has to be.
    float fleeShare = 0.3f;     ///< Part of its HP that makes it crawl off...
    float fleeSpeed = 4.8f;
    float fleeSeconds = 1.9f;
    float dropShare = 0.45f;     ///< Part of its HP at which it throws itself down.
    float dropRange = 9.0f;     ///< It crawls this near before it does.
    float dropPush = 4.0f;      ///< m/s it pushes itself off with.
    float dropRadius = 2.4f;
    float dropDamage = 125.0f;
    float lashRange = 4.3f;     ///< On the ground: metres its tentacle beats down at.
    float lashRadius = 0.8f;
    float lashDamage = 95.0f;
    float lashWindup = 0.68f;
    float clawRange = 2.3f;     ///< Closer than this it uses its claws.
    float clawDamage = 48.0f;
    float clawWindup = 0.38f;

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
    h.risenAttackDelay = 0.4f;
    h.attackDamage = 84.0f;
    h.xp = 15; // 6 fireballs
    h.turnRate = 280.0f;
    h.windupSfx = Sfx::HellhoundGrowl;
    h.attackSfx = Sfx::HellhoundLunge;
    h.deathSfx = Sfx::HellhoundDeath;

    // Slow, and hard to stop: 12 fireballs. He can walk away from it, but not trade blows with it:
    // the coffin takes 22.6 % of his HP.
    EnemyArchetype& b = a[static_cast<size_t>(EnemyType::Brute)];
    b.id = "brute";
    b.name = "Scavenger Brute";
    b.model = "models/character/chr_brute.glb";
    b.attack = EnemyAttack::MeleeSlam;
    b.maxHp = 400.0f;
    b.bodyRadius = 0.96f;
    b.halfHeight = 1.5f;
    b.aggroRadius = 22.0f;
    b.roamSpeed = 1.3f;
    b.chaseSpeed = 3.6f;
    b.attackRange = 2.5f;
    b.attackInterval = 1.0f;
    b.windupDuration = 1.2f;
    b.windupFlashDuration = 1.2f;
    b.firstAttackDelay = 0.8f;
    b.risenAttackDelay = 0.4f;
    b.roamRadius = 13.0f;
    b.attackDamage = 140.0f;
    b.xp = 30; // 12 fireballs
    b.lungeDistance = 1.2f;
    b.lungeDuration = 0.2f;
    b.lungeRecover = 1.2f;
    b.slamReach = 3.1f;
    b.knockback = 0.4f;
    b.turnRate = 150.0f;
    b.neutral = true;
    b.windupSfx = Sfx::BruteWindup;
    b.attackSfx = Sfx::BruteSwing;
    b.deathSfx = Sfx::BruteDeath;
    EnemyArchetype& w = a[static_cast<size_t>(EnemyType::Warden)];
    w.id = "warden";
    w.name = "Unbound Warden";
    w.model = "models/character/chr_warden.glb";
    w.attack = EnemyAttack::WardenAxe;
    w.maxHp = 1632.0f;
    w.bodyRadius = 1.25f;
    w.halfHeight = 2.0f;
    w.chaseSpeed = 6.4f;
    w.attackRange = 4.2f;
    w.attackInterval = 0.85f;
    w.windupDuration = 1.35f;
    w.firstAttackDelay = 1.2f;
    w.attackDamage = 190.0f;
    w.xp = 190; // 48 fireballs, and the boss: the two of them pay a Pure Nox
    w.slamReach = 4.4f;
    w.slamRadius = 1.0f;
    w.knockback = 0.15f;
    w.turnRate = 160.0f;
    w.windupSfx = Sfx::BruteWindup;
    w.attackSfx = Sfx::BruteSwing;
    w.deathSfx = Sfx::BruteDeath;
    w.dropHeight = 0.0f; // made to guard what he stands on

    // One fireball each, if it hits. A bite is little; it is their number.
    EnemyArchetype& s = a[static_cast<size_t>(EnemyType::Swarmer)];
    s.id = "swarmer";
    s.name = "Swarmer";
    s.model = "models/character/chr_swarmer.glb";
    s.attack = EnemyAttack::AirDive;
    s.maxHp = 30.0f;
    s.bodyRadius = 0.42f; // more than there is of it: it does not hold still
    s.halfHeight = 0.36f;
    s.aggroRadius = 40.0f;
    s.chaseSpeed = 8.5f; // faster than he runs
    s.attackRange = 5.5f;
    s.attackInterval = 3.6f;
    s.windupDuration = 0.4f;
    s.windupFlashDuration = 0.4f;
    s.attackDamage = 20.0f;
    s.xp = 2;
    s.biteRadius = 0.62f;
    s.dropHeight = 0.0f; // it flies: it goes round
    s.windupSfx = Sfx::SwarmerRear;
    s.attackSfx = Sfx::SwarmerDart;
    s.deathSfx = Sfx::SwarmerDeath;

    EnemyArchetype& n = a[static_cast<size_t>(EnemyType::Nest)];
    n.id = "nest";
    n.name = "Nest";
    n.model = "models/character/chr_nest.glb";
    n.attack = EnemyAttack::None;
    n.maxHp = 540.0f;
    n.bodyRadius = 1.15f;
    n.halfHeight = 1.55f;
    n.aggroRadius = 13.0f;
    n.xp = 40; // 16 fireballs
    n.knockback = 0.0f;
    n.dropHeight = 0.0f;
    n.windupSfx = Sfx::NestWake;
    n.attackSfx = Sfx::NestWake;
    n.deathSfx = Sfx::NestHit; // it bursts a moment later (burstNest)

    // No tank, but tougher than the small ones: 9 fireballs. Its strike from a ceiling costs him 11.3 % of his HP, its fall 20.2 %.
    EnemyArchetype& g = a[static_cast<size_t>(EnemyType::Sludge)];
    g.id = "sludge";
    g.name = "Walking Sludge";
    g.model = "models/character/chr_sludge.glb";
    g.attack = EnemyAttack::Tentacle;
    g.maxHp = 300.0f;
    g.bodyRadius = 1.0f;
    g.halfHeight = 0.95f;
    g.aggroRadius = 24.0f;
    g.roamSpeed = 1.3f;
    g.chaseSpeed = 3.4f;
    g.attackRange = 13.0f;
    g.attackInterval = 1.5f;
    g.windupDuration = 0.75f;
    g.firstAttackDelay = 0.9f;
    g.risenAttackDelay = 0.9f;
    g.roamRadius = 5.0f;
    g.attackDamage = 70.0f;
    g.xp = 22; // 9 fireballs
    g.windupFlashDuration = 0.75f;
    g.sweepWindup = 0.58f;
    g.sweepDamage = 80.0f;
    g.sweepReach = 3.5f;
    g.knockback = 0.35f;
    g.turnRate = 170.0f;
    g.dropHeight = 0.0f; // where it wants to go it crawls
    g.windupSfx = Sfx::SludgeWindup;
    g.attackSfx = Sfx::SludgeStrike;
    g.deathSfx = Sfx::SludgeDeath;

    // 15 m of her, for some three minutes (BALANCE.md, Velmora).
    EnemyArchetype& v = a[static_cast<size_t>(EnemyType::Velmora)];
    v.id = "velmora";
    v.name = "Velmora";
    v.model = "models/character/chr_velmora.glb";
    v.attack = EnemyAttack::None;
    v.maxHp = 5200.0f;
    v.bodyRadius = 9.5f; // out from the wall: what bursts nearer to her than this reaches her
    v.halfHeight = 7.5f;
    v.aggroRadius = 27.0f;
    v.attackInterval = 0.45f;
    v.attackDamage = 150.0f;
    v.xp = 420;
    v.knockback = 0.0f;
    v.dropHeight = 0.0f;
    v.windupSfx = Sfx::BruteWindup;
    v.attackSfx = Sfx::BruteSwing;
    v.deathSfx = Sfx::NestBurst;
    return a;
}

/// The enemy an isEnemyKind() map object places.
[[nodiscard]] constexpr EnemyType enemyTypeOf(MapObjectKind kind) {
    return kind == MapObjectKind::Hellhound ? EnemyType::Hellhound
           : kind == MapObjectKind::Brute   ? EnemyType::Brute
                                            : EnemyType::Imp;
}

enum class AxeBlow { Chop, Sweep, Backhand, Kick };
/// Release: he holds it up and the fire in it flies.
enum class LanternMove { Down, Raise, Guard, Lower, Release };

struct WardenState {
    bool mirrored = false;
    bool enraged = false;
    bool sweepNext = false;
    AxeBlow blow = AxeBlow::Chop;
    float roarLeft = 0.0f;
    float lunge = 0.0f;           ///< Metres this blow carries him.
    float kickCooldown = 0.0f;
    int slash = 0;                ///< AbilityFx id of the air this swing cuts; 0: none yet.
    float blocked = 0.0f;         ///< Seconds stone has stood between him and his mark.
    float hesitated = 0.0f;       ///< Seconds he has wanted to chop what stays out of its reach.
    float emergeTime = -1.0f;     ///< Seconds into the clip that brings him out of the den; < 0: he is out.
    float snareTime = -1.0f;      ///< Seconds into the throw of the chain snare; < 0: none.
    float snareCooldown = 4.0f;
    float apart = 0.0f;           ///< Seconds Scoriath has kept out of reach.
    bool pressing = false;        ///< At his throat; the other twin works round behind him.
    LanternMove lantern = LanternMove::Down;
    float lanternTime = 0.0f;     ///< Seconds into it.
    float lanternCooldown = 0.0f;
    bool spill = false;           ///< Raised to let the fire go, not to catch more.
    int charge = 0;               ///< Flames in the lantern.
    int toLoose = 0;              ///< Of this release: all of them...
    int loosed = 0;               ///< ...and those that are out.
    float refill = 0.0f;
    float glow = 0.0f;            ///< Of the glass: eased to its charge, flaring as it swallows a shot.
};

inline constexpr float kGrudgeSeconds = 7.0f;

/// A jump down off a ledge: it steps up to the edge, falls, lands (LeapTiming in enemy_clips.hpp).
struct EnemyLeap {
    ShotArc arc{};
    float time = -1.0f; ///< Seconds since it came to the edge, until it touches the ground; < 0: none.
    float land = 0.0f;  ///< Seconds until it has its feet under it again.

    [[nodiscard]] bool active() const { return time >= 0.0f; }
};

struct Enemy {
    WardenState warden{};
    EnemyType type = EnemyType::Imp;
    nu::Vec3 position{18.0f, 0.0f, 14.0f};
    nu::Vec3 spawnPosition{18.0f, 0.0f, 14.0f};
    nu::Vec3 roamTarget{18.0f, 0.0f, 14.0f};
    float hp = 130.0f;
    float maxHp = 130.0f;
    float aggroRadius = 16.0f;
    int place = -1;         ///< The place it belongs to (MapPlace), -1 in a map without any.
    float grudge = 0.0f;    ///< Seconds it still hunts him wherever he is: he hurt it.
    bool returning = false; ///< It has lost him and walks back to where it came from.
    bool alive = true;
    bool aggroed = false;
    bool hunter = false; ///< Sent after him, out of the den or a husk: never neutral, whatever its kind.
    float deathTime = 0.0f; ///< Elapsed since death. Negative for enemies removed by dev commands.
    float staggerTimer = 0.0f;
    float staggerDuration = 0.0f;
    float spitTimer = 0.0f; ///< Recoil only. Does not delay the next attack.
    float hitFlashTimer = 0.0f;
    float halted = 0.0f;    ///< Seconds it still stands outside of time (the Stopped Count).
    float owed = 0.0f;      ///< What he did to it meanwhile; it lands when time goes on.
    float windupFlashTimer = 0.0f;
    float windupTimer = 0.0f;
    bool windingUp = false;
    float attackCooldown = 0.0f;
    float roamRetargetTimer = 0.0f;
    float scorchDpsAccum = 0.0f;
    float burnDpsAccum = 0.0f;
    EnemyAiState ai = EnemyAiState::Roam;
    float riseTimer = 0.0f; ///< > 0 while it is still coming out of a husk, a crevice or the den (inactive, untouchable).
    nu::Vec3 wayOut{0.0f};  ///< Its velocity meanwhile; zero: it unfolds where it is.
    float finisherTime = -1.0f; ///< >= 0: into the `finished` clip, in Scoriath's grip and after (finisher.hpp).
    std::vector<float> burnStacks{};

    // Navigation (navigation.hpp): the path being walked and where it leads.
    std::vector<nu::Vec2> path{};
    std::vector<uint8_t> leaps{}; ///< Per point of the path: 1 where it jumps down to it (NavPath::leaps).
    size_t pathIndex = 0;
    EnemyLeap leap{};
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
    bool squeezed = false; ///< It plugs a passage: he may squeeze past until they are apart again.

    // Melee: which side it comes at him from, and the lunge in progress.
    float flankAngle = 0.0f;  ///< Radians off the straight line while it is still far.
    nu::Vec3 lungeDir{0.0f, 0.0f, 1.0f};
    float lungeTimer = 0.0f;
    float recoverTimer = 0.0f;
    bool lungeHit = false;
    // The Scavenger Brute.
    Scavenging scavenging{};
    CoffinShield shield{};
    SludgeState sludge{};
    // What has a turnRate has weight: it gathers speed, slows into a bend and slides out of a stop.
    float pace = 0.0f;        ///< Metres per second along its facing now.
    float yawRate = 0.0f;     ///< Radians per second it turns now (+ to its left).
    float lookYaw = 0.0f;     ///< Where its head turns to, radians off its facing. Presentation only.

    SwarmerState swarm{};
    NestState nest{};
    QueenState queen{};

    /// It is in the air and moves by its own rules: nothing on the ground is in its way, nor is it in anyone's.
    [[nodiscard]] bool flies() const { return type == EnemyType::Swarmer; }
    /// In his grip: it does nothing, and nothing but him moves or hurts it.
    [[nodiscard]] bool held() const { return alive && finisherTime >= 0.0f; }
};

} // namespace nine
