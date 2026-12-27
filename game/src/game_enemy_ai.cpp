// Enemy decisions and movement: roam, chase along nav paths, keep range, spread out (PLAYTEST #5b).
#include "game_app.hpp"

#include "enemy_clips.hpp"
#include "game_constants.hpp"
#include "game_math.hpp"
#include "surface.hpp"

#include "nu/core/log.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <optional>

namespace nine {
namespace {

constexpr int kPathBudgetPerTick = 3;   ///< A* searches per fixed step (60 Hz).
constexpr float kRepathMin = 0.35f;     ///< Seconds a path is kept before it may be refreshed.
constexpr float kRepathMax = 0.6f;
constexpr float kGoalMoveRepath = 1.5f; ///< Refresh at once when the goal moved this far.
constexpr float kWaypointReach = 0.3f;
constexpr float kSeparationMargin = 0.7f; ///< Enemies start to push apart this far beyond touching.
constexpr float kSeparationWeight = 1.2f;
constexpr float kTurnRate = 10.0f;        ///< Facing catch-up, 1/s.

// Ranged enemies (PLAYTEST #5b).
constexpr int kArcSegments = 6;
constexpr float kLosInterval = 0.2f;       ///< Seconds between "do I have a shot?" checks.
constexpr int kVantageBudgetPerTick = 2;
constexpr int kVantageTries = 6;           ///< Clear-shot candidates checked for a path.
constexpr float kHighGroundBonus = 2.5f;   ///< Metres of walk a spot level with him or higher is worth.
constexpr float kCrowdRadius = 3.5f;
constexpr float kCrowdWeight = 2.5f;
constexpr float kVantageStale = 4.0f;      ///< Re-pick when he has moved this far.
constexpr float kVantageRepick = 1.0f;     ///< Earliest re-pick after a spot was found.
constexpr float kVantageRetry = 0.6f;      ///< ... and after none was.
constexpr float kStrafeFraction = 0.55f;   ///< Sidestep speed, of the retreat speed.

// Melee enemies (PLAYTEST #7).
constexpr float kFlankRange = 6.0f;        ///< Farther than this, it runs at a point beside him.
constexpr float kFlankOffset = 3.0f;
constexpr float kLungeLockFraction = 0.3f; ///< The wind-up's last 30 %: the direction is locked.
constexpr float kLungeMaxRise = 1.0f;      ///< Lunges only at him on about its own level.
constexpr float kCoffinLength = 1.7f;      ///< What he swings, for the dust it beats up (chr_brute/coffin.py).
constexpr float kCoffinHalfWidth = 0.32f;
constexpr float kLungeSpring = 1.24f;      ///< The leap starts this much faster than it is on average...
constexpr float kLungeLand = 0.28f;        ///< ...and lands this fast; the rest it slides out.
constexpr float kSwingSide = -0.17f;       ///< Cosine: a slam catches who leans on the Brute as far round as his shoulder.
constexpr float kLungeFacing = 0.3f;       ///< Cosine: it turns to him before it winds up.

// Bodies with weight (archetype turnRate).
constexpr float kGather = 16.0f;           ///< m/s^2, speeding up...
constexpr float kBrake = 28.0f;            ///< ...and digging the claws in.
constexpr float kTurnEase = 9.0f;          ///< 1/s: a turn runs out over the last few degrees.
constexpr float kTurnGather = 0.10f;       ///< Seconds to swing the body up to its full turn rate.
constexpr float kBendSpeed = 0.28f;        ///< Of its speed, left while what it wants lies behind it.
constexpr float kSideSlip = 0.30f;         ///< Radians it can step off its facing.
constexpr float kLookReach = 1.0f;         ///< Radians the head turns off the body.
constexpr float kLookAround = 1.3f;        ///< Radians per second of its swing from side to side while he looks for something.

// Jumping down off a ledge.
constexpr float kGravityY = -18.0f;        ///< As the player falls (physics_world.cpp).
constexpr float kLeapFar = 3.4f;           ///< Metres to the landing: farther, it is no longer at the edge.
constexpr float kLeapFacing = 0.8f;        ///< Cosine: it turns that way before it goes.

[[nodiscard]] nu::Vec2 xz(const nu::Vec3& p) {
    return {p.x, p.z};
}

[[nodiscard]] float wrapAngle(float a) {
    return std::remainder(a, 6.2831853f);
}

[[nodiscard]] nu::Vec3 heading(float yaw) {
    return {std::sin(yaw), 0.0f, std::cos(yaw)};
}

/// Part of the leap behind it at `u` (0..1) of its time: quick off the ground, slowing as it lands.
[[nodiscard]] float lungeCovered(float u) {
    return kLungeSpring * u - (kLungeSpring - 1.0f) * u * u * u * u;
}
static_assert(kLungeSpring - 4.0f * (kLungeSpring - 1.0f) - kLungeLand < 1.0e-4f);

} // namespace

void GameApp::steerTo(Enemy& enemy, const nu::Vec3& goal) {
    const nu::Vec2 to = xz(goal);
    const bool fresh = enemy.repathTimer > 0.0f && glm::length(to - enemy.pathGoal) < kGoalMoveRepath &&
                       enemy.pathIndex < enemy.path.size();
    if (fresh) {
        return;
    }
    const nu::Vec2 from = xz(enemy.position);
    // In the open a straight line is enough, and costs no search.
    if (!nav_.valid() || walkableLine(nav_, from, to)) {
        enemy.path.assign(1, to);
        enemy.leaps.clear();
        enemy.pathReached = true;
    } else if (aiPathBudget_ > 0) {
        --aiPathBudget_;
        NavPath p = pathfinder_.find(nav_, from, to, archetype(enemy).dropHeight);
        enemy.path = std::move(p.points);
        enemy.leaps = std::move(p.leaps);
        enemy.pathReached = p.reached;
    } else if (enemy.pathIndex < enemy.path.size()) {
        return; // out of budget: keep walking the old path, try again next tick
    } else {
        enemy.path.clear();
        enemy.pathReached = false;
        return;
    }
    enemy.pathIndex = 0;
    enemy.pathGoal = to;
    enemy.repathTimer = std::uniform_real_distribution<float>(kRepathMin, kRepathMax)(rng_);
}

nu::Vec3 GameApp::separationPush(const Enemy& enemy) const {
    nu::Vec3 push{0.0f};
    const float radius = archetype(enemy).bodyRadius;
    for (const Enemy& other : enemies_) {
        if (&other == &enemy || !other.alive || other.riseTimer > 0.0f || other.flies() ||
            std::abs(other.position.y - enemy.position.y) > 1.5f) {
            continue;
        }
        const float minDist = radius + archetype(other).bodyRadius + kSeparationMargin;
        const nu::Vec3 d{enemy.position.x - other.position.x, 0.0f, enemy.position.z - other.position.z};
        const float dist = glm::length(d);
        if (dist >= minDist) {
            continue;
        }
        const nu::Vec3 away = dist > 1.0e-3f ? d / dist : nu::Vec3{std::cos(enemy.yaw), 0.0f, std::sin(enemy.yaw)};
        push += away * (1.0f - dist / minDist);
    }
    return push;
}

void GameApp::faceToward(Enemy& enemy, const nu::Vec3& dir, float dt) {
    if (dir.x * dir.x + dir.z * dir.z < 1.0e-6f) {
        return;
    }
    const float target = std::atan2(dir.x, dir.z);
    float delta = target - enemy.yaw;
    while (delta > 3.14159265f) {
        delta -= 6.2831853f;
    }
    while (delta < -3.14159265f) {
        delta += 6.2831853f;
    }
    enemy.yaw += delta * std::min(1.0f, dt * kTurnRate);
}

void GameApp::stride(Enemy& enemy, const nu::Vec3& dir, float speed, float dt, float turn) {
    const float most = glm::radians(archetype(enemy).turnRate) * turn;
    const bool aimed = dir.x * dir.x + dir.z * dir.z > 1.0e-6f;
    const float off = aimed ? wrapAngle(std::atan2(dir.x, dir.z) - enemy.yaw) : 0.0f;
    const float want = std::clamp(off * kTurnEase, -most, most);
    const float swing = most / kTurnGather * dt;
    enemy.yawRate += std::clamp(want - enemy.yawRate, -swing, swing);
    enemy.yaw += enemy.yawRate * dt;

    const float left = aimed ? wrapAngle(std::atan2(dir.x, dir.z) - enemy.yaw) : 0.0f;
    speed *= glm::mix(1.0f, kBendSpeed, glm::smoothstep(0.5f, 1.9f, std::abs(left)));
    enemy.pace += std::clamp(speed - enemy.pace, -kBrake * dt, kGather * dt);
    if (enemy.pace > 1.0e-3f) {
        moveEnemy(enemy, heading(enemy.yaw + std::clamp(left, -kSideSlip, kSideSlip)) * (enemy.pace * dt));
    }
}

bool GameApp::followPath(Enemy& enemy, float speed, float dt) {
    while (enemy.pathIndex < enemy.path.size()) {
        const nu::Vec2 wp = enemy.path[enemy.pathIndex];
        const bool last = enemy.pathIndex + 1 == enemy.path.size();
        const float reach = last ? kWaypointReach : kWaypointReach + speed * dt;
        if (glm::length(wp - xz(enemy.position)) > reach) {
            break;
        }
        ++enemy.pathIndex;
    }
    if (enemy.pathIndex >= enemy.path.size()) {
        return false;
    }
    const nu::Vec2 wp = enemy.path[enemy.pathIndex];
    if (enemy.pathIndex < enemy.leaps.size() && enemy.leaps[enemy.pathIndex] != 0) {
        beginLeap(enemy, wp); // it stands at the edge
        return true;
    }
    nu::Vec3 dir = flatDir(enemy.position, {wp.x, enemy.position.y, wp.y});
    dir += separationPush(enemy) * kSeparationWeight;
    const float len = glm::length(dir);
    if (len < 1.0e-4f) {
        return true;
    }
    dir /= len;
    if (archetype(enemy).turnRate > 0.0f) {
        stride(enemy, dir, speed, dt);
        return true;
    }
    moveEnemy(enemy, dir * (speed * dt));
    faceToward(enemy, dir, dt);
    return true;
}

void GameApp::beginLeap(Enemy& enemy, nu::Vec2 below) {
    const LeapTiming timing = leapTiming(enemy.type);
    const nu::Vec2 from = xz(enemy.position);
    const float away = glm::length(below - from);
    if (away > kLeapFar || terrain_.surfaceHeight(below) > enemy.position.y - 0.5f * kNavMaxStep) {
        enemy.path.clear(); // pushed off the way it had planned: look again
        enemy.leaps.clear();
        enemy.repathTimer = 0.0f;
        return;
    }
    // The nearest safe spot is right under the wall. What runs flies on as far as its speed takes it.
    const nu::Vec2 dir = away > 0.05f ? (below - from) / away : xz(heading(enemy.yaw));
    const auto arcTo = [&](nu::Vec2 at) {
        return leapArc(enemy.position, {at.x, terrain_.surfaceHeight(at), at.y}, timing.hop, -kGravityY);
    };
    enemy.leap.arc = arcTo(below);
    const float carry = std::max(timing.clear, archetype(enemy).chaseSpeed * timing.carry * enemyMoveMultiplier(enemy) * enemy.leap.arc.time);
    for (float on = 0.25f; away + on <= carry; on += 0.25f) {
        if (!walkableLine(nav_, below, below + dir * on)) {
            break;
        }
        enemy.leap.arc = arcTo(below + dir * on);
    }
    // At a run, and the right way round, it goes straight off the edge.
    const bool running = enemy.pace > 2.5f && glm::dot(xz(heading(enemy.yaw)), dir) > kLeapFacing;
    enemy.leap.time = running ? timing.gather : 0.0f;
    enemy.leap.land = 0.0f;
    enemy.windingUp = false;
    enemy.shield = {};
    ++enemy.pathIndex;
    if (aiDebug_) {
        NU_GAME_INFO("{} jumps down {:.1f} m from ({:.1f}, {:.1f})", archetype(enemy).name,
                     enemy.position.y - terrain_.surfaceHeight(below), from.x, from.y);
    }
}

bool GameApp::updateLeap(Enemy& enemy, float dt) {
    EnemyLeap& leap = enemy.leap;
    if (leap.land > 0.0f) {
        leap.land = std::max(0.0f, leap.land - dt);
        if (enemy.alive && archetype(enemy).turnRate > 0.0f) { // out of the landing it runs on, or slides to a stop
            stride(enemy, heading(enemy.yaw), enemy.type == EnemyType::Hellhound ? 0.5f * archetype(enemy).chaseSpeed : 0.0f, dt);
        }
        return leap.land > 0.0f;
    }
    if (!leap.active()) {
        return false;
    }
    const LeapTiming timing = leapTiming(enemy.type);
    const nu::Vec3 along{leap.arc.velocity.x, 0.0f, leap.arc.velocity.z};
    const bool onEdge = leap.time < timing.gather;
    if (onEdge && (!enemy.alive || enemy.staggerTimer > 0.0f)) {
        leap.time = -1.0f; // it never left the ground
        enemy.repathTimer = 0.0f;
        return false;
    }
    if (enemy.alive) {
        faceToward(enemy, along, dt * 1.5f);
    }
    enemy.yawRate = 0.0f;
    leap.time += dt;
    if (leap.time < timing.gather) {
        return true;
    }
    if (onEdge && glm::dot(heading(enemy.yaw), flatDir({}, along)) < kLeapFacing) {
        leap.time = timing.gather - 0.5f * dt; // turns first
        return true;
    }
    const float t = std::min(leap.time - timing.gather, leap.arc.time);
    enemy.position = leap.arc.at(t);
    enemy.position.y = std::max(enemy.position.y, terrain_.surfaceHeight(enemy.position));
    enemy.pace = glm::length(along);
    if (t >= leap.arc.time) {
        landEnemy(enemy);
    }
    return true;
}

void GameApp::landEnemy(Enemy& enemy) {
    const float fell = enemy.leap.arc.start.y - enemy.position.y;
    const float hard = std::clamp(fell / 3.0f, 0.3f, 1.0f);
    const bool brute = enemy.type == EnemyType::Brute;
    enemy.leap.time = -1.0f;
    enemy.leap.land = enemy.alive ? leapTiming(enemy.type).land : 0.0f;
    enemy.repathTimer = 0.0f;
    if (const auto sheet = inkPoolAt(enemy.position)) {
        inkFx_.plunge({enemy.position.x, sheet->centre.y, enemy.position.z}, (brute ? 1.6f : 0.7f) + 1.2f * hard, false, *sheet);
        sounds_.playAt(Sfx::InkSplat, enemy.position, 0.6f + 0.4f * hard);
        return;
    }
    motes_.puffAsh(enemy.position + nu::Vec3{0.0f, 0.06f, 0.0f},
                   static_cast<int>(static_cast<float>(tuning_.feel.footfallAsh) * hard * (brute ? 5.0f : 2.0f)));
    sounds_.playAt(brute ? Sfx::BruteSlam : Sfx::LandHeavy, enemy.position, (brute ? 0.8f : 0.45f) * hard);
    if (brute) {
        const float felt = std::clamp(1.2f - flatDistance(enemy.position, character().position()) / 14.0f, 0.0f, 1.0f);
        cameraFeel_.shake(tuning_.feel.shakeSlam * 0.7f * hard * felt);
    }
}

void GameApp::separateEnemies() {
    for (size_t i = 0; i < enemies_.size(); ++i) {
        Enemy& a = enemies_[i];
        if (!a.alive || a.riseTimer > 0.0f || a.flies()) {
            continue;
        }
        for (size_t j = i + 1; j < enemies_.size(); ++j) {
            Enemy& b = enemies_[j];
            if (!b.alive || b.riseTimer > 0.0f || b.flies() || std::abs(a.position.y - b.position.y) > 1.5f) {
                continue;
            }
            const float minDist = archetype(a).bodyRadius + archetype(b).bodyRadius;
            nu::Vec3 d{a.position.x - b.position.x, 0.0f, a.position.z - b.position.z};
            const float dist = glm::length(d);
            if (dist >= minDist) {
                continue;
            }
            d = dist > 1.0e-3f ? d / dist : nu::Vec3{1.0f, 0.0f, 0.0f};
            // The lighter one makes way: an Imp does not budge a Warden.
            const float light = archetype(a).knockback;
            const float share = light / std::max(1.0e-3f, light + archetype(b).knockback);
            moveEnemy(a, d * ((minDist - dist) * share));
            moveEnemy(b, d * ((dist - minDist) * (1.0f - share)));
        }
    }
}

void GameApp::updateEnemyAiOne(Enemy& enemy, float dt) {
    if (enemy.finisherTime >= 0.0f) {
        enemy.finisherTime += dt; // in step with his clip
    }
    if (!enemy.alive && enemy.type == EnemyType::Velmora) {
        if (enemy.deathTime >= 0.0f) {
            updateVelmora(enemy, dt);
        }
        return;
    }
    if (!enemy.alive && enemy.type == EnemyType::Sludge) {
        updateSludge(enemy, dt);
        return;
    }
    if (!enemy.alive) {
        if (enemy.deathTime >= 0.0f) {
            enemy.deathTime += dt;
        }
        if (enemy.flies() && enemy.deathTime >= 0.0f) {
            updateSwarmer(enemy, dt);
            return;
        }
        updateLeap(enemy, dt); // killed in the air, it still comes down
        return;
    }
    if (enemy.held()) {
        return;
    }
    if (enemy.halted > 0.0f) {
        enemy.hitFlashTimer = std::max(0.0f, enemy.hitFlashTimer - dt);
        return;
    }
    enemy.staggerTimer = std::max(0.0f, enemy.staggerTimer - dt);
    enemy.spitTimer = std::max(0.0f, enemy.spitTimer - dt);

    if (enemy.hitFlashTimer > 0.0f) {
        enemy.hitFlashTimer = std::max(0.0f, enemy.hitFlashTimer - dt);
    }
    if (enemy.windupFlashTimer > 0.0f) {
        enemy.windupFlashTimer = std::max(0.0f, enemy.windupFlashTimer - dt);
    }
    if (enemy.type == EnemyType::Nest) {
        return; // updateNest
    }
    if (enemy.type == EnemyType::Velmora) {
        updateVelmora(enemy, dt);
        return;
    }
    if (enemy.flies()) {
        updateSwarmer(enemy, dt);
        return;
    }
    if (enemy.type == EnemyType::Sludge) { // it hatches out of nothing: it hangs there already
        enemy.riseTimer = 0.0f;
        updateSludge(enemy, dt);
        return;
    }
    if (enemy.riseTimer > 0.0f) {
        enemy.position += enemy.wayOut * std::min(dt, enemy.riseTimer); // through rock, on no path
        enemy.riseTimer = std::max(0.0f, enemy.riseTimer - dt);
        if (enemy.riseTimer <= 0.0f && enemy.wayOut != nu::Vec3{0.0f}) {
            enemy.wayOut = nu::Vec3{0.0f};
            keepEnemyOnGround(enemy);
        }
        return; // not all the way out yet
    }
    if (enemy.type == EnemyType::Warden) {
        tickWarden(enemy, dt);
        if (enemy.warden.roarLeft > 0.0f) {
            updateWardenRoar(enemy, dt);
            return;
        }
    }
    if (enemy.attackCooldown > 0.0f) {
        enemy.attackCooldown = std::max(0.0f, enemy.attackCooldown - dt);
    }
    enemy.repathTimer -= dt;
    if (updateLeap(enemy, dt)) {
        return;
    }

    const EnemyArchetype& arch = archetype(enemy);
    const nu::Vec3 playerPos = quarry(enemy);
    const float dist = flatDistance(enemy.position, playerPos);
    const float moveMul = enemyMoveMultiplier(enemy);

    enemy.grudge = std::max(0.0f, enemy.grudge - dt);
    if (!enemy.aggroed && noticesHim(enemy, dist)) {
        enemy.aggroed = true;
        enemy.returning = false;
        enemy.ai = EnemyAiState::Chase;
    } else if (losesHim(enemy, dist)) {
        enemy.aggroed = false;
        enemy.returning = true;
        enemy.ai = EnemyAiState::Roam;
        enemy.repathTimer = 0.0f;
        enemy.hasVantage = false;
    }

    const bool weight = arch.turnRate > 0.0f;
    if (weight) {
        const nu::Vec3 to = flatDir(enemy.position, playerPos);
        float look = enemy.aggroed && enemy.ai != EnemyAiState::Lunge ? wrapAngle(std::atan2(to.x, to.z) - enemy.yaw) : 0.0f;
        if (neutral(enemy) && !enemy.aggroed) { // his eyes are on what he is after, or all over the place
            const Scavenging& s = enemy.scavenging;
            const nu::Vec3 find = s.prop >= 0 ? flatDir(enemy.position, arenaMap_.objects[static_cast<size_t>(s.prop)].position) : nu::Vec3{0.0f};
            look = s.time >= 0.0f ? 0.0f : s.prop >= 0 ? wrapAngle(std::atan2(find.x, find.z) - enemy.yaw) : kLookReach * std::sin(s.looked * kLookAround);
        }
        // Not at what is right behind it: the head would whip from one shoulder to the other.
        const float aim = std::clamp(look, -kLookReach, kLookReach) * (1.0f - glm::smoothstep(2.2f, 2.9f, std::abs(look)));
        enemy.lookYaw += (aim - enemy.lookYaw) * std::min(1.0f, dt * (enemy.aggroed ? 9.0f : 4.0f));
    }

    if (enemy.ai == EnemyAiState::Lunge) {
        if (arch.attack == EnemyAttack::WardenAxe) {
            updateAxe(enemy, dt);
        } else {
            updateLunge(enemy, dt);
        }
        return;
    }
    if (enemy.ai == EnemyAiState::Recover) {
        enemy.recoverTimer -= dt;
        if (weight && arch.attack != EnemyAttack::WardenAxe) { // slides to a stop, gets its feet under it, then turns
            const bool up = enemy.recoverTimer < arch.lungeRecover * 0.5f;
            stride(enemy, up ? flatDir(enemy.position, playerPos) : nu::Vec3{0.0f}, 0.0f, dt, 0.4f);
        } else if (!weight) { // Wardens keep both feet planted until the axe comes free.
            faceToward(enemy, flatDir(enemy.position, playerPos), dt * 0.4f);
        }
        if (enemy.recoverTimer <= 0.0f) {
            enemy.ai = EnemyAiState::Chase;
        }
        return;
    }

    if (enemy.windingUp) {
        enemy.windupTimer -= dt;
        if (arch.attack != EnemyAttack::RangedSpit) {
            // Tracks him, then commits: the last 30 % is the window to sidestep or dash.
            if (enemy.windupTimer > windupSeconds(enemy, arch) * kLungeLockFraction) {
                enemy.lungeDir = flatDir(enemy.position, playerPos);
            }
            if (weight) {
                stride(enemy, enemy.lungeDir, 0.0f, dt, 1.4f);
            } else {
                faceToward(enemy, enemy.lungeDir, dt * 2.0f);
            }
        } else {
            faceToward(enemy, flatDir(enemy.position, playerPos), dt);
        }
        if (enemy.windupTimer <= 0.0f) {
            enemy.windingUp = false;
            enemy.windupTimer = 0.0f;
            switch (arch.attack) {
            case EnemyAttack::RangedSpit:
                spawnEnemySpit(enemy);
                enemy.attackCooldown = arch.attackInterval;
                break;
            case EnemyAttack::WardenAxe:
                startSwing(enemy);
                break;
            case EnemyAttack::Tentacle: break; // updateSludge
            case EnemyAttack::MeleeLunge:
            case EnemyAttack::MeleeSlam:
                enemy.ai = EnemyAiState::Lunge;
                enemy.lungeTimer = arch.lungeDuration;
                enemy.lungeHit = false;
                enemy.attackCooldown = arch.lungeDuration + arch.lungeRecover + arch.attackInterval;
                sounds_.playAt(arch.attackSfx, enemy.position + nu::Vec3{0.0f, 0.7f, 0.0f});
                break;
            case EnemyAttack::AirDive:
            case EnemyAttack::None:
                break;
            }
        }
        return;
    }

    if (updateShield(enemy, dt)) {
        return;
    }

    if (enemy.ai == EnemyAiState::Roam && enemy.returning) {
        steerTo(enemy, enemy.spawnPosition);
        const bool home = flatDistance(enemy.position, enemy.spawnPosition) < 3.0f;
        if (home || !followPath(enemy, 0.7f * arch.chaseSpeed * moveMul, dt)) {
            enemy.returning = !home && enemy.path.empty() && aiPathBudget_ <= 0; // no search left this tick: again
            enemy.spawnPosition = enemy.returning ? enemy.spawnPosition : enemy.position;
            enemy.roamRetargetTimer = 0.0f;
        }
        return;
    }
    if (enemy.ai == EnemyAiState::Roam) {
        if (neutral(enemy) && updateScavenging(enemy, dt)) {
            return;
        }
        enemy.roamRetargetTimer -= dt;
        if (enemy.roamRetargetTimer <= 0.0f) {
            pickEnemyRoamTarget(enemy);
        }
        const bool there = flatDistance(enemy.position, enemy.roamTarget) < 0.4f; // it looks around a while
        const nu::Vec3 dir = there ? nu::Vec3{0.0f} : flatDir(enemy.position, enemy.roamTarget);
        if (weight) {
            stride(enemy, dir, there ? 0.0f : arch.roamSpeed * moveMul, dt, 0.6f);
            return;
        }
        if (there) {
            return;
        }
        moveEnemy(enemy, dir * (arch.roamSpeed * moveMul * dt));
        faceToward(enemy, dir, dt);
        return;
    }

    switch (arch.attack) {
    case EnemyAttack::RangedSpit:
        updateRangedAi(enemy, dt);
        break;
    case EnemyAttack::MeleeLunge:
    case EnemyAttack::MeleeSlam:
        updateMeleeAi(enemy, dt);
        break;
    case EnemyAttack::WardenAxe:
        updateWardenAi(enemy, dt);
        break;
    case EnemyAttack::AirDive:
    case EnemyAttack::None:
    case EnemyAttack::Tentacle: // updateSludge
        break;
    }
}

void GameApp::updateMeleeAi(Enemy& enemy, float dt) {
    const EnemyArchetype& arch = archetype(enemy);
    const nu::Vec3 playerPos = quarry(enemy);
    const float playerFeet = playerPos.y - kPlayerFootOffset;
    const float dist = flatDistance(enemy.position, playerPos);
    const nu::Vec3 toPlayer = flatDir(enemy.position, playerPos);
    enemy.ai = EnemyAiState::Chase;

    if (enemy.flankAngle == 0.0f) {
        // Its own side to come from, so a pair arrives from two directions.
        const float side = std::uniform_int_distribution<int>(0, 1)(rng_) == 0 ? -1.0f : 1.0f;
        enemy.flankAngle = side * std::uniform_real_distribution<float>(0.35f, 0.8f)(rng_);
    }

    nu::Vec3 goal = playerPos;
    if (dist > kFlankRange) {
        // Aim at a point beside him, rotated off the straight line by flankAngle.
        const nu::Vec3 fromPlayer = -toPlayer;
        const float c = std::cos(enemy.flankAngle);
        const float s = std::sin(enemy.flankAngle);
        const nu::Vec3 rotated{fromPlayer.x * c - fromPlayer.z * s, 0.0f, fromPlayer.x * s + fromPlayer.z * c};
        const nu::Vec2 flank{playerPos.x + rotated.x * kFlankOffset, playerPos.z + rotated.z * kFlankOffset};
        if (const std::optional<nu::Vec2> open = nearestWalkable(nav_, flank, 1.5f)) {
            goal = {open->x, playerPos.y, open->y};
        }
    }
    steerTo(enemy, goal);
    const bool stuck = !enemy.pathReached && enemy.pathIndex >= enemy.path.size();
    const float standOff = arch.attack == EnemyAttack::MeleeLunge ? 1.2f : arch.slamStand;
    const float speed = enemy.shield.up() ? arch.shieldSpeed : arch.chaseSpeed;
    if (dist > standOff && !stuck && followPath(enemy, speed * enemyMoveMultiplier(enemy), dt)) {
        // on its way
    } else if (arch.turnRate > 0.0f) {
        stride(enemy, toPlayer, 0.0f, dt); // at his feet, or as close as it can get: watch him
    } else {
        faceToward(enemy, toPlayer, dt);
    }

    // Close, on his level, facing him and nothing in the way: wind up.
    const nu::Vec2 reach = xz(enemy.position + toPlayer * std::max(0.0f, dist - 1.0f));
    if (dist <= arch.attackRange && std::abs(playerFeet - enemy.position.y) < kLungeMaxRise &&
        enemy.attackCooldown <= 0.0f && !enemy.shield.up() && glm::dot(heading(enemy.yaw), toPlayer) > kLungeFacing &&
        (!nav_.valid() || walkableLine(nav_, xz(enemy.position), reach))) {
        enemy.lungeDir = toPlayer;
        beginEnemyWindup(enemy);
        if (aiDebug_ && enemy.windingUp) {
            NU_GAME_INFO("{} winds up at {:.1f} m", arch.name, dist);
        }
    }
}

void GameApp::updateLunge(Enemy& enemy, float dt) {
    const EnemyArchetype& arch = archetype(enemy);
    const float duration = std::max(0.05f, arch.lungeDuration);
    const auto covered = [&] { return lungeCovered(std::clamp(1.0f - enemy.lungeTimer / duration, 0.0f, 1.0f)); };
    const nu::Vec3 before = enemy.position;
    const float from = covered();
    enemy.lungeTimer -= dt;
    float step = arch.lungeDistance * (covered() - from);
    if (arch.attack == EnemyAttack::MeleeSlam) {
        // He steps up to him only so far that the coffin's middle comes down on him, however often he strikes.
        const nu::Vec3 to = quarry(enemy) - enemy.position;
        const float ahead = to.x * enemy.lungeDir.x + to.z * enemy.lungeDir.z;
        const float aside = std::abs(to.x * enemy.lungeDir.z - to.z * enemy.lungeDir.x);
        if (leansOn(enemy)) {
            step = 0.0f; // planted: it does not step past who leans on it
        } else if (ahead > 0.0f && aside < arch.bodyRadius) {
            step = std::min(step, std::max(0.0f, ahead - arch.slamStand));
        }
    }
    moveEnemy(enemy, enemy.lungeDir * step);

    if (arch.attack == EnemyAttack::MeleeSlam) {
        if (enemy.lungeTimer <= 0.0f) {
            slamDown(enemy);
            enemy.ai = EnemyAiState::Recover;
            enemy.pace = enemy.yawRate = 0.0f;
            enemy.recoverTimer = arch.lungeRecover;
        }
        return;
    }

    if (!enemy.lungeHit) {
        const nu::Vec3 playerPos = quarry(enemy);
        const nu::Vec3 head = enemy.position + enemy.lungeDir * (arch.bodyRadius + 0.35f);
        const float playerFeet = playerPos.y - kPlayerFootOffset;
        if (flatDistance(head, playerPos) <= arch.biteRadius + kPlayerCapsuleRadius * 0.5f &&
            std::abs(playerFeet - enemy.position.y) < kLungeMaxRise + 0.2f) {
            enemy.lungeHit = true;
            if (fooled(enemy)) {
                strikeDecoy(head);
                return;
            }
            if (barrierActive()) {
                abilityFx_.strikeBarrier(enemy.position + nu::Vec3{0.0f, arch.halfHeight, 0.0f});
            }
            hitPlayer(arch.attackDamage, head + nu::Vec3{0.0f, 0.8f, 0.0f}, static_cast<int>(&enemy - enemies_.data()));
            if (aiDebug_) {
                NU_GAME_INFO("{} bit Scoriath for {} (HP {})", arch.name, arch.attackDamage, run_.hp);
            }
        }
    }

    const bool blocked = flatDistance(before, enemy.position) < step * 0.25f; // a wall or a ledge
    if (enemy.lungeTimer <= 0.0f || blocked) {
        if (aiDebug_ && !enemy.lungeHit) {
            NU_GAME_INFO("{} lunged and missed", arch.name);
        }
        enemy.ai = EnemyAiState::Recover;
        enemy.pace = blocked ? 0.0f : arch.lungeDistance / duration * kLungeLand;
        enemy.yawRate = 0.0f;
        enemy.recoverTimer = arch.lungeRecover;
    }
}

void GameApp::slamDown(Enemy& enemy) {
    const EnemyArchetype& arch = archetype(enemy);
    const nu::Vec3 playerPos = quarry(enemy);
    const float dist = flatDistance(enemy.position, playerPos);
    nu::Vec3 tip = enemy.position + enemy.lungeDir * arch.slamReach;
    tip.y = terrain_.surfaceHeight(tip);

    sounds_.playAt(Sfx::BruteSlam, tip + nu::Vec3{0.0f, 0.3f, 0.0f});
    cameraFeel_.shake(tuning_.feel.shakeSlam * std::clamp(1.4f - dist / 12.0f, 0.0f, 1.0f));
    const nu::Vec3 middle = enemy.position + enemy.lungeDir * (arch.slamReach - 0.5f * kCoffinLength);
    if (const auto sheet = inkPoolAt(middle)) {
        inkFx_.plunge({middle.x, sheet->centre.y, middle.z}, 2.6f, false, *sheet);
        sounds_.playAt(Sfx::InkSplat, middle);
    } else {
        impactFx_.slam(tip - enemy.lungeDir * kCoffinLength, tip, kCoffinHalfWidth, terrain_);
        for (const float along : {0.5f, 0.75f, 1.0f}) {
            motes_.puffAsh(glm::mix(enemy.position, tip, along) + nu::Vec3{0.0f, 0.08f, 0.0f}, tuning_.feel.footfallAsh * 2);
        }
    }

    // It hits what stands under the coffin, or against the body that swings it.
    const nu::Vec3 to{playerPos.x - enemy.position.x, 0.0f, playerPos.z - enemy.position.z};
    const float along = std::clamp(glm::dot(to, enemy.lungeDir), 0.0f, arch.slamReach);
    const float off = glm::length(to - enemy.lungeDir * along);
    const float playerFeet = playerPos.y - kPlayerFootOffset;
    const bool against = !fooled(enemy) && leansOn(enemy) && glm::dot(to, enemy.lungeDir) >= kSwingSide * dist;
    enemy.lungeHit = (off <= arch.slamRadius + kPlayerCapsuleRadius * 0.5f || against) &&
                     std::abs(playerFeet - enemy.position.y) < kLungeMaxRise + 0.2f;
    if (enemy.lungeHit && fooled(enemy)) {
        strikeDecoy(playerPos);
    } else if (enemy.lungeHit) {
        const nu::Vec3 at = enemy.position + enemy.lungeDir * along + nu::Vec3{0.0f, 1.0f, 0.0f};
        if (barrierActive()) {
            abilityFx_.strikeBarrier(at);
        }
        hitPlayer(arch.attackDamage, at, static_cast<int>(&enemy - enemies_.data()));
    }
    if (aiDebug_) {
        const float round = std::acos(std::clamp(glm::dot(to, enemy.lungeDir) / std::max(dist, 1.0e-3f), -1.0f, 1.0f));
        NU_GAME_INFO("{} slammed and {} at {:.1f} m, {:.0f} degrees off (HP {})", arch.name, enemy.lungeHit ? "hit" : "missed", dist, glm::degrees(round), run_.hp);
    }
}

std::optional<nu::Vec3> GameApp::stoneBeforeMouth(const nu::Vec3& feet, const nu::Vec3& mouth) {
    const nu::Vec3 middle{feet.x, mouth.y, feet.z};
    const nu::Vec3 reach = mouth - middle;
    const float len = glm::length(reach);
    const auto hit = len > 1.0e-4f ? physics().raycast(middle, reach / len, len + 0.1f, blocksShots) : std::nullopt;
    return hit ? std::optional{middle + reach / len * std::max(0.0f, hit->distance - 0.1f)} : std::nullopt;
}

bool GameApp::spitArcClear(const Enemy& enemy, const nu::Vec3& feet) {
    const EnemyArchetype& arch = archetype(enemy);
    const nu::Vec3 start = enemyAnim_.spitOrigin(feet, enemy.yaw);
    if (stoneBeforeMouth(feet, start)) {
        return false;
    }
    const nu::Vec3 target = quarry(enemy) + nu::Vec3{0.0f, 0.3f, 0.0f}; // his chest, as spawnEnemySpit
    const ShotArc arc = launchArc(start, target, arch.projectileSpeed, arch.projectileGravity);
    return !arcBlocked(arc, kArcSegments, 0.97f, [this](const nu::Vec3& a, const nu::Vec3& b) {
        const nu::Vec3 d = b - a;
        const float len = glm::length(d);
        return len > 1.0e-4f && physics().raycast(a, d / len, len, blocksShots).has_value();
    });
}

bool GameApp::pickVantage(Enemy& enemy) {
    const EnemyArchetype& arch = archetype(enemy);
    const nu::Vec3 player = quarry(enemy);
    const float playerFeet = player.y - kPlayerFootOffset;
    const float rings[] = {arch.desiredRange * 0.75f, arch.desiredRange,
                           std::min(arch.desiredRange * 1.3f, arch.attackRange * 0.9f)};
    constexpr int kAngles = 10;
    const float spin = std::uniform_real_distribution<float>(0.0f, 6.2831853f)(rng_);

    struct Candidate {
        nu::Vec2 at;
        float cost;
    };
    std::vector<Candidate> candidates;
    candidates.reserve(std::size(rings) * kAngles);
    for (const float r : rings) {
        for (int a = 0; a < kAngles; ++a) {
            const float angle = spin + 6.2831853f * static_cast<float>(a) / static_cast<float>(kAngles);
            const nu::Vec2 ideal{player.x + std::cos(angle) * r, player.z + std::sin(angle) * r};
            const std::optional<nu::Vec2> cell = nearestWalkable(nav_, ideal, 0.75f);
            if (!cell) {
                continue;
            }
            float cost = glm::length(*cell - xz(enemy.position)); // the walk, roughly
            if (terrain_.surfaceHeight(*cell) >= playerFeet - 0.3f) {
                cost -= kHighGroundBonus; // level with him or above: spit flies flat and true
            }
            for (const Enemy& other : enemies_) {
                if (&other == &enemy || !other.alive) {
                    continue;
                }
                // Keep clear of the others and of the spots they are already walking to.
                const nu::Vec2 claimed = other.hasVantage ? other.vantage : xz(other.position);
                const float d = glm::length(*cell - claimed);
                if (d < kCrowdRadius) {
                    cost += (kCrowdRadius - d) * kCrowdWeight;
                }
            }
            candidates.push_back({*cell, cost});
        }
    }
    std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) { return a.cost < b.cost; });

    int tried = 0;
    for (const Candidate& c : candidates) {
        if (tried >= kVantageTries) {
            break;
        }
        const nu::Vec3 feet{c.at.x, terrain_.surfaceHeight(c.at), c.at.y};
        if (!spitArcClear(enemy, feet)) {
            continue;
        }
        ++tried;
        const nu::Vec2 from = xz(enemy.position);
        if (walkableLine(nav_, from, c.at)) {
            enemy.path.assign(1, c.at);
            enemy.leaps.clear();
        } else {
            if (aiPathBudget_ <= 0) {
                return false; // try again next tick
            }
            --aiPathBudget_;
            NavPath p = pathfinder_.find(nav_, from, c.at, arch.dropHeight);
            if (!p.reached) {
                continue; // a ledge it can't climb to
            }
            enemy.path = std::move(p.points);
            enemy.leaps = std::move(p.leaps);
        }
        enemy.pathIndex = 0;
        enemy.pathGoal = c.at;
        enemy.pathReached = true;
        enemy.repathTimer = kRepathMax;
        enemy.hasVantage = true;
        enemy.vantage = c.at;
        enemy.vantageFor = player;
        if (aiDebug_) {
            NU_GAME_INFO("{} at ({:.1f}, {:.1f}) has no shot: moving to ({:.1f}, {:.1f})", arch.name, enemy.position.x,
                         enemy.position.z, c.at.x, c.at.y);
        }
        return true;
    }
    return false;
}

