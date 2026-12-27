"""Every clip of the walking sludge as key poses on the channels of solver.py. 60 fps, metres, degrees.

The game relies on (enemy_clips.cpp, sludge_rig.cpp):
  clips named cling_* are posed on a surface that hangs over it or stands beside it: its trunk leans off the surface.
  walk / run and their cling_ twins are played at ground speed / SPEED. All four share a phase: at 0 the left hind pad
  comes down. turn makes TURN_DEG to its left in one cycle.
  *_windup is played over the wind-up, its last frame is the first of the strike; a strike's last frame is the first of
  *_recover, which ends standing. Where the tentacle really strikes is solved in the game; here it only coils.
  let_go ends as fall begins; land begins squashed at the moment it hits the ground.
  death: from DEATH_DOWN on it only sinks, so what fell off a ceiling joins there.
"""
import numpy as np
from scipy.interpolate import CubicHermiteSpline, PchipInterpolator
from scipy.ndimage import gaussian_filter1d

import solver
from rig import LEGS

FPS = 60
WALK_DUR, RUN_DUR = 45 / 60, 26 / 60
SPEED = {"walk": 1.30, "run": 3.40, "cling_walk": 1.30, "cling_run": 3.40}
TURN_DEG, TURN_DUR = 50.0, 48 / 60
DEATH_DOWN = 26 / 60
TAU = 2 * np.pi


def keys(n, **tracks):
    """name=[(frame, value), ...] -> smooth tracks over n frames that never overshoot a key."""
    f = np.arange(n)
    return {k: PchipInterpolator(*np.array(v, float).T)(np.clip(f, v[0][0], v[-1][0])) if len(v) > 1 else np.full(n, float(v[0][1]))
            for k, v in tracks.items()}


def lag(v, frames):
    """A closed cycle, later and softer: what hangs off the body follows it."""
    v = np.asarray(v, float)
    body = v[:-1]
    out = gaussian_filter1d(np.interp(np.arange(len(body)) - frames, np.arange(len(body)), body, period=len(body)), frames * .5, mode="wrap")
    return np.r_[out, out[:1]]


def wave(t, *terms):
    """Sum of (amplitude, harmonic, phase as a share of the cycle): peaks at that phase."""
    return sum(a * np.cos(TAU * h * (t - p)) for a, h, p in terms)


def cycle(dur):
    n = int(round(dur * FPS)) + 1
    return n, np.linspace(0, 1, n)


def shiver(n, size, seed=0, speed=17.0):
    """A tremble that never repeats, `size` big."""
    t = np.arange(n) / FPS
    return size * (np.sin(TAU * speed * t + seed) * .6 + np.sin(TAU * speed * 1.37 * t + seed * 2.3) * .4)


# how it stands on a floor, and how it hangs: trunk leaning off the surface, arm and tentacle falling away from it
STAND = {"ar": 0.0, "af": 4.0, "ae": 6.0, "ac": 8.0, "as": 2.0, "jaw": 0.0}
HANG = {"y": .10, "z": -.03, "pitch": -13.0, "flex": -16.0, "hp": -9.0, "jaw": 4.0, "ar": 92.0, "af": 26.0, "at": 12.0, "ae": 14.0, "aw": 10.0, "ac": 16.0, "as": 3.0,
        "tr": -74.0, "tcz": -5.0, "tp": 6.0}


def pose(base, n, **more):
    """`base` with `more` added on top."""
    ch = {k: np.full(n, float(v)) for k, v in base.items()}
    for k, v in more.items():
        ch[k] = ch.get(k, 0.0) + np.asarray(v, float)
    return ch


# ---- on the move -------------------------------------------------------------------------------------------------

WALK_FEET, WALK_DUTY = {"hl": 0.00, "fl": .27, "hr": .50, "fr": .77}, .66
RUN_FEET, RUN_DUTY = {"hl": 0.00, "fr": .05, "hr": .50, "fl": .55}, .47


