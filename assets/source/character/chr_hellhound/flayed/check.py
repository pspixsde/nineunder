"""Measures every clip on the finished body: do feet slide or sink, does anything pop, do the loops close, do
the clips that follow one another join, does flesh tear? Prints a table; exits 1 when a limit is broken."""
import sys

import numpy as np

import clips
import rig
import solver
from build_body import FLESH, OUT, SKULL

b = np.load(OUT / "body.npz")
P, I, J, W = b["P"], b["I"], b["J"], b["W"]
rng = np.random.default_rng(0)
flesh = I[b["kind"] == FLESH]
flesh = flesh[rng.permutation(len(flesh))[:8000]]
use, inv = np.unique(flesh, return_inverse=True)
T = inv.reshape(-1, 3)
E = np.concatenate([T[:, :2], T[:, 1:]])
l0 = np.linalg.norm(P[use][E[:, 0]] - P[use][E[:, 1]], axis=1)
E, l0 = E[l0 > .012], l0[l0 > .012]
low = rng.permutation(np.unique(I[(b["kind"] == FLESH) | (b["kind"] == SKULL)]))[:12000]
bad = []


def skin(ids, R, X):
    t = X - np.einsum("jab,jb->ja", R, rig.REST)
    return sum(W[ids, k:k + 1] * (np.einsum("vab,vb->va", R[J[ids, k]], P[ids]) + t[J[ids, k]]) for k in range(4))


def angle(A, B):
    return np.degrees(np.arccos(np.clip((np.einsum("...ab,...ab->...", A, B) - 1) / 2, -1, 1)))


def slide(name, n, X):
    """Metres a planted foot moves over the ground, worst foot."""
    t = np.arange(n - 1) / (n - 1)
    dur = (n - 1) / clips.FPS
    worst = 0
    feet, duty, speed = {"gallop": (clips.GALLOP_FEET, clips.GALLOP_DUTY, clips.GALLOP_SPEED), "trot": (clips.TROT_FEET, clips.TROT_DUTY, clips.TROT_SPEED)}[name]
    for leg, on in feet.items():
        s = (t - on) % 1
        k = np.flatnonzero((s > .01) & (s < duty[leg[0]] * .97))
        toe = X[k, rig.INDEX[f"{'front' if leg[0] == 'f' else 'hind'}_toe_{leg[1]}"]]
        z = toe[:, 2] + speed * dur * s[k]
        worst = max(worst, np.ptp(z), np.ptp(toe[:, 1]))
    return worst


ends = {}
print(f"{'clip':8s} {'flesh .5-99.5%':>15s} {'lowest':>7s} {'most deg/frame':>22s} {'jerk':>22s} {'seam':>5s} {'slide':>6s}")
for name, make in clips.CLIPS.items():
    ch, n = make()
    q, t, R, X = solver.solve(ch, n)
    assert np.isfinite(q).all() and np.isfinite(t).all(), name
    lo, hi, floor = 9, 0, 9
    for f in np.unique(np.linspace(0, n - 1, 12).astype(int)):
        s = skin(use, R[f], X[f])
        r = np.linalg.norm(s[E[:, 0]] - s[E[:, 1]], axis=1) / l0
        lo, hi = min(lo, np.percentile(r, .5)), max(hi, np.percentile(r, 99.5))
        floor = min(floor, skin(low, R[f], X[f])[:, 1].min())
    L = np.stack([R[:, i] if p < 0 else np.swapaxes(R[:, p], -1, -2) @ R[:, i] for i, p in enumerate(rig.PARENT)], 1)
    step = angle(L[1:], L[:-1])
    jerk = np.abs(np.diff(step, axis=0))
    a, c = np.unravel_index(step.argmax(), step.shape), np.unravel_index(jerk.argmax(), jerk.shape)
    seam = max(angle(R[0], R[-1]).max(), np.abs(X[0] - X[-1]).max() * 100) if name in clips.LOOPS else np.nan
    sl = slide(name, n, X) if name in ("gallop", "trot") else np.nan
    ends[name] = (R[0], X[0], R[-1], X[-1])
    print(f"{name:8s} {lo:6.2f} - {hi:5.2f}  {floor:7.3f} {step.max():5.1f} {rig.NAMES[a[1]]:>13s}@{a[0]:02d} {jerk.max():5.1f} {rig.NAMES[c[1]]:>13s}@{c[0]:02d} {seam:5.2f} {sl:6.3f}")
    if hi > 2.1 or lo < .35:
        bad.append(f"{name}: flesh tears or folds")
    if floor < {"rise": -9, "death": -.13}.get(name, -.09):   # it climbs out of the ground; a paw is caught under it
        bad.append(f"{name}: {-floor:.2f} m into the ground")
    if seam > .5 or sl > .03:
        bad.append(f"{name}: seam or sliding feet")
    if jerk.max() > 16:
        bad.append(f"{name}: a joint jerks")
for a, c in (("growl", "lunge"), ("lunge", "recover"), ("recover", "idle"), ("rise", "idle"), ("hit", "idle"), ("idle", "growl")):
    d, m = angle(ends[a][2], ends[c][0]).max(), np.abs(ends[a][3] - ends[c][1]).max()
    print(f"{a} -> {c}: {d:.1f} deg, {m * 100:.1f} cm")
    if a in ("growl", "lunge") and (d > 1 or m > .01):
        bad.append(f"{a} does not end where {c} starts")
print("\n".join(bad) or "all within limits")
sys.exit(bool(bad))
