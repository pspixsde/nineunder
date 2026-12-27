"""Builds the Arena I model kit (assets/models/env/arena_<group>.glb).

    python assets/source/env/textures.py            # first: the wall is displaced by its texture
    blender -b --factory-startup -P assets/source/env/kit.py -- columns arches ruins iron urns husk tally wall windows piers gate den crevice
        ramparts statues scales bridges pylon coffins cart lantern ferry ribs     # kit_journey.py
        tolls                                                                           # kit_toll.py
        snare                                                                           # kit_snare.py
        details                                                                         # kit_details.py

Sizes follow the scale contract in docs/LEVELS.md and the colliders in game/src/prop_shapes.cpp.
"""
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import numpy as np
from kit_lib import *
from kit_breakables import IRON, husks, iron, skull, tally, urns
from kit_den import den
import kit_crevice
import kit_journey
import kit_snare
import kit_toll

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


# ---- The wall ------------------------------------------------------------------------------------------------

BAY = 7.54            # pilaster to pilaster (two rubble tiles)
FACE = .455           # half the wall's thickness
STRING = 7.9          # string course between the two storeys
LEDGE = 8.06          # where the lower storey ends and the upper one stands on it: nothing opens below this but the windows
CORNICE = 13.3        # the ledge on corbels under the parapet
BONES = (2.25, 2.95)  # the course of bone, inside
BONES_OUT = (3.0, 3.6)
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


def skyline(seed, x0, x1, lo, hi, breaches=()):
    """Broken parapet: runs of whole courses, stepping up and down. `breaches`: (centre, half width,
    bottom), where the wall has come down much further."""
    r = rnd(seed)
    xs, hs, x, h = [], [], x0, r.uniform(lo, hi)
    while x < x1:
        near = any(abs(x - c) < half + .3 for c, half, _ in breaches)
        w = r.uniform(.16, .46) if near else r.uniform(.28, 1.1)
        top = h
        for c, half, low in breaches:
            d = abs(x + w / 2 - c) / half
            if d < 1.3:
                top = min(top, low + round((hi - low) * d ** 1.8 / .19 + r.choice([-1, 0, 0, 1])) * .19)
        xs.append(x)
        hs.append(top)
        x += w
        h = np.clip(h + r.choice([-2, -1, -1, 1, 1, 2]) * .19, lo, hi)
    xs, hs = np.array(xs), np.array(hs)
    return lambda x: hs[np.clip(np.searchsorted(xs, x, 'right') - 1, 0, len(hs) - 1)]


class Behind:
    """Adds to a piece turned round to the wall's far side (toward Inkin): model it as if it faced +Z."""

    def __init__(self, piece):
        self.piece = piece

    def add(self, m, mat, tint=(1, 1, 1), loc=(0, 0, 0), rot=(0, 0, 0), **kw):
        r = rot if isinstance(rot, np.ndarray) else euler(rot)
        return self.piece.add(m, mat, tint, loc=(-loc[0], loc[1], -loc[2]), rot=np.diag([-1., 1., -1.]) @ r, **kw)


def weathered(seed, top, soaked=False):
    """Paint for a face of masonry: patches of tone, rain and soot run down from the broken top; outside
    (`soaked`) the ink it stands in has climbed the stone."""
    def paint(p, n):
        q = p * [1, 1, 0] + [seed * 3.7, 0, 0]
        tone = .80 + .42 * fbm(q, .33, seed, 2)
        height = np.array([top(x) for x in p[:, 0]])
        run = smooth(.50, .72, fbm(q * [3.4, .16, 1], 1, seed + 3, 2)) * smooth(4.2, .2, height - p[:, 1])
        col = (tone * (1 - .42 * run))[:, None] * np.ones(3)
        wet = run * .35
        if soaked:
            rise = smooth(1.9, -.3, p[:, 1] + (fbm(q * [1, .3, 1], 1.2, seed + 6) - .5) * 3.0)
            col = col * (1 - rise[:, None] * [.80, .80, .74])
            wet = np.maximum(wet, rise * .85)
        return col, wet
    return paint


