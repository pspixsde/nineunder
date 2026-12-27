// Body against body: he slides round Brutes and Wardens, shoulders Imps and Hellhounds aside, and dashes through all of
// them. The rules are in body_contact.hpp; what is soft about it lives here.
#include "game_app.hpp"

#include "body_contact.hpp"
#include "game_math.hpp"
#include "player_body.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

constexpr float kOneLevel = 1.2f;    // m: farther above or below him it is on another floor
constexpr float kSqueeze = 0.35f;    // of its reach, while it plugs a passage
constexpr float kBraced = 0.2f;      // of the way a light one would go
constexpr float kThrough = 0.65f;    // of its reach: a dash that ends this deep goes on to the far side

[[nodiscard]] nu::Vec2 xz(const nu::Vec3& p) {
    return {p.x, p.z};
}

} // namespace

bool GameApp::inHisWay(const Enemy& enemy) {
    return enemy.alive && !enemy.flies() && enemy.type != EnemyType::Velmora && enemy.riseTimer <= 0.0f && !enemy.held() && !enemy.leap.active() &&
           std::abs(enemy.position.y - (character().position().y - kPlayerFootOffset)) < kOneLevel;
}

bool GameApp::leansOn(const Enemy& enemy) {
    return inHisWay(enemy) && glm::distance(xz(character().position()), xz(enemy.position)) <=
                                  archetype(enemy).bodyRadius + kPlayerCapsuleRadius + tuning_.bodies.touch;
}

BodyContact GameApp::bodyOf(const Enemy& enemy) const {
    const EnemyArchetype& arch = archetype(enemy);
    const float reach = arch.bodyRadius + kPlayerCapsuleRadius;
    return {xz(enemy.position), enemy.squeezed ? kSqueeze * reach : reach, isHeavy(arch.knockback, tuning_.bodies)};
}

bool GameApp::dashingThrough() {
    const nu::Vec2 him = xz(character().position());
    return std::any_of(enemies_.begin(), enemies_.end(), [&](const Enemy& enemy) {
        const BodyContact body = bodyOf(enemy);
        const nu::Vec2 to = body.at - him;
        const float dist = glm::length(to);
        return body.heavy && inHisWay(enemy) && dist < body.reach && (dist < kThrough * body.reach || glm::dot(to, xz(player_.dashDir)) < 0.0f);
    });
}

nu::Vec3 GameApp::walkAmongEnemies(const nu::Vec3& velocity, float dt) {
    // A dash and a boot carry him through; rooted to the spot he stays there, and they step back instead.
    if (!isSimulating() || dashActive() || helpless() || player_.finisher.active() || player_.braceTimer > 0.0f || ultCasting()) {
        return velocity;
    }
    const nu::Vec2 him = xz(character().position());
    nearBodies_.clear();
    for (Enemy& enemy : enemies_) {
        if (!inHisWay(enemy)) {
            enemy.squeezed = false;
            continue;
        }
        const float full = archetype(enemy).bodyRadius + kPlayerCapsuleRadius;
        const nu::Vec2 to = xz(enemy.position) - him;
        const float dist = glm::length(to);
        if (dist > full + tuning_.bodies.touch) {
            enemy.squeezed = false;
        } else if (!enemy.squeezed && dist > 1.0e-3f && nav_.valid()) {
            // No room to pass on either side of it: he can squeeze by, or it would wall him in.
            const nu::Vec2 across = nu::Vec2{-to.y, to.x} * (full / dist);
            enemy.squeezed = !nav_.isWalkable(xz(enemy.position) + across) && !nav_.isWalkable(xz(enemy.position) - across);
        }
        if (dist < full + tuning_.bodies.touch + 0.5f) {
            nearBodies_.push_back(bodyOf(enemy));
        }
    }
    const nu::Vec2 left = walkAmong(him, {velocity.x, velocity.z}, nearBodies_, tuning_.bodies, dt);
    return {left.x, velocity.y, left.y};
}

void GameApp::enemiesGiveWay(float dt) {
    const nu::Vec2 him = xz(character().position());
    const nu::Vec2 moving = xz(character().velocity());
    for (Enemy& enemy : enemies_) {
        const BodyContact body = bodyOf(enemy);
        // He passes through the heavy ones in a dash; a Hellhound flies past him with the bite, and is eased out after it.
        const bool passes = body.heavy ? dashActive() : archetype(enemy).attack == EnemyAttack::MeleeLunge && enemy.ai == EnemyAiState::Lunge;
        if (passes || !inHisWay(enemy)) {
            continue;
        }
        // Braced for its attack it barely budges: he cannot spoil its aim by walking into it.
        const nu::Vec2 step = giveWay(body, him, moving, tuning_.bodies, dt) * (enemy.windingUp && !body.heavy ? kBraced : 1.0f);
        if (step != nu::Vec2{0.0f}) {
            moveEnemy(enemy, {step.x, 0.0f, step.y});
        }
    }
}

} // namespace nine
