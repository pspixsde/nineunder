"""Step 3: his flesh (anatomy.py) -> the game's mesh with skin weights (build/brute/body.npz, sculpt units). Every
triangle has a kind, which bake.py paints it by. gear.py dresses him; the coffin is coffin.py.

  python build_body.py
"""
import inspect

import fast_simplification
import numpy as np
from scipy.sparse import coo_matrix, diags
from scipy.sparse.linalg import splu
from scipy.spatial import cKDTree

import anatomy
import coffin
import gear
import hands
import hood
import rig
import shapes as S

LOW, HEAD = 43000, 14500                    # triangles of the skin (cloth will hide a third of it) and of the hood
SPREAD = .9                                 # how softly one joint hands the skin over to the next: less is softer
REACH = .050                                # and how far at most it reaches from there, however thick he is
KINDS = ["skin", "hood", "cloth", "leather", "iron", "rope", "bone", "wood", "dark", "feather", "wire", "eye", "flesh", "tooth", "horn", "nail", "thread", "linen"]


def segment(P, a, b):
    ab = b - a
    t = np.clip(((P - a) @ ab) / (ab @ ab), 0, 1)
    return np.linalg.norm(P - a - t[:, None] * ab, axis=1)


ARMPIT = ([.18, .22, .26, .30, .34], [.154, .148, .140, .130, .118])       # y, x: where an arm begins above it
GIRTH = {"pelvis": .115, "spine_01": .115, "spine_02": .115, "spine_03": .115, "neck_01": .07, "Head": .06, "jaw": .04, "clavicle": .062, "upperarm": .062, "lowerarm": .050, "shoulder": .064, "hip": .082, "shoulder_t": .036,
         "hand": .040, "thigh": .078, "calf": .046, "foot": .040, "ball": .035, "upperarm_t": .034, "lowerarm_t": .032, "hand_t": .026}


def base(n):
    return n[:-2] if n[-2:] in ("_l", "_r", "_t") else n


def allowed(P):
    """Which joints a point may listen to: what hangs beside him is not part of him."""
    x, y, z = P.T
    ax = np.abs(x)
    edge = np.where(y > .18, np.interp(y, *ARMPIT), np.where(x > 0, anatomy.beside(y, z, "l"), np.interp(y, [-.10, 0, .05, .10, .15, .18], [.215, .205, .185, .166, .161, .153])))
    arm = ax > edge
    graft = (x > .118) & (y < .172) & ~arm & (z > -.020) & (z < .085) & (y < .172 - 1.1 * np.maximum(.135 - x, 0)) & (x > np.interp(y, [-.05, 0, .05, .075, .076], [.163, .146, .137, .131, 0])) & (y > -.24) & ((y > -.03) | (x > .150 + .028 * gear.step(.062, .036, z)))
    # the hip's fold: high on the outside, low between the legs, lower still behind
    leg = y < -.052 + .42 * np.maximum(ax - .055, 0) - .28 * np.maximum(-.035 - z, 0)
    ok = np.zeros((len(P), len(rig.NAMES)), bool)
    for i, _, _ in rig.bones():
        n = rig.NAMES[i]
        b, side = base(n), {"_l": 1, "_r": -1}.get(n[-2:])
        on = np.ones(len(P), bool) if side is None else x * side > 0
        if n == "shoulder_t":
            ok[:, i] = graft | (x > .100) & ~arm & (y > .070) & (y < .175) & (z > -.02)
        elif n.endswith("_t"):
            ok[:, i] = graft
        elif b == "shoulder":
            ok[:, i] = on & (arm | (y > .19) & (ax > .10))
        elif b == "hip":
            ok[:, i] = ~arm & ~graft & on & (y < -.012 + .42 * np.maximum(ax - .055, 0))
        elif b in ("Head", "jaw"):
            ok[:, i] = False                                 # his head is hood.py's
        elif b in ("pelvis", "spine_01", "spine_02", "spine_03", "neck_01"):
            ok[:, i] = ~arm & ~graft & ~leg
        elif b == "clavicle":
            ok[:, i] = on & (y > .20) & (~arm | (y > .30))
        elif b in ("thigh", "calf", "foot", "ball"):
            ok[:, i] = ~arm & ~graft & on & leg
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
    ok |= ~ok.any(1, keepdims=True)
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
    H = area / np.clip(d, .008, REACH) ** 2 * SPREAD
    lu = splu((diags(np.asarray(A.sum(1)).ravel() + H) - A).tocsc())
    W = np.zeros(ok.shape, "f4")
    for j in np.unique(near):
        W[:, j] = lu.solve(H * (near == j))
    return np.maximum(W - .012, 0)


def top4(W):
    """The four joints a point listens to, less what the fifth would have had: one leaves as quietly as another comes."""
    order = np.argsort(-W, 1)[:, :5]
    w = np.take_along_axis(W, order, 1)
    order, w = order[:, :4], w[:, :4] - w[:, 4:]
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


