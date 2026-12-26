#pragma once

// The den and the two short scenes at the wall, as plain functions of time: which camera, how dark, how much of the vale is
// left, how fast he walks. GameApp (game_cutscene.cpp) plays them.

#include "den_chains.hpp"
#include "nu/math/math.hpp"

namespace nine {

enum class CutsceneKind {
    Bridge,  ///< The second toll chain has gone: the drawbridge comes down.
    Wardens, ///< Two Wardens emerge from the den.
    Gate, ///< The arena is cleared: the gate goes down, wherever he stands.
    Vale  ///< He steps through it: Sun-Glint Vale, until there is no vale.
};

struct ShotPose {
    nu::Vec3 eye{0.0f};
    float yaw = -90.0f; ///< Degrees, as nu::Camera.
    float pitch = 0.0f;
    float fov = 55.0f;
};

/// Camera at `eye` looking at `target`.
[[nodiscard]] ShotPose lookFrom(const nu::Vec3& eye, const nu::Vec3& target, float fov);
/// From a (0) to b (1), turning the short way round.
[[nodiscard]] ShotPose mixPose(const ShotPose& a, const ShotPose& b, float t);

struct CutsceneFrame {
    ShotPose pose{};
    float own = 0.0f;   ///< 1: the picture is still (or again) his own camera's; between: on the way.
    float black = 0.0f; ///< Fade to black, 0..1.
    float bars = 1.0f;  ///< Letterbox, 0..1.
    float title = 0.0f; ///< The banner, 0..1.
    float titleY = 0.70f; ///< Of the screen's height.
};

inline constexpr float kSceneSkipDelay = 0.6f; ///< Seconds before a key skips: one still held from the fight can't.
inline constexpr float kSceneFade = 0.3f;      ///< To black, before a cut.

// ---- The drawbridge ------------------------------------------------------------------------------
// With both chains cut only the pawls of the drums still hold the leaf. They slip a notch, strain, and shear.
inline constexpr float kBridgeLength = 8.8f;
inline constexpr float kBridgeSlips = 1.2f;       ///< The drums' pawls slip a tooth,
inline constexpr float kBridgeSlipSeconds = 0.26f; ///< and hold it once more after this long.
inline constexpr float kBridgeLetsGo = 2.3f;
inline constexpr float kBridgeLandsAt = 5.13f; ///< As long as it falls (bridgeDown).
inline constexpr float kBridgeCut = 3.5f;      ///< From the drum to the far bank: it comes down toward us.
inline constexpr float kBridgeUpright = 1.52f; ///< Radians from lying to standing: it leans on its chains a little.
/// How far down it is at `t`: 0 upright .. 1 across, with the bounces.
[[nodiscard]] float bridgeDown(float t);
/// Whether the drums turn at `t` (bridge_chain.hpp).
[[nodiscard]] bool bridgeDrumsRun(float t);
/// `hinge`: the foot of the bridge; `across`: the way it falls (unit length).
[[nodiscard]] CutsceneFrame bridgeSceneFrame(float t, const nu::Vec3& hinge, const nu::Vec3& across);

// ---- The den -----------------------------------------------------------------------------------
inline constexpr float kDenLength = kSceneFade + kEmergeSeconds + kTwinBehind;
inline constexpr float kWardenFall = 2.8f; ///< The last death clip, before the gate scene.
/// How far each twin is into his clip (den_chains.hpp): he sets off as the picture cuts to the den.
[[nodiscard]] float emergeTime(float t, bool second);
[[nodiscard]] CutsceneFrame denSceneFrame(float t, const nu::Vec3& mouth, const nu::Vec3& facing);

// ---- The gate opens ----------------------------------------------------------------------------
inline constexpr float kGateBreath = 1.1f; ///< Seconds after the last kill before the picture leaves him.
inline constexpr float kGateMoves = 0.2f;  ///< It is moving before the picture is back.

/// The scene ends in black; his own view fades in after it, exactly as he left it.
[[nodiscard]] float gateSceneLength(float gateOpenSeconds);
/// `gate`: the foot of the closed gate's middle.
[[nodiscard]] CutsceneFrame gateSceneFrame(float t, const nu::Vec3& gate, float gateOpenSeconds);

// ---- Sun-Glint Vale ----------------------------------------------------------------------------
inline constexpr float kValeFrontCut = 5.6f; ///< The picture goes round in front of him,
inline constexpr float kValeTruthCut = 9.6f; ///< and back behind him, to watch it go.
inline constexpr float kValeLength = 18.4f;
inline constexpr float kValeWalkSpeed = 1.5f; ///< m/s

/// His pace at `t`, m/s: from the one he came with down to a walk, and he stops for what stands at the end of the path.
[[nodiscard]] float valeWalkSpeed(float t, float cameAt = kValeWalkSpeed);
/// How far he walks in all, metres (coming at a walk).
[[nodiscard]] float valeWalkLength();
/// How much of the vale is left at `t` (1 .. 0).
[[nodiscard]] float valeSceneLeft(float t);
/// `feet`: where he is now; `frontFeet`: where he was at kValeFrontCut (that camera stands still). `swing`: his own
/// camera looks the same way, so the first shot may move out of it; otherwise it cuts, through black.
[[nodiscard]] CutsceneFrame valeSceneFrame(float t, const nu::Vec3& feet, const nu::Vec3& frontFeet, bool swing);

} // namespace nine
