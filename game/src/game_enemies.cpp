// Enemies: spawning from the map, wind-up, spit, death. Decisions and movement: game_enemy_ai.cpp.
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
    enemyAnim_.reset();
    enemies_.clear();
    const auto spawn = [&](EnemyType type, nu::Vec3 position, float aggroRadius) {
        const EnemyArchetype& arch = archetype(type);
        Enemy enemy{};
        enemy.type = type;
        enemy.spawnPosition = position;
        enemy.position = position;
        enemy.roamTarget = position;
        enemy.aggroRadius = aggroRadius > 0.5f ? aggroRadius : arch.aggroRadius;
        enemy.maxHp = arch.maxHp;
        enemy.hp = enemy.maxHp;
        enemy.attackCooldown = arch.firstAttackDelay;
        pickEnemyRoamTarget(enemy);
        enemies_.push_back(enemy);
    };
    if (testEnemy_) {
        spawn(*testEnemy_, {0.0f, 0.0f, -5.0f}, 0.0f);
        return;
    }
    for (const MapObject& obj : arenaMap_.objects) {
        if (isEnemyKind(obj.kind)) {
            spawn(enemyTypeOf(obj.kind), obj.position, obj.aggroRadius);
        }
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
    enemy.deathTime = 0.0f;
    enemy.aggroed = false;
    enemy.windingUp = false;
    enemy.windupTimer = 0.0f;
    enemy.windupFlashTimer = 0.0f;
    enemy.burnStacks.clear();

    // Once the first sentry falls the others hunt him, including the Imp on the far terrace.
    if (run_.wave == 0) {
        for (Enemy& other : enemies_) {
            if (other.alive && !other.aggroed) {
                other.aggroed = true;
                other.ai = EnemyAiState::Chase;
            }
        }
    }

    if (enemy.type == EnemyType::Warden) {
        for (Enemy& other : enemies_) {
            if (other.alive && other.type == EnemyType::Warden) {
                enrageSurvivor(other);
                NU_GAME_INFO("The surviving Warden is enraged");
            }
        }
    }

    // Kills give XP; levels give Nox (PLAYTEST #18).
    const EnemyArchetype& arch = archetype(enemy);
    sounds_.playAt(arch.deathSfx, enemy.position + nu::Vec3{0.0f, 1.0f, 0.0f});
    const ProgressionGain gain = addXp(run_, arch.xp, tuning_.economy);
    NU_GAME_INFO("{} died (+{} XP: level {}, {}/{} XP)", arch.name, arch.xp, run_.level, run_.xp,
                 xpToNextLevel(run_.level, tuning_.economy));
    if (gain.levels > 0) {
        onLevelUp(gain);
    }
}

void GameApp::onLevelUp(const ProgressionGain& gain) {
    NU_GAME_INFO("Level up: level {} (+{} Nox, +{} Pure Nox; wallet {} Nox, {} Pure Nox)", run_.level, gain.nox,
                 gain.pureNox, run_.nox, run_.pureNox);
    sounds_.play(Sfx::LevelUp);
    levelToastTimer_ = kLevelToastSeconds;
    levelToastLevel_ = run_.level;
    if (gain.pureNox > 0) {
        std::snprintf(levelToastSub_, sizeof(levelToastSub_), "+%d Nox  \xC2\xB7  +%d Pure Nox", gain.nox, gain.pureNox);
    } else {
        std::snprintf(levelToastSub_, sizeof(levelToastSub_), "+%d Nox", gain.nox);
    }

    // Embers burst off him and drift up.
    std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
    const nu::Vec3 chest = character().position();
    for (int i = 0; i < 48 && impactParticles_.size() < 400; ++i) {
        const float a = static_cast<float>(i) * 0.1309f * 2.0f + 0.3f * unit(rng_);
        const nu::Vec3 out{std::cos(a), 0.0f, std::sin(a)};
        ImpactParticle p;
        p.position = chest + out * 0.4f + nu::Vec3{0.0f, 0.6f * unit(rng_), 0.0f};
        p.velocity = out * (1.5f + 1.2f * (unit(rng_) + 1.0f)) + nu::Vec3{0.0f, 4.0f + 2.0f * (unit(rng_) + 1.0f), 0.0f};
        p.lifetime = 0.8f + 0.3f * unit(rng_);
        p.scale = 0.08f + 0.03f * unit(rng_);
        impactParticles_.push_back(p);
    }
}

void GameApp::beginEnemyWindup(Enemy& enemy) {
    if (!enemy.alive || enemy.windingUp) {
        return;
    }
    const EnemyArchetype& arch = archetype(enemy);
    if (enemy.type == EnemyType::Warden) {
        // The second axe can start to rise as the first is being pulled out of the ground.
        for (const Enemy& other : enemies_) {
            if (&other != &enemy && other.type == EnemyType::Warden && other.alive &&
                (other.windingUp || other.ai == EnemyAiState::Lunge)) {
                return;
            }
        }
        enemy.warden.blow = enemy.warden.sweepNext ? AxeBlow::Sweep : AxeBlow::Chop;
        enemy.warden.sweepNext = !enemy.warden.sweepNext;
    }
    enemy.windingUp = true;
    enemy.windupTimer = windupSeconds(enemy, arch);
    enemy.windupFlashTimer = arch.windupFlashDuration;
    sounds_.playAt(arch.windupSfx, enemy.position + nu::Vec3{0.0f, 2.0f * arch.halfHeight - 0.4f, 0.0f});
}

void GameApp::spawnEnemySpit(Enemy& enemy) {
    const EnemyArchetype& arch = archetype(enemy);
    enemy.spitTimer = kSpitRecoil;
    const nu::Vec3 mouth = enemyAnim_.spitOrigin(enemy.position, enemy.yaw);
    const nu::Vec3 start = stoneBeforeMouth(enemy.position, mouth).value_or(mouth);
    const nu::Vec3 target = character().position() + nu::Vec3{0.0f, 0.3f, 0.0f}; // his chest
    const ShotArc arc = launchArc(start, target, arch.projectileSpeed, arch.projectileGravity);

    Projectile spit;
    spit.position = start;
    spit.velocity = arc.velocity;
    spit.lifetime = arc.time + 0.6f;
    spit.radius = arch.projectileRadius;
    spit.damage = arch.attackDamage;
    spit.gravity = arch.projectileGravity;
    spit.owner = ProjectileOwner::Enemy;
    spit.source = static_cast<int>(&enemy - enemies_.data()); // Returning Fire throws it back
    spit.seed = std::uniform_real_distribution<float>(0.0f, 40.0f)(rng_);
    projectiles_.push_back(spit);
    sludge_.retch(start, glm::normalize(arc.velocity));
    sounds_.playAt(arch.attackSfx, start);
}

void GameApp::droolSludge(float dt) {
    for (size_t i = 0; i < enemies_.size(); ++i) {
        const Enemy& e = enemies_[i];
        if (!e.alive || e.riseTimer > 0.0f || archetype(e).attack != EnemyAttack::RangedSpit) {
            continue;
        }
        const float heave = e.windingUp ? 1.0f - e.windupTimer / std::max(archetype(e).windupDuration, 0.001f) : 0.0f;
        sludge_.drool(enemyAnim_.mouth(i), nu::Vec3{std::sin(e.yaw), 0.0f, std::cos(e.yaw)}, heave, dt);
    }
}

} // namespace nine
