"""Builds the Arena I model kit (assets/models/env/arena_<group>.glb).

    python assets/source/env/textures.py            # first: the wall is displaced by its texture
    blender -b --factory-startup -P assets/source/env/kit.py -- columns ruins iron wall gate

Sizes follow the scale contract in docs/LEVELS.md and the colliders in game/src/prop_shapes.cpp.
"""
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import numpy as np
from kit_lib import *

PI = math.pi
STONE = (1.0, .99, .96)
rnd = np.random.default_rng


# ---- Columns -------------------------------------------------------------------------------------------

def fluted(height, r0=.5, r1=.44, flutes=20, y0=0.0, turn=0.0, lip=.012):
    """One column drum with concave flutes; `lip` rounds its top and bottom joint."""
    def ring(a, r, y):
        t = (a + turn) * flutes / (2 * PI) % 1
        return r * (1 - .125 * np.abs(np.sin(t * PI)) ** .75)
    rad = lambda y: r0 + (r1 - r0) * y + .012 * math.sin(y * PI)
    ys = [0, lip, *np.linspace(.12, height - .12, max(2, int(height / .4))), height - lip, height]
    prof = [(rad((y0 + y) / 6.4) - (lip if k in (0, len(ys) - 1) else 0), y) for k, y in enumerate(ys)]
    return lathe(prof, flutes * 8, ring)


def base():
    """Plinth and Attic base, 0.56 m high."""
    torus = [(.50, .40), (.60, .405), (.665, .43), (.68, .465), (.66, .50), (.60, .515), (.565, .53), (.56, .55),
             (.60, .565), (.615, .59), (.60, .615), (.53, .63), (.46, .64)]
    return join(move(box(1.5, .40, 1.5, .02), (0, .20, 0)), lathe(torus, 56))


def capital(y):
    """Doric: neck rings, echinus, abacus; 0.55 m high."""
    prof = [(.42, y - .06), (.455, y - .02), (.45, y + .03), (.475, y + .045), (.475, y + .065), (.50, y + .08), (.60, y + .17),
            (.67, y + .26), (.68, y + .305), (.60, y + .33)]
    return join(lathe(prof, 56), move(box(1.45, .24, 1.45, .015), (0, y + .43, 0)))


def shaft(height, seed, x=0.0, broken=False):
    """Stacked drums, each settled a little out of true."""
    r = rnd(seed)
    y, out = 0.0, []
    while y < height - .05:
        h = min(height - y, r.uniform(1.35, 1.85))
        if height - y - h < .5:
            h = height - y
        out.append(move(fluted(h - .012, y0=y, turn=r.uniform(-.03, .03)), (x + r.normal(0, .008), .56 + y, r.normal(0, .008))))
        y += h
    return out


def column(name, height, seed, full):
    p = Piece(name)
    top = .56 + height
    if full:
        p.add(wear(join(base(), *shaft(height, seed)), seed, .028, chips=22, chip=.13, tris=14000, edge=.45, rounds=4), 'limestone', STONE, uv=('cyl', .5))
        p.add(wear(capital(top), seed + 3, .025, chips=14, chip=.17, tris=3200), 'limestone', (.97, .96, .93))
    else:
        slope = rnd(seed).uniform(-.5, .5, 2)
        snapped = lambda x, z: top - .12 + slope[0] * x + slope[1] * z
        p.add(wear(join(base(), *shaft(height + .5, seed)), seed, .026, chips=16, chip=.16, tris=9000, edge=.45, rounds=4, broken=snapped), 'limestone', STONE, uv=('cyl', .5))
    return p


def fallen(p, length, seed, loc, yaw, r=.48):
    """A drum on its side (its axis along X before `yaw`)."""
    d = move(fluted(length, r0=r, r1=r - .02), (0, -length / 2, 0))
    d = wear(d, seed, .026, chips=10, chip=.2, tris=4600, edge=.45, rounds=4, broken=lambda x, z: length * .46 + .25 * x)
    p.add(d, 'limestone', (.95, .94, .91), uv=('cyl', .5), loc=loc, rot=(0, yaw, PI / 2))


def debris(p, spots, seed, lo=.12, hi=.4, mat='limestone', tris=130):
    r = rnd(seed)
    for k, (x, z) in enumerate(spots):
        s = r.uniform(lo, hi)
        if r.random() < .5:
            m = rock(seed * 31 + k, (s * 1.3, s * .8, s), 9, tris)
        else:
            m = wear(box(s * 1.5, s * .8, s), seed * 31 + k, max(.02, s * .09), chips=6, chip=s * .4, tris=tris)
        p.add(m, mat, (.9, .89, .86), loc=(x, s * .22, z), rot=(r.normal(0, .25), r.uniform(0, 6), r.normal(0, .25)))


def ring_spots(seed, n, r0, r1, a0=0.0, a1=2 * PI):
    r = rnd(seed)
    a, d = r.uniform(a0, a1, n), r.uniform(r0, r1, n)
    return list(zip(np.cos(a) * d, np.sin(a) * d))


def entablature(span, broken, seed):
    """Architrave (two stones), triglyph frieze, cornice; bottom at y = 0, along X."""
    r = rnd(seed)
    parts = [move(box(span / 2 - .012, .68, 1.1, .015), (-span / 4, .34, 0)), move(box(span / 2 - .012, .68, 1.1, .015), (span / 4, .34, 0)),
             move(box(span + .06, .07, 1.2, .01), (0, .71, 0)), move(box(span - .1, .46, 1.0, .01), (0, .97, 0))]
    n = int(span / .8)
    for k in range(n):
        x = (k + .5) / n * (span - .2) - (span - .2) / 2
        for side in (-1, 1):
            for g in (-.13, 0, .13):
                parts.append(move(box(.095, .44, .08, .01), (x + g, .97, side * .52)))
    corn = [move(box(span + .3, .09, 1.35, .01), (0, 1.245, 0)), move(box(span + .55, .15, 1.6, .02), (0, 1.36, 0))]
    if broken:
        return join(*parts)
    # The cornice has lost a stretch.
    gone = box(span * .3, .5, 2)
    return join(*parts, *[cut(c, move(gone, (span * .27, 1.38, .3), (0, .25, .1))) for c in corn])


