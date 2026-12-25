// The Unbound Wardens: who presses him and who gets round behind, their blows, the kick, the lantern that
// drinks his fire and gives it back, and what the survivor becomes. The rules are in encounter.hpp.
#include "game_app.hpp"

#include "encounter.hpp"
#include "enemy_clips.hpp"
#include "game_constants.hpp"
#include "game_math.hpp"
#include "kit_math.hpp"
#include "procgen.hpp"

#include "nu/core/log.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace nine {
namespace {

constexpr nu::Vec3 kUp{0.0f, 1.0f, 0.0f};
constexpr float kLevel = 1.0f;          ///< He strikes only at what stands about as high as he does.
constexpr float kFacing = 0.3f;         ///< Cosine: he turns to him before he strikes.
constexpr float kStandOff = 3.3f;       ///< The length of his axe: closer he does not walk.
constexpr float kBladeGap = 2.6f;       ///< A lunge ends this far from him.
constexpr float kHesitate = 1.2f;       ///< Seconds he goes after a chop that he cannot reach.
constexpr float kCircleSpeed = 2.3f;    ///< Round him, once he is on the ring.
constexpr float kGuardClose = 4.2f;     ///< He lowers the lantern when he comes this close.
constexpr float kChargedWait = 2.0f;    ///< From the last shot he caught to the first he sends back.
constexpr float kSwallow = 0.45f;       ///< Metres from the glass.
constexpr float kDrawnSpeed = 15.0f;    ///< Of a shot the lantern has hold of.
constexpr float kFlameRing = 6.0f;      ///< The flames gather this far round him...
constexpr float kFlameGather = 1.8f;    ///< ...or turn on him after this long.
constexpr float kBurstReach = 6.0f;     ///< The survivor's fire throws him back from here.
constexpr float kBootGap = 1.95f;       ///< From him to the one his boot meets, middle to middle.
constexpr float kRoundTime = 0.18f;     ///< Seconds he takes to come round first, with him right behind.
constexpr float kMercyWait = 1.45f;     ///< Into a knockdown: before that neither of them starts a blow.

[[nodiscard]] nu::Vec2 xz(const nu::Vec3& p) {
    return {p.x, p.z};
}

[[nodiscard]] nu::Vec3 heading(float yaw) {
    return {std::sin(yaw), 0.0f, std::cos(yaw)};
}

[[nodiscard]] const char* name(AxeBlow blow) {
    switch (blow) {
    case AxeBlow::Sweep: return "sweep";
    case AxeBlow::Backhand: return "backhand";
    case AxeBlow::Kick: return "kick";
    default: return "chop";
    }
}

} // namespace

Enemy* GameApp::brotherOf(const Enemy& warden) {
    for (Enemy& other : enemies_) {
        if (&other != &warden && other.type == EnemyType::Warden && other.alive) {
            return &other;
        }
    }
    return nullptr;
}

nu::Vec3 GameApp::lanternOf(const Enemy& warden) const {
    return enemyAnim_.lantern(static_cast<size_t>(&warden - enemies_.data()))
        .value_or(warden.position + heading(warden.yaw) * 1.4f + nu::Vec3{0.0f, 2.0f, 0.0f});
}

void GameApp::tickWarden(Enemy& enemy, float dt) {
    const EnemyArchetype& arch = archetype(enemy);
    WardenState& w = enemy.warden;
    const int most = std::max(1, arch.lanternCharges);
    w.kickCooldown = std::max(0.0f, w.kickCooldown - dt);
    w.lanternCooldown = std::max(0.0f, w.lanternCooldown - dt);
    w.snareCooldown = std::max(0.0f, w.snareCooldown - dt);
    w.apart = flatDistance(enemy.position, character().position()) >= arch.snareNear ? w.apart + dt : 0.0f;
    w.glow += (static_cast<float>(w.charge) / static_cast<float>(most) - w.glow) * std::min(1.0f, 5.0f * dt);
    if (!w.enraged || w.roarLeft > kWardenRoar - kRoarBurst) {
        return;
    }
    if (w.roarLeft <= 0.0f && w.lantern != LanternMove::Release && w.charge < most) { // his brother's fire breeds in it
        w.refill += dt;
        if (w.refill >= arch.enrageRefill) {
            w.refill = 0.0f;
            ++w.charge;
        }
    }
    // He burns, all the time.
    std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
    const auto points = enemyAnim_.embers(static_cast<size_t>(&enemy - enemies_.data()));
    for (int i = 0; i < 2 && !points.empty(); ++i) {
        const size_t at = std::uniform_int_distribution<size_t>(0, points.size() - 1)(rng_);
        TrailParticle fire;
        fire.position = points[at] + nu::Vec3{unit(rng_), 0.4f * unit(rng_), unit(rng_)} * 0.28f;
        fire.axis = glm::normalize(kUp + nu::Vec3{unit(rng_), 0.0f, unit(rng_)} * 0.25f);
        fire.scale = 0.16f + 0.05f * unit(rng_);
        fire.stretch = 1.6f + 0.3f * unit(rng_);
        fire.lifetime = 0.38f + 0.1f * unit(rng_);
        trailParticles_.push_back(fire);
    }
}

