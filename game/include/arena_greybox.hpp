#pragma once

#include "env_art.hpp"
#include "map_data.hpp"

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
inline constexpr float kIslandPathLength = 26.0f; ///< Behind the gate, to the steps under the ink fall.
inline constexpr float kInkFallSetback = 3.4f;    ///< The curtain lands this far past the path's end.
inline constexpr float kGateSetback = 0.35f;      ///< The gate's plane (and the wall's middle) behind the wall line.
/// How far the doors go down (metres): their crown ends up half a metre below the paving. The slot
/// they go into (buildGateSlot) is deeper.
inline constexpr float kGateTravel = 7.25f;

/// Walkable footprint of Arena I in the XZ plane: an irregular island whose north edge is cut
/// flat by the wall, plus the narrow path behind the gate.
struct IslandShape {
    std::vector<nu::Vec2> outline; ///< (x, z) points of the island edge, closed loop.
    nu::Vec2 center{0.0f, 1.0f};
    float wallZ = kIslandWallZ;
    nu::Vec2 pathMin{-1.9f, kIslandWallZ - kIslandPathLength}; ///< Path behind the gate (x, z).
    nu::Vec2 pathMax{1.9f, kIslandWallZ};
    float fallZ = kIslandWallZ - kIslandPathLength - kInkFallSetback; ///< Where the ink fall meets Inkin.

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
    std::vector<nu::DrawItem> land;     ///< The outskirts and Inkin: all round the arena, the wall stands in them.
    std::vector<nu::DrawItem> beyond;   ///< What is really behind the wall: the causeway, its crags, the ink fall.
    std::vector<nu::PointLight> lights; ///< Static lights (gate, shore).
    std::vector<nu::PointLight> beyondLights; ///< Behind the wall (the ink fall).
    IslandShape island;
    std::vector<nu::DrawItem> gate;      ///< The doors; sunk by the encounter once the arena is cleared.
    std::vector<nu::DrawItem> gateRunes; ///< Ember sigils burnt into them.
    std::vector<nu::PointLight> valeLights; ///< Sun-Glint Vale's daylight falling in through the windows (vale.hpp).
    std::vector<nu::Vec3> windows;       ///< Centres of the lit windows (world).
    nu::Vec3 gateCenter{};
    nu::Vec3 gateHalfExtents{};
};

/// Builds the parts of the arena the map does not change (edge, wall, gate, path, shore,
/// outskirts), their colliders, and their meshes (added to `pool`, which must outlive the draws).
/// The island ground, paving and terrain pieces are built by buildArenaGround (arena_terrain.hpp).
[[nodiscard]] ArenaGreybox buildArenaOneGreybox(nu::MeshFactory& meshes, nu::PhysicsWorld& physics, MeshPool& pool,
                                                const EnvArt& art);

} // namespace nine
