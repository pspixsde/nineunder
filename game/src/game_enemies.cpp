// Enemies: spawning from the map, roam / aggro AI, wind-up, spit, death.
#include "game_app.hpp"

#include "game_constants.hpp"
#include "game_math.hpp"
#include "arena_dressing.hpp"
#include "arena_greybox.hpp"
#include "procgen.hpp"
#include "props.hpp"
#include "ui/menus.hpp"
#include "ui/theme.hpp"
#include "nu/assets/texture_loader.hpp"
#include "nu/core/log.hpp"
#include "nu/core/paths.hpp"

#include <imgui.h>
#include <imgui_impl_vulkan.h>
#include <imgui_internal.h> // ImGui::GetHoveredID (menu hover sound)

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <iterator>
#include <limits>
#include <optional>

namespace nine {

const EnemyArchetype& GameApp::archetype(EnemyType type) const {
    return tuning_.enemies[static_cast<size_t>(type)];
}

float GameApp::enemyMoveMultiplier(const Enemy& enemy) const {
    for (const ScorchZone& z : scorchZones_) {
        if (flatDistance(enemy.position, z.position) <= z.radius && std::abs(enemy.position.y - z.position.y) < 1.0f) {
            return tuning_.abilities.scorch.enemySlow;
        }
    }
    return 1.0f;
}

void GameApp::syncEnemiesFromMap() {
    enemies_.clear();
    for (const MapObject& obj : arenaMap_.objects) {
        if (obj.kind != MapObjectKind::Imp) {
            continue;
        }
        const EnemyArchetype& arch = archetype(EnemyType::Imp);
        Enemy enemy{};
        enemy.type = EnemyType::Imp;
        enemy.spawnPosition = obj.position;
        enemy.position = obj.position;
        enemy.roamTarget = obj.position;
        enemy.aggroRadius = obj.aggroRadius > 0.5f ? obj.aggroRadius : arch.aggroRadius;
        enemy.maxHp = arch.maxHp;
        enemy.hp = enemy.maxHp;
        enemy.attackCooldown = arch.firstAttackDelay;
        pickEnemyRoamTarget(enemy);
        enemies_.push_back(enemy);
    }
}

void GameApp::pickEnemyRoamTarget(Enemy& enemy) {
    // A walkable spot near home on the same level (a few tries; else stay put for a while).
    std::uniform_real_distribution<float> dist(-6.0f, 6.0f);
    enemy.roamTarget = enemy.position;
    for (int attempt = 0; attempt < 8; ++attempt) {
        const nu::Vec3 p = arena_.island.clampInside(enemy.spawnPosition + nu::Vec3{dist(rng_), 0.0f, dist(rng_)}, 1.0f);
        if ((!nav_.valid() || nav_.isWalkable({p.x, p.z})) &&
            std::abs(terrain_.surfaceHeight(p) - terrain_.surfaceHeight(enemy.spawnPosition)) < 0.5f) {
            enemy.roamTarget = p;
            break;
        }
    }
    enemy.roamRetargetTimer = std::uniform_real_distribution<float>(2.5f, 4.5f)(rng_);
}

void GameApp::killEnemy(Enemy& enemy) {
    if (!enemy.alive) {
        return;
    }
    enemy.hp = 0.0f;
    enemy.alive = false;
    enemy.aggroed = false;
    enemy.windingUp = false;
    enemy.windupTimer = 0.0f;
    enemy.windupFlashTimer = 0.0f;
    enemy.burnStacks.clear();
    run_.nox += tuning_.economy.noxPerKill;
    run_.pureNox += tuning_.economy.pureNoxPerKill;

    const EnemyArchetype& arch = archetype(enemy);
    sounds_.playAt(arch.deathSfx, enemy.position + nu::Vec3{0.0f, 1.0f, 0.0f});
    NU_GAME_INFO("{} died (+{} Nox, +{} Pure Nox)", arch.name, tuning_.economy.noxPerKill,
                 tuning_.economy.pureNoxPerKill);
}

void GameApp::beginEnemyWindup(Enemy& enemy) {
    if (!enemy.alive || enemy.windingUp) {
        return;
    }
    const EnemyArchetype& arch = archetype(enemy);
    enemy.windingUp = true;
    enemy.windupTimer = arch.windupDuration;
    enemy.windupFlashTimer = arch.windupFlashDuration;
    sounds_.playAt(arch.windupSfx, enemy.position + nu::Vec3{0.0f, 1.2f, 0.0f});
}

void GameApp::spawnEnemySpit(Enemy& enemy) {
    const EnemyArchetype& arch = archetype(enemy);
    const nu::Vec3 start = enemy.position + nu::Vec3{0.0f, 1.25f, 0.0f};
    const nu::Vec3 target = character().position() + nu::Vec3{0.0f, 0.3f, 0.0f}; // his chest
    const nu::Vec3 delta = target - start;
    const float horiz = std::sqrt(delta.x * delta.x + delta.z * delta.z);
    float t = std::max(0.25f, horiz / std::max(1.0f, arch.projectileSpeed * 0.9f));
    t = std::min(t, 1.25f);

    Projectile spit;
    spit.position = start;
    spit.velocity = {delta.x / t, (delta.y + 0.5f * arch.projectileGravity * t * t) / t, delta.z / t};
    spit.lifetime = t + 0.6f;
    spit.radius = arch.projectileRadius;
    spit.damage = arch.attackDamage;
    spit.gravity = arch.projectileGravity;
    spit.owner = ProjectileOwner::Enemy;
    projectiles_.push_back(spit);
    sounds_.playAt(arch.attackSfx, start);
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

    const EnemyArchetype& arch = archetype(enemy);
    const nu::Vec3 playerPos = character().position();
    const float dist = flatDistance(enemy.position, playerPos);
    const float moveMul = enemyMoveMultiplier(enemy);

    if (!enemy.aggroed && dist <= enemy.aggroRadius) {
        enemy.aggroed = true;
        enemy.ai = EnemyAiState::Aggro;
    }

    if (enemy.windingUp) {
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
        moveEnemy(enemy, flatDir(enemy.position, enemy.roamTarget) * (arch.roamSpeed * moveMul * dt));
        return;
    }

    const float rangeError = dist - arch.desiredRange;
    if (std::abs(rangeError) > 0.35f) {
        const nu::Vec3 toward = flatDir(enemy.position, playerPos);
        const nu::Vec3 moveDir = rangeError > 0.0f ? toward : -toward;
        const float speed = rangeError > 0.0f ? arch.chaseSpeed : arch.retreatSpeed;
        moveEnemy(enemy, moveDir * (speed * moveMul * dt));
    }

    if (dist <= arch.attackRange && enemy.attackCooldown <= 0.0f) {
        beginEnemyWindup(enemy);
    }
}

void GameApp::updateEnemyAi(float dt) {
    for (Enemy& enemy : enemies_) {
        updateEnemyAiOne(enemy, dt);
    }
}

} // namespace nine
