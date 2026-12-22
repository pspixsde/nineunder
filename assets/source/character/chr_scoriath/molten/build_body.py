"""Step 2: the clean sculpt -> rock plates over a molten core, skinned (build/scoriath/body.npz).

Rock does not stretch: the shell is cut into plates along its lava veins and every plate rides its
bones as one rigid piece. The cracks open over a smooth, glowing core, the only part that bends.
The body comes from shell.py; the head (head.py) and the clothes (cloth.py) are pieces of their own.
"""
from pathlib import Path

import fast_simplification
import numpy as np
from scipy import ndimage
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components, dijkstra
from scipy.spatial import cKDTree
from skimage.measure import marching_cubes

import clips
import cloth
import head
import rig
import shell
from rig import FLOOR, INDEX, NAMES, SCALE
from solver import solve

HERE = Path(__file__).parent
OUT = HERE.parents[4] / "build" / "scoriath"
SHELL_TRIS, CORE_TRIS = 42000, 11000
GAP, SINK, DEPTH = 0.0011, 0.0010, 0.0105   # sculpt units (x2.62 = metres)
PLATE, CLOTH, CORE, SKIRT, SKULL, HORN, LEATHER, STONE = range(8)  # surface kinds

SK = {n: np.array([rig.REST[i][0] / SCALE, rig.REST[i][1] / SCALE + FLOOR, rig.REST[i][2] / SCALE])
      for n, i in INDEX.items()}


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def hot(C):
    """How much a colour looks like lava, 0..1."""
    return np.clip((C[:, 0] / (C[:, 2] + .004) - 2.6) / 5.5, 0, 1) * np.clip((C[:, 0] - .015) / .085, 0, 1) ** .7


def neck_line(z):
    return np.interp(z, [-.06, .02, .075], [.352, .335, .293])


