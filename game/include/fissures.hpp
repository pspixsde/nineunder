#pragma once

#include "nu/assets/skinning.hpp"
#include "nu/math/math.hpp"
#include "nu/render/mesh.hpp"

#include <span>
#include <vector>

namespace nine {

/// A point on a skinned surface: it goes where the mesh goes.
struct SkinPoint {
    nu::Vec3 position{0.0f}; ///< Bind pose.
    nu::Vec3 normal{0.0f, 1.0f, 0.0f};
    nu::VertexSkin skin{};

    /// The bind-pose point and normal moved by `palette` (one matrix per joint) and `model`.
    [[nodiscard]] nu::Mat4 blend(std::span<const nu::Mat4> palette) const;
};

/// A stretch of open crack on Scoriath, wide enough for fire to come out of.
struct Fissure {
    std::vector<SkinPoint> roots; ///< Along its lips; the first is its middle.
    bool hand = false;
};

/// Finds the cracks of a molten mesh (kMapMolten's vertex colours) that open onto its core, spread evenly over
/// the body. The head stays free of them.
[[nodiscard]] std::vector<Fissure> findFissures(std::span<const nu::Vertex> vertices, std::span<const nu::VertexSkin> skin,
                                                const nu::Skeleton& skeleton);

} // namespace nine