void GameApp::updateRangedAi(Enemy& enemy, float dt) {
    const EnemyArchetype& arch = archetype(enemy);
    const nu::Vec3 playerPos = quarry(enemy);
    const float dist = flatDistance(enemy.position, playerPos);
    const float moveMul = enemyMoveMultiplier(enemy);
    const nu::Vec3 toPlayer = flatDir(enemy.position, playerPos);

    enemy.losTimer -= dt;
    if (enemy.losTimer <= 0.0f) {
        enemy.losTimer = std::uniform_real_distribution<float>(kLosInterval, kLosInterval * 1.3f)(rng_);
        enemy.hasShot = spitArcClear(enemy, enemy.position);
    }
    enemy.noShotTime = enemy.hasShot ? 0.0f : enemy.noShotTime + dt;
    enemy.vantageRetry -= dt;
    const bool inRange = dist <= arch.attackRange;

    if (!inRange) {
        enemy.ai = EnemyAiState::Chase;
        enemy.hasVantage = false;
        steerTo(enemy, playerPos); // around walls and up ramps, not straight into them
        followPath(enemy, arch.chaseSpeed * moveMul, dt);
        return;
    }

    if (!enemy.hasShot && enemy.noShotTime >= arch.repositionDelay) {
        // Blocked: walk to a spot that has a shot, around the cover or up to high ground.
        enemy.ai = EnemyAiState::Reposition;
        const bool arrived = enemy.hasVantage && enemy.pathIndex >= enemy.path.size();
        const bool stale = !enemy.hasVantage || flatDistance(enemy.vantageFor, playerPos) > kVantageStale || arrived;
        if (stale && enemy.vantageRetry <= 0.0f && aiVantageBudget_ > 0) {
            --aiVantageBudget_;
            enemy.hasVantage = false;
            enemy.vantageRetry = pickVantage(enemy) ? kVantageRepick : kVantageRetry;
        }
        if (enemy.hasVantage) {
            followPath(enemy, arch.chaseSpeed * moveMul, dt);
        } else if (dist > arch.desiredRange * 0.6f) {
            steerTo(enemy, playerPos); // nothing better found: closer usually opens a line
            followPath(enemy, arch.chaseSpeed * moveMul, dt);
        } else {
            faceToward(enemy, toPlayer, dt);
        }
        return;
    }

    // In range: hold distance, sidestep now and then, spit when the shot is clear.
    enemy.ai = EnemyAiState::Engage;
    enemy.hasVantage = false;
    enemy.strafeTimer -= dt;
    if (enemy.strafeTimer <= 0.0f) {
        enemy.strafeTimer = std::uniform_real_distribution<float>(1.2f, 2.6f)(rng_);
        enemy.strafeSign = static_cast<float>(std::uniform_int_distribution<int>(-1, 1)(rng_));
    }
    const float rangeError = dist - arch.desiredRange;
    if (rangeError > 0.35f) {
        steerTo(enemy, playerPos);
        followPath(enemy, arch.chaseSpeed * moveMul, dt);
    } else {
        const nu::Vec3 side{-toPlayer.z, 0.0f, toPlayer.x};
        nu::Vec3 move = side * (enemy.strafeSign * kStrafeFraction) + separationPush(enemy) * kSeparationWeight;
        if (rangeError < -0.35f) {
            move -= toPlayer;
        }
        const float len = glm::length(move);
        if (len > 1.0e-3f) {
            moveEnemy(enemy, move / std::max(1.0f, len) * (arch.retreatSpeed * moveMul * dt));
        }
        faceToward(enemy, toPlayer, dt);
    }

    if (enemy.hasShot && enemy.attackCooldown <= 0.0f) {
        beginEnemyWindup(enemy);
    }
}

