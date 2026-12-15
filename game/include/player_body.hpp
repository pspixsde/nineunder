#pragma once

// Scoriath's body size: one place for the physics capsule, hit volume and model placement.
// Scale contract (docs/LEVELS.md): Scoriath 2.3 m; Imps and other former humans ~1.8 m.

namespace nine {

inline constexpr float kPlayerHeight = 2.3f;
inline constexpr float kPlayerCapsuleRadius = 0.5f;
/// Half height of the capsule's cylinder part (Jolt convention): total = 2 * (half + radius).
inline constexpr float kPlayerCapsuleHalfHeight = kPlayerHeight * 0.5f - kPlayerCapsuleRadius;
/// character().position() is the capsule centre; the feet are this far below it.
inline constexpr float kPlayerFootOffset = kPlayerHeight * 0.5f;
/// Run speed (m/s); the character controller's base move speed.
inline constexpr float kPlayerRunSpeed = 7.0f;
/// Height of the shoulders above the capsule centre (casts, camera pivot).
inline constexpr float kPlayerShoulderAboveCenter = 0.72f;

} // namespace nine
