// The body of the walking sludge as a distance field, and its paint. field.py puts the rig's points in front of this
// (RIG constants) and runs it on the graphics card: for the mesh, for every texel, and for the look-dev pictures.
// Metres; it faces +z, its left is +x.

struct Flesh {
    float d;      // distance to the surface
    float brain;  // 0..1: brain matter
    float raw;    // open flesh behind the ribs
    float mouth;  // lips to throat
    float red;    // skinless pink: limbs towards their ends, the tentacle
    float slime;  // bile lying on it
    float cut;    // how deep in a fold of the brain
    vec3 along;   // the way the limb runs here
    vec4 grain;   // from the middle of the limb to here, and how far along it that is
    float limb;   // 1 on limbs
};

// ---- noise --------------------------------------------------------------------------------------------------------
uint mixBits(uvec3 q) {
    q = q * uvec3(1597334673u, 3812015801u, 2798796415u);
    uint n = (q.x ^ q.y ^ q.z) * 1597334673u;
    n ^= n >> 15;
    n *= 2246822519u;
    return n ^ (n >> 13);
}
float hash(vec3 c) { return float(mixBits(uvec3(ivec3(c) + 4096)) >> 8) / 16777216.0; }
vec3 hash3(vec3 c) {
    uint n = mixBits(uvec3(ivec3(c) + 4096));
    return vec3(n & 1023u, (n >> 10) & 1023u, (n >> 20) & 1023u) / 1023.0;
}
float noise(vec3 p) {
    vec3 i = floor(p), f = p - i;
    f = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    return mix(mix(mix(hash(i), hash(i + vec3(1, 0, 0)), f.x), mix(hash(i + vec3(0, 1, 0)), hash(i + vec3(1, 1, 0)), f.x), f.y),
               mix(mix(hash(i + vec3(0, 0, 1)), hash(i + vec3(1, 0, 1)), f.x), mix(hash(i + vec3(0, 1, 1)), hash(i + vec3(1, 1, 1)), f.x), f.y), f.z);
}
float fbm(vec3 p) { return noise(p) * .55 + noise(p * 2.03 + 7.1) * .28 + noise(p * 4.1 + 3.7) * .17; }

/// Domes of different sizes pressed against each other, one per cell: 0 where none is, about 1 on the biggest.
float domes(vec3 p) {
    vec3 i = floor(p), f = p - i;
    float h = 0.0;
    for (int z = -1; z <= 1; ++z)
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x) {
                vec3 g = vec3(x, y, z), q = i + g;
                vec3 r = g + .15 + .7 * hash3(q) - f;
                float s = .35 + .65 * hash(q + 31.0);
                h = max(h, s - dot(r, r) * 1.25 / s);
            }
    return h;
}

/// Meandering folds of one width, as a brain has them, between the zero lines of random waves of one length:
/// 0 in the furrows, 1 on the ridges.
float folds(vec3 p, float size) {
    float k = 3.14159 / size, s = 0.0;
    vec3 g = vec3(0);
    p += (vec3(noise(p * .3 / size), noise(p * .3 / size + 19.0), noise(p * .3 / size + 43.0)) - .5) * size * 1.1;
    for (int i = 0; i < 18; ++i) {
        float y = 1.0 - (float(i) + .5) / 9.0, a = float(i) * 2.399963, r = sqrt(max(0.0, 1.0 - y * y));
        vec3 w = vec3(r * cos(a), y, r * sin(a)) * k;
        float x = dot(p, w) + float(i * i) * 1.7;
        s += cos(x);
        g -= w * sin(x);
    }
    float x = 1.0 - clamp(abs(s) / (length(g) + k * .6) / (size * .40), 0.0, 1.0);
    return sqrt(1.0 - x * x);
}