def weights(P):
    """Smooth skin weights (V, J) from where a point sits on the body."""
    W = np.zeros((len(P), len(NAMES)))
    ax, y, z = np.abs(P[:, 0]), P[:, 1], P[:, 2]

    def chain(t, nodes, amount, side=None):
        """Weight 1 at each node's centre, linear in between."""
        c = np.array([q for _, q in nodes])
        for i, (n, _) in enumerate(nodes):
            v = np.interp(t, c, np.eye(len(c))[i]) * amount
            if side is None:
                W[:, INDEX[n]] += v
            else:
                for s, m in side.items():
                    W[:, INDEX[f"{n}_{s}"]] += v * m

    side = {"l": (P[:, 0] > 0).astype(float), "r": (P[:, 0] <= 0).astype(float)}
    M = np.stack([ax, y, z], 1)  # mirrored onto his left side
    a_sh, a_el, a_wr = SK["upperarm_l"], SK["lowerarm_l"], SK["hand_l"]
    arm = np.where(y < .232, smooth(.144, .150, ax), smooth(.105, .165, ax - (y - .232) * .15))
    arm = np.where(y < .10, (ax > np.interp(y, [0, .10], [.192, .165])).astype(float), arm) * (y > -.22)
    leg = smooth(-.022, -.055, y) * (arm < .5)
    arm = arm * (1 - leg)
    neck = smooth(-.045, -.012, y - neck_line(z)) * smooth(.095, .055, ax)  # the head is a piece of its own
    arm = arm * (1 - neck)
    torso = (1 - arm) * (1 - leg) * (1 - neck)
    W[:, INDEX["neck_01"]] += neck
    clav = .8 * smooth(.055, .13, ax) * smooth(.15, .235, y)
    chain(y, [("pelvis", .045), ("spine_01", .100), ("spine_02", .165), ("spine_03", .230)], torso * (1 - clav))
    for s, m in side.items():
        W[:, INDEX[f"clavicle_{s}"]] += torso * clav * m
    # arm: along the shoulder diagonal, the elbow, the wrist
    t1 = (M - a_sh) @ rig.unit(np.array([.72, -.69, 0]))
    t2 = (M - a_el) @ rig.unit(a_wr - a_sh)
    t3 = (M - a_wr) @ rig.unit(a_wr - a_el)
    up = 1 - smooth(-.006, .006, t2)
    fore = 1 - up
    pal = smooth(-.012, .010, t3) * fore
    chain(t1, [("clavicle", -.055), ("upperarm_h", -.006), ("upperarm", .045)], arm * up, side)
    # the elbow helper owns a band either side of the joint
    h2 = np.interp(np.abs(t2), [.010, .045], [1, 0]) * (t1 > .06)
    hand = np.zeros_like(W)
    for s, m in side.items():
        i = INDEX[f"upperarm_{s}"]
        W[:, INDEX[f"lowerarm_h_{s}"]] += W[:, i] * h2 + arm * (fore - pal) * m * h2
        W[:, i] *= 1 - h2
        W[:, INDEX[f"lowerarm_{s}"]] += arm * (fore - pal) * m * (1 - h2)
        # palm and claws: nearest capsule
        segs = [(f"hand_{s}", SK["hand_l"], np.array([.272, -.075, .018]), .046)]
        tip = {"index": (.200, -.146, .060), "middle": (.216, -.170, .028), "ring": (.200, -.146, -.018),
               "thumb": (.226, -.130, .056)}
        for f in rig.FINGERS + ("thumb",):
            pts = [SK[f"{f}_0{k}_l"] for k in (1, 2, 3)] + [np.array(tip[f])]
            for k in range(3):
                segs.append((f"{f}_0{k + 1}_{s}", pts[k], pts[k + 1], .017))
        D = []
        for _, a, b, r in segs:
            u = np.clip(((M - a) @ (b - a)) / ((b - a) @ (b - a)), 0, 1)
            D.append(np.linalg.norm(M - a - u[:, None] * (b - a), axis=1) - r)
        D = np.array(D)
        w = np.exp(-(D - D.min(0)) / .0035)
        w /= w.sum(0)
        for (n, *_), v in zip(segs, w):
            W[:, INDEX[n]] += v * arm * pal * m
    # leg
    kn, an, ba = SK["calf_l"], SK["foot_l"], SK["ball_l"]
    t4 = (M - kn) @ rig.unit(SK["thigh_l"] - an)
    h4 = np.interp(np.abs(t4), [.012, .050], [1, 0])
    above = (t4 > 0).astype(float)
    thigh = np.interp(y, [-.085, -.03], [1, 0])
    foot = smooth(-.375, -.400, y + (z + .05) * .25)
    ball = smooth(ba[2] - .010, ba[2] + .010, z) * foot
    for s, m in side.items():
        lm = leg * m
        W[:, INDEX[f"thigh_{s}"]] += lm * above * thigh * (1 - h4)
        W[:, INDEX[f"thigh_h_{s}"]] += lm * above * (1 - thigh) * (1 - h4)
        W[:, INDEX[f"calf_h_{s}"]] += lm * h4
        W[:, INDEX[f"calf_{s}"]] += lm * (1 - above) * (1 - h4) * (1 - foot)
        W[:, INDEX[f"foot_{s}"]] += lm * (1 - above) * (1 - h4) * (foot - ball)
        W[:, INDEX[f"ball_{s}"]] += lm * (1 - above) * (1 - h4) * ball
    return W / np.maximum(W.sum(1, keepdims=True), 1e-9)


def metres(v):
    return (v - np.array([0, FLOOR, 0])) * SCALE


_ARM = ("clavicle", "upperarm", "lowerarm", "hand", "thumb", "index", "middle", "ring")
_LEG = ("pelvis", "thigh", "calf", "foot", "ball")
_TRUNK = ("pelvis", "spine", "neck", "Head", "clavicle", "upperarm_h", "thigh_h")


def family(top):
    """Joints a plate riding `top` may borrow motion from: never those of a limb that only passes near."""
    side = top[-2:]
    kin = _TRUNK if top.startswith(("pelvis", "spine", "neck", "Head", "clavicle")) else \
        _LEG if top.startswith(_LEG) else _ARM
    return np.array([n.startswith(kin) and (kin is _TRUNK or n == "pelvis" or n.endswith(side)) for n in NAMES], float)


