"""What stands along the way through Arena I (LORE.md): the old ferry, the Weighing Court's scales and drawbridge, the
toll chains and what they are anchored in, statues, ramparts, the ribs of something large, and the Collectors' coffins.

Same conventions as kit.py. The sizes the game relies on are the colliders in game/src/prop_shapes.cpp; the drawbridge
and the stone bridge must be as long and wide as the "bridge" ground in assets/maps/arena_i.json.
"""
import math

import numpy as np
from kit_breakables import INK, IRON, Thing, puddle, skull
from kit_den import chain, courses, link, ring
from kit_lib import *

PI = math.pi
STONE = (.90, .89, .86)
WOOD = (.60, .55, .50)
RUST = (.66, .55, .47)
BONE = (.66, .62, .57)
rnd = np.random.default_rng


# ---- Shapes ---------------------------------------------------------------------------------------------

def loft(rows):
    """A closed solid through equal loops of points (rows x points x 3), whichever way they run."""
    rows = np.asarray(rows, float)
    m, n = rows.shape[:2]
    v = np.concatenate((rows.reshape(-1, 3), [rows[0].mean(0)], [rows[-1].mean(0)]))
    k = np.arange(n)
    k2 = (k + 1) % n
    f = []
    for i in range(m - 1):
        b, t = i * n, (i + 1) * n
        f += [np.stack((b + k, b + k2, t + k2), 1), np.stack((b + k, t + k2, t + k), 1)]
    f += [np.stack((np.full(n, m * n), k2, k), 1), np.stack((np.full(n, m * n + 1), (m - 1) * n + k, (m - 1) * n + k2), 1)]
    f = np.concatenate(f)
    a, b, c = (v[f[:, i]] for i in range(3))
    return v, f if (a * np.cross(b, c)).sum() > 0 else f[:, ::-1]


