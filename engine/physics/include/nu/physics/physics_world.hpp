#pragma once

#include "nu/math/math.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace nu {

struct PhysicsBodyId {
    uint32_t index = 0;
    bool valid = false;
};

/// Closest hit of PhysicsWorld::raycast.
struct RayHit {
    Vec3 position{0.0f};
    Vec3 normal{0.0f, 1.0f, 0.0f};
    float distance = 0.0f;
};

class PhysicsWorld {
public:
    PhysicsWorld();
    ~PhysicsWorld();

    PhysicsWorld(const PhysicsWorld&) = delete;
    PhysicsWorld& operator=(const PhysicsWorld&) = delete;

    void init();
    void shutdown();
    void update(float dt);

    PhysicsBodyId addBox(const Vec3& halfExtents, const Vec3& position, bool staticBody = true);
    /// Box rotated by `rotation` (e.g. yawed walls and props).
    PhysicsBodyId addBox(const Vec3& halfExtents, const Vec3& position, const Quat& rotation, bool staticBody);
    /// Remove and destroy a body; `id` is invalidated. Safe on an already-invalid id.
    void removeBody(PhysicsBodyId& id);
    PhysicsBodyId addPlane(const Vec3& position, float size = 100.0f);

    [[nodiscard]] Vec3 getBodyPosition(PhysicsBodyId id) const;

    /// Closest body hit along `origin + dir * t` for t in [0, maxDistance] (`dir` need not be
    /// normalised). Bodies the ray starts inside are not reported.
    [[nodiscard]] std::optional<RayHit> raycast(const Vec3& origin, const Vec3& dir, float maxDistance) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace nu
