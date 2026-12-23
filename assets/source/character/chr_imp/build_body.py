"""Step 2: the clean sculpt -> the game's mesh with skin weights (build/imp/body.npz) and the detailed
surface its textures are baked from (sculpt.npz, kept in the repository so that steps 2 to 4 run without the generator).

  python build_body.py [clean]      clean: remake sculpt.npz from build/imp/clean.npz first
"""
import sys
from pathlib import Path

import fast_simplification
import numpy as np
from scipy.sparse import coo_matrix, diags
from scipy.sparse.linalg import splu

import imp_rig as rig

HERE = Path(__file__).resolve().parent
OUT = HERE.parents[3] / "build" / "imp"
HIGH, LOW = 760000, 46000
FACE = 2.1             # how much bigger than life the head is while triangles are shared out
EYE, EYE_R = (0.0245, 0.4240, 0.0880), 0.0106


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def keep_detail():
    c = np.load(OUT / "clean.npz")
    p, f = fast_simplification.simplify(c["P"], c["I"], target_count=HIGH)
    lo, span = p.min(0), np.ptp(p, 0)
    np.savez_compressed(HERE / "sculpt.npz", P=np.round((p - lo) / span * 65535).astype("u2"), lo=lo, span=span, I=f.astype("i4"))
    print("sculpt.npz", len(p), len(f), (HERE / "sculpt.npz").stat().st_size // 1024, "KB")


    # the sculpt's colour points, for the bake: one every 1.6 mm
    _, one = np.unique(np.floor(c["CP"] / .0009).astype(int) @ np.array([1, 4000, 16000000]), return_index=True)
    c = {"CP": c["CP"][one], "CC": c["CC"][one]}
    lo, span = c["CP"].min(0), np.ptp(c["CP"], 0)
    np.savez_compressed(HERE / "sculpt_colour.npz", P=np.round((c["CP"] - lo) / span * 65535).astype("u2"), lo=lo, span=span,
                        C=np.round(np.clip(c["CC"], 0, 1) ** (1 / 2.2) * 255).astype("u1"))
    print("sculpt_colour.npz", len(c["CP"]), (HERE / "sculpt_colour.npz").stat().st_size // 1024, "KB")


def detail():
    s = np.load(HERE / "sculpt.npz")
    return (s["P"].astype("f4") / 65535 * s["span"] + s["lo"]).astype("f4"), s["I"].astype(int)


def swell(P, back=False):
    """The head blown up (or back down), so that the face gets its share of the triangles."""
    P = P.copy()
    y = P[:, 1]
    g = lambda h: 1 + (FACE - 1) * step(.30, .36, h)  # noqa: E731
    table = np.linspace(.25, .52, 2000)
    tall = .25 + np.concatenate([[0], np.cumsum((g(table[1:]) + g(table[:-1])) / 2 * np.diff(table))])
    if back:
        P[:, 1] = np.where(y > .25, np.interp(y, tall, table), y)
        P[:, [0, 2]] /= g(P[:, 1])[:, None]
    else:
        P[:, [0, 2]] *= g(y)[:, None]
        P[:, 1] = np.where(y > .25, np.interp(y, table, tall), y)
    return P


def eyeballs():
    """Two spheres (the sculpt's are pitted). Returns points, triangles."""
    n, m = 18, 12
    t, a = np.meshgrid(np.linspace(0, np.pi, m), np.linspace(0, 2 * np.pi, n, endpoint=False), indexing="ij")
    ball = np.stack([np.sin(t) * np.cos(a), np.sin(t) * np.sin(a), np.cos(t)], -1).reshape(-1, 3)   # its pole looks out
    i, j = np.meshgrid(np.arange(m - 1), np.arange(n), indexing="ij")
    k = lambda i, j: (i * n + j % n).ravel()  # noqa: E731
    f = np.concatenate([np.stack([k(i, j), k(i + 1, j), k(i + 1, j + 1)], 1), np.stack([k(i, j), k(i + 1, j + 1), k(i, j + 1)], 1)])
    f = f[(np.linalg.norm(ball[f[:, 0]] - ball[f[:, 1]], axis=1) > 1e-6) & (np.linalg.norm(ball[f[:, 1]] - ball[f[:, 2]], axis=1) > 1e-6) & (np.linalg.norm(ball[f[:, 0]] - ball[f[:, 2]], axis=1) > 1e-6)]
    P = np.concatenate([ball * EYE_R + np.array(EYE) * [s, 1, 1] for s in (1, -1)])
    return P, np.concatenate([f, f + len(ball)])


def segment(P, a, b):
    ab = b - a
    t = np.clip(((P - a) @ ab) / (ab @ ab), 0, 1)
    return np.linalg.norm(P - a - t[:, None] * ab, axis=1)


def allowed(P):
    """(V, J): which bones may claim a point at all; the arms hang close to the hips, the jaw to the chest."""
    x, y, z = P.T
    ax = np.abs(x)
    ok = np.zeros((len(P), len(rig.NAMES)), bool)
    arm = ax > np.interp(y, [-.2, .02, .12, .215, .262, .285, .33], [.185, .172, .148, .118, .098, .080, .070])
    arm &= y < .345
    # the skull ends behind the ears and over the nape; everything that hangs from it in front is head or jaw
    throat = .362 + .75 * (.010 - np.minimum(z, .055))
    head = (y > np.minimum(throat, .405)) & (ax < .11) | (z > .062) & (y > .20) & (ax < .05) & (y > .262 - 2.0 * (z - .062))
    for i, n in enumerate(rig.NAMES):
        base = n[:-2] if n[-2:] in ("_l", "_r") else n
        side = 1 if n.endswith("_l") else x * 0 + 1 if n[-2:] != "_r" else -1
        on = np.ones(len(P), bool) if n[-2:] not in ("_l", "_r") else x * side > 0
        if base in ("Head", "jaw"):
            ok[:, i] = head
        elif base in ("pelvis", "spine_01", "spine_02", "spine_03", "neck_01"):
            ok[:, i] = ~arm & ~head
        elif base == "clavicle":
            ok[:, i] = ~head & on & (y > .24) & ((ax > .035) & ~arm)
        elif base in ("upperarm", "lowerarm", "hand", "thumb_01", "thumb_02") or base.split("_")[0] in rig.FINGERS:
            ok[:, i] = arm & on
        elif base in ("thigh", "calf", "foot", "ball"):
            ok[:, i] = ~arm & on & (y < .075 + .15 * (ax - .05))
    return ok, head


def jaw_side(P):
    """True below the bite: the lower jaw, its teeth, the tongue, and the sludge that hangs from them."""
    y, z = P[:, 1], P[:, 2]
    hinge = np.array([.390, .034])
    # a line from the hinge through the middle of the gape
    a = np.arctan2(y - hinge[0], z - hinge[1])
    return (a < np.radians(-26)) & (z > .012)


def weights(P, I):
    """Bone heat: every point takes the heat of its nearest bone, and passes some on along the skin."""
    ok, head = allowed(P)
    D = np.full(ok.shape, 9.0)
    for i, a, b in rig.bones():
        D[:, i] = segment(P, a, b)
    # knuckle bones are thin, the pelvis is thick
    girth = {"pelvis": .75, "spine_02": .85, "spine_03": .75, "clavicle": 1.15, "thigh": .9}
    for i, n in enumerate(rig.NAMES):
        D[:, i] *= girth.get(n[:-2] if n[-2:] in ("_l", "_r") else n, 1)
    D[~ok] = 9.0
    jaw, skull = rig.INDEX["jaw"], rig.INDEX["Head"]
    low = head & jaw_side(P)
    D[low, skull] = 9
    D[low, jaw] = np.minimum(D[low, jaw], .02)
    D[head & ~low, jaw] = 9
    near = D.argmin(1)
    d = D[np.arange(len(P)), near]
    e = np.concatenate([I[:, [1, 2, 0]], I[:, [2, 0, 1]]])
    # cotangent weights
    c = []
    for k in range(3):
        o, a, b = P[I[:, k]], P[I[:, (k + 1) % 3]], P[I[:, (k + 2) % 3]]
        u, v = a - o, b - o
        c.append((u * v).sum(1) / np.maximum(np.linalg.norm(np.cross(u, v), axis=1), 1e-12))
    c = np.clip(np.stack(c, 1), .02, 20) * .5
    r, q, w = I[:, [1, 2, 0]].ravel(), I[:, [2, 0, 1]].ravel(), c.ravel()
    n = len(P)
    A = coo_matrix((np.r_[w, w], (np.r_[r, q], np.r_[q, r])), shape=(n, n)).tocsc()
    area = np.zeros(n)
    t = np.linalg.norm(np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]]), axis=1) / 6
    for k in range(3):
        area += np.bincount(I[:, k], t, n)
    H = area / np.maximum(d, .008) ** 2 * 1.1
    lu = splu((diags(np.asarray(A.sum(1)).ravel() + H) - A).tocsc())
    W = np.zeros(ok.shape, "f4")
    for j in np.unique(near):
        W[:, j] = lu.solve(H * (near == j))
    W[W < .015] = 0
    hang = step(.324, .300, P[:, 1]) * low * (P[:, 2] > .070)
    W *= (1 - hang)[:, None]
    W[:, rig.INDEX["drool"]] = hang
    order = np.argsort(-W, 1)[:, :4]
    w4 = np.take_along_axis(W, order, 1)
    w4 /= w4.sum(1, keepdims=True)
    return order.astype("u1"), w4.astype("f4"), low


def main():
    if "clean" in sys.argv:
        keep_detail()
    P, I = detail()
    p, f = fast_simplification.simplify(swell(P).astype("f4"), I.astype("i4"), target_count=LOW, agg=4)
    p, f = swell(p.astype(float), True), f.astype(int)
    f = f[(f[:, 0] != f[:, 1]) & (f[:, 1] != f[:, 2]) & (f[:, 0] != f[:, 2])]
    J, W, low = weights(p, f)
    e, ef = eyeballs()
    n = len(p)
    p, f = np.concatenate([p, e]), np.concatenate([f, ef + n])
    J = np.concatenate([J, np.tile(np.array([rig.INDEX["Head"], 0, 0, 0], "u1"), (len(e), 1))])
    W = np.concatenate([W, np.tile(np.array([1, 0, 0, 0], "f4"), (len(e), 1))])
    np.savez(OUT / "body.npz", P=p, I=f, J=J, W=W, eye=np.arange(len(p)) >= n)
    print("body", len(p), len(f), "joints used", len(np.unique(J[W > 0])))


if __name__ == "__main__":
    main()
