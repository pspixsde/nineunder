"""Armour plate: a piece of a smooth surface cut to an outline, given thickness, a rolled rim, nicks and rivets.

A surface is a function (N,2) -> (N,3) whose two inputs run in metres, or nearly. An outline is a polygon there.
"""
import numpy as np
from scipy.spatial import Delaunay

import mesh as m

_K = np.random.default_rng(11)
_DIR = m.unit(_K.normal(size=(14, 3))) * _K.uniform(9, 34, (14, 1))
_PH = _K.uniform(0, 6.28, 14)


def beaten(P):
    """The unevenness of hand-hammered steel, about -1..1."""
    return np.sin(P @ _DIR.T + _PH).sum(1) / 5


def resample(poly, step):
    poly = np.asarray(poly, float)
    out = []
    for a, b in zip(poly, np.roll(poly, -1, 0)):
        n = max(int(np.ceil(np.linalg.norm(b - a) / step)), 1)
        out.append(a + (b - a) * (np.arange(n) / n)[:, None])
    p = np.concatenate(out)
    keep = np.linalg.norm(p - np.roll(p, 1, 0), axis=1) > step * .12
    return p[keep]


def _inward(p):
    t = m.unit(np.roll(p, -1, 0) - np.roll(p, 1, 0))
    area = (p[:, 0] * np.roll(p[:, 1], -1) - p[:, 1] * np.roll(p[:, 0], -1)).sum()
    n = np.stack([-t[:, 1], t[:, 0]], 1)
    return n if area > 0 else -n


