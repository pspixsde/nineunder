#pragma once

#include "nu/math/math.hpp"
#include "nu/render/material.hpp"
#include "nu/render/mesh.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace nu {

enum class BlendMode : uint8_t {
    Opaque,   ///< Depth write, lit.
    Alpha,    ///< Depth test only, lit, blended by baseColor.a; sorted back-to-front.
    Additive, ///< Depth test only, unlit glow (albedo + emissive) * alpha; sorted back-to-front.
    Masked,   ///< Like Opaque, but the veil (RenderScene::veil) may take any of its pixels. No depth pre-pass.
};

struct DrawItem {
    const GpuMesh* mesh = nullptr;
    Mat4 transform{1.0f};
    MaterialGpu material{};
    /// Optional material texture set (set=1). Null uses the renderer default (white/flat).
    VkDescriptorSet materialSet = VK_NULL_HANDLE;
    BlendMode blend = BlendMode::Opaque;
    /// Opaque and masked draws only: render into the directional shadow map.
    bool castShadow = true;
    /// Same mesh and transform frame after frame (scenery): its shadow is kept instead of redrawn. Changing
    /// it anyway is safe, but every change redraws all static shadows.
    bool isStatic = false;
    /// Skinned meshes: one matrix per joint (global * inverseBind), alive until drawScene returns.
    /// Empty = draw the mesh in its bind pose with the static pipeline.
    std::span<const Mat4> skinPalette{};
};

struct PointLight {
    Vec3 position{0.0f};
    float radius = 6.0f; ///< Light reaches zero at this distance.
    Vec3 color{1.0f};
    float intensity = 4.0f;
};

/// Single directional shadow map fitted to a fixed sphere (the arena), so it never shimmers.
struct ShadowSettings {
    bool enabled = true;
    Vec3 center{0.0f};
    float radius = 40.0f;
    float strength = 1.0f;     ///< 0 = no darkening, 1 = full shadow.
    float depthBias = 0.0015f; ///< In light NDC depth.
    float normalOffset = 0.06f;
};

/// HDR post chain: bloom -> exposure -> ACES -> grade -> vignette -> grain -> sRGB.
struct PostSettings {
    float exposure = 1.0f;
    bool bloom = true;
    float bloomIntensity = 0.6f;
    float bloomThreshold = 1.0f;
    float bloomKnee = 0.5f;
    float bloomRadius = 1.0f;
    float vignette = 0.3f;
    float aoIntensity = 0.0f; ///< Screen-space ambient occlusion (0 = off).
    float aoRadius = 0.9f;    ///< World metres.
    float grain = 0.025f;
    float saturation = 1.0f;
    float contrast = 1.0f;
    Vec3 lift{0.0f};
    Vec3 gain{1.0f};
};

/// Burnt into the environment surfaces (kMapSurface) themselves, not laid over them: the stone within
/// `halfWidth` of the line from..to chars and cracks, and lava stands in its cracks and joints.
struct BurnMark {
    Vec3 from{0.0f};
    Vec3 to{0.0f}; ///< Same as `from`: a round mark.
    float halfWidth = 0.5f;
    float seed = 0.0f;
    Vec2 heat{1.0f};    ///< At from / to: 1 = open melt, 0 = cold.
    Vec2 charring{1.0f}; ///< At from / to: 1 = burnt black, 0 = nothing to see.
};

/// Beyond a plane facing +Z the world exists twice: as an illusion (kMapVale and the bright half of the sky
/// dome) and as it is (Masked draws and kMapVeiled ones). Which one a pixel shows depends only on its line of
/// sight: from this side the illusion is seen through the openings, from the far side it is all but them.
struct Veil {
    float left = 0.0f; ///< 1: the illusion is whole .. 0: there is none, and nothing here costs anything.
    float planeZ = 0.0f;
    std::vector<Vec4> openings; ///< x0, x1, y0, y1 on the plane. First kMaxVeilOpenings are used.
    Vec3 source{0.0f};          ///< The ground here dissolves first; what lies toward -Z of it last.
    Vec3 feet{0.0f, -100.0f, 0.0f}; ///< The grass is pressed down here.
    float feetRadius = 0.8f;
};

struct RenderScene {
    std::vector<DrawItem> draws;
    Veil veil;
    std::vector<BurnMark> burns; ///< The last kMaxBurnMarks are used. Neighbours in the list should be neighbours in the world.
    std::vector<Vec4> hotSpots;  ///< Where kMapMolten glows hotter: xyz in its bind pose, w = 0..1. First kMaxHotSpots are used.
    std::vector<PointLight> pointLights; ///< First kMaxPointLights are used.
    Vec3 lightDir{-0.35f, -0.85f, -0.25f};
    Vec3 lightColor{1.4f, 1.15f, 0.85f}; // dawn
    float lightWrap = 0.15f;              ///< Diffuse wrap (0 = Lambert).
    Vec3 ambientColor{0.12f, 0.13f, 0.18f};       ///< Sky (upward-facing) ambient.
    Vec3 ambientGroundColor{0.12f, 0.13f, 0.18f}; ///< Ground (downward-facing) ambient.
    /// Soft unshadowed light on environment surfaces (kMapSurface): the overcast sky's direction.
    Vec3 fillDir{0.3f, -0.7f, -0.6f};
    Vec3 fillColor{0.0f};
    Vec3 skyGlow{0.0f}; ///< Light in the sky dome and its reflections toward -Z.
    float skyClouds = 1.0f;
    Vec3 fogColor{0.35f, 0.38f, 0.42f};
    float fogDensity = 0.035f;
    float fogHeightDensity = 0.0f; ///< Extra fog that thickens below fogBaseHeight.
    float fogHeightFalloff = 0.5f;
    float fogBaseHeight = 0.0f;
    float fogMax = 1.0f;
    /// > 0: static scenery farther off than this is left out (the fog has it), and so is what is tiny from afar.
    float drawDistance = 0.0f;
    Vec4 clearColor{0.22f, 0.24f, 0.28f, 1.0f}; // stagnant dawn (linear HDR)
    float time = 0.0f;                          ///< Seconds; animates film grain.
    ShadowSettings shadow{};
    PostSettings post{};
};

} // namespace nu
