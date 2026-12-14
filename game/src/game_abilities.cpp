// Scoriath's kit: fire, Q, dash, barrier, ultimate, reload; cooldowns and ability input.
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

bool GameApp::barrierActive() const {
    return player_.barrierTimer > 0.0f && player_.barrierHp > 0.0f;
}

bool GameApp::ultActive() const {
    return player_.ultTimer > 0.0f;
}

float GameApp::currentFireInterval() const {
    return ultActive() ? tuning_.abilities.ultimate.fireInterval : tuning_.player.fireball.interval;
}

float GameApp::currentReloadDuration() const {
    return ultActive() ? tuning_.abilities.ultimate.reloadDuration : tuning_.player.reloadDuration;
}

float GameApp::currentFireDamage() const {
    return ultActive() ? tuning_.abilities.ultimate.fireballDamage : tuning_.player.fireball.damage;
}

void GameApp::updatePlayerMoveSpeed() {
    float mul = 1.0f;
    if (playerInInkPool()) {
        mul *= tuning_.player.inkPoolSlow;
    }
    if (player_.dashSpeedTimer > 0.0f) {
        mul *= tuning_.abilities.dash.speedBuffMul;
    }
    character().setMoveSpeedMultiplier(mul);
}

void GameApp::tryFireProjectile() {
    if (player_.fireCooldown > 0.0f || player_.reloading) {
        return;
    }

    // Over-the-shoulder camera: fire from the shoulder toward what the crosshair is on, not
    // parallel to the camera ray.
    const nu::Vec3 camFwd = camera().forward();
    if (glm::dot(camFwd, camFwd) < 1.0e-6f) {
        return;
    }
    const nu::Vec3 aimPoint = crosshairAimPoint();
    const nu::Vec3 shoulder = character().position() + nu::Vec3{0.0f, kPlayerShoulderAboveCenter, 0.0f};
    nu::Vec3 dir = aimPoint - shoulder;
    if (glm::dot(dir, dir) < 1.0e-4f) {
        dir = camFwd;
    }
    dir = glm::normalize(dir);

    Projectile proj;
    proj.position = shoulder + dir * 0.8f;
    proj.velocity = dir * tuning_.player.fireball.speed;
    proj.lifetime = tuning_.player.fireball.lifetime;
    proj.damage = currentFireDamage();
    proj.owner = ProjectileOwner::Player;
    proj.appliesBurn = ultActive();
    projectiles_.push_back(proj);

    player_.fireCooldown = currentFireInterval();
    sounds_.play(Sfx::FireballCast);
    playerAnim_.trigger(PlayerAction::Cast);
    ++player_.shotsInClip;
    if (player_.shotsInClip >= tuning_.player.clipSize) {
        player_.reloading = true;
        player_.reloadTimer = currentReloadDuration();
        player_.shotsInClip = 0;
        sounds_.play(Sfx::Reload);
        playerAnim_.trigger(PlayerAction::Reload, nu::Vec3{0.0f}, player_.reloadTimer);
    }
}

void GameApp::tryMeleeAttack() {
    if (player_.meleeCooldown > 0.0f) {
        return;
    }
    player_.meleeCooldown = tuning_.abilities.melee.cooldown;

    const nu::Vec3 origin = character().position() + nu::Vec3{0.0f, 0.45f, 0.0f}; // chest height
    const nu::Vec3 forward = playerFlatForward();

    MeleeSlashVfx slash;
    slash.position = origin + forward * 1.1f;
    slash.forward = forward;
    meleeVfx_.push_back(slash);
    sounds_.play(Sfx::SlashSwing);
    playerAnim_.trigger(PlayerAction::Slash);
    bool hitSoundPlayed = false;

    for (Enemy& imp : enemies_) {
        if (!imp.alive || imp.riseTimer > 0.0f) {
            continue;
        }
        const float dist = flatDistance(origin, imp.position);
        if (dist > tuning_.abilities.melee.range || dist < 1.0e-3f ||
            std::abs(imp.position.y - (character().position().y - kPlayerFootOffset)) > kReachHeight) {
            continue; // out of reach, or on another level
        }
        const nu::Vec3 toFlat = flatDir(origin, imp.position);
        if (glm::dot(forward, toFlat) < tuning_.abilities.melee.coneCos) {
            continue;
        }
        damageEnemy(imp, tuning_.abilities.melee.damage, imp.position + nu::Vec3{0.0f, 1.2f, 0.0f}, ultActive());
        triggerHitFeel(true);
        if (imp.alive) {
            moveEnemy(imp, toFlat * tuning_.abilities.melee.knockback);
        }
        if (!hitSoundPlayed) {
            sounds_.playAt(Sfx::SlashHit, imp.position + nu::Vec3{0.0f, 1.0f, 0.0f});
            hitSoundPlayed = true;
        }
    }
}

