"""All her movements. She never leaves the wall: weight goes through six limbs whose claws keep their place.

A take is one uninterrupted performance; the clips are cut out of it, so that where one ends the next begins, and what
swings goes on swinging. Every attack is cut into windup / strike / recover. Written for her left side; _r is the mirror.
  python clips.py     lists them
"""
import functools
from pathlib import Path

import numpy as np
from scipy.interpolate import CubicHermiteSpline, PchipInterpolator

import hang
import solver
from solver import BASE, LEGS

HERE = Path(__file__).resolve().parent
FPS = 60
LAG = {**dict.fromkeys(("tx", "ty", "tz", "tp", "tw", "tr", "hz", "hp", "hw"), .03), **dict.fromkeys(("np", "nw", "nr", "nz"), .08), **dict.fromkeys(("fp", "fw", "fr"), .14),
       **dict.fromkeys(("cp", "cr"), .11), **dict.fromkeys(("mo_l", "mp_l"), .10), **dict.fromkeys(("mo_r", "mp_r"), .15), "jaw": .06, "gx": -.10, "gy": -.10,
       **{f"{k}_{s}": -.10 for k in ("ex", "ey", "ez") for s in "lr"}}                       # elbows and eyes go first
ARM = ("x", "y", "z", "bx", "by", "bz", "ex", "ey", "ez", "hold", "roll")
FLIPS = ("ax", "aw", "ar", "hw", "tx", "tw", "tr", "cr", "nw", "nr", "fw", "fr", "gx")


def P(base=None, **c):
    assert all(k in BASE for k in c), [k for k in c if k not in BASE]
    return {**(base or BASE), **c}


def arm(s, x, y, z, b, hold=1.0, e=(0, 1, 0), **more):
    """Tip here, blade pointing along b, elbow toward e."""
    return dict(zip((f"{k}_{s}" for k in ARM[:9]), (x, y, z, *(np.asarray(b, float) / np.linalg.norm(b)), *e))) | {f"hold_{s}": hold} | {f"{k}_{s}": v for k, v in more.items()}


def both(x, y, z, b, hold=1.0, e=(0, 1, 0), **more):
    return arm("l", x, y, z, b, hold, e, **more) | arm("r", x, y, z, b, hold, e, **more)


def perform(keys, loose=1.0):
    """keys: [(second, pose, marks)] -> channels. marks: names of channels (or sides l, r) that strike at that key: they
    arrive at full speed and stop dead."""
    T = keys[-1][0]
    n = int(round(T * FPS)) + 1
    f = np.arange(n) / FPS
    keys = [(round(k[0] * FPS) / FPS, *k[1:]) for k in keys]                                   # blows land on a frame
    t0 = np.array([k[0] for k in keys], float)
    out = {}
    more = {f"b{k}_{s}": q for s in "lr" for q in [_round(keys, s)] for k in "xyz"}
    all_, first = keys, t0
    for c in BASE:
        keys = more.get(c, all_)
        t0 = np.array([k[0] for k in keys], float) if c in more else first
        v = np.array([k[1][c] for k in keys], float)
        if np.ptp(v) < 1e-9:
            out[c] = np.full(n, v[0])
            continue
        hit = [len(k) > 2 and any(c in ARM_OF.get(m, (m,)) for m in k[2]) for k in keys]
        t = t0.copy()
        lag = LAG.get(c, 0) * loose
        if lag:                                                                    # later than the body, but home in time
            room = np.r_[np.diff(t0), 0] * .45 if lag > 0 else np.r_[0, np.diff(t0)] * .45
            t[1:-1] += np.sign(lag) * np.minimum(abs(lag), room[1:-1])
        m = PchipInterpolator(t, v).derivative()(t) if len(t) > 2 else np.zeros(2)
        m[0] = m[-1] = 0
        w = np.empty(n)
        cut = [0] + [i for i in range(1, len(t) - 1) if hit[i]] + [len(t) - 1]
        for a, b in zip(cut[:-1], cut[1:]):
            s = m[a:b + 1].copy()
            if hit[a]:
                s[0] = 0
            if hit[b]:
                s[-1] = 2.5 * (v[b] - v[b - 1]) / (t[b] - t[b - 1])
            q = (f >= t[a]) & (f <= t[b] + 1e-9)
            w[q] = CubicHermiteSpline(t[a:b + 1], v[a:b + 1], s)(f[q])
        out[c] = w
    return out


def _round(keys, s):
    """A blade that is to point the other way gets there round the front, never through itself."""
    out, names = [], [f"b{k}_{s}" for k in "xyz"]
    for k in keys:
        if out:
            a, b = (np.array([q[1][m] for m in names]) for q in (out[-1], k))
            if a @ b < .1:
                m = (a + b) / 2
                m = m + (1 - np.linalg.norm(m)) ** 2 * np.array([.55, .1, 1.1])
                out.append(((out[-1][0] + k[0]) / 2, dict(zip(names, m / np.linalg.norm(m)))))
        out.append(k)
    return out


ARM_OF = {s: tuple(f"{k}_{s}" for k in ARM) for s in "lr"}


def cycle(T, keys, loose=1.0):
    """A loop: keys [(second, pose)] within T, the first at 0 comes round again."""
    ks = [(a - T, p) for a, p in keys] + list(keys) + [(a + T, p) for a, p in keys] + [(2 * T, keys[0][1])]
    n = int(round(T * FPS))
    f = np.arange(n + 1) / FPS
    out = {}
    for c in BASE:
        v = np.array([k[1][c] for k in ks], float)
        out[c] = PchipInterpolator(np.array([k[0] for k in ks]) + LAG.get(c, 0) * loose, v)(f)
    return out


def join(*takes):
    """One after the other: the last frame of each is the first of the next."""
    return {c: np.concatenate([t[c] if i == 0 else t[c][1:] for i, t in enumerate(takes)]) for c in BASE}


def size(c):
    return len(next(iter(c.values())))


def secs(c):
    return np.arange(size(c)) / FPS


def wave(c, name, amount, freq, phase=0.0, env=None):
    c[name] = c[name] + amount * np.sin(2 * np.pi * (freq * secs(c) + phase)) * (1 if env is None else env)


def bump(c, a, b, soft=.25):
    """1 between two seconds, 0 outside."""
    t = secs(c)
    s = lambda x: np.clip(x, 0, 1) ** 2 * (3 - 2 * np.clip(x, 0, 1))  # noqa: E731
    return s((t - a) / soft + 1) * s((b - t) / soft + 1)


def tremble(c, a, b, amount=1.0, seed=1, T=None):
    """Muscles at their limit, or rage. T: the length of the loop it must fit in."""
    tune = lambda q: round(q * T) / T if T else q  # noqa: E731
    env = bump(c, a, b) * amount
    r = np.random.default_rng(seed)
    for k, v in (("tp", .35), ("tr", .35), ("np", .7), ("fr", .8), ("fw", .7), ("jaw", 1.2), ("mo_l", 2.0), ("mo_r", 2.0)):
        for q in (6.1, 8.7, 10.3):
            wave(c, k, v * .5, tune(q + r.uniform(-.5, .5)), r.uniform(), env)
    for s in "lr":
        for k, v in (("x", .05), ("y", .07), ("z", .05)):
            wave(c, f"{k}_{s}", v, tune(7.3 + r.uniform(-1, 1)), r.uniform(), env * (1 - np.clip(c[f"hold_{s}"], 0, 1)))


