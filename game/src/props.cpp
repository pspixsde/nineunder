#include "props.hpp"

#include "procgen.hpp"

#include "nu/assets/model_asset.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

using procgen::hash01;
using procgen::range;
using procgen::trs;

constexpr float kPi = 3.14159265f;
const nu::Vec3 kIron{0.1f, 0.09f, 0.09f};
const nu::Vec3 kBone{0.55f, 0.5f, 0.42f};

[[nodiscard]] float yawRadians(const MapObject& obj) {
    return glm::radians(obj.yaw);
}

/// Object-to-world: position (y = the surface it stands on), yaw, uniform scale.
[[nodiscard]] nu::Mat4 objectTransform(const MapObject& obj) {
    return trs(obj.position, yawRadians(obj), nu::Vec3{std::max(0.1f, obj.scale)});
}

[[nodiscard]] nu::Vec3 stoneTone(int seed) {
    const float t = range(seed, 7, 0.2f, 0.28f);
    return {t, t * 0.98f, t * 0.96f}; // weathered limestone gone grey in the mist
}

/// Collects the parts of one prop in object space.
struct PartWriter {
    const MapObject& obj;
    const nu::Mat4 world;
    bool highlight;
    std::vector<nu::DrawItem>& draws;

    nu::DrawItem& add(const nu::GpuMesh* mesh, const nu::Vec3& at, float yaw, const nu::Vec3& size, const nu::Vec3& color,
                      float roughness = 0.9f, float roll = 0.0f) {
        nu::DrawItem d;
        d.mesh = mesh;
        nu::Mat4 local = trs(at, yaw, nu::Vec3{1.0f});
        if (roll != 0.0f) {
            local = local * glm::rotate(nu::Mat4{1.0f}, roll, nu::Vec3{0.0f, 0.0f, 1.0f});
        }
        d.transform = world * local * glm::scale(nu::Mat4{1.0f}, size);
        d.material.baseColor = {color, 1.0f};
        d.material.roughness = roughness;
        if (highlight) {
            d.material.emissive = {0.55f, 0.42f, 0.15f, 1.0f};
        }
        draws.push_back(d);
        return draws.back();
    }
};

// Column parts (see the scale contract in docs/LEVELS.md: architecture is monumental, so a
// full column stands about 7.5 m next to Scoriath's 2.3 m).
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

[[nodiscard]] const nu::GpuMesh* shaftMesh(const SceneryMeshes& m) {
    return m.fluted != nullptr ? m.fluted : m.cylinder;
}

/// A fluted column: plinth, torus base, shaft of height `shaft`, optional Doric capital
/// (echinus + abacus). Returns the top height.
float column(PartWriter& w, const SceneryMeshes& m, const nu::Vec3& base, float shaft, bool capital,
             const nu::Vec3& tone) {
    w.add(m.cube, base + nu::Vec3{0.0f, kPlinthHeight * 0.5f, 0.0f}, 0.0f,
          {kPlinthHalf * 2.0f, kPlinthHeight, kPlinthHalf * 2.0f}, tone * 0.88f);
    w.add(m.cylinder, base + nu::Vec3{0.0f, kPlinthHeight + 0.08f, 0.0f}, 0.0f, {1.22f, 0.16f, 1.22f}, tone * 0.93f);
    float top = kPlinthHeight + 0.16f;
    w.add(shaftMesh(m), base + nu::Vec3{0.0f, top + shaft * 0.5f, 0.0f}, 0.0f, {kShaftDiameter, shaft, kShaftDiameter},
          tone);
    top += shaft;
    if (capital) {
        w.add(m.bowl, base + nu::Vec3{0.0f, top + 0.15f, 0.0f}, 0.0f, {1.3f, 0.3f, 1.3f}, tone * 0.93f);
        w.add(m.cube, base + nu::Vec3{0.0f, top + 0.3f + 0.125f, 0.0f}, 0.0f, {1.45f, 0.25f, 1.45f}, tone * 0.88f);
        top += kCapitalHeight;
    }
    return top;
}

void bonesAt(PartWriter& w, const SceneryMeshes& m, const nu::Vec3& center, float spread, int count, int skulls,
             int seed) {
    for (int b = 0; b < count; ++b) {
        const float a = range(seed + b, 1, 0.0f, 2.0f * kPi);
        const float r = range(seed + b, 2, 0.0f, spread);
        const float len = range(seed + b, 3, 0.4f, 0.8f);
        w.add(m.cube, center + nu::Vec3{std::cos(a) * r, 0.04f, std::sin(a) * r}, range(seed + b, 4, 0.0f, kPi),
              {len, 0.07f, 0.07f}, kBone * range(seed + b, 5, 0.8f, 1.05f), 0.7f);
    }
    for (int s = 0; s < skulls; ++s) {
        const float a = range(seed + 40 + s, 1, 0.0f, 2.0f * kPi);
        const float r = range(seed + 40 + s, 2, 0.0f, spread * 0.7f);
        w.add(m.capsule, center + nu::Vec3{std::cos(a) * r, 0.17f, std::sin(a) * r}, a, {0.42f, 0.22f, 0.46f}, kBone,
              0.6f);
    }
}

