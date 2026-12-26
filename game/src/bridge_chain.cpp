#include "bridge_chain.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

constexpr float kGravity = 9.81f;
constexpr int kSubsteps = 10;
constexpr int kRounds = 3;
constexpr float kLies = 0.27f;       ///< The middle of a chain on the ground is this high over it.
constexpr float kBends = 1.20f;      ///< Joints two links apart stay this many pitches apart: links lock before they fold up.
constexpr float kApart = 0.44f;      ///< Links that are no neighbours.
constexpr float kGrip = 0.55f;       ///< Friction on the ground.
constexpr float kGroove = 0.30f;     ///< Up and down on the drum.
constexpr float kFastest = 24.0f;    ///< Metres a second: the air, and the iron in the links, take the rest.
constexpr float kBrakes = 0.04f;     ///< Weight of the links on a drum that is braking: it takes the run out of the whole chain,
constexpr float kBrakeDrag = 9.0f;   ///< this share a second,
constexpr float kRunOut = 2.4f;      ///< and so does the grinding of the links in what still flies along behind it.
constexpr float kPawl = 0.8f;        ///< until the pawl can bite, at this many metres a second.
constexpr nu::Vec3 kUp{0.0f, 1.0f, 0.0f};

[[nodiscard]] nu::Vec3 square(const nu::Vec3& up, const nu::Vec3& along) {
    const nu::Vec3 flat = up - along * glm::dot(up, along);
    const float len = glm::length(flat);
    return len > 1.0e-3f ? flat / len : glm::normalize(glm::cross(along, std::abs(along.z) < 0.9f ? nu::Vec3{0.0f, 0.0f, 1.0f} : kUp));
}

/// Every link lies across the one before, both at 45 degrees: so they rest on the ground, and so they grip the drum.
[[nodiscard]] float rollOf(size_t link) {
    const float k = static_cast<float>(link);
    return (link % 2 == 0 ? 0.785f : -0.785f) + 0.16f * std::sin(k * 2.7f);
}

[[nodiscard]] nu::Vec3 rolled(const nu::Vec3& up, const nu::Vec3& along, float roll) {
    const nu::Vec3 flat = square(up, along);
    return flat * std::cos(roll) + glm::cross(along, flat) * std::sin(roll);
}

[[nodiscard]] float lengthOf(const std::vector<nu::Vec3>& path) {
    float sum = 0.0f;
    for (size_t i = 1; i < path.size(); ++i) {
        sum += glm::distance(path[i - 1], path[i]);
    }
    return sum;
}

} // namespace

std::vector<TollLine> tollLines(const ArenaMap& map) {
    std::vector<TollLine> out;
    for (size_t i = 0; i < map.objects.size(); ++i) {
        const MapObject& anchor = map.objects[i];
        if (anchor.kind != MapObjectKind::Anchor) {
            continue;
        }
        const MapObject* pylon = nullptr;
        for (const MapObject& o : map.objects) {
            if (o.kind == MapObjectKind::Pylon && (pylon == nullptr || glm::distance(o.position, anchor.position) < glm::distance(pylon->position, anchor.position))) {
                pylon = &o;
            }
        }
        if (pylon != nullptr) {
            out.push_back({i, static_cast<size_t>(pylon - map.objects.data()),
                           {anchor.position + kUp * (kShackleHeight * anchor.scale), pylon->position + kUp * kDrumHeight, kTollSag}});
        }
    }
    return out;
}

float ChainFloor::at(const std::vector<float>& grid, nu::Vec2 p) const {
    const nu::Vec2 q = (p - origin) / kCell;
    const float fx = std::clamp(q.x, 0.0f, static_cast<float>(nx - 1) - 1.0e-3f);
    const float fz = std::clamp(q.y, 0.0f, static_cast<float>(nz - 1) - 1.0e-3f);
    const int x = static_cast<int>(fx);
    const int z = static_cast<int>(fz);
    const float u = fx - static_cast<float>(x);
    const float v = fz - static_cast<float>(z);
    const float* a = &grid[static_cast<size_t>(z * nx + x)];
    const float* b = a + nx;
    return (a[0] * (1.0f - u) + a[1] * u) * (1.0f - v) + (b[0] * (1.0f - u) + b[1] * u) * v;
}

