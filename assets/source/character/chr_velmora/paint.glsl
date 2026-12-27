// What a point of her looks like: the small forms the thin mesh cannot carry (they end up in the normal map) and the
// colours. Nothing is projected from a picture.

struct Look { vec3 p; vec3 n; vec3 colour; float wet; float ao; float rough; float shine; float glow; };

vec3 hex(float r, float g, float b) { return vec3(r, g, b) / 255.; }

// small relief, metres outward, by material
float fine(vec3 p, M m) {
    float o = 0.;
    if (m.a.x > .02) {                                                               // bone: grain, growth lines, pits, hair cracks
        vec3 q = warp(p, 1.3, .22); float g = 0.;
        g += .010 * fbm(q * 2.6, 4);
        g -= .011 * smoothstep(.70, .88, vn(q * 7.)) * smoothstep(.45, .7, vn(p * 1.1 + 5.));                                // pits, in patches
        vec3 c = cells(warp(p, 2.3, .16) * 1.15 + 11.); float cr = smoothstep(.035, .0, c.y) * smoothstep(.42, .62, vn(p * .9 + 2.));
        g -= .020 * cr;
        vec3 c2 = cells(warp(p, 4.1, .07) * 3.7 + 3.); g -= .007 * smoothstep(.05, .0, c2.y) * smoothstep(.45, .7, vn(p * 1.3 + 9.));
        g += .0035 * sn(p * 31.) + .0025 * sn(p * 67.);
        o += m.a.x * g;
    }
    if (m.a.y > .02) o += m.a.y * (.006 * ridge(warp(p, 2., .2) * vec3(6.5, 2.2, 6.5), 4) + .003 * sn(p * 40.) - .010 * smoothstep(.66, .8, vn(p * 6.5)));                      // horn: drawn-out fibres, chips
    if (m.a.z > .02) {                                                               // raw flesh: fibres, beads of wet
        vec3 q = warp(p, 2.4, .13);
        o += m.a.z * (.022 * ridge(q * vec3(4.2, 7.5, 4.2), 3) + .010 * ridge(q * 13., 3) + .003 * sn(p * 41.));
    }
    if (m.a.w > .02) {                                                               // skin: crazed, with veins under it
        vec3 q = warp(p, 1.9, .20), c = cells(warp(p, 5., .05) * 5.2);
        o += m.a.w * (.020 * ridge(q * 3.1, 4) + .010 * smoothstep(.0, .22, c.y) + .012 * smoothstep(.86, .97, 1. - abs(sn(q * 1.9))));
    }
    if (m.b.x > .02) {                                                               // a sac: tight and smooth, veins standing out a little
        vec3 q = warp(warp(p, .9, .35), 2.7, .10); float v = 1. - abs(sn(q * 1.35)), w = 1. - abs(sn(q * 3.3 + 8.));
        o += m.b.x * (.016 * smoothstep(.93, 1., v) + .007 * smoothstep(.93, 1., w) + .004 * fbm(p * 9., 3));
    }
    if (m.b.y > .02) o += m.b.y * .003 * ridge(p * vec3(24., 5., 24.), 2);
    if (m.b.z > .02) o += m.b.z * .020 * ridge(warp(p, 2., .2) * 4., 3);
    return o;
}
float solid(vec3 p, M m) { return field(p).d - fine(p, m); }