def panel(p, x0, x1, top, hole=None, res=.085, bottom=-.4, z=FACE, depth=1.0, tint=(1, 1, 1), shift=(0, 0), sink=None, paint=None, deep=.13):
    """Masonry face displaced by its own texture's height. `hole(x, y)` is true inside an opening,
    `sink(x, y)` (0..1) sets parts of it back by `deep`; `shift` slides the masonry (in tiles), so no two bays match."""
    nx = max(2, int((x1 - x0) / res) + 1)
    gx = np.linspace(x0, x1, nx)
    X0 = gx[None]
    limit = np.array([top(q) for q in gx])[None]
    ny = max(2, int((limit.max() - bottom) / res) + 1)
    X = np.repeat(X0, ny, 0)
    Y = np.minimum(np.linspace(bottom, limit.max(), ny)[:, None], limit)
    Z = relief(X, Y, x0, x1, shift) * depth                     # flush where panels meet
    if sink is not None:
        s = sink(X.ravel(), Y.ravel()).reshape(X.shape)
        Z = Z * (1 - s) - deep * s
    Z = Z + z
    v = np.stack((X, Y, Z), 2).reshape(-1, 3)
    f = grid(nx, ny)
    f = f[np.ptp(v[f][:, :, 1], axis=1) > 1e-4]                 # rows squashed flat above the parapet
    if hole is not None:
        c = v[f].mean(1)
        f = f[~hole(c[:, 0], c[:, 1])]
    p.add((v, f), 'rubble', tint, sharp=180, shift=shift, paint=paint)


def relief(x, y, x0, x1, shift):
    """How far the masonry stands out at a point of a panel from x0 to x1."""
    T = TILE['rubble']
    return (rubble_height(x + shift[0] * T, y - shift[1] * T) - .02) * smooth(0, .12, np.minimum(x - x0, x1 - x))


def crest(p, x0, x1, top, seed, res=.085, tint=(.9, .9, .88), stones=2.4, shift=(0, 0)):
    """The broken top of the wall, front to back, with loose stones still up there. Its rims are the
    faces' own top edges (same `res` and `shift`), so no light shows between them."""
    nx, nz = int((x1 - x0) / res) + 1, 6
    X, Z = np.meshgrid(np.linspace(x0, x1, nx), np.linspace(FACE + .02, -FACE - .02, nz))
    Y = np.array([top(q) for q in X[0]])[None].repeat(nz, 0)
    pts = np.stack((X, Y, Z), 2).reshape(-1, 3)
    inner = np.abs(pts[:, 2]) < FACE - .02
    pts[:, 1] += np.where(inner, (fbm(pts, 3.0, seed) - .55) * .42, 0)
    pts[:nx, 2] = FACE + relief(X[0], Y[0], x0, x1, shift)
    pts[-nx:, 2] = -FACE - relief(-X[0], Y[0], -x1, -x0, shift)
    p.add((pts, grid(nx, nz)), 'rubble', tint, sharp=50)
    r = rnd(seed)
    for k in range(int((x1 - x0) * stones)):
        x = r.uniform(x0 + .2, x1 - .2)
        s = r.uniform(.18, .40)
        p.add(wear(box(s * 1.4, s * .7, s), seed * 7 + k, .035, chips=6, chip=.14, tris=90), 'limestone', tuple(np.array([.78, .77, .74]) * r.uniform(.62, 1.1)),
              loc=(x, min(top(x - s * .5), top(x + s * .5)) + s * .2, r.uniform(-.32, .32)), rot=(r.normal(0, .12), r.uniform(-.5, .5), r.normal(0, .12)))


def string_course(p, x0, x1, seed, top, y=STRING, gone=.10, tris=340):
    """The ledge under the parapet. It lies on the wall, so it is only there where the wall still is;
    the last stones beside a breach hang out of line."""
    r = rnd(seed)
    x = x0
    k = 0
    while x < x1 - .05:
        w = min(r.uniform(.8, 1.5), x1 - x)
        if x1 - x - w < .3:
            w = x1 - x
        under = min(top(q) for q in np.linspace(x + .03, x + w - .03, 9))
        beside = min(top(max(x0, x - .5)), top(min(x1, x + w + .5)))
        loose = beside < y + .1
        if under > y + .1 and r.random() > (gone + .25 * loose):
            m = join(box(w - .015, .16, .34, .02), move(box(w - .015, .1, .24, .02), (0, -.12, -.02)))
            tip = r.normal(0, .07) if loose else r.normal(0, .012)
            p.add(wear(m, seed * 13 + k, .026, chips=5, chip=.14, tris=tris), 'limestone', tuple(np.array([.92, .91, .88]) * r.uniform(.78, 1.02)),
                  loc=(x + w / 2, y + r.normal(0, .012) - .04 * loose, FACE + .06 + r.normal(0, .012)), rot=(abs(tip) * .8, r.normal(0, .012), tip), shift=(r.random(), r.random()))
        x += w
        k += 1


