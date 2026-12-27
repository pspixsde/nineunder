#include "sludge_rig.hpp"

#include "nu/core/log.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace nine {
namespace {

constexpr nu::Vec3 kUp{0.0f, 1.0f, 0.0f};
constexpr float kThinnest = 0.6f; ///< Of its thickness, stretched out as far as it goes.
constexpr float kSag = 9.0f;       ///< m/s^2: it is held up by muscle, so it falls slower than it would.
constexpr float kCordGravity = 14.0f;

nu::Vec3 spot(const nu::Mat4& m) {
    return nu::Vec3{m[3]};
}

nu::Vec3 bezier(const nu::Vec3& a, const nu::Vec3& b, const nu::Vec3& c, float t) {
    return glm::mix(glm::mix(a, b, t), glm::mix(b, c, t), t);
}

nu::Vec3 unitOr(const nu::Vec3& v, const nu::Vec3& other) {
    const float len = glm::length(v);
    return len > 1.0e-5f ? v / len : other;
}

/// The shortest turn from one unit direction to another.
nu::Mat3 turnTo(const nu::Vec3& from, const nu::Vec3& to) {
    const float d = glm::dot(from, to);
    if (d < -0.9999f) {
        const nu::Vec3 axis = glm::normalize(glm::cross(from, std::abs(from.x) < 0.8f ? nu::Vec3{1.0f, 0.0f, 0.0f} : kUp));
        return nu::Mat3{glm::mat3_cast(glm::angleAxis(3.14159265f, axis))};
    }
    const nu::Vec3 c = glm::cross(from, to);
    return nu::Mat3{glm::mat3_cast(glm::normalize(nu::Quat{1.0f + d, c.x, c.y, c.z}))};
}

/// `along` times as long in the direction `d`, `across` times as thick.
nu::Mat3 drawn(const nu::Vec3& d, float along, float across) {
    return nu::Mat3{across} + glm::outerProduct(d, d) * (along - across);
}

} // namespace

void SludgeRig::load(const nu::Skeleton& skeleton) {
    const auto rest = [&](int joint) { return -nu::Vec3{skeleton.joints[static_cast<size_t>(joint)].inverseBind[3]}; }; // no joint is turned in the bind pose
    usable_ = true;
    const auto find = [&](const std::string& name) {
        const int joint = skeleton.find(name);
        usable_ = usable_ && joint >= 0;
        return std::max(joint, 0);
    };
    for (size_t i = 0; i < tentacle_.size(); ++i) {
        tentacle_[i] = find(i + 1 < tentacle_.size() ? "tent_" + std::to_string(i) : "club");
        spacing_[i] = i > 0 ? glm::distance(rest(tentacle_[i]), rest(tentacle_[i - 1])) : 0.0f;
    }
    constexpr std::array kLegs{"fl", "fr", "hl", "hr"};
    for (size_t i = 0; i < pads_.size(); ++i) {
        const std::string leg = kLegs[i];
        knees_[i] = find(leg + "_knee");
        pads_[i] = {find(leg + "_foot")};
        for (int t = 1; t <= 4; ++t) {
            pads_[i].push_back(find(leg + "_toe_" + std::to_string(t)));
        }
    }
    trunk_ = {find("spine_1"), find("spine_2"), find("chest")};
    flesh_ = {find("hump"), find("belly"), find("rump")};
    cords_.clear();
    const auto cord = [&](const std::string& name, Slime kind) {
        Cord c;
        c.upper = find(name + "_a");
        c.lower = find(name + "_b");
        c.parent = skeleton.joints[static_cast<size_t>(c.upper)].parent;
        c.kind = kind;
        const nu::Vec3 way = rest(c.lower) - rest(c.upper);
        c.rest = unitOr(way, -kUp);
        c.length = {glm::length(way), glm::length(way) * 0.58f / 0.42f}; // rig.py: the lower joint sits at 42 %
        cords_.push_back(c);
    };
    for (int i = 1; i <= 5; ++i) {
        cord("rope_" + std::to_string(i), Slime::Rope);
    }
    for (int i = 1; i <= 7; ++i) {
        cord("drip_" + std::to_string(i), Slime::Drip);
    }
    for (int i = 1; i <= 4; ++i) {
        cord("under_" + std::to_string(i), Slime::Under);
    }
    if (!usable_) {
        NU_LOG_WARN("The walking sludge's model lacks joints: its tentacle and slime stay as its clips have them");
    }
}

