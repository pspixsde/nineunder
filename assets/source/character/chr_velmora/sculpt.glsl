// Velmora as a field of distances: every part of her is a function of a point in space. gpu.py puts the lists of
// shape.py in front (CREST, CHEST, COLLAR, SACS, WEBS, EYES), compiles one part at a time (PART) and samples it.
// A material is a set of weights, so that where shapes melt into each other their colours do too.

struct M { float d; vec4 a; vec4 b; };          // a: bone, horn, joint flesh, skin; b: sac, tooth, dark, bile

const vec4 O4 = vec4(0);
#define BONE(d) M(d, vec4(1,0,0,0), O4)
#define HORN(d) M(d, vec4(0,1,0,0), O4)
#define MEAT(d) M(d, vec4(0,0,1,0), O4)
#define SKIN(d) M(d, vec4(0,0,0,1), O4)
#define SAC(d)  M(d, O4, vec4(1,0,0,0))
#define TOOTH(d) M(d, O4, vec4(0,1,0,0))
#define DARK(d) M(d, O4, vec4(0,0,1,0))
#define BILE(d) M(d, O4, vec4(0,0,0,1))

// ---- noise -------------------------------------------------------------------------------------------------------
uint h1(uvec3 q) { q = q * uvec3(73856093u, 19349663u, 83492791u); uint h = q.x + q.y + q.z; h = (h ^ (h >> 13)) * 1274126177u; return h ^ (h >> 16); }
float hf(ivec3 c) { return float(h1(uvec3(c + 4096)) & 0xFFFFFFu) / 16777216.0; }
vec3 h3(ivec3 c) { uint h = h1(uvec3(c + 4096)); return vec3(h & 1023u, (h >> 10) & 1023u, (h >> 20) & 1023u) / 1023.0; }
float gd(ivec3 c, vec3 f) { uint h = h1(uvec3(c + 4096)); vec3 g = vec3(h & 1023u, (h >> 10) & 1023u, (h >> 20) & 1023u) / 511.5 - 1.; return dot(g, f); }
// smooth noise, -1..1: slopes at the lattice points, so that no squares show
float sn(vec3 p) {
    vec3 c = floor(p), f = p - c, u = f * f * f * (f * (f * 6. - 15.) + 10.); ivec3 i = ivec3(c);
#define G(x, y, z) gd(i + ivec3(x, y, z), f - vec3(x, y, z))
    float a = mix(mix(G(0,0,0), G(1,0,0), u.x), mix(G(0,1,0), G(1,1,0), u.x), u.y), b = mix(mix(G(0,0,1), G(1,0,1), u.x), mix(G(0,1,1), G(1,1,1), u.x), u.y);
    return clamp(mix(a, b, u.z) * 1.75, -1., 1.);
}
float vn(vec3 p) { return sn(p + 11.3) * .5 + .5; }
float fbm(vec3 p, int n) { float s = 0., a = .5; for (int i = 0; i < n; i++) { s += a * sn(p); p = p * 2.03 + 7.1; a *= .5; } return s; }
float ridge(vec3 p, int n) { float s = 0., a = .5; for (int i = 0; i < n; i++) { s += a * (1. - abs(sn(p))); p = p * 2.07 + 3.7; a *= .5; } return s; }
vec3 warp(vec3 p, float f, float a) { return p + a * vec3(sn(p * f), sn(p * f + 31.7), sn(p * f + 67.3)); }
// distance to the nearest and to the edge towards the next; .z: a number for the cell
vec3 cells(vec3 p) {
    ivec3 c = ivec3(floor(p)); vec3 f = p - vec3(c), r0 = vec3(0); float d0 = 9.; ivec3 who = c;
    for (int x = -1; x <= 1; x++) for (int y = -1; y <= 1; y++) for (int z = -1; z <= 1; z++) {
        ivec3 o = ivec3(x, y, z); vec3 r = vec3(o) + .1 + .8 * h3(c + o) - f; float d = dot(r, r);
        if (d < d0) { d0 = d; r0 = r; who = c + o; } }
    float e = 9.;
    for (int x = -1; x <= 1; x++) for (int y = -1; y <= 1; y++) for (int z = -1; z <= 1; z++) {
        vec3 r = vec3(x, y, z) + .1 + .8 * h3(c + ivec3(x, y, z)) - f; vec3 v = r - r0;
        if (dot(v, v) > 1e-5) e = min(e, dot(.5 * (r + r0), normalize(v))); }
    return vec3(sqrt(d0), e, hf(who + 917));
}

// ---- shapes ------------------------------------------------------------------------------------------------------
float smin(float a, float b, float k) { float h = clamp(.5 + .5 * (b - a) / k, 0., 1.); return mix(b, a, h) - k * h * (1. - h); }
float smax(float a, float b, float k) { return -smin(-a, -b, k); }
M U(M x, M y, float k) {
    float h = clamp(.5 + .5 * (y.d - x.d) / k, 0., 1.), g = smoothstep(.25, .75, h);
    return M(mix(y.d, x.d, h) - k * h * (1. - h), mix(y.a, x.a, g), mix(y.b, x.b, g));
}
// limbs also say which of their pieces a point belongs to, for the skin weights
int SEG = 0; float SEGD = 1e9;
M add(M x, M y, float k, int id) { if (y.d < SEGD) { SEGD = y.d; SEG = id; } return U(x, y, k); }
float ball(vec3 p, vec3 c, float r) { return length(p - c) - r; }
float egg(vec3 p, vec3 c, vec3 r) { p -= c; float k0 = length(p / r), k1 = length(p / (r * r)); return k0 * (k0 - 1.) / max(k1, 1e-4); }
float cone(vec3 p, vec3 a, vec3 b, float r1, float r2) { vec3 ba = b - a; float h = clamp(dot(p - a, ba) / dot(ba, ba), 0., 1.); return (length(p - a - ba * h) - mix(r1, r2, h)) * .95; }
// a bent, tapering rod: x distance to its middle line, y how far along it
vec2 bend(vec3 pos, vec3 A, vec3 B, vec3 C) {
    vec3 a = B - A, b = A - 2. * B + C, c = a * 2., d = A - pos;
    if (dot(b, b) < 1e-6) { vec3 e = C - A; float h = clamp(dot(pos - A, e) / dot(e, e), 0., 1.); return vec2(length(pos - A - e * h), h); }
    float kk = 1. / dot(b, b), kx = kk * dot(a, b), ky = kk * (2. * dot(a, a) + dot(d, b)) / 3., kz = kk * dot(d, a);
    float p = ky - kx * kx, p3 = p * p * p, q = kx * (2. * kx * kx - 3. * ky) + kz, h = q * q + 4. * p3;
    if (h >= 0.) {
        h = sqrt(h); vec2 x = (vec2(h, -h) - q) / 2., uv = sign(x) * pow(abs(x), vec2(1. / 3.));
        float t = clamp(uv.x + uv.y - kx, 0., 1.); vec3 e = d + (c + b * t) * t; return vec2(length(e), t);
    }
    float z = sqrt(-p), v = acos(clamp(q / (p * z * 2.), -1., 1.)) / 3., m = cos(v), n = sin(v) * 1.732050808;
    vec2 t = clamp(vec2(m + m, -n - m) * z - kx, 0., 1.);
    vec3 e0 = d + (c + b * t.x) * t.x, e1 = d + (c + b * t.y) * t.y; float l0 = dot(e0, e0), l1 = dot(e1, e1);
    return l0 < l1 ? vec2(sqrt(l0), t.x) : vec2(sqrt(l1), t.y);
}
float claw(vec3 p, vec3 A, vec3 B, vec3 C, float r, float e) { vec2 q = bend(p, A, B, C); return (q.x - r * pow(1. - q.y, e) + .004) * .9; }
float spur(vec3 p, vec3 a, vec3 b, float r) { b += (b - a) * .18; r *= 1.45; vec3 ba = b - a; float h = clamp(dot(p - a, ba) / dot(ba, ba), 0., 1.); return (length(p - a - ba * h) - r * pow(1. - h, 1.15)) * .8; }
float curve4(vec4 v, float t) { t = clamp(t, 0., 1.) * 3.; float i = min(floor(t), 2.), f = t - i; f = f * f * (3. - 2. * f);
    return i < .5 ? mix(v.x, v.y, f) : i < 1.5 ? mix(v.y, v.z, f) : mix(v.z, v.w, f); }
