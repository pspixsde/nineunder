// Nine Under mesh shaders (Slang). Single source of truth: compiled to SPIR-V by
// shaders/CMakeLists.txt (or tools/compile_shaders.ps1). Output is linear HDR; tonemapping,
// bloom and sRGB encoding happen in post.slang.
//
// Entry points:
//   vertexMain              -> mesh.vert.spv
//   fragmentMain            -> mesh.frag.spv
//   shadowVertexMain        -> shadow.vert.spv (depth-only directional shadow pass)
//   skinnedVertexMain       -> skinned.vert.spv (GPU skinning: joint palette at set 0 binding 2)
//   skinnedShadowVertexMain -> skinned_shadow.vert.spv
//   depthVertexMain         -> depth.vert.spv (depth pre-pass)
//   skinnedDepthVertexMain  -> skinned_depth.vert.spv

static const int kMaxPointLights = 64;
static const uint3 kClusters = uint3(24, 14, 24); // LightClusters: tiles across, tiles down, depth slices

struct PointLight {
    float4 posRadius;      // xyz world position, w = range
    float4 colorIntensity; // rgb colour, w = intensity
};

static const int kMaxBurnMarks = 128;
static const int kMaxVeilOpenings = 16;
static const int kBurnGroupSize = 8;
static const float kBurnReach = 1.6; // ragged edges and ash reach this many half widths out (material.hpp)

struct BurnMark {
    float4 from; // xyz, w = half width; 0 = unused
    float4 to;   // xyz, w = seed
    float4 look; // heat at from, heat at to, char at from, char at to
};

static const int kMaxHotSpots = 24;

struct FrameConstants {
    float4x4 viewProj;
    float4x4 view;
    float4x4 lightViewProj;
    float4 cameraPos;     // xyz, w = time (s)
    float4 lightDir;      // xyz normalized, w = shadow strength (0 = no shadows)
    float4 lightColor;    // rgb intensity, w = diffuse wrap
    float4 fogColor;      // rgb + distance density in w
    float4 fogParams;     // x height density, y height falloff, z base height, w max fog
    float4 ambientColor;  // sky ambient rgb, w = point light count
    float4 ambientGround; // ground ambient rgb
    float4 shadowParams;  // x texel size, y depth bias, z normal offset
    float4 fillDir;       // xyz: direction the soft fill light travels
    float4 fillColor;     // rgb; environment surfaces only
    float4 skyGlow;       // rgb light over the wall (toward -Z), w = cloud amount
    float4 clusterParams; // tiles per pixel (x, y), slices per doubling of depth
    PointLight pointLights[kMaxPointLights];
    float4 burnInfo; // x = groups in use
    float4 burnGroups[kMaxBurnMarks / kBurnGroupSize]; // xyz centre, w = radius
    BurnMark burnMarks[kMaxBurnMarks];
    float4 hotSpotInfo;            // x = hot spots in use
    float4 hotSpots[kMaxHotSpots]; // molten rock: xyz rest pose, w = heat
    float4 veil;         // x = how much of the illusion is left (0: no veil), y = the plane's z, z = openings in use
    float4 veilProj;     // xy: from NDC to a direction in view space at depth 1, zw: from pixels to NDC + 1
    float4 veilSource;   // xyz where it starts to dissolve
    float4 veilFeet;     // xyz who presses the grass down, w = how far round him
    float4 veilOpenings[kMaxVeilOpenings]; // x0, x1, y0, y1 on the plane
};

struct DrawData {
    float4x4 model;
    float4 baseColor;
    float metallic;
    float roughness;
    float mapFlags;         // see MaterialGpu (material.hpp): bit 0 base colour map, bit 1 normal map,
                            // bit 2 water, bit 3 environment surface, bits 4-8 sprites, sky, ink fall,
                            // bit 9 molten rock, bit 16 sludge, bit 21 a blade's slash
    float emissiveMapScale; // multiplier on the emissive texture
    float4 emissive; // rgb HDR (values > 1 bloom); w = joint-palette offset on skinned draws
    float4 rim;      // rgb tint, w = strength
};

// 0 = opaque, 1 = alpha blend, 2 = additive (unlit glow). Set per pipeline.
[vk::constant_id(0)] const int kBlendMode = 0;
// Pipelines for one kind of material (ShaderClass) fix the mapFlags bits they know, so the compiler drops
// every branch they never take. The picture is the same as with the defaults, which keep them all.
[vk::constant_id(1)] const uint kFlagMask = 0xFFFFFFFFu; // bits still read per draw
[vk::constant_id(2)] const uint kFlagSet = 0u;           // bits always on
[vk::constant_id(3)] const bool kMasked = false;         // BlendMode::Masked: the veil may take the pixel (veil.slang)

[[vk::binding(0, 0)]] ConstantBuffer<FrameConstants> uFrame;
[[vk::binding(1, 0)]] Sampler2DShadow uShadowMap;
// global * inverseBind per joint for every skinned draw this frame; a draw's joints start at
// gDraw.emissive.w.
[[vk::binding(2, 0)]] StructuredBuffer<float4x4> uJoints;
[[vk::binding(3, 0)]] StructuredBuffer<DrawData> uDraws; // one per instance
[[vk::binding(4, 0)]] StructuredBuffer<uint2> uLightMasks; // per cluster: a bit per point light in reach
static DrawData gDraw; // this instance's; every entry point sets it first

[[vk::binding(0, 1)]] Sampler2D uBaseColor;
[[vk::binding(1, 1)]] Sampler2D uNormalMap;
[[vk::binding(2, 1)]] Sampler2D uOrm;
[[vk::binding(3, 1)]] Sampler2D uEmissive;

struct VsIn {
    [[vk::location(0)]] float3 position : POSITION;
    [[vk::location(1)]] float3 normal : NORMAL;
    [[vk::location(2)]] float2 uv : TEXCOORD0;
    [[vk::location(3)]] float4 color : COLOR;
    [[vk::location(4)]] float4 tangent : TANGENT;
};

// Second vertex stream (binding 1) of skinned meshes.
struct VsSkinIn {
    [[vk::location(0)]] float3 position : POSITION;
    [[vk::location(1)]] float3 normal : NORMAL;
    [[vk::location(2)]] float2 uv : TEXCOORD0;
    [[vk::location(3)]] float4 color : COLOR;
    [[vk::location(4)]] float4 tangent : TANGENT;
    [[vk::location(5)]] uint4 joints : BLENDINDICES;
    [[vk::location(6)]] float4 weights : BLENDWEIGHT;
};

// Depth-only passes read GpuMesh::positionBuffer.
struct VsDepthIn {
    [[vk::location(0)]] float3 position : POSITION;
};

struct VsDepthSkinIn {
    [[vk::location(0)]] float3 position : POSITION;
    [[vk::location(5)]] uint4 joints : BLENDINDICES;
    [[vk::location(6)]] float4 weights : BLENDWEIGHT;
};

struct VsOut {
    float4 pos : SV_Position;
    [[vk::location(0)]] float3 worldPos : WORLDPOS;
    [[vk::location(1)]] float3 normal : NORMAL;
    [[vk::location(2)]] float2 uv : TEXCOORD0;
    [[vk::location(3)]] float4 color : COLOR;
    [[vk::location(4)]] float3 tangent : TANGENT;
    [[vk::location(5)]] float tangentW : TANGENTW;
    [[vk::location(6)]] float3 restPos : RESTPOS; // before skinning: patterns that must stick to a body
    [[vk::location(7)]] nointerpolation uint draw : DRAW;
};

// mul(m, p), written out. With -fp-mode precise (CMakeLists.txt) every shader that calls it rounds alike;
// mul() itself promises nothing. The colour pass needs that: it only shades where its depth equals the
// pre-pass's to the last bit, so all scene positions go through here.
float4 transform(float4x4 m, float4 p)
{
    return float4(m[0].x * p.x + m[0].y * p.y + m[0].z * p.z + m[0].w * p.w,
                  m[1].x * p.x + m[1].y * p.y + m[1].z * p.z + m[1].w * p.w,
                  m[2].x * p.x + m[2].y * p.y + m[2].z * p.z + m[2].w * p.w,
                  m[3].x * p.x + m[3].y * p.y + m[3].z * p.z + m[3].w * p.w);
}

// The vertex moved by its joints, in the model's own space.
float4 skinned(uint4 joints, float4 weights, float3 position)
{
    uint base = uint(gDraw.emissive.w + 0.5);
    float4 p = float4(position, 1.0);
    return transform(uJoints[base + joints.x], p) * weights.x + transform(uJoints[base + joints.y], p) * weights.y +
           transform(uJoints[base + joints.z], p) * weights.z + transform(uJoints[base + joints.w], p) * weights.w;
}

// `local`: the vertex in the model's space; `model`: for its directions.
VsOut transformVertex(float4 local, float4x4 model, VsIn input, uint draw)
{
    VsOut o;
    o.draw = draw;
    float4 world = transform(gDraw.model, local);
    o.pos = transform(uFrame.viewProj, world);
    float3x3 normalMat = (float3x3)model;
    o.worldPos = world.xyz;
    o.normal = mul(normalMat, input.normal);
    o.tangent = mul(normalMat, input.tangent.xyz);
    o.tangentW = input.tangent.w;
    o.restPos = input.position;
    o.uv = input.uv;
    o.color = input.color * gDraw.baseColor;
    return o;
}

// Model matrix with the vertex's blended joint transform applied first.
float4x4 skinnedModel(uint4 joints, float4 weights)
{
    uint base = uint(gDraw.emissive.w + 0.5);
    float4x4 skin = uJoints[base + joints.x] * weights.x + uJoints[base + joints.y] * weights.y +
                    uJoints[base + joints.z] * weights.z + uJoints[base + joints.w] * weights.w;
    return mul(gDraw.model, skin);
}

[shader("vertex")]
VsOut vertexMain(VsIn input, uint draw : SV_VulkanInstanceID)
{
    gDraw = uDraws[draw];
    return transformVertex(float4(input.position, 1.0), gDraw.model, input, draw);
}

[shader("vertex")]
VsOut skinnedVertexMain(VsSkinIn input, uint draw : SV_VulkanInstanceID)
{
    gDraw = uDraws[draw];
    VsIn v;
    v.position = input.position;
    v.normal = input.normal;
    v.uv = input.uv;
    v.color = input.color;
    v.tangent = input.tangent;
    return transformVertex(skinned(input.joints, input.weights, input.position),
                           skinnedModel(input.joints, input.weights), v, draw);
}

[shader("vertex")]
float4 shadowVertexMain(VsDepthIn input, uint draw : SV_VulkanInstanceID) : SV_Position
{
    gDraw = uDraws[draw];
    float4 world = mul(gDraw.model, float4(input.position, 1.0));
    return mul(uFrame.lightViewProj, world);
}

[shader("vertex")]
float4 skinnedShadowVertexMain(VsDepthSkinIn input, uint draw : SV_VulkanInstanceID) : SV_Position
{
    gDraw = uDraws[draw];
    float4 world = mul(skinnedModel(input.joints, input.weights), float4(input.position, 1.0));
    return mul(uFrame.lightViewProj, world);
}

[shader("vertex")]
float4 depthVertexMain(VsDepthIn input, uint draw : SV_VulkanInstanceID) : SV_Position
{
    gDraw = uDraws[draw];
    return transform(uFrame.viewProj, transform(gDraw.model, float4(input.position, 1.0)));
}

[shader("vertex")]
float4 skinnedDepthVertexMain(VsDepthSkinIn input, uint draw : SV_VulkanInstanceID) : SV_Position
{
    gDraw = uDraws[draw];
    float4 local = skinned(input.joints, input.weights, input.position);
    return transform(uFrame.viewProj, transform(gDraw.model, local));
}

// The point lights that can reach this pixel, one bit each. All others would add exactly zero.
uint2 lightMask(VsOut i)
{
    float depth = -mul(uFrame.view, float4(i.worldPos, 1.0)).z;
    uint2 tile = min(uint2(i.pos.xy * uFrame.clusterParams.xy), kClusters.xy - 1);
    uint slice = uint(clamp(log2(max(depth, 1e-3)) * uFrame.clusterParams.z, 0.0, float(kClusters.z - 1)));
    return uLightMasks[(slice * kClusters.y + tile.y) * kClusters.x + tile.x];
}