def pad(t, on, duty, reach, back, lift):
    """One pad over a cycle t: it comes down flat, sticks, and is peeled off from the heel. It meets and leaves the ground
    at the ground's own speed. Returns channels fz, fh, fp, tc."""
    u = (t - on) % 1.0
    stance = u < duty
    w = np.clip((u - duty) / (1 - duty), 0, 1)
    slope = -(reach + back) / duty * (1 - duty)
    z = np.where(stance, reach - (reach + back) * u / duty, CubicHermiteSpline([0, 1], [-back, reach], [slope, slope])(w))
    h = lift * PchipInterpolator([0, .12, .42, .78, 1], [0, .34, 1, .52, 0])(w)
    closed = lambda k: PchipInterpolator(*np.array(k, float).T)(u)  # noqa: E731
    tip = closed([(0, -7), (.10, 0), (duty * .72, 0), (duty, 12), (duty + (1 - duty) * .36, 24), (duty + (1 - duty) * .72, 3), (1, -7)])
    toes = closed([(0, -13), (.08, 0), (duty * .8, 0), (duty, -13), (duty + (1 - duty) * .4, 20), (duty + (1 - duty) * .8, -9), (1, -13)])
    return {"fz": z, "fh": h, "fp": tip, "tc": toes}


def crawl(cling, run):
    n, t = cycle(RUN_DUR if run else WALK_DUR)
    feet, duty = (RUN_FEET, RUN_DUTY) if run else (WALK_FEET, WALK_DUTY)
    travel = SPEED["run" if run else "walk"] * (n - 1) / FPS * duty
    ch = pose(HANG if cling else STAND, n)
    for leg, on in feet.items():
        ahead = .5 if leg[0] == "f" else .46
        for k, v in pad(t, on, duty, travel * ahead, travel * (1 - ahead), .13 if run else .10).items():
            ch[f"{k}_{leg}"] = v
        swing = np.sin(np.pi * np.clip((((t - on) % 1) - duty) / (1 - duty), 0, 1))
        ch[f"fx_{leg}"] = .05 * swing
        ch[f"ts_{leg}"] = -5 * swing
    big = 1.35 if run else 1.0
    # it heaves itself over the pads that carry it: rolls, swings its hips, sinks as a pad takes the weight
    ch["roll"] = wave(t, (4.6 * big, 1, .30), (.8, 2, .1))
    ch["bend"] = wave(t, (8.5 * big, 1, .02))
    ch["yaw"] = wave(t, (-3.6 * big, 1, .06))
    ch["twist"] = wave(t, (5.0 * big, 1, .22))
    ch["x"] = wave(t, (-.035, 1, .28))
    ch["y"] = ch.get("y", 0) + (-.03 if not cling else 0) + wave(t, (.024 * big, 2, .20 if not run else .31))
    ch["z"] = ch.get("z", 0) + wave(t, (.018 * big, 2, .05))
    ch["pitch"] = ch.get("pitch", 0) + (5.0 if run else 2.0) * (0 if cling else 1) + wave(t, (1.9 * big, 2, .36))
    ch["flex"] = ch.get("flex", 0) + wave(t, (3.4 * big, 2, .12))
    ch["hp"] = ch.get("hp", 0) + lag(wave(t, (-2.4 * big, 2, .36)), 2)
    ch["hy"] = -.55 * lag(ch["bend"], 2)
    ch["hr"] = -.5 * lag(ch["roll"], 2)
    ch["jaw"] = ch["jaw"] + (5 if run else 1) + lag(wave(t, (3.0 * big, 2, .4)), 3)
    ch["ar"] = ch["ar"] + 5 + lag(wave(t, (7 * big, 1, .30)), 4)
    ch["af"] = ch["af"] + (12 if run else 4) + lag(wave(t, (13 * big, 1, .55)), 3)
    ch["ae"] = ch["ae"] + 8 + lag(wave(t, (9 * big, 1, .55)), 6)
    ch["aw"] = ch.get("aw", 0) + lag(wave(t, (10, 1, .55)), 8)
    ch["ac"] = ch["ac"] + lag(wave(t, (6, 1, .3)), 8)
    ch["tr"] = ch.get("tr", 0) - 4 + lag(wave(t, (5 * big, 1, .30)), 4)
    ch["tp"] = ch.get("tp", 0) + lag(wave(t, (9 * big, 1, .05)), 4)
    ch["tcx"] = lag(wave(t, (1.6 * big, 1, .05)), 9)
    ch["tcz"] = ch.get("tcz", 0) + lag(wave(t, (1.2 * big, 1, .30)), 9)
    return ch, n


