#include "walking_sludge.hpp"

#include "enemy_clips.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace nine {
namespace {

constexpr nu::Vec3 kUp{0.0f, 1.0f, 0.0f};
constexpr float kFeel = 2.3f;       ///< Metres it feels for something to hold on to.
constexpr float kFloorSlope = 0.55f; ///< What faces up more than this is a floor.
constexpr float kTiltRate = 5.5f;   ///< 1/s: how fast its body follows a bend in what it hangs from.
constexpr float kGrip = 9.0f;       ///< 1/s: how fast it closes a gap to it.
constexpr float kTurnEase = 7.0f;
constexpr float kGather = 14.0f;    ///< m/s^2
constexpr float kPadReach = 0.45f;  ///< Metres a leg can make up for.
constexpr float kSweepFrom = -2.0f; ///< Radians: from its right side...
constexpr float kSweepTo = 2.0f;    ///< ...to its left.
// chr_sludge/clips.json: what each gait covers at its own speed.
constexpr float kWalk = 1.3f;
constexpr float kRun = 3.4f;
constexpr float kTurn = 1.0908f; // rad/s

/// Directions all round, evenly spread.
const std::array<nu::Vec3, 32>& allRound() {
    static const auto dirs = [] {
        std::array<nu::Vec3, 32> d{};
        for (size_t i = 0; i < d.size(); ++i) {
            const float y = 1.0f - 2.0f * (static_cast<float>(i) + 0.5f) / static_cast<float>(d.size());
            const float r = std::sqrt(1.0f - y * y);
            const float a = static_cast<float>(i) * 2.39996323f;
            d[i] = {r * std::cos(a), y, r * std::sin(a)};
        }
        return d;
    }();
    return dirs;
}

nu::Vec3 along(const nu::Vec3& v, const nu::Vec3& normal) {
    return v - normal * glm::dot(v, normal);
}

nu::Vec3 unitOr(const nu::Vec3& v, const nu::Vec3& other) {
    const float len = glm::length(v);
    return len > 1.0e-4f ? v / len : other;
}

/// Any direction square to `n`.
nu::Vec3 square(const nu::Vec3& n) {
    return glm::normalize(glm::cross(n, std::abs(n.y) < 0.8f ? kUp : nu::Vec3{1.0f, 0.0f, 0.0f}));
}

float phase(float left, float duration) {
    return std::clamp(1.0f - left / std::max(duration, 0.0001f), 0.0f, 1.0f);
}

/// `want` (a direction on the surface), or beside it where something narrow stands between it and `goal`: what is wide it climbs.
nu::Vec3 around(SludgeState& s, const nu::Vec3& want, const nu::Vec3& goal, const SurfaceCast& cast) {
    constexpr float kLookAhead = 2.4f;
    constexpr float kShoulders = 0.7f;
    const nu::Vec3 side = glm::cross(s.up, want);
    const nu::Vec3 low = s.centre - s.up * 0.45f; // near what it crawls on, where a beam or a step begins
    std::optional<SurfaceHit> block;
    for (const float off : {0.0f, kShoulders, -kShoulders}) {
        const auto hit = cast(low + side * off, want, kLookAhead);
        if (hit && hit->normal.y <= kFloorSlope && glm::dot(goal - hit->at, hit->normal) < 0.0f && (!block || hit->distance < block->distance)) {
            block = hit;
        }
    }
    if (!block) {
        return want;
    }
    constexpr float kAside = 1.15f; // rad
    const float reach = 1.15f * (block->distance + 0.3f) / std::cos(kAside);
    for (const float way : {s.sideways, -s.sideways}) {
        const nu::Vec3 dir = want * std::cos(kAside) + side * (way * std::sin(kAside));
        if (!cast(low, dir, reach)) {
            s.sideways = way;
            return dir;
        }
    }
    return want;
}

} // namespace

nu::Quat sludgeTurn(const nu::Vec3& up, const nu::Vec3& ahead) {
    return glm::normalize(glm::quat_cast(nu::Mat3{glm::cross(up, ahead), up, ahead}));
}

nu::Mat4 sludgeFrame(const SludgeState& s, float half) {
    const nu::Vec3 z = unitOr(along(s.ahead, s.up), square(s.up));
    return {nu::Vec4{glm::cross(s.up, z), 0.0f}, nu::Vec4{s.up, 0.0f}, nu::Vec4{z, 0.0f}, nu::Vec4{s.centre - s.up * half, 1.0f}};
}

nu::Vec3 sludgeFeet(const SludgeState& s, float half) {
    return s.centre - kUp * half;
}

