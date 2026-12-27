// The walking sludge (LORE.md, Arena II): hangs from walls and ceilings and strikes from there, crawls off when it is
// hurt, throws itself down when it is badly hurt and beats on from close by. Rules: walking_sludge.hpp.
#include "game_app.hpp"

#include "game_constants.hpp"
#include "game_math.hpp"
#include "nu/core/log.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

constexpr nu::Vec3 kUp{0.0f, 1.0f, 0.0f};
constexpr float kLock = 0.32f;        ///< Of a wind-up: from here on it no longer follows him.
constexpr float kLowest = 3.0f;       ///< Metres over the ground its middle stays at least while it crawls.
constexpr float kTooNear = 5.0f;      ///< Metres: from right over him it has no room to swing.
constexpr float kSight = 0.15f;       ///< Seconds between looks whether it can reach him.
constexpr float kPatience = 1.1f;     ///< Seconds it tries to get nearer to him while it could reach him already.
constexpr float kSettle = 0.35f;      ///< Seconds it keeps still once it can.
constexpr float kHuntMost = 3.5f;     ///< Seconds it tries to get over him before it throws itself down anyway.
constexpr float kLead = 0.8f;         ///< Of how he moves, it reckons with as it falls on him.
constexpr float kFallMost = 12.0f;    ///< m/s it can throw itself aside with.
constexpr float kFallSteer = 7.0f;    ///< m/s^2: how it still bends its fall towards him...
constexpr float kFallBlind = 0.35f;   ///< ...until so many seconds before it lands.
constexpr float kOneLevel = 1.3f;     ///< Metres above or below it that its blows on the ground still reach him.
constexpr float kStand = 2.5f;        ///< Metres from him it stops at.
constexpr float kRoom = 2.05f;        ///< Metres from him it draws back to...
constexpr float kDrawBack = 3.2f;     ///< ...at so many m/s: he does not stand in it.
constexpr float kSpread = 4.0f;       ///< Metres two of them keep apart up there.
constexpr float kRunsOut = 0.6f;      ///< Seconds after its death: what is in it spreads under it.
constexpr float kPlayerTall = 1.8f;

[[nodiscard]] float unitRandom(std::mt19937& rng) {
    return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng);
}

[[nodiscard]] nu::Vec3 heading(float yaw) {
    return {std::sin(yaw), 0.0f, std::cos(yaw)};
}

[[nodiscard]] nu::Vec3 unitOr(const nu::Vec3& v, const nu::Vec3& other) {
    const float len = glm::length(v);
    return len > 1.0e-4f ? v / len : other;
}

} // namespace

SurfaceCast GameApp::surfaceCast() {
    return [this](const nu::Vec3& from, const nu::Vec3& dir, float reach) -> std::optional<SurfaceHit> {
        if (const auto hit = physics().raycast(from, dir, reach, blocksShots)) {
            return SurfaceHit{hit->position, hit->normal, hit->distance};
        }
        return std::nullopt;
    };
}

void GameApp::settleSludge(Enemy& enemy) {
    SludgeState& s = enemy.sludge;
    s.settled = true;
    s.hpWas = enemy.hp;
    s.sideways = unitRandom(rng_) < 0.5f ? -1.0f : 1.0f;
    s.ahead = heading(enemy.yaw);
    s.up = kUp;
    s.centre = enemy.position + kUp * archetype(enemy).halfHeight;
    if (findPerch(s, enemy.position, archetype(enemy).halfHeight, surfaceCast())) {
        enemy.position = sludgeFeet(s, archetype(enemy).halfHeight);
        NU_GAME_INFO("{} hangs {:.1f} m up at ({:.1f}, {:.1f}, {:.1f})", archetype(enemy).name, s.centre.y - terrain_.surfaceHeight(s.centre), s.centre.x, s.centre.y, s.centre.z);
    }
}

bool GameApp::sludgeReaches(const Enemy& enemy, const nu::Vec3& at) {
    const EnemyArchetype& arch = archetype(enemy);
    const nu::Vec3 shoulder = sludgeShoulder(enemy.sludge, arch.halfHeight);
    const nu::Vec3 to = at - shoulder;
    const float span = glm::length(to);
    return span <= arch.strikeReach - 1.0f && span > 0.5f && !physics().raycast(shoulder, to / span, span - 0.4f, blocksShots);
}

