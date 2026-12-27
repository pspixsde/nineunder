"""Step 1: the sculpt, thinned out for the game, put together and skinned -> build/velmora/body.npz (bind pose, metres).

Limbs, mandibles and eyes are made once: every copy uses the same patch of texture. Hard pieces hang on one joint
each; only the flesh between them bends.
  python build_body.py
"""
import sys
from concurrent.futures import ProcessPoolExecutor

import fast_simplification
import numpy as np
from scipy import sparse

import gpu
import rig
import shape
from gpu import OUT
from rig import INDEX

# part: fineness of the sculpt it is cut from, triangles it may keep, sheet of texture
MAKE = {
    "leg": (.026, 15500, "shell"), "arm": (.024, 15500, "shell"), "crest": (.022, 24000, "shell"), "chest": (.026, 14000, "shell"), "collar": (.028, 15000, "shell"), "mandible": (.013, 5200, "shell"),
    "torso": (.038, 62000, "flesh"), "skull": (.018, 13000, "flesh"), "jaw": (.013, 9000, "flesh"), "hive": (.060, 52000, "hive"),
    "eyeball": (.045, 700, "eyes"), "slit": (.045, 700, "eyes"), "lid": (.022, 900, "eyes"), "lid_low": (.022, 700, "eyes"), "gore": (.022, 1700, "eyes"), "string": (.0055, 260, "eyes"),
}
SHEETS = ("shell", "flesh", "hive", "eyes")


def step(a, b, x):
    t = np.clip((np.asarray(x, float) - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def thin(P, I, want):
    for agg in (3, 5, 8):
        if len(I) > want * 1.05:
            P, I = fast_simplification.simplify(P.astype("f4"), I.astype("i4"), max(0.0, 1 - want / len(I)), agg=agg)
    P, I = np.asarray(P, float), np.asarray(I, int)
    a = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]])
    I = I[np.linalg.norm(a, axis=1) > 1e-9]
    u, inv = np.unique(I, return_inverse=True)
    return P[u], inv.reshape(-1, 3)


def smooth_normals(P, I):
    f = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]])
    fn = shape.unit(f)
    n = np.zeros_like(P)
    for k in range(3):
        a, b = shape.unit(P[I[:, (k + 1) % 3]] - P[I[:, k]]), shape.unit(P[I[:, (k + 2) % 3]] - P[I[:, k]])
        w = np.arccos(np.clip((a * b).sum(1), -1, 1))[:, None] * fn
        for c in range(3):
            n[:, c] += np.bincount(I[:, k], w[:, c], len(P))
    return shape.unit(n)


def four(pairs, n):
    """The four strongest of [(joint, weight per point)], adding up to 1."""
    J = np.array([INDEX[j] for j, _ in pairs])
    W = np.stack([np.broadcast_to(np.asarray(w, float), (n,)) for _, w in pairs], 1)
    W = np.maximum(W, 0)
    o = np.argsort(-W, axis=1)[:, :4]
    w = np.take_along_axis(W, o, 1)
    j = J[o]
    if w.shape[1] < 4:
        w, j = np.pad(w, ((0, 0), (0, 4 - w.shape[1]))), np.pad(j, ((0, 0), (0, 4 - j.shape[1])))
    w[w < .01] = 0
    w /= w.sum(1, keepdims=True)
    return np.where(w > 0, j, 0), w


