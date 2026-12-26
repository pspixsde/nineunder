#pragma once

// What the Scavenger Brute does when nobody bothers him, and how he comes at whoever shoots him from afar:
// looking for things to keep, and his coffin held up as a shield. No GPU or physics code, so the tests can run it;
// the game side is game_scavenger.cpp, the clips come from assets/source/character/chr_brute/clips.py.

#include "map_data.hpp"

#include "nu/math/math.hpp"

#include <cmath>
#include <cstdint>
#include <optional>

namespace nine {

// The `scavenge` clip: he reaches for it, it breaks in his hands, he looks at it from one side and the other, and leaves it.
inline constexpr float kScavengeSeconds = 6.4f;
inline constexpr float kScavengeBreak = 1.7f;
inline constexpr float kScavengeReach = 1.22f; ///< Metres from his feet to the middle of what he reaches for.
// The coffin comes round in front of him, and goes back.
inline constexpr float kShieldRaise = 0.5f;
inline constexpr float kShieldLower = 0.45f;
inline constexpr float kShieldCovers = 0.3f; ///< Seconds into the raise from which it is in the way of a shot.
inline constexpr float kShieldArc = 70.0f;   ///< Degrees to either side of his front that it covers.
// Its front as he holds it before him, in metres from his feet.
inline constexpr float kShieldAhead = 1.5f;
inline constexpr float kShieldHalfWidth = 0.55f;
inline constexpr float kShieldTop = 2.4f;

struct Scavenging {
    int prop = -1;      ///< The map object he is after.
    int passedOver = -1; ///< The last one he could not get to.
    float time = -1.0f; ///< Seconds into the clip; < 0: not at it.
    float wait = 1.5f;  ///< Seconds until he looks for the next one, or gives this one up.
    float looked = 0.0f; ///< Seconds he has been looking around: turns his head.
    nu::Vec2 stand{};   ///< Where he walks to.
};

enum class ShieldMove : uint8_t { Down, Raise, Up, Lower };

struct CoffinShield {
    ShieldMove move = ShieldMove::Down;
    float time = 0.0f; ///< Seconds into it.
    float hold = 0.0f; ///< Seconds until he takes it down; every shot that hits him starts them again.

    [[nodiscard]] bool up() const { return move != ShieldMove::Down; }
    /// Does it stop what comes along `dir` at someone who faces `yaw`?
    [[nodiscard]] bool stops(float yaw, const nu::Vec3& dir) const {
        if (move != ShieldMove::Up && !(move == ShieldMove::Raise && time >= kShieldCovers)) {
            return false;
        }
        const float flat = std::sqrt(dir.x * dir.x + dir.z * dir.z);
        return flat > 1.0e-4f && -(dir.x * std::sin(yaw) + dir.z * std::cos(yaw)) / flat >= std::cos(glm::radians(kShieldArc));
    }
    /// How far along `dir` a shot from `from` strikes its front, if it does.
    [[nodiscard]] std::optional<float> struck(const nu::Vec3& feet, float yaw, const nu::Vec3& from, const nu::Vec3& dir) const {
        const nu::Vec3 ahead{std::sin(yaw), 0.0f, std::cos(yaw)};
        const float closing = -glm::dot(dir, ahead);
        if (closing < 1.0e-3f || !stops(yaw, dir)) {
            return std::nullopt;
        }
        const float t = (glm::dot(from - feet, ahead) - kShieldAhead) / closing;
        const nu::Vec3 at = from + dir * t - feet;
        const bool on = t >= 0.0f && at.y >= 0.0f && at.y <= kShieldTop && std::abs(at.x * ahead.z - at.z * ahead.x) <= kShieldHalfWidth;
        return on ? std::optional{t} : std::nullopt;
    }
};

/// What he would like to keep: small enough to pick up, and not a husk with someone in it.
[[nodiscard]] constexpr bool worthKeeping(MapObjectKind kind, int variant) {
    return kind == MapObjectKind::Urn || kind == MapObjectKind::Bones || kind == MapObjectKind::Coffin ||
           (kind == MapObjectKind::Husk && variant != kHuskFull);
}

} // namespace nine
