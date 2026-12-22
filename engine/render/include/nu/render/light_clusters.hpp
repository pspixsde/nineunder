#pragma once

#include "nu/math/math.hpp"
#include "nu/render/material.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace nu {

/// The view cut into tiles and depth slices, each with a bit mask of the point lights that reach it.
/// A pixel then loops over its cluster's lights only. No light is lost: lights are exactly zero past
/// their radius. Must match kClusters* and lightMask() in shaders/mesh.slang.
class LightClusters {
public:
    static constexpr uint32_t kTilesX = 24;
    static constexpr uint32_t kTilesY = 14;
    static constexpr uint32_t kSlices = 24;
    static constexpr uint32_t kCount = kTilesX * kTilesY * kSlices;
    using Mask = std::array<uint32_t, kMaxPointLights / 32>;

    void build(std::span<const PointLightGpu> lights, const Mat4& view, const Mat4& projection);
    /// Every light everywhere: what the result must look the same as.
    void fill(size_t lightCount);

    [[nodiscard]] const std::vector<Mask>& masks() const { return masks_; }
    /// FrameConstants::clusterParams for a target of this size.
    [[nodiscard]] static Vec4 params(float width, float height);
    /// Cluster holding a point `depth` metres in front of the eye, at `uv` (0..1) on screen.
    [[nodiscard]] static uint32_t index(const Vec2& uv, float depth);

private:
    /// Works out where the cells lie; only a new field of view or aspect changes that.
    void cutView(const Mat4& projection);

    std::vector<Mask> masks_;
    Vec2 scale_{0.0f}; ///< Projection the cells were cut for.
    std::array<Vec2, kSlices> slices_{}; ///< Depth from, to.
    std::array<std::array<Vec2, kTilesX>, kSlices> columns_{}; ///< View-space x from, to.
    std::array<std::array<Vec2, kTilesY>, kSlices> rows_{};
};

} // namespace nu
