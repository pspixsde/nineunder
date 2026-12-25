"""Measures every clip on the finished body: do feet slide or sink, does anything pop, do the loops close, do the
clips that follow one another join, and does he cut through himself? Prints a table; exits 1 when a limit is broken.

  python check.py [clip,clip]
"""
import functools
import sys
from concurrent.futures import ProcessPoolExecutor

import numpy as np
from scipy.spatial import cKDTree

import clips
import rig
from build_body import OUT
from gear import LEATHER, STEEL
from rig import INDEX, NAMES

EVERY = 3                          # frames between two looks at the skin
HANGS = np.array([n in ("ring", "lantern") or n.startswith(("cloth", "chain", "kr")) for n in NAMES])


def _first_triangle(I, count):
    t = np.zeros(count, int)
    t[I[::-1].reshape(-1)] = np.repeat(np.arange(len(I))[::-1], 3)
    return t


@functools.lru_cache(1)
def _parts():
    """Bind-space points of the parts that must not cut through one another: a few of each are enough."""
    q = np.load(OUT / "mesh.npz")
    P, N, J, W = q["P"], q["N"], q["J"], q["W"]
    main = np.array(NAMES)[J[np.arange(len(J)), W.argmax(1)]]
    rng = np.random.default_rng(0)
    # the back of a plate faces his bones: a point outside the plate would look buried to it
    bones = [(NAMES[i], rig.REST[p], rig.REST[i]) for i, p in enumerate(rig.PARENT) if p >= 0 and not HANGS[i] and NAMES[i].startswith(("spine", "chest", "neck", "head", "upperarm", "forearm", "hand_", "thigh", "shin", "foot"))]
    near, away = np.full(len(P), 9.0), np.zeros_like(P)
    trunk = np.isin(main, ["pelvis", "spine", "chest"])
    for name, a, b in bones:
        d = P - a - np.clip((P - a) @ (b - a) / max((b - a) @ (b - a), 1e-9), 0, 1)[:, None] * (b - a)
        r = np.linalg.norm(d, axis=1)
        k = (r < near) & (~trunk | name.startswith(("spine", "chest", "neck")))
        near[k], away[k] = r[k], d[k] / np.maximum(r[k], 1e-9)[:, None]
    back = ((N * away).sum(1) < -.2) & np.isin(q["kind"][_first_triangle(q["I"], len(P))], (STEEL, LEATHER))

    def pick(names, count, far=None):
        i = np.flatnonzero(np.isin(main, names) & ~back)
        if far is not None:
            i = i[np.linalg.norm(P[i] - far[0], axis=1) > far[1]]
        return i if len(i) <= count else rng.choice(i, count, replace=False)

    arm = {s: [n for n in NAMES if n.endswith(f"_{s}") and n.startswith(("forearm", "hand", "index", "middle", "ring_", "pinky", "thumb"))] for s in "lr"}
    solid = [n for n, h in zip(NAMES, HANGS) if not h and n != "axe"]
    parts = {"axe": pick(["axe"], 1500, (rig.GRIP["r"], .30)), "lamp": pick(["lantern"], 900), "fore_l": pick(["forearm_l"], 700), "fore_r": pick(["forearm_r"], 700),
             "paul": pick(["pauldron_l", "pauldron_r"], 900), "head": pick(["head", "jaw"], 3000), "trunk": pick(["pelvis", "spine", "chest", "tasset_l", "tasset_r"], 9000),
             "no_r": pick([n for n in solid if n not in arm["r"]], 22000), "no_l": pick([n for n in solid if n not in arm["l"]], 22000), "sole": pick([n for n in solid], 9000)}
    use, where = np.unique(np.concatenate(list(parts.values())), return_inverse=True)
    ends = np.cumsum([len(i) for i in parts.values()])[:-1]
    return P[use], N[use], J[use], W[use], dict(zip(parts, np.split(where, ends)))


def _skin(P, N, J, W, ids, R, X):
    t = X - np.einsum("jab,jb->ja", R, rig.REST)
    p = sum(W[ids, k:k + 1] * (np.einsum("vab,vb->va", R[J[ids, k]], P[ids]) + t[J[ids, k]]) for k in range(4))
    n = sum(W[ids, k:k + 1] * np.einsum("vab,vb->va", R[J[ids, k]], N[ids]) for k in range(4))
    return p, n


def _inside(a, body):
    """How deep the deepest points of a lie behind the skin of body (the mean of the worst five)."""
    p, n = body
    d, i = cKDTree(p).query(a, k=4, distance_upper_bound=.16)
    ok = np.isfinite(d).all(1)
    if not ok.any():
        return 0.0
    v = a[ok][:, None] - p[i[ok]]
    s = np.einsum("vka,vka->vk", v, n[i[ok]])
    deep = np.where((s < 0).all(1), -s.max(1), 0)
    return float(np.sort(deep)[-5:].mean())


def _angle(A, B):
    return np.degrees(np.arccos(np.clip((np.einsum("...ab,...ab->...", A, B) - 1) / 2, -1, 1)))


