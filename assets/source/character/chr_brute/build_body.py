"""Step 2: the clean sculpts -> the game's mesh with skin weights (build/brute/body.npz, sculpt units). Every
triangle has a kind, which bake.py paints it by. gear.py dresses him; the coffin is coffin.py.

  python build_body.py
"""
import fast_simplification
import numpy as np
from scipy.sparse import coo_matrix, diags
from scipy.sparse.linalg import splu

import coffin
import gear
import hood
import rig
import sculpt_file

LOW, HEAD = 34000, 13000
KINDS = ["skin", "hood", "cloth", "leather", "iron", "rope", "bone", "wood", "dark", "feather", "wire", "eye", "flesh", "tooth", "horn"]


def segment(P, a, b):
    ab = b - a
    t = np.clip(((P - a) @ ab) / (ab @ ab), 0, 1)
    return np.linalg.norm(P - a - t[:, None] * ab, axis=1)


ARM = ([-.2, .10, .20, .26, .30, .34], [.160, .152, .147, .138, .130, .120])
GIRTH = {"pelvis": .115, "spine_01": .115, "spine_02": .115, "spine_03": .115, "neck_01": .07, "Head": .06, "jaw": .04, "clavicle": .062, "upperarm": .062, "lowerarm": .050,
         "hand": .040, "thigh": .078, "calf": .046, "foot": .040, "ball": .035, "upperarm_t": .034, "lowerarm_t": .032, "hand_t": .026}


def base(n):
    return n[:-2] if n[-2:] in ("_l", "_r", "_t") else n


def allowed(P):
    x, y, z = P.T
    ax = np.abs(x)
    arm = ax > np.interp(y, *ARM)
    ok = np.zeros((len(P), len(rig.NAMES)), bool)
    for i, _, _ in rig.bones():
        n = rig.NAMES[i]
        b, side = base(n), {"_l": 1, "_r": -1}.get(n[-2:])
        on = np.ones(len(P), bool) if side is None else x * side > 0
        if n.endswith("_t"):
            ok[:, i] = (x > .108) & (y < .185) & (z > -.035)
        elif b in ("pelvis", "spine_01", "spine_02", "spine_03", "neck_01", "Head", "jaw"):
            ok[:, i] = ~arm
        elif b == "clavicle":
            ok[:, i] = on & (y > .20)
        elif b in ("thigh", "calf", "foot", "ball"):
            ok[:, i] = ~arm & on & (y < .02 + .35 * (ax - .06))
        else:
            ok[:, i] = arm & on
    return ok


def weights(P, I):
    """Bone heat: every point takes the heat of its nearest bone, and passes some on along the skin."""
    ok = allowed(P)
    D, girth = np.full(ok.shape, 9.0), np.ones(len(rig.NAMES))
    for i, a, b in rig.bones():
        n = rig.NAMES[i]
        girth[i] = GIRTH.get(n, GIRTH.get(base(n), .013 if not n.endswith("_t") else .010))
        D[:, i] = segment(P, a, b)
    D[~ok] = 9.0
    near = (D / girth).argmin(1)
    d = D[np.arange(len(P)), near]
    c = []
    for k in range(3):                                       # cotangent weights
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
    H = area / np.maximum(d, .008) ** 2 * 1.0
    lu = splu((diags(np.asarray(A.sum(1)).ravel() + H) - A).tocsc())
    W = np.zeros(ok.shape, "f4")
    for j in np.unique(near):
        W[:, j] = lu.solve(H * (near == j))
    W[W < .015] = 0
    return W


def top4(W):
    order = np.argsort(-W, 1)[:, :4]
    w = np.take_along_axis(W, order, 1)
    return order.astype("u1"), (w / w.sum(1, keepdims=True)).astype("f4")


