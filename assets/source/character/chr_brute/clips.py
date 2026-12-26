"""Every clip of the Brute, as key poses on the solver's control channels.

He is dead weight with a will: the hips start everything, the trunk rolls after them, head, jaw and the arm that is
not his come last (LAG). The coffin never leaves his right fist; its far end ploughs along behind him unless he
swings it. He drags it with the palm down, from above; to lift it he turns to his right and takes it from below. The
three clips of the slam run on from pose to pose: SWUNG ends the wind-up, STRUCK ends the blow.
"""
import hashlib
from pathlib import Path

import numpy as np
from scipy.interpolate import CubicSpline, PchipInterpolator

import rig
from build_body import KINDS
from solver import BASE, floor_angle, solve

HERE = Path(__file__).resolve().parent
FPS = 60
LAG = {"sp": .03, "sy": .035, "sr": .035, "cu": .04, "cf": .04, "hp": .06, "hy": .06, "hr": .07, "jw": .08, "fc": .10, "fs": .10, "tc": .10, "wf": .09, "wd": .09, "wt": .08}
THIRD = 2.4                      # everything on the third arm comes this much later still


def _lag(c):
    if c in ("fc_r", "fs_r", "tc_r", "gr_r", "we_r", "gx_r", "gy_r", "gz_r"):
        return 0.0
    base, s = (c[:-2], c[-2:]) if c[-2:] in ("_l", "_r", "_t") else (c, "")
    if s == "_t" and base in ("hx", "hh", "hz", "ex", "ey", "ez"):
        return .10
    return LAG.get(base, 0.0) * (THIRD if s == "_t" else 1)


def left(**k):
    return {f"{a}_l": v for a, v in k.items()}


def right(also=None, **k):
    return {f"{a}_r": v for a, v in ((also or {}) | k).items()}


def third(**k):
    return {f"{a}_t": v for a, v in k.items()}


def both(**k):
    return {**left(**k), **right(**k)}


WHOLE = ("cd", "cs", "cp", "over", "carry", "hw", "bw", "bx", "by", "bz")      # said outright, not as an offset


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
        (P(.08), right(hx=.03, hh=.02, hz=.02, cf=-6, we=4)), (P(.40), right(hx=.03, hh=-.02, hz=-.07, cf=-12, we=-3)), (P(.70), right(hx=.04, hh=.03, hz=-.04, cf=-9, we=0)),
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
        (P(.08), right(hx=.06, hh=.08, hz=-.04, cf=-12, we=5)), (P(.45), right(hx=.07, hh=.10, hz=-.14, cf=-18, we=-4)), (P(.72), right(hx=.07, hh=.08, hz=-.10, cf=-15, we=1)),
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
        (P(.10), left(hx=.10, hh=.05, hz=-.10)), (P(.60), left(hx=.06, hh=.02, hz=.02)), (P(.15), right(hx=.05, hh=.02, hz=.0)), (P(.65), right(hx=.07, hh=.03, hz=-.04)),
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

# Where the bar is while he stands, in the world: the slam is keyed there, so that the coffin does not slide when he turns.
HOME = solve({}, 1)[3][0, rig.INDEX["coffin"]]


def bar(x, y, z):
    return dict(bw=1, bx=x, by=y, bz=z)


def off_home(x, y, z):
    return bar(*(HOME + [x, y, z]))


BELOW = dict(gr=180, fc=0, tc=0, gx=0, gy=0, gz=0)        # his fist, palm up, shut
ABOVE = dict(gr=0, fc=0, tc=0, gx=0, gy=0, gz=0)


def elbow(yaw, x, y, z):
    """The right elbow points that way in the world, while his chest is turned by yaw. While he turns it stays behind his
    back and then drops under the arm: that is what lets the palm come up."""
    a = np.radians(yaw)
    return dict(ex=-(x * np.cos(a) - z * np.sin(a)) - BASE["ex_r"], ey=y - BASE["ey_r"], ez=x * np.sin(a) + z * np.cos(a) - BASE["ez_r"])


# The coffin is off the ground, out behind his right shoulder: where slam_windup ends and slam begins, to the frame.
# He is still lifting: nothing hangs in the air.
SWUNG = dict(px=-.07, py=.02, pz=-.13, pyaw=-31, ppitch=-9, proll=-3, sp=-24, sy=-38, sr=-7, hp=-2, hy=56, hr=-5, hw=.8, jw=20, carry=.4, cd=0, cp=88, cs=1, over=0, cy=44,
             **bar(-.94, 1.80, -.88),
             **right(BELOW | elbow(-69, .15, -1, .15), we=-50, cu=20, cf=-12, fz=-.30, fx=.06, fh=0, fp=0, fy=26, tb=0),
             **left(hx=.14, hh=.70, hz=.30, ex=.2, ey=-.3, cu=12, cf=4, wf=-14, wd=16, fc=-8, fs=8, fz=.12, fh=.10, fp=10, tb=0),
             **third(hx=.14, hh=.26, hz=.06, wd=-10, fc=-8, fs=8))
