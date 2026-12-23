"""Step 3: unwrap him and paint him (build/brute/mesh.npz and albedo / normal / orm / emissive images).

The skin's form comes from the dense sculpt; everything else is painted by its kind (build_body.KINDS): sackcloth,
hide, leather, rusted iron, rope, bone, old boards. The third arm is another man's: greyer.

  python bake.py [size]
"""
import sys

import moderngl
import numpy as np
import xatlas
from PIL import Image
from scipy import ndimage
from scipy.spatial import cKDTree

import hood
import rig
import sculpt_file
from build_body import KINDS

OUT = rig.OUT
SIZE = int(sys.argv[1]) if len(sys.argv) > 1 else 3072
# how much of the picture each stuff gets, for its size: the face most, the inside of boards least
SHARE = {"skin": 1.12, "hood": 1.25, "wood": .66, "dark": .06, "cloth": .85, "eye": 2.2, "tooth": 1.6, "flesh": 1.2, "rope": .8, "iron": .85}
VIEWS = 128                                              # directions the sky is looked for in
TURN = np.linalg.qr(np.array([[.71, .32, -.62], [-.25, .94, .21], [.65, .01, .75]]))[0].astype("f4")   # no grain along the axes


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-12)


def normals(P, I):
    f = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]])
    n = np.zeros((len(P), 3))
    for k in range(3):
        for a in range(3):
            n[:, a] += np.bincount(I[:, k], f[:, a], len(P))
    return unit(n)


def in_parts(f, size=300000):
    def run(q, *a, **k):
        return np.concatenate([f(q[n:n + size], *a, **k) for n in range(0, len(q), size)]) if len(q) else np.zeros(0, "f4")
    return run


@in_parts
def noise(P, scale, seed):
    """Value noise on points."""
    q = P @ TURN * scale + seed * 17.3
    c = np.floor(q).astype(np.int64)
    f = (q - c).astype("f4")
    f = f * f * (3 - 2 * f)
    out = np.zeros(len(P), "f4")
    for d in range(8):
        o = np.array([d & 1, d >> 1 & 1, d >> 2 & 1])
        h = ((c + o) * np.array([73856093, 19349663, 83492791])).sum(1) & 0xFFFFFFFF
        h = ((h ^ (h >> 13)) * 1274126177) & 0xFFFFFFFF
        h = (h ^ (h >> 16)) & 0xFFFFFF
        out += (np.where(o, f, 1 - f).prod(1) * (h / 16777216.0)).astype("f4")
    return out


@in_parts
def veins(P, scale, seed):
    q = P + .03 * np.stack([noise(P, scale * .9, seed + k) - .5 for k in (1, 2, 3)], 1)
    a = np.abs(noise(q, scale, seed + 4) + .5 * noise(q, scale * 2.1, seed + 5) - .75)
    return np.clip(1 - a / .045, 0, 1) ** 1.5


def sky(ctx, P, I, pts, nrm):
    """How much open sky every point sees, from depth pictures out of many directions."""
    res = 1024
    mid, size = (P.min(0) + P.max(0)) / 2, .95 / (np.linalg.norm(np.ptp(P, 0)) / 2)
    P, pts = (P - mid) * size, (pts - mid) * size
    pr = ctx.program(vertex_shader="#version 330\nin vec3 p;uniform mat3 m;out float d;void main(){vec3 q=m*p;d=q.z;gl_Position=vec4(q.xy,-q.z*.5,1);}",
                     fragment_shader="#version 330\nin float d;out float o;void main(){o=d;}")
    va = ctx.vertex_array(pr, [(ctx.buffer(P.astype("f4").tobytes()), "3f", "p")], ctx.buffer(I.astype("u4").tobytes()))
    tex = ctx.texture((res, res), 1, dtype="f4")
    fb = ctx.framebuffer([tex], ctx.depth_renderbuffer((res, res)))
    ctx.enable(moderngl.DEPTH_TEST)
    k = np.arange(VIEWS) + .5
    y, a = 1 - 2 * k / VIEWS, np.pi * (1 + 5 ** .5) * k
    dirs = np.stack([np.sqrt(1 - y * y) * np.cos(a), y, np.sqrt(1 - y * y) * np.sin(a)], 1)
    got, total = np.zeros(len(pts), "f4"), np.full(len(pts), 1e-6, "f4")
    from_ = (pts + nrm * .0016 * size).astype("f4")
    for d in dirs:
        r = unit(np.cross([0, 1, 0.01], d))
        M = np.stack([r, np.cross(d, r), d]).astype("f4")
        fb.use()
        fb.clear(-9, 0, 0, 0)
        pr["m"].write(M.T.astype("f4").tobytes())
        va.render()
        depth = np.frombuffer(tex.read(), "f4").reshape(res, res)
        w = np.clip(nrm @ d.astype("f4"), 0, 1)
        on = np.flatnonzero(w > .02)
        q = from_[on] @ M.T
        px = np.clip(((q[:, :2] + 1) * .5 * res).astype(int), 0, res - 1)
        got[on] += w[on] * (depth[px[:, 1], px[:, 0]] < q[:, 2] + .003 * size)
        total += w
    ctx.disable(moderngl.DEPTH_TEST)
    return got / total