def arch(name, broken):
    p = Piece(name)
    half, full = 2.4, 5.4
    left = move(join(base(), *shaft(full, 41)), (-half, 0, 0))
    p.add(wear(move(left, (half, 0, 0)), 42, .028, chips=20, chip=.13, tris=12000, edge=.45, rounds=4), 'limestone', STONE, uv=('cyl', .5), loc=(-half, 0, 0))
    p.add(wear(capital(.56 + full), 43, .025, chips=14, chip=.17, tris=2800), 'limestone', (.97, .96, .93), loc=(-half, 0, 0))
    if broken:
        s = lambda x, z: 2.5 + .35 * x - .3 * z
        p.add(wear(join(base(), *shaft(2.5, 45)), 45, .026, chips=16, chip=.16, tris=8000, edge=.45, rounds=4, broken=s), 'limestone', STONE, uv=('cyl', .5), loc=(half, 0, 0))
        e = wear(move(entablature(6.4, True, 7), (0, -.5, 0)), 46, .035, chips=30, chip=.3, tris=6500)
        p.add(e, 'limestone', (.95, .94, .91), loc=(.8, .47, 1.8), rot=(.12, .3, .015))
        debris(p, [(-2.9, 2.6), (3.9, 3.1), (2.2, -1.5), (4.1, .9), (-1.2, 3.1)], 8)
    else:
        p.add(wear(join(base(), *shaft(full, 47)), 47, .028, chips=20, chip=.13, tris=12000, edge=.45, rounds=4), 'limestone', STONE, uv=('cyl', .5), loc=(half, 0, 0))
        p.add(wear(capital(.56 + full), 48, .025, chips=14, chip=.17, tris=2800), 'limestone', (.97, .96, .93), loc=(half, 0, 0))
        p.add(wear(entablature(6.4, False, 9), 49, .033, chips=46, chip=.24, tris=11000), 'limestone', (.98, .97, .94), loc=(0, 6.51, 0))
    return p


def columns():
    broken = column('pillar_1', 2.6, 21, False)
    fallen(broken, 1.6, 22, (1.9, .47, .5), .4)
    fallen(broken, 1.2, 23, (3.3, .46, 1.6), 1.1, .47)
    debris(broken, ring_spots(24, 7, 1.0, 1.7), 24, .08, .26)
    stub = column('pillar_2', 1.0, 31, False)
    debris(stub, ring_spots(32, 6, .95, 1.6), 32, .08, .3)
    full = column('pillar_0', 6.4, 11, True)
    debris(full, ring_spots(12, 4, 1.0, 1.5), 12, .07, .2)
    return [full, broken, stub]


def arches():
    return [arch('arch_0', False), arch('arch_1', True)]


# ---- Ruins, rocks, bones -------------------------------------------------------------------------------

def courses(length, height, depth, seed, broken_top=None, rowh=.42, blocks=(.6, 1.15)):
    """Coursed dressed blocks (centred on X), as separate solids."""
    r = rnd(seed)
    out, y, row = [], 0.0, 0
    while y < height - .1:
        h = min(rowh * r.uniform(.88, 1.12), height - y)
        x = -length / 2 - (r.uniform(.1, .4) if row % 2 else 0)
        while x < length / 2 - .06:
            w = r.uniform(*blocks)
            a, b = max(x, -length / 2), min(x + w, length / 2)
            x += w
            if b - a < .12:
                continue
            if broken_top is not None and y + h * .5 > broken_top((a + b) / 2):
                continue
            j = r.normal(0, .009, 3)
            out.append(move(box(b - a - .018, h - .014, depth + r.uniform(-.05, .05), .018), ((a + b) / 2 + j[0], y + h / 2, j[2]), (0, r.normal(0, .012), r.normal(0, .006))))
        y += h
        row += 1
    return out


