"""Every Scoriath clip, authored as key poses on the solver's control channels.

He is a slab of rock on a molten core: everything starts in the hips, the spine whips after them,
the shoulders after that, and the arms and claws drag behind (LAG). Nothing pops, and nothing is
upright: BASE is a deep hunch that every clip leaves from and falls back to.
"""
import numpy as np
from scipy.interpolate import CubicSpline, PchipInterpolator

import rig
from solver import BASE

FPS = 60
# Seconds each group trails the hips.
LAG = {"sp": .02, "sy": .02, "sr": .02, "cu": .035, "cf": .035, "hp": .05, "hy": .05, "hr": .05,
       "hx": .05, "hh": .05, "hz": .05, "ex": .05, "ey": .05, "ez": .05,
       "wf": .085, "wd": .085, "wt": .07, "fc": .11, "fs": .11, "tc": .11}


def _lag(ch):
    return LAG.get(ch[:-2] if ch[-2:] in ("_l", "_r") else ch, 0.0)


def both(**k):
    return {f"{a}_{s}": v for a, v in k.items() for s in "lr"}


def left(**k):
    return {f"{a}_l": v for a, v in k.items()}


def right(**k):
    return {f"{a}_r": v for a, v in k.items()}


def mirror(ch):
    """Swap sides of a channel dict (arrays or key poses)."""
    out = {}
    for k, v in ch.items():
        if k[-2:] in ("_l", "_r"):
            out[k[:-1] + ("r" if k[-1] == "l" else "l")] = v
        elif k in ("px", "pyaw", "proll", "sy", "sr", "hy", "hr"):
            out[k] = -v
        else:
            out[k] = v
    return out


def poses(dur, keys, lag=1.0, end_base=True, rel=True):
    """keys: [(t, {channel: offset from BASE}), ...]. A channel is keyed only where it is named;
    it starts at 0 unless the first pose names it, and returns to 0 at the end if end_base."""
    n = int(round(dur * FPS)) + 1
    t = np.arange(n) / FPS
    names = {c for _, p in keys for c in p}
    out = {}
    for c in names:
        ks = [(kt, p[c]) for kt, p in keys if c in p]
        if ks[0][0] > 0:
            ks.insert(0, (0.0, 0.0))
        if end_base and ks[-1][0] < dur:
            ks.append((dur, 0.0))
        d = _lag(c) * lag
        kt = np.array([k[0] for k in ks], float)
        # the drag fades in and out so the first and last frames stay exact
        inner = (kt > 0) & (kt < dur)
        kt[inner] = np.minimum(kt[inner] + d, dur - 1e-3 * (len(kt) - np.arange(len(kt)))[inner])
        kt = np.maximum.accumulate(kt + np.arange(len(kt)) * 1e-6)
        v = np.array([k[1] for k in ks], float)
        y = PchipInterpolator(kt, v)(np.minimum(t, kt[-1])) if len(kt) > 1 else np.full(n, v[0])
        out[c] = y + (BASE[c] if rel else 0)
    return out, n


def loop(dur, keys, lag=1.0):
    """Like poses(), but periodic: keys are smooth closed splines, the drag is a phase shift."""
    n = int(round(dur * FPS)) + 1
    t = np.arange(n) / FPS
    out = {}
    for c in {c for _, p in keys for c in p}:
        ks = [(kt, p[c]) for kt, p in keys if c in p]
        if len(ks) == 1:
            out[c] = np.full(n, ks[0][1] + BASE[c])
            continue
        kt = np.array([k[0] for k in ks] + [ks[0][0] + dur])
        v = np.array([k[1] for k in ks] + [ks[0][1]], float)
        s = CubicSpline(kt, v, bc_type="periodic")
        out[c] = s((t - _lag(c) * lag - kt[0]) % dur + kt[0]) + BASE[c]
    return out, n


def ground(ch, n):
    """Lifts claws and toes that a pose pushed below the floor, just enough to rest on it."""
    from solver import solve
    probes = {"hh": [("hand", (0, -.05, 0)), ("hand", (0, -.14, .06)), ("hand", (0, .04, .06))]
              + [(f"{f}_03", None) for f in rig.FINGERS + ("thumb",)],
              "fh": [("ball", (0, -.06, .18)), ("ball", (.1, -.05, .1)), ("ball", (-.1, -.05, .1)), ("ball", (0, 0, .16)), ("foot", (0, -.17, -.12))]}
    for _ in range(5):
        _, _, R, X = solve(ch, n)
        for c, pts in probes.items():
            for s in "lr":
                y = []
                for j, off in pts:
                    i = rig.INDEX[f"{j}_{s}"]
                    p = rig.PARENT[i]
                    y.append(X[:, i, 1] + (R[:, i] @ np.array(off))[:, 1] if off else 2.4 * X[:, i, 1] - 1.4 * X[:, p, 1] - .02)
                deep = np.maximum(-.01 - np.min(y, 0), 0)
                soft = np.convolve(np.pad(deep, 4, mode="edge"), np.hanning(11)[1:-1] / np.hanning(11).sum(), "valid")
                key = f"{c}_{s}"
                ch[key] = ch.get(key, BASE[key]) + np.maximum(deep, soft) / (rig.SCALE / 2.62)
    return ch, n


def add(ch, **waves):
    for k, v in waves.items():
        ch[k] = ch.get(k, BASE[k]) + v
    return ch


# ---- locomotion ----------------------------------------------------------------------------------

RUN_SPEED = 7.0
RUN_DUR = 0.80
# (plant phase, stance seconds, foot z where it lands, planted width offset)
RUN_FEET = {"l": (0.06, 0.200, 0.78, -0.09), "r": (0.44, 0.185, 0.66, -0.07)}
ANKLE_Z = rig.rest("foot_l")[2]


def _run_foot(s, dur, speed, plant, stance, land, width, n, lift=0.42, back=False, push=1.0):
    """Foot track in the body's frame: on the ground it moves back at exactly `speed`."""
    t = np.arange(n) / FPS
    u = (t - plant * dur) % dur
    z0, z1 = land, land - speed * stance
    swing = dur - stance
    q = np.clip((u - stance) / swing, 0, 1)
    on = u <= stance
    v = -speed * swing                    # leave and land at ground speed: no skid, no snap
    h00, h10 = 2 * q**3 - 3 * q**2 + 1, q**3 - 2 * q**2 + q
    h01, h11 = -2 * q**3 + 3 * q**2, q**3 - q**2
    m1 = v * 0.45
    z = np.where(on, z0 - speed * u, h00 * z1 + h10 * v * 0.55 + h01 * z0 + h11 * m1)
    p = np.clip(u / stance, 0, 1)
    up = np.sin(np.pi * q) ** 1.1 * lift * (1 - 0.25 * q)
    if back:
        roll = np.where(on, np.interp(p, [0, .35, 1], [26, 0, -4]), np.interp(q, [0, .4, 1], [-4, 16, 26]))
        toe = np.where(on, np.interp(p, [0, .35, 1], [26, 0, 0]), np.interp(q, [0, .5, 1], [0, 0, 26]))
    else:
        roll = np.where(on, np.interp(p, [0, .22, .55, 1], [-14, 0, 6, 44]),
                        np.interp(q, [0, .25, .6, 1], [44, 62, 12, -14]))
        toe = np.where(on, np.interp(p, [0, .5, 1], [0, 4, 40]), np.interp(q, [0, .3, 1], [40, 8, 0]))
    roll, toe = roll * push, toe * push
    # heel or toe rolls lift the ankle around the contact point
    r = np.radians(roll)
    lever_f, lever_b = 0.25, 0.07
    rock = np.where(r > 0, lever_f * np.sin(r), lever_b * np.sin(-r))
    h, f = rig.rest(f"foot_{s}")[1] - rig.rest(f"ball_{s}")[1], rig.rest(f"ball_{s}")[2] - rig.rest(f"foot_{s}")[2]
    zr = np.where(r > 0, h * np.sin(r) + f * (1 - np.cos(r)), 0.0)  # the ball holds the ground, not the ankle
    return {f"fz_{s}": z + zr - ANKLE_Z, f"fh_{s}": np.where(on, rock, np.maximum(up, 0) + rock),
            f"fp_{s}": roll, f"tb_{s}": toe, f"fx_{s}": np.full(n, width), f"fy_{s}": np.full(n, 6.0)}


