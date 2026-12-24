"""His head: a sack pulled down over a skull too big for it and tied off at the neck, its skirts on his shoulders. It was
never cut for a mouth. He tore it open there, and somebody with no skill and bad thread pulled it shut again. What is
under it is seen only through the holes. Sculpt units.

  form(q)   the head under the sack, < 0 inside;   sack(q, bust)  the sack before it falls (cloth.py)
  wear(own) what build_body.py puts on him"""
import numpy as np

import rig
import shapes as S
from hands import blend, cone, pad, step

EYES = np.array([(.0285, .3850, .0875), (-.0300, .3815, .0870)])
EYE_R = .0068
MOUTH = np.array([.001, .3170, .118])
CORNER = .047                                # half as long as the rip
I3 = np.eye(3)

# the stitches over the rip: x above and below it, how far from the edge they bite, how much slack was left in the thread
STITCHES = [(-.0420, -.0375, .0050, .0060, .0), (-.0325, -.0350, .0085, .0045, .001), (-.0265, -.0195, .0045, .0095, .0), (-.0120, -.0165, .0090, .0050, .002),
            (-.0045, .0030, .0050, .0080, .0), (.0135, .0085, .0100, .0060, .001), (.0290, .0335, .0060, .0090, .0), (.0405, .0370, .0060, .0055, .002)]
LOST = (.0215, .0200)                        # and one that tore out
# the tear that runs up his cheek, from the rip: points (x, y), and where it was caught together: how far up, half as wide as that
UP = np.array([(.0180, .3200), (.0225, .3290), (.0215, .3370), (.0290, .3460), (.0300, .3530)])
CAUGHT = [(.34, .0055), (.62, .0070), (.88, .0050)]


def noise1(x, seed):
    q = np.asarray(x, float) + seed * 13.7
    c = np.floor(q)
    h = lambda c: np.abs(np.sin(c * 127.1 + seed * 31.7) * 43758.5453) % 1 * 2 - 1  # noqa: E731
    return h(c) * (1 - (q - c)) + h(c + 1) * (q - c)


def rip(x):
    """Height of the rip, and half as wide as it gapes: it wanders, and it is not where a mouth would be drawn."""
    x = np.asarray(x, float)
    mid = MOUTH[1] + .085 * x + .0030 * noise1(x * 95, 1) + .0014 * noise1(x * 260, 2)
    return mid, .0066 * np.sqrt(np.clip(1 - (x / CORNER) ** 2, 0, 1)) * (.85 + .45 * noise1(x * 120, 3))


def form(q, holes=True):
    x, y, z = q.T
    f = pad(q, (0, .402, .036), I3, (.0690, .0750, .0820))                                       # skull
    f = blend(f, pad(q, (0, .332, .056), I3, (.0560, .0530, .0660)), .030)                       # jaw
    f = blend(f, pad(q, (0, .325, .010), I3, (.0640, .0640, .0600)), .030)                       # neck
    for sx in (-1, 1):                                                                           # brow
        f = blend(f, cone(q, np.array([sx * .004, .4025, .1040]), np.array([sx * .0370, .4090 + .0015 * sx, .0890]), .0148, .0118), .015)
    for sx in (-1, 1):
        f = blend(f, pad(q, (sx * .0415, .3560, .0880), I3, (.0165, .0110, .0180)), .014)        # cheekbones
    f = blend(f, pad(q, (.001, .3640, .1190), I3, (.0088, .0150, .0125)), .012)                  # a nose, broken flat
    f = blend(f, pad(q, (0, .2915, .0960), I3, (.0230, .0130, .0190)), .018)                     # chin
    if holes:
        for e in EYES:
            f = -blend(-f, pad(q, e + [0, -.0010, .0150], I3, (.0180, .0145, .0235)), .008)
        f = -blend(-f, pad(q, MOUTH + [0, -.001, .012], I3, (.0400, .0110, .0290)), .006)
        up = np.minimum(np.linalg.norm(q - EYES[0], axis=1), np.linalg.norm(q - EYES[1], axis=1))
        f = np.maximum(f, EYE_R * 1.10 - up)
    return f


