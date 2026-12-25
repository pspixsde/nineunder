"""The Wardens' den (LORE.md, Arena I): a guard post cut into a bluff, gone to ruin.

Local space: the mouth's middle is the origin, +Z leads out into the yard. The sizes the game relies on are in
game/include/arena_greybox.hpp (kDen*): the mouth is 7 m wide and 5.2 m high, for two Wardens abreast.
"""
import math

import numpy as np
from kit_breakables import IRON
from kit_lib import *

HALF, SPRING, CROWN = 3.5, 4.4, 5.9      # the throat behind the masonry
LINTEL = 5.2                             # clear height under the lintel
rnd = np.random.default_rng


def dark(p):
    """1 in the open .. 0 where no light is left, a few steps into the throat."""
    inside = (abs(p[:, 0]) < HALF + 1.2) & (p[:, 1] < CROWN + .6)
    return np.where(inside, smooth(-3.6, -.5, p[:, 2]) ** 1.6, 1.0)


def throat():
    """The solid that is cut out of the rock."""
    a = np.linspace(0, math.pi, 11)
    prof = [(HALF + .15, -.6)] + [(math.cos(t) * (HALF + .15), SPRING + math.sin(t) * (CROWN - SPRING)) for t in a] + [(-HALF - .15, -.6)]
    n = len(prof)
    v = np.array([(x, y, z) for z in (5.0, -8.0) for x, y in prof])
    f = [[0, k, k + 1] for k in range(1, n - 1)] + [[n, n + k + 1, n + k] for k in range(1, n - 1)]
    for k in range(n):
        j = (k + 1) % n
        f += [[k, n + k, n + j], [k, n + j, j]]
    return v, np.array(f)


def bluff():
    """Split boulders fused into one crag: steep over the mouth, falling away to both sides and the back."""
    r = rnd(700)
    #        x      y     z     width height depth
    crag = [(-5.2, 3.0, -5.2, 7.5, 10.0, 8.0), (5.6, 2.8, -5.4, 8.0, 9.6, 8.4), (-.6, 8.3, -5.6, 11.5, 6.0, 9.4), (3.4, 9.4, -7.6, 8.0, 6.8, 8.4),
            (-3.8, 10.3, -8.0, 7.6, 7.6, 8.4), (0, 4.5, -12.2, 14.0, 13.0, 9.0), (-9.4, 2.2, -5.6, 7.4, 7.4, 8.2), (10.2, 1.7, -5.9, 7.2, 6.4, 8.0),
            (-9.0, 4.2, -10.6, 9.0, 9.0, 9.4), (9.2, 3.7, -10.8, 9.0, 8.4, 9.0), (-12.8, .4, -6.8, 5.2, 4.2, 6.0), (13.2, .2, -7.2, 5.6, 3.6, 6.2),
            (-6.4, .6, -2.4, 3.6, 3.4, 3.2), (7.0, .5, -2.3, 4.0, 3.0, 3.2), (1.8, 7.1, -2.6, 6.8, 2.8, 4.0), (-2.6, 7.3, -2.8, 6.4, 3.2, 4.4)]
    parts = []
    for k, (x, y, z, w, h, d) in enumerate(crag):
        parts.append(move(rock(710 + k, (w * 1.12, h * 1.12, d * 1.12), 9, 10 ** 6, .07), (x, y, z), (r.normal(0, .06), r.uniform(-.3, .3), r.normal(0, .06))))
    v, f = remesh(cut(remesh(join(*parts), .24), throat()), .17)   # carved while it is still clean
    n = normals((v, f))
    # Bedding: tilted ledges break the faces up; crevices run down between them.
    bed = v @ np.array([.16, 1.0, .10]) + (fbm(v, .16, 731) - .5) * 2.4
    layer = bed / 1.25
    step = layer - np.floor(layer)
    hard = hash3(np.stack((np.floor(layer).astype(np.int64),) * 3, 1), 5)
    face = 1 - abs(n[:, 1])
    push = (-.42 * smooth(.62, 1.0, step) - .28 * hard) * face
    crack = smooth(.10, .0, abs(fbm(v * [1, .28, 1], .42, 733) - .5)) * -.5
    push = push + crack * face + (fbm(v, .7, 735) - .5) * .7 + (fbm(v, 2.4, 737) - .5) * .22
    push = np.where(dark(v - [0, 0, .4]) < 1, np.minimum(push, .05), push)      # the throat keeps its width
    v = v + n * push[:, None]
    v, f = largest((v, f[v[f].mean(1)[:, 1] > -.7]))      # not what lies under the ground
    print('  bluff', len(f), v.min(0).round(1), v.max(0).round(1), flush=True)
    return decimate((v, f), 30000)


