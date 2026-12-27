"""Step 3: the swarmer's clips. Everything hangs on the body: a blow moves it first, the abdomen, legs and feelers
come after. Wings beat 12 times a second (5 frames a beat), too fast to follow; a faint smear shows the rest."""
import numpy as np

import swarmer_rig as rig
from motion import Clip

FPS = 60
BEAT = 12.0
SIDES = (("l", 1), ("r", -1))
SHUT, SPREAD = 0.0, 1.0


def cases(c, open_, shake=0.0):
    """The wing cases: 0 shut .. 1 lifted and spread."""
    o = np.asarray(open_, float)
    for s, m in SIDES:
        c.turn(f"case_{s}", x=54 * o + shake, y=-m * 27 * o, z=-m * 15 * o)


def wings(c, on, power=1.0, sweep=0.0, lift=0.0, phase=0.0, dead=(0, 0)):
    """on: 0 folded under the cases .. 1 spread. power: how hard they beat (0 still). dead: how much either side fails."""
    on, power, sweep, lift = (np.broadcast_to(np.asarray(v, float), c.n) for v in (on, power, sweep, lift))
    w = 2 * np.pi * (BEAT * c.t + phase)
    for k, (s, m) in enumerate(SIDES):
        p = power * (1 - np.broadcast_to(dead[k], c.n))
        up = 13 + lift + 56 * p * np.sin(w)
        twist = -10 + 34 * p * np.cos(w)
        fold = 1 - on
        c.turn(f"wing1_{s}", x=twist * on - 7 * fold, y=m * ((14 + sweep) * on + 97 * fold), z=m * (up * on + 1 * fold))
        c.turn(f"wing2_{s}", z=m * -15 * p * np.cos(w - .5) * on, y=m * (4 * on + 3 * fold))
        c.turn(f"wing3_{s}", z=m * -21 * p * np.cos(w - 1.0) * on, y=m * (5 * on + 4 * fold))
        size = 1 - .40 * fold
        c.grow(f"wing1_{s}", size, np.maximum(1 - .7 * fold, .2), 1 - .52 * fold)
        c.move(f"wing1_{s}", x=-m * .034 * fold, y=.008 * fold, z=-.004 * fold)
        b = np.clip(on * 1.6 - .6, 0, 1) * np.clip(p, 0, 1.15)
        c.grow(f"blur_{s}", np.maximum(b, .001))
        c.turn(f"blur_{s}", y=m * (14 + sweep), z=m * lift)


def legs(c, tuck, trail=0.0, sway=0.0, spread=0.0, wag=None):
    """The legs in the air. tuck: 0 as they stand .. 1 drawn up. trail: swept back. sway: what the body's swing does to them."""
    for i, k in enumerate("abc"):
        for s, m in SIDES:
            f = {"a": -1, "b": 0, "c": 1}[k]
            q = 0 if wag is None else c.lag(wag, 3.0 + .5 * i, .25) * (1 + .15 * m)
            c.turn(f"hip_{k}_{s}", x=trail * (.9 + .1 * f) + sway + .4 * q, z=m * (-16 * tuck + 24 * spread), y=m * (f * 8 * tuck))
            c.turn(f"knee_{k}_{s}", x=trail * .35 + .5 * sway + .7 * q, z=m * (-34 * tuck - 14 * spread))
            c.turn(f"foot_{k}_{s}", x=.4 * sway + .8 * q, z=m * (-22 * tuck - 8 * spread))
            c.turn(f"toe_{k}_{s}", x=.4 * sway + .9 * q, z=m * -18 * tuck)


def tail(c, x=0.0, y=0.0):
    """The abdomen: the heaviest part of it, hinged at the waist. Every ring follows the one before, later."""
    x, y = np.broadcast_to(np.asarray(x, float), c.n), np.broadcast_to(np.asarray(y, float), c.n)
    for k, (share, hz) in enumerate(((.40, 3.4), (.28, 3.0), (.20, 2.7), (.12, 2.4))):
        c.turn(f"tail_{k + 1}", x=share * c.lag(x, hz, .32), y=share * c.lag(y, hz, .32))