void GameApp::updateSludge(Enemy& enemy, float dt) {
    const EnemyArchetype& arch = archetype(enemy);
    SludgeState& s = enemy.sludge;
    if (!s.settled) {
        settleSludge(enemy);
    }
    s.time += dt;
    if (!enemy.alive) {
        if (s.clinging()) { // its grip goes with it
            startSludgeFall(enemy, s.centre + s.up * 0.5f);
        }
        if (s.move == SludgeMove::Fall) {
            enemy.deathTime = 0.0f;
            updateSludgeFall(enemy, dt);
        } else {
            if (enemy.deathTime >= 0.0f) {
                if (enemy.deathTime < kRunsOut && enemy.deathTime + dt >= kRunsOut) {
                    bile_.puddle({enemy.position.x, terrain_.surfaceHeight(enemy.position), enemy.position.z}, 1.9f, 3.2f, 14.0f);
                }
                enemy.deathTime += dt;
            }
            s.up = glm::normalize(glm::mix(s.up, kUp, std::min(1.0f, 8.0f * dt)));
            s.centre = enemy.position + s.up * arch.halfHeight;
        }
        return;
    }
    enemy.attackCooldown = std::max(0.0f, enemy.attackCooldown - dt);
    enemy.repathTimer -= dt;
    enemy.grudge = std::max(0.0f, enemy.grudge - dt);
    s.hurt += std::max(0.0f, s.hpWas - enemy.hp);
    s.hpWas = enemy.hp;

    const nu::Vec3 him = quarry(enemy);
    const float dist = glm::distance(s.centre, him);
    const float flat = flatDistance(enemy.position, him);
    if (!enemy.aggroed && noticesHim(enemy, s.move == SludgeMove::Perch ? dist : flat)) {
        enemy.aggroed = true;
        enemy.returning = false;
        enemy.ai = EnemyAiState::Chase;
        enemy.attackCooldown = std::max(enemy.attackCooldown, arch.firstAttackDelay);
    } else if (losesHim(enemy, flat)) {
        enemy.aggroed = false;
        enemy.returning = true;
        enemy.ai = EnemyAiState::Roam;
        enemy.repathTimer = 0.0f;
    }
    s.looking = enemy.aggroed;
    s.look += ((him + kUp * 0.2f) - s.look) * std::min(1.0f, (glm::distance(s.look, him) > 12.0f ? 60.0f : 9.0f) * dt);

    switch (s.move) {
    case SludgeMove::Perch: updateSludgePerch(enemy, him, dt); break;
    case SludgeMove::LetGo:
        s.pace = s.swing = 0.0f;
        dripFrom(enemy, dt * 26.0f, 0.05f);
        if (s.time >= kSludgeLetGo) {
            const nu::Vec3 lead = fooled(enemy) ? nu::Vec3{0.0f} : character().velocity() * nu::Vec3{kLead, 0.0f, kLead};
            startSludgeFall(enemy, him + lead * sludgeLeap(s.centre, him, s.up, arch.dropPush, kFallMost).time);
        }
        break;
    case SludgeMove::Fall: updateSludgeFall(enemy, dt); return;
    case SludgeMove::Land:
        s.pace = s.swing = 0.0f;
        if (s.time >= kSludgeLand) {
            s.move = SludgeMove::Ground;
            enemy.ai = EnemyAiState::Chase;
            enemy.attackCooldown = std::max(enemy.attackCooldown, 0.15f);
        }
        break;
    case SludgeMove::Ground: updateSludgeGround(enemy, him, dt); break;
    }
    if (s.clinging()) {
        enemy.position = sludgeFeet(s, arch.halfHeight);
        if (std::abs(s.up.y) < 0.98f || glm::length(nu::Vec2{s.ahead.x, s.ahead.z}) > 0.2f) {
            enemy.yaw = std::atan2(s.ahead.x, s.ahead.z);
        }
        placePads(s, arch.halfHeight, dt, surfaceCast());
    } else if (s.move != SludgeMove::Fall) { // it leans with the ground it stands on
        const float inside = flatDistance(enemy.position, him);
        if (inside < kRoom && std::abs(him.y - kPlayerFootOffset - enemy.position.y) < kOneLevel) {
            moveEnemy(enemy, flatDir(him, enemy.position) * std::min(kDrawBack * dt, kRoom - inside));
        }
        const nu::Vec3 fore = heading(enemy.yaw);
        const nu::Vec3 left = glm::cross(kUp, fore);
        const auto high = [&](const nu::Vec3& off) { return std::clamp(terrain_.surfaceHeight(enemy.position + off) - enemy.position.y, -0.5f, 0.5f); };
        const nu::Vec3 along = fore * 1.4f + kUp * (high(fore * 0.7f) - high(fore * -0.7f));
        const nu::Vec3 across = left * 1.4f + kUp * (high(left * 0.7f) - high(left * -0.7f));
        s.up = glm::normalize(glm::mix(s.up, glm::normalize(glm::cross(along, across)), std::min(1.0f, 8.0f * dt)));
        s.ahead = fore;
        s.centre = enemy.position + s.up * arch.halfHeight;
        placePads(s, arch.halfHeight, dt, surfaceCast());
    }
}

