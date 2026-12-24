"""Measures every clip on the real body: sliding feet, loop seams, jerks, torn skin, him and his coffin through the floor,
the coffin through his trunk, his fist off the bar, and whether the three clips of the slam run on from each other.
Prints a table; exits 1 when a limit is broken."""
import sys

import numpy as np

import clips
import rig

m = np.load(rig.OUT / "mesh.npz")
P, I, J, W = m["P"], m["I"].reshape(-1, 3), m["J"], m["W"]
rng = np.random.default_rng(0)
box = np.flatnonzero(m["box"])[::7]
I = I[~m["box"][I[:, 0]]]
some = I[rng.permutation(len(I))[:9000]]
use, inv = np.unique(some, return_inverse=True)
T = inv.reshape(-1, 3)
E = np.concatenate([T[:, :2], T[:, 1:]])
l0 = np.linalg.norm(P[use][E[:, 0]] - P[use][E[:, 1]], axis=1)
E, l0 = E[l0 > .006], l0[l0 > .006]
solid = ~np.array([n.startswith("skirt") for n in rig.NAMES])[J[use, W[use].argmax(1)]]    # cloth may
whole = solid[E].all(1)
trunk = np.isin(J[use, W[use].argmax(1)], [rig.INDEX[n] for n in ("pelvis", "spine_01", "spine_02", "spine_03", "Head", "neck_01", "thigh_r", "calf_r")])
COF, HAND = rig.INDEX["coffin"], rig.INDEX["hand_r"]
ends = {}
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


GAIT = {"walk": (clips.WALK_SPEED, clips.WALK_FEET), "stride": (clips.STRIDE_SPEED, clips.STRIDE_FEET)}
print(f"{'clip':12s} {'stretch':>13s} {'worst':>6s} {'floor':>7s} {'turn deg/f':>10s}  {'jerk':24s} {'seam':>5s} {'slide':>6s} {'coffin floor':>12s} {'in him %':>8s}")
for name in clips.CLIPS:
    q, t, R, X, n = clips.solved(name)
    lo, hi, torn, floor, low, inside = 9, 0, 0, 9, 9, 0
    ends[name] = (R, X)
    for f in np.unique(np.linspace(0, n - 1, 14).astype(int)):
        s = skin(use, R[f], X[f])
        low = min(low, (P[box] @ R[f][COF].T + X[f][COF] - R[f][COF] @ rig.rest("coffin"))[:, 1].min())
        q = (s[trunk] - X[f][COF]) @ R[f][COF]                   # in the coffin's own space
        half = np.interp(-q[:, 1], [.135, .575, 1.855], [.23, .335, .19])
        inside = max(inside, 100 * float(((np.abs(q[:, 0]) < half) & (np.abs(q[:, 2]) < .20) & (q[:, 1] < -.135) & (q[:, 1] > -1.855)).mean()))
        r = np.linalg.norm(s[E[:, 0]] - s[E[:, 1]], axis=1) / l0
        lo, hi, floor = min(lo, np.percentile(r, 1)), max(hi, np.percentile(r, 99)), min(floor, s[solid, 1].min())
        torn = max(torn, np.percentile(r[whole], 99.9))
    if name == "death":
        # The toes and coffin can touch while his face and free arms float.
        skin_end = skin(use, R[-1], X[-1])
        main = J[use, W[use].argmax(1)]
        for joint in ("Head", "hand_t", "middle_02_l", "foot_l", "foot_r"):
            height = skin_end[main == rig.INDEX[joint], 1].min()
            if height > .04:
                bad.append(f"death: {joint} still {height:.3f} m above the floor")
    L = np.stack([R[:, i] if p < 0 else np.swapaxes(R[:, p], -1, -2) @ R[:, i] for i, p in enumerate(rig.PARENT)], 1)
    step = angle(L[1:], L[:-1])
    acc = np.abs(np.diff(step, axis=0))
    k = np.unravel_index(acc.argmax(), acc.shape)
    seam = angle(R[0], R[-1]).max() if name in clips.LOOPS else np.nan
    slide = np.nan
    if name in GAIT:
        speed, feet = GAIT[name]
        dur, slide = (n - 1) / clips.FPS, 0
        for s, (ph, st, *_) in feet.items():
            u = np.array([((f / clips.FPS) - ph * dur) % dur for f in range(n - 1)])
            on = (u > .02) & (u < st * .9)
            slide = max(slide, np.ptp(X[:-1][on][:, rig.INDEX[f"ball_{s}"], 2] + speed * u[on]))
    print(f"{name:12s} {lo:6.3f}-{hi:6.3f} {torn:6.2f} {floor:7.3f} {step.max():10.1f}  {acc.max():5.1f} {rig.NAMES[k[1]]:11s}@{k[0] / clips.FPS:.2f} {seam:5.2f} {slide:6.3f} {low:12.3f} {inside:8.1f}")
    if hi > 2 or torn > 4:
        bad.append(f"{name}: skin pulled to {hi:.1f} times its length, {torn:.1f} at the worst")
    if seam > .5 or slide > .04:
        bad.append(f"{name}: seam or sliding feet")
    if acc.max() > (18 if name not in ("slam", "recover") else 30):
        bad.append(f"{name}: a joint jerks")
    if floor < (-.07 if name != "death" else -.10):
        bad.append(f"{name}: {-floor:.2f} m into the ground")
    if low < -.05 and name != "rise":
        bad.append(f"{name}: the coffin {-low:.2f} m into the ground")
    if inside > 4:
        bad.append(f"{name}: the coffin goes through him")
    grip = np.linalg.norm(X[:, HAND] + np.einsum("tab,b->ta", R[:, HAND], rig.OFFSET[COF]) - X[:, COF], axis=1).max()
    if grip > .03:
        bad.append(f"{name}: his fist is {grip:.2f} m off the bar")
for a, b in (("slam_windup", "slam"), ("slam", "recover")):
    off, away = angle(ends[a][0][-1], ends[b][0][0]).max(), np.linalg.norm(ends[a][1][-1] - ends[b][1][0], axis=1).max()
    print(f"{a} -> {b}: {off:.2f} deg, {away * 1000:.1f} mm")
    if off > 1 or away > .01:
        bad.append(f"{a} does not end where {b} begins")
print("\n".join(bad) or "all within limits")
sys.exit(bool(bad))
