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
    for _ in range(6):
        R, P = solve(ch, n)
        y = np.einsum("tb,pb->tp", R[:, i, 1], X - rig.rest("axe")) + P[:, i, 1:2]
        deep = np.maximum(touch - y.min(1), 0)
        if deep.max() < .002:
            break
        deep = np.maximum(deep, np.convolve(np.pad(deep, 3, mode="edge"), k, "valid"))
        ch["ae_r"] = np.broadcast_to(ch.get("ae_r", BASE["ae_r"]), (n,)) + np.degrees(deep / 1.0)
    return ch, n


def finish(c, touch=0.0):
    ch, n = on_feet(*c)
    return clear_floor(ch, n, touch)


# ---- standing about ------------------------------------------------------------------------------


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
    ch["ae_r"] = BASE["ae_r"] + 1.6 * np.sin(2 * w * t - 1.0)
    ch["ay_l"] = BASE["ay_l"] + 2.0 * np.sin(w * t)
    return ch, n


STAND = {"bz_l": .07, "bz_r": -.05, "fy_l": 9.0, "fy_r": 9.0, "bx_l": .035, "bx_r": .035, "py": -.045, "sp": 6.5, "ppitch": 1.5, "hp": 5.0, "jaw": 2.0}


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
RUN_SPEED, RUN_DUR = 3.90, 52 / 60
RUN_FEET, RUN_DUTY = {"l": .02, "r": .52}, .36


def walk():
    """A gaoler's walk: the weight dropped onto each foot, the belly swung round after it."""
    t, n = _time(WALK_DUR)
    w = 2 * np.pi / WALK_DUR
    c = np.cos(w * (t - .02 * WALK_DUR))                        # +1 when the left foot lands
    ch = _feet(t, WALK_DUR, WALK_SPEED, WALK_FEET, WALK_DUTY, .50, -.045, .115, 30, 13)
    over = np.sin(w * (t - .05))                                # +1 over the left foot
    ch.update({"py": -.112 - .034 * np.cos(2 * w * (t - .10)), "px": .070 * over, "pz": .018 * np.sin(2 * w * (t - .05)), "proll": -3.4 * np.sin(w * (t - .13)), "pyaw": -7.5 * c,
               "ppitch": 4 + 1.4 * np.cos(2 * w * (t - .16)), "sp": 8 + 2.4 * np.cos(2 * w * (t - .22)), "sy": 13.5 * np.cos(w * (t - .09)), "sr": 4.4 * np.sin(w * (t - .20)),
               "hy": -4.2 * np.cos(w * (t - .12)), "hp": 5 + 2.0 * np.cos(2 * w * (t - .26)), "hr": -2.2 * over, "jaw": 3 + 1.5 * np.cos(2 * w * (t - .2)),
               "cu_l": 1 + 2.2 * np.cos(2 * w * (t - .24)), "cu_r": 1 + 2.2 * np.cos(2 * w * (t - .24)),
               "hz_r": BASE["hz_r"] + .02 + .135 * np.cos(w * (t - .14)), "hh_r": BASE["hh_r"] + .02 + .02 * np.cos(2 * w * (t - .2)), "ae_r": -29 + 7 * np.cos(w * (t - .22)),
               "hx_r": BASE["hx_r"] + .03, "hz_l": BASE["hz_l"] - .075 * np.cos(w * (t - .14)), "hh_l": BASE["hh_l"] + .015 * np.cos(2 * w * (t - .22))})
    return ch, n


