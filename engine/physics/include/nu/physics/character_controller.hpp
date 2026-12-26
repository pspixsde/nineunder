#pragma once

#include "nu/math/math.hpp"
#include "nu/physics/physics_world.hpp"

#include <cstdint>
#include <functional>
#include <memory>

namespace nu {

struct CharacterDesc {
    float radius = 0.4f;
    float halfHeight = 0.5f;
    float moveSpeed = 7.0f;
    float jumpSpeed = 8.0f;
    Vec3 initialPosition{0.0f, 2.0f, 0.0f};
};

/// Which bodies a character may step up onto and stand on, by their user data. All the others are walls to it, however
/// low they are: it goes round them, and slides off if it comes down on one.
using FootholdFilter = std::function<bool(uint64_t userData)>;

/// Changes the way a character wants to go before the world stops it: walls still hold whatever comes back.
using VelocityFilter = std::function<Vec3(const Vec3& velocity, float dt)>;

class CharacterController {
public:
    CharacterController();
    ~CharacterController();

    void init(PhysicsWorld& world, const CharacterDesc& desc = {});
    void shutdown();

    /// wishDir is XZ movement in world space (already camera-relative), jump edge-triggered.
    void update(float dt, const Vec3& wishDir, bool jump);

    void setPosition(const Vec3& position);
    void setMoveSpeedMultiplier(float multiplier);
    /// Every body is a foothold until this is set.
    void setFoothold(FootholdFilter filter);
    void setVelocityFilter(VelocityFilter filter);

    [[nodiscard]] Vec3 position() const;
    [[nodiscard]] Vec3 velocity() const;
    [[nodiscard]] bool onGround() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace nu
