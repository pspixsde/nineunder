"""Step 2: unwraps the Warden and paints him -> build/warden/mesh.npz, two sheets of texture
(plate_* for the armour, gear_* for all the rest) and the tiling mail_*.jpg.

Nothing is projected from a picture: rust, wear, scratches and dents are worked out in space from the shape
itself (edges, hollows, height), so seams do not show. The game's plain material reads metallic as "how much it
shines", so steel does not go black.
  python bake.py [texture size]
"""
import sys
import time
from concurrent.futures import ThreadPoolExecutor

import moderngl
import numpy as np
import xatlas
from PIL import Image
from scipy import ndimage
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from scipy.spatial import cKDTree

import clips
import face
import gear
import mesh as m
import rig
from armour import step
from build_body import OUT
from gear import BLADE, CLOTH, DARK, EYE, FLESH, GLASS, IRON, KEY, LEATHER, MAIL, RIVET, STEEL, TEETH

SIZE = int(sys.argv[1]) if len(sys.argv) > 1 else 2048
T0 = time.time()
POOL = ThreadPoolExecutor(6)


def say(*a):
    print(f"{time.time() - T0:5.1f}s", *a, flush=True)


def noise(P, scale, seed):
    """Value noise on points, 0..1, worked out on a few threads."""
    if len(P) > 200000:
        return np.concatenate(list(POOL.map(lambda q: _noise(q, scale, seed), np.array_split(P, 24))))
    return _noise(P, scale, seed)


def _noise(P, scale, seed):
    q = (P * scale + seed * 17.3).astype("f4")
    c = np.floor(q).astype(np.int32)
    f = q - c
    f = f * f * (3 - 2 * f)
    out = np.zeros(len(P), "f4")
    for d in range(8):
        o = np.array([d & 1, d >> 1 & 1, d >> 2 & 1], np.int32)
        h = ((c + o).astype(np.uint32) * np.array([73856093, 19349663, 83492791], np.uint32)).sum(1, dtype=np.uint32)
        h = (h ^ (h >> 13)) * np.uint32(1274126177)
        h = (h ^ (h >> 16)) & 0xFFFFFF
        out += np.where(o, f, 1 - f).prod(1) * (h / np.float32(16777216))
    return out


def cloud(P, scale, seed, octaves=4):
    a, s, out = 1.0, 0.0, 0
    for k in range(octaves):
        out = out + a * noise(P, scale * 2.03 ** k, seed + k)
        s += a
        a *= .55
    return np.clip((out / s - .5) * 1.7 + .5, 0, 1)


def ramp(t, *stops):
    x = [s[0] for s in stops]
    c = np.array([s[1] for s in stops], float) / 255
    return np.stack([np.interp(t, x, c[:, k]) for k in range(3)], 1)


def mix(a, b, t):
    t = np.asarray(t)
    t = t[:, None] if np.ndim(a) == 2 or np.ndim(b) == 2 else t
    return a * (1 - t) + b * t


def open_sky(ctx, P, N, I, rays=80, px=1100):
    """0..1 per point: how much of the sky it sees past the rest of him."""
    pr = ctx.program(vertex_shader="#version 330\nin vec3 p;uniform mat4 m;void main(){gl_Position=m*vec4(p,1);}", fragment_shader="#version 330\nvoid main(){}")
    va = ctx.vertex_array(pr, [(ctx.buffer(P.astype("f4").tobytes()), "3f", "p")], ctx.buffer(I.astype("u4").tobytes()))
    depth = ctx.depth_texture((px, px))
    fb = ctx.framebuffer(depth_attachment=depth)
    ctx.enable(moderngl.DEPTH_TEST)
    c, R = (P.min(0) + P.max(0)) / 2, np.linalg.norm(np.ptp(P, 0)) / 2 * 1.02
    k = np.arange(rays) + .5
    y, a = 1 - 2 * k / rays, k * np.pi * (1 + 5 ** .5)
    r = np.sqrt(1 - y * y)
    seen, most = np.zeros(len(P)), np.zeros(len(P))
    X = P + N * .012
    for d in np.stack([r * np.cos(a), y, r * np.sin(a)], 1):
        if d[1] < -.6:
            continue
        s = m.unit(np.cross([0, 1, 0] if abs(d[1]) < .9 else [1, 0, 0], d))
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
        seen += w * (q[:, 2] * .5 + .5 <= z[i[:, 1], i[:, 0]] + 1.5e-3)
        most += w
    ctx.disable(moderngl.DEPTH_TEST)
    return seen / np.maximum(most, 1e-6)