#define INSIDE(name, LIST, N) float name(vec2 p) { float d = 1e9, s = 1.; for (int i = 0, j = N - 1; i < N; j = i, i++) { vec2 e = LIST[j] - LIST[i], w = p - LIST[i]; \
    vec2 b = w - e * clamp(dot(w, e) / max(dot(e, e), 1e-9), 0., 1.); d = min(d, dot(b, b)); bvec3 c = bvec3(p.y >= LIST[i].y, p.y < LIST[j].y, e.x * w.y > e.y * w.x); \
    if (all(c) || all(not(c))) s = -s; } return -s * sqrt(d); }
INSIDE(inCrest, CREST, N_CREST)
INSIDE(inChest, CHEST, N_CHEST)
INSIDE(inCollar, COLLAR, N_COLLAR)

// wrinkled flesh between two hard pieces: folds run round it and twist
float knuckle(vec3 p, vec3 c, vec3 ax, float r, float folds) {
    vec3 q = p - c; float s = dot(q, ax); vec3 w = q - ax * s; float a = atan(w.z, dot(w, normalize(cross(ax, vec3(0, 0, 1)))));
    float f = sin(a * folds + s / r * 2.6 + 1.7 * sn(p * 1.9 / r));
    return length(q) - r * (1. + .055 * f + .05 * sn(p * 2.3 / r));
}

// a hard segment of a limb in the plane z = 0, from A to B; r: half its height at four places, flat: width by height,
// belly: how far it is bowed. Its ends are cut, flared and hollow, for the next joint to sit in.
float shaft(vec3 p, vec2 A, vec2 B, vec4 r, float flat_, float belly, float cup0, float cup1) {
    vec2 ab = B - A; float L = length(ab); vec2 ax = ab / L, n = vec2(-ax.y, ax.x);
    float s = dot(p.xy - A, ax), t = clamp(s / L, 0., 1.), q = dot(p.xy - A, n) - belly * 4. * t * (1. - t);
    float R = curve4(r, t), a = atan(p.z / flat_, q);
    float w = sn(vec3(A * 3.1, 0.) + vec3(s * .9, a * .6, 2.));
    R *= 1. + .075 * cos(3. * a + 1.1 + .8 * t) + .045 * cos(5. * a - 2.4 * t + 2.) + .06 * w + .05 * pow(abs(cos(a * .5 + .3)), 24.);       // never round: long, blunt edges run along it
    R += .085 * exp(-pow((s - .17) / .14, 2.)) + .095 * exp(-pow((s - L + .18) / .14, 2.)) - .03 * exp(-pow((s - .42) / .12, 2.)) - .03 * exp(-pow((s - L + .44) / .12, 2.));                 // lips
    float d = (length(vec2(q, p.z / flat_)) - R) * min(1., flat_);
    float rag = .05 * sn(vec3(a * 2.2, A.x, A.y)) + .03 * sn(vec3(a * 5., A.y, 4.));
    d = smax(d, max(-s + rag, s - L + rag), .07);
    if (cup0 > 0.) d = smax(d, -(length(vec3(s + .10, q, p.z / flat_)) - R * cup0), .05);
    if (cup1 > 0.) d = smax(d, -(length(vec3(s - L - .10, q, p.z / flat_)) - R * cup1), .05);
    return d;
}
vec3 on(vec2 A, vec2 B, float t, float q, float z) { vec2 ab = B - A, ax = normalize(ab); return vec3(A + ab * t + vec2(-ax.y, ax.x) * q, z); }