def jolt(c, at, amount=1.0, side=0.0, gone=.66):
    """What a blow into the floor sends back through her."""
    t = secs(c) - at
    e = np.where(t > 0, np.exp(-t * 4.2) * np.minimum(t / .03, 1), 0) * np.clip((gone - t) / .3, 0, 1) * amount
    s = np.sin(2 * np.pi * 3.1 * np.maximum(t, 0))
    c["ty"] = c["ty"] + .16 * e * s
    c["tp"] = c["tp"] - 1.6 * e * s
    c["np"] = c["np"] + 3.0 * e * np.sin(2 * np.pi * 3.1 * np.maximum(t - .05, 0))
    c["jaw"] = c["jaw"] + 5.0 * e * np.abs(s)
    c["cp"] = c["cp"] + 2.5 * e * s
    c["tr"] = c["tr"] + side * 1.2 * e * s


def beats(c, rate=1.0, whole=True):
    """The beat of the sacs: rate per second, a number or an array; ends on a whole beat."""
    r = np.broadcast_to(np.asarray(rate, float), (size(c),))
    p = np.r_[0, np.cumsum((r[1:] + r[:-1]) / 2 / FPS)]
    c["pulse"] = p * (max(1, round(p[-1])) / p[-1]) if whole and p[-1] > 0 else p


def steady(c, name, a, b):
    """A channel times something already in it."""
    c[name] = c[name] * a + b


def mirror(c):
    out = {}
    swap = {"l": "r", "r": "l", "fl": "fr", "fr": "fl", "rl": "rr", "rr": "rl"}
    for k, v in c.items():
        a, _, s = k.partition("_")
        out[f"{a}_{swap[s]}" if s else a] = -v if k in FLIPS else v
    return out


# ==== performances =====================================================================================================
TAKES, CLIPS, LOOPS, EVENTS = {}, {}, set(), {}


def take(cuts, loops=(), twin=False, events=None):
    """cuts: {clip: (from, to) in seconds}; loops: the ones that go round; twin: also as a mirror, _l -> _r."""
    def deco(fn):
        fn = functools.lru_cache(None)(fn)
        for side in ("", "r") if twin else ("",):
            name = fn.__name__ + side
            TAKES[name] = (lambda f=fn: mirror(f())) if side else fn
            for k, ab in cuts.items():
                k = k.replace("_l", "_r") if side else k
                CLIPS[k] = (name, *ab)
                if k in loops:
                    LOOPS.add(k)
            for k, e in (events or {}).items():
                EVENTS[k.replace("_l", "_r") if side else k] = [dict(q, **({"side": {"l": "r", "r": "l"}[q["side"]]} if side and "side" in q else {})) for q in e]
        return fn
    return deco


IDLE_T = 8.0


@take({"idle": (0, IDLE_T)}, loops=("idle",), events={"idle": []})
def idle():
    """She breathes, listens, looks about; the scythes never quite hang still."""
    o = P()
    c = cycle(IDLE_T, [
        (0.0, o), (1.0, P(o, nw=3, fw=1, gx=8, tw=1.0, fr=1)), (1.9, P(o, nw=9, fw=7, fr=5, np=-3, gx=22, gy=4, tw=2.6, tx=.10, mo_l=7, mo_r=5, jaw=3)), (3.1, P(o, nw=10, fw=8, fr=7, np=-4, gx=20, gy=2, tw=2.8, tx=.12, mo_l=2, mo_r=1, jaw=1)),
        (4.0, P(o, nw=1, fw=-2, fr=1, np=4, gx=-6, gy=-8, tw=.4)), (4.9, P(o, nw=-8, fw=-8, fr=-5, np=6, fp=4, gx=-20, gy=-12, tw=-2.6, tx=-.12, jaw=7, mo_l=9, mo_r=13)),
        (5.9, P(o, nw=-9, fw=-7, fr=-7, np=5, fp=3, gx=-18, gy=-8, tw=-2.8, tx=-.12, jaw=2, mo_l=1, mo_r=2)), (7.0, P(o, nw=-3, fw=-1, fr=-2, np=1, gx=0, gy=0, tw=-1.0))])
    a = 2 * np.pi * secs(c) / 4.0
    air = (1 - np.cos(a)) / 2                                                       # two breaths
    c["breath"] = c["breath"] + air
    for k, v, late in (("ty", .20, .25), ("tz", .09, .1), ("tp", -1.5, .35), ("ap", -.7, .1), ("ay", .06, .1), ("np", -2.2, .7), ("fp", 1.6, 1.0), ("cp", -1.5, .5), ("jaw", 2.2, 1.0)):
        c[k] = c[k] + v * ((1 - np.cos(a - late)) - (1 - np.cos(late))) / 2
    for s, p in (("l", .0), ("r", .23)):                                            # each scythe has its own slow drift
        u = 2 * np.pi * (secs(c) / IDLE_T)
        c[f"y_{s}"] = c[f"y_{s}"] + .42 * (np.sin(2 * u - .9 - p * 5) + np.sin(.9 + p * 5)) + .22 * np.sin(u + p * 9) - .22 * np.sin(p * 9)
        c[f"z_{s}"] = c[f"z_{s}"] + .38 * (np.sin(u + 1.0 + p * 6) - np.sin(1.0 + p * 6))
        c[f"x_{s}"] = c[f"x_{s}"] + .26 * (np.sin(u + 2.6 + p * 4) - np.sin(2.6 + p * 4))
        c[f"bz_{s}"] = c[f"bz_{s}"] + .10 * (np.sin(2 * u - 1.6 - p * 5) + np.sin(1.6 + p * 5))
        c[f"sm_{s}"] = 9 * (1 - np.cos(3 * u + p * 6)) / 2 - 9 * (1 - np.cos(p * 6)) / 2
    t = secs(c)
    for at in (2.35, 5.35, 5.62):                                                   # blinks: the last one twice
        c["blink"] = np.maximum(c["blink"], np.exp(-(np.abs(t - at) / .085) ** 2.4))
    for k, at in (("fl", 3.35), ("rr", 6.4)):                                       # a claw picks at the floor
        for q in (0, .30, .55):
            c[f"lt_{k}"] = c[f"lt_{k}"] - 15 * np.exp(-((t - at - q) / .10) ** 2)
    beats(c, 1.0)
    return c


ROAR = P(tp=-15, ty=1.0, tz=-.55, ap=-2.5, np=-22, fp=-8, jaw=36, mo_l=34, mo_r=34, mp_l=-6, mp_r=-6, cp=-6, wide=1, gy=6, nz=.2,
         **both(11.6, 12.6, 10.6, (.50, .62, .50), 0, (.6, .5, -.3)))


