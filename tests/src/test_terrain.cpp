#include "map_data.hpp"
#include "encounter.hpp"
#include "level_ground.hpp"
#include "props.hpp"
#include "terrain.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <deque>
#include <filesystem>
#include <fstream>
#include <string_view>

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

namespace {

nine::ArenaMap shippedMap() {
    nine::ArenaMap map;
    REQUIRE(nine::loadArenaMap(std::filesystem::path(NU_TEST_SOURCE_DIR) / "assets/maps/arena_i.json", map));
    return map;
}

int placeNamed(const nine::ArenaMap& map, std::string_view id) {
    for (size_t i = 0; i < map.places.size(); ++i) {
        if (map.places[i].id == id) {
            return static_cast<int>(i);
        }
    }
    FAIL("no such place");
    return -1;
}

/// Everything within `map` he and the enemies can walk to from the spawn.
struct Reach {
    nine::NavGrid grid;
    std::vector<uint8_t> seen;

    Reach(const nine::ArenaMap& map, bool bridgeUp) {
        nine::IslandShape island;
        island.field = nine::buildGroundField(map.ground, true);
        nine::Terrain terrain;
        terrain.build(map, island.field);
        std::vector<nine::NavObstacle> props;
        for (nine::MapObject obj : map.objects) {
            if (!nine::isPropKind(obj.kind)) {
                continue;
            }
            if (obj.kind == nine::MapObjectKind::Bridge && obj.variant == 0) {
                const float yaw = glm::radians(obj.yaw);
                const nu::Vec2 middle = nu::Vec2{obj.position.x, obj.position.z} + nu::Vec2{std::sin(yaw), std::cos(yaw)} * 8.6f;
                island.bars.push_back({middle, {3.4f, 8.6f}, yaw, bridgeUp});
                continue;
            }
            obj.position.y = terrain.surfaceHeight(obj.position);
            std::vector<nine::PropCollider> parts;
            nine::appendPropColliders(obj, parts);
            for (const nine::PropCollider& c : parts) {
                props.push_back({{c.center.x, c.center.z}, {c.halfExtents.x, c.halfExtents.z}, c.yaw,
                                 c.center.y - c.halfExtents.y, c.center.y + c.halfExtents.y});
            }
        }
        nu::Vec2 lo;
        nu::Vec2 hi;
        island.bounds(lo, hi);
        grid = nine::bakeNavGrid(terrain, props, glm::floor(lo), hi, [&](nu::Vec2 p) { return island.walkable(p, 0.8f, false); });
        seen.assign(static_cast<size_t>(grid.width * grid.depth), 0);
        int sx = 0;
        int sz = 0;
        REQUIRE(grid.isWalkable({map.spawnPoint.x, map.spawnPoint.z}));
        REQUIRE(grid.cellOf({map.spawnPoint.x, map.spawnPoint.z}, sx, sz));
        std::deque<std::pair<int, int>> open{{sx, sz}};
        seen[static_cast<size_t>(sz * grid.width + sx)] = 1;
        while (!open.empty()) {
            const auto [x, z] = open.front();
            open.pop_front();
            for (int k = 0; k < 9; ++k) {
                const int nx = x + k % 3 - 1;
                const int nz = z + k / 3 - 1;
                if (k != 4 && grid.passable(x, z, nx, nz) && !seen[static_cast<size_t>(nz * grid.width + nx)]) {
                    seen[static_cast<size_t>(nz * grid.width + nx)] = 1;
                    open.emplace_back(nx, nz);
                }
            }
        }
    }

    [[nodiscard]] bool leadsTo(const nu::Vec3& p, float radius) const {
        for (float dz = -radius; dz <= radius; dz += nine::kNavCellSize) {
            for (float dx = -radius; dx <= radius; dx += nine::kNavCellSize) {
                int x = 0;
                int z = 0;
                if (dx * dx + dz * dz <= radius * radius && grid.cellOf({p.x + dx, p.z + dz}, x, z) &&
                    seen[static_cast<size_t>(z * grid.width + x)]) {
                    return true;
                }
            }
        }
        return false;
    }
};

} // namespace