// ---- a leg: hip cuff, coxa, femur, shin with a knee spike, foot, three clawed toes ----------------------------------
const vec2 LS = LEG_S, LE = LEG_E, LK = LEG_K, LA = LEG_A, LF = LEG_F;
M leg(vec3 p) {
    SEGD = 1e9; M o = MEAT(9.); o = add(o, MEAT(knuckle(p, vec3(LS + vec2(-.05, .10), 0), vec3(0, 1, 0), .70, 5.)), .001, 0);
    M cuff = M(shaft(p, LS + vec2(-.02, .02), LS + vec2(.10, -.62), vec4(.62, .60, .57, .57), 1., 0., 0., 0.), vec4(.35, .65, 0, 0), O4);
    o = add(o, cuff, .06, 0);
    vec2 a = LS + vec2(.09, -.52), b = LE + vec2(-.02, .20);
    float d = shaft(p, a, b, vec4(.50, .56, .43, .50), .95, .05, 0., .72);
    o = add(o, BONE(d), .03, 0);
    o = add(o, MEAT(knuckle(p, vec3(LE, 0), normalize(vec3(.8, -.3, 0)), .44, 4.)), .05, 1);
    // femur
    a = LE + (LK - LE) * .055; b = LK - (LK - LE) * .055;
    d = shaft(p, a, b, vec4(.58, .65, .46, .55), .88, -.10, .74, .74);
    d = smin(d, spur(p, on(a, b, .20, -.42, .05), on(a, b, .16, -.88, .07), .15), .08);
    d = smin(d, spur(p, on(a, b, .32, -.46, -.03), on(a, b, .30, -.84, -.05), .13), .08);
    d = smin(d, spur(p, on(a, b, .42, -.42, .04), on(a, b, .41, -.70, .06), .10), .07);
    d = smin(d, spur(p, on(a, b, .93, .36, .0), on(a, b, 1.03, .80, .0), .20), .12);
    o = add(o, BONE(d), .03, 2);
    o = add(o, MEAT(knuckle(p, vec3(LK, 0), normalize(vec3(.6, -.8, 0)), .47, 5.)), .05, 3);
    // shin; the knee's spike stands up past the joint
    a = LK + (LA - LK) * .045 + vec2(.10, 0); b = LA - (LA - LK) * .035;
    d = shaft(p, a, b, vec4(.64, .68, .45, .50), .90, .10, .70, .72);
    d = smin(d, claw(p, on(a, b, .10, .34, 0), on(a, b, .0, .62, 0), on(a, b, -.175, .55, .03), .33, .85), .16);
    d = smin(d, spur(p, on(a, b, .16, .40, .24), on(a, b, .10, .74, .38), .13), .09);
    d = smin(d, spur(p, on(a, b, .24, .46, -.10), on(a, b, .20, .92, -.14), .16), .10);
    d = smin(d, spur(p, on(a, b, .42, .36, .10), on(a, b, .40, .70, .16), .11), .08);
    d = smin(d, spur(p, on(a, b, .30, -.46, .02), on(a, b, .36, -.82, .04), .14), .09);
    d = smin(d, spur(p, on(a, b, .47, -.36, -.06), on(a, b, .53, -.70, -.08), .13), .08);
    d = smin(d, spur(p, on(a, b, .64, -.32, .05), on(a, b, .69, -.60, .06), .11), .07);
    o = add(o, BONE(d), .03, 4);
    o = add(o, MEAT(knuckle(p, vec3(LA, 0), normalize(vec3(.2, -1., 0)), .37, 4.)), .05, 5);
    // foot: waisted, splitting toward the toes
    a = LA + (LF - LA) * .10; b = LA + (LF - LA) * .74;
    d = shaft(p, a, b, vec4(.50, .39, .42, .54), .95, .0, .72, 0.);
    float an = atan(p.z, p.x - LA.x);
    d += .035 * cos(an * 6.) * smoothstep(LA.y - .3, LF.y + .5, p.y);
    o = add(o, BONE(d), .03, 6);
    vec3 F = vec3(LA + (LF - LA) * .66, 0);
    for (int i = 0; i < 3; i++) {
        float y = radians(TOES[i].x), k = TOES[i].y; vec3 u = vec3(cos(y), 0, sin(y));
        vec3 k0 = F + u * .16 + vec3(0, -.10, 0), k1 = F + u * .72 * k + vec3(0, -.18, 0), k2 = k1 + u * .22 * k + vec3(0, -.02, 0);
        float m = cone(p, k0, k1, .27 * k, .25 * k);
        float s = dot(p - k0, u); m += .028 * sin(s * 21. + 2. * sn(p * 3.)) + .02 * sn(p * 7.);
        o = add(o, MEAT(m), .12, 10 + 2 * i);
        vec3 tip = vec3(k2.x + u.x * .88 * k, -7.80, k2.z + u.z * .88 * k);
        vec2 q = bend(p, k2 - u * .22, k2 + u * .62 * k + vec3(0, .32 * k, 0), tip);
        vec3 sd = cross(u, vec3(0, 1, 0)); float across = dot(p - k2, sd);
        float r = .30 * k * pow(1. - q.y, .82); float c = q.x - r; c = max(c, (abs(across) - r * .80) * .9);                    // flat flanks, a ridge on top
        c -= .035 * k * exp(-abs(across) * 16.) * step(0., p.y - k2.y + q.y * .6) * (1. - q.y);
        o = add(o, HORN((c + .004) * .85), .035, 11 + 2 * i);
    }
    return o;
}

// ---- a scythe arm: shoulder ball, upper arm, forearm, blade, and the small claw beside it ------------------------------
const vec2 AS = ARM_S, AL = ARM_L, AW = ARM_W, AC = ARM_C, AT = ARM_T;
M arm(vec3 p) {
    SEGD = 1e9; M o = MEAT(9.); o = add(o, MEAT(knuckle(p, vec3(AS + vec2(.05, .02), 0), normalize(vec3(.7, .7, 0)), .80, 7.)), .001, 0);
    o = add(o, MEAT(knuckle(p, vec3(AS + vec2(.45, .30), .10), normalize(vec3(.7, .7, 0)), .52, 5.)), .16, 0);
    vec2 a = AS + (AL - AS) * .13, b = AL - (AL - AS) * .055;
    float d = shaft(p, a, b, vec4(.60, .62, .42, .52), .92, -.08, .70, .74);
    d = smin(d, spur(p, on(a, b, .30, -.50, .06), on(a, b, .27, -.82, .09), .12), .08);
    d = smin(d, spur(p, on(a, b, .52, -.36, -.05), on(a, b, .50, -.66, -.07), .11), .08);
    d = smin(d, spur(p, on(a, b, .93, .38, 0), on(a, b, 1.02, .74, 0), .18), .11);
    o = add(o, BONE(d), .03, 0);
    o = add(o, MEAT(knuckle(p, vec3(AL, 0), normalize(vec3(.8, -.2, 0)), .47, 5.)), .05, 1);
    a = AL + (AW - AL) * .055 + vec2(0, .06); b = AW - (AW - AL) * .05;
    d = shaft(p, a, b, vec4(.62, .62, .42, .47), .90, .12, .70, .72);
    d = smin(d, claw(p, on(a, b, .10, .36, 0), on(a, b, .02, .66, 0), on(a, b, -.12, .80, .02), .30, .85), .15);
    d = smin(d, spur(p, on(a, b, .19, .48, .06), on(a, b, .15, .98, .08), .18), .11);
    d = smin(d, spur(p, on(a, b, .31, .48, -.05), on(a, b, .28, .88, -.07), .15), .10);
    d = smin(d, spur(p, on(a, b, .36, -.36, .05), on(a, b, .39, -.78, .06), .15), .09);
    d = smin(d, spur(p, on(a, b, .55, -.28, -.04), on(a, b, .59, -.66, -.05), .13), .08);
    d = smin(d, spur(p, on(a, b, .94, .30, 0), on(a, b, 1.02, .62, 0), .17), .10);
    o = add(o, BONE(d), .03, 2);
    vec3 W = vec3(AW, 0); vec2 dir = normalize(AC - AW);
    o = add(o, MEAT(knuckle(p, W, normalize(vec3(dir, 0)), .40, 5.)), .05, 3);
    // the small claw, clear of the blade: where they touched they would be one surface
    vec3 k0 = vec3(ARM_M, .02), k1 = k0 + vec3(-.01, -.52, .02);
    float m = cone(p, k0, k1, .22, .20) + .02 * sin((p.y - k0.y) * 22. + 2. * sn(p * 3.));
    o = add(o, MEAT(m), .10, 7);
    o = add(o, HORN(claw(p, k1 + vec3(0, .10, 0), k1 + vec3(.02, -.50, 0), k1 + vec3(.50, -.92, 0), .21, .8)), .035, 8);
    // the blade: x distance to its spine line, y along it; it is a flat wedge, thick at the back, thin and toothed inside
    vec3 B0 = vec3(AW + dir * .16, 0), B1 = vec3(AC, 0), B2 = vec3(AT, 0);
    vec2 q = bend(vec3(p.xy, 0), B0, B1, B2);
    vec2 on_ = mix(mix(B0.xy, B1.xy, q.y), mix(B1.xy, B2.xy, q.y), q.y), tg = normalize(mix(B1.xy - B0.xy, B2.xy - B1.xy, q.y));
    float side = dot(p.xy - on_, vec2(-tg.y, tg.x));                                    // + outside of the curve
    float t = q.y, wide = .50 * pow(1. - t, .62) * (1. - .30 * exp(-t * 14.)) + .015, w01 = side / wide;
    float back = .235 * pow(1. - t, .55) + .012;
    float thick = back * mix(.10, 1., smoothstep(-1.05, .35, w01)) * (1. - .45 * smoothstep(.45, 1.1, w01)) + .045 * exp(-pow((w01 - .25) * 5., 2.)) * (1. - t);
    float saw = fract(t * 9.5 - .1), teeth = smoothstep(.12, .25, t) * smoothstep(.93, .72, t) * (.15 * pow(1. - saw, 1.7) * step(.0, saw)) * (1. - t * .55);
    float edge = max(side - wide, -side - wide - teeth);
    float bl = max(smax(edge * .8, abs(p.z) - thick, .05), t > .999 ? q.x - .02 : -9.);
    bl = smax(bl, dot(B0.xy - p.xy, normalize(B1.xy - B0.xy)) - .02, .08);
    bl = smin(bl, spur(p, vec3(on_, 0) * 0. + vec3(mix(B0.xy, B1.xy, .10) + vec2(.10, .30), 0), vec3(mix(B0.xy, B1.xy, .10) + vec2(.10, .85), 0), .19), .12);     // heel
    bl = smin(bl, spur(p, vec3(8.32, .02, 0), vec3(8.78, .36, 0), .15), .10);
    M bm = M(bl * .85, mix(vec4(.55, .45, .1, 0), vec4(0, 1, 0, 0), smoothstep(.03, .30, t + .06 * sn(p * 3.))), O4);
    return add(o, bm, .04, 4);
}

