"""The splits in the rock that Hellhounds come out of (Crevice in game/include/map_data.hpp).

Local space: the middle of the opening is the origin, on the ground, +Z leads out of it. The game walks the hound
along Z from 3 m inside to 2.2 m outside (kCreviceDepth, kCreviceOut in props.hpp): there the way has to be clear,
.7 m to either side and 1.3 m high. The back of the outcrop is meant to stand in a crag, a terrace wall or the shore.

An outcrop is one solid with one pocket cut into it that ends blind. What the cut made (the pocket's walls) and what was
there before stay two meshes with a hard edge between them, so the dark inside can't run out over the rock. How dark it is
in there is not painted by hand: every point gets as much light as it sees of the open.
"""
import math

import numpy as np
from kit_lib import *

PI = math.pi

rnd = np.random.default_rng
FOOT = -1.6                 # how far the rock goes on under the ground: the land behind may lie lower
DIP = np.array([.20, 1.0, .10]) / np.linalg.norm([.20, 1.0, .10])     # one bedding for the crag and for the walls inside it
BED = .42


def bedding(v, seed):
    """Which bed of the stone a point lies in, how far up in it, and how hard that bed is."""
    lay = (v @ DIP + (fbm(v, .35, seed) - .5) * .55) / BED
    at = np.floor(lay).astype(np.int64)
    return lay - at, hash3(np.stack((at,) * 3, 1), seed % 89)


def mass(masses, core, seed):
    """Boulders fused into one crag round a solid `core` (its half width and its top), so that there is no gap between them; joints split it from top to bottom, and its beds stand out unevenly."""
    r = rnd(seed)
    parts = [move(rock(seed + 1 + k, (w * 1.16, h * 1.16, d * 1.16), 10, 10 ** 6, .06), (x, y, z), (r.normal(0, .05), r.uniform(-.25, .25), r.normal(0, .05) + lean))
             for k, (x, y, z, w, h, d, lean) in enumerate(masses)]
    half, top = core
    parts.append(move(box(2 * half, top - FOOT, 4.3, .55, 3), (0, (top + FOOT) / 2, -2.2)))
    v, f = largest(remesh(join(*parts), .08))
    n = normals((v, f))
    step, hard = bedding(v, seed + 31)
    face = 1 - abs(n @ DIP)
    joint = smooth(.075, .0, abs(fbm(v * [1, .22, 1], .75, seed + 33) - .5)) * -.26
    push = (-.13 * smooth(.60, .95, step) - .30 * hard + joint) * face + (fbm(v, 1.2, seed + 35) - .5) * .24 + (fbm(v, 4.5, seed + 37) - .5) * .08
    # Where a bed lies open to the sky it has scaled off in plates.
    plate = fbm(v * [1, .3, 1], .55, seed + 39) * 5
    push -= .13 * smooth(.35, .65, plate - np.floor(plate)) * smooth(.6, .9, n[:, 1])
    return largest(remesh((v + n * push[:, None], f), .06))    # once more, so that no ledge runs through another


def along(outline, count):
    """`count` points at even distances along a closed outline."""
    p = np.array(outline + outline[:1], float)
    s = np.concatenate(([0], np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))))
    t = np.linspace(0, s[-1], count, endpoint=False)
    return np.stack([np.interp(t, s, p[:, k]) for k in range(2)], 1)


