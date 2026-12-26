#pragma once

#include "env_art.hpp"
#include "level_ground.hpp"
#include "map_data.hpp"

#include "nu/physics/physics_world.hpp"
#include "nu/render/renderer.hpp"

#include <array>
#include <vector>

namespace nine {

inline constexpr float kGateSetback = 0.35f;      ///< The gate's plane (and the wall's middle) behind the wall line.
/// How far the doors go down (metres): their crown ends up half a metre below the paving. The slot
/// they go into (buildGateSlot) is deeper.
inline constexpr float kGateTravel = 7.25f;

/// What the boss encounter needs to bring the two Wardens out. Heights are the ground's (y = 0).
struct WardenDen {
    nu::Vec3 mouth{};
    nu::Vec3 facing{};
    float yaw = 0.0f;                   ///< Radians about +Y: a model facing +Z looks out of the mouth.
    std::array<nu::Vec3, 2> outside{};  ///< Where the two of them start the hunt after the scene; the mirrored one is second.
    std::vector<nu::DrawItem> link;     ///< One link of the chains across the mouth (den_chains.hpp), along x.

    /// From the den's own space (den_chains.hpp: x across the mouth, z out of it) into the world.
    [[nodiscard]] nu::Mat4 frame() const { return glm::rotate(glm::translate(nu::Mat4{1.0f}, mouth), yaw, nu::Vec3{0.0f, 1.0f, 0.0f}); }
};

/// Procedural Arena I — The Grey Threshold: the ground's edge and the land around it, wall + gate, path, shore.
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
    std::vector<nu::Vec4> openings;      ///< What the wall leaves open, the gate first: x0, x1, y0, y1 (world). A little more than the holes: the stone round them hides the rest.
    nu::Vec3 gateCenter{};
    nu::Vec3 gateHalfExtents{};
    WardenDen den;
};

/// Builds the parts of the arena the map does not change (edge, wall, gate, path, shore,
/// outskirts), their colliders, and their meshes (added to `pool`, which must outlive the draws).
/// The ground itself, paving and terrain pieces are built by buildArenaGround (arena_terrain.hpp).
[[nodiscard]] ArenaGreybox buildArenaOneGreybox(nu::MeshFactory& meshes, nu::PhysicsWorld& physics, MeshPool& pool,
                                                const EnvArt& art, const ArenaMap& map);

} // namespace nine