def turn():
    n, t = cycle(TURN_DUR)
    ch = pose(STAND, n)
    half = np.radians(TURN_DEG) / 2
    for leg, on in WALK_FEET.items():
        sx = 1.0 if leg[1] == "l" else -1.0
        home = solver.REST[solver.INDEX[f"{leg}_foot"]]
        u = (t - on) % 1.0
        s = np.where(u < WALK_DUTY, 1 - 2 * u / WALK_DUTY, -np.cos(np.pi * np.clip((u - WALK_DUTY) / (1 - WALK_DUTY), 0, 1)))
        a = half * s * WALK_DUTY                    # from ahead of the turn to behind it, as the ground goes by under it
        x, z = home[0] * np.cos(a) + home[2] * np.sin(a), -home[0] * np.sin(a) + home[2] * np.cos(a)
        p = pad(t, on, WALK_DUTY, 0, 0, .11)
        ch[f"fx_{leg}"], ch[f"fz_{leg}"], ch[f"fh_{leg}"], ch[f"tc_{leg}"] = sx * (x - home[0]), z - home[2], p["fh"], p["tc"]
        ch[f"fp_{leg}"], ch[f"fy_{leg}"] = p["fp"] * .6, sx * np.degrees(a)
    ch["bend"] = 11 + wave(t, (3, 1, .1))
    ch["hy"] = 9 + wave(t, (2, 1, .3))
    ch["roll"] = wave(t, (3.6, 1, .30))
    ch["y"] = -.02 + wave(t, (.016, 2, .2))
    ch["twist"] = wave(t, (3, 1, .22))
    ch["tp"] = lag(wave(t, (5, 1, .1)), 4)
    ch["ty"] = np.full(n, -8.0)
    ch["af"] += lag(wave(t, (6, 1, .5)), 4)
    return ch, n


# ---- waiting -----------------------------------------------------------------------------------------------------

def idle(cling=False):
    n, t = cycle(216 / 60 if cling else 192 / 60)
    ch = pose(HANG if cling else STAND, n)
    breath = wave(t, (1, 2, .20))                     # two slow, wet breaths: in at .20
    ch["y"] = ch.get("y", 0) + .012 * breath + wave(t, (.008, 1, .6))
    ch["flex"] = ch.get("flex", 0) - 2.6 * breath
    ch["pitch"] = ch.get("pitch", 0) - .9 * breath + wave(t, (1.2, 1, .4))
    ch["x"] = wave(t, (.030, 1, .25))                 # its weight goes from one side to the other
    ch["roll"] = wave(t, (-2.2, 1, .25))
    ch["yaw"] = wave(t, (1.6, 1, .5))
    ch["bend"] = wave(t, (4.5, 1, .45))
    ch["hy"] = wave(t, (7.5, 1, .48), (2.5, 3, .1))   # it has no eyes: it turns its maw and tastes the air
    ch["hr"] = wave(t, (3.0, 1, .30), (1.4, 2, .1))
    ch["hp"] = ch.get("hp", 0) + 2.2 * lag(breath, 6)
    ch["jaw"] = ch["jaw"] + 2.5 + 3.5 * lag(breath, 8) + wave(t, (1.4, 3, .3))
    ch["ar"] = ch["ar"] + wave(t, (3.5, 1, .35)) + 1.5 * lag(breath, 5)
    ch["af"] = ch["af"] + wave(t, (6, 1, .60))
    ch["ae"] = ch["ae"] + wave(t, (7, 1, .75))
    ch["ac"] = ch["ac"] + wave(t, (9, 2, .55), (4, 3, .2))
    ch["aw"] = ch.get("aw", 0) + wave(t, (7, 1, .85))
    ch["tr"] = ch.get("tr", 0) + wave(t, (3.2, 1, .30))
    ch["tp"] = ch.get("tp", 0) + wave(t, (5.0, 1, .52))
    ch["tcz"] = ch.get("tcz", 0) + wave(t, (.9, 1, .62), (.5, 2, .3))
    ch["tcx"] = wave(t, (1.1, 1, .80), (.5, 2, .5))
    ch["tez"] = wave(t, (2.2, 1, .95))
    for i, leg in enumerate(LEGS):                    # one pad after another lets go a little and takes hold again
        u = (t - i * .25 - .06) % 1.0
        k = np.where(u < .17, np.sin(np.pi * u / .17) ** 2, 0)
        ch[f"tc_{leg}"] = -15 * k
        ch[f"ts_{leg}"] = 5 * k
        ch[f"fr_{leg}"] = 3 * k
    return ch, n