def run_fwd():
    """A bounding, lopsided lope: he falls onto the long left lunge, the right leg catches up under
    him, and the whole mass heaves forward again. The claws drag and swing late."""
    d = RUN_DUR
    P = lambda p: p * d  # noqa: E731
    keys = [
        (P(.06), dict(py=-.04, pz=.10, pyaw=-15, ppitch=16, proll=-5, sp=2, sy=17, sr=5, hp=3, hr=4)),
        (P(.22), dict(py=-.21, pz=.05, pyaw=-6, ppitch=22, proll=-8, sp=16, sy=5, sr=8, hp=9, hr=3)),
        (P(.40), dict(py=-.09, pz=.04, pyaw=11, ppitch=17, proll=1, sp=10, sy=-13, sr=0, hp=4, hr=-2)),
        (P(.56), dict(py=-.17, pz=.03, pyaw=8, ppitch=21, proll=7, sp=14, sy=-9, sr=-7, hp=7, hr=-4)),
        (P(.74), dict(py=.01, pz=.12, pyaw=-3, ppitch=13, proll=3, sp=-4, sy=3, sr=-3, hp=-2, hr=0)),
        (P(.90), dict(py=.05, pz=.15, pyaw=-13, ppitch=11, proll=-2, sp=-7, sy=15, sr=2, hp=-3, hr=3)),
    ]
    arms = [
        # right arm reaches with the left leg, then is left behind; the left one answers, later and lower
        (P(.06), {**right(hx=.02, hh=.10, hz=.38, cu=9, cf=14, wf=-16, wd=10, fc=-10, fs=9, ez=.1, ey=.2),
                  **left(hx=.16, hh=.12, hz=-.50, cu=12, cf=-14, wf=16, wd=-14, fc=8, fs=0, ez=-.2, ey=.3)}),
        (P(.26), {**right(hx=.04, hh=-.04, hz=.12, cu=2, cf=8, wf=4, wd=0, fc=6, fs=2, ez=0, ey=.1),
                  **left(hx=.13, hh=.02, hz=-.30, cu=14, cf=-6, wf=10, wd=-6, fc=14, fs=0, ez=0, ey=.2)}),
        (P(.50), {**right(hx=.15, hh=.10, hz=-.46, cu=10, cf=-12, wf=18, wd=-14, fc=12, fs=0, ez=-.2, ey=.3),
                  **left(hx=.02, hh=.08, hz=.30, cu=5, cf=14, wf=-10, wd=10, fc=-8, fs=8, ez=.1, ey=.1)}),
        (P(.78), {**right(hx=.14, hh=.10, hz=-.16, cu=16, cf=0, wf=-6, wd=-10, fc=0, fs=4, ez=0, ey=.3),
                  **left(hx=.08, hh=-.02, hz=.02, cu=8, cf=2, wf=12, wd=4, fc=12, fs=2, ez=0, ey=.2)}),
    ]
    ch, n = loop(d, keys + arms, lag=0.8)
    for s, (p, st, land, w) in RUN_FEET.items():
        ch.update(_run_foot(s, d, RUN_SPEED, p, st, land, w, n))
    return ch, n


BACK_SPEED = 4.6
BACK_DUR = 0.85  # a whole number of frames, or the loop hitches
BACK_FEET = {"l": (0.05, 0.27), "r": (0.55, 0.27)}


def run_back():
    """Grudging, braced retreat: chest low toward the enemy, hips swinging the legs back."""
    d = BACK_DUR
    P = lambda p: p * d  # noqa: E731
    a = dict(py=-.05, pz=-.12, pyaw=9, ppitch=8, proll=4, sp=5, sy=-9, sr=-4, hp=0, hr=-2)
    b = dict(py=-.15, pz=-.10, pyaw=4, ppitch=11, proll=7, sp=10, sy=-4, sr=-7, hp=2, hr=-3)
    ma, mb = mirror(a), mirror(b)
    arm = {**left(hx=.10, hh=.10, hz=.16, cu=6, cf=6, wf=-8, wd=8, fc=-6, fs=6),
           **right(hx=.14, hh=.06, hz=-.12, cu=9, cf=-6, wf=10, wd=-6, fc=8, fs=2)}
    ch, n = loop(d, [(P(.05), a), (P(.22), b), (P(.55), ma), (P(.72), mb), (P(.12), arm), (P(.62), mirror(arm))])
    for s, (p, st) in BACK_FEET.items():
        land = -0.62
        f = _run_foot(s, d, -BACK_SPEED, p, st, land, 0.05, n, lift=.26, back=True)
        ch.update(f)
    return ch, n


WALK_SPEED = 1.5
WALK_DUR = 1.4
WALK_FEET = {"l": (0.0, 0.86), "r": (0.5, 0.86)}


def walk():
    """Slow, for once without hurry: the hips roll over each leg, the claws hang and trail, the head
    is up, for what he sees. Only the cutscene in the vale uses it."""
    d = WALK_DUR
    P = lambda p: p * d  # noqa: E731
    a = [(P(.04), dict(py=-.035, px=-.01, pz=.035, pyaw=-8, ppitch=0, proll=-1, sp=-4, sy=13, sr=1)),
         (P(.17), dict(py=-.05, px=.035, pz=.045, pyaw=-4, ppitch=2, proll=3, sp=-1, sy=7, sr=-4)),
         (P(.34), dict(py=.03, px=.055, pz=.02, pyaw=2, ppitch=-2, proll=2, sp=-6, sy=-3, sr=-3))]
    keys = a + [(t + d / 2, mirror(p)) for t, p in a]
    arm = [(P(.05), {**right(hx=.05, hh=.05, hz=.24, cf=7, wf=-5, wd=5, fc=-3, fs=4),
                     **left(hx=.07, hh=.06, hz=-.22, cf=-6, wf=9, wd=-6, fc=7, fs=0)}),
           (P(.30), {**right(hx=.03, hh=.0, hz=.04, cf=2, wf=3, wd=0, fc=4, fs=2),
                     **left(hx=.05, hh=.0, hz=-.04, cf=-2, wf=4, wd=0, fc=4, fs=2)})]
    keys += arm + [(t + d / 2, mirror(p)) for t, p in arm]
    keys += [(P(.1), dict(hp=-10, hy=3)), (P(.6), dict(hp=-12, hy=-3))]
    ch, n = loop(d, keys, lag=2.0)
    for s, (p, st) in WALK_FEET.items():
        ch.update(_run_foot(s, d, WALK_SPEED, p, st, 0.62, 0.0, n, lift=.15, push=.62))
    return ch, n


def idle():
    """Slow furnace breathing: the back swells, weight grinds from one leg to the other, claws work."""
    d = 6.0
    keys = [
        (0.0, dict(py=0, sp=0, ppitch=0, **both(cu=0, cf=0))),
        (1.3, dict(py=.028, sp=-6, ppitch=-2, **both(cu=7, cf=-5))),
        (3.0, dict(py=-.012, sp=1.5, ppitch=.5, **both(cu=-1, cf=1))),
        (4.3, dict(py=.024, sp=-5, ppitch=-2, **both(cu=6, cf=-4))),
    ]
    sway = [
        (0.6, dict(px=.045, proll=2.2, pyaw=3, sr=-3, sy=-3, hr=2, hy=2)),
        (2.4, dict(px=.02, proll=1, pyaw=1, sr=-1, sy=2, hr=0, hy=9)),
        (3.7, dict(px=-.045, proll=-2.2, pyaw=-3, sr=3, sy=3, hr=-2, hy=-2)),
        (5.2, dict(px=-.02, proll=-1, pyaw=-1, sr=1, sy=-3, hr=0, hy=-8)),
        (0.7, dict(hp=0)), (2.0, dict(hp=-4)), (3.6, dict(hp=2)), (4.8, dict(hp=-3)),
    ]
    arms = [
        (0.4, left(hx=.00, hz=.03, hh=.02, wf=0, wd=0, fc=-4, fs=2, tc=0)),
        (1.7, left(hx=.05, hz=-.04, hh=.06, wf=8, wd=-6, fc=9, fs=0, tc=6)),
        (2.6, left(hx=.03, hz=.01, hh=.03, wf=-6, wd=4, fc=-10, fs=9, tc=-6)),
        (4.4, left(hx=.02, hz=.06, hh=.05, wf=4, wd=3, fc=4, fs=2, tc=3)),
        (1.0, right(hx=.03, hz=-.03, hh=.05, wf=6, wd=-4, fc=5, fs=0, tc=4)),
        (2.9, right(hx=.00, hz=.05, hh=.01, wf=-3, wd=5, fc=-5, fs=4, tc=-2)),
        (4.2, right(hx=.05, hz=-.02, hh=.06, wf=10, wd=-6, fc=16, fs=0, tc=8)),
        (5.1, right(hx=.04, hz=.02, hh=.04, wf=-8, wd=4, fc=-11, fs=10, tc=-6)),
    ]
    return loop(d, keys + sway + arms, lag=2.5)