void GameApp::tryDash() {
    if (player_.dashCooldown > 0.0f) {
        return;
    }
    player_.dashCooldown = tuning_.abilities.dash.cooldown;

    const nu::Vec3 dir = run_.skills.minorDashSteer ? playerFlatMoveDir() : playerFlatForward();
    const nu::Vec3 start = character().position();
    const nu::Vec3 end = dashDestination(start, dir);
    character().setPosition(end);
    lastStepPos_ = end; // no footstep burst from the teleport
    sounds_.play(Sfx::Dash);
    playerAnim_.trigger(PlayerAction::Dash, dir);

    if (run_.skills.majorDashSpeed) {
        player_.dashSpeedTimer = tuning_.abilities.dash.speedBuffDuration;
    }

    constexpr int kSegments = 8;
    for (int i = 0; i <= kSegments; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSegments);
        ScorchZone zone;
        zone.position = start + (end - start) * t;
        zone.position.y = terrain_.surfaceHeight(zone.position) + 0.02f;
        zone.radius = tuning_.abilities.scorch.radius;
        zone.remaining = tuning_.abilities.scorch.duration;
        scorchZones_.push_back(zone);
    }
}

void GameApp::tryBarrier() {
    if (player_.barrierCooldown > 0.0f || barrierActive()) {
        return;
    }
    player_.barrierCooldown = tuning_.abilities.barrier.cooldown;
    player_.barrierTimer = tuning_.abilities.barrier.duration;
    player_.barrierHp = run_.maxHp * tuning_.abilities.barrier.absorbFraction;
    sounds_.play(Sfx::BarrierUp);
    playerAnim_.trigger(PlayerAction::Barrier);
}

void GameApp::tryUltimate() {
    if (player_.ultCooldown > 0.0f || ultActive()) {
        return;
    }
    player_.ultCooldown = tuning_.abilities.ultimate.cooldown;
    player_.ultTimer = tuning_.abilities.ultimate.duration;
    NU_GAME_INFO("Ultimate started");
    sounds_.play(Sfx::UltStart);
    playerAnim_.trigger(PlayerAction::Ult);
    player_.reloading = false;
    player_.reloadTimer = 0.0f;
    player_.shotsInClip = 0;
}

void GameApp::tryReload() {
    if (player_.reloading || player_.shotsInClip <= 0) {
        return;
    }
    player_.reloading = true;
    player_.reloadTimer = currentReloadDuration();
    player_.shotsInClip = 0;
    sounds_.play(Sfx::Reload);
    playerAnim_.trigger(PlayerAction::Reload, nu::Vec3{0.0f}, player_.reloadTimer);
}

void GameApp::onBarrierExpired() {
    if (run_.skills.minorBarrierReload) {
        player_.reloading = false;
        player_.reloadTimer = 0.0f;
        player_.shotsInClip = 0;
    }
    if (run_.skills.majorBarrierNova) {
        triggerBarrierNova();
    }
}

