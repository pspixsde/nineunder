"""Every Warden clip, as key poses on the solver's control channels. Values are absolute; a channel that is not
named keeps the stance of solver.BASE.

He is a very heavy man in very heavy iron. The hips start everything and the axe comes last (LAG); the belly
goes on after the feet have stopped. He never hurries the wind-up and never quite controls the end.
The right hand has the axe and the left one the lantern. The twin's clips are the mirror image (export.py).

Feet are keyed by the ball: bx out, bh up, bz forward from where it stands at rest, fp heel up (+) or toes up (-).
"""
import hashlib
from pathlib import Path

import numpy as np
from scipy.interpolate import CubicSpline, PchipInterpolator

import rig
from solver import BASE as _BASE
from solver import solve

FPS = 60
HERE = Path(__file__).resolve().parent
CACHE = HERE.parents[3] / "build/warden/clips"
BASE = dict(_BASE)
for _s in "lr":
    BASE.update({f"bx_{_s}": BASE[f"fx_{_s}"], f"bh_{_s}": 0.0, f"bz_{_s}": 0.0, f"tb_{_s}": 0.0})
# seconds each group trails the hips
LAG = {"sp": .03, "sy": .03, "sr": .03, "cu": .05, "cf": .05, "np": .06, "hp": .06, "hy": .06, "hr": .06, "jaw": .03,
       "hx": .06, "hh": .06, "hz": .06, "ex": .06, "ey": .06, "ez": .06, "ae": .08, "ay": .08, "ar": .08, "af": .08, "grip": .05}


def _lag(ch):
    return LAG.get(ch[:-2] if ch[-2:] in ("_l", "_r") else ch, 0.0)


def _time(dur):
    n = int(round(dur * FPS)) + 1
    return np.arange(n) / FPS, n


def poses(dur, keys, lag=1.0, start=None, end=None):
    """keys: [(t, {channel: value})]. A channel starts from `start` and ends on `end` (dicts over BASE) unless a
    key at 0 or at dur names it; in between it is keyed only where it is named."""
    t, n = _time(dur)
    start, end = {**BASE, **(start or {})}, {**BASE, **(end or {})}
    out = {}
    for c in set().union(*[p for _, p in keys]) | {k for k in BASE if start[k] != BASE[k] or end[k] != BASE[k]}:
        ks = [(kt, p[c]) for kt, p in keys if c in p]
        if not ks or ks[0][0] > 0:
            ks.insert(0, (0.0, start[c]))
        if ks[-1][0] < dur:
            ks.append((dur, end[c]))
        kt, v = np.array([k[0] for k in ks], float), np.array([k[1] for k in ks], float)
        inner = (kt > 0) & (kt < dur)
        kt[inner] = np.minimum(kt[inner] + _lag(c) * lag, dur - 1e-3 * (len(kt) - np.arange(len(kt)))[inner])
        kt = np.maximum.accumulate(kt + np.arange(len(kt)) * 1e-6)
        out[c] = PchipInterpolator(kt, v)(t) if np.ptp(v) > 0 else np.full(n, v[0])
    return out, n


def loop(dur, keys, lag=1.0):
    """Like poses(), but periodic: smooth closed curves, and the drag is a phase shift."""
    t, n = _time(dur)
    out = {}
    for c in set().union(*[p for _, p in keys]):
        ks = [(kt, p[c]) for kt, p in keys if c in p]
        if len(ks) == 1:
            out[c] = np.full(n, float(ks[0][1]))
            continue
        kt = np.array([k[0] for k in ks] + [ks[0][0] + dur])
        v = np.array([k[1] for k in ks] + [ks[0][1]], float)
        out[c] = CubicSpline(kt, v, bc_type="periodic")((t - _lag(c) * lag - kt[0]) % dur + kt[0])
    return out, n


def add(ch, n, **waves):
    for k, v in waves.items():
        ch[k] = ch.get(k, np.full(n, float(BASE[k]))) + v
    return ch


def shake(n, at, size, hz=11, fade=.16):
    """A shudder that starts at a moment and dies away."""
    t = np.arange(n) / FPS - at
    return np.where(t > 0, size * np.sin(2 * np.pi * hz * t) * np.exp(-np.maximum(t, 0) / fade), 0)


def on_feet(ch, n):
    """bx bh bz -> the solver's ankle channels: the foot rolls over its ball, or back onto its heel."""
    ch = dict(ch)
    for s, sx in (("l", 1), ("r", -1)):
        g = lambda k: np.broadcast_to(np.asarray(ch.get(f"{k}_{s}", BASE[f"{k}_{s}"]), float), (n,))  # noqa: E731
        ank, ball = rig.rest(f"foot_{s}"), rig.rest(f"toe_{s}") * [1, 0, 1]
        heel = ank * [1, 0, 1] - [0, 0, .10]
        fp, fy = g("fp"), g("fy")
        turn = rig.rot("y", sx * fy)
        pivot = np.where((fp >= 0)[:, None], ball, heel)
        roll = turn @ rig.rot("x", fp)
        # where the pivot itself is: carried with the ball, the foot lying flat
        base = ball + np.stack([sx * g("bx"), g("bh"), g("bz")], -1)
        p = base + (turn @ (pivot - ball)[:, :, None])[..., 0]
        a = p + (roll @ (ank - pivot)[:, :, None])[..., 0] - ank
        ch[f"fx_{s}"], ch[f"fh_{s}"], ch[f"fz_{s}"] = sx * a[:, 0], a[:, 1], a[:, 2]
        up = np.clip(g("bh") / .10, 0, 1)
        ch[f"tb_{s}"] = g("tb") + np.maximum(fp, 0) * (1 - .6 * up * up * (3 - 2 * up))
        for k in ("bx", "bh", "bz"):
            ch.pop(f"{k}_{s}", None)
    return ch, n


AXE_LOW = None


def axe_points():
    """The outermost points of the axe in bind space."""
    global AXE_LOW
    if AXE_LOW is None:
        key = hashlib.sha1((HERE / "gear.py").read_bytes() + (HERE / "mesh.py").read_bytes()).hexdigest()
        f = CACHE / "axe_hull.npz"
        if not f.exists() or str(np.load(f)["key"]) != key:
            import gear
            from scipy.spatial import ConvexHull
            p = np.concatenate([q for q, _, _ in gear.axe()])
            CACHE.mkdir(parents=True, exist_ok=True)
            np.savez(f, p=p[ConvexHull(p).vertices], key=key)
        AXE_LOW = rig.GRIP["r"] + np.load(f)["p"] @ axe_frame().T
    return AXE_LOW


def axe_frame():
    """The axe's own space (haft up +y, crescent +x) -> bind space: tip to the thumb, edge to the knuckles."""
    h = rig.FLIP @ rig.HAND
    return np.stack([-h[:, 1], h[:, 2], np.cross(-h[:, 1], h[:, 2])], 1)


def clear_floor(ch, n, touch=0.0):
    """Raises the haft wherever the axe would go into the ground."""
    X = axe_points()
    i = rig.INDEX["axe"]
    k = np.hanning(9)[1:-1] / np.hanning(9)[1:-1].sum()
    for _ in range(12):
        R, P = solve(ch, n)
        y = np.einsum("tb,pb->tp", R[:, i, 1], X - rig.rest("axe")) + P[:, i, 1:2]
        deep = np.maximum(touch - y.min(1), 0)
        if deep.max() < .002:
            break
        deep = np.maximum(deep, np.convolve(np.pad(deep, 3, mode="edge"), k, "valid"))
        ch["ae_r"] = np.broadcast_to(ch.get("ae_r", BASE["ae_r"]), (n,)) + np.degrees(deep / 1.9)
    return ch, n


def smooth(u):
    u = np.clip(u, 0, 1)
    return u * u * (3 - 2 * u)


def gone(name, n):
    """Metres he has gone forward: the game moves him by it (axeTravel in encounter.cpp), his feet stay where they are."""
    if name not in GO:
        return np.zeros(n)
    if callable(GO[name]):
        return GO[name](np.arange(n) / FPS)
    far, t0, t1 = GO[name]
    return far * smooth((np.arange(n) / FPS - t0) / (t1 - t0))