def run():
    """He leans, and has to keep up with his own belly."""
    t, n = _time(RUN_DUR)
    w = 2 * np.pi / RUN_DUR
    c = np.cos(w * (t - .02 * RUN_DUR))
    ch = _feet(t, RUN_DUR, RUN_SPEED, RUN_FEET, RUN_DUTY, .54, -.075, .24, 40, 6, .55)
    over = np.sin(w * t)
    ch.update({"py": -.165 - .050 * np.cos(2 * w * (t - .115)), "px": .045 * over, "proll": -3.0 * np.sin(w * (t - .07)), "pyaw": -12 * c, "ppitch": 13 + 2.5 * np.cos(2 * w * (t - .14)),
               "sp": 13 + 3.2 * np.cos(2 * w * (t - .15)), "sy": 22 * np.cos(w * (t - .06)), "sr": 4.5 * np.sin(w * (t - .10)), "np": 0, "hw": .85,
               "hy": -4 * np.cos(w * (t - .08)), "hp": 5 + 2.2 * np.cos(2 * w * (t - .17)), "jaw": 8 + 3 * np.cos(2 * w * (t - .1)),
               "cu_l": 5 + 3 * np.cos(2 * w * (t - .16)), "cu_r": 5 + 3 * np.cos(2 * w * (t - .16)), "cf_r": 6, "cf_l": 6,
               "hx_r": .46, "hh_r": -.60 + .035 * np.cos(2 * w * (t - .16)), "hz_r": .10 + .20 * np.cos(w * (t - .09)), "ae_r": 24 + 9 * np.cos(w * (t - .14)), "ay_r": 2, "ar_r": -14,
               "hx_l": .40, "hh_l": -.62 + .035 * np.cos(2 * w * (t - .16)), "hz_l": .20 - .15 * np.cos(w * (t - .09)), "ay_l": -55, "ez_l": -.8, "ez_r": -.9})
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
               "hz_r": BASE["hz_r"] + .05 * np.sin(w * (t - .2)), "ae_r": -29 + 3 * np.sin(w * (t - .3)), "hz_l": BASE["hz_l"] - .04 * np.sin(w * (t - .2))})
    return ch, n


# ---- the axe -------------------------------------------------------------------------------------
# Every blow is three clips: <name>_windup, <name>, <name>_recover. Each starts on the pose the last one ended on.

CHOP_UP = {"py": -.10, "pz": -.16, "px": -.06, "pyaw": -16, "ppitch": -7, "proll": 1.5, "sp": -13, "sy": -24, "sr": -7, "np": 14, "hp": 9, "hy": 22, "jaw": 14,
           "bz_l": .34, "bx_l": .03, "fy_l": 4, "bz_r": -.30, "bx_r": .05, "fy_r": 26,
           "cu_r": 26, "cf_r": -8, "hx_r": .20, "hh_r": .66, "hz_r": -.02, "ex_r": .9, "ey_r": .3, "ez_r": .55, "ae_r": 142, "ay_r": 6, "ar_r": 0,
           "cu_l": 4, "cf_l": 14, "hx_l": .34, "hh_l": -.42, "hz_l": .56, "ay_l": -42, "ey_l": -.4}
CHOP_DOWN = {"py": -.39, "pz": .20, "px": .05, "pyaw": 12, "ppitch": 20, "proll": -2, "sp": 38, "sy": 20, "sr": 6, "np": -12, "hp": 14, "hy": -10, "jaw": 20,
             "bz_l": .52, "bx_l": .03, "fy_l": 4, "bz_r": -.30, "bx_r": .05, "fy_r": 26, "fp_r": 26,
             "cu_r": -4, "cf_r": 24, "hx_r": -.10, "hh_r": -.88, "hz_r": .52, "ex_r": .8, "ey_r": .0, "ez_r": -.5, "ae_r": -52, "ay_r": 0, "ar_r": 0,
             "cu_l": 10, "cf_l": -6, "hx_l": .60, "hh_l": -.46, "hz_l": -.16, "ay_l": -30, "ey_l": 0.0}
CHOP_HIT = .30
BITE = -.07                         # the edge goes this far into the stone


def chop_windup():
    k = [(.0, {}), (.38, {**{c: CHOP_UP[c] * .5 + STAND.get(c, BASE[c]) * .5 for c in ("py", "pz", "px", "pyaw", "ppitch", "sp", "sy")}, "sp": 9, "bh_r": .07, "bz_r": -.20,
                         "hx_r": .42, "hh_r": -.36, "hz_r": .30, "ae_r": 42, "ay_r": 12, "ex_r": 1.0, "ey_r": -.1, "ez_r": -.4, "hy": 6}),
         (.55, {"bh_r": 0.0, "bz_r": -.30, "bh_l": 0.0, "bz_l": .07}),
         (.74, {"hx_r": .36, "hh_r": .42, "hz_r": .12, "ae_r": 108, "cu_r": 20, "bh_l": .05, "bz_l": .22}), (.92, {"bh_l": 0.0, "bz_l": .34}), (1.02, CHOP_UP),
         (1.25, {**CHOP_UP, "sp": -15.5, "hh_r": .68, "ae_r": 150, "ppitch": -8.5})]
    ch, n = poses(1.25, k, start=STAND, end=CHOP_UP)
    return add(ch, n, ae_r=1.0 * np.sin(np.arange(n) / 60 * 40) * np.clip(np.arange(n) / 60 - .95, 0, .1) * 10), n


