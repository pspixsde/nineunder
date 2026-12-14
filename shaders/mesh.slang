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

static const int kMaxPointLights = 32;

struct PointLight {
    float4 posRadius;      // xyz world position, w = range
    float4 colorIntensity; // rgb colour, w = intensity
};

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
    PointLight pointLights[kMaxPointLights];
};

struct PushConstants {
    float4x4 model;
    float4 baseColor;
    float metallic;
    float roughness;
    float mapFlags;         // bit 0: base colour map, bit 1: normal map, bit 2: procedural water
    float emissiveMapScale; // multiplier on the emissive texture
    float4 emissive; // rgb HDR (values > 1 bloom); w = joint-palette offset on skinned draws
    float4 rim;      // rgb tint, w = strength
};

// 0 = opaque, 1 = alpha blend, 2 = additive (unlit glow). Set per pipeline.
[vk::constant_id(0)] const int kBlendMode = 0;

[[vk::binding(0, 0)]] ConstantBuffer<FrameConstants> uFrame;
[[vk::binding(1, 0)]] Sampler2DShadow uShadowMap;
// global * inverseBind per joint for every skinned draw this frame; a draw's joints start at
// uPush.emissive.w.
[[vk::binding(2, 0)]] StructuredBuffer<float4x4> uJoints;
[[vk::push_constant]] ConstantBuffer<PushConstants> uPush;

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

struct VsShadowSkinIn {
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
};

VsOut transformVertex(float4x4 model, VsIn input)
{
    VsOut o;
    float4 world = mul(model, float4(input.position, 1.0));
    float3x3 normalMat = (float3x3)model;
    o.worldPos = world.xyz;
    o.normal = mul(normalMat, input.normal);
    o.tangent = mul(normalMat, input.tangent.xyz);
    o.tangentW = input.tangent.w;
    o.uv = input.uv;
    o.color = input.color * uPush.baseColor;
    o.pos = mul(uFrame.viewProj, world);
    return o;
}

// Model matrix with the vertex's blended joint transform applied first.
float4x4 skinnedModel(uint4 joints, float4 weights)
{
    uint base = uint(uPush.emissive.w + 0.5);
    float4x4 skin = uJoints[base + joints.x] * weights.x + uJoints[base + joints.y] * weights.y +
                    uJoints[base + joints.z] * weights.z + uJoints[base + joints.w] * weights.w;
    return mul(uPush.model, skin);
}

[shader("vertex")]
VsOut vertexMain(VsIn input)
{
    return transformVertex(uPush.model, input);
}

[shader("vertex")]
VsOut skinnedVertexMain(VsSkinIn input)
{
    VsIn v;
    v.position = input.position;
    v.normal = input.normal;
    v.uv = input.uv;
    v.color = input.color;
    v.tangent = input.tangent;
    return transformVertex(skinnedModel(input.joints, input.weights), v);
}

[shader("vertex")]
float4 shadowVertexMain(VsIn input) : SV_Position
{
    float4 world = mul(uPush.model, float4(input.position, 1.0));
    return mul(uFrame.lightViewProj, world);
}

[shader("vertex")]
float4 skinnedShadowVertexMain(VsShadowSkinIn input) : SV_Position
{
    float4 world = mul(skinnedModel(input.joints, input.weights), float4(input.position, 1.0));
    return mul(uFrame.lightViewProj, world);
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
    if (heightDensity > 0.0) {
        float falloff = max(uFrame.fogParams.y, 1e-4);
        float rdY = delta.y / max(dist, 1e-4);
        float base = heightDensity * exp(-falloff * (ro.y - uFrame.fogParams.z));
        float integral = abs(rdY) > 1e-4 ? (1.0 - exp(-falloff * rdY * dist)) / (falloff * rdY) : dist;
        optical += base * integral;
    }
    return min(1.0 - exp(-optical), uFrame.fogParams.w);
}

