"""Tools both creatures of the hive are sculpted with: solids as distance fields, folds that grow over a surface,
painting, and the way from a dense sculpt to a game mesh with maps. Metres, y up, facing +z, +x is its left."""
import json
import struct
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
from scipy import ndimage
from scipy.sparse import coo_matrix, diags, identity
from scipy.spatial import cKDTree

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[3]
BUILD = REPO / "build" / "hive"
MODELS = REPO / "assets" / "models" / "character"
POOL = ThreadPoolExecutor(8)
NOISE = ThreadPoolExecutor(8)                      # its own: work in POOL asks for noise, and would wait for itself
T0 = time.time()


def say(*a):
    print(f"{time.time() - T0:6.1f}s", *a, flush=True)


def unit(v):
    v = np.asarray(v, float)
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-12)


# ---- noise and colour ------------------------------------------------------------------------------------------

def noise(P, scale, seed=0):
    """Value noise, 0..1."""
    P = np.asarray(P, "f4")
    if len(P) > 200000:
        return np.concatenate(list(NOISE.map(lambda q: noise(q, scale, seed), np.array_split(P, 1 + len(P) // 190000))))
    q = P * np.float32(scale) + np.float32(seed * 17.31 + 40)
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


def cloud(P, scale, seed=0, octaves=4):
    a, s, out = 1.0, 0.0, 0
    for k in range(octaves):
        out = out + a * noise(P, scale * 2.03 ** k, seed + k)
        s += a
        a *= .55
    return np.clip((out / s - .5) * 1.7 + .5, 0, 1)


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def mix(a, b, t):
    t = np.asarray(t, float)
    a, b = np.asarray(a, float), np.asarray(b, float)
    if t.ndim == 1 and (a.ndim == 2 or b.ndim == 2 or a.shape == (3,) or b.shape == (3,)):
        t = t[:, None]
    return a * (1 - t) + b * t


def rgb(r, g, b):
    return np.array([r, g, b], float) / 255


# ---- solids ----------------------------------------------------------------------------------------------------

def smin(a, b, k):
    h = np.clip(.5 + .5 * (b - a) / k, 0, 1)
    return b * (1 - h) + a * h - k * h * (1 - h)


def smax(a, b, k):
    return -smin(-a, -b, k)


def ball(P, c, r):
    """An ellipsoid (r of three) or a ball."""
    q = P - np.asarray(c, "f4")
    r = np.broadcast_to(np.asarray(r, "f4"), (3,))
    k0 = np.sqrt(((q / r) ** 2).sum(-1))
    k1 = np.sqrt(((q / (r * r)) ** 2).sum(-1))
    return np.where(k0 < 1e-3, -r.min(), k0 * (k0 - 1) / np.maximum(k1, 1e-9))


def turned(P, c, R):
    return (P - np.asarray(c, "f4")) @ np.asarray(R, "f4")


def rot(axis, deg):
    a = unit(axis)
    t = np.radians(deg)
    K = np.array([[0, -a[2], a[1]], [a[2], 0, -a[0]], [-a[1], a[0], 0]])
    return np.eye(3) + np.sin(t) * K + (1 - np.cos(t)) * K @ K


def limb(P, path, radius):
    """A chain of round cones through the points of the path."""
    path, radius = np.asarray(path, "f4"), np.broadcast_to(np.asarray(radius, "f4"), (len(path),))
    best = np.full(P.shape[:-1], 1e3, "f4")
    for a, b, ra, rb in zip(path[:-1], path[1:], radius[:-1], radius[1:]):
        e = b - a
        t = np.clip(((P - a) @ e) / max(e @ e, 1e-12), 0, 1)
        d = np.sqrt(((P - a - t[..., None] * e) ** 2).sum(-1)) - (ra + (rb - ra) * t)
        best = np.minimum(best, d)
    return best


def curve(points, n):
    """n even points along a smooth line through the given ones."""
    from scipy.interpolate import CubicSpline
    p = np.asarray(points, float)
    s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))]
    q = CubicSpline(s, p)(np.linspace(0, s[-1], 800))
    l = np.r_[0, np.cumsum(np.linalg.norm(np.diff(q, axis=0), axis=1))]
    return np.stack([np.interp(np.linspace(0, l[-1], n), l, q[:, k]) for k in range(p.shape[1])], 1)


def march(f, lo, hi, cell):
    """The skin of a distance field. f takes (n,3) points."""
    from skimage import measure
    lo, hi = np.asarray(lo, float), np.asarray(hi, float)
    n = np.ceil((hi - lo) / cell).astype(int) + 1
    ax = [np.float32(lo[k] + np.arange(n[k]) * cell) for k in range(3)]

    def slab(i):
        g = np.stack(np.meshgrid(ax[0][i], ax[1], ax[2], indexing="ij"), -1).reshape(-1, 3)
        return np.asarray(f(g), "f4").reshape(len(i), n[1], n[2])
    D = np.concatenate(list(POOL.map(slab, np.array_split(np.arange(n[0]), max(1, n[0] // 6)))))
    V, F, _, _ = measure.marching_cubes(D, 0.0, spacing=(cell,) * 3)
    V = V + lo
    return outward(V, F)


def volume(P, I):
    return np.einsum("ij,ij->", P[I[:, 0]], np.cross(P[I[:, 1]], P[I[:, 2]])) / 6


def outward(P, I):
    return (P, I) if volume(P - P.mean(0), I) > 0 else (P, I[:, ::-1])


def biggest(P, I, keep=1):
    from scipy.sparse.csgraph import connected_components
    n = len(P)
    _, c = connected_components(coo_matrix((np.ones(len(I) * 2), (I[:, [0, 1]].reshape(-1), I[:, [1, 2]].reshape(-1))), (n, n)), False)
    top = np.argsort(-np.bincount(c))[:keep]
    ok = np.isin(c, top)
    m = np.cumsum(ok) - 1
    return P[ok], m[I[ok[I[:, 0]]]]


def join(parts):
    P, I, n = [], [], 0
    for p, i in parts:
        P.append(np.asarray(p, float))
        I.append(np.asarray(i, int) + n)
        n += len(p)
    return np.concatenate(P), np.concatenate(I)


def normals(P, I):
    f = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]])
    N = np.zeros_like(P, dtype=float)
    for k in range(3):
        for c in range(3):
            N[:, c] += np.bincount(I[:, k], f[:, c], len(P))
    return unit(N)


def around(P, I):
    """Row-normalised neighbour average."""
    n = len(P)
    e = np.concatenate([I[:, [0, 1]], I[:, [1, 2]], I[:, [2, 0]]])
    A = coo_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), (n, n)).tocsr()
    A = ((A + A.T) > 0).astype(float)
    return diags(1 / np.maximum(np.asarray(A.sum(1)).ravel(), 1)) @ A


def relax(P, I, n, strength=.5):
    A = around(P, I)
    for _ in range(n):
        P = P + strength * (A @ P - P)
        P = P - strength * 1.03 * (A @ P - P)
    return P


def hollows(P, I, N, spread=6):
    """Per point: above 0 in a hollow, below 0 on a crest, in units of its own spread."""
    A = around(P, I)
    q = P
    for _ in range(spread):
        q = A @ q
    h = ((q - P) * N).sum(1)
    return h / max(np.percentile(np.abs(h), 95), 1e-9)


# ---- folds -----------------------------------------------------------------------------------------------------

def crest(u):
    """0 in the middle of a furrow .. 1 on top of the fold beside it, for a stripe pattern u."""
    a = np.percentile(np.abs(u), 97)
    return 1 - np.arccos(np.clip(u / a, -1, 1)) / np.pi


def bulge(t):
    """The round back of a fold over its furrow."""
    return np.sqrt(np.clip(1 - (1 - t) ** 2, 0, 1))


def folds_flat(shape, cell, wave, seed, steps=240, r=.7):
    """Stripes that wander like the folds of a brain, on a flat sheet (Swift-Hohenberg)."""
    rng = np.random.default_rng(seed)
    k = 2 * np.pi * np.hypot(*np.meshgrid(np.fft.fftfreq(shape[0], cell), np.fft.fftfreq(shape[1], cell), indexing="ij"))
    q = (1 - (k * wave / (2 * np.pi)) ** 2) ** 2
    dt = .5
    u = rng.normal(0, .1, shape)
    for _ in range(steps):
        u = np.fft.ifft2(np.fft.fft2(u / dt - u ** 3) / (1 / dt - r + q)).real
    return u


def folds_on(P, I, wave, seed, steps=140, r=.7):
    """The same over any closed surface. `wave`: metres from fold to fold, one number or one per point."""
    from scipy.sparse.linalg import splu
    n = len(P)
    a, b, c = P[I[:, 0]], P[I[:, 1]], P[I[:, 2]]
    area = np.linalg.norm(np.cross(b - a, c - a), axis=1) / 2
    W = []
    for i, j, k in ((0, 1, 2), (1, 2, 0), (2, 0, 1)):
        e, f = P[I[:, i]] - P[I[:, k]], P[I[:, j]] - P[I[:, k]]
        cot = np.clip((e * f).sum(1) / np.maximum(np.linalg.norm(np.cross(e, f), axis=1), 1e-12), -5, 5) / 2
        W.append(coo_matrix((cot, (I[:, i], I[:, j])), (n, n)))
    W = sum(w + w.T for w in W).tocsr()
    M = sum(np.bincount(I[:, k], area / 3, n) for k in range(3))
    L = W - diags(np.asarray(W.sum(1)).ravel())
    s = np.broadcast_to(np.asarray(wave, float), (n,)) / (2 * np.pi)
    B = identity(n) + diags(s * s / np.maximum(M, 1e-12)) @ L
    dt = .5
    lu = splu((identity(n) * (1 / dt - r) + B @ B).tocsc())
    u = np.random.default_rng(seed).normal(0, .1, n)
    for _ in range(steps):
        u = lu.solve(u / dt - u ** 3)
    return u


def carry(P, Q, v, k=6):
    """Values v at points Q, read at P."""
    d, i = cKDTree(Q).query(P, k=k, workers=-1)
    w = 1 / np.maximum(d, 1e-7) ** 2
    w /= w.sum(1, keepdims=True)
    return (v[i] * (w if np.ndim(v) == 1 else w[..., None])).sum(1)


# ---- to a game mesh --------------------------------------------------------------------------------------------

def fewer(P, I, triangles):
    """Brought down in stages: one long way at once gets stuck on the slivers around poles."""
    import fast_simplification
    P, I = np.asarray(P, "f4"), np.asarray(I, "i4")
    for go in range(24):
        if len(I) <= triangles * 1.05:
            break
        goal = max(triangles, len(I) // 4)
        P, I = fast_simplification.simplify(P, I, max(0.0, 1 - goal / len(I)), agg=5 + go / 2)
        P, i = np.unique(np.round(P, 5), axis=0, return_inverse=True)          # points that ended up on one another become one
        I = i.reshape(-1)[I].astype("i4")
        I = I[(I[:, 0] != I[:, 1]) & (I[:, 1] != I[:, 2]) & (I[:, 2] != I[:, 0])]
    P, I = np.asarray(P, float), np.asarray(I, int)
    f = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]])
    return P, I[np.linalg.norm(f, axis=1) > 1e-12]