// ---- shapes -------------------------------------------------------------------------------------------------------
float smin(float a, float b, float k) {
    float h = max(k - abs(a - b), 0.0) / k;
    return min(a, b) - h * h * k * .25;
}
float smax(float a, float b, float k) { return -smin(-a, -b, k); }
float ball(vec3 p, vec3 c, vec3 r) {
    vec3 q = p - c;
    float a = length(q / r), b = length(q / (r * r));
    return a < 1e-4 ? -min(r.x, min(r.y, r.z)) : a * (a - 1.0) / b;
}
float bone(vec3 p, vec3 a, vec3 b, float ra, float rb) {
    vec3 ba = b - a, pa = p - a;
    float h = clamp(dot(pa, ba) / dot(ba, ba), 0.0, 1.0);
    return length(pa - ba * h) - mix(ra, rb, h);
}
float along01(vec3 p, vec3 a, vec3 b) { return clamp(dot(p - a, b - a) / dot(b - a, b - a), 0.0, 1.0); }
float web(vec3 p, vec3 a, vec3 b, vec3 c) {
    vec3 ba = b - a, pa = p - a, cb = c - b, pb = p - b, ac = a - c, pc = p - c, n = cross(ba, ac);
    bool outside = sign(dot(cross(ba, n), pa)) + sign(dot(cross(cb, n), pb)) + sign(dot(cross(ac, n), pc)) < 2.0;
    vec3 q = ba * clamp(dot(ba, pa) / dot(ba, ba), 0.0, 1.0) - pa, r = cb * clamp(dot(cb, pb) / dot(cb, cb), 0.0, 1.0) - pb,
         s = ac * clamp(dot(ac, pc) / dot(ac, ac), 0.0, 1.0) - pc;
    return sqrt(outside ? min(min(dot(q, q), dot(r, r)), dot(s, s)) : dot(n, pa) * dot(n, pa) / dot(n, n));
}

/// The trunk alone, without its lumps and holes: the ribs are laid along this.
float trunk(vec3 p) {
    float d = ball(p, vec3(0, .80, -.54), vec3(.50, .45, .43));
    d = smin(d, ball(p, vec3(.22, .76, -.80), vec3(.27, .30, .25)), .05);      // its rump, in two halves
    d = smin(d, ball(p, vec3(-.21, .74, -.79), vec3(.26, .28, .24)), .05);
    d = smin(d, ball(p, vec3(.02, 1.08, -.20), vec3(.54, .50, .48)), .16);
    d = smin(d, ball(p, vec3(0, 1.26, .12), vec3(.57, .46, .40)), .16);
    d = smin(d, ball(p, vec3(.27, 1.50, -.02), vec3(.40, .29, .36)), .16);     // the slope from its crown to its shoulders
    d = smin(d, ball(p, vec3(-.25, 1.53, -.02), vec3(.37, .28, .35)), .16);
    d = smin(d, ball(p, vec3(-.02, 1.63, .17), vec3(.42, .35, .46)), .18);
    d = smin(d, ball(p, vec3(0, .61, .04), vec3(.47, .35, .46)), .10);         // its belly hangs
    d = smin(d, ball(p, vec3(.58, 1.36, .11), vec3(.25, .24, .24)), .14);
    d = smin(d, ball(p, vec3(-.51, 1.39, .11), vec3(.22, .22, .22)), .14);
    d = smin(d, ball(p, vec3(-.03, 1.76, .48), vec3(.35, .19, .34)), .12);     // brow
    d = smin(d, ball(p, vec3(-.03, 1.21, .48), vec3(.32, .16, .27)), .10);     // chin
    d = smin(d, ball(p, vec3(.29, 1.47, .40), vec3(.16, .29, .24)), .10);      // cheeks
    d = smin(d, ball(p, vec3(-.34, 1.47, .40), vec3(.15, .29, .24)), .10);
    return d;
}

/// Nothing about it is round: the trunk with its big soft unevenness.
float bulk(vec3 p) { return trunk(p) + .060 * (noise(p * 3.1 + 5.0) - .5) + .030 * (noise(p * 6.7) - .5); }

float maw(vec3 p) {
    float rag = (noise(p * 7.0 + 1.0) - .5) * .09 + (noise(p * 21.0) - .5) * .025;
    float d = ball(p, vec3(-.03, 1.47, .74), vec3(.300, .290, .42));
    d = smin(d, bone(p, vec3(-.03, 1.45, .46), vec3(-.02, 1.28, .04), .215, .05), .08);
    return d + rag;
}