bool BridgeChain::onDrum(const nu::Vec3& p, float margin) const {
    const nu::Vec2 d{p.x - drum_.x, p.z - drum_.z};
    return glm::length(d) < kDrumRadius + margin && std::abs(p.y - drum_.y) < kGroove + 0.1f + margin;
}

void BridgeChain::hang(const nu::Vec3& shackle, const nu::Vec3& foot, float yaw, const nu::Vec3& ring, float sag) {
    foot_ = foot;
    yaw_ = yaw;
    drum_ = foot + kUp * kDrumHeight;
    loose_ = running_ = braking_ = runOut_ = false;
    turn_ = turnBefore_ = 0.0f;

    // Where it meets the drum and leaves it: round the side that the pull of both ends presses it onto.
    const nu::Vec2 middle{drum_.x, drum_.z};
    const nu::Vec2 toAnchor = nu::Vec2{shackle.x, shackle.z} - middle;
    const nu::Vec2 toRing = nu::Vec2{ring.x, ring.z} - middle;
    const float side = toAnchor.x * toRing.y - toAnchor.y * toRing.x > 0.0f ? 1.0f : -1.0f;
    const auto touch = [&](const nu::Vec2& to, float s) { // angle of the tangent point
        const float open = std::acos(std::clamp(kDrumRadius / glm::length(to), -1.0f, 1.0f));
        return std::atan2(to.y, to.x) + s * open;
    };
    const float from = touch(toAnchor, -side);
    float round = std::remainder(touch(toRing, side) - from, 2.0f * 3.14159265f);
    if (round * side > 0.0f) { // the long way round is the back of it
        round -= side * 2.0f * 3.14159265f;
    }
    const auto onRim = [&](float a) { return nu::Vec3{middle.x + kDrumRadius * std::cos(a), drum_.y, middle.y + kDrumRadius * std::sin(a)}; };
    std::vector<nu::Vec3> path;
    const auto hangTo = [&](const nu::Vec3& a, const nu::Vec3& b, float low) {
        for (int k = 0; k <= 60; ++k) {
            const float t = static_cast<float>(k) / 60.0f;
            const nu::Vec3 p = glm::mix(a, b, t) - kUp * (4.0f * low * t * (1.0f - t));
            if (path.empty() || glm::distance(path.back(), p) > 1.0e-4f) {
                path.push_back(p);
            }
        }
    };
    hangTo(shackle, onRim(from), sag);
    for (int k = 1; k < 16; ++k) {
        path.push_back(onRim(from + round * static_cast<float>(k) / 16.0f));
    }
    hangTo(onRim(from + round), ring, 0.30f);

    // Links are straight: step along the path in equal chords, and find the pitch that ends on the ring.
    const size_t count = static_cast<size_t>(std::max(4L, std::lround(lengthOf(path) / kTollPitch)));
    nodes_.assign(count + 1, {});
    const auto lay = [&](float pitch) { // false: the path ends before the links do
        size_t seg = 0;
        float t = 0.0f;
        nu::Vec3 at = path.front();
        nodes_[0].at = at;
        for (size_t k = 1; k <= count; ++k) {
            while (seg + 1 < path.size() && glm::distance(path[seg + 1], at) < pitch) {
                ++seg;
                t = 0.0f;
            }
            if (seg + 1 >= path.size()) {
                return false;
            }
            const nu::Vec3 d = path[seg + 1] - path[seg]; // |path[seg] + t d - at| = pitch, the far one of the two
            const nu::Vec3 f = path[seg] - at;
            const float a = glm::dot(d, d);
            const float b = glm::dot(f, d);
            t = std::clamp((-b + std::sqrt(std::max(0.0f, b * b - a * (glm::dot(f, f) - pitch * pitch)))) / a, 0.0f, 1.0f);
            at = path[seg] + d * t;
            nodes_[k].at = at;
        }
        return true;
    };
    float shorter = 0.8f * kTollPitch;
    float longer = 1.2f * kTollPitch;
    for (int k = 0; k < 24; ++k) {
        const float mid = 0.5f * (shorter + longer);
        (lay(mid) ? shorter : longer) = mid;
    }
    pitch_ = shorter;
    (void)lay(pitch_);
    for (size_t k = 0; k <= count; ++k) {
        Node& n = nodes_[k];
        n.was = n.before = n.at;
        n.weight = k == 0 || k == count || onDrum(n.at, 0.05f) ? 0.0f : 1.0f;
    }
    nodes_.front().at = shackle;
    nodes_.back().at = ring;
    std::vector<Landing> none;
    for (int k = 0; k < 240; ++k) { // a parabola is nearly how a chain hangs
        for (int s = 0; s < 4; ++s) {
            substep(1.0f / 240.0f, ring, nullptr, 3.0f, none);
        }
    }
    up_.resize(count);
    for (size_t k = 0; k < count; ++k) {
        up_[k] = rolled(kUp, glm::normalize(nodes_[k + 1].at - nodes_[k].at), rollOf(k));
    }
    upBefore_ = up_;
    for (Node& n : nodes_) {
        n.was = n.before = n.at;
    }
    calm_ = quiet_ = 0.0f;
    still_ = true;
}