def ruins():
    out = []
    a = Piece('ruin_0')  # an old altar block, split, with its cap slab knocked askew
    body = join(move(box(2.16, .16, 2.16, .02), (0, .08, 0)), move(box(1.92, .70, 1.92, .02), (0, .5, 0)), move(box(2.08, .13, 2.08, .02), (0, .9, 0)))
    a.add(wear(body, 61, .032, chips=30, chip=.26, tris=5200), 'limestone', STONE)
    a.add(wear(box(1.0, .24, .85, .02), 62, .028, chips=12, chip=.2, tris=1100), 'limestone', (.93, .92, .89), loc=(.45, 1.07, -.3), rot=(.03, .3, -.02))
    debris(a, ring_spots(63, 8, 1.35, 1.9), 63, .1, .32)
    out.append(a)

    b = Piece('ruin_1')  # broken wall run: 2.8 x 2.3 m, stepped down to one side
    top = lambda x: 2.35 if x < -.55 else (1.75 if x < -.1 else (1.32 if x < .85 else .95))
    b.add(wear(join(move(box(2.9, .22, .86, .02), (0, .11, 0)), *courses(2.8, 2.3, .68, 64, top)), 64, .03, chips=44, chip=.2, tris=9000), 'limestone', STONE)
    b.add(wear(box(.62, .42, .5, .02), 65, .025, chips=10, chip=.18, tris=700), 'limestone', (.93, .92, .89), loc=(1.7, .2, .6), rot=(.08, .6, .05))
    debris(b, [(x, z) for x, z in ring_spots(66, 12, .75, 1.9) if abs(z) > .5], 66, .09, .3)
    out.append(b)

    r = rnd(70)
    for k in range(6):  # boulders, about 1 m across, sunk a little
        s = (r.uniform(1.0, 1.35), r.uniform(.65, .95), r.uniform(.85, 1.1))
        p = Piece(f'rock_{k}')
        p.add(rock(700 + k, s, 8, 1500, .12), 'rock', (1.0, 1.0, 1.0), loc=(0, s[1] * .28, 0), sharp=34)
        out.append(p)
    for k in range(3):  # spills of broken stone, ~2 m
        p = Piece(f'rubble_{k}')
        debris(p, ring_spots(80 + k, 15, .05, 1.05), 80 + k, .12, .5, 'limestone' if k else 'rock', 160)
        out.append(p)
    for k in range(3):  # squared blocks lying about, ~0.9 m
        p = Piece(f'block_{k}')
        s = [(1.0, .5, .62), (.75, .46, .7), (1.35, .42, .55)][k]
        p.add(wear(box(*s, .02), 90 + k, .026, chips=14, chip=.2, tris=900), 'limestone', (.95, .94, .91), loc=(0, s[1] * .42, 0), rot=(.06 * (k - 1), 0, .07 - .05 * k))
        out.append(p)
    for k in range(3):  # mooring posts, 3.2 m, split and rotted at the head
        p = Piece(f'post_{k}', ground=False)
        n = 14
        def ring(a, rad, y, k=k):
            return rad * (1 + .10 * np.sin(a * 3 + k) + .06 * np.sin(a * 7 + y * .8 + k * 2))
        v, f = lathe([(.14, 0), (.145, .8), (.135, 1.6), (.125, 2.3), (.12, 2.75), (.115, 3.0), (.10, 3.2)], n, ring)
        head = v[:, 1] > 2.9
        v[head, 1] += (vnoise(v[head] * 14, k) - .6) * .7
        p.add((v, f), 'wood', (.62, .58, .54), sharp=50, uv=('cyl', .16), wet=.3)
        for y in (2.1, 2.2):
            p.add(tube([(math.cos(a) * .15, y + .02 * math.sin(a * 2), math.sin(a) * .15) for a in np.linspace(0, 2 * PI, 15)], .022, 5), 'wood', (.45, .40, .33))
        out.append(p)
    for k in range(3):  # dead grass, ~0.5 m tufts
        p = Piece(f'grass_{k}', reach=.3)
        g = rnd(95 + k)
        vs, fs = [], []
        for b in range(46):
            a, d = g.uniform(0, 2 * PI), g.uniform(0, .16) ** 1.0
            h, lean, w = g.uniform(.18, .48), g.uniform(.1, .75), g.uniform(.006, .012)
            root = np.array([math.cos(a) * d, -.02, math.sin(a) * d])
            out_d = np.array([math.cos(a), 0, math.sin(a)]) * lean
            side = np.array([-math.sin(a), 0, math.cos(a)]) * w
            pts = [root + out_d * h * t * t + np.array([0, h * (t - .28 * lean * t * t), 0]) for t in (0, .4, .75, 1)]
            n0 = len(vs)
            for q, s in zip(pts, (1, .85, .55, .05)):
                vs += [q - side * s, q + side * s]
            for i in range(3):
                q = n0 + i * 2
                fs += [[q, q + 1, q + 3], [q, q + 3, q + 2], [q, q + 3, q + 1], [q, q + 2, q + 3]]
        p.add((np.array(vs), np.array(fs)), 'wood', (1.0, .92, .62), up=True)
        out.append(p)
    return out + distant()


def far_column(height, broken=None):
    """A light column for the ruins out in the mist (~900 triangles)."""
    def ring(a, r, y):
        return r * (1 - .1 * np.abs(np.sin(a * 5)) ** .75)
    rough = [(.46 - .05 * t, .6 + t * height + (.0 if t else .02)) for t in (0, .33, .66, 1)]
    col = lathe(rough, 40, ring)
    if broken is not None:
        v = col[0]
        head = v[:, 1] > .6 + height * .9
        v[head, 1] += (vnoise(v[head] * 3, broken) - .7) * 1.4
    return join(move(box(1.5, .42, 1.5, .03), (0, .2, 0)), lathe([(.5, .4), (.67, .45), (.6, .53), (.5, .62)], 20), col)


def distant():
    out = []
    p = Piece('far_pillar')
    p.add(join(far_column(6.2), lathe([(.42, 6.7), (.66, 7.0), (.7, 7.08)], 20), move(box(1.42, .26, 1.42, .03), (0, 7.2, 0))), 'limestone', STONE)
    out.append(p)
    p = Piece('far_stub')
    p.add(far_column(2.9, 5), 'limestone', STONE)
    out.append(p)
    p = Piece('far_arch')
    for x in (-2.4, 2.4):
        p.add(join(far_column(5.2), lathe([(.42, 5.7), (.66, 6.0), (.7, 6.08)], 20), move(box(1.42, .26, 1.42, .03), (0, 6.2, 0))), 'limestone', STONE, loc=(x, 0, 0))
    beam = entablature(6.4, False, 9)
    p.add(decimate(remesh(beam, .09), 1500), 'limestone', (.95, .94, .91), loc=(0, 6.3, 0))
    out.append(p)
    return out


def femur(length, seed):
    r = .033
    m = join(tube([(-length / 2, 0, 0), (-length / 4, .012, 0), (0, .018, 0), (length / 4, .012, 0), (length / 2, 0, 0)], [r * 1.15, r * .85, r * .8, r * .85, r * 1.2], 10),
             move(ball(r * 1.5, 2), (length / 2, 0, r * .8)), move(ball(r * 1.35, 2), (length / 2, 0, -r * .8)),
             move(ball(r * 1.55, 2), (-length / 2, .01, r * .9)), move(ball(r * 1.15, 2), (-length / 2 + .02, 0, -r * .8)))
    return decimate(remesh(m, .011), 420)


