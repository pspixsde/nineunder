#pragma once

#include "nu/core/types.hpp"
#include "nu/math/math.hpp"

namespace nu {

/// Per-draw material, stored after the model matrix in the frame's draw buffer (DrawData in
/// draw_list.hpp). Must match DrawData in shaders/mesh.slang.
/// MaterialGpu::mapFlags bits (stored as a float so the struct stays 64 bytes).
inline constexpr float kMapBaseColor = 1.0f;
inline constexpr float kMapNormal = 2.0f;
/// Procedural still water: wind ripples and a fresnel reflection of the fog (no textures).
inline constexpr float kMapWater = 4.0f;
/// Environment surface: physically based shading (GGX sun, fill and point lights, sky reflection),
/// large-scale tint variation, and wetness from the vertex colour's alpha (1 = dry, 0 = standing water).
inline constexpr float kMapSurface = 8.0f;
/// Procedural sprites on camera-facing quads (uv 0..1): no textures needed.
inline constexpr float kMapSoftSprite = 16.0f; ///< Round, soft edged (embers, ash, glows).
inline constexpr float kMapFlame = 32.0f;      ///< Animated flame, base at v = 1.
inline constexpr float kMapMist = 64.0f;       ///< Drifting mist wisp; fades near the camera.
inline constexpr float kMapSky = 128.0f;       ///< Unfogged cloud dome (draw it around the camera).
inline constexpr float kMapInkFall = 256.0f;   ///< Falling ink and where it lands (uv in metres; see shadeInkFall).
/// Rock plates over a molten core (Scoriath): lit like kMapSurface; the emissive map's red holds
/// lava heat, and the vertex colour says plate edge (r), cloth / core (g) and crack wall (b).
/// metallic = how hard it boils over, 0..1.
inline constexpr float kMapMolten = 512.0f;
/// Procedural lava, no textures: crust split by glowing seams, fixed in the world so overlapping
/// pieces join up. emissive.w = heat (0 cold crust .. 1 fresh). A pool fades raggedly to its uv rim.
inline constexpr float kMapLava = 1024.0f;
inline constexpr float kMapLavaPool = 2048.0f;
/// One puff of burning gas on a camera-facing quad, meant to overlap many others: it curls, thins to
/// filaments and burns out as `metallic` (its age) goes 0..1. Rises toward v = 0. BlendMode::Alpha.
inline constexpr float kMapFire = 4096.0f;
/// A pane facing +Z that looks out on the emissive map as if it lay far behind it (uv in metres, y up).
/// baseColor.a = how much of the view is left (1 .. 0, it dissolves). BlendMode::Alpha.
inline constexpr float kMapWindow = 8192.0f;
/// A sheath of fire round something flying: a closed mesh about its own Z axis (nose toward +Z). The flames
/// run back along it, swirl and tear off toward the tail. rim = (swirl, how far back they are torn, 0, 0),
/// emissive.rgb = brightness. BlendMode::Alpha.
inline constexpr float kMapFireSheath = 16384.0f;
/// One piece of a burning trail on a camera-facing quad (v = 0 at its younger end). metallic / roughness = its age
/// 0..1 at the younger / older end, rim = (metres along the trail at the younger, older end, width there as a
/// share of the quad's, the same at the older end). BlendMode::Alpha.
inline constexpr float kMapFireTrail = 32768.0f;
/// Black sludge: wet, heavy, reflecting what is around it. What `metallic` says is drawn:
///   0  the mesh itself; baseColor (times the vertex colour) is the flesh in it, black where it is 0.
///   1  a rope of it in flight, ray marched inside a box turned to fly toward its +Z (BlendMode::Alpha).
///      rim = (length of its tail, seed, radius of its head, metres from the box's middle to the head).
///   2  a splat on a plane facing +Y (BlendMode::Alpha). rim = (seed, how far it has spread 0..1,
///      how far it has dried away 0..1, how far it has run down toward the plane's +Z 0..1).
inline constexpr float kMapSludge = 65536.0f;
/// Scoriath's barrier: a shell of molten glass on a unit ball whose origin was moved to the pole facing the eye
/// (uv.x = 1) or the far one (-1). baseColor = (how far it has burnt up from the ground, burnt away, burst: 0..1
/// each, seed), metallic = world height of the ground, roughness = what it can still take 0..1, emissive and rim =
/// two blows (direction, age 0..1). It stays out of the way in the middle of the picture. BlendMode::Alpha.
inline constexpr float kMapBarrier = 131072.0f;
/// One flame on a camera-facing quad, rooted near v = 1. metallic = its life 0..1 (it shoots up, tears off its root
/// and burns out), rim = (how far its tip bends toward +u, its height in metres, share of that height the quad
/// reaches below the root, 0), emissive.rgb = brightness. BlendMode::Alpha.
inline constexpr float kMapLick = 262144.0f;
/// Sprite flags: MaterialGpu::emissive.w seeds the noise so no two sprites match.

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
static_assert(sizeof(MaterialGpu) == 64, "MaterialGpu layout is shared with shaders/mesh.slang");

inline constexpr int kMaxPointLights = 64; ///< A multiple of 32: LightClusters keeps one bit each.

struct PointLightGpu {
    Vec4 posRadius;      // xyz, w = range
    Vec4 colorIntensity; // rgb, w = intensity
};

inline constexpr int kMaxBurnMarks = 128;
inline constexpr float kBurnReach = 1.6f; ///< Ragged edges and ash reach this many half widths out. As in mesh.slang.
inline constexpr int kBurnGroupSize = 8; ///< Marks are skipped eight at a time by a sphere round them.

inline constexpr int kMaxHotSpots = 24;

struct BurnMarkGpu {
    Vec4 from; // xyz, w = half width (m)
    Vec4 to;   // xyz, w = seed; the same point: a round mark
    Vec4 look; // heat at from, heat at to, char at from, char at to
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
    Vec4 fillDir;       // xyz: direction the soft fill light travels
    Vec4 fillColor;     // rgb; environment surfaces only (kMapSurface)
    Vec4 skyGlow;       // rgb light over the wall (north, -Z), w = cloud amount
    Vec4 clusterParams; // LightClusters::params()
    PointLightGpu pointLights[kMaxPointLights];
    Vec4 burnInfo; // x = groups in use
    Vec4 burnGroups[kMaxBurnMarks / kBurnGroupSize]; // xyz centre, w = radius
    BurnMarkGpu burnMarks[kMaxBurnMarks];
    Vec4 hotSpotInfo;             // x = hot spots in use
    Vec4 hotSpots[kMaxHotSpots]; // kMapMolten: xyz bind pose, w = heat
};

} // namespace nu