void SludgeRig::bend(SludgeLimbs& limbs, const Enemy& e, const EnemyArchetype& arch, nu::Pose& pose, float dt) const {
    if (!usable_) {
        return;
    }
    // Its trunk follows him.
    const SludgeState& s = e.sludge;
    nu::Vec2 want{0.0f};
    if (s.looking && e.alive && e.staggerTimer <= 0.0f && s.move != SludgeMove::Fall && s.move != SludgeMove::Land) {
        const nu::Vec3 to{glm::inverse(sludgeFrame(s, arch.halfHeight)) * nu::Vec4{s.look, 1.0f}};
        const float flat = std::max(0.3f, glm::length(nu::Vec2{to.x, to.z}));
        const float behind = 1.0f - glm::smoothstep(1.7f, 2.6f, std::abs(std::atan2(to.x, to.z)));
        const float busy = e.ai == EnemyAiState::Lunge || e.ai == EnemyAiState::Recover ? 0.35f : 1.0f;
        want = nu::Vec2{std::clamp(std::atan2(to.x, to.z), -0.75f, 0.75f), std::clamp(std::atan2(to.y - 1.3f, flat), -0.2f, 0.75f)} * (behind * busy);
    }
    limbs.look += (want - limbs.look) * std::min(1.0f, 5.0f * dt);
    const nu::Quat turn = glm::angleAxis(limbs.look.x / 3.0f, kUp) * glm::angleAxis(-0.75f * limbs.look.y / 3.0f, nu::Vec3{1.0f, 0.0f, 0.0f});
    for (const int joint : trunk_) {
        auto& r = pose[static_cast<size_t>(joint)].rotation;
        r = turn * r;
    }
    // A blow goes through it like through jelly.
    if (e.hitFlashTimer > limbs.flash + 1.0e-4f) {
        limbs.wobbleRate += e.alive ? 2.6f : 1.5f;
    }
    limbs.flash = e.hitFlashTimer;
    limbs.wobbleRate += (-260.0f * limbs.wobble - 9.0f * limbs.wobbleRate) * dt;
    limbs.wobble = std::clamp(limbs.wobble + limbs.wobbleRate * dt, -0.14f, 0.14f);
    float sign = 1.0f;
    for (const int joint : flesh_) {
        const float w = limbs.wobble * sign;
        pose[static_cast<size_t>(joint)].scale *= nu::Vec3{1.0f + w, 1.0f - w, 1.0f + 0.7f * w};
        sign = -sign;
    }
    auto& chest = pose[static_cast<size_t>(trunk_.back())].rotation;
    chest = glm::angleAxis(-0.55f * limbs.wobble, nu::Vec3{1.0f, 0.0f, 0.35f}) * chest;
}

void SludgeRig::hang(SludgeLimbs& limbs, const Enemy& e, const EnemyArchetype& arch, const nu::Skeleton& skeleton, const nu::Pose& pose, const nu::Mat4& root, std::vector<nu::Mat4>& globals,
                     std::vector<nu::Mat4>& palette, float dt) const {
    if (!usable_ || dt <= 0.0f) {
        return;
    }
    for (size_t leg = 0; leg < pads_.size(); ++leg) {
        const float rise = e.sludge.pads[leg];
        globals[static_cast<size_t>(knees_[leg])][3].y += 0.55f * rise;
        for (const int joint : pads_[leg]) {
            globals[static_cast<size_t>(joint)][3].y += rise;
        }
    }
    if (limbs.ready && glm::distance(limbs.at[0], spot(root * globals[static_cast<size_t>(tentacle_[0])])) > 2.5f) {
        limbs.ready = false; // it was put somewhere else
    }
    tentacle(limbs, e, arch, root, globals, dt);
    slime(limbs, e, pose, root, globals, dt);
    limbs.ready = true;
    const auto finish = [&](int joint) {
        palette[static_cast<size_t>(joint)] = globals[static_cast<size_t>(joint)] * skeleton.joints[static_cast<size_t>(joint)].inverseBind;
    };
    for (size_t leg = 0; leg < pads_.size(); ++leg) {
        finish(knees_[leg]);
        std::for_each(pads_[leg].begin(), pads_[leg].end(), finish);
    }
    std::for_each(tentacle_.begin(), tentacle_.end(), finish);
    for (const Cord& c : cords_) {
        finish(c.upper);
        finish(c.lower);
    }
}

