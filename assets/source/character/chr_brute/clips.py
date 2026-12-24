"""Every clip of the Brute, as key poses on the solver's control channels.

He is dead weight with a will: the hips start everything, the trunk rolls after them, head, jaw and the arm that is
not his come last (LAG). The coffin never leaves his right fist; its far end ploughs along behind him unless he
swings it. The three clips of the slam run on from pose to pose: SWUNG ends the wind-up, STRUCK ends the blow.
"""
import hashlib
from pathlib import Path

import numpy as np
from scipy.interpolate import CubicSpline, PchipInterpolator

import rig
from build_body import KINDS
from solver import BASE, solve

HERE = Path(__file__).resolve().parent
FPS = 60
LAG = {"sp": .03, "sy": .035, "sr": .035, "cu": .04, "cf": .04, "hp": .06, "hy": .06, "hr": .07, "jw": .08, "fc": .10, "fs": .10, "tc": .10, "wf": .09, "wd": .09, "wt": .08}
THIRD = 2.4                      # everything on the third arm comes this much later still


def _lag(c):
    if c in ("fc_r", "fs_r", "tc_r"):
        return 0.0
    base, s = (c[:-2], c[-2:]) if c[-2:] in ("_l", "_r", "_t") else (c, "")
    if s == "_t" and base in ("hx", "hh", "hz", "ex", "ey", "ez"):
        return .10
    return LAG.get(base, 0.0) * (THIRD if s == "_t" else 1)


def left(**k):
    return {f"{a}_l": v for a, v in k.items()}


def right(**k):
    return {f"{a}_r": v for a, v in k.items()}


def third(**k):
    return {f"{a}_t": v for a, v in k.items()}


def both(**k):
    return {**left(**k), **right(**k)}


WHOLE = ("cd", "cs", "cp", "over", "carry", "hw")      # said outright, not as an offset


def poses(dur, keys, lag=1.0, home=True):
    """keys: [(t, {channel: offset from BASE}), ...]. A channel starts at 0 unless the first pose names it,
    and returns to 0 at the end if home."""
    n = int(round(dur * FPS)) + 1
    t = np.arange(n) / FPS
    out = {}
    for c in {c for _, p in keys for c in p}:
        ks = [(kt, p[c] - (BASE[c] if c in WHOLE else 0)) for kt, p in keys if c in p]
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


def twitch(ch, n, amount=1.0, whole=0):
    """The graft has nerves of its own. whole: a loop's length in seconds."""
    t = np.arange(n) / FPS
    span = whole or (n - 1) / FPS
    env = amount if whole else amount * np.sin(np.pi * t / span)          # one-shots begin and end on their poses
    w = lambda hz, ph: np.sin(2 * np.pi * max(1, round(hz * span)) / span * t + ph) * env  # noqa: E731
    gate = np.clip(np.sin(2 * np.pi * max(1, round(.5 * span)) / span * t + .8), 0, 1) ** 2
    return add(ch, fc_t=9 * w(3.1, 0) * gate + 4 * w(1.3, 1), wf_t=5 * w(2.6, 2) * gate, wd_t=4 * w(1.7, .4), jw=.8 * w(3.7, 1), hr=.4 * w(2.9, 0)), n


# ---- feet ----------------------------------------------------------------------------------------

ANKLE_Z = rig.rest("foot_l")[2]
BALL = rig.rest("ball_l") - rig.rest("foot_l")


def _roll(on, p, q, heel, drag=0.0):
    """(foot pitch, toe bend, ankle height, ankle carried forward) through a step: heel, flat, over the ball, through."""
    n = len(p)
    roll = np.where(on, np.interp(p, [0, .16, .60, 1], [-12, 0, 2, heel]), np.interp(q, [0, .25, .65, 1], [heel, heel * 1.2, 6 + 12 * drag, -12]))
    toe = np.where(on, np.interp(p, [0, .55, 1], [0, 2, heel * .85]), np.interp(q, [0, .3, 1], [heel * .85, 8, 0]))
    smooth = np.hanning(9)[1:-1] / np.hanning(9).sum()
    ring = lambda a: np.r_[(w := np.convolve(np.r_[a[-6:-1], a[:-1], a[:5]], smooth, "same")[5:5 + n - 1]), w[0]]  # noqa: E731
    roll, toe = ring(roll), ring(toe)
    r = np.radians(roll)
    up = np.where(r > 0, BALL[2] * np.sin(r) - BALL[1] * (np.cos(r) - 1), .09 * np.sin(-r))
    fwd = np.where(r > 0, -BALL[1] * np.sin(r) + BALL[2] * (1 - np.cos(r)), 0)
    return roll, toe, up, fwd