STRUCK_BAR = np.array([-.10, .33, 1.32])
ARM = 1.0                              # from his shoulder to the bar, all but straight
# And where it comes down: right before him, his whole weight on it, face to the ground.
STRUCK = dict(px=.0, py=-.30, pz=.20, pyaw=10, ppitch=27, proll=-2, sp=27, sy=17, sr=-2, hp=16, hy=-6, hr=4, hw=.35, jw=14, carry=.4, cd=1, cp=276, cs=-1, over=1, cy=0,
              **bar(*STRUCK_BAR),
              **right(BELOW | elbow(27, -.7, -.7, -.3), we=-20, cu=-4, cf=26, fz=-.46, fx=.02, fh=.125, fp=36, tb=34, fy=14),
              **left(hx=.10, hh=.02, hz=.10, ex=.3, ey=.1, cu=4, cf=10, wf=-6, wd=24, fc=2, fs=8, fz=.44, fh=0, fp=0, tb=0),
              **third(hx=.02, hh=-.18, hz=.12, wd=20, fc=6, fs=4))


def slam_windup():
    """He turns to his right, lets go of the bar, and his forearm turns over, clockwise: he has it again from below before
    it is down. Then he heaves, slowly, and the coffin comes off the ground."""
    d = 1.20
    ch, n = poses(d, [
        (0, dict(carry=.4, cy=0, cp=60, cd=1, cs=1, over=0, hw=.9, **off_home(0, 0, 0), **right(ABOVE, ex=0, ey=0, ez=0, we=0))),
        (.13, dict(px=-.02, py=-.03, pyaw=-9, sp=3, sy=-9, hy=18, hr=-3, jw=-4, **off_home(0, .01, 0), **right(ABOVE | elbow(-18, .2, .2, -.8), we=0, fz=-.06, fh=.05, fy=6), **left(hx=.03, hh=.06, hz=.08))),
        (.22, dict(px=-.04, py=-.03, pyaw=-17, ppitch=2, sp=5, sy=-21, sr=3, hy=36, hr=-6, **off_home(0, -.01, 0), cy=3, **right(elbow(-38, .6, .2, -.6), fc=-62, tc=-95, gr=12, gx=-.03, gy=.05, gz=.03, we=-14, fz=-.20, fx=.04, fh=.02, fy=16))),
        (.31, dict(px=-.06, py=-.05, pyaw=-23, ppitch=3, sp=5, sy=-31, sr=5, hy=43, jw=6, **off_home(-.01, -.07, 0), cy=6, **right(elbow(-54, 1, .1, -.1), fc=-78, tc=-100, gr=92, gx=-.07, gy=.04, gz=.10, we=-36, fz=-.28, fx=.06, fh=0, fy=24))),
        (.40, dict(px=-.07, py=-.12, pyaw=-26, ppitch=6, sp=8, sy=-35, sr=7, hy=42, hp=-4, jw=10, **off_home(-.05, -.16, 0), cy=9, **right(elbow(-61, .9, -.2, .5), fc=-62, tc=-80, gr=172, gx=-.02, gy=-.06, gz=.07, we=-60))),
        (.48, dict(px=-.08, py=-.20, pyaw=-27, ppitch=8, sp=10, sy=-36, sr=8, hy=42, jw=-6, **off_home(-.07, -.22, -.02), cy=12, cd=1, cp=62, **right(BELOW | elbow(-63, .7, -.3, .8), we=-64, cu=-6, cf=-8), **left(hx=.08, hh=.14, hz=.16, cu=2, fz=.06, fh=0, fp=0), **third(hx=.05, hh=.10, hz=.12))),
        (.60, dict(px=-.08, py=-.19, pyaw=-28, ppitch=6, sp=8, sy=-37, sr=6, hy=46, hp=2, jw=2, **off_home(-.10, -.13, -.08), cy=17, cd=1, cp=64, **right(elbow(-65, .6, -.4, .8), we=-62, cu=2))),
        (.84, dict(px=-.10, py=-.12, pz=-.08, pyaw=-30, ppitch=-1, proll=-3, sp=-6, sy=-39, sr=-2, hy=55, hp=0, jw=12, **bar(-.90, 1.28, -.52), cy=28, cd=.35, cp=72, **right(elbow(-69, .4, -.8, .6), we=-56, cu=10, cf=-10), **left(hx=.12, hh=.42, hz=.26, cu=8, fz=.10, fh=.0, fp=0), **third(hx=.10, hh=.20, hz=.10))),
        (1.04, dict(px=-.09, py=-.03, pz=-.12, pyaw=-31, ppitch=-7, sp=-18, sy=-40, sr=-6, hy=56, jw=17, **bar(-.94, 1.58, -.74), cy=38, cd=0, cp=78, **right(elbow(-71, .25, -1, .35), we=-52, cu=16), **left(hh=.60, fh=.03, fp=8))),
        (d, SWUNG)], lag=.4, home=False)
    return twitch(ch, n, .8)


