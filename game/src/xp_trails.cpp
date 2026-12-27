#include "xp_trails.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

constexpr float kTau = 6.2831853f;
constexpr size_t kMost = 220;      ///< Both Wardens and the last of a pack at once.
constexpr float kGather = 0.30f;   ///< Seconds it glows where it lies before it sets off.
constexpr float kSeep = 1.5f;      ///< m/s down through what lies there.
constexpr float kHover = 0.035f;   ///< Over the ground: the paving is not quite flat.
constexpr float kAtHim = 0.34f;    ///< Metres from his middle at which it takes to his leg.
constexpr float kClimb = 0.55f;    ///< Seconds from his foot to his chest.
constexpr float kSlowest = 1.6f;   ///< m/s
constexpr float kLateSpeed = 14.0f; ///< m/s when it is due, and it only gets faster: he can't outrun it.
constexpr float kLateGain = 45.0f; ///< m/s^2
constexpr float kTailEvery = 1.0f / 62.0f;
constexpr float kLegRound = 0.19f; ///< How far off the bone his skin is.

float smooth(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

/// It runs, stops for a moment, and runs again; 1 on average.
float gait(float seconds, float seed) {
    const float step = std::sin(seconds * (15.0f + 5.0f * seed) + 9.0f * seed);
    return 1.0f + 0.85f * std::clamp(1.8f * step, -1.0f, 1.0f);
}

nu::Vec3 onLeg(const XpGoal& goal, const XpBit& b) {
    const auto& [hip, knee, ankle] = goal.legs[static_cast<size_t>(b.leg)];
    const float t = b.climb;
    const nu::Vec3 bone = t < 0.3f   ? glm::mix(ankle, knee, t / 0.3f)
                          : t < 0.6f ? glm::mix(knee, hip, (t - 0.3f) / 0.3f)
                                     : glm::mix(hip, goal.core, (t - 0.6f) / 0.4f);
    const float turn = kTau * b.seed + 7.0f * t; // most of the way round him
    const float off = kLegRound * (1.0f + 0.7f * smooth((t - 0.45f) / 0.25f)) * (1.0f - smooth((t - 0.85f) / 0.15f));
    return bone + nu::Vec3{std::cos(turn) * off, 0.0f, std::sin(turn) * off};
}

} // namespace

XpLook xpLook(int xp) {
    if (xp <= 0) {
        return {};
    }
    const float x = static_cast<float>(xp);
    XpLook look;
    look.bits = std::max(1, static_cast<int>(std::lround(std::pow(x, 0.72f)))); // 1: 1, a cage 2, an Imp 5, a Brute 12, a Warden 44
    look.heat = 0.55f * std::pow(x, 0.23f);                                     // 0.55, 0.65, 0.93, 1.2, 1.84
    look.size = 0.020f * std::pow(x, 0.13f);
    return look;
}

float XpBit::shown() const {
    return smooth(age / kGather) * (way == Way::Climb ? 1.0f - smooth((climb - 0.86f) / 0.14f) : 1.0f);
}

void XpTrails::reset() {
    bits_.clear();
    warmth_ = 0.0f;
}

void XpTrails::add(const nu::Vec3& from, const XpLook& look, float away, int prize) {
    if (bits_.size() >= kMost) {
        return;
    }
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    XpBit b;
    b.position = b.last = from;
    b.seed = unit(rng_);
    b.heat = look.heat * (0.8f + 0.4f * unit(rng_));
    b.size = look.size * (0.8f + 0.4f * unit(rng_));
    b.due = kGather + std::clamp(0.75f + 0.055f * away, 0.75f, 2.2f) * (0.85f + 0.3f * unit(rng_));
    b.leg = unit(rng_) < 0.5f ? 0 : 1;
    b.prize = prize;
    bits_.push_back(b);
}