def sack(q, bust):
    """bust: distance to his shoulders at q. Cut too wide for him, gathered where the rope goes round, falling in folds from it."""
    t = tie(q)
    a = np.arctan2(q[:, 0], q[:, 2] - .015)
    pleat = np.sin(17 * a + 1.7 * np.sin(3 * a + 1) + .9 * np.sin(5 * a)) * (1 + .4 * np.sin(4 * a + 2))
    fold = np.sin(8 * a + 1.3 * np.sin(2 * a) + 14 * t) + .5 * np.sin(13 * a + 2 - 20 * t)
    wide = .0050 + .0100 * step(.004, .040, t) * step(.130, .060, t) + .0040 * step(-.01, .05, q[:, 2]) * step(.01, .04, t)
    f = form(q, False) - wide - .0042 * pleat * np.exp(-(np.maximum(t, 0) / .030) ** 2)
    up = q[:, 1] - .40                                      # creases where it is too big for his skull
    line = np.abs(np.sin(3.5 * a + 26 * up + 1.3 * np.sin(2 * a + 1) + .6 * np.sin(5 * a)))
    f = f + .0052 * (1 - step(.0, .34, line)) * step(.045, .075, t) * step(.082, .060, up) * step(-.55, .3, np.sin(2 * a + 30 * up + 2)) * step(.030, .055, np.hypot(q[:, 0], q[:, 2] - .03))
    b = bust - .0060 - .0062 * (.6 + fold) * step(.004, -.040, t) - .0025 * pleat * np.exp(-(np.minimum(t, 0) / .022) ** 2)
    return blend(f, b, .014)


def tie(q):
    """How far a point is above the rope round his neck; his shoulders rise beside it."""
    return q[:, 1] - (.3190 - .49 * q[:, 2]) - 1.8 * np.maximum(np.hypot(q[:, 0], .8 * (q[:, 2] - .015)) - .076, 0)


def eyeholes(q):
    """> 0 in the holes he looks through: torn, not cut."""
    out = np.full(len(q), -1.0)
    for k, e in enumerate(EYES):
        d = q[:, :2] - e[:2] - [.0006, .0014]
        a = np.arctan2(d[:, 1], d[:, 0])
        r = (.0130 if k else .0118) * (1 + .20 * noise1(a * 2.2, 5 + k) + .10 * noise1(a * 5, 7 + k)) * np.where(d[:, 1] > 0, .80, 1.0)
        slit = .010 * np.exp(-((a - (-2.3 if k else -.5)) / .16) ** 2)                            # each has torn further on one side
        out = np.maximum(out, np.where(q[:, 2] > .05, r + slit - np.hypot(d[:, 0], d[:, 1]), -1))
    return out


def tear(q):
    """> 0 in the rip and in the tear up his cheek."""
    x, y, z = q.T
    mid, wide = rip(x)
    out = np.where(np.abs(x) < CORNER, wide - np.abs(y - mid), -1)
    t = np.clip((y - UP[0, 1]) / (UP[-1, 1] - UP[0, 1]), 0, 1)
    side = np.interp(y, UP[:, 1], UP[:, 0]) + .0012 * noise1(y * 300, 9)
    out = np.maximum(out, np.where((y > UP[0, 1] - .002) & (y < UP[-1, 1]), .0034 * (1 - t) ** .7 + .0008 - np.abs(x - side), -1))
    return np.where(z > .06, out, -1)


# seams of the sack: which way the points are pushed on to it, points
SEAM_PATHS = [
    ((-.1, .45, 1), [(-.031, .478, .1), (-.026, .455, .1), (-.0315, .430, .1), (-.0400, .4060, .1)]),                        # a cut through his right brow
    ((.05, .7, 1), [(-.032, .455, .09), (.0, .4495, .09), (.028, .4540, .09), (.054, .443, .08)]),
    ((1, .1, .25), [(.09, .458, .052), (.09, .430, .046), (.09, .400, .047), (.09, .370, .038), (.09, .340, .032)]),         # his left temple, down to the jaw
    ((0, 1, -.2), [(.0, .45, .055), (.003, .45, .030), (0, .45, .0), (0, .45, -.030)]),                                      # over the crown
    ((0, .1, -1), [(0, .458, 0), (.002, .430, 0), (-.002, .400, 0), (.001, .375, 0), (.002, .352, 0)]),                      # and down the back
]


def hem(q):
    """> 0 above the torn lower edge of the sack, on his shoulders."""
    from gear import wave
    x, y, z = q.T
    a = np.arctan2(x, z + .02)
    low = np.where(z > .02, .248, .254) + .012 * np.cos(2 * a)
    e = 1 - (x / .172) ** 2 - (np.maximum(.350 - y, 0) / (.350 - low)) ** 2
    return e * .06 + .013 * wave(a * 4.2, 3) + .004 * wave(a * 11, 6)