void GameApp::updateWardenRoar(Enemy& enemy, float dt) {
    const EnemyArchetype& arch = archetype(enemy);
    WardenState& w = enemy.warden;
    const float before = kWardenRoar - w.roarLeft;
    w.roarLeft = std::max(0.0f, w.roarLeft - dt);
    const float now = kWardenRoar - w.roarLeft;
    const nu::Vec3 glass = lanternOf(enemy);

    if (now >= kRoarDrink && now < kRoarBurst) {
        const float k = (now - kRoarDrink) / (kRoarBurst - kRoarDrink);
        w.charge = std::max(w.charge, static_cast<int>(std::lround(k * static_cast<float>(arch.lanternCharges))));
        const float full = arch.enrageHeal * enemy.maxHp;
        if (enemy.hp < full) {
            enemy.hp = std::min(full, enemy.hp + full * dt / (kRoarBurst - kRoarDrink));
        }
        // It comes out of the fallen one in an arc and is sucked in.
        for (const Enemy& fallen : enemies_) {
            if (fallen.type != EnemyType::Warden || fallen.alive) {
                continue;
            }
            std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
            const nu::Vec3 from = fallen.position + heading(fallen.yaw) * 1.6f + nu::Vec3{0.0f, 0.7f, 0.0f};
            for (int i = 0; i < 4; ++i) {
                const float u = std::fmod(now * 1.35f + 0.25f * static_cast<float>(i), 1.0f);
                const float loose = (1.0f - u) * 0.45f;
                const auto along = [&](float t) {
                    return glm::mix(from, glass, t * t * (3.0f - 2.0f * t)) + kUp * (1.6f * std::sin(3.1415927f * t));
                };
                TrailParticle fire;
                fire.position = along(u) + nu::Vec3{unit(rng_), unit(rng_), unit(rng_)} * loose;
                fire.axis = glm::normalize(along(std::min(1.0f, u + 0.05f)) - along(std::max(0.0f, u - 0.05f)) + kUp * 0.01f);
                fire.scale = 0.30f - 0.18f * u;
                fire.stretch = 1.8f;
                fire.lifetime = 0.26f;
                fire.clearAim = false;
                trailParticles_.push_back(fire);
            }
        }
        abilityFx_.gather(glass, k, dt);
    }

    const auto crossed = [&](float cue) { return before < cue && now >= cue; };
    if (crossed(kRoarDrink)) {
        sounds_.playAt(Sfx::FinisherHeal, glass);
    }
    if (crossed(kRoarBurst)) {
        const nu::Vec3 chest = enemy.position + nu::Vec3{0.0f, arch.halfHeight, 0.0f};
        const nu::Vec3 player = character().position();
        sounds_.playAt(Sfx::BruteWindup, chest);
        sounds_.playAt(Sfx::UltStart, chest);
        cameraFeel_.shake(1.5f * tuning_.feel.shakeSlam);
        for (int i = 0; i < 7; ++i) {
            const float a = 0.8976f * static_cast<float>(i);
            const nu::Vec3 out = i == 0 ? kUp : glm::normalize(nu::Vec3{std::sin(a), 0.35f, std::cos(a)});
            abilityFx_.burst(chest + out * (0.8f * arch.bodyRadius), out, 2.2f, false, enemy.position.y);
        }
        impactFlashes_.push_back({.position = chest, .color = {1.0f, 0.38f, 0.10f}, .radius = 16.0f, .intensity = 16.0f, .lifetime = 0.45f});
        motes_.puffAsh(enemy.position, tuning_.feel.footfallAsh * 4);
        if (flatDistance(player, enemy.position) < kBurstReach) {
            if (canBeThrown() && !barrierActive()) {
                knockPlayerDown(openWay(flatDir(enemy.position, player), 0.8f * arch.kickShove), 0.8f * arch.kickShove);
            }
        }
        NU_GAME_INFO("The surviving Warden burns with both fires (HP {:.0f}, {} flames)", enemy.hp, w.charge);
    }
    if (w.roarLeft <= 0.0f) {
        w.lanternCooldown = 1.0f;
    }
}

bool GameApp::tryKick(Enemy& enemy) {
    const EnemyArchetype& arch = archetype(enemy);
    const nu::Vec3 player = character().position();
    const float dist = flatDistance(enemy.position, player);
    if (enemy.warden.kickCooldown > 0.0f || enemy.warden.lantern == LanternMove::Release || !canBeThrown() || dist > arch.kickRange ||
        std::abs(player.y - kPlayerFootOffset - enemy.position.y) > kLevel ||
        stoneBeforeMouth(enemy.position, {player.x, enemy.position.y + arch.halfHeight, player.z})) {
        return false;
    }
    Enemy* brother = brotherOf(enemy);
    if (brother && !mayStrike(enemy, AxeBlow::Kick, *brother, arch)) {
        return false;
    }
    dropLantern(enemy.warden);
    enemy.warden.blow = AxeBlow::Kick;
    enemy.warden.lunge = std::max(0.0f, dist - kBootGap); // he steps in: the boot meets him
    enemy.warden.kickCooldown = arch.kickInterval;
    if (brother) { // he is not a ball
        brother->warden.kickCooldown = std::max(brother->warden.kickCooldown, 0.4f * arch.kickInterval);
    }
    enemy.lungeDir = heading(enemy.yaw);
    enemy.pace = enemy.yawRate = 0.0f;
    enemy.lungeHit = false;
    enemy.ai = EnemyAiState::Lunge;
    const float off = std::acos(std::clamp(glm::dot(enemy.lungeDir, flatDir(enemy.position, player)), -1.0f, 1.0f));
    enemy.lungeTimer = axeTiming(AxeBlow::Kick).swing + kRoundTime * glm::smoothstep(0.8f, 2.8f, off);
    // From here on it lands. Whatever he was about to do ends now.
    breakOff();
    player_.caughtBy = static_cast<int>(&enemy - enemies_.data());
    sounds_.playAt(Sfx::BruteSwing, enemy.position + nu::Vec3{0.0f, arch.halfHeight, 0.0f});
    if (aiDebug_) {
        NU_GAME_INFO("Warden {} kicks from {:.1f} m, {:.0f} degrees off", enemy.warden.mirrored ? "II" : "I", dist, glm::degrees(off));
    }
    return true;
}

void GameApp::startSwing(Enemy& enemy) {
    const EnemyArchetype& arch = archetype(enemy);
    const float dist = flatDistance(enemy.position, character().position());
    const float authored = axeTiming(enemy.warden.blow).travel * enemyModelScale(arch);
    // Only the sweep shoots forward. The backhand catches who stayed near: whoever dashed clear of the sweep is clear of both.
    enemy.warden.lunge = enemy.warden.blow == AxeBlow::Sweep ? std::clamp(dist - kBladeGap, 0.45f * authored, arch.sweepLunge) : authored;
    enemy.lungeDir = heading(enemy.yaw);
    enemy.pace = enemy.yawRate = 0.0f;
    enemy.lungeHit = false;
    enemy.ai = EnemyAiState::Lunge;
    enemy.lungeTimer = axeTiming(enemy.warden.blow).swing;
    enemy.warden.slash = 0;
    sounds_.playAt(arch.attackSfx, enemy.position + nu::Vec3{0.0f, arch.halfHeight, 0.0f});
}

