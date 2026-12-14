#pragma once

// Gameplay constants shared by the GameApp source files. The tunable ones move to
// assets/data/tuning.json in v0.8.0 (Stage 3); camera / intro / layout stay here.

#include "arena_dressing.hpp"
#include "arena_greybox.hpp"
#include "player_body.hpp"

namespace nine {


inline constexpr float kFireballSpeed = 36.0f; // was 28: read as sluggish (PLAYTEST #8)
inline constexpr float kFireballLifetime = 3.0f;
inline constexpr float kImpRadius = 0.55f;
inline constexpr float kImpHalfHeight = 0.9f;
inline constexpr float kHitFlashDuration = 0.18f;
inline constexpr float kImpRoamSpeed = 1.7f;
inline constexpr float kImpChaseSpeed = 4.6f;
inline constexpr float kImpRetreatSpeed = 2.1f;
inline constexpr float kImpDesiredRange = 7.5f;
inline constexpr float kImpAttackRange = 11.0f;
inline constexpr float kImpAttackInterval = 1.35f;
inline constexpr float kImpWindupDuration = 0.45f;
inline constexpr float kImpWindupFlashDuration = 0.45f;
inline constexpr float kImpSpitSpeed = 24.0f;
inline constexpr float kImpSpitGravity = 16.0f;
inline constexpr float kImpSpitDamage = 40.0f;
inline constexpr float kMeleeRange = 3.0f; // reach of a 2.3 m body (was 2.6 at 1.8 m)
inline constexpr float kMeleeHalfAngleCos = 0.25f;
inline constexpr float kMeleeDamage = 100.0f;
inline constexpr float kMeleeKnockback = 3.2f;
inline constexpr float kDashDistance = 6.9f;
inline constexpr float kScorchDuration = 3.0f;
inline constexpr float kScorchDps = 10.0f;
inline constexpr float kScorchTickInterval = 0.5f;
inline constexpr float kBarrierDuration = 4.0f;
inline constexpr float kUltDuration = 10.0f;
inline constexpr float kUltFireInterval = 0.12f;
inline constexpr float kUltReloadDuration = 0.65f;
inline constexpr float kUltFireDamage = 80.0f;
inline constexpr float kBurnDuration = 2.0f;
inline constexpr float kBurnDps = 10.0f;
inline constexpr float kBurnTickInterval = 0.5f;
inline constexpr float kLowHpThreshold = 0.25f;
inline constexpr float kHitstopLight = 0.035f;
inline constexpr float kHitstopHeavy = 0.055f;
inline constexpr float kCameraKickLight = 0.55f;
inline constexpr float kCameraKickHeavy = 1.1f;
inline constexpr float kDashSpeedBuffDuration = 2.0f;
inline constexpr float kDashSpeedBuffMul = 1.5f;
inline constexpr float kBarrierNovaDamage = 50.0f;
inline constexpr float kBarrierNovaRadius = 4.6f;
inline constexpr float kBarrierNovaKnockback = 4.0f;
inline constexpr float kNextLevelRadius = 1.6f;
inline constexpr int kMinorSkillCost = 2;
inline constexpr float kCameraDistance = 6.0f;
inline constexpr float kCameraPitch = -12.0f; // near eye level: the arena reads full-size, not as a diorama
inline constexpr float kCameraFov = 55.0f;
inline constexpr float kCameraShoulder = 0.55f;
inline constexpr float kIntroDuration = 8.0f;
inline constexpr float kIntroLieTime = 2.8f; // he lies still this long, then gets up (wake clip at 0.6x)
inline constexpr float kIntroCameraTime = 6.8f;
inline constexpr float kIntroSkipDelay = 0.6f;      // a key still held from the menu can't skip
inline constexpr float kIntroAbilityLockout = 0.4f; // after the intro: no ability from the skip key
inline constexpr float kIntroStartDistance = 15.0f;
inline constexpr float kIntroStartPitch = -1.5f; // low over the water
inline constexpr float kAimMaxDistance = 60.0f;
inline constexpr float kSpawnGroundClearance = kSpawnLandingTop * kArenaScaleV2 + 0.005f; // on the landing slab's collider
inline constexpr int kMajorSkillCost = 5;

} // namespace nine
