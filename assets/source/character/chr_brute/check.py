"""Measures every clip on the real body: sliding feet, loop seams, jerks, torn skin, him and his coffin through the floor,
the coffin through his trunk, his fist off the bar, how he holds it (from above to drag it, from below to lift it, and
the way his forearm turns between the two), how the blow falls, how the coffin comes back, and whether the three clips of the slam run on.
Prints a table; exits 1 when a limit is broken."""
import sys

import numpy as np

import clips
import coffin
import rig
import solver
from build_body import KINDS

m = np.load(rig.OUT / "mesh.npz")
P, I, J, W = m["P"], m["I"].reshape(-1, 3), m["J"], m["W"]
box = np.flatnonzero(m["box"])[::7]
I = I[~m["box"][I[:, 0]]]
use, inv = np.unique(I, return_inverse=True)
T = inv.reshape(-1, 3)
E = np.concatenate([T[:, :2], T[:, 1:]])
l0 = np.linalg.norm(P[use][E[:, 0]] - P[use][E[:, 1]], axis=1)
E, l0 = E[l0 > .006], l0[l0 > .006]
solid = ~np.array([n.startswith("skirt") for n in rig.NAMES])[J[use, W[use].argmax(1)]] & (m["kind"][use] != KINDS.index("cloth"))    # cloth may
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


GAIT = {"walk": (clips.WALK_SPEED, clips.WALK_FEET), "stride": (clips.STRIDE_SPEED, clips.STRIDE_FEET), "shield_walk": (clips.SHIELD_SPEED, clips.SHIELD_FEET)}
print(f"{'clip':12s} {'stretch':>13s} {'worst':>6s} {'floor':>7s} {'turn deg/f':>10s}  {'jerk':24s} {'seam':>5s} {'slide':>6s} {'coffin floor':>12s} {'in him %':>8s}")
for name in clips.CLIPS:
    q, t, R, X, n = clips.solved(name)
    lo, hi, torn, floor, low, inside = 9, 0, 0, 9, 9, 0
    ends[name] = (R, X)
    for f in np.unique(np.linspace(0, n - 1, 14).astype(int)):
        s = skin(use, R[f], X[f])
        low = min(low, (P[box] @ R[f][COF].T + X[f][COF] - R[f][COF] @ rig.rest("coffin"))[:, 1].min())
        q = (s[trunk] - X[f][COF]) @ R[f][COF]                   # in the coffin's own space
        half = np.interp(-q[:, 1], [coffin.NECK, coffin.NECK + coffin.AT, coffin.NECK + coffin.LONG], [coffin.HEAD, coffin.SHOULDER, coffin.FOOT])
        if name.startswith("shield") and __debug__ and "-v" in sys.argv:
            hit = (np.abs(q[:, 0]) < half) & (np.abs(q[:, 2]) < .20) & (q[:, 1] < -coffin.NECK) & (q[:, 1] > -coffin.NECK - coffin.LONG)
            who, much = np.unique(J[use, W[use].argmax(1)][trunk][hit], return_counts=True)
            print("   ", name, f, {rig.NAMES[a]: int(b) for a, b in zip(who, much)})
        inside = max(inside, 100 * float(((np.abs(q[:, 0]) < half) & (np.abs(q[:, 2]) < .20) & (q[:, 1] < -coffin.NECK) & (q[:, 1] > -coffin.NECK - coffin.LONG)).mean()))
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
    if hi > 2.5 or torn > 4:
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
    off = np.linalg.norm(X[:, HAND] + np.einsum("tab,b->ta", R[:, HAND], solver.HOLD) - X[:, COF], axis=1)
    if name == "slam_windup":                                    # he opens it to turn it over
        if not (off > .03).any() or (off > .03).sum() > .30 * clips.FPS or off[[0, -1]].max() > .005:
            bad.append(f"{name}: he does not let go and take hold again")
    elif off.max() > .005:
        bad.append(f"{name}: his fist is {off.max():.2f} m off the bar")
    palm = R[:, HAND, 1, 0]                                      # how far up it faces
    # On the ground he holds it from above; held up in front the back of his fist is towards him.
    turned = {"idle": -.5, "walk": -.5, "stride": -.5, "turn": -.5, "recover": -.5, "scavenge": -.4, "shield": .05, "shield_walk": .2}
    if palm.max() > turned.get(name, 1):
        bad.append(f"{name}: his palm turns up")
    if name == "slam_windup":
        lift = X[:, COF, 1] > X[0, COF, 1] + .1
        thumb = R[:, HAND, :, 2]                                  # outwards at first, inwards at last; behind him in between
        if palm[lift].min() < .8:
            bad.append("slam_windup: he does not lift it palm up")
        if thumb[np.abs(thumb[:, 0]).argmin(), 2] > -.5:
            bad.append("slam_windup: his forearm turns over the wrong way")
    if name == "recover":                                        # half a circle along the ground, past his right side
        foot = X[:, COF] - R[:, COF, :, 1] * (coffin.NECK + coffin.LONG)
        low_end = np.array([(P[box] @ R[f][COF].T + X[f][COF] - R[f][COF] @ rig.rest("coffin"))[:, 1].min() for f in range(0, n, 3)])
        out = np.degrees(np.unwrap(np.arctan2(-foot[:, 0] + X[:, COF, 0], foot[:, 2] - X[:, COF, 2])))
        arm = X[:, COF] - X[:, rig.INDEX["upperarm_r"]]
        off_line = (np.degrees(np.arctan2(-arm[:, 0], arm[:, 2])) - out + 180) % 360 - 180
        print(f"             the coffin goes round {out[0]:.0f} to {out[-1]:.0f} deg, {np.diff(out).max() * clips.FPS:.0f} a second at most, {low_end.max():.2f} m off the ground at most, {np.abs(off_line).max():.0f} deg off the arm's line")
        if abs(out[-1] - out[0] - 180) > 3 or np.diff(out).min() < -.2 or foot[:, 0].min() > -2:
            bad.append("recover: he does not drag it round in half a circle, clockwise")
        if low_end.max() > .06 or np.abs(off_line).max() > 40:
            bad.append("recover: it leaves the ground, or his arm does not point at it")
    if name == "slam":
        foot = X[:, COF] - R[:, COF, :, 1] * (coffin.NECK + coffin.LONG)
        fast = np.linalg.norm(np.diff(foot, axis=0), axis=1) * clips.FPS
        print(f"             the coffin's foot: {fast[0]:.0f} m/s at first, {fast[-1]:.0f} as it lands, at x {foot[-1, 0]:.2f}, {foot[-1, 1]:.2f} up, {foot[-1, 2]:.2f} m before him")
        if fast[-1] < .8 * fast.max() or (np.diff(fast) < -.12 * fast.max()).any():
            bad.append("slam: it hangs or slows before it lands")
        if abs(foot[-1, 0]) > .15:
            bad.append("slam: it does not land in the middle")
