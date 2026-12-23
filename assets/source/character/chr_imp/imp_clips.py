"""Every clip of the Imp but `finished` (finished.py), as key poses on the solver's control channels.

He is starved and sick: the hips lead, the loose spine whips after them, head, jaw and claws are flung
along last (LAG). Under everything runs a tremor (shiver). BASE is the stance clips leave and return to.
"""
import numpy as np
from scipy.interpolate import CubicSpline, PchipInterpolator

import imp_rig as rig
from imp_solver import BASE, solve

FPS = 60
LAG = {"sp": .02, "sy": .025, "sr": .025, "cu": .035, "cf": .035, "hp": .05, "hy": .055, "hr": .06, "jw": .07,
       "hx": .05, "hh": .05, "hz": .05, "ex": .05, "ey": .05, "ez": .05, "wf": .085, "wd": .085, "wt": .07,
       "fc": .11, "fs": .11, "tc": .11}


def _lag(c):
    return LAG.get(c[:-2] if c[-2:] in ("_l", "_r") else c, 0.0)


def both(**k):
    return {f"{a}_{s}": v for a, v in k.items() for s in "lr"}


def left(**k):
    return {f"{a}_l": v for a, v in k.items()}


def right(**k):
    return {f"{a}_r": v for a, v in k.items()}


def poses(dur, keys, lag=1.0, home=True):
    """keys: [(t, {channel: offset from BASE}), ...]. A channel starts at 0 unless the first pose names it,
    and returns to 0 at the end if home."""
    n = int(round(dur * FPS)) + 1
    t = np.arange(n) / FPS
    out = {}
    for c in {c for _, p in keys for c in p}:
        ks = [(kt, p[c]) for kt, p in keys if c in p]
        if ks[0][0] > 0:
            ks.insert(0, (0.0, 0.0))
        if home and ks[-1][0] < dur:
            ks.append((dur, 0.0))
        kt = np.array([k[0] for k in ks], float)
        inner = (kt > 0) & (kt < dur)             # the first and last frames stay exact
        kt[inner] = np.minimum(kt[inner] + _lag(c) * lag, dur - 1e-3 * (len(kt) - np.arange(len(kt)))[inner])
        kt = np.maximum.accumulate(kt + np.arange(len(kt)) * 1e-6)
        v = np.array([k[1] for k in ks], float)
        out[c] = (PchipInterpolator(kt, v)(np.minimum(t, kt[-1])) if len(kt) > 1 else np.full(n, v[0])) + BASE[c]
    return out, n


def loop(dur, keys, lag=1.0):
    """Like poses(), but periodic: closed splines, the drag is a phase shift."""
    n = int(round(dur * FPS)) + 1
    t = np.arange(n) / FPS
    out = {}
    for c in {c for _, p in keys for c in p}:
        ks = sorted((kt, p[c]) for kt, p in keys if c in p)
        if len(ks) == 1:
            out[c] = np.full(n, ks[0][1] + BASE[c])
            continue
        kt = np.array([k[0] for k in ks] + [ks[0][0] + dur])
        v = np.array([k[1] for k in ks] + [ks[0][1]], float)
        out[c] = CubicSpline(kt, v, bc_type="periodic")((t - _lag(c) * lag - kt[0]) % dur + kt[0]) + BASE[c]
    return out, n


def add(ch, **waves):
    for k, v in waves.items():
        ch[k] = ch.get(k, BASE[k]) + v
    return ch


def shiver(ch, n, amount=1.0, whole=0, env=1.0):
    """A sick tremble in head, jaw and claws. whole: a loop's length in seconds (keeps it seamless)."""
    t = np.arange(n) / FPS
    span = whole or (n - 1) / FPS
    w = lambda hz, ph: np.sin(2 * np.pi * max(1, round(hz * span)) / span * t + ph) * amount * env  # noqa: E731
    add(ch, jw=1.6 * w(6.3, 0) + 1.0 * w(9.1, 1), hr=.8 * w(5.2, 2), hy=.6 * w(7.4, .5), hp=.5 * w(6.7, 1.3), sp=.5 * w(4.4, .3),
               fc_l=2.2 * w(5.7, 0), fc_r=2.2 * w(6.6, 2), wf_l=1.2 * w(4.9, 1), wf_r=1.2 * w(5.3, 3), hh_l=.004 * w(5.1, 0), hh_r=.004 * w(6.1, 2))
    return ch, n