@take({"roar": (0, 3.6)}, events={"roar": [{"t": .95, "what": "roar"}, {"t": 2.3, "what": "roar_end"}]})
def roar():
    o = P()
    low = P(tp=8, ty=-.8, tz=.25, ap=1.5, np=14, fp=8, jaw=4, mo_l=-5, mo_r=-5, blink=.55, breath=1.5, **both(7.6, 4.4, 12.6, (-.12, -.9, .25), 0, (.4, 1, 0)))
    c = perform([(0, o), (.55, low), (.92, ROAR), (1.25, P(ROAR, fr=7, nw=7, tp=-12, ty=.8, jaw=40)), (1.65, P(ROAR, fr=-8, nw=-8, tp=-13, ty=.9, breath=-.6)), (2.05, P(ROAR, fr=5, nw=5, tp=-10, ty=.6, breath=-1.0, jaw=34)),
                 (2.45, P(tp=2, ty=-.35, np=5, fp=3, jaw=14, mo_l=10, mo_r=10, breath=-.9, **both(10.6, 7.8, 11.6, (.32, -.55, .35), 0, (.2, 1, 0)))), (3.0, P(tp=1.5, ty=-.12, np=2, jaw=4, breath=.5)), (3.6, o)])
    tremble(c, .95, 2.15, 1.7)
    c["beat"] = 1 + 1.3 * bump(c, .5, 2.6, .5)
    beats(c, 1 + 1.4 * bump(c, .5, 2.6, .5))
    return c


@take({"slam_l_windup": (0, 1.10), "slam_l_strike": (1.10, 1.32), "slam_l_recover": (1.32, 3.20)}, twin=True, events={"slam_l_strike": [{"t": .22, "what": "hit", "side": "l"}]})
def slam():
    """A scythe goes up behind her and comes down in front."""
    o = P()
    up = P(tp=-10, ty=.6, tz=-.45, tw=11, tr=-3, ap=-1.5, np=-9, nw=-9, fp=5, fw=-6, jaw=14, mo_l=16, mo_r=12, cp=-3, gy=-10, wide=.5, breath=.9, **arm("l", 7.0, 17.0, 6.4, (.25, .75, -.62), 0, (.9, .3, .3)), **arm("r", 9.2, 5.9, 11.2, (.25, -.95, .1), 0))
    top = P(up, tp=-12.5, ty=.75, tz=-.6, tw=14, breath=1.2, **arm("l", 7.2, 17.3, 5.4, (.22, .60, -.77), 0, (.9, .3, .3)))
    go = P(tp=2, ty=.1, tz=.5, tw=1, np=2, nw=-4, jaw=22, mo_l=20, mo_r=20, gy=-14, wide=.8, **arm("l", 4.9, 15.2, 13.4, (-.12, .55, .83), .55, (.8, .6, 0)))
    down = P(tp=10, ty=-.75, tz=1.0, tw=-10, tr=3, ap=1.5, np=9, nw=5, fp=-8, jaw=26, mo_l=24, mo_r=24, breath=-.6, gy=-14, wide=.8, **arm("l", 2.4, -.55, 15.2, (-.06, -.86, .50), 1, (.35, 1, 0)), **arm("r", 9.8, 6.4, 11.6, (.35, -.9, .2), 0))
    deep = P(down, tp=13, ty=-1.05, tz=1.15, tw=-12, np=13, jaw=10, breath=-1.0)
    pull = P(tp=4, ty=-.15, tz=.1, tw=3, np=3, nw=-3, jaw=8, mo_l=6, mo_r=6, breath=.4, **arm("l", 3.0, .55, 14.2, (.02, -.93, .30), .8, (.5, 1, 0)))
    lift = P(tp=-3, ty=.2, tw=5, np=-2, nw=-4, jaw=6, mo_l=6, mo_r=5, breath=.6, gy=-4, **arm("l", 11.4, 10.8, 12.0, (.58, .05, .70), 0, (.5, 1, .1)))
    c = perform([(0, o), (.31, lift), (.62, up), (1.0, top), (1.10, P(top, tp=-12.2, tw=13.5)), (1.235, go), (1.32, down, "l"), (1.45, deep), (1.86, P(deep, tp=11, ty=-.85, breath=-.6)), (2.22, pull), (2.62, P(tp=-1, ty=.12, np=-1, breath=.3, **arm("l", 7.6, 6.2, 12.9, (.12, -.96, .2), 0, (.15, 1, 0)))), (3.2, o)])
    tremble(c, .72, 1.05, .7)
    jolt(c, 1.32, 1.0, -1)
    beats(c, 1.3)
    return c


@take({"sweep_l_windup": (0, 1.05), "sweep_l_strike": (1.05, 1.47), "sweep_l_recover": (1.47, 3.1)}, twin=True,
      events={"sweep_l_strike": [{"t": .10, "what": "hit_from", "side": "l"}, {"t": .36, "what": "hit_to", "side": "l"}]})
def sweep():
    """Low over the floor, from outside across the front of her."""
    o = P()
    back = P(tp=5, ty=-.55, tz=-.2, tw=17, tr=-5, hw=3, np=4, nw=-13, fw=-6, fr=-5, jaw=9, mo_l=12, mo_r=8, gx=8, breath=1, **arm("l", 14.2, 2.0, 6.6, (.80, -.52, -.05), .8, (.4, 1, -.5)), **arm("r", 8.6, 5.4, 11.8, (.1, -.98, .1), 0))
    hold = P(back, tw=20, ty=-.7, breath=1.2, **arm("l", 14.4, 1.9, 5.4, (.80, -.50, -.22), .85, (.4, 1, -.5)))
    a = P(tp=8, ty=-.9, tz=.3, tw=9, np=6, nw=-7, jaw=24, mo_l=22, mo_r=22, gx=12, wide=.8, **arm("l", 13.6, .85, 10.6, (.62, -.60, .50), 1, (.4, 1, 0)))
    m = P(tp=10, ty=-1.0, tz=.7, tw=-6, np=8, nw=4, jaw=28, mo_l=22, mo_r=22, wide=.8, **arm("l", 5.4, .55, 16.7, (.0, -.70, .71), 1, (.5, 1, 0)))
    e = P(tp=9, ty=-.85, tz=.5, tw=-19, tr=5, np=8, nw=13, fr=5, jaw=20, mo_l=14, mo_r=14, gx=-10, breath=-.7, wide=.4, **arm("l", -5.6, .9, 14.4, (-.86, -.36, .36), 1, (.5, 1, .2)), **arm("r", 11.2, 7.6, 9.6, (.5, -.8, .1), 0))
    f = P(e, tw=-23, tr=6, **arm("l", -7.0, 2.3, 12.4, (-.93, -.32, .02), 1, (.5, 1, .3)))
    c = perform([(0, o), (.58, back), (.95, hold), (1.05, P(hold, tw=19.6)), (1.19, a), (1.31, m), (1.47, e), (1.66, f), (1.90, P(f, tw=-21, breath=-.4)), (2.28, P(tp=3, ty=-.2, tw=-6, nw=5, np=2, jaw=5, breath=.4, **arm("l", 2.8, 3.6, 14.6, (-.20, -.90, .35), .6, (.4, 1, .1)))), (2.65, P(tw=1.2, ty=.08, breath=.2, **arm("l", 8.0, 5.0, 12.9, (.1, -.97, .2), 0))), (3.1, o)])
    tremble(c, .7, 1.0, .5, 2)
    beats(c, 1.3)
    return c


