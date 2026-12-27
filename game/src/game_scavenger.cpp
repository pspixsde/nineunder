// The Scavenger Brute, left alone and shot at: what makes him angry, the things he breaks trying to keep them,
// and the coffin he hides behind (scavenger.hpp). How he fights: game_enemy_ai.cpp.
#include "game_app.hpp"

#include "game_constants.hpp"
#include "game_math.hpp"

#include "nu/core/log.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

constexpr float kSeenFrom = 40.0f;     ///< He only goes after things while Scoriath is this near, or all would be broken before he comes.
constexpr float kFindFar = 32.0f;      ///< How far he walks for one.
constexpr float kFindLevel = 0.6f;     ///< Metres it may stand above or below him.
constexpr float kBreathMin = 3.0f;     ///< Seconds he wanders between two.
constexpr float kBreathMax = 7.0f;
constexpr float kNothingLeft = 4.0f;   ///< Seconds until he looks again after finding none.
constexpr float kStepClose = 0.6f;     ///< Of his walk: the last steps up to it.
constexpr float kArmSlack = 0.3f;      ///< Metres farther off than he would like that he can still reach it from.
constexpr float kSquare = 0.12f;       ///< Radians off it he may still face when he reaches.
constexpr float kHearsLevel = 7.0f;    ///< Metres above or below him that he hears something break.

[[nodiscard]] float bearing(const nu::Vec3& dir, float yaw) {
    return std::remainder(std::atan2(dir.x, dir.z) - yaw, 6.2831853f);
}

} // namespace

void GameApp::provoke(Enemy& enemy) {
    enemy.grudge = kGrudgeSeconds;
    if (enemy.aggroed) {
        return;
    }
    enemy.aggroed = true;
    enemy.returning = false;
    enemy.ai = EnemyAiState::Chase;
    enemy.scavenging = {};
}

void GameApp::angerScavengers(const nu::Vec3& at) {
    for (Enemy& enemy : enemies_) {
        const EnemyArchetype& arch = archetype(enemy);
        if (!enemy.alive || !arch.neutral || enemy.riseTimer > 0.0f || flatDistance(enemy.position, at) > arch.propHearing ||
            std::abs(enemy.position.y - at.y) > kHearsLevel) {
            continue;
        }
        if (!enemy.aggroed) {
            NU_GAME_INFO("{} hears something break {:.1f} m away", arch.name, flatDistance(enemy.position, at));
        }
        provoke(enemy);
    }
}

std::optional<nu::Vec2> GameApp::standBeside(const Enemy& enemy, const MapObject& prop) const {
    const float reach = std::max(kScavengeReach, breakableRadius(prop.kind) * prop.scale + kNavAgentRadius + 0.1f);
    const nu::Vec3 at = prop.position + flatDir(prop.position, enemy.position) * reach;
    const std::optional<nu::Vec2> stand = nearestWalkable(nav_, {at.x, at.z}, 1.5f);
    // Hemmed in by others, he could only grasp at it from afar.
    return stand && flatDistance({stand->x, 0.0f, stand->y}, prop.position) <= reach + kArmSlack ? stand : std::nullopt;
}

int GameApp::findKeepsake(const Enemy& enemy) const {
    int best = -1;
    float nearest = kFindFar;
    for (size_t i = 0; i < arenaMap_.objects.size() && i < breakables_.size(); ++i) {
        const MapObject& obj = arenaMap_.objects[i];
        const int index = static_cast<int>(i);
        const float away = flatDistance(enemy.position, obj.position);
        if (!worthKeeping(obj.kind, obj.variant) || breakables_[i].broken || index == enemy.scavenging.passedOver || away >= nearest ||
            std::abs(obj.position.y - enemy.position.y) > kFindLevel || !nearPlace(enemy.place, obj.position, 0.0f) ||
            std::any_of(enemies_.begin(), enemies_.end(), [&](const Enemy& e) { return e.alive && e.scavenging.prop == index; }) ||
            !standBeside(enemy, obj)) {
            continue;
        }
        best = index;
        nearest = away;
    }
    return best;
}

