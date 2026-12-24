#pragma once

// The finisher: a badly hurt Imp or Hellhound within reach can be killed by hand, which gives Scoriath HP back.
// Who can be finished, the beats of the paired clips and the HP trickle. No GPU / window code: shared
// with nu_tests. GameApp's side is game_finisher.cpp.

#include "enemy.hpp"
#include "tuning.hpp"

#include <functional>
#include <span>
#include <string_view>

namespace nine {

/// One finisher: a pair of clips made for each other, and their beats in seconds.
struct FinisherMove {
    std::string_view clip;  ///< His; the victim's is `finished`.
    float grab = 0.0f;      ///< His left hand closes on it: the charge ends here.
    float ground = 0.0f;    ///< It is driven into the ground.
    float blow = 0.0f;      ///< The right claw goes in: it dies.
    float rip = 0.0f;       ///< The claw is out.
    float letGo = 0.0f;     ///< From here on it lies where it fell.
    float free = 0.0f;      ///< He can move and fight again (the clip is fading out).
    float seconds = 0.0f;   ///< The victim's clip.
    float gap = 0.0f;       ///< Metres between his feet and the victim's when he takes hold of it.
    float maxRise = 0.0f;   ///< It may stand at most this far above or below him.
    float lift = 1.0f;      ///< How much of its height his hand decides; the ground has the rest.
    float handUntil = 0.0f; ///< From here to `groundFrom` the ground takes all of it back.
    float groundFrom = 0.0f;
    nu::Vec3 anchor{0.0f};  ///< What his hand closes on, bind pose, in `anchorJoint`...
    nu::Vec3 core{0.0f};    ///< ...and where the claw goes in.
    std::string_view anchorJoint;
};

/// The Imp's (FINISHER_* in chr_scoriath/molten/clips.py; its half: chr_imp/finished.py): lifted by the throat,
/// run through, slammed down.
inline constexpr FinisherMove kImpFinisher{
    .clip = "finisher", .grab = 0.20f, .ground = 1.26f, .blow = 0.72f, .rip = 1.02f, .letGo = 1.36f, .free = 1.76f, .seconds = 1.9f,
    .gap = 1.28f, .maxRise = 0.45f, .lift = 1.0f, .handUntil = 1.02f, .groundFrom = 1.26f,
    .anchor = {0.0f, 1.530f, 0.020f}, .core = {0.0f, 1.28f, 0.04f}, .anchorJoint = "spine_03"};
/// The Hellhound's (HOUND_* in chr_scoriath/molten/moves.py; its half: chr_hellhound/flayed/moves.py): the skull is
/// slapped down and held, the fist goes through the nape. Shorter: there is little in it for him.
inline constexpr FinisherMove kHoundFinisher{
    .clip = "finisher_hound", .grab = 0.18f, .ground = 0.34f, .blow = 0.68f, .rip = 0.86f, .letGo = 0.94f, .free = 1.24f, .seconds = 1.65f,
    .gap = 1.55f, .maxRise = 0.30f, .lift = 0.5f, .handUntil = 0.86f, .groundFrom = 0.94f,
    .anchor = {0.0f, 1.38f, 0.70f}, .core = {0.0f, 1.32f, 0.56f}, .anchorJoint = "head"};

[[nodiscard]] constexpr bool hasFinisher(EnemyType type) {
    return type == EnemyType::Imp || type == EnemyType::Hellhound;
}
[[nodiscard]] constexpr const FinisherMove& finisherMove(EnemyType type) {
    return type == EnemyType::Hellhound ? kHoundFinisher : kImpFinisher;
}

/// What his left hand closes on, in the hand joint.
inline constexpr nu::Vec3 kFinisherGrip{-0.045f, -0.175f, 0.045f};
/// A press a moment too early still counts, for this long (s).
inline constexpr float kFinisherPress = 0.2f;
/// And at most this far off his aim (cosine).
inline constexpr float kFinisherMinAim = 0.55f;

/// The finisher in progress (PlayerCombat::finisher).
struct Finisher {
    int target = -1;               ///< enemies_ index, -1: none.
    const FinisherMove* move = &kImpFinisher;
    float time = 0.0f;             ///< Into the clips.
    bool killed = false;           ///< The blow has landed.
    nu::Vec3 dir{0.0f, 0.0f, 1.0f}; ///< Flat, from him to the victim.
    nu::Vec3 stand{0.0f};          ///< Where the charge ends (x, z).
    nu::Vec3 from{0.0f};           ///< Where the victim stood...
    float fromYaw = 0.0f;          ///< ...and which way it faced.
    float speed = 0.0f;            ///< Of the charge, m/s.

    [[nodiscard]] bool active() const { return target >= 0; }
};

/// HP on its way back to him.
struct Regen {
    float left = 0.0f;
    float rate = 0.0f; ///< HP per second.
    float glow = 1.0f; ///< How brightly it shows on him, 0..1.

    /// What arrives in this step.
    float step(float dt);
};

/// Alive, out of the ink, an Imp or a Hellhound, and hurt enough. Such enemies glow.
[[nodiscard]] bool finisherWeak(const Enemy& enemy, const FinisherTuning& tuning);

/// The enemy a press would finish, or -1: the weak one nearest to him and his aim (`aim` flat, unit) within
/// reach; an Imp before a Hellhound, for what it gives. `clear` says whether nothing stands between them; it is asked last.
[[nodiscard]] int pickFinisherTarget(std::span<const Enemy> enemies, const nu::Vec3& feet, const nu::Vec3& aim,
                                     const FinisherTuning& tuning, const std::function<bool(const Enemy&)>& clear);

/// HP one finisher gives back.
[[nodiscard]] Regen finisherHeal(EnemyType type, float maxHp, const FinisherTuning& tuning);

/// How far the camera has swung to the side, 0..1. Back behind him by the time he is free, so his aim never
/// differs from the picture.
[[nodiscard]] float finisherView(const FinisherMove& move, float time);

} // namespace nine
