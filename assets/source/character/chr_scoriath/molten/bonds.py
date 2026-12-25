"""Where the Wardens' chain lies on him when it has caught him: three strands from the ring on his chest, wound tight
round arms and body, written to chr_scoriath_bonds.json for the game (game/src/game_snare_fx.cpp).

  python bonds.py               (after build_body.py and bake.py; again whenever moves.snared changes his arms)

One point per link (kSnareLink in snare.hpp): place and normal in the bind pose, four joints and their weights. The strands
are pulled taut round the body as moves.snared holds it, so between his arm and his chest they span the gap.
"""
import json

import numpy as np
from scipy.spatial import ConvexHull

import moves
import rig
import solver
from build_body import OUT
from preview import skin

LINK, LIFT = .150, .040                    # metres; the middle of the chain lies this far off the rock
POSE = .32                                 # s into the clip: held, not straining
# from the ring: which way round (+1: to his left), how many turns, where it ends on the body's axis (0 at the ring, metres up)
STRANDS = ((1, 1.62, .30), (-1, 1.62, -.07), (1, 1.84, -.34))
JOINTS = {k: v for k, v in rig.INDEX.items() if not k.startswith(("skirt", "tasset", "thigh", "calf", "foot", "ball", "Head", "neck", "thumb", "index", "middle", "ring", "pinky"))}


def hull(p):
    """Convex hull of 2D points, counterclockwise."""
    return p[ConvexHull(p).vertices]


def on_hull(h, d):
    """How far out the hull is from the origin along d, and its normal there."""
    a, b = h, np.roll(h, -1, 0)
    e = b - a
    den = d[0] * e[:, 1] - d[1] * e[:, 0]
    with np.errstate(all="ignore"):
        r = (a[:, 0] * e[:, 1] - a[:, 1] * e[:, 0]) / den
        s = (a[:, 0] * d[1] - a[:, 1] * d[0]) / den
    k = np.flatnonzero((r > 0) & (s > -1e-6) & (s < 1 + 1e-6))
    k = k[np.argmax(r[k])]
    n = np.array([e[k, 1], -e[k, 0]])
    return r[k], n / np.linalg.norm(n)


def build():
    m = np.load(OUT / "mesh.npz")
    P, J, W = m["P"].astype(float), m["J"].astype(int), m["W"].astype(float)
    ch, n = moves.snared()
    _, _, R, X = solver.solve(ch, n)
    f = round(POSE * 60)
    body = np.isin(np.take_along_axis(J, W.argmax(1)[:, None], 1)[:, 0], list(JOINTS.values()))
    S = skin(P, J, W, R[f], X[f], rig.REST)
    up = X[f, rig.INDEX["spine_03"]] - X[f, rig.INDEX["pelvis"]]
    up /= np.linalg.norm(up)
    left = np.cross(up, R[f, rig.INDEX["spine_02"]] @ np.array([0, 0, 1.0]))
    left /= np.linalg.norm(left)
    fwd = np.cross(left, up)
    A = np.stack([left, up, fwd])                                   # rows: his left, along his spine, ahead
    hands = (X[f, rig.INDEX["lowerarm_l"]] + X[f, rig.INDEX["lowerarm_r"]] + X[f, rig.INDEX["upperarm_l"]] + X[f, rig.INDEX["upperarm_r"]]) / 4
    o = X[f, rig.INDEX["spine_03"]] + up * ((hands - X[f, rig.INDEX["spine_03"]]) @ up)
    Q = (S[body] - o) @ A.T
    src = np.flatnonzero(body)

    def around(angle, y):
        near = np.abs(Q[:, 1] - y) < .055
        h = hull(Q[near][:, [0, 2]])
        r, nn = on_hull(h, np.array([np.sin(angle), np.cos(angle)]))
        return np.array([np.sin(angle) * r + nn[0] * LIFT, y, np.cos(angle) * r + nn[1] * LIFT]), np.array([nn[0], 0, nn[1]])

    out, report = [], []
    for k, (way, turns, end) in enumerate(STRANDS):
        t = np.linspace(0, 1, 420)
        # it leaves the ring steeply and is level by the time it is round his arm
        y = end * (1 - np.exp(-5.5 * t * turns)) + np.sin(2 * np.pi * turns * t + k) * .035
        a = way * 2 * np.pi * turns * t
        p, q = map(np.array, zip(*(around(*v) for v in zip(a, y))))
        for _ in range(12):                                          # iron does not follow every edge
            p[1:-1] = p[1:-1] * .5 + (p[:-2] + p[2:]) * .25
            q[1:-1] = q[1:-1] * .5 + (q[:-2] + q[2:]) * .25
        s = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))])
        at = np.arange(.09, s[-1], LINK)                             # from the rim of the ring
        p = np.stack([np.interp(at, s, p[:, i]) for i in range(3)], 1)
        q = np.stack([np.interp(at, s, q[:, i]) for i in range(3)], 1)
        q /= np.linalg.norm(q, axis=1)[:, None]
        weight = np.zeros((len(p), len(rig.NAMES)))
        for i, v in enumerate(p):
            d = np.linalg.norm(Q - v, axis=1)
            near = np.argsort(d)[:160]
            g = np.exp(-((d[near] - d[near[0]]) / .05) ** 2)
            for c in range(4):
                np.add.at(weight[i], J[src[near], c], W[src[near], c] * g)
        weight /= weight.sum(1)[:, None]
        for _ in range(3):
            weight[1:-1] = weight[1:-1] * .5 + (weight[:-2] + weight[2:]) * .25
        rows = []
        for v, nn, w in zip(p, q, weight):
            j = np.argsort(-w)[:4]
            w = w[j] / w[j].sum()
            M = np.tensordot(w, R[f][j], 1)
            T = w @ (X[f][j] - np.einsum("jab,jb->ja", R[f][j], rig.REST[j]))
            bind = np.linalg.solve(M, v @ A + o - T)
            bn = np.linalg.solve(M, nn @ A)
            bn /= np.linalg.norm(bn)
            rows.append([round(float(x), 5) for x in (*bind, *bn)] + [int(x) for x in j] + [round(float(x), 4) for x in w])
        out.append(rows)
        report.append(len(rows))
    return out, report, (P, J, W, R, X)


def place(rows, R, X):
    r = np.array(rows, float)
    j, w = r[:, 6:10].astype(int), r[:, 10:14]
    T = X - np.einsum("jab,jb->ja", R, rig.REST)
    return np.einsum("pk,pkab,pb->pa", w, R[j], r[:, :3]) + np.einsum("pk,pka->pa", w, T[j])


if __name__ == "__main__":
    strands, count, (P, J, W, R, X) = build()
    (OUT.parents[1] / "assets/models/character/chr_scoriath_bonds.json").write_text(
        '{"strands":[\n' + ",\n".join("[" + ",\n ".join(json.dumps(r, separators=(",", ":")) for r in s) + "]" for s in strands) + "\n]}\n")
    gaps = [np.linalg.norm(np.diff(place(s, R[f], X[f]), axis=0), axis=1) for s in strands for f in range(12, 80, 4)]
    print("links", count, f"spacing while he struggles {min(g.min() for g in gaps):.3f}..{max(g.max() for g in gaps):.3f} m")
