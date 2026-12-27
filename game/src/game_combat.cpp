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
    const HitWeight weight = hitPacer_.hit(heavy, tuning_.feel);
    hitstopTimer_ = std::max(hitstopTimer_, weight.hitstop);
    cameraFeel_.kick(weight.kick);
}

void GameApp::applyCameraFeel(float alpha) {
    // This camera only lives for one drawn frame: the aim never feels any of it.
    const ViewOffset v = cameraFeel_.view(alpha, tuning_.feel);
    camera().pitch = std::clamp(camera().pitch + v.pitch, -89.0f, 89.0f);
    camera().yaw += v.yaw;
    camera().roll = v.roll;
    camera().setFovY(kCameraFov + v.fov);
}

void GameApp::updateHitFeel(float dt) {
    const float widen = player_.ultWindup > 0.0f ? -7.0f : std::max(dashActive() ? 9.0f : player_.knock.active() && player_.knock.time < kKnockDown ? 11.0f : 0.0f, 13.0f * blast_);
    cameraFeel_.step(dt, widen, tuning_.feel);
    hitPacer_.step(dt);
    blast_ = std::max(0.0f, blast_ - 1.25f * dt);
    float fury = !ultActive() ? 0.0f : player_.ultWindup > 0.0f ? 0.45f : 1.0f;
    if (player_.toll.working() && player_.toll.time < kTollBurst) { // the heat he puts into the stone shows on him
        fury = std::max(fury, 0.75f * tollHeat(player_.toll.time));
    }
    fury_ += std::clamp(fury - fury_, -0.9f * dt, 3.5f * dt);
    if (hitstopTimer_ > 0.0f) {
        hitstopTimer_ = std::max(0.0f, hitstopTimer_ - dt);
    }
}

void GameApp::damageEnemy(Enemy& imp, float amount, const nu::Vec3& hitAt, bool applyBurn) {
    nu::Vec3 hitPos = hitAt;
    if (!imp.alive || imp.riseTimer > 0.0f || imp.held()) {
        return;
    }
    if (imp.halted > 0.0f) { // outside of time: it lands when the count goes on
        imp.owed += amount;
        imp.hitFlashTimer = tuning_.feel.hitFlash;
        return;
    }
    amount *= thirstPower();
    if (imp.type == EnemyType::Velmora) {
        amount = hurtVelmora(imp, amount, hitPos);
    }
    imp.hp = std::max(0.0f, imp.hp - amount);
    imp.hitFlashTimer = tuning_.feel.hitFlash;
    if (aiDebug_) {
        NU_GAME_INFO("{} took {:.0f} (HP {:.0f})", archetype(imp).name, amount, imp.hp);
    }
    spawnDamageNumber(hitPos + nu::Vec3{0.0f, 0.35f, 0.0f}, amount);

    if (applyBurn) {
        imp.burnStacks.push_back(tuning_.abilities.burn.duration);
    }

    // Damage always aggroes, even outside aggro radius.
    provoke(imp);

    if (imp.hp <= 0.0f) {
        killEnemy(imp);
    }
}