@take({"pierce_l_windup": (0, 1.0), "pierce_l_strike": (1.0, 1.18), "pierce_l_recover": (1.18, 2.8)}, twin=True, events={"pierce_l_strike": [{"t": .18, "what": "hit", "side": "l"}]})
def pierce():
    """The far one: she throws herself forward and the scythe goes out like a spear."""
    o = P()
    back = P(tp=-5, ty=-.2, tz=-.8, tw=13, np=-3, nw=-12, fp=3, jaw=8, mo_l=-4, mo_r=-4, gy=-4, breath=1, **arm("l", 6.4, 8.8, 13.6, (-.10, -.32, .94), .3, (.9, .7, -.2)), **arm("r", 9.6, 5.6, 11.0, (.3, -.94, 0), 0))
    hold = P(back, tz=-1.0, tw=15, breath=1.2, **arm("l", 6.6, 9.3, 12.8, (-.12, -.36, .92), .3, (.9, .7, -.2)))
    out = P(tp=11, ty=-.8, tz=1.6, hz=.3, tw=-13, tr=2, ap=1.5, np=3, nw=9, fp=-6, jaw=30, mo_l=26, mo_r=26, breath=-.8, wide=.9, gy=-6, **arm("l", 1.4, -.35, 18.7, (-.10, -.42, .90), 1, (.5, 1, 0)), **arm("r", 10.6, 7.2, 9.8, (.45, -.85, 0), 0))
    deep = P(out, tp=13, tz=1.8, ty=-1.0, tw=-15, jaw=14)
    c = perform([(0, o), (.55, back), (.92, hold), (1.0, P(hold, tz=-.98)), (1.18, out, "l"), (1.30, deep), (1.62, P(deep, tp=11.5, ty=-.85, breath=-.4)), (1.98, P(tp=4, ty=-.2, tz=.3, tw=1, np=1, jaw=6, breath=.4, **arm("l", 3.8, 1.9, 15.4, (-.02, -.75, .62), .7, (.6, 1, 0)))), (2.36, P(tp=-.8, ty=.1, breath=.2, **arm("l", 7.8, 5.7, 12.9, (.12, -.96, .2), 0))), (2.8, o)])
    tremble(c, .6, .95, .5, 3)
    jolt(c, 1.18, .7, -1)
    beats(c, 1.3)
    return c


@take({"crush_windup": (0, 1.5), "crush_strike": (1.5, 1.72), "crush_recover": (1.72, 4.1)}, events={"crush_strike": [{"t": .22, "what": "hit", "side": "l"}, {"t": .22, "what": "hit", "side": "r"}]})
def crush():
    """Everything she has: up on her legs, both scythes over her head, and down."""
    o = P()
    dip = P(tp=7, ty=-.9, tz=.2, np=10, fp=5, jaw=5, breath=.8, **both(8.2, 4.0, 12.2, (0, -.98, .1), 0))
    up = P(tp=-16, ty=1.1, tz=-.9, ap=-3, np=-20, fp=-2, jaw=32, mo_l=30, mo_r=30, cp=-6, wide=1, breath=1.2, **both(6.0, 18.0, 7.6, (.10, .93, -.25), 0, (1, .3, .2)))
    round_ = P(tp=-4, ty=.1, tz=-.3, np=-4, fp=2, jaw=16, breath=1, **both(13, 12, 10, (.95, .2, .25), 0, (1, .3, .1)))    # the blades turn over well clear of her
    top = P(up, tp=-18.5, ty=1.25, tz=-1.05, np=-23, breath=1.4, **both(6.2, 18.0, 6.2, (.08, .82, -.55), 0, (1, .3, .2)))
    go = P(tp=0, ty=.4, tz=.5, np=-4, jaw=36, mo_l=32, mo_r=32, wide=1, **both(4.8, 15.2, 13.8, (-.05, .5, .86), .55, (.9, .6, 0)))
    down = P(tp=15, ty=-1.35, tz=1.3, ap=2.5, np=10, fp=-14, jaw=34, mo_l=30, mo_r=30, breath=-1, wide=1, **both(2.0, -.6, 15.0, (-.05, -.86, .50), 1, (.6, 1, 0)))
    deep = P(down, tp=18.5, ty=-1.75, tz=1.45, np=17, fp=-8, jaw=16, breath=-1.3, wide=.2)
    c = perform([(0, o), (.45, dip), (.76, round_), (1.0, up), (1.38, top), (1.5, P(top, tp=-18.2)), (1.64, go), (1.72, down, "lr"), (1.88, deep), (2.55, P(deep, tp=16.5, ty=-1.5, breath=.2, jaw=10, blink=.35)), (3.0, P(tp=6, ty=-.4, np=5, jaw=8, breath=.6, **both(3.4, .7, 14.2, (.04, -.92, .32), .75, (.6, 1, 0)))),
                 (3.5, P(tp=-1.2, ty=.15, np=-2, breath=.3, **both(7.7, 6.0, 12.9, (.12, -.96, .2), 0, (.1, 1, 0)))), (4.1, o)])
    tremble(c, 1.0, 1.42, 1.2, 4)
    jolt(c, 1.72, 1.9)
    c["beat"] = 1 + .8 * bump(c, .5, 2.8, .5)
    beats(c, 1.5)
    return c


@take({"stomp_l_windup": (0, .80), "stomp_l_strike": (.80, .98), "stomp_l_recover": (.98, 2.2)}, twin=True, events={"stomp_l_strike": [{"t": .18, "what": "hit", "side": "l", "limb": "leg"}]})
def stomp():
    """For whoever has come under her: a front claw lifts and comes down."""
    o = P()
    lift = P(tp=-5, ty=.25, tx=-.45, tr=7, tw=-4, np=12, nw=8, fp=12, fw=6, jaw=10, mo_l=12, mo_r=12, gx=10, gy=-24, breath=.8, lx_fl=.4, ly_fl=3.7, lz_fl=.7, lp_fl=24, lc_fl=20, lt_fl=34)
    high = P(lift, tr=8.5, ly_fl=4.1, lt_fl=-14, lp_fl=14, breath=1)
    down = P(tp=4, ty=-.55, tx=.25, tr=-4, tw=3, np=16, nw=7, fp=10, jaw=22, mo_l=20, mo_r=20, gx=8, gy=-24, breath=-.5, wide=.6, lx_fl=-.3, ly_fl=0, lz_fl=1.1, lp_fl=0, lc_fl=0, lt_fl=0)
    c = perform([(0, o), (.48, lift), (.72, high), (.80, P(high, ly_fl=4.05)), (.98, down, ("lx_fl", "ly_fl", "lz_fl", "lp_fl", "lc_fl", "lt_fl")), (1.10, P(down, ty=-.8, tp=5.5)), (1.42, P(down, ty=-.5, lt_fl=-4, breath=0, jaw=8)), (1.66, P(tr=2, tx=-.1, np=6, gy=-8, lx_fl=-.15, ly_fl=.75, lz_fl=.6, lp_fl=8, lc_fl=4, lt_fl=6, breath=.3)), (1.86, P(ty=-.05, np=2)), (2.2, o)])
    jolt(c, .98, .8, 1)
    beats(c, 1.4)
    return c