void GameApp::beginSludgeBlow(Enemy& enemy, SludgeBlow blow) {
    enemy.sludge.blow = blow;
    enemy.sludge.pace = enemy.sludge.swing = 0.0f;
    enemy.pace = enemy.yawRate = 0.0f;
    beginEnemyWindup(enemy);
    enemy.windupFlashTimer = enemy.windupTimer = sludgeWindup(archetype(enemy), blow);
    enemy.lungeDir = flatDir(enemy.position, quarry(enemy));
}

bool GameApp::updateSludgeBlow(Enemy& enemy, const nu::Vec3& him, float dt) {
    const EnemyArchetype& arch = archetype(enemy);
    SludgeState& s = enemy.sludge;
    const SludgeTiming timing = sludgeTiming(s.blow);
    const bool strike = s.blow == SludgeBlow::Strike;
    if (enemy.windingUp) {
        enemy.windupTimer -= dt;
        if (enemy.windupTimer > kLock * sludgeWindup(arch, s.blow)) {
            s.mark = him;
            enemy.lungeDir = flatDir(enemy.position, him);
        }
        if (s.move == SludgeMove::Ground) {
            stride(enemy, enemy.lungeDir, 0.0f, dt, 1.2f);
            s.swing = 0.0f;
        } else {
            crawl(s, s.mark, 0.0f, glm::radians(arch.turnRate), arch.halfHeight, 0.0f, dt, surfaceCast());
        }
        dripFrom(enemy, dt * (strike ? 22.0f : 8.0f), 0.04f);
        if (enemy.windupTimer <= 0.0f) {
            enemy.windingUp = false;
            enemy.windupTimer = 0.0f;
            enemy.ai = EnemyAiState::Lunge;
            enemy.lungeTimer = timing.swing;
            enemy.lungeHit = false;
            sounds_.playAt(arch.attackSfx, s.centre, strike ? 1.0f : 0.8f);
            const nu::Vec3 shoulder = sludgeShoulder(s, arch.halfHeight);
            if (strike) { // through where he was, until something stops it
                const nu::Vec3 to = s.mark - shoulder;
                const nu::Vec3 way = unitOr(to, enemy.lungeDir);
                const float span = std::min(arch.strikeReach, glm::length(to) + 2.5f);
                const auto wall = physics().raycast(shoulder, way, span, blocksShots);
                s.stone = wall.has_value();
                s.tip = wall ? wall->position + wall->normal * 0.10f : shoulder + way * span;
            } else {
                const float span = std::clamp(flatDistance(enemy.position, s.mark), 1.9f, arch.lashRange);
                s.tip = enemy.position + enemy.lungeDir * span;
                s.tip.y = terrain_.surfaceHeight(s.tip) + 0.14f;
                s.stone = true;
            }
        }
        return true;
    }
    if (enemy.ai == EnemyAiState::Lunge) {
        const float before = timing.swing - enemy.lungeTimer;
        enemy.lungeTimer -= dt;
        const float now = std::min(timing.swing - enemy.lungeTimer, timing.swing);
        const nu::Vec3 feet = him - kUp * kPlayerFootOffset;
        const bool level = std::abs(feet.y - enemy.position.y) < kOneLevel;
        const bool over = enemy.lungeTimer <= 0.0f;
        const nu::Vec3 to = flatDir(enemy.position, him);
        const float flat = flatDistance(enemy.position, him);
        bool touches = false;
        float damage = arch.attackDamage;
        nu::Vec3 at = him;
        switch (s.blow) {
        case SludgeBlow::Strike:
            touches = strikeTouches(sludgeShoulder(s, arch.halfHeight), s.tip, strikeOut(now, false), feet, kPlayerTall, arch.strikeRadius);
            break;
        case SludgeBlow::Lash: { // on all that is under it as it comes down
            const nu::Vec3 off{him.x - enemy.position.x, 0.0f, him.z - enemy.position.z};
            const float span = glm::length(nu::Vec2{s.tip.x - enemy.position.x, s.tip.z - enemy.position.z});
            const float ahead = std::clamp(glm::dot(off, enemy.lungeDir), 0.0f, span);
            touches = over && level && glm::length(off - enemy.lungeDir * ahead) <= arch.lashRadius + 0.5f * kPlayerCapsuleRadius;
            damage = arch.lashDamage;
            break;
        }
        case SludgeBlow::Sweep:
            touches = level && sweepTouches(enemy.position, enemy.lungeDir, arch.sweepReach + 0.5f * kPlayerCapsuleRadius, before / timing.swing, now / timing.swing, him);
            damage = arch.sweepDamage;
            break;
        case SludgeBlow::Claw:
            touches = over && level && flat <= arch.clawRange + 0.4f && glm::dot(to, enemy.lungeDir) > 0.2f;
            damage = arch.clawDamage;
            break;
        }
        if (touches && !enemy.lungeHit) {
            enemy.lungeHit = true;
            strikeWithSludge(enemy, damage, at);
        }
        if (over) {
            enemy.ai = EnemyAiState::Recover;
            enemy.lungeTimer = 0.0f;
            enemy.recoverTimer = timing.recover;
            enemy.attackCooldown = timing.recover + arch.attackInterval * (strike ? 0.8f + 0.5f * unitRandom(rng_) : 0.25f + 0.35f * unitRandom(rng_));
            if (s.blow != SludgeBlow::Claw && s.stone) {
                landClub(enemy);
            }
            if (aiDebug_) {
                NU_GAME_INFO("{} {} him at {:.1f} m (blow {}, HP {:.0f})", arch.name, enemy.lungeHit ? "hit" : "missed", glm::distance(s.centre, him), static_cast<int>(s.blow), run_.hp);
            }
        }
        return true;
    }
    if (enemy.ai == EnemyAiState::Recover) {
        enemy.recoverTimer -= dt;
        s.pace = s.swing = 0.0f;
        if (s.move == SludgeMove::Ground) {
            stride(enemy, enemy.recoverTimer < 0.3f * timing.recover ? flatDir(enemy.position, him) : nu::Vec3{0.0f}, 0.0f, dt, 0.5f);
        }
        if (enemy.recoverTimer <= 0.0f) {
            enemy.ai = EnemyAiState::Chase;
        }
        return true;
    }
    return false;
}