PATCH = np.array([(-.0660, .3300), (-.0460, .3220), (-.0415, .3420), (-.0490, .3530), (-.0680, .3500)])                         # other cloth over a hole in his right cheek


def ball(c, r, n=16, m=11):
    t, a = np.meshgrid(np.linspace(0, np.pi, m), np.arange(n) / n * 2 * np.pi, indexing="ij")
    V = c + r * np.stack([np.sin(t) * np.cos(a), np.sin(t) * np.sin(a), np.cos(t)], -1).reshape(-1, 3)
    F = []
    for i in range(m - 1):
        for j in range(n):
            p, q = i * n + j, i * n + (j + 1) % n
            F += [[p, p + n, q + n]] * (i < m - 2) + [[p, q + n, q]] * (i > 0)
    return V, S.outward(V, np.array(F))


def jaw(q):
    """0..1: how far the cloth goes with his jaw. It is sewn to the rest of him, so not very."""
    x, y, z = q.T
    return .16 * step(.3260, .3060, y) * step(.015, .070, z) * step(.262, .285, y)


def hold(q):
    """Skin weights of the head's cloth above the rope."""
    one = np.eye(len(rig.NAMES))
    j, nape = jaw(q)[:, None], (step(.034, .0, tie(q)) * .75)[:, None]
    return (one[rig.INDEX["Head"]] * (1 - nape) + one[rig.INDEX["neck_01"]] * nape) * (1 - j) + one[rig.INDEX["jaw"]] * j


def face(sack):
    """What is seen through the holes: raw, dark, and out of the light. A piece of the head itself."""
    import fast_simplification
    from skimage import measure
    cell = .0018
    lo, hi = np.array([-.076, .270, .005]), np.array([.076, .412, .135])
    n = np.ceil((hi - lo) / cell).astype(int)
    q = np.stack(np.meshgrid(*[np.arange(k) for k in n], indexing="ij"), -1).reshape(-1, 3) * cell + lo
    f = form(q)
    for at, r in (((-.045, .3175, .0900), (.0175, .0180, .0300)), ((.045, .3190, .0900), (.0175, .0180, .0300)), ((0, .3620, .1120), (.0150, .0260, .0330))):
        f = blend(f, pad(q, at, I3, r), .008)                    # up against the cloth beside the rip and between the eyes, or one looks in and out again
    d, i = sack.tree.query(q)
    f = np.maximum(f, ((q - sack.P[i]) * sack.N[i]).sum(1) + .0060)     # but never through it
    f = f.reshape(n)
    V, F, _, _ = measure.marching_cubes(f, 0.0)
    V = V * cell + lo
    g = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]])
    if np.einsum("ij,ij->", g, V[F].mean(1) - [0, .35, .03]) < 0:
        F = F[:, ::-1]
    p, F = fast_simplification.simplify(V.astype("f4"), F.astype("i4"), target_count=2800, agg=2)
    return p.astype(float) - [0, 0, .0012], F.astype(int)


