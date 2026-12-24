#include "finisher.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace nine {
namespace {

constexpr float kImpFirst = 1.5f; // metres a Hellhound counts as further off than it is

float ramp(float t, float from, float to) {
    const float x = std::clamp((t - from) / (to - from), 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

} // namespace

float Regen::step(float dt) {
    const float hp = std::min(left, rate * dt);
    left -= hp;
    return hp;
}

bool finisherWeak(const Enemy& e, const FinisherTuning& tuning) {
    return hasFinisher(e.type) && e.alive && !e.held() && !e.leap.active() && e.riseTimer <= 0.0f && e.hp <= tuning.healthFraction * e.maxHp;
}

int pickFinisherTarget(std::span<const Enemy> enemies, const nu::Vec3& feet, const nu::Vec3& aim,
                       const FinisherTuning& tuning, const std::function<bool(const Enemy&)>& clear) {
    int best = -1;
    float bestScore = std::numeric_limits<float>::max();
    for (size_t i = 0; i < enemies.size(); ++i) {
        const Enemy& e = enemies[i];
        if (!finisherWeak(e, tuning)) {
            continue;
        }
        const nu::Vec3 to{e.position.x - feet.x, 0.0f, e.position.z - feet.z};
        const float distance = glm::length(to);
        // He runs up to it first: on a ramp only the slope over the last stretch is left between them.
        const float rise = std::abs(e.position.y - feet.y) * std::min(1.0f, finisherMove(e.type).gap / std::max(distance, 0.01f));
        if (distance > tuning.reach || rise > finisherMove(e.type).maxRise) {
            continue;
        }
        // One that is right on top of him counts as aimed at.
        const float facing = distance > 0.3f ? glm::dot(to, aim) / distance : 1.0f;
        if (facing < kFinisherMinAim) {
            continue;
        }
        const float score = distance + 5.0f * (1.0f - facing) + (e.type == EnemyType::Imp ? 0.0f : kImpFirst);
        if (score < bestScore && clear(e)) {
            bestScore = score;
            best = static_cast<int>(i);
        }
    }
    return best;
}

Regen finisherHeal(EnemyType type, float maxHp, const FinisherTuning& tuning) {
    const bool hound = type == EnemyType::Hellhound;
    const float hp = std::max(0.0f, maxHp * (hound ? tuning.houndHealFraction : tuning.healFraction));
    return {hp, hp / std::max(tuning.healSeconds, 0.01f), hound ? 0.3f : 1.0f};
}

float finisherView(const FinisherMove& move, float time) {
    return ramp(time, 0.0f, 0.42f) * (1.0f - ramp(time, move.letGo - 0.05f, move.free));
}

} // namespace nine