def jaws(c, open_):
    for s, m in SIDES:
        c.turn(f"jaw_{s}", y=m * np.asarray(open_, float))


def feelers(c, wag, back=0.0):
    for s, m in SIDES:
        c.turn(f"ant_{s}", x=c.lag(wag, 5, .2) + back, y=m * (.3 * c.lag(wag, 4, .2)))


def fly():
    """Hanging in the air: the body nods under its wings, its abdomen swings like a sack, its legs dangle."""
    c = Clip(rig, 1.0, FPS, True)
    beat = np.sin(2 * np.pi * BEAT * c.t - .6)
    bob = c.wave(2)
    c.move("body", y=.016 * bob + .0045 * beat, x=.010 * c.wave(1, .2), z=.006 * c.wave(1, .55))
    pitch, roll = -7 + 3.2 * c.wave(2, .2) + .5 * beat, 3.0 * c.wave(1, .1)
    c.turn("body", x=pitch, z=roll)
    c.turn("head", x=5 - 2.4 * c.wave(2, .10), y=5 * c.wave(1, .3), z=-2.2 * c.wave(1, .1))
    cases(c, 1.0 + .03 * c.wave(2, .1), 1.1 * beat)
    wings(c, 1, 1)
    tail(c, 13 + 9 * c.wave(2, .05), 5 * c.wave(1, .35))
    legs(c, .34, 13, 0, 0, 8 * c.wave(2, .15))
    jaws(c, 4 + 5 * c.wave(1, .6) + 4 * np.maximum(c.wave(3), 0) ** 6)
    feelers(c, 9 * c.wave(2, .1))
    return c


def dash():
    """Darting: nose down, legs folded away and trailing."""
    c = Clip(rig, .5, FPS, True)
    beat = np.sin(2 * np.pi * BEAT * c.t - .6)
    c.move("body", y=.004 * beat)
    c.turn("body", x=17 + .6 * beat, z=1.2 * c.wave(1))
    c.turn("head", x=-13 + 1.0 * c.wave(1))
    cases(c, .86, 1.2 * beat - 3)
    wings(c, 1, 1.12, sweep=13)
    tail(c, -13 + 4 * c.wave(1, .2), 3 * c.wave(1, .4))
    legs(c, .72, 44, 0, 0, 4 * c.wave(1, .3))
    jaws(c, 3)
    feelers(c, 5 * c.wave(1), 26)
    return c


REAR = .40                                                                   # until it lets go


def rear():
    """The warning: it stops dead, sits back in the air, opens jaws and legs wide, and holds."""
    c = Clip(rig, REAR, FPS)
    up = c.snap((0, 0), (.20, 1), (REAR, 1.12), power=2.2)
    coil = c.keys((0, 0), (.24, 0), (REAR, 1))
    tremble = np.sin(c.t * 2 * np.pi * 23) * c.keys((0, 0), (.16, .4), (REAR, 1.5))
    beat = np.sin(2 * np.pi * BEAT * c.t - .6)
    c.move("body", y=.070 * up - .012 * coil + .005 * beat, z=-.085 * up - .035 * coil)
    c.turn("body", x=-7 - 37 * up + tremble, z=.6 * tremble)
    c.turn("head", x=5 + 27 * up)
    cases(c, 1 + .16 * up, 1.6 * beat + tremble)
    wings(c, 1, 1 + .16 * up, sweep=-15 * up, lift=9 * up)
    tail(c, 13 + 40 * up + 10 * coil)
    legs(c, .34 - .30 * up, 13 - 45 * up, 0, .95 * up, -10 * up)
    jaws(c, 4 + 34 * up + 5 * coil + .6 * tremble)
    feelers(c, 9 - 26 * up, -14 * up)
    return c