float shadowFactor(float3 worldPos, float3 N)
{
    float strength = uFrame.lightDir.w;
    if (strength <= 0.0) {
        return 1.0;
    }
    float4 lp = mul(uFrame.lightViewProj, float4(worldPos + N * uFrame.shadowParams.z, 1.0));
    float3 ndc = lp.xyz / lp.w;
    float2 uv = ndc.xy * 0.5 + 0.5;
    if (any(uv < 0.0) || any(uv > 1.0) || ndc.z >= 1.0) {
        return 1.0;
    }
    float ref = ndc.z - uFrame.shadowParams.y;
    float texel = uFrame.shadowParams.x;
    float sum = 0.0;
    [unroll]
    for (int y = -1; y <= 1; ++y) {
        [unroll]
        for (int x = -1; x <= 1; ++x) {
            sum += uShadowMap.SampleCmpLevelZero(uv + float2(x, y) * texel, ref);
        }
    }
    return lerp(1.0, sum / 9.0, strength);
}

// Optical depth of distance fog + exponential height fog along the view ray.
float fogFactor(float3 worldPos)
{
    float3 ro = uFrame.cameraPos.xyz;
    float3 delta = worldPos - ro;
    float dist = length(delta);
    float optical = uFrame.fogColor.w * dist;

    float heightDensity = uFrame.fogParams.x;
    if (heightDensity > 0.0) { // it thins out upward from a metre under its base, and is no thicker below that
        float falloff = max(uFrame.fogParams.y, 1e-4);
        float floorY = uFrame.fogParams.z - 1.0;
        float2 y = float2(uFrame.cameraPos.y, worldPos.y) - floorY;
        float2 through = lerp(y, (1.0 - exp(-falloff * max(y, 0.0))) / falloff, step(0.0, y)); // the fog from there up (down) to y
        float rise = y.y - y.x;
        float mean = abs(rise) > 0.01 ? (through.y - through.x) / rise : exp(-falloff * max(y.x, 0.0));
        optical += heightDensity * exp(falloff) * mean * dist;
    }
    float fog = min(1.0 - exp(-optical), uFrame.fogParams.w);
    return lerp(fog, 1.0, smoothstep(130.0, 230.0, dist)); // gone before the sky dome (240 m) cuts it off
}

// Ripple normal for still water: a few drifting cosine waves in world space (y up).
float3 waterNormal(float2 p, float t)
{
    float2 g = float2(cos(p.x * 0.9 + t * 0.6), cos(p.y * 0.7 - t * 0.5)) * 0.5;
    g += float2(cos(dot(p, float2(1.7, 1.1)) - t * 0.9), cos(dot(p, float2(-1.3, 2.1)) + t * 0.7)) * 0.25;
    g += float2(cos(dot(p, float2(4.1, -3.3)) + t * 1.6), cos(dot(p, float2(3.7, 4.9)) - t * 1.3)) * 0.1;
    return normalize(float3(-g.x * 0.07, 1.0, -g.y * 0.07));
}

// ---- Noise -------------------------------------------------------------------------------------

float hash31(float3 p)
{
    // Integers, not frac(): the same corner has to hash the same from every cell around it, or
    // the noise tears along the cell edge.
    int3 c = int3(floor(p));
    uint h = uint(c.x) * 73856093u ^ uint(c.y) * 19349663u ^ uint(c.z) * 83492791u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h = (h ^ (h >> 15)) * 2246822519u;
    h ^= h >> 16;
    return float(h & 0xFFFFFFu) / 16777216.0;
}

// Smooth value noise, 0..1.
float vnoise(float3 p)
{
    float3 c = floor(p);
    float3 f = p - c;
    f = f * f * (3.0 - 2.0 * f);
    float a = lerp(lerp(hash31(c), hash31(c + float3(1, 0, 0)), f.x),
                   lerp(hash31(c + float3(0, 1, 0)), hash31(c + float3(1, 1, 0)), f.x), f.y);
    float b = lerp(lerp(hash31(c + float3(0, 0, 1)), hash31(c + float3(1, 0, 1)), f.x),
                   lerp(hash31(c + float3(0, 1, 1)), hash31(c + float3(1, 1, 1)), f.x), f.y);
    return lerp(a, b, f.z);
}

float fbm(float3 p, int octaves)
{
    float sum = 0.0;
    float amp = 0.5;
    float total = 0.0;
    for (int o = 0; o < octaves; ++o) {
        sum += vnoise(p) * amp;
        total += amp;
        amp *= 0.5;
        p = p * 2.03 + 17.1;
    }
    return sum / total;
}

// Colour the mist turns things into: brighter the way the vale's light comes through it, so the
// far edge of the world meets the sky without a line.
float3 mistColor(float3 worldPos, float fog)
{
    float3 d = normalize(worldPos - uFrame.cameraPos.xyz);
    float north = saturate(-d.z * 0.75 + 0.25);
    float far2 = fog * fog;
    return uFrame.fogColor.rgb + uFrame.skyGlow.rgb * (north * north * exp(-abs(d.y) * 3.2) * far2 * far2);
}

// ---- Sky ---------------------------------------------------------------------------------------

// The overcast above the arena: fog-coloured at the horizon (so the world's edge dissolves into
// it), heavy cloud overhead, and pale light over the wall from Sun-Glint Vale's side.
float3 skyColor(float3 d, int octaves)
{
    float up = saturate(d.y);
    float3 fog = uFrame.fogColor.rgb;
    float3 sky = lerp(fog, fog * float3(0.42, 0.46, 0.52), smoothstep(0.02, 0.6, up));
    float north = saturate(-d.z * 0.75 + 0.25);
    sky += uFrame.skyGlow.rgb * north * north * exp(-abs(d.y) * 3.2);
    if (up > 0.005 && uFrame.skyGlow.w > 0.0) {
        float t = uFrame.cameraPos.w;
        float2 q = d.xz / (up + 0.16);
        float3 p = float3(q * 0.85 + float2(t * 0.006, t * 0.011), t * 0.008);
        float warp = fbm(p * 0.7 + 4.0, 2);
        float n = fbm(p + warp * 1.4, octaves);
        float cloud = smoothstep(0.32, 0.72, n);
        float3 shade = lerp(float3(0.58), float3(1.55, 1.5, 1.42), cloud);
        sky *= lerp(float3(1.0), shade, uFrame.skyGlow.w * smoothstep(0.0, 0.16, up));
    }
    return sky;
}

#include "veil.slang"

// ---- Environment surfaces ----------------------------------------------------------------------

float ggxSpecular(float3 N, float3 V, float3 L, float a2, float k, float nv)
{
    float3 H = normalize(L + V);
    float nh = saturate(dot(N, H));
    float nl = saturate(dot(N, L));
    float d = nh * nh * (a2 - 1.0) + 1.0;
    float D = a2 / (3.14159 * d * d);
    float vis = 0.25 / ((nv * (1.0 - k) + k) * (nl * (1.0 - k) + k) + 1e-4);
    return min(D * vis * nl, 8.0);
}

float schlick(float f0, float c)
{
    return f0 + (1.0 - f0) * pow(1.0 - saturate(c), 5.0);
}

float3 waterNormal(float2 p, float t);

float3 shadeSurface(VsOut i, float3 albedo, float3 orm, float3 N, float3 Ng, bool varied)
{
    float3 V = normalize(uFrame.cameraPos.xyz - i.worldPos);
    float ao = orm.r;
    float roughness = clamp(gDraw.roughness * orm.g, 0.05, 1.0);
    float metallic = saturate(gDraw.metallic * orm.b);

    // Large-scale variation, so no tile of stone or earth repeats across the arena. (Not on
    // things that walk through it.)
    float mid = 0.5;
    if (varied) {
        float broad = vnoise(i.worldPos * 0.23 + 3.7);
        mid = vnoise(i.worldPos * 1.1 + 11.0);
        albedo *= lerp(0.74, 1.24, broad * 0.65 + mid * 0.35);
        albedo = lerp(albedo, albedo * float3(1.08, 1.0, 0.88), smoothstep(0.55, 0.85, vnoise(i.worldPos * 0.41 + 29.0)) * 0.6);
    }

    // Damp soaks in (darker, glossier); where it stands, a film of ink covers the hollows
    // of the surface first (ao stands in for height).
    float wet = saturate(1.0 - i.color.a);
    float damp = smoothstep(0.05, 0.55, wet);
    float level = wet + (0.55 - ao) * 0.35 + (mid - 0.5) * 0.18;
    float pool = smoothstep(0.62, 0.72, level) * saturate(Ng.y * 6.0 - 4.6);
    albedo *= lerp(1.0, 0.5, damp);
    roughness = lerp(roughness, roughness * 0.6, damp);
    if (pool > 0.0) {
        N = normalize(lerp(N, waterNormal(i.worldPos.xz * 1.7, uFrame.cameraPos.w * 0.6), pool));
        albedo = lerp(albedo, float3(0.006, 0.007, 0.009), pool); // ink: the ground does not show through it
        roughness = lerp(roughness, 0.05, pool);
        ao = lerp(ao, 1.0, pool);
    }

    float f0s = lerp(0.04, 0.5, metallic);
    float3 diffuseColor = albedo * (1.0 - metallic);
    float3 specColor = lerp(float3(1.0), albedo * 2.0 + 0.1, metallic);
    float a = roughness * roughness;
    float a2 = a * a;
    float k = a * 0.5;
    float nv = saturate(dot(N, V)) + 1e-3;

    float3 lit = 0.0;
    // Sun.
    float3 L = normalize(-uFrame.lightDir.xyz);
    float wrap = uFrame.lightColor.w * 0.5;
    float shadow = shadowFactor(i.worldPos, Ng);
    float sun = saturate((dot(N, L) + wrap) / (1.0 + wrap)) * smoothstep(-0.12, 0.12, dot(Ng, L));
    float3 H = normalize(L + V);
    lit += uFrame.lightColor.rgb * shadow *
           (sun * diffuseColor + ggxSpecular(N, V, L, a2, k, nv) * schlick(f0s, dot(V, H)) * specColor * lerp(1.0, 0.12, damp) * lerp(1.0, 0.05, pool)); // the mist hides its disc
    // Fill: the brighter half of the overcast, no shadow (the AO passes ground it).
    float3 Lf = normalize(-uFrame.fillDir.xyz);
    float fill = saturate(dot(N, Lf) * 0.75 + 0.25);
    lit += uFrame.fillColor.rgb * ao * (fill * diffuseColor);

    // Sky and ground bounce.
    float hemi = N.y * 0.5 + 0.5;
    lit += lerp(uFrame.ambientGround.rgb, uFrame.ambientColor.rgb, hemi) * diffuseColor * ao;
    // Reflected sky: sharp on standing water, a broad sheen on rough stone.
    float3 R = reflect(-V, N);
    float3 env = roughness < 0.3 ? skyColor(normalize(float3(R.x, abs(R.y) + 0.02, R.z)), 3)
                                 : uFrame.fogColor.rgb * lerp(0.5, 1.0, saturate(R.y * 0.5 + 0.5));
    float gloss = 1.0 - roughness;
    f0s = lerp(f0s, 0.13, pool); // a little more mirror than water has, so puddles never read as holes
    float envF = f0s + (max(gloss, f0s) - f0s) * pow(1.0 - saturate(dot(N, V)), lerp(5.0, 2.6, pool));
    lit += env * envF * specColor * lerp(ao * ao, 1.0, pool) * lerp(0.6, 1.0, gloss);

    uint2 mask = lightMask(i);
    for (uint word = 0; word < 2; ++word) {
        for (uint bits = mask[word]; bits != 0u; bits &= bits - 1u) {
            PointLight pl = uFrame.pointLights[word * 32u + firstbitlow(bits)];
            float3 toL = pl.posRadius.xyz - i.worldPos;
            float d2 = dot(toL, toL);
            float range = pl.posRadius.w;
            if (d2 >= range * range) {
                continue;
            }
            float d = sqrt(d2);
            float3 Lp = toL / max(d, 1e-4);
            float window = saturate(1.0 - pow(d / range, 4.0));
            float3 radiance = pl.colorIntensity.rgb * pl.colorIntensity.w * window * window / (d2 + 1.0);
            float nl = saturate((dot(N, Lp) + wrap) / (1.0 + wrap));
            float3 Hp = normalize(Lp + V);
            lit += radiance * (nl * diffuseColor * lerp(ao, 1.0, 0.4) +
                               ggxSpecular(N, V, Lp, a2, k, nv) * schlick(f0s, dot(V, Hp)) * specColor);
        }
    }
    return lit;
}