def pocket(outline, seed, bend, back):
    """The solid that is cut out: `outline` (x, y) in the opening, flared where it opens, its walls broken along the beds; it turns
    aside further in, narrows and closes at `back`."""
    ring = along(outline, 60)
    middle = np.array([0, ring[:, 1].min() * .5 + ring[:, 1].max() * .5])
    zs = np.concatenate((np.arange(2.8, .9, -.4), np.arange(.8, back, -.14), [back]))
    rows = []
    for z in zs:
        deep = np.clip(-z / -back, 0, 1)
        size = 1 + .16 * smooth(.0, 1.0, z) - .10 * smooth(.0, .6, deep) - .75 * smooth(.62, 1.0, deep) ** 2
        q = (ring - middle) * size + middle
        q[:, 1] = np.where(ring[:, 1] < 0, ring[:, 1], q[:, 1])
        p = np.column_stack((q[:, 0] + bend * deep ** 1.6, q[:, 1], np.full(len(q), z)))
        out = q - middle
        out /= np.linalg.norm(out, axis=1)[:, None]
        step, hard = bedding(p, seed + 31)
        side = abs(out[:, 0]) * (p[:, 1] > -.1)
        push = (.02 + .13 * hard - .05 * smooth(.6, .95, step)) * side + (fbm(p, 1.6, seed) - .42) * .22 + (fbm(p, 5, seed + 3) - .5) * .06
        p[:, :2] += out * push[:, None]
        rows.append(p)
    n = len(ring)
    v = np.concatenate(rows + [rows[0].mean(0)[None], rows[-1].mean(0)[None]])
    k, j = np.arange(n), (np.arange(n) + 1) % n
    f = []
    for i in range(len(rows) - 1):
        a, b = i * n, (i + 1) * n
        f += [np.stack((a + k, b + k, b + j), 1), np.stack((a + k, b + j, a + j), 1)]
    lo, hi, last = len(rows) * n, len(rows) * n + 1, (len(rows) - 1) * n
    f = np.concatenate(f + [np.stack((np.full(n, lo), k, j), 1), np.stack((np.full(n, hi), last + j, last + k), 1)])
    a, b, c = (v[f[:, i]] for i in range(3))
    return v, f if (a * np.cross(b, c)).sum() > 0 else f[:, ::-1]


def split(solid, tool):
    """Cuts `tool` out of `solid`: (the rock as it was, the walls of the hole)."""
    v, f = cut(solid, tool, crossing=True)
    v, f = largest((v, f[v[f].mean(1)[:, 1] > FOOT]))
    tree = BVHTree.FromPolygons(tool[0].tolist(), tool[1].tolist())
    on = np.array([(lambda hit: hit[3] is not None and hit[3] < 2e-4)(tree.find_nearest(Vector(q), .01)) for q in v])
    middles = v[f].mean(1)
    close = np.array([(lambda hit: hit[3] is not None and hit[3] < 2e-4)(tree.find_nearest(Vector(q), .01)) for q in middles])
    wall = on[f].all(1) & close
    assert wall.sum() > 1500 and (~wall).sum() > 4000, 'the cut went wrong: is the pocket crossing itself?'
    return (v, f[~wall]), (v, f[wall])


def rays(count, seed):
    d = rnd(seed).normal(0, 1, (count, 3))
    return d / np.linalg.norm(d, axis=1)[:, None]


class Light:
    """How much of the open a point sees past all of `meshes`: 1 on a wall outside, 0 where nothing reaches."""
    def __init__(self, *meshes):
        v, f = join(*meshes)
        self.tree = BVHTree.FromPolygons(v.tolist(), f.tolist())
        self.dirs = rays(160, 77)
        self.known = {}

    def at(self, p, n):
        key = tuple(np.round((*p, *n), 2))
        if key not in self.known:
            total = seen = 0.0
            o = Vector(p + n * .02)
            for d in self.dirs:
                c = d @ n
                if c <= .02:
                    continue
                total += c
                if d[1] < 0 and p[1] / -d[1] * d[2] + p[2] < .4:
                    continue                               # the ground in here
                if self.tree.ray_cast(o, Vector(d))[0] is None:
                    seen += c * (1.0 if d[1] > 0 else .45)  # the sky, or the ground outside
            self.known[key] = seen / total
        return self.known[key]

    def paint(self, back):
        """Colour factor for the walls and the floor of a pocket. A flat wall in the open sees .7 or so."""
        def paint(p, n):
            light = np.array([self.at(a, b) for a, b in zip(p, n)])
            light = np.clip(light / .62, 0, 1) ** 1.25 * smooth(back * .72, -.25, p[:, 2])
            return light[:, None] * np.ones(3), .12 * smooth(.6, .1, light)
        return paint