def folds(P, I, deg):
    """Every edge that two triangles share: its ends, the two triangles, whether it is sharp, whether it sticks out."""
    _, w = np.unique(np.round(P / 2e-5).astype(np.int64), axis=0, return_inverse=True)
    w = w.reshape(-1)[I]
    e = np.concatenate([w[:, [0, 1]], w[:, [1, 2]], w[:, [2, 0]]])
    v = np.concatenate([I[:, [0, 1]], I[:, [1, 2]], I[:, [2, 0]]])
    t = np.tile(np.arange(len(I)), 3)
    fn = m.unit(np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]]))
    mid = P[I].mean(1)
    key = np.minimum(e[:, 0], e[:, 1]) * (w.max() + 1) + np.maximum(e[:, 0], e[:, 1])
    o = np.argsort(key, kind="stable")
    same = np.flatnonzero(key[o][1:] == key[o][:-1])
    a, b = o[same], o[same + 1]
    ta, tb = t[a], t[b]
    bend = (fn[ta] * fn[tb]).sum(1) < np.cos(np.radians(deg))
    convex = ((mid[tb] - mid[ta]) * fn[ta]).sum(1) < 0
    return P[v[a, 0]], P[v[a, 1]], ta, tb, bend, convex


def sharp_edges(P, I, deg=33, gap=.0018):
    """Points along every edge that sticks out."""
    p, q, _, _, bend, convex = folds(P, I, deg)
    p, q = p[bend & convex], q[bend & convex]
    out = []
    n = np.maximum(np.ceil(np.linalg.norm(q - p, axis=1) / gap).astype(int), 1)
    for c in np.unique(n):
        s = n == c
        f = (np.arange(c) + .5) / c
        out.append((p[s][:, None] + (q[s] - p[s])[:, None] * f[None, :, None]).reshape(-1, 3))
    return np.concatenate(out)


def mail_tile(size=1536, across=24, down=30):
    """One repeat of the mail: rings through rings, each row leaning the other way. It was made by many hands and
    mended by none: no two rings are alike, the rows wander, and here and there one is bent, split or gone."""
    top = np.full((size, size), -1.0)
    who = np.zeros((size, size), int)
    dx, dy = size / across, size / down
    rng = np.random.default_rng(8)
    n = across * down
    J = rng.normal(0, 1, (n, 8))
    fate = rng.uniform(0, 1, n)
    for j in range(down):
        for i in range(across):
            k = j * across + i
            if fate[k] < .014:                                           # gone
                continue
            bent = fate[k] > .93
            cx, cy = (i + (.5 if j % 2 else 0) + .25) * dx, (j + .5) * dy
            # the rows sag and crowd together; whole waves of them, so that the tile still closes
            u0, v0 = cx / size * 2 * np.pi, cy / size * 2 * np.pi
            cx += dx * (.26 * np.sin(2 * v0 + 1.1) + .16 * np.sin(u0 + 3 * v0) + .085 * J[k, 0] * (2 if bent else 1))
            cy += dy * (.30 * np.sin(2 * u0 + .4) + .18 * np.sin(3 * u0 - v0 + 2) + .085 * J[k, 1] * (2 if bent else 1))
            R = .60 * dx * (1 + .055 * J[k, 2])
            r = .150 * dx * np.clip(1 + .12 * J[k, 3], .7, 1.35)
            squash = np.clip(.82 + .055 * J[k, 4] * (2.2 if bent else 1), .55, 1.05)
            turn = .16 * J[k, 5] * (2.5 if bent else 1)
            lean = (.62 if j % 2 else -.62) + .11 * J[k, 6]              # out of the plane: over one neighbour, under the next
            m_ = int(np.ceil(R + r + 3))
            ix, iy = np.meshgrid(np.arange(-m_, m_ + 1) + int(cx), np.arange(-m_, m_ + 1) + int(cy))
            x, y = (ix + .5 - cx), (iy + .5 - cy)
            c_, s_ = np.cos(turn), np.sin(turn)
            u, v = x * c_ + y * s_, (-x * s_ + y * c_) / squash
            d = np.hypot(u, v)
            h = np.sqrt(np.maximum(r * r - (d - R) ** 2, 0))
            if .895 < fate[k] <= .93:                                    # split at the rivet
                h = np.where(np.abs(np.angle(np.exp(1j * (np.arctan2(v, u) - 6.28 * fate[k] * 40)))) < .34, 0, h)
            z = np.where(h > 0, lean * u + (.30 + .06 * J[k, 7]) * v + h, -size) / size
            ix, iy = ix % size, iy % size
            q = (z > top[iy, ix]) & (h > 0)
            top[iy[q], ix[q]] = z[q]
            who[iy[q], ix[q]] = k + 1
    solid = top > -.9
    H = np.where(solid, top, -.047)
    g = [(np.roll(H, -1, a) - np.roll(H, 1, a)) * size / 2 for a in (1, 0)]
    N = np.stack([-g[0], -g[1], np.ones_like(H)], -1)
    N[..., :2] = np.clip(N[..., :2], -2.2, 2.2)
    N /= np.linalg.norm(N, axis=-1, keepdims=True)
    ao = np.clip((H - ndimage.gaussian_filter(H, size / across / 5, mode="wrap")) * 27 + .62, .08, 1) * np.where(solid, 1, .25)
    tone = np.r_[1.0, np.clip(rng.normal(.94, .17, n), .5, 1.4)][who]

    def blotch(scale, seed):
        q = ndimage.gaussian_filter(np.random.default_rng(seed).uniform(0, 1, (size, size)), scale, mode="wrap")
        return (q - q.mean()) / q.std()
    ringrust = np.r_[0, rng.normal(0, .20, n)][who]                      # some took the wet worse than the ones beside them
    rust = np.clip(.40 + .24 * blotch(size / 16, 1) + .13 * blotch(size / 60, 2) + ringrust, 0, 1)[..., None]
    grime = np.clip(.5 + .42 * blotch(size / 22, 3), 0, 1)[..., None]
    fresh = np.r_[0, (rng.uniform(0, 1, n) > .955) * 1.0][who][..., None]                # a ring somebody did mend
    c = (1 - rust) * np.array([.300, .285, .265]) + rust * np.array([.265, .160, .095])
    c = c * (1 - fresh) + np.array([.42, .40, .37]) * fresh
    shine = np.clip((H - np.percentile(H[solid], 1)) / (np.percentile(H[solid], 99.5) - np.percentile(H[solid], 1)), 0, 1)
    c = c * tone[..., None] * (.50 + .80 * shine[..., None]) * (1 - .42 * grime)
    c = np.where(solid[..., None], c, np.array([.030, .026, .024]))
    save = lambda n, a: Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype("u1")).save(OUT / f"mail_{n}.jpg", quality=90, subsampling=0)  # noqa: E731
    save("albedo", c)
    save("normal", N * .5 + .5)
    save("orm", np.stack([ao * (1 - .25 * grime[..., 0]), np.where(solid, np.clip(.40 + .32 * rust[..., 0] + .12 * grime[..., 0], 0, 1), .9), np.where(solid, .78 - .42 * rust[..., 0] - .15 * grime[..., 0], 0)], -1))


