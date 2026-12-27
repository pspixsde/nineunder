"""The toll chains and the stones they are anchored in: a dressed block on a plinth, a seal cut into each side, forged straps
over its corners to keep it from bursting, and a shackle for the chain.

Scoriath breaks one with his hands (game/include/toll_break.hpp). For that it comes apart in stages:
    anchor              whole
    anchor_runes        what burns in the cut seals
    anchor_crack_<q><r> the lines it will break along, by side (0: +Z, 1: +X, 2: -Z, 3: -X) and by distance from that side's seal
    anchor_stand        what never leaves its place; anchor_shard_<k> are the rest of it, where they sat
    anchor_heat_<k>     the broken faces of shard <k>, for the melt behind them
    anchor_rest         what is left afterwards
    anchor_bit_*        chips and glowing crumbs, thrown many times over
The shackle's height is kShackleHeight (bridge_chain.hpp), the footprint its collider in prop_shapes.cpp.
"""
import math

import numpy as np
from kit_breakables import IRON, Thing
from kit_journey import RUST, loft
from kit_lib import *

PI = math.pi
rnd = np.random.default_rng
TURNS = [euler((0, k * PI / 2, 0)) for k in range(4)]                  # from the +Z side to each of the four
FOOT, HEAD = .27, 1.92      # the block stands on its plinth, and ends under the shackle
SEAL = 1.10                 # the middle of a seal: his palms go onto it
CUT = .046                  # how deep the seals are cut


def half(y):
    """From the middle of the block to one of its four sides."""
    return np.interp(y, [FOOT, .42, 1.62, 1.70, HEAD], [.90, .885, .815, .85, .85])


def octagon(h, corner, y):
    """A square with its corners cut off, `corner` along each side."""
    c = h - corner
    return [(h, y, -c), (h, y, c), (c, y, h), (-c, y, h), (-h, y, c), (-h, y, -c), (-c, y, -h), (c, y, -h)]


def stained(p, n):
    """Rust under the iron, soot round the seals, rain down the sides."""
    side = np.maximum(abs(p[:, 0]), abs(p[:, 2]))
    along = np.minimum(abs(p[:, 0]), abs(p[:, 2]))
    corner = smooth(.42, .66, along) * smooth(.75, .6, abs(n[:, 1]))
    rust = corner * smooth(.40, .62, fbm(p * [1, .22, 1], 3.2, 1861)) * .75
    rust = np.maximum(rust, smooth(.9, .3, np.hypot(p[:, 0], p[:, 2])) * smooth(1.7, 1.85, p[:, 1]) * .55)
    far = np.hypot(along, p[:, 1] - SEAL)
    soot = smooth(.60, .30, far + (fbm(p, 3.4, 1862) - .5) * .35) * smooth(.6, .8, side) * .5
    soot = np.maximum(soot, smooth(.02, -.02, side - half(p[:, 1]) + .030) * smooth(.52, .46, far) * smooth(.7, .78, side) * .55)     # the cuts themselves
    rain = smooth(.52, .70, fbm(p * [1, .12, 1], 4.1, 1863)) * smooth(.7, .3, abs(n[:, 1])) * .28
    dark = 1 - np.maximum(soot, rain)
    c = dark[:, None] * (1 - rust[:, None] * (1 - np.array([.62, .40, .27])))
    return c, smooth(.4, .0, p[:, 1]) * .2


