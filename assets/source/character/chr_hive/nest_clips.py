"""Step 3 of the nest: its clips. It is a heavy sack of meat on stiff roots: slow to swell, quick to clench."""
import numpy as np

import nest_rig as rig
from motion import Clip, between, quat, slerp, times

FPS = 30
MID = np.array([0, 1.88, 0])
HOLES, DRIPS, PEEKS, LOBES = len(rig.HOLES), len(rig.DRIPS), len(rig.PEEKS), len(rig.LOBES)


def out_of(p):
    d = np.asarray(p, float) - MID
    return d / np.linalg.norm(d)


def breathe(c, turns, deep, swell, wide=0.0, gape=.03):
    """The halves take turns, a swelling wanders over it, the holes work like gills."""
    a, b = c.wave(turns), c.wave(turns, -.18)
    c.grow("half_l", 1 + deep * (.5 + .5 * a), 1 + deep * .55 * (.5 + .5 * a), 1 + deep * (.5 + .5 * a))
    c.grow("half_r", 1 + deep * (.5 + .5 * b), 1 + deep * .55 * (.5 + .5 * b), 1 + deep * (.5 + .5 * b))
    c.turn("half_l", z=-deep * 22 * (.5 + .5 * a))
    c.turn("half_r", z=deep * 22 * (.5 + .5 * b))
    for k in range(LOBES):
        w = np.maximum(c.wave(turns, -.13 * k - .1), -.35)
        c.move(f"lobe_{k}", *(out_of(rig.LOBES[k])[:, None] * swell * w))
    for k in range(HOLES):
        g = 1 + wide + gape * c.wave(turns, .11 * k + .4)
        c.grow(f"hole_{k}", g)


def drips(c, turns, shake=0.0):
    """Every string of bile grows heavy, lets a drop go and springs back."""
    for k in range(DRIPS):
        u = (turns * c.t / c.length + k * .37) % 1
        grown = np.where(u < .86, (u / .86) ** 2, 0)
        back = np.where(u >= .86, np.cos((u - .86) / .14 * np.pi * 3) * (1 - (u - .86) / .14), 0)
        y = .86 + .42 * grown + .30 * back
        c.grow(f"drip_{k}", 1 / np.sqrt(y), y, 1 / np.sqrt(y))
        w = c.lag(shake * c.wave(9, k * .2), 1.3, .2) if shake else 0
        c.turn(f"drip_{k}", x=2.2 * c.wave(turns, k * .3) + w, z=1.8 * c.wave(turns, k * .21 + .3) + w)


def idle():
    c = Clip(rig, 5.0, FPS, True)
    breathe(c, 1, .020, .030)
    drips(c, 1)
    for k, p in enumerate(PEEKS_):
        look = c.keys((0, 0), (.6 + .3 * k, 0), (.8 + .3 * k, 14 - 7 * k), (2.0 + .2 * k, 11 - 6 * k), (2.25 + .2 * k, -12 + 5 * k), (3.6, -9 + 4 * k), (4.0, 0), (5, 0))
        nod = c.keys((0, 0), (1.1, 5), (1.3, -4), (2.9, 0), (3.1, 7), (3.5, 0), (5, 0))
        c.turn(f"peek_{k}", x=nod, y=look)
        o = np.array(p["out"])
        c.move(f"peek_{k}", *(o[:, None] * (.018 * c.wave(1, .2 * k) - .012)))
        for s, m in (("l", 1), ("r", -1)):
            click = sum(np.exp(-((c.t - a - .4 * k) / .05) ** 2) for a in (.9, 1.08, 2.6))
            c.turn(f"bite_{k}_{s}", y=m * (6 * c.wave(1, .3 * k) - 13 * click))
    return c


PEEKS_ = rig.PEEKS


def hide(c, k, how):
    """how: 0 looks out .. 1 far down its hole."""
    o = np.array(PEEKS_[k]["out"])
    c.move(f"peek_{k}", *(-o[:, None] * .42 * how))
    c.grow(f"peek_{k}", 1 - .999 * np.clip((how - .85) / .15, 0, 1))


def awake():
    """It has noticed him: fast shallow heaving, holes wide open, a tremor that never stops."""
    c = Clip(rig, 1.6, FPS, True)
    breathe(c, 2, .038, .055, .17, .06)
    drips(c, 1, 5)
    c.turn("body", x=.45 * c.wave(13), z=.5 * c.wave(11, .3))
    for k in range(PEEKS):
        hide(c, k, np.ones(c.n))
    return c