# ---- its tentacle, from a wall or a ceiling ------------------------------------------------------------------------

DRAWN = {"y": .02, "z": -.13, "pitch": -4.0, "flex": -13.0, "twist": -13.0, "yaw": -7.0, "roll": -5.0, "bend": -9.0, "hp": -13.0, "hy": 5.0, "jaw": 13.0, "ar": 6.0, "af": -28.0, "ae": 30.0,
         "ac": 24.0, "ty": 30.0, "tp": 24.0, "tr": -22.0, "tcz": 8.0, "tcy": -3.0, "tez": 10.0}
THROWN = {"y": .07, "z": .17, "pitch": 7.0, "flex": 17.0, "twist": 14.0, "yaw": 8.0, "roll": 4.0, "bend": 6.0, "hp": 8.0, "hy": -3.0, "jaw": 21.0, "ar": 12.0, "af": 24.0, "ae": -10.0,
          "ac": -12.0, "ty": -44.0, "tp": 0.0, "tr": -8.0, "tcz": 4.5}


def plus(base, more, k=1.0):
    return {c: base.get(c, 0.0) + k * more.get(c, 0.0) for c in {**base, **more}}


def between(n, *stops):
    """(frame, pose) stops -> smooth channels through them."""
    names = sorted(set().union(*(p for _, p in stops)))
    return keys(n, **{c: [(f, p.get(c, 0.0)) for f, p in stops] for c in names})


def strain(ch, n, size, start=0):
    """It shakes under the strain, more and more."""
    grow = np.clip((np.arange(n) - start) / max(n - start, 1), 0, 1) ** 1.5
    for i, (c, s) in enumerate((("roll", .9), ("hr", 1.4), ("hp", 1.0), ("twist", .8), ("tr", 1.6), ("ac", 2.6), ("x", .004))):
        ch[c] = ch.get(c, 0) + shiver(n, s * size, i * 1.9) * grow
    return ch


def cling_windup():
    n = 46
    a, b = HANG, plus(HANG, DRAWN)
    ch = between(n, (0, a), (7, plus(a, DRAWN, -.12)), (30, plus(a, DRAWN, .94)), (n - 1, b))
    k = keys(n, tc=[(0, 0), (20, 20), (n - 1, 22)])["tc"]
    for leg in LEGS:                                  # it digs its claws in first
        ch[f"tc_{leg}"] = k * .5
    ch = strain(ch, n, 1.0, 14)
    for c in ("roll", "hr", "hp", "twist", "tr", "ac", "x"):   # ... and is still again on the last frame: the strike starts from there
        ch[c][-4:] = np.linspace(ch[c][-4], b.get(c, 0.0), 4)
    return ch, n


def cling_strike():
    n = 13
    ch = between(n, (0, plus(HANG, DRAWN)), (7, plus(HANG, THROWN, 1.08)), (n - 1, plus(HANG, THROWN)))
    for leg in LEGS:
        ch[f"tc_{leg}"] = np.full(n, 11.0)
    return ch, n