def fit(v, w):
    """Reshape a plate so the shell tiles without gaps in his hunched stance (the pose he is nearly
    always in), not in the sculpt's upright one: bend the points smoothly, then undo the plate's
    own rigid motion. v: sculpt points, w: the plate's weights."""
    _, _, R, X = _STANCE
    T = X[0] - np.einsum("jab,jb->ja", R[0], rig.REST)
    a, b = np.einsum("j,jab->ab", w, R[0]), w @ T
    m = metres(v)
    W = weights(v) * family(NAMES[int(w.argmax())])
    W = np.where(W.sum(1, keepdims=True) > .3, W, w)
    W /= W.sum(1, keepdims=True)
    posed = np.einsum("vj,jab,vb->va", W, R[0], m) + W @ T
    return np.linalg.solve(a, (posed - b).T).T / SCALE + np.array([0, FLOOR, 0])


_STANCE = solve({}, 1)


def waist(parts):
    """How far his body reaches round the belt in every clip: a function of the angle in degrees."""
    V, W = [], []
    for v, _, kind, w, _, _ in parts:
        if kind[0] in (PLATE, SKIRT) and w[[INDEX[n] for n in ("pelvis", "spine_01", "spine_02", "thigh_h_l", "thigh_h_r")]].sum() > .5:
            m = (v[:, 1] > -.03) & (v[:, 1] < .12)
            V.append(v[m])
            W.append(np.broadcast_to(w, (m.sum(), len(NAMES))))
    V, W = metres(np.concatenate(V)), np.concatenate(W)
    pel = INDEX["pelvis"]
    used = np.flatnonzero(W.max(0) > 0)
    bins = np.zeros(72)
    for name, make in clips.CLIPS.items():
        if name in ("death", "wake"):
            continue
        ch, n = make()
        _, _, R, X = solve(ch, n)
        for t in range(0, n, 5):
            q = sum(W[:, j:j + 1] * ((V - rig.REST[j]) @ R[t, j].T + X[t, j]) for j in used)
            q = ((q - X[t, pel]) @ R[t, pel] + rig.REST[pel]) / SCALE
            q = q[np.abs(q[:, 1] + FLOOR - cloth.belt_y(90)) < .020]
            np.maximum.at(bins, (np.degrees(np.arctan2(q[:, 2], q[:, 0])) // 5).astype(int) % 72, np.hypot(q[:, 0], q[:, 2]))
    wide = ndimage.maximum_filter1d(np.minimum(bins, .125), 3, mode="wrap")
    wide = np.maximum(ndimage.gaussian_filter1d(wide, 2.5, mode="wrap"), .075)
    print("waist", wide[::6].round(3))
    return lambda a: np.interp(np.asarray(a, float) % 360, np.arange(73) * 5, np.r_[wide, wide[0]])


def adjacency(n, I, P, extra=None):
    e = np.concatenate([I[:, :2], I[:, 1:], I[:, [2, 0]]])
    w = np.linalg.norm(P[e[:, 0]] - P[e[:, 1]], axis=1) + 1e-6
    if extra is not None:
        w = w * (1 + extra[e].max(1))
    return coo_matrix((w, (e[:, 0], e[:, 1])), shape=(n, n)).tocsr().maximum(
        coo_matrix((w, (e[:, 1], e[:, 0])), shape=(n, n)).tocsr())


def spread_seeds(P, idx, spacing, rng):
    """Poisson-ish subset of P[idx] at least `spacing` apart."""
    idx = rng.permutation(idx)
    tree = cKDTree(P[idx])
    alive = np.ones(len(idx), bool)
    out = []
    for i in range(len(idx)):
        if alive[i]:
            out.append(idx[i])
            alive[tree.query_ball_point(P[idx[i]], spacing)] = False
    return np.array(out)


def normals(P, I):
    f = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]])
    n = np.zeros_like(P)
    for k in range(3):
        np.add.at(n, I[:, k], f)
    return n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)


