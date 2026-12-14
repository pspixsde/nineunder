#pragma once

// The parts of Arena I that follow the map's terrain (PLAYTEST #2): the island ground with its
// basins, the paving, puddles and ink veins lying on it, and the terraces, ramps, stairs and
// basin walls. Rebuilt whenever the terrain changes (play start, map editor).

#include "arena_dressing.hpp"
#include "arena_greybox.hpp"
#include "terrain.hpp"

#include "nu/render/mesh.hpp"
#include "nu/render/renderer.hpp"

#include <vector>

namespace nine {

/// GPU meshes of the terrain build (owned by the caller; draws point into it).
struct TerrainMeshes {
    nu::GpuMesh ground;
    nu::GpuMesh paving;
    nu::GpuMesh puddles;
    nu::GpuMesh veins;
    nu::GpuMesh pieces;

    void destroy(nu::MeshFactory& factory) {
        for (nu::GpuMesh* m : {&ground, &paving, &puddles, &veins, &pieces}) {
            if (m->indexCount > 0) {
                factory.destroy(*m);
            }
            *m = {};
        }
    }
};

struct ArenaGround {
    std::vector<nu::DrawItem> draws;
    /// The island ground as a triangle mesh (world units) for the physics world.
    std::vector<nu::Vec3> collisionVertices;
    std::vector<uint32_t> collisionIndices;
    /// Terraces, ramps, stairs and the spawn's landing slab.
    std::vector<TerrainBox> colliders;
    /// Height of the landing slab's top above the ground (0 when there is no slab).
    float landingTop = 0.0f;
};

/// Ground grid spacing (world units); basin rims are about one cell wide.
inline constexpr float kGroundCellSize = 0.5f;

/// Builds the terrain-dependent arena. `island` is in world units (ArenaGreybox::island);
/// `spawnXZ` (world) gets the flat landing slab when it stands on open ground.
[[nodiscard]] ArenaGround buildArenaGround(nu::MeshFactory& factory, TerrainMeshes& meshesOut, const IslandShape& island,
                                           const Terrain& terrain, nu::Vec2 spawnXZ);

/// Terrace / ramp / stairs / basin geometry for one piece, in world units (for the merged mesh
/// and for the map editor's live preview).
void buildTerrainPiece(MeshBuilder& out, const TerrainPiece& piece, const Terrain& terrain);

} // namespace nine
