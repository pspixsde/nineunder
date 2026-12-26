// How vestiges look in the world: the stones and their bowls, and what the ones he uses do. Nothing here changes the game.
#include "game_app.hpp"

#include "arena_fx.hpp"
#include "game_constants.hpp"
#include "procgen.hpp"
#include "props.hpp"
#include "ui/vestige_art.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

constexpr float kFall = 0.55f;    ///< As game_vestiges.cpp.
constexpr float kHover = 0.85f;   ///< A stone over the ground.
constexpr float kSeen = 60.0f;
constexpr float kBowl = 0.55f;    ///< Radius of the ink in a bowl.
constexpr float kTau = 6.2831853f;
constexpr size_t kMostLights = 4;

[[nodiscard]] nu::Vec3 rankGlow(int rank) {
    const ImVec4 c = ImGui::ColorConvertU32ToFloat4(ui::rankColor(rank));
    return nu::Vec3{c.x * c.x, c.y * c.y, c.z * c.z}; // near enough to linear
}

/// The strokes of its rune, standing in the air and turned to the camera.
void appendRune(const SpriteView& view, const VestigeInfo& info, const nu::Vec3& at, const nu::Vec3& right, float size, const nu::Vec3& color,
                std::vector<nu::DrawItem>& out) {
    const nu::Vec3 up{0.0f, 1.0f, 0.0f};
    for (const std::vector<nu::Vec2>& stroke : info.rune) {
        for (size_t i = 1; i < stroke.size(); ++i) {
            const nu::Vec3 a = at + (right * stroke[i - 1].x + up * stroke[i - 1].y) * size;
            const nu::Vec3 b = at + (right * stroke[i].x + up * stroke[i].y) * size;
            appendStreak(view, (a + b) * 0.5f, (b - a) * 0.5f, 0.05f, color, out);
        }
    }
}

void appendRing(const SpriteView& view, const VestigeRing& ring, float back, std::vector<nu::DrawItem>& out) {
    const float t = std::clamp((ring.age - back) / ring.life, 0.0f, 1.0f);
    const float r = ring.radius * (1.0f - (1.0f - t) * (1.0f - t));
    const int count = std::clamp(static_cast<int>(ring.radius * 9.0f), 18, 72);
    const float half = 0.55f * kTau * r / static_cast<float>(count);
    for (int i = 0; i < count; ++i) {
        const float a = kTau * static_cast<float>(i) / static_cast<float>(count);
        const nu::Vec3 at = ring.at + nu::Vec3{std::cos(a) * r, 0.22f, std::sin(a) * r};
        appendStreak(view, at, nu::Vec3{-std::sin(a), 0.0f, std::cos(a)} * half, 0.16f, ring.color * (2.2f * (1.0f - t)), out);
    }
}

void appendLink(const SpriteView& view, const VestigeLink& link, std::vector<nu::DrawItem>& out) {
    const float t = std::clamp(link.age / 0.22f, 0.0f, 1.0f);
    const nu::Vec3 along = link.b - link.a;
    const int links = std::clamp(static_cast<int>(glm::length(along) / 0.28f), 3, 28);
    const nu::Vec3 dir = along / std::max(glm::length(along), 1.0e-3f);
    for (int i = 0; i < links; ++i) {
        const float u = (static_cast<float>(i) + 0.5f) / static_cast<float>(links);
        const float sag = -0.5f * std::sin(u * 3.14159265f) * (1.0f - t); // it is pulled taut
        appendStreak(view, link.a + along * u + nu::Vec3{0.0f, sag, 0.0f}, dir * 0.07f, i % 2 == 0 ? 0.11f : 0.06f,
                     nu::Vec3{5.0f, 1.1f, 0.35f} * (1.0f - t), out);
    }
}

} // namespace