TURN_DEG, TURN_DUR = 70.0, 0.62


def turn(sign):
    """In-place turn, two heavy steps. The game turns the model by TURN_DEG * ease(t); planted feet
    counter that exactly, so they hold the ground. sign +1: to his left."""
    n = int(round(TURN_DUR * FPS)) + 1
    t = np.arange(n) / (n - 1)
    ease = t * t * (3 - 2 * t)
    psi = sign * TURN_DEG * ease
    k = lambda a, b: np.clip((t - a) / (b - a), 0, 1)  # noqa: E731
    sm = lambda x: x * x * (3 - 2 * x)  # noqa: E731
    lead, trail = ("l", "r") if sign > 0 else ("r", "l")
    ch = {}
    for s, (a, b) in ((lead, (.02, .48)), (trail, (.46, .96))):
        sx = 1 if s == "l" else -1
        q = k(a, b)
        w = np.radians(sign * TURN_DEG * sm(q) - psi)  # foot yaw left over in the model's frame
        r = rig.rest(f"foot_{s}")
        x0, z0 = r[0] + sx * BASE[f"fx_{s}"], r[2]
        x = x0 * np.cos(w) + z0 * np.sin(w)
        z = -x0 * np.sin(w) + z0 * np.cos(w)
        ch[f"fx_{s}"] = sx * (x - r[0])
        ch[f"fz_{s}"] = z - r[2]
        ch[f"fy_{s}"] = BASE[f"fy_{s}"] + sx * np.degrees(w)
        ch[f"fh_{s}"] = .17 * np.sin(np.pi * q) ** 1.3
        ch[f"fp_{s}"] = 12 * np.sin(np.pi * q)
    e = np.sin(np.pi * t)
    e2 = np.sin(2 * np.pi * t)
    add(ch, py=-.06 * e - .02 * np.abs(e2), px=-sign * .07 * e2, proll=-sign * 4 * e2, pyaw=sign * 9 * e,
        sy=sign * 16 * np.sin(np.pi * t ** .8), sp=6 * e, sr=sign * 5 * e2, hy=sign * 12 * e)
    late = np.sin(np.pi * t ** 1.4)
    for s in "lr":
        out = 1 if s == trail else .4
        add(ch, **{f"hx_{s}": .16 * out * late, f"hz_{s}": (.10 if s == trail else -.14) * late,
                   f"hh_{s}": .06 * late, f"wf_{s}": -26 * late, f"fc_{s}": -22 * late, f"fs_{s}": 12 * late,
                   f"cu_{s}": 6 * e})
    return ch, n


def stop():
    """He cannot simply stop: feet brace, the mass slides on over them, heaves back and settles."""
    ch, n = poses(0.75, [
        (0.0, dict(py=-.06, pz=.0, ppitch=8, sp=-2, hp=0, pyaw=-8, sy=10,
                   **left(fz=.34, fx=.08, hz=-.24, hh=.08, hx=.12, cf=-8), **right(fz=-.26, fx=.06, hz=.10, fp=16, tb=14, fh=.06))),
        (0.12, dict(py=-.17, pz=.10, ppitch=18, sp=18, hp=6, pyaw=-6, sy=8, proll=-3,
                    **left(fz=.34, fx=.08, hz=.28, hh=.02, hx=.10, cf=14, wf=-18, fc=-12, fs=8),
                    **right(fz=-.26, fx=.06, hz=.34, hh=.03, hx=.08, cf=14, wf=-16, fc=-12, fs=8, fp=16, tb=14, fh=.06))),
        (0.34, dict(py=-.02, pz=-.05, ppitch=-5, sp=-10, hp=-5, pyaw=-3, sy=3, proll=2,
                    **left(fz=.34, fx=.08, hz=-.10, hh=.05, hx=.08, cf=-8, wf=12, fc=10, fs=0),
                    **right(fz=-.20, fh=.10, fx=.06, hz=-.08, hh=.05, hx=.08, cf=-8, wf=12, fc=10, fs=0, fp=8, tb=4))),
        (0.50, dict(py=-.05, pz=.0, ppitch=3, sp=5, **left(fz=.20, fh=.09), **right(fz=0, fh=0, fp=0, tb=0))),
        (0.62, dict(py=-.03, **left(fz=0, fh=0, fx=0), **right(fx=0))),
    ])
    return ch, n


# ---- attacks -------------------------------------------------------------------------------------

CAST_STEP = 0.32  # the fire interval: at this time one hand's cast has coiled the other for its own


def _coil(s):
    """Claw drawn back by the ribs, chest wound up behind it (s: the casting hand)."""
    sg = 1 if s == "l" else -1
    c = left if s == "l" else right
    o = right if s == "l" else left
    return {**dict(pyaw=sg * 6, sy=sg * 24, sr=sg * 4, sp=-2, py=-.02, pz=-.04, ppitch=-2, hp=-4, carry=-.55, hy=-sg * 12),
            **c(hx=.10, hh=.42, hz=-.30, cu=14, cf=-16, ex=.1, ey=.25, ez=-.35, wf=-30, wd=24, wt=0, fc=6, fs=4),
            **o(hx=.04, hh=.24, hz=.26, cu=4, cf=10, ex=0, ey=.1, ez=0, wf=10, wd=0, wt=0, fc=10, fs=0)}


def _fling(s):
    """Claw thrown out from the hips through the shoulder, fingers splayed at the target."""
    sg = 1 if s == "l" else -1
    c = left if s == "l" else right
    o = right if s == "l" else left
    return {**dict(pyaw=-sg * 7, sy=-sg * 26, sr=-sg * 5, sp=10, py=-.07, pz=.07, ppitch=5, hp=0, carry=-.55, hy=sg * 14),
            **c(hx=.10, hh=.92, hz=.50, cu=20, cf=22, ex=.2, ey=-.25, ez=0, wf=-8, wd=74, wt=0, fc=-20, fs=16),
            **o(hx=.12, hh=.16, hz=-.24, cu=8, cf=-10, ex=0, ey=.2, ez=0, wf=14, wd=-6, wt=0, fc=14, fs=0)}


def cast(s):
    drop = _fling(s)
    c = "_" + s
    sg = 1 if s == "l" else -1
    drop.update({"hh" + c: .74, "hz" + c: .46, "wd" + c: 46, "fc" + c: -6, "sp": 13, "sy": -sg * 22, "py": -.08})
    return poses(0.80, [(0.0, _coil(s)), (0.115, _fling(s)), (0.18, drop),
                        (CAST_STEP, _coil("r" if s == "l" else "l")),
                        (0.50, dict(sp=3, py=-.03, **both(hh=.14, hx=.05, fc=6, wf=6)))], lag=0.12)


