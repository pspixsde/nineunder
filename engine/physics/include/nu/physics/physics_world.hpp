#pragma once

#include "nu/math/math.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace nu {

struct PhysicsBodyId {
    uint32_t index = 0;
    bool valid = false;
};

/// Triangles prepared for collision; any number of bodies can share one (PhysicsWorld::buildMesh).
class CollisionMesh;
using CollisionMeshPtr = std::shared_ptr<const CollisionMesh>;

/// The shape of one loose piece, made of convex parts (PhysicsWorld::buildDebris).
class DebrisShape;
using DebrisShapePtr = std::shared_ptr<const DebrisShape>;

/// Where a loose piece is, and whether it still moves.
struct DebrisPose {
    Vec3 position{0.0f};
    Quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    Vec3 velocity{0.0f};
    bool awake = false;
};

/// Closest hit of PhysicsWorld::raycast.
struct RayHit {
    Vec3 position{0.0f};
    Vec3 normal{0.0f, 1.0f, 0.0f};
    float distance = 0.0f;
    uint64_t userData = 0; ///< The hit body's user data (setUserData).
};

/// Raycast filter: return false to let the ray pass through a body with this user data.
using RayBodyFilter = std::function<bool(uint64_t userData)>;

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
    /// Static upright cylinder (columns): `halfHeight` up and down from `position`.
    PhysicsBodyId addCylinder(float halfHeight, float radius, const Vec3& position);
    /// Remove and destroy a body; `id` is invalidated. Safe on an already-invalid id.
    void removeBody(PhysicsBodyId& id);
    PhysicsBodyId addPlane(const Vec3& position, float size = 100.0f);
    /// Static triangle mesh (e.g. terrain); triangles are `indices` triples into `vertices`.
    /// Returns an invalid id if the mesh is empty or cannot be built.
    PhysicsBodyId addMesh(const std::vector<Vec3>& vertices, const std::vector<uint32_t>& indices);
    /// A prepared mesh, placed. A body that is not `solid` is found by raycasts only: characters
    /// walk through it. Returns an invalid id for a null mesh.
    PhysicsBodyId addMesh(const CollisionMeshPtr& mesh, const Vec3& position, const Quat& rotation, float scale,
                          bool solid = true);

    /// Prepares triangles for addMesh: the slow part, safe on any thread once init() has run.
    /// Null if the mesh is empty or cannot be built.
    [[nodiscard]] static CollisionMeshPtr buildMesh(const std::vector<Vec3>& vertices, const std::vector<uint32_t>& indices);

    /// Prepares a loose piece from its convex parts, each given by its points. Null if none of them has a volume.
    [[nodiscard]] static DebrisShapePtr buildDebris(const std::vector<std::vector<Vec3>>& parts);
    /// A loose piece that falls, tumbles and comes to rest on the scenery and on other pieces. Characters
    /// and raycasts pass through it. `velocity` is its middle's, `spin` in radians per second about the world's axes.
    PhysicsBodyId addDebris(const DebrisShapePtr& shape, const Vec3& position, const Quat& rotation, float scale,
                            const Vec3& velocity, const Vec3& spin);
    [[nodiscard]] DebrisPose debrisPose(PhysicsBodyId id) const;
    /// Which bodies stop loose pieces, by their user data. Called from several threads at once.
    void setDebrisFilter(RayBodyFilter filter);
    /// Loose pieces hang still while this is off (a pause, a hitstop).
    void setDebrisMoving(bool moving);

    /// Application data carried by a body and reported by raycasts (e.g. a surface material).
    void setUserData(PhysicsBodyId id, uint64_t userData);

    [[nodiscard]] Vec3 getBodyPosition(PhysicsBodyId id) const;

    /// Closest body hit along `origin + dir * t` for t in [0, maxDistance] (`dir` need not be
    /// normalised). Triangles count from their front only, as they are drawn, so a ray that starts
    /// inside a mesh leaves it. Bodies `filter` rejects are passed through.
    [[nodiscard]] std::optional<RayHit> raycast(const Vec3& origin, const Vec3& dir, float maxDistance,
                                                const RayBodyFilter& filter = {}) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace nu