_CHOP_TOP = {**CHOP_UP, "sp": -15.5, "hh_r": .68, "ae_r": 150, "ppitch": -8.5}


def chop():
    """The hips go first, the arm is dragged over, and the head of the axe lands last. It hits at CHOP_HIT."""
    k = [(0, _CHOP_TOP), (.10, {"pz": -.04, "py": -.13, "ppitch": 0, "pyaw": -4, "sp": -10, "sy": -10, "bh_l": .10, "bz_l": .44, "fp_l": -8, "hh_r": .70, "hz_r": .14, "ae_r": 138, "hz_l": .30, "hx_l": .5}),
         (.19, {"sp": 12, "sy": 8, "ppitch": 10, "pz": .12, "py": -.22, "bh_l": 0.0, "bz_l": .52, "fp_l": 0, "hx_r": .05, "hh_r": .22, "hz_r": .62, "ae_r": 74, "cf_r": 14, "ey_r": 0}),
         (CHOP_HIT, CHOP_DOWN), (.36, {"py": -.41, "hp": 18}), (.55, CHOP_DOWN)]
    ch, n = poses(.55, k, lag=.25, start=_CHOP_TOP, end=CHOP_DOWN)
    return add(ch, n, ae_r=shake(n, CHOP_HIT, 2.0), hh_r=shake(n, CHOP_HIT, .012, 13), hp=shake(n, CHOP_HIT, 2.4, 8), cu_l=shake(n, CHOP_HIT, 3, 7)), n


def chop_recover():
    """The blade has bitten into the stone: he wrenches at it, then lets it drag him upright."""
    k = [(0, CHOP_DOWN), (.22, {"py": -.38, "sp": 40, "hh_r": -.90, "hz_r": .50, "cu_r": -4, "ae_r": -52, "jaw": 8, "hy": 0}),
         (.46, {"py": -.24, "sp": 22, "sy": 4, "pyaw": 0, "ppitch": 9, "pz": .02, "hh_r": -.62, "hz_r": .40, "hx_r": .10, "cu_r": 14, "ae_r": -14, "fp_r": 10, "hp": 8, "jaw": 12, "hx_l": .48, "hz_l": 0.0}),
         (.70, {"bh_l": .09, "bz_l": .30, "fp_r": 0, "bh_r": 0.0, "bz_r": -.30, "py": -.14, "sp": 10, "cu_r": 6, "hh_r": -.72}), (.90, {"bh_l": 0.0, "bz_l": .07, "bh_r": 0.0, "bz_r": -.30}),
         (1.08, {"bh_r": .06, "bz_r": -.16, "py": -.07, "sp": 9}), (1.25, {"bh_r": 0.0, "bz_r": -.05, "py": -.062})]
    ch, n = poses(1.45, k, start=CHOP_DOWN, end=STAND)
    return add(ch, n, cu_r=shake(n, .30, 4, 9, .12)), n


SWEEP_BACK = {"py": -.15, "pz": -.08, "px": -.12, "pyaw": -30, "ppitch": 3, "proll": 2, "sp": 10, "sy": -40, "sr": -5, "np": 6, "hp": 5, "hy": 48, "jaw": 12,
              "bz_l": .30, "bx_l": .06, "fy_l": 2, "bz_r": -.26, "bx_r": .12, "fy_r": 34,
              "cu_r": 8, "cf_r": -22, "hx_r": .74, "hh_r": -.22, "hz_r": -.24, "ex_r": .3, "ey_r": -.6, "ez_r": -.9, "ae_r": 16, "ay_r": 118, "ar_r": -72,
              "cu_l": 4, "cf_l": 20, "hx_l": .10, "hh_l": -.50, "hz_l": .52, "ay_l": -70, "ey_l": -.3}