// ---- head: the crest ------------------------------------------------------------------------------------------------
const vec3 HQ = vec3(0, 9.75, 12.10), HU = normalize(vec3(0, 4.35, -3.10)), HW = normalize(vec3(0, 3.10, 4.35));
// the crest's upper face above the plane through its keel; y: height in the front view, z: which shingle, how far up it
vec4 crestFace(float v, float u) {
    float a = abs(v), up = clamp(u / 5.4, 0., 1.);
    float s2 = mix(.50, 1.72, up);
    float base = -.185 * a * a - .05 * a + .55 * smoothstep(0., .13, up) - .55 - .10 * (1. - up);
    base -= .42 * smoothstep(.78, 1.05, up) * smoothstep(0., .6, a) * 0.;
    float Y0 = 9.75 + HU.y * u + HW.y * base;
    float chev = Y0 + .50 * pow(min(a / max(s2, .1), 1.4), 1.25) * mix(.55, 1., up);
    float n = (chev - 10.92) / .665, id = floor(n), f = fract(n);
    float inner = 1. - smoothstep(s2 - .02, s2 + .14, a), plates = inner * step(0., n) * (1. - .7 * smoothstep(4.6, 5.0, n));
    float h = base + .34 * exp(-a * 3.6) + .30 * exp(-abs(a - s2) * 4.4) * smoothstep(.06, .22, up);
    h += plates * (.13 + .17 * exp(-a * 5.) + .13 * exp(-abs(a - s2) * 7.)) * (pow(f, 1.8) * (1. - smoothstep(.90, .995, f)) - .30);
    h += .20 * exp(-pow(length(vec2(a * 1.5, (Y0 - 10.35) * 1.15)), 2.) * 2.2);                         // the snout's own plate, a drop
    h -= .07 * smoothstep(.05, .0, abs(n + .02)) * inner;
    float wing = smoothstep(s2 + .10, s2 + .5, a);
    h -= .10 * wing * (1. - up);
    h -= wing * .16 * exp(-pow((a - s2 - .62) * 2.6, 2.)) * smoothstep(.3, .6, up);                                       // hollow between ridge and wing
    h += .05 * sn(vec3(v * 1.6, u * 1.2, 3.)) + wing * .05 * sin(a * 9. + u * 2.2) * smoothstep(.35, .8, up);
    return vec4(h, 9.64 + (9.75 - 9.64) + HU.y * u + HW.y * h, id, f * plates);
}
float crestD(vec3 p, out float edge) {
    vec3 q = p - HQ; float u = dot(q, HU), w = dot(q, HW); vec4 f = crestFace(p.x, u);
    edge = inCrest(vec2(p.x, f.y + .06 * sn(p * 2.1)));
    float thick = .055 + .34 * smoothstep(0., 1.1, edge) + .10 * smoothstep(.0, .25, edge);
    float d = max(w - f.x, -(w - f.x) - thick * 2.);
    float dd = smax(d * .82, -edge * .85, .06);
    return dd;
}
// eyes sit in rolled rims: xyz middle, w radius; look: the way it looks
float rims(vec3 p, int from, int to, int rows, float fat, float d, out float socket) {
    socket = 9.;
    for (int i = from; i < to; i++) {
        vec3 c = EYES[i].xyz, g = LOOK[i].xyz, q = p - c; float r = EYES[i].w, s = dot(q, g);
        if (dot(q, q) > 9. * r * r) continue;
        vec3 up = normalize(vec3(0, 1, 0) - g * g.y), sd = cross(up, g); vec2 e = vec2(dot(q, sd), dot(q, up)); e.y *= 1.06;
        float a = atan(e.y, e.x), rr = length(e), sa = abs(sin(a)), n = sn(vec3(e / r * 1.3, float(i) * 3.1));
        float corner = 1. + .17 * exp(-pow(sa * 3.0, 2.)), x = rr / (r * corner);                             // drawn out at the corners
        float wide = .20 * float(rows) * fat * .5, over = smoothstep(-.4, .9, e.y / r);
        vec2 k2 = vec2(x - 1.10 - wide, (s / r - .36 + .42 * max(x - 1.1, 0.)) * .9);
        float ring = (length(max(abs(k2) - vec2(wide - .12, 0.), 0.)) - .17 * (.85 + .4 * over)) * r;
        float fold = (x - 1.02) * mix(2.9, 3.6, over) + .75 * n + .55 * sn(vec3(e / r * 1.9, float(i) + 7.)), cr = abs(fract(fold) - .5) * 2.;
        ring += r * (.10 + .04 * over) * pow(cr, 3.2) * smoothstep(1.02, 1.12, x) * (.35 + .65 * smoothstep(-.5, .4, sn(vec3(e / r * 1.5, float(i) + 3.))));                                  // creases between the folds
        ring += r * .014 * sin(a * 7. + x * 23. + 6. * n) * smoothstep(1.15, 1.5, x);
        d = smin(d, ring, r * .20);
        socket = min(socket, length(vec3(e / 1.03, s)) - r * 1.10);
    }
    return d;
}
M crest(vec3 p) {
    float e; float d = crestD(p, e); float so;
    float r = rims(p, HEAD0, HEAD1, 2, .85, d, so);
    float ring = smoothstep(.0, .05, d - r);
    M o = M(r, mix(vec4(1, 0, 0, 0), vec4(.62, 0, .05, .33), ring), O4);
    float in_ = -so; if (in_ > o.d) { o = M(in_, vec4(0, 0, .5, 0), vec4(0, 0, .5, 0)); }
    return o;
}