def dive():
    """Thrown at him like a dart: everything loose streams behind it."""
    c = Clip(rig, .5, FPS, True)
    beat = np.sin(2 * np.pi * BEAT * c.t - .6)
    c.turn("body", x=9 + .8 * beat, z=2.0 * c.wave(2))
    c.turn("head", x=-9)
    cases(c, .74, 2.2 * beat - 4)
    wings(c, 1, 1.1, sweep=30, lift=4)
    tail(c, -19 + 5 * c.wave(2, .2), 4 * c.wave(1, .4))
    legs(c, .15, 26, 0, .55, 5 * c.wave(2, .3))
    for s, m in SIDES:                                                       # the front pair reaches for him
        c.turn(f"hip_a_{s}", x=-58, z=m * 10)
        c.turn(f"knee_a_{s}", x=-20)
    jaws(c, 40 + 2.2 * c.wave(4))
    feelers(c, 4 * c.wave(2), 36)
    return c


def bite():
    """The jaws shut, the body stops, the abdomen does not: it swings through under it and drags the rest round."""
    c = Clip(rig, .62, FPS)
    hit = c.ring(.05, 3.2, .20)
    stop = c.snap((0, 0), (.05, 0), (.13, 1), (.62, 0), power=1.6)
    c.turn("body", x=c.keys((0, 9), (.05, 12), (.15, -30), (.34, -15), (.62, -7)), z=9 * hit)
    c.move("body", z=.09 * stop, y=.035 * stop - .05 * c.keys((0, 0), (.14, 0), (.30, 1), (.62, 0)))
    c.turn("head", x=c.keys((0, -9), (.04, -16), (.09, 22), (.20, 6), (.62, 5)), y=c.ring(.09, 5, .16, 15))
    beat = np.sin(2 * np.pi * BEAT * c.t - .6)
    cases(c, c.keys((0, .74), (.10, 1.1), (.62, 1)), 1.4 * beat)
    wings(c, 1, c.keys((0, 1.1), (.08, .7), (.22, 1.2), (.62, 1)), sweep=c.keys((0, 30), (.10, -12), (.62, 0)), lift=c.keys((0, 4), (.12, 14), (.62, 0)))
    tail(c, c.snap((0, -19), (.05, -22), (.12, 52), (.34, 30), (.62, 13), power=1.5), 14 * hit)
    grab = c.snap((0, 0), (.04, 0), (.09, 1), (.22, 1), (.42, 0), (.62, 0))
    legs(c, .15 + .5 * grab + .19 * c.keys((0, 0), (.4, 0), (.62, 1)), c.keys((0, 26), (.10, -34), (.30, 4), (.62, 13)), 0, .55 * (1 - grab) * c.keys((0, 1), (.3, .3), (.62, 0)), 22 * hit)
    for s, m in SIDES:
        c.turn(f"hip_a_{s}", x=c.keys((0, -58), (.09, -34), (.40, 0), (.62, 0)), z=m * c.keys((0, 10), (.09, -14), (.4, 0), (.62, 0)))
        c.turn(f"knee_a_{s}", x=c.keys((0, -20), (.09, 18), (.40, 0), (.62, 0)))
    jaws(c, c.keys((0, 40), (.02, 44), (.062, -13), (.16, -12), (.24, 9), (.36, 2), (.62, 4)))
    feelers(c, 30 * hit, c.keys((0, 36), (.12, -12), (.62, 0)))
    return c