def clutch(ch, n, side, weight, at=(.105, .01, .125)):
    """Presses the wrist of `side` to his belly (`at`: from spine_01, metres, x outward) as far as `weight` says."""
    sx = 1.0 if side == "l" else -1.0
    get = lambda c: np.broadcast_to(np.asarray(ch.get(c, BASE[c]), float), (n,))  # noqa: E731
    _, _, R, X = solve(ch, n)
    belly, shoulder = rig.INDEX["spine_01"], rig.INDEX[f"upperarm_{side}"]
    v = X[:, belly] + R[:, belly] @ (np.array(at) * [sx, 1, 1]) - X[:, shoulder]
    turn = np.radians(get("pyaw") + get("sy") * get("carry"))
    x, z = np.cos(turn) * v[:, 0] - np.sin(turn) * v[:, 2], np.sin(turn) * v[:, 0] + np.cos(turn) * v[:, 2]
    for c, to in ((f"hx_{side}", x * sx), (f"hh_{side}", v[:, 1]), (f"hz_{side}", z)):
        ch[c] = get(c) * (1 - weight) + to * weight
    return ch


def track_of(n, *keys):
    """A plain curve through (seconds, value) keys."""
    k = np.array(keys, float)
    return PchipInterpolator(k[:, 0], k[:, 1])(np.clip(np.arange(n) / FPS, k[0, 0], k[-1, 0]))


# ---- feet ----------------------------------------------------------------------------------------

ANKLE_Y, ANKLE_Z = rig.rest("foot_l")[1], rig.rest("foot_l")[2]
BALL = rig.rest("ball_l") - rig.rest("foot_l")


def track(s, dur, speed, plant, stance, land, n, lift, heel, width=0.0, out=8.0, back=False, drag=0.0):
    """A foot in the body's frame. On the ground it moves back at exactly `speed`: no skating."""
    t = np.arange(n) / FPS
    u = (t - plant * dur) % dur
    on = u <= stance
    swing = dur - stance
    q = np.clip((u - stance) / swing, 0, 1)
    p = np.clip(u / stance, 0, 1)
    z1, v = land - speed * stance, -speed * swing
    z = np.where(on, land - speed * u, (2 * q**3 - 3 * q**2 + 1) * z1 + (q**3 - 2 * q**2 + q) * v * .5 + (3 * q**2 - 2 * q**3) * land + (q**3 - q**2) * v * .4)
    if back:
        roll = np.where(on, np.interp(p, [0, .35, .8, 1], [heel, 0, 0, -6]), np.interp(q, [0, .4, 1], [-6, heel * .6, heel]))
        toe = np.where(on, np.interp(p, [0, .35, 1], [heel, 0, 0]), np.interp(q, [0, .5, 1], [0, 0, heel]))
    else:
        roll = np.where(on, np.interp(p, [0, .2, .55, 1], [-10, 0, 3, heel]), np.interp(q, [0, .25, .65, 1], [heel, heel * 1.25, 6 + 14 * drag, -10]))
        toe = np.where(on, np.interp(p, [0, .5, 1], [0, 2, heel * .9]), np.interp(q, [0, .3, 1], [heel * .9, 8, 0]))
    smooth = np.hanning(7)[1:-1] / np.hanning(7).sum()
    ring = lambda a: np.r_[(w := np.convolve(np.r_[a[-6:-1], a[:-1], a[:5]], smooth, "same")[5:5 + n - 1]), w[0]]  # noqa: E731
    roll, toe = ring(roll), ring(toe)
    r = np.radians(roll)
    # rolling over the ball lifts the ankle and carries it forward; over the heel, a little
    up = np.where(r > 0, BALL[2] * np.sin(r) - BALL[1] * (np.cos(r) - 1), .05 * np.sin(-r))
    fwd = np.where(r > 0, -BALL[1] * np.sin(r) - BALL[2] * (1 - np.cos(r)) * -1, 0)
    arc = np.sin(np.pi * q) ** 1.15 * lift * (1 - .2 * q)
    return {f"fz_{s}": z + fwd - ANKLE_Z, f"fh_{s}": np.where(on, 0, arc) + up, f"fp_{s}": roll, f"tb_{s}": toe,
            f"fx_{s}": np.full(n, BASE["fx_l"] + width), f"fy_{s}": np.full(n, out)}


# ---- loops ---------------------------------------------------------------------------------------

