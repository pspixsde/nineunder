#pragma once

// The parts of Arena I that follow the map's terrain (PLAYTEST #2): the island ground with its
// basins, the paving, litter and ink veins lying on it, and the terraces, ramps, stairs and
// basin walls. Rebuilt whenever the terrain changes (play start, map editor).

#include "arena_dressing.hpp"
#include "arena_greybox.hpp"
#include "terrain.hpp"

#include "nu/render/mesh.hpp"
#include "nu/render/renderer.hpp"

#include <span>
#include <vector>

namespace nine {

struct ArenaGround {
    std::vector<nu::DrawItem> draws;
    /// The island ground as a triangle mesh (world units) for the physics world.
    std::vector<nu::Vec3> collisionVertices;
    std::vector<uint32_t> collisionIndices;
    /// Terraces, ramps, stairs and the spawn's landing slab.
    std::vector<TerrainBox> colliders;
    /// What shots hit besides the ground (world units): the pieces' stonework, and loose stones.
    SceneBuilder pieces{1.0f};
    SceneBuilder litter{1.0f};
    /// Height of the landing slab's top above the ground (0 when there is no slab).
    float landingTop = 0.0f;
};

/// Ground grid spacing (world units); basin rims are about one cell wide.
inline constexpr float kGroundCellSize = 0.5f;

/// Builds the terrain-dependent arena; its meshes go into `pool`. `island` is in world units (ArenaGreybox::island);
/// `spawnXZ` (world) gets the flat landing slab when it stands on open ground.
/// `props`: the map's objects; no grass grows under them.
[[nodiscard]] ArenaGround buildArenaGround(nu::MeshFactory& factory, MeshPool& pool, const EnvArt& art,
                                           const IslandShape& island, const Terrain& terrain, nu::Vec2 spawnXZ,
                                           std::span<const MapObject> props);

} // namespace nine
