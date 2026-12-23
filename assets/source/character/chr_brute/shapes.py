"""Small hard things: planks, straps, ropes, bones, spikes, hooks, links. Each returns (vertices, triangles, along):
`along` runs down the length of the thing in metres (its grain, its strands). Metres, closed, facing outward."""
import numpy as np


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-12)


def outward(V, F):
    g = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]])
    return F if np.einsum("ij,ij->", g, V[F].mean(1) - V.mean(0)) > 0 else F[:, ::-1]


def join(parts):
    V, F, A, n = [], [], [], 0
    for v, f, a in parts:
        V.append(v)
        F.append(f + n)
        A.append(np.broadcast_to(a, len(v)))
        n += len(v)
    return np.concatenate(V), np.concatenate(F), np.concatenate(A)


def frame(d, up=(0, 1, 0)):
    """Rows: side, up, d."""
    d = unit(np.asarray(d, float))
    up = np.asarray(up, float)
    if abs(d @ unit(up)) > .97:
        up = np.array([1.0, 0, 0]) if abs(d[0]) < .9 else np.array([0, 0, 1.0])
    s = unit(np.cross(up, d))
    return np.stack([s, np.cross(d, s), d])


def tube(path, radii, sides=8, flat=1.0, up=(0, 1, 0), ring=False):
    """A tube along a path; flat < 1 squeezes it across `up`. ring: its end is its start."""
    path = np.asarray(path, float)
    n = len(path)
    radii = np.broadcast_to(np.asarray(radii, float), n)
    t = unit((np.roll(path, -1, 0) - np.roll(path, 1, 0)) if ring else np.gradient(path, axis=0))
    u = np.zeros((n, 3))
    last = frame(t[0], up)[1]
    for i in range(n):                                       # carried along, so that it never twists
        last = unit(last - t[i] * (last @ t[i]))
        u[i] = last
    v = np.cross(t, u)
    if ring:                                                 # what it has turned by the time it is round is spread out
        a = np.arctan2(u[0] @ v[-1], u[0] @ u[-1]) * np.arange(n) / n
        u, v = u * np.cos(a)[:, None] + v * np.sin(a)[:, None], v * np.cos(a)[:, None] - u * np.sin(a)[:, None]
    a = np.arange(sides) / sides * 2 * np.pi
    V = (path[:, None] + radii[:, None, None] * (np.cos(a)[None, :, None] * u[:, None] + flat * np.sin(a)[None, :, None] * v[:, None])).reshape(-1, 3)
    s = np.repeat(np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(path, axis=0), axis=1))]), sides)
    F = []
    for i in range(n if ring else n - 1):
        for k in range(sides):
            p, q, r = i * sides + k, i * sides + (k + 1) % sides, (i + 1) % n * sides
            F += [[p, q, r + (k + 1) % sides], [p, r + (k + 1) % sides, r + k]]
    if not ring:
        for i, turn in ((0, -1), (n - 1, 1)):
            c = len(V)
            V, s = np.vstack([V, path[i]]), np.append(s, s[i * sides])
            F += [[c, i * sides + (k if turn > 0 else (k + 1) % sides), i * sides + ((k + 1) % sides if turn > 0 else k)] for k in range(sides)]
    F = np.array(F)
    g = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]])
    mid = np.concatenate([np.repeat(np.arange(n if ring else n - 1), sides * 2), [] if ring else np.repeat([0, n - 1], sides)]).astype(int)
    if ((V[F].mean(1) - path[mid]) * g).sum() < 0:
        F = F[:, ::-1]
    return V, F, s


def slab(poly, low, high, bevel=.004, M=np.eye(3), at=(0, 0, 0)):
    """A flat convex piece: outline (x, y) between two depths, with worn edges. Rows of M: where x, y, depth go."""
    p = np.asarray(poly, float)
    q = np.roll(p, -1, 0)
    if (p[:, 0] * q[:, 1] - p[:, 1] * q[:, 0]).sum() < 0:
        p = p[::-1]
    c, n = p.mean(0), len(p)
    d = unit(np.roll(p, -1, 0) - p)
    out = unit(np.stack([d[:, 1], -d[:, 0]], 1) + np.stack([np.roll(d, 1, 0)[:, 1], -np.roll(d, 1, 0)[:, 0]], 1))
    small = p - out * bevel * 1.2
    small = np.where(((p - c) * (small - c)).sum(1, keepdims=True) > 0, small, c + (p - c) * .3)
    rings = [(small, low), (p, low + bevel), (p, high - bevel), (small, high)]
    V = np.concatenate([np.c_[q, np.full(n, z)] for q, z in rings])
    F = []
    for r in range(3):
        for k in range(n):
            a, b = r * n + k, r * n + (k + 1) % n
            F += [[a, b, b + n], [a, b + n, a + n]]
    F += [[0, k + 1, k] for k in range(1, n - 1)] + [[3 * n, 3 * n + k, 3 * n + k + 1] for k in range(1, n - 1)]
    A = V[:, 1].copy()
    V, F = V @ np.asarray(M, float) + np.asarray(at, float), np.array(F)
    return V, outward(V, F), A