def bone_course(seed, x0, x1, y0, y1, hole=None):
    """Where the wall's course of bone still shows, 0..1: it runs out, thins and has been walled over."""
    def mask(x, y):
        q = np.stack((x + seed * 5.1, np.zeros_like(x), np.zeros_like(x)), 1)
        lie = (fbm(q, .55, seed + 1, 2) - .5) * .34                 # it has settled with the wall
        half = (y1 - y0) / 2 * smooth(.30, .52, fbm(q, .75, seed + 2, 2)) * smooth(0, .8, np.minimum(x - x0, x1 - x))
        m = smooth(0, .10, half - abs(y - (y0 + y1) / 2 - lie))
        return m if hole is None else m * ~hole(x, y)
    return mask


KNOBS = []


def ossuary(p, mask, x0, x1, y0, y1, seed, step=.125):
    """Long bones laid through the wall, seen end-on, and skulls among them."""
    if not KNOBS:
        for k in range(5):
            r = rnd(700 + k)
            m = remesh(join(move(ball(.040, 2), (.027, 0, 0)), move(ball(.034, 2), (-.030, r.uniform(-.01, .012), .004)), rod((0, 0, -.09), (0, 0, .0), .03, 8)), .012)
            v, f = decimate(m, 110)
            KNOBS.append(_front(v, f))
    r = rnd(seed)
    tone = lambda: tuple(np.array([1.0, .95, .84]) * r.uniform(.5, .98))
    heads = []
    x = x0 + r.uniform(.4, 1.2)
    while x < x1 - .4:
        y = (y0 + y1) / 2 + r.uniform(-.14, .14)
        if mask(np.array([x]), np.array([y]))[0] > .9:
            size = r.uniform(.62, .78)
            v, f = SKULLS[r.integers(len(SKULLS))] if SKULLS else skulls()
            p.add((v * size, f), 'bone', tuple(np.array([1.0, .96, .87]) * r.uniform(.8, 1.0)), loc=(x, y - .17 * size, FACE - .05), rot=(r.normal(.08, .1), r.normal(0, .3), r.normal(0, .22)))
            heads.append((x, y))
        x += r.uniform(.7, 1.9)
    rows = int((y1 - y0 + .5) / (step * .88))
    for j in range(rows):
        for i in range(int((x1 - x0) / step)):
            x = x0 + (i + .5 * (j % 2)) * step + r.normal(0, .012)
            y = y0 - .25 + j * step * .88 + r.normal(0, .010)
            if mask(np.array([x]), np.array([y]))[0] < .55 or r.random() < .06 or any(math.hypot(x - a, y - b) < .19 for a, b in heads):
                continue
            v, f = KNOBS[r.integers(5)]
            p.add((v * r.uniform(.85, 1.25), f), 'bone', tone(), loc=(x, y, FACE - .01 + r.uniform(-.045, .035)), rot=(r.normal(0, .12), r.normal(0, .12), r.uniform(0, 6.3)))


SKULLS = []


def skulls():
    for k in range(3):
        v, f = decimate(skull(710 + k), 620)
        SKULLS.append(_front(v, f, -.10))
    return SKULLS[0]


def _front(v, f, z=-.05):
    """Without what is buried in the wall."""
    f = f[v[f][:, :, 2].max(1) > z]
    used, inv = np.unique(f, return_inverse=True)
    return v[used], inv.reshape(-1, 3)


