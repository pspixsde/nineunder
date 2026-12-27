#include "level_ground.hpp"
#include "map_data.hpp"
#include "props.hpp"
#include "surface.hpp"
#include "terrain.hpp"

#include "nu/assets/gltf_loader.hpp"
#include "nu/physics/character_controller.hpp"
#include "nu/physics/physics_world.hpp"

#include <doctest/doctest.h>

#include <filesystem>

namespace {

struct World {
    nu::PhysicsWorld physics;
    World() { physics.init(); }
};

/// A unit cube around the origin, faces outward.
nu::CollisionMeshPtr cube() {
    const std::vector<nu::Vec3> v{{-.5f, -.5f, -.5f}, {.5f, -.5f, -.5f}, {.5f, .5f, -.5f}, {-.5f, .5f, -.5f},
                                  {-.5f, -.5f, .5f},  {.5f, -.5f, .5f},  {.5f, .5f, .5f},  {-.5f, .5f, .5f}};
    const std::vector<uint32_t> i{0, 2, 1, 0, 3, 2, 4, 5, 6, 4, 6, 7, 0, 1, 5, 0, 5, 4,
                                  3, 7, 6, 3, 6, 2, 0, 4, 7, 0, 7, 3, 1, 2, 6, 1, 6, 5};
    return nu::PhysicsWorld::buildMesh(v, i);
}

constexpr nu::Quat kNoTurn{1.0f, 0.0f, 0.0f, 0.0f};

} // namespace

TEST_CASE("collision: a body's user data carries its surface and what it stops") {
    using nine::BodyUse;
    using nine::Surface;
    const uint64_t shots = nine::surfaceUserData(Surface::Wood, BodyUse::Shots);
    CHECK(nine::surfaceFromUserData(shots) == Surface::Wood);
    CHECK(nine::blocksShots(shots));
    CHECK_FALSE(nine::blocksMovement(shots));
    CHECK_FALSE(nine::blocksCamera(shots));
    const uint64_t backdrop = nine::surfaceUserData(Surface::Stone, BodyUse::Backdrop);
    CHECK(nine::blocksShots(backdrop));
    CHECK(nine::blocksCamera(backdrop));
    CHECK_FALSE(nine::blocksMovement(backdrop));

    const uint64_t movement = nine::surfaceUserData(Surface::Iron, BodyUse::Movement);
    CHECK_FALSE(nine::blocksShots(movement));
    CHECK(nine::blocksMovement(movement));
    CHECK(nine::blocksCamera(movement));
    const uint64_t wall = nine::surfaceUserData(Surface::Invisible);
    CHECK_FALSE(nine::blocksShots(wall));
    CHECK(nine::blocksMovement(wall));
    CHECK_FALSE(nine::blocksCamera(wall));
    CHECK(nine::blocksShots(0));
}