// ---- Molten rock (Scoriath) ----------------------------------------------------------------------

// Black-body-ish: dull red, orange, and yellow only where it is really hot. h may exceed 1.
float3 lavaColor(float h)
{
    float3 c = lerp(float3(1.0, 0.045, 0.003), float3(1.0, 0.15, 0.012), smoothstep(0.15, 0.8, h));
    c = lerp(c, float3(1.0, 0.42, 0.08), smoothstep(0.8, 2.0, h));
    return c * h * h;
}

// ---- Burnt ground --------------------------------------------------------------------------------

float2 hash22(float2 c)
{
    return float2(hash31(float3(c, 3.0)), hash31(float3(c, 11.0)));
}

// Cracked slabs: x = distance to the nearest crack (in cells), yz = this slab's own random pair.
float3 slabs(float2 p)
{
    float2 c = floor(p);
    float2 f = p - c;
    float2 nearest = 0.0;
    float2 toNearest = 0.0;
    float best = 8.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            float2 g = float2(x, y);
            float2 r = g + 0.12 + 0.76 * hash22(c + g) - f;
            float d = dot(r, r);
            if (d < best) {
                best = d;
                nearest = g;
                toNearest = r;
            }
        }
    }
    float edge = 8.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            float2 g = nearest + float2(x, y);
            float2 r = g + 0.12 + 0.76 * hash22(c + g) - f;
            float2 apart = r - toNearest;
            if (dot(apart, apart) > 1e-4) {
                edge = min(edge, dot(0.5 * (toNearest + r), normalize(apart)));
            }
        }
    }
    return float3(edge, hash22(c + nearest + 31.0));
}

// Chars, cracks and melts the surface where something has burnt it. Returns the light it gives off.
float3 burnSurface(VsOut i, inout float3 albedo, inout float3 orm, inout float3 N, float3 Ng, inout float dry)
{
    float3 p = i.worldPos;
    float strongest = 0.0;
    float r = 9.0;
    float heat = 0.0;
    float left = 0.0;
    float seed = 0.0;
    float along = 0.0; // 1 on a track, 0 on a round mark
    float3 out_ = 0.0;
    int groups = int(uFrame.burnInfo.x + 0.5);
    for (int g = 0; g < groups; ++g) {
        float4 ball = uFrame.burnGroups[g];
        float3 toBall = p - ball.xyz;
        if (dot(toBall, toBall) > ball.w * ball.w) {
            continue;
        }
        for (int k = 0; k < kBurnGroupSize; ++k) {
            BurnMark m = uFrame.burnMarks[g * kBurnGroupSize + k];
            if (m.from.w <= 0.0) {
                continue;
            }
            float3 ab = m.to.xyz - m.from.xyz;
            float len2 = dot(ab, ab);
            float t = len2 > 1e-5 ? saturate(dot(p - m.from.xyz, ab) / len2) : 0.0;
            float3 d = p - (m.from.xyz + ab * t);
            float reach = length(d) / m.from.w;
            float charred = lerp(m.look.z, m.look.w, t);
            float weight = (kBurnReach - reach) * (0.2 + charred);
            if (charred > 0.0 && weight > strongest) {
                strongest = weight;
                r = reach;
                heat = lerp(m.look.x, m.look.y, t);
                left = charred;
                seed = m.to.w;
                along = len2 > 1e-5 ? 1.0 : 0.0;
                out_ = d / max(length(d), 1e-3);
            }
        }
    }
    if (strongest <= 0.0) {
        return 0.0;
    }
    float time = uFrame.cameraPos.w;
    float ragged = fbm(p * 2.1 + seed, 3) - 0.5;
    float grain = vnoise(p * 23.0);
    r += ragged * 0.85 + (1.0 - along) * (vnoise(out_ * 3.3 + seed) - 0.5) * 1.1 * saturate(r); // round marks throw rays
    r = max(r, 0.0);
    // It goes in patches: the stone shows through again here first, there last.
    float stays = smoothstep(-0.18, 0.18, left * 1.36 - 0.18 - (0.5 + ragged * 1.1) * 0.999);
    float burnt = smoothstep(1.08, 0.55, r) * stays;
    float ash = smoothstep(1.55, 1.05, r) * (1.0 - burnt) * stays;

    float3 side = abs(Ng);
    float2 q = side.y > 0.6 ? p.xz : side.x > side.z ? p.zy : p.xy;
    q += (float2(vnoise(p * 3.7), vnoise(p * 3.7 + 9.0)) - 0.5) * 0.22;
    float3 slab = slabs(q * 3.1);
    float gape = 0.115 * smoothstep(1.15, 0.15, r) + 0.012;
    float crack = smoothstep(gape, gape * 0.35, slab.x) * smoothstep(1.2, 0.8, r) * stays;
    float joint = smoothstep(0.30, 0.75, 1.0 - orm.r) * smoothstep(1.35, 0.6, r) * stays; // the paving's own hollows

    // The open melt down the middle closes over as it cools.
    float open_ = 0.66 * sqrt(saturate(heat));
    float melt = smoothstep(open_ + 0.05, open_ - 0.10, r + (slab.y - 0.5) * 0.34) * step(0.01, heat) * stays;
    float3 warp = float3(vnoise(p * 1.9 + float3(0, -time * 0.22, 0)), vnoise(p * 1.9 + float3(5.0, time * 0.17, 2.0)), 0.5);
    float flow = fbm(p * 2.7 + warp * 2.1 + float3(0, -time * 0.16, 0), 4);
    float seam = saturate(1.0 - abs(flow * 2.0 - 1.0) * lerp(6.5, 2.3, saturate(heat)));
    float melted = heat * (0.30 * heat + 1.25 * seam * seam + 0.45 * (vnoise(p * 9.0 + warp * 4.0) - 0.5));

    float glow = melt * max(melted, 0.0);
    float deep = pow(saturate(heat), 0.55);
    glow = max(glow, crack * deep * (1.25 - 0.55 * saturate(r)) * lerp(0.75, 1.1, grain));
    glow = max(glow, joint * deep * 0.85);

    float slope = exp(-pow((r - open_ - 0.02) / 0.10, 2.0)) - 0.55 * exp(-pow((r - open_ - 0.30) / 0.17, 2.0));
    float rim = saturate(burnt * 1.4);
    N = normalize(N - out_ * (slope * 0.75 * rim * step(0.02, open_)) +
                  (float3(slab.y, 0.5, slab.z) - 0.5) * (0.85 * burnt * (1.0 - melt))); // slabs lifted and tipped
    N = normalize(lerp(N, Ng + (float3(warp.x, 0.5, flow) - 0.5) * 1.1, melt));

    albedo = lerp(albedo, albedo * 0.10 + 0.006 + 0.010 * grain * slab.z, burnt * 0.95);
    albedo = lerp(albedo, albedo * 0.45 + float3(0.055, 0.052, 0.050) * grain, ash * 0.75);
    albedo *= 1.0 - 0.75 * crack;
    albedo = lerp(albedo, float3(0.018, 0.013, 0.012), melt);
    orm = lerp(orm, float3(orm.r, 0.95, 0.0), burnt);
    orm = lerp(orm, float3(1.0, 0.62, 0.0), melt);
    dry = saturate((burnt + ash) * 1.6);

    float3 lit = lavaColor(glow) * 1.9;
    return lit + float3(1.0, 0.13, 0.012) * (0.16 * heat * smoothstep(1.5, 0.3, r) * stays); // the stone itself, red hot
}

// Basalt plates over a molten core. Vertex colour: r = closeness to a plate's edge, g = 0 rock /
// 0.5 cloth / 1 core, b = depth down a crack's wall. The emissive map holds the lava's heat.
// Everything moves in the rest pose, so it creeps through him and never swims over him.
float3 shadeMolten(VsOut i, float3 N, float3 Ng, float3 orm)
{
    float t = uFrame.cameraPos.w;
    float3 p = i.restPos;
    i.color = saturate(i.color); // MSAA may sample just outside a triangle
    float core = saturate(i.color.g * 2.0 - 1.0);
    float rock = saturate(1.0 - i.color.g * 2.0);
    float wall = i.color.b;
    float3 warp = float3(vnoise(p * 2.6 + float3(0, -t * 0.10, 0)), vnoise(p * 2.6 + float3(7.0, t * 0.08, 3.0)), 0.5);
    float flow = fbm(p * 6.5 + warp * 2.2 + float3(0, t * 0.22, 0), 3);
    float pulse = 0.82 + 0.36 * vnoise(float3(p.y * 1.4 - t * 0.9, p.x * 0.8, t * 0.35)); // surges climb him

    float heat = uEmissive.Sample(i.uv).r * lerp(0.62, 1.38, flow) * pulse;
    heat += rock * pow(i.color.r, 5.0) * (1.0 - wall) * 0.30 * pulse;           // edges soak up the core's heat
    heat = lerp(heat, lerp(0.16, 0.95, wall * wall) * pulse, step(0.999, i.color.r) * saturate(wall * 8.0));

    // Where a crack flares up the melt behind it surges, and the lips of the plates glow with it.
    float surge = 0.0;
    for (int s = 0; s < int(uFrame.hotSpotInfo.x); ++s) {
        float3 d = p - uFrame.hotSpots[s].xyz;
        surge += uFrame.hotSpots[s].w * exp(-dot(d, d) * 95.0);
    }
    surge = min(surge, 1.4) * lerp(0.75, 1.2, vnoise(float3(p.xy * 9.0, t * 7.0)));
    heat = heat * (1.0 + 1.5 * surge) + rock * surge * (0.55 * pow(i.color.r, 3.0) + 0.05);

    float3 albedo = uBaseColor.Sample(i.uv).rgb;
    // The ultimate: he boils over. Melt wells out of the cracks, runs down over the plates and blisters.
    float boil = saturate(gDraw.metallic);
    orm.b = 0.0;
    if (boil > 0.01) {
        float3 run = float3(p.x * 6.0, p.y * 1.9 + t * 0.75, p.z * 6.0) + (warp - 0.5) * float3(2.6, 1.2, 2.6);
        float sheet = fbm(run, 3);
        float over = smoothstep(0.80 - 0.30 * boil, 0.86 - 0.24 * boil, sheet + 0.16 * saturate(heat)) * rock;
        float blister = pow(vnoise(p * 21.0 + float3(0, t * 1.1, t * 0.7)), 3.0) * pow(vnoise(p * 9.0 - float3(t * 0.5, 0, 0)), 1.5);
        float skin = saturate(1.0 - abs(fbm(run * 2.3 + warp, 2) * 2.0 - 1.0) * 2.6);
        heat = lerp(heat * (1.0 + 0.35 * boil), (0.17 + 0.62 * skin * skin + 1.5 * blister) * pulse, over * boil);
        albedo = lerp(albedo, float3(0.018, 0.013, 0.012), over * boil);
        N = normalize(lerp(N, normalize(N + (warp - 0.5) * 1.2 + (sheet - 0.5) * Ng), over * boil));
    }
    if (core > 0.5) {
        // Crust drifting on the melt: dark skins split by bright seams.
        float seam = 1.0 - abs(flow * 2.0 - 1.0) * 2.3;
        float cells = fbm(p * 17.0 + warp * 4.0 - float3(0, t * 0.35, 0), 2);
        heat = (0.10 + 0.95 * smoothstep(0.25, 1.0, seam) + 0.45 * (cells - 0.5) + 0.30 * boil) * pulse;
        albedo = float3(0.018, 0.013, 0.012);
        orm = float3(1.0, lerp(0.75, 0.35, saturate(heat)), 0.0);
    }

    i.color = float4(1.0);
    float3 lit = shadeSurface(i, albedo, orm, N, Ng, false);
    // His own fires sit centimetres from the rock and would bleach it: basalt stays darker than its lava.
    float kBasaltKnee = lerp(0.03, 0.010, boil);
    lit *= pow(kBasaltKnee / max(dot(lit, float3(0.3, 0.6, 0.1)), kBasaltKnee), 0.5);
    float3 V = normalize(uFrame.cameraPos.xyz - i.worldPos);
    // Just enough edge to hold his silhouette against dark ground; more when he burns.
    lit += gDraw.rim.rgb * gDraw.rim.w * pow(1.0 - saturate(dot(Ng, V)), 4.0);
    lit += lavaColor(heat) * gDraw.emissiveMapScale * 1.5;
    lit += gDraw.emissive.rgb * (0.035 + heat * 1.8); // hurt and ultimate flare out of the cracks
    return lit;
}