def limb_skin(part, P, name):
    """Pieces come numbered by the sculpt: even ones are hard, odd ones the flesh between two of them."""
    seg = np.round(gpu.look(part, P)[:, 3]).astype(int)
    d = shape.LEG if part == "leg" else shape.ARM
    chain = [np.array(d[k], float) for k in (("s", "e", "k", "a", "f") if part == "leg" else ("s", "l", "w", "c"))]
    joints = [f"{name}_{j}" for j in (("coxa", "femur", "shin", "foot") if part == "leg" else ("upper", "fore", "blade"))]
    W = {j: np.zeros(len(P)) for j in joints}
    host = "thorax" if part == "arm" or name[-2] == "f" else "hip"
    W[host] = np.zeros(len(P))
    for k, j in enumerate(joints):
        W[j][seg == 2 * k] = 1
    for k in range(1, len(joints)):                                                    # flesh: from the one to the other across the joint
        q = seg == 2 * k - 1
        a, b = shape.unit(chain[k] - chain[k - 1]), shape.unit(chain[k + 1] - chain[k])
        w = step(-.30, .30, (P[q][:, :2] - chain[k]) @ shape.unit(a + b))
        W[joints[k - 1]][q], W[joints[k]][q] = 1 - w, w
    # where it is rooted
    r = np.linalg.norm(P - [*chain[0], 0], axis=1)
    q = (seg == 0) & (r < .95) & (gpu.look(part, P)[:, 6] > .5)
    W[host][q] = .55 * (1 - step(.45, .95, r[q]))
    W[joints[0]][q] = 1 - W[host][q]
    if part == "leg":
        for t in range(3):
            a, b, _ = rig.toe_line(t)
            q = seg == 10 + 2 * t
            s = (P[q] - a) @ shape.unit(b - a)
            w0, w1 = step(-.10, .22, s), step(np.linalg.norm(b - a) - .20, np.linalg.norm(b - a) + .12, s)
            W[f"{name}_toe{t}"], W[f"{name}_claw{t}"] = np.zeros(len(P)), np.zeros(len(P))
            W[joints[3]][q], W[f"{name}_toe{t}"][q], W[f"{name}_claw{t}"][q] = 1 - w0, w0 * (1 - w1), w0 * w1
            W[f"{name}_claw{t}"][seg == 11 + 2 * t] = 1
    else:
        W[f"{name}_small"] = np.zeros(len(P))
        q = seg == 7
        w = step(-.05, .35, d["m"][1] - P[q][:, 1])
        W[f"{name}_small"][q], W[joints[1]][q] = w, 1 - w
        W[f"{name}_small"][seg == 8] = 1
    return four(list(W.items()), len(P))


def egg(P, c, r):
    q = (P - np.asarray(c, float)) / np.asarray(r, float)
    k = np.linalg.norm(q, axis=1)
    return k * (k - 1) / np.maximum(np.linalg.norm(q / np.asarray(r, float), axis=1), 1e-4)


def spread(P, I, pairs, rounds=300):
    """Lets the weights run along the skin, so that a deep bow is shared by all of her back and not by one fold of it.
    Sockets, the roots of limbs, what lies under the chest plate and what grows from the wall keep theirs."""
    n = len(P)
    D = np.stack([w for _, w in pairs], 1)
    e = np.unique(np.sort(np.concatenate([I[:, [0, 1]], I[:, [1, 2]], I[:, [2, 0]]]), 1), axis=0)
    w = 1 / np.maximum(np.linalg.norm(P[e[:, 0]] - P[e[:, 1]], axis=1), .02)
    A = sparse.coo_matrix((np.r_[w, w], (np.r_[e[:, 0], e[:, 1]], np.r_[e[:, 1], e[:, 0]])), (n, n)).tocsr()
    A = sparse.diags(1 / np.asarray(A.sum(1)).ravel()) @ A
    free = step(-.2, 1.2, P[:, 2]) * (1 - step(7.8, 8.8, P[:, 2]) * (P[:, 1] < 9.5))
    for k in INDEX:
        if k.endswith(("_coxa", "_upper")):
            free *= step(.9, 1.6, np.linalg.norm(P - rig.REST[INDEX[k]], axis=1))
    for _, c, r, *_ in shape.EYES:
        free *= step(1.35, 1.8, np.linalg.norm(P - np.array(c), axis=1) / r)
    for _ in range(rounds):
        D += (free * .6)[:, None] * (A @ D - D)
    return [(j, D[:, k]) for k, (j, _) in enumerate(pairs)]