def steps(ch, n, name, **feet):
    """Feet keyed on the ground he crosses: l=[(t, forward, height)], in metres from where he started."""
    t = np.arange(n) / FPS
    for s, keys in feet.items():
        kt, z, h = np.array(keys, float).T
        ch[f"bz_{s}"] = PchipInterpolator(kt, z, extrapolate=False)(np.clip(t, kt[0], kt[-1])) - gone(name, n)
        ch[f"bh_{s}"] = PchipInterpolator(kt, h, extrapolate=False)(np.clip(t, kt[0], kt[-1]))
    return ch, n


# name: (metres forward, from, to)
GO = {"chop": (.90, 0.0, .10), "sweep": (3.2, 0.0, .12), "backhand": (1.7, .25, .37)}


def finish(c, touch=0.0):
    ch, n = on_feet(*c)
    return clear_floor(ch, n, touch)


# ---- standing about ------------------------------------------------------------------------------


# the long axe stands beside him like a halberd, leaning out past the spikes of his shoulder
CARRY = {"hx_r": .37, "hh_r": -.60, "hz_r": .36, "ae_r": 66.0, "ay_r": 46.0, "ar_r": 4.0, "ex_r": .9, "ey_r": -.3, "ez_r": -.7}


# on the move it hangs behind him instead, the crescent low over the ground
TRAIL = {"hx_r": .68, "hh_r": -.68, "hz_r": -.18, "ex_r": .6, "ey_r": -.1, "ez_r": -.9, "ae_r": -14.0, "ay_r": 124.0, "ar_r": 112.0}


def idle():
    dur = 4.0
    t, n = _time(dur)
    w = 2 * np.pi / dur
    b = np.sin(2 * w * t)                                      # two breaths, the second one shallower
    br = b + .35 * np.sin(w * t + .6)
    late = np.sin(2 * w * t - .55)
    look = np.sin(w * t - .4)
    ch = {"py": -.045 + .006 * br, "px": .018 * np.sin(w * t), "proll": 1.1 * np.sin(w * t), "ppitch": 1.5 - .4 * br,
          "sp": 6.5 - 2.0 * br, "sr": -1.2 * np.sin(w * t - .2), "sy": 2.2 * np.sin(w * t - .5),
          "hy": 7.0 * look + 2.0 * np.sin(3 * w * t), "hp": 5 + 1.6 * late, "hr": 2.5 * np.sin(w * t + 1.0), "jaw": 2.0 + 2.2 * np.maximum(late, -.4)}
    for s, sx in (("l", 1), ("r", -1)):
        ch[f"cu_{s}"] = 1.8 * late + 1
        ch[f"hh_{s}"] = BASE[f"hh_{s}"] + .010 * late
        ch[f"hx_{s}"] = BASE[f"hx_{s}"] + .012 * br
        ch[f"fy_{s}"] = 9.0
        ch[f"bx_{s}"] = .035
    ch["bz_l"], ch["bz_r"] = .07, -.05
    ch.update({k: np.full(n, float(v)) for k, v in CARRY.items() if k != "ae_r"})
    ch["hh_r"] = CARRY["hh_r"] + .010 * late
    ch["ae_r"] = CARRY["ae_r"] + 1.6 * np.sin(2 * w * t - 1.0)
    ch["ay_l"] = BASE["ay_l"] + 2.0 * np.sin(w * t)
    return ch, n


STAND = {"bz_l": .07, "bz_r": -.05, "fy_l": 9.0, "fy_r": 9.0, "bx_l": .035, "bx_r": .035, "py": -.045, "sp": 6.5, "ppitch": 1.5, "hp": 5.0, "jaw": 2.0, **CARRY}


def _feet(t, dur, speed, plants, duty, land, width, lift, up, toes, late=.42):
    """Foot channels of a gait. On the ground a foot goes back at exactly `speed`."""
    out = {}
    for s, on in plants.items():
        p = (t / dur - on) % 1
        st = p < duty
        q = np.clip((p - duty) / (1 - duty), 0, 1)
        z1 = land - speed * dur * duty
        v = -speed * dur * (1 - duty)
        h = (2 * q**3 - 3 * q**2 + 1) * z1 + (q**3 - 2 * q**2 + q) * v * .7 + (-2 * q**3 + 3 * q**2) * land + (q**3 - q**2) * v * .7
        out[f"bz_{s}"] = np.where(st, land - speed * dur * p, h)
        out[f"bh_{s}"] = np.where(st, 0, lift * np.sin(np.pi * q ** .85) ** 1.5)
        u = p / duty
        heel = np.where(st, np.where(u < .16, -toes * np.maximum(1 - u / .16, 0) ** 1.5, np.clip((u - 1 + late) / late, 0, 1) ** 1.8 * up),
                        PchipInterpolator([0, .22, .62, 1], [up, up * 1.12, -toes * .4, -toes])(q))
        out[f"fp_{s}"] = heel
        out[f"bx_{s}"] = np.full(len(t), width)
        out[f"fy_{s}"] = np.full(len(t), 7.0)
    return out


WALK_SPEED, WALK_DUR = 1.25, 1.40
WALK_FEET, WALK_DUTY = {"l": .02, "r": .52}, .62
RUN_SPEED, RUN_DUR = 4.80, 44 / 60
RUN_FEET, RUN_DUTY = {"l": .02, "r": .52}, .32


def walk():
    """He stalks: bowed, his head low and still, each foot set down as if to break the stone, the shoulders rolling
    over it. The axe trails behind him as it does when he charges."""
    t, n = _time(WALK_DUR)
    w = 2 * np.pi / WALK_DUR
    c = np.cos(w * (t - .02 * WALK_DUR))                        # +1 when the left foot lands
    ch = _feet(t, WALK_DUR, WALK_SPEED, WALK_FEET, WALK_DUTY, .54, -.045, .13, 32, 15)
    over, beat = np.sin(w * (t - .05)), lambda late: np.cos(2 * w * (t - late))      # over: +1 over the left foot
    ch.update({"py": -.150 - .036 * beat(.10), "px": .066 * over, "pz": .018 * np.sin(2 * w * (t - .05)), "proll": -3.6 * np.sin(w * (t - .13)), "pyaw": -5 - 9 * c,
               "ppitch": 9 + 1.6 * beat(.16), "sp": 17 + 2.6 * beat(.22), "sy": -12 + 15 * np.cos(w * (t - .10)), "sr": 5.0 * np.sin(w * (t - .20)), "np": 2, "hw": .95,
               "hy": 17 - 5 * np.cos(w * (t - .12)), "hp": 9 + 1.4 * beat(.26), "hr": -2.0 * over, "jaw": 5 + 2.0 * beat(.2),
               "cu_l": 3 + 3.0 * beat(.24), "cu_r": 3 + 3.0 * beat(.24), "cf_l": 8 - 8 * np.cos(w * (t - .14)), "cf_r": -4 + 5 * np.cos(w * (t - .14)),
               **TRAIL, "hz_r": TRAIL["hz_r"] + .07 * np.cos(w * (t - .14)), "hh_r": TRAIL["hh_r"] + .02 * beat(.2), "ae_r": TRAIL["ae_r"] + 3 * beat(.28), "ay_r": TRAIL["ay_r"] - 5 * np.cos(w * (t - .2)),
               "hx_l": .38, "hz_l": .20 - .17 * np.cos(w * (t - .14)), "hh_l": -.78 + .05 * np.cos(w * (t - .52 * WALK_DUR - .1)) + .015 * beat(.22), "ex_l": .8, "ez_l": -.8})
    return ch, n