SWEEP_THROUGH = {"py": -.19, "pz": .08, "px": .11, "pyaw": 26, "ppitch": 9, "proll": -3, "sp": 15, "sy": 44, "sr": 5, "np": 2, "hp": 7, "hy": -44, "jaw": 18,
                 "bz_l": .30, "bx_l": .06, "fy_l": 8, "bz_r": -.26, "bx_r": .12, "fy_r": 20, "fp_r": 24,
                 "cu_r": 2, "cf_r": 30, "hx_r": -.42, "hh_r": -.34, "hz_r": .46, "ex_r": .6, "ey_r": -.3, "ez_r": .5, "ae_r": 6, "ay_r": -72, "ar_r": -78,
                 "cu_l": 8, "cf_l": -14, "hx_l": .62, "hh_l": -.48, "hz_l": -.24, "ay_l": -30, "ey_l": 0.0}
SWEEP_HIT = .20


def sweep_windup():
    mid = {c: .5 * SWEEP_BACK[c] + .5 * STAND.get(c, BASE[c]) for c in SWEEP_BACK if c[:2] not in ("bz", "bx", "bh", "fp")}
    k = [(.34, {**mid, "bh_r": .06, "bz_r": -.15, "hh_r": -.56, "hx_r": .56, "hz_r": .02, "ae_r": -8, "ay_r": 60, "ar_r": -30, "sp": 12}), (.50, {"bh_r": 0.0, "bz_r": -.26, "bx_r": .12, "bh_l": 0.0, "bz_l": .07}),
         (.64, {"bh_l": .05, "bz_l": .17}), (.80, {"bh_l": 0.0, "bz_l": .30}), (.88, SWEEP_BACK), (1.05, SWEEP_BACK)]
    return poses(1.05, k, start=STAND, end=SWEEP_BACK)


def sweep():
    """Flat across from his right to his left. It is widest in front of him, at SWEEP_HIT."""
    k = [(.09, {"pyaw": -8, "px": -.02, "sy": -30, "hx_r": .72, "hz_r": -.05, "ay_r": 108, "hy": 34, "ae_r": 10}),
         (SWEEP_HIT, {"pyaw": 14, "px": .06, "sy": 10, "py": -.20, "hx_r": .38, "hh_r": -.38, "hz_r": .70, "ay_r": 42, "ae_r": 0, "ar_r": -80, "cf_r": 14, "hy": -8, "hx_l": .45, "hz_l": .20, "hh_l": -.45, "fp_r": 12, "ez_r": -.3, "ex_r": .7, "ey_r": -.6}),
         (.32, {**SWEEP_THROUGH, "sy": 38, "ay_r": -52}), (.55, SWEEP_THROUGH)]
    return poses(.55, k, lag=.25, start=SWEEP_BACK, end=SWEEP_THROUGH)


def sweep_recover():
    k = [(.30, {"py": -.16, "pyaw": 14, "sy": 22, "hy": -14, "hx_r": -.10, "hh_r": -.56, "hz_r": .42, "ae_r": -14, "ay_r": -30, "ar_r": -34, "fp_r": 8, "jaw": 6, "sp": 13}),
         (.50, {"bh_r": .07, "bz_r": -.14, "bx_r": .08, "fp_r": 4, "bh_l": 0.0, "bz_l": .30}), (.68, {"bh_r": 0.0, "bz_r": -.05, "bx_r": .035, "fp_r": 0, "sy": 6, "pyaw": 3, "ae_r": -30, "ay_r": 4, "ar_r": -4, "hx_r": .22, "hh_r": -.76, "hz_r": .24, "bh_l": 0.0, "bz_l": .30}),
         (.88, {"bh_l": .05, "bz_l": .18, "py": -.075}), (1.04, {"bh_l": 0.0, "bz_l": .07, "py": -.066})]
    return poses(1.20, k, start=SWEEP_THROUGH, end=STAND)


