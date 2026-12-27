#pragma once

#include "env_art.hpp"

#include "nu/render/mesh.hpp"
#include "nu/render/renderer.hpp"

#include <functional>
#include <span>
#include <vector>

namespace nine {

struct IslandShape;
struct MapObject;

/// Water level of Inkin and the ink inlets (world y, before the arena scale).
inline constexpr float kInkWaterLevel = -0.35f;

// Builders below work in v1 units (SceneBuilder / MeshBuilder with unit = kArenaScaleV2).

/// Level of the ink at `p`: Inkin's, or that of the hole `p` lies in (in the island's units).
[[nodiscard]] float inkLevel(nu::Vec2 p, const IslandShape& island);
/// Height of the land at `p`, beyond the ground's edge (v1 units).
[[nodiscard]] float outskirtsHeight(nu::Vec2 p, const IslandShape& island);

/// The land around the walkable ground, out to the fog: crags, banks and drops into Inkin
/// (GroundShape::side). Hides that the level is an island.
void buildOutskirts(SceneBuilder& out, const IslandShape& island, std::span<const MapObject> objects);

/// Boulders and split rock along the ground's edge and out over the near outskirts. `landing`: the spawn.
void buildEdgeRocks(SceneBuilder& out, const EnvArt& art, const IslandShape& island, nu::Vec2 landing, std::span<const MapObject> objects);

/// The flat slab the spawn stands on (v1 units): half size in x / z and top height. The slab
/// has a collider of this size, so the capsule rests on its top.
inline constexpr nu::Vec2 kSpawnLandingHalf{1.3f, 1.1f};
inline constexpr float kSpawnLandingTop = 0.03f;

/// The ground the dressing lies on (v1 units, like the builders).
struct GroundQuery {
    std::function<float(nu::Vec2)> height;          ///< Ground height at a point.
    std::function<bool(nu::Vec2, float)> keepClear; ///< Nothing may lie here (within a margin): under a terrain piece, on a basin rim.
    std::function<bool(nu::Vec2, float)> occupied;  ///< A prop or an ink pool stands here (within a margin).
};

/// How waterlogged the open ground is at `p` (v1 units): 0 dry .. 1 standing puddle.
[[nodiscard]] float groundWetness(nu::Vec2 p, const IslandShape& island);

/// Earth that has gathered where a flagstone is gone: a low mound that dead grass roots in (v1 units).
struct SoilPatch {
    nu::Vec2 at{};
    float radius = 0.4f;
    int seed = 0;
};

/// Where the grass grows on the open ground. The paving leaves these spots out and the litter fills them.
[[nodiscard]] std::vector<SoilPatch> soilPatches(const IslandShape& island, nu::Vec2 landing, const GroundQuery& ground);

/// One patch lying at height `y`: the mound, its crumbs, and `tufts` of grass rooted in it.
void buildSoilPatch(SceneBuilder& out, const EnvArt& art, const SoilPatch& patch, float y, int tufts, float wet);

/// Broken flagstone paving over the walkable ground, with mud gaps (the reference's courtyard).
/// `landing` (v1 units) gets one large flat slab with no gaps around it: the spawn (skipped
/// when `withLanding` is false).
void buildPaving(SceneBuilder& out, const IslandShape& island, nu::Vec2 landing, bool withLanding,
                 const GroundQuery& ground, std::span<const SoilPatch> soil);

/// Pebbles, chips of stone and the soil patches with their dead grass over the open ground (all too small to need colliders).
void buildLitter(SceneBuilder& out, const EnvArt& art, const IslandShape& island, nu::Vec2 landing,
                 const GroundQuery& ground, std::span<const SoilPatch> soil);

/// Ink seeping in from the shore in thin branching veins.
void buildVeins(MeshBuilder& out, const IslandShape& island, const GroundQuery& ground);

/// Shore dressing: steps into Inkin at the spawn, a collapsed slab pier, mooring posts.
void buildShore(SceneBuilder& out, const EnvArt& art, const IslandShape& island, nu::Vec2 landing);

/// Ruins standing in the outskirts mist (column groups, fallen arches).
void buildDistantRuins(SceneBuilder& out, const EnvArt& art, const IslandShape& island);

/// The slot in the threshold that the gate goes down into: worn sill stones, iron lips and guide
/// rails, and masonry down into the dark. Only to be seen: the floor's collider runs on over it.
void buildGateSlot(SceneBuilder& out, const IslandShape& island);

/// Piers beside the causeway (v1 units behind the wall line). Columns and an arch from the map
/// (assets/maps/arena_i.json) stand on them.
inline constexpr float kPathPiers[] = {8.0f, 15.5f, 23.0f, 30.5f, 37.5f, 43.0f};

/// The causeway behind the gate, from the arena's last masonry out to the ink fall: paving that
/// thins to bare earth, broken kerbs, piers, crags, ruins in the mist, and steps going down under
/// the ink. The cliff the ink pours over is part of it. Returns the crags (centre, radius) for
/// the camera to stay out of.
[[nodiscard]] std::vector<nu::Vec4> buildExitPath(SceneBuilder& out, const EnvArt& art, const IslandShape& island);

// The ink fall (kMapInkFall). Both meshes stand at z = 0 and are drawn at IslandShape::fallZ, so
// blended sprites sort against them. Vertex colour: see inkFallBody in
// shaders/mesh.slang.

/// The curtain, from the lip down to Inkin.
void buildInkFall(MeshBuilder& out);
/// Ink creeping back over the last of the causeway (it faces up).
void buildInkSeep(MeshBuilder& out, const IslandShape& island);
/// Inkin churning where the curtain lands: slow swells running outward (it faces up).
void buildInkChurn(MeshBuilder& out);

} // namespace nine