// folds of raw muscle that run down and forward, tighter toward the neck
float muscle(vec3 p, float size) {
    vec3 q = warp(warp(p, .55 / size, .55 * size), 1.6 / size, .16 * size); float a = atan(abs(q.x), q.z - 4.8);
    float s = (q.y * .75 + a * 2.1 + (q.z - 7.) * .55) * 4.6 / size + 1.6 * sn(p * .9 / size);
    float strand = 1. - pow(abs(sin(s)), .75);                                             // round bundles, narrow gaps
    float split = 1. - pow(abs(sin(s * 2.7 + 2.5 * sn(q * vec3(1., .5, 1.) / size))), .8);
    return .75 * (1. - strand) + .30 * (1. - split) - .55;
}
// what is under the crest: skull flesh, the roof of the mouth, cheeks, upper teeth
const vec3 MO = vec3(0, 9.05, 11.05);            // middle of the maw
M skull(vec3 p) {
    vec3 q = vec3(abs(p.x), p.yz); float an = fbm(warp(p, 1.3, .3) * vec3(2.2, 1.3, 1.3), 3);
    float d = egg(p, vec3(0, 10.75, 9.85), vec3(1.25, 1.05, 1.45));
    d = smin(d, cone(q, vec3(.15, 10.0, 11.2), vec3(.25, 11.0, 9.6), .62, 1.0), .35);
    d = smin(d, cone(q, vec3(.55, 9.75, 10.6), vec3(.9, 10.6, 9.6), .45, .7), .3);                      // cheeks
    d = smin(d, cone(q, vec3(.62, 9.35, 10.55), vec3(.55, 9.9, 9.8), .30, .5), .25);
    d += .07 * an - .10 * muscle(p + vec3(0, 3., 0), .55);
    float e; float under = crestD(p, e);
    d = smax(d, -(dot(p - HQ, HW) - crestFace(p.x, dot(p - HQ, HU)).x + .12) * -1., .10);                    // never through the crest
    // the maw
    float maw = egg(p, vec3(0, 9.10, 11.25), vec3(.56, .62, 1.25));
    M o = MEAT(d); float cut = smax(d, -maw, .08);
    o = M(cut, mix(vec4(0, 0, 1, 0), vec4(0, 0, .12, 0), smoothstep(.10, -.02, maw)), vec4(0, 0, smoothstep(.10, -.02, maw) * .88, 0));
    // gum and fangs
    float g = bend(vec3(q.x, p.y, p.z), vec3(-.05, 9.62, 11.86), vec3(.42, 9.60, 11.80), vec3(.56, 9.66, 11.15)).x - .115 + .02 * sin(p.x * 22.);
    o = U(o, M(g, vec4(0, 0, .75, .25), O4), .07);
    for (int i = 0; i < 6; i++) {
        float f = float(i) / 5., x = mix(.07, .52, pow(f, .8)); vec3 a = vec3(x, 9.58, 11.88 - .62 * pow(f, 2.2));
        float len = i == 1 ? .52 : i == 3 ? .46 : .30 + .07 * sin(float(i) * 5.); len *= p.x > 0. ? 1. : 1. - .25 * fract(float(i) * .37 + .2);
        o = U(o, TOOTH(claw(q, a, a + vec3(.0, -len * .55, .07), a + vec3(-.03, -len, -.03), .066, .75)), .02);
    }
    return o;
}

// lower jaw: a trough of flesh with two tusks and a row of small teeth. It turns about the jaw joint.
M jaw(vec3 p) {
    vec3 q = vec3(abs(p.x), p.yz);
    float d = 9.;
    d = smin(d, cone(q, vec3(.50, 9.10, 10.25), vec3(.34, 8.55, 11.62), .30, .19), .12);
    d = smin(d, cone(p, vec3(0, 8.92, 10.1), vec3(0, 8.50, 11.40), .42, .20), .25);
    d = smin(d, cone(q, vec3(.34, 8.60, 11.55), vec3(.27, 8.26, 11.98), .18, .09), .10);
    d = smin(d, egg(p, vec3(0, 9.15, 9.95), vec3(.72, .52, .60)), .25);
    d += .03 * fbm(p * 3.5, 2) - .075 * muscle(p * 1.1, .42);
    float in_ = cone(p, vec3(0, 9.25, 10.2), vec3(0, 8.86, 11.7), .36, .20);
    float c = smax(d, -in_, .07);
    M o = M(c, mix(vec4(0, 0, 1, 0), vec4(0, 0, .15, 0), smoothstep(.09, -.01, in_)), vec4(0, 0, .85 * smoothstep(.09, -.01, in_), 0));
    float t = egg(p, vec3(.02, 8.92, 10.95), vec3(.20, .11, .72)) + .015 * sin(p.z * 30.);                             // tongue
    o = U(o, M(t, vec4(0, 0, .55, .45), O4), .05);
    o = U(o, HORN(claw(q, vec3(.29, 8.40, 11.80), vec3(.30, 8.32, 12.18), vec3(.22, 8.62, 12.42), .115, .8)), .05);
    for (int i = 0; i < 5; i++) {
        float f = float(i) / 4.; vec3 a = vec3(mix(.27, .47, f), mix(8.66, 9.02, f), mix(11.72, 10.75, f));
        float len = i == 0 ? .40 : i == 2 ? .30 : .20;
        o = U(o, TOOTH(claw(q, a, a + vec3(.02, len * .55, .02), a + vec3(-.03, len, .05), .055, .75)), .02);
    }
    return o;
}

