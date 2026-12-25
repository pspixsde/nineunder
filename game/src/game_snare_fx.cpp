// How the Wardens' chain snare looks: round his head, in the air, about Scoriath and in pieces. Every link is drawn on
// its own (kit pieces snare_link, snare_ring and snare_ball: assets/source/env/kit_snare.py).
#include "game_app.hpp"

#include "clip_file.hpp"
#include "game_math.hpp"

#include "nu/core/log.hpp"
#include "nu/core/paths.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <numbers>

namespace nine {
namespace {

constexpr nu::Vec3 kUp{0.0f, 1.0f, 0.0f};
constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kArm = kSnareLink * static_cast<float>(kSnareArmLinks); ///< Metres.
constexpr float kOpen = 0.16f;      ///< Seconds after the throw until the three chains stand wide.
constexpr float kFlightSpin = 23.0f; ///< Radians a second.
constexpr int kLooseEnd = 6;        ///< Links still flying round him while the rest already lies tight.

[[nodiscard]] nu::Vec3 heading(float yaw) {
    return {std::sin(yaw), 0.0f, std::cos(yaw)};
}

/// A link from `a` to `b`, every other one turned on its side. `out`: away from what it lies on.
[[nodiscard]] nu::Mat4 linkFrame(const nu::Vec3& a, const nu::Vec3& b, nu::Vec3 out, float roll) {
    const nu::Vec3 gap = b - a;
    const nu::Vec3 along = glm::dot(gap, gap) > 1.0e-10f ? glm::normalize(gap) : nu::Vec3{1.0f, 0.0f, 0.0f};
    if (std::abs(glm::dot(out, along)) > 0.97f) {
        out = nu::Vec3{out.y, out.z, out.x};
    }
    const nu::Vec3 up = glm::normalize(out - along * glm::dot(out, along));
    nu::Mat4 m{1.0f};
    m[0] = nu::Vec4{along, 0.0f};
    m[1] = nu::Vec4{up, 0.0f};
    m[2] = nu::Vec4{glm::cross(along, up), 0.0f};
    m[3] = nu::Vec4{0.5f * (a + b), 1.0f};
    return m * glm::rotate(nu::Mat4{1.0f}, roll, nu::Vec3{1.0f, 0.0f, 0.0f});
}

/// A ball hung at `at` on a chain that pulls it from `towards`.
[[nodiscard]] nu::Mat4 ballFrame(const nu::Vec3& at, const nu::Vec3& towards, float roll) {
    nu::Mat4 m = linkFrame(at, towards, kUp, roll);
    m[3] = nu::Vec4{at, 1.0f};
    return m;
}

struct Shape {
    std::vector<nu::Mat4> links;
    std::vector<nu::Mat4> balls;
    std::optional<nu::Mat4> ring;
};

/// Chain through `points`, one link a gap.
void lay(std::span<const nu::Vec3> points, const nu::Vec3& out, Shape& shape) {
    for (size_t k = 0; k + 1 < points.size(); ++k) {
        shape.links.push_back(linkFrame(points[k], points[k + 1], out, (k % 2 == 0 ? 0.25f : -0.25f) * kPi));
    }
}

/// Round his head: one chain in his fist, the ring at its end, the other two trailing out beyond it.
struct Whirl {
    nu::Vec3 hand{0.0f};
    float at = 0.0f;    ///< Where the ring stands round him.
    float way = 1.0f;   ///< Round which way.
    float lift = 0.0f;  ///< Radians over the level.
    float out = 1.0f;   ///< 0..1 of the chain has come through his fist.
    float speed = 0.0f; ///< 0..1