def skull(seed):
    """A horned lesser-demon skull, 0.42 m long, face toward +Z, resting on its jaw."""
    head = join(move(ball(.155, 3, (1, .95, 1.12)), (0, .21, -.05)), move(ball(.10, 3, (1.05, .8, 1.2)), (0, .13, .10)),
                move(box(.15, .07, .16, .02, 2), (0, .075, .15)), move(ball(.05, 2, (1.2, .7, 1)), (.09, .17, .09)), move(ball(.05, 2, (1.2, .7, 1)), (-.09, .17, .09)),
                move(box(.23, .035, .06, .012, 2), (0, .235, .095)))
    head = remesh(head, .013)
    head = cut(head, move(ball(.044, 2, (1.1, .95, 1.3)), (.062, .185, .15)), move(ball(.044, 2, (1.1, .95, 1.3)), (-.062, .185, .15)),
               move(ball(.024, 2, (.8, 1.3, 1.5)), (0, .12, .215)), move(box(.12, .012, .1), (0, .066, .20)))
    v, f = remesh(head, .009)
    v = v + normals((v, f)) * ((fbm(v, 26, seed) - .5) * .008)[:, None]
    return decimate((v, f), 1500)


def bones(name, count, skulls, spread, seed):
    p = Piece(name, reach=.35)
    r = rnd(seed)
    tone = lambda: tuple(np.array([.98, .93, .80]) * r.uniform(.72, 1.0))
    for k in range(count):
        a, d = r.uniform(0, 2 * PI), r.uniform(0, spread)
        p.add(femur(r.uniform(.38, .66), k), 'bone', tone(), loc=(math.cos(a) * d, .04 + .03 * (k % 3), math.sin(a) * d), rot=(r.uniform(0, 6), r.uniform(0, PI), r.normal(0, .08)))
    for k in range(count):  # ribs
        a, d, s = r.uniform(0, 2 * PI), r.uniform(0, spread), r.uniform(.16, .24)
        arc = [(math.cos(t) * s, .012 * math.sin(3 * t), math.sin(t) * s * 1.2) for t in np.linspace(.2, 2.6, 9)]
        p.add(tube(arc, np.linspace(.013, .007, 9), 6), 'bone', tone(), loc=(math.cos(a) * d, .025, math.sin(a) * d), rot=(r.normal(0, .3), r.uniform(0, 6), r.normal(0, .3)))
    for k in range(skulls):
        a, d = r.uniform(0, 2 * PI), spread * r.uniform(.25, .7)
        yaw, tilt = r.uniform(-1.2, 1.2), r.normal(0, .18)
        at = (math.cos(a) * d, 0, math.sin(a) * d)
        p.add(skull(seed + k), 'bone', (.95, .90, .78), loc=at, rot=(tilt, yaw, r.normal(0, .15)))
        for s in (-1, 1):
            horn = [(s * (.10 + .17 * math.sin(t)), .28 + .13 * t, -.06 - .16 * t * t) for t in np.linspace(0, 1.5 if k or s > 0 else .8, 9)]
            p.add(tube(horn, np.linspace(.034, .006, 9), 8), 'bone', (.42, .38, .33), loc=at, rot=(tilt, yaw, 0))
    return p


# ---- Iron --------------------------------------------------------------------------------------------

IRON = (.95, .93, .92)


def iron():
    out = []
    b = Piece('brazier')  # tripod fire bowl, rim at 1.3 m
    bowl = [(.05, .84), (.24, .87), (.42, .97), (.545, 1.11), (.60, 1.25), (.625, 1.255), (.63, 1.31), (.585, 1.315), (.565, 1.24), (.49, 1.12), (.36, 1.02), (.05, .97)]
    b.add(lathe(bowl, 36), 'iron', IRON, sharp=30, uv=('cyl', .5))
    for k in range(3):
        a = k * 2 * PI / 3 + .3
        c, s = math.cos(a), math.sin(a)
        leg = [(.50, 1.02), (.55, .86), (.44, .66), (.30, .46), (.29, .28), (.40, .12), (.52, .03)]
        b.add(tube([(c * d, y, s * d) for d, y in leg], [.034, .038, .036, .034, .034, .038, .03], 8), 'iron', IRON, sharp=60)
        b.add(move(ball(.055, 2, (1.2, .55, 1.2)), (c * .54, .03, s * .54)), 'iron', IRON)
        b.add(tube([(c * .60, 1.27, s * .60), (c * .70, 1.32, s * .70), (c * .73, 1.42, s * .73), (c * .67, 1.50, s * .67)], [.03, .026, .02, .004], 7), 'iron', IRON, sharp=60)
    b.add(tube([(math.cos(a) * .285, .40, math.sin(a) * .285) for a in np.linspace(0, 2 * PI, 25)], .022, 6), 'iron', IRON, sharp=60)
    for k in range(18):
        a = k * PI / 9
        b.add(move(ball(.02, 1), (math.cos(a) * .625, 1.28, math.sin(a) * .625)), 'iron', IRON)
    out.append(b)
    c = Piece('coals', ground=False, reach=.2)
    r = rnd(3)
    for k in range(34):
        a, d = r.uniform(0, 2 * PI), math.sqrt(r.random()) * .48
        s = r.uniform(.10, .19)
        c.add(rock(300 + k, (s, s * .8, s), 7, 44), 'rock', (.5, .45, .42), loc=(math.cos(a) * d, 1.17 + .09 * (1 - d / .5) + r.uniform(0, .03), math.sin(a) * d), rot=(r.uniform(0, 6), r.uniform(0, 6), 0))
    out.append(c)

    for variant in (0, 1):
        g = Piece(f'cage_{variant}')
        half, top = .8, 2.3
        for y in (.07, 1.18, top - .05):
            for s in (-1, 1):
                g.add(box(half * 2 + .13, .11 if y != 1.18 else .07, .05, .008), 'iron', IRON, loc=(0, y, s * (half + .02)))
                g.add(box(.05, .11 if y != 1.18 else .07, half * 2 + .13, .008), 'iron', IRON, loc=(s * (half + .02), y, 0))
        g.add(box(half * 2, .05, half * 2, .01), 'iron', IRON, loc=(0, .04, 0))
        r = rnd(11 + variant)
        for side in range(4):
            for k in range(8):
                t = -half + (k + .5) * half / 4
                bend = r.normal(0, .02) + (.16 if variant and side == 0 and k in (3, 4) else 0) * (1 if k == 4 else -1)
                pts = [(t + bend * math.sin(PI * h), .07 + h * (top - .1), half + r.normal(0, .004)) for h in np.linspace(0, 1, 6)]
                if variant and side == 0 and k == 5:
                    pts = pts[:3]
                g.add(tube(pts, .021, 7), 'iron', IRON, rot=(0, side * PI / 2, 0), sharp=60, shift=(r.random(), r.random()))
        for x in (-1, 1):
            for z in (-1, 1):
                g.add(box(.075, top, .075, .01), 'iron', IRON, loc=(x * half, top / 2, z * half))
                g.add(tube([(x * half, top, z * half), (x * half * .75, top + .2, z * half * .75), (x * .1, top + .36, z * .1), (0, top + .38, 0)], .026, 7), 'iron', IRON, sharp=60)
                for y in (.07, 1.18, top - .05):
                    g.add(move(ball(.03, 1), (x * (half + .045), y, z * (half - .1))), 'iron', IRON)
                    g.add(move(ball(.03, 1), (x * (half - .1), y, z * (half + .045))), 'iron', IRON)
        g.add(tube([(math.cos(a) * .1, top + .48 + math.sin(a) * .1, 0) for a in np.linspace(0, 2 * PI, 17)], .02, 6), 'iron', IRON, sharp=60)
        g.add(box(.16, .22, .07, .015), 'iron', IRON, loc=(.5, 1.18, half + .07))  # lock
        out.append(g)
    out += [bones('bones_0', 7, 1, .75, 41), bones('bones_1', 9, 2, .85, 57), bones('cage_bones', 5, 1, .42, 73)]
    return out


