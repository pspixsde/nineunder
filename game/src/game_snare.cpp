// The Wardens' chain snare: the throw, its flight, Scoriath bound in it and the chains going to pieces. The rules and
// beats are in snare.hpp; how it looks is in game_snare_fx.cpp.
#include "game_app.hpp"

#include "encounter.hpp"
#include "game_constants.hpp"
#include "game_math.hpp"
#include "procgen.hpp"

#include "nu/core/log.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

constexpr nu::Vec3 kUp{0.0f, 1.0f, 0.0f};
constexpr float kChest = 0.25f;       ///< Above the middle of him: there it is aimed.
constexpr float kInTheWay = 1.8f;     ///< So close to its path his brother may not stand.
constexpr float kLinger = 1.7f;       ///< Seconds behind the lantern before the lone survivor lowers it to throw.

[[nodiscard]] nu::Vec3 heading(float yaw) {
    return {std::sin(yaw), 0.0f, std::cos(yaw)};
}

} // namespace

bool GameApp::snareInAir() const {
    return !snares_.empty();
}

bool GameApp::maySnare(const Enemy& enemy, const Enemy* brother) {
    const EnemyArchetype& arch = archetype(enemy);
    const nu::Vec3 player = character().position();
    const float dist = flatDistance(enemy.position, player);
    if (enemy.warden.snareCooldown > 0.0f || enemy.warden.apart < kSnareApart || dist < arch.snareNear || dist > arch.snareFar ||
        helpless() || player_.spared > 0.0f || snareInAir()) {
        return false;
    }
    if (glm::dot(heading(enemy.yaw), flatDir(enemy.position, player)) < 0.8f) {
        return false;
    }
    // Never on top of what the other twin sends him.
    if (std::any_of(projectiles_.begin(), projectiles_.end(), [](const Projectile& p) { return p.flame; })) {
        return false;
    }
    if (brother != nullptr) {
        const WardenState& his = brother->warden;
        if (his.roarLeft > 0.0f || his.snareTime >= 0.0f || his.spill || his.lantern == LanternMove::Release || secondsToContact(*brother) >= 0.0f) {
            return false;
        }
        const nu::Vec3 way = flatDir(enemy.position, player);
        const nu::Vec3 to = brother->position - enemy.position;
        const float along = std::clamp(glm::dot(to, way), 0.0f, dist);
        if (along > 0.0f && flatDistance(brother->position, enemy.position + way * along) < kInTheWay) {
            return false;
        }
    }
    const nu::Vec3 hand = enemy.position + kUp * (2.0f * arch.halfHeight);
    return !physics().raycast(hand, glm::normalize(player - hand), glm::distance(player, hand), blocksShots);
}

void GameApp::startSnare(Enemy& enemy) {
    const EnemyArchetype& arch = archetype(enemy);
    dropLantern(enemy.warden);
    enemy.warden.snareTime = 0.0f;
    enemy.warden.slash = 0;
    enemy.warden.snareCooldown = arch.snareInterval;
    enemy.pace = 0.0f;
    if (Enemy* brother = brotherOf(enemy)) {
        brother->warden.snareCooldown = std::max(brother->warden.snareCooldown, 0.5f * arch.snareInterval);
    }
    sounds_.playAt(Sfx::BruteWindup, enemy.position + kUp * 2.0f, 0.7f);
    if (aiDebug_) {
        NU_GAME_INFO("Warden {} takes the snare at {:.1f} m", enemy.warden.mirrored ? "II" : "I", flatDistance(enemy.position, character().position()));
    }
}

