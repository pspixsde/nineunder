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

float GameApp::impMoveMultiplier(const ImpEnemy& imp) const {
    for (const ScorchZone& z : scorchZones_) {
        if (flatDistance(imp.position, z.position) <= z.radius) {
            return 0.5f;
        }
    }
    return 1.0f;
}

void GameApp::syncImpsFromMap() {
    imps_.clear();
    for (const MapObject& obj : arenaMap_.objects) {
        if (obj.kind != MapObjectKind::Imp) {
            continue;
        }
        ImpEnemy imp{};
        imp.spawnPosition = obj.position;
        imp.position = obj.position;
        imp.roamTarget = obj.position;
        imp.aggroRadius = obj.aggroRadius > 0.5f ? obj.aggroRadius : 16.0f;
        imp.hp = imp.maxHp;
        imp.attackCooldown = 0.6f;
        pickImpRoamTarget(imp);
        imps_.push_back(imp);
    }
}

void GameApp::pickImpRoamTarget(ImpEnemy& imp) {
    std::uniform_real_distribution<float> dist(-6.0f, 6.0f);
    imp.roamTarget = arena_.island.clampInside(imp.spawnPosition + nu::Vec3{dist(rng_), 0.0f, dist(rng_)}, 1.0f);
    imp.roamRetargetTimer = std::uniform_real_distribution<float>(2.5f, 4.5f)(rng_);
}

void GameApp::killImp(ImpEnemy& imp) {
    if (!imp.alive) {
        return;
    }
    imp.hp = 0.0f;
    imp.alive = false;
    imp.aggroed = false;
    imp.windingUp = false;
    imp.windupTimer = 0.0f;
    imp.windupFlashTimer = 0.0f;
    imp.burnStacks.clear();
    ++nox_;
    ++pureNox_;

    sounds_.playAt(Sfx::ImpDeath, imp.position + nu::Vec3{0.0f, 1.0f, 0.0f});
    NU_GAME_INFO("Imp died (+1 Nox, +1 Pure Nox)");
}

void GameApp::beginImpWindup(ImpEnemy& imp) {
    if (!imp.alive || imp.windingUp) {
        return;
    }
    imp.windingUp = true;
    imp.windupTimer = kImpWindupDuration;
    imp.windupFlashTimer = kImpWindupFlashDuration;
    sounds_.playAt(Sfx::ImpWindup, imp.position + nu::Vec3{0.0f, 1.2f, 0.0f});
}

void GameApp::spawnImpSpit(ImpEnemy& imp) {
    const nu::Vec3 start = imp.position + nu::Vec3{0.0f, 1.25f, 0.0f};
    const nu::Vec3 target = character().position() + nu::Vec3{0.0f, 0.3f, 0.0f}; // his chest
    const nu::Vec3 delta = target - start;
    const float horiz = std::sqrt(delta.x * delta.x + delta.z * delta.z);
    float t = std::max(0.25f, horiz / std::max(1.0f, kImpSpitSpeed * 0.9f));
    t = std::min(t, 1.25f);

    Projectile spit;
    spit.position = start;
    spit.velocity = {delta.x / t, (delta.y + 0.5f * kImpSpitGravity * t * t) / t, delta.z / t};
    spit.lifetime = t + 0.6f;
    spit.radius = 0.22f;
    spit.damage = kImpSpitDamage;
    spit.gravity = kImpSpitGravity;
    spit.owner = ProjectileOwner::Imp;
    projectiles_.push_back(spit);
    sounds_.playAt(Sfx::ImpSpit, start);
}

void GameApp::updateImpAiOne(ImpEnemy& imp, float dt) {
    if (!imp.alive) {
        return;
    }

    if (imp.hitFlashTimer > 0.0f) {
        imp.hitFlashTimer = std::max(0.0f, imp.hitFlashTimer - dt);
    }
    if (imp.windupFlashTimer > 0.0f) {
        imp.windupFlashTimer = std::max(0.0f, imp.windupFlashTimer - dt);
    }
    if (imp.riseTimer > 0.0f) {
        imp.riseTimer = std::max(0.0f, imp.riseTimer - dt);
        return; // still climbing out of the ink
    }
    if (imp.attackCooldown > 0.0f) {
        imp.attackCooldown = std::max(0.0f, imp.attackCooldown - dt);
    }

    const nu::Vec3 playerPos = character().position();
    const float dist = flatDistance(imp.position, playerPos);
    const float moveMul = impMoveMultiplier(imp);

    if (!imp.aggroed && dist <= imp.aggroRadius) {
        imp.aggroed = true;
        imp.ai = ImpAiState::Aggro;
    }

    if (imp.windingUp) {
        imp.windupTimer -= dt;
        if (imp.windupTimer <= 0.0f) {
            imp.windingUp = false;
            imp.windupTimer = 0.0f;
            spawnImpSpit(imp);
            imp.attackCooldown = kImpAttackInterval;
        }
        return;
    }

    if (imp.ai == ImpAiState::Roam) {
        imp.roamRetargetTimer -= dt;
        if (imp.roamRetargetTimer <= 0.0f || flatDistance(imp.position, imp.roamTarget) < 0.4f) {
            pickImpRoamTarget(imp);
        }
        imp.position += flatDir(imp.position, imp.roamTarget) * (kImpRoamSpeed * moveMul * dt);
        keepImpOnGround(imp);
        return;
    }

    const float rangeError = dist - kImpDesiredRange;
    if (std::abs(rangeError) > 0.35f) {
        const nu::Vec3 toward = flatDir(imp.position, playerPos);
        const nu::Vec3 moveDir = rangeError > 0.0f ? toward : -toward;
        const float speed = rangeError > 0.0f ? kImpChaseSpeed : kImpRetreatSpeed;
        imp.position += moveDir * (speed * moveMul * dt);
        keepImpOnGround(imp);
    }

    if (dist <= kImpAttackRange && imp.attackCooldown <= 0.0f) {
        beginImpWindup(imp);
    }
}

void GameApp::updateImpAi(float dt) {
    for (ImpEnemy& imp : imps_) {
        updateImpAiOne(imp, dt);
    }
}

} // namespace nine