void SludgeRig::tentacle(SludgeLimbs& limbs, const Enemy& e, const EnemyArchetype& arch, const nu::Mat4& root, std::vector<nu::Mat4>& globals, float dt) const {
    constexpr size_t kLast = SludgeLimbs::kTentacle - 1;
    const SludgeState& s = e.sludge;
    std::array<nu::Vec3, SludgeLimbs::kTentacle> clip;
    for (size_t i = 0; i < clip.size(); ++i) {
        clip[i] = spot(root * globals[static_cast<size_t>(tentacle_[i])]);
    }
    if (!limbs.ready) {
        limbs.at = limbs.was = clip;
    }
    // Where the blow has it: `held` 0..1 of the way from the clip, along a curve from its shoulder over `bow` to `tip`.
    const bool beats = e.alive && e.staggerTimer <= 0.0f && s.blow != SludgeBlow::Claw && (s.move == SludgeMove::Perch || s.move == SludgeMove::Ground);
    const bool swings = beats && e.ai == EnemyAiState::Lunge;
    const bool draws = beats && e.ai == EnemyAiState::Recover;
    if (swings && !limbs.swinging) {
        limbs.swungFrom = limbs.at[kLast];
    }
    limbs.swinging = swings;
    const SludgeTiming timing = sludgeTiming(s.blow);
    const float time = swings ? timing.swing - e.lungeTimer : timing.recover - e.recoverTimer;
    const float part = std::clamp(time / timing.swing, 0.0f, 1.0f);
    float held = 0.0f;
    float shake = 0.0f;
    nu::Vec3 tip = clip[kLast], bow = clip[kLast / 2];
    const nu::Vec3 base = clip[0];
    if (swings || draws) {
        const nu::Vec3 dir = glm::normalize(nu::Vec3{e.lungeDir.x, 0.0f, e.lungeDir.z} + nu::Vec3{0.0f, 0.0f, 1.0e-5f});
        if (s.blow == SludgeBlow::Strike) {
            const float out = strikeOut(time, draws);
            held = glm::smoothstep(0.0f, 0.22f, out);
            tip = glm::mix(clip[kLast], s.tip, out);
            const nu::Vec3 way = unitOr(tip - base, dir);
            const nu::Vec3 side = unitOr(glm::cross(way, s.up), dir);
            const float slack = 4.0f * out * (1.0f - out);
            bow = glm::mix(base, tip, 0.5f) + side * (swings ? 1.1f * slack : 0.0f) - kUp * (draws ? 1.6f * slack : 0.0f);
            shake = draws ? 0.05f * glm::smoothstep(0.0f, 0.1f, time) * (1.0f - glm::smoothstep(0.0f, kSludgeStuck, time)) + 0.018f * out : 0.0f;
        } else if (s.blow == SludgeBlow::Lash) {
            const float k = swings ? part * part * (3.0f - 2.0f * part) : 1.0f;
            held = swings ? glm::smoothstep(0.0f, 0.3f, part) : blowHeld(time, s.blow);
            tip = bezier(limbs.swungFrom, e.position + kUp * 4.2f + dir * 0.9f, s.tip, k);
            bow = glm::mix(base, tip, 0.45f) + kUp * glm::mix(1.7f, 0.55f, k);
            shake = draws ? 0.05f * std::max(0.0f, 1.0f - time / 0.18f) : 0.0f;
        } else {
            const auto round = [&](float bearing, float reach, float high) {
                return e.position + glm::angleAxis(bearing, kUp) * dir * reach + kUp * high;
            };
            held = swings ? glm::smoothstep(0.0f, 0.25f, part) : blowHeld(time, s.blow);
            const float now = swings ? sweepBearing(part) : sweepBearing(1.0f) + 0.25f * glm::smoothstep(0.0f, 0.2f, time);
            const float lagging = swings ? sweepBearing(part - 0.16f) : now;
            tip = round(now, arch.sweepReach - 0.25f, 0.55f);
            bow = round(lagging, 0.55f * arch.sweepReach, 0.95f);
        }
    }
    // What gravity does to it that the clips do not have: they are made for a floor, or for a ceiling.
    const bool clings = s.move == SludgeMove::Perch;
    const nu::Vec3 sag = (-kUp - (clings ? s.up : -s.up)) * kSag;
    const nu::Vec3 origin = spot(root);
    const bool lands = s.move != SludgeMove::Fall;
    std::array<nu::Vec3, SludgeLimbs::kTentacle> next = limbs.at;
    next[0] = base;
    for (size_t i = 1; i < next.size(); ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(kLast);
        // Left alone it follows its clip, the later the farther out.
        const nu::Vec3 speed = (limbs.at[i] - limbs.was[i]) * 0.90f;
        nu::Vec3 free = limbs.at[i] + speed + sag * (u * dt * dt);
        free += (clip[i] - free) * glm::mix(0.62f, 0.13f, u);
        const nu::Vec3 apart = free - next[i - 1];
        free = next[i - 1] + unitOr(apart, -kUp) * std::min(glm::length(apart), 1.12f * spacing_[i]);
        if (lands) {
            free += s.up * std::max(0.0f, (i == kLast ? 0.17f : 0.09f) - glm::dot(free - origin, s.up));
        }
        nu::Vec3 blown = bezier(base, bow, tip, u);
        if (shake > 0.0f) {
            const float a = 2.2f * u * 6.2831853f + 85.0f * time;
            blown += (s.ahead * std::sin(a) + s.up * std::cos(1.3f * a)) * (shake * std::sin(3.14159265f * u));
        }
        next[i] = glm::mix(free, blown, held);
    }
    limbs.was = limbs.at;
    limbs.at = next;

    const nu::Mat4 inverse = glm::inverse(root);
    const float fat = 1.0f / std::max(1.0e-3f, glm::length(nu::Vec3{root[0]}));
    const nu::Mat3 facing{nu::Vec3{root[0]} * fat, nu::Vec3{root[1]} / std::max(1.0e-3f, glm::length(nu::Vec3{root[1]})), nu::Vec3{root[2]} * fat};
    for (size_t i = 0; i < next.size(); ++i) {
        auto& global = globals[static_cast<size_t>(tentacle_[i])];
        const size_t a = i < kLast ? i : kLast - 1;
        const nu::Vec3 was = clip[a + 1] - clip[a];
        const nu::Vec3 is = next[a + 1] - next[a];
        const float stretch = i < kLast ? glm::length(is) / spacing_[a + 1] : 1.0f;
        const float thin = i < kLast ? std::clamp(std::pow(std::max(stretch, 0.6f), -0.28f), kThinnest, 1.1f) : 1.0f + 0.25f * held * (s.blow == SludgeBlow::Strike ? 1.0f : 0.4f);
        const nu::Mat3 turned = turnTo(unitOr(was, kUp), unitOr(is, unitOr(was, kUp))) * facing * nu::Mat3{glm::mat3_cast(glm::normalize(glm::quat_cast(nu::Mat3{global})))};
        const nu::Vec3 rest = glm::transpose(turned) * unitOr(is, kUp); // the way it points in the bind pose
        const nu::Mat3 m = turned * drawn(rest, i < kLast ? stretch : thin, thin);
        nu::Mat4 world{nu::Vec4{m[0], 0.0f}, nu::Vec4{m[1], 0.0f}, nu::Vec4{m[2], 0.0f}, nu::Vec4{next[i], 1.0f}};
        global = inverse * world;
    }
}

