// Velmora's Comb (included by mesh.slang): its flesh with what lies on it, and the tornado in its hall.

float combBand(float3 p, float width)
{
    return smoothstep(width, 0.0, abs(vnoise(p) - 0.5));
}

// The skin of the hive, laid on from three sides so that nothing stretches or shows a seam, whatever way it bends.
// i.uv.x = snow, sand or ash on it (gDraw.metallic says which: 1, 2, 3), i.uv.y = bile, or below zero how hot its cracks are
// (below -1 it glows all over); 2 = wet skin without folds (slime, ink), 3 = dry (bone, crust): the kit, comb_kit.py.
float3 fleshSurface(VsOut i, float time, out float3 glow)
{
    float3 Ng = normalize(i.normal);
    float3 p = i.worldPos;
    float kind = gDraw.metallic;
    float3 w = pow(abs(Ng), 5.0);
    w /= w.x + w.y + w.z;
    float3 q = p / 3.0;
    q += (vnoise(p * 0.35) - 0.5) * 0.12; // the tile never lines up with itself
    float3 dx = ddx(q), dy = ddy(q);
    float3 tex = 0.0, orm = 0.0, bend = 0.0;
    [branch] if (w.x > 0.03) {
        float2 t = float2(sign(Ng.x) * q.z, -q.y);
        float2 tx = float2(sign(Ng.x) * dx.z, -dx.y), ty = float2(sign(Ng.x) * dy.z, -dy.y);
        tex += w.x * uBaseColor.SampleGrad(t, tx, ty).rgb;
        orm += w.x * uOrm.SampleGrad(t, tx, ty).rgb;
        float2 n = uNormalMap.SampleGrad(t, tx, ty).xy * 2.0 - 1.0;
        bend += w.x * float3(0.0, n.y, sign(Ng.x) * n.x);
    }
    [branch] if (w.y > 0.03) {
        tex += w.y * uBaseColor.SampleGrad(q.xz, dx.xz, dy.xz).rgb;
        orm += w.y * uOrm.SampleGrad(q.xz, dx.xz, dy.xz).rgb;
        float2 n = uNormalMap.SampleGrad(q.xz, dx.xz, dy.xz).xy * 2.0 - 1.0;
        bend += w.y * float3(n.x, 0.0, -n.y);
    }
    [branch] if (w.z > 0.03) {
        float2 t = float2(-sign(Ng.z) * q.x, -q.y);
        float2 tx = float2(-sign(Ng.z) * dx.x, -dx.y), ty = float2(-sign(Ng.z) * dy.x, -dy.y);
        tex += w.z * uBaseColor.SampleGrad(t, tx, ty).rgb;
        orm += w.z * uOrm.SampleGrad(t, tx, ty).rgb;
        float2 n = uNormalMap.SampleGrad(t, tx, ty).xy * 2.0 - 1.0;
        bend += w.z * float3(-sign(Ng.z) * n.x, n.y, 0.0);
    }
    float total = w.x * step(0.03, w.x) + w.y * step(0.03, w.y) + w.z * step(0.03, w.z);
    tex /= total;
    orm /= total;
    float wet = i.uv.y > 1.5 && i.uv.y < 2.5 ? 1.0 : 0.0;
    float dull = i.uv.y >= 2.5 ? 1.0 : 0.0;
    tex = lerp(tex, 0.345 * (0.75 + 0.5 * vnoise(p * 4.0)), max(wet, dull * 0.9));
    float3 N = normalize(Ng + bend * (1.15 - 1.05 * wet - 0.75 * dull));
    float3 albedo = i.color.rgb * tex * 2.9 * gDraw.baseColor.rgb;
    orm.b = 0.0;
    glow = 0.0;

    // Slime: a film runs down it in broad streaks.
    float film = smoothstep(0.46, 0.72, vnoise(float3(p.x * 0.9, p.y * 0.16, p.z * 0.9) + 3.0) * 0.75 + 0.25 * vnoise(p * 2.7));
    orm.g = lerp(orm.g, 0.16, film * 0.75 * (kind == 2.0 ? 0.25 : 1.0));
    orm.g = lerp(lerp(orm.g, 0.09, wet), 0.62, dull);

    // Hot cracks: dull and crimson, never his orange.
    float heat = saturate(-i.uv.y);
    float coal = saturate(-i.uv.y - 1.0);
    if (heat > 0.0) {
        float3 c = p * 0.62 + 0.9 * float3(vnoise(p * 0.9), vnoise(p * 0.9 + 9.0), vnoise(p * 0.9 + 21.0));
        float where = smoothstep(0.50, 0.72, vnoise(p * 0.16 + 70.0));
        float v0 = vnoise(c);
        float3 slope = float3(vnoise(c + float3(0.08, 0, 0)), vnoise(c + float3(0, 0.08, 0)), vnoise(c + float3(0, 0, 0.08))) - v0;
        float off = abs(v0 - 0.5) * 0.08 / max(length(slope), 0.02); // in lengths of c, so a crack is as wide everywhere
        float line = smoothstep(0.018, 0.003, off) * where;
        float around = smoothstep(0.17, 0.0, off) * where;
        float beat = 0.7 + 0.3 * sin(time * 0.9 + 5.0 * vnoise(p * 0.12));
        albedo *= lerp(1.0, 0.35, around * heat);
        glow = heat * beat * (float3(0.95, 0.062, 0.026) * line * line * 1.3 + float3(0.055, 0.003, 0.002) * around);
        float lump = vnoise(p * 3.4 + float3(0.0, -time * 0.12, 0.0));
        glow += coal * coal * beat * float3(1.5, 0.085, 0.032) * smoothstep(0.25, 0.75, lump);
    }

    // What the weather leaves: it fills the hollows first and is blown off the ridges.
    float lies = saturate(i.uv.x);
    if (lies > 0.0 && kind > 0.5) {
        float grain = vnoise(p * 9.0);
        float m = smoothstep(0.34, 0.60, lies * 1.12 + (0.62 - orm.r) * 0.55 + (vnoise(p * 1.4 + 5.0) - 0.5) * 0.42 + (grain - 0.5) * 0.10 - 0.08);
        float3 c;
        float3 Nc = Ng;
        float rough;
        if (kind < 1.5) { // snow
            c = float3(0.50, 0.575, 0.66) * lerp(0.80, 1.08, vnoise(p * 0.7));
            float2 s = float2(vnoise(p * 2.2) - 0.5, vnoise(p * 2.2 + 13.0) - 0.5) * 0.45;
            Nc = normalize(Ng + float3(s.x, 0.0, s.y));
            float3 glint = floor(p * 55.0);
            float star = hash31(glint);
            float3 V = normalize(uFrame.cameraPos.xyz - p);
            glow += float3(0.55, 0.7, 0.9) * step(0.9965, star) * m * pow(saturate(sin(star * 9000.0 + dot(V, float3(40.0, 31.0, 23.0)))), 8.0) * smoothstep(16.0, 3.0, length(uFrame.cameraPos.xyz - p)) * 0.5;
            rough = 0.78;
        } else if (kind < 2.5) { // sand, blown into ripples
            float2 u = p.xz + 0.9 * float2(vnoise(p * 0.5), vnoise(p * 0.5 + 8.0));
            float phase = dot(u, float2(0.81, 0.58)) * 13.0 + 2.2 * vnoise(p * 0.9 + 2.0);
            float near = smoothstep(26.0, 7.0, length(uFrame.cameraPos.xyz - p));
            float ripple = cos(phase) * 0.20 * near * smoothstep(0.3, 0.6, vnoise(p * 0.31 + 4.0));
            Nc = normalize(Ng + float3(0.81, 0.0, 0.58) * ripple);
            c = float3(0.365, 0.285, 0.180) * lerp(0.78, 1.12, vnoise(p * 0.45)) * (0.90 + 0.10 * sin(phase)) * (0.86 + 0.28 * grain);
            rough = 0.93;
        } else { // ash
            c = lerp(float3(0.085, 0.081, 0.078), float3(0.215, 0.205, 0.197), vnoise(p * 0.8) * 0.7 + 0.3 * grain);
            float2 s = float2(vnoise(p * 3.1) - 0.5, vnoise(p * 3.1 + 13.0) - 0.5) * 0.5;
            Nc = normalize(Ng + float3(s.x, 0.0, s.y));
            rough = 0.95;
            m *= smoothstep(0.26, 0.74, lerp(Ng.y, N.y, 0.65)); // dust: it stays on what faces up and thins out over the rest
            Nc = normalize(lerp(Nc, N, 0.35));
            glow *= 1.0 - 0.9 * m;
        }
        c *= lerp(0.45, 1.0, saturate(dot(i.color.rgb, float3(1.6)) + 0.15)); // the shell's own shade still falls on it
        albedo = lerp(albedo, c, m);
        N = normalize(lerp(N, Nc, m));
        orm = lerp(orm, float3(1.0, rough, 0.0), m);
    }

    // Bile: yellow-olive, thick, and it stands in the hollows.
    float bile = i.uv.y > 1.5 ? 0.0 : saturate(i.uv.y);
    if (bile > 0.0) {
        float level = bile + (0.6 - orm.r) * 0.5 + (vnoise(p * 1.3 + 40.0) - 0.5) * 0.35;
        float skin = smoothstep(0.22, 0.55, level);
        float pool = smoothstep(0.50, 0.62, level);
        albedo = lerp(albedo, albedo * float3(0.85, 0.80, 0.30), skin);
        float deep = vnoise(p * 0.9 + 3.0);
        albedo = lerp(albedo, lerp(float3(0.030, 0.027, 0.006), float3(0.090, 0.076, 0.014), deep * deep), pool);
        N = normalize(lerp(N, waterNormal(p.xz * 1.1, time * 0.22), pool * 0.92));
        orm = lerp(orm, float3(1.0, 0.07, 0.0), pool);
        glow += float3(0.010, 0.0088, 0.0010) * pool * deep;
    }

    float dry = 0.0;
    glow += uFrame.burnInfo.x > 0.0 ? burnSurface(i, albedo, orm, N, Ng, dry) : float3(0.0);
    i.color.a = lerp(i.color.a, 1.0, dry);
    float3 lit = shadeSurface(i, albedo, orm, N, Ng, true);
    // Light goes a little way into it and comes out red at the thin edges.
    float3 V = normalize(uFrame.cameraPos.xyz - p);
    float edge = pow(1.0 - saturate(dot(N, V)), 3.0) * (1.0 - lies);
    return lit * (1.0 + edge * lerp(float3(0.55, 0.12, 0.08), float3(0.7, 0.6, 0.15), wet));
}

