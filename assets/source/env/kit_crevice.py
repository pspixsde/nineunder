"""The splits in the rock that Hellhounds come out of (Crevice in game/include/map_data.hpp).

Local space: the middle of the opening is the origin, on the ground, +Z leads out of it. The game walks the hound
along Z from 3 m inside to 2.2 m outside (kCreviceDepth, kCreviceOut in props.hpp): there the way has to be clear,
.7 m to either side and 1.3 m high. The back of the outcrop is meant to stand in a crag, a terrace wall or the shore.
"""
import math

import numpy as np
from kit_lib import *

PI = math.pi

rnd = np.random.default_rng
FLOOR = -.5


def hole(outline, seed, bend):
    """The solid cut out of the rock: `outline` (x, y) in the opening, narrower and turning aside further in."""
    r = rnd(seed)
    rings = []
    for z, size, aside in ((2.6, 1.10, 0.0), (.35, 1.02, 0.0), (-.5, .96, .0), (-1.7, .94, bend * .25), (-2.9, .86, bend)):
        rings.append([(x * size + aside + r.normal(0, .035), y * (size if y > 0 else 1) + r.normal(0, .035) * (y > 0), z + r.normal(0, .05)) for x, y in outline])
    n = len(outline)
    v = np.array([q for ring in rings for q in ring])
    f = [[0, k, k + 1] for k in range(1, n - 1)]
    last = (len(rings) - 1) * n
    f += [[last, last + k + 1, last + k] for k in range(1, n - 1)]
    for i in range(len(rings) - 1):
        for k in range(n):
            j = (k + 1) % n
            a, b = i * n, (i + 1) * n
            f += [[a + k, b + k, b + j], [a + k, b + j, a + j]]
    f = np.array(f)
    a, b, c = (v[f[:, i]] for i in range(3))
    return (v, f if (a * np.cross(b, c)).sum() > 0 else f[:, ::-1])


def outcrop(boulders, seed, tool, tris):
    """Boulders fused into one crag, split open, its faces broken up by tilted ledges like the den's bluff."""
    r = rnd(seed)
    parts = [move(rock(seed + 1 + k, (w * 1.12, h * 1.12, d * 1.12), 9, 10 ** 6, .07), (x, y, z), (r.normal(0, .06) + tilt, r.uniform(-.3, .3), r.normal(0, .06)))
             for k, (x, y, z, w, h, d, tilt) in enumerate(boulders)]
    v, f = remesh(cut(remesh(join(*parts), .11), tool), .07)
    n = normals((v, f))
    bed = v @ np.array([.22, 1.0, .12]) + (fbm(v, .4, seed + 31) - .5) * 1.0
    layer = bed / .55
    step = layer - np.floor(layer)
    hard = hash3(np.stack((np.floor(layer).astype(np.int64),) * 3, 1), 5)
    face = 1 - abs(n[:, 1])
    push = (-.15 * smooth(.62, 1.0, step) - .10 * hard) * face
    crack = smooth(.10, .0, abs(fbm(v * [1, .28, 1], .95, seed + 33) - .5)) * -.16
    push = push + crack * face + (fbm(v, 1.5, seed + 35) - .5) * .20 + (fbm(v, 5, seed + 37) - .5) * .07
    inside = (abs(v[:, 0]) < 1.3) & (v[:, 1] < 2.4) & (v[:, 2] < .1)
    push = np.where(inside, np.minimum(push, .03), push)      # the way keeps its width
    v, f = largest((v + n * push[:, None], f))
    v, f = largest((v, f[v[f].mean(1)[:, 1] > FLOOR + .05]))   # not what lies under the ground
    print('  outcrop', len(f), v.min(0).round(2), v.max(0).round(2), flush=True)
    assert len(f) > 20000, 'the cut went wrong: is the hole crossing itself?'
    return decimate((v, f), tris)