def track(s, dur, speed, plant, stance, land, n, lift, heel, width=0.0, out=10.0, drag=0.0):
    """A foot in the body's frame. On the ground it moves back at exactly `speed`: no skating."""
    u = (np.arange(n) / FPS - plant * dur) % dur
    on, swing = u <= stance, dur - stance
    q, p = np.clip((u - stance) / swing, 0, 1), np.clip(u / stance, 0, 1)
    z1, v = land - speed * stance, -speed * swing
    z = np.where(on, land - speed * u, (2 * q**3 - 3 * q**2 + 1) * z1 + (q**3 - 2 * q**2 + q) * v * .5 + (3 * q**2 - 2 * q**3) * land + (q**3 - q**2) * v * .4)
    roll, toe, up, fwd = _roll(on, p, q, heel, drag)
    arc = np.sin(np.pi * q) ** 1.15 * lift * (1 - .2 * q)
    return {f"fz_{s}": z + fwd - ANKLE_Z, f"fh_{s}": np.where(on, 0, arc) + up, f"fp_{s}": roll, f"tb_{s}": toe,
            f"fx_{s}": np.full(n, BASE["fx_l"] + width), f"fy_{s}": np.full(n, out)}


# ---- loops ---------------------------------------------------------------------------------------

def idle():
    """Slow, wet breath. He leans on the coffin, shifts from foot to foot, and looks for something to add to himself."""
    d = 4.4
    ch, n = loop(d, [
        (0.0, dict(py=0, sp=0, ppitch=0, **both(cu=0, cf=0))), (1.0, dict(py=.018, sp=-5, ppitch=-1.5, **both(cu=5, cf=-5))),
        (2.1, dict(py=-.010, sp=2, ppitch=1, **both(cu=-1, cf=2))), (3.2, dict(py=.016, sp=-4.5, ppitch=-1, **both(cu=5, cf=-4))),
        (0.5, dict(px=-.045, proll=2.0, pyaw=3, sr=-3, sy=-3)), (2.6, dict(px=.050, proll=-2.2, pyaw=-3, sr=3, sy=4)),
        (0.3, dict(hy=4, hr=2, hp=0)), (1.2, dict(hy=20, hr=-6, hp=4)), (2.0, dict(hy=16, hr=-4, hp=6)), (2.7, dict(hy=-14, hr=6, hp=-3)), (3.7, dict(hy=-17, hr=5, hp=2)),
        (0.0, dict(jw=-3)), (1.1, dict(jw=7)), (2.2, dict(jw=-5)), (3.3, dict(jw=8)),
        (0.2, left(hx=0, hh=0, hz=0, fc=0, wf=0)), (1.5, left(hx=.03, hh=.03, hz=.04, fc=22, wf=8)), (2.9, left(hx=.05, hh=.01, hz=-.05, fc=-6, wf=-4)),
        (0.4, right(hx=0, hh=0, hz=0)), (2.5, right(hx=.02, hh=.02, hz=.03)),
        (0.6, third(hx=0, hh=0, hz=0, wd=0)), (1.4, third(hx=-.05, hh=.13, hz=.05, wd=-14)), (2.4, third(hx=.03, hh=.05, hz=.07, wd=10)), (3.5, third(hx=.05, hh=-.12, hz=-.05, wd=0)),
    ])
    return twitch(ch, n, 1.0, d)


WALK_SPEED, WALK_DUR = 1.30, 1.30
WALK_FEET = {"l": (.02, .82, .50), "r": (.52, .80, .47)}      # plant, seconds down, ankle z where it lands


def walk():
    """He falls from leg to leg and tows the coffin after him, a tug to every left step."""
    d = WALK_DUR
    P = lambda p: p * d  # noqa: E731
    ch, n = loop(d, [
        (P(.06), dict(px=.03, py=-.050, pyaw=-7, ppitch=4, proll=-1, sp=5, sy=8, sr=2, hp=4, hy=0, hr=2, jw=3)),
        (P(.26), dict(px=.080, py=-.015, pyaw=-1, ppitch=2, proll=-4, sp=2, sy=2, sr=6, hp=0, hy=0, hr=4, jw=6)),
        (P(.48), dict(px=.02, py=-.040, pyaw=6, ppitch=4, proll=0, sp=4, sy=-6, sr=1, hp=3, hy=0, hr=-1, jw=0)),
        (P(.56), dict(px=-.03, py=-.055, pyaw=7, ppitch=5, proll=1, sp=6, sy=-7, sr=-2, hp=4, hy=0, hr=-3, jw=4)),
        (P(.76), dict(px=-.075, py=-.018, pyaw=1, ppitch=2, proll=4, sp=2, sy=-2, sr=-6, hp=0, hy=0, hr=-4, jw=7)),
        (P(.98), dict(px=-.01, py=-.042, pyaw=-6, ppitch=4, proll=0, sp=4, sy=7, sr=-1, hp=3, hy=0, hr=0, jw=1)),
        (P(.06), left(hx=.02, hh=.02, hz=-.34, fc=10, wd=-6, cf=-8)), (P(.32), left(hx=.05, hh=-.03, hz=-.12, fc=4, wd=0, cf=-2)),
        (P(.58), left(hx=-.02, hh=.05, hz=.12, fc=-4, wd=12, cf=8)), (P(.82), left(hx=.05, hh=-.02, hz=-.10, fc=8, wd=4, cf=0)),
        (P(.08), right(hx=.02, hh=.02, hz=-.16, cf=-6)), (P(.40), right(hx=.02, hh=-.02, hz=-.26, cf=-12)), (P(.70), right(hx=.03, hh=.03, hz=-.22, cf=-9)),
        (P(.10), third(hh=-.10, hz=-.10, hx=.02, wd=10)), (P(.60), third(hh=-.02, hz=.10, hx=.05, wd=-6)),
    ])
    ch["carry"] = np.full(n, .35)
    t = 2 * np.pi * np.arange(n) / (n - 1)
    ch["cy"] = 2.5 * np.sin(t - .9)
    for s, (p, st, land) in WALK_FEET.items():
        ch.update(track(s, d, WALK_SPEED, p, st, land, n, .085 if s == "l" else .060, 26, .02, 12 if s == "l" else 16, drag=0 if s == "l" else .8))
    return twitch(ch, n, .7, d)