void GameApp::strikeWithSludge(Enemy& enemy, float damage, const nu::Vec3& at) {
    const nu::Vec3 from = unitOr(sludgeShoulder(enemy.sludge, archetype(enemy).halfHeight) - at, kUp);
    sounds_.playAt(Sfx::SludgeHit, at);
    bile_.splash(at + from * 0.3f, from, 0.8f, false);
    if (fooled(enemy)) {
        strikeDecoy(at);
        return;
    }
    if (barrierActive()) {
        abilityFx_.strikeBarrier(at + from * 0.5f);
    }
    hitPlayer(damage, at, static_cast<int>(&enemy - enemies_.data()));
}

void GameApp::landClub(Enemy& enemy) {
    const SludgeState& s = enemy.sludge;
    const bool strike = s.blow == SludgeBlow::Strike;
    if (s.blow == SludgeBlow::Sweep) {
        return;
    }
    const nu::Vec3 normal = strike ? unitOr(sludgeShoulder(s, archetype(enemy).halfHeight) - s.tip, kUp) : kUp;
    const float felt = std::clamp(1.2f - glm::distance(s.tip, character().position()) / 9.0f, 0.0f, 1.0f);
    const bool flat = std::abs(s.tip.y - terrain_.surfaceHeight(s.tip)) < 0.35f;
    cameraFeel_.shake(tuning_.feel.shakeSlam * (strike ? 0.35f : 0.6f) * felt);
    sounds_.playAt(strike ? Sfx::SludgeHit : Sfx::SludgeSlam, s.tip, strike ? 1.0f : 0.75f);
    bile_.splash(flat ? nu::Vec3{s.tip.x, terrain_.surfaceHeight(s.tip), s.tip.z} : s.tip, flat ? kUp : normal, strike ? 0.9f : 1.1f, flat);
    if (flat) {
        motes_.puffAsh(s.tip, tuning_.feel.footfallAsh * 2);
    }
}

void GameApp::dripFrom(Enemy& enemy, float amount, float size) {
    SludgeState& s = enemy.sludge;
    s.dripDue += amount;
    while (s.dripDue >= 1.0f) {
        s.dripDue -= 1.0f;
        const size_t index = static_cast<size_t>(&enemy - enemies_.data());
        const nu::Vec3 at = enemyAnim_.bodyPoint(index, enemy.type, unitRandom(rng_));
        bile_.drip(at, size);
        if (s.move == SludgeMove::Perch && unitRandom(rng_) < 0.4f) {
            sounds_.playAt(Sfx::SludgeDrip, at);
        }
    }
}

