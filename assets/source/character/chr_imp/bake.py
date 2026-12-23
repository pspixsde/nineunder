"""Step 3: unwrap the mesh and paint it (build/imp/mesh.npz and albedo / normal / orm / emissive images).

Form (normals, folds, occlusion) comes from sculpt.npz, the marks on the skin (cracks, sores, dried
runs) from the light and dark of sculpt_colour.npz. The colours are ours: a dead man's flesh, the blood long
gone out of it (ASHEN), still warm enough to stand out from the grey paving, with black sludge in every opening.

  python bake.py [size]
"""
import sys
from pathlib import Path

import moderngl
import numpy as np
import xatlas
from PIL import Image
from scipy import ndimage
from scipy.spatial import cKDTree

import build_body
import imp_rig as rig

HERE = Path(__file__).resolve().parent
OUT = HERE.parents[3] / "build" / "imp"
SIZE = int(sys.argv[1]) if len(sys.argv) > 1 else 2048   # 0.9 mm a texel
ASHEN = .60                                              # how far the red has drained from the skin: 0 flayed, 1 ash
VIEWS = 160                                              # directions the sky is looked for in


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


def in_parts(f, size=250000):
    """Runs f(points, ...) a slice at a time: the 2048 atlas has 2.4 million points, and the PC other work."""
    def run(q, *a, **k):
        return np.concatenate([f(q[n:n + size], *a, **k) for n in range(0, len(q), size)])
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


def veins(P, scale, seed):
    """1 along thin branching lines."""
    q = P + .010 * np.stack([noise(P, scale * .9, seed + k) - .5 for k in (1, 2, 3)], 1) * 3
    a = np.abs(noise(q, scale, seed + 4) + .5 * noise(q, scale * 2.1, seed + 5) - .75)
    return np.clip(1 - a / .045, 0, 1) ** 1.5


def sky(ctx, P, I, pts, nrm):
    """How much open sky every point sees, from depth pictures out of many directions."""
    res = 1024
    pr = ctx.program(vertex_shader="#version 330\nin vec3 p;uniform mat3 m;out float d;void main(){vec3 q=m*p*1.6;d=q.z;gl_Position=vec4(q.xy,-q.z*.5,1);}",
                     fragment_shader="#version 330\nin float d;out float o;void main(){o=d;}")
    va = ctx.vertex_array(pr, [(ctx.buffer(P.astype("f4").tobytes()), "3f", "p")], ctx.buffer(I.astype("u4").tobytes()))
    tex = ctx.texture((res, res), 1, dtype="f4")
    fb = ctx.framebuffer([tex], ctx.depth_renderbuffer((res, res)))
    ctx.enable(moderngl.DEPTH_TEST)
    k = np.arange(VIEWS) + .5
    y, a = 1 - 2 * k / VIEWS, np.pi * (1 + 5 ** .5) * k
    dirs = np.stack([np.sqrt(1 - y * y) * np.cos(a), y, np.sqrt(1 - y * y) * np.sin(a)], 1)
    got, total = np.zeros(len(pts), "f4"), np.full(len(pts), 1e-6, "f4")
    from_ = (pts + nrm * .0016).astype("f4")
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
        q = from_[on] @ M.T * 1.6
        px = np.clip(((q[:, :2] + 1) * .5 * res).astype(int), 0, res - 1)
        got[on] += w[on] * (depth[px[:, 1], px[:, 0]] < q[:, 2] + .004)
        total += w
    return got / total