STRIDE_SPEED, STRIDE_DUR = 3.60, 0.80
STRIDE_FEET = {"l": (.03, .335, .66), "r": (.53, .325, .62)}


def stride():
    """Once he is moving there is no stopping him: long, falling steps, the coffin leaping behind."""
    d = STRIDE_DUR
    P = lambda p: p * d  # noqa: E731
    ch, n = loop(d, [
        (P(.05), dict(px=.02, py=-.110, pz=.02, pyaw=-11, ppitch=12, proll=-2, sp=8, sy=13, sr=3, hp=2, hy=0, hr=3, jw=10)),
        (P(.20), dict(px=.050, py=-.130, pz=.02, pyaw=-5, ppitch=14, proll=-5, sp=11, sy=6, sr=6, hp=6, hy=0, hr=5, jw=16)),
        (P(.43), dict(px=.02, py=-.030, pz=.02, pyaw=7, ppitch=9, proll=-1, sp=4, sy=-8, sr=1, hp=-3, hy=0, hr=0, jw=5)),
        (P(.55), dict(px=-.02, py=-.115, pz=.02, pyaw=11, ppitch=12, proll=2, sp=8, sy=-12, sr=-3, hp=2, hy=0, hr=-3, jw=11)),
        (P(.70), dict(px=-.050, py=-.135, pz=.02, pyaw=5, ppitch=14, proll=5, sp=11, sy=-6, sr=-6, hp=6, hy=0, hr=-5, jw=17)),
        (P(.93), dict(px=-.02, py=-.035, pz=.02, pyaw=-7, ppitch=9, proll=1, sp=4, sy=8, sr=-1, hp=-3, hy=0, hr=0, jw=6)),
        (P(.05), left(hx=.06, hh=.12, hz=-.56, fc=26, wd=-10, cf=-16, cu=6)), (P(.30), left(hx=.10, hh=.02, hz=-.18, fc=10, wd=0, cf=-4, cu=2)),
        (P(.56), left(hx=-.04, hh=.24, hz=.30, fc=-8, wd=16, cf=12, cu=8)), (P(.80), left(hx=.08, hh=.04, hz=-.12, fc=14, wd=4, cf=0, cu=2)),
        (P(.08), right(hx=.05, hh=.06, hz=-.30, cf=-12)), (P(.45), right(hx=.06, hh=.12, hz=-.44, cf=-18)), (P(.72), right(hx=.06, hh=.05, hz=-.38, cf=-15)),
        (P(.10), third(hh=.02, hz=-.16, hx=.06, wd=16, wf=8)), (P(.60), third(hh=.16, hz=.10, hx=.10, wd=-10, wf=-8)),
    ])
    ch["carry"] = np.full(n, .30)
    t = 2 * np.pi * np.arange(n) / (n - 1)
    ch["cy"] = 4 * np.sin(t - .9)
    hop = np.clip(np.sin(2 * t - 2.2), 0, 1) ** 1.5                 # its foot skips off the paving
    ch["cd"], ch["cp"] = 1 - hop, 81 + 0 * t
    for s, (p, st, land) in STRIDE_FEET.items():
        ch.update(track(s, d, STRIDE_SPEED, p, st, land, n, .16, 40, 0, 8))
    return twitch(ch, n, .7, d)


TURN_SPEED, TURN_DUR = 100.0, 0.90                               # degrees a second, to his left