def strokes(k):
    """The seal of side `k`: straight cuts ((x, y), (x, y), width) round its middle."""
    r = rnd(1820 + k)
    out = []
    ring = [(math.cos(i * PI / 12) * q, math.sin(i * PI / 12) * q) for i, q in enumerate(.43 + r.normal(0, .007, 24))]
    for i in range(24):                                    # a ring cut by hand, not quite closed
        if i not in (5 + 3 * k, 17 - 2 * k):
            out.append((ring[i], ring[(i + 1) % 24], r.uniform(.030, .040)))
    for i in range(12):                                    # what is still owed, counted round it
        a = i * PI / 6 + .13
        if r.random() < .8:
            a, b, q = a + r.normal(0, .04), a + r.normal(0, .06), r.uniform(.28, .32)
            out.append(((math.cos(a) * .37, math.sin(a) * .37), (math.cos(b) * q, math.sin(b) * q), r.uniform(.022, .030)))
    signs = (                                              # each side says it another way
        ((0, -.25), (0, .25)), ((0, .25), (.15, .10)), ((.15, .10), (0, -.02)), ((0, -.02), (-.16, -.15)),
        ((-.15, .22), (-.15, -.22)), ((-.15, .22), (.15, -.08)), ((.15, .22), (.15, -.22)), ((-.15, -.05), (.02, -.20)),
        ((-.15, .24), (-.15, -.10)), ((-.15, -.10), (.15, -.10)), ((.15, -.10), (.15, .10)), ((0, .24), (0, -.26)),
        ((-.16, .0), (0, .22)), ((0, .22), (.16, .0)), ((.16, .0), (0, -.22)), ((0, .05), (0, -.26)))
    return out + [(a, b, .046) for a, b in signs[k * 4:k * 4 + 4]]


def in_face(k, stroke, wide, deep, front):
    """A bar along a cut: `wide` times its width, from `front` metres before the side to `deep` metres behind it."""
    (x0, y0), (x1, y1), w = stroke
    y = (y0 + y1) / 2 + SEAL
    lean = math.atan2(half(1.62) - half(.42), 1.2)
    m = box(math.hypot(x1 - x0, y1 - y0) + w * wide * .9, w * wide, front + deep)
    m = move(m, ((x0 + x1) / 2, (y0 + y1) / 2, (front - deep) / 2), (0, 0, math.atan2(y1 - y0, x1 - x0)))
    m = move(m, (0, SEAL, float(half(SEAL))), (lean, 0, 0))
    return m[0] @ TURNS[k].T, m[1]


def strap(q):
    """Flat iron from the plinth up one corner, bent over the edge and in to the middle: rows for loft()."""
    d = np.array([math.sin(q), 0, math.cos(q)])
    s = np.array([d[2], 0, -d[0]])
    reach = lambda y: float(half(y)) * math.sqrt(2) - .20 / math.sqrt(2) + .012    # the cut-off corner lies this far out
    path = [(reach(y) + .02 * math.sin(y * 5 + q * 3) * .4, y) for y in np.linspace(.16, 1.80, 12)]
    top = reach(1.80)
    path += [(top - .01, 1.90), (top - .05, 1.955), (top - .14, 1.975), (top - .35, 1.975), (.34, 1.985)]
    rows = []
    for i, (r, y) in enumerate(path):
        a, b = path[max(i - 1, 0)], path[min(i + 1, len(path) - 1)]
        t = np.array([b[0] - a[0], b[1] - a[1]]) / math.hypot(b[0] - a[0], b[1] - a[1])
        out = d * t[1] + np.array([0, -t[0], 0])
        w = .118 - .010 * math.sin(i * 1.7 + q)
        c = d * r + np.array([0, y, 0])
        rows.append([c + s * u * w + out * v for u, v in ((-1, -.03), (1, -.03), (1, .018), (.86, .034), (-.86, .034), (-1, .018))])
    return loft(rows), path, d, s


def surface_lines(t, groups, of):
    """Where the cells of a shattered solid meet its surface: [(from, to, normal)], every line once."""
    seen, out = set(), []
    for g in groups:
        for m, mat, tint, kw in t.groups[g]:
            if kw.get('paint') is not of or not len(m[1]):
                continue
            v, f = m
            key = np.round(v, 3)
            ids = {}
            at = np.array([ids.setdefault(tuple(q), len(ids)) for q in key])
            n = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]])
            n /= np.maximum(np.linalg.norm(n, axis=1), 1e-12)[:, None]
            edges = {}
            for i, tri in enumerate(f):
                for a, b in ((0, 1), (1, 2), (2, 0)):
                    edges.setdefault(tuple(sorted((at[tri[a]], at[tri[b]]))), []).append((i, tri[a], tri[b]))
            for own in edges.values():
                if len(own) == 1:
                    i, a, b = own[0]
                    if np.linalg.norm(v[a] - v[b]) < .004:
                        continue
                    name = tuple(np.round((v[a] + v[b]) / 2 / .012).astype(int))
                    if name not in seen:
                        seen.add(name)
                        out.append((v[a], v[b], n[i]))
    return out