void GameApp::hitPlayer(float amount, const nu::Vec3& hitPos, int source) {
    if (helpless() || player_.spared > 0.0f) {
        return; // held by a boot on its way or lying there: he cannot get out of anything else
    }
    if (!barrierActive()) {
        damagePlayer(amount, hitPos);
        return;
    }
    if (hasSkill(SkillFlag::ReturningFire)) {
        player_.barrierCooldown = std::max(0.0f, player_.barrierCooldown - tuning_.skills.returningFire.refund);
        NU_GAME_INFO("Returning Fire: {:.0f} taken, next barrier in {:.2f} s", amount, player_.barrierCooldown);
    }
    // Returning Fire: spit flies back at the Imp that spat it; what hits him at arm's length is set burning.
    if (hasSkill(SkillFlag::ReturningFire) && source >= 0 && static_cast<size_t>(source) < enemies_.size()) {
        Enemy& attacker = enemies_[static_cast<size_t>(source)];
        const EnemyArchetype& arch = archetype(attacker);
        if (attacker.alive && arch.attack == EnemyAttack::RangedSpit) {
            const nu::Vec3 chest = character().position() + nu::Vec3{0.0f, 0.3f, 0.0f};
            const nu::Vec3 aim = attacker.position + nu::Vec3{0.0f, arch.halfHeight, 0.0f};
            nu::Vec3 dir = aim - chest;
            dir = glm::dot(dir, dir) > 1.0e-4f ? glm::normalize(dir) : playerFlatForward();
            Projectile back;
            back.position = chest + dir * 0.9f;
            back.velocity = dir * tuning_.player.fireball.speed;
            back.lifetime = tuning_.player.fireball.lifetime;
            back.damage = tuning_.player.fireball.damage * tuning_.skills.returningFire.damageMul;
            back.owner = ProjectileOwner::Player;
            pendingProjectiles_.push_back(back); // hitPlayer runs inside the projectile loop
            sounds_.play(Sfx::FireballCast, 0.8f);
            NU_GAME_INFO("Returning Fire: spit thrown back at {}", arch.name);
        } else if (attacker.alive) {
            attacker.burnStacks.push_back(tuning_.abilities.burn.duration);
            staggerEnemy(attacker, tuning_.skills.returningFire.stagger);
            NU_GAME_INFO("Returning Fire: {} hit the barrier, burning and staggered", arch.name);
        }
    }
    player_.barrierHp -= amount;
    if (player_.barrierHp <= 0.0f) {
        player_.barrierHp = 0.0f;
        player_.barrierTimer = 0.0f;
        sounds_.play(Sfx::BarrierBreak);
        onBarrierExpired(true);
    } else {
        sounds_.play(Sfx::BarrierHit);
    }
}

void GameApp::damagePlayer(float amount, const nu::Vec3& hitPos) {
    if (!isSimulating() || ultCasting() || player_.knock.active() || player_.spared > 0.0f) {
        return;
    }
    amount = crustDamage(amount);
    cursePlay_.losses.push_back({std::min(amount, run_.hp), 0.0f});
    run_.hp = std::max(0.0f, run_.hp - (devUnhurt_ ? 0.0f : amount));
    player_.damageFlash = std::max(player_.damageFlash, amount < 24.0f ? 0.2f : 0.45f); // a swarm would keep the screen red
    spawnDamageNumber(hitPos + nu::Vec3{0.0f, 0.5f, 0.0f}, amount);
    if (run_.hp > 0.0f && hurtSoundCooldown_ <= 0.0f) {
        sounds_.play(Sfx::PlayerHurt);
        hurtSoundCooldown_ = 0.3f;
    }
    if (run_.hp > 0.0f) {
        playerAnim_.trigger(PlayerAction::Hit);
    }

    if (run_.hp <= 0.0f && !sentenceSpares()) {
        killPlayer();
    }
}