def sockets(P, pairs):
    """Eyes do not swim in their sockets."""
    for name, c, r, *_ in shape.EYES:
        if name[:4] in ("back", "flan"):
            k = step(2.0, 1.45, np.linalg.norm(P - np.array(c), axis=1) / r)
            pairs = [(j, w * (1 - k) + (k if j == "abdomen" else 0)) for j, w in pairs]
    return pairs


def torso_skin(P, I):
    x, y, z = P.T
    n = len(P)
    front = step(4.0, 6.6, z + .35 * np.clip(9.5 - y, 0, 3) * step(4.4, 6.0, z)) * (1 - step(10.6, 12.6, y - .55 * np.clip(z - 6.4, 0, 2)))
    front *= 1 - step(6.4, 4.6, y) * .85                                                         # the belly stays behind
    hip = step(2.4, 4.4, z) * step(5.2, 6.8, y) * (1 - step(8.8, 10.2, y))
    neck = step(9.0, 9.9, y + .55 * (z - 7.6)) * step(7.3, 8.6, z)
    n1, n2, hd = neck * step(7.2, 8.5, z), neck * step(8.2, 9.4, z), neck * step(9.3, 10.1, z)
    wt = front * (1 - n1)
    w1, w2, wh = front * n1 * (1 - n2), front * n1 * n2 * (1 - hd), front * n1 * n2 * hd
    rest = 1 - front
    wq = rest * hip * .85
    wa = rest - wq
    wall = 1 - step(-.6, 1.0, z)
    pairs = [("root", wa * wall), ("abdomen", wa * (1 - wall)), ("hip", wq), ("thorax", wt), ("neck1", w1), ("neck2", w2), ("head", wh)]
    pairs = spread(P, I, sockets(P, pairs))                                                            # before the sacs are cut out of it, or their beat would run dry
    a, wt = pairs[1][1].copy(), pairs[3][1].copy()
    # what beats takes its share from the abdomen
    for k in range(shape.BEATING):
        c, r = shape.SACS[k]
        w = a * step(.42, -.10, egg(P, c, r)) * .85
        pairs.append((f"sac_{k:02d}", w))
        pairs[1] = ("abdomen", pairs[1][1] - w)
    b = np.maximum(pairs[1][1], 0) * step(3.6, 5.0, z) * step(7.2, 5.6, y) * .8
    pairs.append(("swell_belly", b))
    pairs[1] = ("abdomen", pairs[1][1] - b)
    for s, j in ((1, "swell_l"), (-1, "swell_r")):
        w = wt * step(1.9, .5, np.linalg.norm(P - rig.REST[INDEX[j]], axis=1)) * .7
        pairs.append((j, w))
        pairs[3] = ("thorax", pairs[3][1] - w)
    return four(sockets(P, pairs), n)


def hive_skin(P):
    """The wall is the wall. Webs give where they reach her."""
    e = egg(P, (0, 9.3, 3.2), (4.2, 5.4, 4.1))
    w = step(2.3, .1, e) * step(.2, 1.7, P[:, 2]) * step(1.2, 4.0, P[:, 1])
    return four([("root", 1 - w), ("abdomen", w)], len(P))


def jaw_skin(P):
    w = step(10.05, 10.75, P[:, 2] + .7 * np.clip(9.25 - P[:, 1], -.5, .5))
    return four([("head", 1 - w), ("jaw", w)], len(P))


def skull_skin(P):
    x, y, z = P.T
    q = step(9.75, 9.15, y) * step(9.6, 10.3, z) * step(11.6, 11.0, z) * step(.30, .50, np.abs(x)) * .55                      # cheeks give as the jaw drops
    q[(gpu.look("skull", P)[:, 9] > .2)] = 0                                                                                      # teeth do not
    return four([("head", 1 - q), ("jaw", q)], len(P))


def mandible_skin(P, s):
    d = (P - [.62, 9.30, 10.62]) @ shape.unit([.8, -.25, .83])
    w = step(-.12, .38, d)
    return four([("head", 1 - w), (f"mand_{s}", w)], len(P))