def run():
    """A charge. He goes at it bowed, his head level and on his prey; the axe trails low behind him, already
    drawn back for the blow, and the fist with the lantern does the driving."""
    t, n = _time(RUN_DUR)
    w = 2 * np.pi / RUN_DUR
    c = np.cos(w * (t - .02 * RUN_DUR))                         # +1 when the left foot lands
    ch = _feet(t, RUN_DUR, RUN_SPEED, RUN_FEET, RUN_DUTY, .56, -.085, .44, 50, 9, .60)
    over, beat = np.sin(w * t), lambda late: np.cos(2 * w * (t - late))
    ch.update({"py": -.175 - .062 * beat(.105), "px": .040 * over, "pz": .03 * beat(.02), "proll": -4.0 * np.sin(w * (t - .06)), "pyaw": -6 - 16 * c, "ppitch": 21 + 2.4 * beat(.13),
               "sp": 23 + 3.6 * beat(.14), "sy": -14 + 21 * np.cos(w * (t - .045)), "sr": 5 * np.sin(w * (t - .08)), "np": 0, "hw": .95,
               "hy": 20 - 6 * np.cos(w * (t - .05)), "hp": 4 + 1.6 * beat(.17), "hr": -2 * over, "jaw": 13 + 5 * beat(.10),
               "cu_l": 6 + 4 * beat(.15), "cu_r": 5 + 4 * beat(.15), "cf_l": 6 - 14 * np.cos(w * (t - .07)), "cf_r": -10 + 6 * np.cos(w * (t - .07)),
               "hx_r": .70, "hh_r": -.58 + .030 * beat(.17), "hz_r": -.28 + .10 * np.cos(w * (t - .08)), "ex_r": .5, "ey_r": -.1, "ez_r": -.9,
               "ae_r": -15 + 5 * beat(.20), "ay_r": 128 - 7 * np.cos(w * (t - .12)), "ar_r": 112,
               "hx_l": .30 - .05 * c, "hh_l": -.50 + .10 * np.cos(w * (t - .52 * RUN_DUR - .05)) + .03 * beat(.17), "hz_l": .20 - .36 * np.cos(w * (t - .06)), "ay_l": -58, "ex_l": .55, "ey_l": -.1, "ez_l": -.95})
    return ch, n


TURN_DEG, TURN_DUR = 90.0, 1.5


def turn():
    """Round on the spot to his left, 60 degrees a second, in two steps; played backwards, to his right."""
    t, n = _time(TURN_DUR)
    rate = TURN_DEG / TURN_DUR
    ch = {}
    for s, on in (("l", .02), ("r", .52)):
        sx = 1 if s == "l" else -1
        p = (t / TURN_DUR - on) % 1
        st = p < .66
        q = np.clip((p - .66) / .34, 0, 1)
        half = rate * TURN_DUR * .66 / 2
        a = np.where(st, half - rate * TURN_DUR * p, -half + (2 * half) * (q * q * (3 - 2 * q)) * 1.0)
        # around his middle: the ball's rest place turned by a
        b = rig.rest(f"toe_{s}") * [1, 0, 1] + [sx * .03, 0, 0]
        r = np.radians(a)
        x, z = b[0] * np.cos(r) + b[2] * np.sin(r), -b[0] * np.sin(r) + b[2] * np.cos(r)
        ch[f"bx_{s}"], ch[f"bz_{s}"] = sx * (x - rig.rest(f"toe_{s}")[0]), z - rig.rest(f"toe_{s}")[2]
        ch[f"bh_{s}"] = np.where(st, 0, .085 * np.sin(np.pi * q) ** 1.3)
        ch[f"fp_{s}"] = np.where(st, 0, 12 * np.sin(np.pi * q) ** 1.3)
        ch[f"fy_{s}"] = 6 + sx * a
    w = 2 * np.pi / TURN_DUR
    ch.update({"py": -.085 - .018 * np.cos(2 * w * (t - .1)), "px": .045 * np.sin(w * (t - .06)), "proll": -2.6 * np.sin(w * (t - .12)), "pyaw": 6 * np.sin(w * (t - .3)),
               "sy": 9 + 5 * np.sin(w * (t - .4)), "sp": 8 + 1.5 * np.cos(2 * w * (t - .2)), "hy": 16 + 3 * np.sin(w * (t - .4)), "hp": 5, "jaw": 3,
               **CARRY, "hz_r": CARRY["hz_r"] + .03 * np.sin(w * (t - .2)), "ae_r": CARRY["ae_r"] + 3 * np.sin(w * (t - .3)), "hz_l": BASE["hz_l"] - .04 * np.sin(w * (t - .2))})
    return ch, n


# ---- the axe -------------------------------------------------------------------------------------
# Every blow is three clips: <name>_windup, <name>, <name>_recover. Each starts on the pose the last one ended on.

CHOP_UP = {"py": -.10, "pz": -.16, "px": -.06, "pyaw": -16, "ppitch": -7, "proll": 1.5, "sp": -13, "sy": -24, "sr": -7, "np": 14, "hp": 9, "hy": 22, "jaw": 14,
           "bz_l": .34, "bx_l": .03, "fy_l": 4, "bz_r": -.30, "bx_r": .05, "fy_r": 26,
           "cu_r": 26, "cf_r": -8, "hx_r": .20, "hh_r": .66, "hz_r": -.02, "ex_r": .9, "ey_r": .3, "ez_r": .55, "ae_r": 142, "ay_r": 6, "ar_r": 0,
           "cu_l": 4, "cf_l": 14, "hx_l": .34, "hh_l": -.42, "hz_l": .56, "ay_l": -42, "ey_l": -.4}
CHOP_DOWN = {"py": -.39, "pz": .20, "px": .05, "pyaw": 12, "ppitch": 20, "proll": -2, "sp": 38, "sy": 20, "sr": 6, "np": -12, "hp": 14, "hy": -10, "jaw": 20,
             "bz_l": .52, "bx_l": .03, "fy_l": 4, "bz_r": -.30, "bx_r": .05, "fy_r": 26, "fp_r": 26,
             "cu_r": -4, "cf_r": 26, "hx_r": -.08, "hh_r": -.66, "hz_r": .66, "ex_r": .8, "ey_r": .0, "ez_r": -.5, "ae_r": -34, "ay_r": 29, "ar_r": 0,
             "cu_l": 10, "cf_l": -6, "hx_l": .60, "hh_l": -.46, "hz_l": -.16, "ay_l": -30, "ey_l": 0.0}
CHOP_HIT = .10
BITE = -.07                         # the edge goes this far into the stone


def chop_windup():
    """Everything he weighs goes back and up, and hangs there a moment too long: that is the warning."""
    k = [(.0, {}), (.34, {**{c: CHOP_UP[c] * .45 + STAND.get(c, BASE[c]) * .55 for c in ("py", "pz", "px", "pyaw", "ppitch", "sp", "sy")}, "sp": 12, "py": -.13, "bh_r": .07, "bz_r": -.20,
                         "hx_r": .44, "hh_r": -.40, "hz_r": .34, "ae_r": 60, "ay_r": 34, "ex_r": 1.0, "ey_r": -.1, "ez_r": -.4, "hy": 6}),
         (.52, {"bh_r": 0.0, "bz_r": -.30, "bh_l": 0.0, "bz_l": .07}),
         (.72, {"hx_r": .38, "hh_r": .30, "hz_r": .20, "ae_r": 96, "ay_r": 14, "cu_r": 18, "bh_l": .05, "bz_l": .22}), (.90, {"bh_l": 0.0, "bz_l": .34}), (1.04, CHOP_UP),
         (CHOP_WAIT, _CHOP_TOP)]
    ch, n = poses(CHOP_WAIT, k, start=STAND, end=_CHOP_TOP)
    return add(ch, n, ae_r=1.0 * np.sin(np.arange(n) / 60 * 40) * np.clip(np.arange(n) / 60 - 1.0, 0, .1) * 10), n


CHOP_WAIT, CHOP_DUR = 1.35, .45
_CHOP_TOP = {**CHOP_UP, "sp": -17, "hh_r": .69, "ae_r": 152, "ppitch": -9.5, "py": -.07, "cu_r": 28}


def chop():
    """All of the warning is in the wind-up. This is six frames: the hips drop out from under it, the arm is
    dragged over, and the head of the axe is in the stone at CHOP_HIT. What is left is the shock running up him."""
    k = [(0, _CHOP_TOP), (.035, {"pz": .02, "py": -.13, "ppitch": 5, "pyaw": -6, "sp": -4, "sy": -14, "fp_l": -8, "hh_r": .68, "hz_r": .20, "ae_r": 132, "hz_l": .30, "hx_l": .5}),
         (.07, {"sp": 20, "sy": 9, "ppitch": 14, "pz": .14, "py": -.27, "fp_l": -4, "hx_r": .05, "hh_r": .22, "hz_r": .74, "ae_r": 62, "cf_r": 18, "ey_r": 0, "fp_r": 36}),
         (CHOP_HIT, {**CHOP_DOWN, "fp_l": 0}), (.15, {"py": -.46, "hp": 22, "sp": 43, "ppitch": 22}), (.27, {"py": -.40, "sp": 37, "hp": 13}), (CHOP_DUR, CHOP_DOWN)]
    ch, n = poses(CHOP_DUR, k, lag=.06, start=_CHOP_TOP, end=CHOP_DOWN)
    far = GO["chop"][0]
    ch, n = steps(ch, n, "chop", l=[(0, .34, 0), (.02, .40, .05), (.06, .98, .12), (.095, far + .52, 0), (CHOP_DUR, far + .52, 0)],
                  r=[(0, -.30, 0), (.05, -.30, 0), (.09, .20, .05), (.15, far - .30, 0), (CHOP_DUR, far - .30, 0)])
    return add(ch, n, ae_r=shake(n, CHOP_HIT, 2.4), hh_r=shake(n, CHOP_HIT, .018, 13), hp=shake(n, CHOP_HIT, 4.0, 8), cu_l=shake(n, CHOP_HIT, 6, 7), cu_r=shake(n, CHOP_HIT, 4, 9), py=shake(n, CHOP_HIT, -.022, 6, .12)), n