void GameApp::updateSludgePerch(Enemy& enemy, const nu::Vec3& him, float dt) {
    const EnemyArchetype& arch = archetype(enemy);
    SludgeState& s = enemy.sludge;
    const SurfaceCast cast = surfaceCast();
    const float ground = terrain_.surfaceHeight(s.centre);
    const float turn = glm::radians(arch.turnRate);
    const auto creep = [&](const nu::Vec3& goal, float speed) {
        const nu::Vec3 stood = s.centre;
        nu::Vec3 to = goal;
        for (const Enemy& other : enemies_) { // not one on top of the other
            if (&other != &enemy && other.alive && other.type == EnemyType::Sludge && other.sludge.clinging()) {
                const nu::Vec3 off = s.centre - other.sludge.centre;
                const float gap = glm::length(off);
                to += gap < kSpread && gap > 0.01f ? off / gap * (6.0f * (1.0f - gap / kSpread)) : nu::Vec3{0.0f};
            }
        }
        const bool held = crawl(s, to, speed, turn, arch.halfHeight, ground + kLowest, dt, cast);
        const bool moved = held && glm::distance(stood, s.centre) > 0.25f * s.pace * dt;
        s.stuck = speed > 0.0f && !moved ? s.stuck + dt : std::max(0.0f, s.stuck - 2.0f * dt);
        return held;
    };

    // Up there he may hear it before he sees it.
    s.sideTime -= dt;
    dripFrom(enemy, dt * (s.pace > 0.3f ? 5.0f : 1.3f), 0.034f);
    if (enemy.staggerTimer > 0.0f) {
        enemy.ai = EnemyAiState::Chase;
        enemy.recoverTimer = 0.0f;
        s.pace = s.swing = 0.0f;
        return;
    }
    const bool last = enemy.hp <= arch.dropShare * enemy.maxHp;
    // Hurt while it draws back, it thinks better of it.
    const bool committed = enemy.ai == EnemyAiState::Lunge || (enemy.windingUp && enemy.windupTimer < kLock * arch.windupDuration);
    if (last && (enemy.windingUp || enemy.ai == EnemyAiState::Recover) && !committed) { // it lets everything go for this
        enemy.windingUp = false;
        enemy.windupTimer = enemy.windupFlashTimer = enemy.recoverTimer = 0.0f;
        enemy.ai = EnemyAiState::Chase;
    }
    if (!last && s.hurt >= arch.fleeShare * enemy.maxHp && !committed) {
        s.hurt = 0.0f;
        enemy.windingUp = false;
        enemy.windupTimer = enemy.windupFlashTimer = 0.0f;
        enemy.recoverTimer = 0.0f;
        enemy.ai = EnemyAiState::Reposition;
        s.fleeing = arch.fleeSeconds;
        s.goal = sludgeRefuge(enemy, him);
        sounds_.playAt(arch.windupSfx, s.centre, 0.8f);
        if (aiDebug_) {
            NU_GAME_INFO("{} crawls off (HP {:.0f})", arch.name, enemy.hp);
        }
    }
    if (updateSludgeBlow(enemy, him, dt)) {
        return;
    }
    if (s.fleeing > 0.0f) {
        s.fleeing -= dt;
        creep(s.goal, arch.fleeSpeed);
        if (s.fleeing <= 0.0f || glm::distance(s.centre, s.goal) < 0.9f || s.stuck > 0.4f) {
            s.fleeing = s.stuck = 0.0f;
            enemy.ai = EnemyAiState::Chase;
            enemy.attackCooldown = std::max(enemy.attackCooldown, 0.4f);
        }
        return;
    }
    if (!enemy.aggroed) { // it hangs there, and now and then finds a better place to
        const nu::Vec3 goal = enemy.returning ? s.home : s.goal;
        const bool there = glm::distance(s.centre, goal) < 0.8f || s.stuck > 0.6f;
        if (there) {
            enemy.returning = false;
            creep(s.centre, 0.0f);
            enemy.roamRetargetTimer -= dt;
            if (enemy.roamRetargetTimer <= 0.0f) {
                const float a = 6.2831853f * unitRandom(rng_);
                const nu::Vec3 side = unitOr(glm::cross(s.up, std::abs(s.up.y) < 0.8f ? kUp : nu::Vec3{1.0f, 0.0f, 0.0f}), {1.0f, 0.0f, 0.0f});
                s.goal = s.home + (side * std::cos(a) + glm::cross(s.up, side) * std::sin(a)) * (arch.roamRadius * std::sqrt(unitRandom(rng_)));
                s.goal.y = std::max(s.goal.y, ground + kLowest);
                s.stuck = 0.0f;
                enemy.roamRetargetTimer = 4.0f + 5.0f * unitRandom(rng_);
            }
        } else {
            creep(goal, enemy.returning ? arch.chaseSpeed : arch.roamSpeed);
        }
        return;
    }

    const float dist = glm::distance(s.centre, him);
    const float flat = flatDistance(s.centre, him);
    if (last) { // it has nothing to lose: as near over him as it gets, then down
        s.hunting += dt;
        const bool over = flat <= arch.dropRange && !physics().raycast(s.centre, unitOr(him - s.centre, -kUp), std::max(0.1f, dist - 0.8f), blocksShots);
        if (over || s.hunting > kHuntMost || s.stuck > 0.8f) {
            s.move = SludgeMove::LetGo;
            s.time = 0.0f;
            enemy.ai = EnemyAiState::Engage;
            sounds_.playAt(Sfx::SludgeLetGo, s.centre);
            if (aiDebug_) {
                NU_GAME_INFO("{} lets go, {:.1f} m off him", arch.name, flat);
            }
            return;
        }
        creep(him, arch.fleeSpeed);
        return;
    }
    enemy.losTimer -= dt;
    if (enemy.losTimer <= 0.0f) {
        enemy.losTimer = kSight;
        enemy.hasShot = sludgeReaches(enemy, him);
    }
    s.seen = enemy.hasShot ? s.seen + dt : std::min(0.0f, s.seen) - dt; // > 0: for so long it could, < 0: could not
    if (enemy.hasShot && s.seen < 0.0f) {
        s.seen = 0.0f;
    }
    const bool inReach = dist <= arch.attackRange || s.seen > kPatience; // or as near as the walls let it
    if (enemy.hasShot && inReach && (s.seen > kSettle || s.pace < 0.2f)) {
        enemy.ai = EnemyAiState::Engage;
        if (dist < kTooNear && enemy.attackCooldown > 0.6f) { // room for its swing
            creep(s.centre + unitOr(s.centre - him, s.ahead) * 4.0f, arch.roamSpeed);
            return;
        }
        creep(him, 0.0f); // faces him
        if (enemy.attackCooldown <= 0.0f && s.pace < 0.6f) {
            beginSludgeBlow(enemy, SludgeBlow::Strike);
        }
        return;
    }
    enemy.ai = EnemyAiState::Chase;
    nu::Vec3 goal = him;
    if (inReach && !enemy.hasShot) { // something is in the way: round it
        if (s.stuck > 0.5f || s.sideTime <= 0.0f) {
            s.sideways = s.stuck > 0.5f ? -s.sideways : s.sideways;
            s.sideTime = 2.4f;
            s.stuck = 0.0f;
        }
        const nu::Vec3 to = unitOr(him - s.centre, s.ahead);
        goal = s.centre + unitOr(glm::cross(s.up, to), s.ahead) * (5.0f * s.sideways) + to * 1.5f;
    }
    if (!creep(goal, arch.chaseSpeed) || s.stuck > 1.2f) {
        creep(him, 0.0f);
    }
}