def footing(p, x0, x1, seed):
    """Big blocks the wall stands on, out in the ink."""
    r = rnd(seed)
    x, k = x0, 0
    while x < x1 - .3:
        w, h = min(r.uniform(.8, 1.6), x1 - x), r.uniform(.7, 1.15)
        if r.random() > .16:
            p.add(wear(box(w - .03, h, .62, .03), seed * 29 + k, .045, chips=9, chip=.2, tris=260), 'limestone', tuple(np.array([.50, .51, .52]) * r.uniform(.75, 1.05)),
                  loc=(x + w / 2, -.85 + h / 2 + r.uniform(0, .25), FACE + .16 + r.uniform(-.05, .10)), rot=(r.normal(0, .04), r.normal(0, .05), r.normal(0, .03)), wet=.5, shift=(r.random(), r.random()))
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


def arch_ring(p, cx, spring, r0, r1, depth, n, seed, key=True, tris=420, z=0.0, tint=STONE, turn=PI):
    """Voussoirs from spring to spring (`turn`: how far round), each a separate worn stone right through the wall."""
    r = rnd(seed)
    for k in range(n):
        a0, a1 = turn * k / n + .006, turn * (k + 1) / n - .006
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


def masonry(p, half, seed, hole, y=STRING, res=.085, plastered=.60, bones=True):
    """Both sides of a stretch of the lower storey, its foundations and dressings; storey() stands on it. The outside is modelled facing
    +Z like the inside and turned round, so everything it reads is mirrored first."""
    slide = bedding(seed)
    crown = lambda x: LEDGE
    mirror = lambda g: None if g is None else (lambda x, y: g(-x, y))
    for k, q in enumerate((p, Behind(p))):
        out = k == 1
        gap = mirror(hole) if out else hole
        band = BONES_OUT if out else BONES
        shy = None if hole is None else (lambda x, y: gap(x, y) | gap(x - .5, y) | gap(x + .5, y) | gap(x, y + .3))
        mask = bone_course(seed + 40 + k, -half + .75, half - .75, *band, shy) if bones else None
        panel(q, -half, half, crown, gap, res, bottom=-.4, shift=slide, sink=mask,
              paint=weathered(seed + k, crown, out))
        panel(q, -half, half, lambda x: -.35, None, .6, bottom=-6, shift=slide, tint=(.25, .25, .27), paint=None)
        string_course(q, -half, half, seed + 50 + k, crown, y, gone=.35 if out else .10)
        if bones:
            ossuary(q, mask, -half + .7, half - .7, *band, seed + 60 + k, .14 if out else .125)
        covered = (lambda x, y: mask(x, y) > .05) if bones else (lambda x, y: np.zeros(len(x), bool))
        bare = covered if gap is None else (lambda x, y: gap(x, y) | covered(x, y))
        plaster(q, -half + .6, half - .6, .9 if out else .3, y - .2, seed + 4 + k, plastered + .03 * k, bare, res=.06 if not out else .09)
    footing(Behind(p), -half, half, seed + 70)


def bedding(seed):
    """How far the masonry of a bay is slid along, so no two match; both storeys of one share it."""
    r = rnd(seed + 900)
    return r.random(), r.random()


def corbels(p, x0, x1, seed, y, hole=None, step=.66):
    """The row of stones that carries the upper ledge. A few have dropped out."""
    r = rnd(seed)
    n = int(round((x1 - x0) / step))
    for k in range(n):
        x = x0 + (k + .5) * (x1 - x0) / n
        if r.random() < .08 or (hole is not None and hole(np.array([x]), np.array([y - .3]))[0]):
            continue
        m = join(box(.27, .20, .44, .02), move(box(.25, .20, .30, .02), (0, -.17, -.06)), move(box(.22, .15, .17, .02), (0, -.32, -.12)))
        p.add(wear(m, seed * 31 + k, .03, chips=5, chip=.12, tris=110), 'limestone', tuple(np.array([.90, .89, .86]) * r.uniform(.74, 1.02)),
              loc=(x + r.normal(0, .012), y - .28, FACE + .12), rot=(r.normal(0, .015), r.normal(0, .03), r.normal(0, .02)), shift=(r.random(), r.random()))