// The storm over the drop: a shell of it, seen from outside. The mesh is a tube of height 1 (uv.y: 0 foot .. 1 top, uv.x
// once round); rim = (turns a second, how ragged, seed, flash 0..1), baseColor = its dark, emissive.rgb = the lightning's colour.
float4 shadeTornado(VsOut i, float time)
{
    float3 Ng = normalize(i.normal);
    float3 V = normalize(uFrame.cameraPos.xyz - i.worldPos);
    float up = i.uv.y;
    float a = i.uv.x * 6.2831853;
    float turn = time * gDraw.rim.x * 6.2831853;
    // It turns faster at the foot, and what it carries climbs as it goes round.
    float b = a + turn * lerp(1.5, 0.75, up) + up * 13.0;
    float seed = gDraw.rim.z;
    float2 c = float2(cos(b), sin(b));
    b += 0.9 * (vnoise(float3(c * 1.6, up * 9.0 - time * 0.3) + seed) - 0.5);
    c = float2(cos(b), sin(b));
    // Long wounds run round it, thin and torn open: far longer than they are high.
    float broad = fbm(float3(c.x * 1.5, up * 15.0 - time * 0.4, c.y * 1.5) + seed, 3);
    float tear = vnoise(float3(c.x * 1.9, up * 46.0, c.y * 1.9) + seed * 2.0);
    float fine = vnoise(float3(c.x * 4.5, up * 130.0, c.y * 4.5) + seed * 3.0);
    float body = broad * 0.46 + tear * 0.36 + fine * 0.18;
    float lip = smoothstep(0.085, 0.0, abs(tear - 0.55)) * smoothstep(0.42, 0.6, broad);
    float facing = abs(dot(Ng, V));
    float alpha = smoothstep(0.30, 0.52, body + 0.18 * facing - 0.16 * gDraw.rim.y) * smoothstep(0.02, 0.42, facing);
    alpha *= smoothstep(0.0, 0.10, up) * smoothstep(1.0, 0.90, up) * gDraw.baseColor.a;
    alpha *= smoothstep(1.0, 5.0, length(uFrame.cameraPos.xyz - i.worldPos));
    if (alpha < 0.004) {
        discard;
    }
    float3 col = gDraw.baseColor.rgb * (lerp(0.12, 1.9, pow(smoothstep(0.36, 0.72, body), 1.5)) + 1.6 * lip * (0.5 + fine)) * lerp(0.7, 1.2, facing);
    // Lit from within when it flashes, and a little violet all the time.
    float vein = smoothstep(0.62, 0.86, vnoise(float3(cos(b) * 2.1, up * 3.4, sin(b) * 2.1) + 31.0 + seed));
    col += gDraw.emissive.rgb * (0.006 + 0.030 * vein * vein + gDraw.rim.w * (0.05 + 0.95 * vein * vein) * (1.05 - body));
    uint2 mask = lightMask(i);
    for (uint word = 0; word < 2; ++word) {
        for (uint bits = mask[word]; bits != 0u; bits &= bits - 1u) {
            PointLight pl = uFrame.pointLights[word * 32u + firstbitlow(bits)];
            float d = length(pl.posRadius.xyz - i.worldPos);
            float window = saturate(1.0 - d / pl.posRadius.w);
            col += pl.colorIntensity.rgb * pl.colorIntensity.w * window * window * 0.00025 * body;
        }
    }
    return float4(col, alpha);
}