@take({"snap_windup": (0, .85), "snap_strike": (.85, 1.05), "snap_recover": (1.05, 2.5)}, events={"snap_strike": [{"t": .20, "what": "hit", "limb": "jaws"}]})
def snap():
    """The jaws themselves, for whoever stands right before her."""
    o = P()
    back = P(tp=-9, ty=.5, tz=-.8, np=-16, fp=8, nz=-.25, jaw=22, mo_l=26, mo_r=26, wide=.8, gy=-22, breath=1.2, cp=-4, **both(10.4, 6.6, 9.8, (.35, -.92, 0), 0))
    open_ = P(back, tp=-10.5, jaw=42, mo_l=44, mo_r=44, tz=-.95)
    bite = P(tp=24, ty=-2.05, tz=1.7, hz=.25, hp=2, ap=2.5, np=22, fp=2, nz=.9, jaw=12, mo_l=-9, mo_r=-9, gy=-20, breath=-.8, wide=.5, **both(11.6, 3.4, 10.4, (.45, -.88, .05), .5))
    c = perform([(0, o), (.48, back), (.76, open_), (.85, P(open_, tp=-10.3)), (.98, P(bite, tp=17, ty=-1.4, jaw=44, mo_l=46, mo_r=46, np=16)), (1.05, bite, ("jaw", "mo_l", "mo_r")), (1.16, P(bite, tp=25.5, ty=-2.2, jaw=2)), (1.36, P(bite, tp=23, fr=13, fw=7, jaw=3)), (1.56, P(bite, tp=20, ty=-1.7, fr=-13, fw=-8, jaw=4)), (1.92, P(tp=5, ty=-.2, np=2, jaw=10, mo_l=8, mo_r=8, breath=.4)), (2.5, o)], .6)
    jolt(c, 1.05, .5)
    beats(c, 1.5)
    return c


STORM = P(tp=-13, ty=.9, tz=-.45, ap=-2, np=-20, fp=-10, jaw=26, mo_l=24, mo_r=24, cp=-5, wide=1, gy=16, breath=.6, **both(12.6, 14.4, 9.6, (.55, .80, .15), 0, (.7, .5, -.2)))
STORM_T = 3.2


@take({"storm_start": (0, 1.6), "storm_loop": (1.6 + STORM_T, 1.6 + 2 * STORM_T), "storm_end": (1.6 + 3 * STORM_T, 1.6 + 3 * STORM_T + 1.7)}, loops=("storm_loop",), events={"storm_start": [{"t": 1.0, "what": "storm"}]})
def storm():
    """She calls the wind: arms up and out, stirring the air over her head."""
    o = P()
    dip = P(tp=6, ty=-.7, np=12, fp=8, blink=.8, breath=1.3, **both(6.4, 4.6, 13.4, (-.28, -.92, .2), 0, (.6, 1, 0)))
    T = STORM_T
    ring = []
    for k in range(8):
        a = 2 * np.pi * k / 8
        ring.append((T * k / 8, P(STORM, tw=5 * np.sin(a), tr=3.5 * np.cos(a) - 3.5 * 0, tx=.22 * np.sin(a), nw=9 * np.sin(a - .7), nr=6 * np.cos(a - .5), fr=5 * np.cos(a - 1.1), jaw=27 + 6 * np.sin(2 * a), breath=.6 + .5 * np.sin(2 * a),
                                  **arm("l", 12.4 + 1.5 * np.sin(a), 14.2 + 1.2 * np.cos(a), 9.8 + 2.0 * np.cos(a), (.55 + .2 * np.sin(a), .80, .15 + .35 * np.cos(a)), 0, (.7, .5, -.2)),
                                  **arm("r", 12.4 + 1.5 * np.sin(a + 2.6), 14.2 + 1.2 * np.cos(a + 2.6), 9.8 + 2.0 * np.cos(a + 2.6), (.55 + .2 * np.sin(a + 2.6), .80, .15 + .35 * np.cos(a + 2.6)), 0, (.7, .5, -.2)))))
    loop = cycle(T, ring, 0)
    first = {k: float(v[0]) for k, v in loop.items()}
    a = perform([(0, o), (.6, dip), (1.15, P(first, tp=-15, ty=1.05, np=-23, jaw=38)), (1.6, first)])
    z = perform([(0, first), (.45, P(tp=6, ty=-.6, np=9, jaw=16, breath=-.9, **both(10.8, 6.4, 12.0, (.3, -.8, .4), 0, (.3, 1, 0)))), (1.05, P(tp=1, ty=-.1, np=1, jaw=3, breath=.4)), (1.7, o)])
    c = join(a, loop, loop, loop, z)
    tremble(c, 1.0, 1.6 + 3 * T, .55, 5, T)
    c["beat"] = 1 + .8 * bump(c, 1.2, 1.6 + 3 * T, .6)
    beats(c, 1.25, False)
    return c


DRAIN = P(tp=9, ty=-.75, tz=.7, np=-7, fp=-4, nz=.6, jaw=38, mo_l=40, mo_r=40, cp=-3, wide=.35, gy=-14, **both(7.6, -.35, 14.6, (.10, -.88, .42), 1, (.7, 1, 0)))
DRAIN_T = 2.4


@take({"drain_start": (0, 1.5), "drain_loop": (1.5 + DRAIN_T, 1.5 + 2 * DRAIN_T), "drain_end": (1.5 + 3 * DRAIN_T, 1.5 + 3 * DRAIN_T + 1.8)}, loops=("drain_loop",), events={"drain_start": [{"t": .8, "what": "drain"}], "drain_loop": [{"t": .55, "what": "gulp"}, {"t": 1.75, "what": "gulp"}]})
def drain():
    """She plants both scythes, leans over those who crawl to her, and drinks. Each gulp runs back through her."""
    o, T = P(), DRAIN_T
    pull = P(DRAIN, tp=6.5, ty=-.45, tz=.35, np=-12, jaw=43, breath=.9, mo_l=46, mo_r=46)
    gulp = P(DRAIN, tp=11, ty=-1.0, tz=.85, np=-2, fp=-1, jaw=24, breath=.2, mo_l=22, mo_r=26)
    loop = cycle(T, [(0, DRAIN), (.32, P(pull, nw=4, fr=4)), (.62, P(gulp, nw=3, fr=2)), (.88, P(gulp, jaw=27)), (T / 2, P(DRAIN, breath=.4)), (T / 2 + .32, P(pull, nw=-4, fr=-4, breath=1.1)), (T / 2 + .62, P(gulp, nw=-3, fr=-2, breath=.5)), (T / 2 + .88, P(gulp, jaw=27, breath=.2))])
    first = {k: float(v[0]) for k, v in loop.items()}
    high = P(tp=-5, ty=.4, np=-12, jaw=18, mo_l=18, mo_r=18, wide=.8, breath=.8, **both(9.4, 7.4, 13.6, (.15, -.92, .35), .4, (.6, 1, 0)))
    a = perform([(0, o), (.55, high), (.82, P(DRAIN, tp=11, ty=-1.0), "lr"), (1.5, first)])
    z = perform([(0, first), (.5, P(DRAIN, tp=4, ty=-.2, tz=.2, jaw=10, mo_l=4, mo_r=4, np=2, breath=1.3, blink=.9, **both(7.9, .5, 14.2, (.10, -.93, .3), .9, (.6, 1, 0)))), (1.1, P(tp=-2, ty=.2, np=-3, breath=.9, blink=.0, **both(8.8, 5.8, 12.8, (.14, -.96, .2), 0, (.1, 1, 0)))), (1.8, o)])
    c = join(a, loop, loop, loop, z)
    jolt(c, .82, .7)
    c["beat"] = 1 + 1.8 * bump(c, 1.0, 1.7 + 3 * T, .5)
    beats(c, np.where(secs(c) < 1.5, 1.0, 1 / .6), False)
    return c


