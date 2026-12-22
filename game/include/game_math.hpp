#pragma once

// Small geometry / UI helpers shared by the GameApp source files.

#include "nu/math/math.hpp"
#include "nu/render/camera.hpp"

#include <imgui.h>
#include <volk.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <utility>

namespace nine {

/// Between two neighbouring ticks (a small step): good enough for transforms and skin palettes.
[[nodiscard]] inline nu::Mat4 mixTransform(const nu::Mat4& a, const nu::Mat4& b, float t) {
    return a + (b - a) * t;
}

/// Farther than anything moves in one tick: it was placed there, so don't draw it on the way.
[[nodiscard]] inline bool jumped(const nu::Vec3& from, const nu::Vec3& to) {
    const nu::Vec3 d = to - from;
    return glm::dot(d, d) > 4.0f;
}

[[nodiscard]] inline bool projectWorldToScreen(const nu::Camera& camera, const nu::Vec3& world, float fbWidth,
                                        float fbHeight, nu::Vec2& outScreen) {
    const nu::Vec4 clip = camera.viewProjection() * nu::Vec4{world.x, world.y, world.z, 1.0f};
    if (clip.w <= 0.001f) {
        return false;
    }
    const nu::Vec3 ndc = nu::Vec3{clip.x, clip.y, clip.z} / clip.w;
    if (ndc.z < -1.0f || ndc.z > 1.0f) {
        return false;
    }
    outScreen.x = (ndc.x * 0.5f + 0.5f) * fbWidth;
    outScreen.y = (ndc.y * 0.5f + 0.5f) * fbHeight;
    return true;
}

[[nodiscard]] inline bool pointHitsCapsule(const nu::Vec3& point, const nu::Vec3& feet, float radius, float halfHeight,
                                    float projRadius) {
    const nu::Vec3 center = feet + nu::Vec3{0.0f, halfHeight, 0.0f};
    const nu::Vec3 delta = point - center;
    const float radii = radius + projRadius;
    const float dxz = std::sqrt(delta.x * delta.x + delta.z * delta.z);
    if (dxz > radii) {
        return false;
    }
    return std::abs(delta.y) <= (halfHeight + projRadius);
}

/// Ray `origin + dir * t` (dir normalised) against the same upright hit volume pointHitsCapsule
/// uses (a cylinder from `feet` up 2 * halfHeight). Returns the entry t, if any.
[[nodiscard]] inline std::optional<float> rayHitsCapsule(const nu::Vec3& origin, const nu::Vec3& dir, const nu::Vec3& feet,
                                                  float radius, float halfHeight) {
    const float bottom = feet.y;
    const float top = feet.y + 2.0f * halfHeight;
    const float ox = origin.x - feet.x;
    const float oz = origin.z - feet.z;
    const float a = dir.x * dir.x + dir.z * dir.z;
    float t0 = -std::numeric_limits<float>::infinity();
    float t1 = std::numeric_limits<float>::infinity();
    if (a > 1.0e-8f) {
        const float b = ox * dir.x + oz * dir.z;
        const float c = ox * ox + oz * oz - radius * radius;
        const float disc = b * b - a * c;
        if (disc < 0.0f) {
            return std::nullopt;
        }
        const float sq = std::sqrt(disc);
        t0 = (-b - sq) / a;
        t1 = (-b + sq) / a;
    } else if (ox * ox + oz * oz > radius * radius) {
        return std::nullopt; // vertical ray outside the circle
    }
    // Clip the slab between bottom and top.
    if (std::abs(dir.y) > 1.0e-8f) {
        float ya = (bottom - origin.y) / dir.y;
        float yb = (top - origin.y) / dir.y;
        if (ya > yb) {
            std::swap(ya, yb);
        }
        t0 = std::max(t0, ya);
        t1 = std::min(t1, yb);
    } else if (origin.y < bottom || origin.y > top) {
        return std::nullopt;
    }
    if (t0 > t1 || t1 < 0.0f) {
        return std::nullopt;
    }
    return std::max(t0, 0.0f);
}

[[nodiscard]] inline float flatDistance(const nu::Vec3& a, const nu::Vec3& b) {
    const float dx = a.x - b.x;
    const float dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

[[nodiscard]] inline nu::Vec3 flatDir(const nu::Vec3& from, const nu::Vec3& to) {
    nu::Vec3 d{to.x - from.x, 0.0f, to.z - from.z};
    const float len = glm::length(d);
    if (len < 1.0e-4f) {
        return {0.0f, 0.0f, 1.0f};
    }
    return d / len;
}

[[nodiscard]] inline ImTextureRef texRef(VkDescriptorSet set) {
    return ImTextureRef{static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(set))};
}

} // namespace nine