TEST_CASE("collision: a placed mesh is hit where it stands, from outside only") {
    World w;
    const nu::PhysicsBodyId id =
        w.physics.addMesh(cube(), {10.0f, 1.0f, 0.0f}, glm::angleAxis(0.7853982f, nu::Vec3{0.0f, 1.0f, 0.0f}), 2.0f, false);
    REQUIRE(id.valid);
    w.physics.setUserData(id, 42);
    const auto hit = w.physics.raycast({0.0f, 1.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, 50.0f);
    REQUIRE(hit);
    CHECK(hit->distance == doctest::Approx(10.0f - std::sqrt(2.0f)).epsilon(0.01)); // turned 45 degrees: a corner
    CHECK(hit->userData == 42);
    CHECK_FALSE(w.physics.raycast({10.0f, 1.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, 50.0f));
    CHECK_FALSE(w.physics.addMesh(nu::CollisionMeshPtr{}, {}, kNoTurn, 1.0f).valid);
}

TEST_CASE("collision: characters walk through a mesh that is not solid, and only that") {
    for (const bool solid : {false, true}) {
        World w;
        w.physics.addPlane({0.0f, 0.0f, 0.0f});
        w.physics.addMesh(cube(), {3.0f, 1.0f, 0.0f}, kNoTurn, 2.0f, solid);
        nu::CharacterController c;
        nu::CharacterDesc desc;
        desc.initialPosition = {0.0f, 1.0f, 0.0f};
        c.init(w.physics, desc);
        for (int i = 0; i < 120; ++i) {
            c.update(1.0f / 60.0f, {1.0f, 0.0f, 0.0f}, false);
        }
        CHECK((c.position().x > 5.0f) == !solid);
        CHECK(w.physics.raycast({0.0f, 1.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, 10.0f));
    }
}

TEST_CASE("collision: the arch is closed at the top and open below") {
    nine::MapObject arch{};
    arch.kind = nine::MapObjectKind::Arch;
    std::vector<nine::PropCollider> boxes;
    nine::appendPropColliders(arch, boxes);
    const auto covered = [&](const nu::Vec3& p) {
        for (const nine::PropCollider& b : boxes) {
            const nu::Vec3 d = glm::abs(p - b.center);
            if (d.x <= b.halfExtents.x && d.y <= b.halfExtents.y && d.z <= b.halfExtents.z) {
                return true;
            }
        }
        return false;
    };
    CHECK(covered({0.0f, 7.2f, 0.0f}));
    CHECK_FALSE(covered({0.0f, 3.0f, 0.0f}));
}

TEST_CASE("collision: a long prop pushes a body off its nearest side, no further") {
    nine::Obstacle beam;
    beam.center = {2.0f, 1.0f};
    beam.half = {3.0f, 0.4f};
    const nu::Vec2 beside = beam.pushOut({2.5f, 1.6f}, 0.5f);
    CHECK(beside.x == doctest::Approx(2.5f));
    CHECK(beside.y == doctest::Approx(1.9f));
    CHECK(beam.pushOut({2.0f, 2.0f}, 0.5f) == nu::Vec2{2.0f, 2.0f}); // a body's width away: untouched
    CHECK(beam.pushOut({2.0f, 0.9f}, 0.5f).y == doctest::Approx(0.1f)); // from its middle
    beam.yaw = 1.5707963f; // now it lies along z
    CHECK(beam.pushOut({2.6f, 3.0f}, 0.5f).x == doctest::Approx(2.9f));
    beam.round = true;
    beam.half = {1.0f, 1.0f};
    CHECK(beam.pushOut({2.0f, 2.2f}, 0.5f).y == doctest::Approx(2.5f));
}

TEST_CASE("collision: no part of a prop in Arena I hangs over a ledge") {
    nine::ArenaMap map;
    REQUIRE(nine::loadArenaMap(std::filesystem::path{NU_TEST_SOURCE_DIR} / "assets/maps/arena_i.json", map));
    nine::Terrain terrain;
    terrain.build(map, nine::buildGroundField(map.ground, true));
    for (const nine::MapObject& obj : map.objects) {
        if (!nine::isPropKind(obj.kind)) {
            continue;
        }
        const float ground = terrain.surfaceHeight(obj.position);
        nine::MapObject placed = obj;
        placed.position.y = ground;
        std::vector<nine::PropCollider> parts;
        nine::appendPropColliders(placed, parts);
        for (const nine::PropCollider& part : parts) {
            if (part.center.y - part.halfExtents.y > ground + 0.1f) {
                continue; // stands on another part
            }
            for (const nu::Vec2 corner : {nu::Vec2{0.0f}, nu::Vec2{0.8f, 0.8f}, nu::Vec2{-0.8f, 0.8f}, nu::Vec2{0.8f, -0.8f}, nu::Vec2{-0.8f, -0.8f}}) {
                const nu::Vec3 local{corner.x * part.halfExtents.x, 0.0f, corner.y * part.halfExtents.z};
                const nu::Vec3 at = part.center + glm::angleAxis(part.yaw, nu::Vec3{0.0f, 1.0f, 0.0f}) * local;
                CAPTURE(nine::mapObjectKindName(obj.kind));
                CAPTURE(obj.position.x);
                CAPTURE(obj.position.z);
                CAPTURE(at.x);
                CAPTURE(at.z);
                // The floor rises and falls a little; a crevice's rock stands in the land behind and goes on 1.6 m under it.
                CHECK(std::abs(terrain.surfaceHeight(at) - ground) < (obj.kind == nine::MapObjectKind::Crevice ? 1.4f : 0.2f));
            }
        }
    }
}

TEST_CASE("editor: rebaking a moved brazier frees the old footprint and blocks the new one") {
    nine::Terrain terrain;
    terrain.build(nine::ArenaMap{});
    nine::MapObject brazier{};
    brazier.kind = nine::MapObjectKind::Brazier;
    const auto bake = [&](float x) {
        brazier.position = {x, 0.0f, 0.0f};
        std::vector<nine::PropCollider> boxes;
        nine::appendPropColliders(brazier, boxes);
        REQUIRE(boxes.size() == 1);
        const auto& c = boxes.front();
        const std::vector<nine::NavObstacle> props{{{c.center.x, c.center.z}, {c.halfExtents.x, c.halfExtents.z}, c.yaw,
                                                   c.center.y - c.halfExtents.y, c.center.y + c.halfExtents.y}};
        return nine::bakeNavGrid(terrain, props, {-8.0f, -8.0f}, {8.0f, 8.0f}, [](nu::Vec2) { return true; });
    };
    const auto before = bake(-3.0f);
    const auto after = bake(3.0f);
    CHECK_FALSE(before.isWalkable({-3.0f, 0.0f}));
    CHECK(before.isWalkable({3.0f, 0.0f}));
    CHECK(after.isWalkable({-3.0f, 0.0f}));
    CHECK_FALSE(after.isWalkable({3.0f, 0.0f}));
}

TEST_CASE("collision: loose pieces fall, pile up and come to rest, and nobody trips over them") {
    World w;
    w.physics.addPlane({0.0f, 0.0f, 0.0f}, 40.0f);
    std::vector<std::vector<nu::Vec3>> bar(1);
    for (int i = 0; i < 8; ++i) {
        bar[0].push_back({(i & 1) != 0 ? 0.02f : -0.02f, (i & 2) != 0 ? 1.1f : -1.1f, (i & 4) != 0 ? 0.02f : -0.02f});
    }
    const nu::DebrisShapePtr shape = nu::PhysicsWorld::buildDebris(bar);
    REQUIRE(shape);
    CHECK_FALSE(nu::PhysicsWorld::buildDebris({{{0.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}}})); // no volume
    std::vector<nu::PhysicsBodyId> bars;
    for (int i = 0; i < 12; ++i) {
        const float a = 0.52f * static_cast<float>(i);
        bars.push_back(w.physics.addDebris(shape, {0.5f * std::cos(a), 1.2f, 0.5f * std::sin(a)}, kNoTurn, 1.0f, {0.6f, 0.0f, 0.0f}, {std::sin(a), 0.0f, -1.0f}));
        REQUIRE(bars.back().valid);
    }
    CHECK_FALSE(w.physics.raycast({-5.0f, 1.0f, 0.5f}, {1.0f, 0.0f, 0.0f}, 10.0f)); // shots and the camera pass

    w.physics.setDebrisMoving(false);
    const nu::DebrisPose before = w.physics.debrisPose(bars[0]);
    w.physics.update(1.0f / 60.0f);
    CHECK(glm::length(w.physics.debrisPose(bars[0]).position - before.position) == 0.0f);
    w.physics.setDebrisMoving(true);
    for (int i = 0; i < 60 * 5; ++i) {
        w.physics.update(1.0f / 60.0f);
    }
    for (nu::PhysicsBodyId& id : bars) {
        const nu::DebrisPose pose = w.physics.debrisPose(id);
        CHECK_FALSE(pose.awake);
        CHECK(pose.position.y > 0.0f);
        CHECK(pose.position.y < 0.6f);
        w.physics.removeBody(id);
    }

    // Bodies the filter rejects do not hold them.
    w.physics.setUserData(w.physics.addBox({2.0f, 0.5f, 2.0f}, {10.0f, 2.0f, 0.0f}, true), 7);
    w.physics.setDebrisFilter([](uint64_t userData) { return userData != 7; });
    const nu::PhysicsBodyId through = w.physics.addDebris(shape, {10.0f, 4.5f, 0.0f}, kNoTurn, 1.0f, nu::Vec3{0.0f}, nu::Vec3{0.0f});
    for (int i = 0; i < 60 * 4; ++i) {
        w.physics.update(1.0f / 60.0f);
    }
    CHECK(w.physics.debrisPose(through).position.y < 1.3f);
}

TEST_CASE("crevices: solid to the outline of the rock, closed right behind the mouth, clear in front of it") {
    const auto kit = nu::loadGltf(std::filesystem::path(NU_TEST_SOURCE_DIR) / "assets/models/env/arena_crevice.glb");
    REQUIRE(kit.has_value());
    for (const int variant : {0, 1}) {
        CAPTURE(variant);
        nine::MapObject crevice;
        crevice.kind = nine::MapObjectKind::Crevice;
        crevice.variant = variant;
        std::vector<nine::PropCollider> boxes;
        nine::appendPropColliders(crevice, boxes);
        const auto gap = [&](const nu::Vec3& p) { // to the nearest box, level with it
            float nearest = 100.0f;
            for (const nine::PropCollider& c : boxes) {
                const nu::Vec2 out = glm::max(glm::abs(nu::Vec2{p.x - c.center.x, p.z - c.center.z}) - nu::Vec2{c.halfExtents.x, c.halfExtents.z}, nu::Vec2{0.0f});
                nearest = std::min(nearest, glm::length(out));
            }
            return nearest;
        };
        const auto rock = std::find_if(kit->meshes.begin(), kit->meshes.end(),
                                       [&](const nu::GltfMeshData& m) { return m.name == "crevice_" + std::to_string(variant) + ":rock"; });
        REQUIRE(rock != kit->meshes.end());
        const float mouth = variant == 1 ? 1.6f : 1.1f;
        float worst = 0.0f;
        for (const nu::Vertex& v : rock->vertices) {
            if (v.position.y > 0.5f && v.position.y < 1.8f && !(std::abs(v.position.x) < mouth && v.position.z > -1.0f)) {
                worst = std::max(worst, gap(v.position)); // his shoulder is half a metre from his middle
            }
        }
        CHECK(worst < 0.5f);
        for (float x = -mouth; x <= mouth; x += 0.1f) {
            CHECK(gap({x, 1.0f, -0.4f}) == 0.0f);
        }
        for (float z = 0.55f; z < nine::kCreviceOut; z += 0.1f) { // where the Hellhound comes free
            CHECK(gap({0.0f, 1.0f, z}) > 0.75f);
        }
    }
}