def chop_recover():
    """The blade has bitten into the stone: he wrenches at it, then lets it drag him upright."""
    k = [(0, CHOP_DOWN), (.24, {"py": -.38, "sp": 42, "hh_r": -.64, "hz_r": .70, "cu_r": -4, "ae_r": -33, "ay_r": 20, "jaw": 8, "hy": 0}),
         (.40, {"py": -.33, "sp": 34, "hh_r": -.60, "cu_r": 10, "jaw": 16}), (.52, {"py": -.35, "sp": 37, "hh_r": -.67, "cu_r": 2}),                              # it does not come at the first pull
         (.74, {"py": -.23, "sp": 20, "sy": 2, "pyaw": 0, "ppitch": 8, "pz": .02, "hh_r": -.46, "hz_r": .52, "hx_r": .16, "cu_r": 15, "ae_r": 14, "ay_r": 12, "fp_r": 10, "hp": 8, "jaw": 12, "hx_l": .48, "hz_l": 0.0}),
         (.92, {"bh_l": .09, "bz_l": .30, "fp_r": 0, "bh_r": 0.0, "bz_r": -.30, "py": -.14, "sp": 10, "cu_r": 6, "ae_r": 44, "ay_r": 34}), (1.10, {"bh_l": 0.0, "bz_l": .07, "bh_r": 0.0, "bz_r": -.30}),
         (1.26, {"bh_r": .06, "bz_r": -.16, "py": -.07, "sp": 9}), (1.42, {"bh_r": 0.0, "bz_r": -.05, "py": -.062})]
    ch, n = poses(1.60, k, start=CHOP_DOWN, end=STAND)
    return add(ch, n, cu_r=shake(n, .38, 4, 9, .10)), n


SWEEP_BACK = {"py": -.15, "pz": -.08, "px": -.12, "pyaw": -30, "ppitch": 3, "proll": 2, "sp": 10, "sy": -40, "sr": -5, "np": 6, "hp": 5, "hy": 48, "jaw": 12,
              "bz_l": .30, "bx_l": .06, "fy_l": 2, "bz_r": -.26, "bx_r": .12, "fy_r": 34,
              "cu_r": 8, "cf_r": -22, "hx_r": .82, "hh_r": -.24, "hz_r": -.16, "ex_r": .3, "ey_r": -.6, "ez_r": -.9, "ae_r": 16, "ay_r": 118, "ar_r": -72,
              "cu_l": 4, "cf_l": 20, "hx_l": .10, "hh_l": -.50, "hz_l": .52, "ay_l": -70, "ey_l": -.3}
SWEEP_THROUGH = {"py": -.25, "pz": .10, "px": .06, "pyaw": 30, "ppitch": 11, "proll": -3, "sp": 17, "sy": 44, "sr": 5, "np": 2, "hp": 7, "hy": -44, "jaw": 22,
                 "bz_r": .42, "bx_r": .10, "fy_r": 4, "bz_l": -.38, "bx_l": .10, "fy_l": 26, "fp_l": 30,
                 "cu_r": 2, "cf_r": 30, "hx_r": -.42, "hh_r": -.36, "hz_r": .46, "ex_r": .6, "ey_r": -.3, "ez_r": .5, "ae_r": 6, "ay_r": -72, "ar_r": -78,
                 "cu_l": 8, "cf_l": -14, "hx_l": .62, "hh_l": -.40, "hz_l": -.24, "ay_l": -30, "ey_l": 0.0}
SWEEP_HIT, SWEEP_DUR = .11, .45
SWEEP_WAIT = .60


def sweep_windup():
    """Short: he drops, coils round the axe and is already leaning into the step."""
    mid = {c: .5 * SWEEP_BACK[c] + .5 * STAND.get(c, BASE[c]) for c in SWEEP_BACK if c[:2] not in ("bz", "bx", "bh", "fp")}
    k = [(.17, {**mid, "bh_r": .06, "bz_r": -.17, "hh_r": -.42, "hx_r": .60, "hz_r": .30, "ae_r": 44, "ay_r": 74, "ar_r": -30, "sp": 12}), (.27, {"bh_r": 0.0, "bz_r": -.26, "bx_r": .12, "bh_l": 0.0, "bz_l": .07}),
         (.30, {"hx_r": .84, "hh_r": -.32, "hz_r": .22, "ae_r": 32, "ay_r": 88}), (.35, {"bh_l": .05, "bz_l": .19}), (.44, {"bh_l": 0.0, "bz_l": .30}), (.47, SWEEP_BACK), (SWEEP_WAIT, _COILED)]
    return poses(SWEEP_WAIT, k, lag=.5, start=STAND, end=_COILED)


_COILED = {**SWEEP_BACK, "py": -.24, "pz": .02, "ppitch": 9, "sp": 13, "sy": -44, "jaw": 18}


def sweep():
    """He is gone from where he stood: one bound off both feet, flat and long, and the axe comes round from far
    behind his right to far behind his left inside it. In front of him, at the full length of his arm, at SWEEP_HIT;
    down on both feet just after, and the weight of it hauls him round."""
    k = [(.045, {"pyaw": -24, "px": -.04, "pz": .12, "ppitch": 22, "py": -.20, "sp": 17, "sy": -40, "hx_r": .80, "hz_r": -.06, "ay_r": 112, "hy": 46, "ae_r": 2, "fp_l": 40, "fp_r": 34}),
         (.08, {"pyaw": -4, "sy": -16, "hx_r": .70, "hz_r": .38, "ay_r": 82, "ae_r": -8, "ar_r": -78, "hy": 14, **{c: SWEEP_BACK.get(c, BASE[c]) for c in ("bx_l", "fy_l")}}),
         (SWEEP_HIT, {"pyaw": 14, "px": .04, "pz": .20, "sy": 14, "py": -.27, "ppitch": 22, "sp": 20, "hx_r": .42, "hh_r": -.36, "hz_r": .86, "ay_r": 20, "ae_r": -15, "ar_r": -80, "cf_r": 24, "hy": -10, "hx_l": .56, "hz_l": -.02, "hh_l": -.36, "fp_r": 0, "fp_l": 40, **{c: SWEEP_THROUGH[c] for c in ("bx_l", "bx_r", "fy_l", "fy_r")}, "ez_r": -.3, "ex_r": .7, "ey_r": -.6}),
         (.145, {"pyaw": 26, "sy": 34, "hx_r": -.08, "hh_r": -.36, "hz_r": .84, "ay_r": -48, "ae_r": -13, "hy": -30}),
         (.20, {**SWEEP_THROUGH, "pyaw": 34, "sy": 50, "sp": 19, "ay_r": -84, "py": -.33, "ae_r": -6, "hy": -50, "hz_l": -.34}), (.30, {**SWEEP_THROUGH, "py": -.28, "sy": 47}), (SWEEP_DUR, SWEEP_THROUGH)]
    ch, n = poses(SWEEP_DUR, k, lag=.06, start=_COILED, end=SWEEP_THROUGH)
    far = GO["sweep"][0]
    return steps(ch, n, "sweep", r=[(0, -.26, 0), (.015, -.20, .02), (.07, 2.25, .20), (.112, far + .42, .01), (.117, far + .42, 0), (SWEEP_DUR, far + .42, 0)],
                 l=[(0, .30, 0), (.015, .30, .01), (.07, 1.75, .13), (.125, far - .38, .01), (.133, far - .38, 0), (SWEEP_DUR, far - .38, 0)])