void GameApp::updateAxe(Enemy& enemy, float dt) {
    const EnemyArchetype& arch = archetype(enemy);
    WardenState& w = enemy.warden;
    const AxeTiming timing = axeTiming(w.blow);
    const float before = timing.swing - enemy.lungeTimer;
    enemy.lungeTimer -= dt;
    const float now = timing.swing - enemy.lungeTimer;
    const nu::Vec3 player = character().position();
    const nu::Vec3 toPlayer = flatDir(enemy.position, player);

    // The boot is on him before it lands, wherever he stands; the backhand is hauled round to wherever he has got to.
    float turn = w.blow == AxeBlow::Backhand && now < timing.from ? glm::radians(230.0f) * dt : 0.0f;
    if (w.blow == AxeBlow::Kick && now < timing.contact) {
        const float off = std::acos(std::clamp(glm::dot(enemy.lungeDir, toPlayer), -1.0f, 1.0f));
        turn = off * std::min(1.0f, 1.6f * dt / std::max(0.75f * timing.contact - now, dt));
    }
    if (turn > 0.0f) {
        enemy.lungeDir = rotateToward(enemy.lungeDir, toPlayer, turn);
        enemy.yaw = std::atan2(enemy.lungeDir.x, enemy.lungeDir.z);
    }

    // His weight goes with it: up to him, not through him.
    const nu::Vec3 stood = enemy.position;
    float step = w.lunge * (axeTravel(w.blow, now) - axeTravel(w.blow, before));
    if (step > 0.0f) {
        const nu::Vec3 to = player - enemy.position;
        const float ahead = to.x * enemy.lungeDir.x + to.z * enemy.lungeDir.z;
        const float aside = std::abs(to.x * enemy.lungeDir.z - to.z * enemy.lungeDir.x);
        if (ahead > 0.0f && aside < arch.bodyRadius + kPlayerCapsuleRadius) {
            step = std::min(step, std::max(0.0f, ahead - arch.bodyRadius - 0.7f));
        }
        moveEnemy(enemy, enemy.lungeDir * step);
        if (w.blow == AxeBlow::Sweep || w.blow == AxeBlow::Backhand) { // the ash he tears up with him
            motes_.puffAsh(stood + kUp * 0.1f, tuning_.feel.footfallAsh);
        }
    }
    const float quick = std::max(0.0f, timing.contact - 0.1f); // the backhand is hauled back first: that cuts nothing
    if (w.blow != AxeBlow::Kick && now > quick && now <= timing.until + 0.05f) {
        trailAxe(enemy, stood, std::max(before, quick), now);
    }

    const bool lands = before < timing.contact && now >= timing.contact;
    if (lands && w.blow == AxeBlow::Chop) {
        nu::Vec3 tip = enemy.position + enemy.lungeDir * arch.slamReach;
        tip.y = terrain_.surfaceHeight(tip);
        sounds_.playAt(Sfx::BruteSlam, tip);
        cameraFeel_.shake(1.35f * tuning_.feel.shakeSlam * std::clamp(1.4f - flatDistance(enemy.position, player) / 12.0f, 0.0f, 1.0f));
        for (const float along : {0.55f, 0.78f, 1.0f}) {
            motes_.puffAsh(glm::mix(enemy.position, tip, along) + kUp * 0.08f, tuning_.feel.footfallAsh * 3);
        }
        const nu::Vec3 split = tip - enemy.lungeDir * 0.3f;
        abilityFx_.smash(split, kUp, enemy.lungeDir, 1.7f, tip.y); // the paving breaks where the blade goes in
    }
    if (w.blow == AxeBlow::Kick) {
        if (lands && player_.caughtBy == static_cast<int>(&enemy - enemies_.data())) {
            landKick(enemy);
        }
    } else if (!enemy.lungeHit && (lands || (now >= timing.contact && now <= timing.until)) && axeInReach(enemy, arch, player) &&
        std::abs(player.y - kPlayerFootOffset - enemy.position.y) < kLevel) {
        const nu::Vec3 chest = enemy.position + nu::Vec3{0.0f, arch.halfHeight, 0.0f};
        if (!stoneBeforeMouth(enemy.position, {player.x, chest.y, player.z})) {
            enemy.lungeHit = true;
            if (barrierActive()) {
                abilityFx_.strikeBarrier(chest);
            }
            hitPlayer(w.blow == AxeBlow::Chop ? arch.attackDamage : arch.sweepDamage, chest,
                      static_cast<int>(&enemy - enemies_.data()));
            if (aiDebug_) {
                NU_GAME_INFO("Warden {} hit at {:.1f} m (player HP {})", name(w.blow), flatDistance(enemy.position, player), run_.hp);
            }
        }
    }
    // Returning Fire may already have interrupted this swing.
    if (enemy.lungeTimer > 0.0f || !enemy.alive || enemy.ai != EnemyAiState::Lunge) {
        return;
    }
    if (aiDebug_ && !enemy.lungeHit) {
        NU_GAME_INFO("Warden {} missed", name(w.blow));
    }
    if (w.enraged && w.blow == AxeBlow::Sweep) {
        w.blow = AxeBlow::Backhand;
        startSwing(enemy);
        return;
    }
    enemy.ai = EnemyAiState::Recover;
    enemy.recoverTimer = recoverSeconds(enemy, arch);
    if (w.blow == AxeBlow::Kick) {
        enemy.attackCooldown = std::max(enemy.attackCooldown, enemy.recoverTimer + 0.15f);
        return;
    }
    enemy.attackCooldown = enemy.recoverTimer + arch.attackInterval * (w.enraged ? arch.enrageRest : 1.0f);
    if (Enemy* brother = brotherOf(enemy); brother && brother->warden.lantern == LanternMove::Down) {
        w.pressing = false; // your turn
        brother->warden.pressing = true;
    }
}

