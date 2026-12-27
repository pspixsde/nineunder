"""What nobody steers: sacs and belly swing after her, the collar and the jaws' hooks give, spit and bile hang and sway.
Worked out frame by frame from how the joints they hang on move, on top of solver.solve.
"""
import numpy as np
from scipy.ndimage import gaussian_filter1d
from scipy.spatial.transform import Rotation

import rig
from rig import INDEX, NAMES, OFFSET, PARENT

FPS, SUB = 60, 4
FLESH = [(i, 2.6 if n.startswith("sac") else 2.0, .13, .75, .34) for i, n in enumerate(NAMES) if n.startswith(("sac_", "swell_"))]
STIFF = [(INDEX["collar"], 3.2, .16, .55, 5.5), (INDEX["mand_l"], 4.6, .18, .8, 9.0), (INDEX["mand_r"], 4.3, .18, .8, 9.0),
         (INDEX["arm_l_small"], 5.0, .16, .5, 9.0), (INDEX["arm_r_small"], 4.8, .16, .5, 9.0)]


def spring(push, hertz, damp, most):
    """An offset pulled back to nothing while push (per s2) drives it. push: (frames, things, 3)."""
    w, dt = 2 * np.pi * np.asarray(hertz)[:, None], 1 / FPS / SUB
    o, v, out = np.zeros(push.shape[1:]), np.zeros(push.shape[1:]), np.empty_like(push)
    for f in range(len(push)):
        for _ in range(SUB):
            v += (push[f] - w * w * o - 2 * np.asarray(damp)[:, None] * w * v) * dt
            o += v * dt
        out[f] = o
    m = np.asarray(most)[:, None]
    r = np.linalg.norm(out, axis=-1, keepdims=True)
    return out * np.where(r > 1e-9, m * np.tanh(r / m) / np.maximum(r, 1e-9), 1)


def sway(R, X):
    """How flesh, stiff parts and strings differ from where they would be: arrays over the frames of one long take."""
    n = len(X)
    a = np.gradient(np.gradient(gaussian_filter1d(X[:, [k[0] for k in FLESH]], 1.2, axis=0, mode="nearest"), axis=0), axis=0) * FPS ** 2
    flesh = spring(-a * np.array([k[3] for k in FLESH])[:, None], *zip(*[(k[1], k[2]) for k in FLESH]), [k[4] for k in FLESH])
    par = [PARENT[k[0]] for k in STIFF]
    Q = R[:, par]
    w = Rotation.from_matrix((np.concatenate([Q[1:], Q[-1:]]) @ np.swapaxes(Q, -1, -2)).reshape(-1, 3, 3)).as_rotvec().reshape(n, -1, 3) * FPS
    al = np.gradient(gaussian_filter1d(w, 1.5, axis=0, mode="nearest"), axis=0) * FPS
    stiff = np.degrees(spring(-al * np.array([k[3] for k in STIFF])[:, None], *zip(*[(k[1], k[2]) for k in STIFF]), np.radians([k[4] for k in STIFF])))
    # strings: three links each, thrown about by the end they hang on
    J = np.array([[INDEX[f"{s[0]}_{q}"] for q in range(3)] for s in rig.STRINGS])
    L = np.array([s[3] / 3 for s in rig.STRINGS])[:, None, None]
    top = X[:, J[:, 0]]
    p = top[0][:, None] - np.array([0, 1.0, 0]) * L * np.arange(4)[None, :, None]
    old, dirs, dt = p.copy(), np.empty((n, len(J), 3, 3)), 1 / FPS / SUB
    for f in range(n):
        for s in range(SUB):
            t = top[f] if f == 0 else top[f - 1] + (top[f] - top[f - 1]) * (s + 1) / SUB
            p, old = p + (p - old) * (1 - 2.6 * dt) + np.array([0, -14.0, 0]) * dt * dt, p
            p[:, 0] = t
            for _ in range(8):
                for q in range(3):
                    d = p[:, q + 1] - p[:, q]
                    e = d * (1 - L[:, 0] / np.maximum(np.linalg.norm(d, axis=-1, keepdims=True), 1e-9))
                    if q:
                        p[:, q] += e / 2
                    p[:, q + 1] -= e / (2 if q else 1)
        d = p[:, 1:] - p[:, :-1]
        dirs[f] = d / np.linalg.norm(d, axis=-1, keepdims=True)
    return {"flesh": flesh, "stiff": stiff, "dirs": dirs}


def apply(R, X, S, o):
    """-> new R, X, S with what sway found."""
    R, X = R.copy(), X.copy()
    X[:, [k[0] for k in FLESH]] += o["flesh"]
    for k, (i, *_) in enumerate(STIFF):
        T = Rotation.from_rotvec(np.radians(o["stiff"][:, k])).as_matrix()
        R[:, i] = T @ R[:, i]
    for k, s in enumerate(rig.STRINGS):
        for q in range(3):
            j = INDEX[f"{s[0]}_{q}"]
            d = o["dirs"][:, k, q]
            d = d / np.linalg.norm(d, axis=-1, keepdims=True)
            ax = np.cross(np.array([0, -1.0, 0]), d)
            m = np.linalg.norm(ax, axis=1)
            a = np.arctan2(m, -d[:, 1])                                                       # thrown up it still trails: never quite straight up, where it would not know which way to fall
            R[:, j] = Rotation.from_rotvec(ax / np.maximum(m, 1e-9)[:, None] * (2.3 * np.tanh(a / 2.3))[:, None]).as_matrix()
            X[:, j] = X[:, PARENT[j]] + np.einsum("nij,j->ni", R[:, PARENT[j]], OFFSET[j])
    return R, X, S