def rock_paint(p, n):
    """Pale ash on the ledges, ink weeping out of the bedding, black inside."""
    streak = smooth(.56, .70, fbm(p * [1, .07, 1], 1.5, 741)) * smooth(.75, .2, abs(n[:, 1])) * smooth(9.5, 5.5, p[:, 1]) * smooth(9.0, 3.0, abs(p[:, 0]))
    shade = (1 - .72 * streak) * dark(p)
    return shade[:, None] * np.ones(3), streak * .45 * (p[:, 2] > -1.0)


def stone_paint(p, n):
    run = smooth(.58, .72, fbm(p * [1, .10, 1], 3.2, 743)) * smooth(.8, .3, abs(n[:, 1]))
    return ((1 - .55 * run) * dark(p))[:, None] * np.ones(3), run * .35


def portal(p):
    """Two piers of coursed blocks and a lintel that has cracked through and sagged."""
    r = rnd(750)
    for s in (-1, 1):
        y, k = 0.0, 0
        while y < LINTEL - .05:
            h = r.uniform(.56, .84)
            if LINTEL - y - h < .4:
                h = LINTEL - y
            w, d = (2.05 if k % 2 else 1.7) + r.uniform(-.06, .06), 2.3 + r.uniform(-.08, .08)
            # The left pier has been shouldered outward, course by course.
            lean = (.10 * (y / LINTEL) ** 2 if s < 0 else 0) + r.normal(0, .015)
            m = wear(box(w, h - .02, d, .03), 760 + k + (40 if s > 0 else 0), .055, chips=9, chip=.3, rough=.012, tris=560)
            p.add(m, 'limestone', tuple(np.array((.80, .79, .76)) * r.uniform(.84, 1.04)), loc=(s * (HALF + w / 2 + lean), y + h / 2, -1.0 + r.normal(0, .03)),
                  rot=(0, r.normal(0, .012), 0), shift=(r.random(), r.random()))
            y += h
            k += 1
        p.add(wear(box(2.7, .42, 2.9, .04), 755 + s, .05, chips=16, chip=.3, tris=900), 'limestone', (.74, .73, .70), loc=(s * (HALF + 1.05), .12, -.95))
    jag = lambda x, z: .5 + .16 * np.sin(z * 5) + .12 * np.sin(z * 11 + 1)
    for s, tilt in ((-1, -.050), (1, .034)):       # its halves lean on each other over the middle
        long = 5.9 if s < 0 else 5.1
        v, f = remesh(box(long, 1.35, 2.5, .05), .09)
        end = (v[:, 0] * -s) > long / 2 - .5        # the break
        v = v.copy()
        v[end, 0] += s * ((vnoise(v[end] * [0, 2.6, 2.6], 771) - .25) * .7 + (v[end, 1] * .22))
        m = wear((v, f), 772 + s, .07, chips=26, chip=.42, rough=.02, tris=3000)
        x = s * (long / 2) + (.25 if s < 0 else .55) * (1 if s > 0 else 1) - (0 if s > 0 else .02)
        p.add(m, 'limestone', (.78, .77, .74), loc=(x, LINTEL + .60, -.95), rot=(0, 0, tilt), shift=(r.random(), r.random()))
    # What came down from over it lies where it can't be stepped on: against the piers.
    for k, (x, y, z, s, yaw) in enumerate(((-6.3, .34, -.35, 1.1, .5), (-7.4, .28, -.1, .8, 1.9), (6.4, .36, -.3, 1.2, 2.6), (7.5, .24, .0, .7, .7), (6.9, .95, -.7, .8, 1.2))):
        p.add(wear(box(s * 1.3, s * .62, s * .8, .02), 780 + k, .035, chips=10, chip=.24, tris=520), 'limestone', (.80, .79, .76), loc=(x, y, z), rot=(r.normal(0, .12), yaw, r.normal(0, .12)))


def slabs(p):
    """Tally slabs nobody cut a stroke into any more, dumped beside the door."""
    r = rnd(790)
    for k, (x, z, lean, yaw) in enumerate(((-8.6, -.45, -.30, .15), (-9.0, -.20, -.36, .32), (-8.1, -.05, -.42, .02), (8.6, -.35, -.33, -.22), (9.3, -.15, -.40, -.35))):
        h = r.uniform(1.5, 1.9)
        broken = (lambda a: lambda x, z: a + .5 * x)(h * .42) if k in (2, 4) else None
        m = wear(box(1.05, h, .2, .015), 791 + k, .032, chips=14, chip=.18, tris=700, broken=broken)
        p.add(m, 'limestone', tuple(np.array((.86, .85, .82)) * r.uniform(.85, 1.0)), loc=(x, h * .46, z), rot=(lean, yaw, r.normal(0, .05)))


