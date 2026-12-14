// Arena encounter loop: waves of Imps and Hellhounds rising from the ink, the gate, and keeping bodies on the island.
#include "game_app.hpp"

#include "nu/core/log.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace nine {
namespace {

constexpr float kPlayerBodyRadius = kPlayerCapsuleRadius;
constexpr int kDashSteps = 12;
constexpr float kDashMaxClimb = 0.5f; ///< A dash climbs steps and ramps, not terrace walls.

// Short UI line; Vareth's lore lives in LORE.md.
constexpr const char* kGateLine = "\"Go on, exile. I counted every one.\"";

} // namespace

int GameApp::waveCount() const {
    return 1 + static_cast<int>(arenaMap_.waves.size());
}

bool GameApp::exitOpen() const {
    return encounter_.phase == EncounterPhase::Cleared && encounter_.gateOpen > 0.6f;
}

void GameApp::showBanner(const char* title, const char* sub, float seconds) {
    encounter_.banner = title;
    std::snprintf(encounter_.bannerSub, sizeof(encounter_.bannerSub), "%s", sub != nullptr ? sub : "");
    encounter_.bannerTimer = seconds;
    encounter_.bannerDuration = seconds;
}

void GameApp::resetEncounterState() {
    encounter_ = EncounterState{};
    setGateClosed(true);
    showBanner("THE GREY THRESHOLD", "Clear the arena. The gate will open.", 3.5f);
}

void GameApp::setGateClosed(bool closed) {
    if (closed) {
        encounter_.gateOpen = 0.0f;
        if (!gateBody_.valid) {
            gateBody_ = physics().addBox(arena_.gateHalfExtents, arena_.gateCenter, true);
            physics().setUserData(gateBody_, surfaceUserData(Surface::Wood));
        }
    } else {
        physics().removeBody(gateBody_);
    }
}

void GameApp::updateEncounter(float dt) {
    EncounterState& e = encounter_;
    e.bannerTimer = std::max(0.0f, e.bannerTimer - dt);

    switch (e.phase) {
    case EncounterPhase::Fighting: {
        const bool anyAlive = std::any_of(enemies_.begin(), enemies_.end(), [](const Enemy& enemy) { return enemy.alive; });
        if (anyAlive) {
            break;
        }
        if (run_.wave + 1 < waveCount()) {
            ++run_.wave;
            e.phase = EncounterPhase::InkStirring;
            e.phaseTimer = tuning_.encounter.waveBreather;
            e.rising.clear();
            char sub[64];
            const bool hounds = arenaMap_.waves[static_cast<size_t>(run_.wave - 1)].hellhounds > 0;
            std::snprintf(sub, sizeof(sub), "Wave %d of %d%s", run_.wave + 1, waveCount(),
                          hounds ? "  \xC2\xB7  Hellhounds among them" : "");
            showBanner("THE INK STIRS", sub, 2.8f);
        } else {
            e.phase = EncounterPhase::Cleared;
            setGateClosed(false);
            showBanner("THE GATE OPENS", kGateLine, 4.5f);
            sounds_.play(Sfx::GateOpen);
            NU_GAME_INFO("Arena I cleared; gate opening");
        }
        break;
    }
    case EncounterPhase::InkStirring: {
        if (e.phaseTimer > 0.0f) {
            e.phaseTimer -= dt;
            if (e.phaseTimer <= 0.0f) {
                scheduleInkRises();
            }
            break;
        }
        bool pending = false;
        for (InkRise& rise : e.rising) {
            if (rise.delay <= 0.0f) {
                continue;
            }
            rise.delay -= dt;
            if (rise.delay <= 0.0f) {
                spawnRisenEnemy(rise.type, rise.position);
            } else {
                pending = true;
            }
        }
        if (!pending) {
            e.rising.clear();
            e.phase = EncounterPhase::Fighting;
        }
        break;
    }
    case EncounterPhase::Cleared:
        e.gateOpen = std::min(1.0f, e.gateOpen + dt / tuning_.encounter.gateOpenSeconds);
        break;
    }
}

