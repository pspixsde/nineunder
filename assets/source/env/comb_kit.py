"""The kit of Velmora's Comb: what stands, hangs and creeps in it, modelled as volumes like its walls.

    python assets/source/env/comb_kit.py            # all pieces, some 15 s
    python assets/source/env/comb_kit.py lump sacs  # only these into a scratch file (build/comb/kit_part.glb)

Writes assets/models/env/arena_comb.glb, one mesh per piece and surface ('<piece>:<surface>'), +y up, metres. Flesh carries what
kMapFlesh reads (shaders/comb.slang): uv.x = how much snow, sand or ash may lie there; uv.y = 2 for wet skin without folds
(slime, sacs, ink), 3 for dry (bone, crust), below -1 for what glows by itself. Every piece comes twice: '<piece>_far' is
coarser, for the distance (Comb::appendStatic). comb_place.py says where the pieces go.
"""
import sys
import time
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from comb_field import folds, fbm, mix, smooth, vnoise
from comb_mesh import nets, trilinear, write_glb

ROOT = Path(__file__).resolve().parents[3]
WEB, MEAT, PALE, DEEP = (np.array(c) for c in ((.44, .365, .295), (.212, .152, .124), (.345, .278, .226), (.105, .038, .030)))
SLIME, SAC, BONE, INK = (np.array(c) for c in ((.30, .275, .085), (.52, .40, .115), (.47, .41, .30), (.012, .013, .016)))
STONE = np.array((.98, .93, .80))


def smin(a, b, k):
    t = np.clip(.5 + .5 * (a - b) / k, 0, 1)
    return a + (b - a) * t - k * t * (1 - t)


class Volume:
    """A solid, as distances on a grid: below zero inside."""

    coarse = 1.0

    def __init__(self, lo, hi, h=.12):
        h *= Volume.coarse
        self.h, self.lo = h, np.array(lo, float)
        self.n = np.ceil((np.array(hi) - self.lo) / h).astype(int) + 1
        self.ax = [self.lo[a] + np.arange(self.n[a]) * h for a in range(3)]
        self.D = np.full(self.n, 4.0, 'f4')

    def part(self, lo, hi):
        s = tuple(slice(max(0, int((lo[a] - self.lo[a]) / self.h)), max(0, int((hi[a] - self.lo[a]) / self.h) + 2)) for a in range(3))
        g = np.meshgrid(*(self.ax[a][s[a]] for a in range(3)), indexing='ij')
        return s, np.stack([a.ravel() for a in g], 1)

    def put(self, f, lo, hi, k=.12, cut=False):
        s, p = self.part(np.array(lo) - k - .3, np.array(hi) + k + .3)
        if len(p) == 0:
            return self
        d = f(p).reshape(self.D[s].shape)
        self.D[s] = -smin(-self.D[s], d, k) if cut else smin(self.D[s], d, k)
        return self

    def tube(self, points, radii, k=.12, whole=False):
        """A strand along `points` (Catmull-Rom between them)."""
        p = np.array(points, float)
        r = np.broadcast_to(np.array(radii, float), len(p)) if np.ndim(radii) == 0 else np.interp(np.linspace(0, 1, len(p)), np.linspace(0, 1, len(radii)), radii)
        q = np.concatenate((2 * p[:1] - p[1:2], p, 2 * p[-1:] - p[-2:-1]))
        rows, rr = [], []
        for i in range(1, len(q) - 2):
            a, b, c, d = q[i - 1:i + 3]
            m = max(1, int(np.linalg.norm(c - b) / .45))
            t = np.arange(m)[:, None] / m
            rows.append(.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t ** 2 + (3 * b - a - 3 * c + d) * t ** 3))
            rr.append(r[i - 1] + (r[i] - r[i - 1]) * t[:, 0])
        p, r = np.concatenate((*rows, p[-1:])), np.concatenate((*rr, r[-1:]))
        if whole:                                                # one strand first, then into the rest: no swelling at its joints
            def g(x):
                best = np.full(len(x), 9.0)
                for a, b, ra, rb in zip(p, p[1:], r, r[1:]):
                    ab = b - a
                    t = np.clip((x - a) @ ab / max(ab @ ab, 1e-9), 0, 1)
                    best = np.minimum(best, np.linalg.norm(x - a - ab * t[:, None], axis=1) - (ra + (rb - ra) * t))
                return best
            return self.put(g, p.min(0) - r.max(), p.max(0) + r.max(), k)
        for a, b, ra, rb in zip(p, p[1:], r, r[1:]):
            def f(x, a=a, b=b, ra=ra, rb=rb):
                ab = b - a
                t = np.clip((x - a) @ ab / max(ab @ ab, 1e-9), 0, 1)
                return np.linalg.norm(x - a - ab * t[:, None], axis=1) - (ra + (rb - ra) * t)
            m = max(ra, rb)
            self.put(f, np.minimum(a, b) - m, np.maximum(a, b) + m, k)
        return self

    def ball(self, c, r, k=.2, cut=False):
        r = np.broadcast_to(np.array(r, float), 3)
        c = np.array(c, float)
        return self.put(lambda x: (np.linalg.norm((x - c) / r, axis=1) - 1) * r.min(), c - r, c + r, k, cut)

    def box(self, c, half, k=.03, turn=0.0, tilt=0.0, round_=.05, cut=False):
        c, half = np.array(c, float), np.array(half, float)
        cy, sy, cx, sx = np.cos(turn), np.sin(turn), np.cos(tilt), np.sin(tilt)
        R = np.array(((cy, 0, -sy), (0, 1, 0), (sy, 0, cy))) @ np.array(((1, 0, 0), (0, cx, sx), (0, -sx, cx)))
        reach = np.abs(R.T) @ half

        def f(x):
            q = np.abs((x - c) @ R.T) - half + round_
            return np.linalg.norm(np.maximum(q, 0), axis=1) + np.minimum(q.max(1), 0) - round_
        return self.put(f, c - reach, c + reach, k, cut)

    def swell(self, f, band=.8):
        near = np.abs(self.D) < band
        g = np.argwhere(near)
        self.D[near] += f(self.lo + g * self.h).astype('f4')
        return self

    def mesh(self, colour, uv, reach=(.15, .35, .8), dark=1.1):
        """`colour(points, normals)`, `uv(points, normals)`. Occlusion goes into the colour."""
        F = -self.D
        v, t = nets(F)
        e = np.eye(3) * .8
        n = -np.stack([trilinear(F, v + e[a]) - trilinear(F, v - e[a]) for a in range(3)], 1)
        n /= np.maximum(np.linalg.norm(n, axis=1), 1e-9)[:, None]
        occ = sum(np.clip((m + np.minimum(trilinear(F, v + n * m / self.h), 0)) / m, 0, 1) for m in reach) / len(reach)
        ao = np.clip(1 - dark * occ, .06, 1)
        p = self.lo + v * self.h
        col = colour(p, n) * (.14 + .86 * ao)[:, None]
        return p, n, uv(p, n), col, t