@take({"flinch_l": (0, .95)}, twin=True)
def flinch():
    """An eye on her left is hit: she jerks away from it and screws all of them shut."""
    o = P()
    hit = P(tp=-5, ty=.25, tz=-.45, tx=-.5, tw=-9, tr=7, np=-9, nw=-13, nr=8, fr=9, fw=-8, jaw=26, mo_l=20, mo_r=26, blink=1, breath=-.6, late=.15, cp=-4, **arm("l", 8.4, 8.4, 12.6, (-.1, -.9, .35), 0, (.5, 1, 0)), **arm("r", 10.6, 6.6, 10.8, (.4, -.9, 0), 0))
    c = perform([(0, o), (.13, hit), (.30, P(hit, tp=-3, tw=-7, fr=4, jaw=18)), (.58, P(tp=1.5, ty=-.15, tw=2, np=3, nw=2, jaw=6, blink=.25, breath=.3)), (.95, o)], .5)
    beats(c, 2.0)
    return c


@take({"stagger_start": (0, 1.3), "stagger_loop": (1.3 + 3.0, 1.3 + 6.0), "stagger_end": (1.3 + 9.0, 1.3 + 10.4)}, loops=("stagger_loop",), events={"stagger_start": [{"t": .62, "what": "slump"}]})
def stagger():
    """Too much at once. She sags between her legs with her weight on the scythes, open to anything."""
    o = P()
    sag = P(tp=17, ty=-2.0, tz=1.0, ap=2.5, ay=-.15, hp=2, np=22, fp=10, fr=5, jaw=18, mo_l=10, mo_r=14, cp=3, blink=.45, gy=-16, breath=-.3, **arm("l", 7.8, -.35, 14.4, (.20, -.80, .56), 1, (.8, 1, 0)), **arm("r", 6.6, -.4, 15.0, (.06, -.78, .62), 1, (.8, 1, 0)))
    T = 3.0
    loop = cycle(T, [(0, sag), (.8, P(sag, tp=14.5, ty=-1.7, np=18, fr=2, breath=1.2, jaw=24, blink=.3)), (1.5, P(sag, tp=15.5, ty=-1.8, np=20, nw=-5, fr=-4, breath=.6, jaw=20)), (2.3, P(sag, tp=18, ty=-2.1, np=24, nw=-3, fr=0, breath=-.7, jaw=14, blink=.6))])
    first = {k: float(v[0]) for k, v in loop.items()}
    reel = P(tp=-10, ty=.6, tz=-.7, tr=6, np=-20, nr=-8, fr=-10, jaw=34, mo_l=26, mo_r=30, blink=.9, breath=-.5, **both(11.4, 9.6, 9.8, (.6, -.3, .2), 0, (.4, 1, -.2)))
    a = perform([(0, o), (.28, reel), (.62, P(sag, tp=19, ty=-2.2, np=17), "lr"), (.86, P(sag, tp=20, ty=-2.35, np=27)), (1.3, first)], .7)
    z = perform([(0, first), (.45, P(sag, tp=8, ty=-.8, np=8, fp=0, jaw=10, blink=0, breath=1.2)), (.8, P(tp=-3, ty=.35, np=-7, fr=6, jaw=20, mo_l=20, mo_r=20, wide=.7, breath=.6, **both(9.2, 6.4, 12.8, (.16, -.95, .2), 0, (.1, 1, 0)))), (1.4, o)])
    c = join(a, loop, loop, loop, z)
    jolt(c, .62, 1.3)
    beats(c, 2 / 3, False)
    return c


@take({"panic_start": (0, 1.2), "panic_loop": (1.2 + 2.4, 1.2 + 4.8), "panic_end": (1.2 + 7.2, 1.2 + 8.7)}, loops=("panic_loop",), events={"panic_start": [{"t": .5, "what": "scream"}]})
def panic():
    """Blind: she throws her limbs aside, claws at nothing, and leaves the front of her bare."""
    o, T = P(), 2.4
    wide_ = P(tp=-17, ty=1.0, tz=-.8, ap=-3, np=-24, fp=-6, jaw=40, mo_l=42, mo_r=42, cp=-6, blink=1, late=.4, breath=.6, **both(14.2, 9.8, 6.8, (.88, .20, -.2), 0, (.2, 1, -.6)))
    k = []
    for i, (w, r, j) in enumerate(((0, 0, 40), (13, 10, 30), (4, -4, 42), (-14, -11, 32), (-6, 5, 43), (11, 9, 34), (-3, -6, 42), (-12, -9, 33))):
        a = 2 * np.pi * i / 8
        k.append((T * i / 8 + (.05 if i % 2 else 0), P(wide_, tw=.45 * w, tr=.4 * r, tx=.03 * w, tp=-16 + 2 * np.sin(3 * a), nw=w, fr=r, nr=.6 * r, fw=.7 * w, jaw=j,
                 **arm("l", 14.0 + .8 * np.sin(3 * a), 9.8 + 2.6 * np.sin(2 * a), 6.8 + 1.8 * np.cos(2 * a), (.88, .20 + .4 * np.sin(2 * a - .8), -.2), 0, (.2, 1, -.6)),
                 **arm("r", 14.0 + .8 * np.sin(3 * a + 1), 10.2 + 2.6 * np.sin(2 * a + 2.2), 6.8 + 1.8 * np.cos(2 * a + 2.2), (.88, .20 + .4 * np.sin(2 * a + 1.4), -.2), 0, (.2, 1, -.6)),
                 ly_fl=max(0, .9 * np.sin(a)), lp_fl=max(0, 14 * np.sin(a)), ly_fr=max(0, -.9 * np.sin(a)), lp_fr=max(0, -14 * np.sin(a)))))
    loop = cycle(T, k, .5)
    first = {q: float(v[0]) for q, v in loop.items()}
    a = perform([(0, o), (.30, P(tp=8, ty=-.7, np=16, fr=-8, blink=1, jaw=8, breath=1.2, **both(5.4, 6.4, 13.2, (-.35, -.9, .1), 0, (.8, .8, 0)))), (.62, P(wide_, tp=-20, ty=1.2, jaw=44)), (1.2, first)])
    z = perform([(0, first), (.5, P(tp=7, ty=-.8, np=14, jaw=16, blink=1, breath=-.8, **both(10.6, 4.6, 12.0, (.3, -.93, .1), 0))), (1.0, P(tp=2, ty=-.2, np=4, jaw=6, blink=.6, breath=.5)), (1.5, P())])
    c = join(a, loop, loop, loop, z)
    tremble(c, .5, 1.2 + 3 * T, 1.0, 6, T)
    c["beat"] = 1 + 1.6 * bump(c, .5, 1.4 + 3 * T, .5)
    beats(c, 2.5, False)
    return c