def sweep_recover():
    k = [(.26, {"py": -.18, "pyaw": 12, "sy": 20, "hy": -12, "hx_r": .02, "hh_r": -.50, "hz_r": .50, "ae_r": 22, "ay_r": -10, "ar_r": -34, "fp_l": 10, "jaw": 6, "sp": 13}),
         (.42, {"bh_l": .07, "bz_l": -.12, "bx_l": .07, "fp_l": 4, "bh_r": 0.0, "bz_r": .42, "bx_r": .10}), (.55, {"bh_l": .012, "bz_l": .07, "bx_l": .035}), (.58, {"bh_l": 0.0, "bz_l": .07, "bx_l": .035, "fp_l": 0, "sy": 5, "pyaw": 2, "ae_r": 52, "ay_r": 30, "ar_r": -4, "hx_r": .30, "hh_r": -.58, "hz_r": .42, "bh_r": 0.0, "bz_r": .42, "bx_r": .10}),
         (.76, {"bh_r": .06, "bz_r": .16, "py": -.075}), (.92, {"bh_r": 0.0, "bz_r": -.05, "bx_r": .035, "py": -.066})]
    return poses(1.05, k, start=SWEEP_THROUGH, end=STAND)


BACK_COCK = {**SWEEP_THROUGH, "sy": 52, "hy": -50, "hx_r": -.28, "hh_r": -.20, "hz_r": .60, "ae_r": 12, "ay_r": -68, "ar_r": 84, "py": -.20, "fp_l": 16, "cu_r": 3, "ey_r": .1, "sp": 11}
BACK_OUT = {**SWEEP_BACK, "py": -.25, "px": -.10, "pyaw": -22, "sy": -38, "hy": 30, "sp": 16, "ppitch": 9, "jaw": 24, "hx_r": .78, "hh_r": -.38, "hz_r": -.06, "ae_r": -4, "ay_r": 104, "ar_r": 82,
            "ex_r": .1, "ey_r": -.5, "ez_r": -.9, "bz_l": .36, "bz_r": -.34, "fp_r": 26, "fy_r": 30, "cf_r": -16, "hx_l": .34, "hh_l": -.46, "hz_l": .44}
BACKHAND_HIT, BACKHAND_DUR = .36, .68


def backhand():
    """The second half of the sweep: he catches the axe at the end of its arc, steps through and hauls it back the
    other way. Starts where `sweep` ended; crosses in front of him at BACKHAND_HIT."""
    k = [(.23, BACK_COCK), (.285, {c: SWEEP_THROUGH[c] for c in ("bx_l", "bx_r", "fy_l", "fy_r")}), (.30, {"pyaw": 14, "sy": 36, "hx_r": -.30, "hz_r": .56, "ay_r": -80, "ae_r": -4, "hy": -30, "px": .04, "pz": .12, "ppitch": 18}),
         (BACKHAND_HIT, {"pyaw": -6, "sy": -2, "px": -.03, "pz": .18, "py": -.27, "ppitch": 19, "hx_r": .30, "hh_r": -.36, "hz_r": .84, "ay_r": 0, "ae_r": -13, "ar_r": 86, "cf_r": 8, "hy": -4, "fp_r": 34, "fp_l": 0, **{c: BACK_OUT[c] for c in ("bx_l", "bx_r", "fy_l", "fy_r")}, "ex_r": .9, "ey_r": -.4, "ez_r": -.2, "jaw": 26}),
         (.40, {"ay_r": 62, "hx_r": .66, "hz_r": .40, "sy": -26, "pyaw": -16, "ae_r": -12}), (.45, {**BACK_OUT, "sy": -44, "ay_r": 112, "ae_r": -8, "py": -.30}), (BACKHAND_DUR, BACK_OUT)]
    ch, n = poses(BACKHAND_DUR, k, lag=.08, start=SWEEP_THROUGH, end=BACK_OUT)
    far = GO["backhand"][0]
    return steps(ch, n, "backhand", l=[(0, -.38, 0), (.24, -.38, 0), (.31, .80, .15), (.36, far + .36, .01), (.367, far + .36, 0), (BACKHAND_DUR, far + .36, 0)],
                 r=[(0, .42, 0), (.28, .42, 0), (.30, .47, .025), (.34, .95, .07), (.39, far - .34, .012), (.40, far - .34, 0), (BACKHAND_DUR, far - .34, 0)])


def backhand_recover():
    k = [(.32, {"py": -.17, "sy": -18, "pyaw": -10, "hy": 14, "hx_r": .60, "hh_r": -.46, "hz_r": .36, "ae_r": 28, "ay_r": 62, "ar_r": 26, "fp_r": 6, "jaw": 7, "sp": 14}),
         (.52, {"bh_r": .06, "bz_r": -.18, "bx_r": .08, "fp_r": 0, "bh_l": 0.0, "bz_l": .36}), (.70, {"bh_r": 0.0, "bz_r": -.05, "bx_r": .035, "hx_r": .46, "hh_r": -.54, "hz_r": .40, "ae_r": 56, "ay_r": 50, "ar_r": 6, "bh_l": 0.0, "bz_l": .36}), (.90, {"bh_l": .05, "bz_l": .19, "py": -.075}), (1.06, {"bh_l": 0.0, "bz_l": .07, "py": -.066})]
    return poses(1.22, k, start=BACK_OUT, end=STAND)


# ---- the boot ------------------------------------------------------------------------------------
KICK_HIT, KICK_DUR = .20, .48
KICK_OUT = {"py": -.10, "px": -.17, "pz": .16, "ppitch": -17, "pyaw": -14, "proll": -3, "sp": 6, "sy": 14, "sr": -4, "np": 8, "hp": 12, "hy": 0, "jaw": 24,
            "bz_l": 1.10, "bh_l": .92, "bx_l": -.24, "fp_l": -46, "fy_l": 2, "kx_l": .16, "bz_r": -.05, "bx_r": .035, "fy_r": 22,
            "hx_r": .62, "hh_r": -.42, "hz_r": .06, "ae_r": 52, "ay_r": 82, "hx_l": .66, "hh_l": -.36, "hz_l": -.22, "ay_l": -40, "cu_l": 10, "cu_r": 8}
_KICK_END = {**KICK_OUT, "bz_l": 1.00, "bh_l": .84, "ppitch": -11, "pz": .10, "hp": 18, "jaw": 14}


def kick():
    """The knee comes up to his belly, the hips go in behind it and the sole goes out flat, at KICK_HIT. Then he
    leaves it hanging there and looks at what he has done."""
    k = [(.06, {"py": -.15, "sp": 15, "ppitch": 4, "px": -.08, "bh_l": .16, "bz_l": .02}),
         (.12, {"py": -.13, "px": -.15, "pz": -.03, "ppitch": 1, "pyaw": 6, "sp": 17, "sy": -8, "bz_l": .28, "bh_l": .76, "fp_l": 4, "bx_l": -.04, "kx_l": .24, "fy_r": 18, "hx_l": .48, "hz_l": .30, "hh_l": -.46, "ae_r": 62, "ay_r": 56, "hz_r": .30, "hp": 14}),
         (.165, {"bz_l": .66, "bh_l": .86, "bx_l": -.16, "fp_l": -32}), (KICK_HIT, KICK_OUT), (.25, {"bz_l": 1.14, "ppitch": -20, "pz": .20}), (.36, KICK_OUT), (KICK_DUR, _KICK_END)]
    ch, n = poses(KICK_DUR, k, lag=.25, start=STAND, end=_KICK_END)
    return add(ch, n, cu_l=shake(n, KICK_HIT, 4, 8, .08), cu_r=shake(n, KICK_HIT, 4, 8, .08), hr=shake(n, KICK_HIT, 2.5, 9, .08)), n