// Lava loose in the world: the same melt and crust, cooling as gDraw.emissive.w falls to 0. With gDraw.emissive.x the pattern
// rides on the piece (its uv, that many times finer) instead of hanging in the world.
float4 shadeLava(VsOut i, float3 N, bool pool)
{
    float t = uFrame.cameraPos.w;
    float hot = saturate(gDraw.emissive.w);
    float3 p = gDraw.emissive.x > 0.0 ? float3(i.uv * gDraw.emissive.x, 3.7) : i.worldPos * 1.5;
    float3 warp = float3(vnoise(p * 0.8 + float3(0, -t * 0.25, 0)), vnoise(p * 0.8 + float3(5.0, t * 0.2, 2.0)), 0.5);
    float flow = fbm(p + warp * 1.8 - float3(0, t * 0.35, 0), 4);
    float seam = saturate(1.0 - abs(flow * 2.0 - 1.0) * lerp(9.0, 1.9, hot));
    float heat = hot * (0.22 * hot + 1.25 * seam * seam + 0.5 * (fbm(p * 4.3 + warp * 3.0, 2) - 0.5));
    float alpha = gDraw.baseColor.a;
    if (pool) {
        float r = length(i.uv - 0.5) * 2.0 + (fbm(p * 1.6, 3) - 0.5) * 0.9;
        alpha *= smoothstep(1.0, 0.72, r);
        heat *= smoothstep(1.02, 0.6, r); // the rim cools first
        if (kBlendMode != 0 && alpha < 0.004) { // opaque: a discard would cost it early depth
            discard;
        }
    }
    i.color = float4(1.0);
    float3 bumped = normalize(N + (float3(warp.x, 0.5, flow) - 0.5) * 0.9);
    float3 lit = shadeSurface(i, float3(0.020, 0.015, 0.013), float3(1.0, 0.85, 0.0), bumped, N, false);
    return float4(lit + lavaColor(max(heat, 0.0)) * 1.9, alpha);
}

// ---- Procedural sprites (camera-facing quads, uv 0..1) -------------------------------------------

// Coverage and heat of a flame tongue: base at v = 1, tip at v = 0.
float2 flameShape(float2 uv, float seed, float t)
{
    float h = 1.0 - uv.y;
    float2 p = float2((uv.x - 0.5) * 2.0, h);
    float sway = (vnoise(float3(h * 1.7 - t * 1.5, seed, t * 0.7)) - 0.5) * 1.1 * h;
    p.x += sway;
    float n = fbm(float3(p.x * 2.4 + seed, h * 2.6 - t * 2.7, seed * 3.1 + t * 0.35), 3);
    float width = lerp(0.62, 0.05, pow(h, 0.8)) * smoothstep(-0.05, 0.12, h);
    float body = 1.0 - abs(p.x) / max(width, 1e-3);
    float v = body + (n - 0.5) * 1.9 * (0.35 + h);
    float cover = smoothstep(0.05, 0.55, v) * smoothstep(1.0, 0.7, h);
    float heat = saturate(v * 0.75 + (1.0 - h) * 0.45 - 0.15);
    return float2(cover, heat);
}

// ---- Ink -----------------------------------------------------------------------------------------
// The only liquid there is. Pools, Inkin, the fall, whatever is thrown up out of them and what the Imps spit all go
// through inkSurface(), so nothing can come out another colour. The rest only says how the liquid lies: InkBody.

struct InkBody {
    float3 N;
    float thin;  // 0 deep .. 1 a film in the air: the sky shows in it from every side, not only at a flat angle
    float alpha;
    float3 add;  // what glows or lies in it
};

// Near-black, and a mirror at a flat angle: what is seen of it is the mist over it, the low sun and fire.
// `dye`: what colours it, none in ink.
float3 inkSurface(VsOut i, float3 N, float thin, float3 dye)
{
    const float3 kBody = float3(0.006, 0.007, 0.009) + dye;
    const float3 kDepth = float3(0.0032, 0.0048, 0.0072); // the cold sheen that keeps it from reading as a hole
    const float kSpecPower = 61.0;
    const float kSpec = 0.226;
    float3 V = normalize(uFrame.cameraPos.xyz - i.worldPos);
    float3 L = normalize(-uFrame.lightDir.xyz);
    float wrap = uFrame.lightColor.w;
    float ndotl = dot(N, L);
    float shadow = shadowFactor(i.worldPos, N);
    float spec = pow(max(dot(N, normalize(L + V)), 0.0), kSpecPower) * kSpec * step(0.0, ndotl);
    float3 lit = uFrame.lightColor.rgb * (saturate((ndotl + wrap) / (1.0 + wrap)) * kBody + spec) * shadow;
    lit += lerp(uFrame.ambientGround.rgb, uFrame.ambientColor.rgb, N.y * 0.5 + 0.5) * kBody + kDepth;
    uint2 mask = lightMask(i);
    for (uint word = 0; word < 2; ++word) {
        for (uint bits = mask[word]; bits != 0u; bits &= bits - 1u) {
            PointLight pl = uFrame.pointLights[word * 32u + firstbitlow(bits)];
            float3 toL = pl.posRadius.xyz - i.worldPos;
            float d2 = dot(toL, toL);
            float range = pl.posRadius.w;
            if (d2 >= range * range) {
                continue;
            }
            float d = sqrt(d2);
            float3 Lp = toL / max(d, 1e-4);
            float window = saturate(1.0 - pow(d / range, 4.0));
            float nl = saturate((dot(N, Lp) + wrap) / (1.0 + wrap));
            float sp = pow(max(dot(N, normalize(Lp + V)), 0.0), kSpecPower) * kSpec;
            lit += pl.colorIntensity.rgb * (pl.colorIntensity.w * window * window / (d2 + 1.0)) * (nl * kBody + sp);
        }
    }
    // No environment map: it mirrors the mist (darker overhead, bright at the horizon) and the low sun as a glint.
    // What looks down, as only drops and falling ink do, mirrors the dark ground.
    float3 R = reflect(-V, N);
    float3 sky = skyColor(normalize(float3(R.x, abs(R.y) + 0.01, R.z)), 3) * (1.15 * lerp(0.35, 1.0, smoothstep(-0.7, 0.0, R.y)));
    if (thin > 0.0) { // a film, and ink with air in it, shows the sky on every side of it at once
        float3 across = skyColor(normalize(float3(-R.x, abs(R.y) + 0.01, -R.z)), 3) * 1.15;
        sky = lerp(sky, (sky + across) * 0.5, saturate(thin));
    }
    float glint = pow(saturate(dot(R, L)), 1200.0) * 0.9 * shadow;
    float F = 0.02 + 0.98 * pow(1.0 - saturate(dot(N, V)), 5.0);
    F = max(F, min(0.34 * thin, 0.75)); // more than 1: ink beaten up with air
    return lerp(lit, sky, F) + uFrame.lightColor.rgb * glint;
}

// A shape standing in still ink takes the ripples round it where it lies flat, so its foot shows no edge.
float3 inkRippled(float3 N, float2 at)
{
    float3 ripple = waterNormal(at, uFrame.cameraPos.w);
    return normalize(N + float3(ripple.x, 0.0, ripple.z) * smoothstep(0.5, 1.0, N.y));
}

// ---- The ink fall (the exit of Arena I)

// Seconds since the ink at `fallen` metres under the lip came over it. As kFallSpeed in ink_fx.cpp.
float inkFallen(float fallen)
{
    const float v0 = 1.8;
    const float g = 8.0;
    return (sqrt(v0 * v0 + 2.0 * g * max(fallen, 0.0)) - v0) / g;
}

// Tongues of ink falling ahead of the rest: each has a blunt head and drags a tail out behind it. 0..1.
// w: how far apart they come (m); rate: how many a second pass.
float inkTongues(float x, float f, float w, float rate, float seed)
{
    float c = x / w + 0.35 * sin(x * 1.3 / w + seed);
    float id = floor(c);
    float column = hash31(float3(id, seed, 1.0));
    float run = f * rate * (0.75 + 0.5 * column) + column * 37.0;
    float s = frac(run); // 1 at the head, the lowest of it
    float each = hash31(float3(id, floor(run), seed + 2.0));
    float u = c - id - 0.5 + (each - 0.5) * 0.36;
    float wide = 0.05 + 0.24 * s * (0.6 + 0.4 * each);
    float across = saturate(1.0 - u * u / (wide * wide));
    return across * across * s * smoothstep(1.0, 0.90, s) * smoothstep(0.10, 0.45, each);
}

// The falling sheet at q = (metres across, metres below the lip): x = its thickness 0..1, y = how much air it has taken in
// 0..1. The pattern is laid out in the time the ink has been falling, so everything on it speeds up and is drawn out on
// the way down. `far`: how much fine detail the distance leaves.
float2 inkSheet(float2 q, float time, float far)
{
    float f = inkFallen(q.y) - time;
    float down = saturate(q.y / 9.0);
    float x = q.x + (vnoise(float3(q.x * 0.45, f * 1.3, 3.0)) - 0.5) * 0.9 * down
                  + (vnoise(float3(q.x * 1.7, f * 2.6, 9.0)) - 0.5) * 0.30;
    float surge = vnoise(float3(q.x * 0.40 + 5.0, f * 1.7, 11.0));     // it comes in gulps
    float strand = vnoise(float3(x * 1.7, f * 1.9, 5.0));              // the ropes it falls apart into
    float cord = vnoise(float3(x * 4.6 + 40.0, f * 4.2, 15.0));
    float thread = lerp(vnoise(float3(x * 12.0, f * 7.0, 23.0)), 0.5, far); // fine runs over all of it
    float hair = lerp(vnoise(float3(x * 29.0, f * 13.0, 31.0)), 0.5, saturate(far * 2.5));
    float thick = surge * 0.24 + strand * 0.40 + cord * 0.22 + thread * 0.10 + hair * 0.04;
    float veil = saturate((cord * 0.45 + thread * 0.40 + hair * 0.15 - 0.34) * 2.2);
    return float2(thick, veil * saturate(surge * 0.9 + 0.35));
}

// Swells running out over Inkin from where it lands; q = (metres across, metres out).
float inkSwell(float2 q, float time)
{
    float near = exp(-max(q.y, 0.0) * 0.42);
    float wide = vnoise(float3(q.x * 0.5, q.y * 0.6 - time * 0.9, time * 0.2));
    float ring = sin(q.y * 4.2 - time * 4.6 + wide * 6.0);
    float cross_ = sin(q.x * 2.3 + q.y * 2.9 - time * 3.4 + wide * 8.0);
    float boil = vnoise(float3(q.x * 2.4, q.y * 2.4 - time * 2.6, time * 1.9));
    return (ring * 0.030 + cross_ * 0.020) * (0.15 + near) + boil * 0.17 * near * near;
}