void GameApp::triggerBarrierNova() {
    const nu::Vec3 origin = character().position();
    for (Enemy& imp : enemies_) {
        if (!imp.alive || imp.riseTimer > 0.0f) {
            continue;
        }
        if (flatDistance(origin, imp.position) > tuning_.abilities.barrier.novaRadius ||
            std::abs(imp.position.y - (origin.y - kPlayerFootOffset)) > kReachHeight) {
            continue;
        }
        const nu::Vec3 push = flatDir(origin, imp.position);
        damageEnemy(imp, tuning_.abilities.barrier.novaDamage, imp.position + nu::Vec3{0.0f, 1.0f, 0.0f}, false);
        if (imp.alive) {
            moveEnemy(imp, push * tuning_.abilities.barrier.novaKnockback);
        }
    }
    triggerHitFeel(true);
    sounds_.play(Sfx::BarrierNova);
}

void GameApp::updateCombat(float dt) {
    if (player_.fireCooldown > 0.0f) {
        player_.fireCooldown = std::max(0.0f, player_.fireCooldown - dt);
    }
    if (player_.meleeCooldown > 0.0f) {
        player_.meleeCooldown = std::max(0.0f, player_.meleeCooldown - dt);
    }
    if (player_.dashCooldown > 0.0f) {
        player_.dashCooldown = std::max(0.0f, player_.dashCooldown - dt);
    }
    if (player_.barrierCooldown > 0.0f) {
        player_.barrierCooldown = std::max(0.0f, player_.barrierCooldown - dt);
    }
    if (player_.ultCooldown > 0.0f) {
        player_.ultCooldown = std::max(0.0f, player_.ultCooldown - dt);
    }
    if (player_.dashSpeedTimer > 0.0f) {
        player_.dashSpeedTimer = std::max(0.0f, player_.dashSpeedTimer - dt);
    }
    if (player_.barrierTimer > 0.0f) {
        const bool wasActive = barrierActive();
        player_.barrierTimer = std::max(0.0f, player_.barrierTimer - dt);
        if (wasActive && (player_.barrierTimer <= 0.0f || player_.barrierHp <= 0.0f)) {
            sounds_.play(Sfx::BarrierBreak, player_.barrierHp <= 0.0f ? 1.0f : 0.45f); // softer when it just runs out
            player_.barrierTimer = 0.0f;
            player_.barrierHp = 0.0f;
            onBarrierExpired();
        }
    }
    if (player_.ultTimer > 0.0f) {
        player_.ultTimer = std::max(0.0f, player_.ultTimer - dt);
    }
    if (player_.damageFlash > 0.0f) {
        player_.damageFlash = std::max(0.0f, player_.damageFlash - dt);
    }
    hurtSoundCooldown_ = std::max(0.0f, hurtSoundCooldown_ - dt);

    if (player_.reloading) {
        player_.reloadTimer -= dt;
        if (player_.reloadTimer <= 0.0f) {
            player_.reloading = false;
            player_.reloadTimer = 0.0f;
            sounds_.play(Sfx::ReloadDone);
        }
    }

    if (freeCameraMode_) {
        return;
    }

    if (abilityInputLockout_ > 0.0f) {
        abilityInputLockout_ = std::max(0.0f, abilityInputLockout_ - dt);
        return;
    }
    if (requireFireRelease_ && !actionDown(Action::Fire)) {
        requireFireRelease_ = false;
    }
    devAutoFire_ = std::max(0.0f, devAutoFire_ - dt);
    if ((actionDown(Action::Fire) || devAutoFire_ > 0.0f) && !requireFireRelease_) {
        tryFireProjectile();
    }
    if (consumeActionPressed(Action::Fire) && player_.reloading) {
        sounds_.play(Sfx::EmptyClick);
    }
    if (consumeActionPressed(Action::Melee)) {
        tryMeleeAttack();
    }
    if (consumeActionPressed(Action::Dash)) {
        tryDash();
    }
    if (consumeActionPressed(Action::Barrier)) {
        tryBarrier();
    }
    if (consumeActionPressed(Action::Ultimate)) {
        tryUltimate();
    }
    if (consumeActionPressed(Action::Reload)) {
        tryReload();
    }
}

} // namespace nine