def kick_recover():
    """The foot comes down in front of him, with all of him on it, and he straightens over the man on the ground."""
    k = [(.16, {"bz_l": .60, "bh_l": .46, "fp_l": -14, "ppitch": 0, "px": -.12, "sp": 12}), (.30, {"bz_l": .34, "bh_l": 0.0, "fp_l": 0, "px": .02, "py": -.17, "pz": .10, "ppitch": 8, "sp": 17, "bx_l": .035, "hp": 14, "hx_l": .50, "hz_l": .10, "hh_l": -.70}),
         (.44, {"bh_l": 0.0, "bz_l": .34, "py": -.12, "sp": 12}), (.55, {"bh_l": .05, "bz_l": .19, "py": -.09, "pz": .02}), (.66, {"bh_l": 0.0, "bz_l": .07, "py": -.05})]
    ch, n = poses(.75, k, lag=.5, start=_KICK_END, end=STAND)
    return add(ch, n, py=shake(n, .30, -.012, 6, .10), cu_l=shake(n, .30, 3, 7, .1)), n


# ---- the lantern ---------------------------------------------------------------------------------
GUARD = {"bz_l": .22, "bz_r": -.20, "fy_l": 4, "fy_r": 22, "bx_l": .05, "bx_r": .07, "py": -.12, "pz": .03, "pyaw": -16, "ppitch": 5, "sp": 9, "sy": -14, "np": 4, "hp": 6, "hy": 24, "hr": 3, "jaw": 6,
         "hx_l": .34, "hh_l": -.10, "hz_l": .84, "ay_l": -66, "af_l": .15, "ex_l": .55, "ey_l": -1.0, "ez_l": -.1, "cu_l": 9, "cf_l": 20,
         "hx_r": .56, "hh_r": -.54, "hz_r": .24, "ae_r": 54, "ay_r": 66, "ex_r": .9, "ey_r": -.2, "ez_r": -.6}


def guard_raise():
    """The arm swings up from the shoulder in one long arc, past where it stops; the hips brace behind it."""
    k = [(.10, {"py": -.10, "sp": 12, "sy": 6, "hz_l": -.02, "hh_l": -.84, "hx_l": .44, "cf_l": -6, "ex_l": .7, "ey_l": -.6, "ez_l": -.7, "bh_r": .05, "bz_r": -.10}), (.20, {"hh_l": -.58, "hz_l": .56, "hx_l": .46, "cf_l": 12, "bh_r": 0.0, "bz_r": -.20}),
         (.31, {**{c: GUARD[c] for c in ("ex_l", "ey_l", "ez_l", "sy", "pyaw", "hy")}, "hh_l": .02, "hz_l": .86, "hx_l": .36, "cu_l": 13, "cf_l": 23, "sp": 5, "bh_l": 0.0, "bz_l": .07}), (.36, {"bh_l": .04, "bz_l": .15}), (.45, {**GUARD, "bh_l": 0.0, "hh_l": -.13})]
    return poses(.55, k, lag=.4, start=STAND, end=GUARD)


def guard():
    """Standing behind the light, drinking whatever is thrown at it."""
    dur = 2.0
    t, n = _time(dur)
    w = 2 * np.pi / dur
    ch = {k: np.full(n, float(v)) for k, v in GUARD.items()}
    return add(ch, n, py=.006 * np.sin(w * t), sp=1.2 * np.sin(w * t + .5), hh_l=.014 * np.sin(w * t + .3) + .006 * np.sin(3 * w * t), hz_l=.008 * np.sin(2 * w * t), hr=1.5 * np.sin(w * t), ae_r=1.4 * np.sin(w * t - .6), cu_l=1.2 * np.sin(w * t)), n


GUARD_SPEED, GUARD_DUR = 1.05, 1.30


def guard_walk():
    """Step by step towards him, the lantern held out like a door that will not open."""
    t, n = _time(GUARD_DUR)
    w = 2 * np.pi / GUARD_DUR
    ch = {k: np.full(n, float(v)) for k, v in GUARD.items() if k[:2] not in ("bz", "bh", "fp")}
    ch.update(_feet(t, GUARD_DUR, GUARD_SPEED, WALK_FEET, .64, .44, .02, .09, 24, 10))
    ch["fy_l"], ch["fy_r"] = np.full(n, 4.0), np.full(n, 18.0)
    over = np.sin(w * (t - .05))
    return add(ch, n, py=-.030 - .024 * np.cos(2 * w * (t - .10)), px=.055 * over, proll=-2.4 * np.sin(w * (t - .13)), pyaw=-4.0 * np.cos(w * t), sp=1.6 * np.cos(2 * w * (t - .22)), sy=6.0 * np.cos(w * (t - .09)),
               hh_l=.014 * np.cos(2 * w * (t - .2)), hy=-2 * np.cos(w * t), hr=-1.6 * over, ae_r=3 * np.cos(w * (t - .2)), cu_l=1.4 * np.cos(2 * w * (t - .24))), n


def guard_lower():
    k = [(.20, {"hh_l": -.42, "hz_l": .62, "hx_l": .44, "ex_l": .7, "ey_l": -.7, "ez_l": -.4, "sp": 10, "bh_l": .05, "bz_l": .14, "bh_r": 0.0, "bz_r": -.20}), (.30, {"bh_l": 0.0, "bz_l": .07}), (.36, {"bh_r": .04, "bz_r": -.12}), (.45, {"bh_r": 0.0, "bz_r": -.05})]
    return poses(.50, k, lag=.6, start=GUARD, end=STAND)


RELEASE_OUT = .62


def release():
    """What the lantern drank comes out again: he hauls it back, thrusts it up, and hangs on to it while it empties."""
    draw = {**GUARD, "hh_l": -.34, "hz_l": .46, "hx_l": .26, "sp": 15, "sy": 8, "pyaw": -6, "py": -.20, "ppitch": 8, "hp": 14, "jaw": 4, "cu_l": 2}
    out = {**GUARD, "hh_l": .16, "hz_l": .88, "hx_l": .24, "ay_l": -56, "sp": -7, "sy": -20, "pyaw": -18, "py": -.09, "ppitch": -4, "hp": -10, "hy": 26, "jaw": 32, "cu_l": 20, "cf_l": 16, "hx_r": .66, "hh_r": -.46, "hz_r": .22, "ae_r": 46, "ay_r": 76, "bz_l": .34}
    k = [(.24, {**draw, "bh_l": 0.0}), (.42, {"bh_l": .06, "bz_l": .28}), (RELEASE_OUT, {**out, "bh_l": 0.0}), (.85, {**out, "sp": -9, "hh_l": .19}), (1.35, {**out, "sp": -7}),
         (1.62, {"hh_l": -.20, "hz_l": .56, "hx_l": .30, "sp": 8, "hp": 6, "jaw": 8, "py": -.13, "ppitch": 5, "hx_r": .50, "ae_r": 58, "bh_r": 0.0, "bz_r": -.20, "bh_l": 0.0, "bz_l": .34}),
         (1.72, {"bh_l": .05, "bz_l": .18}), (1.82, {"bh_l": 0.0, "bz_l": .07}), (1.90, {"bh_r": .04, "bz_r": -.12}), (1.98, {"bh_r": 0.0, "bz_r": -.05})]
    ch, n = poses(2.05, k, lag=.7, start=GUARD, end=STAND)
    t = np.arange(n) / FPS
    on = np.clip((t - RELEASE_OUT) / .06, 0, 1) * np.clip((1.45 - t) / .25, 0, 1)
    return add(ch, n, hh_l=.012 * np.sin(t * 2 * np.pi * 9) * on, hz_l=.010 * np.sin(t * 2 * np.pi * 7.3) * on, jaw=2 * np.sin(t * 2 * np.pi * 10) * on, sp=.7 * np.sin(t * 2 * np.pi * 8) * on, cu_l=1.5 * np.sin(t * 2 * np.pi * 9.5) * on), n


# ---- the rest of him -----------------------------------------------------------------------------


ROAR_DRINK, ROAR_BURST = .85, 2.20


