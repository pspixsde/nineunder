#pragma once

// Arena terrain from the map's terrain pieces (PLAYTEST #2): raised terraces, ramps, stairs
// and sunken basins, placed in the map editor. One height function serves everything that
// stands on the ground (enemies, props, pools, the editor), the physics colliders and the
// navigation grid are built from the same pieces, so what you see is what you walk on.
// No GPU / window code: shared with nu_tests.

#include "level_ground.hpp"
#include "map_data.hpp"

#include "nu/math/math.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace nine {

/// Width of a basin's rim, where the ground drops down to the basin floor.
inline constexpr float kBasinRimBand = 0.4f;
/// Stairs aim for risers about this tall (Scoriath's stride: real stone steps are ~0.18 m,
/// but these are monumental and broken).
inline constexpr float kStairRiser = 0.32f;
/// Thickness of the sloped collider under a ramp or a flight of stairs.
inline constexpr float kRampColliderThickness = 0.8f;

/// A world-space collision box (rotation includes yaw and, for ramps, pitch).
struct TerrainBox {
    nu::Vec3 center{};
    nu::Vec3 halfExtents{};
    nu::Quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
};

/// One terrain piece in world space. Local frame: +X across (`size.x`), +Z along (`size.z`);
/// ramps and stairs rise toward local +Z; basins are cut down from the ground they lie in.
struct TerrainPiece {
    MapObjectKind kind = MapObjectKind::Terrace;
    nu::Vec2 center{};  ///< (x, z)
    float base = 0.0f;  ///< Height the piece stands on.
    nu::Vec3 size{6.0f, 1.8f, 6.0f}; ///< Width, height (rise / depth), length.
    float yaw = 0.0f;   ///< Radians about +Y (same sense as props).
    int variant = 0;

    [[nodiscard]] nu::Vec2 toLocal(nu::Vec2 world) const;
    [[nodiscard]] nu::Vec2 toWorld(nu::Vec2 local) const;
    /// Inside the footprint, grown by `margin` on every side.
    [[nodiscard]] bool contains(nu::Vec2 world, float margin = 0.0f) const;
    /// Height of the walkable top at `world` (only meaningful inside the footprint).
    [[nodiscard]] float topAt(nu::Vec2 world) const;
    /// Height of the top at the low and the high end (ramps / stairs; equal for terraces).
    [[nodiscard]] float lowTop() const;
    [[nodiscard]] float highTop() const;
    /// Stairs: number of steps and the riser height.
    [[nodiscard]] int stepCount() const;
    [[nodiscard]] float riser() const;
    /// The solid box for physics (none for basins).
    [[nodiscard]] std::optional<TerrainBox> collider() const;
};

[[nodiscard]] TerrainPiece terrainPieceFrom(const MapObject& obj);

class Terrain {
public:
    /// Collects the terrain pieces of `map` (everything else in the map is ignored). They stand on
    /// `ground`; without it, on a flat floor at y = 0.
    void build(const ArenaMap& map, std::shared_ptr<const GroundField> ground = nullptr);

    /// The base ground: the level's floor, cut down where a basin lies.
    [[nodiscard]] float groundHeight(nu::Vec2 p) const;
    /// What stands under `p`: the ground or the top of a terrace / ramp / stairs, whichever is
    /// higher (pieces are solid, so the terrain is a height field).
    [[nodiscard]] float surfaceHeight(nu::Vec2 p) const;
    [[nodiscard]] float surfaceHeight(const nu::Vec3& p) const { return surfaceHeight(nu::Vec2{p.x, p.z}); }
    /// True within `margin` of a basin's rim (where paving and puddles would hang in the air).
    [[nodiscard]] bool nearBasinRim(nu::Vec2 p, float margin) const;
    /// True if a terrace / ramp / stairs footprint covers `p` (grown by `margin`).
    [[nodiscard]] bool underPiece(nu::Vec2 p, float margin = 0.0f) const;

    /// First point where `origin + dir * t` meets the surface (t up to `maxDistance`).
    [[nodiscard]] std::optional<nu::Vec3> raycast(const nu::Vec3& origin, const nu::Vec3& dir, float maxDistance) const;

    /// Collision boxes for terraces, ramps and stairs. Basins are cut into the ground mesh.
    void appendColliders(std::vector<TerrainBox>& out) const;

    [[nodiscard]] const std::vector<TerrainPiece>& pieces() const { return pieces_; }

private:
    std::vector<TerrainPiece> pieces_;
    std::shared_ptr<const GroundField> ground_;
};

// ---- Navigation grid ---------------------------------------------------------------------------
// Baked from the terrain and the props; used to keep enemies on surfaces they can walk to (here)
// and for line-of-sight / path finding (v0.10, PLAYTEST #5b).

inline constexpr float kNavCellSize = 0.5f;
/// Largest height change an enemy walks over between neighbouring cells (ramps and stairs
/// pass, terrace walls and basin rims do not).
inline constexpr float kNavMaxStep = 0.45f;
/// Enemies keep this far from walls rising above them and from props.
inline constexpr float kNavAgentRadius = 0.5f;

/// A prop's footprint for the bake (an oriented box) and the heights it spans.
struct NavObstacle {
    nu::Vec2 center{};
    nu::Vec2 halfExtents{}; ///< (x, z) before yaw
    float yaw = 0.0f;       ///< Radians, same sense as TerrainPiece::yaw.
    float bottom = 0.0f;
    float top = 0.0f;
};

struct NavGrid {
    nu::Vec2 origin{};       ///< (x, z) of cell (0, 0)'s corner.
    float cellSize = kNavCellSize;
    int width = 0;           ///< Cells along x.
    int depth = 0;           ///< Cells along z.
    std::vector<float> heights;     ///< Surface height at each cell centre.
    std::vector<uint8_t> walkable;  ///< 1 where an enemy may stand.
    std::vector<uint8_t> open;      ///< 1 where one could pass overhead: in the arena, clear of props.

    [[nodiscard]] bool valid() const { return width > 0 && depth > 0; }
    [[nodiscard]] bool cellOf(nu::Vec2 p, int& x, int& z) const;
    [[nodiscard]] nu::Vec2 cellCenter(int x, int z) const;
    [[nodiscard]] bool walkableCell(int x, int z) const;
    [[nodiscard]] bool openCell(int x, int z) const;
    [[nodiscard]] float cellHeight(int x, int z) const;
    /// Walkable cell under `p` (false outside the grid).
    [[nodiscard]] bool isWalkable(nu::Vec2 p) const;
    /// Both cells walkable, neighbours, and the height change small enough to walk.
    [[nodiscard]] bool passable(int ax, int az, int bx, int bz) const;
    [[nodiscard]] int walkableCount() const;
};

/// `inArena(p)`: is `p` inside the playable footprint (the island, kept clear of its edge).
[[nodiscard]] NavGrid bakeNavGrid(const Terrain& terrain, const std::vector<NavObstacle>& obstacles, nu::Vec2 boundsMin,
                                  nu::Vec2 boundsMax, const std::function<bool(nu::Vec2)>& inArena,
                                  float cellSize = kNavCellSize);

/// Bakes the cells between two corners (x, z) again, after an obstacle there has gone.
void updateNavGrid(NavGrid& grid, const Terrain& terrain, const std::vector<NavObstacle>& obstacles, nu::Vec2 lo,
                   nu::Vec2 hi, const std::function<bool(nu::Vec2)>& inArena);

} // namespace nine