void GameApp::drawVestiges(nu::RenderScene& scene, const SpriteView& sprites) {
    const VestigePlay& v = vestigePlay_;
    const nu::Vec3 eye = camera().position();
    const nu::Vec3 right = glm::normalize(glm::cross(camera().forward(), nu::Vec3{0.0f, 1.0f, 0.0f}));

    // The stones.
    std::vector<nu::PointLight> lights;
    for (const VestigeDrop& d : v.drops) {
        const float away = glm::length(d.ground - eye);
        if (away > kSeen) {
            continue;
        }
        if (d.bowl) {
            const nu::Mat4 at = procgen::trs(d.ground, d.seed, nu::Vec3{1.0f});
            for (nu::DrawItem curb : poolCurb(kBowl)) {
                curb.transform = at;
                scene.draws.push_back(curb);
            }
            nu::DrawItem ink;
            ink.mesh = &cylinderMesh_;
            ink.transform = glm::translate(nu::Mat4{1.0f}, d.ground + nu::Vec3{0.0f, 0.08f, 0.0f}) * glm::scale(nu::Mat4{1.0f}, nu::Vec3{2.0f * kBowl + 0.1f, 0.1f, 2.0f * kBowl + 0.1f});
            ink.material.baseColor = {0.006f, 0.007f, 0.009f, 1.0f};
            ink.material.roughness = 0.12f;
            ink.material.mapFlags = nu::kMapWater;
            ink.castShadow = false;
            scene.draws.push_back(ink);
        }
        const auto kind = vestigeFromId(d.stone.id);
        if (d.taken || !kind) {
            continue;
        }
        const float down = std::clamp((d.age - renderBack_) / kFall, 0.0f, 1.0f);
        const nu::Vec3 rest = d.ground + nu::Vec3{0.0f, kHover + 0.05f * std::sin(scene.time * 1.7f + d.seed), 0.0f};
        const nu::Vec3 at = glm::mix(d.from, rest, down) + nu::Vec3{0.0f, 3.2f * down * (1.0f - down), 0.0f};
        const nu::Vec3 color = rankGlow(d.stone.rank);
        const float beat = 0.8f + 0.2f * std::sin(scene.time * 2.3f + d.seed);

        nu::DrawItem rock;
        rock.mesh = &basaltMesh_;
        rock.transform = procgen::trs(at, scene.time * 0.5f + d.seed, {0.52f, 0.66f, 0.38f}) * glm::rotate(nu::Mat4{1.0f}, 0.35f, nu::Vec3{1.0f, 0.0f, 0.4f});
        rock.material.baseColor = {0.035f, 0.033f, 0.036f, 1.0f};
        rock.material.roughness = 0.45f;
        rock.material.emissive = {color * (0.05f * beat), 1.0f};
        scene.draws.push_back(rock);

        const float strength = d.stone.rank >= 3 ? 1.35f : d.stone.rank == 2 ? 1.1f : 0.8f;
        const nu::Vec3 front = at + glm::normalize(eye - at) * 0.42f;
        appendRune(sprites, vestigeBook_[*kind], front, right, 0.23f, color * (1.9f * strength * beat), scene.draws);
        appendGlow(sprites, at, 1.5f, color * (0.07f * strength * beat), scene.draws);
        if (!d.bowl) { // the ink in a bowl stays black
            appendPool(sprites, d.ground + nu::Vec3{0.0f, 0.2f, 0.0f}, 2.4f, color * (0.22f * strength * beat), scene.draws);
        }
        for (int i = 0; i < 3 + 2 * d.stone.rank; ++i) { // what is left of somebody, still going round
            const float a = scene.time * (0.7f + 0.13f * static_cast<float>(i)) + 2.4f * static_cast<float>(i) + d.seed;
            const float r = 0.42f + 0.10f * std::sin(a * 1.7f);
            appendSpark(sprites, at + nu::Vec3{std::cos(a) * r, 0.32f * std::sin(a * 0.9f + static_cast<float>(i)), std::sin(a) * r},
                        nu::Vec3{-std::sin(a), 0.0f, std::cos(a)} * 0.03f, 0.022f, color * (5.0f * strength), scene.draws);
        }
        if (d.stone.rank >= 3) { // seen from far off
            appendStreak(sprites, d.ground + nu::Vec3{0.0f, 3.2f, 0.0f}, {0.0f, 2.8f, 0.0f}, 0.30f, color * (0.30f * beat), scene.draws);
        }
        lights.push_back({at, 5.0f, color, 0.9f * strength * beat});
    }
    std::sort(lights.begin(), lights.end(), [&](const nu::PointLight& a, const nu::PointLight& b) {
        return glm::length(a.position - eye) < glm::length(b.position - eye);
    });
    lights.resize(std::min(lights.size(), kMostLights));
    scene.pointLights.insert(scene.pointLights.end(), lights.begin(), lights.end());

    if (v.halt > 0.0f) { // the colour goes out of the world while it stands still
        const float k = std::min({1.0f, v.halt / 0.25f, (v.haltTotal - v.halt) / 0.12f + 0.2f});
        scene.post.saturation *= glm::mix(1.0f, 0.42f, k);
        scene.post.gain = scene.post.gain * glm::mix(nu::Vec3{1.0f}, nu::Vec3{0.86f, 0.96f, 1.14f}, k);
        scene.post.vignette += 0.25f * k;
    }

    if (v.whirl) {
        const InkWhirl& w = *v.whirl;
        const UndertowTuning& t = tuning_.vestiges.undertow;
        const float age = std::max(0.0f, w.age - renderBack_);
        const float radius = t.radius(w.rank);
        const float open = glm::smoothstep(0.0f, 0.25f, age) * (1.0f - 0.75f * glm::smoothstep(t.seconds - 0.25f, t.seconds, age));
        nu::DrawItem ink;
        ink.mesh = &cylinderMesh_;
        ink.transform = procgen::trs(w.at + nu::Vec3{0.0f, 0.10f, 0.0f}, 0.0f, {2.0f * t.burst * open, 0.06f, 2.0f * t.burst * open});
        ink.material.baseColor = {0.006f, 0.007f, 0.010f, 1.0f};
        ink.material.roughness = 0.08f;
        ink.material.metallic = 0.6f;
        ink.material.mapFlags = nu::kMapWater;
        ink.castShadow = false;
        scene.draws.push_back(ink);
        for (int i = 0; i < 130; ++i) { // drawn in along a spiral, faster the closer it gets
            const float seed = 0.6180340f * static_cast<float>(i);
            const float phase = seed + age * 0.95f - std::floor(seed + age * 0.95f);
            const float r = radius * (1.0f - phase * phase) + 0.2f;
            const float a = kTau * static_cast<float>(i % 5) / 5.0f + 4.2f * phase + 0.35f * std::sin(7.0f * seed) + 2.2f * age; // five arms
            const nu::Vec3 at = w.at + nu::Vec3{std::cos(a) * r, 0.16f + 0.35f * std::sin(phase * 3.14159265f), std::sin(a) * r};
            const nu::Vec3 along = glm::normalize(nu::Vec3{-std::sin(a), 0.0f, std::cos(a)} - nu::Vec3{std::cos(a), 0.0f, std::sin(a)} * 0.6f);
            const float shown = std::min(1.0f, 5.0f * phase) * open;
            if (i % 3 == 0) {
                nu::DrawItem drop;
                drop.mesh = &basaltMesh_;
                drop.transform = procgen::trs(at, -a, nu::Vec3{0.13f, 0.09f, 0.34f} * shown);
                drop.material.baseColor = {0.010f, 0.009f, 0.014f, 1.0f};
                drop.material.roughness = 0.08f;
                scene.draws.push_back(drop);
            } else {
                appendStreak(sprites, at, along * (0.25f + 0.4f * phase), 0.07f, nu::Vec3{0.42f, 0.64f, 1.0f} * shown, scene.draws);
            }
        }
        scene.pointLights.push_back({w.at + nu::Vec3{0.0f, 1.2f, 0.0f}, 9.0f, {0.4f, 0.6f, 1.0f}, 4.0f * open});
    }

    if (v.decoy) {
        const Decoy& d = *v.decoy;
        const float total = tuning_.vestiges.emptyHusk.seconds(d.rank);
        const float grown = glm::smoothstep(0.0f, 0.18f, total - d.left);
        const float end = 1.0f - glm::smoothstep(0.0f, 1.1f, d.left); // it is about to go
        const float shake = 0.09f * d.shaken * std::sin(scene.time * 55.0f) + 0.05f * end * std::sin(scene.time * 38.0f);
        MapObject husk;
        husk.kind = MapObjectKind::Husk;
        husk.position = d.feet;
        husk.yaw = glm::degrees(d.yaw);
        PropPose pose;
        pose.at = procgen::trs(d.feet, d.yaw, nu::Vec3{1.6f * grown}) * glm::rotate(nu::Mat4{1.0f}, shake, nu::Vec3{0.0f, 0.0f, 1.0f});
        pose.moving = true;
        appendPropDraws(husk, pose, sceneryModels(), scene.time, false, scene.draws, scene.pointLights);
        const nu::Vec3 chest = d.feet + nu::Vec3{0.0f, 0.75f, 0.0f};
        const nu::Vec3 ember = nu::Vec3{1.0f, 0.36f, 0.09f} * (0.25f + 1.3f * end);
        appendGlow(sprites, chest, 1.5f + 1.2f * end, ember * 0.35f, scene.draws);
        scene.pointLights.push_back({chest, 5.0f + 3.0f * end, {1.0f, 0.42f, 0.12f}, 2.0f + 7.0f * end});
    }

    for (const VestigeRing& ring : v.rings) {
        appendRing(sprites, ring, renderBack_, scene.draws);
    }
    for (const VestigeLink& link : v.links) {
        appendLink(sprites, link, scene.draws);
    }

    if (v.crust && screen_ != AppScreen::Death) { // the river's crust: plates that lie close round him
        const nu::Vec3 him = playerRenderPosition();
        for (int i = 0; i < 9; ++i) {
            const float a = scene.time * 0.55f + kTau * static_cast<float>(i) / 9.0f;
            const float high = -0.55f + 0.5f * static_cast<float>(i % 3);
            nu::DrawItem plate;
            plate.mesh = &basaltMesh_;
            plate.transform = procgen::trs(him + nu::Vec3{std::sin(a) * 0.72f, high, std::cos(a) * 0.72f}, a, {0.26f, 0.32f, 0.08f});
            plate.material.baseColor = {0.045f, 0.045f, 0.052f, 1.0f};
            plate.material.roughness = 0.35f;
            plate.material.emissive = {0.012f, 0.018f, 0.028f, 1.0f};
            scene.draws.push_back(plate);
        }
    }
}

} // namespace nine