def turn():
    """Round on the spot, to his left: each foot steps along its own arc, the coffin scrapes round after him."""
    d = TURN_DUR
    P = lambda p: p * d  # noqa: E731
    ch, n = loop(d, [
        (P(.05), dict(px=.03, py=-.035, pyaw=4, proll=-3, sy=9, sr=3, sp=3, hp=2, hy=14, hr=-3)), (P(.30), dict(px=.055, py=-.015, pyaw=0, proll=-4, sy=12, sr=5, sp=2, hp=0, hy=16, hr=-2)),
        (P(.55), dict(px=-.03, py=-.040, pyaw=-3, proll=3, sy=8, sr=-3, sp=4, hp=2, hy=13, hr=-5)), (P(.80), dict(px=-.055, py=-.015, pyaw=2, proll=4, sy=10, sr=-5, sp=2, hp=0, hy=15, hr=-4)),
        (P(.10), left(hx=.10, hh=.05, hz=-.10)), (P(.60), left(hx=.06, hh=.02, hz=.02)), (P(.15), right(hx=.05, hh=.02, hz=-.10)), (P(.65), right(hx=.07, hh=.03, hz=-.14)),
        (P(.2), third(hh=.05, hz=.05)), (P(.7), third(hh=-.05, hz=.0)),
    ])
    t = np.arange(n) / FPS
    ch["cy"] = 14 + 4 * np.sin(2 * np.pi * t / d * 1 - .6)
    for s, plant in (("l", .0), ("r", .5)):
        sx, stance = (1 if s == "l" else -1), .56 * d
        u = (t - plant * d) % d
        on = u <= stance
        p, q = np.clip(u / stance, 0, 1), np.clip((u - stance) / (d - stance), 0, 1)
        half = TURN_SPEED * stance / 2
        a = np.radians(np.where(on, half - TURN_SPEED * u, -half + 2 * half * (3 * q**2 - 2 * q**3)))
        roll, toe, up, _ = _roll(on, p * .8, q, 12)
        roll = np.maximum(roll, -4)
        x0, z0 = rig.rest(f"foot_{s}")[0] + sx * .06, ANKLE_Z + .04
        ch.update({f"fx_{s}": sx * (x0 * np.cos(a) + z0 * np.sin(a) - rig.rest(f"foot_{s}")[0]), f"fz_{s}": -x0 * np.sin(a) + z0 * np.cos(a) - ANKLE_Z,
                   f"fh_{s}": np.where(on, 0, np.sin(np.pi * q) * .09) + np.maximum(up, 0) * .8, f"fp_{s}": roll, f"tb_{s}": toe, f"fy_{s}": 10 + sx * np.degrees(a)})
    return twitch(ch, n, .7, d)


# ---- the slam ------------------------------------------------------------------------------------

# The coffin stands over his head: where slam_windup ends and slam begins, to the frame.
SWUNG = dict(px=-.03, py=.055, pz=-.13, pyaw=-10, ppitch=-15, proll=2, sp=-36, sy=-16, sr=4, hp=-6, hy=18, hr=-4, hw=.75, jw=22, carry=.4, cd=0, cp=168, cs=-1, over=1, cy=-4,
             **right(hx=-.06, hh=1.46, hz=.14, ex=.3, ey=0, ez=.8, cu=24, cf=-6, fz=-.26, fh=.0, fp=0, fy=8),
             **left(hx=.10, hh=.88, hz=.24, ex=.2, ey=-.3, cu=14, cf=-4, wf=-14, wd=16, fc=-8, fs=8, fz=.10, fh=.18, fp=16, tb=0),
             **third(hx=.16, hh=.30, hz=.02, wd=-10, fc=-8, fs=8))
# And where it comes down: his whole weight on it, face to the ground.
STRUCK = dict(px=.0, py=-.30, pz=.20, pyaw=6, ppitch=27, proll=-2, sp=27, sy=10, sr=-2, hp=16, hy=-6, hr=4, hw=.35, jw=14, carry=.4, cd=1, cp=276, cs=-1, over=1, cy=0,
              **right(hx=-.10, hh=.12, hz=.58, ex=.3, ey=0, ez=.4, cu=-4, cf=26, fz=-.46, fh=.125, fp=36, tb=34, fy=14),
              **left(hx=.10, hh=.02, hz=.10, ex=.3, ey=.1, cu=4, cf=10, wf=-6, wd=24, fc=2, fs=8, fz=.44, fh=0, fp=0, tb=0),
              **third(hx=.02, hh=-.18, hz=.12, wd=20, fc=6, fs=4))