def zoom(P):
    """Hands and toes drawn large, so that they get more than their share of the triangles: (points, where, undo)."""
    table = np.linspace(-.02, .30, 4000)
    parts = []
    for s in "lrt":
        w, A, _ = hands.palm(s)
        side = A[2]
        near = np.linalg.norm(P - w - side * .07, axis=1) < .125
        split = anatomy.beside(P[:, 1], P[:, 2], "l")
        if s != "r":
            near &= (P[:, 0] > split) if s == "l" else (P[:, 0] < split) & (P[:, 0] > .150 + .032 * gear.step(.066, .046, P[:, 2]))
        parts.append((w, side, near & ((P - w) @ side > 0), 1.95 if s == "t" else 1.6, .05, np.array([.10 if s == "l" else 0, 0, 0])))          # his left one is moved aside, clear of the graft's
    for s in "lr":
        way = hands.WAY * [1 if s == "l" else -1, 1, 1]
        parts.append((np.array([0, rig.FLOOR, 0]) + way * .005, way, (P[:, 1] < -.42) & (P[:, 0] * way[0] > 0) & ((P - way * .005) @ way > 0), 1.5, .02, np.zeros(3)))
    Q, where = P.copy(), np.full(len(P), -1)
    for k, (o, d, on, big, over, aside) in enumerate(parts):
        s_ = 1 + (big - 1) * gear.step(0, over, table)
        far = np.concatenate([[0], np.cumsum((s_[1:] + s_[:-1]) / 2 * np.diff(table))])
        far -= np.interp(0, table, far)
        t = (P[on] - o) @ d
        Q[on] = o + d * np.interp(t, table, far)[:, None] + (P[on] - o - t[:, None] * d) * np.interp(t, table, s_)[:, None] + aside * gear.step(0, .06, t)[:, None]
        where[on] = k

    def undo(q, k_):
        q = q.copy()
        for k, (o, d, _, big, over, aside) in enumerate(parts):
            on = k_ == k
            s_ = 1 + (big - 1) * gear.step(0, over, table)
            far = np.concatenate([[0], np.cumsum((s_[1:] + s_[:-1]) / 2 * np.diff(table))])
            far -= np.interp(0, table, far)
            u = np.zeros(on.sum())
            for _ in range(30):                              # how far down it was, before it was moved aside
                r_ = q[on] - aside * gear.step(0, .06, u)[:, None]
                u = np.interp((r_ - o) @ d, far, table)
            q[on] = o + d * u[:, None] + (r_ - o - ((r_ - o) @ d)[:, None] * d) / np.interp(u, table, s_)[:, None]
        return q
    return Q, where, undo


def naked():
    """His flesh, the game's mesh of it and its weights. Kept in build/ until what they are made of changes."""
    import hashlib
    import pickle

    P, I, _, seams = anatomy.load()
    here = anatomy.sculpt_file.HERE
    key = hashlib.md5(b"".join((here / n).read_bytes() for n in ("sculpt_body.npz", "rig.py", "hands.py", "anatomy.py", "build_body.py")) + inspect.getsource(gear.Body).encode()).hexdigest()
    kept = rig.OUT / "naked.pickle"
    if kept.exists():
        k, own = pickle.loads(kept.read_bytes())
        if k == key:
            return own
    Q, where, undo = zoom(P)
    q, f = fast_simplification.simplify(Q.astype("f4"), I.astype("i4"), target_count=LOW + 8000, agg=4)
    f = f.astype(int)
    f = f[(f[:, 0] != f[:, 1]) & (f[:, 1] != f[:, 2]) & (f[:, 0] != f[:, 2])]
    p = undo(q.astype(float), where[cKDTree(Q).query(q, workers=8)[1]])
    own = gear.Body(P.astype(float), I, p, f, weights(p, f), seams)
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
    c = b[bf].mean(1)                                        # his back from within: one can look in under the sack's hem, over his chest
    u, i = np.unique(bf[(c[:, 1] > .13) & (c[:, 2] < .0) & (np.abs(c[:, 0]) < .17)][:, ::-1], return_inverse=True)
    q, i = fast_simplification.simplify((b[u] - gear.normals(b, bf)[u] * .004).astype("f4"), i.reshape(-1, 3).astype("i4"), target_count=900, agg=3)
    parts.append((q.astype(float), i.astype(int), bw[u][cKDTree(b[u]).query(q)[1]], "dark", q[:, 1] * rig.SCALE))
    sack, worn, thread = hood.wear(own, HEAD)
    parts += worn + gear.dress(own, cut, sack)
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
    np.savez(rig.OUT / "body.npz", P=V, I=F, J=np.concatenate(J), W=np.concatenate(Wn), kind=np.concatenate(K), along=np.concatenate(A), part=np.concatenate(G), thread=thread,
             box=np.concatenate([np.full(len(q[1]), k >= len(parts) - len(coffin.build())) for k, q in enumerate(parts)]))
    print("body", len(V), "points", len(F), "triangles", count, "tall", round(float(np.ptp(V[np.unique(F[np.concatenate(K) <= 1])], 0)[1] * rig.SCALE), 2))


if __name__ == "__main__":
    main()
