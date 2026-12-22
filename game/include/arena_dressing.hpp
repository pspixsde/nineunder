#pragma once

#include "env_art.hpp"

#include "nu/render/mesh.hpp"
#include "nu/render/renderer.hpp"

#include <functional>
#include <vector>

namespace nine {

struct IslandShape;

/// Water level of Inkin and the ink inlets (world y, before the arena scale).
inline constexpr float kInkWaterLevel = -0.35f;

// Builders below work in v1 units (SceneBuilder / MeshBuilder with unit = kArenaScaleV2).

/// Ground beyond the walkable island, out to the fog: rough rising land on the east, west and
/// north; a stony bank sinking under Inkin on the south. Hides that the arena is an island.
void buildOutskirts(MeshBuilder& out, const IslandShape& island);

/// Boulders and split rock along the island's edge and out over the near outskirts.
void buildEdgeRocks(SceneBuilder& out, const EnvArt& art, const IslandShape& island);

/// The flat slab the spawn stands on (v1 units): half size in x / z and top height. The slab
/// has a collider of this size, so the capsule rests on its top.
inline constexpr nu::Vec2 kSpawnLandingHalf{1.3f, 1.1f};
inline constexpr float kSpawnLandingTop = 0.03f;

/// The ground the dressing lies on (v1 units, like the builders).
struct GroundQuery {
    std::function<float(nu::Vec2)> height;          ///< Ground height at a point.
    std::function<bool(nu::Vec2, float)> keepClear; ///< Nothing may lie here (within a margin): under a terrain piece, on a basin rim.
};

/// How waterlogged the open ground is at `p` (v1 units): 0 dry .. 1 standing puddle.
[[nodiscard]] float groundWetness(nu::Vec2 p, const IslandShape& island);

/// Broken flagstone paving over the walkable ground, with mud gaps (the reference's courtyard).
/// `landing` (v1 units) gets one large flat slab with no gaps around it: the spawn (skipped
/// when `withLanding` is false).
void buildPaving(SceneBuilder& out, const IslandShape& island, nu::Vec2 landing, bool withLanding,
                 const GroundQuery& ground);

/// Pebbles, chips of stone and dead grass over the open ground (all too small to need colliders).
void buildLitter(SceneBuilder& out, const EnvArt& art, const IslandShape& island, nu::Vec2 landing,
                 const GroundQuery& ground);

/// Ink seeping in from the shore in thin branching veins.
void buildVeins(MeshBuilder& out, const IslandShape& island, const GroundQuery& ground);

/// Shore dressing: steps into Inkin at the spawn, a collapsed slab pier, mooring posts.
void buildShore(SceneBuilder& out, const EnvArt& art, const IslandShape& island);

/// Ruins standing in the outskirts mist (column groups, fallen arches).
void buildDistantRuins(SceneBuilder& out, const EnvArt& art, const IslandShape& island);

/// The causeway behind the gate: paving, broken kerbs, its masonry sides and the rocks that carry
/// it. The rocks the ink pours over are part of it.
void buildExitPath(SceneBuilder& out, const EnvArt& art, const IslandShape& island);

/// The curtain of falling ink the causeway ends at (kMapInkFall).
void buildInkFall(MeshBuilder& out, const IslandShape& island);

} // namespace nine
