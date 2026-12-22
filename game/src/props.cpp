#include "props.hpp"

#include "env_art.hpp"
#include "procgen.hpp"

#include "nu/assets/model_asset.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace nine {
namespace {

using procgen::trs;

[[nodiscard]] float yawRadians(const MapObject& obj) {
    return glm::radians(obj.yaw);
}

/// Object-to-world: position (y = the surface it stands on), yaw, uniform scale.
[[nodiscard]] nu::Mat4 objectTransform(const MapObject& obj) {
    return trs(obj.position, yawRadians(obj), nu::Vec3{std::max(0.1f, obj.scale)});
}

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

float brazierFlicker(float time, int seed) {
    const float s = static_cast<float>(seed % 97);
    return 0.8f + 0.2f * std::sin(time * 11.0f + s) * std::sin(time * 7.3f + s * 2.0f);
}

nu::Vec3 brazierFirePosition(const MapObject& obj) {
    return {obj.position.x, obj.position.y + 1.35f * std::max(0.1f, obj.scale), obj.position.z};
}

Surface propSurface(MapObjectKind kind) {
    return kind == MapObjectKind::Cage || kind == MapObjectKind::Brazier ? Surface::Iron : Surface::Stone;
}

void appendPropDraws(const MapObject& obj, const SceneryModels& models, float time, bool highlight,
                     std::vector<nu::DrawItem>& draws, std::vector<nu::PointLight>& lights) {
    if (!isPropKind(obj.kind)) {
        return;
    }
    const nu::Mat4 world = objectTransform(obj);
    const float flicker = brazierFlicker(time, procgen::seedFrom(obj.position));
    if (obj.kind == MapObjectKind::Brazier) {
        lights.push_back({brazierFirePosition(obj) + nu::Vec3{0.0f, 0.55f, 0.0f}, 8.5f, {1.0f, 0.5f, 0.16f}, 6.0f * flicker});
    }
    if (const nu::ModelAsset* model = models.overrides[static_cast<size_t>(obj.kind)]) {
        model->appendDraws(draws, world, 0);
        return;
    }
    if (models.art == nullptr) {
        return;
    }
    const nu::Vec4 glow = highlight ? nu::Vec4{0.55f, 0.42f, 0.15f, 1.0f} : nu::Vec4{0.0f};
    const auto kit = [&](const char* name, int variants) {
        const int v = std::clamp(obj.variant, 0, variants - 1);
        models.art->append(std::string(name) + "_" + std::to_string(v), world, draws, glow);
    };
    switch (obj.kind) {
    case MapObjectKind::Ruin:
        kit("ruin", 2);
        break;
    case MapObjectKind::Pillar:
        kit("pillar", 3);
        break;
    case MapObjectKind::Arch:
        kit("arch", 2);
        break;
    case MapObjectKind::Brazier: {
        models.art->append("brazier", world, draws, glow);
        const size_t first = draws.size();
        models.art->append("coals", world, draws, {2.6f * flicker, 0.62f * flicker, 0.09f * flicker, 1.0f}, false);
        for (size_t i = first; i < draws.size(); ++i) {
            draws[i].material.baseColor = {0.5f, 0.3f, 0.25f, 1.0f};
        }
        break;
    }
    case MapObjectKind::Bones:
        kit("bones", 2);
        break;
    case MapObjectKind::Cage:
        kit("cage", 2);
        if (obj.variant == 0) {
            models.art->append("cage_bones", world, draws, glow);
        }
        break;
    default: // urns are always a model; Imps, ink pools and terrain are not props
        break;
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
    const float yaw = yawRadians(obj);
    const float s = std::max(0.1f, obj.scale);
    const nu::Vec3 ground = obj.position;
    const auto add = [&](const nu::Vec3& local, const nu::Vec3& half, float turn = 0.0f) {
        const nu::Vec3 rotated = procgen::yawQuat(yaw) * (local * s);
        out.push_back({ground + rotated, half * s, yaw + turn});
    };
    switch (obj.kind) {
    case MapObjectKind::Ruin:
        if (obj.variant == 1) {
            add({0.0f, 1.15f, 0.0f}, {1.4f, 1.15f, 0.35f});
            add({1.7f, 0.2f, 0.6f}, {0.31f, 0.21f, 0.25f}, 0.6f); // the loose block
        } else {
            add({0.0f, 0.5f, 0.0f}, {1.0f, 0.5f, 1.0f});
        }
        break;
    case MapObjectKind::Pillar: {
        // Plinth, then the shaft at its own width (so shots and their scorch marks land on the
        // stone you see, not on air around it), then the capital.
        const float base = kPlinthHeight + 0.16f;
        const float shaft = obj.variant == 0 ? kPillarShaft : (obj.variant == 1 ? kBrokenShaft : kStubShaft);
        add({0.0f, base * 0.5f, 0.0f}, {kPlinthHalf, base * 0.5f, kPlinthHalf});
        add({0.0f, base + shaft * 0.5f, 0.0f}, {kShaftDiameter * 0.5f, shaft * 0.5f, kShaftDiameter * 0.5f});
        out.back().round = true;
        if (obj.variant == 0) {
            add({0.0f, base + shaft + kCapitalHeight * 0.5f, 0.0f}, {0.7f, kCapitalHeight * 0.5f, 0.7f});
        }
        if (obj.variant == 1) {
            // The rest of it, fallen: two drums.
            add({1.9f, 0.47f, 0.5f}, {0.8f, 0.47f, 0.47f}, 0.4f);
            add({3.3f, 0.46f, 1.6f}, {0.6f, 0.46f, 0.46f}, 1.1f);
        }
        break;
    }
    case MapObjectKind::Arch: {
        const bool broken = obj.variant == 1;
        const float h = kPlinthHeight + 0.16f + kArchShaft;
        const float hb = kPlinthHeight + 0.16f + (broken ? kArchBrokenShaft : kArchShaft);
        add({-kArchHalfSpan, h * 0.5f, 0.0f}, {kPlinthHalf, h * 0.5f, kPlinthHalf});
        add({kArchHalfSpan, hb * 0.5f, 0.0f}, {kPlinthHalf, hb * 0.5f, kPlinthHalf});
        if (broken) { // the entablature lies where it fell
            add({0.8f, 0.5f, 1.8f}, {3.2f, 0.5f, 0.55f}, 0.3f);
        }
        break;
    }
    case MapObjectKind::Brazier:
        add({0.0f, 0.65f, 0.0f}, {0.4f, 0.65f, 0.4f});
        break;
    case MapObjectKind::Urn:
        add({0.0f, 0.45f, 0.0f}, {0.35f, 0.45f, 0.35f});
        break;
    case MapObjectKind::Cage:
        add({0.0f, 1.2f, 0.0f}, {0.85f, 1.2f, 0.85f});
        break;
    default: // bones (no collider), Imps, ink pools, terrain
        break;
    }
}

} // namespace nine