void GameApp::trailAxe(Enemy& enemy, const nu::Vec3& from, float before, float now) {
    // The blade crosses metres in a tick: the arc is drawn from the clip, finer than the ticks.
    constexpr int kFine = 6;
    for (int i = 1; i <= kFine; ++i) {
        const float k = static_cast<float>(i) / kFine;
        const auto edge = enemyAnim_.axeEdge(enemy, name(enemy.warden.blow), glm::mix(before, now, k), glm::mix(from, enemy.position, k), archetype(enemy));
        if (!edge) {
            return;
        }
        if (enemy.warden.slash == 0) {
            enemy.warden.slash = abilityFx_.beginSlash((*edge)[0], (*edge)[1], enemy.warden.enraged ? 0.30f : 0.24f);
        } else {
            abilityFx_.extendSlash(enemy.warden.slash, (*edge)[0], (*edge)[1], (1.0f - k) * (now - before), enemy.position.y);
        }
    }
}

void GameApp::landKick(Enemy& enemy) {
    const EnemyArchetype& arch = archetype(enemy);
    const nu::Vec3 player = character().position();
    const nu::Vec3 away = flatDir(enemy.position, player);
    const nu::Vec3 boot = player - away * 0.35f + kUp * 0.25f;
    player_.caughtBy = -1;
    enemy.lungeHit = true;
    if (barrierActive()) { // it takes the pain, not the weight
        abilityFx_.strikeBarrier(boot);
    }
    hitPlayer(arch.kickDamage, boot, static_cast<int>(&enemy - enemies_.data()));
    sounds_.playAt(Sfx::FinisherBlow, player);
    sounds_.playAt(Sfx::SlashHit, player);
    cameraFeel_.shake(tuning_.feel.shakeSlam);
    abilityFx_.smash(boot, away, away, 0.7f, enemy.position.y);
    motes_.puffAsh(boot, tuning_.feel.footfallAsh * 2);
    hitstopTimer_ = std::max(hitstopTimer_, tuning_.feel.hitstopFinisher); // the leg stands there; he is already flying
    if (aiDebug_) {
        NU_GAME_INFO("Warden kick lands at {:.1f} m (player HP {})", flatDistance(enemy.position, player), run_.hp);
    }
    if (isSimulating() && run_.hp > 0.0f) {
        knockPlayerDown(openWay(away, arch.kickShove), arch.kickShove);
    }
}

nu::Vec3 GameApp::openWay(const nu::Vec3& away, float metres) {
    const nu::Vec3 at = character().position();
    const float yaw = std::atan2(away.x, away.z);
    nu::Vec3 best = away;
    constexpr float kNear = 2.0f; // beside an edge or a stone he stands outside the grid himself: there only what is solid counts
    const float inside = arena_.island.edgeDistance(xz(at));
    float most = -1.0f;
    for (const float off : {0.0f, 0.25f, -0.25f, 0.5f, -0.5f, 0.75f, -0.75f, 1.0f, -1.0f, 1.3f, -1.3f, 1.55f, -1.55f}) {
        const nu::Vec3 dir = heading(yaw + off);
        if (stoneBeforeMouth(at, at + dir * kNear)) {
            continue;
        }
        const auto open = [&](float along) {
            const nu::Vec2 p = xz(at + dir * along);
            return !nav_.valid() || nav_.isWalkable(p) || (along <= kNear && arena_.island.walkable(p, std::clamp(inside - 0.02f, 0.0f, 0.5f), exitOpen()));
        };
        float room = 0.0f;
        while (room < metres && open(room + 0.5f)) {
            room += 0.5f;
        }
        if (room > most + 0.6f) {
            most = room;
            best = dir;
        }
    }
    return best;
}