def paint_for(half, high, seed):
    """Pale ash outside; black from a hand's breadth in, so that nothing shows how deep it goes."""
    def paint(p, n):
        within = (abs(p[:, 0]) < half + .55) & (p[:, 1] < high + .35) & (p[:, 2] > -2.2)   # behind night() is the outside of its back
        # It begins to go dark on the lips already, and the deep of it is black: there is nothing to see in there.
        deep = p[:, 2] + (fbm(p, 3, seed) - .5) * .34
        light = np.where(within, smooth(-.62, .22, deep) ** 1.9 * (.62 + .38 * smooth(.1, .8, deep)), 1.0)
        # What crawls in and out has rubbed its char off on the lips.
        lip = within * smooth(.75, .1, abs(p[:, 2])) * smooth(high + .3, .2, p[:, 1])
        soot = smooth(.40, .62, fbm(p * [1, .5, 1], 4, seed + 1)) * lip * .55
        # Claws, dragged down both sides of the way in.
        rake = within * smooth(.62, .30, abs(p[:, 2] - .12)) * smooth(high * .85, high * .5, p[:, 1]) * smooth(half - .35, half - .1, abs(p[:, 0]))
        claw = rake * smooth(.80, .97, np.sin((p[:, 2] * .9 + p[:, 1] * .35 + fbm(p, 2, seed + 5) * .25) * 62)) * .55
        return (light * (1 - soot) * (1 - claw))[:, None] * np.ones(3), .3 * soot * (light > .5)
    return paint


def scraps(p, seed, spots):
    """What it dragged home and gnawed."""
    r = rnd(seed)
    for x, z in spots:
        long, a = r.uniform(.22, .42), r.uniform(0, math.pi)
        d = np.array([math.cos(a), 0, math.sin(a)]) * long / 2
        c = np.array([x, .035, z])
        p.add(tube([c - d * 1.1, c - d * .8, c, c + d * .8, c + d * 1.1], [.034, .024, .018, .024, .036], 7), 'bone', (.62, .58, .54), sharp=70)


def night(p, half, high):
    """Black ground that turns up into a black wall 2 m in: no light falls past it, and what comes out steps through it."""
    way = [(-.09, -.25), (.0, -.55), (.06, -.9), (.07, -1.35), (.12, -1.65), (.30, -1.85), (.8, -1.98), (high * .6, -2.02), (high, -2.0)]
    xs = np.linspace(-half, half, 7)
    v = np.array([(x, y + .02 * math.sin(x * 5 + z * 7), z) for y, z in way for x in xs])
    n = len(xs)
    f = np.array([t for i in range(len(way) - 1) for k in range(n - 1) for a in [i * n + k] for t in ([a, a + 1, a + n + 1], [a, a + n + 1, a + n])])
    p.add((v, f), 'rock', (0, 0, 0), ao=0)


def carcass(p, seed, x, z, yaw):
    """Half a rib cage, dragged as far as the door."""
    r = rnd(seed)
    way = np.array([math.sin(yaw), 0, math.cos(yaw)])
    side = np.array([way[2], 0, -way[0]])
    spine = [np.array([x, .07 + .02 * math.sin(k), z]) + way * (k * .11 - .4) for k in range(8)]
    p.add(tube(spine, [.03, .042, .036, .044, .036, .044, .036, .02], 7), 'bone', (.60, .55, .50), sharp=60)
    for k in range(1, 7):
        if r.random() < .15:
            continue
        long = .34 * math.sin((k + 1) / 8 * PI) + .08
        for s in (-1, 1):
            if s > 0 and k in (2, 5):
                continue
            path = [spine[k] + side * s * long * math.sin(t) * .8 + np.array([0, long * (1 - math.cos(t)) * .55, 0]) for t in np.linspace(.1, 2.0, 7)]
            p.add(tube(path, np.linspace(.016, .009, 7), 6), 'bone', (.60, .55, .50), sharp=60)


