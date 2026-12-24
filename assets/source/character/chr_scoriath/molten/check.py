"""Measures every clip on the real body: does the rock stretch, do feet slide, does anything pop,
do wrists and claws work? Prints a table; exits 1 when a limit is broken. `check.py walk run_fwd`: only those."""
import sys

import numpy as np

import clips
import moves
import rig
import solver
from build_body import OUT, PLATE

b = np.load(OUT / "body.npz")
P, I, J, W = b["P"], b["I"], b["J"], b["W"]
rock = I[b["kind"] == PLATE]
rng = np.random.default_rng(0)
rock = rock[rng.permutation(len(rock))[:9000]]
use, inv = np.unique(rock, return_inverse=True)
T = inv.reshape(-1, 3)
E = np.concatenate([T[:, :2], T[:, 1:]])
p0 = P[use]
l0 = np.linalg.norm(p0[E[:, 0]] - p0[E[:, 1]], axis=1)
E, l0 = E[l0 > .012], l0[l0 > .012]
low = rng.permutation(np.flatnonzero(b["vkind"] != 1))[:12000]
bad = []


def skin(ids, R, X):
    t = X - np.einsum("jab,jb->ja", R, rig.REST)
    out = 0
    for k in range(4):
        j = J[ids, k]
        out = out + W[ids, k:k + 1] * (np.einsum("vab,vb->va", R[j], P[ids]) + t[j])
    return out


def angle(A, B):
    c = (np.einsum("...ab,...ab->...", A, B) - 1) / 2
    return np.degrees(np.arccos(np.clip(c, -1, 1)))


def elbow(ch, n, X):
    """How closely an arm points along its own elbow pole (1 = parallel: the elbow has no side and flips)."""
    c = {k: np.broadcast_to(np.asarray(ch.get(k, v), float), (n,)) for k, v in solver.BASE.items()}
    yaw, worst = rig.rot("y", c["pyaw"] + c["sy"]), 0
    for s, sx in (("l", 1), ("r", -1)):
        arm = rig.unit(X[:, rig.INDEX[f"hand_{s}"]] - X[:, rig.INDEX[f"upperarm_{s}"]])
        pole = np.stack([sx * c[f"ex_{s}"], c[f"ey_{s}"], c[f"ez_{s}"]], -1)
        pole = rig.unit((yaw @ pole[..., None])[..., 0])
        worst = max(worst, np.abs((arm * pole).sum(-1)).max())
    return worst


print(f"{'clip':10s} {'stretch':>13s} {'floor':>7s} {'pop deg/f':>18s} {'wrist':>6s} {'claws':>6s} {'seam':>5s} {'slide':>6s} {'elbow':>5s}")
for name, make in {**clips.CLIPS, **moves.CLIPS}.items():
    if sys.argv[1:] and name not in sys.argv[1:]:
        continue
    ch, n = make()
    q, t, R, X = solver.solve(ch, n)
    lo, hi, floor = 9, 0, 9
    for f in np.unique(np.linspace(0, n - 1, 14).astype(int)):
        s = skin(use, R[f], X[f])
        r = np.linalg.norm(s[E[:, 0]] - s[E[:, 1]], axis=1) / l0
        lo, hi = min(lo, np.percentile(r, .2)), max(hi, np.percentile(r, 99.8))
        floor = min(floor, skin(low, R[f], X[f])[:, 1].min())
    L = np.empty_like(R)
    for i, p in enumerate(rig.PARENT):
        L[:, i] = R[:, i] if p < 0 else np.swapaxes(R[:, p], -1, -2) @ R[:, i]
    step = angle(L[1:], L[:-1])
    acc = np.abs(np.diff(step, axis=0))
    w = max(angle(L[:, rig.INDEX[f"hand_{s}"]][:, None], L[None, :, rig.INDEX[f"hand_{s}"]]).max() for s in "lr")
    c = max(angle(L[:, rig.INDEX[f"index_02_{s}"]][:, None], L[None, :, rig.INDEX[f"index_02_{s}"]]).max() for s in "lr")
    seam = angle(R[0], R[-1]).max() if name in clips.LOOPS | moves.LOOPS else np.nan
    slide = np.nan
    spec = {"run_fwd": (clips.RUN_SPEED, {k: v[:2] for k, v in clips.RUN_FEET.items()}, clips.RUN_DUR),
            "walk": (clips.WALK_SPEED, clips.WALK_FEET, clips.WALK_DUR),
            "run_back": (-clips.BACK_SPEED, clips.BACK_FEET, (n - 1) / clips.FPS)}.get(name)
    if spec:
        slide = 0
        for s, (ph, st) in spec[1].items():
            k = [f for f in range(n - 1) if 0 < ((f / clips.FPS) - ph * spec[2]) % spec[2] < st * .9]
            z = X[k, rig.INDEX[f"ball_{s}"], 2] + spec[0] * ((np.array(k) / clips.FPS - ph * spec[2]) % spec[2])
            slide = max(slide, np.ptp(z))
    if name == "wake":  # what he leans on while he gets up stays where he put it
        held = [(f"hand_{s}", on + .04, off - .04) for s, (on, off, _) in clips.WAKE_PLANTS.items()] + [("ball_l", 3.56, 4.9)]
        slide = max(np.ptp(X[int(a * clips.FPS):int(z * clips.FPS), rig.INDEX[j]][:, [0, 2]], axis=0).max() for j, a, z in held)
    pole = elbow(ch, n, X)
    k = np.unravel_index(acc.argmax(), acc.shape)
    print(f"{name:10s} {lo:6.3f}-{hi:6.3f} {floor:7.3f} {step.max():6.1f} (jerk {acc.max():4.1f} {rig.NAMES[k[1]]}@{k[0]/60:.2f}) {w:6.0f} {c:6.0f} {seam:5.2f} {slide:6.3f} {pole:5.2f}")
    if lo < .93 or hi > 1.07:
        bad.append(f"{name}: rock stretches")
    if w < 8 or c < 8:
        bad.append(f"{name}: dead hands")
    if seam > .5 or slide > .06:
        bad.append(f"{name}: seam or sliding feet or hands")
    if pole > .88:
        bad.append(f"{name}: an arm lines up with its elbow pole, the elbow flips")
    if floor < -.12:
        bad.append(f"{name}: {-floor:.2f} m into the ground")
print("\n".join(bad) or "all within limits")
sys.exit(bool(bad))