def niche(p, cx, y0, spring, r0, seed, skull=False, tris=84):
    """The dressings of a blind arch in one face; panel() sets the masonry in it back."""
    z = FACE - .02
    arch_ring(p, cx, spring, r0, r0 + .27, .30, 9, seed, tris=tris, z=z)
    for s in (-1, 1):
        jamb(p, cx + s * r0, y0, spring, s * .27, .28, seed + 1 + s, tris, z=z)
    p.add(wear(box(r0 * 2 + .78, .19, .46, .02), seed + 5, .03, chips=9, chip=.16, tris=3 * tris), 'limestone', STONE, loc=(cx, y0 - .09, z + .02))
    if skull:                                                   # set out on the sill by somebody who was counting
        if not SKULLS:
            skulls()
        r = rnd(seed + 6)
        for k in range(r.integers(1, 4)):
            v, f = SKULLS[r.integers(len(SKULLS))]
            p.add((v * .82, f), 'bone', tuple(np.array([1.0, .96, .87]) * r.uniform(.7, .95)), loc=(cx - .3 + .3 * k + r.normal(0, .03), y0 - .01, FACE - .02), rot=(0, r.normal(0, .5), 0))


NICHE_Y, NICHE_SPRING = 9.35, 11.45                             # sill and spring line of the blind arches


def in_arch(cx, y0, spring, r, grow=0.0):
    """True inside an arched opening of half width `r`, grown by `grow`."""
    return lambda x, y: ((y > y0 - grow) & (y < spring) & (abs(x - cx) < r + grow)) | ((y >= spring) & (np.hypot(x - cx, y - spring) < r + grow))


def storey(name, half, seed, lo, hi, breaches, niches, hole=None, cornice=CORNICE, res=.125):
    """The upper storey: blind arches, a ledge on corbels, and what is left of the parapet. A breach never comes down
    to the ledge, so nobody in the arena sees over the wall. `niches`: (centre, sill, spring line, half width)."""
    p = Piece(name, reach=1.0, ground=False)
    top = skyline(seed + 7, -half, half, lo, hi, breaches)
    slide = bedding(seed)
    r = rnd(seed + 11)
    for k, q in enumerate((p, Behind(p))):
        out = k == 1
        m = -1 if out else 1
        crown = (lambda x: top(-x)) if out else top
        gap = None if hole is None else ((lambda x, y: hole(-x, y)) if out else hole)
        arches = [in_arch(m * c, y0, spring, r0, .06) for c, y0, spring, r0 in niches]
        sunk = lambda x, y: np.any([a(x, y) for a in arches], 0).astype(float) if arches else np.zeros(len(x))
        panel(q, -half, half, crown, gap, res, bottom=LEDGE - .2, shift=slide, sink=sunk, paint=weathered(seed + 20 + k, crown), deep=.24)
        string_course(q, -half, half, seed + 52 + k, crown, cornice, gone=.12, tris=220)
        corbels(q, -half, half, seed + 54 + k, cornice)
        for i, (c, y0, spring, r0) in enumerate(niches):
            niche(q, m * c, y0, spring, r0, seed + 60 + 9 * i + 40 * k, not out and r.random() < .6, tris=48 if out else 84)
        shut = (lambda x, y: (sunk(x, y) > 0) if gap is None else (sunk(x, y) > 0) | gap(x, y))
        plaster(q, -half + .4, half - .4, LEDGE + .3, cornice - .5, seed + 9 + k, .60, shut, res=.11)
    crest(p, -half, half, top, seed + 7, res, shift=slide)
    return p


HIGH_R, HIGH_SILL, HIGH_SPRING = .74, 9.6, 11.7                  # the high windows over the barred ones


def bars(p, cx, sill, spring, r0, seed, n):
    """Iron across an arched opening."""
    r = rnd(seed)
    step = 2 * r0 / n
    for k in range(n - 1):
        x = -r0 + (k + 1) * step
        top = spring + math.sqrt(max(0, r0 ** 2 - x * x)) + .05
        b = r.normal(0, .014)
        p.add(tube([(cx + x, sill - .02, .02), (cx + x + b, (sill + top) / 2, .02 + b), (cx + x, top, .02)], .024, 6), 'iron', IRON, sharp=60)
    for y in np.linspace(sill + .5, spring + r0 * .35, 4):
        w = r0 if y <= spring else math.sqrt(r0 ** 2 - (y - spring) ** 2)
        p.add(box(w * 2 + .1, .05, .024, .005), 'iron', IRON, loc=(cx, y, .02))


