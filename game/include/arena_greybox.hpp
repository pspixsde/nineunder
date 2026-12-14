#pragma once

#include "props.hpp"

#include "nu/physics/physics_world.hpp"
#include "nu/render/renderer.hpp"

#include <vector>

namespace nine {

/// Arena I's island in v1 units (before kArenaScaleV2): an ellipse of these radii around
/// `IslandShape::center`, cut flat in the north by the wall. v0.9 (PLAYTEST #2): ~1.7x the
/// area of v0.8's 21 x 23.5.
inline constexpr float kIslandRadiusX = 28.0f;
inline constexpr float kIslandRadiusZ = 30.0f;
inline constexpr float kIslandWallZ = -25.0f;
inline constexpr float kIslandPathLength = 8.6f; ///< Behind the gate, to the ink fall.

/// Walkable footprint of Arena I in the XZ plane: an irregular island whose north edge is cut
/// flat by the wall, plus the narrow path behind the gate.
struct IslandShape {
    std::vector<nu::Vec2> outline; ///< (x, z) points of the island edge, closed loop.
    nu::Vec2 center{0.0f, 1.0f};
    float wallZ = kIslandWallZ;
    nu::Vec2 pathMin{-1.9f, kIslandWallZ - kIslandPathLength}; ///< Path behind the gate (x, z).
    nu::Vec2 pathMax{1.9f, kIslandWallZ};

    /// Inside the island at least `margin` from the edge, or on the path when `includePath`.
    [[nodiscard]] bool walkable(nu::Vec2 p, float margin, bool includePath) const;
    /// `p` if walkable, otherwise the nearest walkable point toward the island centre.
    [[nodiscard]] nu::Vec3 clampInside(const nu::Vec3& p, float margin) const;
    /// Corners of the outline's bounding box (x, z).
    void bounds(nu::Vec2& outMin, nu::Vec2& outMax) const;
    /// The same shape scaled by `s` about the origin.
    [[nodiscard]] IslandShape scaled(float s) const;
};

/// Procedural Arena I — The Grey Threshold: island, cliff skirt, wall + gate, path, shore.
struct ArenaGreybox {
    std::vector<nu::DrawItem> draws;    ///< Static scenery.
    std::vector<nu::PointLight> lights; ///< Static lights (vale windows, shore, waterfall).
    IslandShape island;
    nu::DrawItem gate;      ///< Animated by the encounter (sinks when the arena is cleared).
    nu::DrawItem gateRunes; ///< Ember rune band on the gate.
    nu::Vec3 gateCenter{};
    nu::Vec3 gateHalfExtents{};
};

/// GPU meshes built for the arena (owned by the caller; draws point into it, so it must not move).
/// The ground itself is rebuilt with the terrain (arena_terrain.hpp).
struct ArenaMeshes {
    nu::GpuMesh inkin;
    nu::GpuMesh outskirts;
    nu::GpuMesh shoreStone;
    nu::GpuMesh shoreWood;
    nu::GpuMesh distant;
    nu::GpuMesh gate;

    void destroy(nu::MeshFactory& factory) {
        for (nu::GpuMesh* m : {&inkin, &outskirts, &shoreStone, &shoreWood, &distant, &gate}) {
            if (m->indexCount > 0) {
                factory.destroy(*m);
            }
            *m = {};
        }
    }
};

/// Builds the parts of the arena the map does not change (edge, wall, gate, path, shore,
/// outskirts), their colliders, and their meshes (written to `meshesOut`). The island ground,
/// paving and terrain pieces are built by buildArenaGround (arena_terrain.hpp).
[[nodiscard]] ArenaGreybox buildArenaOneGreybox(nu::MeshFactory& meshes, nu::PhysicsWorld& physics,
                                                ArenaMeshes& meshesOut, const SceneryMeshes& scenery);

} // namespace nine