def weathered(seed):
    """Dirt in the joints and under the ledges, ash on what faces the sky (as crag_* in kit_details.py)."""
    def paint(p, n):
        _, hard = bedding(p, seed + 31)
        dirt = fbm(p, 1.1, seed + 41)
        ash = smooth(.45, .85, n[:, 1]) * smooth(.35, .6, dirt)
        tone = .97 + .12 * (hard - .5) + .18 * ash - .20 * smooth(.2, -.7, n[:, 1])
        warm = (fbm(p, .8, seed + 43) - .5) * .12
        return np.stack((tone + warm, tone, tone - warm), 1), .2 * smooth(.5, .0, p[:, 1])
    return paint


def sill(half, back, seed):
    """Trodden earth from in front of the opening to the back, a little over the ground so that no paving shows inside."""
    xs, zs = np.linspace(-half, half, 26), np.linspace(.75, back - .1, 34)
    x, z = np.meshgrid(xs, zs)
    p = np.column_stack((x.ravel(), np.zeros(x.size), z.ravel()))
    y = -.10 + .15 * smooth(.62, .12, p[:, 2] + (fbm(p, 1.6, seed) - .5) * .5) + .10 * smooth(.0, -1.6, p[:, 2])
    y += (fbm(p, 2.2, seed + 1) - .5) * .07 + (fbm(p, 7, seed + 2) - .5) * .03
    # Trodden down in the middle, banked up against the walls.
    p[:, 1] = y + .10 * smooth(.45, 1.0, abs(p[:, 0]) / half) * smooth(.4, -.2, p[:, 2])
    n = len(xs)
    i, k = np.meshgrid(np.arange(len(zs) - 1), np.arange(n - 1), indexing='ij')
    a = (i * n + k).ravel()
    return p, np.concatenate((np.stack((a, a + 1, a + n + 1), 1), np.stack((a, a + n + 1, a + n), 1)))


def closed(rock_, walls):
    """Nothing but the opening may lead into the pocket: from above, from the sides and from behind there is only rock to see."""
    v, f = join(rock_, walls)
    tree = BVHTree.FromPolygons(v.tolist(), f.tolist())
    a, b, c = (walls[0][walls[1][:, i]] for i in range(3))
    n = np.cross(b - a, c - a)
    n /= np.maximum(np.linalg.norm(n, axis=1), 1e-12)[:, None]
    middle = (a + b + c) / 3
    leaks = []
    for i in rnd(5).choice(np.flatnonzero((middle[:, 2] < -.6) & (middle[:, 1] > .05)), 500, replace=False):
        o = middle[i] + n[i] * .02
        for d in rays(40, int(i)):
            if d @ n[i] > .05 and d[1] > 0 and d[2] < .12 and tree.ray_cast(Vector(o), Vector(d))[0] is None:
                leaks.append((*o.round(2), *d.round(2)))
    assert not leaks, f'{len(leaks)} ways into the pocket that are not its opening: {leaks[:4]}'


def scraps(p, seed, spots):
    """What it dragged home and gnawed."""
    r = rnd(seed)
    for x, z in spots:
        long, a = r.uniform(.22, .42), r.uniform(0, math.pi)
        d = np.array([math.cos(a), 0, math.sin(a)]) * long / 2
        c = np.array([x, .035, z])
        p.add(tube([c - d * 1.1, c - d * .8, c, c + d * .8, c + d * 1.1], [.034, .024, .018, .024, .036], 7), 'bone', (.62, .58, .54), sharp=70)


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


def den(name, seed, masses, core, outline, bend, back, half, tris):
    p = Piece(name, reach=.7)
    tool = pocket(outline, seed + 60, bend, back)
    out, walls = split(decimate(mass(masses, core, seed), tris), tool)
    closed(out, walls)
    floor = sill(half + .75, back, seed + 70)
    dark = Light(out, walls).paint(back)
    p.add(out, 'rock', (1.0, 1.0, 1.02), sharp=34, paint=weathered(seed))
    p.add(walls, 'rock', (.92, .92, .94), sharp=40, paint=dark, ao=1.0)
    p.add(floor, 'mud', (.74, .74, .74), sharp=60, paint=dark, ao=1.0)
    lo, hi = out[0][out[1]].reshape(-1, 3).min(0), out[0][out[1]].reshape(-1, 3).max(0)
    print(' ', name, 'rock', len(out[1]), 'walls', len(walls[1]), lo.round(2), hi.round(2), flush=True)
    return p