// Vertex colour: r = solid (0 at the sides), g rises to 1 where it lands, b = which surface: the
// front sheet (0), the whole one behind it (0.5), ink that has crept onto the causeway (1, lying flat).
InkBody inkFallBody(VsOut i, float alpha)
{
    float2 q = i.uv;
    float time = uFrame.cameraPos.w;
    float solid = i.color.r;
    float landing = i.color.g;
    InkBody body;
    body.add = 0.0;
    if (i.color.b > 0.75) {
        // Seeping back over the stones, toward whoever comes: veins that run together into a pool.
        float2 w = q + (float2(vnoise(float3(q * 0.9, 2.0)), vnoise(float3(q * 0.9, 8.0))) - 0.5) * 1.5;
        float vein = min(abs(vnoise(float3(w * 0.75, 21.0)) - 0.5), abs(vnoise(float3(w * 1.7, 33.0)) - 0.5) * 1.5);
        float breath = 0.05 * sin(time * 0.7 - q.y * 0.9 + vnoise(float3(q * 0.4, 1.0)) * 6.0);
        float width = 0.085 * landing * landing + 0.05 * landing + breath * landing * 0.35; // the stones stay in sight
        float edge = smoothstep(width * 0.3, width, vein); // it stands proud of the stone, rounded at the rim
        body.alpha = alpha * smoothstep(width, width * 0.55, vein) * smoothstep(0.0, 0.10, landing) * solid;
        body.N = inkRippled(normalize(float3(0.0, 1.0, edge * 0.18)), i.worldPos.xz);
        body.thin = 0.0;
        return body;
    }
    float away = length(uFrame.cameraPos.xyz - i.worldPos);
    if (i.color.b > 0.12 && i.color.b < 0.37) { // the churn it lands in
        const float e = clamp(away * 0.0022, 0.02, 0.12);
        float h = inkSwell(q, time);
        float2 slope = float2(inkSwell(q + float2(e, 0.0), time) - h, inkSwell(q + float2(0.0, e), time) - h) / e;
        float strength = smoothstep(0.0, 0.35, landing) * solid; // it goes over into Inkin without a seam
        body.N = inkRippled(normalize(float3(-slope.x * strength, 1.0, -slope.y * strength)), i.worldPos.xz);
        // Beaten thin where it strikes, in patches that drift out and close.
        float patch_ = vnoise(float3(q.x * 2.6 + h * 5.0, q.y * 1.9 - time * 1.9, time * 0.8)) * 0.45 +
                       vnoise(float3(q.x * 7.5 + h * 9.0, q.y * 6.0 - time * 3.4, time * 1.7)) * 0.35 + vnoise(float3(q.x * 19.0, q.y * 15.0 - time * 7.0, time * 3.0)) * 0.20;
        float struck = smoothstep(0.55, 1.0, landing); // boiling right under it
        body.thin = smoothstep(0.62 - 0.40 * struck, 0.80 - 0.22 * struck, patch_ * (0.75 + 0.35 * landing)) * smoothstep(0.25, 0.85, landing) * (0.7 + 1.1 * struck);
        body.alpha = alpha;
        return body;
    }
    bool behind = i.color.b > 0.37;
    float far = saturate((away - 9.0) / 34.0);
    float ex = clamp(away * 0.0016, 0.012, 0.06);
    float ey = ex * 5.0; // drawn out: it changes slowly on its way down
    float2 sheet = inkSheet(q, time, far);
    float2 slope = float2(inkSheet(q + float2(ex, 0.0), time, far).x - sheet.x, inkSheet(q + float2(0.0, ey), time, far).x - sheet.x) / float2(ex, ey);
    float down = saturate(q.y / 9.0);
    // Whole at the lip; on the way down it tears between the ropes and frays at the sides. The sheet behind stays whole.
    float tear = (behind ? 0.02 : lerp(0.02, 0.36, smoothstep(0.05, 0.75, down))) + (1.0 - solid) * (0.45 + 0.35 * down);
    float cover = smoothstep(tear, tear + lerp(0.035, 0.07, far), sheet.x);
    float rim = 1.0 - smoothstep(tear, tear + 0.10, sheet.x); // surface tension rounds the torn edge
    float3 Ng = normalize(float3(i.normal.x, 0.0, max(abs(i.normal.z), 0.2)));
    body.N = normalize(Ng + float3(-slope.x * 0.34, slope.y * 0.30, 0.0) * lerp(1.0, 0.6, far));
    // Glass at the lip; it takes in air as it breaks up, so the palest of it is low down and at the head of each tongue.
    float f = inkFallen(q.y) - time;
    float tongues = max(inkTongues(q.x, f, 0.95, 1.5, 3.0), max(0.85 * inkTongues(q.x, f, 0.42, 2.3, 11.0), 0.7 * inkTongues(q.x, f, 0.19, 3.4, 19.0) * (1.0 - far)));
    float broken = smoothstep(0.04, 0.60, down);
    body.thin = (0.10 + broken * (0.60 * sheet.y + 1.9 * tongues + 0.30 * rim) + 0.70 * smoothstep(0.50, 1.0, down)) * (behind ? 0.55 : 1.0);
    body.alpha = alpha * cover * smoothstep(1.0, 0.90, landing + 0.10 * sheet.y); // it goes into the churn, not onto a line
    return body;
}

// ---- Sludge (what the Imps bring up) -------------------------------------------------------------

float smoothMin(float a, float b, float k)
{
    float h = max(k - abs(a - b), 0.0) / k;
    return min(a, b) - h * h * k * 0.25;
}

// Distance to a retched rope, metres: its head at 0, flying toward +z. shape = (tail, seed, head radius).
// Lumps strung on a thread that stretches, wobbles and lets go of the last of them.
float sludgeRope(float3 p, float3 shape, float t)
{
    float r = shape.z;
    float d = 1e3;
    [unroll]
    for (int k = 0; k < 8; ++k) {
        float s = float(k) / 7.0;
        float3 id = float3(float(k) * 3.7 + shape.y, t * 5.0, shape.y * 1.3);
        float2 sway = (float2(vnoise(id), vnoise(id + 11.0)) - 0.5) * r * (0.3 + 2.0 * s);
        float3 c = float3(sway, -shape.x * pow(s, 1.2));
        float lump = r * lerp(1.0, 0.30, s) * (0.62 + 0.65 * hash31(float3(float(k), floor(shape.y * 17.0), 3.0)));
        float3 q = p - c;
        q.z *= 0.72; // drawn out along its flight
        d = smoothMin(d, length(q) - (k == 0 ? r : lump), r * lerp(1.1, 0.55, s));
    }
    float along = clamp(p.z, -shape.x, 0.0);
    float cord = length(float3(p.xy, p.z - along)) - r * 0.20 * (1.0 + along / max(shape.x, 1e-3));
    d = smoothMin(d, cord, r * 0.5);
    return d + (vnoise(p * (1.9 / r) + float3(shape.y, 0.0, t * 6.0)) - 0.5) * r * 0.42;
}

// A length of gut wound into the rope, pinched along its way and dissolving toward the tail.
float sludgeGut(float3 p, float3 shape)
{
    float r = shape.z;
    float a = p.z * 11.0 + shape.y * 5.0 + 1.3 * sin(p.z * 5.0 + shape.y);
    float back = saturate(-p.z / max(shape.x, 1e-3));
    float2 c = float2(cos(a), sin(a)) * r * lerp(0.98, 0.42, back);
    float whole = smoothstep(1.0, 0.72, back) * smoothstep(r * 0.9, r * 0.2, p.z);
    float thick = r * lerp(0.31, 0.20, back) * (1.0 + 0.22 * sin(p.z * 62.0 + shape.y * 3.0));
    return (length(p.xy - c) - thick * whole + r * 0.35 * (1.0 - whole)) * 0.55;
}

float sludgeShot(float3 p, float3 shape, float t)
{
    return smoothMin(sludgeRope(p, shape, t), sludgeGut(p, shape), shape.z * 0.16);
}

// Ink, brought up out of an Imp: where it is thin, old blood shows.
InkBody sludgeBody(float3 N, float thin, float alpha)
{
    InkBody body;
    body.N = N;
    body.thin = 0.0;
    body.alpha = alpha;
    body.add = float3(0.030, 0.0035, 0.0025) * thin;
    return body;
}

InkBody sludgeRopeBody(inout VsOut i, float t)
{
    // Into the box's own frame, in metres. The model matrix is a turn times a scale per axis.
    float3 size = float3(length(gDraw.model._m00_m10_m20), length(gDraw.model._m01_m11_m21), length(gDraw.model._m02_m12_m22));
    float3x3 turn = float3x3(gDraw.model._m00_m10_m20 / size.x, gDraw.model._m01_m11_m21 / size.y, gDraw.model._m02_m12_m22 / size.z);
    float3 middle = gDraw.model._m03_m13_m23;
    float3 dir = normalize(i.worldPos - uFrame.cameraPos.xyz);
    float3 ro = mul(turn, i.worldPos - middle) - float3(0.0, 0.0, gDraw.rim.w);
    float3 rd = mul(turn, dir);
    float3 shape = float3(gDraw.rim.x, gDraw.rim.y, gDraw.rim.z);
    float far = length(size);
    float pixel = length(i.worldPos - uFrame.cameraPos.xyz) * 0.0009;
    float along = 0.0;
    float nearest = 1e3;
    float best = 0.0;
    [loop]
    for (int k = 0; k < 52 && along < far; ++k) {
        float d = sludgeShot(ro + rd * along, shape, t);
        if (d < nearest) {
            nearest = d;
            best = along;
        }
        if (d < pixel * 0.5) {
            break;
        }
        along += d * 0.75;
    }
    float cover = saturate(1.0 - (nearest - pixel * 0.5) / (pixel * 1.1)); // a hit is solid; only a near miss is thin
    if (cover < 0.01) {
        discard;
    }
    float3 p = ro + rd * best;
    float2 e = float2(max(pixel, 0.006), 0.0);
    float at = sludgeShot(p, shape, t);
    float3 n = normalize(float3(sludgeShot(p + e.xyy, shape, t), sludgeShot(p + e.yxy, shape, t), sludgeShot(p + e.yyx, shape, t)) - at);
    float3 N = mul(n, turn);
    i.worldPos += dir * best;
    float thin = pow(1.0 - saturate(dot(N, -dir)), 2.0);
    float raw = smoothstep(0.012, -0.012, sludgeGut(p, shape) - sludgeRope(p, shape, t)) *
                lerp(0.30, 1.0, smoothstep(0.30, 0.62, vnoise(p * 21.0 + shape.y))); // smeared with it
    float3 light = lerp(uFrame.ambientGround.rgb, uFrame.ambientColor.rgb, N.y * 0.5 + 0.5) +
                   uFrame.lightColor.rgb * saturate(dot(N, -uFrame.lightDir.xyz));
    InkBody body = sludgeBody(N, thin, cover);
    body.add += gDraw.baseColor.rgb * light * raw;
    return body;
}

// Height of a splat at q (-1..1 across the plane); it is there where this is above 0.
float sludgeSplat(float2 q, float seed, float spread, float run)
{
    if (q.y > 0.0) { // on a wall it creeps down in runnels
        q.y /= 1.0 + run * 1.6 * pow(vnoise(float3(q.x * 7.0, seed, 5.0)), 2.0);
    }
    float r = length(q);
    float2 a = q / max(r, 1e-3);
    float reach = 0.24 + 0.26 * vnoise(float3(a * 1.6, seed)) + 0.42 * pow(vnoise(float3(a * 4.2, seed + 7.0)), 3.0);
    float h = 1.0 - r / (reach * lerp(0.35, 1.0, spread));
    [unroll]
    for (int k = 0; k < 9; ++k) { // what it threw off
        float turn = hash31(float3(float(k), floor(seed * 13.0), 1.0)) * 6.2832;
        float far = (0.45 + 0.42 * hash31(float3(float(k), floor(seed * 13.0), 2.0))) * lerp(0.4, 1.0, spread);
        float size = 0.03 + 0.075 * pow(hash31(float3(float(k), floor(seed * 13.0), 3.0)), 2.0);
        float2 o = q - float2(cos(turn), sin(turn)) * far;
        float out_ = dot(o, float2(cos(turn), sin(turn)));
        o -= float2(cos(turn), sin(turn)) * out_ * 0.45; // longer the way it flew
        h = -smoothMin(-h, -(1.0 - length(o) / size) * 0.35, 0.22);
    }
    return h + (vnoise(float3(q * 9.0, seed)) - 0.5) * 0.16;
}

