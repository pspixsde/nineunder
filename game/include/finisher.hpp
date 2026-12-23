#pragma once

// The finisher: a badly hurt Imp within reach can be torn apart by hand, which gives Scoriath HP back.
// Who can be finished, the beats of the paired clips and the HP trickle. No GPU / window code: shared
// with nu_tests. GameApp's side is game_finisher.cpp.

#include "enemy.hpp"
#include "tuning.hpp"

#include <functional>
#include <span>

namespace nine {

// Beats of his `finisher` clip and the Imp's `finished` clip, seconds (FINISHER_* in
// chr_scoriath/molten/clips.py; the Imp's half is solved to his in chr_imp/finished.py).
inline constexpr float kFinisherGrab = 0.20f;  ///< His left hand closes on its throat: the charge ends here.
inline constexpr float kFinisherBlow = 0.72f;  ///< The right claw goes through its chest: it dies.
inline constexpr float kFinisherRip = 1.02f;   ///< The claw is out; the swing down begins.
inline constexpr float kFinisherSlam = 1.26f;  ///< It hits the ground.
inline constexpr float kFinisherLetGo = 1.36f; ///< From here on it lies where it fell.
inline constexpr float kFinisherFree = 1.76f;  ///< He can move and fight again (the clip is fading out).
inline constexpr float kFinisherSeconds = 1.9f;
/// Metres between his feet and the Imp's when he takes hold of it.
inline constexpr float kFinisherGap = 1.28f;
/// What his left hand closes on, in the hand joint, and the same point on the Imp, bind pose.
inline constexpr nu::Vec3 kFinisherGrip{-0.045f, -0.175f, 0.045f};
inline constexpr nu::Vec3 kFinisherThroat{0.0f, 1.505f, 0.035f};
/// The Imp may stand at most this far above or below him.
inline constexpr float kFinisherMaxRise = 0.45f;
/// A press a moment too early still counts, for this long (s).
inline constexpr float kFinisherPress = 0.2f;
/// And at most this far off his aim (cosine).
inline constexpr float kFinisherMinAim = 0.55f;

/// The finisher in progress (PlayerCombat::finisher).
struct Finisher {
    int target = -1;               ///< enemies_ index, -1: none.
    float time = 0.0f;             ///< Into the clips.
    bool killed = false;           ///< The blow has landed.
    nu::Vec3 dir{0.0f, 0.0f, 1.0f}; ///< Flat, from him to the Imp.
    nu::Vec3 stand{0.0f};          ///< Where the charge ends (x, z).
    nu::Vec3 from{0.0f};           ///< Where the Imp stood...
    float fromYaw = 0.0f;          ///< ...and which way it faced.
    float speed = 0.0f;            ///< Of the charge, m/s.

    [[nodiscard]] bool active() const { return target >= 0; }
};

/// HP on its way back to him.
struct Regen {
    float left = 0.0f;
    float rate = 0.0f; ///< HP per second.

    /// What arrives in this step.
    float step(float dt);
};

/// Alive, out of the ink, an Imp, and hurt enough. Such Imps glow.
[[nodiscard]] bool finisherWeak(const Enemy& enemy, const FinisherTuning& tuning);

/// The Imp a press would finish, or -1: the weak one nearest to him and his aim (`aim` flat, unit) within
/// reach. `clear` says whether nothing stands between them; it is asked last.
[[nodiscard]] int pickFinisherTarget(std::span<const Enemy> enemies, const nu::Vec3& feet, const nu::Vec3& aim,
                                     const FinisherTuning& tuning, const std::function<bool(const Enemy&)>& clear);

/// HP one finisher gives back.
[[nodiscard]] Regen finisherHeal(float maxHp, const FinisherTuning& tuning);

/// How far the camera has swung to the side, 0..1. Back behind him by the time he is free, so his aim never
/// differs from the picture.
[[nodiscard]] float finisherView(float time);

} // namespace nine