    [[nodiscard]] nu::Vec3 point(float s, float aside) const {
        const float back = way * (0.10f + 0.34f * speed) * s; // its far end hangs behind
        const float down = lift - 0.10f * s * (1.0f - 0.6f * speed);
        return hand + s * (std::cos(down) * heading(at - back + aside) + std::sin(down) * kUp);
    }
    [[nodiscard]] nu::Vec3 ring() const { return point(std::max(0.0f, kArm - (1.0f - out) * 2.0f * kArm), 0.0f); }
};

[[nodiscard]] Whirl whirlAt(const nu::Vec3& hand, float yaw, bool mirrored, float time) {
    Whirl w;
    w.hand = hand;
    w.way = mirrored ? -1.0f : 1.0f;
    w.at = yaw + w.way * (-0.5f * kPi - 2.0f * kPi * (snareTurns(kSnareLoose) - snareTurns(time)));
    w.speed = glm::smoothstep(kSnareDraw, kSnareLoose, time);
    w.lift = glm::mix(-1.45f, 0.14f, glm::smoothstep(kSnareDraw, kSnareWhirl + 0.12f, time));
    w.out = glm::smoothstep(kSnareDraw - 0.16f, kSnareWhirl, time);
    return w;
}

[[nodiscard]] Shape whirlShape(const Whirl& w) {
    Shape shape;
    const float in = (1.0f - w.out) * 2.0f * kArm; // still behind his fist
    std::vector<nu::Vec3> points;
    const auto arm = [&](float from, float aside) {
        points.clear();
        for (int k = 0; k <= kSnareArmLinks; ++k) {
            const float s = from + kSnareLink * static_cast<float>(k) - in;
            if (s >= 0.0f) {
                points.push_back(w.point(s, aside * static_cast<float>(k) / static_cast<float>(kSnareArmLinks)));
            }
        }
        lay(points, kUp, shape);
    };
    arm(0.0f, 0.0f);
    if (kArm > in) {
        shape.ring = linkFrame(w.point(kArm - in - 0.05f, 0.0f), w.point(kArm - in + 0.05f, 0.0f), kUp, 0.0f);
    }
    for (const float aside : {0.17f, -0.17f}) {
        arm(kArm, aside);
        if (points.size() > 1) {
            shape.balls.push_back(ballFrame(points.back() + glm::normalize(points.back() - points[points.size() - 2]) * kSnareBall, points.back(), 0.0f));
        }
    }
    // The third hangs out of the bottom of his fist.
    const nu::Vec3 below = w.hand - kUp * 0.34f - heading(w.at) * (0.10f * w.speed);
    if (w.out > 0.2f) {
        const std::array<nu::Vec3, 3> stub{w.hand, glm::mix(w.hand, below, 0.5f), below};
        lay(stub, heading(w.at), shape);
        shape.balls.push_back(ballFrame(below - kUp * kSnareBall, below, 0.0f));
    }
    return shape;
}

[[nodiscard]] Shape flightShape(const nu::Vec3& ring, const nu::Vec3& velocity, float age, float yaw, float way) {
    Shape shape;
    const nu::Vec3 dir = glm::normalize(nu::Vec3{velocity.x, 0.0f, velocity.z} + nu::Vec3{1.0e-5f, 0.0f, 0.0f});
    const float open = glm::smoothstep(0.0f, kOpen, age);
    // It leaves his hand level and turns its face to whoever it is meant for.
    const nu::Vec3 axis = glm::normalize(kUp + dir * (1.1f * open));
    const nu::Vec3 side = glm::normalize(glm::cross(axis, dir));
    const nu::Vec3 ahead = glm::cross(side, axis);
    const float spin = yaw - way * 0.5f * kPi - std::atan2(dir.x, dir.z) + way * kFlightSpin * age;
    const auto spoke = [&](float angle) { return ahead * std::cos(angle) + side * std::sin(angle); };
    const std::array<float, kSnareArms> gathered{kPi, 0.17f, -0.17f};
    const std::array<float, kSnareArms> wide{kPi, kPi / 3.0f, -kPi / 3.0f};
    for (size_t arm = 0; arm < gathered.size(); ++arm) {
        const float angle = spin + glm::mix(gathered[arm], wide[arm], open);
        std::array<nu::Vec3, static_cast<size_t>(kSnareArmLinks) + 1> points;
        for (size_t k = 0; k < points.size(); ++k) {
            const float s = 0.06f + kSnareLink * static_cast<float>(k);
            points[k] = ring + spoke(angle - way * 0.42f * s) * s + axis * (0.05f * std::sin(9.0f * age + 5.0f * s + static_cast<float>(arm)));
        }
        lay(points, axis, shape);
        const nu::Vec3 end = glm::normalize(points.back() - points[points.size() - 2]);
        shape.balls.push_back(ballFrame(points.back() + end * kSnareBall, points.back(), 0.0f));
    }
    nu::Mat4 m{1.0f};
    m[0] = nu::Vec4{spoke(spin), 0.0f};
    m[1] = nu::Vec4{axis, 0.0f};
    m[2] = nu::Vec4{glm::cross(spoke(spin), axis), 0.0f};
    m[3] = nu::Vec4{ring, 1.0f};
    shape.ring = m;
    return shape;
}

} // namespace

void GameApp::loadBonds() {
    const auto path = nu::Paths::resolveData("models/character/chr_scoriath_bonds.json");
    std::ifstream file(path);
    if (!file) {
        NU_LOG_WARN("Missing {}: nothing shows on him when he is bound", path.string());
        return;
    }
    const nlohmann::json doc = nlohmann::json::parse(file, nullptr, false);
    bondStrands_.clear();
    for (const auto& strand : doc.value("strands", nlohmann::json::array())) {
        std::vector<SkinPoint>& points = bondStrands_.emplace_back();
        for (const auto& row : strand) { // x y z, normal, four joints, their weights
            SkinPoint p;
            p.position = {row[0], row[1], row[2]};
            p.normal = {row[3], row[4], row[5]};
            for (int i = 0; i < 4; ++i) {
                p.skin.joints[i] = row[static_cast<size_t>(6 + i)];
                p.skin.weights[i] = row[static_cast<size_t>(10 + i)];
            }
            points.push_back(p);
        }
    }
}

std::optional<nu::Vec3> GameApp::snareRing(size_t index, bool drawn) const {
    const Enemy& enemy = enemies_[index];
    const auto hand = enemyAnim_.throwingHand(index, drawn);
    if (!hand || enemy.warden.snareTime < 0.0f) {
        return std::nullopt;
    }
    return whirlAt(*hand, enemy.yaw, enemy.warden.mirrored, std::min(enemy.warden.snareTime, kSnareLoose)).ring();
}

std::vector<nu::Mat4> GameApp::boundLinks(bool drawn) const {
    std::vector<nu::Mat4> links;
    const float time = player_.bonds.time - (drawn ? renderBack_ : 0.0f);
    const float on = std::clamp(time / kBoundWrapped, 0.0f, 1.0f);
    for (const std::vector<SkinPoint>& strand : bondStrands_) {
        const int count = static_cast<int>(strand.size());
        if (count < 3) {
            continue;
        }
        const float head = on * static_cast<float>(count - 1); // so far it lies on him
        const auto at = [&](float k) {
            const int i = std::clamp(static_cast<int>(k), 0, count - 2);
            const auto a = playerAnim_.onSkin(strand[static_cast<size_t>(i)], drawn);
            const auto b = playerAnim_.onSkin(strand[static_cast<size_t>(i) + 1], drawn);
            const float t = std::clamp(k - static_cast<float>(i), 0.0f, 1.0f);
            return PlayerAnimator::Placed{glm::mix(a.position, b.position, t), glm::normalize(glm::mix(a.normal, b.normal, t))};
        };
        const auto roll = [](int k) { return (k % 2 == 0 ? 0.25f : -0.25f) * kPi; };
        PlayerAnimator::Placed last = at(0.0f);
        int k = 0;
        for (; static_cast<float>(k + 1) <= head; ++k) {
            const PlayerAnimator::Placed next = at(static_cast<float>(k + 1));
            links.push_back(linkFrame(last.position, next.position, last.normal, roll(k)));
            last = next;
        }
        if (on < 1.0f) { // the rest swings round after it
            const PlayerAnimator::Placed here = at(head);
            const nu::Vec3 along = glm::normalize(at(head + 0.4f).position - at(std::max(0.0f, head - 0.4f)).position + here.normal * 0.02f);
            nu::Vec3 a = here.position;
            for (int j = 0; j < std::min(kLooseEnd, count - k); ++j) {
                const nu::Vec3 b = a + kSnareLink * glm::normalize(along + here.normal * (0.10f * static_cast<float>(j)));
                links.push_back(linkFrame(a, b, here.normal, roll(k + j)));
                a = b;
            }
        }
    }
    return links;
}

void GameApp::drawSnares(nu::RenderScene& scene) {
    const auto draw = [&](const nu::Mat4& at, const char* piece, float heat) {
        const nu::Vec4 glow = nu::Vec4{1.9f, 0.34f, 0.04f, 0.0f} * (heat * heat);
        envArt_.append(piece, at, scene.draws, {glow.r, glow.g, glow.b, heat > 0.0f ? 1.0f : 0.0f});
    };
    const auto drawShape = [&](const Shape& shape) {
        for (const nu::Mat4& link : shape.links) {
            draw(link, "snare_link", 0.0f);
        }
        for (const nu::Mat4& ball : shape.balls) {
            draw(ball, "snare_ball", 0.0f);
        }
        if (shape.ring) {
            draw(*shape.ring, "snare_ring", 0.0f);
        }
    };
    for (size_t i = 0; i < enemies_.size(); ++i) {
        const Enemy& e = enemies_[i];
        const float time = e.warden.snareTime - renderBack_;
        if (e.type != EnemyType::Warden || !e.alive || time < kSnareDraw - 0.16f || e.warden.snareTime >= kSnareLoose) {
            continue;
        }
        if (const auto hand = enemyAnim_.throwingHand(i, true)) {
            drawShape(whirlShape(whirlAt(*hand, e.yaw, e.warden.mirrored, time)));
        }
    }
    for (const Snare& s : snares_) {
        const float age = std::max(0.0f, s.age - renderBack_);
        const float late = 1.0f - glm::smoothstep(0.0f, 0.14f, age);
        if (!s.gone) {
            drawShape(flightShape(s.position - s.velocity * renderBack_ + s.offset * late, s.velocity, age, s.yaw, s.spin));
        }
    }
    if (player_.bonds.tight()) {
        const float time = player_.bonds.time;
        // They take up his heat, most where he throws himself against them.
        float heat = glm::smoothstep(0.35f, kBoundBurst, time);
        for (const float at : kBoundStrains) {
            heat = std::max(heat, 0.75f * std::exp(-24.0f * (time - at - 0.06f) * (time - at - 0.06f)));
        }
        for (const nu::Mat4& link : boundLinks(true)) {
            draw(link, "snare_link", heat);
        }
    }
    for (const ChainBit& bit : chainBits_) {
        const Shard& b = bit.body;
        const float sink = std::clamp((b.age - b.lifetime) / kShardSink, 0.0f, 1.0f);
        const float back = renderBack_ / nu::kFixedDt;
        nu::Vec3 at = glm::mix(b.position, bit.wasAt, back);
        at.y -= sink * sink * (0.1f + 2.0f * std::min({b.half.x, b.half.y, b.half.z}));
        draw(glm::translate(nu::Mat4{1.0f}, at) * glm::mat4_cast(glm::slerp(b.rotation, bit.wasTurned, back)), bit.ball ? "snare_ball" : "snare_link",
             bit.heat * std::max(0.0f, 1.0f - b.age / 1.6f));
    }
}

} // namespace nine