def nicked(p, count, rng, size=(.005, .013)):
    """Small notches knocked into an outline."""
    if not count:
        return p
    n = _inward(p)
    pick = set(rng.choice(len(p), min(count, len(p) // 3), replace=False).tolist())
    out = []
    for k in range(len(p)):
        if k in pick:
            t = np.array([n[k][1], -n[k][0]])
            area_t = m.unit(p[(k + 1) % len(p)] - p[k - 1])
            t = area_t if t @ area_t < 0 else t
            w, d = rng.uniform(.003, .007), rng.uniform(*size)
            out += [p[k] - t * w, p[k] + n[k] * d + t * rng.uniform(-.6, .6) * w, p[k] + t * w]
        else:
            out.append(p[k])
    return np.array(out)


class Plate:
    """What plate() needs to know about a surface, and where its rivets go."""

    def __init__(self, surf, centre):
        self.surf, self.centre, self.sign = surf, np.asarray(centre, float), 0

    def at(self, uv):
        uv = np.asarray(uv, float).reshape(-1, 2)
        e = 2e-4
        S = self.surf(uv)
        n = np.cross(self.surf(uv + [e, 0]) - self.surf(uv - [e, 0]), self.surf(uv + [0, e]) - self.surf(uv - [0, e]))
        n = m.unit(n)
        if not self.sign:
            self.sign = 1 if np.sign(((S - self.centre) * n).sum(1)).sum() >= 0 else -1
        return S, n * self.sign

    def cut(self, outline, holes=(), t=.007, h=.026, lip=(.012, .0035), nicks=0, seed=0, rim=.05, dent=.0016, flare=None, lines=()):
        rng = np.random.default_rng(seed)
        rings = [nicked(resample(outline, h * .6), nicks, rng)] + [resample(q, h * .4) for q in holes]
        pts = list(rings)

        def depth(q):
            d = m.poly_sdf(q, rings[0])
            for r in rings[1:]:
                d = np.minimum(d, -m.poly_sdf(q, r))
            return d
        w, up = lip
        for k, r in enumerate(rings):
            n = _inward(r) * (1 if k == 0 else -1)
            for f in ((.45, 1.0) if k == 0 else (.6,)):
                q = r + n * w * f
                pts.append(q[depth(q) > w * f * .8])
        lo, hi = rings[0].min(0), rings[0].max(0)
        gx, gy = np.meshgrid(np.arange(lo[0], hi[0], h), np.arange(lo[1], hi[1], h * .866))
        gx = gx + (np.arange(len(gx)) % 2 * h / 2)[:, None]
        g = np.stack([gx.ravel(), gy.ravel()], 1)
        g = g[depth(g) > w + h * .45]
        for line in lines:                                              # creases get points of their own
            q = resample(np.concatenate([line, line[::-1]]), h * .7)[:, :2]
            q = q[:len(q) // 2 + 1]
            q = q[depth(q) > w * 1.3]
            if len(q):
                g = g[np.min(np.linalg.norm(g[:, None] - q[None], axis=2), 1) > h * .5]
                pts.insert(0, q)
        pts.append(g)
        uv = np.concatenate(pts)
        _, first = np.unique(np.round(uv / 5e-4), axis=0, return_index=True)
        uv = uv[np.sort(first)]
        I = Delaunay(uv).simplices
        I = I[depth(uv[I].mean(1)) > 1e-6]
        e1, e2 = uv[I[:, 1]] - uv[I[:, 0]], uv[I[:, 2]] - uv[I[:, 0]]
        ar = e1[:, 0] * e2[:, 1] - e1[:, 1] * e2[:, 0]
        I = I[np.abs(ar) > 1e-9]
        ar = ar[np.abs(ar) > 1e-9]
        S, n = self.at(uv)
        I = np.where((ar * self.sign < 0)[:, None], I[:, ::-1], I)
        d = np.maximum(depth(uv), 0)
        S = S + n * (dent * beaten(S))[:, None]
        if flare is not None:
            S = S + n * flare(uv, d)[:, None]
        roll = np.interp(d, [0, w * .45, w], [.55, 1.0, 0]) * up
        P, Q = S + n * roll[:, None], S - n * t
        N = len(P)
        e = np.concatenate([I[:, [0, 1]], I[:, [1, 2]], I[:, [2, 0]]])
        code = e[:, 0] * N + e[:, 1]
        r = e[~np.isin(code, e[:, 1] * N + e[:, 0])]
        a, b = r[:, 0], r[:, 1]
        back = I[d[I].min(1) < rim][:, ::-1] + N
        return m.tidy(np.concatenate([P, Q]), np.concatenate([I, back, np.stack([b, a, a + N], 1), np.stack([b, a + N, b + N], 1)]))

    def rivets(self, uv, radius=.0125, lift=.001, n=8):
        S, N = self.at(uv)
        return m.join([m.place(m.rivet(radius, n), m.basis(k), s + k * lift) for s, k in zip(S, N)])

    def spike(self, uv, length, radius, lean=(0, 0, 0), n=10):
        """A cone on a collar, standing on the plate."""
        S, N = self.at([uv])
        y = m.unit(N[0] + np.asarray(lean, float))
        pr = [(radius * 1.30, -.02), (radius * 1.30, .006), (radius * 1.18, .013), (radius * .98, .015), (radius * .93, .022), (radius * .55, length * .5), (radius * .16, length * .93), (0, length)]
        return m.place(m.outward(*m.lathe(pr, n)), m.basis(y), S[0])


def band(ring, lo, hi, thick, n=40, crown=.0):
    """A closed strap. ring(a, v) -> points, a 0..2 pi round the limb, v along it; and its outward direction."""
    a = np.arange(n) / n * 2 * np.pi
    rows = []
    for v, k in ((lo, 0), (lo, .8), (lo + (hi - lo) * .12, 1), ((lo + hi) / 2, 1 + crown), (hi - (hi - lo) * .12, 1), (hi, .8), (hi, 0)):
        p, o = ring(a, np.full(n, v))
        rows.append(p + o * thick * k)
    P, I = np.concatenate(rows), m.grid(n, len(rows))
    c = P.reshape(-1, n, 3)[3]
    f = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]])
    good = (f * (P[I].mean(1) - c.mean(0))).sum(1).sum() > 0
    return P, (I if good else I[:, ::-1])


def buckle(S, n, along, w=.034, h=.046, wire=.0042):
    """A square iron buckle with its tongue, lying on a strap that runs `along`."""
    x = m.unit(along - (along @ n) * n)
    y = np.cross(n, x)
    c = S + n * wire * .8
    q = [c + x * sx * w / 2 + y * sy * h / 2 for sx, sy in ((-1, -1), (-1, -.92), (-1, .92), (-1, 1), (-.9, 1), (.9, 1), (1, 1), (1, .92), (1, -.92), (1, -1), (.9, -1), (-.9, -1))]
    return m.join([m.tube(q, wire, 6, closed=True, up=n), m.tube([c - x * w / 2, c + n * wire * .9, c + x * w * .55], wire * .7, 5)])
