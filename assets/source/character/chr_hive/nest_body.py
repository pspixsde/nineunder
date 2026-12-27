"""Step 1 of the nest: its skin with holes and folds, the comb that lines it, its roots -> build/hive/nest_pieces.npz

The nest is hollow from the start. Its skin is cut along ragged lines into what stays and what bursts away, so the
living nest and the ruin are one and the same thing. Measured off references/arena-2-nest.jpeg; +x is its left half.
"""
import sys

import numpy as np
from scipy import ndimage

from sculpt import *

CELL = .009 if len(sys.argv) < 2 else float(sys.argv[1])
MID = np.array([0.0, 1.88, 0.0])
LEFT = ((.54, 1.90, .00), (.66, 1.08, 1.10))          # its halves are not alike: the left one is taller
RIGHT = ((-.51, 1.84, .02), (.64, 1.02, 1.06))
CORE = ((.02, 1.80, .00), (.72, .84, .84))
# where the holes are: a point near the skin, how wide. Small ones lie by the groove.
HOLES = [((-.55, 2.02, 1.0), .175), ((.48, 2.33, .95), .175), ((-.76, 2.52, .55), .15), ((.80, 2.56, .30), .165), ((1.02, 1.80, .50), .165), ((-1.10, 1.76, .35), .16),
         ((-.49, 1.26, .85), .17), ((.55, 1.26, .85), .17), ((.72, 2.05, -.75), .175), ((.95, 1.40, -.35), .165), ((-.62, 2.20, -.80), .17), ((-.85, 1.42, -.60), .165),
         ((.27, 1.74, 1.0), .105), ((-.27, 1.72, -1.0), .10), ((.33, 1.30, -.90), .085), ((-1.00, 2.15, -.25), .12)]
SMALL = (12, 13)                                        # these go with the burst


