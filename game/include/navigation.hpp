#pragma once

// Enemy navigation on the baked NavGrid (terrain.hpp): A* paths, straight-line walk checks and
// path smoothing (PLAYTEST #5b), plus the spit arc an Imp uses to decide whether it has a shot.
// No GPU / window code: shared with nu_tests.

#include "terrain.hpp"

#include "nu/math/math.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace nine {

/// True if an enemy can step from cell (ax, az) to its neighbour (bx, bz): both walkable, the
/// height change small enough, and for a diagonal step both side cells too (no corner cutting).
[[nodiscard]] bool navCanStep(const NavGrid& grid, int ax, int az, int bx, int bz);

/// True if an enemy can walk the straight line from `a` to `b` (x, z) without leaving walkable
/// cells or climbing a wall. Sampled every half cell.
[[nodiscard]] bool walkableLine(const NavGrid& grid, nu::Vec2 a, nu::Vec2 b);

/// The walkable cell centre closest to `p` within `maxRadius` (`p` itself if it is walkable).
[[nodiscard]] std::optional<nu::Vec2> nearestWalkable(const NavGrid& grid, nu::Vec2 p, float maxRadius);

/// Drops waypoints that a straight walk from the previous kept point already covers. `leaps`, if given, says for
/// each point whether it is jumped down to; it is kept in step with them.
void smoothPath(const NavGrid& grid, nu::Vec2 start, std::vector<nu::Vec2>& points, std::vector<uint8_t>* leaps = nullptr);

/// The first cell from (x, z) in direction (dx, dz) that an enemy can jump down to: past the edge right in front of it
/// and the foot of the wall, at most `maxDrop` lower, nothing in the way. 0: none, else cells away.
[[nodiscard]] int navDrop(const NavGrid& grid, int x, int z, int dx, int dz, float maxDrop);

struct NavPath {
    std::vector<nu::Vec2> points; ///< Waypoints after the start, ending at (or nearest to) the goal.
    std::vector<uint8_t> leaps;   ///< Per point: 1 where it is jumped down to from the one before.
    bool reached = false;         ///< False: the goal can't be walked to; the path ends where it got closest.
};

/// A* over the grid. Keeps its scratch buffers between calls (one per GameApp / test).
class NavPathfinder {
public:
    /// Path from `from` to `to`. If `to` can't be reached the path leads to the closest cell the
    /// search found (by straight distance). Empty with `reached == false` if `from` is nowhere
    /// near a walkable cell. `maxExpanded` caps the work. `maxDrop`: metres it may jump down off a ledge.
    [[nodiscard]] NavPath find(const NavGrid& grid, nu::Vec2 from, nu::Vec2 to, float maxDrop = 0.0f, int maxExpanded = 12000);

private:
    std::vector<float> cost_;
    std::vector<int32_t> parent_;
    std::vector<uint32_t> stamp_;  ///< Cell touched in search number `search_`.
    std::vector<uint8_t> closed_;
    uint32_t search_ = 0;
};

// ---- Spit arc ------------------------------------------------------------------------------------

/// A lobbed shot: `start + velocity * t - (0, gravity * t² / 2, 0)` for t in [0, time].
struct ShotArc {
    nu::Vec3 start{};
    nu::Vec3 velocity{};
    float gravity = 0.0f;
    float time = 0.0f; ///< Flight time to the target.

    [[nodiscard]] nu::Vec3 at(float t) const;
};

/// The arc an Imp's spit flies from `start` to `target` (speed and gravity from its archetype):
/// flight time from the horizontal distance at 0.9 × `speed`, clamped to 0.25–1.25 s.
[[nodiscard]] ShotArc launchArc(const nu::Vec3& start, const nu::Vec3& target, float speed, float gravity);

/// The jump off a ledge from `from` down to `to`: it leaves the ground at `hop` m/s upwards.
[[nodiscard]] ShotArc leapArc(const nu::Vec3& from, const nu::Vec3& to, float hop, float gravity);

/// Walks the arc in `segments` straight pieces up to `endFraction` of its flight time and asks
/// `blocked(a, b)` for each. True as soon as one piece is blocked.
[[nodiscard]] bool arcBlocked(const ShotArc& arc, int segments, float endFraction,
                              const std::function<bool(const nu::Vec3&, const nu::Vec3&)>& blocked);

} // namespace nine
