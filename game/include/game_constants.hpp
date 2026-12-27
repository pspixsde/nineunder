#pragma once

// Presentation and layout constants shared by the GameApp source files (camera, intro, aim).
// Gameplay numbers live in assets/data/tuning.json (tuning.hpp).

#include "arena_dressing.hpp"
#include "arena_greybox.hpp"
#include "player_body.hpp"

namespace nine {

inline constexpr float kNextLevelRadius = 1.6f;
inline constexpr float kGateClear = 0.85f; // how far open the gate is (0..1) when its top is under the sill
inline constexpr float kCameraDistance = 6.0f;
inline constexpr float kCameraPitch = -12.0f; // near eye level: the arena reads full-size, not as a diorama
inline constexpr float kCameraFov = 55.0f;
inline constexpr float kCameraShoulder = 0.55f;
inline constexpr float kIntroDuration = 8.0f;
inline constexpr float kIntroLieTime = 2.2f; // he lies still this long, then gets up (the wake clip, 5.4 s)
inline constexpr float kIntroCameraTime = 6.8f;
inline constexpr float kFallSeconds = 0.75f; // into the ink fall, until it is black
inline constexpr float kIntroSkipDelay = 0.6f;      // a key still held from the menu can't skip
inline constexpr float kIntroAbilityLockout = 0.4f; // after the intro: no ability from the skip key
inline constexpr float kIntroStartDistance = 15.0f;
inline constexpr float kIntroStartPitch = -1.5f; // low over the water
inline constexpr float kAimMaxDistance = 80.0f;
/// The lava wave and the barrier nova reach enemies at most this far above or below the ground
/// they roll over / his feet.
inline constexpr float kReachHeight = 1.6f;
inline constexpr size_t kMaxShards = 900; ///< Pieces of broken props: all of Arena I's cages, and what else is flying.
/// The lava wave starts this far in front of his feet (where his hands meet the ground).
inline constexpr float kLavaWaveStart = 0.6f;
/// Seconds the lava wave's path glows after the crest stops.
inline constexpr float kLavaWaveCool = 3.2f;
/// A shot into the dark of a den: for so long it is still seen, dwindling, at this speed (m/s).
inline constexpr float kSwallowTime = 0.3f;
inline constexpr float kSwallowSpeed = 4.5f;
/// Seconds the "LEVEL n" toast stays up after a level-up.
inline constexpr float kLevelToastSeconds = 3.2f;

} // namespace nine
