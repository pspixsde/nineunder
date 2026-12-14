// Damage, hit feel, projectiles, scorch / burn ticks, VFX and damage numbers.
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

void GameApp::spawnDamageNumber(const nu::Vec3& worldPos, float amount) {
    if (!settings_.showDamageNumbers) {
        return;
    }
    DamageNumber dn;
    dn.worldPos = worldPos;
    dn.amount = amount;
    damageNumbers_.push_back(dn);
}

void GameApp::triggerHitFeel(bool heavy) {
    hitMarker_ = 1.0f;
    hitstopTimer_ = std::max(hitstopTimer_, heavy ? tuning_.feel.hitstopHeavy : tuning_.feel.hitstopLight);
    const float kick = heavy ? tuning_.feel.cameraKickHeavy : tuning_.feel.cameraKickLight;
    camera().pitch = std::clamp(camera().pitch - kick, -89.0f, 89.0f);
    cameraKickPitch_ = kick;
    camera().update();
}

void GameApp::updateHitFeel(float dt) {
    if (hitstopTimer_ > 0.0f) {
        hitstopTimer_ = std::max(0.0f, hitstopTimer_ - dt);
    }
    if (cameraKickPitch_ > 0.001f) {
        const float recover = std::min(cameraKickPitch_, cameraKickPitch_ * dt * 14.0f + dt * 2.0f);
        camera().pitch = std::clamp(camera().pitch + recover, -89.0f, 89.0f);
        cameraKickPitch_ = std::max(0.0f, cameraKickPitch_ - recover);
        camera().update();
    }
}

void GameApp::damageEnemy(Enemy& imp, float amount, const nu::Vec3& hitPos, bool applyBurn) {
    if (!imp.alive || imp.riseTimer > 0.0f) {
        return;
    }
    imp.hp = std::max(0.0f, imp.hp - amount);
    imp.hitFlashTimer = tuning_.feel.hitFlash;
    spawnDamageNumber(hitPos + nu::Vec3{0.0f, 0.35f, 0.0f}, amount);

    if (applyBurn) {
        imp.burnStacks.push_back(tuning_.abilities.burn.duration);
    }

    // Damage always aggroes, even outside aggro radius.
    if (!imp.aggroed) {
        imp.aggroed = true;
        imp.ai = EnemyAiState::Aggro;
    }

    if (imp.hp <= 0.0f) {
        killEnemy(imp);
    }
}

void GameApp::damagePlayer(float amount, const nu::Vec3& hitPos) {
    if (!isSimulating()) {
        return;
    }
    run_.hp = std::max(0.0f, run_.hp - amount);
    player_.damageFlash = std::max(player_.damageFlash, 0.45f);
    spawnDamageNumber(hitPos + nu::Vec3{0.0f, 0.5f, 0.0f}, amount);
    if (run_.hp > 0.0f && hurtSoundCooldown_ <= 0.0f) {
        sounds_.play(Sfx::PlayerHurt);
        hurtSoundCooldown_ = 0.3f;
    }
    if (run_.hp > 0.0f) {
        playerAnim_.trigger(PlayerAction::Hit);
    }

    if (run_.hp <= 0.0f) {
        killPlayer();
    }
}

nu::Vec3 GameApp::crosshairAimPoint() {
    // The first thing under the crosshair: an enemy, a prop / wall / the ground (physics), or a
    // far point. The shot leaves the shoulder, so aiming at anything else misses by parallax.
    const nu::Vec3 origin = camera().position();
    const nu::Vec3 dir = glm::normalize(camera().forward());
    const nu::Vec3 shoulder = character().position() + nu::Vec3{0.0f, kPlayerShoulderAboveCenter, 0.0f};
    // Ignore anything between the camera and Scoriath (a column behind him, the camera inside a prop).
    const float nearT = std::max(0.0f, glm::dot(shoulder - origin, dir));
    float bestT = kAimMaxDistance;
    if (const auto hit = physics().raycast(origin + dir * nearT, dir, kAimMaxDistance - nearT, blocksShots)) {
        bestT = std::min(bestT, nearT + hit->distance);
    }
    const float water = kInkWaterLevel * kArenaScaleV2;
    if (dir.y < -1.0e-3f) {
        bestT = std::min(bestT, std::max(nearT, (water - origin.y) / dir.y)); // Inkin, beyond the island
    }
    for (const Enemy& imp : enemies_) {
        if (!imp.alive || imp.riseTimer > 0.0f) {
            continue;
        }
        const EnemyArchetype& arch = archetype(imp);
        if (const auto t = rayHitsCapsule(origin, dir, imp.position, arch.bodyRadius, arch.halfHeight); t && *t >= nearT) {
            bestT = std::min(bestT, *t);
        }
    }
    return origin + dir * bestT;
}