def watch(p, crag):
    """What is left of the watch platform on top, and the beam its gibbet cage hangs from."""
    r = rnd(800)
    v = crag[0]
    for k, (x, z, w, h, yaw) in enumerate(((2.6, -6.4, 4.4, 2.3, .12), (-4.4, -7.2, 3.4, 1.7, -.2))):
        q = yaw
        # It stands in the rock: from the lowest ground under its footprint up, so no end of it hangs in the air.
        feet = [(x + a * math.cos(q) + b * math.sin(q), z - a * math.sin(q) + b * math.cos(q)) for a in np.linspace(-w / 2, w / 2, 7) for b in (-.5, .5)]
        ground = [v[np.hypot(v[:, 0] - fx, v[:, 2] - fz) < .45][:, 1].max() for fx, fz in feet]
        y, h = min(ground) + .1, h * .75 + max(ground) - min(ground)
        print('  watch', k, round(y, 2), round(max(ground), 2), flush=True)
        for m in courses(w, h, 1.0, 801 + k, lambda a, h=h, w=w: h * (1.0 - .40 * abs(a / w + .18))):
            c = (m[0].min(0) + m[0].max(0)) / 2
            b = wear((m[0] - c, m[1]), int(810 + 100 * k + abs(c[0]) * 7 + c[1] * 31), .055, chips=5, chip=.2, tris=260)
            p.add(b, 'limestone', tuple(np.array((.78, .77, .74)) * r.uniform(.85, 1.05)), loc=(x + c[0] * math.cos(q) + c[2] * math.sin(q), y + c[1], z - c[0] * math.sin(q) + c[2] * math.cos(q)), rot=(0, q, 0))
    beam = remesh(move(box(.30, .34, 5.4, .03), (0, 0, 0)), .06)
    v = beam[0].copy()
    v += (fbm(v * [9, 9, .8], 1, 821) - .5)[:, None] * [.05, .05, 0]
    p.add(decimate((v, beam[1]), 700), 'wood', (.50, .46, .42), loc=(-7.4, 8.55, -1.2), rot=(-.10, .06, .04), wet=.2)
    for z in (1.12, .9):
        p.add(move(box(.36, .40, .07, .01), (-7.33, 8.78 + (z - 1) * .1, z)), 'iron', IRON)


def courses(length, height, depth, seed, top):
    """Rough rows of blocks (centred on X), each a separate solid, up to `top(x)`."""
    r = rnd(seed)
    out, y, row = [], 0.0, 0
    while y < height:
        h, x = r.uniform(.5, .66), -length / 2 - (r.uniform(.2, .5) if row % 2 else 0)
        while x < length / 2:
            w = r.uniform(.8, 1.4)
            if y == 0 or y + h * .5 < top(x + w / 2):
                out.append(move(box(w - .03, h - .02, depth * r.uniform(.9, 1.05), .03), (x + w / 2, y + h / 2 - .35, 0), (0, r.normal(0, .02), r.normal(0, .012))))
            x += w
        y += h
        row += 1
    return out


def link(size, bar):
    """One oval chain link in the XY plane, long side along X."""
    a = np.linspace(0, 2 * math.pi, 13)
    x = np.cos(a) * size * .34 + np.sign(np.cos(a)) * size * .16 * (abs(np.cos(a)) > .05)
    pts = np.stack((x, np.sin(a) * size * .33, 0 * a), 1)
    return tube(pts, bar, 5)