def cling_recover():
    n = 70
    held = plus(HANG, THROWN)
    ch = between(n, (0, held), (26, plus(HANG, THROWN, .86)), (44, plus(HANG, DRAWN, .30)), (n - 1, HANG))
    pull = keys(n, k=[(0, 0), (22, .2), (33, 1), (48, 0)])["k"]    # it hauls the thing back in, in heaves
    ch["flex"] = ch["flex"] - 7 * pull * (.6 + .4 * np.sin(np.arange(n) * .7))
    ch["roll"] = ch["roll"] + shiver(n, 1.2, 1, 9) * pull
    for leg in LEGS:
        ch[f"tc_{leg}"] = keys(n, k=[(0, 11), (34, 12), (54, 0)])["k"]
    return ch, n


# ---- letting go --------------------------------------------------------------------------------------------------

SPLAYED = {"y": .06, "pitch": -8.0, "flex": -20.0, "hp": -14.0, "jaw": 24.0, "ar": 62.0, "af": 30.0, "at": -18.0, "ae": -12.0, "ac": -14.0, "as": 10.0,
           "tr": -50.0, "tcz": -5.5, "tcx": -2.0, "ty": 10.0}
_AIR = {"fl": (.24, .26, .20), "fr": (.20, .34, .26), "hl": (.22, .18, -.26), "hr": (.26, .30, -.20)}   # out, up, ahead
for _leg, (_x, _h, _z) in _AIR.items():
    SPLAYED.update({f"ride_{_leg}": 1.0, f"fx_{_leg}": _x, f"fh_{_leg}": _h, f"fz_{_leg}": _z, f"fp_{_leg}": 24.0 if _leg[0] == "f" else 46.0, f"tc_{_leg}": 16.0, f"ts_{_leg}": 7.0})


def let_go():
    n = 34
    gathered = plus(HANG, {"y": -.17, "pitch": 6.0, "flex": 20.0, "hp": 16.0, "jaw": -4.0, "af": 18.0, "ae": 40.0, "ac": 30.0, "tr": 22.0, "tcz": 11.0, "tez": 8.0})
    ch = between(n, (0, HANG), (17, gathered), (24, gathered), (n - 1, SPLAYED))
    for i, leg in enumerate(("hr", "fl", "hl", "fr")):   # pad after pad tears loose
        at = 19 + 3 * i
        for c in ("ride", "fx", "fh", "fz", "fp", "tc", "ts"):
            v = SPLAYED[f"{c}_{leg}"]
            ch[f"{c}_{leg}"] = keys(n, k=[(0, 0), (at, 0), (n - 1, v)] if c != "tc" else [(0, 0), (12, 14), (at, 26), (n - 1, v)])["k"]
    return strain(ch, n, 2.0), n


def fall():
    n, t = cycle(30 / 60)
    ch = pose(SPLAYED, n)
    for i, leg in enumerate(LEGS):                    # it rows in the air
        ch[f"fz_{leg}"] += wave(t, (.10, 1, i * .27))
        ch[f"fh_{leg}"] += wave(t, (.07, 1, i * .27 + .25))
        ch[f"fp_{leg}"] += wave(t, (12, 1, i * .27 + .1))
    ch["roll"] = wave(t, (4, 1, .1))
    ch["bend"] = wave(t, (6, 1, .4))
    ch["hy"] = wave(t, (4, 1, .7))
    ch["ar"] += wave(t, (9, 1, .2))
    ch["ae"] += wave(t, (12, 1, .45))
    ch["tr"] += wave(t, (7, 1, .6))
    ch["tcx"] += wave(t, (2.5, 1, .8))
    ch["jaw"] += wave(t, (2, 2, .3))
    return ch, n


FLAT = {"y": -.30, "z": .03, "pitch": 5.0, "flex": 10.0, "hp": 14.0, "jaw": 16.0, "ar": 34.0, "af": 34.0, "ae": -8.0, "aw": -20.0, "ac": -16.0, "as": 9.0, "tr": -16.0, "tcz": -1.4, "tcx": 1.5}
for _leg in LEGS:
    FLAT.update({f"fx_{_leg}": .17, f"fz_{_leg}": .12 if _leg[0] == "f" else -.12, f"ts_{_leg}": 8.0, f"tc_{_leg}": -6.0})