class Sack:
    """The cloth as it fell (cloth.py), and how it moves: his head's above the rope, his shoulders' below it."""

    def __init__(self, own):
        import cloth
        from gear import normals
        from scipy.spatial import cKDTree
        g = cloth.load("sack")
        self.P, self.F, self.sew = g["P"], cloth.halves(g["F"]), g["sew"]
        self.N, self.tree, self.t = normals(self.P, self.F), cKDTree(self.P), tie(g["rest"])
        low = own.weigh(self.P, own.arm < .75, 12)
        up = step(-.016, .006, self.t)[:, None]
        W = hold(self.P) * up + low * (1 - up)
        self.tied = W[np.abs(self.t) < .004].mean(0)             # the rope is one thing: it swings with him, it does not stretch
        W[np.abs(self.t) < .004] = self.tied
        free = np.flatnonzero((np.abs(self.t) >= .004) & (self.t < .020) & (self.t > -.060))      # and the cloth shares the bend out
        near = cloth.neighbours(self.F, len(self.P))[free]
        for _ in range(400):
            W[free] = near @ W
        self.W = W

    def on(self, q, way=None, off=0.0):
        """Points moved on to the cloth, from the side `way` points to: (points, normals)."""
        q = np.asarray(q, float)
        tree, P, N = self.tree, self.P, self.N
        if way is not None:
            from scipy.spatial import cKDTree
            k = N @ S.unit(np.asarray(way, float)) > .1
            P, N = P[k], N[k]
            tree = cKDTree(P)
        d, i = tree.query(q, k=4)
        w = 1 / (d + 1e-4) ** 2
        w = (w / w.sum(1, keepdims=True))[..., None]
        n = S.unit((N[i] * w).sum(1))
        return (P[i] * w).sum(1) + n * off, n

    def weigh(self, q):
        d, i = self.tree.query(q, k=4)
        w = 1 / (d + 1e-3) ** 2
        return (self.W[i] * w[..., None]).sum(1) / w.sum(1, keepdims=True)

    def rope(self, at, n=44):
        """A ring of points where it is tied, `at` above the rope."""
        k = np.flatnonzero(np.abs(self.t - at) < .006)
        a = np.arctan2(self.P[k, 0], self.P[k, 2] - .015)
        r = np.hypot(self.P[k, 0], self.P[k, 2] - .015)
        near = np.exp(-(np.maximum(r - .085, 0) / .015) ** 2) + 1e-6
        out = []
        for b in np.linspace(-np.pi, np.pi, n, endpoint=False):
            w = np.exp(-(((a - b + np.pi) % (2 * np.pi) - np.pi) / .11) ** 2) * near
            out.append((self.P[k] * w[:, None]).sum(0) / w.sum())
        from scipy import ndimage
        out = ndimage.gaussian_filter1d(np.array(out), 1.6, axis=0, mode="wrap")
        d = S.unit((out - [0, 0, .015]) * [1, 0, 1])
        return out + d * .0025


def head(rng, sack):
    """[(points, triangles, weights, kind, along)]: his face, his eyes and what teeth he has."""
    one = np.eye(len(rig.NAMES))
    H, Jw = one[rig.INDEX["Head"]], one[rig.INDEX["jaw"]]
    out = []
    v, f = face(sack)
    low = (step(.3190, .3130, v[:, 1]) * step(.03, .08, v[:, 2]) * .6)[:, None]
    out.append((v, f, H * (1 - low) + Jw * low, "flesh", 0 * v[:, 0]))
    for e in EYES:
        v, f = ball(e, EYE_R, 18, 12)
        out.append((v, f, np.repeat(H[None], len(v), 0), "eye", 0 * v[:, 0]))
    # teeth: short, worn, crooked, some gone; far enough behind the cloth to be only a glint
    for side, xs in ((1, (-.0270, -.0195, -.0125, -.0050, .0030, .0175, .0250)), (-1, (-.0225, -.0150, -.0010, .0065, .0140, .0215))):
        for x in xs:
            z = .1080 - 9.5 * x * x
            y = MOUTH[1] + side * .0088
            tip = np.array([x + rng.uniform(-.0012, .0012), y - side * rng.uniform(.0062, .0092), z + rng.uniform(-.001, .001)])
            v, f, a = S.tube(np.array([[x, y + side * .003, z - .001], [x, y, z], (np.array([x, y, z]) + tip) / 2, tip, tip - [0, side * .0004, .0002]]),
                             np.array([.0026, .0033, .0036, .0027, .0010]) * rng.uniform(.88, 1.1), 7, .72, (1, 0, 0))
            out.append((v, f, np.repeat((H if side > 0 else H * .4 + Jw * .6)[None], len(v), 0), "tooth", a * rig.SCALE))
    return out


def thread(a, b, na, nb, slack, r, rng, tail=(0, 0)):
    """One stitch, out of the cloth at a and into it again at b: (points along it). tail: how long its ends hang."""
    d = b - a
    L = np.linalg.norm(d)
    n = S.unit(na + nb)
    t = np.linspace(0, 1, 7)[:, None]
    line = a + d * t + n * ((r * 1.2 + slack) * np.sin(np.pi * t) ** .6)
    line[1:-1] += S.unit(np.cross(d, n)) * (rng.normal(0, .05) * L * np.sin(np.pi * t[1:-1]))
    line = np.concatenate([[a - na * r * 2.2], line, [b - nb * r * 2.2]])
    ends = []
    for p, m, long in ((a, na, tail[0]), (b, nb, tail[1])):
        if long:
            s = np.linspace(0, 1, 7)[:, None]
            way = S.unit(np.array([rng.uniform(-.3, .3), -1, .10]))
            ends.append(p + m * r * (1.0 + 1.4 * np.sin(np.pi * s)) + (way * s ** 1.0 + np.array([rng.uniform(-.16, .16), 0, 0]) * np.sin(s * 3)) * long)
    return line, ends