void BridgeChain::snap() {
    if (loose_ || nodes_.empty()) {
        return;
    }
    loose_ = true;
    still_ = false;
    calm_ = quiet_ = 0.0f;
    nodes_.front().weight = 1.0f;
    // It was as tight as a bowstring: the end flies back along itself, and no two links of it go quite the same way.
    constexpr size_t kWhips = 14;
    const float h = 1.0f / 60.0f / static_cast<float>(kSubsteps);
    const nu::Vec3 home = glm::normalize(nodes_[std::min(kWhips, links())].at - nodes_.front().at);
    const nu::Vec3 aside = glm::normalize(glm::cross(home, kUp));
    for (size_t i = 0; i < std::min(kWhips, links()); ++i) {
        Node& n = nodes_[i];
        if (n.weight > 0.0f) {
            const float k = 1.0f - static_cast<float>(i) / static_cast<float>(kWhips);
            n.was -= (home * (7.0f * k * k) + kUp * (3.4f * k * k) + aside * (2.2f * k * std::sin(static_cast<float>(i) * 0.7f + 0.6f))) * h;
        }
    }
}

/// All links at once: they form a line, so the pulls between them follow from one sweep there and one back. Nothing is left to stretch.
void BridgeChain::solveLengths() {
    const size_t n = links();
    along_.resize(n);
    diagonal_.resize(n);
    pull_.resize(n);
    float carry = 0.0f; // the off-diagonal of the row before
    for (size_t i = 0; i < n; ++i) {
        const nu::Vec3 d = nodes_[i + 1].at - nodes_[i].at;
        const float len = std::max(glm::length(d), 1.0e-5f);
        along_[i] = d / len;
        const float w = nodes_[i].weight + nodes_[i + 1].weight;
        diagonal_[i] = w > 0.0f ? w + 1.0e-4f : 1.0f;
        pull_[i] = w > 0.0f ? len - pitch_ : 0.0f;
        if (i > 0) {
            carry = -nodes_[i].weight * glm::dot(along_[i - 1], along_[i]);
            const float m = carry / diagonal_[i - 1];
            diagonal_[i] -= m * carry;
            pull_[i] -= m * pull_[i - 1];
        }
    }
    for (size_t i = n; i-- > 0;) {
        if (i + 1 < n) {
            pull_[i] += nodes_[i + 1].weight * glm::dot(along_[i], along_[i + 1]) * pull_[i + 1];
        }
        pull_[i] /= std::max(diagonal_[i], 1.0e-5f);
    }
    for (size_t i = 0; i < n; ++i) {
        nodes_[i].at += along_[i] * (nodes_[i].weight * pull_[i]);
        nodes_[i + 1].at -= along_[i] * (nodes_[i + 1].weight * pull_[i]);
    }
}

