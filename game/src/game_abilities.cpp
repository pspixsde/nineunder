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

#include <SDL3/SDL.h>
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
namespace {

constexpr float kDashOut = 11.0f;  // m/s: he does not slow down below this inside a Brute or a Warden...
/// What flies round him is still within reach.
float reachHeight(const Enemy& enemy) {
    return kReachHeight + (enemy.flies() ? 1.0f : 0.0f);
}
constexpr float kDashOver = 0.25f; // ...and goes on for up to so many seconds to come out of it

} // namespace

bool GameApp::barrierActive() const {
    return player_.barrierTimer > 0.0f && player_.barrierHp > 0.0f;
}

bool GameApp::ultActive() const {
    return player_.ultTimer > 0.0f;
}

bool GameApp::ultCasting() const {
    return player_.ultWindup > 0.0f || player_.ultHold > 0.0f;
}

float GameApp::currentFireInterval() const {
    return (ultActive() ? tuning_.abilities.ultimate.fireInterval : tuning_.player.fireball.interval) / huntPace();
}

float GameApp::currentReloadDuration() const {
    return (ultActive() ? tuning_.abilities.ultimate.reloadDuration : tuning_.player.reloadDuration) / huntPace();
}

float GameApp::currentFireDamage() const {
    return ultActive() ? tuning_.abilities.ultimate.fireballDamage : tuning_.player.fireball.damage;
}

void GameApp::updatePlayerMoveSpeed() {
    if (player_.finisher.active()) {
        character().setMoveSpeedMultiplier(player_.finisher.speed / kPlayerRunSpeed);
        return;
    }
    if (player_.toll.active()) {
        character().setMoveSpeedMultiplier(player_.toll.speed / kPlayerRunSpeed);
        return;
    }
    if (helpless()) {
        character().setMoveSpeedMultiplier(knockSpeed(player_.knock) / kPlayerRunSpeed);
        return;
    }
    if (dashActive()) {
        character().setMoveSpeedMultiplier(dashSpeedNow() / kPlayerRunSpeed); // ink does not slow a dash
        return;
    }
    float mul = huntPace();
    if (curseRank(Curse::SinnersThirst) == 0 || footing_.inInk() <= 0.0f) { // the ink does not hold who drinks it
        mul *= footing_.speed(tuning_.player) * playerAnim_.wadeSurge();
    }
    if (player_.dashSpeedTimer > 0.0f) {
        mul *= tuning_.abilities.dash.speedBuffMul;
    }
    // Both claws in the ground: he does not walk off with it. Eases back over the last tenth.
    mul *= 1.0f - std::clamp(player_.braceTimer / 0.1f, 0.0f, 1.0f);
    character().setMoveSpeedMultiplier(mul);
}