/// Lobes of brain breaking through the skin: xyz where, w how big; the second line squashes each.
const int LOBES = 10;
const vec4 LOBE[LOBES] = vec4[](vec4(.675, 1.41, .17, .235), vec4(-.59, 1.48, .14, .195), vec4(.30, 1.64, -.24, .265), vec4(-.31, 1.66, -.19, .240),
                                vec4(-.14, 1.40, -.52, .185), vec4(.52, 1.53, -.07, .145), vec4(.21, 1.31, -.56, .140), vec4(.35, 1.74, .27, .110),
                                vec4(-.06, 1.11, -.71, .125), vec4(-.44, 1.34, -.28, .120));
const vec3 LOBE_AXES[LOBES] = vec3[](vec3(.86, 1.05, .95), vec3(.80, 1.02, 1.0), vec3(1.0, .78, 1.05), vec3(1.0, .78, 1.0), vec3(.95, 1.10, .74),
                                     vec3(.9, .85, 1.0), vec3(.9, 1.1, .72), vec3(.85, .9, 1.1), vec3(1.05, 1.0, .72), vec3(.8, 1.1, 1.0));
/// Windows onto its ribs: ellipsoids in which the flesh is sunk.
const int GAPS = 4;
const vec3 GAP[GAPS] = vec3[](vec3(.25, .90, .46), vec3(-.27, .91, .46), vec3(.56, 1.07, -.20), vec3(-.56, 1.09, -.21));
const vec3 GAP_AXES[GAPS] = vec3[](vec3(.215, .175, .24), vec3(.215, .170, .24), vec3(.25, .25, .25), vec3(.25, .24, .24));

float gap(vec3 p) {
    float d = 9.0;
    p += (vec3(noise(p * 8.0), noise(p * 8.0 + 9.0), noise(p * 8.0 + 23.0)) - .5) * .07;
    for (int i = 0; i < GAPS; ++i) d = min(d, ball(p, GAP[i], GAP_AXES[i]));
    return d;
}

uniform int lumps;                        // boils set on the surface by build_body.py: xyz, radius
uniform vec4 lump[260];
uniform bool plain;                       // the shape without its fine skin, for shadows and for laying things on it

uniform bool shut;                        // its skin before anything broke through it

