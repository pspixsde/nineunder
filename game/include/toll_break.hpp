#pragma once

// Breaking a toll stone by hand: he walks up to it, drives his hands in, heats it from inside until it bursts.
// The beats, where he stands and how the pieces fly. No GPU / window code: shared with nu_tests. GameApp's side is
// game_toll_break.cpp, his clip `toll_break` in chr_scoriath/molten/moves.py, the stone kit_toll.py.

#include "nu/math/math.hpp"

#include <algorithm>
#include <cmath>

namespace nine {

// Seconds into the clip (moves.py: TOLL_PLANT, TOLL_SUNK, TOLL_BURST; the others lie between its poses).
inline constexpr float kTollPlant = 0.50f; ///< Both palms hit the stone.
inline constexpr float kTollLeft = 0.82f;  ///< His left hand is in it...
inline constexpr float kTollRight = 1.02f; ///< ...and his right.
inline constexpr float kTollSunk = 1.22f;  ///< In to the wrists.
inline constexpr float kTollSwell = 1.42f; ///< It begins to come apart round his hands.
inline constexpr float kTollBurst = 2.45f;
inline constexpr float kTollFree = 3.36f;  ///< He can move and fight again (the clip is fading out).

inline constexpr float kTollFace = 1.16f;  ///< Metres from him to the side of the stone he puts his hands on (TOLL_FACE)...
inline constexpr float kTollHalf = 0.845f; ///< ...and from there to its middle, as high as his hands (kit_toll.py).
inline constexpr float kTollReach = 1.55f; ///< How far he may be from where he will stand.
inline constexpr float kTollWalk = 4.6f;   ///< m/s on the way there...
inline constexpr float kTollWalkMost = 0.8f; ///< ...and for how many seconds at most: then he begins from where he is.
inline constexpr float kTollSpread = 0.085f; ///< Metres its pieces have moved apart when it bursts.

/// The one he is breaking (PlayerCombat::toll).
struct TollBreak {
    int object = -1;               ///< Map object, -1: none.
    float time = -1.0f;            ///< Into the clip; negative while he still walks up to it.
    float walked = 0.0f;           ///< Seconds of that walk.
    int side = 0;                  ///< Which of its four sides he stands at (tollSide).
    nu::Vec3 dir{0.0f, 0.0f, 1.0f}; ///< Flat, from him to the stone.
    nu::Vec3 stand{0.0f};          ///< Where he stands (x, z).
    float speed = 0.0f;            ///< On the way there, m/s.

    [[nodiscard]] bool active() const { return object >= 0; }
    [[nodiscard]] bool working() const { return active() && time >= 0.0f; }
};

[[nodiscard]] inline float tollRamp(float t, float from, float to) {
    const float x = std::clamp((t - from) / (to - from), 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

/// Outward from side 0..3 of a stone turned by `yaw` radians: +z, +x, -z, -x of its own space.
[[nodiscard]] inline nu::Vec3 tollSide(int side, float yaw) {
    const float a = yaw + 1.5707963f * static_cast<float>(side);
    return {std::sin(a), 0.0f, std::cos(a)};
}

/// How hot it is inside, 0..1.
[[nodiscard]] inline float tollHeat(float time) {
    return time >= kTollBurst ? 1.0f : 0.45f * tollRamp(time, kTollPlant + 0.1f, kTollSwell) + 0.55f * tollRamp(time, kTollSwell - 0.2f, kTollBurst);
}

/// How far the cracks glow on the side `turns` quarter turns away from him (0..2), in ring 0..2 from the middle of that
/// side outward: they run from his hands round to the back.
[[nodiscard]] inline float tollCrack(float time, int turns, int ring) {
    const float from = kTollLeft - 0.05f + 0.18f * static_cast<float>(ring) + 0.20f * static_cast<float>(turns);
    return tollRamp(time, from, from + 0.36f) * (0.55f + 0.45f * tollHeat(time));
}

/// How far its pieces have come apart, 0..1.
[[nodiscard]] inline float tollSwell(float time) {
    const float x = std::clamp((time - kTollSwell) / (kTollBurst - kTollSwell), 0.0f, 1.0f);
    return x * std::sqrt(x);
}

/// Where a piece whose middle sits at `center` (the stone's own space) has moved to by then.
[[nodiscard]] inline nu::Vec3 tollShift(const nu::Vec3& center, float swell) {
    const nu::Vec3 out{center.x, 0.45f * (center.y - 0.9f), center.z};
    const float off = glm::length(out);
    return off > 0.01f ? out * (kTollSpread * swell / std::max(off, 0.35f)) : nu::Vec3{0.0f};
}

/// How far the picture has gone round to his side: back behind him by the time he is free.
[[nodiscard]] inline float tollView(float time) {
    return tollRamp(time, 0.0f, 0.75f) * (1.0f - tollRamp(time, kTollBurst + 0.42f, kTollFree));
}

/// How a piece of it flies. `out`: from its middle to the piece; `size`: half the piece's longest side, both in metres;
/// `him`: the flat way from the stone to him, length 1; `chance`: three numbers from -1 to 1. On all sides, but round him.
[[nodiscard]] inline nu::Vec3 tollBurst(const nu::Vec3& out, float size, const nu::Vec3& him, const nu::Vec3& chance) {
    nu::Vec3 away = nu::Vec3{out.x, 0.0f, out.z} + nu::Vec3{chance.x, 0.0f, chance.z} * 0.30f;
    away = glm::length(away) > 0.05f ? glm::normalize(away) : -him;
    constexpr float kPast = 0.60f; // the cosine of what goes by his shoulders
    if (const float at = glm::dot(away, him); at > kPast) {
        nu::Vec3 aside = away - him * at;
        aside = glm::length(aside) > 1.0e-3f ? glm::normalize(aside) : nu::Vec3{him.z, 0.0f, -him.x} * (chance.x < 0.0f ? -1.0f : 1.0f);
        away = him * kPast + aside * std::sqrt(1.0f - kPast * kPast);
    }
    const float light = std::clamp(0.34f / std::max(size, 0.02f), 0.70f, 1.35f); // the big ones are heavy
    const float speed = (6.6f + 2.8f * chance.y) * light;
    const float up = (4.9f + 1.4f * chance.x * chance.z + 1.8f * chance.z + 1.1f * std::clamp(out.y, -0.8f, 1.6f)) * std::min(light, 1.15f);
    return away * speed + nu::Vec3{0.0f, std::max(1.2f, up), 0.0f};
}

} // namespace nine