class Field:
    """A distance field on a grid that solids are added to one by one, each only where it reaches."""

    def __init__(self, lo, hi, cell, D=None):
        self.lo, self.cell = np.asarray(lo, float), cell
        self.n = np.ceil((np.asarray(hi) - lo) / cell).astype(int) + 1
        self.D = np.full(self.n, 9.0, "f4") if D is None else D

    def points(self, s):
        g = np.meshgrid(*[np.float32(self.lo[k] + np.arange(s[k].start, s[k].stop) * self.cell) for k in range(3)], indexing="ij")
        return np.stack(g, -1).reshape(-1, 3)

    def box(self, lo, hi):
        a = np.clip(np.floor((np.asarray(lo) - self.lo) / self.cell).astype(int), 0, self.n)
        b = np.clip(np.ceil((np.asarray(hi) - self.lo) / self.cell).astype(int) + 1, 0, self.n)
        return tuple(slice(int(x), int(max(x, y))) for x, y in zip(a, b))

    def fill(self, f):
        def slab(i):
            s = (slice(i[0], i[-1] + 1), slice(0, self.n[1]), slice(0, self.n[2]))
            self.D[s] = f(self.points(s)).reshape(len(i), self.n[1], self.n[2])
        list(POOL.map(slab, np.array_split(np.arange(self.n[0]), max(1, self.n[0] // 6))))

    def join(self, f, lo, hi, k):
        s = self.box(lo, hi)
        d = self.D[s]
        if d.size:
            self.D[s] = smin(d, np.asarray(f(self.points(s)), "f4").reshape(d.shape), k)

    def cut(self, f, lo, hi, k):
        s = self.box(lo, hi)
        d = self.D[s]
        if d.size:
            self.D[s] = smax(d, -np.asarray(f(self.points(s)), "f4").reshape(d.shape), k)

    def strand(self, path, r, k):
        path, r = np.asarray(path, float), np.broadcast_to(np.asarray(r, float), (len(path),))
        for a, b, x, y in zip(path[:-1], path[1:], r[:-1], r[1:]):
            m = max(x, y) + 2 * k + 3 * self.cell
            self.join(lambda P: limb(P, [a, b], [x, y]), np.minimum(a, b) - m, np.maximum(a, b) + m, k)

    def skin(self):
        from skimage import measure
        V, F, _, _ = measure.marching_cubes(self.D, 0.0, spacing=(self.cell,) * 3)
        return outward(V + self.lo, F)


def hull(P):
    d = smin(ball(P, *LEFT), ball(P, *RIGHT), .07)
    return smin(d, ball(P, *CORE), .06)


def frame(n):
    """Across, up along the skin, and out of it."""
    a = unit(np.cross([0, 1, 0], n))
    return np.stack([a, np.cross(n, a), n], 1)


# ---- where it bursts -------------------------------------------------------------------------------------------

def around_groove(P):
    """Angle along the groove (0 in front, 90 on top, 180 behind, in degrees) and how far to its left (m)."""
    q = P - MID
    return np.degrees(np.arctan2(q[:, 1], q[:, 2])) % 360, q[:, 0]


def opening(P, holes):
    """Above 0 where the skin bursts away: metres to the edge, roughly."""
    a, x = around_groove(P)
    a = np.where(a > 270, a - 360, a)
    w = np.interp(a, [-62, -44, -20, 10, 45, 80, 110, 150, 185, 205], [-.10, .10, .34, .52, .50, .40, .33, .30, .14, -.10])
    lean = np.interp(a, [-60, 0, 60, 120, 200], [.02, -.04, .05, -.03, .04])
    d = w - np.abs(x - lean) + .13 * (cloud(P, 3.4, 4) - .5)
    for k, (c, r) in enumerate(holes):
        if k not in SMALL:
            d = np.minimum(d, np.linalg.norm(P - c, axis=1) - r * 1.75)
    return d


# flaps hang on by an edge and peel back, chips fly. Each lies on one side of the groove.
FLAPS = [(-.40, 2.52, .62), (.40, 2.62, .55), (-.32, 1.62, 1.02), (.34, 1.48, .98), (.36, 2.72, -.38), (-.36, 2.62, -.42)]
CHIPS = [(-.16, 2.20, 1.05), (.18, 2.12, 1.08), (.14, 1.72, 1.10), (-.14, 1.32, .92), (.12, 2.78, .52), (-.14, 2.74, .50), (.14, 2.90, .02), (-.14, 2.86, 0), (.13, 2.62, -.68), (-.13, 2.56, -.70), (-.13, 2.05, -1.0), (.13, 2.0, -1.0)]


def skin():
    lo, hi = np.array([-1.40, .55, -1.40]), np.array([1.42, 3.16, 1.42])
    F = Field(lo, hi, CELL)
    F.fill(hull)
    base = Field(lo, hi, CELL, F.D.copy())
    # folds grow on the smooth body
    c = Field(lo, hi, .03)
    c.fill(hull)
    p, i = c.skin()
    p, i = relax(p, i, 3), i
    u = folds_on(p, i, .205 + .06 * cloud(p, 1.6, 3), 12, 60, .95)
    pn = normals(p, i)
    holes = []
    for at, r in HOLES:
        q = np.array(at)
        k = np.argmin(np.linalg.norm(p - q, axis=1))
        n = unit(pn[k] * .75 + unit(p[k] - MID) * .35 + [0, -.10, 0])
        holes.append((p[k], n, r))
    say("folds grown")
    half = Field(lo, hi, CELL * 2)
    half.fill(hull)
    band = np.abs(half.D) < .22
    X = half.points(tuple(slice(0, n) for n in half.n))[band.ravel()]
    U = np.zeros(half.n, "f4")
    U[band] = carry(X, p, u, 5)
    U = ndimage.zoom(ndimage.gaussian_filter(U, .6), np.array(F.n) / np.array(half.n), order=1)[:F.n[0], :F.n[1], :F.n[2]]
    U = np.pad(U, [(0, a - b) for a, b in zip(F.n, U.shape)], mode="edge")
    amp = np.percentile(np.abs(U[np.abs(base.D) < .03]), 97)

    def relief(P, u_, d):
        t = 1 - np.arccos(np.clip(u_ / amp, -1, 1)) / np.pi
        calm = np.ones(len(P), "f4")
        ring = np.zeros(len(P), "f4")
        for c_, n, r in holes:
            q = np.linalg.norm(P - c_, axis=1)
            calm = np.minimum(calm, step(r * 1.25, r * 1.62, q))
            ring = np.maximum(ring, np.exp(-((q - r * 1.72) / (r * .24)) ** 2))
        cleft = step(.080, .03, np.abs(P[:, 0] - .02)) * step(.95, 1.25, P[:, 1])
        fat = .55 + .8 * noise(P, 3.1, 7)
        h = .118 * fat * bulge(t) ** .75 * calm * (1 - .85 * cleft) - .050 * calm + .022 * ring
        a = np.degrees(np.arctan2(P[:, 1] - MID[1], P[:, 2]))
        h = h + cleft * (.010 * np.abs(np.sin(np.radians(a * 26 + 90 * noise(P, 5, 3)))) + .010 * (cloud(P, 16, 5) - .5))
        return h + .014 * (cloud(P, 9, 2) - .5) + .0045 * (cloud(P, 34, 9) - .5)

    def slab(k):
        s = (slice(k[0], k[-1] + 1), slice(0, F.n[1]), slice(0, F.n[2]))
        d = F.D[s]
        m = np.abs(d) < .20
        P = F.points(s)[m.ravel()]
        d[m] -= relief(P, U[s][m], d[m])
    list(POOL.map(slab, np.array_split(np.arange(F.n[0]), F.n[0] // 6)))
    say("skin folded")
    # tissue that spans the groove
    rng = np.random.default_rng(4)
    for a, w in ((9, .20), (-9, .24), (-24, .22), (40, .16), (150, .18), (176, .22), (190, .2)):
        for s in range(2):
            b = np.radians(a + 7 * s + rng.uniform(-3, 3))
            tilt = rng.uniform(-.16, .16)
            e = []
            for x in (-w, -w * .3, w * .35, w):
                q = MID + [x + .02, np.sin(b + tilt * x / w) * 1.3, np.cos(b) * 1.3]
                for _ in range(12):                                          # down onto the skin
                    q = q - unit(q - MID) * float(F.D[tuple(np.clip(((q - lo) / CELL).round().astype(int), 0, F.n - 1))]) * .9
                e.append(q + unit(q - MID) * (.004 if abs(x) > w * .5 else .075))
            F.strand(curve(e, 9), np.r_[.050, .026, .015, .012, .011, .012, .015, .026, .050], .035)
    # holes: a ring of puckered gristle, and a ribbed way in
    for k, (c_, n, r) in enumerate(holes):
        R = frame(n)
        deep = .46 if k not in SMALL and r > .1 else .20
        rng = np.random.default_rng(k)
        teeth = 9 if r > .13 else 7
        cuts = np.sort((np.arange(teeth) + rng.uniform(-.27, .27, teeth)) / teeth * 2 * np.pi)
        high = rng.uniform(.75, 1.2, teeth)

        def polar(P):
            q = (P - np.float32(c_)) @ np.float32(R)
            a = np.arctan2(q[:, 1], q[:, 0])
            return np.hypot(q[:, 0], q[:, 1] * 1.04), a, q[:, 2]

        def rim(P):
            rho, a, h = polar(P)
            e = (a[:, None] - cuts + np.pi) % (2 * np.pi) - np.pi
            gap = np.exp(-(np.abs(e).min(1) * r / (.006 + .035 * r)) ** 2)
            i_ = np.searchsorted(cuts, a % (2 * np.pi)) % teeth
            sag = .010 * np.sin(a * 2 + k)
            fat = r * .27 * (high[i_] * .30 + .70) * (1 - .24 * gap)
            return np.hypot((rho - r * 1.17) * .95, np.maximum(np.abs(h - .015 - sag) - r * .30 * high[i_] ** .5 * (1 - .12 * gap), 0)) - fat

        def way(P):
            rho, a, h = polar(P)
            t = np.clip(-h / deep, 0, 1)
            ribs = .022 * r / .17 * np.abs(np.sin(h * np.pi / (.055 + .02 * r) + .5 * np.sin(a * 2 + k))) ** .6
            wall = r * (1 - .28 * t) - ribs * step(.06, -.02, h) + .012 * np.sin(a * 3 + h * 9 + k)
            return np.maximum(rho - wall, -(h + deep)) * .85
        m = r * 1.9 + .06
        b = np.abs(R) @ np.array([m, m, .16])
        F.join(rim, c_ - b, c_ + b, .040)
        a0, a1 = c_ + n * .3, c_ - n * (deep + .05)
        F.cut(way, np.minimum(a0, a1) - m, np.maximum(a0, a1) + m, .022)
    P, I = biggest(*F.skin())
    P = relax(P, I, 2)
    say("skin", len(I))
    N = normals(P, I)
    q = (P - lo) / CELL
    read = lambda A: ndimage.map_coordinates(A, q.T, order=1)
    d0 = read(base.D)
    t = 1 - np.arccos(np.clip(read(U) / amp, -1, 1)) / np.pi
    rimv, inside, who = np.zeros(len(P)), np.zeros(len(P)), np.zeros(len(P))
    drip = np.zeros(len(P))
    for k, (c_, n, r) in enumerate(holes):
        R = frame(n)
        v = (P - c_) @ R
        rho = np.hypot(v[:, 0], v[:, 1])
        near = step(r * 1.62, r * 1.36, rho) * step(-.12, -.02, v[:, 2]) * (np.abs(v[:, 2]) < .3)
        rimv = np.maximum(rimv, near)
        inn = np.where((rho < r * 1.02) & (v[:, 2] > -.6), np.clip((.02 - v[:, 2]) / .46, 0, 1), 0)
        inside = np.maximum(inside, inn)
        # bile runs out over the lower lip and down
        run = np.exp(-(v[:, 0] / (r * .42) + .5 * (noise(P, 9, k) - .5)) ** 2) * step(-r * .55, -r * .9, v[:, 1]) * step(-r * (2.6 + 2 * (k * .37 % 1)), -r * 1.5, v[:, 1]) * (np.abs(v[:, 2]) < .35) * (k % 5 != 3)
        drip = np.maximum(drip, run)
    a, x = around_groove(P)
    cleft = step(.10, .035, np.abs(P[:, 0] - .02)) * step(.05, -.02, d0) * step(.95, 1.2, P[:, 1])
    return P, I, holes, {"relief": t, "rim": rimv, "tube": inside, "bile": drip, "cleft": cleft, "sunk": np.clip(-d0, -.2, .2)}


def comb():
    """The lining: walls full of cells, seen from inside once it is open."""
    lo, hi = np.array([-1.25, .75, -1.25]), np.array([1.25, 3.0, 1.25])
    # cells: points spread evenly over the inner wall
    c = Field(lo, hi, .045)
    c.fill(lambda P: hull(P) + .125)
    p, i = c.skin()
    rng = np.random.default_rng(3)
    pick = [p[0]]
    d = np.linalg.norm(p - p[0], axis=1)
    want = .155 + .06 * noise(p, 2.2, 5)
    while True:
        k = np.argmax(d / want)
        if d[k] < want[k]:
            break
        pick.append(p[k])
        d = np.minimum(d, np.linalg.norm(p - p[k], axis=1))
    pick = np.array(pick)
    for _ in range(4):
        who = cKDTree(pick).query(p)[1]
        pick = np.stack([np.bincount(who, p[:, k], len(pick)) / np.maximum(np.bincount(who, minlength=len(pick)), 1) for k in range(3)], 1)
    deep = rng.uniform(.055, .125, len(pick))
    F = Field(lo, hi, .0125)

    def f(P):
        d0 = hull(P) + .125
        out = np.full(len(P), .5, "f4")
        m = np.abs(d0) < .32
        q = P[m]
        q = q + .035 * np.stack([noise(q, 6, 1) - .5, noise(q, 6, 2) - .5, noise(q, 6, 3) - .5], 1)
        # distance along the wall, not into it: push the points onto the wall first
        r = unit(q - MID)
        w = q - r * d0[m][:, None]
        dd, ii = cKDTree(pick).query(w, k=6)
        e = (dd[:, 1:] ** 2 - dd[:, :1] ** 2) / (2 * np.linalg.norm(pick[ii[:, 1:]] - pick[ii[:, :1]], axis=2))
        edge = -.016 * np.log(np.exp(-e / .016).sum(1))                       # round cells, not honeycomb from a ruler
        wall = .004 + .016 * noise(q, 5, 8)
        depth = d0[m]                                                         # grows outwards
        cell = smax(.0 + wall - edge, depth - deep[ii[:, 0]] + .02, .045)      # < 0: hollow of a cell
        out[m] = smin(depth, cell, .030)
        return np.where(m, out, d0)                                           # < 0: the free space inside
    F.fill(f)
    P, I = biggest(*F.skin())
    P = relax(P, I, 2)
    I = I[:, ::-1]                                                            # it is looked at from within
    N = normals(P, I)
    d0 = hull(P) + .125
    P = P + N * (.008 * (cloud(P, 14, 2) - .5) + .003 * (cloud(P, 50, 4) - .5))[:, None]
    say("comb", len(I), len(pick), "cells")
    return P, I, {"deep": step(.02, .15, d0)}


def into(p):
    """The same point, moved up into the body until it is well under the skin."""
    p = np.array(p, float)
    while hull(p[None])[0] > -.10:
        p += unit([-p[0] * .6, 1.0, -p[2] * .6]) * .02
    return p


def roots():
    lo, hi = np.array([-1.95, -.34, -1.95]), np.array([1.95, 1.60, 1.95])
    F = Field(lo, hi, .0115)
    rng = np.random.default_rng(11)
    tips = []
    for k in range(9):
        a = (k + rng.uniform(-.22, .22)) / 9 * 2 * np.pi + .2
        o, s = np.array([np.sin(a), 0, np.cos(a)]), np.array([np.cos(a), 0, -np.sin(a)])
        top = o * rng.uniform(.52, .64) + [0, rng.uniform(1.04, 1.12), 0]
        top = into(top)
        knee = o * rng.uniform(.80, .92) + s * rng.uniform(-.08, .08) + [0, rng.uniform(.52, .66), 0]
        foot = o * rng.uniform(1.05, 1.18) + s * rng.uniform(-.14, .14) + [0, .13, 0]
        c = curve([top, knee, foot], 12)
        c += rng.normal(0, .012, c.shape) * np.r_[0, np.ones(10), 0][:, None]
        F.strand(c, np.interp(np.linspace(0, 1, 12), [0, .3, .7, 1], [.150, .082, .070, .085]) * rng.uniform(.85, 1.15), .05)
        for bend, l, r0 in ((rng.uniform(-.75, -.35), rng.uniform(.42, .70), .062), (rng.uniform(-.12, .15), rng.uniform(.55, .85), .070), (rng.uniform(.35, .85), rng.uniform(.30, .75), .054)):
            b = a + bend                                                      # it splits where it meets the ground, and splits again
            q, side = np.array([np.sin(b), 0, np.cos(b)]), np.array([np.cos(b), 0, -np.sin(b)]) * rng.choice([-1, 1])
            start = foot + (knee - foot) * rng.uniform(0, .22)
            e = curve([start, foot + q * l * .35 + side * .03 + [0, -.075, 0], foot + q * l * .75 - side * .05 + [0, -.125, 0], foot + q * l * 1.1 + side * .03 + [0, -.36, 0]], 12)
            F.strand(e, np.interp(np.linspace(0, 1, 12), [0, .35, .8, 1], [r0, r0 * .62, r0 * .30, .010]), .05)
            for at, turn in ((5, 1), (7, -1)):
                h = e[at]
                v = unit(q + side * turn * rng.uniform(.5, .9))
                m = rng.uniform(.16, .34)
                F.strand(curve([h, h + v * m * .55 + [0, -.02, 0], h + v * m + [0, -.22, 0]], 6), np.linspace(r0 * .42, .008, 6), .03)
        tips.append((top, knee, foot))
        for j in range(2):                                                    # thin strands beside it
            t = o * rng.uniform(.75, .92) + s * rng.uniform(-.24, .24) + [0, rng.uniform(1.05, 1.25), 0]
            t = into(t)
            g = o * rng.uniform(1.0, 1.35) + s * rng.uniform(-.3, .3) + [0, .06, 0]
            F.strand(curve([t, (t + g) / 2 - o * .06, g, g + o * .12 + [0, -.3, 0]], 11), np.interp(np.linspace(0, 1, 11), [0, .15, .6, .85, 1], [.06, .026, .020, .040, .018]), .03)
    for k in range(9):                                                        # they cross from one to the next
        a, b = tips[k], tips[(k + 1) % 9]
        if rng.uniform() < .8:
            F.strand(curve([a[1] + [0, .12, 0], (a[1] + b[1]) / 2 + [0, rng.uniform(.10, .3), 0], b[1] + [0, rng.uniform(.0, .25), 0]], 8), [.040, .026, .02, .017, .017, .02, .026, .04], .04)
        if rng.uniform() < .6:
            F.strand(curve([a[2] + [0, .12, 0], (a[2] + b[1]) / 2 + [0, .1, 0], b[1] + [0, -.1, 0]], 8), [.036, .024, .018, .015, .015, .018, .024, .036], .035)
    F.join(lambda P: ball(P, (0, 1.02, 0), (.66, .26, .66)), (-.9, .6, -.9), (.9, 1.42, .9), .08)
    F.join(lambda P: smin(limb(P, [(0, 1.2, 0), (.03, .6, .02), (0, -.1, 0)], [.52, .34, .52]), .5 + 0 * P[:, 0], .01) + .05 * np.sin(np.arctan2(P[:, 2], P[:, 0]) * 9 + 3 * P[:, 1]), (-.8, -.34, -.8), (.8, 1.42, .8), .06)
    # fibres run along everything
    s = tuple(slice(0, n) for n in F.n)
    m = np.abs(F.D) < .035
    P = F.points(s)[m.ravel()]
    a = np.arctan2(P[:, 0], P[:, 2])
    thick = ndimage.zoom(ndimage.gaussian_filter((F.D[::2, ::2, ::2] < 0).astype('f4'), 3), 2, order=1)[:F.n[0], :F.n[1], :F.n[2]]
    thick = np.pad(thick, [(0, a - b) for a, b in zip(F.n, thick.shape)], mode='edge')[m]
    F.D[m] -= step(.10, .34, thick) * .012 * (np.abs(np.sin(a * 34 + 5 * noise(P, 4, 1) + 6 * noise(P, 9, 2))) - .5) + .007 * (cloud(P, 12, 5) - .5)
    P, I = biggest(*F.skin())
    P = relax(P, I, 2)
    ok = P[I].mean(1)[:, 1] > -.30
    say("roots", len(I))
    return P, I[ok], {"high": np.clip(P[:, 1] / 1.2, 0, 1)}


def drop(length, seed):
    """A string of bile that hangs from 0 down to -length and ends in a drop."""
    t = np.linspace(0, 1, 60)
    c = np.stack([.006 * np.sin(t * 5 + seed), -length * t, .006 * np.sin(t * 4 + 2 * seed)], 1)
    r = np.interp(t, [0, .06, .18, .5, .80, .90, .95, 1], [.052, .034, .017, .0085, .0100, .0215, .0235, .0150])

    def f(P):
        return smin(limb(P, c, r), ball(P, (0, .0, .0), (.075, .024, .045)), .02)
    return biggest(*march(f, (-.09, -length - .05, -.07), (.09, .06, .07), .0055))


DROPS = [(0, .36), (1, .62), (3, .30), (4, .46), (6, .52), (7, .58), (8, .44), (11, .34)]        # hole, length


def main():
    BUILD.mkdir(parents=True, exist_ok=True)
    keep = {}
    P, I, holes, x = skin()
    keep |= {"holes": np.array([[*c, *n, r] for c, n, r in holes])}

    def put(name, P, I, x, budget):
        N = normals(P, I)
        p, i = fewer(P, I, budget)
        say(f"{name:8s} {len(I):8d} -> {len(i)}")
        keep.update({f"{name}/P": P.astype("f4"), f"{name}/I": I.astype("i4"), f"{name}/p": p, f"{name}/i": i, f"{name}/hollow": hollows(P, I, N, 8).astype("f4")} |
                    {f"{name}/x/{k}": np.asarray(v, "f4") for k, v in x.items()})
    put("skin", P, I, x, 22000)
    put("comb", *comb(), 9000)
    put("roots", *roots(), 11000)
    p, i = drop(.5, 1)
    put("drop", p, i, {"along": np.clip(-p[:, 1] / .5, 0, 1)}, 260)
    np.savez(BUILD / "nest_pieces.npz", **keep)


if __name__ == "__main__":
    main()