void limbs(vec3 p, inout Flesh f, float body) {
    float d = 9.0, sum = 0.0, red = 0.0, gone = 0.0;
    vec3 way = vec3(0);
    vec4 grain = vec4(0);
    #define SEG(A, B, RA, RB, K, R0, R1) { float s = bone(p, A, B, RA, RB); float w = exp(-max(s, 0.0) * 28.0); float h = along01(p, A, B), l = length((B) - (A)); \
        grain += vec4(p - mix(A, B, h), gone + h * l) * w; gone += l; \
        way += normalize((B) - (A)) * w; red += mix(R0, R1, h) * w; sum += w; d = smin(d, s, K); }
    for (int i = 0; i < 4; ++i) {
        vec3 hip = LEG[i * 3], knee = LEG[i * 3 + 1], foot = LEG[i * 3 + 2];
        if (length(p - (hip + foot) * .5) > .95) continue;
        gone = float(i) * 3.0;
        SEG(hip, knee, .225, .165, .07, 0.0, .15)
        vec3 shin = mix(knee, foot, .55) + (i < 2 ? vec3(0, 0, .035) : vec3(0, 0, -.03));
        SEG(knee, shin, .150, .108, .06, .15, .7)
        SEG(shin, foot - vec3(0, .03, 0), .108, .112, .06, .7, 1.0)
        vec3 heel = foot * vec3(1, 0, 1) + vec3(0, .085, 0), last = vec3(0);
        for (int k = 0; k < 4; ++k) {
            vec3 tip = TOE[i * 4 + k], mid = mix(heel, tip, .55) + vec3(0, .028, 0);
            gone = float(i) * 3.0 + .75;
            SEG(heel, mid, .088, .046, .06, 1.0, 1.0)
            SEG(mid, tip + vec3(0, .006, 0), .046, .036, .02, 1.0, 1.0)
            if (k > 0) d = smin(d, web(p, heel, mix(heel, last, .97), mix(heel, tip, .97)) - .022, .045);
            last = tip;
        }
    }
    for (int i = 0; i < 14; ++i) {
        vec3 a = TENT[i], b = TENT[i + 1];
        if (length(p - a) > .6) continue;
        gone = 15.0 + float(i) * .13;
        float t = float(i) / 14.0, u = float(i + 1) / 14.0;
        SEG(a, b, mix(.165, .070, pow(t, .6)), mix(.165, .070, pow(u, .6)), .03, min(1.0, .15 + 2.2 * t), min(1.0, .15 + 2.2 * u))
    }
    vec3 club = TENT[14];
    d = smin(d, ball(p, club + CLUB_WAY * .055, vec3(.158)) + .018 * (noise(p * 14.0) - .5), .07);
    for (int i = 0; i < SPIKES; ++i) d = smin(d, length(p - SPIKE[i]) - .034, .030);
    if (length(p - ARM[2]) < 1.05) {
        gone = 20.0;
        SEG(ARM[0], ARM[1], .19, .150, .08, 0.0, .05)
        SEG(ARM[1], ARM[2], .135, .088, .05, .05, .35)
        d = smin(d, length(p - ARM[2] - vec3(.02, .01, -.03)) - .088, .04);
        SEG(ARM[2], ARM[3], .086, .056, .05, .35, 1.0)
        for (int i = 0; i < 4; ++i) {
            vec3 a = FINGER[i * 3], b = FINGER[i * 3 + 1], c = FINGER[i * 3 + 2];
            gone = 21.4;
            SEG(ARM[3], a, .054, .040, .04, 1.0, 1.0)
            SEG(a, b, .038, .032, .015, 1.0, 1.0)
            d = smin(d, length(p - b) - .037, .012);
            SEG(b, c, .032, .018, .008, 1.0, 1.0)
        }
    }
    f.along = sum > 1e-5 ? way / sum : vec3(0, -1, 0);
    f.grain = sum > 1e-5 ? grain / sum : vec4(0);
    f.red = sum > 1e-5 ? red / sum : 0.0;
    f.limb = smoothstep(.05, -.03, d - body);
    f.d = smin(body, d, .085);
}