def main():
    b = np.load(OUT / "body.npz")
    P, I, J, W, eye = (b[k] for k in ("P", "I", "J", "W", "eye"))
    N = normals(P, I)
    atlas = xatlas.Atlas()
    atlas.add_mesh((P * rig.SCALE).astype("f4"), I.astype("u4"), N.astype("f4"))
    co = xatlas.ChartOptions()
    co.max_cost = 3.2
    co.normal_deviation_weight = 1.4
    po = xatlas.PackOptions()
    po.resolution, po.padding, po.bilinear = SIZE, max(2, SIZE // 700), True
    atlas.generate(co, po)
    V, F, UV = atlas[0]
    F = F.astype(int)
    UV = UV * np.array([atlas.width, atlas.height]) / max(atlas.width, atlas.height)
    print("charts", atlas.chart_count, "atlas", atlas.width, atlas.height, "use", round(float(atlas.utilization), 3))
    X, Nn = P[V], N[V]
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
    mesh = dict(P=rig.metres(X), N=Nn, T=np.concatenate([T, hand[:, None]], 1), UV=UV, J=J[V], W=W[V], I=F)
    print("vertices", len(X), "triangles", len(F))

    # ---- the atlas as points on the skin ----------------------------------------------------------
    ctx = moderngl.create_standalone_context()
    pr = ctx.program(
        vertex_shader="#version 330\nin vec2 u;in vec3 p;in vec3 n;in vec4 t;in float e;out vec3 P;out vec3 N;out vec4 T;out float E;"
                      "void main(){P=p;N=n;T=t;E=e;gl_Position=vec4(u*2-1,0,1);}",
        fragment_shader="#version 330\nin vec3 P;in vec3 N;in vec4 T;in float E;layout(location=0) out vec4 a;layout(location=1) out vec4 b;layout(location=2) out vec4 c;"
                        "void main(){a=vec4(P,1);b=vec4(N,E);c=T;}")
    data = np.concatenate([UV, X, Nn, T, hand[:, None], eye[V][:, None]], 1).astype("f4")
    va = ctx.vertex_array(pr, [(ctx.buffer(data.tobytes()), "2f 3f 3f 4f 1f", "u", "p", "n", "t", "e")], ctx.buffer(F.astype("u4").tobytes()))
    tex = [ctx.texture((SIZE, SIZE), 4, dtype="f4") for _ in range(3)]
    fb = ctx.framebuffer(tex)
    fb.use()
    fb.clear()
    va.render()
    a, b_, c_ = (np.frombuffer(t.read(), "f4").reshape(SIZE, SIZE, 4) for t in tex)
    mask = a[..., 3] > .5
    pts, nl, tl, hd, ey = a[mask][:, :3], unit(b_[mask][:, :3]), c_[mask][:, :3], c_[mask][:, 3], b_[mask][:, 3] > .5
    tl = unit(tl - nl * (tl * nl).sum(1, keepdims=True))
    print("texels used", mask.mean().round(3))

    # form: the nearest patch of the detailed surface that faces the same way
    HP, HI = build_body.detail()
    HN = normals(HP, HI).astype("f4")
    d, i = cKDTree(HP).query(pts, k=8, workers=4)
    d, i = d.astype("f4"), i.astype("i4")
    face = np.einsum("tkc,tc->tk", HN[i], nl)
    w = np.clip(face - .1, 0, 1) / (d + 4e-4) ** 2 + 1e-6
    nh = unit((HN[i] * w[..., None]).sum(1) / w.sum(1, keepdims=True))
    nh[ey] = nl[ey]
    # folds and ridges: how the skin stands against its smoothed self
    L = [HP]
    from scipy.sparse import coo_matrix, diags
    e = np.concatenate([HI[:, :2], HI[:, 1:], HI[:, [2, 0]]])
    A = coo_matrix((np.ones(len(e) * 2, "f4"), (np.r_[e[:, 0], e[:, 1]], np.r_[e[:, 1], e[:, 0]])), shape=(len(HP),) * 2).tocsr()
    A = diags(1 / np.asarray(A.sum(1)).ravel()).dot(A).astype("f4")
    soft = HP
    for k in range(60):
        soft = A @ soft
        if k in (7, 59):
            L.append(soft)
    small, large = (((HP - L[k]) * HN).sum(1) for k in (1, 2))
    bump = lambda v: (v[i] * w).sum(1) / w.sum(1)  # noqa: E731
    small, large = bump(small) / .0005, bump(large) / .0022
    ao = sky(ctx, P, I, pts, nh)
    del HN, A, L, soft, w, face, d, i

    # marks: light and dark of the sculpt's colours, against their surroundings
    z = np.load(HERE / "sculpt_colour.npz")
    CP, CC = z["P"].astype("f4") / 65535 * z["span"] + z["lo"], (z["C"].astype("f4") / 255) ** 2.2
    tree = cKDTree(CP)
    d, i = tree.query(pts, k=5, workers=4)
    w = 1 / (d + 2.5e-4) ** 2
    c = (CC[i] * w[..., None]).sum(1) / w.sum(1, keepdims=True)
    lum = c @ np.array([.3, .5, .2], "f4")
    pick = np.random.default_rng(1).choice(len(CP), 60000, replace=False)
    del d, i, w
    some, grey = cKDTree(CP[pick]), CC[pick] @ np.array([.3, .5, .2], "f4")
    around = in_parts(lambda q: np.median(grey[some.query(q, k=24, workers=4)[1]], 1))(pts)
    mark = np.clip(lum / np.maximum(around, 1e-3), 0, 2.5)
    red = c[:, 0] / np.maximum(c[:, 1], 1e-3)

    x, y, zz = pts.T
    ax = np.abs(x)
    n0, n1, n2, n3 = noise(pts, 9, 9), noise(pts, 42, 1), noise(pts, 150, 2), noise(pts, 520, 3)
    fibre = noise(pts * [1, .16, 1], 330, 4)                 # sinew runs down the limbs
    cut = np.clip(1 - mark, 0, 1)

    # ---- skin -------------------------------------------------------------------------------------
    deep, flesh, dry = np.array([.040, .0062, .0048]), np.array([.170, .032, .019]), np.array([.265, .088, .048])
    light = np.clip(.50 + .26 * large + .20 * small + .55 * (mark - 1) + .34 * (n1 - .5) + .22 * (fibre - .5) + .10 * (n2 - .5), 0, 1)[:, None]
    skin = np.where(light < .5, deep + (flesh - deep) * light * 2, flesh + (dry - flesh) * (light - .5) * 2)
    brown = step(.40, .68, n0 * .6 + n1 * .4)[:, None]        # patches of old, tanned hide
    skin = skin * (1 - .72 * brown) + .72 * brown * skin.mean(1, keepdims=True) * np.array([1.50, .84, .50])
    bone = (step(.55, 1.5, large) * step(.35, .65, n1 + .2 * small))[:, None]   # stretched thin over ribs, knees, brow
    skin = skin * (1 - .42 * bone) + .42 * bone * np.array([.315, .138, .080])
    v = (veins(pts, 21, 20) * step(.35, .6, noise(pts, 14, 30)) * (1 - bone[:, 0]))[:, None]
    skin *= 1 - .62 * v * np.array([.75, 1, .9])
    # charred towards claws and soles
    tips = np.maximum(step(.10, -.06, y) * step(.19, .22, ax), step(-.36, -.47, y))[:, None]
    skin *= 1 - .58 * tips * np.array([.86, 1, 1])
    rough = .60 + .16 * (n2 - .5) - .16 * step(.4, .75, n1) - .10 * light[:, 0]
    height = .0008 * (n2 - .5) + .0006 * (n3 - .5) + .0010 * (fibre - .5) - .0030 * step(.25, .75, cut) + .0009 * v[:, 0]

    # ---- what is not skin -------------------------------------------------------------------------
    def lay(k, colour, r):
        nonlocal skin, rough
        k = np.clip(k, 0, 1)
        skin = skin * (1 - k[:, None]) + k[:, None] * colour
        rough = rough * (1 - k) + k * r

    grain = (.72 + .56 * n2 + .25 * (n3 - .5))[:, None]
    horn = step(.0455, .050, ax) * step(.428, .436, y) * step(.62, .42, lum / .10)
    lay(horn, np.array([.055, .034, .024]) * grain * (1 + .5 * np.sin((y * 1.4 + ax) * 1500))[:, None] * (1 + 2.2 * step(.462, .492, y))[:, None], .40)
    side = lambda q: np.array(q)  # noqa: E731
    claw = np.zeros(len(pts))
    for tip, r in (((.218, -.080, .072), .036), ((.232, -.137, .055), .030), ((.232, -.112, .032), .026), ((.243, -.083, .018), .022)):
        claw = np.maximum(claw, step(r, r * .55, np.linalg.norm(pts * [np.sign(1), 1, 1] - side(tip), axis=1)))
        claw = np.maximum(claw, step(r, r * .55, np.linalg.norm(pts * [-1, 1, 1] - side(tip), axis=1)))
    claw = np.maximum(claw, step(.074, .084, zz) * step(-.44, -.46, y))
    lay(claw * .92, np.array([.026, .017, .014]) * grain, .30)

    mouth = step(.052, .044, ax) * step(.058, .066, zz) * step(.408, .402, y) * step(.318, .326, y)
    yellow = c[:, 1] / np.maximum(c[:, 0], 1e-3)
    tooth = mouth * step(.74, .84, yellow) * step(.045, .075, lum) * step(.072, .084, zz) * step(.391, .386, y) * step(.040, .034, ax)
    gum = mouth * step(1.9, 2.8, red)
    lay(mouth * (1 - tooth) * step(.55, .15, ao) * .8, np.array([.040, .006, .006]), .30)
    lay(gum, np.array([.17, .022, .020]) * (.55 + .7 * n2)[:, None], .22)
    tooth *= 1 - gum
    lay(tooth, np.array([.40, .255, .125]) * (.45 + .75 * n1)[:, None] * (.55 + .45 * np.clip(ao * 1.6, 0, 1))[:, None], .32)
    socket = step(.0250, .0125, np.linalg.norm((pts * [1, 1, .6]) * [1, 1, 1] - np.array([.0245, .424, .0526]), axis=1))
    socket = np.maximum(socket, step(.0250, .0125, np.linalg.norm(pts * [-1, 1, .6] - np.array([.0245, .424, .0526]), axis=1)))
    lay(socket * .85, np.array([.020, .005, .005]), .45)

    # the sludge: strings from the jaw, what wells up in cuts and under the ribs, and long dried runs
    string = step(.026, .019, lum) * step(.052, .046, ax) * step(.066, .074, zz) * step(.385, .375, y)
    string = np.maximum(string, step(.334, .328, y - .0) * step(.075, .082, zz) * step(.04, .036, ax))
    wx = ax + .012 * (n1 - .5) + .006 * (n2 - .5)
    front = step(-.01, .01, zz)
    belly = step(.40, .22, ao) * step(.085, .070, ax) * step(.10, .115, y) * step(.215, .200, y) * front * step(.42, .56, n1 + .25 * (n2 - .5))
    run = step(.50, .60, noise(pts * [1, .07, 1], 95, 40) + .10 * (n2 - .5)) * step(.024, .010, np.abs(wx - .040)) * front * step(.17, .15, y) * step(-.02 - .14 * n0, .05, y)
    chin = step(.034, .020, wx) * step(.31, .28, y) * step(.12 + .12 * n0, .24, y) * front * step(.50, .60, noise(pts * [1, .09, 1], 120, 41) + .10 * (n2 - .5))
    well = step(.42, .72, cut) * step(.45, .56, n1 + .35 * cut)
    sludge = np.maximum.reduce([string, belly, run * .95, chin * .95, well])
    sludge *= 1 - np.maximum(horn, tooth)
    lay(sludge, np.array([.0045, .0042, .0050]), .11)
    height = height * (1 - .8 * sludge) + .0016 * step(.2, .8, sludge)
    # its rim, where it has eaten into the skin
    rim = np.clip(4 * sludge * (1 - sludge), 0, 1)
    skin *= (1 - .45 * rim)[:, None]

    # eyes: blind, lit from behind
    q = pts * np.where(x > 0, 1, -1)[:, None] ** np.array([1, 0, 0]) - np.array(build_body.EYE)
    r = np.linalg.norm(q[:, :2] + [.0010, .0006], axis=1) / build_body.EYE_R
    glow = np.zeros((len(pts), 3))
    iris = step(.62, .50, r)
    ball = np.array([.50, .40, .25]) * (1 - .55 * iris)[:, None] * (1 - .5 * veins(pts, 160, 50))[:, None]
    skin[ey], rough[ey], height[ey] = ball[ey], .10, 0
    glow[ey] = (np.array([.95, .55, .16]) * (.10 + .55 * step(.70, .30, r) - .60 * step(.23, .13, r))[:, None])[ey]

    skin *= (.45 + .55 * step(.0, .75, ao))[:, None]          # grime settles where no light goes
    # Bright enough to stand out from the paving at ten metres in the shade; what is black stays black.
    lit = step(.018, .085, skin.max(1))[:, None]
    pale = step(.10, .32, skin.max(1))[:, None]              # but the light patches stay as they are: no pink
    skin = skin * (1 + 1.0 * lit * (1 - .85 * pale))
    top = skin.max(1, keepdims=True)                          # in full light it stays brown, not coral
    skin *= np.where(top > .06, (.06 + .10 * np.tanh((top - .06) / .16)) / np.maximum(top, 1e-3), 1)
    skin *= 1 - pale * [0, .30, .38]
    # centuries dead: the red drains to a pale, sallow grey, most of all where the skin is thin and light
    ash = (skin @ np.array([.45, .40, .15]))[:, None] * np.array([1.28, 1.02, .84]) * 1.5
    skin = np.where(ey[:, None], skin, skin + (ash - skin) * ASHEN * lit)
    skin = np.clip(skin, .0025, .75)
    # A fever under the skin, drawn like the skin itself. The game turns it up when he retches or is ripe for the finisher.
    glow += (skin * lit * (1 - sludge[:, None]) * [.17, .10, .075]) * ~ey[:, None]

    # ---- pictures ---------------------------------------------------------------------------------
    near = ndimage.distance_transform_edt(~mask, return_distances=False, return_indices=True).astype(np.int32)

    def image(v):
        v = np.asarray(v, "f4")
        o = np.zeros((SIZE, SIZE) + v.shape[1:], "f4")
        o[mask] = v
        return o[near[0], near[1]]

    hm = ndimage.gaussian_filter(image(height), SIZE / 4096)
    gm = image(pts * rig.SCALE)
    inner = mask & np.roll(mask, -1, 1)
    mpt = float(np.median(np.linalg.norm(np.roll(gm, -1, 1) - gm, axis=2)[inner]))
    print("mm per texel", round(mpt * 1000, 2), "sludge", round(float(sludge.mean()), 3), "teeth", round(float((tooth > .5).mean()), 4))
    gx = (np.roll(hm, -1, 1) - np.roll(hm, 1, 1)) / (2 * mpt)
    gy = (np.roll(hm, -1, 0) - np.roll(hm, 1, 0)) / (2 * mpt)
    ok = ndimage.binary_erosion(mask)
    gx, gy = np.where(ok, gx, 0)[mask], np.where(ok, gy, 0)[mask]
    bl = np.cross(nl, tl) * hd[:, None]
    n = np.stack([(nh * tl).sum(1), (nh * bl).sum(1), np.maximum((nh * nl).sum(1), .15)], 1)
    n = n / n[:, 2:]
    n[:, 0] -= gx
    n[:, 1] -= gy
    side_ = np.linalg.norm(n[:, :2], axis=1, keepdims=True)
    n[:, :2] *= np.minimum(1, 1.8 / np.maximum(side_, 1e-6))
    n = unit(n)

    def srgb(v):
        v = np.clip(v, 0, 1)
        return np.where(v < .0031308, 12.92 * v, 1.055 * v ** (1 / 2.4) - .055)

    def save(name, v, size=SIZE, q=93):
        im = Image.fromarray((np.clip(v, 0, 1) * 255 + .5).astype("u1"))
        if size != SIZE:
            im = im.resize((size, size), Image.BOX)
        im.save(OUT / f"{name}.jpg", quality=q, subsampling=0)

    np.savez(OUT / "mesh.npz", **mesh)      # with its pictures or not at all: its UVs fit only these
    save("albedo", srgb(image(skin)))
    save("normal", unit(image(n)) * .5 + .5)
    save("orm", np.stack([image(np.clip(ao * 1.15, 0, 1)), image(np.clip(rough, .06, 1)), np.zeros((SIZE, SIZE), "f4")], -1), SIZE // 2)
    save("emissive", srgb(image(glow)), SIZE // 2, 95)


if __name__ == "__main__":
    main()