nu::Vec3 GameApp::sludgeRefuge(const Enemy& enemy, const nu::Vec3& him) {
    // Away from him, best to where something stands between them.
    const SludgeState& s = enemy.sludge;
    const nu::Vec3 away = unitOr(s.centre - him, s.ahead);
    const nu::Vec3 side = unitOr(glm::cross(s.up, s.ahead), {1.0f, 0.0f, 0.0f});
    nu::Vec3 best = s.centre + away * 6.0f;
    float bestScore = -1.0e9f;
    for (int i = 0; i < 12; ++i) {
        const float a = 6.2831853f * static_cast<float>(i) / 12.0f;
        const nu::Vec3 dir = s.ahead * std::cos(a) + side * std::sin(a);
        const auto wall = physics().raycast(s.centre, dir, 8.0f, blocksShots);
        const float room = wall ? std::max(0.0f, wall->distance - 0.9f) : 8.0f;
        const nu::Vec3 at = s.centre + dir * room;
        if (!physics().raycast(at, -s.up, 2.6f, blocksShots)) {
            continue; // nothing to hang from
        }
        const nu::Vec3 to = him - at;
        const bool hidden = physics().raycast(at, to / std::max(0.01f, glm::length(to)), std::max(0.1f, glm::length(to) - 0.5f), blocksShots).has_value();
        const float score = room * (0.6f + 0.6f * glm::dot(dir, away)) + (hidden ? 5.0f : 0.0f) + unitRandom(rng_);
        if (score > bestScore) {
            bestScore = score;
            best = at;
        }
    }
    return best;
}

