"""Every Hellhound clip as key poses on the channels of solver.py. 60 fps, metres, degrees.

The game relies on (game_enemy_ai.cpp, enemy_clips.cpp):
  growl   its wind-up, played over windupDuration. At 70 % the direction locks: the pose is set by then and
          only trembles. Its last frame is lunge's first.
  lunge   over lungeDuration; the jaws shut where the bite lands. Its last frame is recover's first.
  recover over lungeRecover, ends standing.  rise  over riseDuration, ends standing.
  trot, gallop, turn are played at ground speed / the speeds below. trot and gallop share a phase: at 0
  the left hind foot comes down in both.
"""
import numpy as np
from scipy.interpolate import CubicHermiteSpline, CubicSpline, PchipInterpolator
from scipy.ndimage import gaussian_filter1d

import solver

FPS = 60
GALLOP_SPEED, GALLOP_DUR = 6.4, 28 / 60
TROT_SPEED, TROT_DUR = 2.6, 40 / 60
TURN_DEG, TURN_DUR = 60.0, 36 / 60     # turned to its left in one cycle of `turn`
TAU = 2 * np.pi


def keys(n, **tracks):
    """name=[(frame, value), ...] -> smooth tracks over n frames that never overshoot a key."""
    f = np.arange(n)
    return {k: PchipInterpolator(*np.array(v, float).T)(np.clip(f, v[0][0], v[-1][0])) if len(v) > 1 else np.full(n, float(v[0][1]))
            for k, v in tracks.items()}


def lag(v, frames, loop):
    """The same motion, later and softer: what hangs off the body follows it."""
    v = np.asarray(v, float)
    if loop:
        body = v[:-1]
        out = gaussian_filter1d(np.interp(np.arange(len(body)) - frames, np.arange(len(body)), body, period=len(body)), frames * .5, mode="wrap")
        return np.r_[out, out[:1]]
    y = np.empty_like(v)
    a, y[0], pull = v[0], v[0], 1 - np.exp(-2.0 / max(frames, 1e-3))
    for i in range(1, len(v)):
        a += (v[i] - a) * pull
        y[i] = y[i - 1] + (a - y[i - 1]) * pull
    return y


def wave(t, *terms):
    """Sum of (amplitude, harmonic, phase as a share of the cycle): peaks at that phase."""
    return sum(a * np.cos(TAU * h * (t - p)) for a, h, p in terms)


def step(t, on, duty, reach, back, lift, heel, tuck, peak=.45):
    """One foot over a cycle t (0..1): down at `on` for `duty`. In stance it goes from `reach` to `-back` at one
    speed; it swings forward on a curve that leaves and meets the ground at that speed.
    Returns (forward, height, tip of the long bones, toes)."""
    u = (t - on) % 1.0
    stance = u < duty
    s = np.where(stance, u / duty, 0)
    w = np.where(stance, 0, (u - duty) / (1 - duty))
    slope = -(reach + back) / duty * (1 - duty)      # metres per unit of w
    h00, h10 = 2 * w**3 - 3 * w**2 + 1, w**3 - 2 * w**2 + w
    h01, h11 = -2 * w**3 + 3 * w**2, w**3 - w**2
    z = np.where(stance, reach - (reach + back) * s, -back * h00 + slope * .75 * h10 + reach * h01 + slope * .9 * h11)
    k = np.where(w < peak, .5 * w / peak, .5 + .5 * (w - peak) / (1 - peak))
    h = lift * np.sin(np.pi * k) ** 1.5 * (w > 0)
    e = lambda x: np.clip(x, 0, 1) ** 2 * (3 - 2 * np.clip(x, 0, 1))  # noqa: E731
    roll = e((u - .35 * duty) / (.65 * duty + .10))  # the heel comes up late in the stance, on into the swing
    down = -12.0                                     # it lands with the long bones leaning back
    fp = np.where(stance, down * (1 - e(s / .5)), 0) + heel * roll + (tuck - heel) * e(w / peak) + (down - tuck) * e((w - peak) / (1 - peak))
    tb = np.where(stance, 0, np.sin(np.pi * np.clip(w * 1.15, 0, 1)) ** 1.2 * 62 * (1 - w) ** .5 - 14 * np.sin(np.pi * np.clip((w - .6) / .4, 0, 1)))
    return z, h, fp, tb


