// Sun-Glint Vale as it seems: a mown-looking plain of bright grass under a clear sky (game/src/vale.cpp).
// Compiled apart from mesh.slang's uber shader, which it borrows the frame's data and helpers from:
//   valeVertexMain   -> vale.vert.spv
//   valeFragmentMain -> vale.frag.spv
//
// DrawData: metallic = 0 the ground, 1 grass blades.
// Blade vertices: position = where the blade stands (its y only sets the bounds), uv = (offset across it in metres, height share 0..1),
// normal = the way it leans, tangent = across it, color = (rank 0..1: high ranks go first with distance,
// random 0..1, height in metres, lean in metres).

#include "mesh.slang"

static const float3 kValeSun = float3(2.25, 2.02, 1.55);
static const float3 kValeSkyLight = float3(0.36, 0.52, 0.74);
static const float kGrassEnd = 40.0; // blades end here (kGrassReach, vale.cpp); past it the ground alone reads as grass

// Share of the blades still standing at a distance; the ones left are wider. As grassDensity in vale.cpp.
float grassDensity(float dist)
{
    return lerp(1.0, 0.14, smoothstep(5.0, 30.0, dist));
}

// Gusts running over the plain, 0..1.
float valeWind(float2 p, float t)
{
    float2 q = p * 0.085 + float2(t * 0.30, t * 0.42);
    float n = vnoise(float3(q, t * 0.07)) * 0.65 + vnoise(float3(q * 2.7 + 9.0, t * 0.16)) * 0.35;
    return smoothstep(0.28, 0.78, n);
}

[shader("vertex")]
VsOut valeVertexMain(VsIn input, uint draw : SV_VulkanInstanceID)
{
    gDraw = uDraws[draw];
    if (gDraw.metallic < 0.5) {
        return transformVertex(float4(input.position, 1.0), gDraw.model, input, draw);
    }
    float time = uFrame.cameraPos.w;
    float3x3 turn = (float3x3)gDraw.model;
    float3 root = transform(gDraw.model, float4(input.position.x, 0.0, input.position.z, 1.0)).xyz;
    float dist = distance(root, uFrame.cameraPos.xyz);
    float rank = input.color.r;
    float density = grassDensity(dist);
    float keep = saturate((density - rank) * 9.0) * (1.0 - smoothstep(kGrassEnd * 0.72, kGrassEnd, dist));
    float t = input.uv.y;
    float height = input.color.b * keep * smoothstep(0.35, 1.1, dist);
    float wide = input.uv.x * min(1.0 / sqrt(max(density, 0.05)), 3.4) * lerp(1.0, 1.5, saturate(dist / 25.0));
    float3 side = normalize(mul(turn, input.tangent.xyz));
    float3 lean = normalize(mul(turn, input.normal));
    float gust = valeWind(root.xz, time);
    float flutter = sin(time * (3.2 + input.color.g * 2.0) + input.color.g * 40.0 + root.x * 0.9) * 0.05;
    float2 blow = float2(-0.55, 0.83) * (gust * 0.62 + 0.10 + flutter);
    // His feet press it down and aside.
    float2 away = root.xz - uFrame.veilFeet.xz;
    float near = length(away);
    float pressed = 1.0 - smoothstep(0.25, uFrame.veilFeet.w, near);
    float bend = t * t;
    float2 offset = lean.xz * (input.color.a * keep * bend) + blow * (height * bend) + away / max(near, 0.05) * (pressed * 0.30 * bend);
    float drop = saturate(dot(offset, offset) / max(height * height, 1e-4)) * 0.4;
    float3 world = root + side * (wide * keep) + float3(offset.x, height * t * (1.0 - drop) * (1.0 - 0.72 * pressed), offset.y);
    VsOut o;
    o.draw = draw;
    o.pos = transform(uFrame.viewProj, float4(world, 1.0));
    o.worldPos = world;
    o.normal = normalize(float3(offset.x, max(height, 0.05), offset.y) + side * (input.uv.x * 40.0));
    o.tangent = side;
    o.tangentW = gust;
    o.restPos = root;
    o.uv = input.uv;
    o.color = float4(rank, input.color.g, t, 1.0);
    return o;
}

