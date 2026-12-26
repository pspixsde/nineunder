#include "breakables.hpp"
#include "props.hpp"
#include "surface.hpp"
#include "terrain.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <initializer_list>

using nine::MapObjectKind;

TEST_CASE("breakables: an urn cracks and leans on the first hit and breaks on the second") {
    const nine::BreakableTuning tuning;
    const int needed = nine::hitsToBreak(MapObjectKind::Urn, tuning);
    REQUIRE(needed == 2);
    nine::Breakable urn;
    CHECK(nine::propStage(urn, needed) == nine::PropStage::Whole);
    CHECK_FALSE(nine::strikeBreakable(urn, MapObjectKind::Urn, needed, 1, {1.0f, 0.0f, 0.0f}));
    CHECK(nine::propStage(urn, needed) == nine::PropStage::Hurt);
    for (int i = 0; i < 300; ++i) {
        nine::updateBreakable(urn, 1.0f / 60.0f);
        CHECK(std::isfinite(urn.lean.x));
    }
    CHECK_FALSE(urn.moving());
    CHECK(urn.lean.x > 0.15f); // away from the shot, and it stays crooked
    CHECK(std::abs(urn.lean.y) < 1.0e-4f);
    CHECK(nine::strikeBreakable(urn, MapObjectKind::Urn, needed, 1, {1.0f, 0.0f, 0.0f}));
    CHECK(nine::propStage(urn, needed) == nine::PropStage::Broken);
    CHECK_FALSE(nine::strikeBreakable(urn, MapObjectKind::Urn, needed, 1, {1.0f, 0.0f, 0.0f})); // only once
}

TEST_CASE("breakables: what he breaks pays a little, but not what holds an Imp or the bridge") {
    const nine::BreakableTuning tuning;
    CHECK(nine::breakableXp(MapObjectKind::Urn, 0, tuning) > 0);
    CHECK(nine::breakableXp(MapObjectKind::Cage, 0, tuning) > nine::breakableXp(MapObjectKind::Urn, 0, tuning));
    CHECK(nine::breakableXp(MapObjectKind::Husk, 0, tuning) > 0);
    CHECK(nine::breakableXp(MapObjectKind::Husk, nine::kHuskFull, tuning) == 0);
    CHECK(nine::breakableXp(MapObjectKind::Anchor, 0, tuning) == 0);
    CHECK(nine::breakableXp(MapObjectKind::Pillar, 0, tuning) == 0);
}

TEST_CASE("breakables: sturdier props take more hits, a strong hit counts for several") {
    const nine::BreakableTuning tuning;
    CHECK(nine::hitsToBreak(MapObjectKind::Cage, tuning) > nine::hitsToBreak(MapObjectKind::Tally, tuning));
    CHECK(nine::hitsToBreak(MapObjectKind::Pillar, tuning) == 0);
    CHECK(nine::hitsToBreak(MapObjectKind::Imp, tuning) == 0);
    nine::Breakable cage;
    const int needed = nine::hitsToBreak(MapObjectKind::Cage, tuning);
    CHECK_FALSE(nine::strikeBreakable(cage, MapObjectKind::Cage, needed, tuning.waveHits, {0.0f, 0.0f, 1.0f}));
    CHECK(nine::propStage(cage, needed) == nine::PropStage::Hurt);
    CHECK(nine::strikeBreakable(cage, MapObjectKind::Cage, needed, tuning.waveHits, {0.0f, 0.0f, 1.0f}));
}

TEST_CASE("breakables: a leaning prop turns about the edge of its foot, away from the shot") {
    const nine::LeanPose pose = nine::leanPose(MapObjectKind::Urn, {0.2f, 0.0f}, 1.0f);
    const nu::Vec3 top = pose.shift + pose.turn * nu::Vec3{0.0f, 0.9f, 0.0f};
    CHECK(top.x > 0.1f);
    const nu::Vec3 edge{0.14f, 0.0f, 0.0f};
    CHECK(glm::length(pose.shift + pose.turn * edge - edge) < 1.0e-4f);
}

TEST_CASE("breakables: a hanging cage swings from its ring and settles straight below it") {
    const nine::BreakableTuning tuning;
    const int needed = nine::hitsToBreak(MapObjectKind::Cage, tuning);
    nine::Breakable cage;
    cage.hangs = true;
    CHECK_FALSE(nine::strikeBreakable(cage, MapObjectKind::Cage, needed, 1, {1.0f, 0.0f, 0.0f}));
    float most = 0.0f;
    for (int i = 0; i < 60 * 20; ++i) {
        nine::updateBreakable(cage, 1.0f / 60.0f);
        const nine::LeanPose pose = nine::leanPose(MapObjectKind::Cage, cage.lean, 1.0f, true);
        CHECK(glm::length(pose.shift + pose.turn * nine::kCageRing - nine::kCageRing) < 1.0e-4f);
        most = std::max(most, (pose.shift + pose.turn * nu::Vec3{0.0f}).x);
    }
    CHECK(most > 0.1f); // its foot goes the way of the shot
    CHECK(most < 1.5f);
    CHECK_FALSE(cage.moving());
}

