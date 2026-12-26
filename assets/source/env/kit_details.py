"""Pieces that keep Arena I from repeating itself: big outcrops for the crags, and more ways for a column to have aged.

`crag_*` are about 1 m across, like `rock_*`, because the game scales them to size. They are modelled at 4.5 m, though,
and keep that texture density and detail: `rock_*` is for boulders up to 2.4 m (buildEdgeRocks in arena_dressing.cpp).
"""
import math

import numpy as np
import kit
from kit_lib import *

PI = math.pi
rnd = np.random.default_rng
BIG = 4.5


def crag(k):
    """Boulders fused along one bedding plane, split by joints, the beds standing out unevenly."""
    seed = 2600 + 40 * k
    r = rnd(seed)
    shape = np.array([(1.0, .56, .84), (.96, .70, .80), (1.12, .48, .78), (.90, .76, .88), (1.05, .62, 1.0)][k]) * BIG
    dip = np.array([r.normal(0, .16), 1.0, r.normal(0, .16)])
    dip /= np.linalg.norm(dip)
    parts = [rock(seed, shape * [.86, .86, .86], 9, 10 ** 6, .07)]
    for i in range(6):
        a = i / 6 * 2 * PI + r.uniform(-.4, .4)
        size = shape * r.uniform(.40, .66, 3)
        at = np.array([math.cos(a) * shape[0] * .27, r.uniform(-.30, .24) * shape[1], math.sin(a) * shape[2] * .27])
        parts.append(move(rock(seed + 1 + i, size * [1.15, .8, 1.15], 13, 10 ** 6, .08), at, (r.normal(0, .12), r.uniform(0, 6), r.normal(0, .12))))
    v, f = largest(remesh(join(*parts), .10))
    n = normals((v, f))
    bed = v @ dip + (fbm(v, .35, seed + 11) - .5) * .7
    layer = bed / .40
    step = layer - np.floor(layer)
    hard = hash3(np.stack((np.floor(layer).astype(np.int64),) * 3, 1), seed % 97)
    face = 1 - abs(n @ dip)
    push = (-.20 * smooth(.55, .95, step) - .34 * hard) * face
    joint = smooth(.09, .0, abs(fbm(v * [1, .25, 1], .7, seed + 13) - .5)) * -.20
    push = push + joint * face + (fbm(v, 1.3, seed + 15) - .5) * .22 + (fbm(v, 4.5, seed + 17) - .5) * .09
    v, f = decimate(largest((v + n * push[:, None], f)), 2200)
    v = v - [0, (v[:, 1].min() + .24 * shape[1]), 0]       # bedded as rock_* is: a quarter of it under the ground

    def paint(p, nn):
        """Dirt in the joints and under the ledges, ash on what faces the sky, soaked at the foot."""
        lay = (p @ dip + .24 * shape[1] + (fbm(p, .35, seed + 11) - .5) * .7) / .40
        dirt = fbm(p, 1.1, seed + 21)
        ash = smooth(.45, .85, nn[:, 1]) * smooth(.35, .6, dirt)
        tone = .80 + .16 * (hash3(np.stack((np.floor(lay).astype(np.int64),) * 3, 1), 7) - .5) + .20 * ash - .22 * smooth(.2, -.7, nn[:, 1])
        warm = (fbm(p, .8, seed + 23) - .5) * .14
        return np.stack((tone + warm, tone, tone - warm), 1), .25 * smooth(.6, .0, p[:, 1])
    p = Piece(f'crag_{k}', reach=.22)
    p.add((v, f), 'rock', (1, 1, 1), sharp=36, paint=paint)
    p.parts = [(mat, q / BIG, nrm, uv * .45, *rest) for mat, q, nrm, uv, *rest in p.parts]   # as coarse as rock_* once it is scaled
    print('  crag', k, len(f), (v.min(0) / BIG).round(2), (v.max(0) / BIG).round(2), flush=True)
    return p


def tall_break():
    """Two thirds of a column, split down one side."""
    p = Piece('pillar_3')
    top = .56 + 4.3
    snapped = lambda x, z: top + .62 * x - .35 * z + .25 * np.sin(9 * x + 4 * z)
    p.add(wear(join(kit.base(), *kit.shaft(5.1, 2811)), 2811, .027, chips=34, chip=.20, tris=12000, edge=.45, rounds=4, broken=snapped), 'limestone', kit.STONE, uv=('cyl', .5))
    kit.debris(p, kit.ring_spots(2813, 9, 1.0, 1.9), 2813, .10, .42)
    return p


def gnawed():
    """Whole to the top, but deep bites are gone from it and half its capital has come down."""
    p = Piece('pillar_4')
    height = 6.4
    p.add(wear(join(kit.base(), *kit.shaft(height, 2821)), 2821, .028, chips=52, chip=.30, tris=14000, edge=.45, rounds=4), 'limestone', kit.STONE, uv=('cyl', .5))
    torn = lambda x, z: .56 + height + .72 - 1.3 * smooth(.12, .62, x + .35 * z)
    p.add(wear(kit.capital(.56 + height), 2823, .025, chips=18, chip=.2, tris=3000, broken=torn), 'limestone', (.97, .96, .93))
    p.add(wear(box(.92, .24, .66, .02), 2824, .026, chips=12, chip=.2, tris=900), 'limestone', (.95, .94, .91), loc=(1.28, .10, .62), rot=(.10, .7, -.16))
    kit.debris(p, kit.ring_spots(2825, 7, 1.0, 1.8), 2825, .08, .30)
    return p


def details():
    return [*[crag(k) for k in range(5)], tall_break(), gnawed()]