BACK_COCK = {**SWEEP_THROUGH, "sy": 52, "hy": -50, "hx_r": -.28, "hh_r": -.20, "hz_r": .60, "ae_r": 12, "ay_r": -68, "ar_r": 84, "py": -.16, "fp_r": 12, "cu_r": 3, "ey_r": .1, "sp": 11}
BACK_OUT = {**SWEEP_BACK, "py": -.22, "px": -.10, "pyaw": -22, "sy": -38, "hy": 30, "sp": 16, "ppitch": 8, "jaw": 20, "hx_r": .78, "hh_r": -.38, "hz_r": -.06, "ae_r": -4, "ay_r": 104, "ar_r": 82,
            "ex_r": .1, "ey_r": -.5, "ez_r": -.9, "bz_l": .30, "bz_r": -.26, "fp_l": 14, "fy_r": 30, "cf_r": -16, "hx_l": .34, "hh_l": -.52, "hz_l": .44}
BACKHAND_HIT = .42


def backhand():
    """The second half of the sweep: he catches the axe at the end of its arc and hauls it back the other way.
    Starts where `sweep` ended; crosses in front of him at BACKHAND_HIT."""
    k = [(.24, BACK_COCK), (.33, {"pyaw": 12, "sy": 34, "hx_r": -.30, "hz_r": .56, "ay_r": -78, "hy": -30, "px": .04}),
         (BACKHAND_HIT, {"pyaw": -4, "sy": 0, "px": -.03, "py": -.21, "hx_r": .26, "hh_r": -.36, "hz_r": .74, "ay_r": -8, "ae_r": 4, "ar_r": 86, "cf_r": 6, "hy": -4, "fp_r": 2, "fp_l": 5, "ex_r": .9, "ey_r": -.4, "ez_r": -.2, "jaw": 20}),
         (.55, {**BACK_OUT, "sy": -32, "ay_r": 82}), (.78, BACK_OUT)]
    return poses(.78, k, lag=.25, start=SWEEP_THROUGH, end=BACK_OUT)


def backhand_recover():
    k = [(.32, {"py": -.16, "sy": -18, "pyaw": -10, "hy": 14, "hx_r": .50, "hh_r": -.62, "hz_r": .10, "ae_r": -22, "ay_r": 54, "ar_r": 26, "fp_l": 0, "jaw": 7, "sp": 14}),
         (.52, {"bh_r": .06, "bz_r": -.15, "bx_r": .08, "bh_l": 0.0, "bz_l": .30}), (.70, {"bh_r": 0.0, "bz_r": -.05, "bx_r": .035, "ay_r": 14, "ar_r": 4, "bh_l": 0.0, "bz_l": .30}), (.90, {"bh_l": .05, "bz_l": .18, "py": -.075}), (1.06, {"bh_l": 0.0, "bz_l": .07, "py": -.066})]
    return poses(1.22, k, start=BACK_OUT, end=STAND)


# ---- the rest of him -----------------------------------------------------------------------------