void BridgeChain::solveContacts(const ChainFloor* floor) {
    const auto apart = [&](size_t a, size_t b, float least) {
        const nu::Vec3 d = nodes_[b].at - nodes_[a].at;
        const float len = glm::length(d);
        const float w = nodes_[a].weight + nodes_[b].weight;
        if (len < least && len > 1.0e-4f && w > 0.0f) {
            const nu::Vec3 off = d * ((least - len) / (len * w));
            nodes_[a].at -= off * nodes_[a].weight;
            nodes_[b].at += off * nodes_[b].weight;
        }
    };
    for (size_t i = 0; i + 2 < nodes_.size(); ++i) {
        apart(i, i + 2, kBends * pitch_);
    }
    const float c = std::cos(yaw_);
    const float s = std::sin(yaw_);
    for (Node& n : nodes_) {
        if (n.weight <= 0.0f) {
            continue;
        }
        const nu::Vec2 d{n.at.x - drum_.x, n.at.z - drum_.z};
        const float r = glm::length(d);
        const float rise = n.at.y - drum_.y;
        if (r < kDrumRadius + 0.35f && std::abs(rise) < 1.0f) { // round the drum, and in its groove
            if (r < kDrumRadius) {
                const nu::Vec2 out = d * (kDrumRadius / std::max(r, 1.0e-3f) - 1.0f);
                n.at.x += out.x;
                n.at.z += out.y;
            }
            const float play = kGroove + 2.0f * std::max(0.0f, r - kDrumRadius);
            n.at.y = drum_.y + std::clamp(rise, -play, play);
        } else if (const float half = kPylonHalf + kLies; n.at.y < foot_.y + kPylonTop + kLies && r < 1.5f * half) { // down along the stone
            const nu::Vec2 l{d.x * c - d.y * s, d.x * s + d.y * c};
            const nu::Vec2 deep = nu::Vec2{half} - glm::abs(l);
            if (deep.x > 0.0f && deep.y > 0.0f) {
                nu::Vec2 out{0.0f};
                const float over = foot_.y + kPylonTop + kLies - n.at.y;
                const float most = 0.012f + glm::distance(n.at, n.was); // eased out, never flung
                if (over < std::min(deep.x, deep.y)) {
                    n.at.y += std::min(over, most);
                } else if (deep.x < deep.y) {
                    out.x = std::copysign(std::min(deep.x, most), l.x);
                } else {
                    out.y = std::copysign(std::min(deep.y, most), l.y);
                }
                n.at.x += out.x * c + out.y * s;
                n.at.z += -out.x * s + out.y * c;
                n.was = glm::mix(n.was, n.at, 0.02f);
            }
        }
        if (floor != nullptr) {
            const nu::Vec2 p{n.at.x, n.at.z};
            const float under = floor->at(floor->height, p) + kLies - n.at.y;
            if (under > 0.0f) {
                constexpr float e = 0.25f;
                const nu::Vec3 up = glm::normalize(nu::Vec3{floor->at(floor->height, p - nu::Vec2{e, 0.0f}) - floor->at(floor->height, p + nu::Vec2{e, 0.0f}), 2.0f * e,
                                                            floor->at(floor->height, p - nu::Vec2{0.0f, e}) - floor->at(floor->height, p + nu::Vec2{0.0f, e})});
                const float push = under * up.y;
                n.at += up * push;
                const nu::Vec3 went = n.at - n.was;
                const nu::Vec3 slid = went - up * glm::dot(went, up);
                const float far = glm::length(slid);
                n.at -= slid * (far > 1.0e-6f ? std::min(1.0f, kGrip * push / far) : 0.0f);
                n.aground = 0.0f;
            }
        }
    }
}