void GameApp::updateWardenAi(Enemy& enemy, float dt) {
    const EnemyArchetype& arch = archetype(enemy);
    WardenState& w = enemy.warden;
    const nu::Vec3 player = character().position();
    const nu::Vec3 toPlayer = flatDir(enemy.position, player);
    const float dist = flatDistance(enemy.position, player);
    Enemy* brother = brotherOf(enemy);
    enemy.ai = EnemyAiState::Chase;

    if (w.snareTime >= 0.0f) { // his axe stands in the ground: he goes through with it
        updateSnareThrow(enemy, dt);
        return;
    }
    if (tryKick(enemy)) {
        return;
    }
    if (w.lantern != LanternMove::Down) {
        updateLantern(enemy, dt);
        return;
    }
    if (maySnare(enemy, brother)) {
        startSnare(enemy);
        return;
    }

    // The lantern: to eat his shots from afar, now and then closer in; and once there is fire in it, to spill it.
    const bool spill = w.charge >= kFewestFlames;
    const float held = snaredFor(player_.bonds, snareInAir());
    const float looseIn = brother ? snareLooseIn(brother->warden) : -1.0f;
    const bool wants = spill && (held > 0.0f || looseIn >= 0.0f) ? false : spill ? dist > kGuardClose
                             : dist > arch.guardRange || (dist > kGuardClose + 1.0f && std::uniform_real_distribution<float>(0.0f, 1.0f)(rng_) < arch.guardChance * dt);
    if (wants && dist < arch.guardFar && w.lanternCooldown <= 0.0f && glm::dot(heading(enemy.yaw), toPlayer) > kFacing &&
        !(brother && (brother->warden.lantern != LanternMove::Down || brother->warden.roarLeft > 0.0f)) &&
        !stoneBeforeMouth(enemy.position, player)) {
        w.lantern = LanternMove::Raise;
        w.lanternTime = 0.0f;
        w.spill = spill;
        if (aiDebug_) {
            NU_GAME_INFO("Warden raises his lantern to {} at {:.1f} m ({} flames)", spill ? "spill it" : "drink", dist, w.charge);
        }
        updateLantern(enemy, dt);
        return;
    }

    // While his brother drinks he leaves him the shots; then the fight up close is his.
    const LanternMove his = brother ? brother->warden.lantern : LanternMove::Down;
    const bool keepsOff = brother && !brother->warden.spill &&
                          (his == LanternMove::Raise || (his == LanternMove::Guard && brother->warden.lanternTime < arch.guardAlone));
    if (!brother || his != LanternMove::Down) {
        w.pressing = !keepsOff;
        if (brother) {
            brother->warden.pressing = false;
        }
    } else if (w.pressing == brother->warden.pressing) {
        w.pressing = dist <= flatDistance(brother->position, player);
        brother->warden.pressing = !w.pressing;
    }
    // Behind a column he is out of reach from this side: the other one takes him, or he goes round it himself.
    // The same goes for a step too high or too low for him to strike from.
    const bool level = std::abs(player.y - kPlayerFootOffset - enemy.position.y) <= kLevel;
    const bool blocked = dist < arch.ringRadius + 1.0f &&
                         stoneBeforeMouth(enemy.position, {player.x, enemy.position.y + arch.halfHeight, player.z}).has_value();
    w.blocked = blocked || (!level && dist < arch.ringRadius + 1.0f) ? w.blocked + dt : 0.0f;
    if (brother && w.pressing && w.blocked > 0.5f && brother->warden.lantern == LanternMove::Down && brother->warden.blocked <= 0.0f) {
        w.pressing = false;
        brother->warden.pressing = true;
    }
    const float run = arch.chaseSpeed * (w.enraged ? arch.enrageSpeed : 1.0f) * enemyMoveMultiplier(enemy);
    if (w.pressing) {
        nu::Vec3 goal = player;
        if (blocked) {
            const float at = std::atan2(-toPlayer.x, -toPlayer.z) + (w.mirrored ? -0.8f : 0.8f);
            goal = player + heading(at) * kStandOff;
            if (const std::optional<nu::Vec2> open = nearestWalkable(nav_, xz(goal), 2.0f)) {
                goal = {open->x, goal.y, open->y};
            }
        }
        steerTo(enemy, goal);
        const bool stuck = !enemy.pathReached && enemy.pathIndex >= enemy.path.size();
        if ((dist <= kStandOff && !blocked && level) || stuck || !followPath(enemy, run, dt)) {
            stride(enemy, toPlayer, 0.0f, dt); // at his feet, or as close as he can get: watch him
        }
    } else {
        nu::Vec3 spot = flankSpot(enemy.position, brother->position, player, arch.ringRadius);
        if (const std::optional<nu::Vec2> open = nearestWalkable(nav_, xz(spot), 2.0f)) {
            spot = {open->x, spot.y, open->y};
        }
        const float left = flatDistance(enemy.position, spot);
        bool going = left > 0.7f;
        if (going) {
            enemy.repathTimer = std::min(enemy.repathTimer, 0.12f); // the spot moves on ahead of him
            steerTo(enemy, spot);
            going = followPath(enemy, left > 3.0f || dist > arch.ringRadius + 2.5f ? run : kCircleSpeed * enemyMoveMultiplier(enemy), dt);
        }
        if (!going) {
            stride(enemy, toPlayer, 0.0f, dt);
        }
    }

    // Within reach, on his level, facing him, nothing in the way, and not on top of his brother's blow.
    if (keepsOff || (player_.knock.active() && player_.knock.time < kMercyWait) || player_.caughtBy >= 0 || enemy.attackCooldown > 0.0f || dist > arch.sweepRange || !level ||
        glm::dot(heading(enemy.yaw), toPlayer) < kFacing) {
        return;
    }
    AxeBlow blow = w.sweepNext ? AxeBlow::Sweep : AxeBlow::Chop;
    if (dist > arch.attackRange && blow == AxeBlow::Chop) {
        w.hesitated += dt; // the chop is too short, and he keeps away from it
        if (w.pressing && w.hesitated < kHesitate) {
            return;
        }
        blow = AxeBlow::Sweep;
    }
    if (blocked || (brother && !mayStrike(enemy, blow, *brother, arch)) || !mayStrikeSnared(secondsToLand(enemy, blow, arch), held, looseIn)) {
        return;
    }
    w.hesitated = 0.0f;
    w.blow = blow;
    w.sweepNext = blow == AxeBlow::Chop;
    enemy.lungeDir = toPlayer;
    beginEnemyWindup(enemy);
    if (aiDebug_) {
        NU_GAME_INFO("Warden {} winds up a {} at {:.1f} m{}", w.mirrored ? "II" : "I", name(blow), dist, w.pressing ? "" : ", from the flank");
    }
}

void GameApp::updateLantern(Enemy& enemy, float dt) {
    const EnemyArchetype& arch = archetype(enemy);
    WardenState& w = enemy.warden;
    const nu::Vec3 player = character().position();
    const nu::Vec3 toPlayer = flatDir(enemy.position, player);
    const float dist = flatDistance(enemy.position, player);
    const auto next = [&w](LanternMove move) {
        w.lantern = move;
        w.lanternTime = 0.0f;
    };
    const float hurry = w.enraged ? arch.enrageRest : 1.0f;
    w.lanternTime += dt;
    switch (w.lantern) {
    case LanternMove::Raise:
        stride(enemy, toPlayer, 0.0f, dt);
        if (w.lanternTime >= kGuardRaise) {
            next(w.spill ? LanternMove::Release : LanternMove::Guard);
            w.toLoose = w.charge;
            w.loosed = 0;
        }
        break;
    case LanternMove::Guard:
        steerTo(enemy, player);
        if (dist <= kGuardClose || !followPath(enemy, arch.guardSpeed * enemyMoveMultiplier(enemy), dt)) {
            stride(enemy, toPlayer, 0.0f, dt);
        }
        if (w.lanternTime > 0.6f && (dist < kGuardClose || w.charge >= arch.lanternCharges || (brotherOf(enemy) == nullptr && wantsToThrow(enemy)) || w.lanternTime >= arch.guardSeconds)) {
            next(LanternMove::Lower);
        }
        break;
    case LanternMove::Lower:
        stride(enemy, toPlayer, 0.0f, dt);
        if (w.lanternTime >= kGuardLower) {
            dropLantern(w);
            w.lanternCooldown = w.charge >= kFewestFlames ? kChargedWait : arch.guardInterval * hurry;
        }
        break;
    case LanternMove::Release:
        stride(enemy, toPlayer, 0.0f, dt, 0.4f);
        while (w.loosed < w.toLoose &&
               w.lanternTime >= kReleaseOut + kReleaseSpan * static_cast<float>(w.loosed) / static_cast<float>(std::max(1, w.toLoose - 1))) {
            looseFlame(enemy, w.loosed++, w.toLoose);
            w.charge = std::max(0, w.charge - 1);
        }
        if (w.lanternTime >= kRelease) {
            dropLantern(w);
            w.lanternCooldown = arch.guardInterval * hurry;
        }
        break;
    case LanternMove::Down:
        break;
    }
}