def cut(P, F, W, keep):
    """The part of a mesh where keep(P) > 0, cut clean across its triangles."""
    s = keep(P)
    V, Wn, new, out = [P], [W], {}, []
    count = len(P)

    def between(a, b):
        nonlocal count
        k = (min(a, b), max(a, b))
        if k not in new:
            t = s[a] / (s[a] - s[b])
            V.append((P[a] + (P[b] - P[a]) * t)[None])
            Wn.append((W[a] + (W[b] - W[a]) * t)[None])
            new[k] = count
            count += 1
        return new[k]

    inside = s[F] > 0
    out.append(F[inside.all(1)])
    for f, i in zip(F[inside.any(1) & ~inside.all(1)], inside[inside.any(1) & ~inside.all(1)]):
        k = int(np.argmax(i) if i.sum() == 1 else np.argmin(i))
        a, b, c = f[k], f[(k + 1) % 3], f[(k + 2) % 3]
        ab, ac = between(a, b), between(a, c)
        out.append(np.array([[a, ab, ac]] if i.sum() == 1 else [[ab, b, c], [ab, c, ac]]))
    V, W, F = np.concatenate(V), np.concatenate(Wn), np.concatenate(out)
    u, inv = np.unique(F, return_inverse=True)
    return V[u], inv.reshape(-1, 3), W[u]


def naked():
    """The dense sculpt, the game's mesh of it and its weights. Kept in build/ until the sculpt or this file changes."""
    import hashlib
    import pickle

    key = hashlib.md5(b"".join((sculpt_file.HERE / n).read_bytes() for n in ("sculpt_body.npz", "rig.py", "build_body.py"))).hexdigest()
    kept = rig.OUT / "naked.pickle"
    if kept.exists():
        k, own = pickle.loads(kept.read_bytes())
        if k == key:
            return own
    P, I, _ = sculpt_file.load("body")
    p, f = fast_simplification.simplify(P.astype("f4"), I.astype("i4"), target_count=LOW + 8000, agg=4)
    p, f = p.astype(float), f.astype(int)
    f = f[(f[:, 0] != f[:, 1]) & (f[:, 1] != f[:, 2]) & (f[:, 0] != f[:, 2])]
    own = gear.Body(P.astype(float), I, p, f, weights(p, f))
    rig.OUT.mkdir(parents=True, exist_ok=True)
    kept.write_bytes(pickle.dumps((key, own)))
    return own


def main():
    own = naked()
    p, f, W = own.p, own.f, own.W
    parts = []                                               # (points, triangles, weights, kind, along)
    skull = lambda q: np.maximum(-.010 - gear.headless(q), np.abs(q[:, 0]) - .12)  # noqa: E731
    b, bf, bw = cut(p, f, W, skull)
    bf = bf[~(gear.covered(own, b) > 0)[bf].all(1)]               # nobody will ever see it
    u, inv = np.unique(bf, return_inverse=True)
    b, bf, bw = b[u], inv.reshape(-1, 3), bw[u]
    parts.append((b, bf, bw, "skin", b[:, 1] * rig.SCALE))
    parts += hood.parts(HEAD)
    parts += gear.dress(own, cut)
    rigid = np.eye(len(rig.NAMES), dtype="f4")
    for v, t, along, kind in coffin.build():
        parts.append((v / rig.SCALE + rig.SCULPT[rig.INDEX["coffin"]], t, np.tile(rigid[rig.INDEX["coffin"]], (len(v), 1)), kind, along))

    V, F, J, Wn, K, A, G, n = [], [], [], [], [], [], [], 0
    count = {}
    for g, (v, t, w, kind, along) in enumerate(parts):
        j4, w4 = top4(np.asarray(w, "f4"))
        V.append(v)
        F.append(t + n)
        J.append(j4)
        Wn.append(w4)
        A.append(np.broadcast_to(along, len(v)))
        K.append(np.full(len(t), KINDS.index(kind), "u1"))
        G.append(np.full(len(t), g, "u2"))
        count[kind] = count.get(kind, 0) + len(t)
        n += len(v)
    V, F = np.concatenate(V), np.concatenate(F)
    rig.OUT.mkdir(parents=True, exist_ok=True)
    np.savez(rig.OUT / "body.npz", P=V, I=F, J=np.concatenate(J), W=np.concatenate(Wn), kind=np.concatenate(K), along=np.concatenate(A), part=np.concatenate(G),
             box=np.concatenate([np.full(len(q[1]), k >= len(parts) - len(coffin.build())) for k, q in enumerate(parts)]))
    print("body", len(V), "points", len(F), "triangles", count, "tall", round(float(np.ptp(V[np.unique(F[np.concatenate(K) <= 1])], 0)[1] * rig.SCALE), 2))


if __name__ == "__main__":
    main()