def roar():
    """His twin is dead. He looks, and cannot take it in; he holds out the lantern and his brother's fire goes into
    it (from ROAR_DRINK); it is more than he can hold, it bends him double; then all of it comes up (ROAR_BURST)."""
    low = {"py": -.15, "ppitch": 10, "sp": 24, "np": 12, "hp": 32, "hy": -10, "jaw": 0, "hz_r": .38, "hx_r": .42, "hh_r": -.62, "ae_r": 58, "ay_r": 46, "hx_l": .20, "hz_l": .34, "hh_l": -.72, "cf_l": 18, "cf_r": 14, "cu_l": 5, "cu_r": 3}
    take = {"py": -.10, "ppitch": 2, "sp": 4, "np": 4, "hp": 4, "hy": 8, "jaw": 10, "hx_l": .22, "hh_l": .22, "hz_l": .74, "ay_l": -60, "af_l": .15, "ex_l": .8, "ey_l": -.7, "ez_l": 0.0, "cu_l": 14, "cf_l": 18, "cf_r": 4, "hx_r": .48, "hh_r": -.56, "hz_r": .36, "ae_r": 60, "ay_r": 50}
    bend = {"py": -.30, "pz": -.06, "ppitch": 18, "sp": 38, "np": 14, "hp": 40, "hy": 0, "jaw": 4, "hx_l": .16, "hh_l": -.44, "hz_l": .46, "ay_l": -48, "cf_l": 24, "cf_r": 24, "cu_l": 14, "cu_r": 14,
            "hx_r": .46, "hh_r": -.50, "hz_r": .50, "ae_r": 50, "ay_r": 50, "bx_l": .10, "bx_r": .10, "bz_l": .12, "bz_r": -.10, "fy_l": 16, "fy_r": 18}
    up = {"py": -.07, "pz": -.03, "ppitch": -8, "sp": -24, "np": -8, "hp": -30, "hy": 0, "jaw": 38, "cu_l": 18, "cu_r": 18, "cf_l": -22, "cf_r": -22,
          "hx_r": .84, "hh_r": .06, "hz_r": .08, "ae_r": 62, "ay_r": 78, "ar_r": -10, "ex_r": .4, "ey_r": -.9, "ez_r": -.4,
          "hx_l": .86, "hh_l": .10, "hz_l": .14, "ay_l": -20, "ex_l": .4, "ey_l": -.9, "ez_l": -.4, "bx_l": .10, "bx_r": .10, "bz_l": .12, "bz_r": -.10, "fy_l": 16, "fy_r": 18}
    k = [(.40, low), (.62, {**low, "sp": 26, "hp": 35}), (ROAR_DRINK, take), (1.30, {**take, "hh_l": .27, "sp": 1, "hp": -2, "jaw": 16}), (1.48, {"bh_l": .05, "bh_r": 0.0}), (1.58, {"bh_l": 0.0, "bz_l": .12, "bx_l": .10}), (1.64, {"bh_r": .05}), (1.76, bend), (1.78, {"bh_r": 0.0}),
         (2.06, {**bend, "sp": 41, "py": -.34, "hp": 44}), (ROAR_BURST + .04, up), (2.45, {**up, "sp": -27, "hp": -34, "jaw": 42}), (3.05, {**up, "sp": -23, "jaw": 37}),
         (3.34, {"sp": 8, "hp": 4, "jaw": 14, "py": -.14, "ppitch": 6, "hx_r": .50, "hh_r": -.52, "ae_r": 58, "ay_r": 54, "hx_l": .52, "hh_l": -.62, "bh_r": 0.0, "bh_l": 0.0, "bx_l": .10, "bz_l": .12, "bx_r": .10, "bz_r": -.10}),
         (3.44, {"bh_l": .04, "bx_l": .06}), (3.54, {"bh_l": 0.0, "bx_l": .035, "bz_l": .07, "bh_r": 0.0, "bx_r": .10, "bz_r": -.10}), (3.60, {"bh_r": .04, "bx_r": .06}), (3.68, {"bh_r": 0.0, "bx_r": .035, "bz_r": -.05})]
    ch, n = poses(3.75, k, start=STAND, end=STAND)
    t = np.arange(n) / FPS
    on = np.clip((t - ROAR_BURST) / .12, 0, 1) * np.clip((3.2 - t) / .3, 0, 1)
    held = np.clip((t - 1.62) / .25, 0, 1) * np.clip((ROAR_BURST - t) / .06, 0, 1)            # it shakes him before it breaks out
    j = np.sin(t * 2 * np.pi * 10.5) * (on + .8 * held)
    return add(ch, n, hp=1.4 * j, hr=1.6 * np.sin(t * 2 * np.pi * 7.3) * on, jaw=2.0 * j * on, sp=.8 * j, cu_l=1.8 * j, cu_r=1.8 * np.sin(t * 2 * np.pi * 9.1) * (on + held), ae_r=1.6 * np.sin(t * 2 * np.pi * 8.2) * (on + held)), n


DOZE = {"py": -.075, "px": -.02, "ppitch": 7, "sp": 24, "sr": -3, "sy": -3, "np": 22, "hp": 40, "hy": 9, "hr": -9, "jaw": 9, "hw": .5, "bz_l": .07, "bz_r": -.05, "fy_l": 13, "fy_r": 13, "bx_l": .05, "bx_r": .05,
        "cf_l": 16, "cf_r": 16, "cu_l": -4, "cu_r": -4, "hx_r": .36, "hh_r": -.70, "hz_r": .36, "ae_r": 60, "ay_r": 40, "ex_r": .9, "ey_r": -.3, "ez_r": -.7, "hx_l": .24, "hh_l": -.84, "hz_l": .20}


def doze():
    """On duty: asleep on his feet, chin on his gorget, the axe sagging towards the stone."""
    dur = 5.0
    t, n = _time(dur)
    w = 2 * np.pi / dur
    br = np.sin(w * t) + .22 * np.sin(2 * w * t + .8)
    late = np.sin(w * t - .5)
    ch = {k: np.full(n, float(v)) for k, v in DOZE.items()}
    return add(ch, n, py=.007 * br, sp=-3.0 * br, ppitch=-.6 * br, hp=-1.5 * late, hr=1.0 * np.sin(w * t + 1), cu_l=2.4 * late, cu_r=2.4 * late, jaw=4 * late, px=.008 * np.sin(w * t - 1),
               hh_r=.008 * late, hh_l=.010 * late), n


def wake():
    """A noise. He raises his head, then the lantern to see who it is, and then the axe."""
    see = {"hy": 6, "hp": 2, "hr": 4, "jaw": 4, "sp": 5, "np": 4, "hw": .75, "sy": -14, "ppitch": 2, "py": -.06, "hx_l": .44, "hh_l": .10, "hz_l": .70, "hx_r": .38, "hh_r": -.66, "hz_r": .36, "ae_r": 62, "ay_r": 44, "ay_l": -62, "af_l": .1, "ex_l": .8, "ey_l": -.7, "ez_l": 0.0, "cu_l": 12, "cf_l": 16}
    k = [(.30, {"hp": 36, "hr": -4, "jaw": 3}), (.48, {"hp": 8, "hy": 16, "hr": -5, "np": 8, "sp": 18, "hw": .75}), (.80, {"hp": 6, "hy": -12, "hr": 2, "sp": 15}), (1.05, {"hp": 6, "hy": -10}), (1.65, see), (2.35, {**see, "hh_l": .14, "hy": 2, "hr": 7, "sp": 8, "np": 0, "pz": .03}),
         (2.62, {"jaw": 20, "hr": 0, "hp": 6}), (2.95, {"hh_l": -.45, "hz_l": .52, "hx_l": .36, "ay_l": -50, "af_l": .35, "sy": 8, "sp": 10, "py": -.11, "hx_r": .44, "hh_r": -.42, "hz_r": .40, "ae_r": 58, "ay_r": 44, "cu_r": 8, "jaw": 12, "bh_r": 0.0, "bz_r": -.05}),
         (3.12, {"bh_r": .06}), (3.32, {"bh_r": 0.0, "bz_r": -.05, "bx_r": .035, "fy_r": 9, "py": -.12, "ae_r": 64, "hh_r": -.62, "hx_r": .38, "sp": 12, "bh_l": 0.0}), (3.48, {"bh_l": .04}), (3.62, {"bh_l": 0.0, "bx_l": .035, "fy_l": 9, "py": -.07})]
    return poses(3.9, k, start=DOZE, end=STAND)


def hit():
    """Hardly noticed: the iron rings, the head goes, the feet stay."""
    k = [(.07, {"sp": -3, "sy": -10, "pz": -.035, "hp": -8, "hy": -14, "hr": -8, "jaw": 14, "cu_l": 8, "cu_r": 9, "cf_r": -8, "hz_l": .02, "hz_r": .06}), (.20, {"sp": 9, "sy": -5, "hp": 10, "hr": -2, "py": -.065, "pz": -.02, "jaw": 8})]
    ch, n = poses(.50, k, lag=.4, start=STAND, end=STAND)
    return add(ch, n, hr=shake(n, .06, 2, 11, .08)), n