def slam():
    """And then it is there. The hips go first, the chest is torn round after them, and the coffin comes over his
    shoulder faster and faster until the ground stops it."""
    d = .20
    ch, n = poses(d, [
        (0, SWUNG),
        (.055, dict(px=-.05, py=.05, pz=-.08, pyaw=-17, ppitch=-7, sp=-24, sy=-34, sr=-6, hy=42, **bar(-.96, 2.20, -.66), cd=0, cp=112, cy=38, **right(elbow(-51, -.35, -.9, .3), fz=-.32, fp=8, tb=8, fh=.02, fy=20, we=-36), **left(hh=.62, fz=.24, fh=.17, fp=0))),
        (.105, dict(px=-.02, py=.05, pz=.02, pyaw=-4, ppitch=0, sp=-16, sy=-14, sr=-2, hy=18, **bar(-.76, 2.50, .06), cd=0, cp=158, cy=18, **right(elbow(-18, -1, -.3, .4), fz=-.37, fp=18, tb=16, fh=.045, we=-24), **left(hh=.40, hz=.26, fz=.38, fh=.12, fp=-6))),
        (.155, dict(py=-.09, pz=.13, pyaw=3, ppitch=14, sp=8, sy=2, sr=0, hy=2, hp=6, **bar(-.46, 1.78, 1.00), cd=0, cp=214, cy=5, **right(elbow(8, -1, -.3, .2), fz=-.42, fp=28, tb=26, fh=.08, we=-16), **left(hh=.16, hz=.16, fz=.44, fh=.0, fp=0))),
        (d, STRUCK)], lag=0, home=False)
    return ch, n


SWEEP = (.16, 1.12)                    # recover: when the coffin starts round, and when it lies behind him


def recover():
    """The coffin has bitten into the ground, and there it stays: he keeps his grip on the bar, turns to his right and drags it
    round in half a circle, from before him past his right side to behind him. His arm and the coffin are the radius, his
    shoulder is the middle. The blow has turned the box over and nothing turns it back: it ends on its other face, which
    is half a turn round its own length from where the other clips have it (EnemyAnimator keeps count)."""
    d = 1.20
    ch, n = poses(d, [
        (0, STRUCK),
        (.05, dict(STRUCK, py=-.335, sp=31, hp=21, jw=20)),
        (.14, dict(STRUCK, py=-.31, sp=28, hp=12, jw=6)),
        (.30, dict(px=-.01, py=-.29, pz=.13, pyaw=2, ppitch=22, proll=0, sp=24, sy=-2, sr=4, hp=2, hy=2, hr=-4, hw=.5, jw=10, **right(we=-14, cu=-4, cf=18, fz=-.46, fx=.02, fh=.125, fp=36, tb=34, fy=16), **left(hx=.12, hh=.06, hz=.16, fz=.44, fh=0, fp=0))),
        (.48, dict(px=-.02, py=-.27, pz=.06, pyaw=-9, ppitch=16, proll=2, sp=18, sy=-20, sr=9, hp=0, hy=14, hr=-6, jw=16, **right(we=-6, cu=-6, cf=4, fz=-.36, fx=.05, fh=.10, fp=26, tb=14, fy=22), **left(hx=.18, hh=.14, hz=.24, wf=-8, fz=.44), **third(hx=.06, hh=.02, hz=.16))),
        (.62, dict(px=-.03, py=-.25, pz=.00, pyaw=-17, ppitch=12, proll=3, sp=14, sy=-32, sr=11, hp=0, hy=26, hr=-6, jw=18, **right(we=0, cu=-6, cf=-8, fz=-.16, fx=.08, fh=.0, fp=0, tb=0, fy=28), **left(hx=.20, hh=.18, hz=.26, wf=-10, fz=.44, fh=0, fp=0), **third(hx=.09, hh=.08, hz=.16))),
        (.80, dict(px=-.04, py=-.17, pz=-.03, pyaw=-18, ppitch=8, proll=2, sp=10, sy=-34, sr=8, hp=0, hy=36, hr=-4, jw=12, **right(we=0, cu=-3, cf=-14, fz=-.13, fx=.07, fh=0, fy=26), **left(hx=.16, hh=.14, hz=.20, fz=.36, fh=.05, fp=12, tb=8), **third(hx=.08, hh=.06, hz=.12))),
        (.96, dict(px=-.03, py=-.09, pz=-.03, pyaw=-12, ppitch=3, proll=0, sp=5, sy=-22, sr=4, hp=0, hy=26, hr=-2, jw=6, **right(we=0, cu=0, cf=-8, fz=-.10, fx=.04, fh=0, fy=16), **left(hx=.10, hh=.08, hz=.10, fz=.12, fh=.055, fp=2, tb=0), **third(hx=.04, hh=.03, hz=.06))),
        (1.09, dict(px=-.01, py=-.05, pz=-.01, pyaw=-4, ppitch=1, sp=3, sy=-8, sr=1, hy=10, jw=8, **right(we=0, cf=-2, fz=-.03, fx=.01, fh=.022, fy=4), **left(hx=.03, hh=.03, hz=.03, fz=0, fh=0, fp=0))),
        (d, {k: 0 for k in STRUCK if k not in WHOLE} | dict(hw=BASE["hw"], carry=BASE["carry"], gr_r=180))], lag=.3, home=False)
    t = np.arange(n) / FPS
    u = np.clip((t - SWEEP[0]) / (SWEEP[1] - SWEEP[0]), 0, 1)
    way = u ** 1.6 * (1 - u) + (1 - (1 - u) ** 2.0) * u         # it tears loose slowly, comes with a swing and runs out
    ch |= {c: np.full(n, float(v)) for c, v in dict(cd=0, cs=-1, over=1, gr_r=180, fc_r=100, tc_r=100, gx_r=0, gy_r=0, gz_r=0, bw=1).items()}
    ch["cy"] = -180 * way
    # Where his shoulder goes does not depend on the arm: from there the bar is swung round, at arm's length.
    S = solve(ch, n)[3][:, rig.INDEX["upperarm_r"]]
    first, last = STRUCK_BAR - S[0], HOME - S[-1]
    turn = lambda v: np.degrees(np.arctan2(-v[0], v[2]))  # noqa: E731
    phi = np.radians(turn(first) + (turn(last) - turn(first)) * way)
    ch["by"] = np.interp(way, [0, .25, .5, .75, 1], [STRUCK_BAR[1], .40, .56, .80, HOME[1]])
    ch["by"][1:-1] = np.convolve(np.pad(ch["by"], 4, mode="edge"), np.hanning(11)[1:-1] / np.hanning(11).sum(), "valid")[1:-1]
    long = np.linalg.norm(S - np.stack([S[:, 0], ch["by"], S[:, 2]], 1), axis=1)
    far = np.sqrt(np.maximum(ARM ** 2 - long ** 2, .05))
    r = np.interp(way, [0, .22, .82, 1], [np.hypot(*first[[0, 2]]), .90, .90, np.hypot(*last[[0, 2]])])
    r[1:-1] = np.convolve(np.pad(np.minimum(r, far), 4, mode="edge"), np.hanning(11)[1:-1] / np.hanning(11).sum(), "valid")[1:-1]
    ch["bx"], ch["bz"] = S[:, 0] - r * np.sin(phi), S[:, 2] + r * np.cos(phi)
    # Its far end lies on the ground at whatever height he has the bar; what is left of the lean it landed with runs out.
    down = solve({c: v if c in WHOLE else v + BASE[c] for c, v in STRUCK.items()}, 1)[2][0, rig.INDEX["coffin"]]
    lie = 360 - floor_angle(ch["by"])
    ch["cp"] = lie + (np.degrees(np.arctan2(down[2, 1], down[1, 1])) % 360 - lie[0]) * np.clip(1 - 4 * way, 0, 1) ** 2
    # His elbow looks down and back all the way, off the arm's line.
    yaw = ch["pyaw"] + ch["sy"]
    to = [np.interp(way, [0, .5, 1], k) for k in ((-.7, -.25, -1), (-.7, -.7, 0), (-.3, -.75, -.6))]
    for c, v in elbow(yaw, *to).items():
        ch[f"{c}_r"] = v + BASE[f"{c}_r"]
    return twitch(ch, n, .6)