def idle():
    """Shallow, hitching breath; weight shifts off a bad leg; the head jerks after sounds; the claws knead."""
    d = 4.0
    keys = [
        (0.0, dict(py=0, sp=0, ppitch=0, **both(cu=0, cf=0))),
        (0.75, dict(py=.014, sp=-5.5, ppitch=-1.5, **both(cu=6, cf=-5))),
        (1.0, dict(py=.009, sp=-3.5, ppitch=-1, **both(cu=4, cf=-3))),      # the breath catches
        (1.25, dict(py=.015, sp=-6, ppitch=-1.5, **both(cu=7, cf=-5))),
        (2.1, dict(py=-.012, sp=2, ppitch=1, **both(cu=-1, cf=2))),
        (2.95, dict(py=.012, sp=-4.5, ppitch=-1, **both(cu=5, cf=-4))),
    ]
    sway = [
        (0.4, dict(px=.028, proll=2.4, pyaw=4, sr=-4, sy=-3)), (1.6, dict(px=.020, proll=1.4, pyaw=2, sr=-2, sy=2)),
        (2.4, dict(px=-.030, proll=-2.6, pyaw=-4, sr=4, sy=4)), (3.4, dict(px=-.016, proll=-1.2, pyaw=-1, sr=2, sy=-2)),
        (0.2, dict(hy=0, hr=0, hp=0)), (0.9, dict(hy=2, hr=3, hp=-3)), (1.08, dict(hy=15, hr=-7, hp=-6)), (1.75, dict(hy=13, hr=-6, hp=-2)),
        (1.95, dict(hy=-3, hr=2, hp=3)), (2.75, dict(hy=-6, hr=5, hp=0)), (2.93, dict(hy=-17, hr=9, hp=-5)), (3.55, dict(hy=-13, hr=6, hp=-1)),
        (0.0, dict(jw=0)), (0.8, dict(jw=9)), (1.15, dict(jw=3)), (2.0, dict(jw=-7)), (2.6, dict(jw=2)), (3.0, dict(jw=11)), (3.5, dict(jw=1)),
    ]
    arms = [
        (0.3, left(hx=.00, hh=.00, hz=.00, wf=0, wd=0, fc=-4, fs=2, tc=0)), (1.2, left(hx=.03, hh=.05, hz=.03, wf=9, wd=-6, fc=16, fs=-1, tc=10)),
        (2.0, left(hx=.05, hh=.02, hz=-.02, wf=-8, wd=6, fc=-12, fs=9, tc=-8)), (3.1, left(hx=.01, hh=.04, hz=.04, wf=6, wd=0, fc=12, fs=0, tc=6)),
        (0.7, right(hx=.04, hh=.06, hz=.02, wf=7, wd=-4, fc=10, fs=0, tc=6)), (1.5, right(hx=.01, hh=.01, hz=-.02, wf=-6, wd=5, fc=-10, fs=8, tc=-6)),
        (2.6, right(hx=.02, hh=.05, hz=.05, wf=10, wd=-8, fc=18, fs=-1, tc=10)), (3.6, right(hx=.03, hh=.01, hz=.00, wf=-3, wd=3, fc=-6, fs=5, tc=-3)),
    ]
    ch, n = loop(d, keys + sway + arms, lag=1.6)
    return shiver(ch, n, 1.0, d)


WALK_SPEED, WALK_DUR = 1.70, 0.85
WALK_FEET = {"l": (.04, .46, .37), "r": (.55, .43, .30)}      # plant, seconds down, ankle z where it lands


def walk():
    """A lurching stalk on one bad leg: he drops onto the left, drags the right through, reels upright."""
    d = WALK_DUR
    P = lambda p: p * d  # noqa: E731
    keys = [
        (P(.04), dict(px=.010, py=-.050, pz=.00, pyaw=-9, ppitch=3, proll=-2, sp=3, sy=10, sr=2, hp=2, hy=0, hr=3, jw=3)),
        (P(.18), dict(px=.040, py=-.072, pz=.01, pyaw=-4, ppitch=6, proll=-6, sp=7, sy=5, sr=7, hp=5, hy=0, hr=6, jw=9)),
        (P(.40), dict(px=.030, py=-.018, pz=.00, pyaw=4, ppitch=1, proll=-3, sp=0, sy=-4, sr=4, hp=-2, hy=0, hr=2, jw=2)),
        (P(.55), dict(px=-.010, py=-.045, pz=.01, pyaw=9, ppitch=3, proll=2, sp=3, sy=-10, sr=-1, hp=1, hy=0, hr=-3, jw=4)),
        (P(.68), dict(px=-.032, py=-.058, pz=.01, pyaw=5, ppitch=5, proll=5, sp=6, sy=-6, sr=-5, hp=3, hy=0, hr=-6, jw=8)),
        (P(.90), dict(px=-.020, py=-.012, pz=.00, pyaw=-4, ppitch=0, proll=2, sp=-1, sy=4, sr=-3, hp=-3, hy=0, hr=-1, jw=0)),
    ]
    arms = [
        (P(.06), {**right(hx=.00, hh=.05, hz=.14, wf=-6, wd=10, fc=-8, fs=6, cf=8), **left(hx=.05, hh=.03, hz=-.20, wf=9, wd=-8, fc=10, fs=0, cf=-8)}),
        (P(.30), {**right(hx=.02, hh=.01, hz=.02, wf=6, wd=0, fc=8, fs=2, cf=2), **left(hx=.03, hh=.00, hz=-.06, wf=4, wd=0, fc=4, fs=3, cf=-2)}),
        (P(.57), {**right(hx=.05, hh=.04, hz=-.18, wf=10, wd=-8, fc=12, fs=0, cf=-7), **left(hx=.00, hh=.07, hz=.16, wf=-8, wd=12, fc=-10, fs=8, cf=9)}),
        (P(.80), {**right(hx=.03, hh=.01, hz=-.04, wf=2, wd=0, fc=2, fs=4, cf=-1), **left(hx=.02, hh=.02, hz=.03, wf=7, wd=2, fc=10, fs=2, cf=2)}),
    ]
    ch, n = loop(d, keys + arms, lag=1.0)
    for s, (p, st, land) in WALK_FEET.items():
        ch.update(track(s, d, WALK_SPEED, p, st, land, n, .085 if s == "l" else .045, 34, out=8 if s == "l" else 20, drag=0 if s == "l" else 1))
    return shiver(ch, n, .8, d)


