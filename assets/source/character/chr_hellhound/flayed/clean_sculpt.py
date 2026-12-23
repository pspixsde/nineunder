"""Step 1: a raw generated sculpt -> one clean, closed skin (build/hound/clean_<part>.npz).

  python clean_sculpt.py body raw.glb
  python clean_sculpt.py head raw.glb

The generator's surface is one thin wall with pinholes and flat facets. A flood fill finds the space
around it; the distance to the wall, signed by that, is smoothed where the body is broad (with the
muscles and ribs then drawn out again) and left alone on ribs' edges, spine, teeth and claws; then it is
meshed again. Same method as the Imp's; the two share no code, so either can change.
The head was only sculpted from its left, open at the back: it is turned straight, that side is mirrored,
and its back is closed with two flat cuts (the neck covers them).
Sculpt units (one unit nose to tail), nose toward -X, up +Y, its left +Z, until build_body.py.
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
OUT = HERE.parents[4] / "build" / "hound"
SUB = 2
CELL = 0.0011
# smoothing (sculpt units): everything, broad forms, what the muscles stand out from; and how much more
# they stand out
PROFILE = {"body": (0.0019, 0.0034, 0.011, 0.55, 0.0050), "head": (0.0018, 0.0050, 0.020, 0.50, 0.0200)}
HEAD_PLANE = (0.5163855, 0.06273368, -0.00372453)   # the raw head's middle: turned, tipped, off centre


def straight(P):
    """The raw head turned so that its middle is z = 0."""
    a, b, o = HEAD_PLANE
    n = np.array([np.sin(a) * np.cos(b), np.sin(b), np.cos(a) * np.cos(b)])
    f = np.cross([0, 1.0, 0], n)
    f /= np.linalg.norm(f)
    Q = P @ np.stack([f, np.cross(n, f), n]).T.astype("f4")
    Q[:, 2] -= o
    return Q


def back(X):
    """The two cuts that close the back of the head: > 0 behind them."""
    x, y, z = X.T
    c = np.minimum(.045 + .12 * (y + .47) + 1.5 * np.abs(z), .36)
    return np.maximum((x - c) * .55, y - .462)


def crown(X):
    """The back of the braincase, which the painting did not show."""
    q = (X - np.array([.205, .285, 0], "f4")) / np.array([.205, .222, .180], "f4")
    r = np.sqrt((q * q).sum(1))
    return (r - 1) * .19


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


def care(part, P):
    """0..1: how far each point keeps the sculpt nearly as it is."""
    x, y, z = P.T
    if part == "head":
        jaw = y - (-.52 + 1.5 * (x + .135))               # height over the lower jaw's rim
        up = step(.03, .0, y) * step(-.21, -.19, y) * step(.06, .0, x)
        low = step(.0, .03, jaw) * step(.20, .16, jaw) * step(-.24, -.2, x) * step(.10, .06, x) * step(-.12, -.16, y)
        return np.maximum(np.maximum(up, low), .30).astype("f4")
    paw = step(-.29, -.32, y)
    return np.maximum(paw, .15).astype("f4")


def signed(tree, n, X, flood, far):
    d, i = tree.query(X, k=10, workers=8, distance_upper_bound=far)
    none = ~np.isfinite(d)
    i[none] = 0
    h = np.maximum(d[:, 3:4], .6 * CELL)
    w = np.where(none, 0, np.exp(-np.square(np.where(none, 0, d) / h)))
    s = (((X[:, None] - tree.data[i]) * n[i]).sum(2) * w).sum(1) / np.maximum(w.sum(1), 1e-9)
    d = np.where(none[:, 0], far, d[:, 0])
    s = np.sign(s) * np.clip(np.abs(s), .5 * d, d)
    return np.where(d > 1.5 * CELL * SUB, flood * d, s).astype("f4")


def main():
    part = sys.argv[1]
    MID, BROAD, FORM, RELIEF, SEAL = PROFILE[part]
    P, I, C = read(sys.argv[2])
    if part == "head":
        P = straight(P)
        k = P[:, 2] > 0
        I = (np.cumsum(k) - 1)[I[k[I].all(1)]]
        P, C = P[k], C[k]
        I = np.concatenate([I, I[:, ::-1] + len(P)])
        P = np.concatenate([P, P * np.array([1, 1, -1], "f4")])
        C = np.concatenate([C, C])
    big = CELL * SUB
    lo = P.min(0) - 8 * big
    dim = np.ceil((P.max(0) + 8 * big - lo) / big).astype(int)
    wall = np.zeros(dim, bool)
    wall[tuple(((P - lo) / big).astype(int).T)] = True
    seal = SEAL / big
    behind = None
    free = ndimage.distance_transform_edt(~wall) > seal
    if part == "head":
        g = [lo[a] + (np.arange(dim[a]) + .5) * big for a in range(3)]
        dome = np.stack([crown(np.stack(np.broadcast_arrays(x, g[1][:, None], g[2][None]), -1).reshape(-1, 3)).reshape(dim[1:])
                         for x in g[0]]).astype("f4")
        behind = np.stack([back(np.stack(np.broadcast_arrays(x, g[1][:, None], g[2][None]), -1).reshape(-1, 3)).reshape(dim[1:])
                           for x in g[0]]).astype("f4")
        free &= behind < -1.6 * big
    lab, _ = ndimage.label(free)
    del free
    outside = lab == lab[0, 0, 0]
    inside = (lab > 0) & ~outside
    if behind is not None:
        outside |= behind >= 0
    # both grow back up to the wall at the same pace, and meet in its holes; pockets neither reaches are solid
    air = ~wall
    for _ in range(int(np.ceil(seal)) * 2 + 2):
        outside |= ndimage.binary_dilation(outside, mask=air & ~inside)
        inside |= ndimage.binary_dilation(inside, mask=air & ~outside)
    del inside, air
    lab, _ = ndimage.label(~outside)
    size = np.bincount(lab.ravel())
    size[0] = 0
    solid = ndimage.binary_fill_holes(lab == size.argmax())
    inner = solid & ~wall
    del lab, outside
    print("coarse", dim, "solid", round(float(solid.mean()), 3), flush=True)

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
    del f, I

    keep = np.random.default_rng(1).permutation(len(P))[:1_600_000]
    tree = cKDTree(P[keep])
    nk = n[keep]
    far = 8 * big
    sd = np.where(inner, -far, far).astype("f4")
    band = ndimage.binary_dilation(wall, iterations=5)
    at = np.argwhere(band)
    sd[band] = signed(tree, nk, (lo + (at + .5) * big).astype("f4"), np.where(inner[band], -1, 1), far)
    if behind is not None:
        sd = np.maximum(sd, np.clip(behind, -far, far))
        k = np.clip(.5 + .5 * (sd - dome) / .012, 0, 1)
        sd = np.clip(sd * (1 - k) + dome * k - .012 * k * (1 - k), -far, far)
        inner |= dome < 0
        wall |= np.abs(dome) < 1.5 * big
        del dome, k
    mid, broad, form = (ndimage.gaussian_filter(sd, s / big) for s in (MID, BROAD, FORM))
    broad += RELIEF * (broad - form)
    mid += RELIEF * .6 * (mid - form)
    del form, sd

    out = np.repeat(np.repeat(np.repeat(np.where(inner, -far, far).astype("f4"), SUB, 0), SUB, 1), SUB, 2)
    near = np.argwhere(ndimage.binary_dilation(wall, iterations=3))
    o = np.stack(np.meshgrid(*[np.arange(SUB)] * 3, indexing="ij"), -1).reshape(-1, 3)
    for block in np.array_split(near, 12):
        q = (block[:, None] * SUB + o).reshape(-1, 3)
        X = (lo + (q + .5) * CELL).astype("f4")
        c = ((q + .5) / SUB - .5).T
        k = care(part, X)
        m = ndimage.map_coordinates(mid, c, order=1, mode="nearest")
        b = ndimage.map_coordinates(broad, c, order=1, mode="nearest")
        out[tuple(q.T)] = m * k + b * (1 - k)
    del mid, broad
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
    big_ones = size > (.2 * size.max() if part == "body" else 400)
    F = F[big_ones[l[F[:, 0]]]]
    u, inv = np.unique(F, return_inverse=True)
    V, F = V[u], inv.reshape(-1, 3)
    np.savez(OUT / f"clean_{part}.npz", P=V, I=F.astype("i4"), C=C[keep][tree.query(V, workers=8)[1]])
    print("clean", part, len(V), len(F), V.min(0), V.max(0))


main()