void GameApp::startSludgeFall(Enemy& enemy, const nu::Vec3& at) {
    const EnemyArchetype& arch = archetype(enemy);
    SludgeState& s = enemy.sludge;
    // The way there has to be free, and there has to be ground it can walk on.
    const nu::Vec3 off{at.x - s.centre.x, 0.0f, at.z - s.centre.z};
    nu::Vec3 land = s.centre;
    SludgeDrop drop;
    for (const float part : {1.0f, 0.8f, 0.6f, 0.4f, 0.2f, 0.0f}) {
        const nu::Vec3 p = s.centre + off * part;
        const auto stand = nav_.valid() ? nearestWalkable(nav_, {p.x, p.z}, part > 0.0f ? 0.8f : 6.0f) : std::optional{nu::Vec2{p.x, p.z}};
        if (!stand) {
            continue;
        }
        land = {stand->x, 0.0f, stand->y};
        land.y = terrain_.surfaceHeight(land) + arch.halfHeight;
        drop = enemy.alive ? sludgeLeap(s.centre, land, s.up, arch.dropPush, kFallMost) : sludgeDrop(s.centre, land, 0.0f);
        bool clear = land.y < s.centre.y;
        nu::Vec3 from = s.centre;
        for (int i = 1; i <= 6 && clear; ++i) { // along its arc
            const float t = drop.time * static_cast<float>(i) / 6.0f;
            const nu::Vec3 to = s.centre + drop.velocity * t - kUp * (0.5f * kSludgeGravity * t * t);
            const float span = glm::length(to - from);
            clear = !physics().raycast(from, (to - from) / std::max(span, 0.01f), std::max(0.05f, span - (i == 6 ? 0.5f : 0.0f)), blocksShots);
            from = to;
        }
        if (clear) {
            break;
        }
    }
    s.velocity = drop.velocity;
    s.airTime = drop.time;
    s.turnFrom = sludgeTurn(s.up, unitOr(s.ahead - s.up * glm::dot(s.ahead, s.up), s.ahead));
    s.move = SludgeMove::Fall;
    s.time = 0.0f;
    s.pace = s.swing = 0.0f;
    enemy.windingUp = false;
    enemy.ai = EnemyAiState::Lunge;
    enemy.lungeTimer = 0.0f;
    bile_.splash(s.centre - s.up * (0.8f * arch.halfHeight), s.up, 1.0f, false);
}

void GameApp::updateSludgeFall(Enemy& enemy, float dt) {
    const EnemyArchetype& arch = archetype(enemy);
    SludgeState& s = enemy.sludge;
    const nu::Vec3 him = quarry(enemy);
    if (enemy.alive && s.airTime - s.time > kFallBlind) { // it still bends towards him
        const nu::Vec3 want{(him.x - s.centre.x) / std::max(0.1f, s.airTime - s.time), 0.0f, (him.z - s.centre.z) / std::max(0.1f, s.airTime - s.time)};
        const nu::Vec3 change = want - nu::Vec3{s.velocity.x, 0.0f, s.velocity.z};
        const float most = kFallSteer * dt;
        s.velocity += change * std::min(1.0f, most / std::max(glm::length(change), 1.0e-4f));
        const nu::Vec3 ahead = s.centre + nu::Vec3{s.velocity.x, 0.0f, s.velocity.z} * (s.airTime - s.time);
        const auto stand = nav_.valid() ? nearestWalkable(nav_, {ahead.x, ahead.z}, 0.3f) : std::optional{nu::Vec2{ahead.x, ahead.z}};
        if (!stand) {
            s.velocity.x *= 0.9f;
            s.velocity.z *= 0.9f;
        }
    }
    s.velocity.y -= kSludgeGravity * dt;
    const nu::Vec3 step = s.velocity * dt;
    const nu::Vec3 aside{step.x, 0.0f, step.z};
    const float span = glm::length(aside);
    if (span > 1.0e-4f && physics().raycast(s.centre, aside / span, 0.8f + span, blocksShots)) { // against a wall
        s.velocity.x = s.velocity.z = 0.0f;
        s.centre.y += step.y;
    } else {
        s.centre += step;
    }
    turnInFall(s, enemy.alive ? him - s.centre : s.ahead);
    placePads(s, arch.halfHeight, dt, surfaceCast());
    dripFrom(enemy, dt * 40.0f, 0.05f);
    enemy.position = sludgeFeet(s, arch.halfHeight);
    enemy.yaw = std::atan2(s.ahead.x, s.ahead.z);
    const float ground = terrain_.surfaceHeight(enemy.position);
    if (enemy.position.y > ground) {
        return;
    }
    enemy.position.y = ground;
    s.move = SludgeMove::Land;
    s.time = 0.0f;
    s.up = kUp;
    s.centre = enemy.position + kUp * arch.halfHeight;
    s.hurt = 0.0f;
    enemy.path.clear();
    enemy.repathTimer = 0.0f;
    enemy.ai = EnemyAiState::Recover;
    enemy.recoverTimer = 0.0f;
    enemy.deathTime = enemy.alive ? enemy.deathTime : kSludgeDown;
    keepEnemyOnGround(enemy);

    const float off = flatDistance(enemy.position, him);
    const float felt = std::clamp(1.25f - off / 14.0f, 0.0f, 1.0f);
    cameraFeel_.shake(tuning_.feel.shakeSlam * (enemy.alive ? 1.2f : 0.7f) * felt);
    sounds_.playAt(Sfx::SludgeSlam, enemy.position + kUp * 0.3f, enemy.alive ? 1.0f : 0.7f);
    bile_.burst(enemy.position, enemy.alive ? arch.dropRadius : 0.7f * arch.dropRadius, terrain_);
    for (int i = 0; i < 8; ++i) {
        const float a = 0.785398f * static_cast<float>(i);
        motes_.puffAsh(enemy.position + nu::Vec3{std::cos(a), 0.05f, std::sin(a)} * 1.3f, tuning_.feel.footfallAsh);
    }
    const bool level = std::abs(him.y - kPlayerFootOffset - enemy.position.y) < kOneLevel;
    const bool hits = enemy.alive && level && off <= arch.dropRadius + 0.5f * kPlayerCapsuleRadius;
    if (hits) {
        strikeWithSludge(enemy, arch.dropDamage, him);
    }
    if (aiDebug_) {
        NU_GAME_INFO("{} comes down {:.1f} m from him{}", arch.name, off, hits ? " and hits" : "");
    }
}

