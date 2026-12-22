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

} // namespace

float brazierFlicker(float time, int seed) {
    const float s = static_cast<float>(seed % 97);
    return 0.8f + 0.2f * std::sin(time * 11.0f + s) * std::sin(time * 7.3f + s * 2.0f);
}

nu::Vec3 brazierFirePosition(const MapObject& obj) {
    return {obj.position.x, obj.position.y + 1.35f * std::max(0.1f, obj.scale), obj.position.z};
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
    for (const std::string& piece : propPieces(obj)) {
        models.art->append(piece, world, draws, glow);
    }
    if (obj.kind == MapObjectKind::Brazier) {
        const size_t first = draws.size();
        models.art->append("coals", world, draws, {2.6f * flicker, 0.62f * flicker, 0.09f * flicker, 1.0f}, false);
        for (size_t i = first; i < draws.size(); ++i) {
            draws[i].material.baseColor = {0.5f, 0.3f, 0.25f, 1.0f};
        }
    }
}

} // namespace nine