InkBody sludgeSplatBody(VsOut i)
{
    float2 q = i.restPos.xz * 2.0;
    float4 shape = gDraw.rim;
    float dry = shape.z * 1.1;
    float h = sludgeSplat(q, shape.x, shape.y, shape.w) - dry;
    float cover = smoothstep(0.0, max(0.05, fwidth(h)), h);
    if (cover < 0.01) {
        discard;
    }
    const float e = 0.025;
    float dome = sqrt(saturate(h));
    float2 slope = float2(sqrt(saturate(sludgeSplat(q + float2(e, 0.0), shape.x, shape.y, shape.w) - dry)) - dome,
                          sqrt(saturate(sludgeSplat(q + float2(0.0, e), shape.x, shape.y, shape.w) - dry)) - dome) / e;
    float3 X = normalize(gDraw.model._m00_m10_m20);
    float3 Z = normalize(gDraw.model._m02_m12_m22);
    float3 N = normalize(normalize(i.normal) - (X * slope.x + Z * slope.y) * 0.17);
    return sludgeBody(N, 1.0 - smoothstep(0.0, 0.35, h), cover * gDraw.baseColor.a);
}

// A sheet of ink thrown up round where something went in: gDraw.rim = (0, age 0..1, seed, 0), restPos.y = 0 at its foot .. 1.
// It is a film, not a wall: ragged along its lip, and it breaks up into threads and then into nothing.
InkBody inkFilmBody(VsOut i)
{
    float age = gDraw.rim.y;
    float seed = gDraw.rim.z;
    float h = saturate(i.restPos.y);
    float2 round_ = normalize(i.restPos.xz + 1e-5);
    float lobe = vnoise(float3(round_ * 3.4, seed));
    float finger = vnoise(float3(round_ * 9.0, seed + 7.0));
    float lip = 0.34 + 0.42 * lobe + 0.42 * finger * finger - h;
    float web = vnoise(float3(round_ * 6.5, h * 1.3 - age * 1.1 + seed)) * 0.62 + vnoise(float3(round_ * 17.0, h * 2.6 - age * 2.0 + seed)) * 0.38;
    float torn = web - (0.02 + 0.72 * age * sqrt(age) + 0.30 * h * age);
    float whole = min(lip * 1.6, torn);
    float w = max(fwidth(whole), 0.012);
    InkBody body;
    body.alpha = smoothstep(0.0, w, whole) * smoothstep(1.0, 0.85, age);
    if (body.alpha < 0.01) {
        discard;
    }
    float3 V = normalize(uFrame.cameraPos.xyz - i.worldPos);
    float3 N = normalize(i.normal);
    float3 bump = float3(vnoise(i.restPos * 7.0 + seed), vnoise(i.restPos * 7.0 + 13.0), vnoise(i.restPos * 7.0 + 29.0)) - 0.5;
    N = normalize(N + bump * 0.45);
    body.N = dot(N, V) < 0.0 ? -N : N;
    // It gathers into a bead along every edge: dark there, a film between.
    body.thin = 0.75 * smoothstep(0.02, 0.16, whole) * smoothstep(0.0, 0.25, h);
    body.add = 0.0;
    return body;
}

// A ripple running out over still ink: nothing stands up, the mirror only bends. gDraw.rim = (0, slope of its steepest side, 0, 0),
// restPos.xz = 1 at its crest. Where it is still, it is the ink under it to the last pixel.
InkBody inkRippleBody(VsOut i)
{
    float d = length(i.restPos.xz);
    float s = (d - 1.0) / 0.34;
    float envelope = saturate(1.0 - s * s);
    envelope *= envelope;
    float2 slope = i.restPos.xz / max(d, 1e-4) * (gDraw.rim.y * envelope * sin(s * 7.2 + 0.5));
    float3 still = waterNormal(i.worldPos.xz, uFrame.cameraPos.w);
    InkBody body;
    body.N = normalize(still + float3(slope.x, 0.0, slope.y));
    body.thin = 0.0;
    body.alpha = saturate(envelope * 3.0);
    body.add = 0.0;
    return body;
}

InkBody sludgeOrInkBody(inout VsOut i, float3 flesh)
{
    if (gDraw.metallic > 3.5) {
        return inkRippleBody(i);
    }
    if (gDraw.metallic > 2.5) {
        return inkFilmBody(i);
    }
    if (gDraw.metallic > 1.5) {
        return sludgeSplatBody(i);
    }
    if (gDraw.metallic > 0.5) {
        return sludgeRopeBody(i, uFrame.cameraPos.w);
    }
    float3 q = i.restPos * 5.0;
    float3 bump = float3(vnoise(q), vnoise(q + 13.0), vnoise(q + 29.0)) - 0.5;
    float3 N = normalize(i.normal);
    // Gut is rough, a drop is drawn smooth, and what lies flat has the ripples of the ink it lies in.
    N = flesh.r > 0.0 ? normalize(N + bump * 0.7) : inkRippled(normalize(N + bump * (0.18 * smoothstep(1.0, 0.8, N.y))), i.worldPos.xz);
    InkBody body;
    body.N = N;
    body.thin = gDraw.rim.x;
    body.alpha = 1.0;
    body.add = 0.0;
    if (flesh.r > 0.0) {
        float3 light = lerp(uFrame.ambientGround.rgb, uFrame.ambientColor.rgb, N.y * 0.5 + 0.5) +
                       uFrame.lightColor.rgb * saturate(dot(N, -uFrame.lightDir.xyz)) * shadowFactor(i.worldPos, N);
        float smear = smoothstep(0.35, 0.65, vnoise(i.restPos * 3.1 + 5.0)); // flesh, half covered in it
        body.add = flesh * light * lerp(0.35, 1.0, smear);
    }
    return body;
}

// One puff of burning gas: coverage and heat. Every puff curls on its own and scrolls upward through its
// quad, so a stream of them reads as one fire. age 0 (just lit) .. 1 (burnt out).
float2 fireShape(float2 uv, float seed, float t, float age)
{
    float2 p = float2((uv.x - 0.5) * 2.0, (0.5 - uv.y) * 2.0);
    float rim = smoothstep(1.0, 0.72, max(abs(p.x), abs(p.y))); // never reaches the quad's edge
    float3 q = float3(p.x * 1.5 + seed, p.y * 1.1 - t * 2.1, seed * 2.7 + t * 0.6);
    p += (float2(vnoise(q * 1.7), vnoise(q * 1.7 + float3(5.2, 1.3, 8.1))) - 0.5) * float2(0.95, 0.60) * (0.6 + 0.7 * age);
    float up = saturate(p.y * 0.5 + 0.5);
    float body = 1.0 - length(float2(p.x / lerp(0.74, 0.24, up), p.y * 0.95 + 0.05));
    float n = fbm(float3(p.x * 3.4 + seed * 3.1, p.y * 1.7 - t * 3.0, seed + t * 0.9), 4);
    float sheet = pow(saturate(1.0 - abs(n * 2.0 - 1.0) * 1.7), 1.5); // flame is thin sheets seen edge-on
    float burn = body * 1.15 + (n - 0.5) * 1.5 - lerp(-0.05, 0.75, age * age);
    float cover = smoothstep(0.0, 0.7, burn) * lerp(0.30, 1.0, sheet) * rim * (1.0 - age * age); // it thins to nothing
    float heat = saturate(burn * 0.85 + sheet * 0.45 - age * 0.55);
    return float2(cover, heat);
}

// One flame rooted in a crack (kMapLick): coverage and heat. It climbs out, wavers more the higher it gets,
// tears into shreds at the top and lets go of its root before it is gone.
float2 lickShape(float2 uv, float t)
{
    float seed = gDraw.emissive.w;
    float life = saturate(gDraw.metallic);
    float tall = gDraw.rim.y; // metres: turbulence has its own size, whatever the flame's
    float h = (1.0 - uv.y) * (1.0 + gDraw.rim.z) - gDraw.rim.z;
    float up = saturate(h);
    float2 m = float2((uv.x - 0.5) * 2.0, h);
    m.x -= gDraw.rim.x * up * up;
    float climb = h * tall * 5.0 - t * 8.0; // everything in it streams upward
    m.x += (vnoise(float3(seed, climb * 0.55, t * 0.9)) - 0.5) * 1.30 * up;
    m.x += (vnoise(float3(seed + 9.0, climb * 1.9, t * 1.7)) - 0.5) * 0.65 * sqrt(up);

    float reach = smoothstep(-0.10, 0.30, life) * lerp(1.0, 0.82, smoothstep(0.55, 1.0, life));
    float y = up / max(reach, 0.05);
    float width = (0.30 + 0.34 * smoothstep(0.0, 0.40, y)) * pow(saturate(1.0 - y), 0.65);
    float across = m.x / max(width, 0.015);
    float3 q = float3(m.x * (1.6 + 5.0 * tall) + seed * 3.1, climb * 1.5, seed + t * 1.1);
    q.x += (vnoise(q * float3(1.0, 1.7, 1.0) + 5.0) - 0.5) * 1.4;
    float n = fbm(q, 4);
    float sheet = pow(saturate(1.0 - abs(n * 2.0 - 1.0) * 2.1), 1.5); // thin sheets seen edge-on: clear in between
    float torn = lerp(0.08, 0.55, y) + 0.50 * smoothstep(0.50, 1.0, life);
    float burn = (1.0 - across * across) * 0.85 + (n - 0.5) * 3.0 * (0.45 + 0.55 * y) - torn;
    float loose = smoothstep(0.60, 1.0, life) * 0.75; // the last of it has left the rock
    burn -= 1.4 * smoothstep(loose + 0.12, loose - 0.12, h) * smoothstep(0.60, 0.72, life);

    float cover = smoothstep(0.0, 0.65, burn) * lerp(0.14, 1.0, sheet);
    cover *= lerp(0.45, 1.0, smoothstep(0.0, 0.30, h)); // clear gas where it leaves the crack
    cover *= smoothstep(-gDraw.rim.z, 0.05, h) * smoothstep(1.0, 0.80, abs(uv.x - 0.5) * 2.0) * smoothstep(1.0, 0.85, h);
    cover *= 1.0 - life * life * life;
    float heat = saturate(burn * 0.42 + sheet * 0.55 + 0.10 - 0.25 * y - 0.45 * smoothstep(0.45, 1.0, life));
    return float2(cover, heat);
}

// Dull red where it thins out, orange, and yellow only deep inside.
float3 fireColor(float heat)
{
    float3 fire = lerp(float3(0.42, 0.030, 0.003), float3(1.9, 0.36, 0.030), smoothstep(0.05, 0.50, heat));
    return lerp(fire, float3(4.6, 1.95, 0.42), smoothstep(0.50, 1.0, heat));
}

// Fire wrapped round something flying (kMapFireSheath): coverage and heat.
float2 sheathShape(VsOut i, float t)
{
    float seed = gDraw.emissive.w;
    float v = i.uv.y; // 0 nose .. 1 tail
    float turn = gDraw.rim.x * (v * 2.4 - t * 5.5) + seed;
    float2 a = normalize(i.restPos.xy + 1e-5);
    a = float2(a.x * cos(turn) - a.y * sin(turn), a.x * sin(turn) + a.y * cos(turn));
    // Long licks from nose to tail, so that from behind they stream outward and never close into rings.
    float3 q = float3(a * 2.7, v * 0.85 + t * -4.5 + seed);
    q += (float3(vnoise(q * 1.3 + 4.0), vnoise(q * 1.3 + 9.0), 0.5) - 0.5) * 1.3;
    float n = fbm(q, 4);
    float lick = vnoise(float3(a * 1.6, seed * 3.1 - t * 9.0)); // some sides burn long, others hardly
    float sheet = pow(saturate(1.0 - abs(n * 2.0 - 1.0) * 1.8), 1.4);
    float nv = abs(dot(normalize(i.normal), normalize(uFrame.cameraPos.xyz - i.worldPos)));
    float burn = 0.80 - v * gDraw.rim.y + (n - 0.5) * 2.4 + (lick - 0.5) * 1.5;
    float cover = smoothstep(0.0, 0.55, burn) * lerp(0.25, 1.0, sheet) * smoothstep(0.02, 0.45, nv);
    return float2(cover, saturate(burn * 0.60 + sheet * 0.55 - v * 0.35));
}

