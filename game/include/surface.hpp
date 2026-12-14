#pragma once

// What a physics body is made of: picks the impact sound and effect when a shot hits it
// (PLAYTEST #5a), and lets shots, the aim ray and the camera pass through invisible walls.
// Stored in the body's user data (nu::PhysicsWorld::setUserData).

#include <cstdint>

namespace nine {

enum class Surface : uint8_t {
    Stone,     ///< Ground, terraces, walls, columns, ruins (also any body without user data).
    Wood,      ///< The gate.
    Iron,      ///< Cages, braziers.
    Bone,      ///< Bone piles.
    Ink,       ///< Ink pools and Inkin.
    Invisible, ///< Keeps Scoriath on the island; nothing else hits it.
    Count
};

[[nodiscard]] constexpr uint64_t surfaceUserData(Surface surface) {
    return static_cast<uint64_t>(surface) + 1u; // 0 stays "no user data"
}

[[nodiscard]] constexpr Surface surfaceFromUserData(uint64_t userData) {
    if (userData == 0u || userData > static_cast<uint64_t>(Surface::Count)) {
        return Surface::Stone;
    }
    return static_cast<Surface>(userData - 1u);
}

/// For PhysicsWorld::raycast: everything solid except the invisible walls.
[[nodiscard]] inline bool blocksShots(uint64_t userData) {
    return surfaceFromUserData(userData) != Surface::Invisible;
}

} // namespace nine
