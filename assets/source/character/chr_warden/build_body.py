"""Step 1: every piece of the Warden, thinned and skinned -> build/warden/body.npz (bind pose, metres).

Links and rivets are many copies of a few shapes: rep says which triangle of the first copy each triangle repeats,
so that the painter gives all of them the same few patches of texture.
"""
from pathlib import Path

import fast_simplification
import numpy as np
from scipy.spatial import cKDTree

import armour
import clips
import cloth
import gear
import hands
import mesh as m
import rig
from gear import BLADE, IRON, LEATHER, RIVET, STEEL

HERE = Path(__file__).resolve().parent
OUT = HERE.parents[3] / "build" / "warden"
KEEP = {STEEL: .42, LEATHER: .45, BLADE: .85}       # share of the triangles of a big plate that stay
COPIES = {"rivet": 10, "link": 10}


def held():
    """Gauntlets, axe, lantern, in the bind pose: [(points, triangles, material, joint)]."""
    out = []
    for p, i, k, j in hands.hand():
        q = p @ rig.HAND.T + rig.rest("hand_l")
        out += [(q, i, k, j + "_l"), (q * [-1, 1, 1], i[:, ::-1], k, j + "_r")]
    A = clips.axe_frame()
    out += [(*m.place((p, i), A, rig.GRIP["r"]), k, "axe") for p, i, k in gear.axe()]
    out += [(*m.place((p, i), rig.RING_FRAME, rig.GRIP["l"]), k, "ring") for p, i, k in gear.ring()]
    out += [(*m.place((p, i), rig.LAMP_FRAME, rig.LAMP_AT), k, "lantern") for p, i, k in gear.lantern()]
    return out


def thin(P, I, share):
    """Fewer triangles, with the corner normals of the full piece."""
    N = m.corner_normals(P, I)
    V, F = fast_simplification.simplify(P.astype("f4"), I.astype("i4"), 1 - share, agg=2)
    V, F = V.astype(float), F.astype(int)
    a = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]])
    F = F[np.linalg.norm(a, axis=1) > 1e-10]
    fn = m.unit(np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]]))
    fo = m.unit(np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]]))
    full = np.c_[(P[I] * .85 + P[I].mean(1, keepdims=True) * .15).reshape(-1, 3), np.repeat(fo, 3, 0) * .02]
    want = np.c_[(V[F] * .85 + V[F].mean(1, keepdims=True) * .15).reshape(-1, 3), np.repeat(fn, 3, 0) * .02]
    _, k = cKDTree(full).query(want, k=3)
    n = m.unit(N.reshape(-1, 3)[k].sum(1))
    bad = (n * np.repeat(fn, 3, 0)).sum(1) < .35
    n[bad] = np.repeat(fn, 3, 0)[bad]
    return V, F, n.reshape(-1, 3, 3)


def main():
    parts = armour.pieces() + [(*q, None, None) for q in held()]
    for q in (cloth.tabard("f"), cloth.tabard("b")):
        parts.append((*q, None))
    parts.append(cloth.skirt())
    parts += cloth.loose_rings()
    links, unit_tris = len(m.link(.09, .058, .01, 6, 4)[1]), len(m.rivet(.01, 8)[1])
    seen = {"rivet": [], "link": []}
    P, I, N, J, W, UV, kind, piece, rep = [], [], [], [], [], [], [], [], []
    nv = nt = 0
    count = {}
    for p, i, k, j, w, uv in parts:
        what = None
        if k == RIVET and len(i) % unit_tris == 0:
            what, size = "rivet", unit_tris
        elif k == IRON and len(i) == links:
            what, size = "link", links
        if what is None and len(i) > 620 and isinstance(j, str) and k in KEEP:
            p, i, n = thin(p, i, KEEP[k])
        else:
            n = m.corner_normals(p, i, 80 if what == "link" else 70 if k in (gear.FLESH, gear.CLOTH, gear.MAIL) else 62 if k in (IRON, gear.KEY) else 42)
        r = np.arange(len(i)) + nt
        if what:
            for a in range(0, len(i), size):
                first = seen[what]
                if len(first) < COPIES[what]:
                    first.append(nt + a)
                else:
                    r[a:a + size] = first[(a // size * 7 + len(P) * 3) % len(first)] + np.arange(size)
        if isinstance(j, str):
            j, w = np.tile([rig.INDEX[j], 0, 0, 0], (len(p), 1)), np.tile([1.0, 0, 0, 0], (len(p), 1))
        P.append(p), I.append(i + nv), N.append(n), J.append(j), W.append(w), rep.append(r)
        UV.append(np.zeros((len(p), 2)) if uv is None else uv)
        kind.append(np.full(len(i), k)), piece.append(np.full(len(i), len(piece)))
        nv, nt = nv + len(p), nt + len(i)
        count[gear.MATERIALS[k]] = count.get(gear.MATERIALS[k], 0) + len(i)
    P, I, N, J, W, UV, kind, piece, rep = map(np.concatenate, (P, I, N, J, W, UV, kind, piece, rep))
    W = np.where(W < .004, 0, W)
    W /= W.sum(1, keepdims=True)
    J = np.where(W > 0, J, 0)
    assert np.isfinite(P).all() and np.isfinite(N).all()
    OUT.mkdir(parents=True, exist_ok=True)
    np.savez(OUT / "body.npz", P=P, I=I, N=N, J=J, W=W, UV=UV, kind=kind, piece=piece, rep=rep)
    print("vertices", len(P), "triangles", len(I), "unique", int((rep == np.arange(len(I))).sum()), count, "height", round(P[:, 1].max(), 3))


if __name__ == "__main__":
    main()
