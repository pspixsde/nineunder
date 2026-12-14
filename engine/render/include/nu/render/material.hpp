#pragma once

#include "nu/core/types.hpp"
#include "nu/math/math.hpp"

namespace nu {

/// Per-draw material, pushed as push constants after the model matrix (64 + 64 = 128 bytes,
/// the guaranteed push-constant limit). Must match PushConstants in shaders/mesh.slang.
/// MaterialGpu::mapFlags bits (stored as a float so the struct stays 64 bytes).
inline constexpr float kMapBaseColor = 1.0f;
inline constexpr float kMapNormal = 2.0f;
/// Procedural still water: wind ripples and a fresnel reflection of the fog (no textures).
inline constexpr float kMapWater = 4.0f;

struct MaterialGpu {
    Vec4 baseColor{0.7f, 0.7f, 0.72f, 1.0f}; // alpha used by BlendMode::Alpha / Additive
    float metallic = 0.0f;
    float roughness = 0.85f;
    float mapFlags = 0.0f;         // sum of kMapBaseColor / kMapNormal: which textures to sample
    float emissiveMapScale = 1.0f; // multiplier on the emissive texture (HDR glow, pulsing)
    Vec4 emissive{0.0f, 0.0f, 0.0f, 0.0f}; // rgb HDR; values above ~1 feed bloom. w: set by the renderer
                                           // (joint-palette offset of skinned draws), ignored otherwise.
    Vec4 rim{0.0f, 0.0f, 0.0f, 0.0f};      // rgb tint, w = strength (fresnel rim light);
                                           // Additive draws: w = 0..1 edge-only (fresnel) glow
};
static_assert(sizeof(MaterialGpu) == 64, "MaterialGpu must stay 64 bytes (push-constant budget)");

inline constexpr int kMaxPointLights = 32;

struct PointLightGpu {
    Vec4 posRadius;      // xyz, w = range
    Vec4 colorIntensity; // rgb, w = intensity
};

/// Frame UBO (set 0, binding 0). Must match FrameConstants in shaders/mesh.slang (std140).
struct FrameConstants {
    Mat4 viewProj;
    Mat4 view;
    Mat4 lightViewProj;
    Vec4 cameraPos;     // xyz, w = time
    Vec4 lightDir;      // xyz normalized, w = shadow strength (0 = off)
    Vec4 lightColor;    // rgb intensity, w = diffuse wrap
    Vec4 fogColor;      // rgb + distance density in w
    Vec4 fogParams;     // x height density, y height falloff, z base height, w max fog
    Vec4 ambientColor;  // sky ambient rgb, w = point light count
    Vec4 ambientGround; // ground ambient rgb
    Vec4 shadowParams;  // x texel size, y depth bias, z normal offset
    PointLightGpu pointLights[kMaxPointLights];
};

} // namespace nu
