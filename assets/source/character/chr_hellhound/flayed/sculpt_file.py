"""sculpt_<part>.npz: a cleaned sculpt, thinned out and packed small (positions to 1/65535 of its box)."""
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent


def save(part, P, I, C, triangles):
    import fast_simplification
    from scipy.spatial import cKDTree

    p, f = fast_simplification.simplify(P.astype("f4"), I.astype("i4"), 1 - triangles / len(I), agg=3)      # gently: even triangles, even skin
    c = np.asarray(C)[cKDTree(P).query(p, workers=8)[1]]
    lo, size = p.min(0), np.ptp(p, 0)
    q = np.round((p - lo) / size * 65535).astype("i8")
    key = ((q >> 7) * (1 << 18, 1 << 9, 1)).sum(1)
    order = np.argsort(key, kind="stable")                       # neighbours in space are neighbours in the file
    back = np.empty(len(order), "i8")
    back[order] = np.arange(len(order))
    f = back[f]
    f = np.take_along_axis(f, (f.argmin(1)[:, None] + np.arange(3)) % 3, 1)
    f = f[np.argsort(f[:, 0], kind="stable")]
    np.savez_compressed(HERE / f"sculpt_{part}.npz", lo=lo, size=size, P=np.diff(q[order], axis=0, prepend=0).astype("i4"),
                        first=np.diff(f[:, 0], prepend=0).astype("i4"), rest=(f[:, 1:] - f[:, :1]).astype("i4"),
                        C=np.round(np.clip(c[order], 0, 1) * 255).astype("u1"))


def load(part):
    """Points, triangles, colours."""
    z = np.load(HERE / f"sculpt_{part}.npz")
    first = np.cumsum(z["first"].astype("i8"))[:, None]
    return np.cumsum(z["P"].astype("i8"), 0) / 65535 * z["size"] + z["lo"], np.c_[first, first + z["rest"]], z["C"].astype("f4") / 255