def unwrap(P, I, N, part, share):
    """xatlas, many parts at once on several threads; kept until the mesh changes."""
    import hashlib

    kept, key = OUT / "atlas.npz", hashlib.md5(P.tobytes() + I.tobytes() + share.tobytes() + bytes([SIZE >> 8])).hexdigest()
    if kept.exists():
        z = np.load(kept)
        if str(z["key"]) == key:
            return z["V"], z["F"], z["UV"]
    atlas = xatlas.Atlas()
    big = np.bincount(part)
    groups = [np.flatnonzero(part == g) for g in np.flatnonzero(big > 1500)] + [np.flatnonzero((big[part] <= 1500) & (part % 24 == k)) for k in range(24)]
    maps = []
    for tris in groups:
        if len(tris) == 0:
            continue
        u, inv = np.unique(I[tris], return_inverse=True)
        maps.append(u)
        atlas.add_mesh((P[u] * share[u][:, None] * rig.SCALE).astype("f4"), inv.reshape(-1, 3).astype("u4"), N[u].astype("f4"))
    co = xatlas.ChartOptions()
    co.max_cost = 3.2
    co.normal_deviation_weight = 1.4
    po = xatlas.PackOptions()
    po.resolution, po.padding, po.bilinear, po.bruteForce = SIZE, 3, True, False
    atlas.generate(co, po)
    V, F, UV, n = [], [], [], 0
    for k, u in enumerate(maps):
        v, f, uv = atlas[k]
        V.append(u[v])
        F.append(f.astype(int) + n)
        UV.append(uv)
        n += len(v)
    V, F, UV = np.concatenate(V), np.concatenate(F), np.concatenate(UV)
    UV = UV * np.array([atlas.width, atlas.height]) / max(atlas.width, atlas.height)
    print("charts", atlas.chart_count, "atlas", atlas.width, atlas.height, "use", round(float(atlas.utilization), 3), flush=True)
    np.savez(kept, key=key, V=V, F=F, UV=UV)
    return V, F, UV