for a, b in (("slam_windup", "slam"), ("slam", "recover"), ("shield_raise", "shield"), ("shield", "shield_lower")):
    off, away = angle(ends[a][0][-1], ends[b][0][0]).max(), np.linalg.norm(ends[a][1][-1] - ends[b][1][0], axis=1).max()
    print(f"{a} -> {b}: {off:.2f} deg, {away * 1000:.1f} mm")
    if off > (1 if "shield" not in a else 12) or away > (.01 if "shield" not in a else .06):    # the shield's clips melt into each other
        bad.append(f"{a} does not end where {b} begins")
# The blow turns the box over and the drag leaves it so: he ends as he stands, but for half a turn of the box about its length.
turned = {n: angle(ends["recover"][0][-1][rig.INDEX[n]], ends["idle"][0][0][rig.INDEX[n]] @ (np.diag([-1, 1, -1]) if n == "coffin" else np.eye(3)))
          for n in ("coffin", "hand_r", "lowerarm_r", "upperarm_r", "pelvis", "foot_l", "foot_r")}
print("recover -> idle:", ", ".join(f"{k} {v:.1f}" for k, v in turned.items()), "deg")
if turned["coffin"] > 2 or max(turned.values()) > 12:
    bad.append("recover does not end where he stands")
print("\n".join(bad) or "all within limits")
sys.exit(bool(bad))
