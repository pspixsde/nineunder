#pragma once

#include "enemy_clips.hpp"
#include "tuning.hpp"

#include "nu/assets/model_asset.hpp"
#include "nu/assets/skinning.hpp"

#include <array>
#include <optional>
#include <vector>

namespace nine {

struct EnemyPoseState {
    nu::AnimationPlayer movement;
    nu::Pose pose, layer;
    std::vector<nu::Mat4> globals, palette;
    nu::Vec3 lastPosition{0.0f};
    float yaw = 0.0f;
    float stridePhase = 0.0f;
    float sink = 0.0f;
};

class EnemyAnimator {
public:
    void load(nu::Renderer& renderer, const EnemyArchetypes& types);
    void destroy(nu::Renderer& renderer);
    void reset() { poses_.clear(); }
    void update(float dt, std::span<const Enemy> enemies, const Tuning& tuning);
    [[nodiscard]] nu::Vec3 spitOrigin(const nu::Vec3& feet, float yaw) const;
    bool appendDraws(std::vector<nu::DrawItem>& draws, size_t index, const Enemy& enemy,
                     const Tuning& tuning) const;
    bool appendMarker(std::vector<nu::DrawItem>& draws, EnemyType type, const nu::Vec3& feet,
                      float yaw, bool selected) const;

private:
    struct Creature {
        std::optional<nu::ModelAsset> model;
        std::vector<float> hitMask;
        std::vector<nu::Mat4> idle;
        float fall = 0.0f;
    };
    std::array<Creature, static_cast<size_t>(EnemyType::Count)> creatures_{};
    // Same indices as enemies_. Only resize during update, before handing spans to the renderer.
    std::vector<EnemyPoseState> poses_;
    nu::Vec3 mouth_{0.0f, 1.25f, 0.0f};
};

} // namespace nine
