#pragma once

#include "nu/math/math.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>

/// Small helpers for deterministic procedural scenery (same input -> same shape every run).
namespace nine::procgen {

/// Deterministic 0..1 hash.
[[nodiscard]] inline float hash01(int i, int salt) {
    unsigned int x = static_cast<unsigned int>(i) * 747796405u + static_cast<unsigned int>(salt) * 2891336453u;
    x = ((x >> ((x >> 28u) + 4u)) ^ x) * 277803737u;
    x = (x >> 22u) ^ x;
    return static_cast<float>(x & 0xFFFFu) / 65535.0f;
}

/// Hash in [lo, hi].
[[nodiscard]] inline float range(int i, int salt, float lo, float hi) {
    return lo + (hi - lo) * hash01(i, salt);
}

/// Stable seed from a world position (for props whose layout should follow them around).
[[nodiscard]] inline int seedFrom(const nu::Vec3& p) {
    return static_cast<int>(std::floor(p.x * 7.0f)) * 92821 + static_cast<int>(std::floor(p.z * 7.0f)) * 68917;
}

/// Rotation about +Y; local +X maps to (cos a, 0, -sin a).
[[nodiscard]] inline nu::Quat yawQuat(float radians) {
    return glm::angleAxis(radians, nu::Vec3{0.0f, 1.0f, 0.0f});
}

/// Translate * yaw * scale.
[[nodiscard]] inline nu::Mat4 trs(const nu::Vec3& position, float yawRadians, const nu::Vec3& scale) {
    return glm::translate(nu::Mat4{1.0f}, position) * glm::rotate(nu::Mat4{1.0f}, yawRadians, nu::Vec3{0.0f, 1.0f, 0.0f}) *
           glm::scale(nu::Mat4{1.0f}, scale);
}

} // namespace nine::procgen