# ---- The wall ------------------------------------------------------------------------------------------------

BAY = 7.54            # pilaster to pilaster (two rubble tiles)
FACE = .455           # half the wall's thickness
STRING = 7.9          # string course under the parapet
RUBBLE_H = None


def rubble_height(x, y):
    global RUBBLE_H
    if RUBBLE_H is None:
        RUBBLE_H = np.load(CACHE / 'rubble_height.npy')
    n = len(RUBBLE_H)
    return RUBBLE_H[(-y / TILE['rubble'] * n).astype(int) % n, (x / TILE['rubble'] * n).astype(int) % n]


def grid(nx, ny):
    i, j = np.meshgrid(np.arange(nx - 1), np.arange(ny - 1))
    a = (j * nx + i).ravel()
    return np.concatenate((np.stack((a, a + 1, a + nx + 1), 1), np.stack((a, a + nx + 1, a + nx), 1)))


def skyline(seed, x0, x1, lo, hi, step=.0):
    """Broken parapet: runs of whole courses, stepping up and down."""
    r = rnd(seed)
    xs, hs, x, h = [], [], x0, r.uniform(lo, hi)
    while x < x1:
        w = r.uniform(.28, 1.1)
        xs.append(x)
        hs.append(h)
        x += w
        h = np.clip(h + r.choice([-2, -1, -1, 1, 1, 2]) * .19, lo, hi)
    xs, hs = np.array(xs), np.array(hs)
    return lambda x: hs[np.clip(np.searchsorted(xs, x, 'right') - 1, 0, len(hs) - 1)]


def panel(p, x0, x1, top, hole=None, res=.085, bottom=-.4, z=FACE, flip=False, depth=1.0, tint=(1, 1, 1)):
    """Masonry face displaced by its own texture's height. `hole(x, y)` is true inside an opening."""
    nx, ny = max(2, int((x1 - x0) / res) + 1), int((9.6 - bottom) / res) + 1
    gx = np.linspace(x0, x1, nx)
    X = np.repeat(gx[None], ny, 0)
    limit = np.array([top(q) for q in gx])[None]
    Y = np.minimum(np.linspace(bottom, max(limit.max(), bottom + 1), ny)[:, None], limit)
    s = -1 if flip else 1
    H = rubble_height(X * s, Y) * depth
    edge = smooth(0, .12, np.minimum(X - x0, x1 - X))           # flush where panels meet
    Z = z + (H - .02) * edge
    v = np.stack((X, Y, Z), 2).reshape(-1, 3)
    f = grid(nx, ny)
    f = f[np.ptp(v[f][:, :, 1], axis=1) > 1e-4]                 # rows squashed flat above the parapet
    if hole is not None:
        c = v[f].mean(1)
        f = f[~hole(c[:, 0], c[:, 1])]
    if flip:
        v = v * [-1, 1, -1]
    p.add((v, f), 'rubble', tint, sharp=180)


def crest(p, x0, x1, top, seed, res=.17, tint=(.9, .9, .88)):
    """The broken top of the wall, front to back."""
    nx, nz = int((x1 - x0) / res) + 1, 6
    X, Z = np.meshgrid(np.linspace(x0, x1, nx), np.linspace(FACE + .02, -FACE - .02, nz))
    Y = np.array([top(q) for q in X[0]])[None].repeat(nz, 0)
    pts = np.stack((X, Y, Z), 2).reshape(-1, 3)
    inner = np.abs(pts[:, 2]) < FACE - .02
    pts[:, 1] += np.where(inner, (fbm(pts, 3.0, seed) - .55) * .42, 0)
    p.add((pts, grid(nx, nz)), 'rubble', tint, sharp=50)
    r = rnd(seed)
    for k in range(int((x1 - x0) * 1.5)):                       # loose stones still up there
        x = r.uniform(x0 + .2, x1 - .2)
        s = r.uniform(.2, .42)
        p.add(wear(box(s * 1.4, s * .7, s), seed * 7 + k, .035, chips=6, chip=.14, tris=90), 'limestone', tuple(np.array([.78, .77, .74]) * r.uniform(.8, 1.1)),
              loc=(x, top(x) + s * .16, r.uniform(-.25, .3)), rot=(r.normal(0, .12), r.uniform(-.5, .5), r.normal(0, .12)))