def crack(lines, seed):
    """Ribbons over the lines, wider here and hair-thin there, a few millimetres off the stone."""
    a, b, n = (np.array(q) for q in zip(*lines))
    d = b - a
    d /= np.linalg.norm(d, axis=1)[:, None]
    s = np.cross(n, d)
    wide = lambda p: (.004 + .030 * smooth(.38, .72, fbm(p, 2.6, seed)))[:, None]
    up = n * .006
    v = np.stack((a - s * wide(a) + up - d * .004, a + s * wide(a) + up - d * .004, b + s * wide(b) + up + d * .004, b - s * wide(b) + up + d * .004), 1).reshape(-1, 3)
    k = np.arange(len(a)) * 4
    return v, np.concatenate((np.stack((k, k + 1, k + 2), 1), np.stack((k, k + 2, k + 3), 1)))


def finer(m, size):
    """Splits long triangles, so that the melt on a broken face has something to bend."""
    v, f = m
    while True:
        e = np.stack([np.linalg.norm(v[f[:, i]] - v[f[:, (i + 1) % 3]], axis=1) for i in range(3)], 1)
        big = e.max(1) > size
        if not big.any() or len(f) > 1500:
            return v, f
        k = e[big].argmax(1)
        t = f[big]
        i = np.arange(len(t))
        a, b, c = t[i, k], t[i, (k + 1) % 3], t[i, (k + 2) % 3]
        m_ = len(v) + i
        v = np.concatenate((v, (v[a] + v[b]) / 2))
        f = np.concatenate((f[~big], np.stack((a, m_, c), 1), np.stack((m_, b, c), 1)))


def link(length, bar):
    """One chain link, long side along X: forged round, thinner at the ends where the next one has worn it."""
    r = length * .33
    flat = length / 2 - bar - r + bar
    a = np.linspace(-PI / 2, PI / 2, 9)
    right = [(flat + math.cos(q) * r, math.sin(q) * r, 0) for q in a]
    left = [(-flat - math.cos(q) * r, -math.sin(q) * r, 0) for q in a]
    pts = np.array(right + [(0, r, 0)] + left + [(0, -r, 0)] + right[:1])
    worn = np.array([1 - .20 * smooth(.55, 1.0, abs(p[0]) / (length / 2)) for p in pts])
    return tube(pts, bar * worn, 8)


