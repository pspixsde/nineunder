#include "props.hpp"

#include "env_art.hpp"
#include "procgen.hpp"

#include "nu/assets/model_asset.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace nine {

float brazierFlicker(float time, int seed) {
    const float s = static_cast<float>(seed % 97);
    return 0.8f + 0.2f * std::sin(time * 11.0f + s) * std::sin(time * 7.3f + s * 2.0f);
}

nu::Vec3 brazierFirePosition(const nu::Mat4& at) {
    return nu::Vec3{at * nu::Vec4{0.0f, 1.35f, 0.0f, 1.0f}};
}

void appendPropDraws(const MapObject& obj, const PropPose& pose, const SceneryModels& models, float time, bool highlight,
                     std::vector<nu::DrawItem>& draws, std::vector<nu::PointLight>& lights) {
    if (!isPropKind(obj.kind)) {
        return;
    }
    const float flicker = brazierFlicker(time, procgen::seedFrom(obj.position));
    const bool burning = obj.kind == MapObjectKind::Brazier && pose.stage != PropStage::Broken;
    if (burning) {
        lights.push_back({brazierFirePosition(pose.at) + nu::Vec3{0.0f, 0.55f, 0.0f}, 8.5f, {1.0f, 0.5f, 0.16f}, 6.0f * flicker});
    }
    if (const nu::ModelAsset* model = models.overrides[static_cast<size_t>(obj.kind)]) {
        model->appendDraws(draws, pose.at, 0);
        return;
    }
    if (models.art == nullptr) {
        return;
    }
    if (obj.kind == MapObjectKind::Lantern) {
        models.art->append("lantern_light", pose.at, draws, {1.5f, 2.1f, 2.5f, 1.0f}, false);
        lights.push_back({nu::Vec3{pose.at * nu::Vec4{0.0f, 2.85f, 0.62f, 1.0f}}, 9.0f, {0.62f, 0.82f, 1.0f}, 3.4f});
    }
    const nu::Vec4 glow = highlight ? nu::Vec4{0.55f, 0.42f, 0.15f, 1.0f} : nu::Vec4{0.0f};
    for (const std::string& piece : propPieces(obj, pose.stage)) {
        models.art->append(piece, pose.at, draws, glow);
    }
    if (burning) {
        const size_t first = draws.size();
        models.art->append(pose.stage == PropStage::Hurt ? "coals_hurt" : "coals", pose.at, draws, {2.6f * flicker, 0.62f * flicker, 0.09f * flicker, 1.0f}, false);
        for (size_t i = first; i < draws.size(); ++i) {
            draws[i].material.baseColor = {0.5f, 0.3f, 0.25f, 1.0f};
        }
    }
}

} // namespace nine
