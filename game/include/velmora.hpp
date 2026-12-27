#pragma once

// Velmora, ruler of Arena II (LORE.md): what she does when, how a scythe is brought to bear on a spot, and what her eyes are
// worth. She never leaves the wall. No GPU or physics code, so the tests can run it; the game side is game_velmora.cpp, her
// pose velmora_rig.hpp, her clips assets/source/character/chr_velmora.

#include "nu/math/math.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace nine {

struct VelmoraTuning {
    float eyeHp = 190.0f;       ///< One of the six big ones...
    float smallEyeHp = 95.0f;   ///< ...and of the five small ones.
    float eyeDamage = 1.7f;     ///< Of a shot into an eye...
    float bodyDamage = 0.4f;    ///< ...of one into her shell while an eye still watches over it...
    float openDamage = 1.25f;   ///< ...and while she lies open: slumped, in a panic, or blind.
    float blowRadius = 2.3f;    ///< Metres round where a scythe comes down.
    float crushRadius = 3.4f;
    float crushDamage = 190.0f;
    float sweepDamage = 110.0f;
    float sweepShove = 5.0f;    ///< Metres it throws him.
    float pierceDamage = 140.0f;
    float stompDamage = 100.0f;
    float snapDamage = 130.0f;
    float boltDamage = 80.0f;
    float boltRadius = 1.9f;
    float boltDelay = 1.0f;     ///< Seconds from the light on the ground to the lightning.
    float boltEvery = 0.42f;    ///< Seconds between two while she rides the storm.
    float wind = 2.0f;          ///< m/s it drags him towards her meanwhile.
    float stormEvery = 24.0f;   ///< Seconds from one to the next.
    float drainEvery = 26.0f;
    float soulHeal = 0.035f;    ///< Of her HP, out of each soul she empties.
    float rageShare = 0.5f;     ///< Of her HP: from here on she is quicker...
    float ragePace = 1.25f;     ///< ...by so much.
};

inline constexpr size_t kQueenEyes = 11;
inline constexpr std::array<std::string_view, kQueenEyes> kQueenEyeNames{"chest_l", "chest_r", "chest_s", "head_lo_l", "head_lo_r", "head_hi_l", "head_hi_r", "back_l", "back_r", "flank_l", "flank_r"};
/// How near its middle a shot has to come: kinder to him than they are big (clips.json).
inline constexpr std::array<float, kQueenEyes> kQueenEyeReach{0.80f, 0.78f, 0.58f, 0.50f, 0.50f, 0.46f, 0.46f, 0.92f, 0.88f, 0.72f, 0.74f};
[[nodiscard]] constexpr bool bigEye(size_t eye) { return eye < 2 || eye > 6; }
inline constexpr float kEyeBurst = 0.9f; ///< Seconds of `eyes_burst`.

enum class QueenMove : uint8_t {
    Sleep,
    Wake,
    Idle,
    Roar,
    Slam,   ///< One scythe, from over her head.
    Sweep,  ///< One, flat across the room.
    Pierce, ///< One, straight out: her longest reach.
    Crush,  ///< Both.
    Stomp,  ///< A front claw, on whoever is under her.
    Snap,   ///< Her jaws.
    Storm,  ///< She rides it: lightning all over the chamber, and a wind that drags at him.
    Drain,  ///< She bows over the souls that knelt before her and drinks.
    Flinch,
    Stagger, ///< Down and open: she has lost an eye of her breast.
    Panic,   ///< Blind.
    Die
};

/// Blows go through wind-up, strike and recovery; what she keeps doing for a while through start, loop and end.
enum class QueenPart : uint8_t { First, Middle, Last };

struct QueenClip {
    std::string_view name;
    float seconds = 1.0f;
    float hit = 0.0f; ///< Into a sweep: from here on its blade cuts. Every other blow lands as its strike ends: the point falls 14 m in its last three ticks.
};
[[nodiscard]] QueenClip queenClip(QueenMove move, QueenPart part, bool left);
/// Has a wind-up, a strike and a recovery.
[[nodiscard]] constexpr bool isBlow(QueenMove m) { return m >= QueenMove::Slam && m <= QueenMove::Snap; }
[[nodiscard]] constexpr bool hasLoop(QueenMove m) { return m == QueenMove::Storm || m == QueenMove::Drain || m == QueenMove::Stagger || m == QueenMove::Panic; }
/// A scythe is brought to bear on a mark.
[[nodiscard]] constexpr bool isAimed(QueenMove m) { return m >= QueenMove::Slam && m <= QueenMove::Crush; }