def put(ch, leg, foot, mid=0.0):
    z, h, fp, tb = foot
    ch.update({f"fz_{leg}": z + mid, f"fh_{leg}": h, f"fp_{leg}": fp, f"tb_{leg}": tb})


def cycle(dur):
    n = int(round(dur * FPS)) + 1
    return n, np.linspace(0, 1, n)


# ---- on the move ---------------------------------------------------------------------------------

# footfalls: when each foot comes down, as a share of the cycle
GALLOP_FEET = {"hl": 0.00, "hr": 0.10, "fr": 0.50, "fl": 0.62}   # rotary, off the ground twice a stride
GALLOP_DUTY = {"h": .235, "f": .215}
TROT_FEET = {"hl": 0.00, "fr": 0.03, "hr": 0.50, "fl": 0.53}
TROT_DUTY = {"h": .52, "f": .50}


def bound(t, on, duty, reach, back, lift, tip, toes):
    """One foot of the gallop: like step(), but it meets and leaves the ground at the ground's own speed, and `tip`
    and `toes` ((share of the cycle since it came down, degrees), ...) are closed splines, so no joint snaps.
    It swings low behind, folds under the body and reaches out before it is drawn back onto the ground."""
    u = (t - on) % 1.0
    w = np.clip((u - duty) / (1 - duty), 0, 1)
    slope = -(reach + back) / duty * (1 - duty)
    swing = CubicHermiteSpline([0, 1], [-back, reach], [slope, slope])(w)
    z = np.where(u < duty, reach - (reach + back) * u / duty, swing)
    h = lift * PchipInterpolator([0, .16, .40, .66, .88, 1], [0, .46, 1, .80, .20, 0])(w)
    closed = lambda k: CubicSpline(*np.array((*k, (k[0][0] + 1, k[0][1])), float).T, bc_type="periodic")(u)  # noqa: E731
    return z, h, closed(tip), closed(toes)


def gallop():
    n, t = cycle(GALLOP_DUR)
    run = GALLOP_SPEED * GALLOP_DUR
    ch = {}
    for leg, on in GALLOP_FEET.items():
        hind = leg[0] == "h"
        duty = GALLOP_DUTY[leg[0]]
        travel = run * duty
        if hind:    # it comes down under the belly and drives out behind the hips
            foot = bound(t, on, duty, .50, travel - .50, .25, ((0, -8), (.10, 6), (.235, 46), (.40, 66), (.62, 40), (.86, -4)),
                         ((0, 0), (.12, 0), (.235, 6), (.36, 40), (.62, 26), (.86, -8)))
        else:       # near straight when it takes the weight; the body goes over it
            foot = bound(t, on, duty, .27, travel - .27, .25, ((0, -14), (.10, -8), (.215, 36), (.40, 74), (.62, 58), (.86, 2)),
                         ((0, 0), (.12, 0), (.215, 6), (.36, 46), (.62, 34), (.86, -10)))
        put(ch, leg, foot)
    # gathered (back arched) as the hind feet come down, stretched out just after they leave
    ch["flex"] = 6 + wave(t, (30, 1, .945), (4, 2, .93))
    ch["pitch"] = 1 + wave(t, (5.5, 1, .68), (1.2, 2, .2))      # rears off the haunches, dives onto the forelegs
    ch["y"] = -.060 + wave(t, (.034, 2, .41), (.012, 1, .45))
    ch["z"] = wave(t, (.035, 1, .30))
    ch["roll"] = wave(t, (2.6, 1, .05))
    ch["twist"] = wave(t, (4.5, 1, .08))
    ch["bend"] = wave(t, (3.0, 1, .55))
    ch["np"] = 24 + wave(t, (10, 1, .44), (2.5, 2, .5))         # the neck pumps against the shoulders
    ch["hp"] = 7 + wave(t, (3.5, 1, .74))
    ch["hw"] = .86
    ch["hr"] = -.6 * ch["roll"]
    ch["jaw"] = 26 + wave(t, (7, 1, .62), (2, 2, .1))
    ch["tp"] = 38 + lag(wave(t, (14, 1, .95)), 2, True)
    ch["tc"] = 0 + lag(wave(t, (8, 1, .95)), 5, True)
    ch["ty"] = wave(t, (3, 1, .3))
    return ch, n