TEST_CASE("shipped Arena I: it starts gently and builds toward the Threshold") {
    const nine::ArenaMap map = shippedMap();
    CHECK(map.arena == 1);
    CHECK(map.waves.empty());
    REQUIRE(map.places.size() == 8);
    CHECK(nine::placeAt(map, map.spawnPoint) == 0);
    CHECK(map.places.back().last);
    CHECK(std::count_if(map.places.begin(), map.places.end(), [](const nine::MapPlace& p) { return p.last; }) == 1);
    CHECK(map.places.back().waves.size() == 2);
    CHECK(map.places.back().waves.back().brutes == 2);

    int brutes = 0;
    for (const nine::MapObject& obj : map.objects) {
        if (!nine::isEnemyKind(obj.kind)) {
            continue;
        }
        const int place = nine::placeAt(map, obj.position);
        INFO("enemy at ", obj.position.x, ", ", obj.position.z);
        CHECK(place >= 0); // nobody stands outside every place
        CHECK((obj.kind == nine::MapObjectKind::Imp || place > placeNamed(map, "road")));
        brutes += obj.kind == nine::MapObjectKind::Brute ? 1 : 0;
    }
    for (const nine::MapObject& obj : map.objects) {
        if ((obj.kind == nine::MapObjectKind::Husk && obj.variant == nine::kHuskFull) || obj.kind == nine::MapObjectKind::Crevice) {
            INFO("at ", obj.position.x, ", ", obj.position.z);
            CHECK(nine::placeAt(map, obj.position) >= 0);
        }
    }
    const nine::EncounterTuning tuning;
    for (size_t i = 0; i < map.places.size(); ++i) {
        const auto count = [&](nine::MapObjectKind kind, int variant) {
            return std::count_if(map.objects.begin(), map.objects.end(), [&](const nine::MapObject& o) {
                return o.kind == kind && (variant < 0 || o.variant == variant) && nine::placeAt(map, o.position) == static_cast<int>(i);
            });
        };
        int inHusks = 0;
        for (const nine::WaveSpec& wave : map.places[i].waves) {
            inHusks += wave.imps;
            CHECK((wave.hellhounds == 0 || count(nine::MapObjectKind::Crevice, -1) > 0));
            CHECK((wave.brutes == 0 || map.places[i].last)); // elsewhere they are out and about from the start
        }
        INFO(map.places[i].id);
        CHECK(count(nine::MapObjectKind::Husk, nine::kHuskFull) >= inHusks);
        CHECK((inHusks == 0 || count(nine::MapObjectKind::Husk, 0) > 0)); // never sure which
        for (const nine::WaveSpec& wave : map.places[i].waves) {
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
    }
    CHECK(brutes == 6);
}

TEST_CASE("shipped Arena I: both toll chains can be reached, the gate only over the bridge") {
    const nine::ArenaMap map = shippedMap();
    const Reach up(map, true);
    const Reach down(map, false);
    int anchors = 0;
    for (const nine::MapObject& obj : map.objects) {
        INFO(nine::mapObjectKindName(obj.kind), " at ", obj.position.x, ", ", obj.position.z);
        if (obj.kind == nine::MapObjectKind::Anchor) {
            CHECK(up.leadsTo(obj.position, 3.0f));
            ++anchors;
        } else if (nine::isEnemyKind(obj.kind)) {
            CHECK(down.leadsTo(obj.position, 1.0f));
        } else if (obj.kind == nine::MapObjectKind::InkPool) {
            CHECK(down.leadsTo(obj.position, obj.radius + 1.5f));
        } else if (obj.kind == nine::MapObjectKind::Husk && obj.variant == nine::kHuskFull) {
            CHECK(down.leadsTo(obj.position, 1.5f));
        } else if (obj.kind == nine::MapObjectKind::Crevice) {
            const float yaw = glm::radians(obj.yaw);
            const nu::Vec3 out{std::sin(yaw), 0.0f, std::cos(yaw)};
            CHECK(down.leadsTo(obj.position + out * (obj.scale * nine::kCreviceOut), 0.4f));
        }
    }
    CHECK(anchors == 2);
    const int stair = placeNamed(map, "stair");
    for (int i = 0; i < static_cast<int>(map.places.size()); ++i) {
        INFO(map.places[static_cast<size_t>(i)].id);
        CHECK(up.leadsTo(map.places[static_cast<size_t>(i)].position, 8.0f) == (i < stair));
        CHECK(down.leadsTo(map.places[static_cast<size_t>(i)].position, 8.0f));
    }
}

TEST_CASE("ground: a bar shuts a bridge and lets go again") {
    nine::GroundShape room;
    room.size = {40.0f, 0.0f, 40.0f};
    room.rough = 0.0f;
    nine::IslandShape island;
    island.field = nine::buildGroundField(std::span(&room, 1), false);
    CHECK(island.walkable({0.0f, 0.0f}, 0.5f, false));
    CHECK_FALSE(island.walkable({30.0f, 0.0f}, 0.5f, false));
    const nu::Vec3 in = island.clampInside({24.0f, 1.0f, 0.0f}, 0.5f);
    CHECK(island.walkable({in.x, in.z}, 0.4f, false));
    island.bars.push_back({{0.0f, 0.0f}, {3.0f, 6.0f}, 0.0f, true});
    CHECK_FALSE(island.walkable({0.0f, 0.0f}, 0.5f, false));
    CHECK(island.clampInside({0.0f, 0.0f, 5.0f}, 0.5f).z > 6.0f); // out by the shorter way
    CHECK(island.clampInside({0.0f, 0.0f, -5.0f}, 0.5f).z < -6.0f);
    island.bars.front().shut = false;
    CHECK(island.walkable({0.0f, 0.0f}, 0.5f, false));
}

TEST_CASE("map v5: ground and places survive a save and load") {
    nine::ArenaMap map;
    nine::GroundShape path;
    path.kind = nine::GroundKind::Path;
    path.position = {1.0f, 2.0f, 3.0f};
    path.to = {10.0f, 4.0f, -5.0f};
    map.ground = {path};
    nine::MapPlace place;
    place.id = "yard";
    place.name = "The Yard";
    place.line = "A line.";
    place.size = {10.0f, 0.0f, 20.0f};
    place.onAnchor = true;
    place.waves = {{1, 2, 1}};
    map.places = {place};
    const auto path5 = std::filesystem::temp_directory_path() / "nine_under_test_map_v5.json";
    REQUIRE(nine::saveArenaMap(path5, map));
    nine::ArenaMap back;
    REQUIRE(nine::loadArenaMap(path5, back));
    std::filesystem::remove(path5);
    REQUIRE(back.ground.size() == 1);
    CHECK(back.ground[0].kind == nine::GroundKind::Path);
    CHECK(back.ground[0].to.z == doctest::Approx(-5.0f));
    REQUIRE(back.places.size() == 1);
    CHECK(back.places[0].name == "The Yard");
    CHECK(back.places[0].onAnchor);
    CHECK_FALSE(back.places[0].last);
    CHECK(back.places[0].waves == map.places[0].waves);
    CHECK(nine::placeAt(back, {4.0f, 0.0f, 9.0f}) == 0);
    CHECK(nine::placeAt(back, {6.0f, 0.0f, 0.0f}) == -1);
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
