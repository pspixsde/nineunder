#include "nu/render/culling.hpp"

namespace nu {

Bounds transformed(const Bounds& box, const Mat4& transform) {
    if (box.empty()) {
        return box;
    }
    const Vec3 c = Vec3{transform * Vec4{box.center(), 1.0f}};
    const Vec3 h = box.halfExtents();
    const Vec3 e = glm::abs(Vec3{transform[0]}) * h.x + glm::abs(Vec3{transform[1]}) * h.y +
                   glm::abs(Vec3{transform[2]}) * h.z;
    return {c - e, c + e};
}

Frustum::Frustum(const Mat4& viewProj) {
    const Mat4 rows = glm::transpose(viewProj);
    planes_ = {rows[3] + rows[0], rows[3] - rows[0], rows[3] + rows[1],
               rows[3] - rows[1], rows[2],           rows[3] - rows[2]};
    for (Vec4& p : planes_) {
        p /= glm::length(Vec3{p});
    }
}

bool Frustum::intersects(const Bounds& box) const {
    if (box.empty()) {
        return false;
    }
    constexpr float kSlack = 0.01f; // metres: rounding never drops what touches the edge of the view
    const Vec3 c = box.center();
    const Vec3 h = box.halfExtents();
    for (const Vec4& p : planes_) {
        const Vec3 n{p};
        if (glm::dot(n, c) + p.w + glm::dot(glm::abs(n), h) < -kSlack) {
            return false;
        }
    }
    return true;
}

} // namespace nu
