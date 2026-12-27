"""Measures every clip on the finished body: do pads slide or sink, does anything pop, do the loops close, do the clips
that follow one another join, does flesh tear? Prints a table; exits 1 when a limit is broken."""
import sys

import numpy as np

import clips
import rig
import solver
from field import OUT
from pieces import BODY, CLAW

b = np.load(OUT / "body.npz")
P, I, J, W, kind = b["P"], b["I"], b["J"], b["W"], b["kind"]
rng = np.random.default_rng(0)
flesh = I[kind[I[:, 0]] == BODY]
flesh = flesh[rng.permutation(len(flesh))[:8000]]
use, inv = np.unique(flesh, return_inverse=True)
T = inv.reshape(-1, 3)
E = np.concatenate([T[:, :2], T[:, 1:]])
l0 = np.linalg.norm(P[use][E[:, 0]] - P[use][E[:, 1]], axis=1)
E, l0 = E[l0 > .012], l0[l0 > .012]
own = np.array([m.startswith("tent") or m == "club" for m in rig.NAMES])          # the game keeps the tentacle off the ground
low = np.flatnonzero(((kind == BODY) | (kind == CLAW)) & ~own[J[:, 0]])
low = low[rng.permutation(len(low))[:12000]]
wobble = {rig.INDEX[n] for n in ("belly", "rump", "hump")}
bad = []


def skin(ids, R, X):
    t = X - np.einsum("jab,jb->ja", R, rig.REST)
    return sum(W[ids, k:k + 1] * (np.einsum("vab,vb->va", R[J[ids, k]], P[ids]) + t[J[ids, k]]) for k in range(4))


def angle(A, B):
    return np.degrees(np.arccos(np.clip((np.einsum("...ab,...ab->...", A, B) - 1) / 2, -1, 1)))


def slide(name, n, X):
    """Metres a planted pad moves over the ground, worst pad."""
    t = np.arange(n - 1) / (n - 1)
    dur, worst = (n - 1) / clips.FPS, 0
    feet, duty = (clips.RUN_FEET, clips.RUN_DUTY) if "run" in name else (clips.WALK_FEET, clips.WALK_DUTY)
    for leg, on in feet.items():
        s = (t - on) % 1
        k = np.flatnonzero((s > .01) & (s < duty * .97))
        foot = X[k, rig.INDEX[f"{leg}_foot"]]
        if name == "turn":
            a = np.radians(clips.TURN_DEG) * s[k]
            q = np.stack([foot[:, 0] * np.cos(a) + foot[:, 2] * np.sin(a), -foot[:, 0] * np.sin(a) + foot[:, 2] * np.cos(a)], 1)
            worst = max(worst, np.ptp(q, 0).max())
        else:
            worst = max(worst, np.ptp(foot[:, 2] + clips.SPEED[name] * dur * s[k]), np.ptp(foot[:, 1]))
    return worst


ends = {}
print(f"{'clip':14s} {'flesh .5-99.5%':>15s} {'lowest':>20s} {'most deg/frame':>22s} {'jerk':>22s} {'seam':>5s} {'slide':>6s}")
for name, make in clips.CLIPS.items():
    ch, n = make()
    loop = name in clips.LOOPS
    q, t, R, X = solver.solve(ch, n, loop)
    assert np.isfinite(q).all() and np.isfinite(t).all(), name
    lo, hi, floor = 9, 0, 9
    for f in np.unique(np.linspace(0, n - 1, 10).astype(int)):
        s = skin(use, R[f], X[f])
        r = np.linalg.norm(s[E[:, 0]] - s[E[:, 1]], axis=1) / l0
        lo, hi = min(lo, np.percentile(r, .5)), max(hi, np.percentile(r, 99.5))
        y = skin(low, R[f], X[f])[:, 1]
        if y.min() < floor:
            floor, where = y.min(), rig.NAMES[J[low[y.argmin()], 0]]
    L = np.stack([R[:, i] if p < 0 else np.swapaxes(R[:, p], -1, -2) @ R[:, i] for i, p in enumerate(rig.PARENT)], 1)
    step = angle(L[1:], L[:-1])
    jerk = np.abs(np.diff(step, axis=0))
    a, c = np.unravel_index(step.argmax(), step.shape), np.unravel_index(jerk.argmax(), jerk.shape)
    seam = max(angle(R[0], R[-1]).max(), np.abs(X[0] - X[-1]).max() * 100) if loop else np.nan
    sl = slide(name, n, X) if name in clips.SPEED or name == "turn" else np.nan
    ends[name] = (R[0], X[0], R[-1], X[-1])
    print(f"{name:14s} {lo:6.2f} - {hi:5.2f}  {floor:7.3f} {where:>12s} {step.max():5.1f} {rig.NAMES[a[1]]:>13s}@{a[0]:02d} {jerk.max():5.1f} {rig.NAMES[c[1]]:>13s}@{c[0]:02d} {seam:5.2f} {sl:6.3f}")
    if hi > 2.3 or lo < .35:
        bad.append(f"{name}: flesh tears or folds")
    if name not in ("fall", "let_go") and floor < {"death": -.25, "land": -.16}.get(name, -.10):
        bad.append(f"{name}: {-floor:.2f} m into the ground")
    if seam > .5 or sl > .03:
        bad.append(f"{name}: seam or sliding pads")
    if jerk.max() > 16:
        bad.append(f"{name}: a joint jerks")
STANDS = {"lash_recover": "idle", "sweep_recover": "idle", "claw_recover": "idle", "land": "idle", "stagger": "idle", "cling_recover": "cling_idle"}
for a, c in clips.JOINS + list(STANDS.items()) + [("idle", "lash_windup"), ("cling_idle", "cling_windup"), ("cling_idle", "let_go")]:
    keep = [i for i in range(len(rig.NAMES)) if i not in wobble and rig.PARENT[i] not in wobble and rig.PARENT[rig.PARENT[i]] not in wobble]
    d, m = angle(ends[a][2], ends[c][0])[keep].max(), np.abs(ends[a][3] - ends[c][1])[keep].max()
    print(f"{a} -> {c}: {d:.1f} deg, {m * 100:.1f} cm")
    if (a, c) in clips.JOINS and (d > 1 or m > .015) and c != "fall":
        bad.append(f"{a} does not end where {c} starts")
print("\n".join(bad) or "all within limits")
sys.exit(bool(bad))