Look look(vec3 p0, vec3 n0, float sky, float eps, float reach) {
    Look o; vec3 x = p0 + n0 * reach; float went = 0.; bool hit = false;
    for (int i = 0; i < 28; i++) { float d = field(x).d; if (d < .0006) { hit = i > 0; break; } float s = max(d * .8, .0004); x -= n0 * s; went += s; if (went > reach * 2.6) break; }
    if (!hit) x = p0 - n0 * clamp(field(p0).d, -reach, reach);
    M m = field(x); vec2 e = vec2(1, -1) * eps;
    vec3 n = normalize(e.xyy * solid(x + e.xyy, m) + e.yyx * solid(x + e.yyx, m) + e.yxy * solid(x + e.yxy, m) + e.xxx * solid(x + e.xxx, m));
    if (dot(n, n0) < .05) n = normalize(mix(n, n0, .75));
    vec3 g = normalize(e.xyy * field(x + e.xyy * 3.).d + e.yyx * field(x + e.yyx * 3.).d + e.yxy * field(x + e.yxy * 3.).d + e.xxx * field(x + e.xxx * 3.).d);
    // how shut in it is, near and far, and how much it sticks out
    float occ = 0., k = 1.; for (int i = 1; i <= 6; i++) { float h = .035 * pow(1.72, float(i)); occ += k * clamp((h - field(x + g * h).d) / h, 0., 1.); k *= .80; } occ /= 3.7;
    float near = clamp((.045 - field(x + g * .045).d) / .045, 0., 1.), edge = clamp((field(x - g * .07).d + .07) / .07, 0., 1.), edge2 = clamp((field(x - g * .22).d + .22) / .22, 0., 1.);
    float rel = fine(x, m);
    float ao = clamp(1. - occ * 1.05, 0., 1.) * mix(.35, 1., sky);
    float low = smoothstep(2.2, .2, x.y);                                                             // (parts drawn flat hang below 0 all over: see the limbs)
    float big = vn(x * .55 + 3.), mid = fbm(warp(x, 1.1, .3) * 1.9, 4) * .5 + .5, sml = fbm(x * 8., 3) * .5 + .5;
    float crease = clamp(near * 1.1 + (1. - ao) * .75 - .25, 0., 1.);

    // bone
    vec3 bone = mix(hex(196., 182., 142.), hex(222., 212., 178.), mid);
    bone = mix(bone, hex(172., 158., 116.), .55 * smoothstep(.45, .8, big));
    bone = mix(bone, hex(150., 118., 84.), .60 * smoothstep(.44, .82, vn(warp(x * vec3(1., .55, 1.), 1.7, .5) * 1.6 + 20.)) * smoothstep(.25, .75, sml));            // stains
    bone = mix(bone, hex(140., 84., 70.), .34 * smoothstep(.62, .88, vn(warp(x, 2.2, .6) * 1.9 + 40.)) * smoothstep(.3, .65, sml));                                              // old blood
    bone *= .86 + .22 * smoothstep(.2, .8, vn(warp(x, 3.1, .3) * 5.3 + 7.)) - .10 * smoothstep(.55, .8, vn(x * 17.));                                  // never one tone
    bone = mix(bone, hex(118., 92., 66.), .40 * smoothstep(.30, .85, 1. - ao));                                                                            // soot and dust where air does not reach
    bone = mix(bone, hex(92., 68., 48.), .85 * smoothstep(.15, .75, crease));
    bone = mix(bone, hex(100., 74., 54.), .8 * smoothstep(-.006, -.022, rel));
    bone = mix(bone, hex(240., 232., 206.), .75 * smoothstep(.25, .75, edge) * (1. - crease) + .25 * smoothstep(.3, .8, edge2));
    // horn
    vec3 horn = mix(hex(46., 39., 41.), hex(74., 65., 68.), mid); horn = mix(horn, hex(104., 74., 58.), .45 * smoothstep(.55, .8, big));
    horn = mix(horn, hex(142., 134., 136.), .65 * smoothstep(.2, .8, edge)); horn = mix(horn, hex(24., 18., 19.), .7 * crease);
    // raw flesh
    vec3 meat = mix(hex(90., 53., 52.), hex(124., 77., 70.), mid); meat = mix(meat, hex(98., 60., 68.), .5 * smoothstep(.5, .75, big));
    meat = mix(meat, hex(164., 114., 100.), .55 * smoothstep(.018, .034, rel) + .35 * smoothstep(.25, .8, edge)); meat = mix(meat, hex(34., 14., 18.), .90 * smoothstep(.05, .8, crease));
    // skin
    vec3 skin = mix(hex(164., 114., 104.), hex(196., 150., 136.), mid); skin = mix(skin, hex(150., 92., 94.), .55 * smoothstep(.45, .75, big));
    vec3 vq = warp(x, 1.9, .20); skin = mix(skin, hex(128., 58., 66.), .45 * smoothstep(.88, .98, 1. - abs(sn(vq * 1.9))));
    skin = mix(skin, hex(214., 178., 160.), .5 * smoothstep(.2, .8, edge2)); skin = mix(skin, hex(82., 40., 44.), .85 * smoothstep(.08, .8, crease));
    // sacs: thick cream, sick yellow in places, thin red veins, pink toward the rim
    vec3 sac = mix(hex(196., 186., 142.), hex(218., 210., 172.), mid); sac = mix(sac, hex(186., 164., 92.), .65 * smoothstep(.50, .75, big));
    vec3 q = warp(warp(x, .9, .35), 2.7, .10); float vein = max(smoothstep(.945, .995, 1. - abs(sn(q * 1.35))), .7 * smoothstep(.95, .995, 1. - abs(sn(q * 3.3 + 8.))));
    sac = mix(sac, hex(158., 84., 80.), .62 * vein); sac = mix(sac, hex(150., 100., 86.), .85 * smoothstep(.10, .6, crease));
    vec3 tooth = mix(hex(176., 154., 110.), hex(222., 212., 180.), smoothstep(.2, .8, mid)); tooth = mix(tooth, hex(96., 50., 44.), .8 * crease);
    vec3 dark = mix(hex(22., 8., 10.), hex(54., 22., 26.), mid * (1. - crease));
    vec3 bile = mix(hex(118., 106., 30.), hex(168., 154., 56.), mid);

#if PART == 0 || PART == 1
    { // joints are drawn flat: dirt climbs from the claws, blood dries on the blade
        float up = PART == 0 ? smoothstep(-7.8, -5.2, x.y) : 1.; bone = mix(bone * hex(196., 172., 150.), bone, up);
        float far = PART == 0 ? 0. : smoothstep(6.6, 7.6, x.x) * (1. - smoothstep(-3.6, -.6, x.y) * .6);
        horn = mix(horn, hex(84., 30., 30.), .5 * far * smoothstep(.45, .7, vn(warp(x, 2., .4) * vec3(3., 1.2, 3.))));
    }
#endif
#if PART == 2
    { // where the crest runs out between its horns it is thin, and what is under it shows
        vec3 h = x - HQ; float u = dot(h, HU); vec4 f = crestFace(x.x, u); float e2 = inCrest(vec2(x.x, f.y)), a = abs(x.x), s2 = mix(.50, 1.72, clamp(u / 5.4, 0., 1.));
        float thin = smoothstep(1.25, .15, e2) * smoothstep(11.6, 12.9, f.y) * (1. - .8 * exp(-pow(a * 3., 2.))) * (1. - .75 * exp(-pow((a - s2) * 3.4, 2.)));
        float streak = .5 + .5 * sin(f.y * 26. + 5. * sn(x * 1.4) - a * 6.);
        bone = mix(bone, mix(hex(170., 104., 92.), hex(200., 146., 122.), streak), .62 * thin); bone = mix(bone, hex(112., 84., 62.), .55 * smoothstep(.86, 1., f.w) * step(.01, f.w));
        if (dot(g, HW) < -.05) bone = mix(bone, hex(98., 62., 54.), .7);                                          // its underside
    }
#endif
#if PART == 6
    // bile weeps out of her where a sac is about to give
    { float b = smoothstep(.70, .80, vn(vec3(x.x * 1.6, x.y * .35, x.z * 1.6) + 60.)) * m.b.x; sac = mix(sac, hex(160., 136., 44.), .7 * b); }
    // the grub's belly is duller than her back
    { float b = smoothstep(4.2, 5.6, x.z) * smoothstep(7.2, 6.2, x.y); sac = mix(sac, mix(hex(134., 124., 92.), hex(172., 162., 122.), mid), .85 * b); skin = mix(skin, hex(122., 88., 76.), .7 * b); }
#endif
#if PART == 9 || PART == 6 || PART == 3
    // under the game's grey light raw flesh goes nearly black: here it is paler and browner than in her joints
    meat = mix(meat * 1.22, vec3(dot(meat, vec3(.34))) * vec3(1.42, 1.02, .92), .38); meat = mix(meat, vec3(.02), .25 * crease);
#endif
#if PART == 9
    meat = mix(meat, skin, .34); skin = mix(skin, hex(188., 152., 132.), .30);
#endif
    vec3 c = bone * m.a.x + horn * m.a.y + meat * m.a.z + skin * m.a.w + sac * m.b.x + tooth * m.b.y + dark * m.b.z + bile * m.b.w;
    float rough = dot(m.a, vec4(.62, .34, .30, .40)) + dot(m.b, vec4(.22, .30, .5, .10)), shine = dot(m.a, vec4(.26, .55, .72, .52)) + dot(m.b, vec4(.82, .5, .35, 1.));
    rough = clamp(rough + .16 * (sml - .5) + .25 * m.a.x * crease, .06, .95); shine *= mix(.55, 1., 1. - crease);
    float glow = 0.;
#if PART == 10 || PART == 15
    { // the ball: yellowed white, veins from the back, a grey ring and a small black pupil. x: how far from the middle of the gaze
        float r = x.z > 0. ? length(x.xy) : 2., an = atan(x.y, x.x);
        float slit = PART == 15 && x.z > 0. ? abs(x.x + .03 * sin(x.y * 7.)) / (.085 * sqrt(max(0., 1. - pow(x.y / .74, 2.))) + .004) : 9.;
        vec3 w = mix(hex(226., 220., 180.), hex(208., 196., 142.), smoothstep(.3, .75, big) * .6 + .5 * smoothstep(.55, 1., r));
        float v = smoothstep(.93, .99, 1. - abs(sn(warp(x, 2.2, .3) * 2.6))) * smoothstep(.45, .95, r); w = mix(w, hex(164., 78., 66.), .65 * v); w = mix(w, hex(176., 112., 92.), .5 * smoothstep(.80, 1.02, r));
        float fib = .5 + .5 * sin(an * 46. + 6. * sn(vec3(cos(an), sin(an), r) * 5.));
        vec3 iris = mix(hex(120., 116., 92.), hex(168., 160., 116.), fib); iris = mix(iris, hex(84., 74., 52.), smoothstep(.26, .335, r));
        if (PART == 15) { w = mix(w, hex(176., 160., 96.), .5 * smoothstep(.75, .1, r)); w = mix(hex(8., 6., 5.), w, smoothstep(.85, 1.1, slit)); r = slit < 1. ? 0. : .5; }
        else { w = mix(iris, w, smoothstep(.325, .35, r)); w = mix(hex(6., 5., 5.), w, smoothstep(.135, .155, r)); }
        c = w;
        rough = .06; shine = 1.; ao = 1.; n = normalize(x); glow = smoothstep(.155, .18, r) * mix(.62, 1., smoothstep(.36, .30, r)) * step(0., x.z + .3) * (1. - .5 * v);
    }
#endif
    o.p = x; o.n = n; o.colour = clamp(c, 0., 1.); o.wet = 0.; o.ao = ao; o.rough = rough; o.shine = clamp(shine, 0., 1.); o.glow = glow;
    return o;
}
