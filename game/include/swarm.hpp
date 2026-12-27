#pragma once

// The swarmers and the nest they come out of (LORE.md, Enemy types): how one flies, dives and falls, how they spread out
// round their prey, and what the nest does. No GPU or physics code, so the tests can run it; the game side is
// game_swarm.cpp, the clips come from assets/source/character/chr_hive.

#include "nu/math/math.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <random>
#include <span>

namespace nine {

struct SwarmTuning {
    int burst = 12;             ///< Come out as the nest wakes...
    float burstSeconds = 1.6f;  ///< ...within so long...
    int follow = 3;             ///< ...and at most so many (one less at least) follow...
    float followEvery = 5.0f;   ///< ...every so many seconds...
    int alive = 16;             ///< ...while fewer than this are out.
    int last = 3;               ///< At most so many crawl out of the wreck (one less at least).
    float leash = 34.0f;        ///< Metres: once he has been farther off than this...
    float forget = 5.0f;        ///< ...for so long, they go home and it sleeps again.
    int divers = 3;             ///< Attack at once.
    float ring = 3.1f;          ///< Metres off him that they circle at, more or less.
    float dartSpeed = 11.0f;    ///< m/s, from one place in the ring to the next.
    float diveSpeed = 14.5f;
    float thrust = 48.0f;       ///< m/s2: how hard its wings can pull it about.
};

// Clips (swarmer_clips.py, nest_clips.py). What happens in them happens at these times.
inline constexpr float kSwarmEmerge = 0.72f;
inline constexpr float kSwarmAirborne = 0.34f; ///< ...into it, it leaves the hole.
inline constexpr float kSwarmBite = 0.62f;
inline constexpr float kSwarmJaws = 0.062f;    ///< They shut.
inline constexpr float kSwarmLetGo = 0.17f;    ///< It kicks itself off him.
inline constexpr float kSwarmDrop = 0.55f;     ///< `death`: folding up in the air. Holds its last pose until it lands.
inline constexpr float kSwarmLand = 1.5f;      ///< `land`: on its back, legs drawing in.
inline constexpr float kSwarmCrawlSpeed = 0.50f; ///< m/s at which the feet of `crawl` hold the ground.
inline constexpr float kNestWake = 1.1f;
inline constexpr float kNestTear = 0.34f;      ///< The holes tear open.
inline constexpr float kNestShudder = 0.8f;
inline constexpr float kNestDeath = 4.0f;
inline constexpr float kNestBurst = 0.62f;     ///< It bursts.

/// From its feet as they stand to the middle of its body: it turns about this.
inline constexpr float kSwarmBody = 0.30f;

enum class SwarmMove : uint8_t {
    Emerge, ///< Out of a hole, or off the ground.
    Fly,
    Rear,   ///< Hangs back, jaws wide: about to dive.
    Dive,
    Bite,
    Crawl,  ///< Out of the wreck.
    Home,   ///< He is gone: back to its hole...
    Enter,  ///< ...and in.
    Fall,   ///< Dead, on its way down.
    Lie,
    Gone    ///< Its place in the list can be used again.
};

struct SwarmerState {
    SwarmMove move = SwarmMove::Fly;
    float time = 0.0f;        ///< Seconds into it.
    nu::Vec3 velocity{0.0f};
    nu::Vec3 pull{0.0f};      ///< What moved it last tick (m/s2): it leans into this.
    float bank = 0.0f;        ///< Radians: its left side up...
    float bankRate = 0.0f;
    float pitch = 0.0f;       ///< ...nose down...
    float pitchRate = 0.0f;
    float spin = 0.0f;        ///< ...and, falling, its turn.
    int nest = -1;            ///< enemies_ index of the one it came out of, -1: none.
    int hole = -1;
    nu::Vec3 mouth{0.0f};     ///< Where that hole is, or where on the ground it takes off...
    nu::Vec3 way{0.0f, 1.0f, 0.0f}; ///< ...and the way out.
    float bearing = 0.0f;     ///< Its place in the ring: radians round the prey...
    float reach = 1.0f;       ///< ...of the ring's radius...
    float height = 0.4f;      ///< ...metres above his middle.
    bool darting = false;
    float hang = 0.0f;        ///< Seconds until it darts again, or gives this dart up.
    nu::Vec3 spot{0.0f};      ///< Where it darts to, then hangs.
    float phase = 0.0f;       ///< So that no two weave in step.
    float cooldown = 1.0f;    ///< Seconds until it may dive again.
    nu::Vec3 aim{0.0f, 0.0f, 1.0f}; ///< Of its dive.
    float crawl = 0.0f;       ///< Seconds it still crawls.
    float drift = 0.0f;       ///< Radians its place in the ring moves this tick (spreadRing).
    bool pays = false;        ///< One of the first: worth XP. What the nest makes after them is not.