bool GameApp::updateScavenging(Enemy& enemy, float dt) {
    const EnemyArchetype& arch = archetype(enemy);
    Scavenging& s = enemy.scavenging;
    s.looked += dt;
    s.wait -= dt;
    if (s.prop < 0) {
        if (s.wait > 0.0f || flatDistance(enemy.position, character().position()) > kSeenFrom) {
            return false;
        }
        s.prop = findKeepsake(enemy);
        s.passedOver = -1;
        if (s.prop < 0) {
            s.wait = kNothingLeft;
            return false;
        }
        const MapObject& obj = arenaMap_.objects[static_cast<size_t>(s.prop)];
        const float away = flatDistance(enemy.position, obj.position);
        s.stand = standBeside(enemy, obj).value();
        s.wait = 8.0f + 2.0f * away / arch.roamSpeed;
        enemy.repathTimer = 0.0f;
        if (aiDebug_) {
            NU_GAME_INFO("{} goes for {} {}, {:.1f} m away", arch.name, mapObjectKindName(obj.kind), s.prop, away);
        }
    }

    const size_t index = static_cast<size_t>(s.prop);
    const MapObject& obj = arenaMap_.objects[index];
    const nu::Vec3 to = flatDir(enemy.position, obj.position);
    const auto turnAway = [&] {
        s.prop = -1;
        s.time = -1.0f;
        s.wait = std::uniform_real_distribution<float>(kBreathMin, kBreathMax)(rng_);
        enemy.spawnPosition = nearPlace(enemy.place, enemy.position, 0.0f) ? enemy.position : enemy.spawnPosition; // he wanders on from here
        enemy.roamRetargetTimer = 0.0f;
    };
    if (s.time >= 0.0f) {
        const float before = s.time;
        s.time += dt;
        stride(enemy, before < kScavengeBreak ? to : nu::Vec3{0.0f}, 0.0f, dt, 0.3f);
        if (before < kScavengeBreak && s.time >= kScavengeBreak) {
            strikeProp(index, 99, to, false);
        }
        if (s.time >= kScavengeSeconds) {
            turnAway();
        }
        return true;
    }
    if (breakables_[index].broken || s.wait <= 0.0f) {
        const int missed = breakables_[index].broken ? -1 : s.prop;
        turnAway();
        s.passedOver = missed;
        return false;
    }

    const float speed = arch.roamSpeed * enemyMoveMultiplier(enemy);
    const float away = flatDistance(enemy.position, obj.position);
    const float close = std::max(kScavengeReach, flatDistance({s.stand.x, 0.0f, s.stand.y}, obj.position));
    if (away > close + 0.5f) {
        steerTo(enemy, {s.stand.x, enemy.position.y, s.stand.y});
        followPath(enemy, speed, dt);
        return true;
    }
    // The last steps straight up to it, until he can reach it or it is in his way.
    const nu::Vec3 stood = enemy.position;
    stride(enemy, to, away > close + 0.04f ? speed * kStepClose : 0.0f, dt);
    const bool jammed = enemy.pace > 0.4f && flatDistance(stood, enemy.position) < 0.25f * enemy.pace * dt;
    if ((away <= close + 0.06f || jammed) && std::abs(bearing(to, enemy.yaw)) < kSquare) {
        s.time = 0.0f;
        enemy.pace = 0.0f;
    }
    return true;
}

void GameApp::takeShot(Enemy& enemy, float damage, const nu::Vec3& at, const nu::Vec3& dir, bool applyBurn) {
    const EnemyArchetype& arch = archetype(enemy);
    const bool blocked = enemy.shield.stops(enemy.yaw, dir);
    if (blocked) {
        sounds_.playAt(Sfx::ImpactWood, at);
    }
    damageEnemy(enemy, damage * (blocked ? arch.shieldDamage : 1.0f), at, applyBurn && !blocked);
    strikeSwarm(enemy, damage, at, dir);
    if (arch.attack != EnemyAttack::MeleeSlam || !enemy.alive || enemy.ai != EnemyAiState::Chase || enemy.windingUp || enemy.leap.active() ||
        enemy.leap.land > 0.0f || enemy.riseTimer > 0.0f) {
        return;
    }
    CoffinShield& shield = enemy.shield;
    if (shield.up()) {
        shield.hold = arch.shieldSeconds;
    } else if (flatDistance(enemy.position, character().position()) >= arch.shieldRange) {
        shield = {ShieldMove::Raise, 0.0f, arch.shieldSeconds};
        sounds_.playAt(Sfx::BruteWindup, enemy.position + nu::Vec3{0.0f, 2.0f, 0.0f}, 0.5f);
        if (aiDebug_) {
            NU_GAME_INFO("{} takes cover behind his coffin", arch.name);
        }
    }
}

bool GameApp::updateShield(Enemy& enemy, float dt) {
    const EnemyArchetype& arch = archetype(enemy);
    CoffinShield& s = enemy.shield;
    if (!s.up()) {
        return false;
    }
    const nu::Vec3 him = character().position();
    s.time += dt;
    s.hold -= dt;
    if (s.move == ShieldMove::Raise && s.time >= kShieldRaise) {
        s = {ShieldMove::Up, 0.0f, s.hold};
    } else if (s.move == ShieldMove::Up && (!enemy.aggroed || s.hold <= 0.0f || flatDistance(enemy.position, him) < arch.shieldDrop)) {
        s = {ShieldMove::Lower, 0.0f, 0.0f};
    } else if (s.move == ShieldMove::Lower && s.time >= kShieldLower) {
        s = {};
    }
    if (s.move != ShieldMove::Raise && s.move != ShieldMove::Lower) {
        return false;
    }
    stride(enemy, flatDir(enemy.position, him), 0.0f, dt); // both feet planted while it swings round
    return true;
}

} // namespace nine