def measure(name):
    R, X = clips.solved(name)
    n = len(R)
    out = {"n": n, "finite": bool(np.isfinite(R).all() and np.isfinite(X).all()), "ends": (R[0], X[0], R[-1], X[-1])}
    P, N, J, W, part = _parts()
    pairs = {"axe-body": ("axe", "no_r"), "lamp-body": ("lamp", "no_l"), "axe-lamp": ("axe", "lamp"), "fore_l-trunk": ("fore_l", "trunk"), "fore_r-trunk": ("fore_r", "trunk"), "shoulder-head": ("paul", "head")}
    deep = {k: (0.0, 0) for k in pairs}
    low = {k: (9.0, 0) for k in ("sole", "axe", "lamp")}
    for f in range(0, n, EVERY):
        at = {k: _skin(P, N, J, W, i, R[f], X[f]) for k, i in part.items()}
        for k, (a, b) in pairs.items():
            deep[k] = max(deep[k], (_inside(at[a][0], at[b]), f))
        for k in low:
            low[k] = min(low[k], (float(at[k][0][:, 1].min()), f))
    out["deep"], out["low"] = deep, low
    L = np.stack([R[:, i] if p < 0 else np.swapaxes(R[:, p], -1, -2) @ R[:, i] for i, p in enumerate(rig.PARENT)], 1)
    step = _angle(L[1:], L[:-1])
    jerk = np.abs(np.diff(step, axis=0))
    for k, m in (("body", ~HANGS), ("hang", HANGS)):
        a = np.unravel_index((jerk * m).argmax(), jerk.shape)
        out[k] = (float((step * m).max()), float(jerk[a]), NAMES[a[1]], int(a[0]))
    out["seam"] = max(_angle(R[0], R[-1]).max(), np.abs(X[0] - X[-1]).max() * 100) if name in clips.LOOPS else 0.0
    # a ball of the foot that is down stays where it is (in a gait: goes back at the walking speed)
    slip = 0.0
    for s in "lr":
        ball = rig.rest(f"toe_{s}") * [1, 0, 1]                    # the point of the sole it rolls over
        toe = X[:, INDEX[f"foot_{s}"]] + R[:, INDEX[f"foot_{s}"]] @ (ball - rig.rest(f"foot_{s}"))
        down = toe[:, 1] < .0015
        v = np.diff(toe, axis=0) * clips.FPS + [0, 0, clips.SPEED.get(name, 0.0)]
        v[:, 2] += np.diff(clips.gone(name, n)) * clips.FPS
        k = np.convolve(down, np.ones(4), "full")[3:-1] > 3.5          # down for four frames running: v[1:-1]
        k = np.concatenate([[False], k[:len(v) - 1]])
        if name != "turn" and k.any():
            slip = max(slip, float(np.linalg.norm(v[k][:, [0, 2]], axis=1).max()))
    out["slip"] = slip
    return name, out


JOBS = 4
LIMIT = {"axe-body": .065, "lamp-body": .065, "axe-lamp": .03, "fore_l-trunk": .06, "fore_r-trunk": .06, "shoulder-head": .04}

JERK = {"chop": 45, "sweep": 22, "kick": 22}          # six frames from the top into the stone; as fast across; the boot

if __name__ == "__main__":
    names = sys.argv[1].split(",") if len(sys.argv) > 1 else list(clips.CLIPS)
    with ProcessPoolExecutor(JOBS) as pool:
        got = dict(pool.map(measure, names))
    bad = []
    print(f"{'clip':16s}{'sec':>5s}{'low':>7s}{'axe':>7s}{'lamp':>7s}{'slip':>6s}{'seam':>6s}  {'body jerk':22s}{'hang jerk':24s}" + "".join(f"{k:>16s}" for k in LIMIT))
    for name in names:
        o = got[name]
        print(f"{name:16s}{(o['n'] - 1) / 60:5.2f}{o['low']['sole'][0]:7.3f}{o['low']['axe'][0]:7.3f}{o['low']['lamp'][0]:7.3f}{o['slip']:6.2f}{o['seam']:6.2f}  "
              f"{o['body'][1]:5.1f} {o['body'][2][:11]:>11s}@{o['body'][3]:<3d}{o['hang'][1]:5.1f} {o['hang'][2][:12]:>12s}@{o['hang'][3]:<3d} " + "".join(f"{o['deep'][k][0]:10.3f}@{o['deep'][k][1] / 60:<5.2f}" for k in LIMIT))
        if not o["finite"]:
            bad.append(f"{name}: not finite")
        if o["seam"] > .5:
            bad.append(f"{name}: the loop does not close")
        if o["slip"] > (.25 if name == "death" else .12):
            bad.append(f"{name}: a planted foot slides {o['slip']:.2f} m/s")
        if o["body"][1] > JERK.get(name, 16):
            bad.append(f"{name}: {o['body'][2]} jerks")
        for k, m in (("sole", -.03 if name != "death" else -.06), ("axe", -.03 if name not in ("chop", "chop_recover") else -.30), ("lamp", -.03 if name != "death" else -.06)):
            if o["low"][k][0] < m:
                bad.append(f"{name}: {k} {-o['low'][k][0]:.2f} m into the ground at {o['low'][k][1] / 60:.2f}")
        bad += [f"{name}: {k} {o['deep'][k][0]:.2f} m at {o['deep'][k][1] / 60:.2f}" for k, m in LIMIT.items() if o["deep"][k][0] > (.10 if (name, k) == ("sweep", "axe-body") else m)]   # two frames of the butt past his belly, at full speed
    for a, c in clips.JOINS:
        if a in got and c in got:
            A, C = got[a]["ends"], got[c]["ends"]
            who = ~HANGS if c in clips.MELTS else np.ones(len(NAMES), bool)
            d, m = _angle(A[2], C[0])[who].max(), np.abs(A[3] - C[1])[who].max()
            if d > 1.5 or m > (.02 if c in clips.MELTS else .01):
                bad.append(f"{a} does not end where {c} starts: {d:.1f} deg, {m * 100:.1f} cm")
    print("\n".join(bad) or "all within limits")
    sys.exit(bool(bad))