def roar():
    """His twin is dead. He looks down, then everything he has goes up."""
    low = {"py": -.15, "ppitch": 12, "sp": 27, "np": 12, "hp": 34, "hy": -8, "jaw": 0, "hz_r": .26, "hx_r": .32, "ae_r": -30, "ay_r": 4, "hx_l": .18, "hz_l": .32, "hh_l": -.74, "cf_l": 18, "cf_r": 18, "cu_l": 5, "cu_r": 5}
    up = {"py": -.10, "pz": -.03, "ppitch": -7, "sp": -20, "np": -8, "hp": -26, "hy": 0, "jaw": 34, "cu_l": 14, "cu_r": 14, "cf_l": -20, "cf_r": -20,
          "hx_r": .82, "hh_r": -.06, "hz_r": .06, "ae_r": 58, "ay_r": 50, "ar_r": -20, "ex_r": .4, "ey_r": -.9, "ez_r": -.4,
          "hx_l": .84, "hh_l": -.24, "hz_l": .10, "ay_l": -20, "ex_l": .4, "ey_l": -.9, "ez_l": -.4, "bx_l": .10, "bx_r": .10, "bz_l": .10, "bz_r": -.08, "fy_l": 16, "fy_r": 16}
    k = [(.45, low), (.80, {**low, "sp": 29, "hp": 37}), (.92, {"bh_l": .07}), (1.10, {**up, "bh_l": 0.0}), (1.35, {**up, "sp": -23, "hp": -30, "jaw": 38}), (2.05, {**up, "sp": -21, "jaw": 34}),
         (2.35, {"sp": 4, "hp": 2, "jaw": 12, "py": -.13, "ppitch": 5, "hx_r": .50, "hh_r": -.56, "ae_r": -6, "ay_r": 24, "hx_l": .52, "hh_l": -.62, "bh_r": 0.0, "bh_l": 0.0, "bx_l": .10, "bz_l": .10}),
         (2.55, {"bh_l": .04, "bx_l": .06}), (2.72, {"bh_l": 0.0, "bx_l": .035, "bz_l": .07, "bh_r": 0.0, "bx_r": .10, "bz_r": -.08}), (2.84, {"bh_r": .04, "bx_r": .06}), (2.98, {"bh_r": 0.0, "bx_r": .035, "bz_r": -.05})]
    ch, n = poses(3.1, k, start=STAND, end=STAND)
    t = np.arange(n) / FPS
    on = np.clip((t - 1.1) / .15, 0, 1) * np.clip((2.25 - t) / .3, 0, 1)
    j = np.sin(t * 2 * np.pi * 10.5) * on
    return add(ch, n, hp=1.4 * j, hr=1.6 * np.sin(t * 2 * np.pi * 7.3) * on, jaw=2.0 * j, sp=.5 * j, cu_l=1.6 * j, cu_r=1.6 * np.sin(t * 2 * np.pi * 9.1) * on, ae_r=1.8 * np.sin(t * 2 * np.pi * 8.2) * on), n


DOZE = {"py": -.075, "px": -.02, "ppitch": 7, "sp": 24, "sr": -3, "sy": -3, "np": 22, "hp": 40, "hy": 9, "hr": -9, "jaw": 9, "hw": .5, "bz_l": .07, "bz_r": -.05, "fy_l": 13, "fy_r": 13, "bx_l": .05, "bx_r": .05,
        "cf_l": 16, "cf_r": 16, "cu_l": -4, "cu_r": -4, "hx_r": .24, "hh_r": -.88, "hz_r": .30, "ae_r": -74, "ay_r": 8, "hx_l": .24, "hh_l": -.84, "hz_l": .20}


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
    see = {"hy": 6, "hp": 2, "hr": 4, "jaw": 4, "sp": 5, "np": 4, "hw": .75, "sy": -14, "ppitch": 2, "py": -.06, "hx_l": .44, "hh_l": .10, "hz_l": .70, "hx_r": .30, "hh_r": -.84, "hz_r": .26, "ae_r": -46, "ay_r": 8, "ay_l": -62, "af_l": .1, "ex_l": .8, "ey_l": -.7, "ez_l": 0.0, "cu_l": 12, "cf_l": 16}
    k = [(.30, {"hp": 36, "hr": -4, "jaw": 3}), (.48, {"hp": 8, "hy": 16, "hr": -5, "np": 8, "sp": 18, "hw": .75}), (.80, {"hp": 6, "hy": -12, "hr": 2, "sp": 15}), (1.05, {"hp": 6, "hy": -10}), (1.65, see), (2.35, {**see, "hh_l": .14, "hy": 2, "hr": 7, "sp": 8, "np": 0, "pz": .03}),
         (2.62, {"jaw": 20, "hr": 0, "hp": 6}), (2.95, {"hh_l": -.45, "hz_l": .52, "hx_l": .36, "ay_l": -50, "af_l": .35, "sy": 8, "sp": 10, "py": -.11, "hx_r": .36, "hh_r": -.44, "hz_r": .40, "ae_r": 30, "ay_r": 16, "cu_r": 8, "jaw": 12, "bh_r": 0.0, "bz_r": -.05}),
         (3.12, {"bh_r": .06}), (3.32, {"bh_r": 0.0, "bz_r": -.05, "bx_r": .035, "fy_r": 9, "py": -.12, "ae_r": 4, "hh_r": -.68, "hx_r": .36, "sp": 12, "bh_l": 0.0}), (3.48, {"bh_l": .04}), (3.62, {"bh_l": 0.0, "bx_l": .035, "fy_l": 9, "py": -.07})]
    return poses(3.9, k, start=DOZE, end=STAND)