def unwrap(P, I, kind, rep, sky, sheet):
    """UV per corner. What nobody sees gets little room, his face gets more; copies share a patch."""
    own = (rep == np.arange(len(I))) & (kind != MAIL)
    _, _, ta, tb, bend, _ = folds(P, I, 42)                              # each smooth side of a piece as a whole
    side = connected_components(coo_matrix((np.ones((~bend).sum()), (ta[~bend], tb[~bend])), shape=(len(I), len(I))), directed=False)[1]
    area = np.linalg.norm(np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]]), axis=1)
    seen = (np.bincount(side, area * sky[I].mean(1)) / np.maximum(np.bincount(side, area), 1e-12))[side]
    hidden = seen < .09
    size = np.ones(len(I))
    size[kind == FLESH] = 1.9
    size[kind == TEETH] = 1.7
    size[kind == EYE] = 1.4
    size[kind == GLASS] = 1.25
    size[(kind == RIVET)] = 1.3
    size[hidden] *= .22
    size[~hidden & (seen < .20)] *= .60
    head = P[I].mean(1)[:, 1] > 2.62
    size[head & (kind == STEEL) & (seen >= .20) & (np.abs(P[I].mean(1)[:, 0]) < .21)] = 1.35
    UV = np.zeros((len(I), 3, 2))
    for sh in (0, 1):
        _pack(P, I, own & (sheet == sh), size, UV)
    copy = (rep != np.arange(len(I)))
    UV[copy] = UV[rep[copy]]
    return UV


