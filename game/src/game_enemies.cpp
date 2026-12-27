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
    clearSwarm();
    clearVelmora();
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
        enemy.place = placeAt(arenaMap_, position);
        enemy.attackCooldown = arch.firstAttackDelay;
        pickEnemyRoamTarget(enemy);
        enemies_.push_back(enemy);
    };
    if (testBoth_) {
        spawn(EnemyType::Warden, {-4.0f, 0.0f, -5.0f}, 0.0f);
        spawn(EnemyType::Warden, {4.0f, 0.0f, -5.0f}, 0.0f);
        enemies_.back().warden.mirrored = enemies_.back().warden.sweepNext = true; // as they come out of the den
        return;
    }
    if (testEnemy_ == EnemyType::Nest) {
        spawnNest({0.0f, 0.0f, -11.0f}, 0.0f, -1);
        return;
    }
    if (testEnemy_ == EnemyType::Swarmer) { // one alone does not show what they do
        for (int i = 0; i < 5; ++i) {
            spawnSwarmer(-1, {1.6f * static_cast<float>(i - 2), 0.0f, -7.0f}, {0.0f, 0.0f, 1.0f}, 0.8f + 0.35f * static_cast<float>(i), true);
        }
        return;
    }
    if (testEnemy_) {
        spawn(*testEnemy_, {0.0f, 0.0f, -5.0f}, 0.0f);
        return;
    }
    for (const MapObject& obj : arenaMap_.objects) {
        if (isEnemyKind(obj.kind)) {
            spawn(enemyTypeOf(obj.kind), obj.position, obj.aggroRadius);
        }
    }
    if (inComb()) {
        for (const Comb::Dweller& d : comb_.dwellers()) {
            const nu::Vec3 at{d.at.x, terrain_.surfaceHeight(d.at), d.at.y};
            const auto type = std::find_if(tuning_.enemies.begin(), tuning_.enemies.end(), [&](const EnemyArchetype& a) { return d.kind == a.id; });
            if (type == tuning_.enemies.end()) {
                NU_LOG_WARN("Arena II: nobody is called '{}'", d.kind);
            } else if (d.kind == archetype(EnemyType::Nest).id) {
                spawnNest(at, d.yaw, placeAt(arenaMap_, at));
            } else {
                spawn(static_cast<EnemyType>(type - tuning_.enemies.begin()), at, 0.0f);
                enemies_.back().yaw = d.yaw;
            }
        }
        spawnVelmora();
    }
}

void GameApp::pickEnemyRoamTarget(Enemy& enemy) {
    // A walkable spot near home on the same level and straight ahead of it (a few tries; else stay put for a while).
    const float radius = archetype(enemy).roamRadius;
    std::uniform_real_distribution<float> dist(-radius, radius);
    enemy.roamTarget = enemy.position;
    for (int attempt = 0; attempt < 8; ++attempt) {
        const nu::Vec3 p = arena_.island.clampInside(enemy.spawnPosition + nu::Vec3{dist(rng_), 0.0f, dist(rng_)}, 1.0f);
        if ((!nav_.valid() || (nav_.isWalkable({p.x, p.z}) && walkableLine(nav_, {enemy.position.x, enemy.position.z}, {p.x, p.z}))) &&
            nearPlace(enemy.place, p, 0.0f) &&
            std::abs(terrain_.surfaceHeight(p) - terrain_.surfaceHeight(enemy.spawnPosition)) < 0.5f) {
            enemy.roamTarget = p;
            break;
        }
    }
    enemy.roamRetargetTimer = flatDistance(enemy.position, enemy.roamTarget) / archetype(enemy).roamSpeed +
                              std::uniform_real_distribution<float>(1.0f, 3.5f)(rng_);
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
    enemy.scavenging.prop = -1;

    if (enemy.flies()) {
        killSwarmer(enemy.swarm, rng_);
    }
    alarmPack(enemy); // once the first falls, the others hunt him
    curseOnKill(enemy);

    if (enemy.type == EnemyType::Warden) {
        dropLantern(enemy.warden);
        loseSnare(enemy);
        if (wardensDefeated(enemies_)) { // what is still in the air goes out with them
            for (Projectile& shot : projectiles_) {
                shot.lifetime = shot.flame ? 0.0f : shot.lifetime;
            }
        }
        for (Enemy& other : enemies_) {
            if (other.alive && other.type == EnemyType::Warden) {
                loseSnare(other);
                enrageSurvivor(other);
                NU_GAME_INFO("The surviving Warden is enraged");
            }
        }
    }

    // Kills give XP; levels give Nox (PLAYTEST #18).
    const EnemyArchetype& arch = archetype(enemy);
    sounds_.playAt(arch.deathSfx, enemy.position + nu::Vec3{0.0f, 1.0f, 0.0f});
    const int xp = enemy.flies() && !enemy.swarm.pays ? 0 : arch.xp; // a nest makes more of them for ever
    if (xp > 0) {
        releaseXp(xp, static_cast<int>(&enemy - enemies_.data()), enemy.type == EnemyType::Velmora ? enemy.position + nu::Vec3{0.0f, 0.0f, 9.0f} : enemy.position);
    }
    const ProgressionGain gain = addXp(run_, xp, tuning_.economy);
    NU_GAME_INFO("{} died (+{} XP: level {}, {}/{} XP)", arch.name, xp, run_.level, run_.xp,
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
    const nu::Vec3 target = quarry(enemy) + nu::Vec3{0.0f, 0.3f, 0.0f}; // his chest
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
        if (!e.alive || e.riseTimer > 0.0f || e.halted > 0.0f || archetype(e).attack != EnemyAttack::RangedSpit) {
            continue;
        }
        const float heave = e.windingUp ? 1.0f - e.windupTimer / std::max(archetype(e).windupDuration, 0.001f) : 0.0f;
        sludge_.drool(enemyAnim_.mouth(i), nu::Vec3{std::sin(e.yaw), 0.0f, std::cos(e.yaw)}, heave, dt);
    }
}

} // namespace nine
