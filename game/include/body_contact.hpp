#pragma once

#include "tuning.hpp"

#include "nu/math/math.hpp"

#include <span>

namespace nine {

/// An enemy's body as he walks into it. Heavy ones (Brutes, Wardens) stand like stone: he slides round them. Light ones
/// (Imps, Hellhounds) only slow him a little and are shouldered aside, so that no swarm, however thick, can hold him.
struct BodyContact {
    nu::Vec2 at{0.0f};
    float reach = 1.0f; ///< From middle to middle when the two touch.
    bool heavy = false;
};

[[nodiscard]] inline bool isHeavy(float knockback, const BodyTuning& tuning) {
    return knockback <= tuning.heavyKnockback;
}

/// What is left of the velocity he wants, among these bodies. Inside a heavy one it carries him out, never at a jump.
[[nodiscard]] nu::Vec2 walkAmong(nu::Vec2 at, nu::Vec2 velocity, std::span<const BodyContact> bodies, const BodyTuning& tuning, float dt);

/// How far a body he overlaps gives way in this tick. A light one goes aside from the way he is `moving`, as fast as he
/// comes; a heavy one takes back its own steps, no more, so it cannot pin him to a wall and he cannot push it.
[[nodiscard]] nu::Vec2 giveWay(const BodyContact& body, nu::Vec2 him, nu::Vec2 moving, const BodyTuning& tuning, float dt);

} // namespace nine
