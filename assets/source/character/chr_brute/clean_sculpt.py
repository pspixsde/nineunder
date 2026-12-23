"""Step 1: a raw generated sculpt -> one clean, closed skin (sculpt_body.npz).

  python clean_sculpt.py raw.glb

The generator drew the body whole and dressed it: cloth, ropes and bones are thin shells round a hollow, naked
Brute. A flood that fills the widest spaces first parts that hollow from the air; the walls that touch it are his
skin and everything else is dropped (build_body.py dresses him again, in pieces that can move).
Then as for the Hellhound: a signed distance to the wall, smoothed where the form is broad (facets go, muscles are
drawn out again), left alone where it is fine, and meshed again.
Sculpt units (one unit from sole to crown), his left +X, front +Z, until build_body.py.
"""
import json
import struct
import sys
from pathlib import Path

import numpy as np
from scipy import ndimage
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from scipy.spatial import cKDTree
from skimage import measure
from skimage.segmentation import watershed

import sculpt_file

SUB = 2
CELL = .0011
# smoothing (sculpt units): fine forms, broad forms, what the muscles stand out from; and how far they are drawn out
MID, BROAD, FORM, RELIEF = .0017, .0050, .015, .60
# a sixth finger behind each big palm: from, to, how thick
EXTRA = [((.310, -.098, -.0235), (.274, -.131, -.053), .0165), ((-.302, -.104, -.025), (-.278, -.131, -.045), .0165)]
TRIANGLES = 900_000


def read(path):
    raw = Path(path).read_bytes()
    n = struct.unpack_from("<I", raw, 12)[0]
    doc, blob = json.loads(raw[20:20 + n]), memoryview(raw)[28 + n:]

    def get(i):
        a = doc["accessors"][i]
        v = doc["bufferViews"][a["bufferView"]]
        w = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[a["type"]]
        t = np.dtype({5126: "<f4", 5125: "<u4", 5123: "<u2", 5121: "u1"}[a["componentType"]])
        r = np.frombuffer(blob, t, a["count"] * w, v.get("byteOffset", 0) + a.get("byteOffset", 0)).reshape(-1, w)
        return r.astype("f4") / np.iinfo(t).max if a.get("normalized") else r

    p = doc["meshes"][0]["primitives"][0]
    at = p["attributes"]
    return get(at["POSITION"]).astype("f4"), get(p["indices"]).astype("i8").reshape(-1, 3), get(at["COLOR_0"])[:, :3].astype("f4")


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def care(P):
    """0..1: how far each point keeps the sculpt nearly as it is."""
    x, y, z = P.T
    hand = step(-.045, -.070, y) * step(.185, .200, np.abs(x))
    foot = step(-.42, -.45, y)
    return np.maximum(np.maximum(hand, foot), .18).astype("f4")


def signed(tree, n, X, flood, far, big, some=120_000):
    """In slices: the PC has other work."""
    return np.concatenate([_signed(tree, n, X[k:k + some], flood[k:k + some], far, big) for k in range(0, len(X), some)])


def _signed(tree, n, X, flood, far, big):
    d, i = tree.query(X, k=10, workers=6, distance_upper_bound=far)
    none = ~np.isfinite(d)
    i[none] = 0
    h = np.maximum(d[:, 3:4], .3 * big)
    w = np.where(none, 0, np.exp(-np.square(np.where(none, 0, d) / h)))
    s = (((X[:, None] - tree.data[i]) * n[i]).sum(2) * w).sum(1) / np.maximum(w.sum(1), 1e-9)
    d = np.where(none[:, 0], far, d[:, 0])
    s = np.sign(s) * np.clip(np.abs(s), .5 * d, d)
    return np.where(d > 1.5 * big, flood * d, s).astype("f4")