def trot():
    """A stalk at the trot: head slung below the withers, eyes level, the blades rolling."""
    n, t = cycle(TROT_DUR)
    run = TROT_SPEED * TROT_DUR
    ch = {}
    for leg, on in TROT_FEET.items():
        hind = leg[0] == "h"
        duty = TROT_DUTY[leg[0]]
        travel = run * duty
        reach = travel * (.50 if hind else .54)
        put(ch, leg, step(t, on, duty, reach, travel - reach, .13 if hind else .17, 40 if hind else 44,
                          46 if hind else 74), .06 if hind else .02)
        ch[f"fx_{leg}"] = -.035
    ch["y"] = -.130 + wave(t, (.020, 2, .44))
    ch["roll"] = wave(t, (2.4, 1, .24))
    ch["yaw"] = wave(t, (2.2, 1, .03))
    ch["bend"] = wave(t, (6.5, 1, .55))
    ch["twist"] = wave(t, (5.0, 1, .27))
    ch["flex"] = 7 + wave(t, (2.5, 2, .05))
    ch["pitch"] = 2.5
    ch["np"] = 33 + wave(t, (3.0, 2, .16))
    ch["ny"] = -.7 * ch["bend"]
    ch["hp"] = 5 + wave(t, (1.6, 2, .30))
    ch["hw"] = .9
    ch["hr"] = wave(t, (2.5, 1, .4))
    ch["jaw"] = 16 + wave(t, (3, 2, .2))
    ch["tp"] = 16 + wave(t, (3, 2, .3))
    ch["tc"] = -3 + lag(wave(t, (3, 2, .3)), 5, True)
    ch["ty"] = lag(wave(t, (7, 1, .55)), 7, True)
    return ch, n


def turn():
    """Round on the spot, to its left: every foot steps along its own arc. Played backwards it goes right."""
    n, t = cycle(TURN_DUR)
    import rig
    ch = {"y": -.115 + wave(t, (.012, 2, .2)), "bend": 17.0 + wave(t, (3, 1, .1)), "roll": wave(t, (1.5, 2, .1)),
          "np": 26.0, "ny": 14.0, "hp": 5.0, "hy": 10.0, "hw": .9, "jaw": 15 + wave(t, (4, 1, .3)), "flex": 9.0,
          "tp": 20.0, "tc": 2.0, "ty": -5 + wave(t, (4, 1, .4)), "pitch": 2.0}
    centre = (rig.rest("pelvis") + rig.rest("chest")) / 2
    for leg, on in {"hl": .0, "fr": .06, "hr": .50, "fl": .56}.items():
        duty, sx = .60, 1.0 if leg[1] == "l" else -1.0
        z, h, fp, tb = step(t, on, duty, .5, .5, .13, 22, 48)
        a = np.radians(TURN_DEG * duty) * z                  # where on its arc the foot is
        r = rig.HOME[leg] - centre
        x1 = r[0] * np.cos(a) + r[2] * np.sin(a)
        z1 = -r[0] * np.sin(a) + r[2] * np.cos(a)
        ch.update({f"fx_{leg}": sx * (x1 - r[0]), f"fz_{leg}": z1 - r[2], f"fh_{leg}": h, f"fp_{leg}": np.maximum(fp, -4),
                   f"tb_{leg}": tb, f"fy_{leg}": sx * np.degrees(a)})
    return ch, n