def hit():
    """Batted out of the air: it rolls, one wing misses its beats, it catches itself late."""
    c = Clip(rig, .55, FPS)
    r = c.ring(0, 2.1, .27)
    c.turn("body", x=-7 - 40 * c.ring(0, 2.6, .28), z=62 * r, y=24 * c.ring(0, 1.8, .3))
    c.move("body", y=-.10 * c.keys((0, 0), (.20, 1), (.55, 0)))
    c.turn("head", x=5 + 30 * c.ring(0, 4.0, .16), y=-24 * c.ring(.02, 3.4, .18))
    fail = c.snap((0, 0), (.04, .85), (.24, .8), (.42, 0), (.55, 0))
    cases(c, 1 - .35 * c.ring(0, 5, .15), 2)
    wings(c, 1, 1, dead=(fail, .5 * fail), lift=16 * c.ring(0, 5, .15), sweep=24 * fail)
    tail(c, 13 + 46 * c.ring(.03, 2.6, .18), 42 * c.ring(.03, 2.3, .18))
    legs(c, .34 - .4 * fail, 13, 0, .7 * fail, 46 * c.ring(.01, 3.0, .14))
    jaws(c, 4 + 22 * fail)
    feelers(c, 46 * r)
    return c


def curled(c, u):
    """Dead legs draw in, as an insect's do."""
    for i, k in enumerate("abc"):
        for s, m in SIDES:
            v = np.clip(u * 1.25 - .06 * i - (.05 if m < 0 else 0), 0, 1)
            c.turn(f"hip_{k}_{s}", z=m * -47 * v, y=m * (i - 1) * 21 * v)
            c.turn(f"knee_{k}_{s}", z=m * -79 * v)
            c.turn(f"foot_{k}_{s}", z=m * -52 * v)
            c.turn(f"toe_{k}_{s}", z=m * -42 * v)


ROLL = 172                                                                   # it lies on its back


def death():
    """Struck dead in the air: it jerks together, the wings give out one after the other, and it drops, turning over."""
    c = Clip(rig, .55, FPS)
    jerk = c.ring(0, 3.6, .2)
    c.turn("body", x=-7 + 48 * jerk + 26 * c.keys((0, 0), (.55, 1)), y=20 * jerk)
    c.turn("body", z=c.keys((0, 0), (.08, 6), (.55, ROLL)))
    c.turn("head", x=5 - 34 * jerk + 12 * c.keys((0, 0), (.3, 1), (.55, 1)), y=20 * c.ring(.04, 3, .1))
    cases(c, c.keys((0, 1), (.06, 1.2), (.30, .74), (.55, .62)), 5 * c.ring(.1, 9, .08))
    a, b = c.keys((0, 0), (.06, .9), (.55, 1)), c.keys((0, 0), (.16, .15), (.30, 1), (.55, 1))
    wings(c, c.keys((0, 1), (.2, 1), (.55, .84)), 1, sweep=34 * a, lift=c.keys((0, 0), (.2, 14), (.55, 42)), dead=(a, b))
    tail(c, 13 + 60 * c.ring(.02, 2.4, .14) + 26 * c.keys((0, 0), (.3, 1), (.55, 1)), 26 * jerk)
    legs(c, .34, 13, 0, .8 * c.keys((0, 0), (.07, 1), (.35, .1), (.55, 0)), 40 * jerk)
    curled(c, .42 * c.keys((0, 0), (.12, 0), (.55, 1)))
    jaws(c, 4 + 34 * c.keys((0, 0), (.05, 1), (.55, .7)))
    feelers(c, 40 * jerk, 20)
    return c


LIE = -.122                                                                  # how far its middle sinks, on its back