def bay(name, seed, windows, thr=.60):
    p = Piece(name, reach=1.2)
    h = BAY / 2
    masonry(p, h, seed, in_window if windows else None, plastered=thr)
    if windows:
        window(p, WIN_X, seed + 20)
        window(p, -WIN_X, seed + 30)
    foot = ring_spots(seed + 5, 9, .3, 3.2)
    debris(p, [(x, FACE + .15 + abs(z) * .28) for x, z in foot], seed + 6, .1, .42, tris=130)
    return p


def bay_up(name, seed, windows, breaches):
    h = BAY / 2
    niches = [(s * 2.05, NICHE_Y, NICHE_SPRING, .56) for s in (-1, 1)] + ([] if windows else [(0, NICHE_Y, NICHE_SPRING + .25, .72)])
    p = storey(name, h, seed, 14.6, 16.3, breaches, niches, in_arch(0, HIGH_SILL, HIGH_SPRING, HIGH_R, .16) if windows else None)
    if windows:
        arch_ring(p, 0, HIGH_SPRING, HIGH_R, HIGH_R + .36, FACE * 2 + .10, 11, seed + 25, tris=220)
        for s in (-1, 1):
            jamb(p, s * HIGH_R, HIGH_SILL, HIGH_SPRING, s * .32, FACE * 2 + .06, seed + 26 + s, 200)
        p.add(wear(box(2.2, .22, FACE * 2 + .34, .02), seed + 28, .03, chips=12, chip=.18, tris=700), 'limestone', STONE, loc=(0, HIGH_SILL - .11, .04))
        bars(p, 0, HIGH_SILL, HIGH_SPRING, HIGH_R, seed + 29, 6)
    return p


