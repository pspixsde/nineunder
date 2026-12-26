#include "den_chains.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

// The clip: how fast he goes, straight in between (seconds, metres a second). PACE in emerge.py.
constexpr float kWalk = 1.25f;
constexpr std::array<nu::Vec2, 15> kPace{{{0.0f, kWalk}, {2.0f, kWalk}, {2.5f, 0.0f}, {3.36f, 0.0f}, {3.60f, 0.55f}, {3.85f, 0.10f}, {4.42f, 0.16f}, {4.52f, 1.9f},
                                          {4.74f, 1.5f}, {4.95f, 0.15f}, {5.10f, 0.15f}, {5.40f, kWalk}, {7.30f, kWalk}, {7.80f, 0.0f}, {kEmergeSeconds, 0.0f}}};
constexpr float kFrom = -4.75f;  ///< In the dark.
constexpr float kApart = 2.2f;   ///< Each of them this far from the middle...
constexpr float kSpread = 2.6f;  ///< ...and at the end: room for two axes.
constexpr float kClipScale = kWardenHeight / 3.0f;

// The rings on the piers (assets/source/env/kit_den.py, at the den's scale), and what hangs between them.
constexpr nu::Vec3 kRing{4.70f, 4.58f, 0.42f};
struct Hung {
    int links;
    float length;
    float forward;
    float takenAt; ///< The haft pushes against it from here on...
    float takes;   ///< ...and so many seconds later it lies in the notch.
};
constexpr std::array<Hung, 2> kHung{{{26, 9.56f, 0.07f, 3.36f, 0.10f}, {26, 9.90f, 0.0f, 3.34f, 0.36f}}};
constexpr float kPierInner = 4.06f;
constexpr float kPierFace = 0.38f;
constexpr float kThick = 0.085f;
constexpr float kGravity = 9.81f;
constexpr int kSubsteps = 4;
constexpr int kRounds = 26;
constexpr nu::Vec3 kUp{0.0f, 1.0f, 0.0f};

nu::Vec3 square(const nu::Vec3& up, const nu::Vec3& along) {
    const nu::Vec3 flat = up - along * glm::dot(up, along);
    const float len = glm::length(flat);
    return len > 1.0e-3f ? flat / len : glm::normalize(glm::cross(along, std::abs(along.z) < 0.9f ? nu::Vec3{0.0f, 0.0f, 1.0f} : kUp));
}

} // namespace

float emergeTravel(float t) {
    float gone = 0.0f;
    for (size_t i = 0; i + 1 < kPace.size() && t > kPace[i].x; ++i) {
        const float span = kPace[i + 1].x - kPace[i].x;
        const float d = std::min(t - kPace[i].x, span);
        gone += kPace[i].y * d + (kPace[i + 1].y - kPace[i].y) / span * d * d * 0.5f;
    }
    return gone;
}

nu::Vec3 emergeSpot(float t, float side) {
    const float out = std::clamp((t - kEmergeBreaks[1]) / (kEmergeSeconds - kEmergeBreaks[1]), 0.0f, 1.0f);
    return {side * glm::mix(kApart, kSpread, out), 0.0f, kFrom + emergeTravel(t) * kClipScale};
}

