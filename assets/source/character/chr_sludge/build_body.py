"""Step 1: the finished body with its weights: build/sludge/body.npz (metres, engine axes).
  python build_body.py [triangles of the flesh]"""
import sys
import time

import fast_simplification
import numpy as np
from scipy import sparse

import pieces
import rig
from field import HI, LO, OUT, Field, boils

FLESH_TRIS = int(sys.argv[1]) if len(sys.argv) > 1 else 84000

# where the soft joints sit in the trunk: middle, and how much more than its share each takes
TRUNK = {"pelvis": ((0, .82, -.46), 0), "spine_1": ((0, 1.02, -.26), 0), "spine_2": ((0, 1.02, .04), 0), "chest": ((0, 1.30, .14), .08),
         "head": ((-.03, 1.82, .34), .02), "jaw": ((-.03, 1.16, .56), -.04), "belly": ((0, .46, .04), 0), "rump": ((0, .76, -.86), 0), "hump": ((.0, 1.74, -.26), -.02)}


def segments():
    """Joint, from, to, thickness: a limb's skin goes with the nearest."""
    out = []
    r = rig.rest
    for leg in rig.LEGS:
        out += [(f"{leg}_hip", r(f"{leg}_hip"), r(f"{leg}_knee"), .19, .16), (f"{leg}_knee", r(f"{leg}_knee"), r(f"{leg}_foot"), .15, .11),
                (f"{leg}_foot", r(f"{leg}_foot"), r(f"{leg}_foot") * [1, .3, 1], .11, .10)]
        sx = 1.0 if leg[1] == "l" else -1.0
        out += [(f"{leg}_toe_{i + 1}", rig.toe(leg[0], i, sx, .13), rig.toe(leg[0], i, sx, rig.TOES[leg[0]][i][1]), .05, .04) for i in range(4)]
    n = rig.TENTACLE_JOINTS
    names = [f"tent_{i}" for i in range(n)] + ["club"]
    for i in range(n):
        rad = lambda t: .165 + (.070 - .165) * t**.6  # noqa: E731
        out.append((names[i], r(names[i]), r(names[i + 1]), rad(i / n), rad((i + 1) / n)))
    way = rig.unit(r("club") - r(names[-2]))
    out.append(("club", r("club"), r("club") + way * .1, .15, .15))
    out += [("arm_shoulder", r("arm_shoulder"), r("arm_upper"), .18, .15), ("arm_upper", r("arm_upper"), r("arm_lower"), .135, .088),
            ("arm_lower", r("arm_lower"), r("arm_hand"), .086, .056), ("arm_hand", r("arm_hand"), r("arm_hand") + [.02, -.08, .07], .05, .05)]
    for i, (a, b, c) in enumerate(rig.FINGERS):
        out += [(f"finger_{i + 1}", np.array(a), np.array(b), .038, .033), (f"finger_{i + 1}_tip", np.array(b), np.array(c), .030, .012)]
    return out