void GameApp::pyroclasmBlast(const nu::Vec3& center, const Enemy* skip) {
    const PyroclasmTuning& p = tuning_.skills.pyroclasm;
    const float damage = tuning_.player.fireball.damage * p.blastMul;
    int hits = 0;
    for (Enemy& enemy : enemies_) {
        if (!enemy.alive || enemy.riseTimer > 0.0f || &enemy == skip) {
            continue;
        }
        const EnemyArchetype& arch = archetype(enemy);
        const float mid = enemy.position.y + arch.halfHeight;
        if (flatDistance(center, enemy.position) > p.blastRadius + arch.bodyRadius ||
            std::abs(center.y - mid) > p.blastRadius + arch.halfHeight) {
            continue;
        }
        takeShot(enemy, damage, enemy.position + nu::Vec3{0.0f, 1.0f, 0.0f}, flatDir(center, enemy.position), false);
        ++hits;
    }

    strikePropsAround(center, p.blastRadius, p.blastRadius, tuning_.breakables.blastHits);

    // A burst of embers, a big flash, a boom.
    std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
    for (int i = 0; i < 40 && impactParticles_.size() < 400; ++i) {
        ImpactParticle part;
        part.position = center;
        const nu::Vec3 spread{unit(rng_), 0.4f + 0.6f * (unit(rng_) + 1.0f) * 0.5f, unit(rng_)};
        part.velocity = glm::normalize(spread) * (4.0f + 3.0f * (unit(rng_) + 1.0f));
        part.lifetime = 0.5f + 0.2f * unit(rng_);
        part.scale = 0.15f + 0.05f * unit(rng_);
        impactParticles_.push_back(part);
    }
    for (int i = 0; i < 26; ++i) { // a ball of fire that rolls upward as it dies
        const nu::Vec3 off = nu::Vec3{unit(rng_), 0.8f * unit(rng_), unit(rng_)} * 0.8f;
        const float rim = std::min(glm::length(off), 1.0f); // small and short-lived at the rim
        TrailParticle fire;
        fire.position = center + off;
        fire.axis = glm::normalize(nu::Vec3{0.0f, 1.0f, 0.0f} + off * 0.45f);
        fire.scale = 0.44f - 0.2f * rim + 0.08f * unit(rng_);
        fire.stretch = 1.15f + 0.25f * unit(rng_);
        fire.lifetime = 0.5f - 0.2f * rim + 0.08f * unit(rng_); // gone soon: it hides what he shot at
        fire.clearAim = false;
        trailParticles_.push_back(fire);
    }
    if (impactFlashes_.size() >= 6) {
        impactFlashes_.erase(impactFlashes_.begin());
    }
    ImpactFlash flash;
    flash.position = center + nu::Vec3{0.0f, 0.3f, 0.0f};
    flash.color = {1.0f, 0.55f, 0.18f};
    flash.radius = 4.0f * p.blastRadius;
    flash.intensity = 14.0f;
    flash.lifetime = 0.22f;
    impactFlashes_.push_back(flash);
    sounds_.playAt(Sfx::BarrierNova, center, 0.8f);
    triggerHitFeel(true);
    NU_GAME_INFO("Pyroclasm: the heavy shot burst, {} more enemies hit", hits);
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
        const auto down = [&](float level) { return std::max(nearT, (level - origin.y) / dir.y); };
        const nu::Vec3 at = origin + dir * down(water);
        bestT = std::min(bestT, down(inkLevel({at.x, at.z}, arena_.island))); // Inkin, beyond the island
    }
    for (const Enemy& imp : enemies_) {
        if (!imp.alive || imp.riseTimer > 0.0f) {
            continue;
        }
        if (imp.type == EnemyType::Velmora) {
            if (const auto hit = shotAtVelmora(imp, origin + dir * nearT, dir, 0.0f)) {
                bestT = std::min(bestT, nearT + hit->t);
            }
            continue;
        }
        const EnemyArchetype& arch = archetype(imp);
        if (const auto t = rayHitsCapsule(origin, dir, imp.position, arch.bodyRadius, arch.halfHeight); t && *t >= nearT) {
            bestT = std::min(bestT, *t);
        }
    }
    return origin + dir * bestT;
}

float GameApp::shotPower(const Projectile& shot) const {
    return shot.heavy ? 2.6f : ultActive() ? 1.35f : 1.0f;
}