# ---- the shield -----------------------------------------------------------------------------------

def hands_to(ch, n, s, keys):
    """The wrist of a free arm at places in the world: [(t, (x, y, z), how much of it), ...]."""
    t = np.arange(n) / FPS
    kt = np.array([k[0] for k in keys], float)
    curve = lambda v: PchipInterpolator(kt, np.array(v, float), axis=0)(np.clip(t, kt[0], kt[-1]))  # noqa: E731
    at, share = curve([k[1] for k in keys]), curve([k[2] for k in keys])
    c = {k: np.broadcast_to(ch.get(k, BASE[k]), (n,)) for k in ("pyaw", "sy", "carry", f"hx_{s}", f"hh_{s}", f"hz_{s}")}
    v = at - solve(ch, n)[3][:, rig.INDEX[f"upperarm_{s}"]]
    a = np.radians(c["pyaw"] + c["sy"] * c["carry"])
    v = np.stack([v[:, 0] * np.cos(a) - v[:, 2] * np.sin(a), v[:, 1], v[:, 0] * np.sin(a) + v[:, 2] * np.cos(a)], 1)
    for k, to in zip(("hx", "hh", "hz"), v.T):
        ch[f"{k}_{s}"] = c[f"{k}_{s}"] + (to - c[f"{k}_{s}"]) * share
    return ch


# The coffin stands on end before him, its foot a hand off the ground and a little ahead; he looks over the top of it. He has
# swung it round his right side with the grip he drags it by, so his palm is still down.
SHIELD_BAR = np.array([-.13, 1.95, 1.08])
SHIELDED = dict(px=.02, py=-.17, pz=-.05, pyaw=-7, ppitch=10, proll=0, sp=17, sy=-9, sr=2, hp=0, hy=14, hr=-4, hw=.8, jw=6, carry=.4, cd=0, cs=1, cp=9, over=0, cy=180,
                **bar(*SHIELD_BAR),
                **right(ABOVE | elbow(-16, -1, -.55, -.1), we=22, cu=12, cf=12, fz=-.24, fx=.06, fh=0, fp=0, tb=0, fy=18),
                **left(ex=.4, ey=-.5, ez=-.1, cu=6, cf=14, wf=-6, wd=52, fc=-14, fs=7, fz=.20, fx=.05, fh=0, fp=0, tb=0),
                **third(ey=-.5, cu=0, wf=-6, wd=46, fc=-14, fs=7))
BEHIND = {"l": np.array([.20, 1.30, .80]), "t": np.array([.03, .98, .86])}    # his free hands, flat against the back of it


def braced(ch, n, share, sway=0.0):
    t = np.arange(n) / FPS
    for s, at in BEHIND.items():
        ks = [(k / 8 * (n - 1) / FPS, at + [0, 0, 0], share(k / 8)) for k in range(9)]
        ch = hands_to(ch, n, s, ks)
    return ch