void GameApp::looseFlame(Enemy& enemy, int index, int count) {
    const EnemyArchetype& arch = archetype(enemy);
    std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
    // By turns to his left and to his right, each a little less far out.
    const float side = index % 2 == 0 ? 1.0f : -1.0f;
    const float wide = 2.1f * (1.0f - static_cast<float>(index / 2) / static_cast<float>(std::max(1, (count + 1) / 2)));
    const nu::Vec3 flat = heading(enemy.yaw + side * wide + 0.15f * unit(rng_));

    Projectile flame;
    flame.flame = true;
    flame.owner = ProjectileOwner::Enemy;
    flame.position = lanternOf(enemy);
    flame.velocity = glm::normalize(flat + kUp * (0.75f + 0.3f * unit(rng_))) * arch.flameSpeed;
    flame.lifetime = 6.5f;
    flame.radius = 0.28f;
    flame.damage = arch.flameDamage;
    flame.bearing = enemy.yaw + 3.1415927f + side * (wide + 0.35f) + 0.2f * unit(rng_); // of the spot round him it makes for
    flame.seed = 3.0f * unit(rng_);
    flame.wake = abilityFx_.launch(flame.position, glm::normalize(flame.velocity), nu::Vec3{0.0f}, 1.6f);
    projectiles_.push_back(flame);
    enemy.warden.glow += 0.25f;
    sounds_.playAt(Sfx::FireballCast, flame.position);
    if (aiDebug_ && index == 0) {
        NU_GAME_INFO("Warden spills {} flames", count);
    }
}

void GameApp::steerFlame(Projectile& flame, float dt) {
    const EnemyArchetype& arch = archetype(EnemyType::Warden);
    const nu::Vec3 player = character().position();
    float speed = std::max(glm::length(flame.velocity), 1.0f);
    nu::Vec3 dir = flame.velocity / speed;
    const float age = flame.age += dt;

    if (!flame.homing) {
        nu::Vec3 spot = player + heading(flame.bearing) * kFlameRing + kUp * (2.2f + 0.35f * flame.seed);
        spot.y = std::max(spot.y, terrain_.surfaceHeight(flame.position) + 1.6f);
        const nu::Vec3 to = spot - flame.position;
        const float curl = 0.5f * std::sin(7.0f * age + 2.0f * flame.seed);
        const nu::Vec3 want = to + glm::cross(to, kUp) * curl;
        dir = bendToward(dir, want, glm::radians(420.0f) * std::clamp((age - 0.18f) / 0.35f, 0.0f, 1.0f) * dt);
        speed += (arch.flameSpeed - speed) * std::min(1.0f, 4.0f * dt);
        flame.homing = glm::length(to) < 1.7f || age > kFlameGather;
        if (flame.homing) {
            flame.age = 0.0f;
        }
    } else if (!flame.spent) {
        // It hangs for a breath, finds him, and comes; a flame that has shot past him does not turn back.
        const nu::Vec3 to = player - flame.position;
        const float gap = glm::length(to);
        const nu::Vec3 want = to + glm::cross(to, kUp) * (0.28f * std::sin(9.0f * age + 3.0f * flame.seed) * std::min(1.0f, gap / 6.0f));
        const bool found = glm::dot(dir, to) > 0.8f * gap;
        dir = bendToward(dir, want, glm::radians(found ? arch.flameTurn : 3.0f * arch.flameTurn) * dt);
        const float hang = std::clamp(age / 0.45f, 0.0f, 1.0f);
        speed += (arch.flameSpeed * glm::mix(0.35f, 1.0f, hang) - speed) * std::min(1.0f, 9.0f * dt);
        flame.spent = age > arch.flameHunt || (age > 0.5f && gap < 4.0f && glm::dot(dir, to) < 0.0f);
    }
    flame.velocity = dir * speed;
}