RUN_SPEED, RUN_DUR = 4.60, 0.60
RUN_FEET = {"l": (.05, .155, .40), "r": (.53, .150, .36)}


def run():
    """Falls forward and never quite lands: chest low, claws raking, jaw flapping open at every stride."""
    d = RUN_DUR
    P = lambda p: p * d  # noqa: E731
    keys = [
        (P(.05), dict(px=.01, py=-.055, pz=.05, pyaw=-13, ppitch=13, proll=-3, sp=8, sy=20, sr=3, hp=2, hy=-4, hr=5, jw=4)),
        (P(.18), dict(px=.02, py=-.120, pz=.04, pyaw=-5, ppitch=18, proll=-6, sp=15, sy=9, sr=6, hp=8, hy=-2, hr=7, jw=16)),
        (P(.36), dict(px=.00, py=.010, pz=.05, pyaw=9, ppitch=10, proll=-1, sp=2, sy=-11, sr=1, hp=-6, hy=2, hr=0, jw=-2)),
        (P(.53), dict(px=-.01, py=-.050, pz=.05, pyaw=13, ppitch=13, proll=3, sp=8, sy=-20, sr=-3, hp=2, hy=4, hr=-5, jw=4)),
        (P(.66), dict(px=-.02, py=-.110, pz=.04, pyaw=5, ppitch=18, proll=6, sp=15, sy=-9, sr=-6, hp=8, hy=2, hr=-7, jw=15)),
        (P(.86), dict(px=.00, py=.015, pz=.05, pyaw=-9, ppitch=10, proll=1, sp=2, sy=11, sr=-1, hp=-6, hy=-2, hr=0, jw=-2)),
    ]
    # each arm is thrown out with the opposite leg, drops and is dragged along behind
    reach, rake, trail, haul = (dict(hx=.01, hh=.19, hz=.25, cu=8, cf=12, wf=2, wd=12, fc=-10, fs=8),
                                dict(hx=.02, hh=.02, hz=.08, cu=2, cf=6, wf=10, wd=0, fc=10, fs=0),
                                dict(hx=.05, hh=.05, hz=-.36, cu=4, cf=-10, wf=14, wd=-10, fc=12, fs=0),
                                dict(hx=.05, hh=.07, hz=-.12, cu=6, cf=0, wf=6, wd=0, fc=4, fs=3))
    arms = [(P((.05 + k * .25 + o) % 1), side(**p)) for side, o in ((right, 0), (left, .48)) for k, p in enumerate((reach, rake, trail, haul))]
    ch, n = loop(d, keys + arms, lag=.8)
    for s, (p, st, land) in RUN_FEET.items():
        ch.update(track(s, d, RUN_SPEED, p, st, land, n, .30 if s == "l" else .26, 48, out=6))
    return shiver(ch, n, .7, d)


BACK_SPEED, BACK_DUR = 2.10, 0.70
BACK_FEET = {"l": (.05, .37, -.34), "r": (.55, .37, -.34)}


