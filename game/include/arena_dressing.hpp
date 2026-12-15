#pragma once

#include "nu/render/mesh.hpp"
#include "nu/render/renderer.hpp"

#include <functional>
#include <vector>

namespace nine {

struct IslandShape;

/// Mesh builder for merged procedural scenery (one draw for many slabs / rocks).
struct MeshBuilder {
    std::vector<nu::Vertex> verts;
    std::vector<uint32_t> indices;

    /// Unit cube (centred, size 1) transformed by `m`, flat-shaded, vertex-coloured.
    void box(const nu::Mat4& m, const nu::Vec3& color);
    /// Quad a-b-c-d (counter-clockwise seen from the front), one normal.
    void quad(const nu::Vec3& a, const nu::Vec3& b, const nu::Vec3& c, const nu::Vec3& d, const nu::Vec3& color);
    [[nodiscard]] bool empty() const { return indices.empty(); }
};

/// Fluted column shaft (Doric style): radius 0.5 at the ridges, height 1, centred like
/// MeshFactory::createCylinder, so it drops in for the plain cylinder.
[[nodiscard]] nu::GpuMesh createFlutedColumn(nu::MeshFactory& factory, int flutes = 20);

/// Water level of Inkin and the ink inlets (world y, before the arena scale).
inline constexpr float kInkWaterLevel = -0.35f;

/// Ground beyond the walkable island, out to the fog: rough rising land on the east, west and
/// north; a stony bank sinking under Inkin on the south. Hides that the arena is an island.
void buildOutskirts(MeshBuilder& out, const IslandShape& island);

/// The flat slab the spawn stands on (v1 units): half size in x / z and top height. The slab
/// has a collider of this size, so the capsule rests on its top.
inline constexpr nu::Vec2 kSpawnLandingHalf{1.3f, 1.1f};
inline constexpr float kSpawnLandingTop = 0.03f;

/// The ground the dressing lies on (v1 units, like the builders).
struct GroundQuery {
    std::function<float(nu::Vec2)> height;          ///< Ground height at a point.
    std::function<bool(nu::Vec2, float)> keepClear; ///< Nothing may lie here (within a margin): under a terrain piece, on a basin rim.
};

/// Broken flagstone paving over the walkable ground, with mud gaps (the reference's courtyard).
/// `landing` (v1 units) gets one large flat slab with no gaps around it: the spawn (skipped
/// when `withLanding` is false).
void buildPaving(MeshBuilder& out, const IslandShape& island, nu::Vec2 landing, bool withLanding,
                 const GroundQuery& ground);

/// Shallow puddles of rain-dark water lying in the paving gaps.
void buildPuddles(MeshBuilder& out, const IslandShape& island, const GroundQuery& ground);

/// Shore dressing: steps into Inkin at the spawn, a collapsed slab pier, mooring posts.
void buildShore(MeshBuilder& stone, MeshBuilder& wood, const IslandShape& island);

/// Ruin silhouettes standing in the outskirts mist (column groups, arches, the wall's run).
void buildDistantRuins(MeshBuilder& out, const IslandShape& island);

/// The arena gate leaf (centred at the origin, size 2 * halfExtents): a heavy double door of
/// vertical planks with iron straps and studs, as in the Arena I reference.
void buildGate(MeshBuilder& out, const nu::Vec3& halfExtents);

} // namespace nine