bool GameApp::drawIntoLantern(Projectile& shot, float dt) {
    float speed = glm::length(shot.velocity);
    if (speed < 1.0e-3f) {
        return false;
    }
    nu::Vec3 dir = shot.velocity / speed;
    for (size_t i = 0; i < enemies_.size() && shot.drawnBy < 0; ++i) {
        const Enemy& e = enemies_[i];
        if (e.type == EnemyType::Warden && e.alive && e.warden.lantern == LanternMove::Guard &&
            lanternDraws(shot.position, dir, lanternOf(e), heading(e.yaw), archetype(e).lanternReach)) {
            shot.drawnBy = static_cast<int>(i);
            shot.lifetime = std::max(shot.lifetime, 2.0f);
        }
    }
    if (shot.drawnBy < 0) {
        return false;
    }
    Enemy& enemy = enemies_[static_cast<size_t>(shot.drawnBy)];
    if (!enemy.alive || (enemy.warden.lantern != LanternMove::Guard && enemy.warden.lantern != LanternMove::Lower)) {
        shot.drawnBy = -1; // it lets go
        shot.velocity = dir * tuning_.player.fireball.speed;
        return false;
    }
    const nu::Vec3 glass = lanternOf(enemy);
    const nu::Vec3 to = glass - shot.position;
    const float gap = glm::length(to);
    if (gap < kSwallow + speed * dt) {
        abilityFx_.extendWake(shot.wake, glass);
        abilityFx_.gather(glass, 0.5f, dt);
        abilityFx_.gather(glass, 0.5f, dt);
        WardenState& w = enemy.warden;
        w.charge = std::min(archetype(enemy).lanternCharges, w.charge + (shot.heavy ? 2 : 1));
        w.glow += 0.6f;
        sounds_.playAt(Sfx::FinisherHeal, glass, 0.55f);
        if (aiDebug_) {
            NU_GAME_INFO("The lantern swallows a shot: {} flames", w.charge);
        }
        return true;
    }
    // Round the straight line in an ever tighter coil.
    const nu::Vec3 across = glm::normalize(glm::cross(to, kUp) + nu::Vec3{1.0e-4f, 0.0f, 0.0f});
    const nu::Vec3 over = glm::cross(across, to / gap);
    const float angle = 11.0f * (shot.drawn += dt) + 2.4f * static_cast<float>(shot.wake % 7);
    const nu::Vec3 want = to / gap + (across * std::cos(angle) + over * std::sin(angle)) * (0.85f * glm::smoothstep(0.4f, 3.5f, gap));
    dir = glm::normalize(glm::mix(dir, glm::normalize(want), 1.0f - std::exp(-13.0f * dt)));
    speed += (kDrawnSpeed - speed) * (1.0f - std::exp(-7.0f * dt));
    shot.velocity = dir * speed;
    return false;
}

bool GameApp::canBeThrown() const {
    return isSimulating() && !ultCasting() && !player_.finisher.active() && !helpless() && player_.spared <= 0.0f;
}

void GameApp::breakOff() {
    if (dashActive()) {
        endDash("struck");
    }
    // The wave he was about to throw is lost, not spent.
    player_.waveCharges = std::min(waveMaxCharges(), player_.waveCharges + static_cast<int>(player_.windups.size()));
    player_.windups.clear();
    player_.braceTimer = 0.0f;
}

void GameApp::knockPlayerDown(const nu::Vec3& dir, float metres) {
    breakOff();
    player_.caughtBy = -1;
    player_.bonds = {};
    player_.knock = {.dir = dir, .metres = metres, .time = 0.0f, .from = character().position()};
    playerAnim_.trigger(PlayerAction::Knockdown, dir);
}

void GameApp::updateKnockdown(float dt) {
    player_.spared = std::max(0.0f, player_.spared - dt);
    if (player_.caughtBy >= 0) {
        const auto by = static_cast<size_t>(player_.caughtBy);
        if (by < enemies_.size() && enemies_[by].alive && !enemies_[by].held() && enemies_[by].ai == EnemyAiState::Lunge &&
            enemies_[by].warden.blow == AxeBlow::Kick) {
            moveOverride_ = nu::Vec3{0.0f};
        } else { // he was stopped before it landed
            player_.caughtBy = -1;
            moveOverride_.reset();
        }
        return;
    }
    Knockdown& k = player_.knock;
    if (!k.active()) {
        return;
    }
    const float before = k.time;
    k.time += dt;
    if (aiDebug_ && before < kKnockStill && k.time >= kKnockStill) {
        NU_GAME_INFO("Thrown {:.1f} of {:.1f} m", flatDistance(k.from, character().position()), k.metres);
    }
    if (k.time >= kKnockFree) {
        k = {};
        player_.spared = kKnockMercy;
        moveOverride_.reset();
        return;
    }
    const nu::Vec3 at = character().position();
    const nu::Vec3 feet = at - kUp * kPlayerFootOffset;
    if (before < kKnockDown && k.time >= kKnockDown) {
        sounds_.play(Sfx::LandHeavy);
        sounds_.playAt(Sfx::FinisherSlam, feet, 0.7f);
        cameraFeel_.shake(0.8f * tuning_.feel.shakeSlam);
        motes_.puffAsh(feet + k.dir * 0.4f, tuning_.feel.footfallAsh * 4);
    } else if (k.time > kKnockDown && k.time < kKnockStill - 0.12f) {
        motes_.puffAsh(feet + k.dir * 0.2f, 1); // he ploughs through it
    }
    // At the shore he comes down short of it; along it, or back from it, he may always go.
    const float speed = knockSpeed(k);
    const nu::Vec3 ahead = at + k.dir * (0.35f + 2.0f * speed * dt);
    const bool open = arena_.island.walkable(xz(ahead), std::clamp(arena_.island.edgeDistance(xz(at)) - 0.02f, 0.0f, 0.5f), exitOpen());
    moveOverride_ = speed > 0.0f && open ? k.dir : nu::Vec3{0.0f};
}

