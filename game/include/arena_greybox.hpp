#pragma once

#include "props.hpp"

#include "nu/physics/physics_world.hpp"
#include "nu/render/renderer.hpp"

#include <vector>

namespace nine {

/// Walkable footprint of Arena I in the XZ plane: an irregular island whose north edge is cut
/// flat by the wall, plus the narrow path behind the gate.
struct IslandShape {
    std::vector<nu::Vec2> outline; ///< (x, z) points of the island edge, closed loop.
    nu::Vec2 center{0.0f, 1.0f};
    float wallZ = -19.0f;
    nu::Vec2 pathMin{-1.9f, -27.6f}; ///< Path behind the gate (x, z).
    nu::Vec2 pathMax{1.9f, -19.0f};

    /// Inside the island at least `margin` from the edge, or on the path when `includePath`.
    [[nodiscard]] bool walkable(nu::Vec2 p, float margin, bool includePath) const;
    /// `p` if walkable, otherwise the nearest walkable point toward the island centre.
    [[nodiscard]] nu::Vec3 clampInside(const nu::Vec3& p, float margin) const;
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
struct ArenaMeshes {
    nu::GpuMesh island;
    nu::GpuMesh outskirts;
    nu::GpuMesh paving;
    nu::GpuMesh puddles;
    nu::GpuMesh shoreStone;
    nu::GpuMesh shoreWood;
    nu::GpuMesh distant;
    nu::GpuMesh gate;

    void destroy(nu::MeshFactory& factory) {
        for (nu::GpuMesh* m : {&island, &outskirts, &paving, &puddles, &shoreStone, &shoreWood, &distant, &gate}) {
            if (m->indexCount > 0) {
                factory.destroy(*m);
            }
            *m = {};
        }
    }
};

/// Builds the arena, its static colliders, and its meshes (written to `meshesOut`).
/// `spawnXZ` (world units) gets a flat, unbroken landing slab so the wake-up reads on stone.
[[nodiscard]] ArenaGreybox buildArenaOneGreybox(nu::MeshFactory& meshes, nu::PhysicsWorld& physics,
                                                ArenaMeshes& meshesOut, const SceneryMeshes& scenery,
                                                nu::Vec2 spawnXZ);

} // namespace nine