    [[nodiscard]] bool airborne() const { return move != SwarmMove::Crawl && move != SwarmMove::Lie && move != SwarmMove::Gone; }
    [[nodiscard]] bool attacking() const { return move == SwarmMove::Rear || move == SwarmMove::Dive || move == SwarmMove::Bite; }
};

/// What it knows this tick.
struct SwarmSense {
    nu::Vec3 prey{0.0f};          ///< The middle of him (or of the husk he left).
    nu::Vec3 preyVelocity{0.0f};
    float preyHalf = 0.5f;        ///< Of the line down his middle it goes for, up and down.
    float ground = 0.0f;          ///< Height under it.
    nu::Vec3 crowd{0.0f};         ///< Out of the way of the others (crowdPush).
    std::optional<nu::Vec3> detour; ///< Something stands between: fly here first.
    bool mayDive = false;         ///< It is its turn.
    bool leave = false;           ///< He is gone: go home.
    float speed = 1.0f;           ///< Of its own (Scorch).
};

struct SwarmBody {
    float windup = 0.40f;
    float range = 5.5f;       ///< It rears within this distance...
    float interval = 3.6f;    ///< ...at most every so many seconds.
    float bite = 0.62f;       ///< Reach of its jaws from the middle of its body.
    float speed = 8.5f;       ///< m/s on its way to him.
};

/// What it did.
struct SwarmStep {
    bool reared = false, dived = false, bit = false, left = false, landed = false, tookOff = false;
    float impact = 0.0f; ///< Landed: m/s.
};

/// One tick of one swarmer. `feet` is where it is (kSwarmBody under its middle), `yaw` where it faces; `struck` while
/// a blow still has it tumbling.
SwarmStep stepSwarmer(SwarmerState& s, nu::Vec3& feet, float& yaw, bool struck, const SwarmSense& sense, const SwarmBody& body,
                      const SwarmTuning& tuning, std::mt19937& rng, float dt);
/// It flew into something: `normal` off it.
void bounceSwarmer(SwarmerState& s, const nu::Vec3& normal);
/// Puts it into a hole (or, `crawl` > 0, on the ground at `mouth`, crawling along `way` for so long).
void startSwarmer(SwarmerState& s, nu::Vec3& feet, float& yaw, const nu::Vec3& mouth, const nu::Vec3& way, float crawl, std::mt19937& rng);
void killSwarmer(SwarmerState& s, std::mt19937& rng);

/// They close round him: every place in the ring drifts away from its neighbours, and the whole ring turns.
void spreadRing(std::span<SwarmerState*> ring, float dt);
/// m/s2 that keep `at` from the bodies around it.
[[nodiscard]] nu::Vec3 crowdPush(const nu::Vec3& at, std::span<const nu::Vec3> others);

/// How it is turned about the middle of its body, over its yaw.
[[nodiscard]] nu::Mat4 swarmerLean(const SwarmerState& s);

// ---- the nest

struct NestHole {
    nu::Vec3 at;  ///< In the nest's own space.
    nu::Vec3 out;
    float wide;
};
inline constexpr size_t kNestHoles = 16;
/// Written by nest_export.py out of the model.
extern const std::array<NestHole, kNestHoles> kNestHoleTable;

enum class NestMood : uint8_t { Asleep, Waking, Awake };

struct NestState {
    NestMood mood = NestMood::Asleep;
    float time = 0.0f;      ///< Seconds into it.
    int toCome = 0;         ///< Of the burst, or of those that follow.
    bool first = true;      ///< The burst that pays has not come yet.
    bool pours = false;     ///< The whole burst, one on top of the other.
    float next = 0.0f;      ///< Seconds until the next one comes out.
    float away = 0.0f;      ///< Seconds he has been out of its reach.
    float shudder = -1.0f;  ///< Seconds since a blow went through it; < 0: long gone.
    float dead = 0.0f;
    int body = 0;           ///< Its collider: 0 none, 1 whole, 2 burst.
    std::array<float, kNestHoles> gape = shut(); ///< Seconds since one began to squeeze out of each hole; < 0: none.

    static constexpr std::array<float, kNestHoles> shut() {
        std::array<float, kNestHoles> a{};
        a.fill(-1.0f);
        return a;
    }
};

struct NestSense {
    float distance = 100.0f; ///< Him from it.
    float wakes = 13.0f;     ///< It notices him within this.
    bool hurt = false;       ///< He has just hurt it.
    int out = 0;             ///< Of its swarmers that live.
    bool alive = true;
};

/// What happens at the nest this tick.
struct NestStep {
    bool woke = false, tore = false, slept = false;
    bool sends = false;  ///< One more comes out...
    bool pays = false;
    bool crawls = false; ///< ...out of the wreck.
};
NestStep stepNest(NestState& n, const NestSense& sense, const SwarmTuning& tuning, std::mt19937& rng, float dt);
/// The hole the next one takes: one that is not in use, rather one that looks his way. `toHim` in the nest's own space.
[[nodiscard]] int pickHole(const NestState& n, const nu::Vec3& toHim, std::mt19937& rng);
/// How wide a hole stands because of what comes out of it, 1: as it is.
[[nodiscard]] float holeGape(float seconds);
void shakeNest(NestState& n);

} // namespace nine