def alone(j, n):
    return np.tile([INDEX[j], 0, 0, 0], (n, 1)), np.tile([1.0, 0, 0, 0], (n, 1))


# lids are drawn shut; the bind pose has them as far open as each eye's own habit
OPEN = {"lidu": 47.0, "lidl": 21.0}


def copies(part, P, I):
    """[(rotation or mirror, place, joints, weights)]"""
    one = (np.eye(3), np.zeros(3))
    if part == "leg":
        return [(*rig.limb_frame(k, s), *limb_skin(part, P, f"leg_{n}")) for n, (k, s) in rig.LEGS.items()]
    if part == "arm":
        return [(*rig.limb_frame("arm", s), *limb_skin(part, P, f"arm_{n}")) for n, s in rig.ARMS.items()]
    if part == "mandible":
        return [(np.diag([s, 1.0, 1.0]), np.zeros(3), *mandible_skin(P, n)) for n, s in rig.ARMS.items()]
    if part in ("eyeball", "slit", "lid", "lid_low", "gore"):
        out = []
        for i, (name, _, _, _, wide) in enumerate(shape.EYES):
            if part in ("eyeball", "slit") and name.startswith("head") != (part == "slit"):
                continue
            j = {"lid": "lidu", "lid_low": "lidl", "gore": "gore"}.get(part, "eye")
            R, c, r = rig.eye_frame(i)
            R = R @ rig.rot("x", {"lid": -OPEN["lidu"] * wide, "lid_low": OPEN["lidl"] * wide}.get(part, 0.0))
            out.append((R * r, c, *alone(f"{j}_{name}", len(P))))
        return out
    if part == "string":
        out = []
        for name, _, at, length, thick in rig.STRINGS:
            t = -P[:, 1] * 3
            out.append((np.diag([thick, length, thick]), np.array(at), *four([(f"{name}_0", 1 - step(.7, 1.3, t)), (f"{name}_1", step(.7, 1.3, t) * (1 - step(1.7, 2.3, t))), (f"{name}_2", step(1.7, 2.3, t))], len(P))))
        return out
    skin = {"torso": torso_skin, "hive": hive_skin, "jaw": jaw_skin, "skull": skull_skin}.get(part)
    J, W = (skin(P, I) if part == "torso" else skin(P)) if skin else alone({"crest": "head", "chest": "thorax", "collar": "collar"}[part], len(P))
    return [(*one, J, W)]


def main():
    full = {}
    for part, (cell, _, _) in MAKE.items():
        full[part] = gpu.mesh(part, cell)
    with ProcessPoolExecutor(3) as pool:                 # processes: the simplifier keeps its mesh in one global
        low = dict(zip(MAKE, pool.map(thin, *zip(*full.values()), [m[1] for m in MAKE.values()])))
    P, I = low["hive"]                                                                                # nobody sees the back of the wall
    n = shape.unit(np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]]))
    use, I = np.unique(I[(n[:, 2] > -.6) | (P[I].mean(1)[:, 2] > -1.1)], return_inverse=True)
    low["hive"] = P[use], I.reshape(-1, 3)
    out = {}
    total = 0
    for part, (P, I) in low.items():
        c = copies(part, P, I)
        out |= {f"{part}_P": P, f"{part}_I": I, f"{part}_N": smooth_normals(P, I), f"{part}_R": np.array([q[0] for q in c]), f"{part}_t": np.array([q[1] for q in c]),
                f"{part}_J": np.array([q[2] for q in c]), f"{part}_W": np.array([q[3] for q in c])}
        total += len(I) * len(c)
        print(f"{part:9s} {len(full[part][1]):8d} -> {len(I):6d} x{len(c)}", flush=True)
    np.savez(OUT / "body.npz", **out)
    print("triangles", total)


if __name__ == "__main__":
    sys.exit(main())