inline constexpr float kQueenRoarFrom = 0.95f; ///< Into `roar`...
inline constexpr float kQueenRoarTo = 2.30f;
inline constexpr float kQueenWakeRoar = 2.85f; ///< ...and into `wake`.
inline constexpr float kQueenFalls = 4.05f;    ///< Into `death`: she hits the ground,
inline constexpr float kQueenGone = 6.2f;      ///< and breathes out for the last time.
inline constexpr std::array<float, 2> kQueenGulps{0.55f, 1.75f}; ///< Into `drain_loop`.
inline constexpr float kQueenLock = 0.68f;     ///< Of a wind-up: from here on the mark stays where it is.
/// Where her claw and her jaws land, in her own space (clips.json).
inline constexpr nu::Vec2 kQueenStomp{5.89f, 12.18f};
inline constexpr nu::Vec2 kQueenSnap{0.0f, 10.93f};
inline constexpr float kQueenNear = 2.6f; ///< Metres round these.

/// How her arm is turned and stretched about the shoulder to land somewhere other than its clip does.
struct QueenAim {
    nu::Quat turn{1.0f, 0.0f, 0.0f, 0.0f};
    float stretch = 1.0f;
};
/// `shoulder` and `tip`: where they are at the moment the clip's blow lands; `want`: where it should. All in her space.
/// Her arm turns and stretches only so far: apply it to know where it lands (queenLands).
[[nodiscard]] QueenAim queenAim(const nu::Vec3& shoulder, const nu::Vec3& tip, const nu::Vec3& want, bool left);
[[nodiscard]] nu::Vec3 queenLands(const QueenAim& aim, const nu::Vec3& shoulder, const nu::Vec3& tip);
/// How far the arm has gone over to its aim: 0 as in the clip .. 1.
[[nodiscard]] float aimWeight(QueenPart part, float share);

struct QueenState {
    QueenMove move = QueenMove::Sleep;
    QueenPart part = QueenPart::First;
    bool left = true;
    float time = 0.0f;  ///< Seconds into the part, as its clip counts them.
    int rounds = 0;     ///< Of its loop still to go.
    float rest = 0.0f;  ///< Seconds until her next blow.
    QueenMove last = QueenMove::Idle;
    bool struck = false; ///< This blow has had him.
    std::array<nu::Vec3, 2> mark{};    ///< Where her left and her right scythe come down (world).
    nu::Vec3 look{0.0f};               ///< What she turns to (world).
    std::array<float, kQueenEyes> eyeHp{};
    std::array<float, kQueenEyes> eyeOut{-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}; ///< Seconds since it burst; < 0: it sees.
    float sinceStorm = 0.0f;
    float sinceDrain = 0.0f;
    float sincePanic = 0.0f;
    bool raging = false;

    [[nodiscard]] int eyes() const;
    [[nodiscard]] bool blind() const { return eyes() == 0; }
    /// Nothing guards her: her shell is as good a target as any.
    [[nodiscard]] bool open() const {
        return blind() || move == QueenMove::Stagger || move == QueenMove::Panic;
    }
    [[nodiscard]] bool awake() const { return move != QueenMove::Sleep && move != QueenMove::Wake; }
};

struct QueenSense {
    nu::Vec2 him{0.0f}; ///< In her space: x to her left, y (her z) out of the wall.
    float hp = 1.0f;    ///< Share of it she has left.
    int souls = 0;      ///< Still full, before her.
    bool scythes = true; ///< One of them can get to him.
};
/// What she does next. `roll`, `side`: 0..1.
[[nodiscard]] QueenMove nextQueenMove(const QueenState& s, const QueenSense& sense, const VelmoraTuning& t, float roll);
/// The arm for it.
[[nodiscard]] bool queenSide(QueenMove move, const nu::Vec2& him, float roll);

/// How far along a ray the round-ended rod from `a` to `b` is met.
[[nodiscard]] std::optional<float> rayHitsRod(const nu::Vec3& from, const nu::Vec3& dir, const nu::Vec3& a, const nu::Vec3& b, float radius);
/// How near two stretches come to each other.
[[nodiscard]] float rodGap(const nu::Vec3& a0, const nu::Vec3& a1, const nu::Vec3& b0, const nu::Vec3& b1);

} // namespace nine