void GameApp::scheduleInkRises() {
    EncounterState& e = encounter_;
    const WaveSpec& wave = arenaMap_.waves[static_cast<size_t>(run_.wave - 1)];
    // Spread the kinds through the wave: Imp, hound, Imp, hound ... then whatever is left.
    std::vector<EnemyType> order;
    for (int i = 0; i < std::max(wave.imps, wave.hellhounds); ++i) {
        if (i < wave.imps) {
            order.push_back(EnemyType::Imp);
        }
        if (i < wave.hellhounds) {
            order.push_back(EnemyType::Hellhound);
        }
    }
    const int count = static_cast<int>(order.size());
    std::vector<const MapObject*> pools;
    for (const MapObject& obj : arenaMap_.objects) {
        if (obj.kind == MapObjectKind::InkPool) {
            pools.push_back(&obj);
        }
    }
    std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
    for (int i = 0; i < count; ++i) {
        nu::Vec3 at{};
        if (!pools.empty()) {
            const MapObject& pool = *pools[static_cast<size_t>(i + run_.wave) % pools.size()];
            at = pool.position + nu::Vec3{unit(rng_), 0.0f, unit(rng_)} * (pool.radius * 0.5f);
        } else {
            // No pools authored: rise in the courtyard instead.
            at = arena_.island.clampInside({unit(rng_) * 10.0f, 0.0f, -3.0f + unit(rng_) * 8.0f}, 1.5f);
        }
        at.y = terrain_.surfaceHeight(at);
        const float delay = tuning_.encounter.riseTelegraph + static_cast<float>(i) * tuning_.encounter.riseStagger;
        e.rising.push_back({at, delay, delay, order[static_cast<size_t>(i)]});
    }
    sounds_.play(Sfx::WaveStir);
}

void GameApp::spawnRisenEnemy(EnemyType type, const nu::Vec3& position) {
    const EnemyArchetype& arch = archetype(type);
    Enemy enemy{};
    enemy.type = type;
    enemy.spawnPosition = position;
    enemy.position = position;
    enemy.roamTarget = position;
    enemy.maxHp = arch.maxHp;
    enemy.hp = enemy.maxHp;
    enemy.aggroRadius = 40.0f;
    enemy.aggroed = true; // they come out of the ink already hunting
    enemy.ai = EnemyAiState::Chase;
    enemy.attackCooldown = arch.risenAttackDelay;
    enemy.riseTimer = arch.riseDuration;
    enemies_.push_back(enemy);
    sounds_.playAt(Sfx::InkRise, position + nu::Vec3{0.0f, 0.5f, 0.0f});
}

void GameApp::moveEnemy(Enemy& enemy, const nu::Vec3& delta) {
    // Walk in short steps so a big shove (knockback) cannot hop a wall or a basin rim.
    const float length = glm::length(nu::Vec2{delta.x, delta.z});
    const int steps = std::max(1, static_cast<int>(std::ceil(length / 0.25f)));
    const nu::Vec3 step{delta.x / static_cast<float>(steps), 0.0f, delta.z / static_cast<float>(steps)};
    for (int i = 0; i < steps; ++i) {
        const nu::Vec3 from = enemy.position;
        const nu::Vec2 fromXZ{from.x, from.z};
        const bool fromWalkable = !nav_.valid() || nav_.isWalkable(fromXZ);
        const float fromHeight = terrain_.surfaceHeight(fromXZ);
        // From a walkable cell, only onto walkable cells; from anywhere, never up or down a wall.
        const auto allowed = [&](const nu::Vec3& p) {
            const nu::Vec2 xz{p.x, p.z};
            if (fromWalkable && nav_.valid() && !nav_.isWalkable(xz)) {
                return false;
            }
            return std::abs(terrain_.surfaceHeight(xz) - fromHeight) <= kNavMaxStep;
        };
        nu::Vec3 to = from + step;
        if (!allowed(to)) { // slide along a wall on whichever axis is still open
            const nu::Vec3 alongX = from + nu::Vec3{step.x, 0.0f, 0.0f};
            const nu::Vec3 alongZ = from + nu::Vec3{0.0f, 0.0f, step.z};
            if (std::abs(step.x) > 1.0e-5f && allowed(alongX)) {
                to = alongX;
            } else if (std::abs(step.z) > 1.0e-5f && allowed(alongZ)) {
                to = alongZ;
            } else {
                to = from;
            }
        }
        enemy.position = to;
        keepEnemyOnGround(enemy);
    }
}

void GameApp::keepEnemyOnGround(Enemy& imp) {
    const nu::Vec3 before = imp.position;
    const float beforeHeight = terrain_.surfaceHeight(before);
    const float bodyRadius = archetype(imp).bodyRadius;
    for (const Obstacle& o : obstacles_) {
        if (o.top < beforeHeight + 0.1f || o.bottom > beforeHeight + 1.8f) {
            continue; // a prop on a terrace above, or below a ledge
        }
        const nu::Vec2 d{imp.position.x - o.center.x, imp.position.z - o.center.y};
        const float dist = glm::length(d);
        const float minDist = o.radius + bodyRadius;
        if (dist < minDist) {
            const nu::Vec2 push = dist > 1.0e-4f ? d / dist : nu::Vec2{1.0f, 0.0f};
            imp.position.x = o.center.x + push.x * minDist;
            imp.position.z = o.center.y + push.y * minDist;
        }
    }
    imp.position = arena_.island.clampInside(imp.position, 0.8f);
    if (std::abs(terrain_.surfaceHeight(imp.position) - beforeHeight) > kNavMaxStep) {
        imp.position = before; // pushed off an edge: stay
    }
    imp.position.y = terrain_.surfaceHeight(imp.position);
}