def shield_raise():
    """He is shot at. His shoulder pulls the coffin round from behind him, past his right side, and as it comes it swings
    up on end; the two free hands slap against the back of it."""
    d = .50
    ch, n = poses(d, [
        (0, dict(carry=.4, cy=0, cp=0, cd=0, cs=1, over=0, hw=.9, **off_home(0, 0, 0), **right(ABOVE, ex=0, ey=0, ez=0, we=0))),
        (.12, dict(px=.02, py=-.08, pyaw=-15, ppitch=2, sp=2, sy=-24, sr=4, hy=34, hp=-4, jw=12, **right(we=2, cu=2, cf=-10, fz=-.12, fh=.03, fy=12), **left(hx=.08, hh=.10, hz=.12, fz=.10, fh=.04))),
        (.26, dict(px=.05, py=-.09, pz=-.06, pyaw=-10, ppitch=0, sp=-4, sy=-18, sr=6, hy=28, hp=-4, jw=18, **right(we=6, cu=12, cf=-2, fz=-.24, fh=0, fy=18), **left(hx=.10, hh=.22, hz=.22, wd=40, fc=-10, fs=8, fz=.20, fh=0))),
        (.40, dict(SHIELDED, py=-.20, sp=20, jw=16)),
        (d, SHIELDED)], lag=.2, home=False)
    return shield_way(ch, n, np.arange(n) / FPS / d), n


def shield_way(ch, n, u):
    """The coffin between where he drags it (u 0) and where it shields him (1): half a circle round his right side, rising."""
    k = np.clip(u / .84, 0, 1)
    way = k * k * (3 - 2 * k)
    rise = np.clip((u - .16) / .72, 0, 1)
    rise = rise * rise * (3 - 2 * rise)
    ch["cy"] = 180 * way
    ch["bw"], ch["cd"] = np.ones(n), np.zeros(n)
    high = HOME[1] + (SHIELD_BAR[1] - HOME[1]) * rise
    S = solve(ch, n)[3][:, rig.INDEX["upperarm_r"]]              # about his shoulder, as in recover()
    first, last = (HOME - S[k.argmin()], SHIELD_BAR - S[k.argmax()])
    turn = lambda v: np.degrees(np.arctan2(-v[0], v[2]))  # noqa: E731
    phi = np.radians(turn(first) + (turn(last) - turn(first)) * way)
    r = np.interp(way, [0, .25, .75, 1], [np.hypot(*first[[0, 2]]), .72, .80, np.hypot(*last[[0, 2]])])
    r[1:-1] = np.convolve(np.pad(r, 3, mode="edge"), np.hanning(9)[1:-1] / np.hanning(9).sum(), "valid")[1:-1]
    free = np.sin(np.pi * way)[:, None] ** .5                     # at both ends the bar is where the next clip has it
    ends = HOME + (SHIELD_BAR - HOME) * way[:, None]
    mid = np.stack([S[:, 0] - r * np.sin(phi), high, S[:, 2] + r * np.cos(phi)], 1)
    mid[:, [0, 2]] = (ends + (mid - ends) * free)[:, [0, 2]]
    ch["bx"], ch["by"], ch["bz"] = mid.T
    settle = 5 * np.sin(np.pi * np.clip((u - .78) / .22, 0, 1))   # the weight swings on a little and comes back
    ch["cp"] = np.maximum(SHIELDED["cp"] * rise + settle, floor_angle(mid[:, 1]) + 3 * np.sin(np.pi * rise))        # its foot never goes into the ground
    return braced(ch, n, lambda v: float(np.interp(np.interp(v, [0, 1], [u[0], u[-1]]), [.45, .85], [0, 1])))


def shield_lower():
    """Near enough: he heaves it back out to his right and lets it drop behind him."""
    d = .45
    ch, n = poses(d, [
        (0, SHIELDED),
        (.12, dict(SHIELDED, py=-.12, sp=8, sy=-16, hy=22, jw=14)),
        (.27, dict(px=.03, py=-.09, pz=-.04, pyaw=-13, ppitch=2, sp=2, sy=-22, sr=5, hy=32, hw=.9, jw=8, **right(we=4, cu=6, cf=-8, fz=-.14, fh=.03, fy=12), **left(hx=.10, hh=.14, hz=.14, ex=.1, ey=-.1, cu=2, cf=2, wd=20, wf=0, fc=0, fs=2, fz=.12), **third(hx=.05, hh=.06, hz=.08, ey=0, wd=10, wf=0, fc=0, fs=2))),
        (d, {k: 0 for k in SHIELDED if k not in WHOLE} | dict(hw=BASE["hw"], carry=.4, cs=1, over=0, bw=1))], lag=.2, home=False)
    return shield_way(ch, n, 1 - np.arange(n) / FPS / d), n