void GameApp::updateProjectiles(float dt) {
    for (Projectile& proj : projectiles_) {
        if (proj.lifetime <= 0.0f) {
            continue;
        }

        if (proj.gravity > 0.0f) {
            proj.velocity.y -= proj.gravity * dt;
        }
        proj.position += proj.velocity * dt;
        proj.lifetime -= dt;

        if (proj.owner == ProjectileOwner::Player) {
            proj.trailEmitTimer -= dt;
            if (proj.trailEmitTimer <= 0.0f) {
                TrailParticle p;
                p.position = proj.position;
                p.scale = 0.12f + 0.06f * std::uniform_real_distribution<float>(0.0f, 1.0f)(rng_);
                trailParticles_.push_back(p);
                proj.trailEmitTimer = 0.028f;
            }
            for (Enemy& imp : enemies_) {
                if (!imp.alive || imp.riseTimer > 0.0f) {
                    continue;
                }
                if (pointHitsCapsule(proj.position, imp.position, archetype(imp).bodyRadius, archetype(imp).halfHeight,
                                     proj.radius)) {
                    damageEnemy(imp, proj.damage, proj.position, proj.appliesBurn);
                    triggerHitFeel(proj.appliesBurn);
                    // Hit confirm: non-positional so it never fades out with camera distance.
                    sounds_.play(Sfx::FireballHit);
                    proj.lifetime = 0.0f;
                    break;
                }
            }
        } else if (pointHitsCapsule(proj.position, character().position() - nu::Vec3{0.0f, kPlayerFootOffset, 0.0f},
                                    kPlayerCapsuleRadius * 0.9f, kPlayerFootOffset, proj.radius)) {
            if (barrierActive()) {
                player_.barrierHp -= proj.damage;
                if (player_.barrierHp <= 0.0f) {
                    player_.barrierHp = 0.0f;
                    player_.barrierTimer = 0.0f;
                    sounds_.play(Sfx::BarrierBreak);
                    onBarrierExpired();
                } else {
                    sounds_.play(Sfx::BarrierHit);
                }
            } else {
                damagePlayer(proj.damage, proj.position);
            }
            proj.lifetime = 0.0f;
        }

        if (proj.position.y < -1.0f) {
            proj.lifetime = 0.0f;
        }
    }

    projectiles_.erase(std::remove_if(projectiles_.begin(), projectiles_.end(),
                                      [](const Projectile& p) { return p.lifetime <= 0.0f; }),
                       projectiles_.end());
}

void GameApp::updateZonesAndBurns(float dt) {
    for (ScorchZone& z : scorchZones_) {
        z.remaining -= dt;
    }
    scorchZones_.erase(std::remove_if(scorchZones_.begin(), scorchZones_.end(),
                                      [](const ScorchZone& z) { return z.remaining <= 0.0f; }),
                       scorchZones_.end());

    for (Enemy& imp : enemies_) {
        if (!imp.alive || imp.riseTimer > 0.0f) {
            continue;
        }
        if (enemyMoveMultiplier(imp) < 1.0f) {
            imp.scorchDpsAccum += dt;
            if (imp.scorchDpsAccum >= tuning_.abilities.scorch.tickInterval) {
                const float ticks = std::floor(imp.scorchDpsAccum / tuning_.abilities.scorch.tickInterval);
                imp.scorchDpsAccum -= ticks * tuning_.abilities.scorch.tickInterval;
                damageEnemy(imp, ticks * tuning_.abilities.scorch.dps * tuning_.abilities.scorch.tickInterval, imp.position + nu::Vec3{0.0f, 1.0f, 0.0f});
            }
        } else {
            imp.scorchDpsAccum = 0.0f;
        }

        if (!imp.burnStacks.empty()) {
            float burnDamage = 0.0f;
            for (float& stack : imp.burnStacks) {
                burnDamage += tuning_.abilities.burn.dps * dt;
                stack -= dt;
            }
            imp.burnStacks.erase(std::remove_if(imp.burnStacks.begin(), imp.burnStacks.end(),
                                                [](float t) { return t <= 0.0f; }),
                                 imp.burnStacks.end());
            imp.burnDpsAccum += burnDamage;
            const float tickDamage = tuning_.abilities.burn.dps * tuning_.abilities.burn.tickInterval;
            if (imp.burnDpsAccum >= tickDamage) {
                const float ticks = std::floor(imp.burnDpsAccum / tickDamage);
                imp.burnDpsAccum -= ticks * tickDamage;
                damageEnemy(imp, ticks * tickDamage, imp.position + nu::Vec3{0.0f, 1.4f, 0.0f});
            }
        } else {
            imp.burnDpsAccum = 0.0f;
        }
    }
}

void GameApp::updateVfx(float dt) {
    for (TrailParticle& p : trailParticles_) {
        p.age += dt;
        p.position.y += 0.35f * dt;
    }
    trailParticles_.erase(std::remove_if(trailParticles_.begin(), trailParticles_.end(),
                                         [](const TrailParticle& p) { return p.age >= p.lifetime; }),
                          trailParticles_.end());

    for (MeleeSlashVfx& s : meleeVfx_) {
        s.age += dt;
    }
    meleeVfx_.erase(std::remove_if(meleeVfx_.begin(), meleeVfx_.end(),
                                   [](const MeleeSlashVfx& s) { return s.age >= s.lifetime; }),
                    meleeVfx_.end());
}

void GameApp::updateDamageNumbers(float dt) {
    for (DamageNumber& dn : damageNumbers_) {
        dn.age += dt;
        dn.worldPos.y += 1.2f * dt;
    }
    damageNumbers_.erase(std::remove_if(damageNumbers_.begin(), damageNumbers_.end(),
                                        [](const DamageNumber& d) { return d.age >= d.lifetime; }),
                         damageNumbers_.end());
}

} // namespace nine