def string_course(p, x0, x1, seed, y=STRING):
    r = rnd(seed)
    x = x0
    k = 0
    while x < x1 - .05:
        w = min(r.uniform(.8, 1.5), x1 - x)
        if x1 - x - w < .3:
            w = x1 - x
        if r.random() > .07:
            m = join(box(w - .015, .16, .34, .02), move(box(w - .015, .1, .24, .02), (0, -.12, -.02)))
            p.add(wear(m, seed * 13 + k, .026, chips=5, chip=.14, tris=340), 'limestone', (.92, .91, .88), loc=(x + w / 2, y + r.normal(0, .008), FACE + .06), rot=(0, 0, r.normal(0, .006)))
        x += w
        k += 1


def plaster(p, x0, x1, y0, y1, seed, thr, hole=None, res=.06, z=FACE):
    """Render still clinging to the stone."""
    nx, ny = int((x1 - x0) / res) + 1, int((y1 - y0) / res) + 1
    X, Y = np.meshgrid(np.linspace(x0, x1, nx), np.linspace(y0, y1, ny))
    pts = np.stack((X, Y, np.zeros_like(X)), 2).reshape(-1, 3)
    m = fbm(pts * [1, .7, 1], .62, seed, 4) + (fbm(pts, 7, seed + 9, 2) - .5) * .10
    fade = np.minimum.reduce([pts[:, 0] - x0, x1 - pts[:, 0], pts[:, 1] - y0, y1 - pts[:, 1]])
    m = m - .3 * smooth(.35, 0, fade)
    lift = smooth(thr - .015, thr + .02, m)
    pts[:, 2] = z - .06 + lift * .098 + (fbm(pts, 1.6, seed + 2) - .5) * .03 * lift
    f = grid(nx, ny)
    keep = lift[f].max(1) > .02
    if hole is not None:
        c = pts[f].mean(1)
        keep &= ~hole(c[:, 0], c[:, 1])
    f = f[keep]
    if len(f):
        used, inv = np.unique(f, return_inverse=True)
        p.add((pts[used], inv.reshape(-1, 3)), 'plaster', (.93, .92, .89), sharp=60)


def arch_ring(p, cx, spring, r0, r1, depth, n, seed, key=True, tris=420, z=0.0, tint=STONE):
    """Voussoirs from spring to spring, each a separate worn stone right through the wall."""
    r = rnd(seed)
    for k in range(n):
        a0, a1 = PI * k / n + .006, PI * (k + 1) / n - .006
        big = key and k == n // 2
        ro, d = r1 + (.14 if big else r.uniform(-.02, .03)), depth + (.12 if big else r.uniform(-.02, .03))
        am = (a0 + a1) / 2
        q = []
        for zz in (-d / 2, d / 2):
            for rad, a in ((r0, a0), (ro, a0), (ro, am), (ro, a1), (r0, a1), (r0, am)):
                q.append((math.cos(a) * rad, math.sin(a) * rad, zz))
        q = np.array(q)
        f = []
        for i in range(1, 5):
            f += [[0, i + 1, i], [6, 6 + i, 7 + i]]
        for i in range(6):
            j = (i + 1) % 6
            f += [[i, j, 6 + j], [i, 6 + j, 6 + i]]
        c = q.mean(0)
        m = wear((q - c, np.array(f)), seed * 17 + k, max(.02, (r1 - r0) * .05), chips=5, chip=(r1 - r0) * .3, tris=tris)
        t = np.array(tint) * r.uniform(.86, 1.02)
        p.add(m, 'limestone', tuple(t), loc=(cx + c[0], spring + c[1], z), shift=(r.random(), r.random()))


def jamb(p, x, y0, y1, width, depth, seed, tris=420, z=0.0):
    """Long-and-short blocks up the side of an opening; `x` is the opening's edge, width away from it."""
    r = rnd(seed)
    s = 1 if width > 0 else -1
    y, k = y0, 0
    while y < y1 - .05:
        h = r.uniform(.42, .62) if abs(width) > .5 else r.uniform(.26, .38)
        if y1 - y - h < .25:
            h = y1 - y
        w = abs(width) * (1.0 if k % 2 else .78)
        m = wear(box(w, h - .014, depth + r.uniform(-.02, .03), .02), seed * 19 + k, max(.02, abs(width) * .045), chips=6, chip=min(.2, abs(width) * .3), tris=tris)
        p.add(m, 'limestone', tuple(np.array(STONE) * r.uniform(.84, 1.0)), loc=(x + s * w / 2, y + h / 2, z), shift=(r.random(), r.random()))
        y += h
        k += 1


WIN_X, WIN_R, SILL, SPRING = 1.32, .56, 3.75, 5.0


def window(p, cx, seed):
    arch_ring(p, cx, SPRING, WIN_R, WIN_R + .34, FACE * 2 + .06, 9, seed, tris=200)
    jamb(p, cx + WIN_R, SILL, SPRING, .30, FACE * 2 + .04, seed + 1, 200)
    jamb(p, cx - WIN_R, SILL, SPRING, -.30, FACE * 2 + .04, seed + 2, 200)
    p.add(wear(box(1.75, .2, FACE * 2 + .3, .02), seed + 3, .028, chips=12, chip=.16, tris=700), 'limestone', STONE, loc=(cx, SILL - .1, .04))
    r = rnd(seed)
    for k in range(5):
        x = (k - 2) * .215
        top = SPRING + math.sqrt(max(0, WIN_R ** 2 - x * x)) + .05
        b = r.normal(0, .012)
        p.add(tube([(cx + x, SILL - .02, .02), (cx + x + b, (SILL + top) / 2, .02 + b), (cx + x, top, .02)], .02, 6), 'iron', IRON, sharp=60)
    for y in (SILL + .38, SILL + .86, SPRING + .12):
        w = WIN_R if y <= SPRING else math.sqrt(WIN_R ** 2 - (y - SPRING) ** 2)
        p.add(box(w * 2 + .1, .045, .022, .005), 'iron', IRON, loc=(cx, y, .02))


