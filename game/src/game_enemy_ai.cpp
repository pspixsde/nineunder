// Enemy decisions and movement: roam, chase along nav paths, keep range, spread out (PLAYTEST #5b).
#include "game_app.hpp"

#include "game_math.hpp"

#include "nu/core/log.hpp"

#include <algorithm>
#include <cmath>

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

[[nodiscard]] nu::Vec2 xz(const nu::Vec3& p) {
    return {p.x, p.z};
}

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
        enemy.pathReached = true;
    } else if (aiPathBudget_ > 0) {
        --aiPathBudget_;
        NavPath p = pathfinder_.find(nav_, from, to);
        enemy.path = std::move(p.points);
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
        if (&other == &enemy || !other.alive || other.riseTimer > 0.0f ||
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
    nu::Vec3 dir = flatDir(enemy.position, {wp.x, enemy.position.y, wp.y});
    dir += separationPush(enemy) * kSeparationWeight;
    const float len = glm::length(dir);
    if (len < 1.0e-4f) {
        return true;
    }
    dir /= len;
    moveEnemy(enemy, dir * (speed * dt));
    faceToward(enemy, dir, dt);
    return true;
}

void GameApp::separateEnemies() {
    for (size_t i = 0; i < enemies_.size(); ++i) {
        Enemy& a = enemies_[i];
        if (!a.alive || a.riseTimer > 0.0f) {
            continue;
        }
        for (size_t j = i + 1; j < enemies_.size(); ++j) {
            Enemy& b = enemies_[j];
            if (!b.alive || b.riseTimer > 0.0f || std::abs(a.position.y - b.position.y) > 1.5f) {
                continue;
            }
            const float minDist = archetype(a).bodyRadius + archetype(b).bodyRadius;
            nu::Vec3 d{a.position.x - b.position.x, 0.0f, a.position.z - b.position.z};
            const float dist = glm::length(d);
            if (dist >= minDist) {
                continue;
            }
            d = dist > 1.0e-3f ? d / dist : nu::Vec3{1.0f, 0.0f, 0.0f};
            const float half = (minDist - dist) * 0.5f;
            moveEnemy(a, d * half);
            moveEnemy(b, -d * half);
        }
    }
}

void GameApp::updateEnemyAiOne(Enemy& enemy, float dt) {
    if (!enemy.alive) {
        return;
    }

    if (enemy.hitFlashTimer > 0.0f) {
        enemy.hitFlashTimer = std::max(0.0f, enemy.hitFlashTimer - dt);
    }
    if (enemy.windupFlashTimer > 0.0f) {
        enemy.windupFlashTimer = std::max(0.0f, enemy.windupFlashTimer - dt);
    }
    if (enemy.riseTimer > 0.0f) {
        enemy.riseTimer = std::max(0.0f, enemy.riseTimer - dt);
        return; // still climbing out of the ink
    }
    if (enemy.attackCooldown > 0.0f) {
        enemy.attackCooldown = std::max(0.0f, enemy.attackCooldown - dt);
    }
    enemy.repathTimer -= dt;

    const EnemyArchetype& arch = archetype(enemy);
    const nu::Vec3 playerPos = character().position();
    const float dist = flatDistance(enemy.position, playerPos);
    const float moveMul = enemyMoveMultiplier(enemy);

    if (!enemy.aggroed && dist <= enemy.aggroRadius) {
        enemy.aggroed = true;
        enemy.ai = EnemyAiState::Aggro;
    }

    if (enemy.windingUp) {
        faceToward(enemy, flatDir(enemy.position, playerPos), dt);
        enemy.windupTimer -= dt;
        if (enemy.windupTimer <= 0.0f) {
            enemy.windingUp = false;
            enemy.windupTimer = 0.0f;
            switch (arch.attack) {
            case EnemyAttack::RangedSpit:
                spawnEnemySpit(enemy);
                break;
            }
            enemy.attackCooldown = arch.attackInterval;
        }
        return;
    }

    if (enemy.ai == EnemyAiState::Roam) {
        enemy.roamRetargetTimer -= dt;
        if (enemy.roamRetargetTimer <= 0.0f || flatDistance(enemy.position, enemy.roamTarget) < 0.4f) {
            pickEnemyRoamTarget(enemy);
        }
        const nu::Vec3 dir = flatDir(enemy.position, enemy.roamTarget);
        moveEnemy(enemy, dir * (arch.roamSpeed * moveMul * dt));
        faceToward(enemy, dir, dt);
        return;
    }

    const float rangeError = dist - arch.desiredRange;
    if (rangeError > 0.35f) {
        steerTo(enemy, playerPos); // around walls and up ramps, not straight into them
        followPath(enemy, arch.chaseSpeed * moveMul, dt);
    } else if (rangeError < -0.35f) {
        nu::Vec3 dir = -flatDir(enemy.position, playerPos) + separationPush(enemy) * kSeparationWeight;
        dir = glm::length(dir) > 1.0e-4f ? glm::normalize(dir) : dir;
        moveEnemy(enemy, dir * (arch.retreatSpeed * moveMul * dt));
        faceToward(enemy, flatDir(enemy.position, playerPos), dt);
    } else {
        const nu::Vec3 push = separationPush(enemy);
        if (glm::length(push) > 1.0e-3f) {
            moveEnemy(enemy, glm::normalize(push) * (arch.retreatSpeed * moveMul * dt));
        }
        faceToward(enemy, flatDir(enemy.position, playerPos), dt);
    }

    if (dist <= arch.attackRange && enemy.attackCooldown <= 0.0f) {
        beginEnemyWindup(enemy);
    }
}

void GameApp::updateEnemyAi(float dt) {
    aiPathBudget_ = kPathBudgetPerTick;
    for (Enemy& enemy : enemies_) {
        updateEnemyAiOne(enemy, dt);
    }
    separateEnemies();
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
    }
}

} // namespace nine
