#include "map_data.hpp"
#include "navigation.hpp"
#include "terrain.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <functional>

namespace {

nine::MapObject piece(nine::MapObjectKind kind, nu::Vec3 pos, nu::Vec3 size, float yawDeg = 0.0f) {
    nine::MapObject o{};
    o.kind = kind;
    o.position = pos;
    o.size = size;
    o.yaw = yawDeg;
    return o;
}

/// Terrace x 4..12, z -4..4, top 2 m, with a ramp against its south side (x 6..8, z 4..10)
/// rising toward -z; optionally a prop at (-6, 0).
nine::NavGrid terraceGrid(bool withRamp, nine::Terrain& t) {
    nine::ArenaMap map;
    map.objects = {piece(nine::MapObjectKind::Terrace, {8.0f, 0.0f, 0.0f}, {8.0f, 2.0f, 8.0f})};
    if (withRamp) {
        map.objects.push_back(piece(nine::MapObjectKind::Ramp, {7.0f, 0.0f, 7.0f}, {2.0f, 2.0f, 6.0f}, 180.0f));
    }
    t.build(map);
    return nine::bakeNavGrid(t, {}, {-15.0f, -15.0f}, {15.0f, 15.0f}, [](nu::Vec2) { return true; });
}

/// Every leg of the path (from `start`) is a walkable straight line.
bool pathWalkable(const nine::NavGrid& g, nu::Vec2 start, const std::vector<nu::Vec2>& points) {
    nu::Vec2 from = start;
    for (const nu::Vec2& p : points) {
        if (!nine::walkableLine(g, from, p)) {
            return false;
        }
        from = p;
    }
    return true;
}

} // namespace

TEST_CASE("walkableLine: open ground passes, a terrace wall does not") {
    nine::Terrain t;
    const nine::NavGrid g = terraceGrid(false, t);
    CHECK(nine::walkableLine(g, {-10.0f, 0.0f}, {0.0f, 10.0f}));
    CHECK_FALSE(nine::walkableLine(g, {0.0f, 0.0f}, {8.0f, 0.0f}));   // into the wall
    CHECK_FALSE(nine::walkableLine(g, {0.0f, -10.0f}, {0.0f, 20.0f})); // leaves the grid
}

TEST_CASE("path finding: around a terrace and up its ramp") {
    nine::Terrain t;
    const nine::NavGrid g = terraceGrid(true, t);
    nine::NavPathfinder finder;

    // West of the terrace to east of it: around, never through.
    const nu::Vec2 west{-2.0f, 0.0f};
    const nu::Vec2 east{14.0f, 0.0f};
    nine::NavPath around = finder.find(g, west, east);
    REQUIRE(around.reached);
    REQUIRE_FALSE(around.points.empty());
    CHECK(around.points.back() == east);
    CHECK(pathWalkable(g, west, around.points));
    CHECK(around.points.size() >= 2); // a straight line would cross the terrace

    // From the ground onto the top: by the ramp.
    const nu::Vec2 ground{-2.0f, 12.0f};
    const nu::Vec2 top{9.0f, -2.0f};
    nine::NavPath up = finder.find(g, ground, top);
    REQUIRE(up.reached);
    CHECK(pathWalkable(g, ground, up.points));
    bool usedRamp = false;
    nu::Vec2 from = ground;
    for (const nu::Vec2& p : up.points) {
        for (int i = 0; i <= 10; ++i) {
            const nu::Vec2 q = from + (p - from) * (static_cast<float>(i) / 10.0f);
            usedRamp = usedRamp || (q.x > 5.8f && q.x < 8.2f && q.y > 4.2f && q.y < 9.8f);
        }
        from = p;
    }
    CHECK(usedRamp);
    CHECK(t.surfaceHeight(up.points.back()) == doctest::Approx(2.0f));
}

TEST_CASE("path finding: an unreachable goal ends as close as it gets") {
    nine::Terrain t;
    const nine::NavGrid g = terraceGrid(false, t);
    nine::NavPathfinder finder;
    const nu::Vec2 ground{-2.0f, 0.0f};
    const nu::Vec2 top{8.0f, 0.0f};
    const nine::NavPath p = finder.find(g, ground, top);
    CHECK_FALSE(p.reached);
    REQUIRE_FALSE(p.points.empty());
    CHECK(pathWalkable(g, ground, p.points));
    // It stops at the foot of the west wall, not somewhere far away.
    CHECK(glm::length(p.points.back() - top) < 5.0f);
    CHECK(t.surfaceHeight(p.points.back()) == doctest::Approx(0.0f));

    // The same finder works again after a failed search (scratch buffers reset).
    const nine::NavPath again = finder.find(g, ground, {-10.0f, -10.0f});
    CHECK(again.reached);
}

TEST_CASE("nearestWalkable finds the closest open cell") {
    nine::Terrain t;
    const nine::NavGrid g = terraceGrid(false, t);
    CHECK(*nine::nearestWalkable(g, {0.0f, 0.0f}, 1.0f) == nu::Vec2{0.0f, 0.0f});
    const auto near = nine::nearestWalkable(g, {3.8f, 0.0f}, 2.0f); // at the foot of the wall
    REQUIRE(near.has_value());
    CHECK(g.isWalkable(*near));
    CHECK(glm::length(*near - nu::Vec2{3.8f, 0.0f}) < 1.0f);
}