def slam_windup():
    """He digs in, wrenches the coffin off the ground behind him, and gets it up over his head. There it hangs."""
    d = .95
    ch, n = poses(d, [
        (.20, dict(px=-.05, py=-.140, pz=.03, pyaw=-16, ppitch=9, proll=3, sp=13, sy=-14, sr=-6, hp=4, hy=26, hr=-6, jw=-6, carry=.4, cd=1, cp=72, cy=-4,
                   **right(hx=-.02, hh=.05, hz=-.40, cf=-16, cu=0, ex=.3, ey=0, ez=.5, fz=-.20, fh=0, fp=0), **left(hx=.06, hh=.16, hz=.20, cf=8, fz=.16, fh=0, fp=0), **third(hx=.04, hh=.10, hz=.12))),
        (.34, dict(py=-.110, pz=.02, ppitch=6, sp=6, sy=-20, hp=0, jw=6, cd=.8, cp=92, **right(hh=.24, hz=-.48, hx=-.02, cu=6))),
        (.54, dict(px=-.05, py=.010, pz=-.06, pyaw=-15, ppitch=-6, sp=-18, sy=-22, sr=2, hp=-4, hy=26, hr=-6, jw=18, cd=0, cp=134, cs=1, over=0,
                   **right(hx=-.10, hh=1.02, hz=-.62, cu=20, cf=-14, ez=.8, fz=-.26), **left(hx=.10, hh=.56, hz=.30, cu=10, fz=.13, fh=.02), **third(hx=.14, hh=.24, hz=.06))),
        (.70, dict(py=.045, pz=-.115, ppitch=-13, sp=-32, sy=-18, hp=-6, cd=0, cp=160, cs=-1, over=1, **right(hx=-.08, hh=1.46, hz=-.14, cu=24), **left(hh=.80, fz=.10, fh=.12, fp=18))),
        (.86, dict({k: v for k, v in SWUNG.items() if k not in ("jw", "sp", "cp")}, sp=-39, cp=171, jw=20)),
        (d, SWUNG)], lag=.4, home=False)
    return twitch(ch, n, .8)


def slam():
    """It goes over the top slowly and comes down very fast."""
    d = .30
    ch, n = poses(d, [
        (0, SWUNG),
        (.09, dict(py=.050, pz=-.05, ppitch=-8, sp=-26, sy=-12, cd=0, cp=182, **right(hh=1.42, hz=.34, fz=-.33, fp=12, tb=12, fh=.03), **left(hh=.70, fz=.28, fh=.16, fp=4))),
        (.20, dict(py=-.10, pz=.12, ppitch=12, sp=6, sy=2, cd=0, cp=236, hp=6, **right(hx=-.06, hh=.86, hz=.80, fz=-.42, fp=28, tb=26, fh=.07), **left(hh=.30, hz=.30, fz=.44, fh=.02, fp=-6))),
        (d, STRUCK)], lag=0, home=False)
    return ch, n


def recover():
    """The coffin has bitten into the ground. He hangs on it, hauls it upright, and lets it drop behind him again."""
    d = 1.20
    ch, n = poses(d, [
        (0, STRUCK),
        (.06, dict(STRUCK, py=-.335, sp=30, hp=20, jw=20)),
        (.34, dict(STRUCK, py=-.275, sp=24, hp=6, hr=-6, jw=8, pz=.16)),
        (.52, dict(py=-.140, pz=.02, pyaw=0, ppitch=12, sp=12, sy=0, hp=2, hy=0, jw=16, cd=.4, cp=298, cs=-1, **right(hx=.04, hh=.52, hz=.52, ex=.3, ez=.8, cu=8, cf=8, fz=-.34, fh=.080, fp=20, tb=18), **left(hx=.10, hh=.10, hz=.02, fz=.30))),
        (.70, dict(py=.0, pz=-.05, pyaw=-6, ppitch=0, sp=-10, sy=-8, hp=-2, hy=8, jw=6, cd=0, cp=345, cs=-1, cy=4, **right(hx=.12, hh=1.42, hz=.30, cu=22, cf=0, ez=.8, fz=-.12, fh=.06, fp=8, tb=4), **left(hh=.06, hz=-.02, fz=.18))),
        (.74, dict(cs=-1, **right(hh=1.43, hz=.12))), (.78, dict(cs=1, **right(hh=1.38, hz=-.12))),
        (.89, dict(sp=-4, cd=0, cp=396, cy=8, **right(hx=.12, hh=.98, hz=-.50, cu=14, ez=.8))),
        (1.02, dict(py=-.03, pz=0, ppitch=2, sp=4, sy=-6, hp=2, hy=6, cd=1, cp=425, cs=1, **right(hx=.06, hh=.36, hz=-.38, cu=5, ez=.6, fz=0, fh=0, fp=0, tb=0), **left(hx=.03, hh=.02, fz=.06, fh=.03))),
        (d, {k: (BASE[k] if k in WHOLE else 0) for k in STRUCK} | {"over": 1, "cp": 425})], lag=.3, home=False)
    return twitch(ch, n, .6)


# ---- struck, risen, dead -------------------------------------------------------------------------

