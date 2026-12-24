#include "kit_math.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

[[nodiscard]] nu::Vec3 flatUnit(const nu::Vec3& v) {
    const nu::Vec3 f{v.x, 0.0f, v.z};
    const float len = glm::length(f);
    return len > 1.0e-5f ? f / len : nu::Vec3{0.0f};
}

} // namespace

nu::Vec3 rotateToward(const nu::Vec3& from, const nu::Vec3& to, float maxRadians) {
    const nu::Vec3 a = flatUnit(from);
    const nu::Vec3 b = flatUnit(to);
    if (glm::dot(a, a) < 0.5f) {
        return b;
    }
    if (glm::dot(b, b) < 0.5f) {
        return a;
    }
    const float angleA = std::atan2(a.x, a.z);
    float delta = std::atan2(b.x, b.z) - angleA;
    constexpr float kPi = 3.14159265f;
    while (delta > kPi) {
        delta -= 2.0f * kPi;
    }
    while (delta < -kPi) {
        delta += 2.0f * kPi;
    }
    const float limit = std::max(0.0f, maxRadians);
    const float turned = angleA + std::clamp(delta, -limit, limit);
    return {std::sin(turned), 0.0f, std::cos(turned)};
}

nu::Vec3 bendToward(const nu::Vec3& from, const nu::Vec3& to, float maxRadians) {
    const float len = glm::length(to);
    if (len < 1.0e-5f) {
        return from;
    }
    const nu::Vec3 want = to / len;
    const float angle = std::acos(std::clamp(glm::dot(from, want), -1.0f, 1.0f));
    if (angle <= maxRadians || angle < 1.0e-4f) {
        return want;
    }
    nu::Vec3 off = want - from * glm::dot(from, want);
    if (glm::dot(off, off) < 1.0e-8f) { // right behind it: any way round
        off = glm::cross(from, std::abs(from.y) < 0.9f ? nu::Vec3{0.0f, 1.0f, 0.0f} : nu::Vec3{1.0f, 0.0f, 0.0f});
    }
    const float turn = std::max(0.0f, maxRadians);
    return from * std::cos(turn) + glm::normalize(off) * std::sin(turn);
}

float waveHalfWidth(float t, float startWidth, float endWidth) {
    const float k = std::clamp(t, 0.0f, 1.0f);
    return 0.5f * (startWidth + (endWidth - startWidth) * k);
}

bool waveSweepHits(const nu::Vec3& origin, const nu::Vec3& dir, float front0, float front1, float halfWidth,
                   const nu::Vec3& point, float radius) {
    const nu::Vec3 d = flatUnit(dir);
    const nu::Vec3 rel{point.x - origin.x, 0.0f, point.z - origin.z};
    const float along = glm::dot(rel, d);
    const float side = std::abs(rel.x * d.z - rel.z * d.x);
    if (side > halfWidth + radius) {
        return false;
    }
    // The front reaches the body's near edge during this step (or the body straddles the front).
    const float nearEdge = along - radius;
    const float farEdge = along + radius;
    return nearEdge <= front1 && farEdge >= front0 && farEdge >= 0.0f;
}

int hitsToKill(float hp, float damage) {
    if (damage <= 0.0f) {
        return 0;
    }
    return static_cast<int>(std::ceil(hp / damage - 1.0e-4f));
}

} // namespace nine