def clip(poly, a, b, c):
    """The part of a convex outline where a x + b y <= c."""
    out = []
    for p, q in zip(poly, np.roll(poly, -1, 0)):
        u, v = a * p[0] + b * p[1] - c, a * q[0] + b * q[1] - c
        if u <= 0:
            out.append(p)
        if u * v < 0:
            out.append(p + (q - p) * u / (u - v))
    return np.array(out)


def dome(at, n, r, tall=.6, sides=8):
    """A rivet's head."""
    s, u, d = frame(n)
    a = np.arange(sides) / sides * 2 * np.pi
    ring = lambda k, h: at + d * h + r * k * (np.cos(a)[:, None] * s + np.sin(a)[:, None] * u)  # noqa: E731
    V = np.concatenate([ring(1.0, -r * .3), ring(1.0, r * tall * .35), ring(.62, r * tall * .85), [at + d * r * tall]])
    F = [[r_ * sides + k, r_ * sides + (k + 1) % sides, (r_ + 1) * sides + (k + 1) % sides] for r_ in range(2) for k in range(sides)]
    F += [[r_ * sides + k, (r_ + 1) * sides + (k + 1) % sides, (r_ + 1) * sides + k] for r_ in range(2) for k in range(sides)]
    F += [[2 * sides + k, 2 * sides + (k + 1) % sides, 3 * sides] for k in range(sides)]
    F = np.array(F)
    return V, outward(V, F), 0.0


def bone(p, q, r, sides=8, bend=(0, 0, 0)):
    """A long bone: a waisted shaft and two knuckles at either end."""
    p, q = np.asarray(p, float), np.asarray(q, float)
    s, u, d = frame(q - p)
    L = np.linalg.norm(q - p)
    t = np.array([0, .05, .12, .22, .36, .5, .64, .78, .88, .95, 1])
    w = np.array([.55, 1.15, 1.12, .78, .62, .58, .62, .78, 1.12, 1.15, .55])
    mid = p + d * (t * L)[:, None] + np.asarray(bend, float) * (4 * t * (1 - t))[:, None]
    out = [tube(mid, r * w, sides, .85, s)]
    for end, way in ((p, -1), (q, 1)):
        for k in (-1, 1):
            c = end + s * r * .78 * k + d * way * r * .25
            h = np.linspace(-1, 1, 5)
            out.append(tube(c + d * (h * r * 1.05)[:, None], r * 1.0 * np.sqrt(np.maximum(1 - h * h, .08)), 7, 1, u))
    return join(out)


def spike(base, tip, r, bend=(0, 0, 0), sides=7, n=7):
    t = np.linspace(0, 1, n)
    p = np.asarray(base, float) * (1 - t)[:, None] + np.asarray(tip, float) * t[:, None] + np.asarray(bend, float) * (4 * t * (1 - t))[:, None]
    return tube(p, r * (1 - t ** 1.2 * .95) * (1 + .22 * np.exp(-((t - .12) / .09) ** 2)), sides, .9)


def link(c, along, side, L, r):
    """One link of a chain."""
    along, side = unit(np.asarray(along, float)), np.asarray(side, float)
    side = unit(side - along * (side @ along))
    a = np.arange(12) / 12 * 2 * np.pi
    w = L * .32
    x, y = np.cos(a) * w, np.sin(a) * w + np.sign(np.sin(a)) * (L * .5 - w) * (np.abs(np.sin(a)) > .1)
    return tube(np.asarray(c) + side * x[:, None] + along * y[:, None], r, 5, 1, np.cross(along, side), ring=True)


def chain(path, L, r):
    """Links along a path, each turned a quarter on from the last."""
    path = np.asarray(path, float)
    s = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(path, axis=0), axis=1))])
    n = max(2, int(s[-1] / (L * .74)))
    out = []
    for i in range(n):
        at = np.array([np.interp((i + .5) / n * s[-1], s, path[:, k]) for k in range(3)])
        on = np.array([np.interp(min((i + .8) / n * s[-1], s[-1]), s, path[:, k]) for k in range(3)])
        f = frame(on - at, (.2, .3, 1))
        out.append(link(at, f[2], f[0] if i % 2 else f[1], L, r))
    return join(out)


def hook(top, size, r, face, barbed=True):
    """A butcher's hook hanging from `top`; `face`: the way it opens."""
    face = unit(np.asarray(face, float))
    a = np.radians(np.linspace(0, 235, 15))
    c = size * .30
    line = [(0, 0), (0, -size * .25), (0, -size * .5)] + [(c - c * np.cos(t), -size * .62 - c * np.sin(t)) for t in a]
    p = np.array([np.asarray(top) + face * x + np.array([0, y, 0]) for x, y in line])
    w = np.r_[np.full(len(p) - 4, 1.0), .85, .62, .36, .06] * r
    out = [tube(p, w, 7), tube(np.asarray(top) + np.stack([np.outer(np.cos(t), face) + np.outer(np.sin(t), [0, 1, 0]) for t in [np.arange(10) / 10 * 2 * np.pi]])[0] * r * 2.6
                               + np.array([0, r * 2.4, 0]), r * .8, 6, ring=True)]
    if barbed:
        out.append(spike(p[-4], p[-4] - face * c * .8 - np.array([0, c * .35, 0]), r * .7, n=4, sides=5))
    return join(out)