def back():
    """Stumbling away from what he fears, face to it: low, one arm half lifted against it, hips swinging."""
    d = BACK_DUR
    P = lambda p: p * d  # noqa: E731
    a = dict(px=.015, py=-.055, pz=-.03, pyaw=8, ppitch=6, proll=3, sp=6, sy=-8, sr=-3, hp=-3, hy=0, hr=-3, jw=8)
    b = dict(px=.030, py=-.090, pz=-.02, pyaw=3, ppitch=9, proll=6, sp=9, sy=-3, sr=-6, hp=0, hy=0, hr=-5, jw=14)
    c = dict(px=.010, py=-.040, pz=-.03, pyaw=-4, ppitch=5, proll=0, sp=4, sy=4, sr=0, hp=-5, hy=0, hr=0, jw=6)
    flip = lambda k: {m: -v if m in ("px", "pyaw", "proll", "sy", "sr", "hy", "hr") else v for m, v in k.items()}  # noqa: E731
    up = dict(hx=.00, hh=.15, hz=.17, cu=5, cf=8, wf=8, wd=10, fc=-6, fs=6)
    low = dict(hx=.03, hh=.03, hz=.02, cu=1, cf=2, wf=6, wd=2, fc=8, fs=0)
    ch, n = loop(d, [(P(.05), a), (P(.20), b), (P(.38), c), (P(.55), flip(a)), (P(.70), flip(b)), (P(.88), flip(c)),
                     (P(.10), {**left(**up), **right(**low)}), (P(.60), {**left(**low), **right(**up)})])
    for s, (p, st, land) in BACK_FEET.items():
        ch.update(track(s, d, -BACK_SPEED, p, st, land, n, .09, 24, width=.03, out=12, back=True))
    return shiver(ch, n, 1.2, d)


SIDE_SPEED = 1.15
SIDE_FEET = {"l": (.05, .36, .20), "r": (.55, .36, .20)}


def sidestep():
    """Shuffle towards +X, still facing the target. Played backwards towards -X."""
    ch, n = back()
    for side, (plant, stance, land) in SIDE_FEET.items():
        step = track(side, BACK_DUR, SIDE_SPEED, plant, stance, land, n, .09, 0)
        sign = 1 if side == "l" else -1
        ch["fx_" + side] = BASE["fx_l"] + .065 + sign * (step["fz_" + side] + ANKLE_Z)
        ch["fz_" + side] = np.full(n, .08 * sign)
        ch["fh_" + side] = step["fh_" + side]
        for key in ("fp", "tb"):
            ch[key + "_" + side] = np.zeros(n)
    return ch, n


# ---- one-shots -----------------------------------------------------------------------------------

# The retch at its furthest: where spit_windup ends and spit begins, to the frame. His right hand holds the belly
# (clutch), the left arm hangs where the lurch has thrown it. Nothing braces him: he is not fighting, he is sick.
RELEASE = dict(py=-.075, pz=.085, ppitch=13, proll=-3, sp=24, sy=5, hp=-6, hy=0, hr=0, hw=.12, jw=26,
               **left(hx=.03, hh=-.01, hz=-.20, cu=4, cf=-4, wf=8, wd=-8, fc=6, fs=4, tc=0, fz=.17, fx=.02),
               **right(cu=5, cf=8, ex=.35, wf=16, wd=-6, fc=14, fs=2, tc=8, fz=-.10, fx=.03, fh=.052, fp=20, tb=18))


def spit_windup():
    """His belly cramps and both hands go to it; he rears back with his throat full, one arm falling loose, and it comes."""
    d = .45
    ch, n = poses(d, [
        (.07, dict(py=-.045, pz=-.03, ppitch=9, sp=15, hp=16, hr=4, jw=-14, **both(cu=7, cf=10, ex=.35, wf=16, wd=-6, fc=16, fs=0, tc=8))),
        (.12, dict(py=-.020, sp=6, hp=5, jw=-8, hr=-3)),
        (.16, dict(py=-.055, sp=17, hp=17, jw=-16, hr=3, **left(cu=6, cf=6, ex=.2, wf=14, wd=-4, fc=14, fs=0, tc=4))),
        (.31, dict(py=.020, pz=-.105, ppitch=-13, proll=2, sp=-29, sy=7, hp=-30, hr=-3, hw=0, jw=4,
                   **left(hx=.05, hh=-.01, hz=-.17, cu=3, cf=-8, ex=0, wf=4, wd=-4, fc=-4, fs=6, tc=-4, fz=.05, fh=.05),
                   **right(cu=8, cf=6, fz=-.09, fx=.03, fh=.0))),
        (.36, dict(py=.012, pz=-.10, ppitch=-13, sp=-30, hp=-31, hw=0, jw=10, **left(hz=-.19, fz=.14, fh=.05), **right(fz=-.10, fh=0, fp=0, tb=0))),
        (d, RELEASE)], lag=.35, home=False)
    clutch(ch, n, "r", track_of(n, (0, 0), (.09, 1), (d, 1)))
    clutch(ch, n, "l", track_of(n, (0, 0), (.09, .9), (.17, .9), (.29, 0), (d, 0)))
    return shiver(ch, n, 1.6, 0, np.sin(np.pi * np.linspace(0, 1, n)))