void DenChains::hang() {
    nodes_.clear();
    links_.clear();
    holds_ = {};
    for (size_t c = 0; c < kHung.size(); ++c) {
        const Hung& h = kHung[c];
        runs_[c] = {nodes_.size(), links_.size(), static_cast<size_t>(h.links)};
        const float half = kRing.x;
        const float sag = std::sqrt(std::max(0.0f, (h.length - 2.0f * half) * 0.75f * half)); // a flat arc is as good as a parabola
        for (int i = 0; i <= h.links; ++i) {
            const float x = -half + 2.0f * half * static_cast<float>(i) / static_cast<float>(h.links);
            Node n;
            n.at = n.was = n.before = {x, kRing.y - sag * (1.0f - x * x / (half * half)), kRing.z + h.forward};
            n.fixed = i == 0 || i == h.links;
            nodes_.push_back(n);
        }
        for (int i = 0; i < h.links; ++i) {
            Link link;
            link.a = runs_[c].node + static_cast<size_t>(i);
            link.b = link.a + 1;
            link.length = h.length / static_cast<float>(h.links);
            const nu::Vec3 along = glm::normalize(nodes_[link.b].at - nodes_[link.a].at);
            const nu::Vec3 flat = square(kUp, along);
            const float roll = (i % 2 == 0 ? 0.0f : 1.5707963f) + 0.24f * std::sin(static_cast<float>(i) * 2.7f + static_cast<float>(c) * 1.9f); // every other one on edge
            link.up = link.upBefore = flat * std::cos(roll) + glm::cross(along, flat) * std::sin(roll);
            links_.push_back(link);
        }
    }
    rest(2.0f);
}

void DenChains::tearDown() {
    hang();
    for (size_t c = 0; c < runs_.size(); ++c) {
        for (const float side : {1.0f, -1.0f}) {
            size_t node = runs_[c].node;
            for (size_t i = 0; i <= runs_[c].count; ++i) {
                const float off = std::abs(nodes_[runs_[c].node + i].at.x - side * 1.48f);
                node = off < std::abs(nodes_[node].at.x - side * 1.48f) ? runs_[c].node + i : node;
            }
            breakAt(c, node, side, 1.0f);
        }
    }
    rest(9.0f);
}

void DenChains::rest(float seconds) {
    still_ = false;
    for (float t = 0.0f; t < seconds && !still_; t += 1.0f / 60.0f) {
        step(1.0f / 60.0f);
    }
    for (Node& n : nodes_) {
        n.was = n.before = n.at;
    }
    for (Link& l : links_) {
        l.upBefore = l.up;
    }
    still_ = true;
}

/// The link beside `node`, toward its pier, bursts out of the chain; what it held whips back.
DenChains::Break DenChains::breakAt(size_t chain, size_t node, float side, float whip) {
    const Run& run = runs_[chain];
    const size_t local = std::clamp<size_t>(node - run.node, 1, run.count - 1);
    Link& burst = links_[run.link + (side > 0.0f ? local : local - 1)];
    const float step = dt_ / static_cast<float>(kSubsteps);
    const nu::Vec3 at = 0.5f * (nodes_[burst.a].at + nodes_[burst.b].at);
    const nu::Vec3 ring{side * kRing.x, kRing.y, kRing.z};
    const float reach = glm::length(ring - at);
    for (size_t i = 0; i <= run.count; ++i) {
        Node& n = nodes_[run.node + i];
        if (!n.fixed && n.at.x * side > at.x * side) {
            const float near = 1.0f - std::min(1.0f, glm::length(n.at - at) / reach);
            n.was -= ((ring - at) / reach * 3.8f + nu::Vec3{0.0f, 1.2f, 1.6f}) * (whip * near * near * step);
        }
    }
    for (size_t i = 0; i <= run.count; ++i) { // no two links of what falls go the same way
        Node& n = nodes_[run.node + i];
        if (!n.fixed && n.at.x * side < at.x * side) {
            const float k = static_cast<float>(i) + 1.7f * static_cast<float>(chain) + side;
            n.was -= nu::Vec3{0.7f * std::sin(k * 2.1f), 0.5f * std::sin(k * 1.3f), 1.5f * std::sin(k * 0.9f)} * (whip * step);
        }
    }
    const nu::Vec3 along = glm::normalize(nodes_[burst.b].at - nodes_[burst.a].at);
    const nu::Vec3 fling{-side * 2.0f, 2.6f, 3.6f + 0.8f * static_cast<float>(chain)};
    for (size_t* end : {&burst.a, &burst.b}) { // on its own from now on
        Node n = nodes_[*end];
        n.fixed = false;
        n.was = n.at - (fling * whip + square(kUp, along) * (end == &burst.a ? 2.2f : -2.2f)) * step;
        *end = nodes_.size();
        nodes_.push_back(n);
    }
    still_ = false;
    return {at, chain};
}

