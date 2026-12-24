// Nine Under post-processing (Slang): bloom chain + final composite to the swapchain.
//
// Entry points:
//   fullscreenMain -> post.vert.spv           (fullscreen triangle)
//   downsampleMain -> bloom_down.frag.spv     (13-tap downsample, optional threshold prefilter)
//   upsampleMain   -> bloom_up.frag.spv       (3x3 tent upsample, blended additively)
//   aoMain         -> ao.frag.spv             (half-size screen-space ambient occlusion from depth)
//   aoBlurMain     -> ao_blur.frag.spv        (4x4 depth-aware blur)
//   compositeMain  -> composite.frag.spv      (exposure, bloom, ACES, grade, vignette, grain, sRGB)

struct PostPush {
    float4 p0;
    float4 p1;
    float4 p2;
    float4 p3;
};

[[vk::binding(0, 0)]] Sampler2D uSource;
[[vk::binding(1, 0)]] Sampler2D uBloom;
[[vk::binding(2, 0)]] Sampler2D uAo;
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
        // One pixel that shaded to NaN must not flash: min() would turn it into the brightest there is.
        color = any(isnan(color)) ? float3(0.0) : min(color, uPost.p1.y); // tame fireflies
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

// ---- Ambient occlusion ---------------------------------------------------------------------------
// p0 = (1/proj00, 1/proj11, radius m, intensity)  p1 = (projA, projB, projection scale, fog density)

float viewDepth(Sampler2D depth, int2 px)
{
    float z = depth.Load(int3(px, 0)).r;
    return uPost.p1.y / min(z + uPost.p1.x, -1e-6); // distance along the view axis
}

float3 viewPos(int2 px, float2 size)
{
    float d = viewDepth(uSource, px);
    float2 ndc = (float2(px) + 0.5) / size * 2.0 - 1.0;
    return float3(ndc * uPost.p0.xy * d, d);
}

[shader("fragment")]
float4 aoMain(FsIn i) : SV_Target
{
    uint w, h;
    uSource.GetDimensions(w, h);
    float2 size = float2(w, h);
    int2 hi = int2(w, h) - 1;
    int2 px = clamp(int2(i.uv * size), 0, hi);
    float3 P = viewPos(px, size);
    if (P.z > 120.0) {
        return 1.0;
    }
    // Normal from the nearer neighbour on each axis, so edges don't bleed.
    float3 r = viewPos(clamp(px + int2(1, 0), 0, hi), size) - P;
    float3 l = P - viewPos(clamp(px - int2(1, 0), 0, hi), size);
    float3 d = viewPos(clamp(px + int2(0, 1), 0, hi), size) - P;
    float3 u = P - viewPos(clamp(px - int2(0, 1), 0, hi), size);
    float3 dx = abs(r.z) < abs(l.z) ? r : l;
    float3 dy = abs(d.z) < abs(u.z) ? d : u;
    float3 N = normalize(cross(dx, dy));
    if (dot(N, P) > 0.0) {
        N = -N;
    }

    float radius = uPost.p0.z;
    float reach = min(radius * uPost.p1.z / P.z * size.y, size.y * 0.16); // pixels
    if (reach < 1.5) {
        return 1.0;
    }
    float spin = frac(52.9829189 * frac(dot(floor(i.pos.xy), float2(0.06711056, 0.00583715)))) * 6.2831853;
    const int kTaps = 14;
    float sum = 0.0;
    for (int s = 0; s < kTaps; ++s) {
        float t = (float(s) + 0.5) / float(kTaps);
        float ang = spin + float(s) * 2.399963;
        int2 q = clamp(px + int2(float2(cos(ang), sin(ang)) * reach * t), 0, hi);
        float3 v = viewPos(q, size) - P;
        float vv = dot(v, v);
        float vn = dot(v, N) - 0.012 * P.z * 0.35 - 0.01;
        float f = max(radius * radius - vv, 0.0) / (radius * radius);
        sum += f * f * max(vn / (sqrt(vv) + 0.02), 0.0);
    }
    float ao = saturate(1.0 - sum * uPost.p0.w * 2.0 / float(kTaps));
    // The fog in front of a far corner is not occluded.
    return lerp(1.0, ao, exp(-P.z * uPost.p1.w * 1.3));
}

[shader("fragment")]
float4 aoBlurMain(FsIn i) : SV_Target
{
    uint w, h, dw, dh;
    uSource.GetDimensions(w, h);
    uBloom.GetDimensions(dw, dh);
    int2 px = int2(i.uv * float2(w, h));
    int2 hi = int2(w, h) - 1;
    int2 dhi = int2(dw, dh) - 1;
    float centre = viewDepth(uBloom, clamp(px * 2, 0, dhi));
    float sum = 0.0;
    float total = 0.0;
    for (int y = -2; y <= 2; ++y) {
        for (int x = -2; x <= 2; ++x) {
            int2 q = clamp(px + int2(x, y), 0, hi);
            float dz = abs(viewDepth(uBloom, clamp(q * 2, 0, dhi)) - centre);
            float weight = exp(-dz * 6.0 / (0.3 + centre * 0.06)) * (abs(x) == 2 ? 0.5 : 1.0) * (abs(y) == 2 ? 0.5 : 1.0);
            sum += uSource.Load(int3(q, 0)).r * weight;
            total += weight;
        }
    }
    return sum / max(total, 1e-4);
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
    // Occlusion darkens lit surfaces, not things that glow.
    float ao = uAo.Sample(i.uv).r;
    hdr *= lerp(ao, 1.0, saturate(maxComponent(hdr) * 1.4 - 0.5));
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