# ---- standing ------------------------------------------------------------------------------------

STAND = {"y": -.095, "flex": 8.0, "pitch": 2.0, "np": 30.0, "hp": 5.0, "hw": .9, "jaw": 14.0, "tp": 8.0, "tc": -2.0,
         "fz_fl": .05, "fz_fr": -.05, "fz_hl": -.03, "fz_hr": .07, "fx_fl": .02, "fx_fr": .02, "fx_hl": .02, "fx_hr": .02,
         "kx_fl": .22, "kx_fr": .22}


def idle():
    n, t = cycle(3.2)
    ch = dict(STAND)
    breath = wave(t, (1, 2, .2))
    ch["y"] = STAND["y"] + .008 * breath + wave(t, (.008, 1, .5))
    ch["x"] = wave(t, (.022, 1, .3))                         # its weight goes from side to side
    ch["roll"] = wave(t, (1.6, 1, .3))
    ch["flex"] = STAND["flex"] + 2.4 * breath
    ch["bend"] = wave(t, (4, 1, .55))
    ch["np"] = STAND["np"] - 2.5 * lag(breath, 5, True) + wave(t, (4, 1, .7))
    ch["ny"] = wave(t, (9, 1, .15), (4, 2, .4))              # the head weaves, the eyes stay on one spot
    ch["hy"] = -.8 * ch["ny"]
    ch["hp"] = STAND["hp"] + 1.5 * breath
    ch["hr"] = wave(t, (5, 1, .35))
    snarl = np.exp(-((t - .62) / .07) ** 2)
    ch["jaw"] = 15 + 4 * lag(breath, 3, True) + 9 * snarl + 1.8 * snarl * np.sin(TAU * 40 * t)
    ch["tp"] = STAND["tp"] + 3 * breath
    ch["ty"] = lag(wave(t, (6, 1, .5), (3, 3, .1)), 9, True)
    return ch, n


def stand(n, *names):
    return {k: [(n, STAND[k])] for k in names}


SET = {"y": -.330, "z": -.170, "pitch": -3.0, "flex": 30.0, "np": 34.0, "hp": 6.0, "hw": .95, "jaw": 33.0, "tp": 34.0, "tc": 4.0,
       "fz_fl": .20, "fz_fr": .13, "fz_hl": .10, "fz_hr": .16, "fx_fl": .06, "fx_fr": .06, "fx_hl": .05, "fx_hr": .05,
       "fp_fl": -6.0, "fp_fr": -6.0, "fp_hl": 20.0, "fp_hr": 20.0, "kx_fl": .55, "kx_fr": .55, "kx_hl": .35, "kx_hr": .35}
LAND = {"y": -.215, "z": .06, "pitch": 15.0, "flex": 20.0, "np": 8.0, "hp": 12.0, "hw": .7, "jaw": 6.0, "tp": 58.0, "tc": 9.0,
        "fz_fl": .36, "fz_fr": .27, "fz_hl": -.16, "fz_hr": -.06, "fx_fl": .04, "fx_fr": .04, "fx_hl": .0, "fx_hr": .0,
        "fh_hl": .20, "fh_hr": .24, "fp_fl": -14.0, "fp_fr": -14.0, "fp_hl": 60.0, "fp_hr": 60.0, "tb_hl": 40.0, "tb_hr": 40.0,
        "kx_fl": .30, "kx_fr": .30, "kx_hl": .2, "kx_hr": .2}