class Glb:
    def __init__(self):
        self.bin, self.views, self.acc = bytearray(), [], []

    def view(self, raw, target=None):
        while len(self.bin) % 4:
            self.bin.append(0)
        v = {"buffer": 0, "byteOffset": len(self.bin), "byteLength": len(raw)}
        if target:
            v["target"] = target
        self.bin += raw
        self.views.append(v)
        return len(self.views) - 1

    def add(self, a, kind, ctype, target=None, bounds=False, unit=False):
        dt = {5126: "<f4", 5123: "<u2", 5125: "<u4", 5121: "u1"}[ctype]
        a = np.ascontiguousarray(a, dt)
        d = {"bufferView": self.view(a.tobytes(), target), "componentType": ctype, "count": len(a), "type": kind}
        if unit:
            d["normalized"] = True
        if bounds:
            f = a.reshape(len(a), -1)
            d["min"], d["max"] = [float(x) for x in f.min(0)], [float(x) for x in f.max(0)]
        self.acc.append(d)
        return len(self.acc) - 1


def write_glb(path, name, rig, prims, materials, images, clips, fps):
    """rig: names, parents, rest (world). prims: dicts P N T UV J W I material. clips: name -> (q (n,J,4), t (n,J,3), s (n,J,3))."""
    names, parents, rest = rig
    g, J = Glb(), len(names)
    out = []
    for m in prims:
        w = np.floor(m["W"] * 255)
        left = (255 - w.sum(1)).astype(int)
        order = np.argsort(-(m["W"] * 255 - w), axis=1)
        for k in range(4):
            w[np.arange(len(w)), order[:, k]] += k < left
        out.append({"attributes": {
            "POSITION": g.add(m["P"], "VEC3", 5126, 34962, True), "NORMAL": g.add(m["N"], "VEC3", 5126, 34962),
            "TANGENT": g.add(m["T"], "VEC4", 5126, 34962), "TEXCOORD_0": g.add(m["UV"], "VEC2", 5126, 34962),
            "JOINTS_0": g.add(m["J"], "VEC4", 5121, 34962), "WEIGHTS_0": g.add(w, "VEC4", 5121, 34962, unit=True)},
            "indices": g.add(m["I"].reshape(-1), "SCALAR", 5125, 34963), "material": m["material"]})
    ibm = np.tile(np.eye(4), (J, 1, 1))
    ibm[:, 3, :3] = -rest
    ib = g.add(ibm.reshape(J, 16), "MAT4", 5126)
    offset = np.array([rest[i] - (rest[p] if p >= 0 else 0) for i, p in enumerate(parents)])
    nodes = []
    for i, n in enumerate(names):
        d = {"name": n, "translation": [float(x) for x in offset[i]]}
        kids = [k for k, p in enumerate(parents) if p == i]
        if kids:
            d["children"] = kids
        nodes.append(d)
    nodes.append({"name": name, "mesh": 0, "skin": 0})
    anims = []
    for clip, (q, t, s) in clips.items():
        time_, one = g.add(np.arange(len(q)) / fps, "SCALAR", 5126, None, True), g.add(np.array([0.0]), "SCALAR", 5126, None, True)
        samplers, channels = [], []

        def track(node, what, v, kind, base):
            if np.abs(v - base).max() < 1e-5:
                return
            still = np.abs(v - v[0]).max() < 1e-5
            samplers.append({"input": one if still else time_, "interpolation": "LINEAR", "output": g.add(v[:1] if still else v, kind, 5126)})
            channels.append({"sampler": len(samplers) - 1, "target": {"node": node, "path": what}})
        for i in range(J):
            track(i, "rotation", q[:, i], "VEC4", np.array([0, 0, 0, 1.0]))
            track(i, "translation", t[:, i], "VEC3", offset[i])
            track(i, "scale", s[:, i], "VEC3", np.ones(3))
        # every clip lasts as long as it is written, whatever moves in it
        samplers.append({"input": time_, "interpolation": "LINEAR", "output": g.add(q[:, 0], "VEC4", 5126)})
        channels = [c for c in channels if not (c["target"]["node"] == 0 and c["target"]["path"] == "rotation")]
        channels.append({"sampler": len(samplers) - 1, "target": {"node": 0, "path": "rotation"}})
        anims.append({"name": clip, "samplers": samplers, "channels": channels})
    doc = {
        "asset": {"version": "2.0", "generator": "Nine Under chr_hive"}, "scene": 0, "scenes": [{"nodes": [0, J]}], "nodes": nodes,
        "meshes": [{"name": name, "primitives": out}], "skins": [{"name": name, "joints": list(range(J)), "inverseBindMatrices": ib, "skeleton": 0}],
        "materials": materials, "textures": [{"source": k, "sampler": 0} for k in range(len(images))],
        "samplers": [{"magFilter": 9729, "minFilter": 9987, "wrapS": 10497, "wrapT": 10497}],
        "images": [{"name": p.stem, "mimeType": "image/png" if p.suffix == ".png" else "image/jpeg", "bufferView": g.view(p.read_bytes())} for p in images],
        "accessors": g.acc, "bufferViews": g.views, "buffers": [{"byteLength": 0}]}
    if anims:
        doc["animations"] = anims
    while len(g.bin) % 4:
        g.bin.append(0)
    doc["buffers"][0]["byteLength"] = len(g.bin)
    js = json.dumps(doc, separators=(",", ":")).encode()
    js += b" " * (-len(js) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(g.bin)))
        f.write(struct.pack("<II", len(js), 0x4E4F534A) + js)
        f.write(struct.pack("<II", len(g.bin), 0x004E4942) + bytes(g.bin))
    say(path.name, path.stat().st_size // 1024, "KB")
