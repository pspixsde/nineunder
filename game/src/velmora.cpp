#include "velmora.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace nine {
namespace {

using Part = std::array<QueenClip, 3>;
using Sided = std::array<Part, 2>; ///< Left, right.

constexpr Sided kSlam{{{{{"slam_l_windup", 1.1f}, {"slam_l_strike", 0.2165f}, {"slam_l_recover", 1.88f}}},
                       {{{"slam_r_windup", 1.1f}, {"slam_r_strike", 0.2165f}, {"slam_r_recover", 1.88f}}}}};
constexpr Sided kSweep{{{{{"sweep_l_windup", 1.05f}, {"sweep_l_strike", 0.4165f, 0.10f}, {"sweep_l_recover", 1.63f}}},
                        {{{"sweep_r_windup", 1.05f}, {"sweep_r_strike", 0.4165f, 0.10f}, {"sweep_r_recover", 1.63f}}}}};
constexpr Sided kPierce{{{{{"pierce_l_windup", 1.0f}, {"pierce_l_strike", 0.183f}, {"pierce_l_recover", 1.62f}}},
                         {{{"pierce_r_windup", 1.0f}, {"pierce_r_strike", 0.183f}, {"pierce_r_recover", 1.62f}}}}};
constexpr Sided kStomp{{{{{"stomp_l_windup", 0.8f}, {"stomp_l_strike", 0.183f}, {"stomp_l_recover", 1.22f}}},
                        {{{"stomp_r_windup", 0.8f}, {"stomp_r_strike", 0.183f}, {"stomp_r_recover", 1.22f}}}}};
constexpr Part kCrush{{{"crush_windup", 1.5f}, {"crush_strike", 0.2165f}, {"crush_recover", 2.38f}}};
constexpr Part kSnap{{{"snap_windup", 0.85f}, {"snap_strike", 0.2f}, {"snap_recover", 1.45f}}};
constexpr Part kStorm{{{"storm_start", 1.6f}, {"storm_loop", 3.2f}, {"storm_end", 1.7f}}};
constexpr Part kDrain{{{"drain_start", 1.5f}, {"drain_loop", 2.4f}, {"drain_end", 1.8f}}};
constexpr Part kStagger{{{"stagger_start", 1.3f}, {"stagger_loop", 3.0f}, {"stagger_end", 1.4f}}};
constexpr Part kPanic{{{"panic_start", 1.2f}, {"panic_loop", 2.4f}, {"panic_end", 1.5f}}};

constexpr float kOutward = 1.25f;    // radians an arm turns to its own side...
constexpr float kInward = 0.75f;     // ...and across her
constexpr float kLeast = 0.86f;      // how much shorter and longer it gets
constexpr float kMost = 1.45f;
constexpr float kSpent = 16.0f;      // seconds between two panics

float ease(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

float flatLength(const nu::Vec3& v) {
    return std::sqrt(v.x * v.x + v.z * v.z);
}

} // namespace

QueenClip queenClip(QueenMove move, QueenPart part, bool left) {
    const size_t side = left ? 0 : 1;
    const size_t p = static_cast<size_t>(part);
    switch (move) {
    case QueenMove::Sleep: return {"sleep", 6.0f};
    case QueenMove::Wake: return {"wake", 5.4f};
    case QueenMove::Idle: return {"idle", 8.0f};
    case QueenMove::Roar: return {"roar", 3.6f};
    case QueenMove::Slam: return kSlam[side][p];
    case QueenMove::Sweep: return kSweep[side][p];
    case QueenMove::Pierce: return kPierce[side][p];
    case QueenMove::Crush: return kCrush[p];
    case QueenMove::Stomp: return kStomp[side][p];
    case QueenMove::Snap: return kSnap[p];
    case QueenMove::Storm: return kStorm[p];
    case QueenMove::Drain: return kDrain[p];
    case QueenMove::Flinch: return {left ? "flinch_l" : "flinch_r", 0.95f};
    case QueenMove::Stagger: return kStagger[p];
    case QueenMove::Panic: return kPanic[p];
    case QueenMove::Die: return {"death", 7.0f};
    }
    return {"idle", 8.0f};
}

QueenAim queenAim(const nu::Vec3& shoulder, const nu::Vec3& tip, const nu::Vec3& want, bool left) {
    const nu::Vec3 have = tip - shoulder;
    const nu::Vec3 to = want - shoulder;
    const float length = glm::length(have);
    // Which way round, seen from above; + turns to her left.
    const float most = left ? kOutward : kInward;
    const float least = left ? -kInward : -kOutward;
    const float yaw = std::clamp(std::remainder(std::atan2(to.x, to.z) - std::atan2(have.x, have.z), 6.2831853f), least, most);
    // As long as it has to be, and at the slope that lets it end on the ground.
    const float drop = std::max(0.1f, -to.y);
    const float stretch = std::clamp(std::sqrt(flatLength(to) * flatLength(to) + drop * drop) / length, kLeast, kMost);
    const float reach = stretch * length;
    const float slope = std::asin(std::clamp(drop / reach, -1.0f, 1.0f));
    const float was = std::asin(std::clamp(-have.y / length, -1.0f, 1.0f));
    const nu::Vec3 across = glm::normalize(nu::Vec3{have.z, 0.0f, -have.x}); // turning about it brings the arm down
    return {glm::angleAxis(yaw, nu::Vec3{0.0f, 1.0f, 0.0f}) * glm::angleAxis(slope - was, across), stretch};
}

nu::Vec3 queenLands(const QueenAim& aim, const nu::Vec3& shoulder, const nu::Vec3& tip) {
    return shoulder + aim.turn * ((tip - shoulder) * aim.stretch);
}

float aimWeight(QueenPart part, float share) {
    switch (part) {
    case QueenPart::First: return ease((share - 0.15f) / 0.75f);
    case QueenPart::Middle: return 1.0f;
    case QueenPart::Last: return 1.0f - ease((share - 0.12f) / 0.6f);
    }
    return 0.0f;
}

int QueenState::eyes() const {
    return static_cast<int>(std::count_if(eyeOut.begin(), eyeOut.end(), [](float t) { return t < 0.0f; }));
}

QueenMove nextQueenMove(const QueenState& s, const QueenSense& sense, const VelmoraTuning& t, float roll) {
    if (s.blind() && s.sincePanic >= kSpent) {
        return QueenMove::Panic;
    }
    if (sense.souls > 0 && sense.hp < 0.8f && s.sinceDrain >= t.drainEvery) {
        return QueenMove::Drain;
    }
    if (sense.hp < 0.9f && s.sinceStorm >= t.stormEvery * (s.raging ? 0.7f : 1.0f)) {
        return QueenMove::Storm;
    }
    const nu::Vec2 him = sense.him;
    const bool atFoot = glm::length(nu::Vec2{std::abs(him.x), him.y} - kQueenStomp) < kQueenNear;
    const bool atJaws = glm::length(him - kQueenSnap) < kQueenNear;
    if (atJaws && (s.last != QueenMove::Snap || !atFoot)) {
        return QueenMove::Snap;
    }
    if (atFoot && (s.last != QueenMove::Stomp || roll < 0.5f)) {
        return QueenMove::Stomp;
    }
    if (!sense.scythes) {
        return QueenMove::Idle; // the storm sees to him there
    }
    struct Choice {
        QueenMove move;
        float weight;
    };
    const float out = him.y;
    const bool far = out > 18.0f;
    std::array<Choice, 4> choices{{{QueenMove::Slam, far ? 0.6f : 1.0f},
                                   {QueenMove::Sweep, out > 8.0f && out < 18.5f ? 0.9f : 0.0f},
                                   {QueenMove::Pierce, far ? 1.6f : 0.6f},
                                   {QueenMove::Crush, s.raging ? 0.9f : 0.35f}}};
    float sum = 0.0f;
    for (Choice& c : choices) {
        c.weight *= c.move == s.last ? 0.25f : 1.0f;
        sum += c.weight;
    }
    float left = std::clamp(roll, 0.0f, 0.999f) * sum;
    for (const Choice& c : choices) {
        if (left < c.weight) {
            return c.move;
        }
        left -= c.weight;
    }
    return QueenMove::Slam;
}

bool queenSide(QueenMove move, const nu::Vec2& him, float roll) {
    if (move == QueenMove::Sweep) { // it starts on its own side: she catches him on the way
        return std::abs(him.x) < 4.0f ? roll < 0.5f : him.x > 0.0f;
    }
    if (move == QueenMove::Stomp) {
        return him.x > 0.0f;
    }
    return std::abs(him.x) < 2.0f ? roll < 0.5f : him.x > 0.0f;
}

std::optional<float> rayHitsRod(const nu::Vec3& from, const nu::Vec3& dir, const nu::Vec3& a, const nu::Vec3& b, float radius) {
    const nu::Vec3 ab = b - a;
    const nu::Vec3 ao = from - a;
    std::optional<float> best;
    const auto take = [&](float t) {
        if (t >= 0.0f && (!best || t < *best)) {
            best = t;
        }
    };
    const auto ball = [&](const nu::Vec3& c) {
        const nu::Vec3 off = from - c;
        const float h = glm::dot(off, dir);
        const float q = h * h - glm::dot(off, off) + radius * radius;
        if (q >= 0.0f) {
            take(-h - std::sqrt(q));
        }
    };
    const float abab = glm::dot(ab, ab);
    const float along = std::clamp(abab > 1.0e-6f ? glm::dot(ao, ab) / abab : 0.0f, 0.0f, 1.0f);
    if (glm::length(ao - ab * along) <= radius) {
        return 0.0f; // it starts inside
    }
    if (abab > 1.0e-6f) {
        const float abd = glm::dot(ab, dir);
        const float abo = glm::dot(ab, ao);
        const float qa = abab - abd * abd;
        const float qb = abab * glm::dot(ao, dir) - abo * abd;
        const float qc = abab * glm::dot(ao, ao) - abo * abo - radius * radius * abab;
        const float h = qb * qb - qa * qc;
        if (h >= 0.0f && qa > 1.0e-6f) {
            const float t = (-qb - std::sqrt(h)) / qa;
            const float at = abo + t * abd;
            if (at > 0.0f && at < abab) {
                take(t);
            }
        }
    }
    ball(a);
    ball(b);
    return best;
}

float rodGap(const nu::Vec3& a0, const nu::Vec3& a1, const nu::Vec3& b0, const nu::Vec3& b1) {
    const nu::Vec3 u = a1 - a0;
    const nu::Vec3 v = b1 - b0;
    float gap = std::numeric_limits<float>::max();
    constexpr int kSteps = 12; // near enough for a blade as wide as his chest
    const float vv = std::max(glm::dot(v, v), 1.0e-6f);
    for (int i = 0; i <= kSteps; ++i) {
        const nu::Vec3 p = a0 + u * (static_cast<float>(i) / kSteps);
        gap = std::min(gap, glm::length(p - (b0 + v * std::clamp(glm::dot(p - b0, v) / vv, 0.0f, 1.0f))));
    }
    return gap;
}

} // namespace nine