// her left mandible, a sickle of horn on a root of flesh
M mandible(vec3 p) {
    vec3 A = vec3(.62, 9.30, 10.62), B = vec3(1.42, 9.05, 11.45);
    float d = cone(p, A, mix(A, B, .6), .40, .30); d = smin(d, cone(p, mix(A, B, .5), B, .29, .24), .15);
    d += .035 * sin(dot(p, vec3(9., -7., 9.)) + 4. * sn(p * 2.)) + .02 * sn(p * 6.);
    M o = MEAT(d);
    vec3 C0 = vec3(1.33, 9.18, 11.32), C1 = vec3(2.02, 8.55, 12.22), C2 = vec3(.42, 7.95, 12.72);
    vec2 q = bend(p, C0, C1, C2); vec3 at = mix(mix(C0, C1, q.y), mix(C1, C2, q.y), q.y), tg = normalize(mix(C1 - C0, C2 - C1, q.y));
    vec3 pn = normalize(cross(C1 - C0, C2 - C1)), out_ = cross(tg, pn); if (dot(out_, C1 - mix(C0, C2, .5)) < 0.) out_ = -out_;
    vec3 r = p - at; float s = dot(r, out_), z = dot(r, pn), t = q.y, w = .29 * pow(1. - t, .6) + .008;
    float th = (.17 * pow(1. - t, .55) + .008) * mix(.18, 1., smoothstep(-1.1, .2, s / w));
    float saw = fract(t * 8. + .2), tee = smoothstep(.02, .15, t) * smoothstep(.80, .6, t) * .14 * pow(1. - saw, 1.6);
    float b = smax(max(s - w, -s - w - tee) * .8, abs(z) - th, .04); if (t > .999) b = max(b, q.x - .012);
    b = smax(b, dot(C0 - p, normalize(C1 - C0)) - .03, .06);
    b = smin(b, spur(p, C0 + vec3(.12, .10, .0), C0 + vec3(.36, .52, .02), .16), .10);
    o = U(o, M(b * .85, mix(vec4(.25, .55, .2, 0), vec4(0, 1, 0, 0), smoothstep(.05, .35, t)), O4), .05);
    return o;
}

// ---- body -----------------------------------------------------------------------------------------------------------------
M abdomen(vec3 p) {
    vec3 w = warp(p, .45, .16);
    float d = egg(w, vec3(0, 9.55, 3.20), vec3(3.95, 4.75, 4.0));
    d = smin(d, egg(w, vec3(0, 5.95, 3.15), vec3(2.85, 2.85, 2.95)), .9);
    d = smin(d, egg(w, vec3(0, 11.2, 5.4), vec3(2.5, 1.9, 1.7)), .8);
    // the skin between the sacs: stretched into cords that meet in knots
    vec3 c = cells(warp(p, .9, .25) * .95 + 3.); float cord = smoothstep(.30, .0, c.y);
    float net = ridge(warp(p, 1.1, .3) * 1.25, 3);
    M o = SKIN(d - .16 * cord - .10 * (net - .45));
    // small swellings everywhere
    float s = smax(d - .30 * sqrt(max(0., 1. - pow(c.x / .62, 2.))), -(c.y - .10) * .7, .10);
    o = U(o, M(s, vec4(0, 0, 0, .45), vec4(.55, 0, 0, 0)), .16);
    // the big ones: glossy, tight, their skin split into plates
    for (int i = 0; i < N_SACS; i++) {
        float k = egg(w, SACS[i].xyz, SACR[i].xyz); if (k > 1.2) continue;
        vec3 v = cells(warp(warp(p, 1.1, .34), 3.1, .09) * 1.15 + float(i) * 5.3); k += .030 * smoothstep(.09, .0, v.y) * smoothstep(.30, .55, sn(p * .8 + float(i)) + .55);
        o = U(o, SAC(k), .20);
        o.d -= .10 * exp(-pow((k - .16) * 7., 2.)) * exp(-pow(o.d * 5., 2.)) * .6;                                            // a rolled edge where the skin lets it out
    }
    // the belly: pale segments either side of a seam, folded like a grub's
    float bz = smoothstep(4.0, 5.6, p.z) * smoothstep(7.4, 6.4, p.y);
    if (bz > 0.) {
        float y = p.y + .26 * abs(p.x) * -1. + .05 * sn(p * 1.1), f = abs(fract(y / 1.02) - .5) * 2.;
        float g = o.d + bz * (.26 * pow(f, 4.) + .22 * exp(-abs(p.x) * 4.5) - .10 * (1. - f * f));
        o = M(g, mix(o.a, vec4(0, 0, .45 * f * f, .30), bz), mix(o.b, vec4(.66, 0, 0, .02), bz));
    }
    return o;
}
M thorax(vec3 p) {
    vec3 q = vec3(abs(p.x), p.yz);
    float d = egg(p, vec3(0, 8.15, 6.55), vec3(2.55, 2.55, 2.55));
    d = smin(d, egg(p, vec3(0, 7.6, 4.4), vec3(3.05, 1.75, 2.9)), .7);
    d = smin(d, egg(q, vec3(2.35, 9.25, 7.05), vec3(1.05, 1.0, 1.0)), .45);
    d = smin(d, egg(p, vec3(0, 10.2, 6.9), vec3(2.3, 1.5, 1.7)), .6);
    // neck
    vec2 n = bend(p, vec3(0, 9.5, 7.2), vec3(0, 10.35, 8.6), vec3(0, 10.35, 10.0)); float nd = n.x - mix(1.55, .98, n.y);
    d = smin(d, nd, .5);
    float m = muscle(p, 1.0), fine = muscle(p * 1.0 + 9., .45);
    float neck = smoothstep(7.8, 9.0, p.z) * smoothstep(7.6, 8.6, p.y);
    d -= .24 * m + .06 * fine; d -= neck * .05 * sin(n.y * 31. + 4. * sn(p * 1.2));
    M o = MEAT(d * .85);
    // cords from the neck to the chest
    for (int i = 0; i < 4; i++) {
        float f = float(i); vec2 b = bend(q, vec3(.30 + .32 * f, 9.75 - .1 * f, 9.6 - .25 * f), vec3(.45 + .45 * f, 8.9, 9.3 - .22 * f), vec3(.30 + .50 * f, 8.0, 8.05 - .28 * f));
        o = U(o, MEAT(b.x - .15 - .06 * sin(b.y * 9. + f)), .18);
    }
    // rings the legs grow out of
    for (int i = 0; i < 2; i++) {
        vec3 c = SOCK[i].xyz, r = q - c - vec3(-.02, -.02, 0); float y = r.y, l = length(r.xz);
        float an = atan(r.z, r.x), wb = .05 * sn(vec3(cos(an), sin(an), float(i)) * 1.6); float t = length(vec2(l - .66 - wb, y)) - .15; t = smin(t, length(vec2(l - .80 - wb, y - .20)) - .17, .05); t = smin(t, length(vec2(l - .93, y - .44 - wb)) - .19, .07);
        t += .030 * sn(vec3(cos(an), sin(an), y) * 4.);
        float pit = max(l - .60, -y - .4);
        o = U(o, MEAT(t), .16); o.d = smax(o.d, -max(l - .52, abs(y + .1) - .55), .10);
    }
    return o;
}
// the plate along each flank that her abdomen has grown out over
float flankPlate(vec3 p) {
    float y = p.y, z = p.z, top = 9.55 - .30 * (6.6 - z), low = 8.55 + .10 * sin(z * 4.1) - .75 * smoothstep(6.6, 3.9, z) + .55 * smoothstep(3.9, 2.2, z);
    low += .34 * pow(abs(sin(z * 2.1 + .6)), .7) + .14 * sn(p * 3.);
    float e = min(min(y - low, top - y), min(z - 2.1 - .25 * sn(p * 1.7), 6.7 - z));
    float s = egg(warp(p, .45, .10), vec3(0, 9.0, 3.6), vec3(4.12, 4.2, 4.2));
    return smax(abs(s - .0 + .22 * smoothstep(8.6, 9.6, y)) - .06 - .10 * smoothstep(0., .5, e), -e, .06);
}
M torso(vec3 p) {
    M o = U(thorax(p), abdomen(p), .30);
    float fl = flankPlate(p) + .02 * ridge(p * 2.5, 3);
    o = U(o, BONE(fl), .10);
    float so; float r = rims(p, BODY0, BODY1, 4, 1.05, o.d, so); float g = smoothstep(0., .06, o.d - r);
    o = M(r, mix(o.a, vec4(0, 0, .25, .75), g), mix(o.b, O4, g));
    if (-so > o.d) o = M(-so, vec4(0, 0, .55, 0), vec4(0, 0, .45, 0));
    return o;
}