SLEEP = P(tp=13, ty=-1.55, tz=.5, ap=2, ay=-.15, hp=2, np=22, fp=14, nr=3, jaw=3, mo_l=-6, mo_r=-6, cp=3, blink=1, breath=0, beat=.8, late=2.0, **arm("l", 1.3, -.02, 17.2, (-.62, -.41, .67), 1, (.3, 1, 0)), **arm("r", 1.0, -.02, 15.8, (-.66, -.42, .62), 1, (.3, 1, 0)))
SLEEP_T = 6.0


@take({"sleep": (SLEEP_T, 2 * SLEEP_T), "wake": (2 * SLEEP_T, 2 * SLEEP_T + 5.4)}, loops=("sleep",), events={"wake": [{"t": .7, "what": "eyes"}, {"t": 2.85, "what": "roar"}]})
def wake():
    """Before the fight: folded up, every eye shut. Then they open, one after the other."""
    s, T = SLEEP, SLEEP_T
    loop = cycle(T, [(0, s), (T * .42, P(s, tp=11.8, ty=-1.32, ap=1.2, np=19.5, breath=1.5, mo_l=-3, mo_r=-4)), (T * .55, P(s, tp=11.9, ty=-1.34, ap=1.3, np=19.8, breath=1.4, jaw=4))])
    first = {k: float(v[0]) for k, v in loop.items()}
    look = P(s, tp=11, ty=-1.35, np=14, fp=3, blink=0, gy=16, breath=.6)
    rise = P(tp=2, ty=-.5, np=2, nw=-9, fp=-2, jaw=6, gx=-14, gy=4, breath=.9, **arm("l", 2.4, -.02, 17.0, (-.25, -.72, .64), 1, (.5, 1, 0)), **arm("r", 9.2, 4.8, 12.6, (.1, -.97, .2), .2))
    a = perform([(0, first), (.35, P(first, breath=.4)), (.62, P(look, tp=12)), (1.05, look), (1.35, P(look, nw=9, fw=5, gx=20, blink=0)), (1.95, rise), (2.40, P(tp=6, ty=-.75, tz=.2, np=12, fp=8, nw=2, jaw=5, blink=.5, breath=1.5, **both(7.6, 4.8, 12.8, (-.1, -.95, .25), .0, (.4, 1, 0)))), (2.82, ROAR), (3.2, P(ROAR, fr=8, nw=8, tp=-13, jaw=41)),
                 (3.6, P(ROAR, fr=-9, nw=-9, tp=-14, breath=-.6)), (4.0, P(ROAR, fr=6, nw=5, tp=-10, ty=.6, breath=-1.1, jaw=33)), (4.45, P(tp=2.5, ty=-.4, np=6, fp=3, jaw=13, mo_l=10, mo_r=10, breath=-.8, **both(10.4, 7.4, 11.8, (.32, -.6, .35), 0, (.2, 1, 0)))), (5.0, P(tp=1, ty=-.05, np=1, jaw=3, breath=.4)), (5.4, P())])
    c = join(loop, loop, a)
    t0 = 2 * T
    tremble(c, t0 + 2.85, t0 + 4.1, 1.7, 7)
    r = np.where(secs(c) < t0, .5, .5 + 1.9 * bump(c, t0 + 2.2, t0 + 4.4, .8) + .5 * np.clip((secs(c) - t0) / 5.4, 0, 1))
    c["beat"] = c["beat"] + 1.2 * bump(c, t0 + 2.4, t0 + 4.4, .5)
    beats(c, r, False)
    return c


@take({"death": (0, 7.0)}, events={"death": [{"t": .45, "what": "shriek"}, {"t": 2.15, "what": "stab"}, {"t": 4.05, "what": "fall"}, {"t": 6.2, "what": "last_breath"}]})
def death():
    """A shriek, one scythe thrust into the floor to hold her up; it does not. She goes down where she has always been."""
    o = P()
    scream = P(tp=-19, ty=1.2, tz=-1.0, ap=-3, np=-26, fp=-8, jaw=43, mo_l=44, mo_r=44, cp=-7, wide=1, breath=1, **both(12.8, 13.4, 8.0, (.7, .7, -.1), 0, (.5, .8, -.3)))
    reel = P(tp=-2, ty=.2, tx=-.6, tw=-12, tr=9, np=-8, nw=-16, nr=12, fr=12, jaw=30, mo_l=30, mo_r=36, breath=-.5, **arm("l", 11.6, 12.0, 11.0, (.3, .5, .6), 0, (.6, .8, 0)), **arm("r", 12.8, 5.6, 9.6, (.7, -.7, .1), 0))
    prop = P(tp=11, ty=-1.0, tz=.8, tw=-6, tr=-6, np=12, nw=6, fr=-6, jaw=22, mo_l=16, mo_r=20, blink=.2, breath=-.6, **arm("l", 6.4, -.7, 14.2, (-.05, -.93, .36), 1, (.8, 1, 0)), **arm("r", 11.4, 3.2, 11.6, (.5, -.85, .2), .3))
    shake = P(prop, tp=8, ty=-.7, np=7, fr=4, jaw=26, breath=.8, blink=.35)
    give = P(prop, tp=15, ty=-1.8, tr=-9, np=20, fr=-10, blink=.6, breath=-.8, **arm("l", 5.2, -.5, 16.4, (.02, -.72, .69), 1, (1, .9, 0)), **arm("r", 11.0, .05, 13.2, (.55, -.42, .72), 1, (.7, 1, 0)))
    dead = P(ap=6, ay=-1.1, tp=19, ty=-2.35, tz=1.2, tr=-7, tw=-3, hp=4, np=27, fp=10, nw=5, nr=-9, fr=-9, jaw=17, mo_l=8, mo_r=14, cp=4, blink=1, breath=-1.2, beat=0, **arm("l", 4.6, .10, 18.0, (-.04, -.30, .95), 1, (1, .8, 0)), **arm("r", 11.2, .08, 13.4, (.62, -.22, .75), 1, (.8, .7, 0)),
             lt_fl=-5, lt_fr=-3, lt_rl=-6, lt_rr=-4)
    c = perform([(0, o), (.45, scream), (.95, P(scream, fr=10, nw=10, tp=-16)), (1.35, P(scream, fr=-11, nw=-10, tp=-14, breath=-.4)), (1.75, reel), (2.15, prop, "l"), (2.7, shake), (3.15, P(shake, tp=9.5, ty=-.9, fr=-3, beat=.8)), (3.55, give, "r"), (4.05, P(dead, tp=20.5, ty=-2.55, jaw=24, blink=.75, breath=-.4, beat=.6)), (4.4, P(dead, tp=18.4, ty=-2.25, np=25, jaw=19, breath=-.2, blink=.8, beat=.5)),
                 (5.1, P(dead, tp=18.6, ty=-2.2, jaw=20, breath=.7, blink=.85, beat=.35)), (6.2, P(dead, beat=.12, jaw=18)), (7.0, dead)], .8)
    tremble(c, .5, 1.7, 1.8, 8)
    tremble(c, 2.3, 3.4, 1.0, 9)
    jolt(c, 2.15, .8, -1)
    jolt(c, 4.05, 1.0, 1)
    c["beat"] = c["beat"] * (1 + 1.2 * bump(c, .3, 2.0, .4))
    beats(c, np.interp(secs(c), [0, .5, 2, 4, 7], [1.2, 2.6, 2.0, .9, .4]), False)
    return c