def lava_wave():
    """He rears up, drives both claws into the ground, heaves it forward (the wave leaves at 0.28 s, claws
    low in front) and rips them up and apart into a roar. Rooted meanwhile, so the legs always join in."""
    ch, n = poses(1.25, [
        (0.05, dict(**both(hx=.02, hh=.50, hz=.34))),   # in front of him: past his sides the elbows would flip
        (0.12, dict(py=.08, pz=-.05, ppitch=-14, sp=-30, hp=-16, **both(hx=.08, hh=1.22, hz=.10, cu=28, cf=0, wf=-10, wd=44, fc=-14, fs=18, ex=.3, ey=.1, ez=.9, fx=.10))),
        (0.165, dict(sp=2, ppitch=8, **both(hx=.02, hh=.80, hz=.50, wd=24))),
        (0.21, dict(py=-.36, pz=.0, ppitch=26, sp=32, hp=2, **both(hx=.02, hh=.06, hz=.28, cu=-2, cf=20, wf=0, wd=6, fc=14, fs=16, ex=.1, ey=.1, ez=0, fx=.13))),
        (0.28, dict(py=-.31, pz=.12, ppitch=22, sp=24, hp=-6, **both(hx=.00, hh=.14, hz=.48, cu=4, cf=24, wf=-6, wd=26, fc=6, fs=18, ex=.1, ey=.1, ez=0, fx=.13))),
        (0.36, dict(py=-.12, pz=.13, ppitch=4, sp=-6, hp=-14, **both(hx=.08, hh=.62, hz=.52, cu=16, cf=14, wf=-14, wd=52, fc=-12, fs=20))),
        (0.48, dict(py=.09, pz=.08, ppitch=-15, sp=-36, hp=-32, **both(hx=.32, hh=.98, hz=.24, cu=24, cf=-10, wf=-22, wd=52, fc=-22, fs=22, ez=.4, ey=-.1, fx=.13))),
        (0.74, dict(py=.06, pz=.05, ppitch=-13, sp=-33, hp=-31, **both(hx=.36, hh=.88, hz=.18, cu=22, cf=-14, wf=-20, wd=44, fc=-18, fs=20, ez=.4, ey=-.1, fx=.13))),
        (1.00, dict(py=-.10, pz=.0, ppitch=6, sp=10, hp=3, **both(hx=.08, hh=.10, hz=.12, cu=4, cf=8, wf=10, wd=0, fc=12, fs=0, ez=0, ey=0, fx=.05))),
    ], lag=0.0)
    t = np.arange(n) / FPS
    shake = np.sin(2 * np.pi * 9 * t) * np.clip((t - .42) / .08, 0, 1) * np.clip((.86 - t) / .2, 0, 1)
    return add(ch, sy=1.8 * shake, hr=3.0 * np.roll(shake, 2), hh_l=.012 * shake, hh_r=-.012 * shake), n


def barrier():
    """Forearms slam together, then he tears the air open: a wall of rock and fire."""
    return poses(1.05, [
        (0.0, dict(sp=4, **both(hh=.10, hz=.06))),
        (0.12, dict(py=-.16, ppitch=6, sp=16, hp=8, **both(hx=-.32, hh=.62, hz=.34, cf=26, cu=16, wf=14, wd=20, fc=22, fs=0, ey=-.3, ez=.5, fx=.06))),
        (0.30, dict(py=.02, ppitch=-9, sp=-22, hp=-8, **both(hx=.42, hh=.80, hz=.22, cf=-16, cu=18, wf=-24, wd=44, fc=-20, fs=18, ey=-.2, ez=.1, fx=.08))),
        (0.58, dict(py=-.01, ppitch=-8, sp=-19, hp=-6, **both(hx=.40, hh=.72, hz=.24, cf=-14, cu=14, wf=-18, wd=38, fc=-14, fs=16, ey=-.2, ez=.1, fx=.08))),
        (0.82, dict(py=-.07, ppitch=3, sp=7, hp=2, **both(hx=.08, hh=.08, hz=.08, cf=6, cu=2, wf=8, wd=0, fc=10, fs=0, ey=0, ez=0, fx=.02))),
    ], lag=0.25)


RELOAD_IMPACT = 0.55


def reload():
    """Rears up with both fists overhead, the whole spine bent like a bow, and breaks them on the
    ground: fresh lava bursts out. Impact at RELOAD_IMPACT of the clip."""
    d = 1.5
    i = RELOAD_IMPACT * d
    return poses(d, [
        (0.16, dict(py=-.14, ppitch=6, sp=12, hp=4, **both(hx=.12, hh=.10, hz=-.10, cu=0, cf=0, wf=6, wd=0, fc=14, fs=0, fx=.06))),
        # the fists rise in front of him: straight out to the side they would pass the elbow pole and flip the elbows
        (0.33, dict(**both(hx=-.04, hh=.62, hz=.44))),
        (0.50, dict(py=.07, pz=-.04, ppitch=-14, sp=-30, hp=-18, **both(hx=.04, hh=1.32, hz=-.02, cu=30, cf=0, wf=0, wd=40, fc=30, fs=0, ex=.3, ey=.1, ez=.9, fx=.09))),
        (0.67, dict(py=.09, pz=-.06, ppitch=-16, sp=-36, hp=-20, **both(hx=.02, hh=1.34, hz=-.14, cu=34, cf=-4, wf=0, wd=40, fc=38, fs=0, ex=.3, ey=.1, ez=.9, fx=.10))),
        (i - .055, dict(sp=6, ppitch=10, **both(hx=-.06, hh=.85, hz=.50, wd=20))),
        (i, dict(py=-.36, pz=-.04, ppitch=26, sp=34, hp=4, **both(hx=-.08, hh=.10, hz=.20, cu=-4, cf=20, wf=4, wd=0, fc=40, fs=0, ex=.1, ey=.1, ez=0, fx=.12))),
        (i + .13, dict(py=-.31, pz=-.03, ppitch=23, sp=29, hp=6, **both(hx=-.06, hh=.12, hz=.20, cu=8, cf=18, wf=10, wd=0, fc=36, fs=0, ex=0, ey=.1, ez=0, fx=.12))),
        (i + .36, dict(py=-.03, pz=.0, ppitch=-2, sp=-6, hp=-5, **both(hx=.10, hh=.14, hz=-.04, cu=8, cf=-4, wf=-10, wd=6, fc=-10, fs=8, fx=.06))),
    ], lag=0.0)


def reload_run():
    """The same recharge on the run, for the upper body alone: he throws his arms wide and breaks his fists
    on each other in front of his chest. Impact at RELOAD_IMPACT as in reload(), so the two can swap."""
    d = 1.5
    i = RELOAD_IMPACT * d
    return poses(d, [
        (0.22, dict(sp=4, hp=-2, **both(hx=.10, hh=.26, hz=.12, cu=6, cf=0, wf=6, wd=10, fc=20, fs=0))),
        (0.48, dict(sp=-13, hp=-8, **both(hx=.40, hh=.62, hz=-.02, cu=18, cf=-16, wf=-8, wd=20, fc=34, fs=0, ex=.3, ey=-.4, ez=-.3))),
        (0.68, dict(sp=-17, hp=-10, **both(hx=.44, hh=.68, hz=-.08, cu=20, cf=-20, wf=-10, wd=22, fc=40, fs=0, ex=.3, ey=-.4, ez=-.3))),
        (i - .05, dict(**both(hx=-.02, hh=.66, hz=.34))),
        (i, dict(sp=7, hp=3, **both(hx=-.42, hh=.60, hz=.36, cu=10, cf=26, wf=4, wd=26, fc=42, fs=0, ex=.9, ey=-.1, ez=0))),
        (i + .07, dict(sp=9, hp=5, **both(hx=-.38, hh=.58, hz=.35, cu=8, cf=24, wf=6, wd=26, fc=42, fs=0, ex=.9, ey=-.1, ez=0))),
        (i + .24, dict(sp=-10, hp=-8, **both(hx=.24, hh=.44, hz=.20, cu=12, cf=-10, wf=-16, wd=16, fc=-14, fs=16, ex=.4, ey=-.3, ez=-.3))),
        (i + .44, dict(sp=2, hp=0, **both(hx=.10, hh=.14, hz=.06, cu=4, cf=0, wf=4, wd=0, fc=6, fs=0))),
    ], lag=0.0)


ULT_ERUPT = 0.50  # abilities.ultimate.windup: he bursts at this time, whatever the clip's length


