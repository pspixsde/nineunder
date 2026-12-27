#pragma once

// The ground a level is made of: rooms, the paths between them and the bridges over what lies
// between (GroundShape in map_data.hpp), turned into one grid of heights and distances. It says
// where he can walk, how high the floor is, and how the land beside it stands. No GPU / window
// code: shared with nu_tests.

#include "map_data.hpp"

#include "nu/math/math.hpp"

#include <filesystem>
#include <memory>
#include <span>
#include <vector>

namespace nine {

// ---- Fixed parts of Arena I --------------------------------------------------------------------

/// Arena I's wall and causeway in v1 units (before kArenaScaleV2).
inline constexpr float kIslandWallZ = -25.0f;
inline constexpr float kIslandPathLength = 48.0f; ///< Behind the gate, to the steps under the ink fall. The vale scene ends about a third of the way out.
inline constexpr float kInkFallSetback = 3.4f;    ///< The curtain lands this far past the path's end.

// The Wardens' den (LORE.md): a guard post cut into a bluff on the eastern edge of the last court. It
// stands outside the walkable ground: the edge runs straight across its mouth. World units (metres).
inline constexpr nu::Vec2 kDenMouth{46.0f, -3.5f};          ///< Middle of the mouth, on the ground's edge (x, z).
inline constexpr nu::Vec2 kDenFacing{-0.9763f, 0.2164f};    ///< The way out of it, toward the open yard.
inline constexpr float kDenScale = 1.16f; ///< Clear the axe and lantern as the twins spread out.
inline constexpr float kDenFrontHalf = 10.0f * kDenScale;   ///< Half the straight stretch of edge along its front.
inline constexpr float kDenDepth = 17.0f * kDenScale;       ///< How far the bluff runs back from the mouth.

/// `p` (world x, z) seen from the den: x across the mouth, y outward into the yard (negative: into the rock).
[[nodiscard]] nu::Vec2 toDen(nu::Vec2 p);
/// Where the bluff stands, grown by `margin`: nothing else is put there.
[[nodiscard]] bool inDen(nu::Vec2 p, float margin);

// ---- The ground --------------------------------------------------------------------------------

/// A stretch of the ground's edge, with the direction that leads off it (unit length).
struct GroundEdge {
    nu::Vec2 a{};
    nu::Vec2 b{};
    nu::Vec2 out{};
};

/// The level's ground on a half-metre grid (world units).
struct GroundField {
    static constexpr float kCell = 0.5f;
    nu::Vec2 origin{}; ///< Of node (0, 0); whole metres.
    int nx = 0;        ///< Nodes along x and z.
    int nz = 0;
    std::vector<float> height; ///< Of the floor; beyond the edge, of the floor nearest by.
    std::vector<float> walk;   ///< Metres to the edge of where he can walk, positive inside.
    std::vector<float> land;   ///< The same for the solid ground: a bridge is not part of it.
    std::vector<float> side;   ///< GroundShape::side.
    std::vector<float> paved;  ///< GroundShape::paved.
    std::vector<float> sink;   ///< Metres in from the rim of a hole (GroundKind::Sink), negative outside it. Empty without one.
    bool dry = false;          ///< No ink lies round it.
    float sinkInk = 0.0f;      ///< Height of the ink at its bottom.
    std::vector<GroundEdge> walkEdge;
    std::vector<GroundEdge> landEdge;

    [[nodiscard]] float sample(const std::vector<float>& grid, nu::Vec2 p) const;
    /// As sample, but it goes on falling beyond the grid.
    [[nodiscard]] float distance(const std::vector<float>& grid, nu::Vec2 p) const;
};

/// `arenaOne`: cut flat along the wall and across the den's mouth.
[[nodiscard]] std::shared_ptr<const GroundField> buildGroundField(std::span<const GroundShape> shapes, bool arenaOne);

/// Ground that was made with its level's walls (arena_ii.ground, by assets/source/env/comb_shell.py): heights, and where one can
/// walk. Null if the file is missing or damaged.
[[nodiscard]] std::shared_ptr<const GroundField> loadGroundField(const std::filesystem::path& path);

/// What Arena I stands on when its map names no ground: the court before the gate.
[[nodiscard]] std::vector<GroundShape> defaultGround();

/// Part of the ground that is closed for now (a bridge that is still up).
struct GroundBar {
    nu::Vec2 center{};
    nu::Vec2 half{}; ///< x across, y along
    float yaw = 0.0f; ///< Radians, as terrain pieces.
    bool shut = true;

    [[nodiscard]] bool covers(nu::Vec2 p, float margin) const;
};

/// A chain that hangs over the land from one point to another: nothing beside the ground may rise up to it.
struct HangingChain {
    nu::Vec3 from{};
    nu::Vec3 to{};
    float sag = 0.0f; ///< Metres below the straight line.
};
inline constexpr float kChainHeadroom = 1.7f; ///< Between the land and the middle of a chain, by its anchor,
inline constexpr float kChainRoomOut = 3.8f;  ///< and further out, so that it can be seen to fall.

/// Where he can walk (x, z), plus the narrow path behind the gate. `unit` metres to one of its units:
/// the arena's scenery is authored in v1 units.
struct IslandShape {
    std::shared_ptr<const GroundField> field;
    float unit = 1.0f;
    std::vector<GroundBar> bars; ///< World units, whatever `unit` is.
    std::vector<HangingChain> chains; ///< World units too.
    float wallZ = kIslandWallZ;
    nu::Vec2 pathMin{-1.9f, kIslandWallZ - kIslandPathLength}; ///< Path behind the gate (x, z).
    nu::Vec2 pathMax{1.9f, kIslandWallZ};
    float fallZ = kIslandWallZ - kIslandPathLength - kInkFallSetback; ///< Where the ink fall meets Inkin.

    /// Inside at least `margin` from the edge, or on the path when `includePath`.
    [[nodiscard]] bool walkable(nu::Vec2 p, float margin, bool includePath) const;
    /// `p` if walkable, otherwise about the nearest walkable point.
    [[nodiscard]] nu::Vec3 clampInside(const nu::Vec3& p, float margin) const;
    /// Distance to the edge of the walkable ground / of the solid ground, positive inside.
    [[nodiscard]] float edgeDistance(nu::Vec2 p) const;
    [[nodiscard]] float landDistance(nu::Vec2 p) const;
    /// The way off the solid ground at `p` (unit length).
    [[nodiscard]] nu::Vec2 outward(nu::Vec2 p) const;
    [[nodiscard]] float height(nu::Vec2 p) const;
    [[nodiscard]] float side(nu::Vec2 p) const;
    [[nodiscard]] float paved(nu::Vec2 p) const;
    /// How far `p` lies in from the rim of a hole, negative outside.
    [[nodiscard]] float sink(nu::Vec2 p) const;
    /// How high the land may stand at `p` under what hangs there.
    [[nodiscard]] float headroom(nu::Vec2 p) const;
    /// 0 inland .. 1 on ground that lies low beside Inkin.
    [[nodiscard]] float shore(nu::Vec2 p) const;
    /// Corners of the walkable ground's bounding box (x, z).
    void bounds(nu::Vec2& outMin, nu::Vec2& outMax) const;
    /// The solid ground's edge, in its units.
    [[nodiscard]] std::vector<GroundEdge> landEdges() const;
    [[nodiscard]] std::vector<GroundEdge> walkEdges() const;
    /// The same shape in units `s` times as long as now (1 / kArenaScaleV2: v1 units).
    [[nodiscard]] IslandShape scaled(float s) const;
};

} // namespace nine
