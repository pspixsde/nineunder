#include "body_contact.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

constexpr int kPasses = 6;          // enough for him to be wedged between two Wardens
constexpr float kEaseRate = 8.0f;   // 1/s: how fast an overlap closes...
constexpr float kShoveRate = 18.0f; // ...and that of a light body
constexpr float kDeep = 0.5f;       // of its reach: this far into a light body it slows him most
constexpr float kAside = 1.2f;      // how much more to the side than ahead he shoulders them

/// From `from` to `to`; `fallback` when they stand on the same spot.
nu::Vec2 toward(nu::Vec2 from, nu::Vec2 to, nu::Vec2 fallback) {
    const nu::Vec2 d = to - from;
    const float len = glm::length(d);
    return len > 1.0e-3f ? d / len : fallback;
}

} // namespace

nu::Vec2 walkAmong(nu::Vec2 at, nu::Vec2 velocity, std::span<const BodyContact> bodies, const BodyTuning& tuning, float dt) {
    const float speed = glm::length(velocity);
    const nu::Vec2 dir = speed > 1.0e-3f ? velocity / speed : nu::Vec2{0.0f, 1.0f};
    const auto awayFrom = [&](const BodyContact& b) { return toward(b.at, at, -dir); };

    // They brush against him: the one that slows him most counts, not all of them together.
    float slow = 1.0f;
    for (const BodyContact& b : bodies) {
        const float dist = glm::distance(at, b.at);
        const float touch = b.heavy ? 1.0f - glm::smoothstep(b.reach, b.reach + tuning.touch, dist)
                                    : 1.0f - glm::smoothstep(kDeep * b.reach, b.reach, dist);
        const float leaving = glm::smoothstep(0.1f, 0.7f, glm::dot(dir, awayFrom(b)));
        slow = std::min(slow, glm::mix(1.0f, b.heavy ? tuning.heavySlow : tuning.lightSlow, touch * (1.0f - leaving)));
    }
    velocity *= slow;

    // Up to a heavy one and no farther. What is left of his way goes along it.
    for (int pass = 0; pass < kPasses; ++pass) {
        for (const BodyContact& b : bodies) {
            if (!b.heavy) {
                continue;
            }
            const nu::Vec2 away = awayFrom(b);
            const float most = std::max(0.0f, glm::distance(at, b.at) - b.reach) / dt;
            const float into = -glm::dot(velocity, away);
            if (into > most) {
                velocity += away * (into - most);
            }
        }
    }
    for (const BodyContact& b : bodies) {
        const float depth = b.reach - glm::distance(at, b.at);
        if (b.heavy && depth > 0.0f) {
            velocity += awayFrom(b) * std::min(kEaseRate * depth, tuning.easeSpeed);
        }
    }
    return velocity;
}

nu::Vec2 giveWay(const BodyContact& body, nu::Vec2 him, nu::Vec2 moving, const BodyTuning& tuning, float dt) {
    const float depth = body.reach - glm::distance(body.at, him);
    if (depth <= 0.0f) {
        return nu::Vec2{0.0f};
    }
    const float speed = glm::length(moving);
    const nu::Vec2 dir = speed > 0.5f ? moving / speed : nu::Vec2{0.0f};
    const nu::Vec2 side{-dir.y, dir.x};
    nu::Vec2 away = toward(him, body.at, speed > 0.5f ? side : nu::Vec2{0.0f, 1.0f});
    if (body.heavy) {
        return away * (std::min(kEaseRate * depth, tuning.yieldSpeed) * dt);
    }
    const float ahead = std::max(0.0f, glm::dot(away, dir));
    away = glm::normalize(away + side * (glm::dot(away, side) < 0.0f ? -kAside : kAside) * ahead);
    return away * std::min(kShoveRate * depth * dt, std::max(speed, tuning.shoveSpeed) * dt);
}

} // namespace nine