def main():
    b = np.load(OUT / "body.npz")
    P, I, J, W = (b[k] for k in ("P", "I", "J", "W"))
    N = normals(P, I)
    share = np.ones(len(P))
    for k in range(3):
        share[I[:, k]] = np.array([SHARE.get(k, 1.0) for k in KINDS])[b["kind"]]
    V, F, UV = unwrap(P, I, N, b["part"].astype(int), share)
    X, Nn = P[V], N[V]
    kind, box, part = (np.zeros(len(P), t) for t in ("u1", bool, "u2"))
    for k in range(3):
        kind[I[:, k]], box[I[:, k]], part[I[:, k]] = b["kind"], b["box"], b["part"]
    d1, d2 = X[F[:, 1]] - X[F[:, 0]], X[F[:, 2]] - X[F[:, 0]]
    q1, q2 = UV[F[:, 1]] - UV[F[:, 0]], UV[F[:, 2]] - UV[F[:, 0]]
    s = np.sign(q1[:, 0] * q2[:, 1] - q1[:, 1] * q2[:, 0])[:, None]
    tu, tv = (d1 * q2[:, 1:] - d2 * q1[:, 1:]) * s, (d2 * q1[:, :1] - d1 * q2[:, :1]) * s
    T, B = np.zeros_like(X), np.zeros_like(X)
    for k in range(3):
        np.add.at(T, F[:, k], tu)
        np.add.at(B, F[:, k], tv)
    T -= Nn * (T * Nn).sum(1, keepdims=True)
    bad = np.linalg.norm(T, axis=1) < 1e-12
    T[bad] = np.cross(Nn[bad], [0.31, 0.9, 0.2])
    T = unit(T)
    hand = np.where((np.cross(Nn, T) * B).sum(1) < 0, -1.0, 1.0)
    mesh = dict(P=rig.metres(X), N=Nn, T=np.concatenate([T, hand[:, None]], 1), UV=UV, J=J[V], W=W[V], I=F, kind=kind[V], box=box[V])
    print("vertices", len(X), "triangles", len(F), flush=True)

    # ---- the atlas as points on him ---------------------------------------------------------------
    names = np.array(rig.NAMES)
    grafted = (W * np.isin(J, np.flatnonzero(np.char.endswith(names, "_t")))).sum(1)
    ctx = moderngl.create_standalone_context()
    pr = ctx.program(
        vertex_shader="#version 330\nin vec2 u;in vec3 p;in vec3 n;in vec4 t;in vec4 e;out vec3 P;out vec3 N;out vec4 T;out vec4 E;"
                      "void main(){P=p;N=n;T=t;E=e;gl_Position=vec4(u*2-1,0,1);}",
        fragment_shader="#version 330\nin vec3 P;in vec3 N;in vec4 T;in vec4 E;layout(location=0) out vec4 a;layout(location=1) out vec4 b;layout(location=2) out vec4 c;layout(location=3) out vec4 d;"
                        "void main(){a=vec4(P,1);b=vec4(N,0);c=T;d=E;}")
    data = np.concatenate([UV, X, Nn, T, hand[:, None], kind[V][:, None], b["along"][V][:, None], box[V][:, None], grafted[V][:, None]], 1).astype("f4")
    va = ctx.vertex_array(pr, [(ctx.buffer(data.tobytes()), "2f 3f 3f 4f 4f", "u", "p", "n", "t", "e")], ctx.buffer(F.astype("u4").tobytes()))
    tex = [ctx.texture((SIZE, SIZE), 4, dtype="f4") for _ in range(4)]
    fb = ctx.framebuffer(tex)
    fb.use()
    fb.clear()
    va.render()
    a, b_, c_, e_ = (np.frombuffer(t.read(), "f4").reshape(SIZE, SIZE, 4) for t in tex)
    mask = a[..., 3] > .5
    pts, nl, tl, hd = a[mask][:, :3], unit(b_[mask][:, :3]), c_[mask][:, :3], c_[mask][:, 3]
    kd, al, bx, gr = np.round(e_[mask][:, 0]).astype("u1"), e_[mask][:, 1], e_[mask][:, 2] > .5, e_[mask][:, 3]
    del a, b_, c_, e_
    for t in tex:
        t.release()
    tl = unit(tl - nl * (tl * nl).sum(1, keepdims=True))
    is_ = {k: kd == i for i, k in enumerate(KINDS)}
    print("texels used", mask.mean().round(3), {k: round(float(v.mean()), 3) for k, v in is_.items()}, flush=True)

    # form: the nearest patch of the dense sculpt that faces the same way
    n = len(pts)
    nh, small, large, mark = nl.copy(), np.zeros(n, "f4"), np.zeros(n, "f4"), np.ones(n, "f4")
    from scipy.sparse import coo_matrix, diags
    HP, HI, HC = sculpt_file.load("body")
    HN = normals(HP, HI).astype("f4")
    e = np.concatenate([HI[:, :2], HI[:, 1:], HI[:, [2, 0]]])
    A = coo_matrix((np.ones(len(e) * 2, "f4"), (np.r_[e[:, 0], e[:, 1]], np.r_[e[:, 1], e[:, 0]])), shape=(len(HP),) * 2).tocsr()
    A = diags(1 / np.asarray(A.sum(1)).ravel()).dot(A).astype("f4")
    L, soft = [], HP
    for k in range(40):
        soft = A @ soft
        if k in (5, 39):
            L.append(((HP - soft) * HN).sum(1))
    lum = np.maximum(HC, 0) ** 2.2 @ np.array([.3, .5, .2])
    tone = lum
    for k in range(24):
        tone = A @ tone
    marks = np.clip(lum / np.maximum(tone, 1e-3), 0, 2)
    tree = cKDTree(HP)
    on = np.flatnonzero(is_["skin"])
    for q in np.array_split(on, max(1, len(on) // 300000)):
        d, i = tree.query(pts[q], k=6, workers=6)
        w = np.clip(np.einsum("tkc,tc->tk", HN[i], nl[q]) - .1, 0, 1) / (d + 4e-4) ** 2 + 1e-6
        w /= w.sum(1, keepdims=True)
        nh[q] = unit((HN[i] * w[..., None]).sum(1))
        small[q], large[q], mark[q] = (L[0][i] * w).sum(1) / .0005, (L[1][i] * w).sum(1) / .0018, (marks[i] * w).sum(1)
    del A, HN, L, soft, tree

    # light: on every other point, he and his coffin apart (it will not stay where it hangs now)
    grid = np.zeros(mask.shape, bool)
    grid[::2, ::2] = True
    some = grid[mask]
    ao = np.ones(n, "f4")
    for own in (False, True):
        q = np.flatnonzero(some & (bx == own))
        ao[q] = sky(ctx, P, I[b["box"] == own], pts[q], nh[q])
    im, have = np.zeros(mask.shape, "f4"), mask & grid
    im[mask] = ao
    i = ndimage.distance_transform_edt(~have, return_distances=False, return_indices=True).astype("i4")
    im = im[i[0], i[1]]
    ao = ndimage.gaussian_filter(im, .8)[mask]
    del im, i
    print("light", flush=True)

    # ---- paint ------------------------------------------------------------------------------------
    rgb, rough, metal, height, glow = np.zeros((n, 3), "f4"), np.full(n, .8, "f4"), np.zeros(n, "f4"), np.zeros(n, "f4"), np.zeros((n, 3), "f4")
    C = lambda *v: np.array(v, "f4")  # noqa: E731
    mix = lambda a, b, t: a + (b - a) * t[:, None]  # noqa: E731
    z = np.load(OUT / "seams.npz")
    cut = cKDTree(np.concatenate([z[k] for k in z.files]))
    sewn = cKDTree(np.concatenate([np.stack([np.interp(np.linspace(0, len(p) - 1, 300), np.arange(len(p)), p[:, k]) for k in range(3)], 1) for p in hood.seams()]))

    q = np.flatnonzero(is_["skin"])
    p, x, y, zz = pts[q], *pts[q].T
    n0, n1, n2, n3 = noise(p, 8, 9), noise(p, 38, 1), noise(p, 140, 2), noise(p, 420, 3)
    light = np.clip(.56 + .13 * large[q] + .10 * small[q] + .45 * (mark[q] - 1) + .30 * (n1 - .5) + .14 * (n2 - .5), 0, 1)
    deep, flesh, pale = C(.056, .022, .017), C(.168, .090, .068), C(.285, .190, .145)
    c = np.where(light[:, None] < .5, mix(deep, flesh, light * 2), mix(flesh, pale, light * 2 - 1))
    c = mix(c, c * C(.66, .58, .74), step(.52, .74, n0 * .6 + noise(p, 19, 11) * .4))                                   # bruises
    c = mix(c, c.mean(1, keepdims=True) * C(1.12, 1.02, .76), step(.55, .72, noise(p, 13, 12)) * .55)                   # and old, yellow ones
    c = mix(c, c.mean(1, keepdims=True) * C(1.10, 1.04, .84) * 1.08, step(.3, .7, gr[q]) * .72)                         # another man's arm
    v = veins(p, 17, 20) * step(.40, .62, noise(p, 11, 30))
    c *= 1 - .40 * v[:, None] * C(1, .75, .55)
    dist = cut.query(p, workers=6)[0].astype("f4")
    sore = step(.016, .003, dist + .006 * (n1 - .5))
    c = mix(c, C(.140, .030, .024) * (.6 + .8 * n2)[:, None], sore * .66)
    c = mix(c, C(.030, .005, .005), step(.0026, .0010, dist + .0006 * (n3 - .5)))
    slash = np.clip(1 - np.abs(noise(p * C(.35, 1.0, .35), 34, 41) - .5) / .012, 0, 1) * step(.60, .70, noise(p, 10, 42))
    c = mix(c, C(.20, .026, .020), slash * .85)
    dirt = np.maximum(step(-.36, -.48, y), step(-.05, -.17, y) * step(.17, .2, np.abs(x)) * .8) * (.55 + .6 * n1)
    c = mix(c, C(.050, .032, .020), np.clip(dirt * .72 + .35 * step(.62, .8, noise(p, 24, 44)), 0, .85))
    c *= (.40 + .60 * step(.0, .80, ao[q]))[:, None]
    rgb[q], rough[q] = c, .56 + .18 * (n2 - .5) + .12 * dirt - .22 * sore
    height[q] = .0009 * (n2 - .5) + .0006 * (n3 - .5) + .0011 * v - .0035 * step(.0032, .0008, dist) + .0022 * step(.012, .004, dist) * step(.001, .004, dist) - .0016 * slash
    glow[q] = c * C(.14, .05, .035)
    # toe and finger nails would go here; the sculpt has none

    def weave(p, nn, f):
        """Sackcloth: threads over and under. Two directions out of three, by the way it faces."""
        best = np.argmax(np.abs(nn), 1)
        u = np.where(best == 0, p[:, 2], p[:, 0]) * rig.SCALE
        w = np.where(best == 1, p[:, 2], p[:, 1]) * rig.SCALE
        a, b = np.sin(u * f), np.sin(w * f)
        return np.maximum(a * np.sign(np.sin(w * f * .5)), b * -np.sign(np.sin(u * f * .5)))

    def stuff(name, dark, mid, lit, f, seed, thread):
        q = np.flatnonzero(is_[name])
        p = pts[q]
        n0, n1, n2, n3 = noise(p, 9, seed), noise(p, 34, seed + 1), noise(p, 130, seed + 2), noise(p, 480, seed + 3)
        fold = noise(p * C(1, .22, 1), 60, seed + 4)
        t = np.clip(.5 + .75 * (n0 - .5) + .5 * (n1 - .5) + .45 * (fold - .5) + .25 * (n3 - .5), 0, 1)
        c = np.where(t[:, None] < .5, mix(dark, mid, t * 2), mix(mid, lit, t * 2 - 1))
        w = weave(p, nl[q], f)
        c *= (1 + .16 * w * thread)[:, None]
        c *= (.42 + .58 * step(0, .85, ao[q]))[:, None]
        height[q] = .0011 * w * thread + .0030 * (fold - .5) + .0012 * (n2 - .5)
        rough[q] = .90 - .10 * n1
        return q, p, c, n0, n1, n2, n3

    # the sack over his head, and the collar cut from the same cloth
    q, p, c, n0, n1, n2, n3 = stuff("hood", C(.075, .050, .020), C(.200, .145, .062), C(.300, .225, .105), 780, 60, .8)
    head = step(.255, .285, p[:, 1]) * step(.10, .085, np.abs(p[:, 0]))
    eye = np.min([np.linalg.norm((p - e) * C(1, 1, .8), axis=1) for e in hood.EYES], 0)
    c = mix(c, C(.055, .010, .008) * (.6 + .8 * n1)[:, None], step(.027, .014, eye + .006 * (n1 - .5)) * .93)
    up, low = hood.lips(p[:, 0])
    v = p[:, 1] - hood.MOUTH[1]
    lip = np.hypot(np.maximum(np.maximum(v - up, low - v), 0), np.maximum(np.abs(p[:, 0]) - hood.CORNER, 0)) + .5 * np.maximum(.07 - p[:, 2], 0)
    c = mix(c, C(.120, .014, .011) * (.5 + .9 * n1)[:, None], step(.016, .001, lip + .007 * (n1 - .5)) * .92)
    drip = step(.52, .60, noise(p * C(1, .10, 1), 110, 71)) * step(.24, .29, p[:, 1]) * step(.31, .295, p[:, 1]) * step(.05, .035, np.abs(p[:, 0])) * step(.05, .08, p[:, 2])
    c = mix(c, C(.070, .010, .008), drip * .8)
    nose = step(.013, .006, np.linalg.norm((p - C(0, .356, .125)) * C(1, .6, .6), axis=1))
    c = mix(c, C(.035, .006, .005), nose * .9)
    d = sewn.query(p, workers=6)[0].astype("f4")
    c = mix(c, C(.045, .020, .012), step(.0055, .0012, d + .002 * (n2 - .5)) * .85)
    rag = step(.60, .73, noise(p, 17, 72)) * (1 - head)                                                                  # damp and soil on the collar
    c = mix(c, c * C(.50, .50, .44), rag)
    stain = step(.60, .72, noise(p, 22, 73)) * head
    c = mix(c, c * C(.72, .56, .42), stain)
    rgb[q] = c
    height[q] += -.0030 * step(.0030, .0006, d) + .0010 * step(.010, .004, lip)
    rough[q] -= .30 * step(.010, .001, lip) + .2 * drip

    q, p, c, n0, n1, n2, n3 = stuff("cloth", C(.035, .028, .014), C(.100, .078, .038), C(.165, .132, .070), 640, 80, 1.0)
    hem = step(-.10, -.27, p[:, 1]) * step(-.32, -.28, p[:, 1])
    c = mix(c, c * C(.50, .46, .42), np.clip(hem * .8 + .8 * step(.58, .70, noise(p, 15, 81)), 0, 1))
    c = mix(c, C(.045, .013, .008), step(.64, .74, noise(p * C(1, .45, 1), 19, 82)) * .60)                               # blood, long dry
    rgb[q] = c

    q, p, c, n0, n1, n2, n3 = stuff("leather", C(.035, .018, .009), C(.118, .060, .027), C(.200, .112, .055), 300, 90, .06)
    crack = np.clip(1 - np.abs(noise(p, 75, 91) + .5 * noise(p, 160, 92) - .75) / .05, 0, 1)
    c *= (1 - .45 * crack)[:, None]
    gore = np.maximum(step(.54, .66, noise(p * C(1, .30, 1), 21, 93)), step(.075, .02, np.abs(p[:, 0] + .01)) * step(.02, .06, p[:, 1]) * step(.42, .62, noise(p * C(1, .18, 1), 40, 94))) * (p[:, 2] > 0)
    c = mix(c, C(.060, .009, .007), gore * .82)
    rgb[q], rough[q] = c, .66 + .2 * (n1 - .5) - .24 * gore
    height[q] -= .0012 * crack

    def rust(name, seed, much):
        q = np.flatnonzero(is_[name])
        p = pts[q]
        n1, n2, n3 = noise(p, 45, seed), noise(p, 170, seed + 1), noise(p, 520, seed + 2)
        r = step(.62 - much, .86 - much, n1 * .55 + n2 * .45 + .25 * (1 - ao[q]))
        c = mix(C(.150, .145, .145) * (.55 + .8 * n3)[:, None], C(.150, .058, .024) * (.45 + 1.0 * n2)[:, None], r)
        rgb[q] = c * (.40 + .60 * step(0, .8, ao[q]))[:, None]
        rough[q], metal[q] = .42 + .40 * r + .12 * (n3 - .5), .85 * (1 - r)
        height[q] = .0011 * r * (n2 - .4) + .0005 * (n3 - .5)

    rust("iron", 100, .20)
    rust("wire", 104, .34)

    q = np.flatnonzero(is_["rope"])
    p = pts[q]
    n1, n2, n3 = noise(p, 40, 110), noise(p, 160, 111), noise(p, 520, 112)
    lay = np.sin(al[q] * 260 + 2.2 * np.arctan2(nl[q][:, 0], nl[q][:, 1] + .3))
    c = mix(C(.060, .036, .016), C(.250, .165, .080), np.clip(.42 + .36 * lay + .5 * (n1 - .5) + .5 * (n3 - .5), 0, 1))
    rgb[q], rough[q], height[q] = c * (.45 + .55 * step(0, .8, ao[q]))[:, None], .92, .0019 * lay + .0006 * (n3 - .5)

    for name, seed, dark, lit in (("bone", 120, C(.120, .070, .028), C(.480, .385, .235)), ("tooth", 124, C(.150, .070, .030), C(.520, .400, .230)), ("horn", 128, C(.050, .032, .020), C(.250, .175, .105))):
        q = np.flatnonzero(is_[name])
        p = pts[q]
        n1, n2, n3 = noise(p, 55, seed), noise(p, 190, seed + 1), noise(p * C(1, .3, 1), 420, seed + 2)
        c = mix(dark, lit, np.clip(.62 + .55 * (n1 - .5) + .5 * (n2 - .5) + .3 * (n3 - .5) - .7 * step(.6, .15, ao[q]), 0, 1))
        if name == "tooth":
            root = step(.006, .018, np.abs(p[:, 1] - hood.MOUTH[1] + .003))
            c = mix(c, C(.120, .020, .014), root * .75)
        rgb[q], rough[q], height[q] = c, .50 + .2 * (n2 - .5), .0008 * (n2 - .5) + .0005 * (n3 - .5)

    q = np.flatnonzero(is_["wood"])
    p = pts[q]
    local = (p - rig.SCULPT[rig.INDEX["coffin"]].astype("f4")) * rig.SCALE
    ring = np.floor(p @ C(37, 0, 41))
    n0, n1, n2 = noise(p, 7, 130), noise(p, 40, 131), noise(p, 420, 133)
    grain = noise(np.stack([p[:, 0] * 150, p[:, 1] * 5.5, p[:, 2] * 150], 1), 1.0, 132)
    fine = noise(np.stack([p[:, 0] * 520, p[:, 1] * 14, p[:, 2] * 520], 1), 1.0, 134)
    split = step(.90, .98, 1 - np.abs(noise(np.stack([p[:, 0] * 70, p[:, 1] * 2.2, p[:, 2] * 70], 1), 1.0, 135) - .5) * 2)
    t = np.clip(.48 + .55 * (grain - .5) + .45 * (fine - .5) + .5 * (n0 - .5) + .35 * (n1 - .5), 0, 1)
    c = np.where(t[:, None] < .5, mix(C(.024, .015, .009), C(.090, .056, .032), t * 2), mix(C(.090, .056, .032), C(.175, .122, .078), t * 2 - 1))
    c *= (1 - .75 * split)[:, None]
    damp = step(-1.15, -1.75, local[:, 1] + .35 * (n0 - .5)) * bx[q]                                                     # what it is dragged through
    c = mix(c, C(.030, .022, .016), damp * .65)
    c = mix(c, C(.040, .012, .008), step(.66, .78, noise(p * C(1, .35, 1), 16, 136)) * .55)
    rgb[q], rough[q] = c * (.35 + .65 * step(0, .75, ao[q]))[:, None], .86 - .10 * n1
    height[q] = .0016 * (grain - .5) + .0012 * (fine - .5) - .0030 * split
    del ring

    q = np.flatnonzero(is_["dark"])
    rgb[q], rough[q] = C(.006, .004, .004), 1.0
    q = np.flatnonzero(is_["feather"])
    n2, bar = noise(pts[q], 300, 140), np.sin(al[q] * 420)
    c = mix(C(.300, .275, .235), C(.018, .016, .018), step(.10, .15, al[q] + .02 * (n2 - .5)))
    rgb[q], rough[q], height[q] = c * (.75 + .35 * n2 + .10 * bar)[:, None], .8, .0006 * bar
    q = np.flatnonzero(is_["flesh"])
    n1, n2 = noise(pts[q], 60, 150), noise(pts[q], 200, 151)
    c = C(.120, .012, .012) * (.35 + 1.1 * n1)[:, None] * (.30 + .70 * step(.0, .5, ao[q]))[:, None]
    rgb[q], rough[q], height[q] = c, .26, .0018 * (n2 - .5)

    # eyes: a pale point in a red dark
    q = np.flatnonzero(is_["eye"])
    p = pts[q]
    e = p - hood.EYES[(p[:, 0] < 0).astype(int)].astype("f4")
    r = np.linalg.norm(e[:, :2] - C(0, -.0008), axis=1) / hood.EYE_R + 2 * (e[:, 2] < 0)
    red = C(.150, .018, .014) * (.5 + .9 * noise(p, 260, 160))[:, None] * (1 - .5 * veins(p, 150, 161))[:, None]
    core = step(.44, .26, r)
    rgb[q], rough[q] = mix(red, C(.70, .60, .48), core), .12
    glow[q] = C(1.0, .70, .46) * (.62 * core + .05 * step(.95, .4, r))[:, None]

    rgb = np.clip(rgb, .003, .75)

    # ---- pictures ---------------------------------------------------------------------------------
    near = ndimage.distance_transform_edt(~mask, return_distances=False, return_indices=True).astype(np.int32)

    def image(v):
        v = np.asarray(v, "f4")
        o = np.zeros((SIZE, SIZE) + v.shape[1:], "f4")
        o[mask] = v
        return o[near[0], near[1]]

    hm = ndimage.gaussian_filter(image(height), SIZE / 5000)
    gm = image(pts * rig.SCALE)
    inner = mask & np.roll(mask, -1, 1)
    mpt = np.array([SHARE.get(k, 1.0) for k in KINDS], "f4")[image(kd.astype("f4")).astype(int)]
    mpt = float(np.median((np.linalg.norm(np.roll(gm, -1, 1) - gm, axis=2) * mpt)[inner])) / mpt
    del gm
    print("mm per texel", round(float(np.median(mpt)) * 1000, 2), flush=True)
    gx = (np.roll(hm, -1, 1) - np.roll(hm, 1, 1)) / (2 * mpt)
    gy = (np.roll(hm, -1, 0) - np.roll(hm, 1, 0)) / (2 * mpt)
    ok = ndimage.binary_erosion(mask)
    gx, gy = np.where(ok, gx, 0)[mask], np.where(ok, gy, 0)[mask]
    bl = np.cross(nl, tl) * hd[:, None]
    nt = np.stack([(nh * tl).sum(1), (nh * bl).sum(1), np.maximum((nh * nl).sum(1), .15)], 1)
    nt = nt / nt[:, 2:]
    nt[:, 0] -= gx
    nt[:, 1] -= gy
    side_ = np.linalg.norm(nt[:, :2], axis=1, keepdims=True)
    nt[:, :2] *= np.minimum(1, 1.6 / np.maximum(side_, 1e-6))
    nt = unit(nt)

    def srgb(v):
        v = np.clip(v, 0, 1)
        return np.where(v < .0031308, 12.92 * v, 1.055 * v ** (1 / 2.4) - .055)

    def save(name, v, size=SIZE, q=92):
        pic = Image.fromarray((np.clip(v, 0, 1) * 255 + .5).astype("u1"))
        if size != SIZE:
            pic = pic.resize((size, size), Image.BOX)
        pic.save(OUT / f"{name}.jpg", quality=q, subsampling=0)

    np.savez(OUT / "mesh.npz", **mesh)      # with its pictures or not at all: its UVs fit only these
    save("albedo", srgb(image(rgb)))
    save("normal", unit(image(nt)) * .5 + .5)
    save("orm", np.stack([image(np.clip(ao * 1.15, 0, 1)), image(np.clip(rough, .06, 1)), image(metal)], -1), SIZE // 2)
    save("emissive", srgb(image(glow)), SIZE // 2, 95)


if __name__ == "__main__":
    main()