def land():
    n = 66
    up = plus(STAND, {"y": .05, "pitch": -7.0, "flex": -9.0, "hp": -9.0, "jaw": 15.0, "ar": 16.0, "tr": -14.0})
    ch = between(n, (0, plus(FLAT, {"y": .06})), (4, plus(FLAT, {"y": -.05, "hp": 5.0})), (13, plus(FLAT, {"y": .03})), (26, plus(FLAT, {"y": .02, "jaw": -8.0})), (46, up), (n - 1, STAND))
    for i, leg in enumerate(("fr", "hl", "fl", "hr")):      # draws its legs in under it, one after the other
        at = 24 + 6 * i
        for c in ("fx", "fz", "ts"):
            ch[f"{c}_{leg}"] = keys(n, k=[(0, FLAT[f"{c}_{leg}"]), (at, FLAT[f"{c}_{leg}"]), (at + 13, 0)])["k"]
        ch[f"fh_{leg}"] = keys(n, k=[(0, 0), (at, 0), (at + 6, .09), (at + 13, 0)])["k"]
        ch[f"tc_{leg}"] = keys(n, k=[(0, -6), (at, 0), (at + 6, 18), (at + 13, 0)])["k"]
    return strain(ch, n, .8), n


# ---- close by, on the ground --------------------------------------------------------------------------------------

REARED = plus(STAND, {"y": .13, "z": -.13, "pitch": -19.0, "flex": -20.0, "twist": -15.0, "yaw": -6.0, "hp": -10.0, "jaw": 16.0, "ar": 26.0, "af": 22.0, "ae": 34.0, "ac": 22.0,
                      "ty": 16.0, "tp": -16.0, "tr": -96.0, "tcz": -4.0, "tcx": -5.0, "tez": 4.0})
SLAMMED = plus(STAND, {"y": -.13, "z": .19, "pitch": 14.0, "flex": 23.0, "twist": 13.0, "yaw": 5.0, "hp": 4.0, "jaw": 22.0, "ar": 20.0, "af": -24.0, "ae": -6.0, "ac": -8.0,
                       "ty": -52.0, "tp": 10.0, "tr": -8.0, "tcz": 3.0, "tcx": -2.0})
DRAGGED = plus(STAND, {"y": -.09, "z": -.05, "x": .05, "pitch": 4.0, "flex": 7.0, "twist": -27.0, "yaw": -19.0, "bend": -20.0, "roll": -6.0, "hp": -5.0, "hy": 17.0, "jaw": 11.0, "af": 34.0,
                       "ae": 26.0, "ac": 18.0, "ty": 46.0, "tp": -12.0, "tr": -14.0, "tcy": 3.5, "tcz": -2.0})
SWEPT = plus(STAND, {"y": -.05, "z": .07, "x": -.04, "pitch": 5.0, "flex": 8.0, "twist": 29.0, "yaw": 22.0, "bend": 19.0, "roll": 6.0, "hp": -2.0, "hy": -9.0, "jaw": 20.0, "af": -32.0, "ae": 8.0,
                     "ar": 24.0, "ty": -78.0, "tp": 0.0, "tr": -10.0, "tcy": -4.0})
RAISED = plus(STAND, {"y": .05, "z": -.05, "pitch": -7.0, "flex": -8.0, "twist": 21.0, "yaw": 9.0, "bend": 8.0, "roll": 5.0, "hp": -4.0, "jaw": 9.0, "ar": 52.0, "af": 58.0, "at": -22.0,
                      "ae": 62.0, "aw": -30.0, "ac": 8.0, "as": 9.0, "tr": -8.0, "tp": -8.0})
RAKED = plus(STAND, {"y": -.05, "z": .14, "pitch": 9.0, "flex": 14.0, "twist": -25.0, "yaw": -13.0, "bend": -9.0, "roll": -4.0, "hp": 2.0, "jaw": 19.0, "ar": -16.0, "af": 46.0, "at": -58.0,
                     "ae": -4.0, "aw": 24.0, "ac": 24.0, "as": 5.0, "ty": 10.0, "tr": -10.0})