def flesh_weights(field, P, I):
    n, J = len(P), len(rig.NAMES)
    best, who = np.full(n, 9.0), np.zeros(n, int)
    for name, a, b, ra, rb in segments():
        ab = b - a
        h = np.clip(((P - a) @ ab) / max(ab @ ab, 1e-9), 0, 1)
        d = np.linalg.norm(P - a - h[:, None] * ab, axis=1) - (ra + (rb - ra) * h)
        k = d < best
        best[k], who[k] = d[k], rig.INDEX[name]
    g = field.at(P, "Flesh f=flesh(p);o0=vec4(bulk(p),maw(p),f.mouth,f.limb);", plain=True)
    c = np.array([v[0] for v in TRUNK.values()])
    near = np.linalg.norm(P[:, None] - c[None], axis=2) - np.array([v[1] for v in TRUNK.values()])
    core = np.array([rig.INDEX[k] for k in TRUNK])[near.argmin(1)]
    in_trunk = g[:, 0] < best + .045
    who = np.where(in_trunk, core, who)
    W = np.zeros((n, J), "f4")
    W[np.arange(n), who] = 1
    # its lips and what is stretched between them
    lips = in_trunk & (g[:, 1] < .09) & (P[:, 2] > .30)
    up = np.clip((P[:, 1] - 1.27) / .40, 0, 1)
    up = up * up * (3 - 2 * up)
    W[lips] = 0
    W[lips, rig.INDEX["head"]], W[lips, rig.INDEX["jaw"]] = up[lips], 1 - up[lips]
    deep = in_trunk & (g[:, 1] < .09) & (P[:, 2] <= .30)
    W[deep] = 0
    W[deep, rig.INDEX["chest"]] = 1

    # let the weights run into each other over the skin: far on the trunk, a little at the toes
    E = np.concatenate([I[:, [0, 1]], I[:, [1, 2]], I[:, [2, 0]]])
    A = sparse.coo_matrix((np.ones(len(E)), (E[:, 0], E[:, 1])), (n, n)).tocsr()
    A = ((A + A.T) > 0).astype("f4")
    A = sparse.diags(1 / np.maximum(np.asarray(A.sum(1)).ravel(), 1)) @ A
    soft = {}
    X = W.copy()
    for k in range(1, 91):
        X = .4 * X + .6 * (A @ X)
        if k in (5, 24, 90):
            soft[k] = X.copy()
    small = np.array(["toe" in m or "finger" in m or m in ("club", "arm_hand") for m in rig.NAMES])
    limb = np.array([m[:2] in rig.LEGS or m.startswith(("tent", "arm")) for m in rig.NAMES]) & ~small
    fine = np.clip(soft[24][:, small].sum(1) * 1.6, 0, 1)[:, None]
    mid = np.clip(soft[24][:, limb].sum(1) * 1.3, 0, 1)[:, None] * (1 - fine)
    return fine * soft[5] + mid * soft[24] + (1 - fine - mid) * soft[90]


def main():
    t0 = time.time()
    OUT.mkdir(parents=True, exist_ok=True)
    f = Field()
    print("boils", len(boils(f)))
    np.save(OUT / "lumps.npy", f.lumps)
    P, I = f.surface(LO, HI, .0068)
    # only the biggest piece: no crumbs hanging in the air
    A = sparse.coo_matrix((np.ones(len(I) * 2), (np.r_[I[:, 0], I[:, 1]], np.r_[I[:, 1], I[:, 2]])), (len(P), len(P)))
    _, part = sparse.csgraph.connected_components(A, directed=False)
    I = I[part[I[:, 0]] == np.bincount(part).argmax()]
    use, I = np.unique(I, return_inverse=True)
    P, I = P[use], I.reshape(-1, 3)
    full = len(I)
    P, I = fast_simplification.simplify(P.astype("f4"), I.astype("i4"), target_count=FLESH_TRIS, agg=4)
    P, I = P.astype(float), I.astype(np.int64)
    area = np.linalg.norm(np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]]), axis=1)
    I = I[area > 1e-10]
    print("flesh", full, "->", len(I), "tris", round(time.time() - t0, 1), "s", flush=True)
    W = flesh_weights(f, P, I)
    kind, along = [np.zeros(len(P), int)], [np.zeros(len(P))]
    Ps, Is, Ws, at = [P], [I], [W], len(P)
    for k, p, i, u, w in pieces.everything(f):
        x = np.zeros((len(p), len(rig.NAMES)), "f4")
        for name, v in w.items():
            x[:, rig.INDEX[name]] = v
        Ps.append(p), Is.append(i + at), Ws.append(x), kind.append(np.full(len(p), k)), along.append(u)
        at += len(p)
    P, I, W, kind, along = np.vstack(Ps), np.vstack(Is), np.vstack(Ws), np.concatenate(kind), np.concatenate(along)
    J4 = np.argsort(-W, axis=1)[:, :4]
    W4 = np.take_along_axis(W, J4, 1)
    W4[W4 < .02] = 0
    W4 /= W4.sum(1, keepdims=True)
    np.savez(OUT / "body.npz", P=P, I=I, J=J4, W=W4, kind=kind, along=along)
    print("body", len(P), "verts", len(I), "tris", {k: int((kind[I[:, 0]] == k).sum()) for k in range(6)}, round(time.time() - t0, 1), "s")


if __name__ == "__main__":
    main()