// ---- plates ----------------------------------------------------------------------------------------------------------------
M chest(vec3 p) {
    vec3 c = vec3(0, 7.45, 6.60), q = p - c; float a = atan(q.x, q.z), x = degrees(a) / 27.;
    float e = inChest(vec2(x, p.y + .04 * sn(p * 2.6)));
    vec3 w = vec3(abs(p.x), p.yz);
    float s = egg(p, c, vec3(2.60, 2.75, 2.62));
    // brow over each eye, a knotted ridge down the middle, folds that run from it round the eyes
    float mid = exp(-abs(p.x) * 5.);
    float br = bend(w, vec3(.10, 7.50, 9.2), vec3(1.05, 8.35, 9.25), vec3(2.05, 7.75, 8.3)).x;
    float ch = bend(w, vec3(.08, 6.85, 9.2), vec3(1.0, 6.05, 9.1), vec3(2.15, 6.85, 8.2)).x;
    float ch2 = bend(w, vec3(.10, 6.62, 9.1), vec3(.9, 5.70, 8.9), vec3(2.0, 6.15, 8.1)).x;
    float h = .10 + .16 * mid * (1. + .5 * sin(p.y * 15.)) + .22 * exp(-pow(br * 3.4, 2.)) + .13 * exp(-pow(ch * 5.5, 2.)) + .11 * exp(-pow(ch2 * 6., 2.));
    h += .05 * ridge(warp(p, 1.5, .2) * vec3(1.6, 2.6, 1.6), 3) - .03;
    float up = smoothstep(7.9, 9.0, p.y); h += up * (.42 + .10 * cos(x * 7.5));                                                           // fluted toward its horns
    float d = max(s - h, -(s - h) - .16 - .22 * smoothstep(0., .5, e));
    d = smax(d * .85, -e * .85, .06);
    float so; float r = rims(p, CHEST0, CHEST1, 3, 1., d, so); float g = smoothstep(0., .05, d - r);
    M o = M(r, mix(vec4(1, 0, 0, 0), vec4(.10, 0, .25, .65), g), O4);
    if (-so > o.d) o = M(-so, vec4(0, 0, .55, 0), vec4(0, 0, .45, 0));
    return o;
}
M collar(vec3 p) {
    vec2 q = p.xy - vec2(0, 9.55); float a = atan(q.x, q.y), x = a * 3.0;
    float z = p.z + .05 * sn(p * 2.3), e = inCollar(vec2(x + .05 * sn(p * 4.1), z + .06 * sn(p * 3.7 + 9.)));
    float rx = 3.05 + .16 * (p.z - 7.) , ry = 2.72 + .24 * (7.4 - p.z);
    float s = (length(vec2(q.x / rx, q.y / ry)) - 1.) * min(rx, ry);
    // four shields grown together: their seams, a keel in the middle, a turned-up hem
    float sm = min(abs(abs(x) - 1.62 - .16 * sin(z * 2.6)), abs(abs(x) - 3.62 - .14 * sin(z * 3.1 + 1.)));
    float h = .06 + .17 * exp(-abs(x) * 3.2) - .10 * exp(-pow(sm * 9., 2.)) + .10 * exp(-pow((sm - .22) * 6., 2.)) + .12 * exp(-e * 5.);
    vec3 ck = cells(warp(p, 1.4, .25) * .85 + 2.); h += .20 * fbm(p * .8, 2) + .09 * exp(-pow((abs(x) - .85) * 2.2, 2.)) - .09 * smoothstep(.09, .0, ck.y) + .05 * (ck.z - .5);
    h += .26 * smoothstep(3.4, 5.0, abs(x));
    float d = max(s - h, -(s - h) - .15 - .20 * smoothstep(0., .6, e));
    return BONE(smax(d * .85, -e * .85, .07));
}

// ---- the wall she has become, and the webs --------------------------------------------------------------------------------------
M webs(vec3 p) {
    vec3 q = warp(vec3(abs(p.x), p.yz), .7, .16); if (p.x < 0.) q = warp(q + vec3(0, .14, .05), .5, .22);
    M o = SKIN(9.);
    for (int i = 0; i < N_WEBS; i++) {                                                           // each spreads into a few cords on its way out
        vec3 A = WEB0[i].xyz, B = WEB1[i].xyz, C = WEB2[i].xyz, D = normalize(C - A), S = normalize(cross(D, abs(D.z) > .8 ? vec3(0, 1, 0) : vec3(0, 0, 1)));
        if (length(q - B) > 1.6 * length(C - A)) continue;
        for (int k = 0; k < 4; k++) {
            float f = float(k) - 1.5, u = hf(ivec3(i, k, 3)) - .5, v = hf(ivec3(i, k, 7)) - .5;
            vec3 a = A + S * f * .16, c = C + S * (f * .62 + .3 * u) + vec3(0, .35 * v, 0), m = B + S * f * (.10 + .10 * u);
            vec2 b = bend(q, a, m, c); float t = b.y;
            float r = mix(WEB0[i].w * .42, .085 + .05 * u, smoothstep(0., .45, t)) + .10 * smoothstep(.6, 1., t);
            o = U(o, SKIN(b.x - r), .26);
        }
    }
    o.d = (o.d - .05 * (ridge(q * vec3(2.6, 1.3, 2.6), 3) - .4) + .02 * sn(p * 4.)) * .85;
    return o;
}
M hive(vec3 p) {
    vec2 c = p.xy - vec2(0, 8.3); float a = atan(c.y, c.x);
    float R = 8.0 + .9 * sn(vec3(cos(a) * 1.6, sin(a) * 1.6, 5.)) + .55 * sn(vec3(cos(a) * 4., sin(a) * 4., 9.)) + .8 * pow(abs(sin(a)), 3.);
    float in_ = R - length(c), rim = smoothstep(0., 2.6, in_);
    float face = -.95 + 1.10 * rim + .42 * fbm(vec3(p.xy * .45, 2.), 3) + .6 * exp(-p.y * 1.1);
    vec3 w = vec3(p.xy, 0.); w = warp(w, .5, .45); w.z = 0.;
    vec3 v = cells(vec3(w.xy * .60, .5) + 1.7), v2 = cells(vec3(w.xy * 1.55, .5) + 9.);                      // cells: large ones, and small ones in what is left between
    float wob = .10 * sn(vec3(w.xy * 1.3, 7.)), big = (1. - smoothstep(.22, .56, v.x + wob)) * smoothstep(.0, .12, v.y) * smoothstep(.18, .32, v.z) * rim, small = (1. - smoothstep(.20, .52, v2.x + wob)) * smoothstep(.0, .12, v2.y) * smoothstep(.25, .45, v2.z) * rim;
    face += .24 * smoothstep(.30, .75, v.x + wob) + .08 * smoothstep(.3, .7, v2.x) + .05 * ridge(vec3(w.xy * 1.7, 4.), 3);
    float deep = 1.25 * big + .38 * small * (1. - .35 * big);
    float d = max(p.z - face + deep, -p.z - 1.7);
    d = smax(d * .50, -in_ * .7, .3);
    float dk = clamp(smoothstep(.55, 1., big) * .75 + .30 * small, 0., 1.);
    M o = M(d, vec4(0, 0, .45 * dk, 1. - dk), vec4(0, 0, .55 * dk, 0));
    if (v.z > .74 && p.z > -1.4 && in_ > 1.6) {                                                                  // some have something growing in them
        float b = length(vec2(v.x * 1.55, (p.z - face + .85) * 1.0)) - .70; b = smax(b, -(v.y - .07), .08); b = max(b, -p.z - 1.3);
        o = U(o, M(b * .7, vec4(0, 0, 0, .35), vec4(.65, 0, 0, 0)), .10);
    }
    return U(o, webs(p), .55);
}