def land():
    """It hits the ground on its back, flattens, hops once, rocks on the round of its cases, and draws up its legs."""
    c = Clip(rig, 1.5, FPS)
    hop = np.where((c.t > .07) & (c.t < .29), np.sin(np.pi * (c.t - .07) / .22), 0) * .075 + np.where((c.t > .29) & (c.t < .41), np.sin(np.pi * (c.t - .29) / .12), 0) * .018
    flat = c.ring(0, 6.5, .22) + .5 * c.ring(.29, 7, .25)
    c.move("body", y=LIE + hop - .022 * np.maximum(flat, 0))
    c.grow("body", 1 + .10 * flat, 1 - .17 * flat, 1 + .06 * flat)
    c.turn("body", x=19 * c.keys((0, 1), (.10, .2), (.4, 0), (1.5, 0)) - 13 * c.ring(.07, 2.3, .16) - 4)
    c.turn("body", z=ROLL + 21 * c.ring(.07, 1.7, .13) + 4 * c.keys((0, 0), (1.0, 1), (1.5, 1)))
    c.turn("head", x=17 + 34 * c.ring(0, 3.6, .15) + 13 * c.keys((0, 0), (.6, 1), (1.5, 1)), y=9 * c.keys((0, 0), (.7, 1), (1.5, 1)))
    cases(c, c.keys((0, .62), (.05, .30), (.18, .42), (.34, .28), (.6, .30), (1.5, .30)))
    wings(c, c.keys((0, .84), (.5, .80), (1.5, .80)), .0, sweep=34 + 22 * c.ring(0, 4, .12), lift=c.keys((0, 42), (.05, -4), (.16, 10), (.4, -7), (1.5, -7)) + 12 * c.ring(.05, 7, .1), dead=(1, 1))
    tail(c, 39 * c.keys((0, 1), (.12, -.35), (.32, .5), (.7, .28), (1.5, .3)) + 24 * c.ring(.04, 3, .15), 9 * c.ring(0, 3, .15))
    legs(c, .34, 13 * c.keys((0, 1), (.5, 0), (1.5, 0)), 0, .55 * c.snap((0, 0), (.05, 1), (.45, 0), (1.5, 0)), 52 * c.ring(0, 3.2, .12))
    twitch = sum(a * np.exp(-((c.t - x) / .035) ** 2) for x, a in ((.62, .16), (.74, .12), (.98, .10)))
    curled(c, c.keys((0, .42), (.06, .30), (.45, .55), (1.15, 1), (1.5, 1)) - twitch)
    jaws(c, 28 * c.keys((0, 1), (.3, .8), (1.2, .55), (1.5, .55)) - 60 * twitch)
    feelers(c, 40 * c.ring(0, 3.5, .1), 20)
    return c


def stand(c, breath=1.0):
    """At rest on its legs, wings away."""
    c.move("body", y=.006 * c.wave(1) * breath - .012)
    cases(c, .0)
    wings(c, 0, 0)
    tail(c, 9 + 3.4 * c.wave(1, .2) * breath)


def plant(c, lift, reach):
    """Legs that carry it. lift, reach: per leg, 0..1 and -1..1, over time."""
    for k in "abc":
        for s, m in SIDES:
            u, r = lift[k + s], reach[k + s]
            c.turn(f"hip_{k}_{s}", y=-m * 17 * r, z=m * 19 * u)
            c.turn(f"knee_{k}_{s}", z=-m * 21 * u)
            c.turn(f"foot_{k}_{s}", z=-m * 9 * u)


def idle():
    """On the ground: it breathes, tastes the air and cannot keep its feet still."""
    c = Clip(rig, 2.4, FPS, True)
    stand(c)
    c.turn("head", x=4 * c.wave(1, .3), y=c.keys((0, 0), (.35, 0), (.45, 13), (1.1, 11), (1.2, -10), (1.9, -8), (2.05, 0), (2.4, 0)))
    zero = np.zeros(c.n)
    tap = lambda a: np.maximum(np.sin(np.pi * np.clip((c.t - a) / .16, 0, 1)), 0) * .5
    plant(c, {"al": tap(.55) + tap(.78), "bl": zero, "cl": tap(1.7), "ar": tap(1.35), "br": tap(2.0), "cr": zero}, {k + s: zero for k in "abc" for s in "lr"})
    jaws(c, 3 + 11 * np.exp(-((c.t - .95) / .06) ** 2) + 11 * np.exp(-((c.t - 1.12) / .06) ** 2))
    for s, m in SIDES:
        c.turn(f"ant_{s}", x=13 * c.wave(3, .2 * m), y=m * 11 * c.wave(2, .3 + .1 * m))
    return c