def ult():
    """Eruption: he drags his fists into the core and folds shut round them, boiling over; then it blows him
    open. Claws flung high over the horns, chest to the sky, held shaking while it pours out of him, and he
    tears the arms down into a stance that dares anyone to come."""
    d = 2.3
    e = ULT_ERUPT
    up = dict(py=.10, pz=.04, ppitch=-19, sp=-46, hp=-46,
              **both(hx=.34, hh=1.50, hz=.16, cu=34, cf=-10, wf=-30, wd=74, fc=-24, fs=24, ex=.5, ey=.1, ez=.7, fx=.20))
    ch, n = poses(d, [
        (0.12, dict(py=-.10, ppitch=2, sp=-6, **both(hx=.26, hh=.40, hz=.24, cu=10, fc=-10, fs=12, ex=.3, ey=0, ez=0))),
        (0.27, dict(py=-.36, pz=-.06, ppitch=20, sp=36, hp=20, **both(hx=-.26, hh=.30, hz=.22, cu=16, cf=28, wf=26, wd=4, fc=40, fs=0, ex=.4, ey=-.2, ez=.0, fx=.12))),
        (e - .07, dict(py=-.42, pz=-.06, ppitch=24, sp=42, hp=24, **both(hx=-.27, hh=.27, hz=.20, cu=20, cf=30, wf=28, wd=4, fc=44, fs=0, ex=.4, ey=-.2, ez=.0, fx=.16))),
        (e - .01, dict(py=-.12, ppitch=2, sp=0, hp=-10, **both(hx=.04, hh=.95, hz=.46, cu=24, cf=8, wf=0, wd=40, fc=0, fs=12, ex=.4, ey=0, ez=.4))),
        (e + .07, up),
        (e + .22, dict(up, py=.07, sp=-42, hp=-43, **both(hh=1.44, hx=.38))),
        (e + .50, dict(up, py=.13, ppitch=-21, sp=-50, hp=-50, **both(hh=1.54, hx=.42, hz=.10, wd=80))),
        (e + .80, dict(up, py=.08, sp=-44, hp=-46, **both(hh=1.46, hx=.40))),
        (e + .98, dict(py=-.08, pz=.06, ppitch=4, sp=4, hp=-14, **both(hx=.38, hh=.70, hz=.44, cu=14, cf=6, wf=0, wd=40, fc=4, fs=16, ex=.4, ey=0, ez=.3))),
        (e + 1.14, dict(py=-.22, pz=.08, ppitch=12, sp=14, hp=-10, **both(hx=.30, hh=.10, hz=.16, cu=8, cf=4, wf=8, wd=4, fc=20, fs=8, ex=.1, ey=.1, ez=0, fx=.16))),
        (e + 1.42, dict(py=-.16, pz=.05, ppitch=8, sp=9, hp=-8, **both(hx=.24, hh=.10, hz=.10, cu=6, cf=2, wf=8, wd=2, fc=14, fs=6, ex=0, ey=0, ez=0, fx=.12))),
    ], lag=0.0)
    t = np.arange(n) / FPS
    boil = np.clip((t - .20) / .22, 0, 1) * (t < e - .03)                              # it wants out
    roar = np.clip((t - e - .06) / .06, 0, 1) * np.clip((e + .92 - t) / .25, 0, 1)      # and there it goes
    shake = np.sin(2 * np.pi * 11 * t) * (.7 * boil + roar)
    slow = np.sin(2 * np.pi * 7.5 * t + 1) * roar
    return add(ch, sy=1.8 * shake, sr=1.2 * slow, hr=3.4 * np.roll(shake, 2), hh_l=.016 * shake, hh_r=-.016 * shake,
               hx_l=.014 * slow, hx_r=.014 * slow, fc_l=6 * shake, fc_r=-6 * shake), n


def dash_fwd():
    """He drops and slides: one foot thrust out in front, the other knee nearly down, hips turned side on, and
    the claw behind him dug into the ground, ripping it open. Held low the whole way, then he heaves up."""
    d = 0.68
    low = dict(py=-.62, pz=-.10, ppitch=-2, pyaw=-30, sp=2, sy=-16, sr=-10, hp=-14, hy=34, carry=-.4,
               **left(fz=.98, fh=.03, fp=-16, tb=8, fx=.02, fy=-14), **right(fz=-.52, fh=.06, fp=52, tb=34, fx=.10, fy=12),
               **left(hx=.22, hh=.52, hz=.36, cu=12, cf=10, wf=-14, wd=34, fc=-14, fs=16, ex=.3, ey=0, ez=.2),
               **right(hx=.34, hh=-.10, hz=-.62, cu=-6, cf=-18, wf=-4, wd=-4, fc=16, fs=14, ex=.1, ey=.5, ez=-.2))
    ch, n = poses(d, [
        (0.0, dict(py=-.12, ppitch=8, sp=8)),
        (0.075, low),
        (0.22, dict(low, py=-.66, pz=-.14, ppitch=-6, sp=5, sy=-20, hp=-17, hh_l=.62, hz_l=.30, hz_r=-.68)),
        (0.40, dict(low, py=-.60, pz=-.04, ppitch=2, sp=4, sy=-12, hh_l=.44, hz_l=.40, hz_r=-.58)),
        (0.54, dict(py=-.24, pz=.10, ppitch=14, pyaw=-4, sp=14, sy=6, sr=0, hp=0, hy=4,
                    **left(fz=.34, fh=0, fp=0, tb=0), **right(fz=.10, fh=.14, fp=20, tb=8),
                    **both(hx=.08, hh=.10, hz=.16, cu=2, cf=8, wf=-10, wd=8, fc=-10, fs=8))),
    ], lag=0.1)
    return ground(ch, n)


# ---- damage, death, waking -----------------------------------------------------------------------


def hit():
    return poses(0.45, [
        (0.06, dict(pz=-.05, py=-.05, ppitch=-6, sp=-15, sy=13, sr=6, hp=-14, hr=8, hy=8, **both(hx=.10, hh=.10, hz=.10, cu=14, cf=-8, wf=-14, fc=-14, fs=8))),
        (0.20, dict(pz=.0, py=-.06, ppitch=3, sp=8, sy=4, sr=2, hp=5, hr=3, hy=2, **both(hx=.03, hh=.03, hz=.05, cu=2, cf=6, wf=8, fc=10, fs=0))),
    ], lag=0.5)


def hit_heavy():
    return poses(0.95, [
        (0.09, dict(pz=-.18, py=-.10, ppitch=-14, sp=-26, sy=22, sr=10, hp=-24, hr=12, hy=10, **both(hx=.22, hh=.30, hz=.16, cu=16, cf=-14, wf=-24, wd=14, fc=-18, fs=14),
                    **left(fz=.05), **right(fz=-.10, fh=.08))),
        (0.26, dict(pz=-.20, py=-.22, ppitch=6, sp=14, sy=8, sr=4, hp=6, hr=6, hy=0, **both(hx=.10, hh=.06, hz=.18, cu=2, cf=10, wf=10, wd=0, fc=10, fs=0),
                    **left(fz=.05), **right(fz=-.36, fh=0))),
        (0.55, dict(pz=-.08, py=-.12, ppitch=4, sp=8, sy=2, hp=4, **left(fz=.02), **right(fz=-.36, fh=0))),
        (0.75, dict(py=-.04, **right(fz=-.10, fh=.08))),
    ], lag=0.6)


# lying prone, one arm folded under him (death's last pose and wake's first)
_LIE = dict(py=-.82, pz=-.42, px=.0, pyaw=4, ppitch=66, proll=4, sp=-34, sy=8, sr=6, hp=40, hy=26, hr=12, hw=1.0, carry=1.0,
            **left(hx=.22, hh=.52, hz=.50, cu=16, cf=10, ex=.6, ey=.5, ez=0, wf=-14, wd=84, wt=0, fc=-2, fs=8, fz=-1.32, fh=-.035, fp=140, tb=0, fx=.005, fy=14, kx=.5),
            **right(hx=.44, hh=.50, hz=.16, cu=8, cf=8, ex=.5, ey=.5, ez=0, wf=-10, wd=80, wt=0, fc=6, fs=4, fz=-1.08, fh=-.04, fp=140, tb=0, fx=.20, fy=34, kx=1.3))


def _feet(l, r):
    ks = ("fz", "fh", "fp", "tb", "fx")
    return {**{f"{k}_l": v for k, v in zip(ks, l)}, **{f"{k}_r": v for k, v in zip(ks, r)}}


DEATH_KNEES, DEATH_DOWN = 1.02, 2.52  # seconds: his knees strike the ground, and his chest does (player_animator.hpp)