void GameApp::updateProjectiles(float dt) {
    constexpr nu::Vec3 kUp{0.0f, 1.0f, 0.0f};
    for (Projectile& proj : projectiles_) {
        const float water = inkLevel({proj.position.x, proj.position.z}, arena_.island);
        if (proj.lifetime <= 0.0f) {
            continue;
        }
        if (proj.owner == ProjectileOwner::Enemy && cursePlay_.halt > 0.0f) {
            continue; // it hangs in the air
        }

        if (proj.swallowed >= 0.0f) {
            proj.swallowed += dt;
            proj.position += proj.velocity * dt;
            abilityFx_.extendWake(proj.wake, proj.position);
            if (proj.swallowed >= kSwallowTime) {
                proj.lifetime = 0.0f;
            }
            continue;
        }

        if (proj.flame) {
            steerFlame(proj, dt);
        } else if (proj.owner == ProjectileOwner::Player && drawIntoLantern(proj, dt)) {
            proj.lifetime = 0.0f;
            continue;
        }
        const nu::Vec3 from = proj.position;
        if (proj.gravity > 0.0f) {
            proj.velocity.y -= proj.gravity * dt;
        }
        proj.position += proj.velocity * dt;
        proj.lifetime -= dt;
        proj.travelled += glm::length(proj.velocity) * dt;
        const float apart = 1.0f - std::min(1.0f, proj.travelled / proj.converge);
        proj.muzzle = proj.muzzleStart * (apart * apart * (3.0f - 2.0f * apart));
        const nu::Vec3 step = proj.position - from;
        const float len = glm::length(step);
        if (len < 1.0e-5f) {
            continue;
        }
        const nu::Vec3 dir = step / len;

        // Out in the vale there is only grass: what really stands there must not stop a shot.
        if (valeLeft() >= 1.0f && from.z < arena_.gateCenter.z - 1.0f) {
            const float ground = valeHeight(proj.position.x, proj.position.z);
            if (proj.position.y <= ground) {
                proj.position.y = ground;
                abilityFx_.extendWake(proj.wake, proj.position);
                abilityFx_.burst(proj.position, kUp, shotPower(proj), false, ground);
                proj.lifetime = 0.0f;
            }
            continue;
        }

        // Sweep this tick's path: the nearest of the world (walls, columns, terrain, props, the
        // ground), Inkin past the shore, and the bodies the shot can hit (PLAYTEST #5a).
        float worldT = std::numeric_limits<float>::infinity();
        nu::Vec3 worldNormal = kUp;
        Surface worldSurface = Surface::Stone;
        int worldObject = -1;
        std::optional<InkSheet> worldInk; // level ink; none if it is the ink fall
        const bool gathering = proj.flame && !proj.homing; // high over everything, but for the columns
        if (const auto hit = gathering ? std::nullopt : physics().raycast(from, dir, len, blocksShots)) {
            worldT = hit->distance;
            worldNormal = hit->normal;
            worldSurface = shotSurfaceAt(hit->position, hit->normal, surfaceFromUserData(hit->userData));
            worldInk = worldNormal.y > 0.5f ? inkPoolAt(hit->position) : std::nullopt;
            worldObject = propAt(hit->position, hit->userData);
        }
        if (dir.y < -1.0e-4f && from.y >= water && proj.position.y < water) {
            const float t = (water - from.y) / dir.y;
            const nu::Vec3 p = from + dir * t;
            if (t < worldT && !arena_.island.walkable({p.x, p.z}, 0.0f, true)) {
                worldT = t;
                worldNormal = kUp;
                worldSurface = Surface::Ink;
                worldObject = -1;
                worldInk = InkSheet{{p.x, water, p.z}};
            }
        }
        for (const MapObject& obj : arenaMap_.objects) { // the pools' ink stands over the ground, and has no body
            const float top = obj.position.y + kInkPoolDepth;
            if (obj.kind != MapObjectKind::InkPool || dir.y > -1.0e-4f || from.y < top || proj.position.y >= top) {
                continue;
            }
            const float t = (top - from.y) / dir.y;
            if (t < worldT && flatDistance(from + dir * t, obj.position) <= obj.radius) {
                worldT = t;
                worldNormal = kUp;
                worldSurface = Surface::Ink;
                worldObject = -1;
                worldInk = InkSheet{obj.position + nu::Vec3{0.0f, kInkPoolDepth, 0.0f}, obj.radius};
            }
        }

        if (proj.owner == ProjectileOwner::Player) {
            Enemy* target = nullptr;
            float targetT = std::min(worldT, len);
            int eye = -1;
            for (Enemy& imp : enemies_) {
                if (!imp.alive || imp.riseTimer > 0.0f || proj.drawnBy >= 0) {
                    continue;
                }
                if (imp.type == EnemyType::Velmora) {
                    if (const auto hit = shotAtVelmora(imp, from, dir, proj.radius); hit && hit->t <= targetT) {
                        target = &imp;
                        targetT = hit->t;
                        eye = hit->eye;
                    }
                    continue;
                }
                const EnemyArchetype& arch = archetype(imp);
                const nu::Vec3 feet = imp.position - nu::Vec3{0.0f, proj.radius, 0.0f};
                if (const auto t = rayHitsCapsule(from, dir, feet, arch.bodyRadius + proj.radius, arch.halfHeight + proj.radius);
                    t && *t <= targetT) {
                    target = &imp;
                    targetT = *t;
                }
                if (const auto t = imp.shield.struck(imp.position, imp.yaw, from, dir); t && *t <= targetT) {
                    target = &imp;
                    targetT = *t;
                }
            }
            if (target != nullptr) {
                const nu::Vec3 hitAt = from + dir * targetT;
                abilityFx_.extendWake(proj.wake, hitAt);
                abilityFx_.burst(hitAt, -dir, shotPower(proj), true, terrain_.surfaceHeight(hitAt));
                bool fifth = false;
                const float damage = strokeDamage(proj.damage, fifth);
                linkShot(*target, damage, hitAt);
                struckEye_ = target->type == EnemyType::Velmora ? eye : -1;
                takeShot(*target, damage, hitAt, dir, proj.appliesBurn);
                triggerHitFeel(proj.heavyFeel || fifth);
                // Hit confirm: non-positional so it never fades out with camera distance.
                sounds_.play(Sfx::FireballHit);
                if (proj.heavy) {
                    pyroclasmBlast(hitAt, target);
                }
                proj.lifetime = 0.0f;
                continue;
            }
        } else {
            if (cursePlay_.decoy && !proj.flame) { // the husk he left behind
                const auto t = rayHitsCapsule(from, dir, cursePlay_.decoy->feet - nu::Vec3{0.0f, proj.radius, 0.0f}, kDecoyRadius + proj.radius, kDecoyHalfHeight + proj.radius);
                if (t && *t <= std::min(worldT, len)) {
                    const nu::Vec3 at = from + dir * *t;
                    sludge_.splash(at, -dir, false);
                    strikeDecoy(at);
                    proj.lifetime = 0.0f;
                    continue;
                }
            }
            const nu::Vec3 feet = character().position() - nu::Vec3{0.0f, kPlayerFootOffset + proj.radius, 0.0f};
            const auto t = rayHitsCapsule(from, dir, feet, kPlayerCapsuleRadius * 0.9f + proj.radius,
                                          kPlayerFootOffset + proj.radius);
            const bool lands = t && *t <= std::min(worldT, len);
            // Bound for him, it breaks on the barrier's skin; the damage comes when it would have reached him.
            if (t && barrierActive() && !proj.onBarrier && (lands || abilityFx_.insideBarrier(proj.position))) {
                proj.onBarrier = true;
                abilityFx_.strikeBarrier(from);
                if (proj.flame) {
                    abilityFx_.burst(from, -dir, 1.2f, true, terrain_.surfaceHeight(from));
                } else {
                    sludge_.splash(from, -dir, false);
                }
            }
            if (lands) {
                hitPlayer(proj.damage, from + dir * *t, proj.source);
                if (proj.flame) {
                    const nu::Vec3 at = from + dir * *t;
                    sounds_.playAt(Sfx::FireballHit, at);
                    if (aiDebug_) {
                        NU_GAME_INFO("A flame hits him (player HP {})", run_.hp);
                    }
                    if (!proj.onBarrier) {
                        abilityFx_.burst(at, -dir, 1.2f, true, terrain_.surfaceHeight(at));
                    }
                } else if (!proj.onBarrier) {
                    sludge_.splash(from + dir * *t, -dir, false);
                }
                proj.lifetime = 0.0f;
                continue;
            }
        }

        if (worldT <= len) {
            proj.position = from + dir * worldT;
            const bool fire = proj.owner == ProjectileOwner::Player || proj.flame;
            if (worldSurface == Surface::Dark) { // a den: no burst shows how deep it goes, the shot is only seen getting smaller
                if (aiDebug_) {
                    NU_GAME_INFO("The dark swallows a shot at ({:.2f}, {:.2f}, {:.2f})", proj.position.x, proj.position.y, proj.position.z);
                }
                sounds_.playAt(fire ? Sfx::ImpactStone : Sfx::InkSplat, proj.position + dir * 6.0f, 0.35f);
                proj.muzzle = nu::Vec3{0.0f};
                proj.velocity = dir * kSwallowSpeed;
                proj.gravity = 0.0f;
                proj.swallowed = 0.0f;
                if (!fire) {
                    proj.lifetime = 0.0f;
                }
                continue;
            }
            spawnImpact(proj.position, worldNormal, worldSurface, fire ? ProjectileOwner::Player : proj.owner);
            if (worldSurface == Surface::Ink) { // it goes in and goes out: no burst
                if (worldInk) {
                    inkFx_.plunge(proj.position, fire ? shotPower(proj) : 1.0f, fire, *worldInk);
                } else {
                    inkFx_.intoFall(proj.position, worldNormal, fire ? shotPower(proj) : 1.0f, fire);
                }
                if (fire) {
                    abilityFx_.extendWake(proj.wake, proj.position);
                }
            } else if (fire) {
                abilityFx_.extendWake(proj.wake, proj.position);
                abilityFx_.burst(proj.position, worldNormal, shotPower(proj), false,
                                 worldNormal.y > 0.7f ? proj.position.y : terrain_.surfaceHeight(proj.position));
            }
            if (proj.owner == ProjectileOwner::Player && worldObject < 0 && worldSurface == Surface::Stone && worldNormal.y > 0.7f) {
                const nu::Vec2 p{proj.position.x, proj.position.z};
                const float wet = groundWetness(p / kArenaScaleV2, IslandShape{}) + 0.35f * arena_.island.shore(p); // as the ground is drawn
                if (wet > 0.6f && arenaMap_.arena == 1 && std::abs(proj.position.y - arena_.island.height(p)) < 0.06f) {
                    inkFx_.puddle(proj.position, shotPower(proj));
                    sounds_.playAt(Sfx::InkQuench, proj.position, 0.4f);
                }
            }
            if (worldObject >= 0 && proj.owner == ProjectileOwner::Player) {
                strikeProp(static_cast<size_t>(worldObject), 1, dir);
            }
            if (proj.heavy) {
                pyroclasmBlast(proj.position + worldNormal * 0.2f, nullptr);
            }
            proj.lifetime = 0.0f;
        } else if (proj.position.y < water - 6.0f) {
            proj.lifetime = 0.0f; // fell out of the world without hitting anything
        } else if (proj.flame) {
            abilityFx_.shedFire(proj.position, proj.velocity, dt);
        } else if (proj.owner == ProjectileOwner::Player) {
            abilityFx_.extendWake(proj.wake, proj.position + proj.muzzle);
        } else if (!proj.onBarrier) {
            sludge_.shed(proj.position - dir * std::min(proj.travelled, 1.1f), proj.velocity, dt);
        }
    }

    projectiles_.erase(std::remove_if(projectiles_.begin(), projectiles_.end(),
                                      [](const Projectile& p) { return p.lifetime <= 0.0f; }),
                       projectiles_.end());
    projectiles_.insert(projectiles_.end(), pendingProjectiles_.begin(), pendingProjectiles_.end());
    pendingProjectiles_.clear();
}