// ---- eyes, in their own space: looking along +z, radius 1, y up ---------------------------------------------------------------------
M eyeball(vec3 p) { float r = length(p.xy); return M(length(p) - 1. - .035 * smoothstep(.42, .10, r) * step(0., p.z), O4, vec4(1, 0, 0, 0)); }
// the upper lid, shut: a thick, folded shell over the upper half, a little past the middle line
M lid(vec3 p) {
    float r = length(p), up = atan(p.y, max(p.z, 0.) + max(-p.z, 0.) * .4), x = p.x;
    float line = -.05 - .05 * cos(x * 2.4) + .015 * sin(x * 21.);                                          // where the lids meet
    float w = .5 + .5 * sin(up * 15. - 3.5 * x * x + 1.2 * sn(p * 3.)), th = .085 + .030 * w * smoothstep(.0, .25, up) + .05 * exp(-pow((up + .02) * 7., 2.));
    float d = abs(r - 1.075) - th * .5; d = max(r - 1.03 - th, 1.022 - r);
    d = smax(d, (line - p.y), .05); d = smax(d, -p.z - .55, .10);
    return M(d, vec4(0, 0, .25 + .2 * exp(-pow((p.y - line) * 9., 2.)), .75), O4);
}
M lidLow(vec3 p) {
    float r = length(p), dn = atan(-p.y, max(p.z, 0.) + max(-p.z, 0.) * .4), x = p.x;
    float line = -.055 - .05 * cos(x * 2.4) + .015 * sin(x * 21.);
    float w = .5 + .5 * sin(dn * 13. - 2.5 * x * x + 1.1 * sn(p * 3. + 5.)), th = .080 + .028 * w * smoothstep(.0, .25, dn) + .05 * exp(-pow((dn - .06) * 7., 2.));
    float d = max(r - 1.022 - th, 1.018 - r);
    d = smax(d, (p.y - line), .05); d = smax(d, -p.z - .55, .10);
    return M(d, vec4(0, 0, .25 + .25 * exp(-pow((p.y - line) * 9., 2.)), .75), O4);
}
// what is left of one that has burst: a torn collar of lid and ball, bile standing in it and hanging out of it
M gore(vec3 p) {
    float a = atan(p.y, p.x), rr = length(p.xy);
    float rag = .16 * sn(vec3(cos(a) * 3.1, sin(a) * 3.1, 2.)) + .10 * sn(vec3(cos(a) * 8., sin(a) * 8., 6.)) + .10 * pow(abs(sin(a * 3.5 + .8)), 6.);
    float in_ = .60 - rag * .9, r = length(p);
    float d = max(max(r - 1.10 - .03 * sin(a * 23. + 4. * sn(p * 4.)), 1.02 - r), in_ - rr); d = smax(d, -p.z + .05, .06);
    M o = M(d, vec4(0, 0, .7, .3), O4);
    float back = max(abs(r - .97) - .05, p.z - .10);                                                            // the hole behind it
    o = U(o, M(back, vec4(0, 0, .3, 0), vec4(0, 0, .7, 0)), .03);
    float lv = max(p.y + .30 + .03 * sn(p * 5.), length(p * vec3(1, 1, 1.02)) - .95); lv = max(lv, -p.z + .0);
    o = U(o, BILE(lv), .07);
    vec3 dr[5] = vec3[5](vec3(-.52, -.95, .08), vec3(-.16, -1.65, .10), vec3(.10, -1.18, .07), vec3(.38, -2.05, .09), vec3(.60, -.90, .06));
    for (int i = 0; i < 5; i++) {
        float x = dr[i].x, y0 = -.32, z0 = sqrt(max(0., 1.12 - x * x - .12)); vec3 A = vec3(x, y0, z0), C = vec3(x * 1.02, dr[i].y, z0 + .10 - .05 * float(i % 2));
        vec2 b = bend(p, A, vec3(x, mix(y0, dr[i].y, .4), z0 + .14), C); float rad = dr[i].z * (1. - .55 * sin(b.y * 2.6)) + .035 * smoothstep(.8, 1., b.y);
        o = U(o, BILE(b.x - rad), .09);
    }
    return o;
}

// strings of spit and bile: hang straight down from the origin, 1 long
M string_(vec3 p) { float t = clamp(-p.y, 0., 1.); float r = mix(.034, .010, smoothstep(0., .35, t)) + .020 * exp(-pow((t - .955) * 16., 2.)) + .006 * sin(t * 21.);
    return BILE(max(length(p.xz) - r, max(p.y, -1. - p.y))); }

M field(vec3 p) {
#if PART == 0
    return leg(p);
#elif PART == 1
    return arm(p);
#elif PART == 2
    return crest(p);
#elif PART == 3
    return skull(p);
#elif PART == 4
    return jaw(p);
#elif PART == 5
    return mandible(p);
#elif PART == 6
    return torso(p);
#elif PART == 7
    return chest(p);
#elif PART == 8
    return collar(p);
#elif PART == 9
    return hive(p);
#elif PART == 10
    return eyeball(p);
#elif PART == 11
    return lid(p);
#elif PART == 12
    return lidLow(p);
#elif PART == 13
    return gore(p);
#elif PART == 14
    return string_(p);
#else
    return eyeball(p);
#endif
}