void XpTrails::crawl(XpBit& b, float dt, const XpGoal& goal, const Ground& ground) {
    const nu::Vec3 to{goal.feet.x - b.position.x, 0.0f, goal.feet.z - b.position.z};
    const float left = glm::length(to);
    const float late = std::max(0.0f, b.age - b.due);
    if (left < kAtHim && std::abs(goal.feet.y - b.position.y) < 1.2f) {
        b.way = XpBit::Way::Climb;
        const float turn = std::atan2(b.position.z - goal.feet.z, b.position.x - goal.feet.x);
        b.seed = std::fmod(turn / kTau + 1.0f, 1.0f); // up the side it came from
        return;
    }
    // Never straight at him, less so the closer it is; once it is late it stops playing about.
    const float stray = (late > 0.0f ? 0.0f : 0.95f) * smooth((left - 0.3f) / 3.0f);
    const float turn = stray * (0.60f * std::sin(b.age * 5.3f + kTau * b.seed) + 0.75f * std::sin(b.age * (17.0f + 6.0f * b.seed) + 31.0f * b.seed));
    const nu::Vec3 dir = to / std::max(left, 1.0e-3f);
    const nu::Vec3 way{dir.x * std::cos(turn) - dir.z * std::sin(turn), 0.0f, dir.x * std::sin(turn) + dir.z * std::cos(turn)};
    const float needed = left / std::max(b.due - b.age, 0.12f) / std::max(0.55f, std::cos(turn));
    const float speed = late > 0.0f ? kLateSpeed + kLateGain * late : std::clamp(needed, kSlowest, 30.0f) * gait(b.age, b.seed);

    // Up or down a step first, then on: it keeps to the stone instead of flying off an edge.
    float budget = speed * dt;
    const nu::Vec3 next = b.position + way * std::min(budget, left);
    const float rise = ground(next) + kHover - b.position.y;
    const float most = 0.8f * budget + 2.0f * dt;
    if (std::abs(rise) > most && late < 0.6f) {
        b.position.y += std::copysign(most, rise);
        budget *= 0.25f;
        b.position += way * std::min(budget, left);
    } else {
        b.position = {next.x, b.position.y + rise, next.z};
    }
}

void XpTrails::update(float dt, const XpGoal& goal, const Ground& ground) {
    warmth_ = std::max(0.0f, warmth_ - 2.2f * dt);
    for (XpBit& b : bits_) {
        b.last = b.position;
        b.age += dt;
        b.tailWait -= dt;
        if (b.tailWait <= 0.0f) {
            b.tailWait = kTailEvery;
            std::shift_right(b.tail.begin(), b.tail.end(), 1);
            b.tail[0] = b.position;
            b.tailCount = std::min(b.tailCount + 1, XpBit::kTail);
        }
        switch (b.way) {
        case XpBit::Way::Seep: {
            if (b.age < kGather) {
                break;
            }
            const float floor = ground(b.position) + kHover;
            const float wag = 1.1f * std::sin(b.age * 17.0f + 40.0f * b.seed);
            b.position += nu::Vec3{std::cos(kTau * b.seed) * wag, -kSeep, std::sin(kTau * b.seed) * wag} * dt;
            if (b.position.y <= floor) {
                b.position.y = floor;
                b.way = XpBit::Way::Crawl;
            }
            break;
        }
        case XpBit::Way::Crawl:
            crawl(b, dt, goal, ground);
            break;
        case XpBit::Way::Climb: {
            b.climb += dt / kClimb;
            const nu::Vec3 there = onLeg(goal, b);
            b.position += (there - b.position) * std::min(1.0f, 30.0f * dt); // he may be running
            break;
        }
        }
        if (b.age > kXpLongest) {
            b.climb = 1.0f;
        }
    }
    std::erase_if(bits_, [&](const XpBit& b) {
        if (b.climb < 1.0f) {
            return false;
        }
        warmth_ = std::min(1.0f, warmth_ + 0.10f * b.heat);
        return true;
    });
}

} // namespace nine