void BridgeChain::substep(float h, const nu::Vec3& ring, const ChainFloor* floor, float drag, std::vector<Landing>& landed) {
    const float keep = std::exp(-drag * h);
    for (Node& n : nodes_) {
        if (n.weight <= 0.0f) {
            n.was = n.at;
            continue;
        }
        nu::Vec3 v = (n.at - n.was) * keep;
        if (runOut_) {
            const float grind = std::exp(-kRunOut * h);
            v.x *= grind;
            v.z *= grind;
        }
        const float went = glm::length(v) / h;
        v *= n.weight < 1.0f ? std::exp(-kBrakeDrag * h) : went > kFastest ? kFastest / went : calm_ > 1.5f && went < 0.3f ? (n.aground < 0.05f ? 0.9f : 0.985f) : 1.0f;
        n.was = n.at;
        n.at += v - kUp * (kGravity * h * h);
        n.aground += h;
    }
    nodes_.back().at = ring;
    const std::vector<Node>& now = nodes_;
    std::vector<float> fell;
    if (floor != nullptr) {
        fell.resize(now.size());
        for (size_t i = 0; i < now.size(); ++i) {
            fell[i] = now[i].aground > 0.35f ? (now[i].was.y - now[i].at.y) / h : 0.0f;
        }
    }
    if (loose_) { // it falls over itself
        for (size_t i = 0; i < nodes_.size(); ++i) {
            for (size_t j = i + 3; j < nodes_.size(); ++j) {
                const nu::Vec3 d = nodes_[j].at - nodes_[i].at;
                const float len = glm::length(d);
                const float w = nodes_[i].weight + nodes_[j].weight;
                if (len < kApart && len > 1.0e-4f && w > 0.0f) {
                    const nu::Vec3 off = d * (0.4f * (kApart - len) / (len * w));
                    nodes_[i].at -= off * nodes_[i].weight;
                    nodes_[j].at += off * nodes_[j].weight;
                }
            }
        }
    }
    for (int round = 0; round < kRounds; ++round) {
        solveContacts(floor);
        solveLengths();
    }
    if (floor == nullptr) {
        return;
    }
    for (size_t i = 0; i < nodes_.size(); ++i) {
        Node& n = nodes_[i];
        if (n.weight <= 0.0f) {
            continue;
        }
        if (n.aground <= 0.0f) { // iron on stone does not bounce
            const float up = n.at.y - n.was.y;
            n.was.y += std::max(0.0f, up);
            n.was = glm::mix(n.was, n.at, 0.02f);
        }
        const float ink = floor->at(floor->ink, {n.at.x, n.at.z});
        const bool wet = n.at.y < ink;
        if (wet) {
            n.was = glm::mix(n.was, n.at, 0.03f);
        }
        if (fell[i] > 2.5f && (n.aground <= 0.0f || (wet && n.was.y >= ink))) {
            landed.push_back({n.at, fell[i], wet});
        }
    }
}

std::vector<BridgeChain::Landing> BridgeChain::step(float dt, const nu::Vec3& ring, bool running, const ChainFloor* floor) {
    std::vector<Landing> landed;
    for (Node& n : nodes_) {
        n.before = n.at;
    }
    upBefore_ = up_;
    turnBefore_ = turn_;
    if (nodes_.empty()) {
        return landed;
    }
    const nu::Vec3 from = nodes_.back().at;
    const bool pulled = glm::distance(from, ring) > 1.0e-4f || running != running_;
    if (still_ && !pulled) {
        return landed;
    }
    still_ = false;
    dt_ = dt;
    calm_ = pulled || running ? 0.0f : calm_ + dt;
    if (running != running_) {
        running_ = running;
        braking_ = !running;
        runOut_ = !running;
        for (size_t i = 1; i + 1 < nodes_.size(); ++i) {
            nodes_[i].weight = 1.0f;
        }
    }
    const float h = dt / static_cast<float>(kSubsteps);
    const float drag = 0.25f + 0.6f * std::max(0.0f, calm_ - 1.2f); // it does not swing for ever
    for (int s = 0; s < kSubsteps; ++s) {
        substep(h, glm::mix(from, ring, static_cast<float>(s + 1) / static_cast<float>(kSubsteps)), floor, drag, landed);
        float turned = 0.0f;
        int holding = 0;
        for (const Node& n : nodes_) {
            if ((running_ || braking_) && onDrum(n.at, 0.05f)) {
                const nu::Vec2 r{n.at.x - drum_.x, n.at.z - drum_.z};
                turned += (r.y * (n.at.x - n.was.x) - r.x * (n.at.z - n.was.z)) / glm::dot(r, r);
                ++holding;
            }
        }
        turned /= static_cast<float>(std::max(holding, 1));
        turn_ += turned;
        if (braking_) {
            braking_ = std::abs(turned) * kDrumRadius > kPawl * h;
            for (size_t i = 1; i + 1 < nodes_.size(); ++i) {
                nodes_[i].weight = !onDrum(nodes_[i].at, 0.05f) ? 1.0f : braking_ ? kBrakes : 0.0f;
            }
        }
    }
    turnLinks(dt, floor);

    float fastest = 0.0f;
    for (const Node& n : nodes_) {
        fastest = std::max(fastest, glm::distance(n.at, n.before));
    }
    quiet_ = fastest < 0.10f * dt ? quiet_ + dt : 0.0f;
    still_ = !running && !braking_ && !pulled && (quiet_ > 0.25f || calm_ > 12.0f);
    return landed;
}

