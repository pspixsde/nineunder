#pragma once

// The walking sludge of Arena II (LORE.md): what it does on walls and ceilings, and what its tentacle reaches.
// Pure rules, no engine state. Decisions: game_walking_sludge.cpp. Its limbs on screen: sludge_rig.hpp.

#include "nu/math/math.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>

namespace nine {

struct Enemy;
struct EnemyArchetype;
struct EnemyClipPhase;

enum class SludgeMove : uint8_t {
    Ground,
    Perch, ///< On a wall or a ceiling.
    LetGo, ///< Its pads tear loose, one after the other: the warning before it throws itself down.
    Fall,
    Land
};

enum class SludgeBlow : uint8_t {
    Strike, ///< From afar: the tentacle shoots out at where he was.
    Lash,   ///< Over its head and down before it.
    Sweep,  ///< All round its front.
    Claw
};

/// Seconds, as long as the clips (chr_sludge/clips.json).
struct SludgeTiming {
    float swing = 0.2f;
    float recover = 1.15f;
};
[[nodiscard]] constexpr SludgeTiming sludgeTiming(SludgeBlow blow) {
    switch (blow) {
    case SludgeBlow::Strike: return {0.2f, 1.15f};
    case SludgeBlow::Lash: return {0.2167f, 0.95f};
    case SludgeBlow::Sweep: return {0.3f, 0.75f};
    case SludgeBlow::Claw: return {0.1667f, 0.55f};
    }
    return {};
}
inline constexpr float kSludgeLetGo = 0.55f;
inline constexpr float kSludgeLand = 1.083f;
inline constexpr float kSludgeDown = 0.4333f; ///< Into its `death` clip: what fell off a ceiling goes on from here.
inline constexpr float kSludgeStuck = 0.45f;  ///< After a strike its club sticks in what it hit.
inline constexpr float kSludgeGravity = 18.0f; ///< As everything falls (physics_world.cpp).
inline constexpr nu::Vec3 kSludgeShoulder{-0.47f, 1.36f, 0.12f}; ///< Where the tentacle leaves its body (chr_sludge/rig.py).
/// Where its pads stand: fl, fr, hl, hr (chr_sludge/rig.py).
inline constexpr std::array<nu::Vec2, 4> kSludgePads{{{0.73f, 0.60f}, {-0.73f, 0.60f}, {0.92f, -0.80f}, {-0.92f, -0.80f}}};

struct SludgeState {
    SludgeMove move = SludgeMove::Ground;
    SludgeBlow blow = SludgeBlow::Strike;
    bool settled = false; ///< It has looked for a place to hang when it came into the world.
    float time = 0.0f;    ///< Seconds into `move`.
    // Its body: the middle, the way its back points, the way it faces.
    nu::Vec3 centre{0.0f};
    nu::Vec3 up{0.0f, 1.0f, 0.0f};
    nu::Vec3 ahead{0.0f, 0.0f, 1.0f};
    std::array<float, 4> pads{}; ///< How far what each pad stands on rises over the plane it stands on.
    float pace = 0.0f;  ///< m/s it crawls at...
    float swing = 0.0f; ///< ...and rad/s it turns at (+ to its left).
    nu::Vec3 home{0.0f};  ///< Where it hung first.
    nu::Vec3 look{0.0f};  ///< What it turns its maw to...
    bool looking = false; ///< ...if anything.
    // Its blow.
    nu::Vec3 mark{0.0f}; ///< Where he was when it made up its mind.
    nu::Vec3 tip{0.0f};  ///< Where the club ends up.
    bool stone = false;  ///< Something solid is there.
    bool sweepNext = false;
    // On the move up there.
    float seen = 0.0f;    ///< Seconds since it last could reach him from where it is.
    float sideways = 1.0f;///< Which way round it goes to find a gap.
    float sideTime = 0.0f;
    float stuck = 0.0f;
    float hurt = 0.0f;    ///< Damage since it last got away.
    float hpWas = -1.0f;
    float fleeing = 0.0f; ///< Seconds it still runs.
    float hunting = 0.0f; ///< Seconds it has been trying to get over him to drop on him.
    nu::Vec3 goal{0.0f};
    // In the air.
    nu::Vec3 velocity{0.0f};
    float airTime = 1.0f;
    nu::Quat turnFrom{1.0f, 0.0f, 0.0f, 0.0f};
    float dripDue = 0.0f;