def poses(n, *at):
    """Whole poses at frames: ((frame, pose), ...). A channel missing from a pose is at its base value."""
    names = set().union(*(p for _, p in at))
    return keys(n, **{k: [(f, p.get(k, solver.BASE[k])) for f, p in at] for k in names})


def growl():
    """Brakes on stiff forelegs, sinks back onto its haunches, and from 70 % on it is a drawn bow."""
    n = 34
    brake = dict(STAND, y=-.16, z=.07, pitch=9, flex=22, np=12, hp=2, jaw=20, tp=36, tc=6, fz_fl=.30, fz_fr=.20, fz_hl=.20, fz_hr=.26,
                 fp_fl=-12, fp_fr=-12, fp_hl=8, fp_hr=8)
    sink = {k: v + (SET[k] - v) * .72 for k, v in ((k, brake.get(k, solver.BASE[k])) for k in SET)}
    sink["jaw"], sink["hp"] = 24, 10
    ch = poses(n, (0, STAND), (6, brake), (15, sink), (23, SET), (n - 1, SET))
    f = np.arange(n)
    held = np.clip((f - 12) / 10, 0, 1) * np.clip((n - 1 - f) / 3, 0, 1)       # still again for the join
    ch["jaw"] = ch["jaw"] + held * 2.2 * np.sin(f * 2.35)
    ch["hr"] = held * 1.6 * np.sin(f * 1.7)
    ch["y"] = ch["y"] + held * .005 * np.sin(f * 2.9)
    ch["z"] = ch["z"] - np.interp(f, [22, 29, n - 1], [0, .035, 0])            # one last rock back
    return ch, n


def lunge():
    """Off the haunches, stretched flat in the air with the jaws wide, shut on him, down on the forelegs."""
    n = 18
    drive = dict(SET, y=-.10, z=.02, pitch=-17, flex=-10, np=10, hp=-3, jaw=52, tp=24, tc=-6, fz_fl=.30, fz_fr=.22, fh_fl=.26, fh_fr=.32,
                 fp_fl=60, fp_fr=66, tb_fl=30, tb_fr=30, fz_hl=-.42, fz_hr=-.34, fh_hl=.02, fh_hr=.05, fp_hl=62, fp_hr=62, tb_hl=16, tb_hr=20)
    reach = dict(drive, y=.15, z=.05, pitch=-10, flex=-20, np=-2, hp=-8, jaw=68, tp=20, tc=-4, fz_fl=.58, fz_fr=.50, fh_fl=.44, fh_fr=.50,
                 fp_fl=18, fp_fr=24, tb_fl=-24, tb_fr=-24, fz_hl=-.66, fz_hr=-.58, fh_hl=.26, fh_hr=.32, fp_hl=86, fp_hr=84, tb_hl=60, tb_hr=60)
    bite = dict(reach, y=.10, z=.09, pitch=3, flex=-4, np=6, hp=8, jaw=4, tp=36, tc=2, fz_fl=.56, fz_fr=.47, fh_fl=.26, fh_fr=.33,
                fp_fl=2, fp_fr=6, tb_fl=-20, tb_fr=-20, fz_hl=-.52, fz_hr=-.42, fh_hl=.34, fh_hr=.40)
    ch = poses(n, (0, SET), (4, drive), (8, reach), (12, bite), (n - 1, LAND))
    ch["hr"] = np.interp(np.arange(n), [0, 8, 13, n - 1], [0, -8, 11, 0])      # it wrings what it bites
    return ch, n