def death():
    """The blow drives him back two steps. He claws at the core going out in his chest, his knees give, and he
    kneels there swaying, lifts his head once more, and goes over on his face. The knees stay where they
    landed: he topples over them into the pose wake() starts from."""
    kneel = _feet((-1.20, .06, 58, 40, .05), (-1.10, .06, 58, 40, .09))
    chest = right(hx=-.16, hh=.42, hz=.24, cu=8, cf=16, ex=.5, ey=.1, wf=34, wd=6, fc=22, fs=0)   # a claw on the core
    return ground(*poses(3.4, [
        # thrown back: the chest first, then the arms, the head last
        (0.11, dict(pz=-.15, py=-.03, ppitch=-13, sp=-32, sy=12, sr=6, hp=-20, hr=6,
                    **both(hx=.24, hh=.30, hz=.18, cu=16, cf=-12, wf=-22, wd=18, fc=-18, fs=14), **_feet((0, 0, 0, 0, 0), (-.16, .10, 4, 0, .02)))),
        (0.20, dict(hp=-36, hr=10, **both(hx=.34, hh=.50, hz=.06))),
        # one step, and the next, longer one
        (0.32, dict(pz=-.42, py=-.14, ppitch=-6, sp=-14, sy=5, sr=-3, hp=-14, hr=2,
                    **both(hx=.22, hh=.26, hz=.10, cu=6, cf=-2, wf=-4, wd=10, fc=0, fs=8), **_feet((-.06, .01, 10, 10, 0), (-.66, 0, 0, 0, .05)))),
        (0.48, dict(pz=-.64, py=-.10, ppitch=0, sp=0, sy=-3, sr=-5, hp=2, hr=-3, **left(fz=-.62, fh=.15, fp=16, tb=6), **right(fz=-.66, fh=0, fp=2))),
        (0.64, dict(pz=-.80, py=-.19, ppitch=4, sp=10, sy=-6, sr=-1, hp=14, hr=-2,
                    **left(hx=.10, hh=.10, hz=.10, cu=0, cf=6, wf=8, wd=2, fc=10, fs=2), **chest, **left(fz=-1.20, fh=0, fp=0, tb=0, fx=.05), **right(fz=-.70, fh=.02, fp=14, tb=12))),
        # the other foot is drawn in as his weight goes, and both knees give
        (0.82, dict(pz=-.83, py=-.33, ppitch=7, sp=15, sy=-5, sr=1, hp=22, hr=0, **left(fz=-1.20, fh=.03, fp=22, tb=20), **right(fz=-1.08, fh=.06, fp=26, tb=22, fx=.09))),
        (DEATH_KNEES, dict(pz=-.82, py=-.67, ppitch=10, sp=20, sy=-3, sr=1, hp=20, hr=0, **left(hx=.08, hh=.16, hz=.18, cu=4, cf=10, wf=-6, wd=24, fc=2, fs=4), **kneel)),
        # the blow of it runs up through him: the chest folds on, the head nods after it
        (1.13, dict(py=-.70, ppitch=13, sp=30, hp=36, hh_l=.08, cu_l=-6)),
        (1.34, dict(pz=-.82, py=-.665, ppitch=8, sp=22, sy=-1, sr=-2, hp=30, hr=-2, hh_l=.10, cu_l=0)),
        # a breath: the claw slips off his chest, and he looks up at where he was going
        (1.56, dict(ppitch=2, sp=6, sr=-4, hp=6, hr=-5, **chest)),
        (1.90, dict(pz=-.86, py=-.63, ppitch=-8, sp=-18, sy=2, sr=-4, hp=-34, hr=-7,
                    **both(hx=.08, hh=.12, hz=.14, cu=4, cf=4, wf=4, wd=12, fc=8, fs=2, ex=.1, ey=0))),
        # then there is nothing left to hold him up: slowly over the knees, and faster
        (2.13, dict(pz=-.80, py=-.65, ppitch=6, sp=0, sy=3, sr=-1, hp=-6, hr=-3, **both(hh=.10, hz=.16, cu=0))),
        (2.30, dict(pz=-.69, py=-.69, ppitch=24, sp=4, sy=5, sr=3, hp=20, hr=2, hy=4,
                    **left(hx=.12, hh=.18, hz=.34, wd=36, wf=-6), **right(hx=.22, hh=.20, hz=.18, wd=36, wf=-4), **_feet((-1.22, .06, 66, 34, .05), (-1.10, .06, 66, 34, .12)))),
        (2.43, dict(pz=-.55, py=-.755, ppitch=46, sp=-10, sy=7, sr=5, hp=26, hr=7, hy=14,
                    **left(hx=.18, hh=.36, hz=.46, wd=64, wf=-12, fc=-6, fs=8), **right(hx=.34, hh=.36, hz=.18, wd=62, wf=-10, fc=-2, fs=6), **_feet((-1.27, .02, 104, 14, .03), (-1.09, .02, 104, 14, .16)))),
        (DEATH_DOWN, {**_LIE, "py": -.83, "hp": 26, "sp": -30}),
        # the head drops last, and what is left of a breath goes out of him
        (2.60, {**_LIE, "py": -.805, "hp": 43, "sp": -36, "ppitch": 65}),
        (2.72, {**_LIE, "hp": 37}),
        (2.92, {**_LIE, "py": -.812, "sp": -31, **both(cu=16)}),
        (3.30, _LIE),
        (3.4, _LIE),
    ], lag=0.0, end_base=False))


def track(n, keys):
    """A path through (t, point) keys that comes to rest where two keys agree. Returns (n, 3)."""
    t = np.arange(n) / FPS
    return PchipInterpolator([k[0] for k in keys], np.array([k[1] for k in keys], float))(np.clip(t, keys[0][0], keys[-1][0]))


def hold(ch, n, hands):
    """Puts hands where they belong in the world, whatever the body does over them. hands: side -> (path (n, 3) in
    metres, x outwards; how much of it (n,), the rest is the pose's own hx / hh / hz)."""
    from solver import solve
    _, _, _, X = solve(ch, n)
    yaw = lambda k: np.broadcast_to(np.asarray(ch.get(k, BASE[k]), float), (n,))  # noqa: E731
    turn = rig.rot("y", yaw("pyaw") + yaw("sy") * yaw("carry"))
    for s, (at, amount) in hands.items():
        mirror_x = np.array([1.0 if s == "l" else -1.0, 1, 1])
        v = np.einsum("tba,tb->ta", turn, at * mirror_x - X[:, rig.INDEX[f"upperarm_{s}"]]) * mirror_x
        for k, c in enumerate(("hx", "hh", "hz")):
            own = np.broadcast_to(np.asarray(ch.get(f"{c}_{s}", BASE[f"{c}_{s}"]), float), (n,))
            ch[f"{c}_{s}"] = own + (v[:, k] - own) * amount
    return ch, n


WAKE_DUR = 5.4
# When each claw holds the ground (seconds, from the plant to the push off it) and where (x outwards, y, z)
WAKE_PLANTS = {"r": (.92, 4.22, (.50, .17, .66)), "l": (1.36, 3.10, (.46, .17, .50))}