def hit():
    """Hardly noticed: the iron rings, the head goes, the feet stay."""
    k = [(.07, {"sp": -3, "sy": -10, "pz": -.035, "hp": -8, "hy": -14, "hr": -8, "jaw": 14, "cu_l": 8, "cu_r": 9, "cf_r": -8, "hz_l": .02, "hz_r": .06}), (.20, {"sp": 9, "sy": -5, "hp": 10, "hr": -2, "py": -.065, "pz": -.02, "jaw": 8})]
    ch, n = poses(.50, k, lag=.4, start=STAND, end=STAND)
    return add(ch, n, hr=shake(n, .06, 2, 11, .08)), n


def stagger():
    """This one he noticed. Two steps back, the arms thrown out to keep the belly over the feet."""
    k = [(.10, {"sp": -13, "ppitch": -9, "sy": -16, "pz": -.12, "py": -.08, "hp": -20, "hy": -10, "hr": -9, "jaw": 24, "cu_l": 12, "cu_r": 12, "hx_l": .66, "hh_l": -.40, "hz_l": .26, "hx_r": .62, "hh_r": -.42, "hz_r": .30, "ae_r": 14, "ay_r": 34, "ey_l": -.5, "ey_r": -.5, "bh_r": .04, "bz_r": -.14, "fp_l": -4}),
         (.26, {"bh_r": 0.0, "bz_r": -.44, "fy_r": 24, "pz": -.24, "py": -.17, "sp": -4, "ppitch": -6, "bh_l": 0.0, "bz_l": .07, "fp_l": -9}), (.36, {"bh_l": .08, "bz_l": -.08, "fp_l": 0}), (.54, {"bh_l": 0.0, "bz_l": -.22, "py": -.23, "pz": -.30, "sp": 22, "ppitch": 9, "sy": 10, "hp": 20, "hy": 4, "hr": 6, "jaw": 10, "hx_l": .50, "hh_l": -.62, "hz_l": .24, "hx_r": .40, "hh_r": -.70, "hz_r": .38, "ae_r": -30, "ay_r": 14, "cu_l": 2, "cu_r": 2}),
         (.86, {"py": -.20, "sp": 25, "hp": 22, "hr": 7, "pz": -.27, "bh_r": 0.0, "bz_r": -.44, "bh_l": 0.0, "bz_l": -.22}), (1.05, {"bh_l": .07, "bz_l": -.06, "hp": 8, "sp": 15, "py": -.14, "pz": -.18}), (1.22, {"bh_l": 0.0, "bz_l": .07, "bh_r": 0.0, "bz_r": -.44, "pz": -.10}), (1.38, {"bh_r": .06, "bz_r": -.22}), (1.54, {"bh_r": 0.0, "bz_r": -.05, "fy_r": 9, "pz": -.01, "py": -.062})]
    ch, n = poses(1.7, k, lag=.6, start=STAND, end=STAND)
    return add(ch, n, hr=shake(n, .08, 3, 9, .12)), n


DEATH_KNEES, DEATH_FALL = .95, 1.95