void DenChains::solve(std::span<const Body> bodies) {
    for (int round = 0; round < kRounds; ++round) {
        for (const Link& l : links_) {
            Node& a = nodes_[l.a];
            Node& b = nodes_[l.b];
            const nu::Vec3 d = b.at - a.at;
            const float len = std::max(glm::length(d), 1.0e-5f);
            const float share = a.fixed || b.fixed ? 1.0f : 0.5f;
            const nu::Vec3 off = d * ((len - l.length) / len * share);
            a.at += a.fixed ? nu::Vec3{0.0f} : off;
            b.at -= b.fixed ? nu::Vec3{0.0f} : off;
        }
    }
    for (Node& n : nodes_) {
        if (n.fixed) {
            continue;
        }
        for (const Body& body : bodies) {
            const nu::Vec3 axis = body.to - body.from;
            const float t = std::clamp(glm::dot(n.at - body.from, axis) / std::max(glm::dot(axis, axis), 1.0e-6f), 0.0f, 1.0f);
            const nu::Vec3 out = n.at - (body.from + axis * t);
            const float d = glm::length(out);
            if (d < body.radius && d > 1.0e-4f) {
                n.at += out * ((body.radius - d) / d);
                n.was = glm::mix(n.was, n.at, 0.10f); // it drags over the iron
            }
        }
        const float deep = std::abs(n.at.x) - kPierInner;
        if (deep > 0.0f && n.at.z < kPierFace) { // out by the nearer side of the pier
            if (deep < kPierFace - n.at.z) {
                n.at.x -= std::copysign(deep, n.at.x);
            } else {
                n.at.z = kPierFace;
            }
            n.was = glm::mix(n.was, n.at, 0.06f);
        }
        if (n.at.y < kThick) {
            n.at.y = kThick;
            n.was = {glm::mix(n.was.x, n.at.x, 0.12f), n.at.y + 0.18f * (n.at.y - n.was.y), glm::mix(n.was.z, n.at.z, 0.12f)}; // it hardly bounces, and grinds to a halt
        }
    }
}

