// The shapes of props without their looks: which kit pieces they are made of, their colliders and
// the blocks of a pool's rim. No GPU code, so the tests can check the map with it.
#include "props.hpp"

#include "procgen.hpp"

#include <algorithm>
#include <cmath>
#include <span>
#include <string>

namespace nine {
namespace {

// Column parts (see the scale contract in docs/LEVELS.md: architecture is monumental, so a
// full column stands about 7.5 m next to Scoriath's 2.3 m). The kit's columns are modelled to them
// (assets/source/env/kit.py).
constexpr float kPlinthHeight = 0.4f;
constexpr float kPlinthHalf = 0.75f;
constexpr float kShaftDiameter = 1.0f;
constexpr float kCapitalHeight = 0.55f;
constexpr float kPillarShaft = 6.4f;
constexpr float kBrokenShaft = 2.6f;
constexpr float kStubShaft = 1.0f;
constexpr float kSplitShaft = 4.2f;
constexpr float kArchShaft = 5.4f;
constexpr float kArchBrokenShaft = 2.0f;
constexpr float kArchHalfSpan = 2.4f;

} // namespace

nu::Vec2 Obstacle::pushOut(nu::Vec2 p, float bodyRadius) const {
    const nu::Vec2 d = p - center;
    if (round) {
        const float reach = half.x + bodyRadius;
        const float dist = glm::length(d);
        return dist >= reach ? p : center + (dist > 1.0e-4f ? d / dist : nu::Vec2{1.0f, 0.0f}) * reach;
    }
    const float c = std::cos(yaw);
    const float s = std::sin(yaw);
    nu::Vec2 l{d.x * c - d.y * s, d.x * s + d.y * c}; // as in bakeNavGrid
    const nu::Vec2 nearest = glm::clamp(l, -half, half);
    const nu::Vec2 off = l - nearest;
    if (const float dist = glm::length(off); dist >= bodyRadius) {
        return p;
    } else if (dist > 1.0e-4f) {
        l = nearest + off / dist * bodyRadius;
    } else { // its middle is inside: out over the nearest side
        const nu::Vec2 left = half - glm::abs(l);
        if (left.x < left.y) {
            l.x = std::copysign(half.x + bodyRadius, l.x);
        } else {
            l.y = std::copysign(half.y + bodyRadius, l.y);
        }
    }
    return center + nu::Vec2{l.x * c + l.y * s, -l.x * s + l.y * c};
}

Surface propSurface(MapObjectKind kind) {
    switch (kind) {
    case MapObjectKind::Cage:
    case MapObjectKind::Brazier:
    case MapObjectKind::Lantern:
        return Surface::Iron;
    case MapObjectKind::Coffin:
    case MapObjectKind::Cart:
    case MapObjectKind::Ferry:
        return Surface::Wood;
    case MapObjectKind::Urn:
        return Surface::Clay;
    case MapObjectKind::Husk:
    case MapObjectKind::Bones:
    case MapObjectKind::Ribs:
        return Surface::Bone;
    default:
        return Surface::Stone;
    }
}

std::vector<std::string> propPieces(const MapObject& obj, PropStage stage) {
    const std::string state = stage == PropStage::Hurt ? "_hurt" : stage == PropStage::Broken ? "_rest" : "";
    const auto variant = [&](const char* name, int variants) {
        return std::string(name) + "_" + std::to_string(std::clamp(obj.variant, 0, variants - 1));
    };
    switch (obj.kind) {
    case MapObjectKind::Ruin:
        return {variant("ruin", 2)};
    case MapObjectKind::Pillar:
        return {variant("pillar", 5)};
    case MapObjectKind::Arch:
        return {variant("arch", 2)};
    case MapObjectKind::Brazier:
        return {"brazier" + state};
    case MapObjectKind::Bones:
        return {variant("bones", 2) + state};
    case MapObjectKind::Cage:
        if (obj.variant == 0 || (hangs(obj) && stage != PropStage::Broken)) { // somebody was left in it
            return {variant("cage", 3) + state, "cage_bones"};
        }
        return {variant("cage", 3) + state};
    case MapObjectKind::Urn:
        return {variant("urn", 2) + state};
    case MapObjectKind::Husk:
        return {variant("husk", 2) + state};
    case MapObjectKind::Tally:
        return {"tally" + state};
    case MapObjectKind::Coffin:
        return {variant("coffin", 2) + state};
    case MapObjectKind::Anchor:
        return {"anchor" + state};
    case MapObjectKind::Rampart:
        return {variant("rampart", 3)};
    case MapObjectKind::Statue:
        return {variant("statue", 2)};
    case MapObjectKind::Ribs:
        return {variant("ribs", 3)};
    case MapObjectKind::Cart:
        return {"cart"};
    case MapObjectKind::Lantern:
        return {"lantern"};
    case MapObjectKind::Ferry:
        return {"ferry"};
    case MapObjectKind::Scales:
        return {"scales"};
    case MapObjectKind::Pylon:
        return {"pylon"};
    case MapObjectKind::Bridge: // the drawbridge moves: game_journey.cpp
        return obj.variant == 0 ? std::vector<std::string>{} : std::vector<std::string>{"bridge_1"};
    case MapObjectKind::Crevice:
        return {variant("crevice", 2)};
    default: // Imps, ink pools and terrain are not props
        return {};
    }
}

std::vector<CurbBlock> poolCurbBlocks(float radius) {
    const int key = static_cast<int>(std::lround(radius * 20.0f)); // 5 cm steps, as the meshes are cached
    const float middle = static_cast<float>(key) / 20.0f + 0.22f;
    const int count = std::max(10, static_cast<int>(middle * 6.2831853f / 0.9f));
    const float chord = 2.0f * middle * std::sin(3.14159265f / static_cast<float>(count));
    std::vector<CurbBlock> out;
    for (int b = 0; b < count; ++b) {
        const int id = key * 31 + b;
        if (procgen::hash01(id, 71) < 0.08f) {
            continue; // a block has gone
        }
        const float a = (static_cast<float>(b) + 0.5f) / static_cast<float>(count) * 6.2831853f;
        const float height = procgen::range(id, 72, 0.40f, 0.47f); // 0.22-0.3 of it above ground
        const nu::Mat4 at = procgen::trs({std::cos(a) * middle, height * 0.5f - 0.17f, std::sin(a) * middle},
                                         -a + procgen::range(id, 73, -0.05f, 0.05f), nu::Vec3{1.0f}) *
                            glm::rotate(nu::Mat4{1.0f}, procgen::range(id, 74, -0.05f, 0.05f), nu::Vec3{0.0f, 0.0f, 1.0f});
        out.push_back({at, {0.46f, height, chord * 1.02f}, id});
    }
    return out;
}

float poolCurbYaw(const MapObject& pool) {
    return procgen::hash01(procgen::seedFrom(pool.position), 70) * 6.2831853f;
}

void appendPropColliders(const MapObject& obj, std::vector<PropCollider>& out) {
    const float yaw = glm::radians(obj.yaw);
    const float s = std::max(0.1f, obj.scale);
    const nu::Vec3 ground = obj.position;
    const auto add = [&](const nu::Vec3& local, const nu::Vec3& half, float turn = 0.0f) {
        const nu::Vec3 rotated = procgen::yawQuat(yaw) * (local * s);
        out.push_back({ground + rotated, half * s, yaw + turn});
    };
    const auto round = [&](const nu::Vec3& local, float radius, float halfHeight) {
        add(local, {radius, halfHeight, radius});
        out.back().round = true;
    };
    // Plinth, the shaft at its own width, then the capital.
    const auto column = [&](float x, float shaft, bool capital) {
        const float base = kPlinthHeight + 0.16f;
        add({x, base * 0.5f, 0.0f}, {kPlinthHalf, base * 0.5f, kPlinthHalf});
        round({x, base + shaft * 0.5f, 0.0f}, kShaftDiameter * 0.5f, shaft * 0.5f);
        if (capital) {
            add({x, base + shaft + kCapitalHeight * 0.5f, 0.0f}, {0.7f, kCapitalHeight * 0.5f, 0.7f});
        }
    };
    switch (obj.kind) {
    case MapObjectKind::Ruin:
        if (obj.variant == 1) { // the wall steps down along x (`top` in kit.py)
            constexpr float kSteps[][3] = {{-1.4f, -0.55f, 2.3f}, {-0.55f, -0.1f, 1.75f}, {-0.1f, 0.85f, 1.32f}, {0.85f, 1.4f, 0.95f}};
            for (const auto& [x0, x1, top] : kSteps) {
                add({(x0 + x1) * 0.5f, top * 0.5f, 0.0f}, {(x1 - x0) * 0.5f, top * 0.5f, 0.35f});
            }
            add({1.7f, 0.2f, 0.6f}, {0.31f, 0.21f, 0.25f}, 0.6f); // the loose block
        } else {
            add({0.0f, 0.48f, 0.0f}, {1.0f, 0.48f, 1.0f});
            add({0.45f, 1.07f, -0.3f}, {0.5f, 0.12f, 0.43f}, 0.3f); // its cap slab, knocked askew
        }
        break;
    case MapObjectKind::Pillar:
        column(0.0f, obj.variant == 0 || obj.variant == 4 ? kPillarShaft : obj.variant == 1 ? kBrokenShaft : obj.variant == 3 ? kSplitShaft : kStubShaft,
               obj.variant == 0 || obj.variant == 4);
        if (obj.variant == 1) {
            // The rest of it, fallen: two drums, both lying along the prop's x.
            add({1.9f, 0.47f, 0.5f}, {0.8f, 0.47f, 0.47f});
            add({3.3f, 0.46f, 1.6f}, {0.6f, 0.46f, 0.46f});
        }
        break;
    case MapObjectKind::Arch: {
        const bool broken = obj.variant == 1;
        column(-kArchHalfSpan, kArchShaft, true);
        column(kArchHalfSpan, broken ? kArchBrokenShaft : kArchShaft, !broken);
        if (broken) { // the entablature lies where it fell
            add({0.8f, 0.5f, 1.8f}, {3.2f, 0.5f, 0.55f}, 0.3f);
        } else { // the entablature on top
            add({0.0f, 7.2f, 0.0f}, {3.3f, 0.7f, 0.6f});
        }
        break;
    }
    case MapObjectKind::Brazier:
        round({0.0f, 0.65f, 0.0f}, 0.55f, 0.65f);
        break;
    case MapObjectKind::Urn:
        if (obj.variant == 0) {
            round({0.0f, 0.48f, 0.0f}, 0.29f, 0.48f);
        } else {
            round({0.0f, 0.34f, 0.0f}, 0.31f, 0.34f);
        }
        break;
    case MapObjectKind::Husk:
        round({0.0f, 0.45f, 0.0f}, 0.40f, 0.45f);
        break;
    case MapObjectKind::Tally:
        add({0.0f, 0.62f, 0.0f}, {0.46f, 0.62f, 0.13f});
        break;
    case MapObjectKind::Cage:
        add({0.0f, 1.2f, 0.0f}, {0.85f, 1.2f, 0.85f});
        break;
    // The rest as modelled in kit_journey.py. Long shapes are several short ones: enemies steer round circles.
    case MapObjectKind::Rampart: {
        const float length = obj.variant == 0 ? 7.0f : obj.variant == 1 ? 4.6f : 4.2f;
        const int parts = obj.variant == 0 ? 6 : 4;
        const float w = length / static_cast<float>(parts);
        for (int k = 0; k < parts; ++k) {
            const float x = -length * 0.5f + (static_cast<float>(k) + 0.5f) * w;
            const float top = obj.variant == 0 ? 3.7f - 0.3f * std::abs(x + 1.2f) : obj.variant == 1 ? 2.5f - 0.385f * (x + 1.8f) : 2.9f - 0.45f * (x + 2.1f);
            add({x, top * 0.5f, 0.0f}, {w * 0.5f, top * 0.5f, 0.56f});
        }
        if (obj.variant == 2) {
            add({-1.7f, 2.0f, 0.0f}, {0.85f, 2.0f, 0.87f});
        }
        break;
    }
    case MapObjectKind::Coffin:
        if (obj.variant == 0) {
            add({0.0f, 0.3f, -0.55f}, {0.45f, 0.3f, 0.55f});
            add({0.0f, 0.3f, 0.55f}, {0.40f, 0.3f, 0.55f});
        } else {
            add({0.0f, 1.12f, 0.1f}, {0.45f, 1.12f, 0.38f});
        }
        break;
    case MapObjectKind::Cart:
        add({0.0f, 0.65f, -0.5f}, {1.15f, 0.65f, 0.8f});
        add({0.2f, 0.65f, 1.1f}, {1.35f, 0.65f, 0.8f}); // the wheel leans here
        add({0.0f, 0.3f, 2.65f}, {0.55f, 0.3f, 0.75f}); // its shafts
        break;
    case MapObjectKind::Lantern:
        round({0.0f, 1.8f, 0.0f}, 0.26f, 1.8f);
        break;
    case MapObjectKind::Ferry:
        for (int k = -2; k <= 2; ++k) {
            const float in = 0.22f * static_cast<float>(k * k);
            const float high = 0.3f + 0.12f * static_cast<float>(k * k);
            add({-0.15f, high, static_cast<float>(k) * 2.0f}, {1.6f - in, high, 1.0f});
        }
        break;
    case MapObjectKind::Scales:
        round({0.0f, 0.18f, 0.0f}, 2.65f, 0.18f);
        round({0.0f, 0.38f, 0.0f}, 2.0f, 0.38f);
        round({0.0f, 0.61f, 0.0f}, 1.4f, 0.61f);
        round({0.0f, 3.9f, 0.0f}, 0.6f, 3.0f);
        round({-4.23f, 1.45f, 0.0f}, 1.3f, 0.4f); // the pan that has sunk
        break;
    case MapObjectKind::Statue:
        add({0.0f, 0.53f, 0.0f}, {1.22f, 0.53f, 1.12f});
        round({0.0f, obj.variant == 0 ? 3.0f : 2.0f, 0.1f}, 0.85f, obj.variant == 0 ? 2.3f : 1.2f);
        if (obj.variant == 1) {
            round({1.5f, 0.45f, 1.75f}, 0.6f, 0.45f); // its head
        }
        break;
    case MapObjectKind::Ribs:
        if (obj.variant == 2) {
            round({0.0f, 0.85f, -0.9f}, 1.1f, 0.85f);
            round({0.0f, 0.6f, 0.4f}, 0.8f, 0.6f);
            round({0.0f, 0.4f, 1.6f}, 0.5f, 0.4f);
        } else {
            round({-3.45f, 2.0f, 0.1f}, 0.36f, 2.0f);
            round({3.45f, obj.variant == 0 ? 2.0f : 0.8f, 0.1f}, 0.36f, obj.variant == 0 ? 2.0f : 0.8f);
        }
        break;
    case MapObjectKind::Pylon:
        add({0.0f, 5.3f, 0.0f}, {1.3f, 5.3f, 1.3f});
        break;
    case MapObjectKind::Bridge:
        if (obj.variant == 1) { // the stones its parapets still have (bridges() in kit_journey.py): side, from, to
            constexpr float kRows[][3] = {{-2.3f, -6.2f, 7.3f}, {2.3f, -5.95f, -1.15f}, {2.3f, 1.15f, 5.05f}};
            for (const auto& [side, from, to] : kRows) {
                const int parts = static_cast<int>(std::lround((to - from) / 1.5f));
                const float w = (to - from) / static_cast<float>(parts);
                for (int k = 0; k < parts; ++k) {
                    add({side, 0.27f, from + w * (static_cast<float>(k) + 0.5f)}, {0.21f, 0.27f, w * 0.5f});
                }
            }
        }
        break;
    case MapObjectKind::Anchor:
        round({0.0f, 0.95f, 0.0f}, 1.05f, 0.95f);
        break;
    case MapObjectKind::Crevice: { // nobody follows them in: closed a step inside the mouth, solid to its outline everywhere else
        struct Part {
            float x0, x1, z0, z1, top;
        };
        constexpr Part kCleft[] = {{-3.35f, -0.95f, -0.35f, 0.10f, 2.8f}, {0.95f, 3.55f, -0.35f, 0.10f, 2.6f}, {-3.45f, 3.70f, -1.40f, -0.35f, 3.2f},
                                   {-2.95f, 3.05f, -3.40f, -1.40f, 3.4f}, {-3.10f, 2.05f, -5.00f, -3.40f, 2.4f}};
        constexpr Part kTrench[] = {{-3.40f, -1.40f, -0.35f, 0.25f, 2.3f}, {1.40f, 3.95f, -0.35f, 0.50f, 2.0f}, {-3.45f, 3.95f, -1.60f, -0.35f, 2.6f},
                                    {-3.90f, 3.50f, -3.60f, -1.60f, 2.8f}, {-2.60f, 2.65f, -5.30f, -3.60f, 2.4f}};
        for (const Part& p : obj.variant == 1 ? std::span<const Part>{kTrench} : std::span<const Part>{kCleft}) {
            add({(p.x0 + p.x1) * 0.5f, p.top * 0.5f, (p.z0 + p.z1) * 0.5f}, {(p.x1 - p.x0) * 0.5f, p.top * 0.5f, (p.z1 - p.z0) * 0.5f});
        }
        break;
    }
    default: // bones (you walk over them), Imps, ink pools, terrain
        break;
    }
}

} // namespace nine
