#pragma once

#include "map_data.hpp"
#include "surface.hpp"

#include "nu/math/math.hpp"
#include "nu/render/renderer.hpp"

#include <array>
#include <vector>

namespace nu {
class ModelAsset;
}

namespace nine {

/// Shared low-poly meshes for procedural scenery (owned by GameApp).
struct SceneryMeshes {
    const nu::GpuMesh* cube = nullptr;     ///< 1 m cube, centred.
    const nu::GpuMesh* cylinder = nullptr; ///< r 0.5, h 1, centred.
    const nu::GpuMesh* fluted = nullptr;   ///< Fluted column shaft, same size as `cylinder`.
    const nu::GpuMesh* taper = nullptr;    ///< r 0.5 -> 0.2 going up, h 1.
    const nu::GpuMesh* bowl = nullptr;     ///< r 0.25 -> 0.5 going up, h 1.
    const nu::GpuMesh* capsule = nullptr;  ///< Skulls and such.
    /// Optional CC0 / authored models per kind (models/env/<kind>.glb); replace the stand-in.
    std::array<const nu::ModelAsset*, static_cast<size_t>(MapObjectKind::Count)> overrides{};
};

/// A world-space collision box for a prop.
struct PropCollider {
    nu::Vec3 center{};
    nu::Vec3 halfExtents{};
    float yaw = 0.0f; ///< Radians about +Y.
    bool round = false; ///< An upright cylinder of radius halfExtents.x (column shafts).
};

/// Footprint circle Imps steer around (x, z, radius), between two heights.
struct Obstacle {
    nu::Vec2 center{};
    float radius = 0.0f;
    float bottom = 0.0f;
    float top = 0.0f;
};

/// Appends the draws (and lights, e.g. brazier fire) for a set-dressing object.
/// `highlight` tints it for the map editor selection.
void appendPropDraws(const MapObject& obj, const SceneryMeshes& meshes, float time, bool highlight,
                     std::vector<nu::DrawItem>& draws, std::vector<nu::PointLight>& lights);

/// Collision boxes for a set-dressing object (none for bones).
void appendPropColliders(const MapObject& obj, std::vector<PropCollider>& out);

/// What a prop is made of (iron cages and braziers, stone otherwise); see surface.hpp.
[[nodiscard]] Surface propSurface(MapObjectKind kind);

/// World position of a brazier's fire (embers rise from here).
[[nodiscard]] nu::Vec3 brazierFirePosition(const MapObject& obj);

} // namespace nine