def pilaster(name, seed, height, capped=True, base=0.0, w=1.24, z0=-FACE - .30, z1=1.24):
    """Pier: plinth, rubble core with dressed quoins, moulded cap (or a broken head). 1.43 m wide, 0.85 m
    proud inside; it goes right through the wall and shows a little on the outside. With a `base` it stands
    on another one's cap instead of a plinth."""
    p = Piece(name, reach=1.0, ground=base == 0)
    deep, mid = z1 - z0, (z0 + z1) / 2
    r = rnd(seed)
    ragged = [r.uniform(-.55, 0) for _ in range(12)]
    for yaw, half, face in ((0, w / 2, z1), (PI, w / 2, -z0), (PI / 2, deep / 2, w / 2), (-PI / 2, deep / 2, w / 2)):
        nx, ny = int(half * 2 / .1) + 1, int((height - base) / .1)
        X, Y = np.meshgrid(np.linspace(-half, half, nx), np.linspace(base - .1 if base else .8 if yaw != PI else -.6, height, ny))
        Z = face + (rubble_height(X + 9.1 + yaw * 2 + seed, Y) - .03) * smooth(0, .15, half - abs(X))
        q = np.stack((X, Y, Z), 2).reshape(-1, 3)
        p.add((q, grid(nx, ny)), 'rubble', (.97, .97, .95), rot=(0, yaw, 0), loc=(0, 0, 0) if yaw in (0, PI) else (0, 0, mid), sharp=180,
              shift=((9.1 + yaw * 2 + seed) / TILE['rubble'], 0), paint=weathered(seed + int(yaw * 3), lambda x: height, yaw == PI))
    if base:                                                    # a sloping course sheds the rain off the set-back
        p.add(wear(join(move(box(w + .30, .20, deep + .36, .03), (0, .08, 0)), move(box(w + .16, .18, deep + .20, .04), (0, .25, 0))), seed, .036, chips=22, chip=.22, tris=1300),
              'limestone', (.95, .94, .91), loc=(0, base, mid))
    else:
        p.add(box(w + .16, 6.2, deep + .2, .02), 'rubble', (.3, .3, .32), loc=(0, -3.05, mid))
        p.add(wear(join(move(box(1.62, .62, deep + .48, .03), (0, .31, 0)), move(box(1.46, .28, deep + .34, .04), (0, .74, 0))), seed, .034, chips=30, chip=.24, tris=2800),
              'limestone', (.95, .94, .91), loc=(0, 0, mid))
    for back in (0, 1):
        for s in (-1, 1):
            y, k = (base + .34 if base else .88, 0)
            while y < height - .1:
                h = min(r.uniform(.36, .5), height - y)
                if r.random() > (.40 if back else .16):
                    lx, lz = (.46, .3) if k % 2 else (.3, .46)
                    z = z0 - .09 + lz / 2 if back else z1 + .09 - lz / 2
                    p.add(wear(box(lx, h - .015, lz, .02), seed * 23 + k * 2 + (s > 0) + back * 500, .026, chips=6, chip=.14, tris=210), 'limestone', tuple(np.array([.95, .94, .91]) * r.uniform(.74, 1.03)),
                          loc=(s * (w / 2 + .09 - lx / 2), y + h / 2, z), shift=(r.random(), r.random()))
                y += h
                k += 1
    if capped:
        cap = join(move(box(w + .20, .16, deep + .12, .02), (0, .08, 0)), move(box(w + .38, .16, deep + .30, .02), (0, .25, 0)), move(box(w + .54, .22, deep + .46, .03), (0, .45, 0)))
        p.add(wear(cap, seed + 3, .036, chips=34, chip=.28, tris=2600), 'limestone', STONE, loc=(0, height - .04, mid), rot=(0, 0, r.normal(0, .012)))
    else:                                                       # the cap is gone: courses come away one by one
        for k in range(16):
            s = r.uniform(.34, .62)
            p.add(wear(box(s * 1.2, s * .62, s, .02), seed * 5 + k, .034, chips=8, chip=.16, tris=150), 'limestone', tuple(np.array([.86, .85, .82]) * r.uniform(.6, 1.05)),
                  loc=(((k % 3) - 1) * .32 * w + r.normal(0, .05), height - .02 + .10 * r.random() + (.24 if k >= 12 else 0), z0 + .25 + (k // 3 % 5) * (deep - .4) / 4),
                  rot=(r.normal(0, .10), r.uniform(-.4, .4), r.normal(0, .10)), shift=(r.random(), r.random()))
    plaster(p, -w / 2 + .1, w / 2 - .1, base + .5 if base else 1.2, height - .3, seed + 8, .56, z=z1 + .03)
    return p


def wall():
    return [bay('bay_0', 101, False, .57), bay('bay_1', 111, False, .62), bay_up('bay_up_0', 101, False, [(.9, 1.7, 13.7)]), bay_up('bay_up_1', 111, False, [(-1.9, 1.3, 14.1)])]


def windows():
    return [bay('window_0', 121, True, .60), bay('window_1', 131, True, .56), bay_up('window_up_0', 121, True, [(-2.5, 1.0, 13.9)]), bay_up('window_up_1', 131, True, [(1.7, 1.3, 14.0)])]


def piers():
    out = [pilaster('pilaster_0', 141, 8.4), pilaster('pilaster_1', 151, 8.4), pilaster('pilaster_2', 155, 8.4)]
    out += [pilaster(f'pilaster_up_{k}', seed, height, capped, base=8.9, w=1.02, z0=-FACE - .20, z1=.98)
            for k, (seed, height, capped) in enumerate(((241, 16.5, True), (251, 15.4, False), (255, 17.3, True)))]
    # Far bays, half lost in the mist: plain masonry on both sides, foundations running down the slope.
    h = BAY / 2
    for k, breaches in enumerate(([(1.2, 2.1, 13.4)], [(-2.0, 1.2, 13.8), (2.6, .9, 14.2)])):
        far = Piece(f'bay_far_{k}', reach=1.5)
        top = skyline(161 + k * 4, -h, h, 14.2, 16.2, breaches)
        for q, crown in ((far, top), (Behind(far), lambda x: top(-x))):
            panel(q, -h, h, crown, None, .25, bottom=-6, shift=(.37 * k, .2 * k), paint=weathered(161 + k, crown, q is not far))
            string_course(q, -h, h, 162 + k, crown, tris=140)
            string_course(q, -h, h, 164 + k, crown, CORNICE, tris=140)
        crest(far, -h, h, top, 161 + k, .25, stones=1.2, shift=(.37 * k, .2 * k))
        out.append(far)
    pier = Piece('pier_far', reach=1.5)
    pier.add(wear(box(1.3, 14.6, 2.0, .03), 163, .07, chips=30, chip=.3, tris=700), 'rubble', (.95, .95, .93), loc=(0, 1.3, .24))
    pier.add(wear(box(1.06, 8.2, 1.6, .03), 165, .07, chips=20, chip=.3, tris=500), 'rubble', (.95, .95, .93), loc=(0, 12.6, .20))
    for y, w, seed in ((8.7, 1.7, 164), (16.8, 1.5, 166)):
        pier.add(wear(box(w, .5, w + .7, .03), seed, .06, chips=20, chip=.3, tris=450), 'limestone', (.92, .91, .88), loc=(0, y, .24))
    out.append(pier)
    return out


# ---- The gate -------------------------------------------------------------------------------------------

GATE_R, GATE_SPRING, GATE_HALF_H = 2.925, 3.8, 3.38   # half width, spring line, half the leaf's height
ROSE_Y, ROSE_R = 11.3, 1.75                           # the wheel window over the gate


def gate_up():
    """Over the gate the wall is highest: a wheel of nine spokes, one for each circle, open to the sky behind."""
    niches = [(s * 3.35, NICHE_Y, NICHE_SPRING + .55, .60) for s in (-1, 1)]
    wheel = lambda x, y: np.hypot(x, y - ROSE_Y) < ROSE_R + .22
    p = storey('gatewall_up', 5.655, 171, 16.2, 18.0, [(4.6, .9, 15.2)], niches, wheel, cornice=14.5)
    arch_ring(p, 0, ROSE_Y, ROSE_R, ROSE_R + .56, FACE * 2 + .26, 22, 271, key=False, tris=300, z=.03, turn=2 * PI)
    for k in range(18):                                         # a second, thinner moulding round it, half of it gone
        if hash3(np.array([[k, 3, 7]]), 273)[0] < .62:
            a = 2 * PI * (k + .5) / 18
            p.add(wear(box(.80, .15, .20, .02), 274 + k, .026, chips=5, chip=.10, tris=150), 'limestone', tuple(np.array(STONE) * .92),
                  loc=(math.cos(a) * (ROSE_R + .66), ROSE_Y + math.sin(a) * (ROSE_R + .66), FACE + .08), rot=(0, 0, a + PI / 2))
    arch_ring(p, 0, ROSE_Y, .34, .56, .34, 9, 275, key=False, tris=160, z=.02, turn=2 * PI)
    for k in range(9):
        a = 2 * PI * k / 9 + PI / 2
        c, s = math.cos(a), math.sin(a)
        m = join(box(ROSE_R - .50, .13, .24, .02), move(box(.16, .22, .30, .02), (ROSE_R / 2 - .30, 0, 0)))
        p.add(wear(m, 280 + k, .024, chips=6, chip=.09, tris=260), 'limestone', tuple(np.array(STONE) * .95), loc=(c * (ROSE_R + .54) / 2, ROSE_Y + s * (ROSE_R + .54) / 2, .02), rot=(0, 0, a))
    ring = [(math.cos(a) * 1.18, ROSE_Y + math.sin(a) * 1.18, .02) for a in np.linspace(0, 2 * PI, 37)]
    p.add(tube(ring, .026, 6), 'iron', IRON, sharp=60)
    return p


def gate():
    p = Piece('gatewall', reach=1.3)
    h = 5.655
    inside = lambda x, y: ((y < GATE_SPRING) & (abs(x) < GATE_R + .3)) | ((y >= GATE_SPRING) & (np.hypot(x, y - GATE_SPRING) < GATE_R + .35))
    masonry(p, h, 171, inside)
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
    return [p, gate_up(), d, g]


GROUPS = dict(columns=columns, arches=arches, ruins=ruins, iron=iron, urns=urns, husk=husks, tally=tally, wall=wall, windows=windows, piers=piers, gate=gate, den=den, crevice=kit_crevice.crevices,
              ramparts=kit_journey.ramparts, statues=kit_journey.statues, scales=kit_journey.scales, bridges=kit_journey.bridges, pylon=kit_journey.pylon,
              tolls=kit_toll.tolls, coffins=kit_journey.coffins, cart=kit_journey.cart, lantern=kit_journey.lantern, ferry=kit_journey.ferry, ribs=kit_journey.ribs,
              snare=kit_snare.snare)

if __name__ == '__main__':
    sys.modules['kit'] = sys.modules['__main__']
    import kit_details
    GROUPS['details'] = kit_details.details
    for name in sys.argv[sys.argv.index('--') + 1:] or GROUPS:
        write_glb(f'arena_{name}', GROUPS[name]())