def spit():
    """It pours out of him; he hangs over it, gagging, the loose arm swinging through, and drags himself back up."""
    d = .40
    ch, n = poses(d, [
        (0, RELEASE),
        (.06, RELEASE),                                    # the head stays behind what leaves it
        (.13, dict(py=-.105, pz=.115, ppitch=18, proll=-4, sp=33, sy=2, hp=-2, hr=5, hw=.12, jw=27, **left(hx=.02, hh=.00, hz=.02, cu=3, cf=4))),
        (.19, dict(py=-.090, pz=.08, ppitch=14, sp=30, hp=2, hr=-5, hw=.4, jw=27, **left(hx=.00, hh=.02, hz=.10, wf=2, wd=2, fz=.17), **right(fz=-.10, fh=.052, fp=20, tb=18))),
        (.29, dict(py=-.030, pz=.02, ppitch=4, sp=9, hp=4, hr=2, jw=6, **left(hx=.01, hh=.01, hz=.03, fc=8, fs=2, fz=.09, fh=.035), **right(cu=3, fc=8, fz=-.02, fh=.05, fp=8, tb=4)))], lag=.35)
    clutch(ch, n, "r", track_of(n, (0, 1), (.20, 1), (d, 0)))
    return shiver(ch, n, 2.0, 0, np.sin(np.pi * np.linspace(0, 1, n)))


def hit():
    """A blow to the chest (the game lays it over whatever he is doing)."""
    return poses(.333, [
        (.05, dict(pz=-.05, ppitch=-7, sp=-20, sy=13, sr=5, hp=-20, hy=-12, hr=8, hw=.2, jw=22, **left(hx=.10, hh=.14, hz=.10, cu=12, cf=-10, fc=-16, fs=10), **right(hx=.16, hh=.10, hz=.06, cu=12, cf=-12, fc=-16, fs=10))),
        (.15, dict(pz=-.02, sp=10, sy=-4, sr=-2, hp=12, hy=5, hr=-4, jw=8, **both(hx=.04, hh=.05, hz=.06, fc=10)))], lag=.3)


def stagger():
    """Knocked off his feet's rhythm: the trunk snaps back, one leg catches him, he folds and gathers."""
    d = .80
    ch, n = poses(d, [
        (.07, dict(py=-.02, pz=-.10, pyaw=-10, ppitch=-15, proll=4, sp=-31, sy=-13, sr=6, hp=-32, hy=10, hr=12, hw=.1, jw=28,
                   **left(hx=.20, hh=.34, hz=.20, cu=20, cf=6, ex=.1, wf=-24, wd=10, fc=-20, fs=14, tc=-12, fz=.05, fh=.03),
                   **right(hx=.28, hh=.22, hz=.02, cu=18, cf=-10, ex=.1, wf=-24, wd=8, fc=-20, fs=14, tc=-12, fz=-.10, fh=.07))),
        (.20, dict(py=-.14, pz=-.20, pyaw=-14, ppitch=-6, proll=6, sp=-14, sy=-8, sr=8, hp=-10, hy=4, hr=14, hw=.2, jw=22,
                   **left(hx=.24, hh=.26, hz=.10, fz=.03, fh=.06, fp=-10), **right(hx=.24, hh=.30, hz=.12, fz=-.40, fh=.03, fx=.06, fp=14, tb=14))),
        (.38, dict(py=-.20, pz=-.15, pyaw=-6, ppitch=16, proll=-3, sp=26, sy=6, sr=-5, hp=24, hy=-5, hr=-10, hw=.5, jw=6,
                   **left(hx=.02, hh=.04, hz=.16, cu=4, cf=14, wf=12, wd=0, fc=16, fs=0, tc=8, fz=.0, fh=0, fp=0), **right(hx=.02, hh=.02, hz=.14, cu=4, cf=14, wf=12, wd=0, fc=16, fs=0, tc=8, fz=-.40, fh=.03, fp=14, tb=14))),
        (.56, dict(py=-.10, pz=-.06, ppitch=8, sp=9, sy=-3, hp=-6, hy=6, hr=5, jw=14, **right(fz=-.22, fh=.08, fp=20, tb=4))),
        (.70, dict(py=-.045, pz=-.01, sp=3, hp=2, hr=-2, **right(fz=-.02, fh=.015, fp=0, tb=0)))], lag=.7)
    return shiver(ch, n, 1.4, 0, np.sin(np.pi * np.linspace(0, 1, n)))