def in_window(x, y):
    dx = np.minimum(abs(x - WIN_X), abs(x + WIN_X))
    return ((y > SILL - .12) & (y < SPRING) & (dx < WIN_R + .16)) | ((y >= SPRING) & (np.hypot(dx, y - SPRING) < WIN_R + .18))


def bay(name, seed, windows, thr=.60):
    p = Piece(name, reach=1.2)
    h = BAY / 2
    top = skyline(seed, -h, h, 8.35, 9.7)
    hole = in_window if windows else None
    panel(p, -h, h, top, hole)
    panel(p, -h, h, lambda x: top(-x), (lambda x, y: in_window(-x, y)) if windows else None, res=.2, flip=True)
    crest(p, -h, h, top, seed)
    string_course(p, -h, h, seed)
    plaster(p, -h + .6, h - .6, .3, STRING - .2, seed + 4, thr, hole)
    if windows:
        window(p, WIN_X, seed + 20)
        window(p, -WIN_X, seed + 30)
    foot = ring_spots(seed + 5, 9, .3, 3.2)
    debris(p, [(x, FACE + .15 + abs(z) * .28) for x, z in foot], seed + 6, .1, .42, tris=130)
    return p


def pilaster(name, seed, height):
    """Buttress: plinth, rubble core with dressed quoins, moulded cap. 1.43 m wide, 0.85 m proud."""
    p = Piece(name, reach=1.0)
    w, z0, z1 = 1.24, FACE - .1, 1.24
    for yaw, half, face in ((0, w / 2, z1), (PI / 2, (z1 - z0) / 2, w / 2), (-PI / 2, (z1 - z0) / 2, w / 2)):
        nx, ny = int(half * 2 / .1) + 1, int(height / .1)
        X, Y = np.meshgrid(np.linspace(-half, half, nx), np.linspace(.8, height, ny))
        Z = face + (rubble_height(X + 9.1 + yaw * 2 + seed, Y) - .03) * smooth(0, .15, half - abs(X))
        q = np.stack((X, Y, Z), 2).reshape(-1, 3)
        off = (0, 0, 0) if yaw == 0 else (0, 0, (z0 + z1) / 2)
        p.add((q, grid(nx, ny)), 'rubble', (.97, .97, .95), rot=(0, yaw, 0), loc=off, sharp=180, shift=((9.1 + yaw * 2 + seed) / TILE['rubble'], 0))
    r = rnd(seed)
    p.add(wear(join(move(box(1.62, .62, z1 - z0 + .3, .03), (0, .31, 0)), move(box(1.46, .28, z1 - z0 + .16, .04), (0, .74, 0))), seed, .034, chips=24, chip=.24, tris=2400),
          'limestone', (.95, .94, .91), loc=(0, 0, (z0 + z1) / 2 + .06))
    for s in (-1, 1):
        y, k = .88, 0
        while y < height - .1:
            h = min(r.uniform(.36, .5), height - y)
            if r.random() > .16:
                lx, lz = (.46, .3) if k % 2 else (.3, .46)
                p.add(wear(box(lx, h - .015, lz, .02), seed * 23 + k * 2 + (s > 0), .026, chips=6, chip=.14, tris=210), 'limestone', tuple(np.array([.95, .94, .91]) * r.uniform(.84, 1.03)),
                      loc=(s * (w / 2 + .05 - lx / 2), y + h / 2, z1 + .05 - lz / 2), shift=(r.random(), r.random()))
            y += h
            k += 1
    cap = join(move(box(1.44, .16, 1.0, .02), (0, .08, 0)), move(box(1.62, .16, 1.18, .02), (0, .25, 0)), move(box(1.78, .22, 1.34, .03), (0, .45, 0)))
    p.add(wear(cap, seed + 3, .034, chips=26, chip=.26, tris=2200), 'limestone', STONE, loc=(0, height - .04, (z0 + z1) / 2 + .03), rot=(0, 0, r.normal(0, .008)))
    plaster(p, -w / 2 + .1, w / 2 - .1, 1.2, height - .3, seed + 8, .56, z=z1 + .03)
    return p


def wall():
    out = [bay('bay_0', 101, False, .57), bay('bay_1', 111, False, .62), bay('window_0', 121, True, .60), bay('window_1', 131, True, .56)]
    out += [pilaster('pilaster_0', 141, 9.5), pilaster('pilaster_1', 151, 10.1)]
    # Far bays, half lost in the mist: one plain surface each, foundations running down the slope.
    far = Piece('bay_far', reach=1.5)
    h = BAY / 2
    top = skyline(161, -h, h, 7.6, 9.6)
    panel(far, -h, h, top, None, res=.26, bottom=-6)
    crest(far, -h, h, top, 161, .3)
    far.add(wear(box(BAY, .22, .4, .02), 162, .06, chips=20, chip=.2, tris=300), 'limestone', (.92, .91, .88), loc=(0, STRING, FACE + .06))
    far.add(wear(box(1.3, 16, .95, .03), 163, .07, chips=30, chip=.3, tris=700), 'rubble', (.95, .95, .93), loc=(h, 1.9, 1.0))
    far.add(wear(box(1.7, .5, 1.3, .03), 164, .06, chips=20, chip=.3, tris=400), 'limestone', (.92, .91, .88), loc=(h, 10.05, 1.0))
    out.append(far)
    return out


# ---- The gate -------------------------------------------------------------------------------------------

GATE_R, GATE_SPRING, GATE_HALF_H = 2.925, 3.8, 3.38   # half width, spring line, half the leaf's height