def flesh_colour(size=.55, web=None, seed=0.0):
    def f(p, n):
        fold = folds(p, size)
        c = mix(MEAT, PALE, (smooth(.25, .8, fold))[:, None])
        if web is not None:
            c = mix(c, WEB, web(p)[:, None])
        c = c * mix(np.array((1.05, .91, .86)), np.array((.94, 1.03, .90)), smooth(.3, .7, vnoise(p * .55 + 14 + seed))[:, None])
        return c * (.72 + .56 * fbm(p * 1.1 + 5 + seed, 2))[:, None]
    return f


def plain(c, rough=.35):
    return lambda p, n: np.asarray(c) * (1 - rough / 2 + rough * fbm(p * 2.3 + 3, 2))[:, None]


def lies(p, n):
    return np.stack((smooth(.30, .75, n[:, 1] + .3 * (vnoise(p * 1.7) - .5)), np.zeros(len(p))), 1)


def sleek(p, n):
    return np.stack((np.zeros(len(p)), np.full(len(p), 2.0)), 1)


def dry(p, n):
    return np.stack((np.zeros(len(p)), np.full(len(p), 3.0)), 1)


def polar(r, a, y):
    return np.array((r * np.cos(a), y, r * np.sin(a)))


def drips(vol, spots, rng, lo=.6, hi=2.2, r=.055):
    """Slime that has run down and hangs there in strands with a bead at the end."""
    for p in spots:
        l = rng.uniform(lo, hi)
        w = r * rng.uniform(.7, 1.3)
        vol.tube([p + (0, .25, 0), p, p - (0, l * .4, 0), p - (0, l, 0)], [w * 3.0, w * 1.7, w * .75, w * .6], k=.05)
        vol.ball(p - (0, l, 0), (w * 1.35, w * 2.4, w * 1.35), k=.05)


# ---- Flesh -------------------------------------------------------------------------------------------------

def pillar(seed, H=14.0, turns=.55):
    """Strands twisted into a trunk; they run out into roots over the floor and into branches under the ceiling."""
    rng = np.random.default_rng(seed)
    vol = Volume((-5.2, -.7, -5.2), (5.2, H + .9, 5.2), .125)
    waist = lambda y: .62 + .42 * smooth(4.2, .6, y) + .55 * smooth(H - 4.6, H - .8, y)
    lean = lambda y: np.array((.45 * np.sin(y * .33 + seed), 0, .4 * np.sin(y * .27 + 2 + seed)))
    vol.tube([lean(y) + (0, y, 0) for y in np.linspace(-.4, H + .3, 9)], [1.0, .8, .62, .58, .6, .66, .8, 1.0], k=.3)
    n = 7
    for k in range(n):
        a0 = 2 * np.pi * (k + rng.uniform(-.2, .2)) / n
        w = rng.uniform(.30, .46)
        ys = np.linspace(1.5, H - 1.9, 10)
        trunk = [lean(y) + polar(waist(y), a0 + turns * 2 * np.pi * y / H, y) for y in ys]
        out = a0 + rng.uniform(-.4, .4)
        far = rng.uniform(2.7, 4.4)
        root = [polar(far, out - .25, -.35), polar(far * .72, out - .1, .02), polar(far * .45, out, .34)]
        end = a0 + turns * 2 * np.pi + rng.uniform(-.3, .3)
        far = rng.uniform(2.6, 4.4)
        top = [polar(far * .42, end + .1, H - .75), polar(far * .72, end + .2, H - .15), polar(far, end + .3, H + .45)]
        vol.tube(root + trunk + top, [.10, .20, w * .9, w * 1.05, w, w * .9, w, w * 1.05, w * .9, w * .7, .2, .12], k=.16)
        for s in (-1, 1):                                       # each forks
            if rng.random() < .8:
                b = out + s * rng.uniform(.3, .6)
                l = rng.uniform(1.0, 1.9)
                vol.tube([root[2], polar(1.5 + l * .5, b, .12), polar(1.7 + l, b + s * .2, -.3)], [w * .6, .15, .07], k=.14)
            if rng.random() < .8:
                b = end + s * rng.uniform(.3, .6)
                l = rng.uniform(1.0, 1.9)
                vol.tube([top[0], polar(1.4 + l * .5, b, H - .1), polar(1.7 + l, b + s * .2, H + .4)], [w * .6, .16, .09], k=.14)
    for k in range(16):                                         # thin sinews round it, and webs between the roots
        a = rng.uniform(0, 7)
        y = rng.uniform(1.5, H - 4)
        l = rng.uniform(2, 4)
        vol.tube([lean(y + l * t) + polar(waist(y + l * t) + .34, a + 2.0 * t * rng.choice((.7, 1)), y + l * t) for t in np.linspace(0, 1, 6)], [.05, .10, .10, .05], k=.10)
    for y0, s in ((.15, 1), (H - .35, -1)):
        for k in range(11):
            a, r = rng.uniform(0, 2 * np.pi), rng.uniform(1.2, 2.6)
            b = a + rng.uniform(.4, .8)
            vol.tube([polar(r, a, y0 + s * .1), polar(r * .92, (a + b) / 2, y0 + s * rng.uniform(.2, .7)), polar(r * rng.uniform(.9, 1.2), b, y0)], [.11, .055, .11], k=.12)
    trunk = lambda p: smooth(2.4, 1.2, np.hypot(p[:, 0], p[:, 2]))
    vol.swell(lambda p: -(folds(p * (1, .7, 1), .62) - .62) * .13 * trunk(p))
    ends = lambda p: np.clip(smooth(1.2, 2.4, np.hypot(p[:, 0], p[:, 2])) + .25, 0, 1)
    wet = Volume((-4, H - 4.6, -4), (4, H + .6, 4), .06)
    drips(wet, [polar(rng.uniform(1.4, 3.2), rng.uniform(0, 7), H - rng.uniform(.0, .3)) for _ in range(9)], rng, .8, 3.2)
    return [('flesh', *vol.mesh(flesh_colour(.62, ends, seed), lies)), ('flesh', *wet.mesh(plain(SLIME), sleek))]


