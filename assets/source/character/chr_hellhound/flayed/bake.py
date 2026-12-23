"""Step 3: unwraps the body and paints it: build/hound/mesh.npz and albedo / normal / orm / emissive.jpg.

The painter takes the sculpt's shape (normals) and its light and dark, not its colours: those are muscle red,
char, bone and iron from here. The game's plain material reads metallic as "how much it shines", so wet
flesh has some.
  python bake.py [texture size]
"""
import sys

import moderngl
import numpy as np
import xatlas
from PIL import Image
from scipy import ndimage
from scipy.spatial import cKDTree

import rig
from build_body import FLESH, IRON, OUT, SKULL, SPIKE, THROAT, VERTEBRA, bump, noise, normals, step

SIZE = int(sys.argv[1]) if len(sys.argv) > 1 else 2048
# dark to light, sRGB 0..255
MUSCLE = ([0, .14, .32, .52, .74, 1], [(15, 2, 3), (46, 6, 8), (90, 13, 13), (124, 21, 19), (156, 46, 37), (190, 104, 84)])
BONE = ([0, .16, .36, .60, .82, 1], [(26, 7, 6), (74, 32, 23), (124, 78, 56), (168, 128, 94), (204, 172, 132), (226, 204, 168)])


def ramp(t, table):
    x, c = table
    c = np.array(c, float) / 255
    return np.stack([np.interp(t, x, c[:, k]) for k in range(3)], 1)


def split_normals(P, I, kind, deg=52):
    """Corner normals: smooth, with a hard edge where faces of one piece meet sharply."""
    f = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]])
    u = f / np.maximum(np.linalg.norm(f, axis=1, keepdims=True), 1e-14)
    limit = np.cos(np.radians(np.where((kind == FLESH) | (kind == THROAT), 180, np.where(kind == SKULL, 75, deg))))
    order = np.argsort(I.ravel(), kind="stable")
    v = I.ravel()[order]
    start = np.flatnonzero(np.r_[True, v[1:] != v[:-1], True])
    out = np.empty((len(I) * 3, 3))
    for s, e in zip(start[:-1], start[1:]):
        t = order[s:e] // 3
        out[order[s:e]] = ((u[t] @ u[t].T) > limit[t[0]] - 1e-9).astype(float) @ f[t]
    return (out / np.maximum(np.linalg.norm(out, axis=1, keepdims=True), 1e-14)).reshape(-1, 3, 3)


def open_sky(ctx, P, N, I, rays=72, px=900):
    """0..1 per vertex: how much of the sky it sees past the rest of the body."""
    pr = ctx.program(vertex_shader="#version 330\nin vec3 p;uniform mat4 m;void main(){gl_Position=m*vec4(p,1);}",
                     fragment_shader="#version 330\nvoid main(){}")
    va = ctx.vertex_array(pr, [(ctx.buffer(P.astype("f4").tobytes()), "3f", "p")], ctx.buffer(I.astype("u4").tobytes()))
    depth = ctx.depth_texture((px, px))
    fb = ctx.framebuffer(depth_attachment=depth)
    ctx.enable(moderngl.DEPTH_TEST)
    c, R = (P.min(0) + P.max(0)) / 2, np.linalg.norm(np.ptp(P, 0)) / 2 * 1.02
    k = np.arange(rays) + .5
    y, a = 1 - 2 * k / rays, k * np.pi * (1 + 5 ** .5)
    r = np.sqrt(1 - y * y)
    seen, most = np.zeros(len(P)), np.zeros(len(P))
    X = P + N * .010
    for d in np.stack([r * np.cos(a), y, r * np.sin(a)], 1):
        if d[1] < -.55:
            continue
        s = np.cross([0, 1, 0] if abs(d[1]) < .9 else [1, 0, 0], d)
        s /= np.linalg.norm(s)
        M = np.eye(4)
        M[:3, :3] = np.stack([s, np.cross(d, s), -d]) / R
        M[:3, 3] = -M[:3, :3] @ c
        fb.use()
        fb.clear(depth=1.0)
        pr["m"].write(M.T.astype("f4").tobytes())
        va.render()
        z = np.frombuffer(depth.read(), "f4").reshape(px, px)
        q = X @ M[:3, :3].T + M[:3, 3]
        i = np.clip(((q[:, :2] * .5 + .5) * px).astype(int), 0, px - 1)
        w = np.maximum(N @ d, 0) * (1.0 if d[1] > -.1 else .5)
        seen += w * (q[:, 2] * .5 + .5 <= z[i[:, 1], i[:, 0]] + 1e-3)
        most += w
    ctx.disable(moderngl.DEPTH_TEST)
    return seen / np.maximum(most, 1e-6)