def wake():
    """Centuries in the river: he comes to, claws a hold on the stone, heaves, buckles, heaves again, drags a foot
    under himself, waits on one knee for the strength, and only then stands, straight into his hunch."""
    from solver import solve
    d = WAKE_DUR
    lie = {k: v for k, v in _LIE.items() if k[:2] in ("fz", "fh", "fp", "tb", "fx", "fy", "kx")}
    tuck = _feet((-1.10, .07, 70, 8, .09), (-.94, .08, 66, 8, .18)) | dict(kx_l=.3, kx_r=.8, fy_l=10, fy_r=20)
    fours = _feet((-.86, .05, 62, 20, .07), (-.80, .05, 62, 24, .10)) | dict(kx_l=.1, kx_r=.3, fy_l=4, fy_r=8)
    kneel = _feet((.10, 0, 0, 0, .06), (-.74, .06, 58, 40, .08)) | dict(kx_l=.05, kx_r=.1, fy_l=4, fy_r=2)
    keys = [
        (0.0, _LIE),
        # a breath goes in, and the embers with it
        (0.42, {**_LIE, "sp": -30, "py": -.81, **both(cu=20)}),
        (0.70, {**_LIE, "sp": -35, "hp": 36, "hy": 18, "hr": 8}),
        # the right claw reaches out and takes hold; the head comes up to look where
        (1.02, dict(py=-.81, pz=-.42, pyaw=6, ppitch=65, proll=6, sp=-38, sy=10, sr=8, hp=18, hy=4, hr=4)),
        # the left one is drawn in under him
        (1.46, dict(py=-.80, pz=-.42, pyaw=0, ppitch=64, proll=-2, sp=-36, sy=-2, sr=-2, hp=26, hy=0, hr=0)),
        # first heave: the chest leaves the stone ...
        (1.98, dict(py=-.77, pz=-.42, pyaw=-2, ppitch=54, proll=-3, sp=-44, sy=-4, sr=-4, hp=10, hy=0, hr=-3)),
        # ... and the left arm gives
        (2.28, dict(py=-.79, pz=-.42, pyaw=3, ppitch=62, proll=5, sp=-34, sy=8, sr=7, hp=42, hy=6, hr=8, **lie)),
        (2.46, dict(py=-.78, pz=-.42, pyaw=3, ppitch=62, proll=5, sp=-32, sy=7, sr=6, hp=44, hy=5, hr=7, **lie)),
        # toes dig in, and the second heave: hips back and up, onto his knees
        (2.74, tuck),
        (3.00, dict(py=-.50, pz=-.36, pyaw=0, ppitch=50, proll=0, sp=-14, sy=0, sr=0, hp=34, hy=0, hr=0, **fours)),
        # weight over the right knee, and the left foot is dragged through
        (3.24, dict(py=-.45, pz=-.34, pyaw=-7, ppitch=44, proll=-6, sp=-2, sy=4, sr=3, hp=30, hr=2, **_feet((-.44, .14, 26, 0, .12), (-.74, .06, 58, 40, .08)))),
        (3.50, dict(py=-.46, pz=-.24, pyaw=-8, ppitch=18, proll=-3, sp=0, sy=6, sr=2, hp=30, hr=2, **kneel)),
        # on one knee: the weight sinks, one long breath
        (3.80, dict(py=-.50, pz=-.22, pyaw=-8, ppitch=15, proll=-3, sp=6, sy=6, sr=2, hp=34, hr=0, **kneel)),
        (4.10, dict(py=-.47, pz=-.20, pyaw=-8, ppitch=15, proll=-3, sp=2, sy=6, sr=2, hp=12, hr=0, **kneel)),
        # the front leg takes him up; the back foot only follows
        (4.46, dict(py=-.24, pz=.02, pyaw=-5, ppitch=26, proll=-2, sp=16, sy=3, sr=1, hp=14, **_feet((.10, 0, 0, 0, .06), (-.58, .10, 42, 30, .06)))),
        (4.72, dict(py=-.06, pz=.06, pyaw=-1, ppitch=12, proll=2, sp=10, sy=0, sr=0, hp=8, **_feet((.10, 0, 0, 0, .06), (-.24, .12, 18, 6, .05)))),
        (4.94, dict(py=-.015, pz=.03, pyaw=1, ppitch=4, proll=1, sp=4, sy=-2, sr=0, hp=-2, **_feet((.10, 0, 0, 0, .06), (.0, 0, 0, 0, .04)))),
        # his own weight settles on him
        (5.16, dict(py=-.04, pz=.01, ppitch=4, sp=7, hp=4, **_feet((.05, .015, 0, 0, .03), (0, 0, 0, 0, .02)))),
    ] + [
        # shoulders, wrists and claws: they work against the ground, then hang
        (0.0, both(gw=0, gt=0, gy=0)),
        (0.62, right(fc=16, fs=2, cu=8)), (0.80, right(fc=-12, fs=14, cu=20, cf=18)),
        (0.92, right(fc=4, fs=12, cu=16, cf=16, gw=1, gt=14, gy=-6, ex=.7, ey=.5, ez=.1)), (1.10, right(fc=26)),
        (1.22, left(fc=-10, fs=12, cu=20, cf=4)),
        (1.36, left(fc=4, fs=10, cu=20, cf=6, gw=1, gt=14, gy=8, ex=.8, ey=.5, ez=-.1)), (1.56, left(fc=24)),
        (1.98, both(cu=2, cf=10)), (2.28, {**left(cu=26, cf=0), **right(cu=16, cf=10)}), (3.00, both(cu=8, cf=12, ex=.5, ey=.2, ez=-.1)),
        (3.10, left(gw=1, gt=14, fc=24)), (3.34, left(gw=0, fc=2, wf=0, wd=26, ex=.1, ey=.3, ez=.5)), (3.62, left(fc=14, wf=-4, wd=44, cu=12, cf=10, ex=0, ey=.3, ez=.65)),
        (4.10, {**left(fc=16, wf=-4, wd=44, cu=14, cf=10, ex=0, ey=.3, ez=.65), **right(gw=1, gt=14, fc=26, cu=14, cf=12, ex=.4, ey=.1, ez=-.1)}),
        (4.22, right(gw=1, fc=30)), (4.46, {**right(gw=0, fc=20, wf=10), **left(fc=10, wd=36)}),
        (4.94, both(hx=.12, hh=.10, hz=-.04, cu=12, cf=-10, wf=-14, wd=6, fc=-16, fs=12, ex=0, ey=0, ez=0)),
        (5.16, both(hx=.03, hh=.02, hz=.03, cu=-2, cf=4, wf=5, wd=0, fc=6, fs=0)),
    ]
    merged = {}
    for at, pose in keys:
        merged.setdefault(at, {}).update(pose)
    ch, n = poses(d, sorted(merged.items(), key=lambda k: k[0]), lag=0.0)
    t = np.arange(n) / FPS
    strain = np.interp(t, [1.5, 1.8, 2.2, 2.3, 2.6, 2.9, 3.1, 4.05, 4.25, 4.5], [0, 1, 1, 0, .4, .8, 0, 0, .7, 0])
    shake = np.sin(2 * np.pi * 7.3 * t) + .6 * np.sin(2 * np.pi * 11.1 * t + 1)
    add(ch, sp=.55 * strain * shake, sr=.45 * strain * np.roll(shake, 3), hr=.8 * strain * np.roll(shake, 5))

    _, _, _, X = solve(ch, n)
    own = {s: X[0, rig.INDEX[f"hand_{s}"]] * [1 if s == "l" else -1, 1, 1] for s in "lr"}
    knee = X[:, rig.INDEX["calf_l"]] + [-.08, .18, .16]
    hands = {}
    for s, (on, off, at) in WAKE_PLANTS.items():
        at = np.array(at)
        ks = [(0, own[s]), (on - .42, own[s]), (on - .16, (own[s] + at) / 2 + [.02, .13, .06]), (on, at), (off, at)]
        ks += [(off + .20, at + [-.05, .24, -.06]), (d, at + [-.05, .30, -.1])]
        hands[s] = [track(n, ks), np.interp(t, [off + .02, off + .42], [1, 0])]
    rest = np.interp(t, [3.12, 3.62], [0, 1])
    rest = (rest * rest * (3 - 2 * rest))[:, None]
    hands["l"] = [hands["l"][0] * (1 - rest) + knee * rest, np.interp(t, [4.34, 4.80], [1, 0])]
    for s in "lr":
        a = hands[s][1]
        hands[s][1] = a * a * (3 - 2 * a)
    return ground(*hold(ch, n, hands))


FINISHER_DUR = 1.9
# Seconds into the clip (game: finisher.hpp). The Imp's half is made from this one: chr_imp/finished.py.
FINISHER_GRAB, FINISHER_BLOW, FINISHER_RIP, FINISHER_SLAM = 0.20, 0.72, 1.02, 1.26
FINISHER_GAP = 1.28  # from him to the Imp, metres