[[nodiscard]] float brazierFlicker(float time, int seed) {
    const float s = static_cast<float>(seed % 97);
    return 0.8f + 0.2f * std::sin(time * 11.0f + s) * std::sin(time * 7.3f + s * 2.0f);
}

} // namespace

nu::Vec3 brazierFirePosition(const MapObject& obj) {
    return {obj.position.x, obj.position.y + 1.35f * std::max(0.1f, obj.scale), obj.position.z};
}

Surface propSurface(MapObjectKind kind) {
    return kind == MapObjectKind::Cage || kind == MapObjectKind::Brazier ? Surface::Iron : Surface::Stone;
}

void appendPropDraws(const MapObject& obj, const SceneryMeshes& m, float time, bool highlight,
                     std::vector<nu::DrawItem>& draws, std::vector<nu::PointLight>& lights) {
    if (!isPropKind(obj.kind)) {
        return;
    }
    const int seed = procgen::seedFrom(obj.position);
    const nu::Mat4 world = objectTransform(obj);

    if (obj.kind == MapObjectKind::Brazier) {
        const float f = brazierFlicker(time, seed);
        lights.push_back({brazierFirePosition(obj) + nu::Vec3{0.0f, 0.55f, 0.0f}, 7.5f, {1.0f, 0.5f, 0.16f}, 4.0f * f});
    }

    if (const nu::ModelAsset* model = m.overrides[static_cast<size_t>(obj.kind)]) {
        model->appendDraws(draws, world, 0);
        return;
    }

    PartWriter w{obj, world, highlight, draws};
    const nu::Vec3 tone = stoneTone(seed);
    switch (obj.kind) {
    case MapObjectKind::Ruin:
        if (obj.variant == 1) { // broken wall run
            w.add(m.cube, {0.0f, 0.65f, 0.0f}, 0.0f, {2.8f, 1.3f, 0.7f}, tone);
            w.add(m.cube, {-0.95f, 1.15f, 0.0f}, 0.0f, {0.9f, 2.3f, 0.7f}, tone * 0.95f);
            w.add(m.cube, {1.7f, 0.2f, 0.6f}, 0.6f, {0.6f, 0.4f, 0.5f}, tone * 0.85f);
        } else { // old block
            w.add(m.cube, {0.0f, 0.5f, 0.0f}, 0.0f, {2.0f, 1.0f, 2.0f}, tone);
            w.add(m.cube, {0.5f, 1.12f, -0.3f}, 0.3f, {0.9f, 0.25f, 0.8f}, tone * 0.9f);
        }
        break;
    case MapObjectKind::Pillar: {
        const float shaft = obj.variant == 0 ? kPillarShaft : (obj.variant == 1 ? kBrokenShaft : kStubShaft);
        column(w, m, {}, shaft, obj.variant == 0, tone);
        if (obj.variant == 1) { // the rest of it, fallen: two drums
            w.add(shaftMesh(m), {1.9f, 0.48f, 0.5f}, 0.4f, {0.96f, 1.6f, 0.96f}, tone * 0.95f, 0.9f, kPi * 0.5f);
            w.add(shaftMesh(m), {3.3f, 0.47f, 1.6f}, 1.1f, {0.94f, 1.2f, 0.94f}, tone * 0.9f, 0.9f, kPi * 0.5f);
        }
        break;
    }
    case MapObjectKind::Arch: {
        const bool broken = obj.variant == 1;
        const float left = column(w, m, {-kArchHalfSpan, 0.0f, 0.0f}, kArchShaft, true, tone);
        column(w, m, {kArchHalfSpan, 0.0f, 0.0f}, broken ? kArchBrokenShaft : kArchShaft, !broken, tone);
        const float span = kArchHalfSpan * 2.0f + 1.6f;
        if (broken) { // the entablature lies where it fell
            w.add(m.cube, {0.8f, 0.4f, 1.8f}, 0.3f, {span, 0.8f, 1.2f}, tone * 0.9f);
        } else { // architrave, frieze band, cornice
            w.add(m.cube, {0.0f, left + 0.35f, 0.0f}, 0.0f, {span, 0.7f, 1.2f}, tone * 0.9f);
            w.add(m.cube, {0.0f, left + 0.95f, 0.0f}, 0.0f, {span - 0.2f, 0.5f, 1.05f}, tone * 0.82f);
            w.add(m.cube, {0.0f, left + 1.3f, 0.0f}, 0.0f, {span + 0.3f, 0.2f, 1.4f}, tone * 0.92f);
        }
        break;
    }
    case MapObjectKind::Brazier: {
        w.add(m.taper, {0.0f, 0.475f, 0.0f}, 0.0f, {0.55f, 0.95f, 0.55f}, kIron, 0.5f).material.metallic = 0.5f;
        w.add(m.bowl, {0.0f, 1.1f, 0.0f}, 0.0f, {1.2f, 0.4f, 1.2f}, kIron, 0.5f).material.metallic = 0.5f;
        const float f = brazierFlicker(time, seed);
        nu::DrawItem& coals = w.add(m.cube, {0.0f, 1.28f, 0.0f}, 0.4f, {0.8f, 0.12f, 0.8f}, {0.3f, 0.08f, 0.02f});
        coals.material.emissive = {3.5f * f, 1.2f * f, 0.25f * f, 1.0f};
        coals.castShadow = false;
        break;
    }
    case MapObjectKind::Bones:
        bonesAt(w, m, {}, 0.9f, 7, obj.variant == 1 ? 2 : 1, seed);
        break;
    case MapObjectKind::Urn:
        w.add(m.cylinder, {0.0f, 0.35f, 0.0f}, 0.0f, {0.6f, 0.7f, 0.6f}, {0.2f, 0.16f, 0.14f}, 0.6f);
        w.add(m.bowl, {0.0f, 0.8f, 0.0f}, 0.0f, {0.45f, 0.2f, 0.45f}, {0.2f, 0.16f, 0.14f}, 0.6f);
        break;
    case MapObjectKind::Cage: {
        constexpr float kHalf = 0.8f;
        constexpr float kHeight = 2.3f;
        w.add(m.cube, {0.0f, 0.06f, 0.0f}, 0.0f, {kHalf * 2.0f + 0.1f, 0.12f, kHalf * 2.0f + 0.1f}, kIron, 0.5f);
        w.add(m.cube, {0.0f, kHeight, 0.0f}, 0.0f, {kHalf * 2.0f + 0.1f, 0.12f, kHalf * 2.0f + 0.1f}, kIron, 0.5f);
        for (int side = 0; side < 4; ++side) {
            for (int b = 0; b < 4; ++b) {
                const float t = -kHalf + static_cast<float>(b) * (2.0f * kHalf / 3.0f);
                const nu::Vec3 at = side == 0   ? nu::Vec3{t, kHeight * 0.5f, -kHalf}
                                    : side == 1 ? nu::Vec3{kHalf, kHeight * 0.5f, t}
                                    : side == 2 ? nu::Vec3{-t, kHeight * 0.5f, kHalf}
                                                : nu::Vec3{-kHalf, kHeight * 0.5f, -t};
                w.add(m.cube, at, 0.0f, {0.06f, kHeight, 0.06f}, kIron, 0.5f);
            }
        }
        if (obj.variant == 0) {
            bonesAt(w, m, {0.0f, 0.12f, 0.0f}, 0.5f, 4, 1, seed + 7);
        }
        break;
    }
    default: // Imps, ink pools and terrain are not props
        break;
    }
}