// What the plain looks like from above at `p`: shared by blades and ground, so one turns into the other.
float3 valeGrass(float2 p, out float shade)
{
    float broad = fbm(float3(p * 0.021, 5.0), 3);
    float patchy = vnoise(float3(p * 0.16, 12.0));
    float3 deep = float3(0.040, 0.135, 0.014);
    float3 fresh = float3(0.094, 0.265, 0.022);
    float3 sunny = float3(0.200, 0.375, 0.034);
    float3 grass = lerp(deep, fresh, smoothstep(0.18, 0.60, broad * 0.7 + patchy * 0.3));
    grass = lerp(grass, sunny, smoothstep(0.46, 0.80, broad * 0.65 + patchy * 0.35) * 0.75);
    // The small clouds' shadows, drifting over the hills.
    float t = uFrame.cameraPos.w;
    float cloud = fbm(float3(p * 0.0135 + float2(t * 0.0035, t * 0.0060), 31.0), 3);
    shade = lerp(1.0, 0.52, smoothstep(0.56, 0.70, cloud) * smoothstep(40.0, 75.0, length(p - uFrame.veilSource.xz)));
    return grass;
}

[shader("fragment")]
float4 valeFragmentMain(VsOut i) : SV_Target
{
    VeilView veil = veilView(i.pos.xy, max(uFrame.cameraPos.z, i.worldPos.z) < uFrame.veil.y);
    if (!veil.vale) {
        discard;
    }
    gDraw = uDraws[i.draw];
    bool blade = gDraw.metallic > 0.5;
    float3 eye = uFrame.cameraPos.xyz;
    float3 toEye = eye - i.worldPos;
    float dist = length(toEye);
    float3 V = toEye / max(dist, 1e-4);
    float3 L = normalize(-uFrame.lightDir.xyz);
    float time = uFrame.cameraPos.w;

    float2 p = blade ? i.restPos.xz : i.worldPos.xz;
    float shade;
    float3 grass = valeGrass(p, shade);
    float3 N = normalize(i.normal);
    float occlusion = 1.0;
    float through = 0.0; // light coming through a blade from behind
    float gust = blade ? i.tangentW : valeWind(p, time);
    if (blade) {
        float t = i.color.b;
        N = normalize(lerp(N, float3(0.0, 1.0, 0.0), 0.62));
        occlusion = lerp(0.30, 1.0, smoothstep(0.0, 0.85, t));
        grass *= lerp(0.78, 1.26, i.color.g) * lerp(0.80, 1.22, t);
        grass = lerp(grass, grass * float3(1.45, 1.16, 0.9), smoothstep(0.55, 1.0, t) * 0.35);
        through = t;
    } else {
        // Where the blades have ended, their grain is drawn on: fine near by, gone before it could shimmer.
        float grain = vnoise(float3(p.x * 9.0, p.y * 5.0, 3.0)) * (1.0 - smoothstep(20.0, 70.0, dist));
        float clump = vnoise(float3(p * float2(1.7, 0.8), 8.0)) * (1.0 - smoothstep(60.0, 170.0, dist));
        float under = 1.0 - smoothstep(kGrassEnd * 0.35, kGrassEnd * 0.9, dist); // between the blades it is dark
        grass *= lerp(0.88, 1.12, grain) * lerp(0.86, 1.14, clump) * lerp(1.0, 0.42, under);
        through = 0.55;
    }
    grass *= 1.0 + 0.24 * gust; // a gust turns their pale sides up

    // Only his own shadow falls on it: those of what really stands here would give it away.
    float reach = uFrame.veil.x < 0.85 ? 1.6 : 7.0; // the ruins cast theirs from here on (kValeShadowsGone)
    float cast = lerp(shadowFactor(i.worldPos, float3(0.0, 1.0, 0.0)), 1.0, smoothstep(reach, reach * 1.5, distance(p, uFrame.veilFeet.xz)));
    float shadow = cast * shade;
    float sun = saturate((dot(N, L) + 0.35) / 1.35);
    float facing = pow(saturate(dot(-V, L)), 3.0);
    float3 lit = grass * kValeSun * (shadow * sun);
    lit += grass * float3(1.25, 1.10, 0.35) * kValeSun * (shadow * through * (0.10 + 0.38 * facing));
    lit += grass * kValeSkyLight * (N.y * 0.35 + 0.65);
    lit *= occlusion;
    float sheen = pow(saturate(dot(N, normalize(L + V))), 24.0);
    lit += float3(0.10, 0.11, 0.06) * (sheen * shadow * (blade ? i.color.b : 0.35));

    // Clear air: the far hills go a little blue, and brighter toward the horizon.
    float air = 1.0 - exp(-max(dist - 25.0, 0.0) / 420.0);
    lit = lerp(lit, float3(0.50, 0.74, 0.96), air);
    float3 rd = veilRay(i.pos.xy);
    return float4(valeThroughMist(veilIllusion(lit, veil, rd), rd), 1.0);
}