Flesh flesh(vec3 p) {
    Flesh f = Flesh(9.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, vec3(0, -1, 0), vec4(0), 0.0);
    float body = bulk(p);
    float hole = gap(p), open = 1.0 - smoothstep(-.035, .012, hole);
    limbs(p, f, body);
    if (shut) return f;
    open *= smoothstep(-.20, -.02, f.d) * (1.0 - .8 * f.limb);
    float rim = exp(-pow(hole - .012, 2.0) / .0006) * smoothstep(-.12, 0.0, f.d);
    f.d += open * .080 - rim * .016;
    f.red *= f.limb;
    float skin = f.d;

    // boils
    float crest = 0.0;
    for (int i = 0; i < lumps; ++i) {
        float r = lump[i].w, s = length(p - lump[i].xyz) - r;
        if (s < .06) {
            f.d = smin(f.d, s, .012 + r * .16);
            crest = max(crest, smoothstep(.02, -.01, s));
        }
    }

    // lobes of brain, each in a torn collar of skin
    float lobe = 9.0, size = .04;
    for (int i = 0; i < LOBES; ++i) {
        float s = ball(p, LOBE[i].xyz, LOBE[i].w * LOBE_AXES[i]);
        if (s < lobe) { lobe = s; size = mix(.028, .037, smoothstep(.10, .22, LOBE[i].w)); }
    }
    if (lobe < .1) {
        float deep = 1.0 - folds(p, size);
        float b = lobe + (plain ? .006 : .024 * deep - .010);
        float collar = length(vec2(lobe - .002, f.d)) - .017 - .012 * noise(p * 24.0);
        f.d = smin(f.d, collar, .022);
        f.brain = smoothstep(.006, -.004, b - f.d);
        f.d = smin(f.d, b, .008);
        f.cut = deep;
    }

    // the maw: a lip along its edge, sinews across its corners, folds down its throat
    float m = maw(p);
    if (m < .16) {
        float lip = length(vec2(f.d - .004, m - .004)) - .030 - .020 * noise(p * 17.0 + 3.0) + .008 * noise(p * 45.0);
        f.d = smin(f.d, lip, .035);
        float rings = plain ? 0.0 : .012 * sin(length(p - vec3(-.03, 1.75, .95)) * 78.0 + 5.0 * noise(p * 7.0)) + .010 * (noise(p * 28.0) - .5);
        f.d = smax(f.d, -(m + rings * smoothstep(.72, .55, p.z)), .030);
        f.mouth = smoothstep(.062, .020, m) * smoothstep(-.16, -.06, p.z);
        for (int i = 0; i < SINEWS; ++i) {
            vec3 a = SINEW[i * 2], b = SINEW[i * 2 + 1];
            float h = along01(p, a, b), r = SINEW_R[i] * (.55 + 1.6 * pow(abs(h - .5) * 2.0, 2.2));
            vec3 q = p - mix(a, b, h);
            float s = length(q) - r;
            if (s < .08) { f.d = smin(f.d, s, .030); f.mouth = max(f.mouth, smoothstep(.02, 0.0, s)); }
        }
    }

    f.raw = open * (1.0 - f.mouth) * smoothstep(.02, .0, abs(skin - f.d) - .02);
    if (plain) return f;

    // ---- its skin
    float bare = (1.0 - f.brain) * (1.0 - f.mouth) * (1.0 - f.raw);
    float body01 = bare * (1.0 - f.limb * .75);
    float where = smoothstep(.36, .60, noise(p * 3.7 + 11.0) + .22 * smoothstep(.0, -.6, p.z) + .10 * smoothstep(1.2, .6, p.y));
    vec3 q = p + (vec3(noise(p * 7.0), noise(p * 7.0 + 9.0), noise(p * 7.0 + 23.0)) - .5) * .05;
    float big = domes(q * 7.5), mid = domes(q * 17.0 + 5.0), small = domes(q * 44.0);
    f.d -= body01 * (.30 + .70 * where) * big * .034;
    f.d -= bare * (1.0 - f.red * .75) * mid * .013 * (.35 + .65 * where) * (1.0 - .6 * crest);
    f.d -= bare * (1.0 - f.red * .6) * small * .0030;
    // creases running round it, and sinews along the limbs
    vec3 g = f.grain.xyz + f.grain.w * vec3(.11, .13, .09);
    float cord = noise(g * 27.0 + 3.0), thin = 1.0 - abs(noise(g * 66.0) * 2.0 - 1.0);
    f.d -= f.limb * (1.0 - f.brain) * (.35 + .65 * f.red) * (.022 * cord * cord + .0035 * thin * thin + .009 * domes(p * 14.0) * noise(p * 5.0));
    f.d += f.raw * .012 * (noise(vec3(p.x * 20.0, p.y * 60.0, p.z * 20.0)) - .5);
    f.d -= f.mouth * .006 * noise(p * 60.0);
    // veins
    float v = abs(noise(p * 6.0 + 1.5 * noise(p * 4.0)) - .5);
    f.d -= bare * .0045 * exp(-v * v * 900.0) * smoothstep(.45, .6, noise(p * 2.7 + 4.0));
    // bile running down it
    float drop = noise(vec3(p.x * 12.0, p.y * 1.6, p.z * 12.0)) + .16 * noise(p * vec3(26, 5, 26)) + .16 * (noise(p * 2.3) - .5);
    f.slime = smoothstep(.76, .92, drop - .05 * f.limb) * (1.0 - f.mouth) * smoothstep(.12, .3, p.y);
    f.d -= .012 * f.slime;
    return f;
}

float map(vec3 p) { return flesh(p).d; }
vec3 slope(vec3 p, float e) {
    vec2 k = vec2(1, -1);
    return normalize(k.xyy * map(p + k.xyy * e) + k.yyx * map(p + k.yyx * e) + k.yxy * map(p + k.yxy * e) + k.xxx * map(p + k.xxx * e));
}

float trunkAndMore(vec3 p) { return map(p); }