void GameApp::drawWardenLights(nu::RenderScene& scene, const SpriteView& sprites) const {
    using procgen::hash01;
    using procgen::range;
    for (size_t i = 0; i < enemies_.size(); ++i) {
        const Enemy& e = enemies_[i];
        if (e.type != EnemyType::Warden || !e.alive) {
            continue;
        }
        const float time = scene.time;
        const float phase = 3.7f * static_cast<float>(i);
        const float flicker = 0.86f + 0.14f * std::sin(time * 11.0f + phase) * std::sin(time * 6.1f + 0.4f * phase);
        if (e.warden.enraged && e.warden.roarLeft <= kWardenRoar - kRoarBurst) {
            scene.pointLights.push_back({e.position + enemyAnim_.renderOffset(i) + nu::Vec3{0.0f, 2.2f, 0.0f}, 8.0f, {1.0f, 0.26f, 0.06f}, 4.0f * flicker});
        }
        const float glow = std::min(e.warden.glow, 1.4f);
        const auto frame = enemyAnim_.lanternFrame(i);
        if (glow < 0.015f || !frame) {
            continue; // an empty cage: no light, no fire
        }
        // Everything below lives in the lantern's own space, so it swings with it: the floor of the cage, its lid,
        // and the glass kLampWide round its middle.
        constexpr float kLampFloor = -0.475f;
        constexpr float kLampLid = -0.165f;
        constexpr float kLampWide = 0.095f;
        const float full = std::min(glow, 1.0f);
        const float scale = glm::length(nu::Vec3{(*frame)[1]});
        const auto in = [&](float x, float y, float z) { return nu::Vec3{*frame * nu::Vec4{x, y, z, 1.0f}}; };
        const nu::Vec3 middle = in(0.0f, 0.5f * (kLampFloor + kLampLid), 0.0f);
        const nu::Vec3 up = glm::normalize(kUp * 1.4f + nu::Vec3{(*frame)[1]} / scale); // a flame stands up, whatever its lamp does
        const float beat = full > 0.95f ? 1.0f + 0.22f * std::sin(time * 9.0f + phase) : 1.0f; // brim-full: it throbs

        // The fire: from a lick on the floor of the cage to one that fills it.
        const float tall = glm::mix(0.10f, 0.34f, std::sqrt(full)) * scale;
        const int puffs = 3 + static_cast<int>(5.0f * full);
        for (int k = 0; k < puffs; ++k) {
            const float turn = time * range(k, 911, 1.7f, 2.6f) + hash01(k, 912);
            const float life = turn - std::floor(turn);
            const int id = k + 31 * (static_cast<int>(turn) % 97);
            const float wide = 0.05f * full;
            const nu::Vec3 root = in(range(id, 913, -wide, wide), kLampFloor + 0.02f, range(id, 914, -wide, wide));
            appendFire(sprites, root + up * (tall * (0.22f + 0.42f * life)), up, (0.11f + 0.13f * full) * scale * (1.0f - 0.35f * life), 0.62f * tall + 0.05f,
                       (0.70f + 0.45f * full) * flicker * beat, 0.85f * std::min(1.0f, 6.0f * life) * std::min(1.0f, 3.0f * (1.0f - life)), 0.75f * life,
                       static_cast<float>(id % 53), scene.draws, false);
        }
        // Nearly full, it no longer holds it: tongues of it lick out between the bars.
        const float wild = glm::smoothstep(0.55f, 1.0f, full);
        for (int k = 0; k < 6 && wild > 0.0f; ++k) {
            const float turn = time * range(k, 941, 1.3f, 2.1f) + hash01(k, 942);
            const float life = turn - std::floor(turn);
            const int id = k + 37 * (static_cast<int>(turn) % 83);
            const float way = 6.2831853f * hash01(id, 943);
            const nu::Vec3 root = in(std::sin(way) * 0.12f, range(id, 944, -0.40f, -0.20f), std::cos(way) * 0.12f);
            const nu::Vec3 axis = glm::normalize(glm::normalize(root - middle) * (0.7f - 0.5f * life) + kUp);
            appendFire(sprites, root + axis * (0.22f * life * scale), axis, (0.15f - 0.05f * life) * scale, (0.24f + 0.14f * life) * scale,
                       0.95f * flicker * beat, 0.8f * wild * std::min(1.0f, 6.0f * life) * (1.0f - life), life, static_cast<float>(id % 47), scene.draws, false);
        }
        // Embers, whirling round in it: more of them, and faster, the more it holds.
        const int embers = 4 + static_cast<int>(34.0f * full);
        for (int k = 0; k < embers; ++k) {
            const float turn = time * range(k, 921, 0.35f, 0.85f) * (0.7f + 0.9f * full) + hash01(k, 922);
            const float life = turn - std::floor(turn);
            const float round = 6.2831853f * hash01(k, 923) + (time + phase) * range(k, 924, 2.2f, 5.0f) * (0.6f + full);
            const float reach = kLampWide * std::sqrt(range(k, 925, 0.12f, 1.0f)) * (0.85f + 0.15f * std::sin(5.0f * time + 9.0f * hash01(k, 926)));
            const nu::Vec3 at = in(std::sin(round) * reach, glm::mix(kLampFloor, kLampLid, life), std::cos(round) * reach);
            const nu::Vec3 along = in(std::sin(round + 0.16f) * reach, glm::mix(kLampFloor, kLampLid, life + 0.02f), std::cos(round + 0.16f) * reach) - at;
            const float shine = std::min(1.0f, 5.0f * life) * std::min(1.0f, 4.0f * (1.0f - life));
            appendSpark(sprites, at, along, range(k, 927, 0.004f, 0.009f), nu::Vec3{6.5f, 1.9f, 0.32f} * (shine * (0.7f + 0.9f * full)), scene.draws);
        }
        // Some get out between the bars, once there are enough of them.
        const int loose = static_cast<int>(9.0f * full * full);
        for (int k = 0; k < loose; ++k) {
            const float turn = time * range(k, 931, 0.7f, 1.2f) + hash01(k, 932);
            const float life = turn - std::floor(turn);
            const int id = k + 41 * (static_cast<int>(turn) % 89);
            const float way = 6.2831853f * hash01(id, 933);
            const nu::Vec3 out{std::sin(way), 0.0f, std::cos(way)};
            const nu::Vec3 at = in(out.x * 0.13f, range(id, 934, -0.42f, -0.18f), out.z * 0.13f) + (out * 0.22f + kUp * (0.75f * life)) * life;
            appendSpark(sprites, at, (out * 0.2f + kUp) * 0.03f, 0.008f, nu::Vec3{4.5f, 1.4f, 0.3f} * (1.0f - life), scene.draws);
        }
        appendGlow(sprites, middle, (0.55f + 1.15f * glow) * scale, nu::Vec3{1.0f, 0.34f, 0.07f} * (0.10f + 0.55f * glow) * flicker * beat, scene.draws);
        scene.pointLights.push_back({middle, 3.0f + 7.0f * glow, {1.0f, 0.40f, 0.10f}, (0.8f + 9.5f * glow) * flicker * beat});
    }
}

} // namespace nine