def lump(seed, tall=5.2, fat=2.1, n=17):
    """A lump of brain that hangs from the ceiling (y = 0) on strands, dripping."""
    rng = np.random.default_rng(seed)
    vol = Volume((-3.6, -tall - 1.0, -3.6), (3.6, 3.4, 3.6), .115)
    vol.ball((0, -tall * .42, 0), (fat * .72, tall * .36, fat * .72), k=.3)
    low = []
    for k in range(n):
        t = (k + .5) / n
        y = -tall * (.16 + .78 * t)
        w = fat * (.95 * np.sin(np.pi * (.26 + .62 * t)))
        a = k * 2.4 + rng.uniform(-.3, .3)
        r = fat * rng.uniform(.26, .44) * (1.1 - .45 * t)
        c = polar(max(w - r * .7, 0) * rng.uniform(.8, 1.05), a, y)
        vol.ball(c, r, k=.16)
        low.append(c - (0, r * .85, 0))
    for k in range(13):
        a = 2 * np.pi * (k + rng.uniform(-.3, .3)) / 13
        far = rng.uniform(.75, 1.25) * fat
        y = -tall * rng.uniform(.18, .42)
        w = rng.uniform(.09, .2)
        vol.tube([polar(fat * .78, a + .15, y), polar(fat * .95, a, y * .45), polar(fat * .8, a - .05, .5), polar(far, a - .1, 3.3)], [w * .7, w * 1.2, w * .9, w * .3], k=.2)
        if k % 2:
            b = a + 2 * np.pi / 13
            vol.tube([polar(fat, a, y * .4), polar(fat * 1.15, (a + b) / 2, y * .4 - .35), polar(fat, b, y * .3)], [.09, .05, .09], k=.12)
    vol.swell(lambda p: -(folds(p + seed, .58) - .62) * .24 * smooth(-.5, -1.4, p[:, 1]))
    strands = lambda p: np.clip(smooth(-1.5, -.2, p[:, 1]) + smooth(fat * .9, fat * 1.2, np.hypot(p[:, 0], p[:, 2])), 0, 1)
    wet = Volume((-3.4, -tall - 4.2, -3.4), (3.4, .4, 3.4), .06)
    drips(wet, [low[i] for i in rng.choice(np.arange(n // 3, n), min(10, n - n // 3), replace=False)], rng, .7, 2.9)
    return [('flesh', *vol.mesh(flesh_colour(.58, strands, seed), lies)), ('flesh', *wet.mesh(plain(SLIME), sleek))]


def brain(seed, size=(2.0, 1.45, 1.55)):
    """A lump of brain on the floor, held down by strands: cover."""
    rng = np.random.default_rng(seed)
    s = np.array(size)
    vol = Volume(-s * (1.9, .35, 2.0) - (.2, .2, .2), s * (1.9, 1.25, 2.0) + .3, .085)
    for z in (-.36, .36):
        vol.ball((0, s[1] * .42, z * s[2]), s * (.97, .62, .66), k=.10)
    for k in range(7):
        a = rng.uniform(0, 2 * np.pi)
        vol.ball((np.cos(a) * s[0] * .72, s[1] * rng.uniform(.25, .5), np.sin(a) * s[2] * .72), s.min() * rng.uniform(.22, .36), k=.18)
    vol.swell(lambda p: -(folds(p + seed * 3, .46) - .62) * .27)
    n = 15
    feet = []
    for k in range(n):
        a = 2 * np.pi * (k + rng.uniform(-.25, .25)) / n
        d = np.array((np.cos(a) * s[0], 0, np.sin(a) * s[2]))
        w = rng.uniform(.06, .12)
        far = rng.uniform(1.35, 1.75)
        line = [d * .80 + (0, s[1] * rng.uniform(.55, .85), 0), d * 1.02 + (0, s[1] * .38, 0), d * 1.2 + (0, .16, 0), d * far - (0, .15, 0)]
        vol.tube(line, [w * .8, w * 1.1, w * 1.3, w * .7], k=.13)
        feet.append(line)
    for a, b in zip(feet, feet[1:] + feet[:1]):
        i = rng.integers(1, 3)
        vol.tube([a[i], (a[i] + b[i]) / 2 - (0, .06, 0), b[i]], [.06, .035, .06], k=.10)
    web = lambda p: smooth(1.0, 1.16, np.hypot(p[:, 0] / s[0], p[:, 2] / s[2]))
    return [('flesh', *vol.mesh(flesh_colour(.46, web, seed), lies, reach=(.1, .25, .5)))]


def sacs(seed, r=1.7, n=9):
    """Yellow sacs in a net of gristle."""
    rng = np.random.default_rng(seed)
    vol = Volume((-r * 1.8, -.4, -r * 1.8), (r * 1.8, r * 1.15, r * 1.8), .08)
    vol.ball((0, -.15, 0), (r, r * .62, r), k=.1)
    balls = [((0, r * .46, 0), r * .33)]
    for k in range(n - 1):
        a = 2 * np.pi * k / (n - 1) + rng.uniform(-.2, .2)
        ring = .62 if k % 2 else .80
        q = r * rng.uniform(.22, .33)
        balls.append((polar(r * ring, a, r * (.30 if k % 2 else .10) + .08), q))
    for k in range(13):
        a = 2 * np.pi * (k + rng.uniform(-.3, .3)) / 13
        vol.tube([polar(r * .85, a, .3), polar(r * 1.15, a + .1, .06), polar(r * rng.uniform(1.4, 1.7), a + .15, -.18)], [.14, .10, .05], k=.14)
    for c, q in balls:                                          # a rim round each
        vol.ball(c, q * 1.17, k=.12)
    for c, q in balls:
        vol.ball(np.array(c) * 1.10 + (0, q * .18, 0), q * 1.02, k=.05, cut=True)
    eggs = Volume((-r * 1.4, -.4, -r * 1.4), (r * 1.4, r * 1.25, r * 1.4), .07)
    for c, q in balls:
        eggs.ball(np.array(c) * 1.03 + (0, q * .04, 0), q * .99, k=.01)
    skin = lambda p, n: SAC * mix(np.array((.62, .42, .30)), np.array((1.25, 1.12, .9)), smooth(-.1, .8, n[:, 1])[:, None]) * (.75 + .5 * vnoise(p * 3.4))[:, None]
    return [('flesh', *vol.mesh(flesh_colour(.4, lambda p: np.full(len(p), .75), seed), lies, reach=(.1, .25, .5))),
            ('flesh', *eggs.mesh(skin, sleek, reach=(.1, .3), dark=.5))]


def fan(seed, H=10.0, wide=7.0, deep=3.2):
    """A web of gristle from a wall (z = 0) out over the floor: thick strands with holes between them."""
    rng = np.random.default_rng(seed)
    vol = Volume((-wide * .75, -.6, -2.2), (wide * .75, H + 2, deep + 1.4), .11)
    n = 8
    lines = []
    for k in range(n):
        u = (k + .5) / n - .5 + rng.uniform(-.03, .03)
        out = deep * (1 - 1.5 * abs(u)) * rng.uniform(.8, 1.1)
        w = rng.uniform(.11, .24)
        line = [np.array(q) for q in ((u * wide * .22, H + 1.6, -1.9), (u * wide * .26, H * .82, -.15), (u * wide * .42, H * .52, .55 + .1 * out), (u * wide * .7, H * .24, .7 + .42 * out),
                                      (u * wide * .95, H * .07, .8 + .8 * out), (u * wide * 1.15, -.3, .9 + 1.1 * out))]
        vol.tube(line, [w * .3, w * .75, w, w * 1.1, w * 1.4, w * .9], k=.12)
        lines.append(np.array(line))
    for a, b in zip(lines, lines[1:]):
        for t in np.sort(rng.uniform(.6, 4.8, 8)):
            t2 = np.clip(t + rng.uniform(-.55, .55), 0, 5)
            at = lambda l, s: np.array([np.interp(s, np.arange(6), l[:, c]) for c in range(3)])
            p, q = at(a, t), at(b, t2)
            w = rng.uniform(.045, .10)
            vol.tube([p, (p + q) / 2 + (0, -.12 * np.linalg.norm(q - p), .05), q], [w * 1.8, w, w * 1.8], k=.13)
    wet = Volume((-wide * .5, H * .1, -.5), (wide * .5, H, deep), .06)
    drips(wet, [lines[i][2] * (1, .9, 1) for i in rng.choice(n, 5, replace=False)], rng, .8, 2.6)
    return [('flesh', *vol.mesh(flesh_colour(.6, lambda p: np.full(len(p), .85), seed), lies)), ('flesh', *wet.mesh(plain(SLIME), sleek))]


def coil(seed, H=6.5, r=.78):
    """Flesh that winds up round a column (radius ~ .6) and has put down roots round its foot."""
    rng = np.random.default_rng(seed)
    vol = Volume((-2.6, -.4, -2.6), (2.6, H + .6, 2.6), .09)
    for k in range(3):
        a = 2.1 * k + rng.uniform(-.3, .3)
        w, up = rng.uniform(.15, .27), H * rng.uniform(.65, 1)
        vol.tube([polar(rng.uniform(1.8, 2.4), a - .5, -.25), polar(1.25, a - .25, .12)] +
                 [polar(r + .06 * np.sin(5 * t), a + t * 4.4, .5 + t * up) for t in np.linspace(0, 1, 9)], [.07, w, w * 1.3, w, w * .8, w * .3], k=.12)
    for k in range(12):
        a = 2 * np.pi * (k + rng.uniform(-.3, .3)) / 12
        vol.tube([polar(r, a, rng.uniform(.8, 2.4)), polar(r * 1.15, a + .1, .5), polar(1.35, a + .15, .08), polar(rng.uniform(1.6, 2.3), a + .2, -.2)], [.05, .09, .09, .05], k=.13)
    vol.swell(lambda p: -(folds(p + seed, .34) - .6) * .07)
    return [('flesh', *vol.mesh(flesh_colour(.34, lambda p: smooth(1.0, .3, p[:, 1]) * .7, seed), lies, reach=(.1, .25, .5)))]


def roots(seed, l=6.0):
    """Roots that creep over the floor."""
    rng = np.random.default_rng(seed)
    vol = Volume((-l * .62, -.4, -1.9), (l * .62, .75, 1.9), .08)
    for k in range(6):
        z = rng.uniform(-.9, .9)
        x = np.linspace(-l / 2, l / 2, 9)
        w = rng.uniform(.08, .20)
        path = [np.array((q, .05 + .22 * np.sin(q * 1.3 + k) * (abs(q) < l * .4) - .3 * (abs(q) > l * .47), z + .5 * np.sin(q * rng.uniform(.6, 1.1) + k))) for q in x]
        vol.tube(path, [.04, w, w * 1.2, w, .04], k=.12)
        for _ in range(2):
            i = rng.integers(2, 7)
            vol.tube([path[i], path[i] + (rng.uniform(-.6, .6), -.03, rng.choice((-1, 1)) * .5), path[i] + (rng.uniform(-1, 1), -.3, rng.choice((-1, 1)) * 1.0)], [w * .7, .07, .03], k=.12)
    return [('flesh', *vol.mesh(flesh_colour(.3, lambda p: np.full(len(p), .45), seed), lies, reach=(.08, .2, .4)))]


def rib(seed, H=3.4):
    """One curved rib that stands out of the sand."""
    rng = np.random.default_rng(seed)
    bow = rng.uniform(.9, 1.3)
    vol = Volume((-.6, -1.0, -.6), (2.2, H + .4, .6), .05)
    t = np.linspace(0, 1, 9)
    vol.tube([(bow * (1.75 * s ** 2.4 - .35 * np.sin(np.pi * s)) - .1, -.8 + (H + .8) * np.sin(s * 1.45) / np.sin(1.45), .05 * np.sin(9 * s)) for s in t], [.30, .25, .20, .18, .165, .15, .125, .09, .035], k=.05)
    vol.swell(lambda p: (fbm(p * 5, 2) - .5) * .05)
    crack = lambda p, n: BONE * (.62 + .5 * smooth(-.2, 1.4, p[:, 1]))[:, None] * (1 - .55 * smooth(.62, .8, vnoise(p * (6, 1.4, 6))))[:, None]
    return [('flesh', *vol.mesh(crack, lambda p, n: np.stack((lies(p, n)[:, 0] * smooth(.5, .1, p[:, 1]), np.full(len(p), 3.0)), 1), reach=(.1, .3)))]


def vent(seed, r=1.35):
    """The crust has burst open: broken plates round a hole that glows."""
    rng = np.random.default_rng(seed)
    vol = Volume((-r * 2.1, -.7, -r * 2.1), (r * 2.1, 1.7, r * 2.1), .075)
    n = 11
    for k in range(n):
        a = 2 * np.pi * (k + rng.uniform(-.25, .25)) / n
        d = r * rng.uniform(1.0, 1.25)
        l, w = rng.uniform(.5, .95), rng.uniform(.28, .5)
        vol.box(polar(d, a, .12 + .3 * l), (w, .09 + .06 * rng.random(), l), k=.05, turn=np.pi / 2 - a, tilt=rng.uniform(.45, 1.0), round_=.03)
    for k in range(9):
        a = rng.uniform(0, 7)
        vol.box(polar(r * rng.uniform(1.35, 1.8), a, -.02), (rng.uniform(.25, .55), .12, rng.uniform(.25, .55)), k=.05, turn=a, tilt=rng.uniform(-.25, .25), round_=.03)
    vol.ball((0, -.62, 0), (r * 2.0, .75, r * 2.0), k=.2)
    vol.ball((0, .55, 0), (r * .92, 1.05, r * .92), k=.12, cut=True)
    vol.swell(lambda p: (fbm(p * 2.6, 3) - .5) * .20)
    crust = lambda p, n: np.array((.052, .043, .040)) * (.6 + .9 * fbm(p * 2.1, 2))[:, None]

    def hot(p, n):
        d = np.hypot(p[:, 0], p[:, 2]) / r
        inward = -(p[:, 0] * n[:, 0] + p[:, 2] * n[:, 2]) / np.maximum(d * r, .05)
        glow = smooth(1.28, .55, d) * smooth(-.35, .5, inward + .6 * (n[:, 1] > .7) * (d < .8)) * smooth(1.1, -.1, p[:, 1])
        return np.stack((smooth(.5, .8, n[:, 1]) * smooth(1.15, 1.6, d), -.55 - 1.45 * glow), 1)
    return [('flesh', *vol.mesh(crust, hot, reach=(.1, .3, .6)))]


def spout():
    """What is left of the ink fall: it runs together under the ceiling (y = 0) and tears off on the way down."""
    rng = np.random.default_rng(4)
    vol = Volume((-3.2, -9.5, -3.2), (3.2, .9, 3.2), .085)
    vol.tube([(0, .6, 0), (0, -.5, 0), (.05, -1.8, 0), (-.05, -4, .05), (.08, -6.2, 0), (.02, -8.6, 0)], [1.5, .85, .42, .22, .13, .035], k=.3, whole=True)
    for k in range(9):
        a = 2 * np.pi * (k + rng.uniform(-.3, .3)) / 9
        f = rng.uniform(1.2, 2.6)
        vol.tube([polar(f, a, .5), polar(f * .6, a, -.05), polar(.35, a, -.7)], [.3, .28, .3], k=.3)
        if k % 2 == 0:
            l = rng.uniform(1.2, 3.4)
            q = polar(f * .75, a, 0)
            vol.tube([q + (0, .3, 0), q - (0, .4, 0), q - (0, l, 0)], [.22, .09, .025], k=.12, whole=True)
    for k in range(7):
        vol.ball((rng.uniform(-.12, .12), -8.9 - .05 * k, rng.uniform(-.1, .1)), .03, k=.02)
    return [('flesh', *vol.mesh(lambda p, n: np.tile(INK, (len(p), 1)), sleek, dark=.3))]


def scrap(seed):
    """A torn piece of the hive, as the storm carries it."""
    rng = np.random.default_rng(seed)
    vol = Volume((-1.3, -.7, -.9), (1.3, .7, .9), .055)
    bend, tw = rng.uniform(.15, .4), rng.uniform(-.5, .5)

    def f(p):
        y = p[:, 1] - bend * p[:, 0] ** 2 + tw * p[:, 0] * p[:, 2] + .16 * (fbm(p * 1.9 + seed * 5, 2) - .5)
        edge = np.hypot(p[:, 0] / 1.0, p[:, 2] / .55) - .62 - .75 * (fbm(p * (2.4, 0, 2.4) + seed * 9, 3) - .4)
        return np.maximum(np.abs(y) - .07 * (1.2 - np.clip(edge + 1, 0, 1)), edge * .5)
    vol.put(f, (-1.2, -.6, -.8), (1.2, .6, .8), k=.02)
    for k in range(4):                                          # threads that trail from it
        q = np.array((rng.uniform(-.5, .5), 0, rng.uniform(-.3, .3)))
        vol.tube([q, q + rng.normal(0, .3, 3) * (1, .4, .6), q + rng.normal(0, .5, 3) * (1.2, .4, .7)], [.06, .035, .02], k=.06)
    return [('flesh', *vol.mesh(lambda p, n: mix(np.array((.085, .022, .018)), np.array((.20, .085, .062)), vnoise(p * 3.1 + seed)[:, None]), dry, reach=(.08, .2)))]


# ---- Ice -----------------------------------------------------------------------------------------------------

def faceted(tris, colour):
    """Flat faces, each corner a vertex of its own."""
    p = np.concatenate(tris).reshape(-1, 3)
    f = p.reshape(-1, 3, 3)
    n = np.cross(f[:, 1] - f[:, 0], f[:, 2] - f[:, 0])
    n = np.repeat(n / np.maximum(np.linalg.norm(n, axis=1), 1e-9)[:, None], 3, 0)
    return p, n, boxed(p, n), colour(p, n), np.arange(len(p)).reshape(-1, 3)


def boxed(p, n, tile=2.0):
    """Texture coordinates from the side a face looks to."""
    a = np.abs(n)
    ax = np.where(a[:, 1] > np.maximum(a[:, 0], a[:, 2]), 1, np.where(a[:, 0] > a[:, 2], 0, 2))
    uv = np.stack((np.where(ax == 0, p[:, 2], p[:, 0]), np.where(ax == 1, p[:, 2], -p[:, 1])), 1)
    return uv / tile


def spike(a, b, r, sides, rng, blunt=.0):
    """A long crystal from `a` to a point at `b`."""
    a, b = np.array(a, float), np.array(b, float)
    d = b - a
    l = np.linalg.norm(d)
    d /= l
    s = np.cross(d, (.3, .2, .9))
    s /= np.linalg.norm(s)
    w = np.cross(d, s)
    ang = 2 * np.pi * (np.arange(sides) + rng.uniform(-.25, .25, sides)) / sides
    rings = []
    for t, q in blunt or ((0, 1), (.22, .74 + rng.uniform(-.1, .1)), (.48, .46 + rng.uniform(-.08, .08)), (.76, .20), (1, .012)):
        wob = 1 + rng.uniform(-.12, .12, sides)
        rings.append(a + d * l * t + (np.cos(ang) * r * q * wob)[:, None] * s + (np.sin(ang) * r * q * wob)[:, None] * w)
    out = []
    for lo, hi in zip(rings, rings[1:]):
        for i in range(sides):
            j = (i + 1) % sides
            out += [np.stack((lo[i], lo[j], hi[j])), np.stack((lo[i], hi[j], hi[i]))]
    for i in range(1, sides - 1):
        out += [np.stack((rings[-1][0], rings[-1][i], rings[-1][i + 1])), np.stack((rings[0][0], rings[0][i + 1], rings[0][i]))]
    return out


def ice_colour(p, n):
    y = p[:, 1]
    t = (y - y.min()) / max(np.ptp(y), 1e-6)
    return np.stack((.62 + .25 * t, .74 + .18 * t, .84 + .12 * t), 1) * (.72 + .5 * vnoise(p * 2.1))[:, None]


def icicles(seed, wide=2.4, tall=3.6, n=17):
    rng = np.random.default_rng(seed)
    tris = []
    for k in range(n):
        x, z = rng.uniform(-wide, wide), rng.normal(0, .35)
        l = tall * rng.uniform(.16, 1) ** 1.3 * (1 - .5 * abs(x) / wide) + .35
        tris += spike((x, .55, z), (x + rng.uniform(-.06, .06), -l, z + rng.uniform(-.06, .06)), .055 + .068 * l * rng.uniform(.8, 1.2), 7, rng)
    p, n_, uv, c, t = faceted(tris, ice_colour)
    # Rounder than crystal: the normals lean toward the cone's own.
    return [('ice', p, n_, uv, c, t)]


def shards(seed, n=11, tall=2.3):
    rng = np.random.default_rng(seed)
    tris = []
    for k in range(n):
        a, r = rng.uniform(0, 2 * np.pi), rng.uniform(0, .95)
        l = tall * rng.uniform(.3, 1) * (1.15 - .5 * r)
        lean = .25 + .75 * r
        foot = polar(r, a, -.3)
        tip = foot + polar(l * lean * .8, a + rng.uniform(-.4, .4), l)
        tris += spike(foot, tip, .11 + .10 * l, 6, rng, blunt=((0, .8), (.55, 1.0), (.78, .82), (1, .03)))
    for k in range(9):                                          # broken bits round it
        q = polar(rng.uniform(1.1, 2.4), rng.uniform(0, 7), .02)
        d = rng.normal(0, 1, 3) * (1, .35, 1)
        tris += spike(q - d * .12, q + d * rng.uniform(.18, .35), rng.uniform(.09, .2), 5, rng, blunt=((0, .6), (.4, 1.0), (1, .3)))
    return [('ice', *faceted(tris, ice_colour))]


# ---- What is left of the old stone ------------------------------------------------------------------------------

def stone(vol, tint=STONE):
    vol.swell(lambda p: (fbm(p * 2.2, 3) - .5) * .085 + (vnoise(p * 9) - .5) * .02)

    def colour(p, n):
        damp = smooth(2.2, .1, p[:, 1] + 1.4 * (vnoise(p * .8) - .5))
        green = smooth(.45, .75, vnoise(p * .9 + 30))
        c = tint * (.62 + .62 * fbm(p * .9 + 8, 3))[:, None]
        c = mix(c, c * (.72, .78, .45), (green * .7)[:, None])
        return c * 1.25 * (1 - .22 * damp)[:, None]
    p, n, _, c, t = vol.mesh(colour, lambda p, n: np.zeros((len(p), 2)), reach=(.1, .3, .8))
    # A face takes its texture from one side, so a vertex may be needed once for each.
    f = p[t]
    fn = np.cross(f[:, 1] - f[:, 0], f[:, 2] - f[:, 0])
    a = np.abs(fn)
    ax = np.where(a[:, 1] > np.maximum(a[:, 0], a[:, 2]), 1, np.where(a[:, 0] > a[:, 2], 0, 2))
    key, inv = np.unique(np.stack((t.ravel(), np.repeat(ax, 3)), 1), axis=0, return_inverse=True)
    q, side = p[key[:, 0]], np.eye(3)[key[:, 1]]
    return 'limestone', q, n[key[:, 0]], boxed(q, side), c[key[:, 0]], inv.reshape(-1, 3)


def blocks(vol, x0, x1, y0, y1, z, depth, seed, row=.62, long=1.35):
    """Coursed blocks: a wall with its joints open."""
    rng = np.random.default_rng(seed)
    y = y0
    k = 0
    while y < y1 - .1:
        h = min(row * rng.uniform(.9, 1.1), y1 - y)
        x = x0 - (k % 2) * long * .5
        while x < x1:
            l = long * rng.uniform(.75, 1.2)
            a, b = max(x, x0), min(x + l, x1)
            if b - a > .12:
                vol.box(((a + b) / 2, y + h / 2, z + rng.uniform(-.05, .05)), ((b - a) / 2 - .012, h / 2 - .012, depth / 2), k=.015, round_=.05)
            x += l
        y += h
        k += 1


def shrine(seed, steps=8, broken=False):
    """A doorway of the old stone on its landing, with the stair up to it. The hive has it by the sides. z = 0 lies in the wall."""
    rng = np.random.default_rng(seed)
    rise, run, half = .25, .42, 2.0
    top = steps * rise
    vol = Volume((-4.4, -1.2, -1.6), (4.4, top + 8.6, 2.6 + steps * run + 1.0), .09)
    blocks(vol, -3.4, 3.4, top - .1, top + (5.4 if broken else 7.0), 0, 1.2, seed)
    blocks(vol, -3.4, 3.4, -1.0, top - .05, 1.25, 2.5, seed + 1)                       # the landing
    door = lambda x: np.maximum(np.where(x[:, 1] > top + 3.0, np.hypot(x[:, 0], x[:, 1] - top - 3.0), np.abs(x[:, 0])) - 1.35, np.abs(x[:, 2] - .4) - .75)
    vol.put(door, (-1.5, top, -.4), (1.5, top + 4.5, 1.3), k=.03, cut=True)
    for s in (-1, 1):                                                                  # piers and imposts
        vol.box((s * 1.95, top + 1.5, .72), (.36, 1.55, .3), round_=.06)
        vol.box((s * 1.95, top + .18, .78), (.46, .2, .4))
        vol.box((s * 1.95, top + 3.02, .78), (.48, .16, .42))
        vol.box((s * 3.0, top + 2.6, .75), (.40, 2.7, .34), round_=.06)
        vol.box((s * 3.0, top + 5.35 if not broken else top + 4.4, .8), (.52, .2, .46))
    for k in range(11):                                                                # the arch
        a = np.pi * (k + .5) / 11
        if broken and k in (6, 7, 8):
            continue
        vol.put(lambda x, a=a: np.maximum(np.maximum(np.abs(np.hypot(x[:, 0], x[:, 1] - top - 3.0) - 1.72) - .33,
                                                     np.abs(np.arctan2(x[:, 1] - top - 3.0, x[:, 0]) - a) * 1.72 - .235), np.abs(x[:, 2] - .72) - (.36 if k != 5 else .48)),
                (-2.3, top + 3, .1), (2.3, top + 5.3, 1.3), k=.02)
    if not broken:
        vol.box((0, top + 5.9, .72), (3.6, .22, .5))
        vol.box((0, top + 6.5, .6), (3.2, .34, .34))
    for k in range(steps):
        vol.box((rng.uniform(-.03, .03), rise * (steps - k) - rise - .5, 2.5 + run * (k + .5)), (half, rise / 2 + .5, run / 2 + .02), round_=.035)
    for s in (-1, 1):                                                                  # its cheeks, going down
        for k in range(steps):
            if broken and s > 0 and k in (2, 3):
                continue
            vol.box((s * (half + .3), rise * (steps - k) - .45, 2.5 + run * (k + .5)), (.27, .95, run / 2 + .01), round_=.05)
        vol.box((s * (half + .3), .35, 2.5 + run * steps + .3), (.42, .85, .42), round_=.06)
        vol.box((s * (half + .3), top + .45, 2.4), (.42, .85, .42), round_=.06)
    old = stone(vol)
    dark = Volume((-1.7, top - .2, -.75), (1.7, top + 4.8, -.05), .12)
    dark.box((0, top + 2.2, -.4), (1.5, 2.4, .12))
    grown = Volume((-5.4, -1.0, -1.2), (5.4, top + 8.6, 4.2), .11)
    for s in (-1, 1):
        for k in range(7):
            u = rng.uniform(0, 1)
            w = rng.uniform(.12, .3)
            x = s * (3.3 + 1.1 * u)
            grown.tube([(x * .85, top + 8.2, -.6), (x * .92 - s * .5, top + 6.0, .5 + .4 * u), (x - s * .8 * (1 - u), top + 3.2, .75 + .5 * u), (x, top + .6, .9 + u), (x + s * .3, 0, 1.4 + 1.6 * u), (x + s * .5, -.6, 1.8 + 2 * u)],
                       [w * 1.6, w * 1.3, w, w * 1.2, w * 1.5, w], k=.3)
        for k in range(9):
            y = rng.uniform(.5, top + 6)
            grown.tube([(s * 4.4, y, .5), (s * 3.6, y + rng.uniform(-.5, .5), 1.0), (s * rng.uniform(2.6, 3.2), y + rng.uniform(-.9, .9), .95)], [.2, .09, .05], k=.25)
    grown.ball((0, top + 8.0, -.3), (4.2, 1.0, .9), k=.4)
    for k in range(6):
        x = rng.uniform(-3, 3)
        grown.tube([(x, top + 7.6, .5), (x + .1, top + 6.8, .95), (x + .15, top + 6.8 - rng.uniform(.8, 2.4), .95)], [.3, .16, .05], k=.25)
    grown.swell(lambda p: -(folds(p + seed, .55) - .62) * .16)
    return [old, ('flesh', *dark.mesh(lambda p, n: np.full((len(p), 3), .012), sleek)), ('flesh', *grown.mesh(flesh_colour(.55, lambda p: np.full(len(p), .5), seed), lies))]


def ledge(seed):
    """Slabs of an old floor that stick out over the drop (toward +z)."""
    rng = np.random.default_rng(seed)
    vol = Volume((-2.9, -1.7, -3.2), (2.9, .5, 3.9), .075)
    for ix in range(4):
        for iz in range(6):
            if iz == 5 and rng.random() < .5:
                continue
            x, z = -2.1 + 1.4 * ix + rng.uniform(-.04, .04), -2.6 + 1.1 * iz + rng.uniform(-.04, .04)
            vol.box((x, .02 + rng.uniform(-.03, .03), z), (.68, .22, .53), turn=rng.uniform(-.02, .02), round_=.05)
            if iz < 5 - (ix % 2):
                vol.box((x, -.7, z), (.69, .5, .54), round_=.05)
    return [stone(vol)]


def arch(seed):
    """A broken arch that stands free, wound about with flesh."""
    rng = np.random.default_rng(seed)
    vol = Volume((-3.9, -.6, -1.1), (3.9, 7.4, 1.1), .07)
    for s, tall in ((-1, 4.0), (1, 4.4)):
        blocks(vol, s * 2.55 - .72, s * 2.55 + .72, -.5, tall, 0, 1.25, seed + s, row=.55, long=1.0)
        vol.box((s * 2.35, 3.95, 0), (.95, .16, .74))
    for k in range(13):
        a = np.pi * (k + .5) / 13
        if k in (3, 4):
            continue
        vol.put(lambda x, a=a, k=k: np.maximum(np.maximum(np.abs(np.hypot(x[:, 0], x[:, 1] - 4.1) - 2.32) - (.42 if k != 6 else .58),
                                                          np.abs(np.arctan2(x[:, 1] - 4.1, x[:, 0]) - a) * 2.32 - .27), np.abs(x[:, 2]) - (.52 if k != 6 else .62)),
                (-3, 4, -.8), (3, 7.3, .8), k=.02)
    grown = Volume((-5.2, -.5, -2.6), (5.2, 7.6, 2.6), .1)
    for s in (-1, 1):
        for k in range(3):
            a, w = 2.1 * k + seed, rng.uniform(.16, .28)
            path = [(s * 2.55 + np.cos(a - .5) * 2.1, -.3, np.sin(a - .5) * 1.9), (s * 2.55 + np.cos(a - .2) * 1.4, .15, np.sin(a - .2) * 1.2)]
            path += [(s * 2.55 + np.cos(a + 3.6 * t) * .98, .5 + 4.4 * t, np.sin(a + 3.6 * t) * .88) for t in np.linspace(0, 1, 8)]
            if k == 0:
                path += [(s * q[0], q[1], .55 * (-1) ** i) for i, q in enumerate(((2.3, 5.5), (1.7, 6.3), (.9, 6.75)))]
            grown.tube(path, [.08, w, w * 1.3, w, w, w * .8, .08], k=.14)
        for k in range(12):
            a = 2 * np.pi * (k + rng.uniform(-.3, .3)) / 12
            c = np.array((s * 2.55, 0, 0))
            grown.tube([c + polar(.95, a, rng.uniform(.9, 2.8)), c + polar(1.08, a, .6), c + polar(1.5, a + .1, .08), c + polar(rng.uniform(1.8, 2.4), a + .15, -.25)], [.05, .10, .10, .05], k=.17)
    grown.swell(lambda p: -(folds(p + seed, .36) - .6) * .08)
    wet = Volume((-3, 2.4, -1), (3, 6.4, 1), .05)
    drips(wet, [np.array((x, 4.2 + np.sqrt(max(0, 3.6 - x * x)), rng.uniform(-.4, .4))) for x in rng.uniform(-1.6, 1.6, 7)], rng, .4, 1.4, r=.045)
    return [stone(vol), ('flesh', *grown.mesh(flesh_colour(.36, lambda p: smooth(1.0, .3, p[:, 1]) * .8, seed), lies, reach=(.1, .25, .5))), ('flesh', *wet.mesh(plain(SLIME), sleek))]


PIECES = dict(pillar_a=(pillar, 1), pillar_b=(pillar, 2, 14.0, .8), pillar_c=(pillar, 5, 14.0, -.45), lump_a=(lump, 1), lump_b=(lump, 2, 3.6, 2.4, 14), lump_c=(lump, 3, 7.0, 1.9, 21),
              brain_a=(brain, 1), brain_b=(brain, 2, (2.6, 1.3, 1.5)), brain_c=(brain, 3, (1.6, 1.7, 1.6)), sacs_a=(sacs, 1), sacs_b=(sacs, 2, 1.3, 7), sacs_c=(sacs, 3, 2.1, 12),
              fan_a=(fan, 1), fan_b=(fan, 2, 8.0, 6.0, 3.6), fan_c=(fan, 3, 12.0, 6.0, 2.6), coil_a=(coil, 1), roots_a=(roots, 1), roots_b=(roots, 2), rib_a=(rib, 1), rib_b=(rib, 2, 4.4), rib_c=(rib, 3, 2.3),
              vent_a=(vent, 1), vent_b=(vent, 2, .95), spout=(spout,), icicles_a=(icicles, 1), icicles_b=(icicles, 2, 1.6, 5.4, 12), icicles_c=(icicles, 3, 3.4, 2.6, 24),
              shards_a=(shards, 1), shards_b=(shards, 2, 8, 3.4), scrap_a=(scrap, 1), scrap_b=(scrap, 2), scrap_c=(scrap, 3), shrine_a=(shrine, 1), shrine_b=(shrine, 2, 6, True), ledge_a=(ledge, 1), ledge_b=(ledge, 2), warch_a=(arch, 1), warch_b=(arch, 2))


def build(job):
    name, far = job
    f, *args = PIECES[name]
    Volume.coarse = 2.1 if far else 1.0
    out = {}
    for mat, p, n, uv, c, t in f(*args):
        o = out.setdefault(mat, [[], [], [], [], [], 0])
        c = np.round(np.clip(np.concatenate((c, np.ones((len(p), 1))), 1), 0, 1) * 255).astype('u1')
        for l, a in zip(o, (p.astype('f4'), n.astype('f4'), uv.astype('f4'), c, (t + o[5]).astype('u4'))):
            l.append(a)
        o[5] += len(p)
    return [(f'comb_{name}{"_far" if far else ""}:{mat}', *(np.concatenate(a) for a in o[:5])) for mat, o in out.items()]


if __name__ == '__main__':
    began = time.time()
    wanted = [n for n in PIECES if len(sys.argv) < 2 or any(n.startswith(a) for a in sys.argv[1:])]
    with ProcessPoolExecutor(12) as pool:
        meshes = [m for ms in pool.map(build, [(n, far) for n in wanted for far in (False, True) if not (far and n.startswith(('icicles', 'shards', 'scrap')))]) for m in ms]
    path = ROOT / ('assets/models/env/arena_comb.glb' if len(sys.argv) < 2 else 'build/comb/kit_part.glb')
    write_glb(path, meshes)
    for m in meshes:
        print(f'  {m[0]:24} {len(m[5]) / 1e3:6.1f}k tris')
    print(f'{path.name}: {sum(len(m[5]) for m in meshes) / 1e3:.0f}k tris, {path.stat().st_size / 1e6:.1f} MB, {time.time() - began:.0f} s')