nu::Vec3 sludgeShoulder(const SludgeState& s, float half) {
    return nu::Vec3{sludgeFrame(s, half) * nu::Vec4{kSludgeShoulder, 1.0f}};
}

std::optional<SludgeHold> feelAround(const nu::Vec3& centre, const SurfaceCast& cast) {
    nu::Vec3 sum{0.0f};
    float plane = kFeel;   // to the nearest plane...
    float nearest = kFeel; // ...and what the rays met
    nu::Vec3 facingIt{0.0f};
    for (const nu::Vec3& dir : allRound()) {
        const auto hit = cast(centre, dir, kFeel);
        if (!hit || hit->normal.y > kFloorSlope) {
            continue;
        }
        const float facing = -glm::dot(dir, hit->normal);
        const float gap = glm::dot(centre - hit->at, hit->normal); // to the plane it lies in
        if (facing <= 0.05f || gap <= 0.0f) {
            continue;
        }
        const float close = 1.0f - hit->distance / kFeel;
        sum += hit->normal * (close * close * facing);
        nearest = std::min(nearest, hit->distance);
        if (gap < plane) {
            plane = gap;
            facingIt = hit->normal;
        }
    }
    if (glm::length(sum) < 1.0e-3f) {
        return std::nullopt;
    }
    // Past an edge the plane goes on where there is nothing any more.
    const auto foot = cast(centre, -facingIt, plane + 0.1f);
    return SludgeHold{glm::normalize(sum), foot ? foot->distance : nearest};
}

bool findPerch(SludgeState& s, const nu::Vec3& feet, float half, const SurfaceCast& cast) {
    constexpr float kHighest = 11.0f; ///< Farther up than this it would hang out of its own reach.
    constexpr float kLowest = 3.6f;
    constexpr float kBeside = 7.0f;
    constexpr float kWallHeight = 4.2f;
    std::optional<SurfaceHit> best;
    const nu::Vec3 eye = feet + kUp * 1.0f;
    if (const auto over = cast(eye, kUp, kHighest); over && over->normal.y < -0.3f && over->at.y - feet.y >= kLowest) {
        best = over;
    } else {
        // No higher than there is room, and from there the nearest wall.
        const float high = over ? std::max(1.0f, over->distance - 0.5f) : kWallHeight;
        const nu::Vec3 from = eye + kUp * std::min(high, kWallHeight);
        for (int i = 0; i < 16; ++i) {
            const float a = static_cast<float>(i) * std::numbers::pi_v<float> / 8.0f;
            const auto wall = cast(from, {std::cos(a), 0.0f, std::sin(a)}, kBeside);
            if (wall && std::abs(wall->normal.y) < 0.6f && (!best || wall->distance < best->distance)) {
                best = wall;
            }
        }
    }
    if (!best || (best->at.y - feet.y) < 2.6f) {
        return false;
    }
    s.move = SludgeMove::Perch;
    s.up = best->normal;
    s.centre = best->at + best->normal * half;
    // It hangs with its maw into the open; on a wall, head down.
    s.ahead = unitOr(along(std::abs(s.up.y) < 0.7f ? -kUp : s.ahead, s.up), square(s.up));
    if (const auto hold = feelAround(s.centre, cast)) {
        s.up = hold->normal;
        s.centre += s.up * (half - hold->distance);
        s.ahead = unitOr(along(s.ahead, s.up), square(s.up));
    }
    s.home = s.centre;
    return true;
}