def recover():
    """The forelegs take the weight, the haunches crash in under it, it digs in, shakes its head, stands."""
    n = 43
    crush = dict(LAND, y=-.34, z=.10, pitch=13, flex=36, np=16, hp=20, jaw=14, tp=66, tc=14, fz_fl=.34, fz_fr=.25, fz_hl=.20, fz_hr=.30,
                 fh_hl=0, fh_hr=.02, fp_fl=-22, fp_fr=-22, fp_hl=2, fp_hr=4, tb_hl=0, tb_hr=4, kx_fl=.6, kx_fr=.6)
    dig = dict(crush, y=-.285, z=-.02, pitch=3, flex=24, np=26, hp=8, jaw=24, tp=34, tc=2, fz_fl=.26, fz_fr=.16, fp_fl=-8, fp_fr=-8,
               fz_hl=.10, fz_hr=.20, fh_hr=0, fp_hl=12, fp_hr=12, tb_hr=0)
    up = dict(STAND, y=-.14, flex=13, np=27, hp=3, jaw=17, tp=14, fz_fl=.12, fz_fr=.02, fz_hl=.03, fz_hr=.12, fp_hl=4, fp_hr=4)
    ch = poses(n, (0, LAND), (7, crush), (17, dig), (31, up), (n - 1, STAND))
    f = np.arange(n)
    # it walks its feet back under itself, one at a time
    for leg, a, b, up_ in (("fr", 14, 24, .07), ("fl", 23, 33, .08), ("hl", 26, 35, .06), ("hr", 32, 41, .06)):
        k = np.clip((f - a) / (b - a), 0, 1)
        z = ch[f"fz_{leg}"]
        z0, z1 = z[7], STAND[f"fz_{leg}"]
        ease = k * k * (3 - 2 * k)
        ch[f"fz_{leg}"] = np.where(f < 7, z, z0 + (z1 - z0) * ease)     # down it stays until it is picked up
        bump = np.sin(np.pi * k) ** 1.3
        ch[f"fh_{leg}"] = np.asarray(ch.get(f"fh_{leg}", 0.0)) * (f < a) + up_ * bump
        ch[f"tb_{leg}"] = np.asarray(ch.get(f"tb_{leg}", 0.0)) * (f < a) + 30 * bump
        ch[f"fp_{leg}"] = ch.get(f"fp_{leg}", np.zeros(n)) + 24 * bump
    shake = np.exp(-((f - 21) / 6.0) ** 2)
    ch["hr"] = shake * 17 * np.sin((f - 21) * .78)
    ch["ny"] = shake * 8 * np.sin((f - 20) * .78)
    ch["ty"] = lag(shake * 9 * np.sin((f - 19) * .78), 3, False)
    return ch, n


def hit():
    n = 24
    rock = dict(STAND, x=-.05, y=-.17, z=-.09, pitch=-7, roll=7, flex=24, bend=-20, twist=9, np=10, ny=-22, nr=9, hp=-14, hr=16, hw=.4, jaw=40,
                tp=30, tc=9, ty=10, fz_fl=.05, fp_hl=10, fp_hr=10)
    back = dict(STAND, y=-.15, z=-.03, flex=16, bend=6, np=36, ny=6, hp=9, jaw=22, tp=16, ty=-4)
    ch = poses(n, (0, STAND), (4, rock), (12, back), (n - 1, STAND))
    return ch, n


def rise():
    """Out of the ink: claws over the edge one after the other, hauls, shakes the stuff off."""
    n = 43
    low = dict(y=-.20, z=-.06, pitch=-34, flex=-6, np=-8, hp=-26, hw=.7, jaw=46, tp=-20, tc=-6, fz_fl=.34, fz_fr=.20, fh_fl=.62, fh_fr=.30, fp_fl=40, fp_fr=70,
               tb_fl=-26, tb_fr=30, fz_hl=-.20, fz_hr=-.05, fp_hl=46, fp_hr=30, kx_fl=.5, kx_fr=.5)
    claw = dict(low, y=-.17, pitch=-27, np=2, hp=-16, jaw=30, fz_fl=.44, fh_fl=.10, fp_fl=-4, tb_fl=0, fz_fr=.42, fh_fr=.62, fp_fr=26, tb_fr=-26,
                fz_hl=.02, fz_hr=-.14, fp_hl=20, fp_hr=52)
    haul = dict(claw, y=-.26, z=.03, pitch=-9, flex=26, np=22, hp=4, jaw=38, tp=12, fz_fl=.26, fh_fl=0, fz_fr=.32, fh_fr=0, fp_fr=-6, tb_fr=0,
                fz_hl=.14, fz_hr=.20, fp_hl=14, fp_hr=14)
    ch = poses(n, (0, low), (10, claw), (22, haul), (33, dict(STAND, y=-.13, flex=14, jaw=24, fz_fl=.12, fz_fr=.05)), (n - 1, STAND))
    f = np.arange(n)
    shake = np.exp(-((f - 29) / 5.0) ** 2)
    ch["roll"] = shake * 6 * np.sin(f * .95)
    ch["hr"] = shake * 18 * np.sin(f * .95 - .6)
    ch["ty"] = shake * 10 * np.sin(f * .95 - 1.4)
    return ch, n