/// 0..1: how much of the open air a point sees past the body.
float air(vec3 p, vec3 n) {
    float seen = 0.0, most = 0.0;
    vec3 s = normalize(abs(n.y) < .9 ? cross(n, vec3(0, 1, 0)) : cross(n, vec3(1, 0, 0))), t = cross(n, s);
    for (int i = 0; i < 20; ++i) {
        float u = (float(i) + .5) / 20.0, a = float(i) * 2.399963, r = sqrt(u) * .97;
        vec3 w = normalize(s * r * cos(a) + t * r * sin(a) + n * sqrt(1.0 - r * r));
        float x = .012, free = 1.0;
        for (int k = 0; k < 9 && free > .02; ++k) {
            float d = trunkAndMore(p + n * .006 + w * x);
            free = min(free, clamp(d / x * 2.6 + .1, 0.0, 1.0));
            x += max(d, .02 + .03 * float(k));
        }
        seen += free;
        most += 1.0;
    }
    return seen / most;
}

// ---- paint --------------------------------------------------------------------------------------------------------
struct Paint { vec3 color; float rough; float shine; };
vec3 rgb(float r, float g, float b) { return vec3(r, g, b) / 255.0; }          // sRGB
vec3 three(vec3 a, vec3 b, vec3 c, float t) { return t < .5 ? mix(a, b, t * 2.0) : mix(b, c, t * 2.0 - 1.0); }

Paint paintFlesh(vec3 p, vec3 n, Flesh f) {
    float e = .016, near = clamp(map(p + n * e) / e, 0.0, 1.0), far = clamp(map(p + n * .05) / .05, 0.0, 1.0);
    float proud = clamp(.5 - (map(p - n * .012) + .012) * 55.0, 0.0, 1.0);        // edges and tops
    float n1 = fbm(p * 5.0 + 3.0), n2 = fbm(p * 17.0), n3 = noise(p * 70.0), n4 = noise(p * 190.0);
    float lit = clamp(.10 + .42 * near * far + .55 * (n2 - .5) + .30 * (n3 - .5) + .10 * (n4 - .5) + .22 * proud, 0.0, 1.0);

    vec3 hide = three(rgb(40, 27, 17), rgb(126, 98, 66), rgb(203, 178, 136), lit);
    hide = mix(hide, hide * vec3(1.10, .80, .74), smoothstep(.50, .72, n1) * .8);                          // sore patches
    hide = mix(hide, three(rgb(44, 31, 12), rgb(114, 88, 42), rgb(178, 150, 88), lit), smoothstep(.50, .34, n1) * .6);  // jaundice
    float speck = smoothstep(.73, .80, noise(p * 46.0 + 8.0)) * .5;
    hide = mix(hide, rgb(86, 40, 30), speck * smoothstep(.45, .6, n1));

    float strand = noise((f.grain.xyz + f.grain.w * vec3(.11, .13, .09)) * 60.0);
    vec3 pink = three(rgb(46, 15, 14), rgb(133, 66, 58), rgb(203, 142, 122), clamp(lit * .95 + .30 * (strand - .5), 0.0, 1.0));
    pink = mix(pink, pink * vec3(.86, .62, .74), smoothstep(.5, .7, n1) * .6);
    vec3 c = mix(hide, pink, clamp(f.red * 1.15 + (n2 - .5) * .7 * f.limb, 0.0, 1.0));
    float vein = abs(noise(p * 6.0 + 1.5 * noise(p * 4.0)) - .5);
    vein = exp(-vein * vein * 1400.0) * smoothstep(.45, .6, noise(p * 2.7 + 4.0));
    c = mix(c, c * vec3(.66, .50, .58), vein * .6);
    float rough = .52 + .25 * (n2 - .5), shine = .26 + .20 * smoothstep(.4, .7, n1);

    float top = clamp(1.0 - f.cut * 1.1, 0.0, 1.0);
    vec3 brain = three(rgb(66, 22, 20), rgb(164, 104, 88), rgb(214, 172, 146), clamp(top * .95 + .22 * (n2 - .5) + .12 * (n3 - .5), 0.0, 1.0));
    brain = mix(brain, rgb(150, 40, 36), .45 * smoothstep(.022, .0, abs(noise(p * 24.0 + 3.0 * noise(p * 11.0)) - .5)));
    brain = mix(brain, brain * rgb(196, 170, 96) * 1.15, smoothstep(.55, .75, noise(p * 6.0 + 3.0)) * .6);
    c = mix(c, brain, f.brain);
    rough = mix(rough, .36, f.brain);
    shine = mix(shine, .46, f.brain);

    float fibre = noise(vec3(p.x * 30.0, p.y * 130.0, p.z * 30.0)) * .6 + n3 * .4;
    vec3 raw = three(rgb(16, 3, 3), rgb(74, 17, 14), rgb(142, 62, 46), clamp(-.02 + .62 * fibre + .30 * near, 0.0, 1.0));
    c = mix(c, raw, f.raw);
    rough = mix(rough, .34, f.raw);
    shine = mix(shine, .5, f.raw);

    float deep = smoothstep(.72, .22, p.z);
    vec3 gum = three(rgb(52, 9, 11), rgb(134, 44, 42), rgb(204, 118, 104), clamp(lit + .1, 0.0, 1.0));
    gum = mix(gum, three(rgb(5, 1, 2), rgb(48, 8, 10), rgb(98, 24, 22), clamp(lit, 0.0, 1.0)), smoothstep(.0, .55, deep));
    gum *= mix(1.0, .22, smoothstep(.45, 1.0, deep));
    c = mix(c, gum, f.mouth);
    rough = mix(rough, .30, f.mouth);
    shine = mix(shine, .55 * (1.0 - .6 * deep), f.mouth);

    // bile: in every crease, and running
    float pool = clamp((1.0 - near) * 1.3 - .25 + .5 * (n1 - .5), 0.0, 1.0) * (1.0 - f.mouth) * (1.0 - .6 * f.red) * (1.0 - .8 * f.raw);
    vec3 bile = three(rgb(36, 22, 5), rgb(108, 74, 20), rgb(182, 140, 60), clamp(.35 + .5 * proud + .5 * (n2 - .5), 0.0, 1.0));
    c = mix(c, bile, max(f.slime * .86, pool * .55));
    rough = mix(rough, .16, max(f.slime, pool * .8));
    shine = mix(shine, .85, max(f.slime, pool * .6));
    return Paint(clamp(c, 0.0, 1.0), clamp(rough, .1, 1.0), clamp(shine, 0.0, 1.0));
}