def wake():
    """Clenches like a fist, then tears its holes open."""
    c = Clip(rig, 1.1, FPS)
    clench = c.keys((0, 0), (.14, 1), (.30, 1), (.42, 0), (1.1, 0))
    burst = np.where(c.t >= .32, c.settle(.32, 3.0, .22, 0, 1), 0)
    for s in ("half_l", "half_r"):
        c.grow(s, 1 - .055 * clench + .030 * burst, 1 - .035 * clench + .020 * burst, 1 - .055 * clench + .030 * burst)
    c.turn("half_l", z=2.4 * clench - 1.4 * burst)
    c.turn("half_r", z=-2.4 * clench + 1.4 * burst)
    c.move("body", y=-.035 * clench)
    c.turn("body", x=c.ring(.32, 6, .12, 1.8), z=c.ring(.32, 5, .12, 1.4))
    for k in range(HOLES):
        c.grow(f"hole_{k}", 1 - .34 * c.keys((0, 0), (.16, 1), (.31, 1), (.40, 0), (1.1, 0)) + np.where(c.t >= .32 + .012 * k, c.settle(.32 + .012 * k, 3.4, .22, 0, .18), 0))
    for k in range(LOBES):
        d = out_of(rig.LOBES[k])[:, None]
        c.move(f"lobe_{k}", *(d * (-.05 * clench + np.where(c.t > .32, c.ring(.32 + .02 * k, 2.6, .15, .09), 0))))
    for k in range(DRIPS):
        y = 1 - .25 * clench + c.ring(.33, 2.4, .10, .55)
        c.grow(f"drip_{k}", 1 / np.sqrt(np.maximum(y, .4)), y, 1 / np.sqrt(np.maximum(y, .4)))
        c.turn(f"drip_{k}", x=c.ring(.33, 1.6, .10, 16), z=c.ring(.33, 1.4, .10, 13 * (-1) ** k))
    for k in range(PEEKS):
        c.turn(f"peek_{k}", x=-8 * c.keys((0, 0), (.08, 1), (.2, 0), (1.1, 0)))
        hide(c, k, c.snap((0, 0), (.08, 0), (.26, 1), (1.1, 1)))
    return c


def hit():
    """A blow runs through it as through a wineskin."""
    c = Clip(rig, .8, FPS)
    a = c.ring(0, 3.4, .16)
    b = c.ring(.05, 3.0, .16)
    c.turn("body", x=-2.6 * a)
    c.grow("half_l", 1 - .045 * a, 1 + .05 * a, 1 - .045 * a)
    c.grow("half_r", 1 - .045 * b, 1 + .05 * b, 1 - .045 * b)
    for k in range(LOBES):
        c.move(f"lobe_{k}", *(out_of(rig.LOBES[k])[:, None] * c.ring(.025 * k, 3.2, .13, .085)))
    for k in range(HOLES):
        c.grow(f"hole_{k}", 1.10 - .16 * c.ring(.01 * k, 4.2, .15))
    for k in range(DRIPS):
        y = 1 + c.ring(.02, 3, .12, .35)
        c.grow(f"drip_{k}", 1 / np.sqrt(y), y, 1 / np.sqrt(y))
        c.turn(f"drip_{k}", x=c.ring(.02, 1.9, .10, 15), z=c.ring(.05, 1.7, .10, 8))
    for k in range(PEEKS):
        hide(c, k, np.ones(c.n))
    return c


BURST = .62


