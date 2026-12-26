#pragma once

// What a physics body is made of: picks the impact sound and effect when a shot hits it
// (PLAYTEST #5a), and lets shots, the aim ray and the camera pass through invisible walls.
// Stored in the body's user data (nu::PhysicsWorld::setUserData).

#include <cstddef>
#include <cstdint>

namespace nine {

enum class Surface : uint8_t {
    Stone,     ///< Ground, terraces, walls, columns, ruins (also any body without user data).
    Wood,      ///< The gate, mooring posts.
    Iron,      ///< Cages, braziers.
    Bone,      ///< Bone piles.
    Ink,       ///< Ink pools, the ink fall and Inkin.
    Clay,      ///< Urns.
    Dark,      ///< Deep inside the Wardens' den: it swallows a shot, but it is not wet.
    Invisible, ///< Keeps Scoriath on the island; nothing else hits it.
    Count
};

/// What a body stops. Scenery comes as a pair: the triangles you see for shots, and a plain
/// shape around them for walking and the camera.
enum class BodyUse : uint8_t {
    All,
    Shots,    ///< Shots, the aim ray and the spit's arc only (add these bodies as not solid).
    Movement, ///< Walking and the camera only: another body stands in for shots.
    Backdrop, ///< Shots and the camera: the rocks past the ground's edge, where nobody walks (not solid either).
};

/// `object`: which placed map object the body belongs to, if a hit should find it again.
inline constexpr size_t kNoObject = static_cast<size_t>(-1);

[[nodiscard]] constexpr uint64_t surfaceUserData(Surface surface, BodyUse use = BodyUse::All, size_t object = kNoObject) {
    return (static_cast<uint64_t>(surface) + 1u) | (static_cast<uint64_t>(use) << 8u) | // 0 stays "no user data"
           (static_cast<uint64_t>(object + 1u) << 16u);
}

/// Index into the map's objects, -1 for everything else.
[[nodiscard]] constexpr int objectFromUserData(uint64_t userData) {
    return static_cast<int>((userData >> 16u) & 0xFFFFu) - 1;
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
    return bodyUseFromUserData(userData) != BodyUse::Shots && bodyUseFromUserData(userData) != BodyUse::Backdrop;
}

/// What Scoriath may step up onto: the ground, stairs, the rim of a pool. Placed props are not: he goes round them.
[[nodiscard]] inline bool isFoothold(uint64_t userData) {
    return objectFromUserData(userData) < 0;
}

/// What the camera stays in front of.
[[nodiscard]] inline bool blocksCamera(uint64_t userData) {
    return surfaceFromUserData(userData) != Surface::Invisible && bodyUseFromUserData(userData) != BodyUse::Shots;
}

} // namespace nine