def tolls():
    one = Piece('toll_link', ground=False)
    one.add(link(1.30, .125), 'iron', (.74, .62, .53), sharp=70, ao=.9)
    r = rnd(1810)
    t = Thing('anchor', reach=.9)

    # The plinth: two courses, sunk on one side.
    low = wear(loft([octagon(h, .30, y) for h, y in ((1.02, -.14), (1.02, .12), (.985, .155))]), 1801, .035, chips=20, chip=.20, rough=.012, tris=1700)
    t.add('plinth', low, 'limestone', (.70, .68, .66), sharp=36, paint=stained)

    # The block, one corner of its head broken away, and the seals cut into it afterwards: their edges stay crisp.
    block = loft([octagon(float(half(y)), .20, y) for y in (.10, FOOT, .42, 1.02, 1.62, 1.70, 1.80, HEAD)])
    block = wear(block, 1800, .028, chips=34, chip=.17, rough=.011, tris=7000,
                 broken=lambda x, z: 1.99 - np.maximum(0, x * .75 + z * .62 - .66) * 1.5 - np.maximum(0, -x * .8 + z * .3 - .72) * .9)
    seals = [strokes(k) for k in range(4)]
    whole = len(block[1])
    block = largest(cut(block, join(*[in_face(k, s, 1, CUT, .12) for k in range(4) for s in seals[k]]), crossing=True))
    assert len(block[1]) > whole, 'the seals ate the block'
    t.add('body', block, 'limestone', (.80, .78, .75), sharp=34, paint=stained)

    # Straps over the corners, a collar round the head, bolts.
    for k in range(4):
        m, path, d, s = strap(k * PI / 2 + PI / 4)
        t.add(f'strap{k}', m, 'iron', IRON, sharp=40)
        for i in (1, 4, 7, 10):
            c = d * (path[i][0] + .036) + [0, path[i][1], 0]
            t.add(f'strap{k}', move(ball(.036, 2, (1, 1, .62)), c, (0, k * PI / 2 + PI / 4, 0)), 'iron', RUST, sharp=50)
        i = 14
        t.add(f'strap{k}', move(ball(.036, 2, (1, .62, 1)), d * path[i][0] + [0, path[i][1] + .036, 0]), 'iron', RUST, sharp=50)
    for y, name in ((1.735, 'collar'), (.36, 'girdle')):
        h = float(half(y))
        for k in range(4):
            wide = .055 if name == 'collar' else .045
            bow = [(x, y + .010 * math.sin(x * 4 + k), h + .010 + .006 * math.cos(x * 3)) for x in np.linspace(-(h - .17), h - .17, 7)]
            rows = [[np.array(p) + q for q in ((0, -wide, -.03), (0, wide, -.03), (0, wide, .012), (0, wide * .8, .026), (0, -wide * .8, .026), (0, -wide, .012))] for p in bow]
            m = loft(rows)
            t.add(f'{name}{k}', (m[0] @ TURNS[k].T, m[1]), 'iron', IRON, sharp=40)

    # The cap the straps run to, two eyes on it, the pin through them and the shackle.
    t.add('shackle', lathe([(.43, 1.94), (.43, 1.995), (.40, 2.02), (.16, 2.03), (.13, 2.05)], 20), 'iron', IRON, sharp=40)
    for s in (-1, 1):
        ear = loft([[(s * .43 + dx, y, z) for y, z in ((1.93, -.16), (2.02, -.15), (2.12, -.09), (2.155, 0), (2.12, .09), (2.02, .15), (1.93, .16))] for dx in (-.045, .045)])
        t.add('shackle', ear, 'iron', IRON, sharp=40)
        t.add('shackle', lathe([(.12, 0), (.12, .10), (.105, .115)], 6), 'iron', RUST, loc=(s * .80, 2.02, 0), rot=(0, 0, -s * PI / 2), sharp=30)
    t.add('shackle', rod((-.90, 2.02, 0), (.90, 2.02, 0), .062, 12), 'iron', RUST, sharp=60)
    a = np.linspace(-.10, PI + .10, 25)
    bow = np.array([(math.cos(q) * .62, 2.02 + max(math.sin(q), -.1) * .85, 0) for q in a])
    thick = .115 + .030 * np.sin(np.clip(a, 0, PI)) + .035 * smooth(.35, .0, np.minimum(abs(a), abs(PI - a)))
    t.add('shackle', tube(bow, thick, 12), 'iron', RUST, sharp=70)

    # It breaks into its foot, which stays, and blocks round the seals: smaller where his hands go in.
    seeds = [(0, .10, .22), (.36, .12, -.36), (-.52, .14, -.16)]
    for k in range(4):
        turn = TURNS[k]
        for x, y, z in ((-.30, 1.28, .58), (.24, 1.02, .62), (-.22, .74, .60), (.42, 1.52, .55), (.40, .56, .56), (-.62, .98, .62)):
            seeds.append(turn @ (np.array([x, y, z]) + r.normal(0, .055, 3)))
    seeds += [(-.12, 1.74, .10), (.20, 1.05, -.10), (-.1, .62, 0)]
    t.shatter('body', seeds, (1.10, 1.0, .92))
    base = [g for g in ('body00', 'body01', 'body02', 'plinth', 'girdle0', 'girdle1', 'girdle2', 'girdle3') if g in t.groups]
    body = [g for g in t.groups if g.startswith('body')]
    names = [g for g in t.groups if g not in base]
    print('  cells', len(body), 'flying', len(names), flush=True)

    rest = sum((t.moved(g) for g in base), [])
    lying = [g for g in names if g.startswith('body')]
    size = {g: np.ptp(np.concatenate([m[0][m[1]].reshape(-1, 3) for m, *_ in t.groups[g] if len(m[1])]), axis=0).prod() for g in lying}
    lying = sorted(lying, key=size.get)[-9:]
    for k, g in enumerate(lying + ['strap0', 'strap2', 'collar1']):
        q, d = k * 2.4 + r.uniform(0, .5), r.uniform(1.25, 2.1)
        face = t.centre(g) * [1, 0, 1] + [.01, .1, 0]
        rest += t.laid(g, (math.cos(q) * d, math.sin(q) * d), r.uniform(0, 6), face, r.normal(0, .12), sink=.03)
    out = [t.piece('', t.whole), t.piece('_rest', rest), t.piece('_stand', [p for g in base for p in t.groups[g]])]
    for k, g in enumerate(names):
        out.append(t.piece(f'_shard_{k:02d}', t.groups[g]))
        hot = Piece(f'anchor_heat_{k:02d}', ground=False)
        for m, mat, tint, kw in t.groups[g]:
            if g in body and kw.get('paint') is not stained and len(m[1]):
                v, f = finer(m, .16)
                n = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]])
                n /= np.maximum(np.linalg.norm(n, axis=1), 1e-12)[:, None]
                hot.add(((v[f] + n[:, None] * .004).reshape(-1, 3), np.arange(len(f) * 3).reshape(-1, 3)), 'glow')
        if hot.parts:
            out.append(hot)

    lines = surface_lines(t, body, stained)
    mid = np.array([(a + b) / 2 for a, b, _ in lines])
    side = np.where(abs(mid[:, 2]) >= abs(mid[:, 0]), np.where(mid[:, 2] > 0, 0, 2), np.where(mid[:, 0] > 0, 1, 3))
    along = np.where(side % 2 == 0, mid[:, 0], mid[:, 2])
    far = np.where(mid[:, 1] > HEAD - .08, 9, np.hypot(along, mid[:, 1] - SEAL)) + (fbm(mid, 3, 1870) - .5) * .25
    step = np.digitize(far, [.36, .66])
    for q in range(4):
        for k in range(3):
            own = [lines[i] for i in np.flatnonzero((side == q) & (step == k))]
            assert own, f'no cracks on side {q}, ring {k}'
            p = Piece(f'anchor_crack_{q}{k}', ground=False)
            out.append(p.add(crack(own, 1871), 'glow'))

    runes = Piece('anchor_runes', ground=False)            # the binding burns in the bottom of its cuts
    for k in range(4):
        for s in seals[k]:
            runes.add(in_face(k, s, .70, CUT - .002, -.024), 'glow')
    out.append(runes)

    for k in range(7):                                     # chips and crumbs
        p = Piece(f'anchor_bit_shard_{k:02d}', ground=False)
        out.append(p.add(rock(1880 + k, (r.uniform(.10, .20), r.uniform(.06, .12), r.uniform(.07, .14)), 9, 46), 'limestone', (.92, .86, .80), sharp=24, ao=.9))
    for k in range(5):
        p = Piece(f'anchor_bit_ember_{k:02d}', ground=False)
        out.append(p.add(rock(1890 + k, (r.uniform(.08, .15), r.uniform(.05, .09), r.uniform(.06, .11)), 9, 40), 'limestone', (.6, .5, .45), sharp=24, ao=.9))
    return [one, *out]