nu::Vec3 GameApp::dashDestination(const nu::Vec3& start, const nu::Vec3& dir) const {
    // Walk the dash in steps and stop before leaving the island, the open path, or hitting a prop.
    // Up gentle slopes and steps with the ground; over a drop he keeps his height and falls after.
    const bool pathOpen = exitOpen();
    nu::Vec3 best = start;
    float feet = start.y - kPlayerFootOffset;
    for (int i = 1; i <= kDashSteps; ++i) {
        const float along = tuning_.abilities.dash.distance * static_cast<float>(i) / static_cast<float>(kDashSteps);
        const nu::Vec3 p = start + dir * along;
        if (!arena_.island.walkable({p.x, p.z}, 0.5f, pathOpen)) {
            break;
        }
        const float ground = terrain_.surfaceHeight(p);
        if (ground > feet + kDashMaxClimb) {
            break; // a wall
        }
        feet = std::max(feet, ground);
        const bool blocked = std::any_of(obstacles_.begin(), obstacles_.end(), [&](const Obstacle& o) {
            return o.top > feet + 0.1f && o.bottom < feet + kPlayerHeight &&
                   glm::length(nu::Vec2{p.x, p.z} - o.center) < o.radius + kPlayerBodyRadius * 0.8f;
        });
        if (blocked) {
            break;
        }
        best = {p.x, feet + kPlayerFootOffset, p.z};
    }
    return best;
}

void GameApp::devClearArena() {
    for (Enemy& imp : enemies_) {
        imp.alive = false;
        imp.hp = 0.0f;
    }
    run_.wave = waveCount() - 1;
    encounter_.phase = EncounterPhase::Fighting; // next tick resolves to Cleared
}

void GameApp::drawEncounterFx(nu::RenderScene& scene) {
    // Ink bubbling up where an Imp is about to climb out.
    const float time = static_cast<float>(ImGui::GetTime());
    for (const InkRise& rise : encounter_.rising) {
        if (rise.delay <= 0.0f) {
            continue;
        }
        const float t = 1.0f - std::clamp(rise.delay / std::max(rise.total, 0.01f), 0.0f, 1.0f);
        const float pulse = 0.6f + 0.4f * std::sin(time * 14.0f + rise.position.x);

        nu::DrawItem churn;
        churn.mesh = &cylinderMesh_;
        churn.transform = glm::translate(nu::Mat4{1.0f}, rise.position + nu::Vec3{0.0f, 0.06f, 0.0f}) *
                          glm::scale(nu::Mat4{1.0f}, nu::Vec3{0.8f + 1.4f * t, 0.06f, 0.8f + 1.4f * t});
        churn.material.baseColor = {0.03f, 0.015f, 0.05f, 1.0f};
        churn.material.emissive = {0.5f * pulse * t, 0.15f * pulse * t, 1.3f * pulse * t, 1.0f};
        churn.castShadow = false;
        scene.draws.push_back(churn);

        nu::DrawItem column;
        column.mesh = &taperMesh_;
        const float h = 0.3f + 2.2f * t * t;
        column.transform = glm::translate(nu::Mat4{1.0f}, rise.position + nu::Vec3{0.0f, h * 0.5f, 0.0f}) *
                           glm::scale(nu::Mat4{1.0f}, nu::Vec3{0.9f, h, 0.9f});
        column.material.baseColor = {0.01f, 0.012f, 0.015f, 0.75f * t}; // a plume of ink
        column.material.emissive = {0.02f * t * pulse, 0.025f * t * pulse, 0.035f * t * pulse, 1.0f};
        column.material.rim = {0.5f, 0.58f, 0.66f, 0.6f};
        column.blend = nu::BlendMode::Alpha;
        column.castShadow = false;
        scene.draws.push_back(column);

        scene.pointLights.push_back({rise.position + nu::Vec3{0.0f, 1.0f, 0.0f}, 5.0f, {0.6f, 0.7f, 0.85f},
                                     1.2f * t * pulse});
    }
}

} // namespace nine