// The burning wake of a shot (kMapFireTrail): coverage and heat.
float2 trailShape(float2 uv, float t)
{
    float seed = gDraw.emissive.w;
    float age = saturate(lerp(gDraw.metallic, gDraw.roughness, uv.y));
    float s = lerp(gDraw.rim.x, gDraw.rim.y, uv.y);
    float x = (uv.x - 0.5) * 2.0 / max(lerp(gDraw.rim.z, gDraw.rim.w, uv.y), 0.02);
    x += (vnoise(float3(s * 0.8, seed, t * 1.8)) - 0.5) * 0.7 * age; // it wanders as it dies
    float3 q = float3(x * 1.9 + seed, s * 2.1 + t * 3.0, seed * 1.7 + age * 1.6);
    q.x += (vnoise(q * float3(0.6, 1.3, 1.0) + 7.0) - 0.5) * 2.0;
    float n = fbm(q, 4);
    float sheet = pow(saturate(1.0 - abs(n * 2.0 - 1.0) * 1.9), 1.5);
    float burn = (1.0 - x * x) * 0.95 + (n - 0.5) * 3.2 - lerp(-0.10, 1.15, age); // it tears into licks, then shreds
    float cover = smoothstep(0.0, 0.55, burn) * lerp(0.22, 1.0, sheet) * smoothstep(1.0, 0.75, abs(x)) * (1.0 - age * age);
    return float2(cover, saturate(burn * 0.55 + sheet * 0.55 - age * 0.55));
}

// The air a fast blade has just cut (kMapSlash): coverage, and how much of it is the bright line of the edge.
float2 slashShape(float2 uv)
{
    float seed = gDraw.rim.x;
    float s = uv.y * gDraw.rim.y;
    float u = uv.x;
    float age = saturate(lerp(gDraw.metallic, gDraw.roughness, uv.y));
    float lines = vnoise(float3(u * 38.0 + seed, s * 0.40, seed)) * 0.55 + vnoise(float3(u * 13.0 - seed, s * 0.22, seed + 4.0)) * 0.60;
    lines = smoothstep(0.42, 0.88, lines);
    float shut = lerp(-0.35, 1.0, age); // the air closes behind it, from the haft out
    float left = 1.0 - age;
    float air = smoothstep(shut, shut + 0.55, u) * (0.22 + 0.78 * lines) * left;
    float at = (0.955 - u) / lerp(0.020, 0.008, age);
    float edge = exp(-at * at) * left * lerp(0.55, 1.0, vnoise(float3(s * 1.3, seed * 3.0, u * 9.0)));
    float glow = exp(-saturate(0.955 - u) * 13.0) * left * 0.45;
    float ends = smoothstep(0.0, 0.10, u) * smoothstep(1.0, 0.975, u) * smoothstep(0.0, 0.10, uv.y) * smoothstep(1.0, 0.985, uv.y);
    return float2(saturate(air * 0.95 + glow + edge) * ends, saturate(edge + glow * 0.8));
}

float mistShape(float2 uv, float seed, float t)
{
    float2 c = (uv - 0.5) * 2.0;
    float n = fbm(float3(uv.x * 2.2 + t * 0.045 + seed, uv.y * 1.5 - t * 0.02, seed * 1.7 + t * 0.03), 4);
    float edge = saturate(1.0 - c.x * c.x) * smoothstep(1.0, 0.25, abs(c.y + 0.15));
    return smoothstep(0.34, 0.86, n) * edge * edge;
}

// ---- The barrier (kMapBarrier) ----------------------------------------------------------------------

// Broken plates: x = distance to the nearest gap between two, y = which plate (0..1).
float2 plates(float3 p)
{
    float3 c = floor(p);
    float3 f = p - c;
    float near1 = 8.0;
    float near2 = 8.0;
    float id = 0.0;
    [unroll]
    for (int z = -1; z <= 1; ++z) {
        [unroll]
        for (int y = -1; y <= 1; ++y) {
            [unroll]
            for (int x = -1; x <= 1; ++x) {
                float3 o = float3(x, y, z);
                uint h = uint(hash31(c + o) * 16777216.0);
                float3 q = o + 0.12 + 0.76 * float3(h & 255u, (h >> 8) & 255u, (h >> 16) & 255u) / 255.0 - f;
                float d = dot(q, q);
                if (d < near1) {
                    near2 = near1;
                    near1 = d;
                    id = float(h & 0xFFFFu) / 65536.0;
                } else {
                    near2 = min(near2, d);
                }
            }
        }
    }
    return float2(sqrt(near2) - sqrt(near1), frac(id * 57.31));
}

// 1 in the middle of a ripple running out from a blow; `spot` gets the glow where it landed.
float ripple(float3 d, float4 hit, inout float spot)
{
    if (hit.w >= 1.0) {
        return 0.0;
    }
    float angle = acos(clamp(dot(d, hit.xyz), -1.0, 1.0));
    float left = (1.0 - hit.w) * (1.0 - hit.w);
    spot += exp(-angle * angle * 11.0) * left * left * 1.5;
    float ring = (angle - 2.3 * pow(hit.w, 0.75)) / 0.13;
    return exp(-ring * ring) * left;
}

float4 shadeBarrier(VsOut i, float t)
{
    float side = i.uv.x;
    float3 z = gDraw.model._m02_m12_m22;
    float3 middle = gDraw.model._m03_m13_m23 - z * side;
    float radius = length(z);
    float3 d = normalize(i.worldPos - middle);
    float3 toEye = uFrame.cameraPos.xyz - i.worldPos;
    float dist = length(toEye);
    float nv = abs(dot(d, toEye / dist));
    float above = i.worldPos.y - gDraw.metallic;
    if (above < -0.03) {
        discard; // it stands on the ground
    }
    float raise = gDraw.baseColor.r;
    float burnt = gDraw.baseColor.g;
    float burst = gDraw.baseColor.b;
    float seed = gDraw.baseColor.a;
    float weak = 1.0 - saturate(gDraw.roughness);

    float turn = t * 0.13 + seed;
    float3 p = float3(d.x * cos(turn) - d.z * sin(turn), d.y, d.x * sin(turn) + d.z * cos(turn));
    float3 warp = float3(vnoise(p * 3.1 + seed), vnoise(p * 3.1 + 7.0), vnoise(p * 3.1 + 13.0)) - 0.5;
    float2 cell = plates(p * 3.3 + warp * 0.55 + seed);
    float blur = min(fwidth(cell.x), 0.2); // cracks thinner than a pixel, near the outline, fade instead of crawling
    float ragged = fbm(p * 4.3 + seed + 31.0, 3);
    float height = saturate(above / max(middle.y + radius - gDraw.metallic, 0.1));

    // What there is of it: it burns up from the ground, burns away from the crown, or goes plate by plate.
    float whole = 1.0;
    float lip = 0.0;
    if (raise < 1.0) {
        float gap = raise * 1.35 - 0.17 - (height + (ragged - 0.5) * 0.55);
        whole *= smoothstep(0.0, 0.03, gap);
        lip += exp(-max(gap, 0.0) * 13.0) * step(0.0, gap);
    }
    if (burnt > 0.0) {
        float gap = (1.0 - height) * 0.50 + (ragged - 0.5) * 1.15 + 0.27 + 0.10 * smoothstep(0.0, 0.35, cell.x) - (burnt * 1.45 - 0.12); // cracks first
        whole *= smoothstep(0.0, 0.025, gap);
        lip += exp(-max(gap, 0.0) * 17.0) * step(0.0, gap) * smoothstep(0.0, 0.08, burnt);
    }
    if (burst > 0.0) {
        float gap = cell.x - 0.34 * burst; // the plates shrink from each other, their rims still hot
        whole *= step(burst * 1.15, 0.12 + 0.88 * cell.y) * smoothstep(0.0, 0.03, gap);
        lip += 0.9 * exp(-max(gap, 0.0) * 22.0) * (1.0 - burst);
    }
    if (whole < 0.004) {
        discard;
    }

    float spot = 0.0;
    float wave = ripple(d, gDraw.emissive, spot) + ripple(d, gDraw.rim, spot);
    float struck = wave + spot;

    // Clear glass face-on; toward its outline the skin is seen edge-on and everything in it adds up.
    float edge = pow(1.0 - nv, 2.2);
    float outline = pow(1.0 - nv, 5.0);
    float open_ = 0.030 + 0.050 * weak + 0.05 * spot;
    float seam = smoothstep(open_ + blur, open_ * 0.25, cell.x) * open_ / (open_ + 0.7 * blur);
    float halo = exp(-cell.x * 15.0);
    float flow = fbm(p * float3(3.4, 2.1, 3.4) + warp * 1.6 - float3(0.0, t * 0.75, 0.0), 4);
    float vein = pow(saturate(1.0 - abs(flow * 2.0 - 1.0) * 2.6), 2.0); // melt running up through the glass
    float foot = exp(-above * 11.0);

    float heat = seam * (0.10 + 0.75 * edge + 0.55 * weak * (0.4 + edge) + 1.6 * struck) + halo * (0.16 * edge + 0.75 * struck);
    heat += vein * (0.05 + 0.85 * edge + 0.9 * struck) + outline * 0.30 + wave * 0.16;
    heat += foot * (0.35 + 0.65 * vein) + lip * (1.0 + 0.6 * vein);
    heat += burst > 0.0 ? (seam + 0.35 * halo) * 2.2 * exp(-burst * 3.0) : 0.0;

    // Some of the plates are crust, not glass: near the outline, or where it has just been struck.
    float crust = step(0.56, cell.y) * smoothstep(0.02, 0.09, cell.x) * saturate(smoothstep(0.40, 0.52, 1.0 - nv) * 0.80 + 0.75 * spot + 0.7 * saturate(burst * 9.0));
    float grain = vnoise(p * 31.0);
    float3 rock = float3(0.020, 0.016, 0.015) * (0.6 + 0.9 * grain) +
                  uFrame.ambientColor.rgb * 0.05 * saturate(d.y * 0.5 + 0.6) + lavaColor(0.30 * halo + 0.45 * struck);

    // Never between him and what he aims at: open round the middle of the picture.
    float2 screen = float2(24.0 / uFrame.clusterParams.x, 14.0 / uFrame.clusterParams.y);
    float off = length((i.pos.xy - 0.5 * screen) / screen.y);
    float see = lerp(0.10, 1.0, smoothstep(0.035, 0.20, off));
    see *= smoothstep(0.35, 1.6, dist); // nor across the lens when a wall pushes the camera in
    see *= side < 0.0 ? 0.50 : 1.0;    // the far side, through him and the glass
    see *= smoothstep(0.03, 0.17, nv); // the ball's own edge is made of straight pieces: gone before it shows

    float glow = saturate(heat * 1.15) * see * whole;
    float solid = crust * see * whole * (1.0 - 0.6 * burnt);
    float tint = (0.035 + 0.16 * edge) * see * whole;
    float a = 1.0 - (1.0 - glow) * (1.0 - solid) * (1.0 - tint);
    if (a < 0.003) {
        discard;
    }
    float3 smoke = float3(0.050, 0.020, 0.010);
    float3 fire = lavaColor(min(heat, 1.5)) * 1.7;
    float3 c = lerp(lerp(smoke, rock, solid / max(solid + tint, 1e-4)), fire, saturate(glow / a));
    return float4(lerp(c, mistColor(i.worldPos, fogFactor(i.worldPos)), fogFactor(i.worldPos)), a);
}

#include "comb.slang"

