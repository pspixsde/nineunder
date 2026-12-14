// Arena encounter loop: waves of Imps rising from the ink, the gate, and keeping bodies on the island.
#include "game_app.hpp"

#include "nu/core/log.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace nine {
namespace {

constexpr float kWaveBreather = 2.2f;   // quiet beat after a wave dies
constexpr float kRiseTelegraph = 1.9f;  // ink bubbles before the first Imp emerges
constexpr float kRiseStagger = 0.45f;   // between Imps of one wave
constexpr float kGateOpenSeconds = 3.0f;
constexpr float kPlayerBodyRadius = kPlayerCapsuleRadius;
constexpr float kDashDistance = 6.9f; // keep equal to game_app.cpp
constexpr int kDashSteps = 12;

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
        if (e.wave + 1 < waveCount()) {
            ++e.wave;
            e.phase = EncounterPhase::InkStirring;
            e.phaseTimer = kWaveBreather;
            e.rising.clear();
            char sub[48];
            std::snprintf(sub, sizeof(sub), "Wave %d of %d", e.wave + 1, waveCount());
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
        e.gateOpen = std::min(1.0f, e.gateOpen + dt / kGateOpenSeconds);
        break;
    }
}

void GameApp::scheduleInkRises() {
    EncounterState& e = encounter_;
    const int count = arenaMap_.waves[static_cast<size_t>(e.wave - 1)];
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
            const MapObject& pool = *pools[static_cast<size_t>(i + e.wave) % pools.size()];
            at = pool.position + nu::Vec3{unit(rng_), 0.0f, unit(rng_)} * (pool.radius * 0.5f);
        } else {
            // No pools authored: rise in the courtyard instead.
            at = arena_.island.clampInside({unit(rng_) * 10.0f, 0.0f, -3.0f + unit(rng_) * 8.0f}, 1.5f);
        }
        at.y = 0.0f;
        const float delay = kRiseTelegraph + static_cast<float>(i) * kRiseStagger;
        e.rising.push_back({at, delay, delay});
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
    enemy.ai = EnemyAiState::Aggro;
    enemy.attackCooldown = arch.risenAttackDelay;
    enemy.riseTimer = arch.riseDuration;
    enemies_.push_back(enemy);
    sounds_.playAt(Sfx::InkRise, position + nu::Vec3{0.0f, 0.5f, 0.0f});
}

void GameApp::keepEnemyOnGround(Enemy& imp) {
    const float bodyRadius = archetype(imp).bodyRadius;
    for (const Obstacle& o : obstacles_) {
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
    imp.position.y = 0.0f;
}

nu::Vec3 GameApp::dashDestination(const nu::Vec3& start, const nu::Vec3& dir) const {
    // Walk the dash in steps and stop before leaving the island, the open path, or hitting a prop.
    const bool pathOpen = exitOpen();
    nu::Vec3 best = start;
    for (int i = 1; i <= kDashSteps; ++i) {
        const nu::Vec3 p = start + dir * (kDashDistance * static_cast<float>(i) / static_cast<float>(kDashSteps));
        if (!arena_.island.walkable({p.x, p.z}, 0.5f, pathOpen)) {
            break;
        }
        const bool blocked = std::any_of(obstacles_.begin(), obstacles_.end(), [&](const Obstacle& o) {
            return glm::length(nu::Vec2{p.x, p.z} - o.center) < o.radius + kPlayerBodyRadius * 0.8f;
        });
        if (blocked) {
            break;
        }
        best = p;
    }
    return best;
}

void GameApp::devClearArena() {
    for (Enemy& imp : enemies_) {
        imp.alive = false;
        imp.hp = 0.0f;
    }
    encounter_.wave = waveCount() - 1;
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