def shield():
    """Behind it: he breathes, and peers out."""
    d = 2.4
    ch, n = loop(d, [
        (0.0, {k: v for k, v in SHIELDED.items() if k not in WHOLE} | dict(py=-.17, sp=17, hy=14, hr=-4)),
        (.8, dict(py=-.155, sp=14, jw=12)), (1.6, dict(py=-.18, sp=19, jw=2)), (1.0, dict(hy=20, hr=2)), (1.9, dict(hy=6, hr=-9))], lag=0)
    ch |= {k: np.full(n, float(v)) for k, v in SHIELDED.items() if k in WHOLE}
    t = 2 * np.pi * np.arange(n) / (n - 1)
    ch["by"], ch["cp"] = ch["by"] + .012 * np.sin(t), ch["cp"] + .8 * np.sin(t + 1)
    return twitch(braced(ch, n, lambda v: 1.0), n, .3, d)


SHIELD_SPEED, SHIELD_DUR = 2.60, 56 / FPS
SHIELD_FEET = {"l": (.03, .42, .53), "r": (.53, .41, .46)}


def shield_walk():
    """On he comes behind it, short heavy steps, and the coffin knocks from side to side in front of him."""
    d = SHIELD_DUR
    P = lambda p: p * d  # noqa: E731
    base = {k: v for k, v in SHIELDED.items() if k not in WHOLE and k[:2] not in ("fz", "fx", "fh", "fp", "fy", "tb")}
    ch, n = loop(d, [
        (0.0, {k: v for k, v in base.items() if k not in ("px", "py", "pyaw", "ppitch", "proll", "sp", "sy", "sr", "hp", "hr", "jw")}),
        (P(.06), dict(px=.03, py=-.20, pz=-.03, pyaw=-12, ppitch=12, proll=-1, sp=19, sy=-3, sr=3, hp=0, hr=-2, jw=6)),
        (P(.27), dict(px=.06, py=-.15, pyaw=-8, ppitch=11, proll=-3, sp=16, sy=-7, sr=5, hp=-3, hr=0, jw=12)),
        (P(.56), dict(px=-.01, py=-.205, pyaw=-1, ppitch=13, proll=1, sp=20, sy=-15, sr=-1, hp=1, hr=-6, jw=5)),
        (P(.77), dict(px=-.04, py=-.155, pyaw=-5, ppitch=11, proll=3, sp=16, sy=-11, sr=-3, hp=-3, hr=-7, jw=12))])
    ch |= {k: np.full(n, float(v)) for k, v in SHIELDED.items() if k in WHOLE}
    t = 2 * np.pi * np.arange(n) / (n - 1)
    ch["bx"], ch["by"], ch["bz"] = ch["bx"] + .035 * np.sin(t + .6), ch["by"] + .022 * np.sin(2 * t - 1.2), ch["bz"] + .02 * np.sin(2 * t)
    ch["cp"], ch["cy"] = ch["cp"] + 3 + 1.5 * np.sin(2 * t - .4), ch["cy"] + 3 * np.sin(t)
    for s, (p, st, land) in SHIELD_FEET.items():
        ch.update(track(s, d, SHIELD_SPEED, p, st, land, n, .10, 30, .03, 12))
    return twitch(braced(ch, n, lambda v: 1.0), n, .3, d)


# ---- looking for something to keep ----------------------------------------------------------------

BREAKS = 1.70                          # scavenge: when it goes to pieces in his hands
FIND = np.array([.10, .52, 1.02])      # where what he has found stands, about the middle of it