    /// Nothing but itself moves it: it hangs on or falls.
    [[nodiscard]] bool aloft() const { return move == SludgeMove::Perch || move == SludgeMove::LetGo || move == SludgeMove::Fall; }
    [[nodiscard]] bool clinging() const { return move == SludgeMove::Perch || move == SludgeMove::LetGo; }
};

// ---- its body in the world ----

/// Left, back, ahead: where its model stands. `half` is half its height.
[[nodiscard]] nu::Mat4 sludgeFrame(const SludgeState& s, float half);
/// The feet of the upright cylinder that shots hit: it surrounds its body however it hangs.
[[nodiscard]] nu::Vec3 sludgeFeet(const SludgeState& s, float half);
[[nodiscard]] nu::Vec3 sludgeShoulder(const SludgeState& s, float half);

// ---- holding on ----

struct SurfaceHit {
    nu::Vec3 at{0.0f};
    nu::Vec3 normal{0.0f, 1.0f, 0.0f};
    float distance = 0.0f;
};
/// The first thing on the way from a point along a unit direction, up to so many metres.
using SurfaceCast = std::function<std::optional<SurfaceHit>(const nu::Vec3&, const nu::Vec3&, float)>;

/// What there is to hold on to around `centre`: floors do not count.
struct SludgeHold {
    nu::Vec3 normal{0.0f};
    float distance = 0.0f; ///< To the nearest of it.
};
[[nodiscard]] std::optional<SludgeHold> feelAround(const nu::Vec3& centre, const SurfaceCast& cast);

/// Looks for a place to hang from `feet`: a ceiling over it, else a wall beside it; put on it, or left on the ground.
bool findPerch(SludgeState& s, const nu::Vec3& feet, float half, const SurfaceCast& cast);

/// Crawls towards `goal` for `dt` (round the corner between wall and ceiling too), or only turns there with `speed` 0. Stays `floor`
/// metres up at least. False if there was nothing to hold on to that way: it has not moved.
bool crawl(SludgeState& s, const nu::Vec3& goal, float speed, float turnRate, float half, float floor, float dt, const SurfaceCast& cast);

/// How the ground lies under each pad; eased.
void placePads(SludgeState& s, float half, float dt, const SurfaceCast& cast);

// ---- its blows ----

/// How far out the tentacle is, 0..1, `time` seconds into the swing or (`recovering`) the recovery of a strike.
[[nodiscard]] float strikeOut(float time, bool recovering);
/// How much of a lash or a sweep still shows in the tentacle `time` seconds into the recovery.
[[nodiscard]] float blowHeld(float time, SludgeBlow blow);
/// Radians off the way it strikes, + to its left, `part` 0..1 of the way through a sweep.
[[nodiscard]] float sweepBearing(float part);
/// Nearest distance between a point and a stretch from `a` to `b`.
[[nodiscard]] float distanceToSegment(const nu::Vec3& p, const nu::Vec3& a, const nu::Vec3& b);
/// Has the tentacle, out by `out` from `shoulder` to `tip`, touched him? He stands on `feet`, `tall` metres high.
[[nodiscard]] bool strikeTouches(const nu::Vec3& shoulder, const nu::Vec3& tip, float out, const nu::Vec3& feet, float tall, float radius);
/// Is he in what a sweep went through between two parts of it?
[[nodiscard]] bool sweepTouches(const nu::Vec3& feet, const nu::Vec3& dir, float reach, float from, float to, const nu::Vec3& him);

// ---- throwing itself down ----

struct SludgeDrop {
    nu::Vec3 velocity{0.0f};
    float time = 0.0f;
};
/// From `centre` so that its middle comes down at `to`, thrown down with `push` m/s.
[[nodiscard]] SludgeDrop sludgeDrop(const nu::Vec3& centre, const nu::Vec3& to, float push);
/// How it goes for `to` from something that faces `up`: off a ceiling it kicks itself down, off a wall it leaps, higher the
/// farther it is. No faster aside than `most`, so what is too far it falls short of.
[[nodiscard]] SludgeDrop sludgeLeap(const nu::Vec3& centre, const nu::Vec3& to, const nu::Vec3& up, float push, float most);
/// Turns it over in the air: its back is up again before it hits the ground, and it keeps facing `towards`.
void turnInFall(SludgeState& s, const nu::Vec3& towards);
[[nodiscard]] nu::Quat sludgeTurn(const nu::Vec3& up, const nu::Vec3& ahead);

/// 0..1: how far what is left of it has run apart, so many seconds after its death.
[[nodiscard]] float sludgeMelt(float deathTime);

[[nodiscard]] float sludgeWindup(const EnemyArchetype& arch, SludgeBlow blow);
[[nodiscard]] EnemyClipPhase sludgeClip(const Enemy& e, const EnemyArchetype& a, float deathDuration);

} // namespace nine
