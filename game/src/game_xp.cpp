// XP on its way to him: what it comes out of and how it is drawn. How it moves: xp_trails.hpp. What it is worth: progression.hpp.
#include "game_app.hpp"

#include "arena_dressing.hpp"
#include "arena_fx.hpp"
#include "game_math.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

constexpr float kLying = 0.72f;     ///< Share of a death clip after which the body is down.
constexpr float kPropRests = 0.55f; ///< Seconds until broken pieces have stopped rolling.
constexpr float kPour = 0.75f;      ///< Seconds the largest prize takes to come out.
constexpr size_t kMostLights = 3;
constexpr nu::Vec3 kHot{6.5f, 2.1f, 0.30f};
constexpr nu::Vec3 kCooling{4.0f, 0.70f, 0.05f};
constexpr nu::Vec3 kLight{1.0f, 0.42f, 0.10f};

} // namespace

void GameApp::releaseXp(int xp, int enemy, const nu::Vec3& at, float reach) {
    XpSource s;
    s.enemy = enemy;
    s.at = at;
    s.reach = reach;
    s.look = xpLook(xp);
    s.left = s.look.bits;
    s.wait = enemy >= 0 ? 0.0f : kPropRests;
    s.every = kPour * std::min(1.0f, static_cast<float>(s.left) / 30.0f) / static_cast<float>(std::max(1, s.left));
    s.prize = ++xpPrizes_;
    xpSources_.push_back(s);
}

nu::Vec3 GameApp::xpPoint(const XpSource& s) {
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    if (s.enemy >= 0) {
        return enemyAnim_.bodyPoint(static_cast<size_t>(s.enemy), enemies_[static_cast<size_t>(s.enemy)].type, unit(rng_));
    }
    // One of the pieces, wherever it has rolled to.
    std::vector<nu::Vec3> pieces;
    for (const PropShard& p : shards_) {
        if (flatDistance(p.body.position, s.at) < s.reach && std::abs(p.body.position.y - s.at.y) < 2.0f) {
            pieces.push_back(p.body.position);
        }
    }
    if (!pieces.empty()) {
        return pieces[std::min(pieces.size() - 1, static_cast<size_t>(unit(rng_) * static_cast<float>(pieces.size())))];
    }
    const float turn = 6.2831853f * unit(rng_);
    return s.at + nu::Vec3{std::cos(turn), 0.0f, std::sin(turn)} * (0.3f * unit(rng_)) + nu::Vec3{0.0f, 0.12f, 0.0f};
}

void GameApp::updateXpTrails(float dt) {
    const nu::Vec3 feet = playerFeet();
    for (XpSource& s : xpSources_) {
        if (s.enemy >= 0) { // it has to lie there first, out of his hands
            const Enemy& e = enemies_[static_cast<size_t>(s.enemy)];
            if (e.deathTime >= 0.0f && e.deathTime < kLying * enemyAnim_.fallSeconds(e)) {
                continue;
            }
        }
        s.wait -= dt;
        while (s.left > 0 && s.wait <= 0.0f) {
            const nu::Vec3 from = xpPoint(s);
            xpTrails_.add(from, s.look, flatDistance(from, feet), s.prize);
            s.wait += s.every;
            --s.left;
        }
    }
    std::erase_if(xpSources_, [](const XpSource& s) { return s.left <= 0; });

    XpGoal goal;
    goal.feet = feet;
    goal.legs = playerAnim_.legJoints();
    const auto vents = playerAnim_.vents();
    goal.core = (vents[0] + vents[1]) * 0.5f - nu::Vec3{0.0f, 0.2f, 0.0f}; // between his shoulders
    xpTrails_.update(dt, goal, [this](const nu::Vec3& p) {
        float h = terrain_.surfaceHeight(p);
        if (const auto sheet = inkPoolAt(p)) { // over the ink, not along the bottom of it
            h = std::max(h, sheet->centre.y);
        }
        return arena_.island.landDistance({p.x, p.z}) > 0.0f ? h : std::max(h, inkLevel({p.x, p.z}, arena_.island));
    });
}

void GameApp::drawXpTrails(nu::RenderScene& scene, const SpriteView& sprites) {
    struct Prize {
        int id = 0;
        nu::Vec3 middle{0.0f};
        float heat = 0.0f;
    };
    std::vector<Prize> prizes;
    const float back = renderBack_ / nu::kFixedDt;
    for (const XpBit& b : xpTrails_.bits()) {
        const float shown = b.shown();
        const nu::Vec3 at = glm::mix(b.position, b.last, back);
        const float beat = 0.85f + 0.15f * std::sin(scene.time * 23.0f + 50.0f * b.seed);
        const float heat = b.heat * shown * beat;

        // The trail it leaves: hot behind it, dull red where it has been.
        nu::Vec3 from = at;
        for (int i = 0; i < b.tailCount; ++i) {
            const nu::Vec3 to = b.tail[static_cast<size_t>(i)];
            const float t = static_cast<float>(i) / static_cast<float>(XpBit::kTail);
            const nu::Vec3 along = to - from;
            if (glm::length(along) > 0.004f) {
                const float cool = (1.0f - t) * (1.0f - t);
                appendSpark(sprites, (from + to) * 0.5f, along, b.size * (1.1f - 0.7f * t), glm::mix(kCooling, kHot * 0.7f, cool) * (0.6f * cool * heat), scene.draws);
            }
            from = to;
        }
        appendSpark(sprites, at, at - b.last, b.size * 1.5f, kHot * heat, scene.draws);
        appendGlow(sprites, at, b.size * 9.0f, kCooling * (0.10f * heat), scene.draws);
        if (b.way != XpBit::Way::Climb) { // what it lights up under itself
            appendPool(sprites, at + nu::Vec3{0.0f, 0.03f, 0.0f}, 0.30f + 7.0f * b.size, kCooling * (0.055f * heat), scene.draws);
        }

        auto prize = std::find_if(prizes.begin(), prizes.end(), [&](const Prize& p) { return p.id == b.prize; });
        if (prize == prizes.end()) {
            prize = prizes.insert(prizes.end(), {b.prize});
        }
        prize->middle += at * heat;
        prize->heat += heat;
    }
    // One light goes with each prize worth one.
    std::sort(prizes.begin(), prizes.end(), [](const Prize& a, const Prize& b) { return a.heat > b.heat; });
    for (size_t i = 0; i < std::min(prizes.size(), kMostLights); ++i) {
        const Prize& p = prizes[i];
        if (p.heat > 0.4f) {
            scene.pointLights.push_back({p.middle / p.heat + nu::Vec3{0.0f, 0.35f, 0.0f}, 2.2f + 0.05f * p.heat, kLight, std::min(5.0f, 0.22f * p.heat)});
        }
    }
    if (const float warmth = xpTrails_.warmth(); warmth > 0.0f) {
        scene.pointLights.push_back({playerRenderPosition() + nu::Vec3{0.0f, 0.4f, 0.0f}, 3.4f, kLight, 3.0f * warmth});
    }
}

} // namespace nine