bool crawl(SludgeState& s, const nu::Vec3& goal, float speed, float turnRate, float half, float floor, float dt, const SurfaceCast& cast) {
    nu::Vec3 want = goal - s.centre;
    if (s.centre.y < floor + s.pace * s.pace / (3.6f * kGather) && want.y < 0.0f) {
        want.y = 0.0f; // it does not come down of its own will
    }
    want = along(want, s.up);
    const bool aimed = glm::length(want) > 0.05f;
    if (aimed && speed > 0.0f) {
        want = around(s, glm::normalize(want), goal, cast);
    }
    const nu::Vec3 left = glm::cross(s.up, s.ahead);
    const float off = aimed ? std::atan2(glm::dot(want, left), glm::dot(want, s.ahead)) : 0.0f;
    const float ease = std::min(1.0f, 12.0f * dt);
    s.swing += (std::clamp(off * kTurnEase, -turnRate, turnRate) - s.swing) * ease;
    s.ahead = glm::angleAxis(s.swing * dt, s.up) * s.ahead;

    const float bend = glm::mix(1.0f, 0.12f, glm::smoothstep(0.4f, 1.5f, std::abs(off)));
    const float pace = aimed ? speed * bend : 0.0f;
    s.pace += std::clamp(pace - s.pace, -1.8f * kGather * dt, kGather * dt);
    if (s.pace < 1.0e-3f) {
        return true;
    }
    const nu::Vec3 next = s.centre + s.ahead * (s.pace * dt);
    const auto hold = feelAround(next, cast);
    if (!hold || hold->distance > 1.9f * half) {
        s.pace = 0.0f;
        return false;
    }
    // It takes its time round a bend.
    const float round = std::acos(std::clamp(glm::dot(s.up, hold->normal), -1.0f, 1.0f));
    const float loose = std::abs(half - hold->distance);
    s.pace = std::min(s.pace, std::max(0.8f, speed * (1.0f - 0.75f * glm::smoothstep(0.1f, 0.9f, std::max(round, 1.6f * loose)))));
    s.centre = next + hold->normal * ((half - hold->distance) * std::min(1.0f, kGrip * dt));
    s.up = glm::normalize(glm::mix(s.up, hold->normal, std::min(1.0f, kTiltRate * std::max(1.0f, s.pace / 2.0f) * dt)));
    s.ahead = unitOr(along(s.ahead, s.up), square(s.up));
    return true;
}

void placePads(SludgeState& s, float half, float dt, const SurfaceCast& cast) {
    const nu::Mat4 frame = sludgeFrame(s, half);
    const float ease = std::min(1.0f, 14.0f * dt);
    for (size_t i = 0; i < s.pads.size(); ++i) {
        float rise = 0.0f;
        if (s.move != SludgeMove::Fall) {
            const nu::Vec3 over{frame * nu::Vec4{kSludgePads[i].x, 0.7f, kSludgePads[i].y, 1.0f}};
            if (const auto hit = cast(over, -s.up, 0.7f + kPadReach + 0.2f)) {
                rise = std::clamp(0.7f - hit->distance, -kPadReach, kPadReach);
            }
        }
        s.pads[i] += (rise - s.pads[i]) * ease;
    }
}

float strikeOut(float time, bool recovering) {
    if (!recovering) {
        const float k = std::clamp(time / sludgeTiming(SludgeBlow::Strike).swing, 0.0f, 1.0f);
        return 1.0f - (1.0f - k) * std::sqrt(1.0f - k); // quickest as it leaves
    }
    return 1.0f - glm::smoothstep(kSludgeStuck, 1.02f, time);
}

float blowHeld(float time, SludgeBlow blow) {
    return blow == SludgeBlow::Lash ? 1.0f - glm::smoothstep(0.26f, 0.74f, time) : 1.0f - glm::smoothstep(0.04f, 0.42f, time);
}

float sweepBearing(float part) {
    return glm::mix(kSweepFrom, kSweepTo, glm::smoothstep(0.0f, 1.0f, std::clamp(part, 0.0f, 1.0f)));
}

float distanceToSegment(const nu::Vec3& p, const nu::Vec3& a, const nu::Vec3& b) {
    const nu::Vec3 ab = b - a;
    const float t = std::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1.0e-6f), 0.0f, 1.0f);
    return glm::length(p - a - ab * t);
}

bool strikeTouches(const nu::Vec3& shoulder, const nu::Vec3& tip, float out, const nu::Vec3& feet, float tall, float radius) {
    const nu::Vec3 end = glm::mix(shoulder, tip, out);
    for (const float part : {0.1f, 0.35f, 0.6f, 0.9f}) {
        if (distanceToSegment(feet + kUp * (part * tall), shoulder, end) <= radius) {
            return true;
        }
    }
    return false;
}

bool sweepTouches(const nu::Vec3& feet, const nu::Vec3& dir, float reach, float from, float to, const nu::Vec3& him) {
    const nu::Vec2 d{him.x - feet.x, him.z - feet.z};
    if (glm::length(d) > reach) {
        return false;
    }
    const float bearing = std::remainder(std::atan2(d.x, d.y) - std::atan2(dir.x, dir.z), 2.0f * std::numbers::pi_v<float>);
    return bearing >= sweepBearing(from) && bearing <= sweepBearing(to);
}

SludgeDrop sludgeDrop(const nu::Vec3& centre, const nu::Vec3& to, float push) {
    const float height = std::max(0.05f, centre.y - to.y);
    const float time = (std::sqrt(push * push + 2.0f * kSludgeGravity * height) - push) / kSludgeGravity;
    return {{(to.x - centre.x) / time, -push, (to.z - centre.z) / time}, time};
}