def rise():
    """The game lifts him out of the ground meanwhile. Claws first, then the skull; he hauls the rest up."""
    d = .70
    up = dict(hx=.05, hh=.99, hz=.18, cu=26, cf=6, ex=.1, ey=-.2, ez=.1, wf=-10, wd=20, fc=-22, fs=16, tc=-14)
    ch, n = poses(d, [
        (0, dict(py=-.06, pz=-.02, ppitch=6, sp=16, hp=16, hr=6, jw=-14, sy=8, **left(**up), **right(**{**up, "hh": .85, "hz": .24}), **both(fz=-.08))),
        (.15, dict(py=-.05, sp=-14, ppitch=-4, sy=-10, hp=-30, hr=-6, hw=.3, jw=18, **left(hh=.96, hz=.28, wf=6, wd=34, fc=10, fs=8), **right(hh=1.03, hz=.26, wf=-8, wd=28, fc=-20, fs=16))),
        (.34, dict(py=-.17, pz=.02, ppitch=16, sp=20, sy=6, hp=-14, hr=5, hw=.7, jw=26,
                   **left(hx=.10, hh=.02, hz=.18, cu=12, cf=12, ex=0, ey=.3, wf=-20, wd=44, fc=-12, fs=14, tc=-6), **right(hx=.10, hh=.24, hz=.26, cu=12, cf=12, ex=0, ey=.3, wf=-20, wd=44, fc=-12, fs=14, tc=-6), **both(fz=-.05))),
        (.46, dict(py=-.20, pz=.02, ppitch=18, sp=22, sy=-5, hp=-8, hr=-5, jw=12, **left(hx=.12, hh=-.02, hz=.10), **right(hx=.12, hh=-.03, hz=.16))),
        (.59, dict(py=.005, ppitch=-5, sp=-13, sy=2, hp=-16, hr=3, hw=.6, jw=22, **both(hx=.12, hh=.12, hz=-.04, cu=9, cf=-8, wf=-12, wd=6, fc=-14, fs=10, fz=0)))], lag=.5)
    return shiver(ch, n, 1.6, 0, np.sin(np.pi * np.linspace(0, 1, n)))


