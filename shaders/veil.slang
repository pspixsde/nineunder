// The veil between two worlds (nu::Veil, render_scene.hpp). Included by mesh.slang.
//
// Beyond a plane (the wall, facing +Z) the world exists twice: as it seems and as it is. Every pixel shows one
// of the two, decided from its line of sight alone, so the two never fight over depth and never leave a hole.
// From this side the illusion is seen through the wall's openings; from the far side it is everything except
// what those openings show. As it dissolves both worlds fade into the same haze where they meet, like a mirage
// losing its shape, so there is no edge to see.

static const float kVeilDome = 27.0; // the shape the dissolve is painted on: the ground, and a dome this wide

// Direction of the line of sight through a pixel. Not from interpolated positions: every surface has to agree.
float3 veilRay(float2 pixel)
{
    float2 ndc = pixel * uFrame.veilProj.zw - 1.0;
    float3 v = float3(ndc * uFrame.veilProj.xy, -1.0);
    float3x3 view = (float3x3)uFrame.view;
    return normalize(view[0] * v.x + view[1] * v.y + view[2] * v.z);
}

// Does this line of sight lead into the illusion's part of the world?
bool veilBeyond(float3 rd)
{
    float3 ro = uFrame.cameraPos.xyz;
    bool outside = ro.z > uFrame.veil.y;
    float t = (uFrame.veil.y - ro.z) / (abs(rd.z) > 1e-6 ? rd.z : 1e-6);
    bool through = false;
    if (t > 0.0) {
        float2 at = ro.xy + rd.xy * t;
        int count = int(uFrame.veil.z);
        for (int k = 0; k < count; ++k) {
            float4 o = uFrame.veilOpenings[k]; // x0, x1, y0, y1
            through = through || (at.x > o.x && at.x < o.y && at.y > o.z && at.y < o.w);
        }
    }
    return outside ? through : !through;
}

// When this line of sight is let go of, 0 (first) .. 1 (last): the ground along his way first, then the plain on
// both sides, then the hills from their feet up, in tongues, and the sky over them last.
float veilOrder(float3 rd)
{
    float3 ro = uFrame.cameraPos.xyz;
    float3 centre = uFrame.veilSource.xyz;
    float3 oc = ro - float3(centre.x, 0.0, centre.z);
    float b = dot(oc, rd);
    float dome = -b + sqrt(max(b * b - dot(oc, oc) + kVeilDome * kVeilDome, 0.0));
    float ground = rd.y < -1e-4 ? -ro.y / rd.y : 1e6;
    float3 p = ro + rd * min(dome, max(ground, 0.0));
    float3 q = (p - float3(centre.x, 0.0, centre.z)) / kVeilDome;
    float beside = min(abs(q.x) * 1.3, 1.0);
    float far = saturate(-q.z);
    float plain = 0.03 + 0.24 * beside + 0.17 * far * lerp(0.45, 1.0, smoothstep(0.04, 0.34, abs(q.x)));
    float ahead = saturate(1.0 - abs(q.x) * 1.4) * step(q.z, 0.0);
    float high = 0.36 + 0.54 * smoothstep(-0.10, 0.80, q.y) + 0.07 * ahead;
    float order = lerp(plain, high, smoothstep(0.0, 0.12, q.y));
    float drift = uFrame.cameraPos.w * 0.04;
    float n = fbm(float3(p.xz * 0.17, p.y * 0.05 + drift), 3) - 0.5;
    float fine = fbm(float3(p.xz * 0.60, p.y * 0.34 - drift * 2.5), 4) - 0.5;
    float ragged = smoothstep(0.0, 0.45, max(beside, far));
    return saturate(order + n * lerp(0.24, 0.62, smoothstep(0.0, 0.12, q.y)) * ragged * smoothstep(1.0, 0.3, q.y) + fine * lerp(0.08, 0.16, ragged));
}

struct VeilView {
    bool vale;    // this pixel belongs to the illusion
    float edge;   // > 0 the illusion still holds, by this much; < 0 it has been gone for that long
    float haze;   // how much of both worlds is lost in the haze where they meet
};

// `before`: this surface, of either world, stands between a viewer out there and the wall, so the wall's
// openings, which lie behind it, have no say in it.
VeilView veilView(float2 pixel, bool before = false)
{
    VeilView o;
    o.vale = false;
    o.edge = -1.0;
    o.haze = 0.0;
    float left = uFrame.veil.x;
    if (left <= 0.0) {
        return o;
    }
    float3 rd = veilRay(pixel);
    if (!before && !veilBeyond(rd)) {
        return o;
    }
    if (left >= 1.0) {
        o.vale = true;
        o.edge = 1.0;
        return o;
    }
    // Room at both ends, so that nothing has begun at 1 and nothing is left at 0, haze included.
    o.edge = veilOrder(rd) - lerp(1.30, -0.30, left);
    o.vale = o.edge > 0.0;
    float reach = o.vale ? 0.11 : 0.12;
    float k = saturate(1.0 - abs(o.edge) / reach);
    o.haze = k * k * (3.0 - 2.0 * k);
    return o;
}

// What both worlds fade into where they meet: the last light of the vale, with the colour gone out of it.
float3 veilHaze(float3 rd)
{
    return lerp(float3(0.200, 0.215, 0.165), float3(0.300, 0.335, 0.365), smoothstep(-0.05, 0.16, rd.y));
}

float3 veilTruth(float3 color, VeilView view, float3 rd)
{
    return lerp(color, veilHaze(rd), view.haze);
}