std::vector<DenChains::Break> DenChains::step(float dt, std::span<const Hauler> twins, std::span<const Body> bodies) {
    std::vector<Break> broke;
    const bool atWork = std::any_of(twins.begin(), twins.end(), [](const Hauler& h) { return h.time >= kEmergeHook && h.time < kEmergeSeconds; });
    if (still_ && !atWork) {
        for (Node& n : nodes_) {
            n.before = n.at;
        }
        return broke;
    }
    still_ = false;
    dt_ = dt;
    for (Node& n : nodes_) {
        n.before = n.at;
    }
    for (Link& l : links_) {
        l.upBefore = l.up;
    }

    for (size_t c = 0; c < holds_.size(); ++c) {
        for (size_t w = 0; w < std::min(twins.size(), holds_[c].size()); ++w) {
            Hold& hold = holds_[c][w];
            const Hauler& twin = twins[w];
            if (hold.done || twin.time < kHung[c].takenAt) {
                continue;
            }
            const float side = twin.notch.x < 0.0f ? -1.0f : 1.0f;
            if (!hold.on) { // the node where his haft meets it, on the side of the middle: the rest has to reach back to the ring
                hold.on = true;
                hold.node = runs_[c].node + runs_[c].count / 2;
                for (size_t i = 1; i < runs_[c].count; ++i) {
                    const float out = nodes_[runs_[c].node + i].at.x * side;
                    if (out > nodes_[hold.node].at.x * side && out < std::abs(twin.notch.x) + 0.06f) {
                        hold.node = runs_[c].node + i;
                    }
                }
                hold.from = hold.notch = nodes_[hold.node].at;
                nodes_[hold.node].fixed = true;
            }
            if (twin.time >= kEmergeBreaks[c]) {
                hold.done = true;
                nodes_[hold.node].fixed = false;
                nodes_[hold.node].was = nodes_[hold.node].at;
                broke.push_back(breakAt(c, hold.node, side, 1.0f));
            }
        }
    }

    const float h = dt / static_cast<float>(kSubsteps);
    for (int s = 0; s < kSubsteps; ++s) {
        for (Node& n : nodes_) {
            if (n.fixed) {
                continue;
            }
            const nu::Vec3 v = (n.at - n.was) * 0.9955f;
            n.was = n.at;
            n.at += v - kUp * (kGravity * h * h);
        }
        const float part = static_cast<float>(s + 1) / static_cast<float>(kSubsteps);
        for (size_t c = 0; c < holds_.size(); ++c) {
            for (size_t w = 0; w < std::min(twins.size(), holds_[c].size()); ++w) {
                const Hold& hold = holds_[c][w];
                if (hold.on && !hold.done) {
                    const float in = glm::smoothstep(0.0f, 1.0f, (twins[w].time - kHung[c].takenAt) / kHung[c].takes);
                    Node& n = nodes_[hold.node];
                    n.was = n.at;
                    n.at = glm::mix(hold.notch, glm::mix(hold.from, twins[w].notch, in), part);
                }
            }
        }
        solve(bodies);
    }
    for (auto& chain : holds_) {
        for (Hold& hold : chain) {
            if (hold.on && !hold.done) {
                hold.notch = nodes_[hold.node].at;
            }
        }
    }
    float fastest = 0.0f;
    for (const Node& n : nodes_) {
        fastest = std::max(fastest, glm::length(n.at - n.before));
    }
    still_ = !atWork && fastest < 0.03f * dt;
    for (Link& l : links_) {
        const nu::Vec3 along = glm::normalize(nodes_[l.b].at - nodes_[l.a].at + nu::Vec3{1.0e-6f, 0.0f, 0.0f});
        l.up = square(l.up, along);
        if (nodes_[l.a].at.y + nodes_[l.b].at.y < 4.0f * kThick) { // on the stones: one that stands on edge topples, onto the next
            const nu::Vec3 flat = square(glm::cross(along, kUp), along);
            const bool leans = (&l - links_.data()) % 2 != 0;
            const nu::Vec3 lies = flat * (glm::dot(l.up, flat) < 0.0f ? -1.0f : 1.0f) + kUp * (leans ? 0.75f : -0.12f);
            l.up = square(glm::mix(l.up, lies, std::min(9.0f * dt, 1.0f)), along);
        }
    }
    return broke;
}

nu::Mat4 DenChains::link(size_t index, float back) const {
    const Link& l = links_[index];
    const float t = still_ ? 1.0f : 1.0f - std::clamp(back / dt_, 0.0f, 1.0f);
    const nu::Vec3 a = glm::mix(nodes_[l.a].before, nodes_[l.a].at, t);
    const nu::Vec3 b = glm::mix(nodes_[l.b].before, nodes_[l.b].at, t);
    const nu::Vec3 x = glm::normalize(b - a + nu::Vec3{1.0e-6f, 0.0f, 0.0f});
    const nu::Vec3 y = square(glm::mix(l.upBefore, l.up, t), x);
    return {nu::Vec4{x, 0.0f}, nu::Vec4{y, 0.0f}, nu::Vec4{glm::cross(x, y), 0.0f}, nu::Vec4{0.5f * (a + b), 1.0f}};
}

float DenChains::lowest() const {
    float low = 1.0e9f;
    for (const Node& n : nodes_) {
        low = std::min(low, n.at.y);
    }
    return low;
}

} // namespace nine
