#pragma once

// What a physics body is made of: picks the impact sound and effect when a shot hits it
// (PLAYTEST #5a), and lets shots, the aim ray and the camera pass through invisible walls.
// Stored in the body's user data (nu::PhysicsWorld::setUserData).

#include <cstdint>

namespace nine {

enum class Surface : uint8_t {
    Stone,     ///< Ground, terraces, walls, columns, ruins (also any body without user data).
    Wood,      ///< The gate, mooring posts.
    Iron,      ///< Cages, braziers.
    Bone,      ///< Bone piles.
    Ink,       ///< Ink pools, the ink fall and Inkin.
    Invisible, ///< Keeps Scoriath on the island; nothing else hits it.
    Count
};

/// What a body stops. Scenery comes as a pair: the triangles you see for shots, and a plain
/// shape around them for walking and the camera.
enum class BodyUse : uint8_t {
    All,
    Shots,    ///< Shots, the aim ray and the spit's arc only (add these bodies as not solid).
    Movement, ///< Walking and the camera only: another body stands in for shots.
};

[[nodiscard]] constexpr uint64_t surfaceUserData(Surface surface, BodyUse use = BodyUse::All) {
    return (static_cast<uint64_t>(surface) + 1u) | (static_cast<uint64_t>(use) << 8u); // 0 stays "no user data"
}

[[nodiscard]] constexpr Surface surfaceFromUserData(uint64_t userData) {
    const uint64_t surface = userData & 0xFFu;
    if (surface == 0u || surface > static_cast<uint64_t>(Surface::Count)) {
        return Surface::Stone;
    }
    return static_cast<Surface>(surface - 1u);
}

[[nodiscard]] constexpr BodyUse bodyUseFromUserData(uint64_t userData) {
    return static_cast<BodyUse>((userData >> 8u) & 0xFFu);
}

// Filters for PhysicsWorld::raycast.

/// What a shot hits: everything you can see.
[[nodiscard]] inline bool blocksShots(uint64_t userData) {
    return surfaceFromUserData(userData) != Surface::Invisible && bodyUseFromUserData(userData) != BodyUse::Movement;
}

/// What stops a body: the invisible walls too.
[[nodiscard]] inline bool blocksMovement(uint64_t userData) {
    return bodyUseFromUserData(userData) != BodyUse::Shots;
}

/// What the camera stays in front of.
[[nodiscard]] inline bool blocksCamera(uint64_t userData) {
    return surfaceFromUserData(userData) != Surface::Invisible && blocksMovement(userData);
}

} // namespace nine