def finisher():
    """One stride in, the left claw shuts on the Imp's throat and hoists it off its feet; a beat; the right
    claw goes through its chest and stays there while the ink burns; then he tears it out, turns his whole
    weight over and breaks the body on the ground across his front."""
    from solver import solve
    d = FINISHER_DUR
    g, b, r, s = FINISHER_GRAB, FINISHER_BLOW, FINISHER_RIP, FINISHER_SLAM
    stand = _feet((.42, 0, 0, 0, .05), (-.34, .05, 26, 26, .08))
    keys = [
        (0.0, dict(py=-.08, ppitch=8, sp=6)),
        (0.10, dict(py=-.22, pz=.04, ppitch=16, sp=-2, hp=-6, pyaw=-6, sy=-16, **_feet((.42, .13, -12, 0, .0), (-.55, .10, 46, 30, .02)))),
        (g, dict(py=-.17, pz=.06, ppitch=8, sp=-10, hp=-8, pyaw=-8, sy=-20, sr=-3, **stand)),
        (g + .07, dict(py=-.20, pz=.06, ppitch=8, sp=-6, hp=-6, sy=-18, sr=-2, **stand)),
        # up it goes, the chest opening under it
        (.46, dict(py=.02, pz=.10, ppitch=-2, sp=-22, hp=-15, pyaw=-10, sy=-26, sr=-7, hy=10, **stand)),
        (.60, dict(py=.0, pz=.04, ppitch=-4, sp=-20, hp=-13, pyaw=-13, sy=-34, sr=-8, hy=18, hr=5, **stand)),
        (b, dict(py=-.08, pz=.12, ppitch=-2, sp=-18, hp=-13, pyaw=2, sy=8, sr=5, hy=-4, hr=-3, **stand)),
        (b + .05, dict(py=-.10, pz=.16, ppitch=-1, sp=-15, hp=-11, pyaw=3, sy=11, sr=5, hy=-5, hr=-4, **stand)),
        (b + .18, dict(py=-.05, pz=.12, ppitch=-3, sp=-21, hp=-15, pyaw=2, sy=7, sr=3, hy=-4, hr=-8, **stand)),
        (r - .05, dict(py=-.02, pz=.11, ppitch=-4, sp=-23, hp=-17, pyaw=2, sy=6, sr=3, hy=-4, hr=-9, **stand)),
        (r + .06, dict(py=.02, pz=.08, ppitch=-6, sp=-22, hp=-12, pyaw=-6, sy=-20, sr=-6, hy=6, hr=0, **stand)),
        (s, dict(py=-.36, pz=.16, ppitch=26, sp=30, hp=6, pyaw=10, sy=22, sr=8, hy=2, **stand)),
        (s + .10, dict(py=-.38, pz=.16, ppitch=27, sp=32, hp=2, pyaw=11, sy=23, sr=8, hy=2, **stand)),
        (s + .24, dict(py=-.26, pz=.06, ppitch=18, sp=20, hp=-6, pyaw=7, sy=13, sr=4, hy=0, **_feet((.22, 0, 0, 0, .04), (-.26, .06, 18, 14, .06)))),
        (s + .42, dict(py=-.05, pz=.0, ppitch=1, sp=-3, hp=-5, pyaw=1, sy=2, sr=0, **_feet((.05, .05, 4, 0, .02), (-.04, .03, 6, 4, .02)))),
        # claws: open for the throat, shut on it, open over the ground; the right one flat like a spade
        (0.0, left(cu=6, cf=10)),
        (g - .08, left(cu=14, cf=22, wf=-14, wd=24, fc=-22, fs=20, tc=-16, ex=.5, ey=-.7, ez=.6)),
        (g + .03, left(cu=12, cf=20, wf=-6, wd=20, fc=18, fs=8, tc=22, ex=.6, ey=-.8, ez=.8)),
        (.46, left(cu=24, cf=14, wf=-4, wd=14, fc=22, fs=8, tc=26, ex=.3, ey=-1.0, ez=.9)),
        (r, left(cu=24, cf=14, wf=-4, wd=14, fc=22, fs=8, tc=26, ex=.3, ey=-1.0, ez=.9)),
        (s, left(cu=2, cf=18, wf=0, wd=30, fc=22, fs=8, tc=26, ex=.1, ey=0, ez=0)),
        (s + .10, left(cu=2, cf=16, wf=0, wd=28, fc=14, fs=10, tc=16, ex=.1, ey=0, ez=0)),
        (s + .20, left(cu=6, cf=4, wf=-14, wd=10, fc=-18, fs=16, tc=-10, ex=0, ey=0, ez=0)),
        (g, right(cu=4, cf=-8, wf=8, wd=-6, fc=8, fs=0, tc=0, ex=0, ey=.1, ez=0)),
        (.46, right(cu=14, cf=-22, wf=-10, wd=10, fc=-14, fs=12, tc=-8, ex=.3, ey=.2, ez=-.2)),
        (.60, right(cu=18, cf=-26, wf=-8, wd=20, fc=-14, fs=6, tc=0, ex=.4, ey=.2, ez=-.2)),
        (b, right(cu=14, cf=28, wf=0, wd=-6, fc=-20, fs=2, tc=10, ex=.2, ey=-.7, ez=.3)),
        (b + .12, right(cu=14, cf=28, wf=0, wd=-6, fc=-16, fs=10, tc=6, ex=.2, ey=-.7, ez=.3)),
        (r - .02, right(cu=16, cf=26, wf=0, wd=-4, fc=14, fs=6, tc=10, ex=.2, ey=-.7, ez=.3)),
        (r + .10, right(cu=16, cf=-14, wf=-16, wd=10, fc=10, fs=14, tc=6, ex=.2, ey=-.2, ez=.1)),
        (s, right(cu=12, cf=-10, wf=-10, wd=6, fc=-6, fs=14, tc=0, ex=.2, ey=.1, ez=0)),
    ]
    merged = {}
    for at, pose in keys:
        merged.setdefault(round(at, 4), {}).update(pose)
    ch, n = poses(d, sorted(merged.items(), key=lambda k: k[0]), lag=0.0)
    t = np.arange(n) / FPS
    _, _, _, X = solve(ch, n)
    own = {k: X[0, rig.INDEX[f"hand_{k}"]] * [1 if k == "l" else -1, 1, 1] for k in "lr"}
    grip = track(n, [(0, own["l"]), (.10, (.52, .92, .98)), (g, (.12, 1.34, 1.06)), (g + .06, (.12, 1.31, 1.05)),
                     (.46, (.16, 1.88, 1.02)), (.60, (.17, 1.92, 1.02)), (b - .02, (.17, 1.92, 1.02)), (b + .05, (.18, 1.88, 1.12)),
                     (b + .18, (.18, 1.91, 1.08)), (r, (.18, 1.93, 1.07)), (r + .08, (.14, 2.02, .96)), (r + .15, (.32, 1.66, .98)),
                     (s, (.62, .44, .88)), (s + .14, (.63, .41, .88)), (s + .30, (.62, .72, .66)), (d, own["l"])])
    fist = track(n, [(0, own["r"]), (g, (.62, 1.00, .10)), (.46, (.70, 1.38, -.18)), (.60, (.72, 1.48, -.28)),
                     (b - .045, (.44, 1.50, .42)), (b, (.24, 1.62, 1.08)), (b + .05, (.20, 1.64, 1.18)), (b + .18, (.21, 1.68, 1.13)),
                     (r - .03, (.21, 1.70, 1.11)), (r + .07, (.52, 1.52, .36)), (r + .15, (.68, 1.36, .10)), (s, (.80, 1.06, -.12)),
                     (s + .14, (.78, 1.00, -.10)), (d, own["r"])])

    def fade(a, z):
        u = np.interp(t, [a, z], [1, 0])
        return u * u * (3 - 2 * u)

    into = np.interp(t, [0, .06], [0, 1])
    ch, n = hold(ch, n, {"l": (grip, into * fade(s + .24, d - .06)), "r": (fist, into * fade(s + .06, d - .10))})
    # the arm that carries the weight trembles; the one inside it turns
    load = np.interp(t, [.44, .54, b, b + .10, r - .05, r], [0, .6, .6, 1, 1, 0])
    shake = np.sin(2 * np.pi * 11 * t) + .5 * np.sin(2 * np.pi * 17 * t + 1)
    return add(ch, sr=.35 * load * shake, hh_l=.006 * load * np.roll(shake, 2), hh_r=.007 * load * np.roll(shake, 4)), n


CLIPS = {
    "idle": idle, "run_fwd": run_fwd, "run_back": run_back, "stop": stop,
    "turn_l": lambda: turn(1), "turn_r": lambda: turn(-1),
    "cast": lambda: cast("l"), "cast_r": lambda: cast("r"),
    "lava_wave": lava_wave, "dash_fwd": dash_fwd, "barrier": barrier, "reload": reload, "reload_run": reload_run, "ult": ult,
    "hit": hit, "hit_heavy": hit_heavy, "death": death, "wake": wake,
    "finisher": finisher, "walk": walk,
}
LOOPS = {"idle", "run_fwd", "run_back", "walk"}