float4 shadePixel(VsOut i)
{
    float4 albedo = i.color;
    uint mapFlags = (uint(gDraw.mapFlags + 0.5) & kFlagMask) | kFlagSet;
    float time = uFrame.cameraPos.w;
    float3 emissive = gDraw.emissive.rgb;
    if ((mapFlags & 128u) != 0u) {
        return float4(skyColor(normalize(i.worldPos - uFrame.cameraPos.xyz), 5), 1.0);
    }
    if ((mapFlags & 16u) != 0u) {
        float r = length(i.uv - 0.5) * 2.0;
        float core = saturate(1.0 - r);
        albedo.a *= core * core * (3.0 - 2.0 * core);
        albedo.a *= smoothstep(0.7, 2.6, length(uFrame.cameraPos.xyz - i.worldPos)); // no blobs on the lens
    }
    if ((mapFlags & 32u) != 0u) {
        float2 f = flameShape(i.uv, gDraw.emissive.w, time);
        float3 hot = lerp(float3(1.0, 0.16, 0.02), float3(1.0, 0.72, 0.28), smoothstep(0.25, 0.95, f.y));
        albedo.rgb = 0.0;
        emissive = emissive * hot * lerp(0.45, 1.7, f.y);
        albedo.a *= f.x;
    }
    if ((mapFlags & 4096u) != 0u) {
        float2 f = fireShape(i.uv, gDraw.emissive.w, time, saturate(gDraw.metallic));
        float a = f.x * gDraw.baseColor.a * smoothstep(0.5, 1.6, length(uFrame.cameraPos.xyz - i.worldPos));
        if (kBlendMode != 0 && a < 0.003) {
            discard;
        }
        return float4(fireColor(f.y) * emissive * (1.0 - fogFactor(i.worldPos)), a);
    }
    if ((mapFlags & 131072u) != 0u) {
        return shadeBarrier(i, time);
    }
    if ((mapFlags & 262144u) != 0u) {
        float2 f = lickShape(i.uv, time);
        float a = f.x * gDraw.baseColor.a;
        if (kBlendMode != 0 && a < 0.003) {
            discard;
        }
        return float4(fireColor(f.y) * emissive * (1.0 - fogFactor(i.worldPos)), a);
    }
    if ((mapFlags & (16384u | 32768u)) != 0u) {
        float2 f = (mapFlags & 16384u) != 0u ? sheathShape(i, time) : trailShape(i.uv, time);
        float a = f.x * gDraw.baseColor.a * smoothstep(0.5, 1.6, length(uFrame.cameraPos.xyz - i.worldPos));
        if (kBlendMode != 0 && a < 0.003) {
            discard;
        }
        return float4(fireColor(f.y) * emissive * (1.0 - fogFactor(i.worldPos)), a);
    }
    if ((mapFlags & 2097152u) != 0u) {
        float2 f = slashShape(i.uv);
        float a = f.x * gDraw.baseColor.a * smoothstep(0.7, 2.2, length(uFrame.cameraPos.xyz - i.worldPos));
        if (kBlendMode != 0 && a < 0.003) {
            discard;
        }
        float3 air = lerp(uFrame.fogColor.rgb * 1.7 + 0.16, gDraw.baseColor.rgb * gDraw.rim.z, f.y);
        float fog = fogFactor(i.worldPos);
        return float4(lerp(air, mistColor(i.worldPos, fog), fog), a);
    }
    if ((mapFlags & 64u) != 0u) {
        // Fades out as the camera nears it, so no card ever slices across the view.
        float dist = length(uFrame.cameraPos.xyz - i.worldPos);
        albedo.a *= mistShape(i.uv, gDraw.emissive.w, time) * smoothstep(1.5, 7.0, dist);
        emissive = 0.0;
        if (kBlendMode != 0 && albedo.a < 0.003) {
            discard;
        }
        float3 mist = uFrame.fogColor.rgb * gDraw.baseColor.rgb;
        uint2 mask = lightMask(i);
        for (uint word = 0; word < 2; ++word) { // fire warms it
            for (uint bits = mask[word]; bits != 0u; bits &= bits - 1u) {
                PointLight pl = uFrame.pointLights[word * 32u + firstbitlow(bits)];
                float d = length(pl.posRadius.xyz - i.worldPos);
                float window = saturate(1.0 - d / pl.posRadius.w);
                mist += pl.colorIntensity.rgb * pl.colorIntensity.w * window * window * 0.02 * (1.0 - gDraw.emissive.x); // soot takes none
            }
        }
        return float4(lerp(mist, mistColor(i.worldPos, fogFactor(i.worldPos)), fogFactor(i.worldPos)), albedo.a);
    }
    if ((mapFlags & 8388608u) != 0u) {
        float4 storm = shadeTornado(i, time);
        float far = fogFactor(i.worldPos) * 0.75; // it is bigger than the haze
        return float4(lerp(storm.rgb, mistColor(i.worldPos, far), far), storm.a);
    }
    float fog = fogFactor(i.worldPos);
    if ((mapFlags & 4194304u) != 0u) {
        float3 glow;
        float3 skin = fleshSurface(i, time, glow) + glow + emissive;
        return float4(lerp(skin, mistColor(i.worldPos, fog), fog), 1.0);
    }
    // What is painted black is a hole in the rock: the mist stays outside, or it would show as a flat grey wall.
    // From afar it lies in the mist as everything does.
    float paint = max(albedo.r, max(albedo.g, albedo.b));
    if ((mapFlags & 8u) != 0u || ((mapFlags & 52u) == 0u && paint == 0.0)) {
        fog *= 1.0 - 0.7 * smoothstep(0.10, 0.02, paint) * smoothstep(48.0, 14.0, distance(i.worldPos, uFrame.cameraPos.xyz));
    }
    if ((mapFlags & 1u) != 0u) {
        albedo *= uBaseColor.Sample(i.uv);
    }

    // Additive: unlit glow (VFX). Fades out with fog instead of turning fog-coloured.
    // rim.w blends towards an edge-only (fresnel) glow, e.g. shells and auras.
    if (kBlendMode == 2) {
        float3 glow = albedo.rgb + emissive;
        if (gDraw.rim.w > 0.0) {
            float3 Ng = normalize(i.normal);
            float3 Vg = normalize(uFrame.cameraPos.xyz - i.worldPos);
            float edge = pow(1.0 - saturate(abs(dot(Ng, Vg))), 2.5) * 2.0;
            glow *= lerp(1.0, edge, saturate(gDraw.rim.w));
        }
        return float4(glow * (1.0 - fog), albedo.a);
    }

    // glTF ORM: occlusion, roughness, metallic, each multiplying the factor (default texture is
    // white -> no change).
    float3 orm = uOrm.Sample(i.uv).rgb;
    float metallic = gDraw.metallic * orm.b;
    float roughness = gDraw.roughness * orm.g;
    float ao = orm.r;

    float3 N = normalize(i.normal);
    if ((mapFlags & 2u) != 0u) {
        float3 T = normalize(i.tangent - N * dot(N, i.tangent));
        float3 B = cross(N, T) * i.tangentW;
        float3 nTex = uNormalMap.Sample(i.uv).xyz * 2.0 - 1.0;
        N = normalize(T * nTex.x + B * nTex.y + N * nTex.z);
    }
    if ((mapFlags & 8u) != 0u) {
        float3 Ng = normalize(i.normal);
        float dry = 0.0;
        float3 burning = uFrame.burnInfo.x > 0.0 ? burnSurface(i, albedo.rgb, orm, N, Ng, dry) : float3(0.0);
        i.color.a = lerp(i.color.a, 1.0, dry);
        float3 surface = shadeSurface(i, albedo.rgb, orm, N, Ng, true) + burning;
        surface += emissive + uEmissive.Sample(i.uv).rgb * gDraw.emissiveMapScale;
        return float4(lerp(surface, mistColor(i.worldPos, fog), fog), 1.0);
    }
    if ((mapFlags & 3072u) != 0u) {
        float4 lava = shadeLava(i, normalize(i.normal), (mapFlags & 2048u) != 0u);
        return float4(lerp(lava.rgb, mistColor(i.worldPos, fog), fog), lava.a);
    }
    if ((mapFlags & 512u) != 0u) {
        float3 molten = shadeMolten(i, N, normalize(i.normal), orm);
        return float4(lerp(molten, mistColor(i.worldPos, fog), fog), 1.0);
    }
    if ((mapFlags & (4u | 256u | 65536u)) != 0u) { // ink, however it lies
        InkBody ink;
        float3 dye = 0.0;
        if ((mapFlags & 65536u) != 0u) {
            dye = abs(gDraw.metallic - 2.0) < 0.5 ? gDraw.baseColor.rgb : 0.0;
            ink = sludgeOrInkBody(i, albedo.rgb);
        } else if ((mapFlags & 256u) != 0u) {
            ink = inkFallBody(i, albedo.a);
        } else {
            ink.N = waterNormal(i.worldPos.xz, uFrame.cameraPos.w);
            ink.thin = 0.0;
            ink.alpha = albedo.a;
            ink.add = emissive;
        }
        return float4(lerp(inkSurface(i, ink.N, ink.thin, dye) + ink.add, mistColor(i.worldPos, fog), fog), ink.alpha);
    }
    float3 V = normalize(uFrame.cameraPos.xyz - i.worldPos);
    float specPower = lerp(8.0, 64.0, 1.0 - roughness);
    float specScale = lerp(0.04, 0.35, metallic);

    // Sun: wrapped diffuse + Blinn-Phong, shadowed.
    float3 L = normalize(-uFrame.lightDir.xyz);
    float wrap = uFrame.lightColor.w;
    float ndotl = dot(N, L);
    float shadow = shadowFactor(i.worldPos, N);
    float diffuse = saturate((ndotl + wrap) / (1.0 + wrap));
    float3 H = normalize(L + V);
    float spec = pow(max(dot(N, H), 0.0), specPower) * specScale * step(0.0, ndotl);
    float3 direct = uFrame.lightColor.rgb * (diffuse * albedo.rgb + spec) * shadow;

    // Hemisphere ambient.
    float hemi = N.y * 0.5 + 0.5;
    float3 ambient = lerp(uFrame.ambientGround.rgb, uFrame.ambientColor.rgb, hemi) * albedo.rgb * ao;

    // Point lights: smooth windowed inverse-square.
    float3 points = 0.0;
    uint2 mask = lightMask(i);
    for (uint word = 0; word < 2; ++word) {
        for (uint bits = mask[word]; bits != 0u; bits &= bits - 1u) {
            PointLight pl = uFrame.pointLights[word * 32u + firstbitlow(bits)];
            float3 toL = pl.posRadius.xyz - i.worldPos;
            float d2 = dot(toL, toL);
            float range = pl.posRadius.w;
            if (d2 >= range * range) {
                continue;
            }
            float d = sqrt(d2);
            float3 Lp = toL / max(d, 1e-4);
            float window = saturate(1.0 - pow(d / range, 4.0));
            float atten = window * window / (d2 + 1.0);
            float3 radiance = pl.colorIntensity.rgb * pl.colorIntensity.w * atten;
            float nl = saturate((dot(N, Lp) + wrap) / (1.0 + wrap));
            float3 Hp = normalize(Lp + V);
            float sp = pow(max(dot(N, Hp), 0.0), specPower) * specScale;
            points += radiance * (nl * albedo.rgb + sp);
        }
    }

    // Rim light keeps dark silhouettes readable against dark ground.
    float fresnel = pow(1.0 - saturate(dot(N, V)), 3.0);
    float3 rim = gDraw.rim.rgb * gDraw.rim.w * fresnel;

    float3 lit = direct + ambient + points + rim;
    lit += emissive + uEmissive.Sample(i.uv).rgb * gDraw.emissiveMapScale;
    lit = lerp(lit, mistColor(i.worldPos, fog), fog);
    return float4(lit, albedo.a);
}

[shader("fragment")]
float4 fragmentMain(VsOut i) : SV_Target
{
    gDraw = uDraws[i.draw];
    uint mapFlags = (uint(gDraw.mapFlags + 0.5) & kFlagMask) | kFlagSet;
    bool sky = (mapFlags & 128u) != 0u;
    bool veiled = kMasked || sky || (mapFlags & 524288u) != 0u;
    VeilView veil;
    veil.vale = false;
    veil.edge = -1.0;
    veil.haze = 0.0;
    if (!sky && min(uFrame.cameraPos.z, i.worldPos.z) > uFrame.veil.y) {
        veiled = false; // it stands on the viewer's side of the wall
    }
    if (veiled) {
        veil = veilView(i.pos.xy, !sky && max(uFrame.cameraPos.z, i.worldPos.z) < uFrame.veil.y);
        if (veil.vale) {
            if (!sky) {
                discard;
            }
            float3 rd = veilRay(i.pos.xy);
            return float4(valeThroughMist(veilIllusion(valeSky(rd), veil, rd), rd), 1.0);
        }
    }
    float4 color = shadePixel(i); // called once: the compiler copies all of it in here
    if (veiled) {
        color.rgb = kBlendMode == 2 ? color.rgb * (1.0 - veil.haze) : veilTruth(color.rgb, veil, veilRay(i.pos.xy));
    }
    return color;
}