TEST_CASE("spit arc: hits its target and is blocked by a wall in between") {
    const nu::Vec3 start{0.0f, 1.25f, 0.0f};
    const nu::Vec3 target{0.0f, 1.3f, 10.0f};
    const nine::ShotArc arc = nine::launchArc(start, target, 24.0f, 16.0f);
    CHECK(arc.time == doctest::Approx(10.0f / (24.0f * 0.9f)));
    const nu::Vec3 end = arc.at(arc.time);
    CHECK(end.x == doctest::Approx(target.x));
    CHECK(end.y == doctest::Approx(target.y).epsilon(1.0e-4));
    CHECK(end.z == doctest::Approx(target.z));

    // A wall across z = 5 from the ground up to `top`: a segment crossing it below the top is blocked.
    const auto wall = [](float top) {
        return [top](const nu::Vec3& a, const nu::Vec3& b) {
            if ((a.z - 5.0f) * (b.z - 5.0f) > 0.0f) {
                return false;
            }
            const float s = (5.0f - a.z) / (b.z - a.z);
            return a.y + (b.y - a.y) * s < top;
        };
    };
    CHECK(nine::arcBlocked(arc, 6, 0.95f, wall(4.0f)));  // a column taller than the arc
    CHECK_FALSE(nine::arcBlocked(arc, 6, 0.95f, wall(0.8f))); // a low ruin it lobs over
}

TEST_CASE("jumping down: straight off a ledge, but up only by the ramp") {
    nine::Terrain t;
    const nine::NavGrid g = terraceGrid(true, t);
    nine::NavPathfinder finder;
    const nu::Vec2 top{5.0f, -2.0f};
    const nu::Vec2 ground{0.0f, -2.0f};

    const nine::NavPath walked = finder.find(g, top, ground);
    REQUIRE(walked.reached);
    CHECK(pathWalkable(g, top, walked.points));
    CHECK(std::count(walked.leaps.begin(), walked.leaps.end(), 1) == 0);

    const nine::NavPath down = finder.find(g, top, ground, 6.0f);
    REQUIRE(down.reached);
    REQUIRE(down.leaps.size() == down.points.size());
    CHECK(std::count(down.leaps.begin(), down.leaps.end(), 1) == 1);
    nu::Vec2 from = top;
    for (size_t i = 0; i < down.points.size(); ++i) {
        if (down.leaps[i] != 0) { // off the edge, down onto open ground close to it
            CHECK(t.surfaceHeight(from) == doctest::Approx(2.0f));
            CHECK(t.surfaceHeight(down.points[i]) == doctest::Approx(0.0f));
            CHECK(g.isWalkable(down.points[i]));
            CHECK(glm::length(down.points[i] - from) < 2.4f);
        } else {
            CHECK(nine::walkableLine(g, from, down.points[i]));
        }
        from = down.points[i];
    }

    const nine::NavPath up = finder.find(g, ground, top, 6.0f);
    REQUIRE(up.reached);
    CHECK(pathWalkable(g, ground, up.points));

    // Too high for it: down the ramp until its side is low enough.
    const nine::NavPath high = finder.find(g, top, ground, 1.5f);
    REQUIRE(high.reached);
    from = top;
    for (size_t i = 0; i < high.points.size(); ++i) {
        if (high.leaps[i] != 0) {
            CHECK(t.surfaceHeight(from) - t.surfaceHeight(high.points[i]) <= 1.6f);
        }
        from = high.points[i];
    }
}

TEST_CASE("jumping down: not over a fence, onto a prop or out of the arena") {
    nine::ArenaMap map;
    map.objects = {piece(nine::MapObjectKind::Terrace, {8.0f, 0.0f, 0.0f}, {8.0f, 2.0f, 8.0f})};
    nine::Terrain t;
    t.build(map);
    const auto anyDrop = [&](const std::vector<nine::NavObstacle>& props, const std::function<bool(nu::Vec2)>& inArena) {
        const nine::NavGrid g = nine::bakeNavGrid(t, props, {-15.0f, -15.0f}, {15.0f, 15.0f}, inArena);
        for (int z = 0; z < g.depth; ++z) {
            for (int x = 0; x < g.width; ++x) {
                const nu::Vec2 c = g.cellCenter(x, z);
                if (g.walkableCell(x, z) && std::abs(c.y) < 2.0f && c.x > 4.0f && c.x < 8.0f && nine::navDrop(g, x, z, -1, 0, 6.0f) != 0) {
                    return true;
                }
            }
        }
        return false;
    };
    const auto everywhere = [](nu::Vec2) { return true; };
    CHECK(anyDrop({}, everywhere));
    nine::NavObstacle fence;
    fence.center = {4.2f, 0.0f};
    fence.halfExtents = {0.1f, 4.0f};
    fence.bottom = 2.0f;
    fence.top = 3.0f;
    CHECK_FALSE(anyDrop({fence}, everywhere));
    nine::NavObstacle rubble; // where it would land
    rubble.center = {2.5f, 0.0f};
    rubble.halfExtents = {1.5f, 4.0f};
    rubble.top = 1.0f;
    CHECK_FALSE(anyDrop({rubble}, everywhere));
    CHECK_FALSE(anyDrop({}, [](nu::Vec2 p) { return p.x > 3.5f; }));
}

TEST_CASE("the jump lands where it was aimed at") {
    const nu::Vec3 from{1.0f, 3.0f, 2.0f};
    const nu::Vec3 to{3.0f, 0.5f, 2.5f};
    const nine::ShotArc arc = nine::leapArc(from, to, 2.2f, 18.0f);
    CHECK(glm::length(arc.at(arc.time) - to) < 1.0e-4f);
    CHECK(arc.at(0.1f).y > from.y); // it hops off the edge before it falls
    CHECK(arc.time > 0.5f);
    CHECK(arc.time < 0.8f);
}
