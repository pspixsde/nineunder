#include "arena_fx.hpp"

#include "arena_dressing.hpp"
#include "arena_greybox.hpp"
#include "procgen.hpp"

#include <algorithm>
#include <cmath>

namespace nine {

using procgen::hash01;
using procgen::range;

namespace {

constexpr float kTau = 6.2831853f;

void additive(nu::DrawItem& d, float mapFlags, const nu::Vec4& emissive, float alpha) {
    d.material.baseColor = {0.0f, 0.0f, 0.0f, alpha};
    d.material.emissive = emissive;
    d.material.mapFlags = mapFlags;
    d.blend = nu::BlendMode::Additive;
}

} // namespace

SpriteView::SpriteView(const nu::Camera& camera, const nu::GpuMesh* quad)
    : quad_(quad), eye_(camera.position()) {
    // From the view itself: the eye is lifted off its orbit, so the picture's middle is not quite forward().
    const nu::Mat4 toWorld = glm::transpose(camera.view());
    right_ = nu::Vec3{toWorld[0]};
    up_ = nu::Vec3{toWorld[1]};
    forward_ = -nu::Vec3{toWorld[2]};
}

nu::DrawItem SpriteView::quad(const nu::Vec3& at, const nu::Vec3& x, const nu::Vec3& y) const {
    nu::DrawItem d;
    d.mesh = quad_;
    const nu::Vec3 n = glm::cross(x, y);
    d.transform = nu::Mat4{nu::Vec4{x, 0.0f}, nu::Vec4{y, 0.0f}, nu::Vec4{n / std::max(glm::length(n), 1.0e-6f), 0.0f}, nu::Vec4{at, 1.0f}};
    d.castShadow = false;
    return d;
}

nu::DrawItem SpriteView::facing(const nu::Vec3& at, float width, float height) const {
    return quad(at, right_ * width, up_ * height);
}

nu::DrawItem SpriteView::along(const nu::Vec3& at, const nu::Vec3& axis, float width, float height) const {
    const nu::Vec3 y = glm::normalize(axis);
    const nu::Vec3 side = glm::cross(y, eye_ - at);
    const float len = glm::length(side);
    const nu::Vec3 x = len > 1.0e-4f ? side / len : right_;
    return quad(at, x * width, y * height);
}

nu::Vec3 SpriteView::flameAxis(const nu::Vec3& at, const nu::Vec3& axis, float& side) const {
    // Streaming straight at the lens a card would be squashed to a blob; a real flame has depth and still stands up.
    const nu::Vec3 to = glm::normalize(eye_ - at);
    const nu::Vec3 across = axis - to * glm::dot(axis, to);
    side = std::clamp(glm::length(across), 0.0f, 1.0f);
    const nu::Vec3 up = nu::Vec3{0.0f, 1.0f, 0.0f} - to * to.y;
    return glm::normalize(across + up * (1.0f - glm::smoothstep(0.25f, 0.95f, side)));
}

float SpriteView::aimClearance(const nu::Vec3& base, const nu::Vec3& tip) const {
    constexpr float kCovered = 0.03f; // tangent of the angle off the view axis (the screen is about 1.1 high)
    constexpr float kClear = 0.11f;
    float nearest = kClear;
    for (int i = 0; i <= 4; ++i) {
        const nu::Vec3 to = glm::mix(base, tip, static_cast<float>(i) * 0.25f) - eye_;
        const float depth = glm::dot(to, forward_);
        if (depth > 0.05f) {
            nearest = std::min(nearest, glm::length(to - forward_ * depth) / depth);
        }
    }
    return glm::smoothstep(kCovered, kClear, nearest);
}

void appendGlow(const SpriteView& view, const nu::Vec3& at, float size, const nu::Vec3& color, std::vector<nu::DrawItem>& out) {
    nu::DrawItem d = view.facing(at, size, size);
    additive(d, nu::kMapSoftSprite, {color, 1.0f}, 1.0f);
    out.push_back(d);
}

void appendStreak(const SpriteView& view, const nu::Vec3& at, const nu::Vec3& travel, float size, const nu::Vec3& color,
                  std::vector<nu::DrawItem>& out) {
    const float len = glm::length(travel);
    nu::DrawItem d = len > 1.0e-4f ? view.along(at, travel, size, size + len * 2.0f) : view.facing(at, size, size);
    additive(d, nu::kMapSoftSprite, {color, 1.0f}, 1.0f);
    out.push_back(d);
}

void appendPool(const SpriteView& view, const nu::Vec3& at, float size, const nu::Vec3& color, std::vector<nu::DrawItem>& out) {
    nu::DrawItem d = view.facing(at, size, size);
    d.transform[0] = {size, 0.0f, 0.0f, 0.0f};
    d.transform[1] = {0.0f, 0.0f, -size, 0.0f};
    d.transform[2] = {0.0f, 1.0f, 0.0f, 0.0f};
    additive(d, nu::kMapSoftSprite, {color, 1.0f}, 1.0f);
    out.push_back(d);
}

void appendLavaPool(const SpriteView& view, const nu::Vec3& at, const nu::Vec3& x, const nu::Vec3& y, float heat,
                    float alpha, std::vector<nu::DrawItem>& out) {
    nu::DrawItem d = view.facing(at, 1.0f, 1.0f);
    d.transform[0] = nu::Vec4{x * 2.0f, 0.0f};
    d.transform[1] = nu::Vec4{y * 2.0f, 0.0f};
    d.transform[2] = nu::Vec4{glm::normalize(glm::cross(x, y)), 0.0f};
    d.material.baseColor.a = alpha;
    d.material.emissive = {0.0f, 0.0f, 0.0f, heat};
    d.material.mapFlags = nu::kMapLavaPool;
    d.material.roughness = 1.0f;
    d.blend = nu::BlendMode::Alpha;
    out.push_back(d);
}

void appendFire(const SpriteView& view, const nu::Vec3& at, const nu::Vec3& axis, float width, float height,
                float brightness, float alpha, float age, float seed, std::vector<nu::DrawItem>& out, bool clearAim) {
    float side = 1.0f;
    const nu::Vec3 seen = view.flameAxis(at, axis, side);
    const float tall = height * glm::mix(0.6f, 1.0f, side);
    const float clear = clearAim ? view.aimClearance(at - seen * (tall * 0.5f), at + seen * (tall * 0.5f)) : 1.0f;
    if (clear < 0.02f) {
        return;
    }
    alpha *= clear;
    nu::DrawItem d = view.along(at, seen, width, tall);
    d.material.baseColor = {0.0f, 0.0f, 0.0f, alpha * glm::mix(0.6f, 1.0f, side)}; // end-on they all stack up
    d.material.emissive = {brightness, brightness, brightness, seed};
    d.material.metallic = age;
    d.material.mapFlags = nu::kMapFire;
    d.blend = nu::BlendMode::Alpha; // it hides a little of what is behind it: added to a pale sky it would wash out
    out.push_back(d);
}

void appendLick(const SpriteView& view, const nu::Vec3& root, const nu::Vec3& axis, float height, float width,
                float brightness, float alpha, float life, float seed, std::vector<nu::DrawItem>& out) {
    constexpr float kBelow = 0.10f; // of the height: the quad starts under the root, the flame at it
    float side = 1.0f;
    const nu::Vec3 seen = view.flameAxis(root, axis, side);
    const float tall = height * glm::mix(0.6f, 1.0f, side);
    alpha *= view.aimClearance(root, root + seen * tall);
    if (alpha < 0.02f) {
        return;
    }
    const float quad = tall * (1.0f + kBelow);
    // A little toward the eye: on the screen it stays on its root, but the rock beside it does not cut into it.
    const nu::Vec3 near_ = glm::normalize(view.eye() - root) * 0.07f;
    nu::DrawItem d = view.along(root + near_ + seen * (0.5f * quad - kBelow * tall), seen, tall * width * 2.0f, quad);
    // Whichever way it is blown, its tip turns up again.
    const nu::Vec3 x = glm::normalize(nu::Vec3{d.transform[0]});
    d.material.baseColor = {0.0f, 0.0f, 0.0f, alpha};
    d.material.emissive = {brightness, brightness, brightness, seed};
    d.material.metallic = life;
    d.material.rim = {std::clamp(x.y * 0.8f, -0.7f, 0.7f), tall, kBelow, 0.0f};
    d.material.mapFlags = nu::kMapLick;
    d.blend = nu::BlendMode::Alpha;
    out.push_back(d);
}

void appendSpark(const SpriteView& view, const nu::Vec3& at, const nu::Vec3& travel, float size, const nu::Vec3& color,
                 std::vector<nu::DrawItem>& out) {
    constexpr float kSoftEdge = 1.7f;   // the sprite's bright core is about this much smaller than its quad
    constexpr float kThinnest = 0.0030f; // quad width per metre of distance: a little over two pixels at 900 lines
    const float wanted = size * kSoftEdge;
    const float width = std::max(wanted, kThinnest * glm::length(view.eye() - at));
    const float length = glm::length(travel);
    nu::DrawItem d = length > 1.0e-4f ? view.along(at, travel, width, width + length) : view.facing(at, width, width);
    additive(d, nu::kMapSoftSprite, {color * (wanted / width), 1.0f}, 1.0f);
    out.push_back(d);
}

void appendTongue(const SpriteView& view, const nu::Vec3& at, const nu::Vec3& axis, float width, float height,
                  const nu::Vec3& color, float seed, std::vector<nu::DrawItem>& out) {
    nu::DrawItem d = view.along(at, axis, width, height);
    additive(d, nu::kMapFlame, {color, seed}, 1.0f);
    out.push_back(d);
}

void appendSky(const EnvArt& art, const nu::Vec3& eye, std::vector<nu::DrawItem>& out) {
    nu::DrawItem d;
    d.mesh = art.dome();
    d.transform = glm::scale(glm::translate(nu::Mat4{1.0f}, eye), nu::Vec3{240.0f});
    d.material.mapFlags = nu::kMapSky;
    d.castShadow = false;
    out.push_back(d);
}

void appendMist(const SpriteView& view, const ArenaGreybox& arena, const nu::Vec3& eye, float time, std::vector<nu::DrawItem>& out) {
    const nu::Vec3 up{0.0f, 1.0f, 0.0f};
    const auto card = [&](nu::Vec3 at, float width, float height, float alpha, int seed) {
        // Slow drift; the noise in the shader does the rest.
        at.x += std::sin(time * 0.05f + static_cast<float>(seed) * 1.7f) * 2.2f;
        nu::DrawItem d = view.along(at, up, width, height);
        d.material.baseColor = {1.35f, 1.35f, 1.35f, alpha};
        d.material.emissive = {0.0f, 0.0f, 0.0f, static_cast<float>(seed) * 3.7f};
        d.material.mapFlags = nu::kMapMist;
        d.blend = nu::BlendMode::Alpha;
        out.push_back(d);
    };
    // Banks beside the way and low over the open ground, in a grid of their own; only those near the eye.
    constexpr float kEvery = 13.0f;
    constexpr int kAround = 6;
    const int cx = static_cast<int>(std::floor(eye.x / kEvery));
    const int cz = static_cast<int>(std::floor(eye.z / kEvery));
    for (int j = -kAround; j <= kAround; ++j) {
        for (int i = -kAround; i <= kAround; ++i) {
            const int k = 1000 + (cz + j) * 97 + cx + i;
            const nu::Vec2 p{(static_cast<float>(cx + i) + hash01(k, 501)) * kEvery, (static_cast<float>(cz + j) + hash01(k, 506)) * kEvery};
            const float fade = std::clamp((kEvery * static_cast<float>(kAround) - glm::length(p - nu::Vec2{eye.x, eye.z})) / 18.0f, 0.0f, 1.0f);
            const float in = arena.island.landDistance(p);
            if (fade <= 0.0f || in < -16.0f || p.y < arena.island.wallZ + 4.0f) {
                continue;
            }
            const float ground = arena.island.height(p);
            if (in < 1.0f) { // over the ink it lies on the ink
                const bool low = arena.island.side(p) < 0.0f;
                card({p.x, (low ? 0.0f : ground) + range(k, 503, 0.5f, 1.5f), p.y}, range(k, 504, 15.0f, 24.0f), range(k, 505, 3.0f, 5.6f), 0.55f * fade, k);
            } else if (in > 4.0f && hash01(k, 507) < 0.4f) {
                card({p.x, ground + 0.35f, p.y}, range(k, 522, 8.0f, 13.0f), 1.5f, 0.32f * fade, k);
            }
        }
    }
    for (int k = 0; k < 8; ++k) { // at the foot of the wall
        card({-35.0f + 10.0f * static_cast<float>(k), 0.9f, arena.island.wallZ + range(k, 511, 1.6f, 5.0f)}, range(k, 512, 9.0f, 14.0f),
             range(k, 513, 1.8f, 2.8f), 0.4f, k + 40);
    }
    for (int k = 0; k < 3; ++k) { // creeping out of the Wardens' den
        const nu::Vec3 across = glm::cross(nu::Vec3{0.0f, 1.0f, 0.0f}, arena.den.facing);
        card(arena.den.mouth + arena.den.facing * range(k, 531, 0.8f, 3.5f) + across * (-3.0f + 3.0f * static_cast<float>(k)) + nu::Vec3{0.0f, 0.3f, 0.0f},
             range(k, 532, 6.0f, 9.0f), 1.5f, 0.38f, k + 100);
    }
    for (int k = 0; k < 15; ++k) { // over the ink on both sides of the causeway
        const float along = (static_cast<float>(k) + 0.5f) / 15.0f;
        card({(k % 2 == 0 ? -1.0f : 1.0f) * range(k, 514, 6.5f, 12.0f), range(k, 515, 0.2f, 0.9f), glm::mix(arena.island.wallZ - 4.0f, arena.island.fallZ + 3.0f, along)},
             range(k, 516, 9.0f, 14.0f), range(k, 517, 2.2f, 3.6f), 0.5f, k + 80);
    }
}

void appendFallSpray(const SpriteView& view, const ArenaGreybox& arena, float time, std::vector<nu::DrawItem>& out) {
    const float ink = kInkWaterLevel * kArenaScaleV2;
    const nu::Vec3 foot{0.0f, ink, arena.island.fallZ + 0.9f};
    const auto bow = [](float x) { return 0.027f * x * x; }; // the curtain's sides stand forward
    for (int k = 0; k < 12; ++k) { // black vapour rolling out from its foot
        const float phase = std::fmod(time * range(k, 571, 0.16f, 0.26f) + hash01(k, 572), 1.0f);
        const float x = -6.6f + 13.2f * (static_cast<float>(k) + 0.5f) / 12.0f + range(k, 573, -0.5f, 0.5f);
        nu::DrawItem d = view.along(foot + nu::Vec3{x, 0.35f + 1.5f * phase, bow(x) + 0.2f + 1.5f * phase}, {0.0f, 1.0f, 0.0f}, 3.4f + 2.4f * phase, 1.7f + 1.9f * phase);
        d.material.baseColor = {0.20f, 0.17f, 0.25f, 0.62f * std::sin(phase * 3.14159f)};
        d.material.emissive = {0.0f, 0.0f, 0.0f, static_cast<float>(k) * 2.9f + 11.0f};
        d.material.mapFlags = nu::kMapMist;
        d.blend = nu::BlendMode::Alpha;
        out.push_back(d);
    }
    for (int k = 0; k < 44; ++k) { // drops thrown up and out: black ink, some catching the light
        const float life = range(k, 581, 0.55f, 0.95f);
        const float turn = time / life + hash01(k, 582) * 7.0f;
        const int id = k + 97 * (static_cast<int>(turn) % 64); // somewhere else each time
        const float t = (turn - std::floor(turn)) * life;
        const float up = range(id, 583, 2.2f, 4.4f);
        const float x = range(id, 584, -6.4f, 6.4f);
        const nu::Vec3 v{range(id, 585, -0.8f, 0.8f), up - 9.0f * t, range(id, 586, 0.5f, 2.2f)};
        const nu::Vec3 p = foot + nu::Vec3{x + v.x * t, up * t - 4.5f * t * t, bow(x) + v.z * t};
        if (p.y < ink) {
            continue;
        }
        const float size = range(id, 587, 0.07f, 0.17f);
        nu::DrawItem d = view.along(p, v, size, size + 0.05f * glm::length(v));
        const bool lit = k % 9 == 0;
        d.material.baseColor = lit ? nu::Vec4{0.34f, 0.38f, 0.43f, 0.75f} : nu::Vec4{0.01f, 0.011f, 0.015f, 0.95f};
        d.material.mapFlags = nu::kMapSoftSprite;
        d.material.roughness = 1.0f;
        d.blend = nu::BlendMode::Alpha;
        out.push_back(d);
    }
}

void appendGateDust(const SpriteView& view, const ArenaGreybox& arena, float time, float strength, std::vector<nu::DrawItem>& out) {
    const nu::Vec3 slot{0.0f, 0.0f, arena.gateCenter.z};
    for (int k = 0; k < 14; ++k) { // rolling out of the slot, toward him and away
        const float phase = std::fmod(time * range(k, 591, 0.45f, 0.75f) + hash01(k, 592), 1.0f);
        const float side = k % 3 == 0 ? -1.0f : 1.0f;
        const float x = -2.7f + 5.4f * (static_cast<float>(k) + 0.5f) / 14.0f;
        nu::DrawItem d = view.along(slot + nu::Vec3{x, 0.15f + 0.55f * phase, side * (0.25f + 1.3f * phase)}, {0.0f, 1.0f, 0.0f}, 1.3f + 1.8f * phase, 0.7f + 1.0f * phase);
        d.material.baseColor = {1.9f, 1.7f, 1.4f, 1.0f * strength * std::sin(phase * 3.14159f)};
        d.material.emissive = {0.0f, 0.0f, 0.0f, static_cast<float>(k) * 4.3f + 5.0f};
        d.material.mapFlags = nu::kMapMist;
        d.blend = nu::BlendMode::Alpha;
        out.push_back(d);
    }
    for (int k = 0; k < 30; ++k) { // grit shaken from the arch
        const float phase = std::fmod(time * range(k, 595, 0.8f, 1.2f) + hash01(k, 596), 1.0f);
        const float a = range(k, 597, 0.05f, 3.09f);
        const nu::Vec3 p = slot + nu::Vec3{std::cos(a) * 2.8f, 3.8f + std::sin(a) * 2.8f - 6.0f * phase * phase, range(k, 598, -0.4f, 0.45f)};
        if (p.y < 0.02f) {
            continue;
        }
        nu::DrawItem d = view.facing(p, 0.05f, 0.09f);
        d.material.baseColor = {0.20f, 0.18f, 0.15f, 0.9f * strength};
        d.material.mapFlags = nu::kMapSoftSprite;
        d.material.roughness = 1.0f;
        d.blend = nu::BlendMode::Alpha;
        out.push_back(d);
    }
}

void appendValeLight(const SpriteView& view, const ArenaGreybox& arena, const nu::Vec3& sunDir, float strength, float gateOpen,
                     std::vector<nu::DrawItem>& out, std::vector<nu::PointLight>& lights) {
    // The real sun is low; the shafts fall steeper, so they reach the floor by the wall.
    const nu::Vec3 dir = glm::normalize(nu::Vec3{sunDir.x * 0.4f, sunDir.y * 1.5f, sunDir.z});
    for (const nu::Vec3& w : arena.windows) {
        constexpr float kLength = 7.0f;
        nu::DrawItem d = view.along(w + dir * (kLength * 0.42f), dir, 1.9f, kLength * 1.25f);
        additive(d, nu::kMapSoftSprite, {nu::Vec3{0.080f, 0.085f, 0.070f} * strength, 1.0f}, 1.0f);
        out.push_back(d);
        appendGlow(view, w + nu::Vec3{0.0f, 0.0f, 0.6f}, 3.4f, nu::Vec3{0.085f, 0.095f, 0.080f} * strength, out);
    }
    if (gateOpen <= 0.0f || view.eye().z < arena.gateCenter.z) {
        return;
    }
    // The gap grows from the top down as the doors sink.
    const float open = gateOpen * gateOpen * (3.0f - 2.0f * gateOpen) * strength;
    const nu::Vec3 gate = arena.gateCenter;
    for (const float side : {-1.0f, 0.0f, 1.0f}) {
        constexpr float kLength = 13.0f;
        const nu::Vec3 from = gate + nu::Vec3{side * 1.7f, 2.2f - 0.4f * std::abs(side), 0.4f};
        nu::DrawItem d = view.along(from + dir * (kLength * 0.40f), dir, 4.6f, kLength * 1.2f);
        additive(d, nu::kMapSoftSprite, {nu::Vec3{0.050f, 0.053f, 0.046f} * open, 1.0f}, 1.0f);
        out.push_back(d);
    }
    lights.push_back({gate + nu::Vec3{0.0f, 0.6f, 2.0f}, 15.0f, {1.0f, 0.96f, 0.82f}, 9.0f * open});
}

void appendFlames(const SpriteView& view, const nu::Vec3& base, float scale, float flicker, int seed, std::vector<nu::DrawItem>& out) {
    const nu::Vec3 up{0.0f, 1.0f, 0.0f};
    for (int k = 0; k < 4; ++k) {
        const int id = (seed & 0xFFFF) * 7 + k;
        const float a = (static_cast<float>(k) + hash01(id, 531)) * 2.1f;
        const float r = k == 0 ? 0.0f : 0.24f * scale;
        const float h = (k == 0 ? 1.65f : range(id, 532, 0.8f, 1.2f)) * scale * (0.85f + 0.15f * flicker);
        const float w = (k == 0 ? 1.05f : 0.7f) * scale;
        nu::DrawItem d = view.along(base + nu::Vec3{std::cos(a) * r, h * 0.5f - 0.08f * scale, std::sin(a) * r}, up, w, h);
        additive(d, nu::kMapFlame, {nu::Vec3{2.6f * flicker}, range(id, 533, 0.0f, 90.0f)}, 1.0f);
        out.push_back(d);
    }
    appendGlow(view, base + nu::Vec3{0.0f, 0.5f * scale, 0.0f}, 4.2f * scale, nu::Vec3{0.20f, 0.075f, 0.018f} * flicker, out);
}

void appendInkRise(const SpriteView& view, const nu::Vec3& at, float t, float time, std::vector<nu::DrawItem>& out) {
    const float grow = t * t * (3.0f - 2.0f * t);
    for (int k = 0; k < 16; ++k) { // gouts of ink climbing and curling back
        const float phase = std::fmod(time * range(k, 541, 0.7f, 1.2f) + hash01(k, 542), 1.0f);
        const float a = static_cast<float>(k) * 2.4f + time * 1.6f;
        const float r = (0.25f + 0.55f * phase) * (0.4f + 0.6f * grow);
        const float y = (0.1f + 2.3f * phase) * grow;
        const float size = range(k, 543, 0.7f, 1.25f) * (0.45f + 0.75f * grow) * (1.0f - 0.45f * phase);
        nu::DrawItem d = view.facing(at + nu::Vec3{std::cos(a) * r, y, std::sin(a) * r}, size, size * 1.35f);
        d.material.baseColor = {0.004f, 0.004f, 0.007f, std::min(1.0f, 1.6f * grow) * (1.0f - phase * phase)};
        d.material.mapFlags = nu::kMapSoftSprite;
        d.material.roughness = 1.0f;
        d.blend = nu::BlendMode::Alpha;
        out.push_back(d);
    }
    for (int k = 0; k < 10; ++k) { // cold sparks caught in it
        const float phase = std::fmod(time * range(k, 551, 0.8f, 1.5f) + hash01(k, 552), 1.0f);
        const float a = static_cast<float>(k) * 1.9f - time * 2.2f;
        const float r = 0.65f * grow * (1.0f - 0.4f * phase);
        const float glow = grow * std::sin(phase * 3.14159f);
        appendGlow(view, at + nu::Vec3{std::cos(a) * r, 0.1f + 2.6f * phase * grow, std::sin(a) * r}, 0.16f, nu::Vec3{0.9f, 0.7f, 2.4f} * glow, out);
    }
    appendGlow(view, at + nu::Vec3{0.0f, 0.4f, 0.0f}, 3.0f, nu::Vec3{0.05f, 0.03f, 0.13f} * grow, out);
}

void appendExitMarker(const SpriteView& view, const EnvArt& art, const nu::Vec3& at, float time, float strength,
                      std::vector<nu::DrawItem>& out) {
    const float pulse = 0.8f + 0.2f * std::sin(time * 1.9f);
    const nu::Vec3 violet{0.55f, 0.30f, 1.0f};
    // Two rows of the gate's sigils, laid flat across the paving (the kit's strip stands 0.57 up,
    // on both faces of the leaf; the lower face ends up under the slabs).
    for (int k = 0; k < 2; ++k) {
        const nu::Mat4 m = glm::translate(nu::Mat4{1.0f}, nu::Vec3{at.x, 0.022f - 0.104f, at.z + 0.55f - 1.1f * static_cast<float>(k)}) *
                           glm::rotate(nu::Mat4{1.0f}, k == 0 ? 0.0f : 3.1415927f, nu::Vec3{0.0f, 1.0f, 0.0f}) *
                           glm::rotate(nu::Mat4{1.0f}, -1.5707963f, nu::Vec3{1.0f, 0.0f, 0.0f}) *
                           glm::scale(nu::Mat4{1.0f}, nu::Vec3{0.84f, 1.0f, 1.0f}) *
                           glm::translate(nu::Mat4{1.0f}, nu::Vec3{0.0f, -0.57f, 0.0f});
        art.append("gate_runes", m, out, nu::Vec4{violet * (2.6f * pulse * strength), 1.0f}, false);
    }
    for (int k = 0; k < 14; ++k) { // sparks lifting off them, drawn toward the fall
        const float phase = std::fmod(time * range(k, 561, 0.16f, 0.34f) + hash01(k, 562), 1.0f);
        const nu::Vec3 p = at + nu::Vec3{range(k, 563, -2.0f, 2.0f) + 0.15f * std::sin(time + static_cast<float>(k)),
                                         0.05f + 2.4f * phase, range(k, 564, -0.7f, 0.7f) - 1.6f * phase * phase};
        const float glow = std::sin(phase * 3.14159f) * strength;
        appendGlow(view, p, range(k, 565, 0.025f, 0.05f), violet * (2.4f * glow), out);
    }
    appendGlow(view, at + nu::Vec3{0.0f, 0.3f, 0.0f}, 3.6f, violet * (0.022f * pulse * strength), out);
}

} // namespace nine