SludgeDrop sludgeLeap(const nu::Vec3& centre, const nu::Vec3& to, const nu::Vec3& up, float push, float most) {
    constexpr float kLeap = 7.0f; // m/s upwards
    const float height = std::max(0.05f, centre.y - to.y);
    const float flat = glm::length(nu::Vec2{to.x - centre.x, to.z - centre.z});
    const float time = std::max(0.05f, flat / most);
    const float least = up.y > -0.5f ? -kLeap : 0.0f; // under a ceiling there is no room for that
    SludgeDrop drop = sludgeDrop(centre, to, std::clamp(height / time - 0.5f * kSludgeGravity * time, std::min(least, push), push));
    const float aside = glm::length(nu::Vec2{drop.velocity.x, drop.velocity.z});
    if (aside > most) {
        drop.velocity.x *= most / aside;
        drop.velocity.z *= most / aside;
    }
    return drop;
}

void turnInFall(SludgeState& s, const nu::Vec3& towards) {
    const float over = std::max(0.12f, std::min(0.75f * s.airTime, 0.5f));
    const float k = glm::smoothstep(0.0f, 1.0f, s.time / over);
    const nu::Vec3 flat = unitOr({towards.x, 0.0f, towards.z}, {0.0f, 0.0f, 1.0f});
    const nu::Mat3 now{glm::mat3_cast(glm::slerp(s.turnFrom, sludgeTurn(kUp, flat), k))};
    s.up = now[1];
    s.ahead = now[2];
}

float sludgeMelt(float deathTime) {
    return glm::smoothstep(0.75f, 3.3f, deathTime);
}

float sludgeWindup(const EnemyArchetype& arch, SludgeBlow blow) {
    switch (blow) {
    case SludgeBlow::Strike: return arch.windupDuration;
    case SludgeBlow::Lash: return arch.lashWindup;
    case SludgeBlow::Sweep: return arch.sweepWindup;
    case SludgeBlow::Claw: return arch.clawWindup;
    }
    return arch.windupDuration;
}

EnemyClipPhase sludgeClip(const Enemy& e, const EnemyArchetype& a, float deathDuration) {
    const SludgeState& s = e.sludge;
    if (s.move == SludgeMove::Fall) {
        return {"fall", 0.0f, 1.0f, true};
    }
    if (!e.alive) {
        return {"death", phase(deathDuration - e.deathTime, deathDuration)};
    }
    if (s.move == SludgeMove::LetGo) {
        return {"let_go", std::min(s.time / kSludgeLetGo, 1.0f)};
    }
    if (s.move == SludgeMove::Land) {
        return {"land", std::min(s.time / kSludgeLand, 1.0f)};
    }
    if (e.staggerTimer > 0.0f) {
        return {"stagger", phase(e.staggerTimer, e.staggerDuration)};
    }
    static constexpr std::array<std::array<std::string_view, 3>, 4> kBlows{{{"cling_windup", "cling_strike", "cling_recover"},
                                                                          {"lash_windup", "lash", "lash_recover"},
                                                                          {"sweep_windup", "sweep", "sweep_recover"},
                                                                          {"claw_windup", "claw", "claw_recover"}}};
    const auto& names = kBlows[static_cast<size_t>(s.blow)];
    if (e.windingUp) {
        return {names[0], phase(e.windupTimer, sludgeWindup(a, s.blow))};
    }
    if (e.ai == EnemyAiState::Lunge) {
        return {names[1], phase(e.lungeTimer, sludgeTiming(s.blow).swing)};
    }
    if (e.ai == EnemyAiState::Recover) {
        return {names[2], phase(e.recoverTimer, sludgeTiming(s.blow).recover)};
    }
    const bool clings = s.move == SludgeMove::Perch;
    if (s.pace < 0.2f && std::abs(s.swing) > 0.3f) {
        return clings ? EnemyClipPhase{"cling_walk", 0.0f, std::abs(s.swing) * 0.8f, true} : EnemyClipPhase{"turn", 0.0f, s.swing / kTurn, true};
    }
    if (s.pace < 0.12f) {
        return {clings ? "cling_idle" : "idle", 0.0f, 1.0f, true};
    }
    if (s.pace < 2.2f) {
        return {clings ? "cling_walk" : "walk", 0.0f, std::max(s.pace, 0.5f) / kWalk, true};
    }
    return {clings ? "cling_run" : "run", 0.0f, s.pace / kRun, true};
}

} // namespace nine