void GameApp::updateSnareThrow(Enemy& enemy, float dt) {
    WardenState& w = enemy.warden;
    const nu::Vec3 player = character().position();
    const float before = w.snareTime;
    const float now = w.snareTime += dt;
    const auto crossed = [&](float at) { return before < at && now >= at; };
    // His hand is still on the axe until it stands: after that he cannot turn with it, only throw to one side.
    stride(enemy, flatDir(enemy.position, player), 0.0f, dt, now < kSnarePlant ? 1.0f : 0.0f);

    if (crossed(kSnarePlant)) { // the crescent goes into the stone, and stays there
        const nu::Vec3 bite = enemyAnim_.axeBite(static_cast<size_t>(&enemy - enemies_.data())).value_or(enemy.position);
        const float floor = terrain_.surfaceHeight(bite);
        abilityFx_.smash({bite.x, floor + 0.03f, bite.z}, kUp, heading(enemy.yaw), 0.6f, floor);
        sounds_.playAt(Sfx::BruteSlam, bite, 0.55f);
    }
    if (crossed(kSnareDraw)) {
        sounds_.playAt(Sfx::SnareDraw, enemy.position + kUp * 2.0f);
    }
    // One whoosh a turn, faster and louder.
    const float turns = snareTurns(now) - snareTurns(before);
    if (turns > 0.0f && std::floor(snareTurns(now) + 0.5f) > std::floor(snareTurns(before) + 0.5f)) {
        sounds_.playAt(Sfx::SnareWhirl, enemy.position + kUp * 4.0f, 0.7f + 0.3f * (now - kSnareDraw) / (kSnareLoose - kSnareDraw));
    }
    trailWhirl(enemy, before, now);
    if (crossed(kSnareLoose)) {
        looseSnare(enemy);
    }
    if (now >= kSnareSeconds) {
        dropSnare(w);
        w.apart = 0.0f;
        enemy.attackCooldown = std::max(enemy.attackCooldown, 0.25f);
    }
}

void GameApp::looseSnare(Enemy& enemy) {
    const EnemyArchetype& arch = archetype(enemy);
    const auto index = static_cast<size_t>(&enemy - enemies_.data());
    const nu::Vec3 front = heading(enemy.yaw);
    Snare snare;
    snare.position = enemy.position + front * 0.9f + kUp * (2.0f * arch.halfHeight - 0.4f);
    snare.offset = snareRing(index, false).value_or(snare.position) - snare.position;
    snare.velocity = throwSnare(snare.position, character().position() + kUp * kChest, character().velocity(), kPlayerRunSpeed, front, arch.snareSpeed);
    snare.yaw = enemy.yaw;
    snare.spin = enemy.warden.mirrored ? -1.0f : 1.0f;
    snares_.push_back(snare);
    sounds_.playAt(Sfx::BruteSwing, snare.position, 0.9f);
    if (aiDebug_) {
        NU_GAME_INFO("Warden {} throws the snare at {:.1f} m", enemy.warden.mirrored ? "II" : "I", flatDistance(enemy.position, character().position()));
    }
}

void GameApp::updateSnares(float dt) {
    if (vestigePlay_.halt > 0.0f) {
        return; // it hangs in the air
    }
    const EnemyArchetype& arch = archetype(EnemyType::Warden);
    for (Snare& s : snares_) {
        const float water = inkLevel({s.position.x, s.position.z}, arena_.island);
        const nu::Vec3 from = s.position;
        s.age += dt;
        s.velocity.y -= kSnareGravity * dt;
        s.position += s.velocity * dt;
        const nu::Vec3 step = s.position - from;
        const float len = std::max(glm::length(step), 1.0e-5f);
        const nu::Vec3 dir = step / len;
        const auto world = physics().raycast(from, dir, len, blocksShots);
        const float worldT = world ? world->distance : len;

        const nu::Vec3 feet = character().position() - kUp * (kPlayerFootOffset + 0.5f * arch.snareRadius);
        const auto t = rayHitsCapsule(from, dir, feet, kPlayerCapsuleRadius + arch.snareRadius, kPlayerFootOffset + 0.5f * arch.snareRadius);
        if (t && *t <= worldT && !s.missed) {
            const nu::Vec3 at = from + dir * std::max(0.0f, *t);
            if (dashActive() || player_.knock.active()) {
                s.missed = true; // under it, or through it: it flies on
                if (aiDebug_) {
                    NU_GAME_INFO("The snare goes past him");
                }
            } else {
                strikeWithSnare(s, at, dir);
                continue;
            }
        }
        if (world) {
            s.gone = true;
            shatterSnare(from + dir * worldT, glm::reflect(s.velocity, world->normal) * 0.22f, 0.0f);
            abilityFx_.smash(from + dir * worldT, world->normal, dir, 0.3f, terrain_.surfaceHeight(s.position));
            sounds_.playAt(Sfx::SnareFall, from + dir * worldT);
        } else if (s.position.y < water) {
            s.gone = true;
            if (!arena_.island.walkable({s.position.x, s.position.z}, 0.0f, true)) {
                inkFx_.plunge({s.position.x, water, s.position.z}, 1.6f, false, InkSheet{{s.position.x, water, s.position.z}});
                sounds_.playAt(Sfx::InkSplat, s.position);
            }
        }
        s.gone = s.gone || s.age > 4.0f;
    }
    std::erase_if(snares_, [](const Snare& s) { return s.gone; });

    for (ChainBit& bit : chainBits_) {
        bit.wasAt = bit.body.position;
        bit.wasTurned = bit.body.rotation;
        updateShard(bit.body, terrain_.surfaceHeight(bit.body.position), dt);
    }
    std::erase_if(chainBits_, [](const ChainBit& bit) { return bit.body.age > bit.body.lifetime + kShardSink; });
}

