#include "map_data.hpp"
#include "encounter.hpp"
#include "terrain.hpp"

#include <doctest/doctest.h>

#include <deque>
#include <filesystem>
#include <fstream>

namespace {

nine::MapObject piece(nine::MapObjectKind kind, nu::Vec3 pos, nu::Vec3 size, float yawDeg = 0.0f) {
    nine::MapObject o{};
    o.kind = kind;
    o.position = pos;
    o.size = size;
    o.yaw = yawDeg;
    return o;
}

/// Cells reachable from (sx, sz) by walking (passable steps only).
int reachable(const nine::NavGrid& g, int sx, int sz, int tx, int tz) {
    std::vector<uint8_t> seen(static_cast<size_t>(g.width * g.depth), 0);
    std::deque<std::pair<int, int>> open{{sx, sz}};
    seen[static_cast<size_t>(sz * g.width + sx)] = 1;
    while (!open.empty()) {
        const auto [x, z] = open.front();
        open.pop_front();
        if (x == tx && z == tz) {
            return 1;
        }
        for (int dz = -1; dz <= 1; ++dz) {
            for (int dx = -1; dx <= 1; ++dx) {
                const int nx = x + dx;
                const int nz = z + dz;
                if ((dx == 0 && dz == 0) || !g.passable(x, z, nx, nz) || seen[static_cast<size_t>(nz * g.width + nx)]) {
                    continue;
                }
                seen[static_cast<size_t>(nz * g.width + nx)] = 1;
                open.emplace_back(nx, nz);
            }
        }
    }
    return 0;
}

} // namespace

TEST_CASE("terrain: terrace top, yaw and the ground around it") {
    nine::ArenaMap map;
    map.objects = {piece(nine::MapObjectKind::Terrace, {10.0f, 0.0f, 0.0f}, {4.0f, 2.0f, 8.0f}, 90.0f)};
    nine::Terrain t;
    t.build(map);
    CHECK(t.surfaceHeight(nu::Vec2{10.0f, 0.0f}) == doctest::Approx(2.0f));
    // Yawed 90 degrees: the 8 m length now runs along x.
    CHECK(t.surfaceHeight(nu::Vec2{13.5f, 0.0f}) == doctest::Approx(2.0f));
    CHECK(t.surfaceHeight(nu::Vec2{10.0f, 3.5f}) == doctest::Approx(0.0f));
    CHECK(t.surfaceHeight(nu::Vec2{0.0f, 0.0f}) == doctest::Approx(0.0f));
    CHECK(t.underPiece(nu::Vec2{13.5f, 0.0f}));
}

TEST_CASE("terrain: a ramp rises along its length and its collider matches") {
    nine::ArenaMap map;
    map.objects = {piece(nine::MapObjectKind::Ramp, {0.0f, 1.0f, 0.0f}, {3.0f, 2.0f, 6.0f}, 30.0f)};
    nine::Terrain t;
    t.build(map);
    const nine::TerrainPiece& r = t.pieces().front();
    CHECK(r.lowTop() == doctest::Approx(1.0f));
    CHECK(r.highTop() == doctest::Approx(3.0f));
    CHECK(t.surfaceHeight(r.toWorld({0.0f, -2.9f})) == doctest::Approx(1.0f + 2.0f * (0.1f / 6.0f)).epsilon(1e-3));
    CHECK(t.surfaceHeight(r.toWorld({0.0f, 0.0f})) == doctest::Approx(2.0f));
    CHECK(t.surfaceHeight(r.toWorld({1.0f, 1.5f})) == doctest::Approx(2.5f));

    // The collider's top face runs through the same heights at both ends.
    const auto box = r.collider();
    REQUIRE(box);
    for (const float end : {-1.0f, 1.0f}) {
        const nu::Vec3 corner = box->center + box->rotation * nu::Vec3{0.0f, box->halfExtents.y, end * box->halfExtents.z};
        CHECK(corner.y == doctest::Approx(end < 0.0f ? r.lowTop() : r.highTop()).epsilon(1e-3));
        const nu::Vec2 local = r.toLocal({corner.x, corner.z});
        CHECK(std::abs(local.y) == doctest::Approx(3.0f).epsilon(1e-3));
        CHECK(local.x == doctest::Approx(0.0f).scale(1.0f));
    }
}