def death():
    """The blow turns him half round, his knees give, he clutches at what runs out of him and goes over on his face."""
    d = 1.75
    knee = lambda s, z: {f"fz_{s}": z, f"fh_{s}": -.005, f"fp_{s}": 74, f"tb_{s}": 52, f"kx_{s}": 0}  # noqa: E731
    flat = lambda s, z, x: {f"fz_{s}": z, f"fh_{s}": -.045, f"fp_{s}": 88, f"tb_{s}": 0, f"fx_{s}": x, f"fy_{s}": 24, f"kx_{s}": 2.6}  # noqa: E731
    ch, n = poses(d, [
        (.06, dict(py=-.02, pz=-.08, pyaw=8, ppitch=-14, sp=-30, sy=16, sr=6, hp=-32, hy=-10, hr=10, hw=.1, jw=30,
                   **both(hx=.22, hh=.32, hz=.12, cu=18, cf=-8, wf=-20, wd=8, fc=-20, fs=14, tc=-12))),
        (.22, dict(kx_l=0, kx_r=0, py=-.16, pz=-.10, pyaw=14, ppitch=2, proll=5, sp=8, sy=10, sr=8, hp=6, hy=-6, hr=14, hw=.2, jw=20,
                   **left(fz=.0, fh=0, fp=0, tb=0), **right(fz=-.12, fh=.05, fp=24, tb=20))),
        (.50, dict(py=-.455, pz=.01, pyaw=8, ppitch=3, proll=-2, sp=22, sy=2, sr=-4, hp=32, hy=4, hr=-10, hw=.2, jw=6,
                   **left(hx=-.12, hh=.10, hz=.02, cu=2, cf=16, ex=0, ey=.1, wf=20, wd=-10, fc=18, fs=0, tc=10), **right(hx=-.10, hh=.14, hz=.00, cu=2, cf=16, ex=0, ey=.1, wf=20, wd=-10, fc=18, fs=0, tc=10),
                   **knee("l", -.33), **knee("r", -.43))),
        (.60, dict(py=-.475, ppitch=8, sp=30, hp=38, hr=-13, jw=14)),
        (.80, dict(py=-.460, pz=.03, pyaw=5, ppitch=5, proll=2, sp=12, sr=5, hp=-8, hy=2, hr=12, hw=.2, jw=26, **knee("l", -.33), **knee("r", -.43),
                   **left(hx=-.04, hh=.06, hz=.08), **right(hx=.0, hh=.04, hz=.06))),
        (1.10, dict(py=-.70, pz=.26, pyaw=4, ppitch=52, proll=5, sp=6, sy=-6, sr=4, hp=10, hy=20, hr=6, hw=0, jw=14, dr=0,
                    **left(hx=.14, hh=-.02, hz=.36, cu=6, cf=10, wf=0, wd=30, fc=-6, fs=8, tc=0), **right(hx=.20, hh=.10, hz=.20, cu=8, cf=0, wf=0, wd=20, fc=-6, fs=8, tc=0), **knee("l", -.36), **knee("r", -.46))),
        (1.24, dict(py=-.865, pz=.36, pyaw=5, ppitch=75, proll=4, sp=-14, sy=-4, sr=3, hp=-8, hy=42, hr=8, hw=0, jw=22,
                    **left(hx=.18, hh=.40, hz=.42, cu=10, cf=4, ey=.6, ez=0, wd=62), **right(hx=.34, hh=.40, hz=.10, cu=10, cf=-6, ey=.6, ez=0, wd=62), **flat("l", -.50, .10), **flat("r", -.56, .05))),
        (1.34, dict(py=-.835, sp=-20, hp=-14, jw=10, **left(hh=.45), **right(hh=.45))),
        (1.46, dict(py=-.870, pz=.37, pyaw=6, ppitch=77, proll=4, sp=-13, hp=-2, hy=48, hr=10, hw=0, jw=16, **left(hx=.17, hh=.40, hz=.43, fc=6, fs=4, wd=66), **right(hx=.35, hh=.40, hz=.09, fc=6, fs=4, wd=66))),
        (d, dict(py=-.872, pz=.37, pyaw=6, ppitch=77, proll=4, sp=-12, sy=-4, sr=3, hp=0, hy=50, hr=11, hw=0, jw=10,
                 **left(hx=.17, hh=.40, hz=.43, cu=10, cf=4, wf=0, fc=14, fs=2, tc=6, wd=66), **right(hx=.35, hh=.40, hz=.09, cu=10, cf=-6, wf=0, fc=14, fs=2, tc=6, wd=66), **flat("l", -.50, .10), **flat("r", -.56, .05))),
    ], lag=.5, home=False)
    return floor(*shiver(ch, n, 1.5, 0, np.clip(1.6 - 1.7 * np.linspace(0, 1, n), 0, 1)))


def floor(ch, n, sink=.015):
    """Lifts the hips where trunk or head would go through the ground, and the claws and feet where those would."""
    b = np.load(rig.OUT / "mesh.npz")
    pick = np.random.default_rng(0).permutation(len(b["P"]))[:3500]
    P, J, W = b["P"][pick], b["J"][pick], b["W"][pick]
    main = J[np.arange(len(P)), W.argmax(1)]
    of = lambda *names: np.isin(main, [i for i, m in enumerate(rig.NAMES) if m.startswith(names)])  # noqa: E731
    parts = {"py": of("pelvis", "spine", "neck", "Head", "clavicle", "upperarm", "thigh")}
    for s in "lr":
        parts[f"hh_{s}"] = np.isin(main, [i for i, m in enumerate(rig.NAMES) if m.endswith("_" + s) and m.startswith(("lowerarm", "hand", "thumb", *rig.FINGERS))])
        parts[f"fh_{s}"] = np.isin(main, [i for i, m in enumerate(rig.NAMES) if m.endswith("_" + s) and m.startswith(("foot", "ball"))])
    for _ in range(5):
        _, _, R, X = solve(ch, n)
        off = X - np.einsum("tjab,jb->tja", R, rig.REST)
        y = sum(W[:, k] * (np.einsum("tvb,vb->tv", R[:, J[:, k], 1], P) + off[:, J[:, k], 1]) for k in range(4))
        for c, k in parts.items():
            deep = np.maximum(-sink - y[:, k].min(1), 0)
            soft = np.convolve(np.pad(deep, 5, mode="edge"), np.hanning(13)[1:-1] / np.hanning(13).sum(), "valid")
            ch[c] = ch.get(c, np.full(n, BASE[c])) + np.maximum(deep, soft)
    return ch, n


CLIPS = {"idle": idle, "walk": walk, "run": run, "back": back, "sidestep": sidestep, "spit_windup": spit_windup, "spit": spit, "hit": hit, "stagger": stagger, "rise": rise, "death": death}
LOOPS = ("idle", "walk", "run", "back", "sidestep")
