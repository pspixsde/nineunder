// Nine Under post-processing (Slang): bloom chain + final composite to the swapchain.
//
// Entry points:
//   fullscreenMain -> post.vert.spv           (fullscreen triangle)
//   downsampleMain -> bloom_down.frag.spv     (13-tap downsample, optional threshold prefilter)
//   upsampleMain   -> bloom_up.frag.spv       (3x3 tent upsample, blended additively)
//   compositeMain  -> composite.frag.spv      (exposure, bloom, ACES, grade, vignette, grain, sRGB)

struct PostPush {
    float4 p0;
    float4 p1;
    float4 p2;
    float4 p3;
};

[[vk::binding(0, 0)]] Sampler2D uSource;
[[vk::binding(1, 0)]] Sampler2D uBloom;
[[vk::push_constant]] ConstantBuffer<PostPush> uPost;

struct FsIn {
    float4 pos : SV_Position;
    [[vk::location(0)]] float2 uv : TEXCOORD0;
};

[shader("vertex")]
FsIn fullscreenMain(uint id : SV_VulkanVertexID)
{
    FsIn o;
    float2 uv = float2(float((id << 1) & 2), float(id & 2));
    o.pos = float4(uv * 2.0 - 1.0, 0.0, 1.0);
    o.uv = uv;
    return o;
}

float maxComponent(float3 c)
{
    return max(c.r, max(c.g, c.b));
}

// p0 = (srcTexel.xy, prefilter (0/1), threshold), p1 = (knee, clamp, 0, 0)
[shader("fragment")]
float4 downsampleMain(FsIn i) : SV_Target
{
    float2 t = uPost.p0.xy;
    float2 uv = i.uv;
    float3 a = uSource.Sample(uv + t * float2(-2, -2)).rgb;
    float3 b = uSource.Sample(uv + t * float2(0, -2)).rgb;
    float3 c = uSource.Sample(uv + t * float2(2, -2)).rgb;
    float3 d = uSource.Sample(uv + t * float2(-1, -1)).rgb;
    float3 e = uSource.Sample(uv + t * float2(1, -1)).rgb;
    float3 f = uSource.Sample(uv + t * float2(-2, 0)).rgb;
    float3 g = uSource.Sample(uv).rgb;
    float3 h = uSource.Sample(uv + t * float2(2, 0)).rgb;
    float3 j = uSource.Sample(uv + t * float2(-1, 1)).rgb;
    float3 k = uSource.Sample(uv + t * float2(1, 1)).rgb;
    float3 l = uSource.Sample(uv + t * float2(-2, 2)).rgb;
    float3 m = uSource.Sample(uv + t * float2(0, 2)).rgb;
    float3 n = uSource.Sample(uv + t * float2(2, 2)).rgb;

    float3 color = g * 0.125;
    color += (a + c + l + n) * 0.03125;
    color += (b + f + h + m) * 0.0625;
    color += (d + e + j + k) * 0.125;

    if (uPost.p0.z > 0.5) {
        color = min(color, uPost.p1.y); // tame fireflies
        float threshold = uPost.p0.w;
        float knee = max(uPost.p1.x, 1e-4);
        float br = maxComponent(color);
        float soft = clamp(br - threshold + knee, 0.0, 2.0 * knee);
        soft = soft * soft / (4.0 * knee + 1e-4);
        float contrib = max(soft, br - threshold) / max(br, 1e-4);
        color *= contrib;
    }
    return float4(color, 1.0);
}

// p0 = (srcTexel.xy, radius, 0)
[shader("fragment")]
float4 upsampleMain(FsIn i) : SV_Target
{
    float2 t = uPost.p0.xy * uPost.p0.z;
    float2 uv = i.uv;
    float3 color = uSource.Sample(uv + t * float2(-1, -1)).rgb;
    color += uSource.Sample(uv + t * float2(0, -1)).rgb * 2.0;
    color += uSource.Sample(uv + t * float2(1, -1)).rgb;
    color += uSource.Sample(uv + t * float2(-1, 0)).rgb * 2.0;
    color += uSource.Sample(uv).rgb * 4.0;
    color += uSource.Sample(uv + t * float2(1, 0)).rgb * 2.0;
    color += uSource.Sample(uv + t * float2(-1, 1)).rgb;
    color += uSource.Sample(uv + t * float2(0, 1)).rgb * 2.0;
    color += uSource.Sample(uv + t * float2(1, 1)).rgb;
    return float4(color / 16.0, 1.0);
}

// Narkowicz ACES fit.
float3 acesFitted(float3 x)
{
    return saturate((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14));
}

float3 linearToSrgb(float3 c)
{
    c = saturate(c);
    float3 lo = c * 12.92;
    float3 hi = 1.055 * pow(c, 1.0 / 2.4) - 0.055;
    return select(c <= 0.0031308, lo, hi);
}

float hash12(float2 p)
{
    float3 p3 = frac(float3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return frac((p3.x + p3.y) * p3.z);
}

// p0 = (exposure, bloom intensity, vignette, grain)
// p1 = (time, saturation, contrast, 0)
// p2 = (lift.rgb, 0)  p3 = (gain.rgb, 0)
[shader("fragment")]
float4 compositeMain(FsIn i) : SV_Target
{
    float3 hdr = uSource.Sample(i.uv).rgb;
    float3 bloom = uBloom.Sample(i.uv).rgb;
    float3 c = (hdr + bloom * uPost.p0.y) * uPost.p0.x;
    c = acesFitted(c);

    // Grade: saturation, lift/gain (in linear), then contrast in display space.
    float luma = dot(c, float3(0.2126, 0.7152, 0.0722));
    c = max(lerp(float3(luma), c, uPost.p1.y), 0.0);
    c = c * uPost.p3.rgb + uPost.p2.rgb * (1.0 - c);

    // Vignette.
    float2 centered = i.uv - 0.5;
    float vig = smoothstep(0.35, 0.95, length(centered) * 1.414);
    c *= 1.0 - uPost.p0.z * vig;

    float3 s = linearToSrgb(c);
    s = saturate((s - 0.5) * uPost.p1.z + 0.5);

    // Film grain (doubles as dither against banding in dark gradients).
    float n = hash12(i.pos.xy + frac(uPost.p1.x * 7.31) * 517.0) - 0.5;
    s += n * uPost.p0.w;
    return float4(saturate(s), 1.0);
}