Surface GameApp::shotSurfaceAt(const nu::Vec3& position, const nu::Vec3& normal, Surface bodySurface) const {
    if (bodySurface != Surface::Stone || normal.y < 0.5f) {
        return bodySurface;
    }
    // Ink pools have no body of their own, and bone piles have gaps: the shot hit the ground under them.
    for (const MapObject& obj : arenaMap_.objects) {
        if (std::abs(position.y - obj.position.y) > 0.5f) {
            continue;
        }
        const float d = flatDistance(position, obj.position);
        if (obj.kind == MapObjectKind::InkPool && d <= obj.radius) {
            return Surface::Ink;
        }
        if (obj.kind == MapObjectKind::Bones && d <= 1.0f * std::max(0.3f, obj.scale)) {
            return Surface::Bone;
        }
    }
    return bodySurface;
}

std::optional<InkSheet> GameApp::inkPoolAt(const nu::Vec3& position) const {
    for (const MapObject& obj : arenaMap_.objects) {
        if (obj.kind == MapObjectKind::InkPool && std::abs(position.y - obj.position.y) < 0.6f &&
            flatDistance(position, obj.position) <= obj.radius) {
            return InkSheet{obj.position + nu::Vec3{0.0f, kInkPoolDepth, 0.0f}, obj.radius};
        }
    }
    return std::nullopt;
}