void appendPropColliders(const MapObject& obj, std::vector<PropCollider>& out) {
    const float yaw = yawRadians(obj);
    const float s = std::max(0.1f, obj.scale);
    const nu::Vec3 ground = obj.position;
    const auto add = [&](const nu::Vec3& local, const nu::Vec3& half) {
        const nu::Vec3 rotated = procgen::yawQuat(yaw) * (local * s);
        out.push_back({ground + rotated, half * s, yaw});
    };
    switch (obj.kind) {
    case MapObjectKind::Ruin:
        if (obj.variant == 1) {
            add({0.0f, 1.15f, 0.0f}, {1.4f, 1.15f, 0.35f});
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
            add({1.9f, 0.48f, 0.5f}, {0.8f, 0.48f, 0.48f});
        }
        break;
    }
    case MapObjectKind::Arch: {
        const bool broken = obj.variant == 1;
        const float h = kPlinthHeight + 0.16f + kArchShaft;
        const float hb = kPlinthHeight + 0.16f + (broken ? kArchBrokenShaft : kArchShaft);
        add({-kArchHalfSpan, h * 0.5f, 0.0f}, {kPlinthHalf, h * 0.5f, kPlinthHalf});
        add({kArchHalfSpan, hb * 0.5f, 0.0f}, {kPlinthHalf, hb * 0.5f, kPlinthHalf});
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
