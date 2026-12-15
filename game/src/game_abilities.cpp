// Scoriath's kit: fire, Q, dash, barrier, ultimate, reload; cooldowns and ability input.
#include "game_app.hpp"

#include "game_constants.hpp"
#include "game_math.hpp"
#include "kit_math.hpp"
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
    if (dashActive()) {
        character().setMoveSpeedMultiplier(dashSpeedNow() / kPlayerRunSpeed); // ink does not slow a dash
        return;
    }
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
    const DashTuning& d = tuning_.abilities.dash;
    player_.dashCooldown = d.cooldown;

    // A sprint, not a blink (PLAYTEST #13): updateDash drives him for d.duration seconds. He
    // starts toward his aim (or, with Directional Dash, the way he is moving) and can steer.
    const nu::Vec3 start = character().position();
    player_.dashDir = run_.skills.minorDashSteer ? playerFlatMoveDir() : playerFlatForward();
    player_.dashTimer = std::max(0.05f, d.duration);
    player_.dashStart = start;
    player_.dashLastPos = start;
    player_.dashExpected = 0.0f;
    player_.dashBlockedTicks = 0;
    player_.dashScorchDistance = 0.0f;
    layScorch(start);
    sounds_.play(Sfx::Dash);
    playerAnim_.trigger(PlayerAction::Dash, player_.dashDir, player_.dashTimer);

    if (run_.skills.majorDashSpeed) {
        player_.dashSpeedTimer = d.speedBuffDuration;
    }
}

float GameApp::dashSpeedNow() const {
    const DashTuning& d = tuning_.abilities.dash;
    const float progress = 1.0f - player_.dashTimer / std::max(0.05f, d.duration);
    constexpr float kEaseFrom = 0.7f;
    const float ease = std::clamp((progress - kEaseFrom) / (1.0f - kEaseFrom), 0.0f, 1.0f);
    return d.speed + (kPlayerRunSpeed - d.speed) * ease;
}

void GameApp::layScorch(const nu::Vec3& at) {
    ScorchZone zone;
    zone.position = at;
    zone.position.y = terrain_.surfaceHeight(at) + 0.02f;
    zone.radius = tuning_.abilities.scorch.radius;
    zone.remaining = tuning_.abilities.scorch.duration;
    scorchZones_.push_back(zone);
}

void GameApp::endDash(const char* why) {
    const nu::Vec3 pos = character().position();
    NU_GAME_INFO("Dash ended ({}) after {:.1f} m", why,
                 glm::length(nu::Vec2{pos.x - player_.dashStart.x, pos.z - player_.dashStart.z}));
    player_.dashTimer = 0.0f;
    player_.dashBlockedTicks = 0;
    moveOverride_.reset();
}

void GameApp::updateDash(float dt) {
    if (!dashActive()) {
        moveOverride_.reset();
        return;
    }
    const DashTuning& d = tuning_.abilities.dash;
    const nu::Vec3 pos = character().position();
    const float moved = glm::length(nu::Vec2{pos.x - player_.dashLastPos.x, pos.z - player_.dashLastPos.z});

    // A wall (or a column) stopped him: he covered far less than the dash should have.
    if (player_.dashExpected > 0.0f && moved < 0.35f * player_.dashExpected) {
        if (++player_.dashBlockedTicks >= 2) {
            endDash("blocked");
            return;
        }
    } else {
        player_.dashBlockedTicks = 0;
    }

    // Scorch where he passed (PLAYTEST #13 keeps the trail), embers at his heels.
    constexpr float kScorchSpacing = 0.8f;
    player_.dashScorchDistance += moved;
    if (player_.dashScorchDistance >= kScorchSpacing) {
        player_.dashScorchDistance -= kScorchSpacing;
        layScorch(pos);
    }
    std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
    const nu::Vec3 feet = pos - nu::Vec3{0.0f, kPlayerFootOffset - 0.15f, 0.0f};
    for (int i = 0; i < 2; ++i) {
        TrailParticle p;
        p.position = feet + nu::Vec3{unit(rng_) * 0.35f, 0.2f + 0.3f * (unit(rng_) + 1.0f), unit(rng_) * 0.35f};
        p.lifetime = 0.35f + 0.15f * unit(rng_);
        p.scale = 0.1f + 0.04f * unit(rng_);
        trailParticles_.push_back(p);
    }

    player_.dashTimer = std::max(0.0f, player_.dashTimer - dt);
    if (player_.dashTimer <= 0.0f) {
        endDash("done");
        return;
    }

    // Steer: toward the move keys if held, else toward where the camera looks; capped turn rate.
    const bool steering = glm::length(input().moveAxis()) >= 0.15f;
    nu::Vec3 want = steering ? playerFlatMoveDir() : playerFlatForward();
    if (devSteer_ != 0.0f) { // `--autoability dashleft / dashright`
        const nu::Vec3 fwd = playerFlatForward();
        want = glm::normalize(fwd + devSteer_ * glm::normalize(glm::cross(fwd, nu::Vec3{0.0f, 1.0f, 0.0f})));
    }
    player_.dashDir = rotateToward(player_.dashDir, want, glm::radians(d.turnRate) * dt);

    // Stop at the shore (Inkin) or the cliff instead of running off the island.
    const nu::Vec3 ahead = pos + player_.dashDir * 0.6f;
    if (!arena_.island.walkable({ahead.x, ahead.z}, 0.5f, exitOpen())) {
        endDash("shore");
        return;
    }

    moveOverride_ = player_.dashDir;
    player_.dashLastPos = pos;
    player_.dashExpected = dashSpeedNow() * dt;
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

void GameApp::runDevAbilityPlan(float dt) {
    if (devAbilityPlan_.empty()) {
        return;
    }
    devPlayTime_ += dt;
    if (!dashActive()) {
        devSteer_ = 0.0f;
    }
    for (auto it = devAbilityPlan_.begin(); it != devAbilityPlan_.end();) {
        if (it->at > devPlayTime_) {
            ++it;
            continue;
        }
        NU_GAME_INFO("autoability: {} at {:.2f}s", it->ability, devPlayTime_);
        if (it->ability == "q") {
            tryMeleeAttack();
        } else if (it->ability == "dash" || it->ability == "dashleft" || it->ability == "dashright") {
            tryDash();
            devSteer_ = it->ability == "dashleft" ? -1.0f : it->ability == "dashright" ? 1.0f : 0.0f;
        } else if (it->ability == "barrier") {
            tryBarrier();
        } else if (it->ability == "ult") {
            tryUltimate();
        }
        it = devAbilityPlan_.erase(it);
    }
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
    runDevAbilityPlan(dt);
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