def hit():
    """A blow to the chest (the game lays it over whatever he is doing). He barely notices."""
    return poses(.333, [
        (.06, dict(pz=-.03, ppitch=-3, sp=-10, sy=9, sr=4, hp=-14, hy=-12, hr=7, hw=.5, jw=16, **left(hx=.05, hh=.08, hz=.06, cu=6), **third(hx=.05, hh=.10, hz=.05, fc=-10))),
        (.17, dict(pz=-.01, sp=4, sy=-2, hp=6, hy=4, hr=-3, jw=5))], lag=.25)


def stagger():
    """Something got through: he goes back on one leg, the coffin's handle up against him, and folds over it."""
    d = .90
    ch, n = poses(d, [
        (.09, dict(py=-.02, pz=-.12, pyaw=-9, ppitch=-10, proll=3, sp=-24, sy=-12, sr=5, hp=-26, hy=12, hr=10, hw=.3, jw=24,
                   **left(hx=.18, hh=.44, hz=.16, cu=14, wf=-14, wd=8, fc=-8, fs=8, fz=.10, fh=.05, fp=-8), **right(hx=.12, hh=.12, hz=-.04, cu=8, fz=-.10, fh=.07), **third(hx=.14, hh=.34, hz=.10, fc=-10, fs=8))),
        (.24, dict(cy=15, py=-.17, pz=-.24, pyaw=-13, ppitch=-2, proll=5, sp=-10, sy=-8, sr=7, hp=-6, hy=5, hr=12, hw=.4, jw=16, **left(hx=.20, hh=.34, hz=.10, fz=.04, fh=.0, fp=0), **right(hx=.14, hh=.06, hz=-.02, fz=-.36, fh=.02, fp=12, tb=12))),
        (.46, dict(cy=15, py=-.25, pz=-.18, pyaw=-5, ppitch=14, proll=-3, sp=20, sy=6, sr=-4, hp=20, hy=-5, hr=-8, hw=.6, jw=4, **left(hx=.00, hh=.04, hz=.18, cu=2, wf=8, fc=16, fz=.0), **right(hx=.12, hh=.02, hz=.10, fz=-.36, fh=.02, fp=12, tb=12), **third(hx=-.02, hh=-.04, hz=.12, fc=14))),
        (.68, dict(py=-.11, pz=-.07, ppitch=6, sp=8, sy=-2, hp=-4, hy=5, hr=4, jw=10, **right(fz=-.22, fh=.09, fp=16, tb=4))),
        (.81, dict(py=-.045, pz=-.01, sp=2, hp=2, **right(fz=-.02, fh=.015, fp=0, tb=0)))], lag=.6)
    return twitch(ch, n, 1.2)


def rise():
    """The game lifts him out of the ground meanwhile. The coffin comes first, foot upwards; he climbs out under it."""
    d = 1.20
    up = dict(cd=0)
    ch, n = poses(d, [
        (0, dict(up, cp=177, py=-.24, pz=0, ppitch=10, sp=14, sy=-6, hp=20, jw=-8, carry=.4, **right(hx=-.06, hh=.34, hz=.56, ex=.3, ez=.8, cu=6), **left(hx=.10, hh=1.20, hz=.12, cu=20, wf=-10, wd=16, fc=-8, fs=8), **third(hx=.10, hh=.70, hz=.10, fc=-8, fs=8))),
        (.34, dict(up, cp=182, py=-.18, ppitch=4, sp=4, sy=-10, hp=-4, jw=16, **right(hx=-.06, hh=.96, hz=.56, ez=.8, cu=18), **left(hx=.14, hh=1.04, hz=.34, wf=2, wd=30, fc=6), **third(hx=.14, hh=.60, hz=.14))),
        (.60, dict(up, cp=150, py=-.16, pz=.02, ppitch=12, sp=14, sy=-12, hp=-6, jw=20, **right(hx=-.08, hh=1.40, hz=.02, ez=.8, cu=20), **left(hx=.10, hh=.20, hz=.24, cu=8, wf=-10, wd=40, fc=-8, fs=8), **third(hx=.06, hh=.20, hz=.16))),
        (.71, dict(cp=126, **right(hx=-.10, hh=1.08, hz=-.50, ez=.8, cu=16))),
        (.83, dict(cd=.3, cp=94, py=-.20, pz=.02, ppitch=14, sp=16, sy=-8, hp=0, jw=8, **right(hx=-.02, hh=.62, hz=-.42, ez=.7, cu=8), **left(hx=.08, hh=.06, hz=.14))),
        (.96, dict(cd=1, cp=70, py=-.06, ppitch=2, sp=0, sy=-3, hp=-8, jw=24, **right(hx=.02, hh=.12, hz=-.16, cu=2, ez=.2), **left(hx=.10, hh=.10, hz=.02)))], lag=.4)
    return twitch(ch, n, .8)