SIDE = 86.0  # it ends lying on its right side


def death():
    """The forelegs go, the skull hits the stone, the rest topples over it. One kick, then nothing."""
    n = 80
    start = dict(STAND)
    buckle = dict(STAND, y=-.27, z=.06, pitch=17, roll=5, flex=22, np=-6, hp=-22, hw=.3, jaw=52, tp=40, tc=12, fz_fl=.02, fz_fr=-.10, fp_fl=30, fp_fr=44,
                  fz_hl=.02, fz_hr=.10, fp_hl=12, fp_hr=12, tb_fr=20)
    slam = dict(buckle, y=-.49, z=.17, pitch=21, roll=26, flex=10, bend=-10, np=30, hp=22, hr=14, hw=.2, jaw=22, tp=62, tc=6, fz_fl=.16, fz_fr=-.02, fp_fl=70, fp_fr=80,
                tb_fl=40, tb_fr=50, fp_hl=30, fp_hr=26, ride_fl=.6, ride_fr=.75, fh_fl=.36, fh_fr=.53, fx_fr=.04, ride_hr=.6, ride_hl=.3, fh_hr=.22)
    lie = dict(y=-.665, x=-.10, z=.16, pitch=2, roll=SIDE, flex=16, bend=-6, np=2, hp=4, hw=0, jaw=30, tp=-8, tc=-4, ty=0,
             ride_fl=1, ride_fr=1, ride_hl=1, ride_hr=1, fz_fl=.26, fz_fr=.08, fh_fl=.14, fh_fr=.22, fx_fl=-.12, fx_fr=-.02, fp_fl=30, fp_fr=50, tb_fl=30, tb_fr=40,
             fz_hl=.10, fz_hr=-.10, fh_hl=.16, fh_hr=.10, fx_hl=-.12, fx_hr=-.02, fp_hl=30, fp_hr=40, tb_hl=30, tb_hr=34)
    topple = dict(lie, y=-.55, x=-.04, roll=52, jaw=26, fh_fl=.32, fh_fr=.54, fx_fr=-.08, fz_fr=.12, fh_hr=.32, fx_hr=-.12, tp=20)
    bounce = dict(lie, y=-.63, roll=SIDE - 7, np=-6, jaw=42)
    limp = dict(lie, y=-.695, roll=SIDE + 1, np=9, flex=20, jaw=24, fz_hl=.05)
    kick = dict(limp, fz_hl=-.10, fh_hl=.06, fz_fl=.33, flex=6, np=0, jaw=36, ty=5)
    ch = poses(n, (0, start), (9, buckle), (21, slam), (27, topple), (33, lie), (40, bounce), (45, limp), (54, kick), (68, limp), (n - 1, limp))
    return ch, n


CLIPS = {"idle": idle, "trot": trot, "gallop": gallop, "turn": turn, "growl": growl, "lunge": lunge, "recover": recover,
         "hit": hit, "death": death, "rise": rise}
LOOPS = {"idle", "trot", "gallop", "turn"}
