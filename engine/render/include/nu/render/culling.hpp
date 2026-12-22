#pragma once

#include "nu/math/math.hpp"

#include <array>
#include <cfloat>
#include <cstdint>

namespace nu {

/// Axis-aligned box. Default: empty.
struct Bounds {
    Vec3 min{FLT_MAX};
    Vec3 max{-FLT_MAX};

    void add(const Vec3& p) {
        min = glm::min(min, p);
        max = glm::max(max, p);
    }
    void add(const Bounds& b) {
        min = glm::min(min, b.min);
        max = glm::max(max, b.max);
    }
    [[nodiscard]] bool empty() const { return min.x > max.x; }
    [[nodiscard]] Vec3 center() const { return (min + max) * 0.5f; }
    [[nodiscard]] Vec3 halfExtents() const { return (max - min) * 0.5f; }
    /// Squared distance from `p` to the nearest point of the box (0 inside).
    [[nodiscard]] float distance2(const Vec3& p) const {
        const Vec3 d = glm::max(glm::max(min - p, p - max), Vec3{0.0f});
        return glm::dot(d, d);
    }
};

/// The box around `box` after an affine transform.
[[nodiscard]] Bounds transformed(const Bounds& box, const Mat4& transform);

/// The six planes of a view-projection matrix (depth 0..1).
class Frustum {
public:
    explicit Frustum(const Mat4& viewProj);

    /// False only when the box is certainly outside; a box near a corner may pass though unseen.
    [[nodiscard]] bool intersects(const Bounds& box) const;

private:
    std::array<Vec4, 6> planes_{}; ///< xyz: unit normal pointing inwards.
};

} // namespace nu