def gate():
    p = Piece('gatewall', reach=1.3)
    h = 5.655
    top = skyline(171, -h, h, 8.9, 10.0)
    inside = lambda x, y: ((y < GATE_SPRING) & (abs(x) < GATE_R + .3)) | ((y >= GATE_SPRING) & (np.hypot(x, y - GATE_SPRING) < GATE_R + .35))
    panel(p, -h, h, top, inside)
    panel(p, -h, h, lambda x: top(-x), inside, res=.16, flip=True)
    crest(p, -h, h, top, 171)
    string_course(p, -h, h, 172, 8.0)
    plaster(p, -h + .5, h - .5, .5, 7.8, 175, .60, inside)
    arch_ring(p, 0, GATE_SPRING, GATE_R, GATE_R + .78, FACE * 2 + .24, 17, 173, tris=620, z=.04)
    for s in (-1, 1):
        jamb(p, s * GATE_R, .32, GATE_SPRING - .28, s * .85, FACE * 2 + .24, 174 + s, 620, z=.04)
        p.add(wear(box(1.05, .34, 1.35, .03), 180 + s, .03, chips=12, chip=.18, tris=900), 'limestone', STONE, loc=(s * (GATE_R + .42), .16, .04))
        imp = join(box(1.02, .12, 1.3, .015), move(box(.94, .13, 1.22, .015), (0, -.12, 0)))
        p.add(wear(imp, 183 + s, .025, chips=10, chip=.14, tris=800), 'limestone', STONE, loc=(s * (GATE_R + .41), GATE_SPRING - .09, .04))
    debris(p, [(x, FACE + .3 + abs(x) * .06) for x in (-5, -4.6, -4.2, 4.3, 4.9)], 186, .12, .4)

    d = Piece('gate_leaf', ground=False, reach=.5)   # centred; sinks into the ground when the arena is cleared
    r = rnd(190)
    rail = GATE_SPRING + .15 - GATE_HALF_H           # planks below, bars above
    w = GATE_R - .05
    crown = lambda x: GATE_SPRING - GATE_HALF_H + math.sqrt(max(0, (GATE_R - .04) ** 2 - x * x))
    n = 8
    for s in (-1, 1):
        for k in range(n):
            pw = (w - .02) / n
            x = s * (.02 + (k + .5) * pw)
            drop = r.uniform(0, .07)
            hh = rail + GATE_HALF_H - drop
            v, f = box(pw - .014, hh, .13, .012)
            bow = r.normal(0, .003)
            t = r.uniform(.62, 1.0)
            m = decimate(remesh((v, f), .03), 10 ** 6)
            q = m[0].copy()
            q[:, 2] += (fbm(q * [22, 1.2, 1], 1, 190 + k) - .5) * .022 + bow
            q[:, 0] += (fbm(q * [0, 1.5, 0], 1, 90 + k + s) - .5) * .018
            d.add(decimate((q, m[1]), 420), 'wood', (t, t * .93, t * .86), loc=(x, -GATE_HALF_H + drop + hh / 2, r.normal(0, .003)), shift=(r.random(), r.random()))
        # Stiles, rails and bars.
        for y, hgt in ((rail, .30), (-GATE_HALF_H + .42, .30), (-.95, .26)):
            d.add(box(w - .03, hgt, .2, .02), 'wood', (.66, .61, .56), loc=(s * (w / 2 + .01), y, 0), shift=(r.random(), r.random()), rot=(0, 0, PI / 2 * 0))
        for k in range(8):
            x = s * (.17 + k * .355)
            y1 = crown(x)
            if y1 > rail + .1:
                d.add(rod((x, rail - .1, 0), (x, y1, 0), .032, 8), 'iron', IRON, sharp=60)
        for y in (rail + .75, rail + 1.5, rail + 2.2):
            half = math.sqrt(max(0, (GATE_R - .04) ** 2 - (y - GATE_SPRING + GATE_HALF_H) ** 2))
            if half > .3:
                d.add(box(half, .06, .05, .008), 'iron', IRON, loc=(s * half / 2, y, 0))
        curve = [(s * math.cos(a) * (GATE_R - .06), GATE_SPRING - GATE_HALF_H + math.sin(a) * (GATE_R - .06), 0) for a in np.linspace(.05, PI / 2, 14)]
        d.add(tube(curve, .06, 6), 'iron', IRON, sharp=60)
        # Straps, studs, ring pulls on both faces.
        for face in (-1, 1):
            for y in (-2.55, -1.55, -.35):
                d.add(box(w - .12, .15, .025, .006), 'iron', IRON, loc=(s * (w / 2 + .05), y, face * .085))
                for k in range(9):
                    d.add(move(ball(.034, 1, (1, 1, .7)), (s * (.18 + k * .32), y, face * .10)), 'iron', IRON)
            ring = [(s * .42 + math.cos(a) * .15, -.98 + math.sin(a) * .15, face * .15) for a in np.linspace(0, 2 * PI, 17)]
            d.add(tube(ring, .02, 6), 'iron', IRON, sharp=60)
            d.add(move(ball(.06, 2, (1, 1, .8)), (s * .42, -.83, face * .13)), 'iron', IRON)
    d.add(box(.09, rail + GATE_HALF_H, .19, .015), 'iron', IRON, loc=(0, (rail - GATE_HALF_H) / 2, 0))

    g = Piece('gate_runes', ground=False)            # ember sigils burnt into the rail, both faces
    r = rnd(195)
    for face in (-1, 1):
        for k in range(12):
            x = -2.53 + k * .46
            pts = [(-.08, -.09), (-.08, .09), (.08, .09), (.08, -.09), (0, 0), (0, .10), (0, -.10), (.08, 0), (-.08, 0)]
            path = [pts[i] for i in r.choice(len(pts), 4, replace=False)]
            for a, b in zip(path, path[1:]):
                dx, dy = b[0] - a[0], b[1] - a[1]
                g.add(box(math.hypot(dx, dy) + .02, .02, .012), 'glow', loc=(x + (a[0] + b[0]) / 2, rail + (a[1] + b[1]) / 2, face * .104), rot=(0, 0, math.atan2(dy, dx)))
    return [p, d, g]


GROUPS = dict(columns=columns, arches=arches, ruins=ruins, iron=iron, wall=wall, gate=gate)

if __name__ == '__main__':
    for name in sys.argv[sys.argv.index('--') + 1:] or GROUPS:
        write_glb(f'arena_{name}', GROUPS[name]())