void GameApp::strikeWithSnare(Snare& snare, const nu::Vec3& at, const nu::Vec3& dir) {
    snare.gone = true;
    const float damage = archetype(EnemyType::Warden).snareDamage;
    const bool warded = barrierActive();
    if (warded) { // it goes to pieces on the shell
        abilityFx_.strikeBarrier(at);
    }
    hitPlayer(damage, at, -1);
    if (warded || !canBeThrown()) {
        shatterSnare(at, -dir * 3.0f, 0.0f);
        sounds_.playAt(Sfx::SnareFall, at);
        if (aiDebug_) {
            NU_GAME_INFO("The snare breaks on {}", warded ? "his barrier" : "him");
        }
        return;
    }
    bindPlayer(dir);
}

void GameApp::bindPlayer(const nu::Vec3& dir) {
    breakOff();
    const nu::Vec3 front{playerAnim_.modelTransform()[2]};
    player_.bonds = {.time = 0.0f, .front = glm::normalize(nu::Vec3{front.x, 0.0f, front.z}), .from = glm::normalize(nu::Vec3{dir.x, 0.0f, dir.z} + nu::Vec3{1.0e-5f, 0.0f, 0.0f})};
    playerAnim_.trigger(PlayerAction::Bound);
    sounds_.play(Sfx::SnareCatch);
    cameraFeel_.shake(tuning_.feel.shakeSlam);
    cameraFeel_.kick(1.6f);
    if (aiDebug_) {
        NU_GAME_INFO("Scoriath is bound");
    }
}

void GameApp::updateBonds(float dt) {
    Bonds& b = player_.bonds;
    if (!b.active()) {
        return;
    }
    const float before = b.time;
    b.time += dt;
    const auto crossed = [&](float at) { return before < at && b.time >= at; };
    moveOverride_ = nu::Vec3{0.0f};
    for (const float at : kBoundStrains) {
        if (crossed(at)) {
            sounds_.play(Sfx::SnareStrain);
            cameraFeel_.shake(0.35f * tuning_.feel.shakeSlam);
        }
    }
    if (crossed(kBoundBurst)) {
        burstBonds();
    }
    if (b.time >= kBoundFree) {
        b = {};
        player_.spared = kSnareGrace;
        moveOverride_.reset();
        if (aiDebug_) {
            NU_GAME_INFO("Scoriath is free");
        }
    }
}