/// Teeth, claws, ribs, studs (kind 1..4) and strings of bile (5); u runs from the root to the tip.
Paint paintPiece(vec3 p, vec3 n, float kind, float u) {
    float n1 = fbm(p * 24.0), n2 = noise(p * 90.0), n3 = noise(p * 260.0);
    if (kind > 4.5) {
        vec3 c = three(rgb(48, 30, 8), rgb(112, 80, 26), rgb(178, 146, 78), clamp(.30 + .9 * (n1 - .5) + .30 * n.y, 0.0, 1.0));
        if (u < -.5) c = mix(c, rgb(186, 160, 124), .55);        // spittle
        return Paint(c, .12, .95);
    }
    float grain = noise(vec3(p.x * 90.0, p.y * 90.0, p.z * 90.0) * .8 + u * 3.0);
    vec3 ivory = three(rgb(98, 68, 40), rgb(184, 154, 108), rgb(232, 214, 176), clamp(.34 + .5 * grain + .4 * (n1 - .5) + .2 * u, 0.0, 1.0));
    float root = kind == 3.0 ? .35 + .5 * smoothstep(.4, .65, n1) : smoothstep(.62, .02, u + .35 * (n1 - .5));
    vec3 stain = kind == 1.0 ? rgb(96, 30, 24) : kind == 3.0 ? rgb(108, 44, 30) : rgb(92, 48, 32);
    ivory = mix(ivory, ivory * .35 + stain * .65, root * .85);
    float split = smoothstep(.020, .0, abs(noise(p * vec3(60, 14, 60)) - .5)) * .6;
    ivory = mix(ivory, rgb(52, 30, 18), split);
    ivory = mix(ivory, rgb(120, 88, 30), smoothstep(.56, .70, fbm(p * 9.0 + 4.0)) * .5);
    return Paint(ivory * (.86 + .28 * n2), .34 + .2 * n1, kind == 1.0 ? .55 : .36);
}