void BridgeChain::settle(const nu::Vec3& ring, bool running, const ChainFloor* floor) {
    if (nodes_.empty()) {
        return;
    }
    constexpr float kStep = 1.0f / 60.0f;
    const nu::Vec3 from = nodes_.back().at;
    if (running) { // the leaf comes down
        const nu::Vec3 mid = 0.5f * (from + ring) + kUp * (0.2f * glm::distance(from, ring));
        for (int k = 1; k <= 90; ++k) {
            const float t = static_cast<float>(k) / 90.0f;
            (void)step(kStep, glm::mix(glm::mix(from, mid, t), glm::mix(mid, ring, t), t), true, floor);
        }
    }
    for (int k = 0; k < 1200; ++k) {
        (void)step(kStep, ring, false, floor);
        if (still_) {
            break;
        }
    }
    for (Node& n : nodes_) {
        n.was = n.before = n.at;
    }
    upBefore_ = up_;
    turnBefore_ = turn_;
    still_ = true;
}

void BridgeChain::turnLinks(float dt, const ChainFloor* floor) {
    for (size_t i = 0; i < up_.size(); ++i) {
        const nu::Vec3 along = glm::normalize(nodes_[i + 1].at - nodes_[i].at + nu::Vec3{1.0e-6f, 0.0f, 0.0f});
        up_[i] = square(up_[i], along);
        const bool lies = floor != nullptr && std::max(nodes_[i].aground, nodes_[i + 1].aground) < 0.05f;
        const bool wound = onDrum(0.5f * (nodes_[i].at + nodes_[i + 1].at), 0.0f);
        if (lies || wound) { // it settles across the one before
            const nu::Vec3 want = rolled(kUp, along, rollOf(i));
            up_[i] = square(glm::mix(up_[i], glm::dot(up_[i], want) < 0.0f ? -want : want, std::min(8.0f * dt, 1.0f)), along);
        }
    }
}

nu::Mat4 BridgeChain::link(size_t index, float back) const {
    const float t = still_ ? 1.0f : 1.0f - std::clamp(back / dt_, 0.0f, 1.0f);
    const nu::Vec3 a = glm::mix(nodes_[index].before, nodes_[index].at, t);
    const nu::Vec3 b = glm::mix(nodes_[index + 1].before, nodes_[index + 1].at, t);
    const nu::Vec3 x = glm::normalize(b - a + nu::Vec3{1.0e-6f, 0.0f, 0.0f});
    const nu::Vec3 y = square(glm::mix(upBefore_[index], up_[index], t), x);
    return {nu::Vec4{x, 0.0f}, nu::Vec4{y, 0.0f}, nu::Vec4{glm::cross(x, y), 0.0f}, nu::Vec4{0.5f * (a + b), 1.0f}};
}

float BridgeChain::drumTurn(float back) const {
    return glm::mix(turnBefore_, turn_, still_ ? 1.0f : 1.0f - std::clamp(back / dt_, 0.0f, 1.0f));
}

} // namespace nine