def main():
    b = np.load(OUT / "body.npz")
    P, S, I, kind, J, W, along = (b[k] for k in ("P", "S", "I", "kind", "J", "W", "along"))
    hi = np.load(OUT / "high.npz")
    vk = np.zeros(len(P), int)
    vk[I.ravel()] = np.repeat(kind, 3)
    ctx = moderngl.create_standalone_context()
    sky = open_sky(ctx, P, normals(P, I), I)

    # the way the fibres run: along the bones a point follows
    bone = np.zeros((len(rig.NAMES), 3))
    for i, p in enumerate(rig.PARENT):
        if p > 0:
            bone[p] += rig.SCULPT[i] - rig.SCULPT[p]
    for i in np.flatnonzero(np.linalg.norm(bone, axis=1) < 1e-6):
        bone[i] = rig.SCULPT[i] - rig.SCULPT[max(rig.PARENT[i], 0)]
    bone[[rig.INDEX[f"front_scapula_{s}"] for s in "lr"]] = (-.6, -1, 0)
    bone[rig.INDEX["head"]] = (-1, -.5, 0)
    bone[0] = (-1, 0, 0)
    bone /= np.linalg.norm(bone, axis=1, keepdims=True)
    grain = (W[..., None] * bone[J]).sum(1)

    N = split_normals(P, I, kind)
    big = np.where(vk == SKULL, 1.55, np.where(vk == IRON, .7, 1.0))[:, None]   # the face gets more texture
    atlas = xatlas.Atlas()
    atlas.add_mesh((P * big).astype("f4"), I.astype("u4"))
    co, po = xatlas.ChartOptions(), xatlas.PackOptions()
    co.max_cost, co.normal_deviation_weight = 6.0, 1.0
    po.resolution, po.padding, po.bilinear = SIZE, max(2, SIZE // 700), True
    atlas.generate(co, po)
    vmap, F, UV = atlas[0]
    print("charts", atlas.chart_count, "atlas", atlas.width, atlas.height, "use", round(float(atlas.utilization), 3), flush=True)
    UV = UV * np.array([atlas.width, atlas.height]) / max(atlas.width, atlas.height)

    corner = I.reshape(-1)
    assert (vmap[F.reshape(-1)] == corner).all()
    uv, nn = UV[F.reshape(-1)], N.reshape(-1, 3)
    key = np.concatenate([corner[:, None], np.round(nn * 200), np.round(uv * 65535)], 1).astype(np.int64)
    _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
    V, Fi = corner[first], inv.reshape(-1, 3)
    X, Nn, Uu = P[V], nn[first], uv[first]
    d1, d2 = X[Fi[:, 1]] - X[Fi[:, 0]], X[Fi[:, 2]] - X[Fi[:, 0]]
    q1, q2 = Uu[Fi[:, 1]] - Uu[Fi[:, 0]], Uu[Fi[:, 2]] - Uu[Fi[:, 0]]
    det = q1[:, 0] * q2[:, 1] - q1[:, 1] * q2[:, 0]
    sg = np.sign(det) + (det == 0)
    tu, tv = (d1 * q2[:, 1:] - d2 * q1[:, 1:]) * sg[:, None], (d2 * q1[:, :1] - d1 * q2[:, :1]) * sg[:, None]
    T, B = np.zeros_like(X), np.zeros_like(X)
    for k in range(3):
        np.add.at(T, Fi[:, k], tu)
        np.add.at(B, Fi[:, k], tv)
    T -= Nn * (T * Nn).sum(1, keepdims=True)
    bad = np.linalg.norm(T, axis=1) < 1e-12
    T[bad] = np.cross(Nn[bad], np.where(np.abs(Nn[bad][:, 1:2]) < .9, [0.0, 1, 0], [1.0, 0, 0]))
    T /= np.maximum(np.linalg.norm(T, axis=1, keepdims=True), 1e-9)
    hand = np.where((np.cross(Nn, T) * B).sum(1) < 0, -1.0, 1.0)
    np.savez(OUT / "mesh.npz", P=X, N=Nn, T=np.c_[T, hand], UV=Uu, C=np.ones((len(X), 4)), J=J[V], W=W[V], I=Fi)
    print("final verts", len(X), "tris", len(Fi), flush=True)

    # ---- every texel: where on the body it lies -----------------------------------------------------
    pr = ctx.program(
        vertex_shader="#version 330\nin vec2 u;in vec4 a;in vec4 b;in vec4 c;in vec4 d;out vec4 A;out vec4 B;out vec4 C;out vec4 D;"
                      "void main(){A=a;B=b;C=c;D=d;gl_Position=vec4(u*2-1,0,1);}",
        fragment_shader="#version 330\nin vec4 A;in vec4 B;in vec4 C;in vec4 D;layout(location=0) out vec4 a;layout(location=1) out vec4 b;"
                        "layout(location=2) out vec4 c;layout(location=3) out vec4 d;void main(){a=A;b=B;c=C;d=D;}")
    ft = Fi.ravel()
    data = np.concatenate([Uu[ft], S[V][ft], sky[V][ft, None], Nn[ft], along[V][ft, None], T[ft], hand[ft, None], grain[V][ft], np.repeat(kind, 3)[:, None] + 1], 1)
    vao = ctx.vertex_array(pr, [(ctx.buffer(data.astype("f4").tobytes()), "2f 4f 4f 4f 4f", "u", "a", "b", "c", "d")])
    tex = [ctx.texture((SIZE, SIZE), 4, dtype="f4") for _ in range(4)]
    fb = ctx.framebuffer(tex)
    fb.use()
    fb.clear()
    vao.render()
    G = [np.frombuffer(t.read(), "f4").reshape(SIZE, SIZE, 4) for t in tex]
    mask = G[3][..., 3] > .5
    s, n, t, g = (a[mask].astype("f4") for a in G)
    pts, open_, n, tip, hs, t = s[:, :3], s[:, 3], n[:, :3], n[:, 3], t[:, 3], t[:, :3]
    mat, g = np.round(g[:, 3]).astype(int) - 1, g[:, :3] / np.maximum(np.linalg.norm(g[:, :3], axis=1, keepdims=True), 1e-6)
    print("texels", mask.mean().round(3), flush=True)

    def unit(v):
        return v / np.maximum(np.linalg.norm(v, axis=1, keepdims=True), 1e-9)

    # ---- from the high mesh -------------------------------------------------------------------------
    m3 = lambda v: np.stack([v[:, 2], v[:, 1], -v[:, 0]], 1)  # noqa: E731  sculpt directions -> the engine's
    nh = n.copy()
    lum = np.full(len(pts), .5, "f4")
    fields = np.tile(np.array([1, 0, -1], "f4"), (len(pts), 1))
    warm = np.zeros(len(pts), "f4")
    for k, a in ((FLESH, "B"), (SKULL, "H")):
        q = mat == k
        d, i = cKDTree(hi[a + "P"]).query(pts[q], k=4, workers=8)
        w = 1 / (d + 3e-4) ** 2
        w = (w / w.sum(1, keepdims=True)).astype("f4")
        facing = (m3(hi[a + "N"][i.ravel()]).reshape(-1, 4, 3) * n[q][:, None]).sum(2) > -.1     # not the far side of a thin wall
        w2 = w * facing
        w = np.where(w2.sum(1, keepdims=True) > .05, w2, w)
        w /= w.sum(1, keepdims=True)
        nh[q] = unit(m3((hi[a + "N"][i] * w[..., None]).sum(1)))
        c = (hi[a + "C"][i] * w[..., None]).sum(1)
        l = np.sqrt(np.clip(c @ np.array([.30, .55, .15], "f4"), 0, 1))
        lo, top = np.percentile(l, (1.5, 98.5))
        lum[q] = np.clip((l - lo) / (top - lo), 0, 1)
        warm[q] = c[:, 1] / np.maximum(c[:, 0], 1e-3)      # red meat is low, bone high
        if k == FLESH:
            fields[q] = np.stack([(hi["BF"][:, c_][i] * w).sum(1) for c_ in range(3)], 1)
            fields[q, 1] = hi["BF"][:, 1][i[:, 0]]
    cut, graft, hide = fields.T
    print("projected", flush=True)

    n1, n2, n3, n4 = noise(pts, 26, 1), noise(pts, 85, 2), noise(pts, 260, 3), noise(pts, 640, 4)
    lengthwise = (pts * g).sum(1, keepdims=True)
    f = (pts - g * lengthwise) * 1.0
    fibre = noise(f * 360 + g * lengthwise * 16, 1, 5) * .6 + noise(f * 800 + g * lengthwise * 34, 1, 6) * .4
    alb = np.zeros((len(pts), 3))
    rough, shine, h = np.full(len(pts), .6), np.zeros(len(pts)), np.zeros(len(pts))    # h: metres
    glow = np.zeros((len(pts), 3))
    EMBER = np.array([1.0, .15, .02])

    def meat(q, dark=0.0):
        """Wet muscle: the sculpt's light and dark, fibres, a skin of fat here and there."""
        t_ = np.clip(.18 + .72 * lum[q] + .26 * (fibre[q] - .5) + .14 * (n2[q] - .5) - dark, 0, 1)
        c = ramp(t_, MUSCLE)
        fat = step(.70, .84, n1[q] * .55 + n2[q] * .3 + lum[q] * .35)[:, None] * .40
        c = c * (1 - fat) + fat * np.array([.70, .38, .29]) * (.55 + .6 * t_)[:, None]
        vein = np.clip(1 - np.abs(noise(pts[q], 40, 7) + .22 * n2[q] - .60) * 26, 0, 1)[:, None] * .45
        return c * (1 - vein) + vein * np.array([.20, .015, .045])

    # flesh
    q = mat == FLESH
    c = meat(q)
    gr = graft[q]
    for which, tone, k in ((1, (1.12, .80, .78), 0), (2, (.80, .62, .64), 0), (3, (.96, 1.42, 1.40), .22), (4, (.74, 1.25, 1.30), .30)):
        a = (gr == which)[:, None]
        grey = c @ np.array([.4, .4, .2])
        c = np.where(a, (c * (1 - k) + k * grey[:, None] * np.array([1.25, 1.0, .9])) * tone, c)
    wound = bump(cut[q], 0, .0050)
    lip = bump(cut[q], .0110, .0070)
    c = c * (1 - .55 * lip[:, None]) + .55 * lip[:, None] * ramp(np.clip(.42 + .5 * n2[q] + .2 * (lum[q] - .5), 0, 1), MUSCLE)
    c = c * (1 - .90 * wound[:, None]) + .90 * wound[:, None] * np.array([.075, .006, .010])
    on = step(-.002, .008, hide[q])
    crack = np.clip(1 - np.abs(noise(pts[q], 48, 8) + .3 * n2[q] - .65) * 13, 0, 1) * on
    char = np.array([.265, .098, .076]) * (.52 + .75 * lum[q] + .5 * (n3[q] - .5) + .35 * (n2[q] - .5))[:, None]
    char += (bump(hide[q], .010, .007) * .10)[:, None] * np.array([1, .72, .60])                        # its curled edge, ashen
    char = char * (1 - .8 * crack[:, None]) + .8 * crack[:, None] * np.array([.20, .02, .015])
    c = c * (1 - on[:, None]) + on[:, None] * char
    under = bump(hide[q], -.006, .008) * (1 - on)                                                       # its shadow on the meat
    c *= (1 - .55 * under)[:, None]
    foot = step(-.27, -.325, pts[q, 1])[:, None]                                                        # dirt and soot
    c = c * (1 - .45 * foot) + .45 * foot * np.array([.10, .055, .045])
    alb[q] = c
    rough[q] = np.clip(.40 + .22 * n2[q] - .16 * lip + .1 * (1 - lum[q]), .2, 1) * (1 - on) + on * .92
    shine[q] = (.34 + .22 * lip - .10 * (1 - lum[q])) * (1 - on)
    h[q] = (.0015 * fibre[q] + .0007 * n3[q]) * (1 - on) + on * (.0016 * n3[q] + .0009 * n4[q] - .0030 * crack)
    spark = step(.62, .80, noise(pts[q], 32, 9)) * bump(cut[q], 0, .0030)
    glow[q] = (.34 * spark + .16 * crack * step(.60, .78, n1[q]))[:, None] * EMBER

    # the skull: old bone, meat still in its hollows and over the back of it
    q = mat == SKULL
    u = (pts[q] - rig.HEAD_AT) / rig.HEAD_SCALE / np.array([1, 1, 1.10])
    x, y, z = u.T
    az = np.abs(z)
    jaw = y - (-.52 + 1.5 * (x + .135))
    teeth = np.maximum(step(.012, -.012, y) * step(-.21, -.19, y) * step(.04, .0, x) * step(.10, .13, jaw),
                       step(.035, .055, jaw) * step(.20, .17, jaw) * step(-.24, -.2, x) * step(.06, .03, x) * step(-.14, -.17, y))
    teeth *= step(.30, .42, lum[q])
    bony = step(.30, .46, lum[q] * .75 + warm[q] * .35 + .12 * (n2[q] - .5))
    bony *= 1 - step(.12, .20, x + .10 * (n1[q] - .5) - .25 * np.maximum(y - .1, 0) * 0)                 # the cheek and what is behind it
    bony *= 1 - .92 * step(.02, .10, x + .16 * (n1[q] - .5) + .09 * n2[q]) * step(.30, .36, y)          # the crown
    bony = np.maximum(bony, teeth)
    old = ramp(np.clip(.06 + .84 * lum[q] + .22 * (n2[q] - .5) + .12 * (n3[q] - .5), 0, 1), BONE)
    stain = np.clip(step(.42, .72, n1[q] * .6 + n2[q] * .3 + (1 - lum[q]) * .35) * .75 + step(.10, .0, y) * step(-.06, .02, y) * .45, 0, .85) * (1 - .7 * teeth)
    old = old * (1 - stain[:, None]) + stain[:, None] * old ** 1.1 * np.array([.92, .30, .24])           # soaked in its own blood
    root = teeth * np.clip(1 - np.maximum(np.where(jaw < .22, jaw - .03, -y + .01), 0) / .05, 0, 1)
    old = old * (1 - .55 * root[:, None]) + .55 * root[:, None] * np.array([.24, .035, .03])
    raw = meat(q, .05)
    inside = step(.30, -.10, n[q, 2]) * step(-.10, .02, x) * step(.10, .04, az)                          # the throat
    c = raw * (1 - bony[:, None]) + bony[:, None] * old
    c *= (1 - .45 * inside * (1 - bony))[:, None]
    ex, ey = x + .035, y - .243
    socket = np.exp(-((ex / .060) ** 2 + (ey / .050) ** 2)) * step(.05, .08, az)
    ball = np.sqrt((ex / 1.05) ** 2 + ey ** 2)
    c *= (1 - .80 * socket)[:, None]
    alb[q] = c
    rough[q] = (.40 + .2 * n2[q]) * (1 - bony) + bony * (.62 - .28 * teeth + .15 * (n2[q] - .5))
    shine[q] = .34 * (1 - bony) + bony * (.10 + .30 * teeth)
    h[q] = (.0012 * fibre[q] + .0006 * n3[q]) * (1 - bony) + bony * (1 - teeth) * (.0008 * n2[q] + .0010 * n3[q] + .0004 * n4[q])
    eye = step(.026, .010, ball) * step(.05, .08, az)
    pit = np.exp(-(ball / .040) ** 2) * step(.05, .08, az)
    glow[q] = (1.0 * eye + .16 * pit)[:, None] * EMBER + (step(.018, .004, ball) * step(.05, .08, az))[:, None] * np.array([0, .26, .04])

    # horns and tail
    q = (mat == SPIKE) | (mat == VERTEBRA)
    v = mat[q] == VERTEBRA
    k = np.clip(np.where(v, .46, .10 + .85 * tip[q]) + .30 * (n2[q] - .5) + .22 * (noise(pts[q] * [1, 1, 3], 150, 14) - .5) - .5 * (1 - open_[q]), 0, 1)
    c = ramp(k, BONE)
    wet = np.clip(np.where(v, .45 + .9 * (n1[q] - .5), 1.05 - 1.9 * tip[q]) + .7 * (n2[q] - .5), 0, .9)[:, None]
    c = c * (1 - wet) + wet * ramp(np.clip(.36 + .4 * (n3[q] - .3), 0, 1), MUSCLE)
    burnt = np.where(v, 0, step(.80, 1.0, tip[q] + .12 * (n2[q] - .5)))[:, None] * .75
    alb[q] = c * (1 - burnt) + burnt * np.array([.075, .05, .045])
    rough[q], shine[q] = .52 + .2 * (n2[q] - .5) - .12 * wet[:, 0], .12 + .2 * wet[:, 0]
    h[q] = .0012 * n3[q] + .0009 * n2[q]

    q = mat == IRON
    rust = step(.40, .66, n2[q] * .5 + n3[q] * .5)[:, None]
    alb[q] = np.array([.20, .18, .175]) * (.7 + .6 * n4[q])[:, None] * (1 - rust) + rust * np.array([.33, .13, .065]) * (.6 + .7 * n3[q])[:, None]
    rough[q], shine[q], h[q] = .38 + .45 * rust[:, 0], .85 - .55 * rust[:, 0], .0009 * n3[q] + .0006 * n4[q]
    q = mat == THROAT
    alb[q] = ramp(np.clip(.10 + .24 * fibre[q] + .14 * n2[q], 0, 1), MUSCLE)
    rough[q], shine[q], h[q] = .34, .45, .0022 * fibre[q] + .0016 * n2[q]
    glow[q] = (step(.62, .80, n2[q]) * .20)[:, None] * EMBER * step(-.28, -.33, pts[q, 0])[:, None]

    ao = np.clip(.34 + .84 * open_, 0, 1) * np.where((mat == FLESH) | (mat == SKULL), .62 + .38 * step(.02, .34, lum), 1)
    alb = np.clip(alb * 1.12 * (.66 + .34 * step(.05, .75, ao))[:, None], 0, 1)

    # ---- to images ----------------------------------------------------------------------------------
    near = ndimage.distance_transform_edt(~mask, return_distances=False, return_indices=True).astype(np.int32)

    def image(v):
        v = np.asarray(v, "f4")
        o = np.zeros((SIZE, SIZE) + v.shape[1:], "f4")
        o[mask] = v
        return o[near[0], near[1]]

    hm = ndimage.gaussian_filter(image(h), .45)
    gm = image(m3(pts) * rig.SCALE)

    def across(a, axis):
        return np.roll(a, -1, axis) - np.roll(a, 1, axis)

    mu, mv = (np.maximum(np.linalg.norm(across(gm, a), axis=2), 1e-4) for a in (1, 0))
    solid = ndimage.binary_erosion(mask, iterations=1)
    gx, gy = (np.where(solid, np.clip(across(hm, a) / m, -.9, .9), 0)[mask] for a, m in ((1, mu), (0, mv)))
    bt = np.cross(n, t) * hs[:, None]
    bump_n = unit(unit(nh) - gx[:, None] * unit(t) - gy[:, None] * bt)
    tn = np.stack([(bump_n * unit(t)).sum(1), (bump_n * unit(bt)).sum(1), np.maximum((bump_n * unit(n)).sum(1), .25)], 1)
    tn = unit(tn)
    print("mm per texel", round(float(np.median(mu[solid]) / 2 * 1000), 2))

    def save(name, a, size=SIZE, q_=92):
        im = Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype("u1"))
        if size != SIZE:
            im = im.resize((size, size), Image.BOX)
        im.save(OUT / f"{name}.jpg", quality=q_, subsampling=0)

    save("albedo", image(alb))
    save("normal", image(tn) * .5 + .5)
    save("orm", np.stack([image(ao), image(rough), image(shine)], -1), SIZE // 2)
    save("emissive", image(np.clip(glow, 0, 1)), SIZE // 2)


main()
