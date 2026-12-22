"""Step 1: the raw generated sculpt -> one clean outer surface with colours (sculpt.npz),
plus all of its colour points for the bake (sculpt_colour.npz).

  python clean_sculpt.py raw_solid.npz raw_colour.npz      (P, C, I arrays in sculpt units)

The raw sculpt is a double wall full of pinholes. A flood fill from outside finds the space around
him (the inside of the skirt counts, the inside of his chest does not); only walls facing it stay.
"""
import sys
from pathlib import Path

import fast_simplification
import numpy as np
from scipy import ndimage
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from scipy.spatial import cKDTree

HERE = Path(__file__).parent
CELL = 0.0022
SEAL = 4.3  # cells: cracks narrower than twice this are closed


def main():
    a, b = np.load(sys.argv[1]), np.load(sys.argv[2])
    P, I = a["P"].astype(float), a["I"]
    CP, CC, CI = b["P"].astype(float), b["C"], b["I"]
    lo = np.minimum(P.min(0), CP.min(0)) - 6 * CELL
    dim = np.ceil((np.maximum(P.max(0), CP.max(0)) + 6 * CELL - lo) / CELL).astype(int)
    wall = np.zeros(dim, bool)
    T = CP[CI]
    for w in ((1, 0, 0), (0, 1, 0), (0, 0, 1), (1 / 3, 1 / 3, 1 / 3), (.5, .5, 0), (0, .5, .5), (.5, 0, .5)):
        q = ((np.einsum("tvc,v->tc", T, np.array(w)) - lo) / CELL).astype(int)
        wall[tuple(q.T)] = True
    # Seal: flood with fattened walls, then let the outside creep back up to the real ones.
    # Under the skirt the seal is thin, or the cloth would fuse with the thighs.
    seal = np.full(dim, SEAL, "f4")
    gx, gy = lo[0] + np.arange(dim[0]) * CELL, lo[1] + np.arange(dim[1]) * CELL
    seal[np.ix_(np.abs(gx) < 0.215, gy < 0.035)] = 1.5
    fat = ndimage.distance_transform_edt(~wall) <= seal
    lab, _ = ndimage.label(~fat)
    outside = ndimage.binary_dilation(lab == lab[0, 0, 0], iterations=int(np.ceil(SEAL)), mask=~wall)
    inside = ~outside & ~wall
    lab, k = ndimage.label(inside)
    size = np.bincount(lab.ravel())
    size[0] = 0
    inside = np.isin(lab, np.flatnonzero(size > 200))
    print("grid", dim, "inside", inside.mean().round(3), "biggest", np.sort(size)[::-1][:6])
    outside = ~inside & ~wall
    t = P[I]
    n = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
    c = t.mean(1)
    hit = np.zeros(len(I), int)
    for k in (2.5, 3.5, 4.5):
        q = np.clip(((c + n * CELL * k - lo) / CELL).astype(int), 0, dim - 1)
        hit += outside[tuple(q.T)]
    keep = hit >= 2
    print("faces", len(I), "kept", keep.sum())
    I = I[keep]
    u, inv = np.unique(I, return_inverse=True)
    P, I = P[u], inv.reshape(-1, 3)
    e = np.concatenate([I[:, :2], I[:, 1:]])
    k, l = connected_components(coo_matrix((np.ones(len(e)), e.T), shape=(len(P),) * 2), directed=False)
    size = np.bincount(l)
    I = I[size[l[I[:, 0]]] > 250]
    u, inv = np.unique(I, return_inverse=True)
    P, I = P[u], inv.reshape(-1, 3)
    p, f = fast_simplification.simplify(P.astype("f4"), I.astype("i4"), target_count=320000)
    d, q = cKDTree(CP).query(p, k=6)
    w = 1 / np.maximum(d, 1e-5)
    C = (CC[q] * w[..., None]).sum(1) / w.sum(1, keepdims=True)
    print("out", len(p), len(f))
    np.savez_compressed(HERE / "sculpt.npz", P=p.astype("f4"), C=np.round(C * 65535).astype("u2"), I=f.astype("i4"),
                        inside=np.packbits(inside), dim=dim, lo=lo, cell=CELL)

    # every colour point, for the texture bake
    span = np.ptp(CP, 0)
    np.savez_compressed(HERE / "sculpt_colour.npz", P=np.round((CP - CP.min(0)) / span * 65535).astype("u2"),
                        C=np.round(np.clip(CC, 0, 1) ** (1 / 2.2) * 255).astype("u1"), lo=CP.min(0).astype("f4"), span=span.astype("f4"))


main()