def crawl():
    """Three legs carry, three swing."""
    c = Clip(rig, .4, FPS, True)
    p = 2 * np.pi * c.t / c.length
    lift, reach = {}, {}
    for k, s, f in (("a", "l", 0), ("b", "r", .06), ("c", "l", .12), ("a", "r", .5), ("b", "l", .56), ("c", "r", .62)):
        w = p - 2 * np.pi * f
        lift[k + s], reach[k + s] = np.maximum(np.sin(w), 0), -np.cos(w)
    c.move("body", y=.009 * np.abs(np.sin(p)) - .014, x=.009 * np.sin(p))
    c.turn("body", x=2 * np.sin(2 * p), z=4.5 * np.sin(p), y=4 * np.cos(p))
    c.turn("head", y=-5 * np.cos(p), x=3 * np.sin(2 * p + .5))
    cases(c, .03)
    wings(c, 0, 0)
    tail(c, 6 + 5 * np.sin(2 * p), -13 * np.cos(p))
    plant(c, lift, reach)
    jaws(c, 6 + 5 * np.sin(p))
    feelers(c, 14 * np.sin(2 * p))
    return c


AIR = .34                                                                    # until it leaves the hole


def emerge():
    """Squeezes out of its hole, throws the cases open, shakes out its wings and is gone."""
    c = Clip(rig, .72, FPS)
    push = c.t * 2 * np.pi * 5.5
    out = c.keys((0, 1), (.20, 1), (AIR, 0), (.72, 0))                       # still in the hole
    leap = c.ring(AIR, 2.2, .3)
    c.turn("body", x=c.keys((0, 6), (.22, 2), (AIR, -30), (.50, 6), (.72, -7)) + 3 * np.sin(push) * out, z=8 * np.sin(push * .5) * out + 7 * leap, y=7 * np.sin(push * .5 + 1) * out)
    c.move("body", y=-.05 * out + .05 * leap)
    c.grow("body", 1 - .13 * out, 1 - .10 * out, 1 + .12 * out)
    c.turn("head", x=c.keys((0, -12), (AIR, 14), (.72, 5)), y=9 * np.sin(push * .5) * out)
    o = np.where(c.t >= .20, c.settle(.20, 5.0, .28, 0, 1), 0)
    beat = np.sin(2 * np.pi * BEAT * c.t - .6)
    cases(c, o, 1.1 * beat * np.clip(o, 0, 1))
    on = c.snap((0, 0), (.23, 0), (.33, 1), (.72, 1), power=2)
    wings(c, on, c.keys((0, 0), (.27, 0), (.38, 1.2), (.72, 1)), sweep=c.keys((0, 0), (.3, 26), (.46, -8), (.72, 0)))
    tail(c, c.keys((0, -11), (.24, -8), (AIR, 38), (.72, 13)), 11 * np.sin(push * .5) * out)
    kick = c.snap((0, 0), (AIR - .06, 0), (AIR + .04, 1), (.62, 0), (.72, 0))
    lift = {k + s: np.maximum(np.sin(push + np.pi * ((i + (m < 0)) % 2)), 0) * out for i, k in enumerate("abc") for s, m in SIDES}
    reach = {k + s: -np.cos(push + np.pi * ((i + (m < 0)) % 2)) * out for i, k in enumerate("abc") for s, m in SIDES}
    plant(c, lift, reach)
    legs(c, .75 * out + .34 * (1 - out), 13 * (1 - out) + 34 * kick, 0, 0, 30 * leap)
    jaws(c, 4 + 24 * c.keys((0, .3), (.12, 1), (.3, .5), (.72, 0)))
    feelers(c, 16 * np.sin(push) * out + 20 * leap, 24 * out)
    return c


CLIPS = {"idle": idle, "crawl": crawl, "emerge": emerge, "fly": fly, "dash": dash, "rear": rear, "dive": dive, "bite": bite, "hit": hit, "death": death, "land": land}


def solved():
    return {n: f().solved() for n, f in CLIPS.items()}
