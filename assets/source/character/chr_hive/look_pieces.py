"""Clay view of the swarmer's pieces put together. python look_pieces.py out.png [dense]"""
import sys

import numpy as np

import look
import swarmer_body as body
import swarmer_rig as rig
from sculpt import BUILD, normals, rgb

d = np.load(BUILD / "swarmer_pieces.npz")
dense = len(sys.argv) > 2
COL = {"shield": rgb(214, 205, 180), "head": rgb(222, 212, 184), "jaw": rgb(88, 48, 40), "case": rgb(225, 214, 206), "tail": rgb(140, 118, 116), "thorax": rgb(112, 86, 82), "ribs": rgb(110, 84, 70)}


def assemble(open_=0.0):
    out = []
    for piece, joint, R, s, at, m in body.places():
        a, b = ("P", "I") if dense and f"{piece}/P" in d else ("p", "i")
        P, I = d[f"{piece}/{a}"].astype(float), d[f"{piece}/{b}"]
        C = np.broadcast_to(COL.get(piece, rgb(190, 165, 140)) ** 2.2, P.shape).copy()
        if a == "P":
            h = d[f"{piece}/hollow"]
            C *= (1 - .35 * np.clip(h, 0, 1))[:, None]
        N = normals(P, I)
        P, N = P @ R.T + at, N @ np.linalg.inv(R)
        N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
        if open_ and piece == "case":
            piv = np.array(rig.J["case_l"][1])
            Q = body.rot([0, 1, 0], -26 * open_) @ body.rot([1, 0, 0], 52 * open_) @ body.rot([0, 0, 1], -14 * open_)
            P, N = (P - piv) @ Q.T + piv, N @ Q.T
        if m:
            P, N, I = P * [-1, 1, 1], N * [-1, 1, 1], I[:, ::-1]
        out.append({"P": P, "N": N, "I": I, "C": C})
    return out


s = look.Studio(1000, 760)
a, b = assemble(), assemble(1.0)
v = [s.shot(b, 0, 89.5, 1.5, (0, 0, -.03)), s.shot(b, 90, 0, 1.5, (0, -.03, -.03)), s.shot(b, 0, 4, 1.5, (0, -.03, 0)), s.shot(a, 32, 28, 1.4, (0, -.05, 0)),
     s.shot(b, 25, 12, .75, (0, .0, .16)), s.shot(b, 150, 30, 1.2, (0, 0, -.1))]
look.sheet(v, 3).save(sys.argv[1])