def chain(p, a, b, sag, size, seed, bar=None, tint=(.62, .52, .44)):
    """Links along the curve a chain hangs in from `a` to `b`, `sag` metres below the straight line."""
    a, b = np.array(a, float), np.array(b, float)
    bar = bar or size * .13
    t = np.linspace(0, 1, 400)
    c = a + (b - a) * t[:, None] - np.array([0, sag, 0]) * (4 * t * (1 - t))[:, None]
    s = np.concatenate(([0], np.cumsum(np.linalg.norm(np.diff(c, axis=0), axis=1))))
    n = max(1, int(round(s[-1] / (size * .72))))
    r = rnd(seed)
    one = link(size, bar)
    for k in range(n):
        q = (k + .5) / n * s[-1]
        at = np.array([np.interp(q, s, c[:, i]) for i in range(3)])
        d = np.array([np.interp(q + .05, s, c[:, i]) - np.interp(q - .05, s, c[:, i]) for i in range(3)])
        d /= np.linalg.norm(d)
        side = np.cross(d, [0, 0, 1.0] if abs(d[2]) < .9 else [1.0, 0, 0])
        side /= np.linalg.norm(side)
        turn = (k % 2) * math.pi / 2 + r.normal(0, .22)
        u = side * math.cos(turn) + np.cross(d, side) * math.sin(turn)
        p.add(one, 'iron', tuple(np.array(tint) * r.uniform(.8, 1.1)), loc=at, rot=np.stack((d, u, np.cross(d, u)), 1), sharp=70, ao=.85)


def ring(p, at, radius=.26):
    a = np.linspace(0, 2 * math.pi, 17)
    x, y, z = at
    p.add(tube([(x + math.cos(t) * radius, y - radius * .8 + math.sin(t) * radius, z + .05) for t in a], .045, 6), 'iron', (.66, .56, .48), sharp=70)
    p.add(box(.34, .34, .12, .02), 'iron', (.70, .62, .55), loc=(x, y + .05, z - .02))


def den():
    p = Piece('den', reach=1.6)
    crag = bluff()
    p.add(crag, 'rock', (.80, .80, .82), paint=rock_paint, sharp=46)
    q = Piece('masonry')
    portal(q)
    for mat, v, n, t, tint, wet, ao in q.parts:       # the piers' inner ends go dark with the throat
        shade, soaked = stone_paint(v, n)
        p.parts.append((mat, v, n, t, tint * shade, np.maximum(wet, soaked), ao))
    slabs(p)
    watch(p, crag)
    r = rnd(830)
    z = .55                                           # the floor: slabs hollowed by two pairs of feet
    row = 0
    while z > -5.2:
        d, x = r.uniform(.8, 1.15), -HALF - .3
        while x < HALF + .3:
            w = min(r.uniform(.9, 1.6), HALF + .35 - x)
            if w > .15:
                m = wear(box(w - .03, .3, d - .03, .02), 840 + row * 13 + int(x * 3 + 20), .05, chips=4, chip=.16, tris=120)
                f = dark(np.array([[0, 1, z - d / 2]]))[0]
                p.add(m, 'slate', tuple(np.array((.92, .92, .92)) * r.uniform(.78, 1.05) * f), loc=(x + w / 2, -.142 + r.uniform(-.012, .006), z - d / 2), rot=(r.normal(0, .008), 0, r.normal(0, .008)))
            x += w
        z -= d
        row += 1
    for k in range(14):                               # scree at the bluff's foot, on both sides of the door
        s = -1 if k % 2 else 1
        size = r.uniform(.5, 1.5)
        p.add(rock(870 + k, (size * 1.2, size * .8, size), 9, 200), 'rock', (.80, .80, .82), loc=(s * r.uniform(9.8, 14.5), size * .18, r.uniform(-2.6, -.3)), rot=(0, r.uniform(0, 6), 0))
    for s in (-1, 1):                                 # rings the chains hang from: they stay
        for y in (4.35, 2.95, 1.55):
            ring(p, (s * (HALF + .55), y, .28))
    # A binding that broke long ago: it trails from the pier out of the way, along the foot of the rock.
    chain(p, (-HALF - .55, 1.3, .36), (-6.0, .10, .28), .25, .42, 881)
    chain(p, (-6.0, .10, .28), (-9.6, .08, .12), .0, .42, 882)
    chain(p, (-7.33, 8.62, 1.02), (-7.33, 6.75, 1.02), .0, .30, 883)      # the gibbet's

    # A Brute goes under the upper two and tears the rest down.
    high = Piece('den_chains', ground=False)
    chain(high, (-HALF - .55, 3.95, .36), (HALF + .55, 3.95, .36), 1.0, .46, 891)
    chain(high, (-HALF - .55, 3.95, .50), (HALF + .55, 3.95, .52), .45, .42, 895)
    c = Piece('den_chains_low', ground=False)
    chain(c, (-HALF - .55, 2.55, .40), (HALF + .55, 3.95, .42), .95, .42, 892)
    chain(c, (-HALF - .55, 3.95, .44), (HALF + .55, 1.15, .40), .75, .42, 893)
    chain(c, (-HALF - .55, 1.15, .36), (HALF + .55, 1.15, .36), .72, .46, 894)
    return [p, high, c]