def death():
    """The stitches give. He drops to his knees, holds himself up by the coffin a moment, and goes down on his face beside it."""
    d = 2.10
    knee = lambda s, z: {f"fz_{s}": z, f"fh_{s}": .0, f"fp_{s}": 72, f"tb_{s}": 50, f"kx_{s}": -.1}  # noqa: E731
    flat = lambda s, z, x: {f"fz_{s}": z, f"fh_{s}": -.03, f"fp_{s}": 88, f"tb_{s}": 0, f"fx_{s}": x, f"fy_{s}": 24, f"kx_{s}": 2.4}  # noqa: E731
    ch, n = poses(d, [
        (.09, dict(py=-.02, pz=-.10, pyaw=8, ppitch=-9, sp=-24, sy=14, sr=5, hp=-28, hy=-10, hr=10, hw=.3, jw=26,
                   **left(hx=.20, hh=.50, hz=.10, cu=16, wf=-14, fc=-8, fs=8), **right(hx=.08, hh=.10, hz=.0, cu=8), **third(hx=.16, hh=.40, hz=.08, fc=-10, fs=8))),
        (.34, dict(py=-.22, pz=-.12, pyaw=10, ppitch=2, proll=4, sp=6, sy=8, sr=8, hp=6, hy=-6, hr=14, hw=.4, jw=16, **left(fz=.0, fh=0, fp=0, tb=0), **right(fz=-.16, fh=.05, fp=22, tb=18))),
        (.72, dict(cy=16, py=-.590, pz=.02, pyaw=7, ppitch=0, proll=-2, sp=14, sy=2, sr=-4, hp=26, hy=4, hr=-10, hw=.4, jw=2, **left(hx=.02, hh=.16, hz=.02, cu=2, wf=10, fc=14), **right(hx=.18, hh=.32, hz=.06, cu=8), **third(hx=-.04, hh=.0, hz=.04, fc=16), **knee("l", -.44), **knee("r", -.54))),
        (.86, dict(py=-.610, ppitch=4, sp=22, hp=32, hr=-12, jw=10)),
        (1.12, dict(py=-.590, pz=.03, pyaw=4, ppitch=3, proll=2, sp=6, sr=5, hp=-6, hy=2, hr=12, hw=.4, jw=24, **knee("l", -.44), **knee("r", -.54), **left(hx=.10, hh=.06, hz=.04), **right(hx=.20, hh=.36, hz=.04))),
        (1.44, dict(cy=20, py=-.78, pz=.32, pyaw=3, ppitch=46, proll=5, sp=2, sy=-6, sr=4, hp=8, hy=18, hr=6, hw=0, jw=14, **left(hx=.20, hh=.18, hz=.42, cu=6, cf=10, wd=26, fc=-6, fs=6), **right(hx=.26, hh=.50, hz=.00, cu=8), **third(hx=.12, hh=-.10, hz=.16), **knee("l", -.46), **knee("r", -.56))),
        (1.60, dict(py=-.900, pz=.42, pyaw=4, ppitch=70, proll=4, sp=-16, sy=-4, sr=3, hp=-8, hy=36, hr=8, hw=0, jw=20, **left(hx=.28, hh=.62, hz=.36, cu=10, cf=4, ey=.6, ez=0, wd=50), **right(hx=.24, hh=.98, hz=-.10, cu=10, cf=-6, ey=.6), **third(hx=.24, hh=.18, hz=.10, ey=.6), **flat("l", -.62, .16), **flat("r", -.70, -.06))),
        (1.72, dict(py=-.870, sp=-21, hp=-14, jw=9)),
        (1.86, dict(py=-.905, pz=.43, pyaw=5, ppitch=72, proll=4, sp=-15, hp=-2, hy=42, hr=10, hw=0, jw=14)),
        (d, dict(cy=22, py=-.907, pz=.43, pyaw=5, ppitch=72, proll=4, sp=-14, sy=-4, sr=3, hp=0, hy=44, hr=11, hw=0, jw=10,
                 **left(hx=.28, hh=.62, hz=.36, cu=10, cf=4, ey=.6, ez=0, wf=0, wd=54, fc=14, fs=2), **right(hx=.24, hh=.98, hz=-.10, cu=10, cf=-6, ey=.6), **third(hx=.24, hh=.18, hz=.10, ey=.6, fc=10, fs=2), **flat("l", -.62, .16), **flat("r", -.70, -.06))),
    ], lag=.5, home=False)
    ch, n = floor(ch, n)
    # Roll onto the chest past the knees. Let the coffin settle beside him and
    # spread the two free arms so neither elbow props the body up.
    settle = np.clip((np.arange(n) / FPS - 1.32) / .28, 0, 1)
    settle = settle * settle * (3 - 2 * settle)
    for channel, change in {"ppitch": 7, "sp": -6, "hp": -8, "hh_l": -.11,
                            "hh_t": -.145, "hh_r": -.04, "ey_l": -.65, "ey_t": -.65,
                            "wd_l": -50, "fc_l": -12, "fh_r": .035}.items():
        ch[channel] = ch.get(channel, BASE[channel]) + change * settle
    # As his weight settles, the ankles unroll and the shins drop.
    relax = np.clip((np.arange(n) / FPS - 1.52) / .40, 0., 1.)
    relax = relax * relax * (3 - 2 * relax)
    ch["py"] -= .022 * relax
    ch["sp"] -= 3 * relax
    ch["hh_l"] -= .010 * relax
    ch["hh_r"] += .045 * relax
    ch["hh_t"] -= .008 * relax
    for side in "lr":
        ch[f"kx_{side}"] += 1.6 * relax
        ch[f"fp_{side}"] += 42 * relax
        ch[f"fy_{side}"] += 26 * relax
        ch[f"fh_{side}"] -= .20 * relax ** 1.5
    return ch, n