def _windup(n, goal, back=-.10):
    ch = between(n, (0, STAND), (int(n * .16), {k: STAND.get(k, 0) + back * (goal.get(k, 0) - STAND.get(k, 0)) for k in goal}), (int(n * .70), goal), (n - 1, goal))
    ch = strain(ch, n, 1.0, int(n * .4))
    for c in ("roll", "hr", "hp", "twist", "tr", "ac", "x"):
        ch[c][-4:] = np.linspace(ch[c][-4], goal.get(c, 0.0), 4)
    return ch


def _strike(n, a, b, hit):
    over = {k: a.get(k, 0) + 1.07 * (b.get(k, 0) - a.get(k, 0)) for k in {**a, **b}}
    return between(n, (0, a), (hit, over), (n - 1, b))


def lash_windup():
    n = 42
    ch = _windup(n, REARED)
    for leg, on in (("fl", 12), ("fr", 5)):           # it takes one front pad off the ground
        up = .20 if leg == "fr" else 0
        ch[f"fh_{leg}"] = keys(n, k=[(0, 0), (on, 0), (30, up), (n - 1, up)])["k"]
        ch[f"tc_{leg}"] = keys(n, k=[(0, 0), (on, 0), (30, 90 * up), (n - 1, 90 * up)])["k"]
        ch[f"fp_{leg}"] = keys(n, k=[(0, 0), (on, 0), (30, 110 * up), (n - 1, 110 * up)])["k"]
    return ch, n


def lash():
    n = 14
    ch = _strike(n, REARED, SLAMMED, 8)
    ch["fh_fr"] = keys(n, k=[(0, .20), (7, 0)])["k"]
    ch["tc_fr"] = keys(n, k=[(0, 18), (7, -8), (n - 1, 0)])["k"]
    ch["fp_fr"] = keys(n, k=[(0, 22), (7, 0)])["k"]
    return ch, n


def _recover(n, a, hold):
    ch = between(n, (0, a), (hold, {k: STAND.get(k, 0) + .88 * (v - STAND.get(k, 0)) for k, v in a.items()}), (int(n * .78), {k: STAND.get(k, 0) - .06 * (v - STAND.get(k, 0)) for k, v in a.items()}),
                 (n - 1, STAND))
    pant = np.sin(np.arange(n) * TAU / 24) * np.sin(np.pi * np.linspace(0, 1, n))
    ch["flex"] = ch["flex"] - 2.5 * pant
    ch["jaw"] = ch["jaw"] + 3 * pant
    return ch


def lash_recover():
    return _recover(58, SLAMMED, 20), 58


def sweep_windup():
    return _windup(36, DRAGGED), 36


def sweep():
    n = 19
    return _strike(n, DRAGGED, SWEPT, 14), n


def sweep_recover():
    return _recover(46, SWEPT, 9), 46


def claw_windup():
    return _windup(24, RAISED), 24


def claw():
    n = 11
    return _strike(n, RAISED, RAKED, 7), n


def claw_recover():
    return _recover(34, RAKED, 6), 34


# ---- hurt --------------------------------------------------------------------------------------------------------

def stagger():
    n = 54
    back = plus(STAND, {"y": -.06, "z": -.22, "pitch": -15.0, "flex": -17.0, "roll": 7.0, "twist": 11.0, "hp": -15.0, "hr": 9.0, "jaw": 23.0, "ar": 44.0, "af": 30.0, "ae": 12.0, "ac": -12.0, "tr": -34.0,
                        "tcz": -3.0})
    low = plus(STAND, {"y": -.11, "z": -.08, "pitch": 5.0, "flex": 12.0, "roll": -4.0, "hp": 13.0, "jaw": 9.0, "af": 12.0})
    ch = between(n, (0, STAND), (9, back), (17, back), (34, low), (n - 1, STAND))
    for leg, on, dz in (("hr", 3, -.16), ("hl", 9, -.12), ("fr", 6, -.10), ("fl", 13, -.08)):
        ch[f"fz_{leg}"] = keys(n, k=[(0, 0), (on, 0), (on + 8, dz), (on + 24, dz), (min(on + 36, n - 1), 0)])["k"]
        ch[f"fh_{leg}"] = keys(n, k=[(0, 0), (on, 0), (on + 4, .07), (on + 8, 0), (on + 24, 0), (on + 30, .06), (min(on + 36, n - 1), 0)])["k"]
    return ch, n