# ---- eyes alone: for one eye at a time, laid over whatever the rest of her does --------------------------------------------
def _eyes(T, fn):
    n = int(round(T * FPS)) + 1
    t = np.arange(n) / FPS
    e = fn(t)
    return {name: e for name, *_ in solver.shape.EYES}


def _pop(t):
    """It bulges, bursts, and what was behind it wells up."""
    k = PchipInterpolator
    return {"open": k([0, .07, .16, .34, .60, .9], [1.0, 1.35, 1.30, .85, .52, .56])(np.minimum(t, .9)), "ball": k([0, .06, .11, .16, .9], [1, 1.10, 1.22, solver.rig.HIDDEN, solver.rig.HIDDEN])(np.minimum(t, .9)),
            "gore": k([0, .10, .19, .34, .55, .9], [solver.rig.HIDDEN, solver.rig.HIDDEN, 1.22, .92, 1.04, 1.0])(np.minimum(t, .9)), "x": 0 * t, "y": 0 * t}


EYES = {
    "eyes_open": (1 / FPS, lambda t: {"open": 1 + 0 * t}), "eyes_closed": (1 / FPS, lambda t: {"open": 0 * t}),
    "eyes_opening": (.55, lambda t: {"open": PchipInterpolator([0, .12, .30, .45, .55], [0, .12, 1.22, .97, 1.0])(t)}),
    "eyes_closing": (.30, lambda t: {"open": PchipInterpolator([0, .16, .30], [1, .10, 0])(t)}),
    "eyes_burst": (.9, _pop), "eyes_gone": (1 / FPS, lambda t: _pop(t * 0 + .9)),
}
for _k, (_T, _f) in EYES.items():
    CLIPS[_k] = (None, 0, _T)


@functools.lru_cache(None)
def performed(name):
    """A whole take, solved, with all that swings."""
    c = TAKES[name]()
    loops = [k for k in LOOPS if CLIPS[k][0] == name]
    if len(loops) == 1 and size(c) - 1 == round((CLIPS[loops[0]][2] - CLIPS[loops[0]][1]) * FPS):               # nothing but a loop: three times round, the middle one counts
        c = join(c, c, c)
    n, pins = size(c), []
    for k in loops:
        a, T = (int(round(v * FPS)) for v in (CLIPS[k][1], CLIPS[k][2] - CLIPS[k][1]))
        pins += [0, T, 2 * T, 3 * T] if n == 3 * T + 1 else [a - T, a, a + T, a + 2 * T]
    return _closed(name, solver.solve(c, pins=pins), loops)


def _closed(name, P, loops):
    """Swings, and sees to it that loops close: what the springs did in the second round is what they do in every round."""
    R, X, S = P
    o = hang.sway(R, X)
    n = len(X)
    if name != "idle":                                                                                              # from idle and back to it
        s = _idle_sway()
        w = np.clip(np.arange(n) / 24, 0, 1)
        w = 1 - w * w * (3 - 2 * w)
        for q, v in o.items():
            u = w.reshape((-1,) + (1,) * (v.ndim - 1))
            if name != "wake":
                v += (s[q] - v[:1]) * u
            if name != "death":
                v += (s[q] - v[-1:]) * u[::-1]
    if name not in ("idle", "death"):
        m = min(26, n - 1)
        for i in EYEJ:
            p = solver.PARENT[i]
            L = np.swapaxes(R[-m - 1:, p], -1, -2) @ R[-m - 1:, i]
            w = np.linspace(0, 1, m + 1)
            R[-m - 1:, i] = R[-m - 1:, p] @ solver.slerp(L, np.repeat(np.eye(3)[None], m + 1, 0), w * w * (3 - 2 * w))
    for k in loops:
        _, a, b = CLIPS[k]
        T = int(round((b - a) * FPS))
        a = int(round(a * FPS))
        if n == 3 * T + 1:
            a = T
        ramp = np.clip((np.arange(T + 1) / T - .55) / .45, 0, 1)
        ramp = (ramp * ramp * (3 - 2 * ramp))[:, None, None]
        for q, v in o.items():
            w = ramp if v.ndim == 3 else ramp[..., None]
            seg = v[a:a + T + 1].copy()
            v[a:a + T + 1] = seg + (seg[:1] - seg[-1:]) * w                                                     # its end is its beginning
            if n == 3 * T + 1:
                continue
            m = min(30, a - T)                                                                                   # the way in ends, the way out begins as the loop does
            w = np.linspace(0, 1, m + 1)
            w = (w * w * (3 - 2 * w)).reshape((-1,) + (1,) * (v.ndim - 1))
            if m > 0:
                v[a - T - m:a - T + 1] += (v[a] - v[a - T]) * w
            z = a + 2 * T
            m = min(30, n - 1 - z)
            if m > 0:
                w = np.linspace(1, 0, m + 1)
                w = (w * w * (3 - 2 * w)).reshape((-1,) + (1,) * (v.ndim - 1))
                v[z:z + m + 1] += (v[a] - v[z]) * w
            for i in EYEJ:                                                                                       # lids that were late
                p = solver.PARENT[i]
                L = np.swapaxes(R[:, p], -1, -2) @ R[:, i]
                for f0, m, up in ((a - T, min(20, a - T), True), (a + 2 * T, min(20, n - 1 - a - 2 * T), False)):
                    if m > 0:
                        g = slice(f0 - m, f0 + 1) if up else slice(f0, f0 + m + 1)
                        w = np.linspace(0, 1, m + 1) if up else np.linspace(1, 0, m + 1)
                        L[g] = solver.slerp(L[g], np.repeat(L[a:a + 1], m + 1, 0), w)
                R[:, i] = R[:, p] @ L
    return hang.apply(R, X, S, o)


EYEJ = [i for i, k in enumerate(solver.NAMES) if k.startswith(("lid", "eye_"))]


@functools.lru_cache(None)
def _idle_sway():
    c = idle()
    c = join(c, c, c)
    T = int(IDLE_T * FPS)
    return {q: v[T:T + 1].copy() for q, v in hang.sway(*solver.solve(c)[:2]).items()}


def _cut(name):
    take_, a, b = CLIPS[name]
    P = performed(take_)
    T = int(round((b - a) * FPS))
    a = int(round(a * FPS))
    if name in LOOPS and len(P[0]) == 3 * T + 1:
        a = T
    return [q[a:a + T + 1].copy() for q in P]


@functools.lru_cache(None)
def solved(name):
    """-> turns, places, sizes of every joint in every frame of a clip."""
    if CLIPS[name][0] is None:
        T, fn = EYES[name]
        n = int(round(T * FPS)) + 1
        return solver.solve({"blink": np.zeros(n)}, _eyes(T, fn))
    return tuple(_cut(name))


def length(name):
    return round(CLIPS[name][2] - CLIPS[name][1], 4)


if __name__ == "__main__":
    for k in CLIPS:
        print(f"{k:18s}{length(k):6.2f} s{'  loop' if k in LOOPS else ''}")