def stagger():
    """This one he noticed. Two steps back, the arms thrown out to keep the belly over the feet."""
    k = [(.10, {"sp": -13, "ppitch": -9, "sy": -16, "pz": -.12, "py": -.08, "hp": -20, "hy": -10, "hr": -9, "jaw": 24, "cu_l": 12, "cu_r": 12, "hx_l": .66, "hh_l": -.40, "hz_l": .26, "hx_r": .62, "hh_r": -.42, "hz_r": .30, "ae_r": 52, "ay_r": 62, "ey_l": -.5, "ey_r": -.5, "bh_r": .04, "bz_r": -.14, "fp_l": -4}),
         (.26, {"bh_r": 0.0, "bz_r": -.44, "fy_r": 24, "pz": -.24, "py": -.17, "sp": -4, "ppitch": -6, "bh_l": 0.0, "bz_l": .07, "fp_l": -9}), (.36, {"bh_l": .08, "bz_l": -.08, "fp_l": 0}), (.54, {"bh_l": 0.0, "bz_l": -.22, "py": -.23, "pz": -.30, "sp": 22, "ppitch": 9, "sy": 10, "hp": 20, "hy": 4, "hr": 6, "jaw": 10, "hx_l": .50, "hh_l": -.62, "hz_l": .24, "hx_r": .44, "hh_r": -.62, "hz_r": .38, "ae_r": 48, "ay_r": 50, "cu_l": 2, "cu_r": 2}),
         (.86, {"py": -.20, "sp": 25, "hp": 22, "hr": 7, "pz": -.27, "bh_r": 0.0, "bz_r": -.44, "bh_l": 0.0, "bz_l": -.22}), (1.05, {"bh_l": .07, "bz_l": -.06, "hp": 8, "sp": 15, "py": -.14, "pz": -.18}), (1.22, {"bh_l": 0.0, "bz_l": .07, "bh_r": 0.0, "bz_r": -.44, "pz": -.10}), (1.38, {"bh_r": .06, "bz_r": -.22}), (1.54, {"bh_r": 0.0, "bz_r": -.05, "fy_r": 9, "pz": -.01, "py": -.062})]
    ch, n = poses(1.7, k, lag=.6, start=STAND, end=STAND)
    return add(ch, n, hr=shake(n, .08, 3, 9, .12)), n


DEATH_KNEES, DEATH_FALL = .95, 1.95


def death():
    """The knees go first, then he kneels there a moment, looking at nothing, and comes down like a wall."""
    kneel = {"py": -.80, "pz": -.10, "ppitch": 4, "sp": 16, "hp": 26, "hr": 9, "jaw": 12, "bz_l": -.46, "bz_r": -.58, "bx_l": .10, "bx_r": .08, "fp_l": 62, "fp_r": 62, "kx_l": .55, "kx_r": .5,
             "hx_r": .42, "hh_r": -.76, "hz_r": .30, "ae_r": -8, "ay_r": 26, "ar_r": -60, "hx_l": .56, "hh_l": -.52, "hz_l": .26, "cu_l": -6, "cu_r": -8, "cf_l": 14, "cf_r": 14}
    flat = {"py": -.915, "pz": .30, "ppitch": 84, "proll": 3, "sp": 7, "sy": -5, "np": -16, "hp": 66, "hy": 26, "hr": 10, "hw": .3, "jaw": 20, "bz_l": -.74, "bz_r": -.80, "fp_l": 86, "fp_r": 84, "bh_l": .02, "bh_r": .02, "kx_l": .5, "kx_r": .5,
            "hx_r": .68, "hh_r": -.36, "hz_r": .42, "ae_r": -16, "ay_r": 30, "ar_r": -88, "ey_r": .5, "ez_r": -.4, "hx_l": .74, "hh_l": -.30, "hz_l": .34, "ay_l": -60, "ey_l": .4, "ez_l": -.4, "cu_l": 4, "cu_r": 2, "grip_r": .55, "grip_l": .45, "carry": .4}
    k = [(.16, {"sp": -9, "ppitch": -6, "pz": -.06, "hp": -16, "hy": 12, "jaw": 28, "cu_r": 10, "cu_l": 10, "hx_l": .5, "hh_l": -.5, "hx_r": .5, "hh_r": -.5, "ae_r": 50, "ay_r": 56}),
         (.55, {"py": -.36, "pz": -.02, "sp": 14, "ppitch": 8, "hp": 18, "jaw": 14, "bz_l": -.12, "bz_r": -.26, "fp_l": 24, "fp_r": 34, "ae_r": 26, "ay_r": 44}), (DEATH_KNEES, kneel), (1.06, {"py": -.77, "sp": 22, "hp": 32}), (1.40, {**kneel, "sp": 13, "hp": 14, "hr": 13, "jaw": 7}),
         (1.62, {"ppitch": 20, "sp": 17, "hp": 30, "pz": 0.0, "py": -.82, "bz_l": -.50, "bz_r": -.62}), (DEATH_FALL, flat), (2.04, {"py": -.86, "ppitch": 82}), (2.18, flat), (2.8, flat)]
    ch, n = poses(2.8, k, lag=.3, start=STAND, end=flat)
    return add(ch, n, hr=shake(n, DEATH_FALL, 3, 7, .1), cu_l=shake(n, DEATH_FALL, 3, 8, .1)), n


LOOPS = {"idle", "walk", "run", "turn", "doze", "guard", "guard_walk"}
_RAW = {f.__name__: f for f in (idle, walk, run, turn, chop_windup, chop, chop_recover, sweep_windup, sweep, sweep_recover, backhand, backhand_recover, kick, kick_recover, guard_raise, guard, guard_walk, guard_lower, release, roar, doze, wake, hit, stagger, death)}
CLIPS = {k: (lambda f=f: finish(f(), BITE if f in (chop, chop_recover) else 0.0)) for k, f in _RAW.items()}
JOINS = [("chop_windup", "chop"), ("chop", "chop_recover"), ("sweep_windup", "sweep"), ("sweep", "sweep_recover"), ("sweep", "backhand"), ("backhand", "backhand_recover"),
         ("kick", "kick_recover"), ("guard_raise", "guard"), ("guard_raise", "release"), ("guard", "guard_lower")]
# The game melts these into one another (blendSeconds in enemy_animator.cpp): only the man himself has to join.
MELTS = {"kick_recover", "guard", "release", "guard_lower"}
SPEED = {"walk": WALK_SPEED, "run": RUN_SPEED, "guard_walk": GUARD_SPEED}
EVENTS = {"chop": {"hit": CHOP_HIT}, "sweep": {"hit": SWEEP_HIT}, "backhand": {"hit": BACKHAND_HIT}, "death": {"knees": DEATH_KNEES, "fall": DEATH_FALL}, "roar": {"drink": ROAR_DRINK, "roar": ROAR_BURST},
          "kick": {"hit": KICK_HIT}, "release": {"out": RELEASE_OUT}}


def solved(name):
    """A clip with everything in it: global rotations and positions of all joints."""
    import hang
    ch, n = CLIPS[name]()
    R, P = solve(ch, n)
    # the hanging parts take seconds to work out: kept until the motion or anything they depend on changes
    go = gone(name, n)
    h = hashlib.sha1(np.round(np.concatenate([R.ravel(), P.ravel(), go]), 6).tobytes())
    for f in ("hang", "rig", "gear"):
        h.update((HERE / f"{f}.py").read_bytes())
    f = CACHE / f"{name}.npz"
    if f.exists():
        z = np.load(f)
        if str(z["key"]) == h.hexdigest():
            return z["R"], z["P"]
    P = P + go[:, None, None] * [0, 0, 1.0]                             # what hangs on him feels the lunge
    R, P = hang.hang(R, P, name in LOOPS, (0, 0, -SPEED.get(name, 0.0)))
    P = P - go[:, None, None] * [0, 0, 1.0]
    CACHE.mkdir(parents=True, exist_ok=True)
    np.savez(f, R=R, P=P, key=h.hexdigest())
    return R, P


def solve_all(names=None, jobs=2):
    """Works the clips out side by side and leaves them in the cache."""
    from concurrent.futures import ProcessPoolExecutor
    with ProcessPoolExecutor(jobs) as pool:
        list(pool.map(solved, sorted(names or CLIPS, key=lambda k: k not in LOOPS)))