def majority(I, lab, n, count, rounds=3):
    """Triangle labels from vertex labels, then smoothed over shared vertices."""
    f = np.where(lab[I[:, 1]] == lab[I[:, 2]], lab[I[:, 1]], lab[I[:, 0]])
    ones = np.ones(len(I) * 3)
    inc = coo_matrix((ones, (I.ravel(), np.repeat(np.arange(len(I)), 3))), shape=(n, len(I))).tocsr()
    near = (inc.T @ inc).tocsr()
    for _ in range(rounds):
        onehot = coo_matrix((np.ones(len(I)), (np.arange(len(I)), f)), shape=(len(I), count)).tocsr()
        votes = (near @ onehot).tocsr()
        f = np.asarray(votes.argmax(1)).ravel()
    return f


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    rng = np.random.default_rng(7)
    z = np.load(HERE / "sculpt.npz")
    P, C, I = z["P"].astype(float), z["C"] / 65535.0, z["I"].astype(np.int64)
    dim, lo, cell = z["dim"], z["lo"], float(z["cell"])
    solid = np.unpackbits(z["inside"])[:np.prod(dim)].reshape(dim).astype(bool)
    solid = shell.biggest(solid)

    # the clothes of the sculpt go: whatever stands off the solid body around the hips
    _, comp = connected_components(adjacency(len(P), I, P), directed=False)
    I = I[np.bincount(comp)[comp[I[:, 0]]] > 900]  # crumbs go too
    dist = ndimage.distance_transform_edt(~solid) * cell
    q = np.clip(((P - lo) / cell).astype(int), 0, dim - 1)
    hips = (np.abs(P[:, 0]) < .20) & (P[:, 1] < .082) & (P[:, 1] > -.37)
    old = majority(I, (hips & (dist[tuple(q.T)] > 2.6 * cell)).astype(int), len(P), 2, 4).astype(bool) & hips[I].all(1)
    was_cloth = np.zeros(len(P), bool)
    was_cloth[I[old]] = True
    np.savez(OUT / "clothing.npz", P=P, cloth=was_cloth)  # the bake keeps the cloth's paint off his skin
    skull = head.build(P, I, solid, lo, cell, {"skull": SKULL, "horn": HORN})
    P, C, B, solid = shell.build(P, C, I, solid, lo, cell, old)
    n = len(P)
    H = hot(C)
    parts = []

    # ---- plates -----------------------------------------------------------------------------------
    ar = np.linalg.norm(np.cross(P[B[:, 1]] - P[B[:, 0]], P[B[:, 2]] - P[B[:, 0]]), axis=1) / 2
    _, comp = connected_components(adjacency(n, B, P), directed=False)
    size = np.bincount(comp[B[:, 0]], ar, minlength=comp.max() + 1)
    print("shell islands", np.sort(size)[::-1][:12].round(5))
    B = B[size[comp[B[:, 0]]] > 1.2e-3]
    used = np.unique(B)
    W = weights(P)
    zone_names = ["head", "neck", "torso", "arm_l", "arm_r", "leg_l", "leg_r"]
    group = np.zeros(len(NAMES), int)
    phal = []
    for j, nme in enumerate(NAMES):
        s = nme[-1] if nme[-2:] in ("_l", "_r") else ""
        if nme == "Head":
            group[j] = 0
        elif nme == "neck_01":
            group[j] = 1
        elif nme.startswith(("upperarm", "lowerarm", "hand")):
            group[j] = 3 if s == "l" else 4
        elif nme.startswith(("thigh", "calf")):
            group[j] = 5 if s == "l" else 6
        elif nme.startswith(("foot", "ball", "thumb", "index", "middle", "ring")):
            phal.append(j)
            group[j] = 6 + len(phal)
        else:
            group[j] = 2
    G = 7 + len(phal)
    zw = np.stack([W[:, group == g].sum(1) for g in range(G)], 1)
    zone = zw.argmax(1)
    spacing = {0: 9, 1: .055, 2: .058, 3: .046, 4: .046, 5: .050, 6: .050}
    # paths along a vein are dear, so plates meet in the veins
    A = adjacency(n, B, P, extra=H * 7)
    label = np.full(n, -1)
    count = 0
    for g in range(G):
        idx = used[zone[used] == g]
        if len(idx) < 30:
            continue
        sub = A[idx][:, idx]
        _, cc = connected_components(sub, directed=False)
        cold = idx[H[idx] < .15] if (H[idx] < .15).sum() > 20 else idx
        seeds = [idx[0]] if g not in spacing or spacing[g] > 1 else list(spread_seeds(P, cold, spacing[g], rng))
        pos = {v: k for k, v in enumerate(idx)}
        si = [pos[v] for v in seeds]
        have = set(cc[si])
        big = np.bincount(cc)
        for c in range(len(big)):  # every island gets at least one plate of its own
            if c not in have:
                si.append(int(np.flatnonzero(cc == c)[0]))
        d, _, src = dijkstra(sub, directed=False, indices=si, min_only=True, return_predecessors=True)
        order = {v: k for k, v in enumerate(si)}
        label[idx] = count + np.array([order.get(v, 0) for v in src])
        count += len(si)
    fl = majority(B, label, n, count, 3)
    # split plates into connected pieces, then feed crumbs to their biggest neighbour
    for _ in range(3):
        e = np.concatenate([B[:, :2], B[:, 1:], B[:, [2, 0]]])
        e.sort(1)
        t = np.tile(np.arange(len(B)), 3)
        o = np.lexsort((e[:, 1], e[:, 0]))
        e, t = e[o], t[o]
        same = (e[1:] == e[:-1]).all(1)
        a, b = t[:-1][same], t[1:][same]
        k = fl[a] == fl[b]
        num, fl = connected_components(coo_matrix((np.ones(k.sum()), (a[k], b[k])), shape=(len(B),) * 2), directed=False)
        area = np.bincount(fl, np.linalg.norm(np.cross(P[B[:, 1]] - P[B[:, 0]], P[B[:, 2]] - P[B[:, 0]]), axis=1) / 2)
        small = area < 2.2e-4
        k = (fl[a] != fl[b])
        border = coo_matrix((np.ones(2 * k.sum()), (np.r_[fl[a][k], fl[b][k]], np.r_[fl[b][k], fl[a][k]])), shape=(num,) * 2).tocsr()
        border = border @ coo_matrix((np.where(small, 1e-3, 1.0), (np.arange(num),) * 2)).tocsr()
        # do not glue claws to palms
        to = np.arange(num)
        for s in np.flatnonzero(small):
            r = border[s]
            if r.nnz:
                to[s] = r.indices[r.data.argmax()]
        fl = to[fl]
    area = np.bincount(fl, np.linalg.norm(np.cross(P[B[:, 1]] - P[B[:, 0]], P[B[:, 2]] - P[B[:, 0]]), axis=1) / 2)
    near = np.zeros(len(area), bool)      # pieces of claws may be tiny; anything else that small is debris
    near[np.unique(fl[(np.abs(P[B].mean(1))[:, 0] > .19) & (P[B].mean(1)[:, 1] < -.05)])] = True
    B, fl = B[(area[fl] > 3.5e-4) | near[fl] & (area[fl] > 8e-5)], fl[(area[fl] > 3.5e-4) | near[fl] & (area[fl] > 8e-5)]
    _, fl = np.unique(fl, return_inverse=True)
    count = fl.max() + 1
    print("plates", count)

    # smooth the cut lines
    vmin, vmax = np.full(n, count), np.full(n, -1)
    for k in range(3):
        np.minimum.at(vmin, B[:, k], fl)
        np.maximum.at(vmax, B[:, k], fl)
    edge = vmin != vmax
    e = np.concatenate([B[:, :2], B[:, 1:], B[:, [2, 0]]])
    t = np.tile(np.arange(len(B)), 3)
    es = np.sort(e, 1)
    o = np.lexsort((es[:, 1], es[:, 0]))
    es, t = es[o], t[o]
    same = (es[1:] == es[:-1]).all(1)
    cut = es[:-1][same][fl[t[:-1][same]] != fl[t[1:][same]]]
    L = coo_matrix((np.ones(2 * len(cut)), (np.r_[cut[:, 0], cut[:, 1]], np.r_[cut[:, 1], cut[:, 0]])), shape=(n, n)).tocsr()
    deg = np.asarray(L.sum(1)).ravel()
    Q = P.copy()
    m = edge & (deg == 2)
    for _ in range(5):
        Q[m] = .5 * Q[m] + .5 * (L @ Q)[m] / deg[m, None]

    N = normals(Q, B)
    total = len(B)
    joints = []
    kept_bones = {}
    for p in range(count):
        T = B[fl == p]
        u, inv = np.unique(T, return_inverse=True)
        T = inv.reshape(-1, 3)
        V = Q[u]
        boost = 1.9 if (zone[u] == 0).mean() > .5 else .87
        target = max(int(len(T) * SHELL_TRIS / total * boost), 14)
        if len(T) > 40:
            v, f = fast_simplification.simplify(V.astype("f4"), T.astype("i4"), target_count=target)
            if len(f) < 6:
                v, f = V, T
        else:
            v, f = V, T
        v, f = np.asarray(v, float), np.asarray(f, np.int64)
        # one rigid weight set for the whole plate
        ar = np.linalg.norm(np.cross(V[T[:, 1]] - V[T[:, 0]], V[T[:, 2]] - V[T[:, 0]]), axis=1)
        w = (W[u][T].mean(1) * ar[:, None]).sum(0)
        w /= w.sum()
        top = np.argsort(w)[::-1]
        nme = NAMES[top[0]]
        limb = nme.startswith(("upperarm", "lowerarm", "hand", "thigh", "calf", "foot", "ball", "thumb", "index", "middle", "ring", "Head"))
        ww = np.zeros(len(NAMES))
        if limb or any(NAMES[k].startswith("clavicle") for k in top[:2]):  # shared with the shoulder it would squash
            ww[top[0]] = 1
        else:
            ww[top[:3]] = w[top[:3]] ** 9  # nearly one joint: rock moves, it does not bend
        ww /= ww.sum()
        src = v
        v = fit(v, ww)
        nn = normals(v, f)
        fine = nme.startswith(("thumb", "index", "middle", "ring"))
        depth = .0045 if fine else DEPTH
        gap = .0006 if fine else GAP
        # borders
        ed = np.concatenate([f[:, :2], f[:, 1:], f[:, [2, 0]]])
        key = np.sort(ed, 1)
        _, first, ct = np.unique(key, axis=0, return_index=True, return_counts=True)
        rim = ed[first[ct == 1]]
        inw = np.zeros_like(v)
        for a, b in rim:
            d = np.cross(nn[a] + nn[b], v[b] - v[a])   # points into the plate
            inw[a] += d
            inw[b] += d
        on = np.unique(rim)
        inw[on] /= np.maximum(np.linalg.norm(inw[on], axis=1, keepdims=True), 1e-12)
        c = v.mean(0)
        v2 = v.copy()
        v2[on] += inw[on] * gap - nn[on] * SINK
        low = v2[on] - nn[on] * depth + inw[on] * depth * .45
        # never past the middle of a thin piece
        far = np.linalg.norm(low - v2[on], axis=1) > .8 * np.linalg.norm(c - v2[on], axis=1)
        low[far] = v2[on][far] * .45 + c * .55 if far.any() else low[far]
        parts.append((v2, f, np.full(len(f), PLATE), ww, p, src))
        if len(rim):
            k = {q: i for i, q in enumerate(on)}
            m = len(on)
            sk = np.array([[k[a], k[a] + m, k[b]] for a, b in rim] + [[k[b], k[a] + m, k[b] + m] for a, b in rim])
            parts.append((np.concatenate([v2[on], low]), sk, np.full(len(sk), SKIRT), ww, p, np.concatenate([src[on], src[on]])))
        kept_bones[nme] = kept_bones.get(nme, 0) + 1
    print({k: kept_bones[k] for k in NAMES if k in kept_bones})

    # ---- core -------------------------------------------------------------------------------------
    gx, gy, gz = (lo[k] + (np.arange(dim[k]) + .5) * cell for k in range(3))
    vol = solid.copy()
    X, Y = np.meshgrid(gx, gy, indexing="ij")
    vol[(np.abs(np.abs(X) - .147) < .006) & (Y < .228) & (Y > .08)] = False  # arms are not webbed to the chest
    vol &= ~((np.abs(gx)[:, None, None] < .165) & (gy[None, :, None] > neck_line(gz)[None, None, :] + .03))
    d = ndimage.distance_transform_edt(vol) - ndimage.distance_transform_edt(~vol)
    d = ndimage.gaussian_filter(d, 1.6)
    v, f, _, _ = marching_cubes(d.astype("f4"), 3.0)
    v = lo + (v + .5) * cell
    _, cc = connected_components(adjacency(len(v), f.astype(np.int64), v), directed=False)
    f = f[np.bincount(cc)[cc[f[:, 0]]] > 400].astype(np.int64)
    u, inv = np.unique(f, return_inverse=True)
    v, f = fast_simplification.simplify(v[u].astype("f4"), inv.reshape(-1, 3).astype("i4"), target_count=CORE_TRIS)
    v, f = np.asarray(v, float), np.asarray(f, np.int64)
    if (np.einsum("ij,ij->i", normals(v, f), np.stack(np.gradient(d), -1)[tuple(np.clip(((v - lo) / cell).astype(int), 0, dim - 1).T)])).mean() > 0:
        f = f[:, ::-1]
    parts.append((v, f, np.full(len(f), CORE), weights(v), -1, v))

    # small plates that end up hanging in the air (their neighbours went with another limb)
    _, _, R, X = solve({}, 1)
    solid = []
    for v, _, _, w, _, _ in parts:
        w = np.broadcast_to(w, (len(v), len(NAMES)))
        solid.append(np.einsum("vj,jab,vb->va", w, R[0], metres(v)) + w @ (X[0] - np.einsum("jab,jb->ja", R[0], rig.REST)))
    owner = np.repeat(np.arange(len(parts)), [len(v) for v in solid])
    cloud = np.concatenate(solid)
    loose = set()
    for i, (v, _, kind, _, p, _) in enumerate(parts):
        if kind[0] == PLATE and np.linalg.norm(np.ptp(v, 0)) * SCALE < .16:
            others = np.array([q[4] != p for q in parts])[owner]
            if cKDTree(cloud[others]).query(solid[i])[0].min() > .045:
                loose.add(p)
    print("loose plates dropped:", len(loose))
    parts = [q for q in parts if q[4] not in loose]

    # ---- head and clothes -------------------------------------------------------------------------
    extra = {}
    on_head = np.eye(len(NAMES))[INDEX["Head"]]
    for v, f, k, *shade in skull:
        extra[len(parts)] = (shade[0] if shade else np.zeros(len(v)), np.zeros(len(v)))
        parts.append((v, f, np.full(len(f), k), on_head, -1, v))
    for v, f, k, w, shade, burn in cloth.build(waist(parts), {"leather": LEATHER, "cloth": CLOTH, "stone": STONE}):
        extra[len(parts)] = (shade, burn)
        parts.append((v, f, np.full(len(f), k), w, -1, v))

    # ---- join -------------------------------------------------------------------------------------
    PP, FF, KK, WW, LL, SS, EE = [], [], [], [], [], [], []
    base = 0
    for i, (v, f, k, w, p, src) in enumerate(parts):
        EE.append(np.stack(extra.get(i, (np.zeros(len(v)),) * 2), 1))
        PP.append(v)
        SS.append(src)
        FF.append(f + base)
        KK.append(k)
        WW.append(np.broadcast_to(w, (len(v), len(NAMES))))
        LL.append(np.full(len(v), p))
        base += len(v)
    P2, F2, K2, W2, L2 = (np.concatenate(a) for a in (PP, FF, KK, WW, LL))
    o = np.argsort(-W2, 1)[:, :4]
    w = np.take_along_axis(W2, o, 1)
    w[w < .01] = 0
    w /= w.sum(1, keepdims=True)
    vk = np.zeros(len(P2), int)
    vk[F2.ravel()] = np.repeat(K2, 3)
    print("verts", len(P2), "tris", len(F2), {k: int((K2 == k).sum()) for k in range(8)})
    np.savez(OUT / "body.npz", P=metres(P2), src=np.concatenate(SS), I=F2, kind=K2, vkind=vk, plate=L2, J=o, W=w,
             shade=np.concatenate(EE))


if __name__ == "__main__":
    main()