void GameApp::burstBonds() {
    sounds_.play(Sfx::SnareBreak);
    cameraFeel_.shake(tuning_.feel.shakeSlam);
    cameraFeel_.kick(1.2f);
    const nu::Vec3 middle = character().position() + kUp * 0.25f;
    burstSparks(middle);
    std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
    const BoundChain chain = boundChain(false);
    for (const nu::Mat4& ball : chain.balls) {
        const nu::Vec3 out = glm::normalize(nu::Vec3{ball[3].x - middle.x, 0.0f, ball[3].z - middle.z} + nu::Vec3{1.0e-4f, 0.0f, 0.0f});
        flingLink(ball, true, out * (3.6f + unit(rng_)) + kUp * (2.6f + unit(rng_)), 0.4f);
    }
    for (const nu::Mat4& link : chain.links) {
        const nu::Vec3 at{link[3]};
        const nu::Vec3 out = glm::normalize(nu::Vec3{at.x - middle.x, 0.0f, at.z - middle.z} + nu::Vec3{1.0e-4f, 0.0f, 0.0f});
        flingLink(link, false, out * (4.2f + 1.8f * unit(rng_)) + kUp * (2.2f + 1.8f * unit(rng_)) + nu::Vec3{unit(rng_), 0.0f, unit(rng_)} * 1.2f, linkHeat(static_cast<size_t>(&link - chain.links.data())));
    }
    motes_.puffAsh(playerFeet(), 16);
}

void GameApp::flingLink(const nu::Mat4& at, bool ball, const nu::Vec3& velocity, float heat) {
    constexpr size_t kMostBits = 260;
    if (chainBits_.size() >= kMostBits) {
        chainBits_.erase(chainBits_.begin());
    }
    std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
    ChainBit bit;
    bit.ball = ball;
    bit.heat = heat;
    bit.body.position = bit.wasAt = nu::Vec3{at[3]};
    bit.body.rotation = bit.wasTurned = glm::normalize(glm::quat_cast(nu::Mat3{glm::normalize(nu::Vec3{at[0]}), glm::normalize(nu::Vec3{at[1]}), glm::normalize(nu::Vec3{at[2]})}));
    bit.body.velocity = velocity;
    bit.body.spin = nu::Vec3{unit(rng_), unit(rng_), unit(rng_)} * (ball ? 6.0f : 16.0f);
    bit.body.half = ball ? nu::Vec3{kSnareBall} : nu::Vec3{0.5f * kSnareLink + 0.03f, 0.06f, 0.02f};
    bit.body.lifetime = 3.6f + 0.9f * unit(rng_);
    chainBits_.push_back(bit);
}

void GameApp::shatterSnare(const nu::Vec3& at, const nu::Vec3& velocity, float heat) {
    std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
    const auto thrown = [&](float loose) { return velocity + nu::Vec3{unit(rng_), 0.7f + 0.5f * unit(rng_), unit(rng_)} * loose; };
    for (int arm = 0; arm < kSnareArms; ++arm) {
        const nu::Vec3 out = heading(2.0944f * static_cast<float>(arm) + unit(rng_));
        for (int k = 0; k < kSnareArmLinks; ++k) {
            nu::Mat4 m = glm::mat4_cast(glm::angleAxis(3.0f * unit(rng_), glm::normalize(nu::Vec3{unit(rng_), unit(rng_), 0.2f})));
            m[3] = nu::Vec4{at + out * (kSnareLink * static_cast<float>(k)) + kUp * 0.05f, 1.0f};
            flingLink(m, false, thrown(2.4f), heat);
        }
        nu::Mat4 m{1.0f};
        m[3] = nu::Vec4{at + out * (kSnareLink * static_cast<float>(kSnareArmLinks)) + kUp * 0.1f, 1.0f};
        flingLink(m, true, thrown(1.6f), heat);
    }
}

void GameApp::dropBonds() {
    if (player_.bonds.active()) {
        player_.bonds = {};
        moveOverride_.reset();
    }
    for (Snare& s : snares_) { // not cleared: this may come out of updateSnares()
        s.gone = true;
    }
}

bool GameApp::wantsToThrow(const Enemy& enemy) const {
    return enemy.warden.lanternTime > kLinger && enemy.warden.snareCooldown <= 0.0f && enemy.warden.apart >= kSnareApart &&
           enemy.warden.charge < kFewestFlames;
}

} // namespace nine
