"""Step 1: the raw generated sculpt -> one clean, closed skin (build/imp/clean.npz).

  python clean_sculpt.py raw.glb

The generator's surface is one thin wall with pinholes, and flat facets 3 cm wide on the broad forms.
A flood fill finds the space around it; the distance to the wall, signed by that, is smoothed where the
body is broad (with the muscles and ribs then drawn out again) and left alone on face, teeth and claws;
then it is meshed again. Sculpt units (he is one unit tall, faces +Z, his left is +X) until build_body.py.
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

HERE = Path(__file__).resolve().parent
OUT = HERE.parents[3] / "build" / "imp"
SUB = 2          # fine cells to a coarse one
CELL = 0.0009    # 1.6 mm
SEAL = 0.0056    # pinholes narrower than twice this are closed
MID, BROAD, FORM = 0.0024, 0.0040, 0.011   # smoothing: skull and feet; trunk and limbs; what the muscles stand out from
RELIEF = 0.75    # ... and how much more they stand out


def read(path):
    raw = Path(path).read_bytes()
    n = struct.unpack_from("<I", raw, 12)[0]
    doc, blob = json.loads(raw[20:20 + n]), raw[28 + n:]

    def get(i):
        a = doc["accessors"][i]
        v = doc["bufferViews"][a["bufferView"]]
        w = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[a["type"]]
        t = np.dtype({5126: "<f4", 5125: "<u4", 5123: "<u2", 5121: "u1"}[a["componentType"]])
        r = np.frombuffer(blob, t, a["count"] * w, v.get("byteOffset", 0) + a.get("byteOffset", 0)).reshape(-1, w)
        return r / np.iinfo(t).max if a.get("normalized") else r

    p = doc["meshes"][0]["primitives"][0]
    at = p["attributes"]
    return get(at["POSITION"]).astype("f4"), get(p["indices"]).astype("i8").reshape(-1, 3), get(at["COLOR_0"])[:, :3].astype("f4")


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def care(P):
    """(fine, mid): how far each point keeps the sculpt as it is, and how far it is only lightly smoothed."""
    x, y, z = P.T
    ax = np.abs(x)
    head = step(.322, .345, y - .45 * np.clip(.045 - z, 0, .1)) * step(.115, .095, ax)
    face = head * step(.028, .062, z)
    horn = step(.042, .052, ax) * step(.425, .44, y)
    ear = step(.046, .052, ax) * step(.345, .36, y) * step(-.01, .0, z)
    hand = step(.205, .235, ax) * step(.04, -.01, y)
    foot = step(-.405, -.435, y)
    fine = np.maximum.reduce([face, horn, ear, hand * .8, step(-.455, -.47, y) * step(.02, .05, z)])
    return fine.astype("f4"), np.maximum.reduce([head, hand, foot]).astype("f4")


def signed(tree, n, X, flood, far):
    """Distance from the skin at X, from the planes of the points around it; where that is in doubt, the
    flood fill says which side it is on."""
    d, i = tree.query(X, k=10, workers=-1, distance_upper_bound=far)
    none = ~np.isfinite(d)
    i[none] = 0
    h = np.maximum(d[:, 3:4], .6 * CELL)
    w = np.where(none, 0, np.exp(-np.square(np.where(none, 0, d) / h)))
    s = (((X[:, None] - tree.data[i]) * n[i]).sum(2) * w).sum(1) / np.maximum(w.sum(1), 1e-9)
    d = np.where(none[:, 0], far, d[:, 0])
    s = np.sign(s) * np.clip(np.abs(s), .5 * d, d)
    return np.where(d > 1.5 * CELL * SUB, flood * d, s).astype("f4")


def main():
    P, I, C = read(sys.argv[1])
    big = CELL * SUB
    lo = P.min(0) - 8 * big
    dim = np.ceil((P.max(0) + 8 * big - lo) / big).astype(int)
    wall = np.zeros(dim, bool)
    wall[tuple(((P - lo) / big).astype(int).T)] = True
    seal = SEAL / big
    lab, _ = ndimage.label(ndimage.distance_transform_edt(~wall) > seal)
    outside = lab == lab[0, 0, 0]
    # ... then it creeps back up to the skin, the last cell last, so that it does not go through a pinhole
    outside = ndimage.binary_dilation(outside, iterations=int(np.ceil(seal)) + 2, mask=~ndimage.binary_dilation(wall))
    outside = ndimage.binary_dilation(outside, iterations=2, mask=~wall)
    lab, _ = ndimage.label(~outside)
    size = np.bincount(lab.ravel())
    size[0] = 0
    solid = ndimage.binary_fill_holes(lab == size.argmax())
    inner = solid & ~wall
    del lab, outside
    print("coarse", dim, "solid", round(float(solid.mean()), 3))

    # normals, every face turned to the outside (patches of the raw surface are wound the wrong way)
    n = np.zeros_like(P)
    f = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]])
    blur = ndimage.gaussian_filter(solid.astype("f4"), 1.1)
    c = ((P[I].mean(1) - lo) / big - .5).T
    out = np.stack([ndimage.map_coordinates(np.gradient(blur, axis=a), c, order=1) for a in range(3)], 1)
    f *= np.where((f * out).sum(1) > 0, -1, 1)[:, None]
    del blur, c, out
    for k in range(3):
        for a in range(3):
            n[:, a] += np.bincount(I[:, k], f[:, a], len(P)).astype("f4")
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-20)

    # smooth forms: signed distances on the coarse grid
    tree = cKDTree(P)
    far = 8 * big
    sd = np.where(inner, -far, far).astype("f4")
    band = ndimage.binary_dilation(wall, iterations=6)
    at = np.argwhere(band)
    sd[band] = signed(tree, n, (lo + (at + .5) * big).astype("f4"), np.where(inner[band], -1, 1), far)
    mid, broad, form = (ndimage.gaussian_filter(sd, s / big) for s in (MID, BROAD, FORM))
    broad += RELIEF * (broad - form)
    del form

    # the skin itself: fine cells near the wall
    out = np.repeat(np.repeat(np.repeat(np.where(inner, -far, far).astype("f4"), SUB, 0), SUB, 1), SUB, 2)
    near = np.argwhere(ndimage.binary_dilation(wall, iterations=3))
    o = np.stack(np.meshgrid(*[np.arange(SUB)] * 3, indexing="ij"), -1).reshape(-1, 3)
    for part in np.array_split(near, 12):
        q = (part[:, None] * SUB + o).reshape(-1, 3)
        X = (lo + (q + .5) * CELL).astype("f4")
        s = signed(tree, n, X, np.where(inner[tuple((q // SUB).T)], -1, 1), far)
        c = (q + .5) / SUB - .5
        fine, soft = care(X)
        m = ndimage.map_coordinates(mid, c.T, order=1, mode="nearest")
        b = ndimage.map_coordinates(broad, c.T, order=1, mode="nearest")
        b = b * (1 - soft) + m * soft
        out[tuple(q.T)] = s * fine + b * (1 - fine)
    del sd, mid, broad
    out = ndimage.gaussian_filter(out, .7, truncate=2.5)
    V, F, _, _ = measure.marching_cubes(out, 0.0)
    del out
    V = (lo + (V + .5) * CELL).astype("f4")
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
    np.savez(OUT / "clean.npz", P=V, I=F.astype("i4"), CP=P, CC=C)
    print("clean", len(V), len(F), V.min(0), V.max(0))


main()