def floor(ch, n, sink=.02):
    """Lifts the hips where trunk or head would go through the ground, and hands and feet where those would."""
    b = np.load(rig.OUT / "mesh.npz")
    pick = np.flatnonzero(~b["box"] & (b["kind"] != KINDS.index("cloth")))            # cloth gives, it does not hold him up
    P, J, W = b["P"][pick], b["J"][pick], b["W"][pick]
    main = J[np.arange(len(P)), W.argmax(1)]
    of = lambda *names: np.isin(main, [i for i, m in enumerate(rig.NAMES) if m.startswith(names)])  # noqa: E731
    ends = lambda s, *names: np.isin(main, [i for i, m in enumerate(rig.NAMES) if m.endswith("_" + s) and m.startswith(names)])  # noqa: E731
    parts = {"py": of("pelvis", "spine", "neck", "Head", "clavicle", "shoulder", "upperarm", "hip", "thigh")}
    for s in "lrt":
        parts[f"hh_{s}"] = ends(s, "lowerarm", "hand", "thumb", *rig.FINGERS)
    for s in "lr":
        parts[f"fh_{s}"] = ends(s, "foot", "ball")
    for _ in range(5):
        _, _, R, X = solve(ch, n)
        off = X - np.einsum("tjab,jb->tja", R, rig.REST)
        y = sum(W[:, k] * (np.einsum("tvb,vb->tv", R[:, J[:, k], 1], P) + off[:, J[:, k], 1]) for k in range(4))
        for c, k in parts.items():
            deep = np.maximum(-sink - y[:, k].min(1), 0)
            soft = np.convolve(np.pad(deep, 5, mode="edge"), np.hanning(13)[1:-1] / np.hanning(13).sum(), "valid")
            ch[c] = ch.get(c, np.full(n, BASE[c])) + np.maximum(deep, soft)
    return ch, n


CLIPS = {"idle": idle, "walk": walk, "stride": stride, "turn": turn, "slam_windup": slam_windup, "slam": slam, "recover": recover,
         "hit": hit, "stagger": stagger, "rise": rise, "death": death}
LOOPS = ("idle", "walk", "stride", "turn")
SLAM = ("slam_windup", "slam", "recover")


def solved(name):
    """solver.solve() of a clip, and how many frames; kept in build/brute/clips/ until the motion or, for the fall, his body changes."""
    files = [rig.OUT / "mesh.npz"] * (name == "death") + [HERE / f"{m}.py" for m in ("clips", "solver", "rig")]
    key = hashlib.md5(b"".join(f.read_bytes() for f in files)).hexdigest()[:16]
    kept = rig.OUT / "clips" / f"{name}_{key}.npz"
    if not kept.exists():
        made = solve_clip(name)
        kept.parent.mkdir(exist_ok=True)
        for old in kept.parent.glob(f"{name}_{'[0-9a-f]' * 16}.npz"):
            old.unlink()
        np.savez(kept, *made)
    with np.load(kept) as z:
        return (*(z[f"arr_{k}"] for k in range(4)), int(z["arr_4"]))


def solve_clip(name):
    """The slam is solved in one go and cut up after, or his skirt would jump at the joins."""
    if name not in SLAM:
        ch, n = CLIPS[name]()
        return (*solve(ch, n), n)
    made = [CLIPS[k]() for k in SLAM]
    whole = {c: np.concatenate([np.broadcast_to(ch.get(c, BASE[c]), (n,))[k > 0:] for k, (ch, n) in enumerate(made)]) for c in BASE}
    at = np.cumsum([0] + [n - 1 for _, n in made])
    k = SLAM.index(name)
    return (*(a[at[k]:at[k + 1] + 1] for a in solve(whole, at[-1] + 1)), made[k][1])


if __name__ == "__main__":                      # python clips.py: all of them at once, for check.py and export.py to find
    from concurrent.futures import ProcessPoolExecutor
    with ProcessPoolExecutor(6) as pool:
        list(pool.map(solved, CLIPS))