void GameApp::updateSludgeGround(Enemy& enemy, const nu::Vec3& him, float dt) {
    const EnemyArchetype& arch = archetype(enemy);
    SludgeState& s = enemy.sludge;
    if (enemy.staggerTimer > 0.0f) {
        enemy.ai = EnemyAiState::Recover;
        enemy.recoverTimer = 0.0f;
        s.pace = s.swing = 0.0f;
        return;
    }
    if (updateSludgeBlow(enemy, him, dt)) {
        return;
    }
    const float moveMul = enemyMoveMultiplier(enemy);
    const nu::Vec3 to = flatDir(enemy.position, him);
    const float dist = flatDistance(enemy.position, him);
    const nu::Vec3 stood = enemy.position;
    if (!enemy.aggroed) {
        const nu::Vec3 goal = enemy.returning ? enemy.spawnPosition : enemy.roamTarget;
        const bool there = flatDistance(enemy.position, goal) < 0.6f;
        enemy.roamRetargetTimer -= dt;
        if (there || !enemy.returning) {
            enemy.returning = enemy.returning && !there;
            if (enemy.roamRetargetTimer <= 0.0f) {
                pickEnemyRoamTarget(enemy);
            }
            stride(enemy, there ? nu::Vec3{0.0f} : flatDir(enemy.position, goal), there ? 0.0f : arch.roamSpeed * moveMul, dt, 0.6f);
        } else {
            steerTo(enemy, goal);
            followPath(enemy, arch.roamSpeed * moveMul, dt);
        }
    } else {
        const float feet = him.y - kPlayerFootOffset;
        const bool level = std::abs(feet - enemy.position.y) < kOneLevel;
        const bool facing = glm::dot(heading(enemy.yaw), to) > 0.35f;
        const bool ready = enemy.attackCooldown <= 0.0f && facing;
        // While it is whole it reaches for him from down here too.
        enemy.losTimer -= dt;
        if (enemy.losTimer <= 0.0f) {
            enemy.losTimer = kSight;
            enemy.hasShot = dist <= arch.attackRange && sludgeReaches(enemy, him);
        }
        if (ready && level && dist <= arch.clawRange) {
            beginSludgeBlow(enemy, unitRandom(rng_) < 0.6f ? SludgeBlow::Claw : SludgeBlow::Sweep);
            return;
        }
        if (ready && level && dist <= arch.lashRange - 0.3f) {
            const bool sweep = s.sweepNext && dist < arch.sweepReach - 0.2f;
            s.sweepNext = !sweep;
            beginSludgeBlow(enemy, sweep ? SludgeBlow::Sweep : SludgeBlow::Lash);
            return;
        }
        if (ready && enemy.hasShot && enemy.hp > arch.dropShare * enemy.maxHp && dist > arch.lashRange + 0.5f) {
            beginSludgeBlow(enemy, SludgeBlow::Strike);
            return;
        }
        enemy.ai = EnemyAiState::Chase;
        if (dist > kStand || !level) {
            steerTo(enemy, him);
            if (!followPath(enemy, arch.chaseSpeed * moveMul, dt)) {
                stride(enemy, to, 0.0f, dt);
            }
        } else {
            stride(enemy, to, 0.0f, dt);
        }
    }
    s.pace = std::min(enemy.pace, 1.6f * flatDistance(stood, enemy.position) / std::max(dt, 1.0e-4f));
    s.swing = enemy.yawRate;
}

} // namespace nine