def death():
    n = 108
    down = int(DEATH_DOWN * FPS)
    howl = plus(STAND, {"y": .06, "z": -.08, "pitch": -17.0, "flex": -23.0, "roll": 6.0, "hp": -20.0, "jaw": 31.0, "ar": 60.0, "af": 40.0, "ae": 20.0, "ac": -18.0, "as": 10.0, "tr": -66.0, "tcz": -5.0})
    heap = {"y": -.47, "z": .05, "pitch": 9.0, "roll": -7.0, "flex": 21.0, "bend": 7.0, "hp": 24.0, "hr": -6.0, "jaw": 13.0, "ar": 46.0, "af": 12.0, "ae": -10.0, "aw": -26.0, "ac": 8.0, "as": 8.0,
            "tr": -20.0, "tcz": -2.2, "tcx": .8, "tp": 5.0}
    ch = between(n, (0, STAND), (12, howl), (18, howl), (down + 8, plus(heap, {"y": .10, "hp": -14.0, "jaw": 8.0})), (down + 16, plus(heap, {"y": .02})), (down + 24, plus(heap, {"y": .045})),
                 (74, heap), (n - 1, plus(heap, {"y": -.03, "hp": 4.0, "jaw": -6.0})))
    shake = np.exp(-((np.arange(n) - 14) / 7.0) ** 2)
    ch["hr"] = ch.get("hr", 0) + shiver(n, 4.5, 1, 13) * shake
    ch["roll"] = ch["roll"] + shiver(n, 1.6, 4, 13) * shake
    for i, leg in enumerate(("fr", "hl", "fl", "hr")):   # its legs slide out from under it
        at = 14 + 2 * i
        ch[f"fx_{leg}"] = keys(n, k=[(0, 0), (at, 0), (at + 20, .23), (n - 1, .25)])["k"]
        ch[f"fz_{leg}"] = keys(n, k=[(0, 0), (at, 0), (at + 20, .14 if leg[0] == "f" else -.17), (n - 1, .15 if leg[0] == "f" else -.18)])["k"]
        ch[f"tc_{leg}"] = keys(n, k=[(0, 0), (12, 16), (at + 12, -12), (60, 7), (n - 1, 9)])["k"]
        ch[f"ts_{leg}"] = keys(n, k=[(0, 0), (at + 14, 9), (n - 1, 9)])["k"]
    return ch, n


CLIPS = {
    "idle": idle, "walk": lambda: crawl(False, False), "run": lambda: crawl(False, True), "turn": turn,
    "cling_idle": lambda: idle(True), "cling_walk": lambda: crawl(True, False), "cling_run": lambda: crawl(True, True),
    "cling_windup": cling_windup, "cling_strike": cling_strike, "cling_recover": cling_recover,
    "let_go": let_go, "fall": fall, "land": land,
    "lash_windup": lash_windup, "lash": lash, "lash_recover": lash_recover, "sweep_windup": sweep_windup, "sweep": sweep, "sweep_recover": sweep_recover,
    "claw_windup": claw_windup, "claw": claw, "claw_recover": claw_recover, "stagger": stagger, "death": death,
}
LOOPS = {"idle", "walk", "run", "turn", "cling_idle", "cling_walk", "cling_run", "fall"}
JOINS = [("cling_windup", "cling_strike"), ("cling_strike", "cling_recover"), ("let_go", "fall"), ("lash_windup", "lash"), ("lash", "lash_recover"), ("sweep_windup", "sweep"),
         ("sweep", "sweep_recover"), ("claw_windup", "claw"), ("claw", "claw_recover")]