def scavenge():
    """He bends down to something with his two free hands, slowly, as if it might run away. He has it - and it is in pieces.
    He looks at his hands, then at what is left, his head on one side, then on the other. Then he gives it up."""
    d = 6.4
    held = lambda y, z: off_home(0, y, z)  # noqa: E731
    ch, n = poses(d, [
        (0, dict(carry=.4, cy=0, cd=0, cs=1, over=0, hw=.9, **held(0, 0), **right(ABOVE, ex=0, ey=0, ez=0, we=0))),
        (.45, dict(py=-.03, ppitch=3, sp=5, sy=-3, hp=12, hy=-4, hr=9, jw=4, **left(hx=.04, hh=.10, hz=.14), **third(hx=.02, hh=.06, hz=.12), **held(0, .02))),
        (1.05, dict(px=.03, py=-.21, pz=-.02, pyaw=-3, ppitch=15, sp=16, sy=-6, sr=-2, hp=10, hy=4, hr=-5, jw=10, **left(ex=.4, ey=.1, cu=-2, cf=14, wf=-8, wd=26, fc=-12, fs=9, fz=.22, fh=0), **third(ey=.1, wf=-8, wd=22, fc=-12, fs=9), **right(fz=-.10, fy=8), **held(-.16, .16))),
        (1.45, dict(px=.03, py=-.27, pz=.0, ppitch=19, sp=21, sy=-7, hp=2, hy=2, hr=3, jw=2, **left(cf=20, wf=-2, wd=20, fc=-6, fs=8), **third(wf=-2, wd=16, fc=-6, fs=8), **held(-.22, .20))),
        (BREAKS - .06, dict(py=-.275, sp=22, hp=0, jw=-4, **left(wf=6, wd=16, fc=16, fs=4), **third(wf=6, wd=14, fc=18, fs=4))),
        (BREAKS + .04, dict(py=-.285, ppitch=20, sp=24, hp=6, jw=8, **left(wf=14, fc=40, fs=2), **third(wf=14, fc=42, fs=2))),
        (BREAKS + .26, dict(px=.01, py=-.16, pz=-.05, ppitch=8, sp=4, sy=-2, hp=-16, hy=0, hr=0, jw=24, **left(cu=8, cf=10, wf=-10, wd=26, fc=-10, fs=9), **third(wf=-10, wd=22, fc=-10, fs=9), **held(-.10, .10))),
        (2.55, dict(py=-.15, pz=-.03, ppitch=9, sp=12, sy=0, hp=14, hy=10, hr=4, jw=6, **left(cu=2, cf=12, wf=8, wd=4, fc=12, fs=5), **third(wf=8, wd=4, fc=12, fs=5))),
        (3.05, dict(py=-.17, ppitch=11, sp=13, hp=11, hy=40, hr=27, sy=9, sr=6, jw=3)),
        (3.50, dict(hr=29, hy=42, sy=9, sr=6, jw=6, **left(fc=16), **third(fc=18))),
        (4.10, dict(py=-.18, px=-.01, ppitch=12, sp=15, sy=-12, sr=-6, hp=13, hy=-40, hr=-27, jw=2, **left(cu=-3, cf=8, wf=2, wd=8, fc=8), **third(wf=2, wd=8, fc=8))),
        (4.60, dict(hr=-29, hy=-42, sy=-12, sr=-6, hp=13, jw=5)),
        (5.05, dict(px=0, py=-.20, ppitch=13, sp=22, sy=0, sr=0, hp=22, hy=0, hr=-6, jw=-3, **left(cu=-6, cf=4, wf=0, wd=10, fc=6, fs=2), **third(wf=0, wd=6, fc=6, fs=2), **held(-.12, .10))),
        (5.45, dict(py=-.09, pz=-.02, ppitch=4, sp=6, hp=16, hy=-8, hr=2, jw=9, **left(cu=3, ex=.1, ey=0, fz=.18, fh=.03), **third(ey=0), **right(fz=-.05), **held(-.05, .04))),
        (5.80, dict(**left(fz=.04, fh=.03), **right(fz=0, fy=0))),
        (d, {k: 0 for k in STRUCK if k not in WHOLE} | dict(hw=.9, carry=.4, cd=0, cs=1, cy=0, over=0, **left(ex=0, ey=0), **third(ey=0)) | off_home(0, 0, 0))], lag=.5, home=False)
    ch["cp"] = floor_angle(ch["by"])                              # it lies behind him while he bends
    # His hands: either side of it, then through it; up before his face, down over what is left, and away.
    L, T = FIND + [.20, .06, -.10], FIND + [-.16, .0, -.16]
    ch = hands_to(ch, n, "l", [(0, L, 0), (.45, L + [.10, .34, -.30], .25), (1.05, L + [.10, .16, -.12], .9), (1.45, L + [.05, .04, 0], 1), (BREAKS - .06, L, 1), (BREAKS + .04, L + [-.13, -.03, .02], 1),
                                (BREAKS + .26, L + [.16, .52, -.34], 1), (2.35, L + [.02, .56, -.36], 1), (2.75, L + [.03, .52, -.36], 1), (3.45, L + [.08, .32, -.34], 1), (4.55, L + [.10, .20, -.34], 1), (5.05, L + [.12, .12, -.40], .8), (5.80, L + [.14, .12, -.5], 0), (d, L, 0)])
    ch = hands_to(ch, n, "t", [(0, T, 0), (.50, T + [.02, .30, -.26], .25), (1.12, T + [-.03, .14, -.10], .9), (1.45, T + [-.03, .03, 0], 1), (BREAKS - .06, T, 1), (BREAKS + .04, T + [.10, -.02, .02], 1),
                                (BREAKS + .28, T + [-.02, .42, -.26], 1), (2.40, T + [.04, .46, -.26], 1), (2.80, T + [.04, .42, -.26], 1), (3.50, T + [.0, .26, -.26], 1), (4.60, T + [.0, .16, -.26], 1), (5.10, T + [.02, .10, -.30], .8), (5.90, T, 0), (d, T, 0)])
    return twitch(ch, n, .8)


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
        (0, dict(up, cp=177, py=-.24, pz=0, ppitch=10, sp=14, sy=-6, hp=20, jw=-8, carry=.4, **right(hx=-.04, hh=.21, hz=.9, ex=.3, ez=.6, cu=6), **left(hx=.10, hh=1.20, hz=.12, cu=20, wf=-10, wd=16, fc=-8, fs=8), **third(hx=.10, hh=.70, hz=.10, fc=-8, fs=8))),
        (.34, dict(up, cp=182, py=-.18, ppitch=4, sp=4, sy=-10, hp=-4, jw=16, **right(hx=-.04, hh=.83, hz=.9, ez=.6, cu=18), **left(hx=.14, hh=1.04, hz=.34, wf=2, wd=30, fc=6), **third(hx=.14, hh=.60, hz=.14))),
        (.60, dict(up, cp=150, py=-.16, pz=.02, ppitch=12, sp=14, sy=-12, hp=-6, jw=20, **right(hx=-.06, hh=1.27, hz=.36, ez=.6, cu=20), **left(hx=.10, hh=.20, hz=.24, cu=8, wf=-10, wd=40, fc=-8, fs=8), **third(hx=.06, hh=.20, hz=.16))),
        (.71, dict(cp=126, **right(hx=-.08, hh=.95, hz=-.16, ez=.6, cu=16))),
        (.83, dict(cd=.3, cp=94, py=-.20, pz=.02, ppitch=14, sp=16, sy=-8, hp=0, jw=8, **right(hx=0, hh=.49, hz=-.08, ez=.5, cu=8), **left(hx=.08, hh=.06, hz=.14))),
        (.96, dict(cd=1, cp=70, py=-.06, ppitch=2, sp=0, sy=-3, hp=-8, jw=24, **right(hx=.04, hh=-.01, hz=.18, cu=2, ez=0), **left(hx=.10, hh=.10, hz=.02)))], lag=.4)
    return twitch(ch, n, .8)