// Ripple normal for still water: a few drifting cosine waves in world space (y up).
float3 waterNormal(float2 p, float t)
{
    float2 g = float2(cos(p.x * 0.9 + t * 0.6), cos(p.y * 0.7 - t * 0.5)) * 0.5;
    g += float2(cos(dot(p, float2(1.7, 1.1)) - t * 0.9), cos(dot(p, float2(-1.3, 2.1)) + t * 0.7)) * 0.25;
    g += float2(cos(dot(p, float2(4.1, -3.3)) + t * 1.6), cos(dot(p, float2(3.7, 4.9)) - t * 1.3)) * 0.1;
    return normalize(float3(-g.x * 0.07, 1.0, -g.y * 0.07));
}

[shader("fragment")]
float4 fragmentMain(VsOut i) : SV_Target
{
    float4 albedo = i.color;
    uint mapFlags = uint(uPush.mapFlags + 0.5);
    if ((mapFlags & 1u) != 0u) {
        albedo *= uBaseColor.Sample(i.uv);
    }
    float fog = fogFactor(i.worldPos);

    // Additive: unlit glow (VFX). Fades out with fog instead of turning fog-coloured.
    // rim.w blends towards an edge-only (fresnel) glow, e.g. shells and auras.
    if (kBlendMode == 2) {
        float3 glow = albedo.rgb + uPush.emissive.rgb;
        if (uPush.rim.w > 0.0) {
            float3 Ng = normalize(i.normal);
            float3 Vg = normalize(uFrame.cameraPos.xyz - i.worldPos);
            float edge = pow(1.0 - saturate(abs(dot(Ng, Vg))), 2.5) * 2.0;
            glow *= lerp(1.0, edge, saturate(uPush.rim.w));
        }
        return float4(glow * (1.0 - fog), albedo.a);
    }

    // glTF ORM: occlusion, roughness, metallic, each multiplying the factor (default texture is
    // white -> no change).
    float3 orm = uOrm.Sample(i.uv).rgb;
    float metallic = uPush.metallic * orm.b;
    float roughness = uPush.roughness * orm.g;
    float ao = orm.r;

    float3 N = normalize(i.normal);
    if ((mapFlags & 2u) != 0u) {
        float3 T = normalize(i.tangent - N * dot(N, i.tangent));
        float3 B = cross(N, T) * i.tangentW;
        float3 nTex = uNormalMap.Sample(i.uv).xyz * 2.0 - 1.0;
        N = normalize(T * nTex.x + B * nTex.y + N * nTex.z);
    }
    bool water = (mapFlags & 4u) != 0u;
    if (water) {
        N = waterNormal(i.worldPos.xz, uFrame.cameraPos.w);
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
    int count = min(int(uFrame.ambientColor.w), kMaxPointLights);
    for (int li = 0; li < count; ++li) {
        PointLight pl = uFrame.pointLights[li];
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

    // Rim light keeps dark silhouettes readable against dark ground.
    float fresnel = pow(1.0 - saturate(dot(N, V)), 3.0);
    float3 rim = uPush.rim.rgb * uPush.rim.w * fresnel;

    float3 lit = direct + ambient + points + rim;
    lit += uPush.emissive.rgb + uEmissive.Sample(i.uv).rgb * uPush.emissiveMapScale;
    if (water) {
        // No environment map: reflect a mist gradient (darker overhead, fog-bright at the
        // horizon) and the low sun as a glint. The ripples break both up so the surface reads.
        float3 R = reflect(-V, N);
        float3 sky = uFrame.fogColor.rgb * lerp(1.35, 0.5, saturate(R.y * 3.0));
        float glint = pow(saturate(dot(R, L)), 1200.0) * 0.9 * shadow; // the low sun through the mist
        float F = 0.02 + 0.98 * pow(1.0 - saturate(dot(N, V)), 5.0);
        lit = lerp(lit, sky, F) + uFrame.lightColor.rgb * glint;
    }
    lit = lerp(lit, uFrame.fogColor.rgb, fog);
    return float4(lit, albedo.a);
}