def death():
    """It clenches, swells until the groove gives, bursts along it, and sinks into itself."""
    c = Clip(rig, 4.0, FPS)
    after = c.t >= BURST
    clench = c.keys((0, 0), (.10, 1), (.22, .8), (.34, 0), (4, 0))
    fill = np.where(after, 0, c.keys((0, 0), (.24, 0), (.44, .6), (.50, .52), (BURST, 1), (4, 1)))
    shake = c.keys((0, .3), (.3, 1), (BURST, 1.6), (BURST + .1, 0), (4, 0))
    c.turn("body", x=shake * np.sin(c.t * 70) * 1.1, z=shake * np.sin(c.t * 59 + 1) * 1.1)
    # the halves are thrown apart, swing, and settle lower and wider than they stood
    slump = c.keys((0, 0), (BURST + .25, 0), (1.9, .72), (2.3, .70), (3.3, 1), (4, 1))
    for s, m, hz, wide in (("half_l", -1, 1.35, 15), ("half_r", 1, 1.55, 12)):
        open_ = np.where(after, c.settle(BURST, hz, .21, 0, wide), 0) + 5.5 * slump
        c.turn(s, z=m * (open_ - 2.2 * clench + 2.0 * fill), x=(2.0 * m + 1.5) * slump + np.where(after, c.ring(BURST, 1.7, .2, 3.5 * m), 0))
        flat = np.where(after, c.ring(BURST, 2.6, .16, .07), 0)
        c.grow(s, 1 - .06 * clench + .085 * fill - flat - .01 * slump, 1 - .05 * clench + .05 * fill + flat - .13 * slump, 1 - .06 * clench + .085 * fill - flat + .02 * slump)
    c.move("body", y=-.05 * clench - .13 * slump + np.where(after, c.ring(BURST, 2.2, .2, -.05), 0))
    for k in range(HOLES):
        g = 1 - .4 * clench + .42 * fill + np.where(after, c.ring(BURST, 2.4, .14, .22), 0)
        g = g + .06 * slump * np.sin(k * 2.1)
        c.grow(f"hole_{k}", g, g * (1 - .20 * slump), g)
    for k in range(LOBES):
        d = out_of(rig.LOBES[k])[:, None]
        c.move(f"lobe_{k}", *(d * (.13 * fill - .05 * clench + np.where(after, c.ring(BURST + .02 * k, 2.1, .12, -.12), 0)) - np.array([0, .10, 0])[:, None] * slump - d * .06 * slump))
    for k, f in enumerate(rig.FLAPS):
        axis, high = np.array(f["axis"]), f["hinge"][1]
        goal, curl = 108 + 13 * np.sin(k * 2.3), 38 + 14 * np.sin(k * 1.7 + 1)
        at = BURST + .012 * (k % 3)
        sag = c.keys((0, 0), (1.0, 0), (2.6, 1), (4, 1)) * (14 if high > 2.2 else 8)
        lift = np.where(c.t >= at, c.settle(at, 1.25 + .12 * np.sin(k), .20, 0, goal), 0)
        late = np.where(c.t >= at + .05, c.settle(at + .05, 1.7, .17, 0, curl), 0)
        c.spin(f"flap_{k}", quat(axis, lift + sag + 4 * fill))
        c.spin(f"curl_{k}", quat(axis, late + sag * .5))
    rng = np.random.default_rng(5)
    for k, h in enumerate(rig.CHIPS):
        fly(c, f"chip_{k}", np.array(h["at"]), h["size"], BURST + .008 * (k % 4), rng, fill)
    for k in range(DRIPS):
        y = 1 - .2 * clench + .3 * fill + np.where(after, c.ring(BURST, 1.9, .09, .8), 0) + .5 * slump
        c.grow(f"drip_{k}", 1 / np.sqrt(np.maximum(y, .3)), np.maximum(y, .2), 1 / np.sqrt(np.maximum(y, .3)))
        side = -1 if rig.HOLES[rig.DRIPS[k]["hole"]]["at"][0] > 0 else 1
        c.turn(f"drip_{k}", z=-side * np.where(after, c.settle(BURST, 1.35, .2, 0, 17), 0) + c.ring(BURST, 1.5, .08, 22))
    for k in range(PEEKS):
        hide(c, k, np.ones(c.n))
    return c


def fly(c, joint, at, size, start, rng, fill):
    """A torn-off piece: thrown, falls, slaps on the ground, skids, lies."""
    out = out_of(at)
    v = np.array([out[0] * 2.4 + np.sign(at[0]) * rng.uniform(.5, 1.3), 1.7 + 2.6 * max(out[1], 0) + rng.uniform(0, 1.4), out[2] * 2.3 + rng.uniform(-.7, .7)])
    p = at + out * 0
    rest = .045 + size * .10
    pos, dt = [], 1 / c.fps / 4
    x, hits, down = p.copy(), 0, None
    for i in range(c.n):
        pos.append(x.copy())
        if c.t[i] < start - 1e-6:
            continue
        for _ in range(4):
            if down is None or hits < 3:
                v[1] -= 9.81 * dt
            x = x + v * dt
            if x[1] < rest:
                x[1] = rest
                hits += 1
                if down is None:
                    down = c.t[i]
                v = np.array([v[0] * .45, abs(v[1]) * (.20 if hits < 2 else 0), v[2] * .45])
            if hits:
                v[[0, 2]] *= np.exp(-6 * dt)
    pos = np.array(pos)
    c.move(joint, *(pos - at + out * .06 * fill[:, None]).T)
    # it lies flat in the end, skin up or down, whichever way it fell
    flat = times(quat([0, 1, 0], np.array(rng.uniform(-60, 60))), between(out, [0, 1 if rng.uniform() < .4 else -1, 0]))
    down = down or c.length
    u = np.clip((c.t - start) / (down - start), 0, 1)
    axis = np.cross(out, [0, 1, 0]) + rng.normal(0, .3, 3)
    turns = rng.choice([-1, 1]) * 360
    q = times(slerp(np.tile([0, 0, 0, 1.0], (c.n, 1)), flat, u), quat(axis, turns * u))
    rock = quat([1, 0, .4], np.where(c.t > down, c.ring(down, 4.5, .22, 13), 0))
    c.spin(joint, times(rock, q))


CLIPS = {"idle": idle, "wake": wake, "awake": awake, "hit": hit, "death": death}


def solved():
    return {n: f().solved() for n, f in CLIPS.items()}