def death():
    """The knees go first, then he kneels there a moment, looking at nothing, and comes down like a wall."""
    kneel = {"py": -.80, "pz": -.10, "ppitch": 4, "sp": 16, "hp": 26, "hr": 9, "jaw": 12, "bz_l": -.46, "bz_r": -.58, "bx_l": .10, "bx_r": .08, "fp_l": 62, "fp_r": 62, "kx_l": .55, "kx_r": .5,
             "hx_r": .42, "hh_r": -.76, "hz_r": .30, "ae_r": -8, "ay_r": 26, "ar_r": -60, "hx_l": .56, "hh_l": -.52, "hz_l": .26, "cu_l": -6, "cu_r": -8, "cf_l": 14, "cf_r": 14}
    flat = {"py": -.915, "pz": .30, "ppitch": 84, "proll": 3, "sp": 7, "sy": -5, "np": -16, "hp": 66, "hy": 26, "hr": 10, "hw": .3, "jaw": 20, "bz_l": -.74, "bz_r": -.80, "fp_l": 86, "fp_r": 84, "bh_l": .02, "bh_r": .02, "kx_l": .5, "kx_r": .5,
            "hx_r": .62, "hh_r": -.36, "hz_r": .40, "ae_r": -16, "ay_r": 30, "ar_r": -88, "ey_r": .5, "ez_r": -.4, "hx_l": .74, "hh_l": -.30, "hz_l": .34, "ay_l": -60, "ey_l": .4, "ez_l": -.4, "cu_l": 4, "cu_r": 2, "grip_r": .55, "grip_l": .45, "carry": .4}
    k = [(.16, {"sp": -9, "ppitch": -6, "pz": -.06, "hp": -16, "hy": 12, "jaw": 28, "cu_r": 10, "cu_l": 10, "hx_l": .5, "hh_l": -.5, "hx_r": .5, "hh_r": -.6, "ae_r": -6}),
         (.55, {"py": -.36, "pz": -.02, "sp": 14, "ppitch": 8, "hp": 18, "jaw": 14, "bz_l": -.12, "bz_r": -.26, "fp_l": 24, "fp_r": 34, "ae_r": -20}), (DEATH_KNEES, kneel), (1.06, {"py": -.77, "sp": 22, "hp": 32}), (1.40, {**kneel, "sp": 13, "hp": 14, "hr": 13, "jaw": 7}),
         (1.62, {"ppitch": 20, "sp": 17, "hp": 30, "pz": 0.0, "py": -.82, "bz_l": -.50, "bz_r": -.62}), (DEATH_FALL, flat), (2.04, {"py": -.86, "ppitch": 82}), (2.18, flat), (2.8, flat)]
    ch, n = poses(2.8, k, lag=.3, start=STAND, end=flat)
    return add(ch, n, hr=shake(n, DEATH_FALL, 3, 7, .1), cu_l=shake(n, DEATH_FALL, 3, 8, .1)), n


LOOPS = {"idle", "walk", "run", "turn", "doze"}
_RAW = {f.__name__: f for f in (idle, walk, run, turn, chop_windup, chop, chop_recover, sweep_windup, sweep, sweep_recover, backhand, backhand_recover, roar, doze, wake, hit, stagger, death)}
CLIPS = {k: (lambda f=f: finish(f(), BITE if f in (chop, chop_recover) else 0.0)) for k, f in _RAW.items()}
JOINS = [("chop_windup", "chop"), ("chop", "chop_recover"), ("sweep_windup", "sweep"), ("sweep", "sweep_recover"), ("sweep", "backhand"), ("backhand", "backhand_recover")]
SPEED = {"walk": WALK_SPEED, "run": RUN_SPEED}
EVENTS = {"chop": {"hit": CHOP_HIT}, "sweep": {"hit": SWEEP_HIT}, "backhand": {"hit": BACKHAND_HIT}, "death": {"knees": DEATH_KNEES, "fall": DEATH_FALL}, "roar": {"roar": 1.1}}


def solved(name):
    """A clip with everything in it: global rotations and positions of all joints."""
    import hang
    ch, n = CLIPS[name]()
    R, P = solve(ch, n)
    # the hanging parts take seconds to work out: kept until the motion or anything they depend on changes
    h = hashlib.sha1(np.round(np.concatenate([R.ravel(), P.ravel()]), 6).tobytes())
    for f in ("hang", "rig", "gear"):
        h.update((HERE / f"{f}.py").read_bytes())
    f = CACHE / f"{name}.npz"
    if f.exists():
        z = np.load(f)
        if str(z["key"]) == h.hexdigest():
            return z["R"], z["P"]
    R, P = hang.hang(R, P, name in LOOPS, (0, 0, -SPEED.get(name, 0.0)))
    CACHE.mkdir(parents=True, exist_ok=True)
    np.savez(f, R=R, P=P, key=h.hexdigest())
    return R, P


def solve_all(names=None, jobs=2):
    """Works the clips out side by side and leaves them in the cache."""
    from concurrent.futures import ProcessPoolExecutor
    with ProcessPoolExecutor(jobs) as pool:
        list(pool.map(solved, sorted(names or CLIPS, key=lambda k: k not in LOOPS)))