def _pack(P, I, own, size, UV):
    atlas = xatlas.Atlas()
    sets = []
    for s in np.unique(size):
        q = np.flatnonzero(own & (size == s))
        if len(q):
            u, inv = np.unique(I[q], return_inverse=True)
            sets.append((q, inv.reshape(-1, 3)))
            atlas.add_mesh((P[u] * s).astype("f4"), inv.reshape(-1, 3).astype("u4"))
    co, po = xatlas.ChartOptions(), xatlas.PackOptions()
    co.max_cost, co.normal_deviation_weight, co.max_iterations = 7.0, .9, 1
    po.resolution, po.padding, po.bilinear, po.create_image = SIZE, max(2, SIZE // 800), True, False
    atlas.generate(co, po)
    big = max(atlas.width, atlas.height)
    for k, (q, inv) in enumerate(sets):
        vmap, F, uv = atlas[k]
        assert (vmap[F] == inv).all()
        UV[q] = (uv * [atlas.width, atlas.height] / big)[F]
    say("charts", atlas.chart_count, "atlas", atlas.width, atlas.height, "use", round(float(atlas.utilization), 3))


def main():
    mail_tile()
    b = np.load(OUT / "body.npz")
    P, I, N, J, W, UVm, kind, rep = (b[k] for k in ("P", "I", "N", "J", "W", "UV", "kind", "rep"))
    ctx = moderngl.create_standalone_context()
    vn = np.zeros_like(P)
    for k in range(3):
        for a in range(3):
            vn[:, a] += np.bincount(I[:, k], N[:, k, a], len(P))
    vn = m.unit(vn)
    glass = np.isin(kind, (GLASS,))
    sky = open_sky(ctx, P, vn, I[~glass])
    say("sky")
    sheet = np.where(kind == MAIL, 2, np.where(np.isin(kind, (STEEL, RIVET)), 0, 1))      # which material
    UV = unwrap(P, I, kind, rep, sky, sheet)
    UV[kind == MAIL] = UVm[I[kind == MAIL]]

    # ---- the final vertices ---------------------------------------------------------------------------
    cor, nn, uv = I.ravel(), N.reshape(-1, 3), UV.reshape(-1, 2)
    which = np.repeat(sheet, 3)
    key = np.concatenate([cor[:, None], np.round(nn * 200), np.round(uv * 65535), which[:, None]], 1).astype(np.int64)
    _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
    V, F = cor[first], inv.reshape(-1, 3)
    X, Nn, Uu = P[V], nn[first], uv[first]
    d1, d2 = X[F[:, 1]] - X[F[:, 0]], X[F[:, 2]] - X[F[:, 0]]
    q1, q2 = Uu[F[:, 1]] - Uu[F[:, 0]], Uu[F[:, 2]] - Uu[F[:, 0]]
    det = q1[:, 0] * q2[:, 1] - q1[:, 1] * q2[:, 0]
    sg = np.sign(det) + (det == 0)
    tu, tv = (d1 * q2[:, 1:] - d2 * q1[:, 1:]) * sg[:, None], (d2 * q1[:, :1] - d1 * q2[:, :1]) * sg[:, None]
    T, B = np.zeros_like(X), np.zeros_like(X)
    for k in range(3):
        for a in range(3):
            T[:, a] += np.bincount(F[:, k], tu[:, a], len(X))
            B[:, a] += np.bincount(F[:, k], tv[:, a], len(X))
    T -= Nn * (T * Nn).sum(1, keepdims=True)
    bad = np.linalg.norm(T, axis=1) < 1e-13
    T[bad] = np.cross(Nn[bad], np.where(np.abs(Nn[bad][:, 1:2]) < .9, [0.0, 1, 0], [1.0, 0, 0]))
    T = m.unit(T)
    hand = np.where((np.cross(Nn, T) * B).sum(1) < 0, -1.0, 1.0)
    # what the shared patches cannot know - how deep in him a copy or a ring of mail sits - goes in the vertex colour
    shade = np.ones(len(X))
    vk = np.zeros(len(X), int)
    vk[F.ravel()] = np.repeat(kind, 3)
    many = np.isin(vk, (MAIL, RIVET, IRON))
    shade[many] = (.22 + .78 * step(.02, .62, sky[V]))[many]
    say("vertices", len(X), "triangles", len(F))
    np.savez(OUT / "mesh.npz", P=X, N=Nn, T=np.c_[T, hand], UV=Uu, C=np.c_[shade, shade, shade, np.ones(len(X))], J=J[V], W=W[V], I=F, kind=kind, sheet=sheet)

    # ---- every texel: where on him it lies --------------------------------------------------------------
    pr = ctx.program(vertex_shader="#version 330\nin vec2 u;in vec4 a;in vec4 b;in vec4 c;out vec4 A;out vec4 B;out vec4 C;void main(){A=a;B=b;C=c;gl_Position=vec4(u*2-1,0,1);}",
                     fragment_shader="#version 330\nin vec4 A;in vec4 B;in vec4 C;layout(location=0) out vec4 a;layout(location=1) out vec4 b;layout(location=2) out vec4 c;void main(){a=A;b=B;c=C;}")
    G = []
    for sh in (0, 1):
        G.append(_texels(ctx, pr, F, (rep == np.arange(len(I))) & (sheet == sh), Uu, X, sky[V], Nn, kind, T, hand))
    masks = [g[0] for g in G]
    pts, open_, n, mat = (np.concatenate([g[k] for g in G]) for k in range(1, 5))
    del G
    say("texels", [round(float(q.mean()), 3) for q in masks])
    painted = paint(pts, n, open_, mat, P, I, kind)
    say("painted")
    at = 0
    for name, mask in zip(("plate", "gear"), masks):
        q = slice(at, at + int(mask.sum()))
        at = q.stop
        develop(name, mask, pts[q], open_[q], *(a[q] for a in painted))
    say("saved")


def _texels(ctx, pr, F, own, Uu, X, sky, Nn, kind, T, hand):
    ft = F[own].ravel()
    data = np.concatenate([Uu[ft], X[ft], sky[ft, None], Nn[ft], np.repeat(kind[own], 3)[:, None] + 1, T[ft], hand[ft, None]], 1)
    vao = ctx.vertex_array(pr, [(ctx.buffer(data.astype("f4").tobytes()), "2f 4f 4f 4f", "u", "a", "b", "c")])
    tex = [ctx.texture((SIZE, SIZE), 4, dtype="f4") for _ in range(3)]
    fb = ctx.framebuffer(tex)
    fb.use()
    fb.clear()
    vao.render()
    G = [np.frombuffer(t.read(), "f4").reshape(SIZE, SIZE, 4) for t in tex]
    mask = G[1][..., 3] > .5
    pts, open_ = G[0][mask][:, :3].copy(), G[0][mask][:, 3].copy()
    n, mat = m.unit(G[1][mask][:, :3]).astype("f4"), np.round(G[1][mask][:, 3]).astype(int) - 1
    return mask, pts, open_, n, mat


def develop(sheet, mask, pts, open_, alb, rough, shine, h, glow):
    """Texels -> images, with the relief as a normal map."""
    near = ndimage.distance_transform_edt(~mask, return_distances=False, return_indices=True).astype(np.int32)

    def image(v):
        v = np.asarray(v, "f4")
        o = np.zeros((SIZE, SIZE) + v.shape[1:], "f4")
        o[mask] = v
        return o[near[0], near[1]]

    hm, gm = ndimage.gaussian_filter(image(h), .5), image(pts)
    across = lambda a, axis: np.roll(a, -1, axis) - np.roll(a, 1, axis)  # noqa: E731
    mu, mv = (np.maximum(np.linalg.norm(across(gm, a), axis=2), 2e-4) for a in (1, 0))
    solid = ndimage.binary_erosion(mask, iterations=1)
    gx, gy = (np.where(solid, np.clip(across(hm, a) / q, -.9, .9), 0)[mask] for a, q in ((1, mu), (0, mv)))
    tn = np.stack([-gx, -gy, np.ones_like(gx)], 1)
    say("mm per texel", round(float(np.median(mu[solid]) / 2 * 1000), 2))
    ao = np.clip(.30 + .85 * open_, 0, 1)

    def save(name, a, size=SIZE, q_=92):
        im = Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype("u1"))
        if size != SIZE:
            im = im.resize((size, size), Image.BOX)
        im.save(OUT / f"{sheet}_{name}.jpg", quality=q_, subsampling=0)
    save("albedo", image(alb))
    save("normal", image(m.unit(tn)) * .5 + .5)
    save("orm", np.stack([image(ao), image(rough), image(shine)], -1), SIZE // 2)
    if glow.max() > 0:
        save("emissive", image(np.clip(glow, 0, 1)), SIZE // 2)


def paint(pts, n, open_, mat, P, I, kind):
    rng = np.random.default_rng(17)
    N = len(pts)
    alb = np.zeros((N, 3), "f4")
    rough, shine, h = np.full(N, .6, "f4"), np.zeros(N, "f4"), np.zeros(N, "f4")
    glow = np.zeros((N, 3), "f4")
    n1, n2, n3, n4 = cloud(pts, 3.2, 1, 4), cloud(pts, 11, 7, 4), cloud(pts, 42, 13, 3), noise(pts, 250, 21)
    say("noise")
    shut = 1 - step(.05, .55, open_)                                     # hollows and overlaps
    metal = np.isin(kind, (STEEL, IRON, RIVET, KEY, BLADE))
    E = sharp_edges(P, I[metal])
    near = cKDTree(E)
    metal_t = np.isin(mat, (STEEL, IRON, RIVET, KEY, BLADE))
    d_edge = np.full(N, .05, "f4")
    d_edge[metal_t] = near.query(pts[metal_t].astype("f4"), distance_upper_bound=.05, workers=4)[0].clip(0, .05)
    say("edges", len(E))

    # scratches and dents, struck at random points of the plates
    st = np.flatnonzero(kind == STEEL)
    area = np.linalg.norm(np.cross(P[I[st, 1]] - P[I[st, 0]], P[I[st, 2]] - P[I[st, 0]]), axis=1)

    def strike(count):
        q = st[rng.choice(len(st), count, p=area / area.sum())]
        w = rng.dirichlet((1, 1, 1), count)
        x = (P[I[q]] * w[..., None]).sum(1)
        fn = m.unit(np.cross(P[I[q, 1]] - P[I[q, 0]], P[I[q, 2]] - P[I[q, 0]]))
        return x, fn
    x, fn = strike(1500)
    along = m.unit(np.cross(fn, m.unit(rng.normal(size=(1500, 3)) * [1, .55, 1])))
    L = rng.gamma(2.2, .022, 1500).clip(.012, .19)
    deep = rng.uniform(.3, 1, 1500) ** 2
    s = np.linspace(-.5, .5, 60)
    line = (x[:, None] + along[:, None] * (L[:, None] * s)[..., None] + np.cross(along, fn)[:, None] * (.10 * L[:, None] * (s * s))[..., None]).reshape(-1, 3)
    amount = (deep[:, None] * (1 - np.abs(2 * s) ** 3)).ravel()
    plate = np.flatnonzero(np.isin(mat, (STEEL,)))
    dd, ii = cKDTree(line).query(pts[plate], distance_upper_bound=.006, workers=4)
    ii = np.where(np.isfinite(dd), ii, 0)
    amt = np.where(np.isfinite(dd), amount[ii], 0)
    dd = np.where(np.isfinite(dd), dd, .006)
    scratch, ridge = np.zeros(N, "f4"), np.zeros(N, "f4")
    scratch[plate] = np.exp(-(dd / (.0009 + .0013 * amt)) ** 2) * amt
    ridge[plate] = np.exp(-((dd - .0033) / .0012) ** 2) * amt
    x, _ = strike(620)
    r = rng.gamma(2.5, .0075, 620).clip(.006, .045)
    dent = np.zeros(N, "f4")
    dd, ii = cKDTree(x).query(pts[plate], k=3, workers=4)
    dent[plate] = (np.maximum(1 - (dd / r[ii]) ** 2, 0) ** 2 * r[ii] * .085).sum(1)
    say("scratches and dents")

    # ---- metals
    low = step(.75, .05, pts[:, 1])                                      # mud and wet from the ground up
    runs = cloud(pts * [1, .16, 1], 26, 31, 3)                           # where water ran down
    R = .44 * n1 + .34 * n2 + .22 * n3
    rust = step(.40, .640, .04 * (n4 - .5) + R + .16 * shut + .10 * (runs - .5) + .06 * low - .10 * step(.004, 0, d_edge))
    crust = step(.60, .74, R + .10 * shut)
    halo = np.clip(1 - np.abs(rust - .45) * 2.4, 0, 1)
    grain = noise(pts * [1, .05, 1], 380, 41) * .5 + noise(pts * [.05, 1, 1], 380, 43) * .5
    steel = ramp(np.clip(.50 * n2 + .32 * n1 + .18 * n3 + .10 * (grain - .5), 0, 1), (0, (36, 35, 33)), (.35, (64, 63, 59)), (.6, (92, 91, 84)), (1, (130, 126, 114)))
    patina = step(.52, .72, cloud(pts, 5.5, 53, 3))[:, None] * .60
    steel = mix(steel, steel * np.array([.84, .97, .93]), patina[:, 0])                                     # the green-grey of old oil
    ox = ramp(np.clip(.55 * n3 + .30 * n2 + .25 * (n4 - .5) + .08, 0, 1), (0, (28, 18, 14)), (.35, (57, 34, 23)), (.62, (87, 52, 31)), (1, (124, 78, 46)))
    ox = mix(ox, ox * np.array([.62, .56, .54]), crust * .75)
    c = mix(steel, ox, rust * .90)
    c = mix(c, np.array([.44, .255, .135]), halo * .28 * n3)
    streak = step(.55, .85, runs) * step(.15, .5, np.abs(n[:, 1]) * -1 + 1) * (1 - rust)
    c = mix(c, np.array([.150, .095, .066]), streak * .50)
    dirt = np.clip(shut * .85 + .30 * low * n2, 0, .92)
    c = mix(c, np.array([.040, .032, .027]), dirt * .85)
    bright = np.exp(-(d_edge / (.0016 + .0030 * n2)) ** 2) * step(.40, .72, n3 * .6 + n2 * .3 + .22 * open_) * step(.05, .35, open_)
    worn = np.clip(np.exp(-(d_edge / .016) ** 2) * step(.50, .72, n3 * .6 + n2 * .4) * .50 + .40 * step(.60, .80, n2 * .7 + n4 * .2) * (1 - rust) * open_, 0, 1)
    c = mix(c, np.array([.54, .52, .475]), worn * .40)
    c = mix(c, np.array([.055, .038, .030]), np.clip(scratch * .95, 0, .85))
    c = mix(c, np.array([.66, .63, .575]), np.clip(ridge * .50 + bright * .62, 0, .9))
    pit = step(.70, .92, n4) * (.25 + .75 * rust)
    c = c * (1 - .35 * pit)[:, None]
    rg = np.clip(.40 + .42 * rust + .10 * (n3 - .5) - .16 * bright - .10 * worn + .25 * dirt, .18, 1)
    sh = np.clip(.95 - .72 * rust - .5 * dirt + .30 * bright, .06, 1)
    hh = -.00055 * pit - .0010 * scratch + .0005 * ridge - dent + .0009 * crust * n3 + .0016 * (n2 - .5) + .0005 * rust * (n4 - .5) + .0004 * rust
    q = metal_t
    alb[q], rough[q], shine[q], h[q] = c[q], rg[q], sh[q], hh[q]
    q = mat == RIVET
    alb[q] = mix(c[q], np.array([.50, .46, .41]), .30 * step(.3, .8, open_[q]))
    h[q] *= .4
    q = mat == IRON                                                      # chains, spikes, the lamp: black iron gone brown
    k = np.clip(.45 * n2[q] + .35 * n3[q] + .20 * n4[q], 0, 1)
    iron = ramp(k, (0, (28, 24, 22)), (.40, (56, 47, 41)), (.65, (84, 69, 58)), (1, (116, 95, 77)))
    iron = mix(iron, np.array([.27, .155, .095]), rust[q] * .55)
    iron = mix(iron, np.array([.62, .58, .52]), np.clip(bright[q] * .55 + .22 * step(.55, .75, n2[q]) * open_[q], 0, 1))
    alb[q] = mix(iron, np.array([.05, .04, .034]), dirt[q] * .7)
    rough[q], shine[q], h[q] = np.clip(.42 + .30 * rust[q] - .1 * bright[q], .2, 1), np.clip(.80 - .45 * rust[q], .1, 1), .0006 * n3[q] + .0005 * n4[q] - .0003 * pit[q]
    q = mat == KEY
    k = np.clip(.5 * n2[q] + .5 * n3[q], 0, 1)
    key = ramp(k, (0, (34, 25, 18)), (.45, (70, 50, 34)), (.75, (104, 78, 52)), (1, (140, 110, 76)))
    alb[q] = mix(mix(key, np.array([.27, .15, .085]), rust[q] * .50), np.array([.62, .51, .37]), bright[q] * .7)
    rough[q], shine[q] = .36 + .28 * rust[q], .85 - .4 * rust[q]

    # ---- the axe: dark steel, a ground edge, and what it was last used for
    q = mat == BLADE
    a = (pts[q] - rig.GRIP["r"]) @ clips.axe_frame()
    k = ramp(np.clip(.5 * n2[q] + .3 * n1[q] + .2 * n3[q], 0, 1), (0, (44, 38, 38)), (.5, (84, 74, 72)), (1, (124, 112, 106)))
    k = mix(k, np.array([.27, .135, .095]), rust[q] * .55)
    ground = np.exp(-(d_edge[q] / .010) ** 2)
    k = mix(k, np.array([.72, .69, .66]), np.clip(ground * .45 + bright[q] * .5, 0, .85))
    k = mix(k, np.array([.08, .05, .045]), np.clip(scratch[q] * .8, 0, .8))
    drip = cloud(np.stack([a[:, 0] * .35, a[:, 1], a[:, 2]], 1), 46, 61, 3)
    blood = step(.44, .60, .55 * np.exp(-(d_edge[q] / .060) ** 2) + .52 * drip + .30 * step(gear.HEAD_Y + .05, gear.HEAD_Y - .28, a[:, 1]) - .38) * step(.02, .16, a[:, 0])
    old = ramp(np.clip(.6 * drip + .4 * n3[q], 0, 1), (0, (38, 4, 4)), (.5, (84, 8, 7)), (1, (128, 18, 13)))
    alb[q] = mix(k, old, blood * .92)
    rough[q], shine[q] = np.clip(.40 + .3 * rust[q], 0, 1) * (1 - blood) + .26 * blood, .90 * (1 - .5 * rust[q]) * (1 - blood) + .72 * blood
    h[q] = -.0004 * pit[q] - .0007 * scratch[q] + .0006 * blood + .0008 * (n2[q] - .5)

    # ---- leather and cloth
    q = mat == LEATHER
    k = np.clip(.55 * n2[q] + .30 * n3[q] + .15 * n4[q], 0, 1)
    c = ramp(k, (0, (27, 18, 13)), (.40, (56, 36, 25)), (.70, (86, 56, 38)), (1, (116, 80, 56)))
    crease = np.clip(1 - np.abs(cloud(pts[q], 60, 71, 2) - .5) * 14, 0, 1)
    c = mix(c, np.array([.055, .035, .026]), crease * .55 + shut[q] * .6 * (1 - crease * .55))
    c = mix(c, np.array([.52, .39, .29]), step(.62, .85, n2[q] * .6 + n3[q] * .4) * .35 * open_[q])
    alb[q], rough[q], shine[q] = c, np.clip(.60 + .2 * (n3[q] - .5), 0, 1), .22 * (1 - shut[q])
    h[q] = -.0009 * crease + .0005 * n4[q] + .0009 * n2[q]
    q = mat == CLOTH
    p = pts[q]
    k = np.clip(.50 * n1[q] + .35 * n2[q] + .15 * n4[q], 0, 1)
    c = ramp(k, (0, (24, 22, 21)), (.45, (47, 44, 41)), (.75, (68, 62, 56)), (1, (92, 82, 72)))
    stain = step(.50, .72, .6 * cloud(p * [1, .4, 1], 9, 81, 4) + .4 * n3[q] + .22 * step(1.1, .62, p[:, 1]))
    c = mix(c, np.array([.215, .115, .072]), stain * .60)
    gore = step(.62, .74, cloud(p * [1, .45, 1], 6, 88, 4)) * step(1.35, .9, p[:, 1])
    c = mix(c, np.array([.135, .022, .018]), gore * .60)
    weave = .5 + .5 * np.sin(p[:, 0] * 1500) * np.sin(p[:, 1] * 1500)
    c = c * (.80 + .30 * weave * n3[q])[:, None] * (1 - .55 * shut[q])[:, None]
    alb[q], rough[q], shine[q], h[q] = c, .95, .0, .0006 * weave + .0014 * n3[q] + .0004 * n4[q]

    # ---- what is left of the man
    q = mat == FLESH
    p, hd = pts[q], open_[q]
    k = np.clip(.45 * n2[q] + .35 * n3[q] + .20 * cloud(p, 95, 91, 2), 0, 1)
    c = ramp(k, (0, (84, 50, 46)), (.35, (132, 88, 79)), (.62, (163, 118, 105)), (1, (190, 150, 133)))
    livid = step(.45, .75, cloud(p, 24, 95, 3))
    c = mix(c, np.array([.40, .25, .29]), livid * .45)                                                     # bruise
    raw = step(.60, .76, cloud(p, 30, 97, 3))
    c = mix(c, np.array([.40, .10, .095]), raw * .30)
    vein = np.clip(1 - np.abs(cloud(p, 34, 99, 2) - .5) * 26, 0, 1)
    c = mix(c, np.array([.30, .15, .19]), vein * .30)
    ax = np.abs(p[:, 0])
    lip = np.exp(-((face.gape(p) + .0045) / .0070) ** 2) * step(.20, .235, p[:, 2])
    c = mix(c, np.array([.37, .185, .180]), lip * .38)
    inside = step(.271, .262, p[:, 2]) * (face.gape(p) > -.006) * (ax < .062)
    c = mix(c, np.array([.22, .035, .04]), inside * .85)
    under = step(2.722, 2.745, p[:, 1])                                                                    # behind the mask: black
    c = mix(c, np.array([.030, .016, .015]), under * .94)
    c = c * (1 - .50 * shut[q])[:, None]
    drool = step(.58, .72, cloud(p * [1, .12, 1], 60, 103, 2)) * step(2.605, 2.585, p[:, 1]) * step(.075, .05, ax)
    c = mix(c, np.array([.20, .035, .03]), drool * .45)
    alb[q] = c
    rough[q], shine[q] = np.clip(.52 - .10 * lip - .2 * drool + .1 * n3[q], .15, 1), np.clip(.26 + .12 * lip + .3 * drool, 0, 1) * (1 - .7 * under)
    h[q] = .0011 * cloud(p, 150, 105, 3) + .0014 * n3[q] - .0009 * np.clip(1 - np.abs(cloud(p, 70, 107, 2) - .5) * 12, 0, 1)
    q = mat == TEETH
    p = pts[q]
    k = np.clip(.45 * n3[q] + .35 * n4[q] + .25 * n2[q], 0, 1)
    c = ramp(k, (0, (112, 84, 46)), (.5, (166, 138, 86)), (1, (204, 182, 132)))
    root = step(.007, .020, np.abs(p[:, 1] - 2.6215))
    c = mix(c, np.array([.25, .12, .07]), root * .62 + .25 * step(.55, .8, n3[q]) * (1 - root))
    alb[q], rough[q], shine[q] = c, .30, .55
    alb[mat == DARK] = (.012, .008, .008)
    q = mat == EYE                                                       # clouded, a dull coal in the middle
    for s in (1, -1):
        w = q & (pts[:, 0] * s > 0)
        r = np.hypot(pts[w, 0] - s * .073, pts[w, 1] - 2.760) + .05 * (pts[w, 2] < .226)
        c = mix(np.array([[.30, .20, .13]]), np.array([.035, .014, .010]), step(.0088, .0070, r))
        alb[w] = c * (1 - .7 * step(.009, .014, r))[:, None]
        glow[w] = (np.array([1.0, .30, .05]) * (step(.0070, .0042, r) * step(.0010, .0030, r) * .85)[:, None])
        rough[w], shine[w] = .18, .9

    # ---- the lamp: fire behind smoked glass
    q = mat == GLASS
    p = (pts[q] - rig.LAMP_AT) @ rig.LAMP_FRAME
    a, v = np.arctan2(p[:, 0], p[:, 2]), (p[:, 1] - gear.LAMP_LOW) / (gear.LAMP_TOP - gear.LAMP_LOW)
    c3 = np.stack([np.sin(a) * .5, v * .55, np.cos(a) * .5], 1)
    lick = cloud(c3 * [1, .55, 1], 9, 111, 4)
    width = .52 + .16 * np.sin(v * 9)
    tongue = np.abs(((a / (2 * np.pi) * 5 + .22 * np.sin(v * 7 + a) + .5) % 1) - .5) * 2
    fire = np.clip(1.25 - tongue / width, 0, 1) * step(.86, .16, v + .34 * (lick - .5) + .20 * tongue) * step(-.02, .10, v)
    heat = np.clip(.26 + .20 * lick + .20 * np.exp(-((v - .3) / .35) ** 2) + .80 * fire, 0, 1)
    g_ = ramp(heat, (0, (40, 8, 1)), (.35, (132, 44, 6)), (.60, (214, 98, 18)), (.82, (255, 170, 58)), (1, (255, 226, 142)))
    soot = step(.55, .80, .5 * lick + .5 * step(.70, 1.0, v) + .12 * n2[q])
    glow[q] = g_ * (1 - .62 * soot)[:, None]
    alb[q], rough[q], shine[q] = np.array([.30, .17, .07]), .22, .7
    return np.clip(alb, 0, 1), rough, shine, h, glow


main()
