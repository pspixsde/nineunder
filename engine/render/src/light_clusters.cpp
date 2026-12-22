#include "nu/render/light_clusters.hpp"

#include <algorithm>
#include <cmath>

namespace nu {

namespace {

// Slice k starts at kFar^(k / kSlices) metres; the first also covers everything nearer, the last everything
// farther.
constexpr float kFar = 100.0f;
constexpr float kNoEnd = 1.0e6f; // metres

[[nodiscard]] float slicesPerOctave() {
    return static_cast<float>(LightClusters::kSlices) / std::log2(kFar);
}

[[nodiscard]] float sliceStart(uint32_t slice) {
    return slice == 0 ? 0.0f : std::exp2(static_cast<float>(slice) / slicesPerOctave());
}

/// Distance from `v` to the interval [lo, hi].
[[nodiscard]] float outside(float v, float lo, float hi) {
    return std::max({lo - v, v - hi, 0.0f});
}

} // namespace

Vec4 LightClusters::params(float width, float height) {
    return {static_cast<float>(kTilesX) / width, static_cast<float>(kTilesY) / height, slicesPerOctave(), 0.0f};
}

uint32_t LightClusters::index(const Vec2& uv, float depth) {
    const auto cell = [](float v, uint32_t count) {
        return static_cast<uint32_t>(std::clamp(v, 0.0f, static_cast<float>(count - 1)));
    };
    const uint32_t x = cell(uv.x * static_cast<float>(kTilesX), kTilesX);
    const uint32_t y = cell(uv.y * static_cast<float>(kTilesY), kTilesY);
    const uint32_t z = cell(std::log2(std::max(depth, 1.0e-3f)) * slicesPerOctave(), kSlices);
    return (z * kTilesY + y) * kTilesX + x;
}

void LightClusters::fill(size_t lightCount) {
    Mask all{};
    for (size_t i = 0; i < std::min(lightCount, static_cast<size_t>(kMaxPointLights)); ++i) {
        all[i / 32] |= 1u << (i % 32);
    }
    masks_.assign(kCount, all);
}

void LightClusters::cutView(const Mat4& projection) {
    const Vec2 scale{projection[0][0], projection[1][1]};
    if (scale == scale_) {
        return;
    }
    scale_ = scale;
    const auto cut = [](uint32_t tile, uint32_t tiles, float axisScale, float d0, float d1) {
        const float a = (static_cast<float>(tile) / static_cast<float>(tiles) * 2.0f - 1.0f) / axisScale;
        const float b = (static_cast<float>(tile + 1) / static_cast<float>(tiles) * 2.0f - 1.0f) / axisScale;
        const auto [lo, hi] = std::minmax({a * d0, a * d1, b * d0, b * d1});
        return Vec2{lo, hi};
    };
    for (uint32_t z = 0; z < kSlices; ++z) {
        slices_[z] = {sliceStart(z), z + 1 == kSlices ? kNoEnd : sliceStart(z + 1)};
        for (uint32_t x = 0; x < kTilesX; ++x) {
            columns_[z][x] = cut(x, kTilesX, scale.x, slices_[z].x, slices_[z].y);
        }
        for (uint32_t y = 0; y < kTilesY; ++y) {
            rows_[z][y] = cut(y, kTilesY, scale.y, slices_[z].x, slices_[z].y);
        }
    }
}

void LightClusters::build(std::span<const PointLightGpu> lights, const Mat4& view, const Mat4& projection) {
    cutView(projection);
    masks_.assign(kCount, Mask{});
    const size_t count = std::min(lights.size(), static_cast<size_t>(kMaxPointLights));
    for (size_t i = 0; i < count; ++i) {
        const Vec4& pr = lights[i].posRadius;
        const Vec3 c = Vec3{view * Vec4{Vec3{pr}, 1.0f}};
        const float r = pr.w * 1.01f + 0.05f; // slack: MSAA shades a little outside the triangle
        for (uint32_t z = 0; z < kSlices; ++z) {
            const float dz = outside(-c.z, slices_[z].x, slices_[z].y);
            if (dz > r || -c.z + r <= 0.0f) {
                continue;
            }
            const float leftZ = r * r - dz * dz;
            for (uint32_t y = 0; y < kTilesY; ++y) {
                const float dy = outside(c.y, rows_[z][y].x, rows_[z][y].y);
                const float leftY = leftZ - dy * dy;
                if (leftY < 0.0f) {
                    continue;
                }
                Mask* row = &masks_[static_cast<size_t>(z * kTilesY + y) * kTilesX];
                for (uint32_t x = 0; x < kTilesX; ++x) {
                    const float dx = outside(c.x, columns_[z][x].x, columns_[z][x].y);
                    if (dx * dx <= leftY) {
                        row[x][i / 32] |= 1u << (i % 32);
                    }
                }
            }
        }
    }
}

} // namespace nu