def cleft():
    """A crag torn open from the foot up: broad enough for a hound at the bottom, a crack at the top."""
    p = Piece('crevice_0', reach=.9)
    crag = [(-1.85, 1.0, -1.6, 2.6, 3.6, 3.2, 0), (1.85, .9, -1.65, 2.5, 3.2, 3.2, 0), (-1.0, 2.5, -1.55, 2.3, 2.2, 2.7, .1), (1.05, 2.3, -1.6, 2.2, 2.0, 2.7, .1), (0, 1.2, -3.5, 4.4, 3.4, 1.8, 0),
            (-2.75, .2, -.75, 1.4, 1.3, 1.5, 0), (2.8, .15, -.85, 1.5, 1.1, 1.6, 0)]
    tool = hole([(-.84, FLOOR - .3), (.86, FLOOR - .3), (.84, .55), (.66, 1.15), (.38, 1.6), (.24, 2.0), (.04, 2.4), (-.16, 2.0), (-.34, 1.6), (-.60, 1.15), (-.86, .60)], 901, .7)
    p.add(outcrop(crag, 910, tool, 9000), 'rock', (.80, .80, .82), paint=paint_for(.95, 2.3, 940), sharp=46)
    night(p, 1.15, 2.6)
    r = rnd(941)
    for k, (x, z, s) in enumerate(((-1.45, .15, .5), (-1.95, .45, .34), (1.5, .2, .46), (2.05, .5, .38), (1.25, .55, .22), (-1.2, .62, .2))):
        p.add(rock(942 + k, (s * 1.3, s * .8, s), 9, 160), 'rock', (.80, .80, .82), loc=(x, s * .2, z), rot=(0, r.uniform(0, 6), 0))
    scraps(p, 950, ((-1.05, .9), (1.15, 1.0), (-1.5, 1.15), (1.7, .95), (-.95, 1.5)))
    carcass(p, 954, 1.62, 1.25, .7)
    return p


def trench():
    """A slab heaved up out of the ground: under its edge a long low gap, black behind."""
    p = Piece('crevice_1', reach=.9)
    crag = [(-2.2, .55, -1.5, 1.9, 2.2, 3.0, 0), (2.25, .5, -1.6, 1.9, 2.0, 3.0, 0), (0, 1.95, -1.75, 5.2, 1.25, 3.6, -.13), (-.6, 2.35, -2.6, 3.6, 1.2, 2.4, -.13), (0, .9, -3.4, 4.6, 2.6, 1.7, 0),
            (-3.0, .1, -.7, 1.3, .9, 1.5, 0), (3.0, .1, -.8, 1.3, .9, 1.5, 0)]
    tool = hole([(-1.28, FLOOR - .3), (1.30, FLOOR - .3), (1.34, .5), (1.12, 1.08), (.55, 1.32), (.05, 1.26), (-.55, 1.40), (-1.10, 1.12), (-1.34, .55)], 902, -.5)
    p.add(outcrop(crag, 960, tool, 9000), 'rock', (.80, .80, .82), paint=paint_for(1.35, 1.35, 990), sharp=46)
    night(p, 1.5, 1.6)
    r = rnd(991)
    for k, (x, z, s) in enumerate(((-1.75, .35, .46), (-2.3, .55, .36), (1.8, .3, .52), (2.4, .5, .3), (-1.4, .75, .2), (1.45, .8, .24))):
        p.add(rock(992 + k, (s * 1.3, s * .8, s), 9, 160), 'rock', (.80, .80, .82), loc=(x, s * .2, z), rot=(0, r.uniform(0, 6), 0))
    scraps(p, 951, ((1.2, 1.1), (-1.25, 1.2), (-.95, .95), (1.65, 1.2), (.95, 1.55)))
    carcass(p, 955, -1.75, 1.3, -.5)
    return p


def crevices():
    return [cleft(), trench()]