void GameApp::spawnImpact(const nu::Vec3& position, const nu::Vec3& normal, Surface surface, ProjectileOwner owner) {
    constexpr size_t kMaxDecals = 64;
    constexpr size_t kMaxFlashes = 6;
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    const bool fire = owner == ProjectileOwner::Player;
    const bool inkSurface = surface == Surface::Ink;
    if (aiDebug_) {
        NU_GAME_INFO("Shot hit surface {} at ({:.2f}, {:.2f}, {:.2f})", static_cast<int>(surface), position.x, position.y, position.z);
    }
    const nu::Vec3 n = glm::length(normal) > 1.0e-4f ? glm::normalize(normal) : nu::Vec3{0.0f, 1.0f, 0.0f};

    // Mark: a scorch on whatever the fireball hit, a splat from an Imp. Ink swallows both (what it throws up: InkFx).
    if (!fire) {
        sludge_.splash(position, n, !inkSurface);
    } else if (!inkSurface && surface != Surface::Dark) {
        const nu::Vec3 at = position + n * 0.02f;
        auto same = std::find_if(impactDecals_.begin(), impactDecals_.end(), [&](const ImpactDecal& d) {
            return glm::dot(d.normal, n) > 0.9f && glm::length(d.position - at) < 0.25f;
        });
        if (same != impactDecals_.end()) {
            same->age = 0.0f; // a second hit on the same spot refreshes the mark instead of stacking
        } else {
            if (impactDecals_.size() >= kMaxDecals) {
                impactDecals_.erase(impactDecals_.begin());
            }
            const float base = n.y > 0.7f ? 0.45f : 0.28f;
            ImpactDecal d;
            d.position = at;
            d.normal = n;
            d.radius = base + 0.15f * unit(rng_);
            d.spin = unit(rng_) * 6.2831853f;
            d.lifetime = 7.0f;
            impactDecals_.push_back(d);
        }
    }

    if (fire && !inkSurface) {
        if (impactFlashes_.size() >= kMaxFlashes) {
            impactFlashes_.erase(impactFlashes_.begin());
        }
        ImpactFlash f;
        f.position = position + n * 0.4f;
        f.color = {1.0f, 0.5f, 0.15f};
        f.radius = 6.5f;
        f.intensity = 7.0f;
        f.lifetime = 0.16f;
        impactFlashes_.push_back(f);
    }

    // Sound by what was hit; spit always splats, and knocks quietly on hard surfaces.
    Sfx material = Sfx::ImpactStone;
    switch (surface) {
    case Surface::Wood:
        material = Sfx::ImpactWood;
        break;
    case Surface::Iron:
        material = Sfx::ImpactIron;
        break;
    case Surface::Bone:
        material = Sfx::ImpactBone;
        break;
    case Surface::Ink:
        material = Sfx::InkSplat;
        break;
    case Surface::Clay:
        material = Sfx::ImpactClay;
        break;
    default:
        break;
    }
    if (fire) {
        sounds_.playAt(material, position, surface == Surface::Dark ? 0.4f : 1.0f);
        if (inkSurface) {
            sounds_.playAt(Sfx::InkQuench, position);
        }
    } else {
        sounds_.playAt(Sfx::InkSplat, position);
        if (!inkSurface) {
            sounds_.playAt(material, position, 0.45f);
        }
    }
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
    abilityFx_.update(dt);
    inkFx_.update(dt);
    impactFx_.update(dt);
    updateXpTrails(dt);
    sludge_.update(dt, terrain_);
    hiveFx_.update(dt, terrain_);
    bile_.update(dt, terrain_);
    for (TrailParticle& p : trailParticles_) {
        p.age += dt;
        p.position.y += 0.35f * dt;
    }
    trailParticles_.erase(std::remove_if(trailParticles_.begin(), trailParticles_.end(),
                                         [](const TrailParticle& p) { return p.age >= p.lifetime; }),
                          trailParticles_.end());

    for (ImpactParticle& p : impactParticles_) {
        p.age += dt;
        p.velocity.y -= (p.lava || p.rock ? 18.0f : p.ink ? 11.0f : 6.0f) * dt; // embers float a little, ink drops
        p.velocity *= std::max(0.0f, 1.0f - 1.8f * dt);
        p.position += p.velocity * dt;
    }
    impactParticles_.erase(std::remove_if(impactParticles_.begin(), impactParticles_.end(),
                                          [](const ImpactParticle& p) { return p.age >= p.lifetime; }),
                           impactParticles_.end());
    for (ImpactDecal& d : impactDecals_) {
        d.age += dt;
    }
    impactDecals_.erase(std::remove_if(impactDecals_.begin(), impactDecals_.end(),
                                       [](const ImpactDecal& d) { return d.age >= d.lifetime; }),
                        impactDecals_.end());
    for (ImpactFlash& f : impactFlashes_) {
        f.age += dt;
    }
    impactFlashes_.erase(std::remove_if(impactFlashes_.begin(), impactFlashes_.end(),
                                        [](const ImpactFlash& f) { return f.age >= f.lifetime; }),
                         impactFlashes_.end());

}

void GameApp::addScorchMark(const nu::Vec3& position, float radius) {
    constexpr size_t kMaxDecals = 64; // as spawnImpact
    if (impactDecals_.size() >= kMaxDecals) {
        impactDecals_.erase(impactDecals_.begin());
    }
    ImpactDecal d;
    d.position = position + nu::Vec3{0.0f, 0.02f, 0.0f};
    d.radius = radius;
    d.spin = std::uniform_real_distribution<float>(0.0f, 6.2831853f)(rng_);
    d.lifetime = 7.0f;
    impactDecals_.push_back(d);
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