def death():
    """The stitches give. He drops to his knees, holds himself up by the coffin a moment, and goes down on his face beside it."""
    d = 2.10
    knee = lambda s, z: {f"fz_{s}": z, f"fh_{s}": .0, f"fp_{s}": 72, f"tb_{s}": 50, f"kx_{s}": -.1}  # noqa: E731
    flat = lambda s, z, x: {f"fz_{s}": z, f"fh_{s}": -.03, f"fp_{s}": 88, f"tb_{s}": 0, f"fx_{s}": x, f"fy_{s}": 24, f"kx_{s}": 2.4}  # noqa: E731
    ch, n = poses(d, [
        (.09, dict(py=-.02, pz=-.10, pyaw=8, ppitch=-9, sp=-24, sy=14, sr=5, hp=-28, hy=-10, hr=10, hw=.3, jw=26,
                   **left(hx=.20, hh=.50, hz=.10, cu=16, wf=-14, fc=-8, fs=8), **right(hx=.1, hh=-.03, hz=.34, cu=8), **third(hx=.16, hh=.40, hz=.08, fc=-10, fs=8))),
        (.34, dict(py=-.22, pz=-.12, pyaw=10, ppitch=2, proll=4, sp=6, sy=8, sr=8, hp=6, hy=-6, hr=14, hw=.4, jw=16, **left(fz=.0, fh=0, fp=0, tb=0), **right(fz=-.16, fh=.05, fp=22, tb=18))),
        (.72, dict(cy=16, py=-.590, pz=.02, pyaw=7, ppitch=0, proll=-2, sp=14, sy=2, sr=-4, hp=26, hy=4, hr=-10, hw=.4, jw=2, **left(hx=.02, hh=.16, hz=.02, cu=2, wf=10, fc=14), **right(hx=.2, hh=.19, hz=.4, cu=8), **third(hx=-.04, hh=.0, hz=.04, fc=16), **knee("l", -.44), **knee("r", -.54))),
        (.86, dict(py=-.610, ppitch=4, sp=22, hp=32, hr=-12, jw=10)),
        (1.12, dict(py=-.590, pz=.03, pyaw=4, ppitch=3, proll=2, sp=6, sr=5, hp=-6, hy=2, hr=12, hw=.4, jw=24, **knee("l", -.44), **knee("r", -.54), **left(hx=.10, hh=.06, hz=.04), **right(hx=.22, hh=.23, hz=.38))),
        (1.44, dict(cy=20, py=-.78, pz=.32, pyaw=3, ppitch=46, proll=5, sp=2, sy=-6, sr=4, hp=8, hy=18, hr=6, hw=0, jw=14, **left(hx=.20, hh=.18, hz=.42, cu=6, cf=10, wd=26, fc=-6, fs=6), **right(hx=.28, hh=.37, hz=.34, cu=8), **third(hx=.12, hh=-.10, hz=.16), **knee("l", -.46), **knee("r", -.56))),
        (1.60, dict(py=-.900, pz=.42, pyaw=4, ppitch=70, proll=4, sp=-16, sy=-4, sr=3, hp=-8, hy=36, hr=8, hw=0, jw=20, **left(hx=.28, hh=.62, hz=.36, cu=10, cf=4, ey=.6, ez=0, wd=50), **right(hx=.26, hh=.85, hz=.24, cu=10, cf=-6, ey=.6), **third(hx=.24, hh=.18, hz=.10, ey=.6), **flat("l", -.62, .16), **flat("r", -.70, -.06))),
        (1.72, dict(py=-.870, sp=-21, hp=-14, jw=9)),
        (1.86, dict(py=-.905, pz=.43, pyaw=5, ppitch=72, proll=4, sp=-15, hp=-2, hy=42, hr=10, hw=0, jw=14)),
        (d, dict(cy=22, py=-.907, pz=.43, pyaw=5, ppitch=72, proll=4, sp=-14, sy=-4, sr=3, hp=0, hy=44, hr=11, hw=0, jw=10,
                 **left(hx=.28, hh=.62, hz=.36, cu=10, cf=4, ey=.6, ez=0, wf=0, wd=54, fc=14, fs=2), **right(hx=.26, hh=.85, hz=.24, cu=10, cf=-6, ey=.6), **third(hx=.24, hh=.18, hz=.10, ey=.6, fc=10, fs=2), **flat("l", -.62, .16), **flat("r", -.70, -.06))),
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
         "shield_raise": shield_raise, "shield": shield, "shield_walk": shield_walk, "shield_lower": shield_lower, "scavenge": scavenge,
         "hit": hit, "stagger": stagger, "rise": rise, "death": death}
LOOPS = ("idle", "walk", "stride", "turn", "shield", "shield_walk")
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