def wear(own, tris=15000):
    """The sack and everything sewn on it: (the Sack, parts, where thread runs)."""
    import fast_simplification
    from gear import normals, rim
    rng = np.random.default_rng(31)
    sack = Sack(own)
    v, f = fast_simplification.simplify(sack.P.astype("f4"), sack.F.astype("i4"), target_count=tris, agg=2)
    v, f = v.astype(float), f.astype(int)
    f = f[(f[:, 0] != f[:, 1]) & (f[:, 1] != f[:, 2]) & (f[:, 0] != f[:, 2])]
    inner = v - normals(v, f) * .0030                            # seen through its holes: one side alone would show the sky behind him
    iv, i = fast_simplification.simplify(inner.astype("f4"), f.astype("i4"), target_count=tris // 6, agg=3)
    iv, i = iv.astype(float), i.astype(int)[:, ::-1]
    v, f, w = rim(v, f, normals(v, f), sack.weigh(v), .0034)
    out = [(v, f, w, "hood", v[:, 1] * rig.SCALE), (iv, i, sack.weigh(iv), "dark", iv[:, 1] * rig.SCALE)] + head(rng, sack)
    for x, y, tall in ((-.036, float(rip(-.036)[0]), .013), (.036, float(rip(.036)[0]), .013), (.001, .3580, .018)):
        at, n = sack.on([[x, y, .125]], (0, 0, 1))               # a fold inside, on edge: it moves with the cloth and stops the light between two holes
        q, i = ball(np.zeros(3), 1.0, 10, 7)
        side = S.unit(np.cross([0, 1, 0], n[0]))
        q = at[0] - n[0] * .0165 + q[:, :1] * side * .0022 + q[:, 1:2] * np.array([0, tall, 0]) + q[:, 2:] * n[0] * .0135
        out.append((q, i, np.repeat(sack.weigh(at), len(q), 0), "dark", 0 * q[:, 0]))
    lines = []

    def string(path, r, a=None, b=None):
        """Thread along a path; it moves with the cloth at its ends."""
        v, f, al = S.tube(path, r, 5)
        t = np.clip(np.repeat(np.linspace(0, 1, len(path)), 5), 0, 1)
        t = np.append(t, [0, 1])[:, None]
        wa, wb = sack.weigh(np.array([path[0] if a is None else a, path[-1] if b is None else b]))
        out.append((v, f, wa * (1 - t) + wb * t, "thread", al * rig.SCALE))

    # the mouth: a few long stitches, no two alike, their ends left hanging; one has torn out below
    for k, (i, j) in enumerate(sack.sew):
        over = k >= len(STITCHES)
        slack = .0012 if over else STITCHES[k][4]
        r = .0009 if over else (.0013, .0011, .0014, .0010)[k % 4]
        tail = (0, rng.uniform(.010, .016)) if over and k % 2 else ((0, 0), (0, .020), (.013, 0), (0, .034), (0, 0), (0, .015), (.010, .026), (0, 0))[k % 8]
        line, ends = thread(sack.P[i], sack.P[j], sack.N[i], sack.N[j], slack, r, rng, tail)
        string(line, r)
        if k in (1, 4, 6):                                   # gone through twice
            d = np.array([.0022, .0007, 0])
            string(line + d + rng.normal(0, .0004, line.shape), r * .9)
        for e in ends:
            string(e, r * .85, e[0], e[0])
        for p, n in ((sack.P[i], sack.N[i]), (sack.P[j], sack.N[j])):
            lines.append(p[None] + n * .0005)
    x, y = LOST
    p, n = sack.on([[x, y + .290, .11]], (0, 0, 1))
    s_ = np.linspace(0, 1, 9)[:, None]
    string(p[0] + n[0] * .0016 + np.array([.004, -.046, .004]) * s_ + np.array([.006, 0, .002]) * np.sin(s_ * 7) * s_, .0013, p[0], p[0])

    # its other seams: running stitches, badly spaced
    for way, pts in SEAM_PATHS:
        pts = np.array(pts, float)
        u = np.linspace(0, len(pts) - 1, 60)
        q, n = sack.on(np.stack([np.interp(u, np.arange(len(pts)), pts[:, k]) for k in range(3)], 1), way)
        s_ = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(q, axis=0), axis=1))])
        lines.append(q)
        c = .004
        while c < s_[-1] - .003:
            i = min(int(np.searchsorted(s_, c)), len(q) - 2)
            i = max(i, 1)
            t = S.unit(q[i + 1] - q[i - 1])
            side = S.unit(np.cross(n[i], t)) + t * rng.uniform(-.5, .5)
            h = rng.uniform(.0040, .0068)
            e, m = sack.on(q[i] + side * np.array([-h, 0, h])[:, None], way)
            string(np.array([e[0] - m[0] * .002, e[0] + m[0] * .0012, e[1] + m[1] * .0022, e[2] + m[2] * .0012, e[2] - m[2] * .002]), .0010)
            c += rng.uniform(.0085, .0150)

    # a patch of something else on his cheek, tacked on at the corners it still has
    from scipy.spatial import Delaunay
    g = np.stack(np.meshgrid(np.arange(-.075, -.030, .0040), np.arange(.315, .360, .0040), indexing="ij"), -1).reshape(-1, 2)
    edge = np.concatenate([np.linspace(a, b, 7)[:-1] for a, b in zip(PATCH, np.roll(PATCH, -1, 0))])
    sides = [(a, S.unit(b - a)) for a, b in zip(PATCH, np.roll(PATCH, -1, 0))]
    sgn = lambda q: np.min([d[0] * (q[:, 1] - a[1]) - d[1] * (q[:, 0] - a[0]) for a, d in sides], 0)  # noqa: E731
    g = g[sgn(g) > .0020]
    two = np.concatenate([edge + .0007 * rng.normal(0, 1, edge.shape), g])
    tri = Delaunay(two).simplices
    tri = tri[sgn(two[tri].mean(1)) > 0]
    way = np.array([-.75, 0, .66])
    flat = np.concatenate([two, .080 + 0 * two[:, :1]], 1)
    flat[:, 2] += (two[:, 0] + .050) * 1.1
    q, n = sack.on(flat, way)
    q = q + n * (.0034 + .0016 * (np.arange(len(q)) < len(edge)) * rng.uniform(0, 1, len(q)))[:, None]
    cr = np.cross(q[tri[:, 1]] - q[tri[:, 0]], q[tri[:, 2]] - q[tri[:, 0]])
    if (cr * n[tri[:, 0]]).sum() < 0:
        tri = tri[:, ::-1]
    v, f, w = rim(q, tri, normals(q, tri), sack.weigh(q), .0026)
    out.append((v, f, w, "cloth", v[:, 1] * rig.SCALE))
    mid = q.mean(0)
    for k in range(0, len(edge), 3):
        if k in (9, 21):
            continue
        out_ = S.unit(q[k] - mid)
        e, m = sack.on(np.array([q[k] - out_ * .0045, q[k] + out_ * rng.uniform(.0035, .0055)]), way)
        string(np.array([e[0] + m[0] * .001, e[0] + m[0] * .0042, q[k] + m[0] * .0028, e[1] + m[1] * .0012, e[1] - m[1] * .002]), .0010)

    # and where it is torn, it frays
    e = np.sort(np.concatenate([sack.F[:, [0, 1]], sack.F[:, [1, 2]], sack.F[:, [2, 0]]]), 1)
    u, c = np.unique(e, axis=0, return_counts=True)
    b = np.unique(u[c == 1])
    mouth = b[(sack.t[b] > .006) & (sack.P[b, 1] < .350)]
    for i in np.concatenate([rng.choice(mouth, 22, False), rng.choice(b[(sack.t[b] > .006) & (sack.P[b, 1] > .350)], 14, False), rng.choice(b[sack.t[b] < 0], 90, False)]):
        L = rng.uniform(.006, .016) * (1.5 if sack.t[i] < 0 else .8)
        way = S.unit(np.array([rng.uniform(-.5, .5), -1, 0]) + sack.N[i] * rng.uniform(0, .6))
        s_ = np.linspace(0, 1, 5)[:, None]
        line = sack.P[i] + way * L * s_ + np.array([rng.uniform(-1, 1), 0, rng.uniform(0, .6)]) * L * .35 * s_ ** 2
        v, f, al = S.tube(line, np.array([.0007, .0006, .0006, .0005, .0004]), 3)
        dark = sack.t[i] > .006 and sack.P[i, 1] < .350          # pale ones by the mouth would look like fangs
        out.append((v, f, np.repeat(sack.W[i][None], len(v), 0), "thread" if dark else "hood", al * rig.SCALE))
    return sack, out, np.concatenate(lines)
