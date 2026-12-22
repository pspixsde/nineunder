// The shapes of props without their looks: which kit pieces they are made of, their colliders and
// the blocks of a pool's rim. No GPU code, so the tests can check the map with it.
#include "props.hpp"

#include "procgen.hpp"

#include <algorithm>
#include <cmath>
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
constexpr float kArchShaft = 5.4f;
constexpr float kArchBrokenShaft = 2.0f;
constexpr float kArchHalfSpan = 2.4f;

} // namespace

Surface propSurface(MapObjectKind kind) {
    switch (kind) {
    case MapObjectKind::Cage:
    case MapObjectKind::Brazier:
        return Surface::Iron;
    case MapObjectKind::Urn:
        return Surface::Clay;
    case MapObjectKind::Husk:
    case MapObjectKind::Bones:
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
        return {variant("pillar", 3)};
    case MapObjectKind::Arch:
        return {variant("arch", 2)};
    case MapObjectKind::Brazier:
        return {"brazier" + state};
    case MapObjectKind::Bones:
        return {variant("bones", 2) + state};
    case MapObjectKind::Cage:
        return obj.variant == 0 ? std::vector<std::string>{"cage_0" + state, "cage_bones"} : std::vector<std::string>{variant("cage", 2) + state};
    case MapObjectKind::Urn:
        return {variant("urn", 2) + state};
    case MapObjectKind::Husk:
        return {"husk" + state};
    case MapObjectKind::Tally:
        return {"tally" + state};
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
        column(0.0f, obj.variant == 0 ? kPillarShaft : (obj.variant == 1 ? kBrokenShaft : kStubShaft), obj.variant == 0);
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
        round({0.0f, 0.38f, 0.0f}, 0.34f, 0.38f);
        break;
    case MapObjectKind::Tally:
        add({0.0f, 0.62f, 0.0f}, {0.46f, 0.62f, 0.13f});
        break;
    case MapObjectKind::Cage:
        add({0.0f, 1.2f, 0.0f}, {0.85f, 1.2f, 0.85f});
        break;
    default: // bones (you walk over them), Imps, ink pools, terrain
        break;
    }
}

} // namespace nine