void GameApp::tryFireProjectile() {
    if (player_.fireCooldown > 0.0f || player_.reloading || ultCasting()) {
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

    // Pyroclasm: the shot that empties the clip is heavy (not during the ult, which never reloads
    // from an empty clip the same way).
    const bool heavy = hasSkill(SkillFlag::Pyroclasm) && !ultActive() &&
                       player_.shotsInClip + 1 >= tuning_.player.clipSize;
    Projectile proj;
    // It appears a little ahead of him, unless something stands closer than that.
    constexpr float kMuzzleReach = 0.8f;
    const auto close = physics().raycast(shoulder, dir, kMuzzleReach, blocksShots);
    proj.position = shoulder + dir * (close ? std::max(0.0f, close->distance - 0.02f) : kMuzzleReach);
    proj.velocity = dir * tuning_.player.fireball.speed;
    proj.lifetime = tuning_.player.fireball.lifetime;
    proj.damage = currentFireDamage() * (heavy ? tuning_.skills.pyroclasm.damageMul : 1.0f);
    proj.owner = ProjectileOwner::Player;
    proj.appliesBurn = ultActive() || hasSkill(SkillFlag::Kindling);
    proj.heavy = heavy;
    proj.heavyFeel = heavy;
    if (heavy) {
        proj.radius = 0.3f;
    }
    player_.fireCooldown = currentFireInterval();
    sounds_.play(Sfx::FireballCast, heavy ? 1.25f : 1.0f);
    playerAnim_.trigger(PlayerAction::Cast, nu::Vec3{0.0f}, player_.fireCooldown);
    proj.muzzle = proj.muzzleStart = camera().right() * (-0.42f * playerAnim_.castSide()) - nu::Vec3{0.0f, 0.15f, 0.0f};
    proj.converge = std::clamp(glm::length(aimPoint - proj.position), 0.5f, 14.0f);
    proj.wake = abilityFx_.launch(proj.position + proj.muzzle, dir, character().velocity(), shotPower(proj));
    projectiles_.push_back(proj);
    ++player_.shotsInClip;
    if (player_.shotsInClip >= tuning_.player.clipSize) {
        tryReload();
    }
}

int GameApp::waveMaxCharges() const {
    return hasSkill(SkillFlag::TwinFlow) ? std::max(1, tuning_.skills.twinFlow.charges) : 1;
}

void GameApp::tryLavaWave() {
    if (player_.waveCharges <= 0) {
        return;
    }
    const LavaWaveTuning& w = tuning_.abilities.lavaWave;
    if (player_.waveCharges >= waveMaxCharges()) {
        player_.meleeCooldown = w.cooldown; // the recharge starts with the first charge spent
    }
    --player_.waveCharges;

    player_.windups.push_back({playerFlatForward(), ultActive(),
                               std::max(1, static_cast<int>(std::lround(w.windup / nu::kFixedDt)))});
    player_.braceTimer = w.brace;
    playerAnim_.trigger(PlayerAction::LavaWave);
}

void GameApp::releaseLavaWave(const WaveWindup& cast) {
    const LavaWaveTuning& w = tuning_.abilities.lavaWave;
    // The wave starts on the ground just in front of him and rolls along his aim; walls,
    // terrace edges and the shore stop it, steps and ramps don't (groundReach).
    LavaWave wave;
    wave.dir = cast.dir;
    const nu::Vec3 feet = character().position() - nu::Vec3{0.0f, kPlayerFootOffset, 0.0f};
    wave.origin = feet + wave.dir * kLavaWaveStart;
    wave.origin.y = terrain_.surfaceHeight(wave.origin);
    wave.reach = groundReach(wave.origin, wave.dir, std::max(0.5f, w.range - kLavaWaveStart));
    wave.burns = cast.burns;
    const auto palms = playerAnim_.palms();
    // The pose is from the last tick. Account for this tick's movement before locking the vents.
    const auto step = feet - nu::Vec3{playerAnim_.modelTransform()[3]};
    const auto side = glm::cross(wave.dir, nu::Vec3{0.0f, 1.0f, 0.0f});
    for (size_t i = 0; i < palms.size(); ++i) {
        auto& vent = wave.vents[i];
        vent = playerAnim_.ready() ? nu::Vec3{palms[i][3]} + step
                                    : wave.origin + side * (i == 0 ? -0.7f : 0.7f);
        vent.y = terrain_.surfaceHeight(vent);
        burstLava(vent, wave.dir);
        eruptGround(vent, wave.dir, 1.3f);
    }
    cameraFeel_.shake(tuning_.feel.shakeWave);
    wave.nextMark = 1.0f;
    lavaWaves_.push_back(wave);

    sounds_.playAt(Sfx::LavaWave, wave.origin + wave.dir * 1.5f + nu::Vec3{0.0f, 0.5f, 0.0f});
    NU_GAME_INFO("Lava wave: rolls {:.1f} m ({} of {} charges left)", wave.reach, player_.waveCharges,
                 waveMaxCharges());
}

void GameApp::updateLavaWaves(float dt) {
    const LavaWaveTuning& w = tuning_.abilities.lavaWave;
    std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
    for (LavaWave& wave : lavaWaves_) {
        wave.age += dt;
        if (wave.front >= wave.reach) {
            wave.settled += dt;
            continue;
        }
        const float front0 = wave.front;
        wave.front = std::min(wave.reach, front0 + std::max(0.1f, w.speed) * dt);
        const float half = waveHalfWidth((wave.front + kLavaWaveStart) / std::max(0.5f, w.range), w.startWidth,
                                         w.endWidth);
        cameraFeel_.shake(tuning_.feel.shakeWave * 0.6f * (1.0f - 0.5f * wave.front / std::max(0.1f, wave.reach))); // it rumbles on
        const nu::Vec3 crest = wave.origin + wave.dir * wave.front;
        const float crestGround = terrain_.surfaceHeight(crest);

        // Molten rock spits off the crest; scorch marks stay on the path.
        const nu::Vec3 side = glm::cross(wave.dir, nu::Vec3{0.0f, 1.0f, 0.0f});
        for (int i = 0; i < 4 && impactParticles_.size() < 400; ++i) {
            ImpactParticle p;
            p.position = nu::Vec3{crest.x, crestGround + 0.4f, crest.z} + side * (unit(rng_) * half);
            p.velocity = nu::Vec3{0.0f, 3.0f + 2.0f * (unit(rng_) + 1.0f), 0.0f} + wave.dir * (2.0f + unit(rng_)) +
                         side * unit(rng_);
            p.lifetime = 0.45f + 0.2f * unit(rng_);
            p.lava = i % 2 == 0;
            p.scale = 0.07f + 0.03f * unit(rng_);
            impactParticles_.push_back(p);
        }
        while (wave.nextMark <= wave.front) {
            const nu::Vec3 at = wave.origin + wave.dir * wave.nextMark + side * (0.6f * unit(rng_));
            addScorchMark({at.x, terrain_.surfaceHeight(at), at.z}, 0.55f + 0.2f * (unit(rng_) + 1.0f));
            const nu::Vec3 burst = wave.origin + wave.dir * wave.nextMark + side * (0.7f * half * unit(rng_));
            eruptGround({burst.x, terrain_.surfaceHeight(burst), burst.z}, wave.dir, 1.0f);
            if (hasSkill(SkillFlag::MoltenWake)) {
                // A row of molten patches across the wave's width: burn and slow like the scorch trail.
                const float markHalf = waveHalfWidth((wave.nextMark + kLavaWaveStart) / std::max(0.5f, w.range),
                                                     w.startWidth, w.endWidth);
                const float r = tuning_.abilities.scorch.radius;
                const int count = std::max(1, static_cast<int>(std::ceil(2.0f * markHalf / (1.6f * r))));
                for (int k = 0; k < count; ++k) {
                    const float off = count == 1 ? 0.0f
                                                 : -markHalf + r * 0.8f +
                                                       (2.0f * markHalf - 1.6f * r) * static_cast<float>(k) /
                                                           static_cast<float>(count - 1);
                    const nu::Vec3 p = wave.origin + wave.dir * wave.nextMark + side * off;
                    layScorch(p, tuning_.skills.moltenWake.duration, true);
                }
            }
            wave.nextMark += 1.2f;
        }

        for (size_t i = 0; i < enemies_.size(); ++i) {
            Enemy& enemy = enemies_[i];
            if (!enemy.alive || enemy.riseTimer > 0.0f ||
                std::find(wave.hit.begin(), wave.hit.end(), i) != wave.hit.end()) {
                continue;
            }
            const EnemyArchetype& arch = archetype(enemy);
            if (!waveSweepHits(wave.origin, wave.dir, front0, wave.front, half, enemy.position, arch.bodyRadius)) {
                continue;
            }
            // Only what stands on the wave's level (not up on a terrace beside it).
            const float along = std::clamp(glm::dot(enemy.position - wave.origin, wave.dir), 0.0f, wave.reach);
            const float ground = terrain_.surfaceHeight(wave.origin + wave.dir * along);
            if (std::abs(enemy.position.y - ground) > reachHeight(enemy)) {
                continue;
            }
            wave.hit.push_back(i);
            damageEnemy(enemy, w.damage, enemy.position + nu::Vec3{0.0f, 1.2f, 0.0f}, wave.burns);
            if (!wave.felt) {
                wave.felt = true;
                triggerHitFeel(true);
                sounds_.playAt(Sfx::SlashHit, enemy.position + nu::Vec3{0.0f, 1.0f, 0.0f});
            }
            bool broke = false;
            if (enemy.alive) {
                broke = staggerEnemy(enemy, w.stagger);
                moveEnemy(enemy, wave.dir * (w.knockback * arch.knockback));
            }
            NU_GAME_INFO("Lava wave hit {} for {} (HP {:.0f}{})", arch.name, w.damage, enemy.hp,
                         broke ? ", broke its attack" : "");
        }
        for (size_t i = 0; i < breakables_.size(); ++i) {
            const MapObject& obj = arenaMap_.objects[i];
            const float radius = breakableRadius(obj.kind) * std::max(0.1f, obj.scale);
            if (radius <= 0.0f || breakables_[i].broken || std::find(wave.props.begin(), wave.props.end(), i) != wave.props.end() ||
                !waveSweepHits(wave.origin, wave.dir, front0, wave.front, half, obj.position, radius) ||
                std::abs(obj.position.y - crestGround) > kReachHeight) {
                continue;
            }
            wave.props.push_back(i);
            strikeProp(i, tuning_.breakables.waveHits, wave.dir);
        }
    }
    lavaWaves_.erase(std::remove_if(lavaWaves_.begin(), lavaWaves_.end(),
                                    [](const LavaWave& wave) { return wave.settled >= kLavaWaveCool; }),
                     lavaWaves_.end());
}

bool GameApp::staggerEnemy(Enemy& enemy, float seconds) {
    if (enemy.held() || enemy.warden.roarLeft > 0.0f || enemy.type == EnemyType::Velmora) { // only the loss of an eye shakes her
        return false;
    }
    enemy.staggerTimer = enemy.staggerDuration = seconds;
    enemy.spitTimer = 0.0f;
    const bool interrupted = enemy.windingUp || enemy.ai == EnemyAiState::Lunge;
    enemy.windingUp = false;
    enemy.windupTimer = 0.0f;
    enemy.windupFlashTimer = 0.0f;
    enemy.attackCooldown = std::max(enemy.attackCooldown, seconds);
    if (enemy.warden.lantern != LanternMove::Down) { // his arm drops
        dropLantern(enemy.warden);
        enemy.warden.lanternCooldown = std::max(enemy.warden.lanternCooldown, 0.4f * archetype(enemy).guardInterval);
    }
    loseSnare(enemy);
    enemy.shield = {};
    if (archetype(enemy).attack != EnemyAttack::RangedSpit) {
        enemy.ai = EnemyAiState::Recover; // knocked off its feet: stands still, then chases again
        enemy.recoverTimer = enemy.type == EnemyType::Warden ? seconds : std::max(enemy.recoverTimer, seconds);
        enemy.pace = enemy.yawRate = 0.0f;
    }
    return interrupted;
}

void GameApp::tryDash() {
    if (player_.dashCooldown > 0.0f) {
        return;
    }
    const DashTuning& d = tuning_.abilities.dash;
    player_.dashCooldown = d.cooldown;

    // A slide, not a blink (PLAYTEST #13): updateDash drives him for d.duration seconds. He
    // starts toward his aim (or, with Directional Dash, the way he is moving) and can steer.
    const nu::Vec3 start = character().position();
    player_.dashDir = hasSkill(SkillFlag::DirectionalDash) ? playerFlatMoveDir() : playerFlatForward();
    player_.dashHits.clear();
    player_.dashTimer = std::max(0.05f, d.duration);
    player_.braceTimer = 0.0f; // breaks free of the lava wave and the ultimate's cast
    player_.ultHold = 0.0f;
    player_.dashStart = start;
    player_.dashLastPos = start;
    player_.dashExpected = 0.0f;
    player_.dashOver = 0.0f;
    player_.dashBlockedTicks = 0;
    player_.dashScorchDistance = 0.0f;
    layScorch(start);
    abilityFx_.beginTrack(0.85f * tuning_.abilities.scorch.radius, tuning_.abilities.scorch.duration);
    abilityFx_.extendTrack(groundUnder(start), player_.dashDir);
    cameraFeel_.shake(0.45f);
    sounds_.play(Sfx::Dash);
    playerAnim_.trigger(PlayerAction::Dash, player_.dashDir, player_.dashTimer);

    if (hasSkill(SkillFlag::Momentum)) {
        player_.dashSpeedTimer = d.speedBuffDuration;
    }
}

void GameApp::updateCinderRush() {
    const CinderRushTuning& c = tuning_.skills.cinderRush;
    const nu::Vec3 pos = character().position();
    const float feet = pos.y - kPlayerFootOffset;
    for (size_t i = 0; i < enemies_.size(); ++i) {
        Enemy& enemy = enemies_[i];
        if (!enemy.alive || enemy.riseTimer > 0.0f ||
            std::find(player_.dashHits.begin(), player_.dashHits.end(), i) != player_.dashHits.end()) {
            continue;
        }
        const EnemyArchetype& arch = archetype(enemy);
        if (flatDistance(pos, enemy.position) > kPlayerCapsuleRadius + arch.bodyRadius + c.reach ||
            std::abs(enemy.position.y - feet) > reachHeight(enemy)) {
            continue;
        }
        player_.dashHits.push_back(i);
        player_.dashCooldown = std::max(0.0f, player_.dashCooldown - c.refund);
        damageEnemy(enemy, tuning_.player.fireball.damage * c.damageMul, enemy.position + nu::Vec3{0.0f, 1.0f, 0.0f});
        bool broke = false;
        if (enemy.alive) {
            broke = staggerEnemy(enemy, c.stagger);
        }
        triggerHitFeel(true);
        sounds_.playAt(Sfx::SlashHit, enemy.position + nu::Vec3{0.0f, 1.0f, 0.0f});
        NU_GAME_INFO("Cinder Rush hit {} (HP {:.0f}{}); next dash in {:.2f} s", arch.name, enemy.hp, broke ? ", broke its attack" : "",
                     player_.dashCooldown);
    }
}

float GameApp::dashSpeedNow() {
    const DashTuning& d = tuning_.abilities.dash;
    const float progress = 1.0f - player_.dashTimer / std::max(0.05f, d.duration);
    constexpr float kEaseFrom = 0.7f;
    const float ease = std::clamp((progress - kEaseFrom) / (1.0f - kEaseFrom), 0.0f, 1.0f);
    const float speed = d.speed + (kPlayerRunSpeed - d.speed) * ease;
    return ease > 0.0f && dashingThrough() ? std::max(speed, kDashOut) : speed;
}

nu::Vec3 GameApp::groundUnder(const nu::Vec3& at) const {
    return {at.x, terrain_.surfaceHeight(at), at.z};
}

void GameApp::layScorch(const nu::Vec3& at, float duration, bool molten) {
    ScorchZone zone;
    zone.position = groundUnder(at) + nu::Vec3{0.0f, 0.02f, 0.0f};
    zone.radius = tuning_.abilities.scorch.radius;
    zone.duration = duration >= 0.0f ? duration : tuning_.abilities.scorch.duration;
    zone.remaining = zone.duration;
    zone.molten = molten;
    scorchZones_.push_back(zone);
}

void GameApp::endDash(const char* why) {
    const nu::Vec3 pos = character().position();
    NU_GAME_INFO("Dash ended ({}) after {:.1f} m", why,
                 glm::length(nu::Vec2{pos.x - player_.dashStart.x, pos.z - player_.dashStart.z}));
    abilityFx_.extendTrack(groundUnder(pos), player_.dashDir);
    abilityFx_.endTrack();
    player_.dashTimer = 0.0f;
    player_.dashBlockedTicks = 0;
    moveOverride_.reset();
}

void GameApp::updateDash(float dt) {
    if (!dashActive()) {
        if (devWalkTimer_ <= 0.0f && devTrailAt_ >= devTrail_.size()) { // a scripted walk (`--autoability walk`, `--walk`) drives it instead
            moveOverride_.reset();
        }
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

    if (hasSkill(SkillFlag::CinderRush)) {
        updateCinderRush();
    }

    // Scorch where he passed (PLAYTEST #13 keeps the trail).
    abilityFx_.extendTrack(groundUnder(pos), player_.dashDir);
    constexpr float kScorchSpacing = 0.8f;
    player_.dashScorchDistance += moved;
    while (player_.dashScorchDistance >= kScorchSpacing) {
        player_.dashScorchDistance -= kScorchSpacing;
        layScorch(pos);
    }

    player_.dashTimer = std::max(0.0f, player_.dashTimer - dt);
    if (player_.dashTimer <= 0.0f && player_.dashOver < kDashOver && dashingThrough()) { // out on the far side, not left inside a Warden
        player_.dashOver += dt;
        player_.dashTimer = 0.5f * dt;
    }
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
    const nu::Vec3 ahead = pos + player_.dashDir * (0.35f + 2.0f * dashSpeedNow() * dt);
    if (!arena_.island.walkable({ahead.x, ahead.z}, 0.5f, exitOpen())) {
        endDash("shore");
        return;
    }

    // Clay is no match for him at that speed; everything else he slides round.
    strikeUrnsAhead(pos - nu::Vec3{0.0f, kPlayerFootOffset, 0.0f}, player_.dashDir, kPlayerCapsuleRadius + dashSpeedNow() * dt);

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
    abilityFx_.raiseBarrier(character().position(), playerAnim_.modelTransform()[3].y);
}

void GameApp::tryUltimate() {
    if (player_.ultCooldown > 0.0f || ultActive()) {
        return;
    }
    player_.ultCooldown = tuning_.abilities.ultimate.cooldown;
    const UltimateTuning& u = tuning_.abilities.ultimate;
    player_.ultTimer = u.windup + u.duration;
    player_.ultWindup = std::max(u.windup, 0.01f);
    player_.ultHold = u.brace;
    player_.braceTimer = std::max(player_.braceTimer, u.brace);
    NU_GAME_INFO("Ultimate started");
    sounds_.play(Sfx::UltStart);
    playerAnim_.trigger(PlayerAction::Ult);
    player_.reloading = false;
    player_.reloadTimer = 0.0f;
    player_.shotsInClip = 0;
}

void GameApp::eruptUltimate() {
    const nu::Vec3 at = character().position();
    const nu::Vec3 feet = groundUnder(at);
    abilityFx_.erupt(playerAnim_.bodyPoints(), feet);
    if (impactFlashes_.size() >= 6) {
        impactFlashes_.erase(impactFlashes_.begin());
    }
    impactFlashes_.push_back({at + nu::Vec3{0.0f, 0.6f, 0.0f}, {1.0f, 0.48f, 0.13f}, 24.0f, 34.0f, 0.0f, 0.65f});
    blast_ = 1.0f;
    cameraFeel_.shake(1.0f);
    sounds_.play(Sfx::BarrierNova);
    sounds_.play(Sfx::ReloadImpact);
}

void GameApp::tryReload() {
    if (player_.reloading || player_.shotsInClip <= 0) {
        return;
    }
    player_.reloading = true;
    player_.reloadTimer = currentReloadDuration();
    player_.shotsInClip = 0;
    player_.reloadDuration = player_.reloadTimer;
    sounds_.play(player_.reloadDuration < 1.0f ? Sfx::ReloadFast : Sfx::Reload);
}

void GameApp::onBarrierExpired(bool broken) {
    abilityFx_.dropBarrier(broken, hasSkill(SkillFlag::BarrierNova));
    if (hasSkill(SkillFlag::BarrierReload)) {
        player_.reloading = false;
        player_.reloadTimer = 0.0f;
        player_.shotsInClip = 0;
    }
    if (hasSkill(SkillFlag::BarrierNova)) {
        triggerBarrierNova();
    }
}

void GameApp::triggerBarrierNova() {
    const nu::Vec3 origin = character().position();
    for (Enemy& imp : enemies_) {
        if (!imp.alive || imp.riseTimer > 0.0f) {
            continue;
        }
        if (flatDistance(origin, imp.position) > tuning_.abilities.barrier.novaRadius + (imp.type == EnemyType::Velmora ? archetype(imp).bodyRadius : 0.0f) ||
            std::abs(imp.position.y - (origin.y - kPlayerFootOffset)) > reachHeight(imp)) {
            continue;
        }
        const nu::Vec3 push = flatDir(origin, imp.position);
        damageEnemy(imp, tuning_.abilities.barrier.novaDamage, imp.position + nu::Vec3{0.0f, 1.0f, 0.0f}, false);
        if (imp.alive) {
            moveEnemy(imp, push * tuning_.abilities.barrier.novaKnockback);
        }
    }
    strikePropsAround(origin - nu::Vec3{0.0f, kPlayerFootOffset, 0.0f}, tuning_.abilities.barrier.novaRadius, kReachHeight,
                      tuning_.breakables.novaHits);
    triggerHitFeel(true);
    sounds_.play(Sfx::BarrierNova);
}

const Enemy* GameApp::nearestEnemy(const nu::Vec3& to) const {
    const Enemy* nearest = nullptr;
    for (const Enemy& e : enemies_) {
        if (e.alive && e.riseTimer <= 0.0f && (nearest == nullptr || flatDistance(e.position, to) < flatDistance(nearest->position, to))) {
            nearest = &e;
        }
    }
    return nearest;
}

void GameApp::followDevTrail(float dt) {
    if (devTrailAt_ >= devTrail_.size() || screen_ != AppScreen::Playing) {
        return;
    }
    const std::vector<float>& to = devTrail_[devTrailAt_];
    const nu::Vec3 p = character().position();
    const nu::Vec3 way{to.at(0) - p.x, 0.0f, to.at(1) - p.z};
    const float left = glm::length(way);
    if (left < devTrailBest_ - 0.15f) {
        devTrailBest_ = left;
        devTrailSlow_ = 0.0f;
    }
    devTrailSlow_ += dt;
    const bool stuck = devTrailSlow_ > 1.5f;
    const bool jump = to.size() > 2 && to[2] == 2.0f;
    if (jump) {
        character().setPosition({to[0], terrain_.surfaceHeight({to[0], to[1]}) + kPlayerFootOffset + 0.05f, to[1]});
    } else if (left > 0.6f && !stuck) {
        moveOverride_ = way / left;
        const float yaw = glm::degrees(std::atan2(way.z, way.x));
        camera().yaw += std::remainder(yaw - camera().yaw, 360.0f) * std::min(1.0f, 4.0f * dt);
        return;
    }
    if (stuck && !jump) {
        ++devTrailStuck_;
        NU_LOG_WARN("walk: stuck at ({:.1f}, {:.1f}, {:.1f}), {:.1f} m from point {}", p.x, p.y - kPlayerFootOffset, p.z, left, devTrailAt_);
        character().setPosition({to[0], terrain_.surfaceHeight({to[0], to[1]}) + kPlayerFootOffset + 0.05f, to[1]});
    }
    if (const auto path = argValue("--screenshot"); path && to.size() > 2 && to[2] == 1.0f) {
        const std::filesystem::path file{*path};
        renderer().requestScreenshot(file.parent_path() / (file.stem().string() + "_" + std::to_string(devTrailAt_) + file.extension().string()));
    }
    devTrailBest_ = 1.0e6f;
    devTrailSlow_ = 0.0f;
    if (++devTrailAt_ == devTrail_.size()) {
        moveOverride_.reset();
        NU_GAME_INFO("walk: {} points done, stuck {} times", devTrail_.size(), devTrailStuck_);
    }
}

void GameApp::runDevAbilityPlan(float dt) {
    followDevTrail(dt);
    if (devAbilityPlan_.empty() && devWalkTimer_ <= 0.0f) {
        return;
    }
    devPlayTime_ += dt;
    if (!dashActive()) {
        devSteer_ = 0.0f;
    }
    // Scripted walking (checks the heavy-body lean, turns and footfalls without a hand on the keys).
    if (devWalkTimer_ > 0.0f && !dashActive() && screen_ == AppScreen::Playing) {
        const float before = devWalkTimer_;
        devWalkTimer_ -= dt;
        if (devWalkLog_ && std::floor(before * 2.0f) != std::floor(devWalkTimer_ * 2.0f)) {
            const nu::Vec3 p = character().position();
            NU_GAME_INFO("walk: at ({:.2f}, {:.2f}, {:.2f}) {}", p.x, p.y - kPlayerFootOffset, p.z,
                         character().onGround() ? "on ground" : "in the air");
        }
        const float c = std::cos(devWalkTurn_ * dt);
        const float s = std::sin(devWalkTurn_ * dt);
        devWalkDir_ = nu::Vec3{devWalkDir_.x * c - devWalkDir_.z * s, 0.0f, devWalkDir_.x * s + devWalkDir_.z * c};
        if (const Enemy* enemy = devHugging_ ? nearestEnemy(character().position()) : nullptr) {
            const nu::Vec3 to = flatDir(character().position(), enemy->position);
            devWalkDir_ = to * std::cos(devHug_) + nu::Vec3{-to.z, 0.0f, to.x} * std::sin(devHug_);
            if (devWalkLog_) {
                NU_GAME_INFO("contact: {:.2f} m from {}, player HP {:.0f}", flatDistance(character().position(), enemy->position),
                             archetype(*enemy).name, run_.hp);
            }
        }
        moveOverride_ = devWalkDir_;
        if (devWalkTimer_ <= 0.0f) {
            moveOverride_.reset();
        }
    }
    for (auto it = devAbilityPlan_.begin(); it != devAbilityPlan_.end();) {
        if (it->at > devPlayTime_) {
            ++it;
            continue;
        }
        NU_GAME_INFO("autoability: {} at {:.2f}s", it->ability, devPlayTime_);
        if (helpless() && (it->ability == "q" || it->ability.starts_with("dash") || it->ability == "barrier" || it->ability == "ult")) {
            NU_GAME_INFO("autoability: {} refused, he is off his feet", it->ability); // as it is for the player's own keys
        } else if (it->ability == "q") {
            tryLavaWave();
        } else if (it->ability == "dash" || it->ability == "dashleft" || it->ability == "dashright") {
            tryDash();
            devSteer_ = it->ability == "dashleft" ? -1.0f : it->ability == "dashright" ? 1.0f : 0.0f;
        } else if (it->ability == "barrier") {
            tryBarrier();
        } else if (it->ability == "reload") {
            tryReload();
        } else if (it->ability == "ult") {
            tryUltimate();
        } else if (it->ability == "shot") {
            // A screenshot at an exact play time, next to the `--screenshot` file: <stem>_<t><ext>.
            if (const auto path = argValue("--screenshot")) {
                const std::filesystem::path p{*path};
                char suffix[32];
                std::snprintf(suffix, sizeof(suffix), "_%.2f", it->at);
                renderer().requestScreenshot(p.parent_path() / (p.stem().string() + suffix + p.extension().string()));
            }
        } else if (it->ability.starts_with("queen")) { // queen4: Velmora's next move (QueenMove)
            devQueenMove_ = std::clamp(std::atoi(it->ability.c_str() + 5), 0, static_cast<int>(QueenMove::Panic));
        } else if (it->ability == "eye") { // she loses the next of her eyes
            for (Enemy& e : enemies_) {
                const auto k = std::find_if(e.queen.eyeOut.begin(), e.queen.eyeOut.end(), [](float t) { return t < 0.0f; }) - e.queen.eyeOut.begin();
                if (e.type == EnemyType::Velmora && e.alive && k < static_cast<std::ptrdiff_t>(kQueenEyes)) {
                    burstEye(e, static_cast<size_t>(k), enemyAnim_.queenBody(static_cast<size_t>(&e - enemies_.data())).eyes[static_cast<size_t>(k)]);
                }
            }
        } else if (it->ability == "nests") { // all of them are destroyed
            for (Enemy& e : enemies_) {
                if (e.type == EnemyType::Nest && e.alive) {
                    killEnemy(e);
                }
            }
        } else if (it->ability.starts_with("vale")) { // vale0.6: so much of it is left from here on
            devVale_ = std::strtof(it->ability.c_str() + 4, nullptr);
        } else if (it->ability.starts_with("view")) { // view2: the third of the `--cam` views
            devView_ = devViews_.at(static_cast<size_t>(std::atoi(it->ability.c_str() + 4)));
        } else if (it->ability == "skip") { // a cutscene, or his death
            screen_ == AppScreen::Death ? skipDeath() : skipCutscene();
        } else if (it->ability == "slay") { // scripted encounter checks: one real kill, never skip a pending rise
            for (Enemy& enemy : enemies_) {
                if (enemy.alive && !enemy.held() && enemy.riseTimer <= 0.0f) {
                    damageEnemy(enemy, enemy.hp, enemy.position);
                    if (enemy.alive) { // Velmora's shell took some of it
                        killEnemy(enemy);
                    }
                    break;
                }
            }
        } else if (it->ability.starts_with("goto")) { // goto3: to the middle of that place; tolls: the chains go
            const nu::Vec3 to = arenaMap_.places.at(static_cast<size_t>(std::atoi(it->ability.c_str() + 4))).position;
            const nu::Vec2 free = nearestWalkable(nav_, {to.x, to.z}, 12.0f).value_or(nu::Vec2{to.x, to.z});
            character().setPosition({free.x, terrain_.surfaceHeight(free) + kPlayerFootOffset + 0.05f, free.y});
        } else if (it->ability == "sweep") { // everyone who stands in this place goes down
            run_.hp = run_.maxHp;
            for (Enemy& enemy : enemies_) {
                if (enemy.alive && enemy.riseTimer <= 0.0f && nearPlace(enemy.place, character().position(), 0.0f)) {
                    enemy.hp = 0.0f;
                    killEnemy(enemy);
                }
            }
        } else if (it->ability.starts_with("wound")) { // wound0.4: whoever is still up has so much of his HP left
            for (Enemy& enemy : enemies_) {
                enemy.hp = enemy.alive ? enemy.maxHp * std::strtof(it->ability.c_str() + 5, nullptr) : 0.0f;
            }
        } else if (it->ability == "mend") { // long fights without a hand on the keys
            run_.hp = run_.maxHp;
        } else if (it->ability == "mendall") { // and long enough to count what they land
            run_.hp = run_.maxHp;
            for (Enemy& enemy : enemies_) {
                enemy.hp = enemy.alive ? enemy.maxHp : 0.0f;
            }
        } else if (it->ability.starts_with("toll")) { // tolls: both chains; toll0, toll1: one of them
            for (size_t i = 0; i < encounter_.tolls.size(); ++i) {
                if (it->ability == "tolls" || it->ability == "toll" + std::to_string(i)) {
                    breakAnchor(encounter_.tolls[i].anchor, {0.0f, 0.0f, 1.0f}, true);
                }
            }
        } else if (it->ability == "die") {
            it = devAbilityPlan_.erase(it);
            killPlayer();
            return;
        } else if (it->ability == "rise") { // "Rise again"
            it = devAbilityPlan_.erase(it);
            startPlay();
            return;
        } else if (it->ability == "comb" || it->ability == "menu" || it->ability == "newrun") { // through the ink fall; to the main menu; there and into a new run
            const std::string to = it->ability;
            it = devAbilityPlan_.erase(it);
            to == "comb" ? enterComb() : enterMainMenu();
            if (to == "newrun") {
                startPlay();
            }
            return;
        } else if (it->ability == "state") { // what he carries, and how much stands around him
            size_t bodies = terrainBodies_.size();
            for (const auto& object : mapBodies_) {
                bodies += object.size();
            }
            const auto held = [](const auto& slots) { return std::count_if(slots.begin(), slots.end(), [](const HeldCurse& c) { return !c.empty(); }); };
            NU_GAME_INFO("state: arena {}, level {}, {:.0f}/{:.0f} HP, {} Nox, {} skills, {} active and {} passive curses, {} map bodies, {} enemies", arenaMap_.arena,
                         run_.level, run_.hp, run_.maxHp, run_.nox, run_.skills.owned.size(), held(run_.curses.active), held(run_.curses.passive), bodies, enemies_.size());
        } else if (it->ability == "hurt") {
            damagePlayer(10.0f, character().position() + playerFlatForward());
        } else if (it->ability.starts_with("bite")) { // bite60: 60 damage from the front right, which the barrier takes
            const nu::Vec3 ahead = playerFlatForward();
            const nu::Vec3 from = character().position() + ahead * 0.6f + nu::Vec3{-ahead.z, 0.35f, ahead.x};
            abilityFx_.strikeBarrier(from);
            hitPlayer(std::strtof(it->ability.c_str() + 4, nullptr), from, -1);
        } else if (it->ability == "look") {
            camera().yaw += 120.0f; // standing: he should turn after the camera
        } else if (it->ability == "fire") {
            tryFireProjectile();
        } else if (it->ability == "finish") {
            player_.finisherPress = kFinisherPress;
        } else if (it->ability.starts_with("imp") || it->ability.starts_with("hound")) { // imp2.6: a badly hurt Imp that far in front of him
            const EnemyType type = it->ability[0] == 'i' ? EnemyType::Imp : EnemyType::Hellhound;
            const float distance = std::strtof(it->ability.c_str() + (type == EnemyType::Imp ? 3 : 5), nullptr);
            const auto found = std::find_if(enemies_.begin(), enemies_.end(), [&](const Enemy& e) {
                return e.type == type && e.alive && e.riseTimer <= 0.0f;
            });
            if (found != enemies_.end()) {
                found->position = character().position() + playerFlatForward() * std::max(0.1f, distance);
                keepEnemyOnGround(*found);
                found->hp = found->maxHp * 0.2f;
                found->aggroed = true;
                found->ai = EnemyAiState::Engage;
            }
        } else if (it->ability.starts_with("nest")) { // nest12: a nest that far in front of him, in any arena
            const nu::Vec3 ahead = playerFlatForward();
            spawnNest(character().position() + ahead * std::max(3.0f, std::strtof(it->ability.c_str() + 4, nullptr)), std::atan2(-ahead.x, -ahead.z), -1);
        } else if (it->ability.starts_with("charge")) { // charge5: so many flames in the Wardens' lanterns
            for (Enemy& enemy : enemies_) {
                enemy.warden.charge = std::atoi(it->ability.c_str() + 6);
            }
        } else if (it->ability == "bind") { // the Wardens' chains close on him now
            if (canBeThrown()) {
                bindPlayer(playerFlatForward() * -1.0f);
            }
        } else if (it->ability == "snare") { // the first Warden who is free to throws it now, from wherever he stands
            const auto found = std::find_if(enemies_.begin(), enemies_.end(), [](const Enemy& e) {
                return e.type == EnemyType::Warden && e.alive && e.ai == EnemyAiState::Chase && !e.windingUp && e.warden.snareTime < 0.0f && e.warden.roarLeft <= 0.0f;
            });
            if (found != enemies_.end()) {
                startSnare(*found);
            }
        } else if (it->ability.starts_with("beside")) { // beside180: stands 2.6 m from the first Warden, so many degrees off his front
            const auto found = std::find_if(enemies_.begin(), enemies_.end(), [](const Enemy& e) { return e.type == EnemyType::Warden && e.alive; });
            if (found != enemies_.end()) {
                const float at = found->yaw + glm::radians(std::strtof(it->ability.c_str() + 6, nullptr));
                const nu::Vec3 to = found->position + nu::Vec3{std::sin(at), 0.0f, std::cos(at)} * 2.6f;
                character().setPosition({to.x, terrain_.surfaceHeight(to) + kPlayerFootOffset + 0.05f, to.z});
            }
        } else if (it->ability.starts_with("put")) { // putbrute12:-27: a new one at that spot (x:z), hunting him
            for (size_t i = 0; i < tuning_.enemies.size(); ++i) {
                const std::string_view id = tuning_.enemies[i].id;
                if (std::string_view{it->ability}.substr(3).starts_with(id)) {
                    char* next = nullptr;
                    const float x = std::strtof(it->ability.c_str() + 3 + id.size(), &next);
                    const nu::Vec2 at{x, std::strtof(next + 1, nullptr)};
                    spawnHunter(static_cast<EnemyType>(i), {at.x, terrain_.surfaceHeight(at), at.y}, 0.0f, encounter_.place);
                    provoke(enemies_.back());
                    enemies_.back().grudge = 60.0f;
                }
            }
        } else if (it->ability.starts_with("hug") || it->ability.starts_with("orbit")) {
            const bool hug = it->ability[0] == 'h';
            devHugging_ = true;
            devHug_ = hug ? 0.0f : 1.1f;
            devWalkTimer_ = std::strtof(it->ability.c_str() + (hug ? 3 : 5), nullptr);
            devWalkLog_ = aiDebug_;
            devWalkTurn_ = 0.0f;
            devWalkDir_ = playerFlatForward();
        } else if (it->ability == "next") { // F6
            it = devAbilityPlan_.erase(it);
            nextTestEnemy();
            startPlay();
            return;
        } else if (it->ability.starts_with("walk")) { // walk, walkturn, walkback, walkside
            devWalkTimer_ = 1.6f;
            devHugging_ = false;
            devWalkLog_ = false;
            devWalkTurn_ = it->ability == "walkturn" ? 1.6f : 0.0f; // ~90 deg a second
            devWalkDir_ = playerFlatForward();
            if (it->ability == "walkback") {
                devWalkDir_ = -devWalkDir_;
            } else if (it->ability == "walkside") {
                devWalkDir_ = nu::Vec3{-devWalkDir_.z, 0.0f, devWalkDir_.x};
            }
        } else if (it->ability == "curse1" || it->ability == "curse2") {
            useCurse(it->ability == "curse1" ? 0 : 1);
        } else if (it->ability == "take" || it->ability == "burn") { // F, tapped or held
            if (CurseDrop* closest = curseNear(); closest != nullptr && it->ability == "burn") {
                closest->taken = true;
                burnCurse(closest->stone, closest->ground);
            } else {
                takeNearCurse();
            }
        } else if (it->ability == "hub") { // Tab
            toggleSkillTree();
        } else if (it->ability.starts_with("stone")) { // stonetoll_link:2 falls in front of him
            const size_t colon = std::min(it->ability.find(':'), it->ability.size());
            const nu::Vec3 at = character().position() + playerFlatForward() * 1.4f;
            dropCurse({it->ability.substr(5, colon - 5), colon < it->ability.size() ? std::atoi(it->ability.c_str() + colon + 1) : 1, 0.0f}, at, groundUnder(at));
        } else if (it->ability.starts_with("click")) { // click0.5:0.3: on a menu, at that share of the window
            char* next = nullptr;
            const float x = std::strtof(it->ability.c_str() + 5, &next);
            const ImVec2 size = ImGui::GetMainViewport()->Size;
            ImGuiIO& io = ImGui::GetIO();
            io.AddMousePosEvent(x * size.x, std::strtof(next + 1, nullptr) * size.y);
            io.AddMouseButtonEvent(0, true);
            io.AddMouseButtonEvent(0, false);
        } else if (it->ability.starts_with("down") || it->ability.starts_with("up")) { // downF, upF: a key as the player presses it
            const bool down = it->ability[0] == 'd';
            SDL_Event event{};
            event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
            event.key.scancode = SDL_GetScancodeFromName(it->ability.c_str() + (down ? 4 : 2));
            event.key.down = down;
            SDL_PushEvent(&event);
        } else if (it->ability.starts_with("nox")) { // nox6
            run_.nox += std::atoi(it->ability.c_str() + 3);
        } else if (it->ability == "exitwalk") {
            // Face down the causeway even if the last shot was looking at the den.
            camera().yaw = -90.0f;
            devWalkTimer_ = 14.0f;
            devHugging_ = false;
            devWalkLog_ = true;
            devWalkTurn_ = 0.0f;
            devWalkDir_ = {0.0f, 0.0f, -1.0f};
        }
        it = devAbilityPlan_.erase(it);
    }
}

void GameApp::updateCombat(float dt) {
    for (auto& cast : player_.windups) {
        if (cast.advance()) {
            releaseLavaWave(cast);
        }
    }
    std::erase_if(player_.windups, [](const WaveWindup& cast) { return cast.ticks == 0; });
    player_.braceTimer = std::max(0.0f, player_.braceTimer - dt);
    if (player_.fireCooldown > 0.0f) {
        player_.fireCooldown = std::max(0.0f, player_.fireCooldown - dt);
    }
    // Lava wave charges recharge one at a time (Twin Flow holds two).
    if (player_.waveCharges >= waveMaxCharges()) {
        player_.meleeCooldown = 0.0f;
    } else {
        if (player_.meleeCooldown <= 0.0f) {
            player_.meleeCooldown = tuning_.abilities.lavaWave.cooldown;
        }
        player_.meleeCooldown = std::max(0.0f, player_.meleeCooldown - dt);
        if (player_.meleeCooldown <= 0.0f) {
            ++player_.waveCharges;
            player_.meleeCooldown = player_.waveCharges < waveMaxCharges() ? tuning_.abilities.lavaWave.cooldown : 0.0f;
        }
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
            const bool broken = player_.barrierHp <= 0.0f;
            sounds_.play(Sfx::BarrierBreak, broken ? 1.0f : 0.45f); // softer when it just runs out
            player_.barrierTimer = 0.0f;
            player_.barrierHp = 0.0f;
            onBarrierExpired(broken);
        }
    }
    if (player_.ultTimer > 0.0f) {
        player_.ultTimer = std::max(0.0f, player_.ultTimer - dt);
    }
    player_.ultHold = std::max(0.0f, player_.ultHold - dt);
    if (player_.ultWindup > 0.0f) {
        abilityFx_.gather(playerAnim_.bodyPoints()[1], 1.0f - player_.ultWindup / tuning_.abilities.ultimate.windup, dt);
        player_.ultWindup -= dt;
        if (player_.ultWindup <= 0.0f) {
            player_.ultWindup = 0.0f;
            eruptUltimate();
        }
    }
    abilityFx_.pour(playerAnim_.bodyPoints(), dt);
    if (player_.damageFlash > 0.0f) {
        player_.damageFlash = std::max(0.0f, player_.damageFlash - dt);
    }
    hurtSoundCooldown_ = std::max(0.0f, hurtSoundCooldown_ - dt);

    if (player_.reloading && !player_.finisher.active() && !player_.toll.active()) { // his hands are full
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
    if (devAutoAim_ > 0) { // `--autoaim 1`: turns to the nearest enemy; the height of his aim stays his own (2: that too)
        const Enemy* nearest = nearestEnemy(camera().position());
        if (devAutoAim_ > 2) {
            for (const Enemy& e : enemies_) {
                nearest = e.alive && e.warden.lantern == LanternMove::Guard ? &e : nearest;
            }
        }
        if (nearest != nullptr) {
            nu::Vec3 at = nearest->position;
            if (nearest->type == EnemyType::Velmora) { // the first of her eyes that still sees, else her breast
                const QueenBody body = enemyAnim_.queenBody(static_cast<size_t>(nearest - enemies_.data()));
                const auto& out = nearest->queen.eyeOut;
                const auto k = static_cast<size_t>(std::find_if(out.begin(), out.end(), [](float t) { return t < 0.0f; }) - out.begin());
                at = k < kQueenEyes ? body.eyes[k] : body.chest;
            }
            const nu::Vec3 to = at - camera().position();
            const float off = std::remainder(glm::degrees(std::atan2(to.z, to.x)) - camera().yaw, 360.0f);
            camera().yaw += std::clamp(off, -180.0f * dt, 180.0f * dt);
            if (devAutoAim_ > 1) {
                const float down = glm::degrees(std::atan2(to.y, std::hypot(to.x, to.z))) - camera().pitch;
                camera().pitch += std::clamp(down, -90.0f * dt, 90.0f * dt);
            }
        }
    }
    runDevAbilityPlan(dt);
    if (player_.finisher.active() || helpless()) {
        // Committed, or struck off his feet: nothing pressed meanwhile counts, now or later.
        for (const Action a : {Action::Fire, Action::Melee, Action::Dash, Action::Barrier, Action::Ultimate, Action::Reload,
                               Action::Finisher}) {
            (void)consumeActionPressed(a);
        }
        return;
    }
    if (consumeActionPressed(Action::Finisher)) {
        player_.finisherPress = kFinisherPress;
    }
    if (player_.finisherPress > 0.0f && player_.windups.empty() && player_.braceTimer <= 0.0f) {
        player_.finisherPress -= dt;
        tryFinisher();
        if (player_.finisher.active()) {
            return;
        }
    }
    if ((actionDown(Action::Fire) || devAutoFire_ > 0.0f) && !requireFireRelease_) {
        tryFireProjectile();
    }
    if (consumeActionPressed(Action::Fire) && player_.reloading) {
        sounds_.play(Sfx::EmptyClick);
    }
    if (consumeActionPressed(Action::Dash)) {
        tryDash();
    }
    if (ultCasting()) {
        return; // what he presses meanwhile waits until his hands are free
    }
    if (consumeActionPressed(Action::Melee)) {
        tryLavaWave();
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