def main():
    cell = CELL
    big = cell * SUB
    P, I, C = read(sys.argv[1])
    lo = P.min(0) - 6 * big
    dim = np.ceil((P.max(0) + 6 * big - lo) / big).astype(int)
    at = tuple(((P - lo) / big).astype(int).T)
    wall = np.zeros(dim, bool)
    wall[at] = True
    d = ndimage.distance_transform_edt(~wall).astype("f4")
    wide = 7.5
    l, _ = ndimage.label(d > wide)
    size = np.bincount(l.ravel())
    outside = l[0, 0, 0]
    size[0] = size[outside] = 0
    inside = np.argsort(-size)[:2]
    marks = np.zeros(l.shape, "i4")
    marks[l == outside] = 1
    marks[np.isin(l, inside)] = 2
    other = np.flatnonzero((size > 1000) & ~np.isin(np.arange(len(size)), inside))
    marks[np.isin(l, other)] = 3                                     # the pouch at his belt is hollow too
    near = (d <= wide + .7) & ~wall
    w = watershed(-np.round(d * 8).astype("i4"), marks * near, mask=near)
    w[marks > 0] = marks[marks > 0]
    del l, marks, near, d
    inner = w == 2
    del w
    # his skin: the wall within reach of the hollow
    reach = ndimage.binary_dilation(inner, iterations=2)
    mine = reach[at]
    print("skin", round(float(mine.mean()), 3), "of the raw points; hollow", int(inner.sum()), flush=True)
    solid = inner | (wall & reach)
    solid = ndimage.binary_fill_holes(solid)
    wall &= reach

    n = np.zeros_like(P)
    f = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]])
    blur = ndimage.gaussian_filter(inner.astype("f4"), 1.3)
    c = ((P[I].mean(1) - lo) / big - .5).T
    out = np.stack([ndimage.map_coordinates(np.gradient(blur, axis=a), c, order=1) for a in range(3)], 1)
    f *= np.where((f * out).sum(1) > 0, -1, 1)[:, None]
    del blur, c, out
    for k in range(3):
        for a in range(3):
            n[:, a] += np.bincount(I[:, k], f[:, a], len(P)).astype("f4")
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-20)
    del f, I

    ids = np.flatnonzero(mine)
    ids = ids[np.random.default_rng(1).permutation(len(ids))[:1_300_000]]
    tree = cKDTree(P[ids])
    nk = n[ids]
    far = 8 * big
    sd = np.where(solid, -far, far).astype("f4")
    band = ndimage.binary_dilation(wall | (solid ^ ndimage.binary_erosion(solid)), iterations=4)
    q = np.argwhere(band)
    sd[band] = signed(tree, nk, (lo + (q + .5) * big).astype("f4"), np.where(inner[band], -1, 1), far, big)
    mid, broad, form = (ndimage.gaussian_filter(sd, s / big) for s in (MID, BROAD, FORM))
    broad += RELIEF * (broad - form)
    mid += RELIEF * .5 * (mid - form)
    del form, sd

    out = np.repeat(np.repeat(np.repeat(np.where(solid, -far, far).astype("f4"), SUB, 0), SUB, 1), SUB, 2)
    near = np.argwhere(ndimage.binary_dilation(band, iterations=1))
    o = np.stack(np.meshgrid(*[np.arange(SUB)] * 3, indexing="ij"), -1).reshape(-1, 3)
    for block in np.array_split(near, 40):
        q = (block[:, None] * SUB + o).reshape(-1, 3)
        c = ((q + .5) / SUB - .5).T
        k = care((lo + (q + .5) * cell).astype("f4"))
        out[tuple(q.T)] = ndimage.map_coordinates(mid, c, order=1, mode="nearest") * k + ndimage.map_coordinates(broad, c, order=1, mode="nearest") * (1 - k)
    del mid, broad
    for a, b, r in np.array(EXTRA, dtype=object):
        a, b = np.array(a), np.array(b)
        i0, i1 = (((np.minimum(a, b) - .024 - lo) / cell).astype(int), ((np.maximum(a, b) + .024 - lo) / cell).astype(int))
        X = np.stack(np.meshgrid(*[lo[k] + (np.arange(i0[k], i1[k]) + .5) * cell for k in range(3)], indexing="ij"), -1)
        t = np.clip((X - a) @ (b - a) / ((b - a) @ (b - a)), 0, 1)
        box = tuple(slice(i0[k], i1[k]) for k in range(3))
        out[box] = np.maximum(out[box], r - np.linalg.norm(X - a - t[..., None] * (b - a), axis=-1))
    out = ndimage.gaussian_filter(out, .7, truncate=2.5)
    V, F, _, _ = measure.marching_cubes(out, 0.0)
    del out
    V = (lo + (V + .5) * cell).astype("f4")
    g = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]])
    if np.einsum("ij,ij->", g.astype("f8"), V[F].mean(1)) < 0:
        F = F[:, ::-1]
    e = np.concatenate([F[:, :2], F[:, 1:]])
    _, l = connected_components(coo_matrix((np.ones(len(e), "u1"), e.T), shape=(len(V),) * 2), directed=False)
    size = np.bincount(l)
    print("pieces", np.sort(size)[::-1][:8])
    F = F[l[F[:, 0]] == size.argmax()]
    u, inv = np.unique(F, return_inverse=True)
    V, F = V[u], inv.reshape(-1, 3)
    sculpt_file.save("body", V, F, C[ids][tree.query(V, workers=6)[1]], TRIANGLES)
    print("clean", len(V), len(F), V.min(0), V.max(0))


main()