TEST_CASE("terrain: stairs have about kStairRiser risers") {
    nine::TerrainPiece s;
    s.kind = nine::MapObjectKind::Stairs;
    s.size = {3.0f, 2.4f, 5.0f};
    CHECK(s.stepCount() == 8);
    CHECK(s.riser() == doctest::Approx(0.3f));
    CHECK(s.lowTop() == doctest::Approx(0.15f));
    CHECK(s.highTop() == doctest::Approx(2.55f));
}

TEST_CASE("terrain: a basin is cut into the ground") {
    nine::ArenaMap map;
    map.objects = {piece(nine::MapObjectKind::Basin, {0.0f, 5.0f, 0.0f}, {10.0f, 1.5f, 8.0f})};
    nine::Terrain t;
    t.build(map);
    CHECK(t.groundHeight(nu::Vec2{0.0f, 0.0f}) == doctest::Approx(-1.5f));
    CHECK(t.surfaceHeight(nu::Vec2{0.0f, 0.0f}) == doctest::Approx(-1.5f));
    CHECK(t.groundHeight(nu::Vec2{6.0f, 0.0f}) == doctest::Approx(0.0f));
    CHECK(t.groundHeight(nu::Vec2{5.0f - nine::kBasinRimBand * 0.5f, 0.0f}) == doctest::Approx(-0.75f));
    CHECK(t.nearBasinRim(nu::Vec2{4.9f, 0.0f}, 0.2f));
    CHECK_FALSE(t.nearBasinRim(nu::Vec2{0.0f, 0.0f}, 0.2f));

    const auto hit = t.raycast({0.0f, 20.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 50.0f);
    REQUIRE(hit);
    CHECK(hit->y == doctest::Approx(-1.5f).epsilon(1e-3));
}

TEST_CASE("terrain: raycast stops on a terrace top") {
    nine::ArenaMap map;
    map.objects = {piece(nine::MapObjectKind::Terrace, {0.0f, 0.0f, 0.0f}, {6.0f, 3.0f, 6.0f})};
    nine::Terrain t;
    t.build(map);
    const auto hit = t.raycast({-20.0f, 13.0f, 0.0f}, {1.0f, -0.5f, 0.0f}, 100.0f);
    REQUIRE(hit);
    CHECK(hit->y == doctest::Approx(3.0f).epsilon(1e-3)); // on top, not against the wall
    CHECK(hit->x >= -3.0f);
    CHECK_FALSE(t.raycast({0.0f, 10.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, 50.0f));
}

TEST_CASE("nav grid: terrace walls block, a ramp leads up, props block") {
    nine::ArenaMap map;
    // Terrace x 4..12, z -4..4, top 2 m; a ramp against its south side (x 6..8, z 4..10)
    // rising toward -z (yaw 180).
    map.objects = {piece(nine::MapObjectKind::Terrace, {8.0f, 0.0f, 0.0f}, {8.0f, 2.0f, 8.0f}),
                   piece(nine::MapObjectKind::Ramp, {7.0f, 0.0f, 7.0f}, {2.0f, 2.0f, 6.0f}, 180.0f)};
    nine::Terrain t;
    t.build(map);
    const std::vector<nine::NavObstacle> props{{{-6.0f, 0.0f}, {0.6f, 0.6f}, 0.0f, 0.0f, 7.0f}};
    const nine::NavGrid g = nine::bakeNavGrid(t, props, {-15.0f, -15.0f}, {15.0f, 15.0f}, [](nu::Vec2) { return true; });
    REQUIRE(g.valid());
    CHECK(g.width == 60);

    CHECK(g.isWalkable({8.0f, 0.0f}));        // on top
    CHECK(g.isWalkable({0.0f, 0.0f}));        // open ground
    CHECK_FALSE(g.isWalkable({3.8f, 0.0f}));  // at the foot of the west wall
    CHECK(g.isWalkable({4.2f, 0.0f}));        // the edge of the top is fine
    CHECK_FALSE(g.isWalkable({-6.0f, 0.0f})); // inside the prop
    CHECK_FALSE(g.isWalkable({-6.0f, 0.9f})); // within the agent radius of it
    CHECK(g.isWalkable({-6.0f, 1.3f}));

    int sx = 0, sz = 0, tx = 0, tz = 0;
    REQUIRE(g.cellOf({0.0f, 12.0f}, sx, sz));
    REQUIRE(g.cellOf({8.0f, -2.0f}, tx, tz));
    CHECK(reachable(g, sx, sz, tx, tz) == 1);

    // Without the ramp the top cannot be reached.
    map.objects.pop_back();
    t.build(map);
    const nine::NavGrid noRamp = nine::bakeNavGrid(t, {}, {-15.0f, -15.0f}, {15.0f, 15.0f}, [](nu::Vec2) { return true; });
    CHECK(reachable(noRamp, sx, sz, tx, tz) == 0);
}

TEST_CASE("map v3: terrain pieces and heights survive a save and load") {
    nine::ArenaMap map;
    map.objects = {piece(nine::MapObjectKind::Stairs, {1.5f, -1.6f, -2.0f}, {3.0f, 1.6f, 4.5f}, 45.0f),
                   piece(nine::MapObjectKind::Basin, {0.0f, 0.0f, 0.0f}, {12.0f, 1.6f, 9.0f})};
    map.objects[0].variant = 1;
    nine::MapObject brazier{};
    brazier.kind = nine::MapObjectKind::Brazier;
    brazier.position = {3.0f, 2.4f, 4.0f};
    map.objects.push_back(brazier);

    const auto path = std::filesystem::temp_directory_path() / "nine_under_test_map_v3.json";
    REQUIRE(nine::saveArenaMap(path, map));
    nine::ArenaMap back;
    REQUIRE(nine::loadArenaMap(path, back));
    std::filesystem::remove(path);

    REQUIRE(back.objects.size() == 3);
    CHECK(back.objects[0].kind == nine::MapObjectKind::Stairs);
    CHECK(back.objects[0].position.y == doctest::Approx(-1.6f));
    CHECK(back.objects[0].size.z == doctest::Approx(4.5f));
    CHECK(back.objects[0].yaw == doctest::Approx(45.0f));
    CHECK(back.objects[0].variant == 1);
    CHECK(back.objects[1].kind == nine::MapObjectKind::Basin);
    CHECK(back.objects[1].size.x == doctest::Approx(12.0f));
    CHECK(back.objects[2].position.y == doctest::Approx(2.4f));
    CHECK(nine::isPropKind(nine::MapObjectKind::Brazier));
    CHECK_FALSE(nine::isPropKind(nine::MapObjectKind::Terrace));
}

TEST_CASE("map v4: mixed waves, placed Hellhounds and Brutes survive a save and load") {
    nine::ArenaMap map;
    nine::MapObject hound{};
    hound.kind = nine::MapObjectKind::Hellhound;
    hound.position = {4.0f, 0.0f, -6.0f};
    hound.aggroRadius = 26.0f;
    nine::MapObject brute = hound;
    brute.kind = nine::MapObjectKind::Brute;
    map.objects = {hound, brute};
    map.waves = {{2, 2}, {0, 3, 1}, {5, 0}};

    const auto path = std::filesystem::temp_directory_path() / "nine_under_test_map_v4.json";
    REQUIRE(nine::saveArenaMap(path, map));
    nine::ArenaMap back;
    REQUIRE(nine::loadArenaMap(path, back));
    std::filesystem::remove(path);

    REQUIRE(back.objects.size() == 2);
    CHECK(back.objects[0].kind == nine::MapObjectKind::Hellhound);
    CHECK(back.objects[1].kind == nine::MapObjectKind::Brute);
    CHECK(nine::isEnemyKind(nine::MapObjectKind::Brute));
    CHECK(back.objects[0].aggroRadius == doctest::Approx(26.0f));
    CHECK(nine::isEnemyKind(nine::MapObjectKind::Hellhound));
    CHECK(nine::isEnemyKind(nine::MapObjectKind::Imp));
    CHECK_FALSE(nine::isPropKind(nine::MapObjectKind::Hellhound));
    REQUIRE(back.waves.size() == 3);
    CHECK(back.waves[0] == nine::WaveSpec{2, 2});
    CHECK(back.waves[1] == nine::WaveSpec{0, 3, 1});
    CHECK(back.waves[2] == nine::WaveSpec{5, 0});
}

TEST_CASE("map v3: plain wave numbers load as Imp-only waves") {
    const auto path = std::filesystem::temp_directory_path() / "nine_under_test_map_v3_waves.json";
    {
        std::ofstream out(path);
        out << "{\n  \"version\": 3,\n  \"spawn\": [0, 0, 0],\n  \"nextLevel\": [0, 0, -10],\n"
               "  \"objects\": [\n    {\"type\": \"imp\", \"pos\": [1, 0, 2], \"aggroRadius\": 12, \"radius\": 1.5}\n  ],\n"
               "  \"waves\": [3, 4]\n}\n";
    }
    nine::ArenaMap back;
    REQUIRE(nine::loadArenaMap(path, back));
    std::filesystem::remove(path);
    REQUIRE(back.waves.size() == 2);
    CHECK(back.waves[0] == nine::WaveSpec{3, 0});
    CHECK(back.waves[1] == nine::WaveSpec{4, 0});
}

TEST_CASE("shipped Arena I: wave 1 is Imps only, reinforcements and Brutes build toward the final wave") {
    nine::ArenaMap map;
    REQUIRE(nine::loadArenaMap(std::filesystem::path(NU_TEST_SOURCE_DIR) / "assets/maps/arena_i.json", map));
    bool placedHound = false;
    for (const nine::MapObject& o : map.objects) {
        placedHound = placedHound || o.kind == nine::MapObjectKind::Hellhound;
    }
    CHECK_FALSE(placedHound);
    REQUIRE(map.waves.size() == 6);
    CHECK(map.arena == 1);
    CHECK(map.waves.front().brutes == 0);
    CHECK(map.waves.back().brutes == 2);
    const nine::EncounterTuning tuning;
    int brutes = 0;
    for (const auto& wave : map.waves) {
        CHECK(wave.imps > 0);
        CHECK(wave.hellhounds > 0);
        brutes += wave.brutes;
        nine::WaveQueue queue;
        queue.start(wave);
        REQUIRE(queue.remaining() == wave.total());
        CHECK(std::count(queue.order.begin(), queue.order.end(), nine::EnemyType::Brute) == wave.brutes);
        int alive = 0;
        while (queue.remaining() > 0) {
            const int count = queue.nextGroup(alive, tuning);
            REQUIRE(count > 0);
            queue.sent += count;
            alive += count;
            CHECK(alive <= tuning.waveCapacity);
            CHECK(queue.nextGroup(alive, tuning) == 0);
            alive = tuning.reinforceAt;
        }
    }
    CHECK(brutes == 6);
}

TEST_CASE("arena roster applies to placed enemies and waves") {
    const auto path = std::filesystem::temp_directory_path() / "nine_under_roster.json";
    for (int arena = 1; arena <= 9; ++arena) {
        nine::ArenaMap map;
        map.arena = arena;
        map.objects = {{nine::MapObjectKind::Imp}, {nine::MapObjectKind::Hellhound}, {nine::MapObjectKind::Brute}};
        map.waves = {{1, 1, 1}, {0, 0, 2}};
        REQUIRE(nine::saveArenaMap(path, map));
        nine::ArenaMap back;
        REQUIRE(nine::loadArenaMap(path, back));
        REQUIRE(back.arena == arena);
        REQUIRE(back.waves.size() == (arena == 1 ? 2 : 1));
        CHECK(back.waves.front() == nine::WaveSpec{1, arena <= 7 ? 1 : 0, arena == 1 ? 1 : 0});
        CHECK(back.objects.size() == back.waves.front().total());
    }
    std::filesystem::remove(path);
}