float3 veilIllusion(float3 color, VeilView view, float3 rd)
{
    float grey = dot(color, float3(0.30, 0.59, 0.11));
    float drained = 1.0 - smoothstep(0.04, 0.30, view.edge);
    return lerp(lerp(color, float3(grey) * float3(1.0, 1.0, 0.96), drained * 0.8), veilHaze(rd), view.haze);
}

// ---- The vale's sky ----------------------------------------------------------------------------

float valeHash(float2 c)
{
    return hash31(float3(c, 91.0));
}

// Small fair-weather clouds, each seen from the side: flat underneath, heaped on top. rgb, a = cover.
float4 valeClouds(float3 d, float time)
{
    float elevation = asin(clamp(d.y, -1.0, 1.0));
    float azimuth = atan2(d.x, -d.z) + time * 0.0006;
    float4 sum = 0.0;
    // Rows from the horizon up: further, smaller and flatter ones low down.
    static const float3 kRows[4] = {float3(0.075, 0.115, 0.016), float3(0.165, 0.21, 0.032), float3(0.33, 0.36, 0.058), float3(0.60, 0.62, 0.085)};
    [unroll]
    for (int r = 3; r >= 0; --r) {
        float base = kRows[r].x;
        float cellWide = kRows[r].y;
        float high = kRows[r].z;
        float cells = floor(6.2831853 / cellWide);
        float u = (azimuth / 6.2831853 + 0.5) * cells;
        [unroll]
        for (int k = 0; k <= 1; ++k) {
            float cell = floor(u - 0.5) + float(k);
            float id = fmod(cell + cells, cells);
            float2 key = float2(id, float(r) * 7.0 + 3.0);
            if (valeHash(key) > 0.52) {
                continue;
            }
            float size = lerp(0.55, 1.15, valeHash(key + 11.0));
            float2 c = float2(cell + 0.5 + (valeHash(key + 23.0) - 0.5) * 0.7, base + (valeHash(key + 37.0) - 0.5) * high * 2.2);
            float2 q = float2((u - c.x) * cellWide * cos(base), elevation - c.y) / (high * size);
            q.x *= 0.52;
            if (abs(q.x) > 1.25 || q.y < -0.6 || q.y > 1.7) {
                continue;
            }
            float seed = valeHash(key + 51.0) * 40.0;
            float3 p = float3(q.x * 2.2 + seed, q.y * 2.6, seed * 1.7 + time * 0.006);
            float heap = fbm(p, 5);
            float puff = 1.0 - abs(fbm(p * 1.9 + 3.0, 3) * 2.0 - 1.0);
            float dome = 1.0 - length(float2(q.x, max(q.y, 0.0) * 0.86)) - smoothstep(0.02, -0.34, q.y) * 1.5;
            float body = dome + (heap - 0.5) * 1.55 + (puff - 0.6) * 0.28 - 0.10;
            float cover = smoothstep(0.02, 0.34, body);
            if (cover <= 0.0) {
                continue;
            }
            // Lit from above and from the sun's side; grey-blue where it is thick underneath.
            float above = fbm(p + float3(-0.16, -0.30, 0.0), 4);
            float lit = saturate(0.62 + (heap - above) * 2.6 + q.y * 0.42);
            float3 color = lerp(float3(0.52, 0.62, 0.78), float3(1.24, 1.22, 1.18), lit);
            color = lerp(color, float3(0.72, 0.85, 1.0), exp(-elevation * 9.0) * 0.45); // the air in front of it
            sum.rgb = lerp(sum.rgb, color, cover);
            sum.a = lerp(sum.a, 1.0, cover * 0.96);
        }
    }
    return float4(sum.rgb / max(sum.a, 1e-3), sum.a);
}

float3 valeSkyClear(float3 d)
{
    float up = saturate(d.y);
    float3 sky = lerp(float3(0.40, 0.68, 0.98), float3(0.115, 0.335, 0.86), 1.0 - exp(-up * 4.2));
    sky = lerp(sky, float3(0.050, 0.180, 0.62), smoothstep(0.35, 1.0, up));
    sky = lerp(sky, float3(0.70, 0.86, 1.0), exp(-up * 13.0) * 0.72);
    float sun = saturate(dot(d, normalize(-uFrame.lightDir.xyz)));
    return sky + float3(0.30, 0.25, 0.15) * (pow(sun, 7.0) * 0.55);
}

float3 valeSky(float3 d)
{
    float3 sky = valeSkyClear(d);
    float4 c = d.y > 0.0 ? valeClouds(d, uFrame.cameraPos.w) : float4(0.0);
    return lerp(sky, c.rgb, c.a);
}

// The arena's mist lies between a viewer on this side and the wall; there is none beyond it.
float3 valeThroughMist(float3 color, float3 rd)
{
    float3 ro = uFrame.cameraPos.xyz;
    if (ro.z <= uFrame.veil.y || rd.z >= -1e-4) {
        return color;
    }
    float3 wall = ro + rd * ((uFrame.veil.y - ro.z) / rd.z);
    // Near the wall the arena's grey grade must not dull it; from afar, a patch that strong would only glow like a lamp.
    float away = smoothstep(16.0, 52.0, distance(ro, wall));
    color = lerp(dot(color, float3(0.2126, 0.7152, 0.0722)), color, lerp(1.22, 0.74, away)) * lerp(1.0, 0.66, away);
    return lerp(color, uFrame.fogColor.rgb, fogFactor(wall) * lerp(0.35, 0.55, away));
}
