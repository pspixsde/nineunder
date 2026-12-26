// What Scoriath may step up onto: the ground, its stairs and the low rim of a pool, never a prop.
#include "map_data.hpp"
#include "player_body.hpp"
#include "procgen.hpp"
#include "props.hpp"
#include "surface.hpp"

#include "nu/physics/character_controller.hpp"
#include "nu/physics/physics_world.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

constexpr float kDt = 1.0f / 60.0f;
constexpr float kRun = nine::kPlayerRunSpeed;

struct Stage {
    nu::PhysicsWorld physics;
    nu::CharacterController him;

    Stage() {
        physics.init();
        physics.addPlane({0.0f, 0.0f, 0.0f}, 80.0f);
        nu::CharacterDesc desc;
        desc.radius = nine::kPlayerCapsuleRadius;
        desc.halfHeight = nine::kPlayerCapsuleHalfHeight;
        desc.moveSpeed = kRun;
        him.init(physics, desc);
        him.setFoothold(nine::isFoothold);
    }
    void enter(const nu::Vec3& feet) {
        him.setPosition(feet + nu::Vec3{0.0f, nine::kPlayerFootOffset + 0.03f, 0.0f});
        for (int i = 0; i < 8; ++i) {
            him.update(kDt, nu::Vec3{0.0f}, false);
        }
    }
    [[nodiscard]] float feet() const { return him.position().y - nine::kPlayerFootOffset; }
    /// The highest his feet get in `seconds` along `dir`, at `speed` times his run.
    float walk(const nu::Vec3& dir, float seconds, float speed = 1.0f) {
        him.setMoveSpeedMultiplier(speed);
        float top = feet();
        for (int i = 0; i < static_cast<int>(seconds / kDt); ++i) {
            him.update(kDt, dir, false);
            top = std::max(top, feet());
        }
        return top;
    }
};

/// Returns how far it reaches from its middle.
float place(nu::PhysicsWorld& physics, const nine::MapObject& obj, std::vector<nu::PhysicsBodyId>& bodies) {
    float reach = 0.0f;
    std::vector<nine::PropCollider> parts;
    nine::appendPropColliders(obj, parts);
    for (const nine::PropCollider& c : parts) {
        const nu::PhysicsBodyId id = c.round ? physics.addCylinder(c.halfExtents.y, c.halfExtents.x, c.center)
                                : physics.addBox(c.halfExtents, c.center, nine::procgen::yawQuat(c.yaw), true);
        physics.setUserData(id, nine::surfaceUserData(nine::propSurface(obj.kind), nine::BodyUse::Movement, 3));
        bodies.push_back(id);
        reach = std::max(reach, glm::length(nu::Vec2{c.center.x, c.center.z}) + glm::length(nu::Vec2{c.halfExtents.x, c.halfExtents.z}));
    }
    return reach;
}

} // namespace

TEST_CASE("footholds: he goes round every prop, whatever it is and however he comes at it") {
    Stage s;
    for (int k = 0; k < static_cast<int>(nine::MapObjectKind::Count); ++k) {
        const auto kind = static_cast<nine::MapObjectKind>(k);
        if (!nine::isPropKind(kind)) {
            continue;
        }
        for (int variant = 0; variant < 3; ++variant) {
            for (const float scale : {0.7f, 1.0f, 1.35f}) {
                nine::MapObject obj{};
                obj.kind = kind;
                obj.variant = variant;
                obj.scale = scale;
                obj.yaw = 25.0f;
                std::vector<nu::PhysicsBodyId> bodies;
                const float from = place(s.physics, obj, bodies) + 0.8f;
                if (bodies.empty()) {
                    continue; // bones: he walks over them
                }
                for (const float speed : {0.4f, 1.0f, 26.0f / 7.0f}) { // in ink, at a run, in a dash
                    for (const float aside : {-0.9f, -0.5f, -0.2f, 0.0f, 0.35f, 0.7f}) {
                        for (const float way : {0.0f, 1.1f, 2.6f, 4.4f}) {
                            const nu::Vec3 dir{std::sin(way), 0.0f, std::cos(way)};
                            s.enter(dir * -from + nu::Vec3{dir.z, 0.0f, -dir.x} * aside);
                            const float top = s.walk(dir, (from + 1.0f) / (kRun * speed), speed);
                            CAPTURE(nine::mapObjectKindName(kind));
                            CAPTURE(variant);
                            CAPTURE(scale);
                            CAPTURE(speed);
                            CAPTURE(aside);
                            CAPTURE(way);
                            CHECK(top < 0.06f);
                        }
                    }
                }
                for (nu::PhysicsBodyId& id : bodies) {
                    s.physics.removeBody(id);
                }
            }
        }
    }
}

TEST_CASE("footholds: stairs and the rim of a pool still carry him") {
    Stage s;
    for (int k = 0; k < 6; ++k) { // the tallest step the terrain has
        const float top = 0.36f * static_cast<float>(k + 1);
        const auto id = s.physics.addBox({3.0f, top * 0.5f, 0.35f}, {0.0f, top * 0.5f, 2.0f + 0.7f * static_cast<float>(k)}, true);
        s.physics.setUserData(id, nine::surfaceUserData(nine::Surface::Stone));
    }
    for (const float way : {0.0f, 0.6f, -0.6f}) {
        s.enter({-2.0f * std::sin(way), 0.0f, 0.0f});
        s.walk({std::sin(way), 0.0f, std::cos(way)}, 0.8f);
        CHECK(s.feet() > 1.4f);
    }
    // An urn on the way up is still an urn.
    nine::MapObject urn{};
    urn.kind = nine::MapObjectKind::Urn;
    urn.variant = 1;
    urn.position = {0.9f, 0.0f, 1.3f};
    std::vector<nu::PhysicsBodyId> bodies;
    place(s.physics, urn, bodies);
    s.enter({0.6f, 0.0f, 0.0f});
    s.walk({0.0f, 0.0f, 1.0f}, 1.2f);
    CHECK(s.feet() > 1.4f);

    const auto rim = s.physics.addBox({3.0f, 0.15f, 0.23f}, {0.0f, 0.15f, -4.0f}, true);
    s.physics.setUserData(rim, nine::surfaceUserData(nine::Surface::Stone));
    s.enter({0.0f, 0.0f, -2.0f});
    s.walk({0.0f, 0.0f, -1.0f}, 0.8f);
    CHECK(s.him.position().z < -6.0f);
}

TEST_CASE("footholds: he does not stay on a prop he comes down on") {
    for (const auto kind : {nine::MapObjectKind::Urn, nine::MapObjectKind::Coffin, nine::MapObjectKind::Husk, nine::MapObjectKind::Ruin}) {
        Stage s;
        nine::MapObject obj{};
        obj.kind = kind;
        obj.scale = 1.0f;
        std::vector<nu::PhysicsBodyId> bodies;
        place(s.physics, obj, bodies);
        s.him.setPosition({0.05f, 3.0f + nine::kPlayerFootOffset, 0.0f});
        s.walk(nu::Vec3{0.0f}, 2.0f);
        CAPTURE(nine::mapObjectKindName(kind));
        CHECK(s.feet() < 0.06f);
    }
}