def fallen(p, seed, spots):
    """Rocks that came down beside the opening, half sunk."""
    r = rnd(seed)
    for k, (x, z, s) in enumerate(spots):
        p.add(rock(seed + 1 + k, (s * 1.3, s * .85, s), 10, 220), 'rock', (.84, .84, .86), loc=(x, s * .16, z), rot=(0, r.uniform(0, 6), 0), sharp=32)


def cleft():
    """A buttress torn open along a joint: broad enough for a hound at the foot, running up into a crack."""
    #         x     y    z     w    h    d   lean
    masses = [(-2.0, .7, -1.45, 2.6, 4.9, 3.7, -.09), (2.1, .4, -1.55, 2.7, 4.0, 3.7, .12), (.15, 2.35, -2.4, 3.9, 2.2, 3.4, .05), (.0, .4, -3.6, 4.8, 4.6, 2.8, 0),
              (-.9, 2.95, -1.9, 2.7, 1.6, 2.9, -.14), (-2.65, -.25, -.8, 1.7, 2.2, 1.9, 0), (2.6, -.1, -1.0, 1.9, 2.6, 2.3, 0)]
    way = [(-.88, FOOT - .4), (.90, FOOT - .4), (.92, .35), (.80, .85), (.62, 1.35), (.52, 1.75), (.36, 2.2), (.30, 2.75), (.12, 2.55), (.02, 2.1), (-.26, 1.75), (-.52, 1.40), (-.78, .95), (-.95, .40)]
    p = den('crevice_0', 3100, masses, (2.0, 3.0), way, .7, -3.3, .95, 9000)
    fallen(p, 3180, ((-1.55, .55, .55), (-2.15, .75, .36), (1.62, .60, .50), (2.2, .65, .40), (1.32, .95, .22), (-1.28, 1.0, .20)))
    scraps(p, 950, ((-1.05, 1.1), (1.15, 1.2), (-1.5, 1.35), (1.7, 1.15), (-.95, 1.6), (.45, .15), (-.35, -.25)))
    carcass(p, 954, 1.62, 1.45, .7)
    return p


def trench():
    """A bank of rock with a thick bed heaved up out of it: under its edge a long low gap."""
    masses = [(-2.4, .35, -1.7, 2.6, 3.9, 3.9, 0), (2.45, .15, -1.7, 2.6, 3.3, 3.9, 0), (.1, 1.9, -1.95, 5.0, 1.5, 3.9, -.09), (-.5, 2.2, -2.5, 3.6, 1.5, 2.8, -.12), (1.1, 1.75, -3.0, 3.2, 1.6, 2.6, .05),
              (0, .25, -3.7, 5.2, 4.1, 2.6, 0), (-2.85, -.35, -.8, 1.6, 1.8, 1.9, 0), (2.85, -.35, -.8, 1.6, 1.6, 1.9, 0), (-2.45, 1.0, -1.5, 1.9, 2.2, 2.6, 0)]
    way = [(-1.34, FOOT - .4), (1.34, FOOT - .4), (1.42, .30), (1.28, .85), (.95, 1.18), (.45, 1.30), (-.05, 1.36), (-.60, 1.46), (-1.08, 1.34), (-1.36, .90), (-1.44, .35)]
    p = den('crevice_1', 3200, masses, (2.3, 2.0), way, -.5, -3.3, 1.4, 9000)
    fallen(p, 3280, ((-1.95, .60, .50), (-2.5, .75, .36), (2.0, .55, .52), (2.6, .7, .32), (-1.55, 1.0, .20), (1.6, 1.05, .24)))
    scraps(p, 951, ((1.2, 1.3), (-1.25, 1.4), (-.95, 1.15), (1.65, 1.4), (.95, 1.75), (.6, .1), (-.5, -.3)))
    carcass(p, 955, -1.75, 1.5, -.5)
    return p


def crevices():
    return [cleft(), trench()]
