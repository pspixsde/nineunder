#pragma once

#include "breakables.hpp"
#include "map_data.hpp"
#include "surface.hpp"

#include "nu/math/math.hpp"
#include "nu/render/renderer.hpp"

#include <array>
#include <string>
#include <vector>

namespace nu {
class ModelAsset;
}

namespace nine {

class EnvArt;

/// Where set dressing gets its models (owned by GameApp).
struct SceneryModels {
    const EnvArt* art = nullptr; ///< The arena kit.
    /// Authored models per kind (models/env/<kind>.glb); they replace the kit's piece.
    std::array<const nu::ModelAsset*, static_cast<size_t>(MapObjectKind::Count)> overrides{};
};

/// A world-space collision box for a prop.
struct PropCollider {
    nu::Vec3 center{};
    nu::Vec3 halfExtents{};
    float yaw = 0.0f; ///< Radians about +Y.
    bool round = false; ///< An upright cylinder of radius halfExtents.x (column shafts).
};

/// Footprint that pushes enemies away (x, z), between two heights: the same box or circle their paths keep clear of.
struct Obstacle {
    nu::Vec2 center{};
    nu::Vec2 half{};
    float yaw = 0.0f; ///< Radians about +Y.
    bool round = false; ///< A circle of radius half.x.
    float bottom = 0.0f;
    float top = 0.0f;

    /// Where a body of this radius at `p` ends up once it is off the prop (`p` if it does not touch it).
    [[nodiscard]] nu::Vec2 pushOut(nu::Vec2 p, float bodyRadius) const;
};

/// Where a prop stands and what is left of it.
struct PropPose {
    nu::Mat4 at{1.0f};
    PropStage stage = PropStage::Whole;
    bool moving = false; ///< Still rocking from a hit.
};

/// Appends the draws (and lights, e.g. brazier fire) for a set-dressing object.
/// `highlight` tints it for the map editor selection.
void appendPropDraws(const MapObject& obj, const PropPose& pose, const SceneryModels& models, float time, bool highlight,
                     std::vector<nu::DrawItem>& draws, std::vector<nu::PointLight>& lights);

/// The kit pieces a prop is drawn from; shots hit the same pieces. (A brazier's coals are extra.)
[[nodiscard]] std::vector<std::string> propPieces(const MapObject& obj, PropStage stage = PropStage::Whole);

/// A Hellhound starts this far inside a Crevice, along local -Z, and is out of it this far along +Z (m, before scale).
inline constexpr float kCreviceDepth = 3.0f;
inline constexpr float kCreviceOut = 2.2f;

/// Plain shapes that stop bodies and the camera (none for bones). Shots use them only where the
/// prop has no kit piece.
void appendPropColliders(const MapObject& obj, std::vector<PropCollider>& out);

/// One block of the stone rim around an ink pool, in the pool's own space.
struct CurbBlock {
    nu::Mat4 at{1.0f};
    nu::Vec3 size{1.0f};
    int id = 0;
};
/// The rim's blocks: drawn and collided from the same list.
[[nodiscard]] std::vector<CurbBlock> poolCurbBlocks(float radius);
/// Turns a pool's rim, so two pools of one size don't match.
[[nodiscard]] float poolCurbYaw(const MapObject& pool);

/// What a prop is mostly made of; see surface.hpp.
[[nodiscard]] Surface propSurface(MapObjectKind kind);

/// Brightness of a brazier's fire at `time`, about 0.6 .. 1.
[[nodiscard]] float brazierFlicker(float time, int seed);

/// World position of the fire of a brazier standing at `at` (embers rise from here).
[[nodiscard]] nu::Vec3 brazierFirePosition(const nu::Mat4& at);

} // namespace nine