def smooth_path(points, n):
    """`n` points along a Catmull-Rom curve."""
    p = np.asarray(points, float)
    q = np.concatenate((2 * p[:1] - p[1:2], p, 2 * p[-1:] - p[-2:-1]))
    out = []
    for i in range(1, len(q) - 2):
        a, b, c, d = q[i - 1:i + 3]
        for t in np.linspace(0, 1, 16, endpoint=False):
            out.append(.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    out = np.array(out + [p[-1]])
    s = np.concatenate(([0], np.cumsum(np.linalg.norm(np.diff(out, axis=0), axis=1))))
    return np.stack([np.interp(np.linspace(0, s[-1], n), s, out[:, k]) for k in range(3)], 1)


def board(sx, sy, sz, seed, warp=.012):
    """A sawn plank that has lain in the wet: long side along Z, softly bowed, its ends chewed."""
    cuts = max(2, int(sz / .5))
    z = np.linspace(-sz / 2, sz / 2, cuts + 1)
    b = min(sx, sy) * .14
    loop = np.array([(-sx / 2 + b, -sy / 2), (sx / 2 - b, -sy / 2), (sx / 2, -sy / 2 + b), (sx / 2, sy / 2 - b), (sx / 2 - b, sy / 2), (-sx / 2 + b, sy / 2), (-sx / 2, sy / 2 - b), (-sx / 2, -sy / 2 + b)])
    r = rnd(seed)
    bow, wave = r.normal(0, warp, 2), r.uniform(0, 6, 2)
    rows = []
    for k, q in enumerate(z):
        u = q / sz * 2
        shift = bow * (1 - u * u) + warp * .35 * np.sin(q * 2.1 + wave)
        ragged = r.uniform(-.05, .05, 8) if k in (0, cuts) else np.zeros(8)
        rows.append(np.column_stack((loop + shift, np.full(8, q) + ragged)))
    return loft(rows)


def timber(rows):
    """loft(), with texture coordinates whose fibres run along it: (mesh, uv in metres per triangle corner)."""
    rows = np.asarray(rows, float)
    m, n = rows.shape[:2]
    v, f = loft(rows)
    along = np.concatenate(([0], np.cumsum(np.linalg.norm(np.diff(rows.mean(1), axis=0), axis=1))))
    ring_ = np.concatenate((rows, rows[:, :1]), 1)
    around = np.concatenate((np.zeros((m, 1)), np.cumsum(np.linalg.norm(np.diff(ring_, axis=1), axis=2), 1)), 1)
    c = f.reshape(-1)
    row, col = np.minimum(c // n, m - 1), c % n
    first = ((col.reshape(-1, 3) == 0) & (col.reshape(-1, 3).max(1) == n - 1)[:, None] & (n > 2)).reshape(-1)   # where the seam closes
    uv = np.stack((around[row, np.where(first, n, col)], along[row]), 1)
    end = np.repeat((f >= m * n).any(1), 3)                       # sawn or broken across: the fibres' ends
    uv[end] = v[c[end]][:, [0, 1]] + v[c[end]][:, [2, 2]] * .5
    return (v, f), uv


def beam(path, w, h, up=(0, 1, 0), bevel=.16, ragged=(0, 0), seed=0):
    """A squared timber along `path`: `w` across, `h` along `up` (both may change on the way). `ragged`: metres its first and last
    end are splintered."""
    path = np.asarray(path, float)
    n = len(path)
    w, h = np.broadcast_to(w, n), np.broadcast_to(h, n)
    up = np.broadcast_to(np.asarray(up, float), (n, 3))
    d = np.gradient(path, axis=0)
    d /= np.linalg.norm(d, axis=1)[:, None]
    side = np.cross(up, d)
    side /= np.linalg.norm(side, axis=1)[:, None]
    top = np.cross(d, side)
    b = bevel
    loop = [(-1 + b, -1), (-.3, -1), (.3, -1), (1 - b, -1), (1, -1 + b), (1, 1 - b), (1 - b, 1), (.3, 1), (-.3, 1), (-1 + b, 1), (-1, 1 - b), (-1, -1 + b)]
    r = rnd(seed)
    rows = []
    for i in range(n):
        s = min(w[i], h[i]) / np.array([w[i], h[i]])                # the bevel is as wide on both sides
        q = np.array([(math.copysign(1 - (1 - abs(x)) * (s[0] if abs(x) > .5 else 1), x), math.copysign(1 - (1 - abs(y)) * s[1], y)) for x, y in loop])
        push = np.zeros(len(loop))
        for e, k in ((0, 0), (1, n - 1)):
            if i == k and ragged[e]:
                t = r.uniform(-1, 0, 6)                            # top and bottom splinter alike
                push = np.array([t[0], t[1], t[2], t[3], t[4], t[4], t[3], t[2], t[1], t[0], t[5], t[5]]) * ragged[e] * (1 if e else -1)
        rows.append(path[i] + side[i] * (q[:, :1] * w[i] / 2) + top[i] * (q[:, 1:] * h[i] / 2) + d[i] * push[:, None])
    return timber(rows)


def plank(w, h, length, seed, broken=(0, 0), warp=.010):
    """A sawn board along Z, `h` thick: a little bowed, its edges worn hollow here and there, its ends chewed or broken off."""
    r = rnd(seed)
    n = max(4, int(length / .16) + 1)
    z = np.linspace(-length / 2, length / 2, n)
    u = z / length * 2
    bow = r.normal(0, warp, 2)
    path = np.stack((bow[0] * (1 - u * u), bow[1] * (1 - u * u) + .3 * warp * np.sin(z * 2.3 + r.uniform(0, 6)), z), 1)
    wide = w * (1 - .16 * smooth(.62, .85, fbm(np.stack((z, 0 * z, 0 * z + seed), 1), 2.7, seed)))
    return beam(path, wide, h, ragged=tuple(max(b, .015) for b in broken), seed=seed)


class Placed:
    """Adds parts to a piece in a frame of their own: `q` in it stands at `turn @ q + loc`."""

    def __init__(self, piece, turn, loc):
        self.piece, self.turn, self.loc, self.solids = piece, np.asarray(turn, float), np.asarray(loc, float), []

    def at(self, q):
        return self.turn @ np.asarray(q, float) + self.loc

    def add(self, m, mat, tint, loc=(0, 0, 0), rot=(0, 0, 0), uv='box', sharp=34, seed=0):
        if isinstance(m[1], np.ndarray) and isinstance(m[0], tuple):   # from timber()
            m, uv = m
        turn = self.turn @ (rot if isinstance(rot, np.ndarray) else euler(rot))
        at = self.at(loc)
        shift = tuple(rnd(seed).uniform(0, 1, 2)) if seed else None
        self.piece.add(m, mat, tint, loc=at, rot=turn, uv=uv, sharp=sharp, shift=shift, paint=lambda p, n: weathered(p @ turn.T + at, n @ turn.T))
        self.solids.append((m[0] @ turn.T + at, m[1]))

    def nail(self, at, n, r=.014):
        a, n = np.asarray(at, float), np.asarray(n, float)
        self.add(rod(a - n * .008, a + n * .007, r, 6, r * .55), 'iron', RUST, sharp=20)


def stand(points, low):
    """How a stiff thing comes to rest on three feet: roll, pitch and height that bring the lowest of each set of `points` to `low`."""
    x = np.array([0., 0., 0.])

    def miss(x):
        turn = euler((x[1], 0, x[0]))
        return np.array([(np.asarray(q, float) @ turn.T)[:, 1].min() + x[2] - y for q, y in zip(points, low)])
    for _ in range(40):
        e = miss(x)
        slope = np.stack([(miss(x + d) - e) / 1e-4 for d in np.eye(3) * 1e-4], 1)
        x = x - np.linalg.solve(slope, e)
    assert abs(miss(x)).max() < 1e-4
    return euler((x[1], 0, x[0])), np.array([0, x[2], 0])


def weathered(p, n):
    """Ink soaks up into what stands in it, and runs down what it was spilt over."""
    run = smooth(.60, .74, fbm(p * [1, .13, 1], 2.6, 911)) * smooth(.85, .3, abs(n[:, 1]))
    foot = smooth(.7, .0, p[:, 1] + (fbm(p, 1.7, 912) - .5) * .9)
    s = np.maximum(run * .55, foot * .5)
    return (1 - s)[:, None] * np.ones(3), run * .35 + foot * .25


def bone_paint(p, n):
    crack = smooth(.05, .0, abs(fbm(p * [1.6, .5, 1.6], 2.2, 921) - .5))
    foot = smooth(1.6, .0, p[:, 1] + (fbm(p, 1.1, 922) - .5) * 1.6)
    s = np.maximum(crack * .55, foot * .75)
    return 1 - s[:, None] * (1 - np.array(INK) * 5), foot * .4


# ---- Ramparts: what stood here before anybody stopped counting ----------------------------------------------

def rampart(name, length, height, seed, top, depth=1.15, pier=None):
    p = Piece(name, reach=1.2)
    r = rnd(seed)
    solids = courses(length, height, depth, seed, top)
    if pier is not None:
        solids += [move(m, (pier, 0, 0)) for m in courses(1.7, height + 1.1, 1.75, seed + 1, lambda x: height + 1.1)]
    for k, m in enumerate(solids):
        c = (m[0].min(0) + m[0].max(0)) / 2
        b = wear((m[0] - c, m[1]), seed * 7 + k, .06, chips=6, chip=.22, rough=.012, tris=230)
        p.add(b, 'limestone', tuple(np.array(STONE) * r.uniform(.78, 1.03)), loc=c, shift=(r.random(), r.random()), paint=None)
    for k in range(5):
        s = r.uniform(.35, .75)
        p.add(wear(box(s * 1.4, s * .8, s), seed * 11 + k, .05, chips=6, chip=.18, tris=170), 'limestone', tuple(np.array(STONE) * .9),
              loc=(r.uniform(-length / 2, length / 2), s * .2, r.choice([-1, 1]) * r.uniform(.85, 1.35)), rot=(r.normal(0, .25), r.uniform(0, 6), r.normal(0, .25)))
    return p


def ramparts():
    return [rampart('rampart_0', 7.0, 4.0, 1001, lambda x: 3.7 - .30 * abs(x + 1.2) - .5 * (math.sin(x * 2.3) > .4)),
            rampart('rampart_1', 4.6, 2.6, 1002, lambda x: 2.5 - .55 * (x + 1.8) * .7),
            rampart('rampart_2', 4.2, 3.0, 1003, lambda x: 2.9 - .45 * (x + 2.1), pier=-1.7)]


# ---- Statues: those who were to call the souls on ------------------------------------------------------------

def figure(seed):
    """A hooded clerk, bowed over the slab it counts on. Its feet are at y = 0, it stands 4.3 m."""
    def folds(a, r, y):
        deep = .085 * (1 - .55 * y / 3.6)
        return r * (1 + deep * np.sin(a * 11 + 1.1 * math.sin(y * 1.4)) + deep * .55 * np.sin(a * 6 + y * .8 + 1)) * np.where(np.sin(a) > 0, 1.0, .94)
    robe = lathe([(.98, -.1), (1.02, .12), (.90, .7), (.78, 1.4), (.70, 2.1), (.70, 2.7), (.74, 3.15), (.66, 3.45), (.40, 3.72), (.22, 3.9)], 132, folds)
    robe = robe[0] * [1, 1, .80], robe[1]
    lean = robe[0].copy()
    lean[:, 2] += .055 * np.maximum(lean[:, 1] - 1.6, 0) ** 1.7
    hood = move(ball(.46, 4, (.86, 1.12, 1.02)), (0, 3.92, .30), (.34, 0, 0))
    peak = tube(smooth_path([(0, 4.30, .22), (0, 4.36, -.06), (0, 4.10, -.36), (0, 3.6, -.42)], 9), [.20, .22, .17, .15, .13, .12, .1, .08, .05], 10)
    parts = [(lean, robe[1]), hood, peak]
    for s in (-1, 1):
        parts.append(tube(smooth_path([(s * .52, 3.42, .16), (s * .80, 2.86, .32), (s * .74, 2.42, .74), (s * .36, 2.46, 1.10)], 12), np.interp(np.arange(12), [0, 5, 9, 11], [.30, .27, .31, .24]), 14))
        parts.append(tube(smooth_path([(s * .72, 2.36, .82), (s * .66, 1.95, .86), (s * .60, 1.55, .80)], 7), [.25, .22, .19, .16, .12, .09, .05], 10))   # the sleeve's hanging end
        for k in range(4):
            parts.append(tube([(s * (.34 - k * .02), 2.50 - k * .055, 1.16), (s * (.20 - k * .02), 2.47 - k * .06, 1.30), (s * .10, 2.42 - k * .06, 1.31)], [.05, .045, .03], 7))
    slab = move(box(1.02, 1.30, .13, .02), (0, 2.62, 1.20), (-.42, 0, 0))
    face = move(ball(.33, 3, (.86, 1.10, 1.0)), (0, 3.82, .62), (.34, 0, 0))
    return cut(remesh(join(*parts), .045), remesh(face, .05)), slab


def plinth(p, seed, tint):
    p.add(wear(join(box(2.5, .34, 2.3, .03), move(box(2.1, .62, 1.9, .03), (0, .46, 0)), move(box(2.3, .16, 2.1, .03), (0, .84, 0))), seed, .05, chips=22, chip=.24, tris=2600),
          'limestone', tint, loc=(0, .17, 0), paint=weathered)


HEAD_LIES, HEAD_TURN = 0, .6             # which of its steady sides the fallen head came to lie on


def statues():
    out = []
    body, slab = figure(1100)
    for k in range(2):
        p = Piece(f'statue_{k}', reach=1.4)
        plinth(p, 1110 + k, (.80, .79, .76))
        if k == 0:
            whole = wear(join(body, slab), 1120, .042, chips=16, chip=.22, rough=.009, edge=.5, tris=13000, rounds=4)
            p.add(whole, 'limestone', (.86, .85, .82), loc=(0, 1.08, 0), sharp=46, paint=weathered)
        else:
            snapped = lambda x, z: 2.05 + .42 * x - .25 * z
            stump = largest(wear(body, 1130, .042, chips=14, chip=.24, rough=.010, edge=.5, tris=8000, rounds=4, broken=snapped))    # no arm left in the air
            p.add(stump, 'limestone', (.84, .83, .80), loc=(0, 1.08, 0), sharp=46, paint=weathered)
            v, f = remesh(body, .05)
            head = largest(cut((v, f), move(box(6, 8, 6), (0, -.62, 0), (.1, 0, .2))))
            c = (head[0].min(0) + head[0].max(0)) / 2
            head = wear((head[0] - c, head[1]), 1131, .045, chips=12, chip=.2, rough=.01, edge=.5, tris=4200, rounds=4)
            q = euler((0, HEAD_TURN, 0)) @ resting(head)[HEAD_LIES]
            low = (head[0] @ q.T)[:, 1].min()
            p.add(head, 'limestone', (.86, .85, .82), loc=(1.5, -low - .07, 1.75), rot=q, sharp=46)
            half = wear(box(.95, .8, .14, .02), 1132, .035, chips=12, chip=.2, tris=900, broken=lambda x, z: .18 + .5 * x)
            p.add(half, 'limestone', (.80, .79, .76), loc=(-1.35, .16, 1.55), rot=(-1.35, .5, .1))
        out.append(p)
    return out


# ---- The scales ------------------------------------------------------------------------------------------

BEAM, BEAM_Y, TILT = 4.3, 7.6, .20       # half its length, where it turns, how far the heavier side has sunk
ROPE = 5.45


def scales():
    p = Piece('scales', reach=1.6)
    r = rnd(1200)
    for k, (rad, y, h) in enumerate(((2.7, 0, .36), (2.05, .36, .40), (1.45, .76, .46))):   # steps, eight-sided
        m = lathe([(rad - .03, -.1 if k == 0 else 0), (rad, .04), (rad, h - .04), (rad - .03, h)], 8)
        p.add(wear(m, 1210 + k, .07, chips=26, chip=.32, rough=.012, tris=2200), 'limestone', tuple(np.array((.80, .79, .76)) * r.uniform(.92, 1.03)), loc=(0, y, 0), rot=(0, PI / 8, 0), paint=weathered)
    y = 1.2
    w = .62
    while y < 6.7:                                                                       # the post, drum on drum
        h = min(r.uniform(1.1, 1.5), 6.75 - y)
        m = lathe([(w - .02, 0), (w, .03), (w - .035, h - .03), (w - .055, h)], 8)
        p.add(wear(m, 1220 + int(y * 10), .045, chips=10, chip=.2, tris=900), 'limestone', tuple(np.array(STONE) * r.uniform(.86, 1.0)), loc=(r.normal(0, .012), y, r.normal(0, .012)), rot=(0, PI / 8 + r.normal(0, .03), 0))
        y += h
        w -= .035
    p.add(lathe([(.50, 6.72), (.64, 6.80), (.64, 6.95), (.40, 7.02)], 24), 'iron', RUST, sharp=40)
    for s in (-1, 1):                                                                     # the fork the beam turns in
        p.add(tube(smooth_path([(0, 6.95, s * .12), (0, 7.25, s * .42), (0, 7.62, s * .40), (0, 8.0, s * .30)], 9), .085, 8), 'iron', IRON, sharp=60)
    p.add(rod((0, BEAM_Y, -.56), (0, BEAM_Y, .56), .10, 12), 'iron', IRON, sharp=60)
    p.add(tube(smooth_path([(0, 7.0, 0), (0, 8.4, 0), (0, 9.3, 0)], 6), [.07, .07, .06, .05, .04, .02], 8), 'iron', IRON, sharp=60)   # the pointer, straight up: nobody reads it
    tilt = np.array(Matrix.Rotation(TILT, 3, 'Z'))
    arm = smooth_path([(-BEAM, .16, 0), (-BEAM * .55, .10, 0), (0, 0, 0), (BEAM * .55, .10, 0), (BEAM, .16, 0)], 21)
    p.add(tube(arm, np.interp(np.arange(21), [0, 10, 20], [.09, .20, .09]), 10), 'iron', RUST, loc=(0, BEAM_Y, 0), rot=tilt, sharp=60)
    p.add(tube(smooth_path([(-BEAM * .8, .18, 0), (-1.5, .72, 0), (0, .92, 0), (1.5, .72, 0), (BEAM * .8, .18, 0)], 17), .05, 7), 'iron', IRON, loc=(0, BEAM_Y, 0), rot=tilt, sharp=60)
    for x in (-2.1, -1.1, 1.1, 2.1):
        p.add(rod((x, .08, 0), (x, .62 + .12 * (abs(x) < 1.5), 0), .04, 6), 'iron', IRON, loc=(0, BEAM_Y, 0), rot=tilt, sharp=60)
    for s in (-1, 1):
        end = tilt @ np.array([s * BEAM, .10, 0]) + [0, BEAM_Y, 0]
        ring(p, tuple(end - [0, .02, .05]), .18)
        pan = end - [0, ROPE, 0]
        dish = [(.06, -.30), (.55, -.27), (1.0, -.15), (1.26, .06), (1.32, .10), (1.32, .15), (1.24, .14), (.96, -.07), (.52, -.19), (.04, -.22)]
        p.add(lathe(dish, 44), 'iron', RUST, loc=pan, rot=(s * .03, .3, -.05), sharp=50)
        for k in range(3):
            a = k * 2 * PI / 3 + (.4 if s < 0 else 1.1)
            chain(p, end - [0, .34, 0], pan + [math.cos(a) * 1.26, .10, math.sin(a) * 1.26], .0, .24, 1240 + k + s * 5, .034)
        if s < 0:                                                                         # what was weighed last, and never taken off
            for k in range(9):
                a, d = k * 2.4, .25 + .09 * k
                size = r.uniform(.42, .7)
                if k % 3 == 0:
                    m = skull(1250 + k)
                    p.add((m[0] * 1.25, m[1]), 'bone', BONE, loc=pan + [math.cos(a + 1) * .62, .02, math.sin(a + 1) * .62], rot=(r.normal(0, .3), a, r.normal(0, .3)))
                p.add(rock(1260 + k, (size * 1.2, size * .8, size), 9, 180), 'rock', (.80, .80, .82), loc=pan + [math.cos(a) * d, .0 + .24 * max(0, 1 - d), math.sin(a) * d], rot=(r.normal(0, .4), a, 0))
    return [p]


# ---- The drawbridge ---------------------------------------------------------------------------------------

SPAN, WIDE = 17.2, 6.4       # as the ground piece


def bridges():
    p = Piece('bridge_leaf', ground=False, reach=1.0)      # hinge at the origin, the deck's top at y = 0, lying toward +Z
    r = rnd(1300)
    n = 9
    for k in range(n):
        w = WIDE / n
        z = 0.0
        end = SPAN - (0, .34, .08, .52, .15, 0, .42, .10, .27)[k]   # rotted back, none as far as the next
        while z < end - .1:                                # planks in lengths that do not line up
            long = min(r.uniform(3.6, 6.2), end - z)
            if end - z - long < 1.2:
                long = end - z
            t = r.uniform(.62, 1.0)
            p.add(board(w - .035, .16, long - .03, 1310 + k * 9 + int(z), .006), 'wood', tuple(np.array(WOOD) * t), loc=(-WIDE / 2 + (k + .5) * w, -.085 + r.normal(0, .006), z + long / 2), shift=(r.random(), r.random()))
            z += long
    for k in range(8):
        z = .5 + k * (SPAN - 1.0) / 7
        p.add(board(.30, .34, WIDE + .2, 1390 + k, .008), 'wood', tuple(np.array(WOOD) * .72), loc=(0, -.34, z), rot=(0, PI / 2, 0))
        p.add(box(WIDE + .1, .035, .20, .008), 'iron', IRON, loc=(0, .008, z))
        for x in np.linspace(-WIDE / 2 + .25, WIDE / 2 - .25, 9):
            p.add(move(ball(.055, 1, (1, .55, 1)), (x, .03, z)), 'iron', IRON)
    for s in (-1, 1):
        p.add(board(.34, .42, SPAN, 1400 + s, .01), 'wood', tuple(np.array(WOOD) * .80), loc=(s * (WIDE / 2 + .10), -.14, SPAN / 2))
        for z in (SPAN * .64, SPAN - .5):
            ring(p, (s * (WIDE / 2 + .10), .32, z), .30)
    p.add(rod((-WIDE / 2 - 1.0, -.22, 0), (WIDE / 2 + 1.0, -.22, 0), .20, 12), 'iron', RUST, sharp=60)

    q = Piece('bridge_1', ground=False, reach=1.6)         # the road's stone bridge: 15 m along Z, 5 m wide
    long, wide = 15.4, 5.0
    body = move(box(wide - .1, 5.0, long, .06), (0, -2.75, 0))
    vault = [move(lathe([(rad, -4), (rad, 4)], 40), (0, -3.6, z), (0, 0, PI / 2)) for z, rad in ((-3.7, 2.55), (3.3, 2.8))]
    stone = wear(cut(remesh(body, .13), *vault), 1420, .11, chips=60, chip=.5, rough=.03, tris=9000)
    q.add(stone, 'rubble', (.72, .71, .69), sharp=40)
    for z, rad in ((-3.7, 2.55), (3.3, 2.8)):              # the ring of stones each arch stands on
        for s in (-1, 1):
            for k in range(13):
                a = (k + .5) / 13 * PI
                q.add(wear(box(.62, .30, rad * PI / 13 - .03, .02), 1430 + k + int(z * 10) + s * 50, .05, chips=4, chip=.16, tris=130), 'limestone', tuple(np.array(STONE) * r.uniform(.75, .95)),
                      loc=(s * (wide / 2 - .16), -3.6 + math.sin(a) * (rad + .02), z + math.cos(a) * (rad + .02)), rot=(-a + PI / 2, 0, 0))
    z = -long / 2
    row = 0
    while z < long / 2 - .1:
        d = min(r.uniform(.8, 1.2), long / 2 - z)
        x = -wide / 2
        while x < wide / 2 - .1:
            w = min(r.uniform(.9, 1.6), wide / 2 - x)
            if wide / 2 - x - w < .4:
                w = wide / 2 - x
            q.add(wear(box(w - .03, .30, d - .03, .025), 1500 + row * 9 + int((x + 3) * 2), .05, chips=5, chip=.2, tris=140), 'slate', tuple(np.array((.90, .90, .90)) * r.uniform(.74, 1.05)),
                  loc=(x + w / 2, -.145 + r.uniform(-.014, .008), z + d / 2), rot=(r.normal(0, .006), 0, r.normal(0, .006)))
            x += w
        z += d
        row += 1
    for s in (-1, 1):                                      # what is left of its parapet
        z = -long / 2 + .1
        while z < long / 2 - .6:
            d = r.uniform(1.0, 1.7)
            if r.random() < .72 and z + d < long / 2:
                h = r.uniform(.42, .72)
                q.add(wear(box(.42, h, d - .05, .03), 1600 + int(z * 10) + s, .045, chips=10, chip=.26, tris=260), 'limestone', tuple(np.array(STONE) * r.uniform(.8, 1.0)), loc=(s * (wide / 2 - .20), h / 2 - .02, z + d / 2), rot=(0, r.normal(0, .03), 0))
            z += d
    return [p, q]


def pylon():
    """The tower beside the bridge, and the drum on its head that the toll chain is laid round. Front +Z, 10.55 m of stone. The game turns the
    drum about its axle; the sizes it relies on (top of the stone, height and radius of the groove) are in game/include/bridge_chain.hpp."""
    p = Piece('pylon', reach=1.6)
    r = rnd(1700)
    y, row = -.3, 0
    while y < 9.6:
        h = r.uniform(.72, .95)
        w = 2.7 - .055 * y
        split = r.uniform(-.35, .35)
        for s in (-1, 1):
            a = w / 2 - s * split
            axis = row % 2
            size = (a - .02, h - .02, w - .02) if axis == 0 else (w - .02, h - .02, a - .02)
            at = s * (w / 2 - a / 2)
            p.add(wear(box(*size, .03), 1710 + row * 2 + (s > 0), .065, chips=9, chip=.28, rough=.012, tris=420), 'limestone', tuple(np.array(STONE) * r.uniform(.76, 1.0)),
                  loc=(at if axis == 0 else 0, y + h / 2, 0 if axis == 0 else at), rot=(0, r.normal(0, .010), 0), shift=(r.random(), r.random()), paint=weathered)
        y += h
        row += 1
    p.add(wear(box(2.24, 10.55 - y + .02, 2.24, .05), 1780, .05, chips=16, chip=.26, rough=.010, tris=900), 'limestone', (.84, .83, .80), loc=(0, (y + 10.55) / 2, 0), paint=weathered)
    p.add(wear(lathe([(.62, 0), (.62, .16), (.40, .24), (.30, .30)], 14), 1782, .02, tris=500), 'iron', IRON, loc=(0, 10.54, 0), sharp=40)
    p.add(rod((0, 10.6, 0), (0, 13.62, 0), .13, 12), 'iron', IRON, sharp=60)
    p.add(lathe([(.13, 0), (.24, .02), (.24, .12), (.10, .22)], 10), 'iron', RUST, loc=(0, 13.42, 0), sharp=40)
    for q in (.62, .62 + PI):                              # two pawls on their posts, that hold it by its teeth
        turn = euler((0, q, 0))
        at = lambda v: turn @ np.array(v, float)
        p.add(rod(at((.86, 10.5, .62)), at((.86, 11.22, .62)), .085, 9), 'iron', RUST, sharp=60)
        p.add(box(.20, .13, .78, .02), 'iron', IRON, loc=at((.86, 11.08, .27)), rot=turn @ euler((0, .10, 0)))
        p.add(rod(at((.86, 11.16, .62)), at((.86, 11.27, .62)), .13, 9), 'iron', IRON, sharp=60)
    d = Piece('pylon_drum', ground=False, reach=.5)
    teeth = []
    for k in range(12):                                    # its ratchet
        a0, a1 = k * PI / 6, (k + 1) * PI / 6
        teeth += [(a0, .66), (a0 + .06, .82), (a1 - .06, .70)]
    loop = np.array([(math.cos(q) * t, math.sin(q) * t) for q, t in teeth])
    d.add(loft([np.column_stack((loop[:, 0], np.full(len(loop), h), loop[:, 1])) for h in (11.00, 11.16)]), 'iron', IRON, sharp=30)
    d.add(lathe([(.46, 11.10), (.50, 11.14), (.50, 11.50), (.86, 11.60), (.90, 11.66), (.86, 11.72), (.60, 11.80), (.54, 11.92), (.52, 12.30), (.54, 12.66), (.66, 12.80),
                 (1.12, 12.90), (1.18, 12.97), (1.12, 13.04), (.70, 13.10), (.70, 13.36), (.62, 13.44), (.14, 13.46)], 28), 'iron', RUST, sharp=34)
    for k in range(6):                                     # ribs the links catch on
        q = k * PI / 3
        d.add(box(.13, .80, .16, .025), 'iron', IRON, loc=(math.sin(q) * .54, 12.30, math.cos(q) * .54), rot=(0, q, 0))
    for k in range(4):                                     # what is left of the bars it was turned with
        q = k * PI / 2 + .3
        w = np.array([math.sin(q), 0, math.cos(q)])
        far = (1.75, 1.05, 1.95, .95)[k]
        d.add(beam([w * t + [0, 13.23, 0] for t in np.linspace(.3, far, 5)], .17, .15, ragged=(0, .16), seed=1790 + k)[0], 'wood', WOOD)
        d.add(box(.26, .24, .10, .015), 'iron', IRON, loc=w * .74 + [0, 13.23, 0], rot=(0, q, 0))
    for s in (-1, 1):                                      # iron bands
        for yy in (2.6, 6.4):
            w = 2.7 - .055 * yy + .07
            p.add(box(w, .16, .06, .01), 'iron', IRON, loc=(0, yy, s * w / 2))
            p.add(box(.06, .16, w, .01), 'iron', IRON, loc=(s * w / 2, yy, 0))
    print('  pylon courses end at', round(y, 2), flush=True)
    return [p, d]


def tolls():
    """One link of the chain that holds the bridge up (the game hangs it), and what it is anchored in."""
    one = Piece('toll_link', ground=False)
    one.add(link(1.30, .125), 'iron', (.74, .62, .53), sharp=70, ao=.9)
    t = Thing('anchor', reach=.9)
    block = lathe([(1.12, -.12), (1.12, .5), (1.02, .62), (.92, 1.45), (1.0, 1.56), (1.0, 1.80), (.90, 1.88)], 8)
    t.add('body', wear(block, 1800, .05, chips=26, chip=.28, rough=.010, tris=3000), 'limestone', (.74, .72, .70), rot=(0, PI / 8, 0), sharp=36, paint=weathered)
    a = np.linspace(-.15, PI + .15, 15)
    t.add('shackle', tube([(math.cos(q) * .62, 1.95 + math.sin(q) * .92, 0) for q in a], .15, 9), 'iron', RUST, sharp=70)
    t.add('shackle', rod((-.95, 1.98, 0), (.95, 1.98, 0), .13, 10), 'iron', IRON, sharp=60)
    for k in range(4):                                     # straps that keep the stone from bursting
        q = k * PI / 2 + PI / 4
        t.add(f'strap{k}', box(.24, 1.9, .07, .012), 'iron', IRON, loc=(math.sin(q) * 1.05, .92, math.cos(q) * 1.05), rot=(-.055, q, 0))
    seeds = [(math.cos(k * 2 * PI / 7) * .7, y, math.sin(k * 2 * PI / 7) * .7) for k in range(7) for y in ((.95, 1.6) if k % 2 else (1.25,))]
    t.shatter('body', [(0, .1, .2), (.3, .12, -.4), (-.5, .15, -.2), *seeds], (1.14, 1.04, .94))
    r = rnd(1810)
    base = ('body00', 'body01', 'body02')
    names = [g for g in t.groups if g not in base]
    hurt = sum((t.moved(g) for g in base), [])
    for g in names:
        d = t.centre(g) * [1, 0, 1]
        push = d / max(np.linalg.norm(d), 1e-3) * r.uniform(.02, .075)
        hurt += t.moved(g, euler(r.normal(0, .035, 3)), push + [0, r.uniform(-.02, .02), 0])
    rest = sum((t.moved(g) for g in base), [])
    for k, g in enumerate([g for g in names if g.startswith('body')][:7] + ['strap0', 'strap2']):
        q, d = k * .72 + r.uniform(0, .4), r.uniform(1.2, 1.9)
        rest += t.laid(g, (math.cos(q) * d, math.sin(q) * d), r.uniform(0, 6), t.centre(g) * [1, 0, 1] + [.01, .1, 0], r.normal(0, .12))
    out = t.pieces(hurt, rest, base)
    runes = Piece('anchor_runes', ground=False)            # the binding burnt into it: what to strike
    for k in range(8):
        q = k * PI / 4 + PI / 8 + PI / 8
        glyph = [(-.13, -.2), (-.13, .2), (.13, .2), (.13, -.2), (0, 0), (0, .24), (0, -.24)]
        path = [glyph[i] for i in rnd(1820 + k).choice(len(glyph), 5, replace=False)]
        turn = euler((-.06, q, 0))
        for a, b in zip(path, path[1:]):
            dx, dy = b[0] - a[0], b[1] - a[1]
            m = move(box(math.hypot(dx, dy) + .03, .035, .05), ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2, 0), (0, 0, math.atan2(dy, dx)))
            runes.add(m, 'glow', loc=(math.sin(q) * .925, 1.04, math.cos(q) * .925), rot=turn)
    return [one, *out, runes]


# ---- The Collectors' things ----------------------------------------------------------------------------------

def half_width(z):
    """Of a coffin 2.2 m long, head at z = -1.1."""
    return np.interp(z, [-1.1, -.42, 1.1], [.27, .42, .24])


COFFIN = np.array([-1.1, -.42, .35, 1.1])


def strip(f0, f1, y0, y1, grow=0.0):
    """A plank of a coffin's lid or floor, between two fractions of its width."""
    return loft([[(f0 * (half_width(z) + grow), y0, z + grow * np.sign(z)), (f1 * (half_width(z) + grow), y0, z + grow * np.sign(z)),
                  (f1 * (half_width(z) + grow), y1, z + grow * np.sign(z)), (f0 * (half_width(z) + grow), y1, z + grow * np.sign(z))] for z in COFFIN])


def coffin_box(add, seed, high=.50):
    """Floor and walls, open at the top; `add(group, mesh, material, tint)`."""
    r = rnd(seed)
    shade = lambda: tuple(np.array(WOOD) * r.uniform(.66, 1.0))
    for k in range(3):
        add('floor', strip(-1 + k * 2 / 3 + .01, -1 + (k + 1) * 2 / 3 - .01, .02, .07), 'wood', shade())
    for s in (-1, 1):
        for row in range(2):
            y0, y1 = .04 + row * high / 2, .04 + (row + 1) * high / 2 - .012
            for i in range(3):
                za, zb = COFFIN[i], COFFIN[i + 1] - .008
                loop = lambda z: [(s * half_width(z), y0, z), (s * (half_width(z) + .05), y0, z), (s * (half_width(z) + .05), y1, z), (s * half_width(z), y1, z)]
                add(f'side{s}{row}{i}', loft([loop(za), loop(zb)]), 'wood', shade())
        w = half_width(s * 1.1) * 2 + .1
        add(f'end{s}', move(box(w, high, .05, .008), (0, .04 + high / 2, s * 1.125)), 'wood', shade())
    for z in (-.62, .55):                                  # iron straps
        w = half_width(z) + .062
        for s in (-1, 1):
            add('iron', move(box(.02, high + .03, .10, .004), (s * w, .04 + high / 2, z)), 'iron', IRON)
        add('iron', move(box(w * 2, .02, .10, .004), (0, .025, z)), 'iron', IRON)


def coffins():
    out = []
    for k in range(2):
        t = Thing(f'coffin_{k}', reach=.5)
        r = rnd(1900 + k)
        stand = euler((PI / 2 - .13, 0, 0)) if k else np.eye(3)     # variant 1 stands on its foot, open toward +Z
        up = np.array([0, 1.13, 0]) if k else np.zeros(3)

        def add(group, m, mat, tint=(1, 1, 1), **kw):
            t.add(group, (m[0] @ stand.T + up, m[1]), mat, tint, sharp=30, **kw)

        coffin_box(add, 1910 + k)
        lid = [strip(-1 + i * 2 / 3 + .012, -1 + (i + 1) * 2 / 3 - .012, 0, .05, .06) for i in range(3)]
        shade = [tuple(np.array(WOOD) * r.uniform(.7, 1.05)) for _ in range(3)]
        if k == 0:                                         # nailed shut in a hurry, and not straight
            for i, m in enumerate(lid):
                t.add(f'lid{i}', move(m, (.05, .545, .03), (0, .075, .012)), 'wood', shade[i], sharp=30)
            for z in (-.62, .55):
                t.add('lid1', box((half_width(z) + .07) * 2, .02, .11, .004), 'iron', IRON, loc=(.05, .60, z + .03), rot=(0, .075, 0))
        else:                                              # its lid has been torn off and lies in front
            for i, m in enumerate(lid):
                t.add(f'lid{i}', move(m, (.35 + .02 * i, .02 + .03 * (i == 2), 1.25 + .05 * i), (0, .9 + .05 * i, 0)), 'wood', shade[i], sharp=30)
        names = [g for g in t.groups if g not in ('floor', 'iron')]
        hurt = t.moved('floor') + t.moved('iron')
        for g in names:
            if g != names[2]:
                hurt += t.moved(g, euler(r.normal(0, .06, 3)), r.normal(0, .02, 3) + [0, .01, 0])
        rest = []
        for i, g in enumerate(r.permutation(names)[:8]):
            a, d = i * .8 + r.uniform(0, .5), r.uniform(.3, 1.0)
            c = t.centre(g)
            size = np.ptp(np.concatenate([m[0] for m, *_ in t.groups[g]]), axis=0)
            face = np.eye(3)[int(np.argmin(size))]
            rest += t.laid(g, (math.cos(a) * d, math.sin(a) * d), r.uniform(0, 6), face, r.normal(0, .05))
        out += t.pieces(hurt, rest)
    return out


RIM, NAVE = .80, .19       # of a cart wheel: outer radius with its tyre, half the length of its hub


def wheel(put, seed, broken=()):
    """A wheelwright's wheel, its axle along X: turned hub in iron bands, tapered spokes, a felloe to every two of them, an iron tyre.
    `broken`: spokes snapped off half way."""
    r = rnd(seed)
    shade = lambda lo=.62, hi=.82: tuple(np.array(WOOD) * r.uniform(lo, hi))
    lay = euler((0, 0, -PI / 2))                                # from standing along Y to lying along X
    hub = lathe([(.055, -NAVE), (.088, -NAVE + .005), (.092, -.12), (.118, -.06), (.124, 0), (.118, .06), (.092, .12), (.088, NAVE - .005), (.055, NAVE)], 20)
    put(hub, 'wood', shade(.55, .65), rot=lay, uv=('cyl', .11), seed=seed + 1)
    for y in (-.145, -.075, .075, .145):
        rr = .096 if abs(y) > .1 else .119
        put(lathe([(rr - .02, y - .014), (rr + .006, y - .014), (rr + .006, y + .014), (rr - .02, y + .014)], 20), 'iron', RUST, rot=lay)
    spokes, felloes = 10, 5
    for k in range(spokes):
        a = k * 2 * PI / spokes
        out = np.array([0, math.cos(a), math.sin(a)])
        far = .40 + .1 * r.uniform() if k in broken else RIM - .09
        t = np.linspace(.10, far, 5)
        put(beam(out * t[:, None], np.interp(t, [.1, .3, .71], [.050, .042, .034]), np.interp(t, [.1, .3, .71], [.062, .050, .040]), (1, 0, 0),
                 ragged=(0, .09 if k in broken else 0), seed=seed + k), 'wood', shade(), seed=seed + 20 + k)
    for k in range(felloes):
        gap = .006
        a = np.linspace((k + .25) * 2 * PI / felloes + gap, (k + 1.25) * 2 * PI / felloes - gap, 9)
        out = np.stack((0 * a, np.cos(a), np.sin(a)), 1)
        put(beam(out * (RIM - .062), .070, .092, out, .10), 'wood', shade(), seed=seed + 40 + k)
    a = np.linspace(0, 2 * PI, 41)[:-1]
    out = np.stack((0 * a, np.cos(a), np.sin(a)), 1)
    v = np.concatenate([out * q + [x, 0, 0] for q, x in ((RIM - .017, -.032), (RIM, -.032), (RIM, .032), (RIM - .017, .032))])
    n, k = 40, np.arange(40)
    f = np.concatenate([np.concatenate((np.stack((e * n + k, g * n + k, g * n + (k + 1) % n), 1), np.stack((e * n + k, g * n + (k + 1) % n, e * n + (k + 1) % n), 1)))
                        for e, g in ((0, 1), (1, 2), (2, 3), (3, 0))])
    if np.einsum('ij,ij->i', v[f[:, 0]], np.cross(v[f[:, 1]], v[f[:, 2]])).sum() < 0:
        f = f[:, ::-1]
    put((v, f), 'iron', RUST, sharp=40)


def cart():
    """A Collector's hand cart, given up with everything on it. Its right wheel came off: it fell on that end of the axle and on its
    shafts, and the coffin slid against the low side. In the cart's own frame the axle's middle is the origin."""
    p = Piece('cart', reach=.8)
    r = rnd(2000)
    SILL, BED, BACK, FRONT = .165, .335, -1.25, 1.75            # heights over the axle; the bed's ends
    circle = np.linspace(0, 2 * PI, 120)
    tyre = np.stack((np.full(120, -1.0), np.cos(circle) * RIM, np.sin(circle) * RIM), 1)
    stub = [(1.13, math.cos(a) * .042, math.sin(a) * .042) for a in circle]
    tips = [(s * .42, SILL - .035, 3.42) for s in (-1, 1)]
    turn, lift = stand([tyre, stub, tips], [-.015, -.035, -.01])
    c = Placed(p, turn, lift)
    put = c.add
    grey = np.array([.68, .67, .66])                              # driftwood where the weather got at it

    def shade(lo=.62, hi=1.0):
        k = r.uniform(0, .75)
        return tuple((np.array(WOOD) * (1 - k) + grey * k) * r.uniform(lo * 1.15, hi * 1.35))
    lie = euler((0, PI / 2, 0))                                  # a board along Z turned along X

    # ---- What carries it: axle, sills that run on as shafts, cross-pieces
    put(beam([(-.80, 0, 0), (0, .004, 0), (.80, 0, 0)], .13, .17), 'wood', shade(.55, .7), seed=1)
    for s, end in ((-1, 1.13), (1, 1.13)):
        put(rod((s * .74, 0, 0), (s * end, 0, 0), .042, 10), 'iron', IRON)
        put(move(box(.05, .19, .15, .006), (s * .77, 0, 0)), 'iron', RUST)
    put(rod((-1.20, 0, 0), (-1.16, 0, 0), .06, 8), 'iron', RUST)       # the pin that still holds the left wheel
    z = np.concatenate((np.linspace(BACK - .06, FRONT, 9), np.linspace(FRONT + .22, 3.45, 9)))
    for s in (-1, 1):
        t = smooth(FRONT - .3, 3.1, z)
        path = np.stack((s * (.62 - .20 * t), np.full(len(z), SILL) - .02 * np.sin(np.clip((z - FRONT) / 1.7, 0, 1) * PI), z), 1)
        put(beam(path, .095 - .035 * t, .14 - .07 * t, bevel=.22), 'wood', shade(.62, .74), seed=3 + s)
        put(move(box(.13, .05, .17, .006), (s * .62, SILL - .075, 0)), 'iron', RUST)        # what clamps the sill to the axle
        for dz in (-.075, .075):
            c.nail((s * .62, SILL + .072, dz), (0, 1, 0), .018)
    put(beam([(-.54, SILL + .02, 3.20), (0, SILL + .024, 3.21), (.54, SILL + .02, 3.20)], .052, .052, bevel=.3), 'wood', shade(.8, .9), seed=6)   # the handle
    for q in (BACK + .06, -.42, .62, FRONT - .08):
        put(beam([(-.88, SILL + .10, q), (0, SILL + .102, q), (.88, SILL + .10, q)], .085, .07), 'wood', shade(.55, .75), seed=int(20 + q * 7))

    # ---- The bed: seven boards, one gone, one broken through
    for k in range(7):
        x = -.72 + k * .24
        if k == 1:
            continue
        length = FRONT - BACK
        if k == 3:                                               # its front half fell out
            put(plank(.225, .04, 1.45, 2010 + k, (0, .20)), 'wood', shade(), (x, BED - .02, BACK + .725), seed=30 + k)
        else:
            put(plank(.225, .04, length + r.uniform(-.05, .05), 2010 + k), 'wood', shade(), (x, BED - .02, (BACK + FRONT) / 2), seed=30 + k)
        for q in (BACK + .06, -.42) + (() if k == 3 else (.62, FRONT - .08)):
            for dx in (-.06, .06):
                c.nail((x + dx, BED + .002, q), (0, 1, 0), .011)

    # ---- Sides: stakes through the cross-pieces, boards inside them
    lean = .07
    posts = (BACK + .06, -.42, .62, FRONT - .08)
    for s in (-1, 1):
        for i, q in enumerate(posts):
            tall = .66 if not (s > 0 and i == 3) else .34          # one has snapped
            up = np.array([s * math.sin(lean), math.cos(lean), 0])
            foot = np.array([s * .855, SILL + .02, q])
            put(beam([foot, foot + up * tall * .5, foot + up * tall], .055, .062, (0, 0, 1), ragged=(0, .10 if tall < .5 else .01), seed=50 + i), 'wood', shade(.55, .72), seed=50 + i + s)
        for row, y in enumerate((.105, .285)):
            size, mid, broken = 3.06, (BACK + FRONT) / 2, (0, 0)
            if s > 0 and row == 1:                                 # broken off behind the snapped stake
                size, mid, broken = 2.05, BACK + .98, (0, .24)
            x = s * (.855 - .045 + math.sin(lean) * (y + .15))
            put(plank(.155, .032, size, 2030 + row * 2 + s, broken), 'wood', shade(.6, .95), (x, BED + y, mid), euler((0, 0, PI / 2 - s * lean)), seed=60 + row + 3 * s)
            for q in posts[:4 if size > 3 else 3]:
                for dy in (-.04, .04):
                    c.nail((x - s * .018, BED + y + dy, q), (-s, 0, 0), .010)
    for row, y in enumerate((.105, .285)):                         # tailboard; the front one is only a low rail
        put(plank(.155, .034, 1.60, 2040 + row), 'wood', shade(.6, .9), (0, BED + y, BACK - .005), lie @ euler((0, 0, PI / 2)), seed=70 + row)
    put(plank(.13, .034, 1.58, 2043), 'wood', shade(.6, .9), (0, BED + .09, FRONT + .01), lie @ euler((0, 0, PI / 2)), seed=73)
    for s in (-1, 1):                                              # iron corners
        put(move(box(.012, .40, .09, .003), (s * .835, BED + .20, BACK + .02), (0, 0, -s * lean)), 'iron', RUST)
        put(move(box(.16, .06, .012, .003), (s * .74, BED + .20, BACK - .028)), 'iron', RUST)

    # ---- What it carried: a coffin, slid against the low side, still roped down
    slide, yaw = np.array([.33, BED + .004, .18]), euler((0, .045, 0))

    def load(group, m, mat, tint):
        put(m, mat, tuple(np.array(tint) * (.92 if mat == 'wood' else 1)), slide, yaw, ('grain', 0 if group.startswith('end') else 2) if mat == 'wood' else 'box', sharp=30, seed=abs(hash3(np.array([[len(group), ord(group[-1]), ord(group[0])]]), 5)[0] * 900).astype(int) + 1)
    coffin_box(load, 2050, .46)
    for i in range(3):
        load(f'lid{i}', move(strip(-1 + i * 2 / 3 + .010, -1 + (i + 1) * 2 / 3 - .010, 0, .045, .055), (.012, .505, .01), (0, .02, 0)), 'wood', shade(.75, 1.0))
    for q in (-.62, .55):
        load('iron', move(box((half_width(q) + .06) * 2, .014, .09, .003), (.012, .558, q)), 'iron', RUST)
        for x in (-.7, -.05, .6):
            at = slide + yaw @ np.array([x * half_width(q), .565, q])
            c.nail(at, (0, 1, 0), .013)
    for q in (-.30, .86):                                          # two turns of rope, from side to side over the lid
        half = half_width(q - .18) + .055
        path = [(-.875, BED + .16, q), (-.905, BED + .39, q), (-.80, BED + .425, q), (slide[0] - half - .02, BED + .555, q + .02), (slide[0] - half * .6, BED + .583, q + .02),
                (slide[0] + half * .6, BED + .583, q - .01), (slide[0] + half + .02, BED + .53, q - .01), (.84, BED + .30, q), (.905, BED + .24 if q > 0 else BED + .33, q), (.885, BED + .10, q)]
        for d in (-.016, .016):
            put(tube(smooth_path(np.array(path) + [0, 0, d], 46), .0135, 6), 'plaster', (.42, .36, .28), sharp=80)

    # ---- On the ground: the wheel, leaning where it was propped to be put back; boards that fell
    g = Placed(p, np.eye(3), (0, 0, 0))
    solid = join(*c.solids)
    tree = BVHTree.FromPolygons(solid[0].tolist(), solid[1].tolist())
    parts = []
    wheel(lambda m, mat, tint, **kw: parts.append((m, mat, tint, kw)), 2100, (3,))
    wheel(lambda m, mat, tint, loc=(0, 0, 0), **kw: put(m, mat, tint, (-1.0, 0, 0), **kw), 2070)
    tip = euler((0, -.22, 0)) @ euler((0, 0, .46)) @ euler((.35, 0, 0))
    spot = 1.22                                                    # ahead of the bare axle, against the front of the bed
    shape = join(*[((m[0] if isinstance(m[0], tuple) else m)[0] @ (kw.get('rot', np.eye(3))).T, (m[0] if isinstance(m[0], tuple) else m)[1]) for m, _, _, kw in parts])
    low = (shape[0] @ tip.T)[:, 1].min()
    x = 2.6
    while x > 1.0 and not tree.overlap(BVHTree.FromPolygons((shape[0] @ tip.T + [x - .01, -low - .015, spot]).tolist(), shape[1].tolist())):
        x -= .01                                                   # rolled up to the cart until they touch
    print('  cart: wheel leans at x =', round(x, 2), ' lowest point of the cart', round(solid[0][:, 1].min(), 3))
    w = Placed(p, tip, (x, -low - .015, spot))
    for m, mat, tint, kw in parts:
        w.add(m, mat, tint, **kw)
    g.add(plank(.225, .04, 1.38, 2061, (.22, 0)), 'wood', shade(), (-.35, .018, 2.05), (0, .5, 0), seed=81)
    g.add(plank(.155, .032, .95, 2062, (.24, 0)), 'wood', shade(.6, .9), (1.85, .014, -.55), (0, -.7, 0), seed=82)
    g.add(plank(.225, .04, 2.4, 2063, (0, .1)), 'wood', shade(), (-1.62, .018, -.65), (0, .22, 0), seed=83)
    return [p]


# ---- Light and boat ------------------------------------------------------------------------------------------

def lantern():
    """A post with a crook. It has been out for longer than anyone remembers: a burnt-down stump in sooty iron."""
    p = Piece('lantern', reach=.7)
    p.add(wear(join(box(.62, .34, .62, .02), move(box(.44, .30, .44, .02), (0, .28, 0))), 2100, .03, chips=10, chip=.14, tris=700), 'limestone', (.80, .79, .76), loc=(0, .12, 0))
    p.add(tube(smooth_path([(0, .3, 0), (.02, 1.6, 0), (-.01, 3.0, 0), (0, 3.62, .06), (0, 3.86, .32), (0, 3.70, .60), (0, 3.48, .62)], 22), np.interp(np.arange(22), [0, 14, 21], [.065, .05, .028]), 9), 'iron', RUST, sharp=60)
    p.add(tube(smooth_path([(0, 2.9, .03), (0, 3.15, .28), (0, 3.62, .42)], 8), .022, 6), 'iron', IRON, sharp=60)
    x, y, z = 0, 2.95, .62
    p.add(lathe([(.02, y + .52), (.05, y + .44), (.09, y + .36), (.25, y + .27), (.26, y + .24), (.02, y + .23)], 6), 'iron', RUST, loc=(x, 0, z), sharp=30)
    p.add(lathe([(.02, y - .31), (.20, y - .30), (.23, y - .27), (.23, y - .24), (.02, y - .23)], 6), 'iron', RUST, loc=(x, 0, z), sharp=30)
    for k in range(6):
        a = k * PI / 3
        p.add(rod((math.cos(a) * .22, y - .25, z + math.sin(a) * .22), (math.cos(a) * .235, y + .25, z + math.sin(a) * .235), .013, 5), 'iron', IRON, sharp=60)
    wax = lathe([(.02, y - .23), (.115, y - .23), (.10, y - .19), (.072, y - .16), (.066, y - .07), (.05, y - .055), (.02, y - .075)], 14,
                lambda a, rad, h: rad * (1 + .10 * np.sin(a * 3 + 1) + .07 * np.sin(a * 5 + h * 30)))
    p.add(wax, 'plaster', (.34, .32, .28), loc=(x, 0, z), sharp=50)
    p.add(tube([(x, y - .08, z), (x + .006, y - .045, z), (x + .022, y - .025, z + .006)], .006, 5), 'iron', (.10, .10, .10))
    for k in (0, 2, 3):                                       # what is left of the panes, black with soot
        a = (k + .5) * PI / 3
        tall, low = (.40, .0) if k == 3 else (.20, .0) if k else (.13, .30)
        p.add(box(.205, tall, .008), 'iron', (.16, .16, .17), loc=(x + math.cos(a) * .196, y - .23 + low + tall / 2, z + math.sin(a) * .196), rot=(0, PI / 2 - a, 0))
    return [p]


def ferry():
    """An old ferry that went down at the landing: 11 m of black timber, settled by the stern and on her side, the ink standing in
    her. Bow toward +Z. The ink lies at y = -.35 (kInkWaterLevel)."""
    p = Piece('ferry', ground=False, reach=1.4)
    r = rnd(2200)
    half, long = 1.55, 5.6

    def at(t, s, out=0.0):
        """`t` -1 stern .. 1 bow, `s` 0 keel .. 1 gunwale; `out` metres off the skin."""
        w = half * max(0.0, 1 - abs(t) ** 2.7) ** .62
        keel = .10 + 1.05 * abs(t) ** 3.4 + (.55 * max(t, 0) ** 8)
        rail = 1.30 + .55 * abs(t) ** 2.6 + (.5 * max(t, 0) ** 7)
        q = s * PI / 2
        x = (w + out) * math.sin(q) ** .8
        y = keel + (rail - keel) * (1 - math.cos(q)) ** .9 - out * math.cos(q)
        return np.array([x, y, t * long])
    b = Placed(p, euler((-.045, 0, .24)), (0, -.98, 0))
    put = b.add
    grey = np.array([.66, .66, .66])

    def shade(lo=.62, hi=1.0):
        k = r.uniform(0, .6)
        return tuple((np.array(WOOD) * (1 - k) + grey * k) * r.uniform(lo, hi))
    flip = lambda q, side: np.array([side * q[0], q[1], q[2]])
    stations = np.linspace(-1, 1, 41)
    rows = 7
    hole = {(1, 4): (14, 21), (1, 5): (12, 25), (1, 6): (11, 27), (-1, 6): (24, 30)}      # stove in: strakes broken from .. to station
    for side in (-1, 1):
        for k in range(rows):
            s0, s1 = k / rows, min((k + 1) / rows + .022, 1)
            gap = hole.get((side, k))
            for first, last in ([(0, gap[0]), (gap[1], len(stations) - 1)] if gap else [(0, len(stations) - 1)]):
                loops = []
                for i in range(first, last + 1):
                    t = stations[i]
                    ends = gap and i in (last if last == gap[0] else -1, first if first == gap[1] else -1)
                    ragged = r.uniform(-.035, .035, 3) if ends else np.zeros(3)
                    m = (s0 + s1) / 2
                    q = [at(t + ragged[0], s0, .0), at(t + ragged[0], s0, .062), at(t + ragged[1], m, .050), at(t + ragged[2], s1, .030),
                         at(t + ragged[2], s1, -.012), at(t + ragged[1], m, -.004)]
                    loops.append([flip(v, side) for v in q])
                put(timber(loops), 'wood', shade(.95, 1.15) if (k + first) % 2 else shade(.55, .75), seed=100 + k * 2 + side)
                for i in range(first + 2, last, 3):                # clenched through the lap onto every frame
                    q, o = at(stations[i], s0 + .035, .044), at(stations[i], s0 + .035, .1)
                    n = flip(o - q, side)
                    b.nail(flip(q, side), n / np.linalg.norm(n), .017)
    for i in range(2, len(stations) - 2, 3):                       # frames
        t = stations[i]
        for side in (-1, 1):
            top = .985
            for k in range(rows):
                gap = hole.get((side, k))
                if gap and gap[0] <= i <= gap[1]:
                    top = min(top, k / rows + r.uniform(.02, .16))    # what stands free has snapped short
            pts = [flip(at(t, s, -.045), side) for s in np.linspace(0, top, 10)]
            ups = [flip(at(t, s, .2) - at(t, s, -.1), side) for s in np.linspace(0, top, 10)]
            put(beam(pts, .085, .085, ups, .12, (0, .12 if top < .98 else 0), 300 + i), 'wood', shade(.55, .7), seed=300 + i)
    for side in (-1, 1):                                            # gunwale and the timber the thwarts rest on
        gap = hole[(side, 6)]
        for first, last in ((0, gap[0]), (gap[1], len(stations) - 1)):
            i = range(first, last + 1)
            for s, out, w, h, tone in ((1.0, .012, .125, .06, 1.0), (.70, -.13, .06, .09, .7)):
                pts = np.array([flip(at(stations[q], s, out), side) for q in i]) + [0, .03 if s == 1 else 0, 0]
                put(beam(pts, w, h, ragged=(.12 if first else 0, 0 if first else .12), seed=330 + first + side), 'wood', tuple(np.array(WOOD) * tone), seed=330 + first + side)
    level = {}
    for k, t in enumerate((-.60, -.22, .20, .56)):                  # thwarts
        v = at(t, .72, -.06)
        level[t] = v[1] + .06
        if k == 2:                                                   # broken in the middle
            put(plank(.30, .05, 1.15, 2232, (0, .2)), 'wood', shade(.8, 1.1), (-v[0] + .57, v[1] + .03, v[2]), (0, PI / 2, 0), seed=342)
        else:
            put(plank(.30, .05, v[0] * 2, 2230 + k), 'wood', shade(.8, 1.1), (0, v[1] + .03, v[2]), (0, PI / 2, 0), seed=340 + k)
        for side in (-1, 1):
            for dz in (-.09, .09):
                b.nail((side * (v[0] - .08), v[1] + .056, v[2] + dz), (0, 1, 0), .013)
    keel = np.array([at(t, 0, .13) for t in np.linspace(-.93, .93, 25)])
    put(beam(keel, .15, .20), 'wood', tuple(np.array(WOOD) * .62), seed=350)
    for e, high, curl in ((1, 3.35, .40), (-1, 2.55, .27)):          # the keel runs on into stem and stern post, drawn up into a scroll
        foot, head = at(e, 0), at(e, 1)
        rise = [at(e * .90, 0, .13), at(e * .96, 0, .10), foot + [0, .04, e * .03], (foot + head) / 2 + [0, 0, e * .07], head + [0, .10, e * .16]]
        z = head[2] + e * .30
        a = np.linspace(-.25, 4.4, 13)
        rho = curl * (1 - .13 * a)
        scroll = np.stack((0 * a, high + np.sin(a) * rho, z + e * ((np.cos(a) * rho) - curl)), 1)
        path = smooth_path(np.concatenate((rise, scroll)), 44)
        k = np.linspace(0, 1, 44)
        d = np.gradient(path, axis=0)
        w, h = .17 - .09 * k, .27 - .20 * k ** 1.3
        put(beam(path, w, h, np.cross(d, [e, 0, 0]), .2), 'wood', tuple(np.array(WOOD) * .78), seed=352 + e, sharp=50)
        for q in (13, 22):
            put(beam(path[q] + d[q] / np.linalg.norm(d[q]) * np.array([[-.035], [.035]]), w[q] + .024, h[q] + .024, np.cross(d[q], [e, 0, 0]), .18), 'iron', RUST)
        if e > 0:
            ring_at = path[22] + np.cross(d[22], [-1, 0, 0]) / np.linalg.norm(d[22]) * (h[22] / 2 + .03)
            ring_at = ring_at if ring_at[2] > path[22][2] else 2 * path[22] - ring_at
    # The pole lies where he put it down, across the thwarts; the steering oar still hangs in its lashing.
    a, c = np.array([-.55, level[-.60] + .045, -.60 * long]), np.array([.35, level[.56] + .045, .56 * long])
    put(beam(a + (c - a) * np.linspace(-.12, 1.16, 9)[:, None], .062, .062, bevel=.34), 'wood', tuple(np.array(WOOD) * .80), seed=360)
    lash = flip(at(-.72, 1, .06), -1) + [0, .10, 0]
    d = np.array([-.32, -.85, -.95])
    d /= np.linalg.norm(d)
    t = np.array([-1.45, -.7, 0, .7, 1.2, 1.35, 1.9, 2.3])
    put(beam(lash + d * t[:, None], [.05, .055, .06, .06, .06, .16, .22, .18], [.05, .055, .06, .06, .06, .045, .032, .026], (1, 0, 0), .2), 'wood', tuple(np.array(WOOD) * .74), seed=362)
    for k in range(4):
        q = np.linspace(0, 2 * PI, 13)
        o, u = np.cross(d, [0, 0, 1.0]), np.cross(d, np.cross(d, [0, 0, 1.0]))
        put(tube([lash + d * (k * .026 - .04) + o * math.cos(v) * .046 + u * math.sin(v) * .046 for v in q], .013, 5), 'plaster', (.36, .31, .25), sharp=80)
    put(tube([ring_at + [math.cos(v) * .11, math.sin(v) * .11 - .09, 0] for v in np.linspace(0, 2 * PI, 17)], .017, 6), 'iron', RUST, sharp=70)
    chain(p, b.at(ring_at + [0, -.19, 0]), (1.6, -.75, 8.4), .35, .24, 2250, .032)
    return [p]


# ---- Something large that died here ------------------------------------------------------------------------------

def ribs():
    def one(p, side, seed, stop=1.0, z=0.0):
        pts = smooth_path([(side * 2.75, -1.8, 0), (side * 3.35, .4, .05), (side * 3.55, 2.3, .16), (side * 3.0, 4.2, .34), (side * 1.75, 5.55, .52), (side * .35, 6.0, .62)], 30)
        rad = np.interp(np.arange(30), [0, 4, 16, 26, 29], [.36, .34, .27, .17, .07])
        n = max(6, int(30 * stop))
        v, f = tube(pts[:n], rad[:n], 14)
        c = np.interp(np.arange(len(v)) // 14, np.arange(n), np.arange(n)).astype(int)
        mid = pts[np.minimum(c, n - 1)]
        v = mid + (v - mid) * [.72, 1.0, 1.28]                                    # deeper than thick
        m = remesh((v, f), .05)
        nn = normals(m)
        v = m[0] + nn * ((fbm(m[0] * [1, .5, 1], 2.4, seed) - .5) * .11 + (fbm(m[0], 9, seed + 1, 2) - .5) * .03)[:, None]
        p.add(decimate((v, m[1]), 1500), 'bone', BONE, loc=(0, 0, z), sharp=50, paint=bone_paint)
    a, b = Piece('ribs_0', reach=1.0), Piece('ribs_1', reach=1.0)
    one(a, -1, 2310)
    one(a, 1, 2311)
    one(b, -1, 2312, .92)
    one(b, 1, 2313, .42)
    for p, y in ((a, 6.02), (b, None)):                                          # a joint of the spine, where it still hangs
        if y:
            hub = join(ball(.42, 3, (1, .86, 1.15)), tube([(0, .2, 0), (0, .75, -.12), (0, 1.05, -.42)], [.2, .14, .05], 9), *[tube([(s * .25, .05, 0), (s * .85, .02, .05)], [.18, .07], 8) for s in (-1, 1)])
            v, f = remesh(hub, .05)
            p.add(decimate((v + normals((v, f)) * ((fbm(v, 3.0, 2320) - .5) * .10)[:, None], f), 900), 'bone', BONE, loc=(0, y, .62), sharp=50, paint=None)
    s = Piece('ribs_2', reach=1.2)                                               # its skull, sunk to the cheeks. Looks along +Z.
    head = [ball(1.15, 4, (1.0, .84, 1.12)), tube(smooth_path([(0, .10, .7), (0, -.10, 1.7), (0, -.42, 2.7), (0, -.62, 3.3)], 12), np.interp(np.arange(12), [0, 5, 11], [.86, .60, .36]), 16),
            move(ball(.55, 3, (.7, .5, 1.3)), (0, .72, .35))]
    for side in (-1, 1):
        head += [tube(smooth_path([(side * .72, .25, 1.15), (side * 1.12, .02, .55), (side * 1.05, -.18, -.35)], 9), .19, 9),                 # cheekbone
                 tube(smooth_path([(side * .40, .62, 1.05), (side * .80, .66, .80), (side * .98, .42, .40)], 8), .20, 9)]                    # brow
    v, f = remesh(join(*head), .06)
    holes = [move(ball(.40, 3, (.8, .74, 1.0)), (side * .80, .26, .82), (0, side * .5, 0)) for side in (-1, 1)] + [move(ball(.30, 3, (.42, .5, 1.5)), (side * .16, -.22, 2.75), (.2, 0, 0)) for side in (-1, 1)]
    v, f = largest(cut((v, f), *holes))
    v = v + normals((v, f)) * ((fbm(v, 1.6, 2330) - .5) * .16 + (fbm(v, 6, 2331, 2) - .5) * .05)[:, None]
    lay, up = euler((-.10, 0, .16)), np.array([0, .82, -.9])
    s.add(decimate((v, f), 7000), 'bone', BONE, loc=up, rot=lay, sharp=50, paint=lambda p, n: bone_paint(p + [0, 1.35, 0], n))
    for side in (-1, 1):
        s.add(tube(smooth_path([(side * .62, .62, -.35), (side * 1.45, 1.15, -.75), (side * 2.25, 1.15, -.25), (side * 2.65, .72, .75), (side * 2.45, .45, 1.65)], 20), np.interp(np.arange(20), [0, 12, 19], [.34, .24, .03]), 12), 'bone', tuple(np.array(BONE) * .62), loc=up, rot=lay, sharp=55)
        for k in range(6):
            q = 1.55 + k * .29
            s.add(rod((side * (.44 - k * .045), -.36 - k * .06, q), (side * (.45 - k * .04), -.80 - k * .055, q + .06), .085, 7, .02), 'bone', (.74, .70, .62), loc=up, rot=lay, sharp=60)
    return [a, b, s]