void GameApp::updateEnemyAi(float dt) {
    aiPathBudget_ = kPathBudgetPerTick;
    aiVantageBudget_ = kVantageBudgetPerTick;
    for (Enemy& enemy : enemies_) {
        updateEnemyAiOne(enemy, dt);
    }
    separateEnemies();
    enemiesGiveWay(dt);
}

void GameApp::drawAiDebug(nu::RenderScene& scene) {
    for (const Enemy& enemy : enemies_) {
        if (!enemy.alive || enemy.riseTimer > 0.0f) {
            continue;
        }
        // The path: a dotted line of small beads on the ground, cyan if it reaches the goal.
        nu::Vec2 from = xz(enemy.position);
        for (size_t i = enemy.pathIndex; i < enemy.path.size(); ++i) {
            const nu::Vec2 to = enemy.path[i];
            const float len = glm::length(to - from);
            const int beads = std::max(1, static_cast<int>(len / 0.6f));
            for (int b = 1; b <= beads; ++b) {
                const nu::Vec2 p = from + (to - from) * (static_cast<float>(b) / static_cast<float>(beads));
                nu::DrawItem bead;
                bead.mesh = &projectileMesh_;
                bead.transform = glm::translate(nu::Mat4{1.0f}, nu::Vec3{p.x, terrain_.surfaceHeight(p) + 0.15f, p.y}) *
                                 glm::scale(nu::Mat4{1.0f}, nu::Vec3{0.12f});
                bead.material.baseColor = enemy.pathReached ? nu::Vec4{0.2f, 0.9f, 1.0f, 1.0f}
                                                            : nu::Vec4{1.0f, 0.6f, 0.1f, 1.0f};
                bead.material.emissive = {bead.material.baseColor.x * 2.0f, bead.material.baseColor.y * 2.0f, bead.material.baseColor.z * 2.0f, 1.0f};
                bead.castShadow = false;
                scene.draws.push_back(bead);
            }
            from = to;
        }
        if (archetype(enemy).attack == EnemyAttack::RangedSpit && enemy.aggroed) {
            // Above its head: green with a clear shot, red without.
            nu::DrawItem mark;
            mark.mesh = &projectileMesh_;
            mark.transform = glm::translate(nu::Mat4{1.0f}, enemy.position + nu::Vec3{0.0f, 2.45f, 0.0f}) *
                             glm::scale(nu::Mat4{1.0f}, nu::Vec3{0.22f});
            mark.material.baseColor = enemy.hasShot ? nu::Vec4{0.2f, 1.0f, 0.3f, 1.0f} : nu::Vec4{1.0f, 0.15f, 0.1f, 1.0f};
            mark.material.emissive = {mark.material.baseColor.x * 3.0f, mark.material.baseColor.y * 3.0f,
                                      mark.material.baseColor.z * 3.0f, 1.0f};
            mark.castShadow = false;
            scene.draws.push_back(mark);
        }
        if (enemy.hasVantage) {
            nu::DrawItem spot;
            spot.mesh = &cylinderMesh_;
            spot.transform = glm::translate(nu::Mat4{1.0f}, nu::Vec3{enemy.vantage.x,
                                                                     terrain_.surfaceHeight(enemy.vantage) + 0.05f,
                                                                     enemy.vantage.y}) *
                             glm::scale(nu::Mat4{1.0f}, nu::Vec3{0.7f, 0.05f, 0.7f});
            spot.material.baseColor = {1.0f, 0.85f, 0.2f, 1.0f};
            spot.material.emissive = {2.0f, 1.6f, 0.3f, 1.0f};
            spot.castShadow = false;
            scene.draws.push_back(spot);
        }
    }
}

} // namespace nine