void SludgeRig::slime(SludgeLimbs& limbs, const Enemy& e, const nu::Pose& pose, const nu::Mat4& root, std::vector<nu::Mat4>& globals, float dt) const {
    const nu::Vec3 up = e.sludge.up;
    const nu::Vec3 origin = spot(root);
    const nu::Mat4 inverse = glm::inverse(root);
    const float melted = e.alive ? 1.0f : std::max(0.0f, 1.0f - 1.6f * sludgeMelt(e.deathTime));
    for (size_t i = 0; i < cords_.size() && i < SludgeLimbs::kCords; ++i) {
        const Cord& c = cords_[i];
        const nu::Vec3 base{root * globals[static_cast<size_t>(c.parent)] * nu::Vec4{pose[static_cast<size_t>(c.upper)].translation, 1.0f}};
        auto& at = limbs.cord[i];
        auto& was = limbs.cordWas[i];
        std::array<float, 2> length = c.length;
        float shown = melted;
        if (c.kind == Slime::Rope) {
            // It sticks to what it stands on, and is drawn after it.
            const float high = glm::dot(base - origin, up);
            const nu::Vec3 below = base - up * (high - 0.02f);
            if (!limbs.ready || e.sludge.move == SludgeMove::Fall) {
                limbs.held[i] = below;
            }
            limbs.held[i] += (below - limbs.held[i]) * std::min(1.0f, 5.0f * dt);
            limbs.held[i] += up * (glm::dot(below - limbs.held[i], up));
            const nu::Vec3 to = limbs.held[i] - base;
            const float full = length[0] + length[1];
            const float reach = std::clamp(glm::length(to), 0.3f * full, 1.9f * full);
            const nu::Vec3 end = base + unitOr(to, -up) * reach;
            at = {glm::mix(base, end, length[0] / full), end};
            was = at;
            shown *= 1.0f - glm::smoothstep(1.7f, 2.4f, glm::length(to) / full);
        } else {
            const float down = c.kind == Slime::Drip ? glm::smoothstep(-0.6f, -0.1f, up.y) : glm::smoothstep(0.05f, 0.6f, -up.y);
            shown *= down;
            if (!limbs.ready) {
                at = {base - kUp * length[0], base - kUp * (length[0] + length[1])};
                was = at;
            }
            nu::Vec3 above = base;
            for (size_t k = 0; k < at.size(); ++k) {
                const nu::Vec3 speed = (at[k] - was[k]) * 0.965f;
                was[k] = at[k];
                const nu::Vec3 to = at[k] + speed - kUp * (kCordGravity * dt * dt) - above;
                // Quick turns draw it out.
                at[k] = above + unitOr(to, -kUp) * std::clamp(glm::length(to), 0.9f * length[k], 1.35f * length[k]);
                above = at[k];
            }
        }
        nu::Vec3 above = base;
        for (size_t k = 0; k < at.size(); ++k) {
            const nu::Vec3 way = at[k] - above;
            const float stretch = std::max(0.05f, glm::length(way) / length[k]);
            const float thin = std::clamp(1.0f / std::sqrt(stretch), 0.55f, 1.25f);
            const nu::Mat3 m = turnTo(c.rest, unitOr(way, c.rest)) * drawn(c.rest, stretch, thin) * std::max(shown, 0.002f);
            globals[static_cast<size_t>(k == 0 ? c.upper : c.lower)] =
                inverse * nu::Mat4{nu::Vec4{m[0], 0.0f}, nu::Vec4{m[1], 0.0f}, nu::Vec4{m[2], 0.0f}, nu::Vec4{glm::mix(base, above, shown > 0.01f ? 1.0f : 0.0f), 1.0f}};
            above = at[k];
        }
    }
}

} // namespace nine