TEST_CASE("breakables: a cage gives way outward and along the blow, never upward") {
    const nu::Vec3 blow{1.0f, 0.0f, 0.0f};
    for (const nu::Vec3& at : {nu::Vec3{0.8f, 1.2f, 0.0f}, nu::Vec3{-0.8f, 1.2f, 0.0f}, nu::Vec3{0.0f, 1.2f, 0.8f}}) {
        nine::CagePiece bar{at, {0.03f, 1.1f, 0.03f}};
        nine::toppleCagePiece(bar, nu::Vec3{0.0f}, blow, nu::Vec3{0.0f});
        CHECK(bar.velocity.y == doctest::Approx(0.0f));
        CHECK(bar.velocity.x > 0.0f);
        const nu::Vec3 foot = bar.velocity + glm::cross(bar.spin, nu::Vec3{0.0f, -bar.half.y, 0.0f});
        CHECK(glm::length(foot) < 1.0e-3f); // it topples about its foot
    }
    nine::CagePiece roof{{0.0f, 2.5f, 0.0f}, {0.87f, 0.35f, 0.87f}};
    nine::toppleCagePiece(roof, nu::Vec3{0.0f}, blow, nu::Vec3{0.0f});
    CHECK(roof.velocity.y == doctest::Approx(0.0f));
}

TEST_CASE("breakables: pieces come to rest flat on the ground") {
    for (const nu::Vec3 half : {nu::Vec3{0.12f, 0.15f, 0.02f}, nu::Vec3{0.04f, 1.15f, 0.04f}, nu::Vec3{0.9f, 0.3f, 0.9f}}) {
        nine::Shard s;
        s.position = {0.0f, 1.0f + half.y + 0.2f, 0.0f};
        s.velocity = {2.0f, 3.0f, -1.0f};
        s.spin = {4.0f, -3.0f, 6.0f};
        s.half = half;
        for (int i = 0; i < 60 * 6; ++i) {
            nine::updateShard(s, 1.0f, 1.0f / 60.0f);
        }
        CAPTURE(half.y);
        CHECK(s.resting);
        CHECK(s.position.y == doctest::Approx(1.0f + std::min({half.x, half.y, half.z})).epsilon(0.05));
        CHECK(glm::length(nu::Vec2{s.position.x, s.position.z}) < 6.0f);
    }
}

TEST_CASE("breakables: a piece that starts inside the ground is lifted out, not lost") {
    nine::Shard s;
    s.position = {0.0f, -0.6f, 0.0f};
    s.velocity = {2.0f, 0.0f, 0.0f};
    for (int i = 0; i < 60 * 4; ++i) {
        nine::updateShard(s, 0.0f, 1.0f / 60.0f);
    }
    CHECK(s.resting);
    CHECK(s.position.y > 0.0f);
}

TEST_CASE("breakables: a body's user data names its map object") {
    const uint64_t plain = nine::surfaceUserData(nine::Surface::Iron, nine::BodyUse::Shots);
    CHECK(nine::objectFromUserData(plain) == -1);
    CHECK(nine::objectFromUserData(0) == -1);
    const uint64_t cage = nine::surfaceUserData(nine::Surface::Clay, nine::BodyUse::Movement, 41);
    CHECK(nine::objectFromUserData(cage) == 41);
    CHECK(nine::surfaceFromUserData(cage) == nine::Surface::Clay);
    CHECK(nine::bodyUseFromUserData(cage) == nine::BodyUse::Movement);
}

TEST_CASE("breakables: enemies walk where a broken prop stood") {
    nine::ArenaMap map;
    nine::Terrain terrain;
    terrain.build(map);
    const auto everywhere = [](nu::Vec2) { return true; };
    const std::vector<nine::NavObstacle> cage{{{2.0f, 3.0f}, {0.85f, 0.85f}, 0.3f, 0.0f, 2.4f}};
    nine::NavGrid grid = nine::bakeNavGrid(terrain, cage, {-10.0f, -10.0f}, {10.0f, 10.0f}, everywhere);
    CHECK_FALSE(grid.isWalkable({2.0f, 3.0f}));
    nine::updateNavGrid(grid, terrain, {}, {-0.5f, 0.5f}, {4.5f, 5.5f}, everywhere);
    const nine::NavGrid open = nine::bakeNavGrid(terrain, {}, {-10.0f, -10.0f}, {10.0f, 10.0f}, everywhere);
    CHECK(grid.walkable == open.walkable);
}

TEST_CASE("breakables: every breakable prop in Arena I has pieces for all of its states") {
    nine::ArenaMap map;
    REQUIRE(nine::loadArenaMap(std::filesystem::path{NU_TEST_SOURCE_DIR} / "assets/maps/arena_i.json", map));
    const nine::BreakableTuning tuning;
    int kinds[static_cast<size_t>(MapObjectKind::Count)]{};
    for (const nine::MapObject& obj : map.objects) {
        ++kinds[static_cast<size_t>(obj.kind)];
        if (nine::hitsToBreak(obj.kind, tuning) > 0) {
            CHECK(nine::propPieces(obj, nine::PropStage::Broken).front() == nine::propPieces(obj).front() + "_rest");
            CHECK(nine::breakableRadius(obj.kind) > 0.0f);
        }
    }
    for (const MapObjectKind kind : {MapObjectKind::Urn, MapObjectKind::Husk, MapObjectKind::Tally, MapObjectKind::Cage,
                                     MapObjectKind::Coffin}) {
        CHECK(kinds[static_cast<size_t>(kind)] >= 3);
    }
}
