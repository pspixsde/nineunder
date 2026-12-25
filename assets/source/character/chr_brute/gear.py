"""What he wears below the hood: apron, skirt, belt, bracer, bandages, his nails, the bones and
hooks he has gathered, and the staples that hold him together. Sculpt units, except inside shapes.py.

Cloth that lies on him is an offset of his own skin, smoothed so that it spans the hollows, and torn along its edges;
cloth that hangs fell in cloth.py; hard things are rigid and ride on the skin under them.
A part is (points, triangles, weights, kind, along)."""
import numpy as np
from scipy import ndimage
from scipy.spatial import cKDTree
from skimage import measure

import fast_simplification
import hood
import rig
import shapes as S

H = .004                                    # the grid the offsets are taken on
CM = .01 / rig.SCALE
MID = np.array([0, 0, -.018])               # the skirt hangs round this


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def wave(s, seed, rough=1.0):
    """Torn: a line of tongues and bites, about -1..1, one every unit of s."""
    out = 0
    for k, (f, a) in enumerate(((1, .55), (2.3, .32 * rough), (5.1, .22 * rough))):
        q = np.asarray(s) * f + seed * 7.13 + k * 3.7
        c = np.floor(q)
        h = lambda c: np.abs(np.sin(c * 127.1 + seed * 31.7 + k) * 43758.5453) % 1 * 2 - 1  # noqa: E731
        t = q - c
        out = out + a * (h(c) * (1 - t) + h(c + 1) * t)
    return out


def normals(P, F):
    g = np.cross(P[F[:, 1]] - P[F[:, 0]], P[F[:, 2]] - P[F[:, 0]])
    n = np.zeros((len(P), 3))
    for k in range(3):
        for a in range(3):
            n[:, a] += np.bincount(F[:, k], g[:, a], len(P))
    return S.unit(n)


def headless(q):
    """> 0 where the sculpt's own head was: a slope from his nape to under his chin, rising to either side."""
    return q[:, 1] - .356 + .60 * np.maximum(q[:, 2] + .02, 0) - 1.5 * np.maximum(np.abs(q[:, 0]) - .072, 0)


class Body:
    def __init__(self, P, I, p, f, W, seams):
        self.P, self.p, self.f, self.W, self.seams = P, p, f, W, seams
        self.N = normals(P, I)
        self.tree, self.low = cKDTree(P), cKDTree(p)
        self.lo = P.min(0) - 14 * H
        dim = np.ceil((P.max(0) + 14 * H - self.lo) / H).astype(int)
        q = np.stack(np.meshgrid(*[np.arange(n) for n in dim], indexing="ij"), -1).reshape(-1, 3) * H + self.lo
        d, i = np.full(len(q), 9.0, "f4"), np.zeros(len(q), int)
        for k in range(0, len(q), 400_000):
            d[k:k + 400_000], i[k:k + 400_000] = self.tree.query(q[k:k + 400_000], workers=6)
        self.sdf = (d * np.where(((q - P[i]) * self.N[i]).sum(1) < 0, -1, 1)).reshape(dim).astype("f4")
        self.bust = np.maximum(self.sdf, headless(q).reshape(dim) * .7).astype("f4")      # without the sculpt's own head
        names = rig.NAMES
        self.joint = {n: k for k, n in enumerate(names)}
        arms = [k for k, n in enumerate(names) if n.split("_")[0] in ("upperarm", "lowerarm", "hand", "thumb", *rig.FINGERS)]
        self.arm = W[:, arms].sum(1)
        self.right = W[:, [k for k in arms if names[k].endswith("_r")]].sum(1)

    def at(self, q, field=None):
        return ndimage.map_coordinates(self.sdf if field is None else field, ((np.asarray(q) - self.lo) / H).T, order=1, mode="nearest")

    def soft(self, off, s, sdf=None):
        """An offset of the skin: `off` outside its smoothed self, and nowhere closer than a third of that."""
        sdf = self.sdf if sdf is None else sdf
        return np.minimum(ndimage.gaussian_filter(sdf, s / H) - off, sdf - off * .45)

    def weigh(self, q, only=None, k=6):
        """Skin weights of the skin nearest by; `only`: a mask over the low mesh."""
        tree, W = (self.low, self.W) if only is None else (cKDTree(self.p[only]), self.W[only])
        d, i = tree.query(q, k=k)
        w = 1 / (d + 2e-3) ** 2
        return (W[i] * w[..., None]).sum(1) / w.sum(1, keepdims=True)

    def rigid(self, at, n, only=None):
        w = self.weigh(np.asarray(at, float)[None], only)
        return np.repeat(w, n, 0)

    def snap(self, q, off=0.0, field=None):
        """Points moved on to the skin (or `off` above it)."""
        q = np.array(q, float)
        for _ in range(6):
            d, i = self.tree.query(q, k=4)
            n = S.unit(self.N[i].mean(1))
            q -= n * (((q[:, None] - self.P[i]).mean(1) * n).sum(1) - off)[:, None]
        return q, n

    def cast(self, o, d, off, far=.30):
        """From points inside him outwards: where he ends, plus off."""
        t = np.arange(0, far, H * .5)
        q = o[:, None] + d[:, None] * t[None, :, None]
        s = self.at(q.reshape(-1, 3)).reshape(len(o), -1)
        k = np.argmax(s > off, 1)
        return o + d * t[k][:, None]


def rim(V, F, N, W, deep):
    """An edge turned in, so that a shell has a thickness where it is torn."""
    e = np.concatenate([F[:, [0, 1]], F[:, [1, 2]], F[:, [2, 0]]])
    key = np.sort(e, 1) @ np.array([1 << 32, 1])
    _, first, n = np.unique(key, return_index=True, return_counts=True)
    e = e[first[n == 1]]
    u, inv = np.unique(e, return_inverse=True)
    inv = inv.reshape(-1, 2)
    m = len(V)
    a, b = m + inv[:, 0], m + inv[:, 1]
    down = m + len(u)
    V2 = np.concatenate([V, V[u], V[u] - N[u] * deep])
    F2 = np.concatenate([F, np.stack([b, a, down + inv[:, 0]], 1), np.stack([b, down + inv[:, 0], down + inv[:, 1]], 1)])
    return V2, F2, np.concatenate([W, W[u], W[u]])


def shell(own, cut, field, region, kind, size, only=None, wrinkle=0.0, seed=1, deep=.006, along=None):
    """The part of an offset where region > 0. size: the edge of a triangle."""
    V, F, _, _ = measure.marching_cubes(field, 0.0)
    V = V * H + own.lo
    keep = (region(V) > -.02)[F].all(1)
    F = F[keep]
    u, inv = np.unique(F, return_inverse=True)
    V, F = V[u], inv.reshape(-1, 3)
    g = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]])
    c = V[F].mean(1)
    if (own.at(c + S.unit(g) * .003) - own.at(c - S.unit(g) * .003)).mean() < 0:
        F = F[:, ::-1]
    area = np.linalg.norm(g, axis=1).sum() / 2
    V, F = fast_simplification.simplify(V.astype("f4"), F.astype("i4"), target_count=max(60, int(area / (size * size * .433))), agg=3)
    V, F = V.astype(float), F.astype(int)
    N = normals(V, F)
    if wrinkle:
        V = V + N * (wrinkle * (.5 + .5 * wave(V @ np.array([14, 31, 9.0]) + 2 * wave(V @ np.array([22, 5, 17.0]), seed + 3), seed, .6)))[:, None]
    V, F, W = cut(V, F, own.weigh(V, only), region)
    V, F, W = rim(V, F, normals(V, F), W, deep)
    return V, F, W, kind, (V[:, 1] if along is None else along(V)) * rig.SCALE


def hard(own, made, at, kind, only=None, weights=None):
    """A thing from shapes.py (metres round the point `at`) riding on the skin below it."""
    v, f, a = made
    v = v / rig.SCALE + np.asarray(at)
    return v, f, own.rigid(at, len(v), only) if weights is None else np.repeat(weights[None], len(v), 0), kind, a


def cord(own, path, r, kind, sides=6, only=None, flat=1.0, up=(0, 1, 0), ring=False, weights=None):
    v, f, a = S.tube(np.asarray(path), r, sides, flat, up, ring)
    return v, f, own.weigh(v, only) if weights is None else np.repeat(weights[None], len(v), 0), kind, np.broadcast_to(a, len(v)) * rig.SCALE


# ---- cloth that lies on him ---------------------------------------------------------------------------------
def chest(own, q):
    """> 0 on the trunk, < 0 on the arms."""
    return .5 - own.weigh(q)[:, [k for k, n in enumerate(rig.NAMES) if n.split("_")[0] in ("upperarm", "lowerarm", "hand", "thumb", *rig.FINGERS)]].sum(1)


def apron(q):
    x, y, z = q.T
    ax = np.abs(x + .006)
    wide = np.interp(y, [-.03, .02, .06, .10, .15, .21], [.30, .30, .150, .112, .088, .078])
    top = .206 - .020 * (1 - (ax / .08) ** 2) - .012 * step(-.01, .05, x) * step(.07, .03, x)
    bib = np.minimum(np.minimum(wide - ax, top - y) + .006 * wave(y * 46 + np.sign(x) * 3, 5) * (z > 0), np.where(z > .015, .05, (z - .0) * 1.0 + .3 * step(.055, .035, y)))
    band = .046 + .009 * wave(np.arctan2(x, z) * 5.5, 9) - y
    return np.minimum(np.maximum(bib, band), y + .035)


def round_limb(own, a, b, s, off, n=22, tilt=(0, 0), lap=1.0, start=0.0):
    """A ring of points on a limb, s of the way from a to b. tilt: how far it leans, sculpt units."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    f = S.frame(b - a, (0, 0, 1))
    w = start + np.arange(n) / n * 2 * np.pi if lap == 1 else start + np.linspace(0, lap * 2 * np.pi, n)
    s = np.broadcast_to(s, n)
    d = np.cos(w)[:, None] * f[1] + np.sin(w)[:, None] * f[0]
    o = a + (b - a) * s[:, None] + f[2] * (np.cos(w) * tilt[0] + np.sin(w) * tilt[1])[:, None]
    return own.cast(o, d, off, .12)


def limb(n):
    """Its joint and the next one."""
    i = rig.INDEX[n]
    kids = {"upperarm": "lowerarm", "lowerarm": "hand", "thigh": "calf", "calf": "foot"}
    return rig.SCULPT[i], rig.SCULPT[rig.INDEX[kids[n[:-2]] + n[-2:]]]


# ---- the skirt ----------------------------------------------------------------------------------------------
class Hips:
    """How far out he goes, by angle (0 front, +90 his left) and height: what the skirt has to clear."""

    def __init__(self, own):
        q = own.p[own.arm < .3]
        self.y = np.linspace(.03, -.36, 40)
        a, r = np.arctan2(q[:, 0], q[:, 2] - MID[2]), np.hypot(q[:, 0], q[:, 2] - MID[2])
        self.a = np.linspace(-np.pi, np.pi, 73)
        R = np.zeros((40, 73))
        for i, y in enumerate(self.y):
            on = np.abs(q[:, 1] - y) < .009
            for j, b in enumerate(self.a):
                near = on & (np.abs((a - b + np.pi) % (2 * np.pi) - np.pi) < .10)
                R[i, j] = r[near].max() if near.any() else 0
        R = np.maximum.accumulate(R, 0)                              # it hangs from the widest place above
        R = np.minimum(R, R[0] + .055 + .03 * np.abs(np.sin(self.a)))
        self.R = ndimage.gaussian_filter(np.concatenate([R[:, :-1]] * 3, 1), (1.5, 2.2))[:, 72:145]

    def r(self, a, y):
        a = (np.asarray(a) + np.pi) % (2 * np.pi) - np.pi
        return ndimage.map_coordinates(self.R, [np.interp(-np.asarray(y), -self.y, np.arange(40)), (a + np.pi) / (2 * np.pi) * 72], order=1, mode="nearest")

    def point(self, a, y, off):
        r = self.r(a, y) + off
        return np.stack([np.sin(a) * r, np.broadcast_to(y, np.shape(r)), np.cos(a) * r + MID[2]], -1)

    def weights(self, a, y, lap=.0):
        """Which sheet of the skirt, and how far down it."""
        a = np.degrees((np.asarray(a) + np.pi) % (2 * np.pi) - np.pi)
        W = np.zeros((len(a), len(rig.NAMES)))
        f, b = step(85, 15, np.abs(a)), step(95, 165, np.abs(a))       # wide: where sheets part suddenly the cloth twists
        side = 1 - f - b
        for s, w in (("f", f), ("b", b), ("l", side * (a > 0)), ("r", side * (a < 0))):
            line = rig.SHEETS[s]
            ys = [.012] + [p[1] for p in line]
            names = ["pelvis"] + [f"skirt_{s}{k + 1}" for k in range(len(line))]
            t = np.interp(-y - .022, [-v for v in ys], np.arange(len(ys)))         # a joint takes hold a little below itself
            for k, n in enumerate(names):
                W[:, rig.INDEX[n]] += w * np.clip(1 - np.abs(t - k), 0, 1)
        # what lies on a thigh goes with the thigh; the tongues between them hang free
        go = lap * step(2, 70, np.abs(a)) * step(180, 118, np.abs(a)) * step(-.030, -.105, np.asarray(y))
        W *= (1 - go)[:, None]
        W[:, rig.INDEX["thigh_l"]] += go * (a > 0)
        W[:, rig.INDEX["thigh_r"]] += go * (a <= 0)
        return W


class Skirt:
    """The skirt as it fell (cloth.py): a ragged layer all round, and four rags over it."""

    def __init__(self, own, hips):
        import cloth
        g = cloth.load("skirt")
        F = cloth.halves(g["F"])
        part = g["part"][F[:, 0]]
        P, Q, n = [], [], 0
        for k in np.unique(part):
            u, f = np.unique(F[part == k], return_inverse=True)
            v, f = fast_simplification.simplify(g["P"][u].astype("f4"), f.reshape(-1, 3).astype("i4"), target_reduction=.36, agg=2)
            P.append(v.astype(float)), Q.append(f.astype(int) + n)
            n += len(v)
        self.P, self.F = np.concatenate(P), np.concatenate(Q)
        self.a, self.r = np.arctan2(self.P[:, 0], self.P[:, 2] - MID[2]), np.hypot(self.P[:, 0], self.P[:, 2] - MID[2])
        self.tree = cKDTree(np.stack([self.a * .17, self.P[:, 1]], 1))
        W = hips.weights(self.a, self.P[:, 1], .35)
        up = step(-.050, -.005, self.P[:, 1])[:, None]                # its hem at the belt bends with his belly
        self.W = W * (1 - up) + own.weigh(self.P, own.arm < .1, 24) * up

    def out(self, q):
        """How far out the cloth reaches where q is."""
        q = np.asarray(q, float)
        a = np.arctan2(q[:, 0], q[:, 2] - MID[2])
        d, i = self.tree.query(np.stack([a * .17, q[:, 1]], 1), k=6)
        return np.where(d < .016, self.r[i], 0).max(1)

    def part(self, th=.0026):
        """Two faces and an edge."""
        V, F, W = self.P, self.F, self.W
        N, m = normals(V, F), len(V)
        V2, F2, W = np.concatenate([V, V - N * th]), np.concatenate([F, F[:, ::-1] + m]), np.concatenate([W, W])
        e = np.concatenate([F[:, [0, 1]], F[:, [1, 2]], F[:, [2, 0]]])
        key = np.sort(e, 1) @ np.array([1 << 32, 1])
        _, first, c = np.unique(key, return_index=True, return_counts=True)
        e = e[first[c == 1]]
        k, q = len(V2), np.arange(len(e))
        rows = [e[:, 0], e[:, 1], e[:, 0] + m, e[:, 1] + m]
        p0, p1, p2, p3 = (k + q + j * len(e) for j in range(4))
        V2, W = np.concatenate([V2] + [V2[x] for x in rows]), np.concatenate([W] + [W[x] for x in rows])
        F2 = np.concatenate([F2, np.stack([p1, p0, p2], 1), np.stack([p1, p2, p3], 1)])
        u, inv = np.unique(F2, return_inverse=True)
        return V2[u], inv.reshape(-1, 3), W[u], "cloth", V2[u][:, 1] * rig.SCALE


def bandage(own, bone, s0, s1, laps, wide, seed, off=.0030, only=None, start=0.0):
    """Strips wound down a limb, each turn half over the last."""
    A, B = limb(bone)
    L = np.linalg.norm(B - A)
    nu, nv = int(26 * laps), 5
    u, v = np.meshgrid(np.linspace(0, 1, nu), np.linspace(0, 1, nv), indexing="ij")
    f = S.frame(B - A, (0, 0, 1))
    w = start + u * laps * 2 * np.pi
    s = s0 + (s1 - s0) * u + (v - .5) * wide / L * (1 + .18 * wave(u * laps * 3, seed)) + .010 * np.sin(w + seed) / L + .0016 / L * wave(u * laps * 9, seed + 4) * (np.abs(v - .5) > .4)
    d = np.cos(w)[..., None] * f[1] + np.sin(w)[..., None] * f[0]
    o = A + (B - A) * s[..., None]
    lift = off * (.7 + 1.1 * v) + .0010 * np.sin(v * np.pi) + .0008 * wave(u * laps * 6 + v, seed + 2)          # its lower edge lies over the turn before
    V = own.cast(o.reshape(-1, 3), d.reshape(-1, 3), 0, .12) + (d * lift[..., None]).reshape(-1, 3)
    V = V.reshape(nu, nv, 3)
    V = (np.concatenate([V[:1], V[:-1]]) + 2 * V + np.concatenate([V[1:], V[-1:]])) / 4
    V = V.reshape(-1, 3)
    i, j = (x.ravel() for x in np.meshgrid(np.arange(nu - 1), np.arange(nv - 1), indexing="ij"))
    k = i * nv + j
    F = np.concatenate([np.stack([k, k + 1, k + nv + 1], 1), np.stack([k, k + nv + 1, k + nv], 1)])
    g = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]])
    if (g * d.reshape(-1, 3)[F[:, 0]]).sum() < 0:
        F = F[:, ::-1]
    V, F, W = rim(V, F, normals(V, F), own.weigh(V, only), .0022)
    return V, F, W, "linen", V[:, 1] * rig.SCALE


# ---- small things he has tied on ----------------------------------------------------------------------------
def feather(top, L, wide, lean, face):
    """Metres. A bent blade, two faces."""
    n = 9
    t = np.linspace(0, 1, n)
    face = S.unit(np.asarray(face, float))
    side = S.unit(np.cross(face, [0, 1, 0]))
    mid = np.stack([side * (lean * v * v) + np.array([0, -L * v, 0]) + face * (.03 * np.sin(v * 2.4)) for v in t])
    w = wide * np.sin(np.pi * np.clip(t * .93 + .02, 0, 1)) ** .6 * step(0, .22, t) + .0025
    V = np.concatenate([mid - side * w[:, None] - face * .003, mid + face * .003, mid + side * w[:, None] - face * .003, mid - face * .003]) + top
    F = []
    for i in range(n - 1):
        for a, b in ((0, 1), (1, 2), (2, 3), (3, 0)):
            F += [[a * n + i, b * n + i, b * n + i + 1], [a * n + i, b * n + i + 1, a * n + i + 1]]
    F = np.array(F)
    return V, F if ((np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]])[:2]) @ face).sum() > 0 else F[:, ::-1], np.tile(t * L, 4)


def jawbone(at, size, out, turn):
    """A beast's lower jaw, teeth and all, hung by its corner. Metres."""
    out = S.unit(np.asarray(out, float))
    side = S.unit(np.cross([0, 1, 0], out)) * turn
    P = lambda x, y, z=0: np.asarray(at) + (side * x + np.array([0, y, 0]) + out * z) * size  # noqa: E731
    bow = np.array([P(0, 0), P(.03, -.18), P(.06, -.38), P(.16, -.56, .01), P(.34, -.70, .015), P(.56, -.80, .01), P(.74, -.84)])
    parts = [S.tube(bow, np.array([.05, .075, .085, .075, .06, .05, .03]) * size, 7, .55, out)]
    for k in range(6):
        t = .42 + k * .10
        b = np.array([np.interp(t, np.linspace(0, 1, 7), bow[:, j]) for j in range(3)])
        parts.append(S.spike(b, b + (side * .04 + np.array([0, .13 + .05 * (k == 5), 0])) * size, .024 * size, sides=5, n=4))
    return S.join(parts)


def staples(own, path, gap, half, r, rng, off=.0006):
    """A seam closed with wire: the line, and what crosses it."""
    path = np.asarray(path, float)
    s = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(path, axis=0), axis=1))])
    line, n = own.snap(np.stack([np.interp(np.linspace(0, s[-1], max(12, int(s[-1] / .004))), s, path[:, k]) for k in range(3)], 1), off)
    s = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))])
    out = []
    for c in np.arange(gap * .6, s[-1], gap):                    # by an unsteady hand: crooked, uneven, some long gone
        c = min(c + gap * rng.uniform(-.30, .30), s[-1])
        if rng.random() < .10:
            continue
        i = min(int(np.searchsorted(s, c)), len(line) - 2)
        i = max(i, 1)
        t = S.unit(line[i + 1] - line[i - 1])
        across = S.unit(S.unit(np.cross(n[i], t)) + t * (rng.uniform(-1.1, 1.1) if rng.random() < .22 else rng.uniform(-.4, .4)))
        h = half * rng.uniform(.62, 1.38)
        q, m = own.snap(line[i] + across * np.array([-1, -.92, 0, .92, 1])[:, None] * h, 0)
        q += m * np.array([-.0025, .0016, .0030, .0016, -.0025])[:, None]
        out.append((*S.tube(q, r, 4), line[i]))
    return out


def dress(own, cut, sack):
    rng = np.random.default_rng(7)
    out = []
    trunk = own.arm < .35
    rs = rig.SCALE

    # ---- cloth on the skin
    wrap = own.soft(.0055, .010)
    out.append(shell(own, cut, wrap, lambda q: np.minimum(apron(q), chest(own, q) * .1), "leather", .0110, trunk, .0045, 2))
    for sd, k in (("l", 0), ("r", 1)):
        out.append(bandage(own, f"calf_{sd}", .30, .82, 5.2, .036, 15 + k, .0044, start=k * 2.0))
    out.append(bandage(own, "lowerarm_l", .66, .93, 2.6, .026, 21, .0026, own.arm > .5, 1.0))
    out.append(bandage(own, "lowerarm_t", .52, .74, 2.6, .017, 23, .0018, own.arm > .5, 2.0))

    # ---- the skirt
    hips = Hips(own)
    skirt = Skirt(own, hips)
    out.append(skirt.part())

    # ---- belt: two turns of rope and a chain
    a = np.linspace(-np.pi, np.pi, 72, endpoint=False)
    for k, (y, tilt, ph) in enumerate(((.020, .004, .4), (.006, .006, 2.0))):
        out.append(cord(own, hips.point(a, y + tilt * np.sin(a + ph), .0245 + .001 * np.sin(a * 5)), .0068, "rope", 7, ring=True, only=own.arm < .1))

    def outside(q, off):
        """Pushed out until it clears the skirt."""
        r = np.hypot(q[:, 0], q[:, 2] - MID[2])
        k = np.maximum(ndimage.gaussian_filter1d(np.maximum(skirt.out(q) + off, r), 1.5, mode="wrap") / r, 1)[:, None]
        return (q - MID) * np.concatenate([k, 0 * k + 1, k], 1) + MID
    line = hips.point(a, -.012 - .020 * np.cos(a - .5) - .008 * np.cos(2 * a), .0245)
    line = outside(line, .0060)
    v, f, al = S.chain(np.concatenate([line, line[:1]]) * rs, .062, .0062)
    out.append((v / rs, f, own.weigh(np.repeat(v.reshape(-1, 60, 3).mean(1), 60, 0) / rs, own.arm < .1, 24), "iron", al))

    def hang(deg_, y, made, kind, off=.026, cordlen=0.0):
        """Something on a cord from the belt; it swings with the cloth behind it."""
        a = np.radians([deg_])
        top = outside(hips.point(a, np.array([y]), off), .004)[0]
        w = hips.weights(a, np.array([-.070]))[0]
        face = np.array([np.sin(a[0]), 0, np.cos(a[0])])
        low = top - [0, cordlen, 0]
        made_ = made(face) if kind is None else [(made(face), kind)]
        for m, _ in made_:                                       # clear of the cloth behind it, from end to end
            q = m[0] / rs + low
            low = low + face * np.clip((skirt.out(q) + .0015 - (q - MID) @ face / np.maximum(np.cos(np.arctan2(q[:, 0], q[:, 2] - MID[2]) - a[0]), .6)).max(), 0, .035)
        if cordlen:
            out.append(cord(own, [top + [0, .008, 0] - face * .006, top, low - [0, .002, 0]], .0022, "rope", 5, weights=w))
        for m, kd in made_:
            out.append(hard(own, m, low, kd, weights=w))

    zero = np.zeros(3)
    hang(33, -.030, lambda f: S.hook(zero, .150, .0085, np.cross(f, [0, 1, 0])), "iron", cordlen=.026)
    hang(47, -.018, lambda f: S.hook(zero, .115, .0075, -np.cross(f, [0, 1, 0])), "iron", cordlen=.010)
    hang(176, -.026, lambda f: S.hook(zero, .150, .0085, np.cross(f, [0, 1, 0])), "iron", cordlen=.030)
    hang(164, -.026, lambda f: S.hook(zero, .120, .0075, np.cross(f, [0, 1, 0])), "iron", cordlen=.022)
    hang(-42, -.020, lambda f: jawbone(zero, .20, f, 1), "bone", cordlen=.012)
    hang(-150, -.020, lambda f: jawbone(zero, .24, f, -1), "bone", cordlen=.012)
    hang(-26, -.026, lambda f: S.bone(zero, (.012, -.150, .01), .014), "bone", cordlen=.016)
    hang(-31, -.026, lambda f: S.bone(zero, (-.030, -.120, .01), .011), "bone", cordlen=.016)
    for d, y, n in ((-8, -.034, 3), (-168, -.030, 3), (-78, -.02, 2)):
        for k in range(n):
            hang(d + k * 3.0, y, lambda f, k=k: feather(zero, .235 - .03 * (k % 2), .021, (k - (n - 1) / 2) * .07, f), "feather", .027 + .003 * k, cordlen=.022)

    # ---- the pouch at his left hip
    c = outside(hips.point(np.radians([88.0]), np.array([-.045]), .034), .030)[0]
    prof = np.array([(.0, -.052), (.016, -.051), (.026, -.044), (.030, -.030), (.0275, -.012), (.020, .003), (.0115, .012), (.0095, .017), (.0125, .023), (.0165, .031), (.0135, .030), (.0, .018)])
    nr = 26
    th = np.arange(nr) / nr * 2 * np.pi
    pleat = np.interp(prof[:, 1], [-.03, .003, .017, .031], [.0, .07, .16, .22])[:, None] * np.sin(th * 7 + .8 * np.sin(2 * th))[None]
    lump = .07 * np.sin(2 * th + 1)[None] * np.sin(np.linspace(0, np.pi, len(prof)))[:, None] + .05 * np.sin(3 * th + 14 * prof[:, 1:])
    r_ = prof[:, :1] * (1 + pleat + lump)
    v = c + np.stack([.80 * r_ * np.cos(th) - .004, np.repeat(prof[:, 1:], nr, 1) + .0025 * np.sin(th * 2) * (prof[:, 1:] > .02), 1.05 * r_ * np.sin(th)], -1).reshape(-1, 3)
    bf = []
    for i in range(len(prof) - 1):
        for j in range(nr):
            p, q = i * nr + j, i * nr + (j + 1) % nr
            bf += [[p, q, q + nr], [p, q + nr, p + nr]]
    wp = hips.weights(np.array([np.radians(88.)]), np.array([-.05]))
    bf = np.array(bf)
    ok = np.linalg.norm(np.cross(v[bf[:, 1]] - v[bf[:, 0]], v[bf[:, 2]] - v[bf[:, 0]]), axis=1) > 1e-12
    out.append((v, S.outward(v, bf[ok]), np.repeat(wp, len(v), 0), "leather", v[:, 1] * rs))
    for k in (-1, 1):
        out.append(cord(own, c + np.stack([.0100 * np.cos(th) * .85 - .004, .0155 + .0022 * k + 0 * th, .0108 * np.sin(th)], 1), .0020, "rope", 5, ring=True, weights=wp[0]))

    # ---- straps of the apron, and the bones tied on it
    front = lambda pts, off: own.snap(np.asarray(pts), off)[0]  # noqa: E731
    for sx in (-1, 1):
        for k in (-.004, .004):
            pts = np.stack([np.linspace(.066, .060, 12) * sx + k, np.linspace(.198, .262, 12), np.full(12, .12)], 1)
            out.append(cord(own, front(pts, .0050), .0032, "rope", 6, trunk))
        knot = front([(.066 * sx, .197, .13)], .011)[0]
        out.append(hard(own, S.link(zero, (0, 1, 0), (1, 0, 0), .050, .006), knot, "iron", trunk))
    mid = front([(-.024, .105, .14)], .020)[0]
    for p, q, r in (((-.085, .070, 0), (.080, -.075, .012), .0135), ((.078, .062, .010), (-.082, -.055, .020), .0125), ((.020, .000, .02), (.045, -.170, .01), .0135), ((-.10, .0, .01), (.075, .012, .03), .0105)):
        out.append(hard(own, S.bone(p, q, r), mid, "bone", trunk))
    out.append(hard(own, S.join([S.tube(np.stack([np.cos(t) * .024 + k * .010, np.sin(t) * .030, np.full(9, .012) + .030 * (np.cos(t) ** 2 < .2)], 1), .0055, 5, ring=True) for k in (-1, 0, 1) for t in [np.arange(9) / 9 * 2 * np.pi]]), mid, "rope", trunk))
    for a_, b_ in (((-.024, .108, .14), (-.062, .196, .13)), ((-.024, .108, .14), (.062, .196, .13)), ((-.030, .10, .14), (-.085, .030, .13))):
        t = np.linspace(0, 1, 9)[:, None]
        out.append(cord(own, front(np.array(a_) * (1 - t) + np.array(b_) * t, .0105), .0030, "rope", 5, trunk))

    # ---- round his neck: rope, and what hangs from it
    for k in (0, 1):
        ringp = sack.rope(.0045 - .0085 * k)
        ringp = ringp + S.unit((ringp - [0, 0, .015]) * [1, 0, 1]) * .0012 + [0, .0012, 0] * np.sin(np.arange(len(ringp)) * .43 + k)[:, None]
        v, f, al = S.tube(ringp, .0050, 7, ring=True)
        out.append((v, f, np.repeat(sack.tied[None], len(v), 0), "rope", al * rs))
        if k == 0:
            neck = ringp
    a = np.degrees(np.arctan2(neck[:, 0], neck[:, 2] - .015))
    for d, L, kind in ((-52, .12, 0), (-33, .10, 1), (-17, .125, 0), (4, .165, 1), (20, .10, 0), (37, .13, 0), (55, .10, 1)):
        i = int(np.argmin(np.abs(a - d)))
        p0 = neck[i]
        lie, n = sack.on(p0 + np.array([[np.sin(np.radians(d)) * .012, -.022, .02], [np.sin(np.radians(d)) * .024, -.062, .03]]), (np.sin(np.radians(d)), .2, 1), .0050)
        way = S.unit(lie[1] - lie[0])
        w = sack.weigh(lie[:1])[0]
        m = S.bone(zero, way * L, .0085) if kind else S.spike(zero, way * L, .0115, (.012, 0, .012), 7, 8)
        out.append(hard(own, m, lie[0] + way * .010 + n[0] * .002, "bone", weights=w))
        out.append(cord(own, [p0 + n[0] * .004, p0 * .45 + lie[0] * .55 + n[0] * .003, lie[0], lie[0] + way * .014], .0022, "rope", 5, weights=w))

    # ---- bones lashed to his right arm and shoulder
    def lashed(at, d, L, r, lift=.012, more=()):
        """A bone lying on him, tied down in the middle."""
        p, n = own.snap(np.array([at]), 0)
        p, n = p[0], n[0]
        d = np.asarray(d, float)
        d = S.unit(d - n * (d @ n) * .75)
        out.append(hard(own, S.bone(-d * L * .5, d * L * .5, r), p + n * lift, "bone"))
        s = np.cross(d, n)
        t = np.arange(10) / 10 * 2 * np.pi
        for k in (-1.0, 0, 1.0):
            loop = p + n * (lift + (r / rs) * 1.35 * np.sin(t))[:, None] + s * ((r / rs) * 1.35 * np.cos(t) * (1 + .5 * (np.sin(t) < 0)))[:, None] + d * k * .0042
            loop -= n * (lift * .9 * np.clip(-np.sin(t), 0, 1))[:, None]
            out.append(cord(own, loop, .0024, "rope", 5, ring=True, weights=own.weigh(p[None])[0]))

    lashed((-.185, .325, .055), (-.55, .75, .25), .30, .0235, .016)
    lashed((-.215, .300, .030), (-.9, -.15, .1), .17, .0150, .014)
    lashed((-.200, .335, -.045), (-.5, .75, -.4), .24, .0200, .016)
    for p, d, L, r in (((-.112, .352, .02), (-.25, 1, .1), .165, .0135), ((-.140, .345, -.01), (-.42, 1, -.1), .145, .0125), ((-.085, .352, -.05), (-.2, 1, -.35), .17, .0140), ((-.125, .335, -.07), (-.4, 1, -.5), .15, .0125)):
        q, n = own.snap(np.array([p]), .004)
        out.append(hard(own, S.bone(-.03 * S.unit(np.array(d)), S.unit(np.array(d)) * L, r), q[0], "bone"))
        out.append(hard(own, S.join([S.tube(np.stack([np.cos(t) * r * 1.35, np.full(9, .045 + .010 * k), np.sin(t) * r * 1.35], 1) @ S.frame(d)[[0, 2, 1]], .0050, 5, ring=True) for k in (0, 1, 2) for t in [np.arange(9) / 9 * 2 * np.pi]]), q[0], "rope"))
    A, B = limb("upperarm_r")
    for k, s in enumerate((.60, .68)):
        out.append(cord(own, round_limb(own, A, B, s, .0045, 26, (.016, .006)), .0085, "leather", 6, own.arm > .5, .42, (0, 1, 0), True))
    for ang, L in ((-35, .20), (5, .235), (48, .18), (150, .19)):
        f = S.frame(B - A, (0, 0, 1))
        d = np.cos(np.radians(ang)) * f[1] + np.sin(np.radians(ang)) * (-f[0])
        p = own.cast((A + (B - A) * .64)[None], d[None], .004, .12)[0]
        lean = S.unit(B - A) + .22 * np.sin(ang) * np.cross(d, S.unit(B - A))
        out.append(hard(own, S.bone(-lean * L * .5, lean * L * .5, .0155), p + d * .008, "bone", weights=own.weigh(p[None])[0]))
        across = np.cross(d, S.unit(B - A))
        t = np.arange(9) / 9 * 2 * np.pi
        out.append(cord(own, p + d * (.008 + .0085 * np.sin(t))[:, None] + across * (.0085 * np.cos(t))[:, None], .0030, "rope", 5, ring=True, weights=own.weigh(p[None])[0]))

    # ---- the bracer
    A, B = limb("lowerarm_r")
    ax_ = S.unit(B - A)
    f = S.frame(B - A, (0, 0, 1))
    outer = S.unit(np.array([-1.0, .12, .10]) - ax_ * (np.array([-1.0, .12, .10]) @ ax_))
    other = np.cross(ax_, outer)
    T = lambda q: (q - A) @ ax_ / np.linalg.norm(B - A)  # noqa: E731
    arm_r = lambda q: np.minimum(.075 - np.linalg.norm(q - A - np.outer((q - A) @ ax_, ax_), axis=1), .05)  # noqa: E731
    ang = lambda q: np.arctan2((q - A) @ other, (q - A) @ outer)  # noqa: E731
    onarm = own.right > .5
    L = np.linalg.norm(B - A)
    run = lambda q: T(q) * L  # noqa: E731
    sleeve = lambda q: np.minimum(arm_r(q), np.minimum((T(q) - .22) * L + .005 * wave(ang(q) * 4, 31), (.90 - T(q)) * L + .004 * wave(ang(q) * 4, 33)))  # noqa: E731
    out.append(shell(own, cut, own.soft(.0045, .006), sleeve, "leather", .0085, onarm, .0030, 8, along=run))
    plate = lambda q: np.minimum(arm_r(q), np.minimum(np.minimum((T(q) - .16) * L, (1.02 - T(q)) * L), (.62 - np.abs(ang(q))) * .05))  # noqa: E731
    out.append(shell(own, cut, own.soft(.0110, .010), plate, "wood", .0085, onarm, 0, 8, .008, along=run))
    for t0, t1 in ((.30, .45), (.74, .88)):
        out.append(shell(own, cut, own.soft(.0140, .010), lambda q: np.minimum(arm_r(q), np.minimum((T(q) - t0) * L, (t1 - T(q)) * L)) if False else np.minimum(np.minimum(arm_r(q), (.80 - np.abs(ang(q))) * .05), np.minimum((T(q) - t0) * L, (t1 - T(q)) * L)),
                         "iron", .0075, onarm, 0, 8, .008, along=run))
        for w in (-.58, 0, .58):
            d = np.cos(w) * outer + np.sin(w) * other
            p = own.cast((A + (B - A) * (t0 + t1) / 2)[None], d[None], .0145, .12)[0]
            out.append(hard(own, S.dome(zero, d, .0125), p, "iron", onarm))
        for s in (t0 + .03, t1 - .03):
            out.append(cord(own, round_limb(own, A, B, s, .0062, 24), .0060, "leather", 5, onarm, .5, (0, 1, 0), True))
    p = own.cast((A + (B - A) * .22)[None], outer[None], .012, .12)[0]
    out.append(hard(own, S.bone(ax_ * .14, -ax_ * .19 + outer * .02, .0195), p, "bone", onarm))
    out.append(hard(own, S.bone(ax_ * .10, -ax_ * .10 + outer * .015, .0140), p + other * .016, "bone", onarm))

    # ---- iron thorns driven into his left shoulder, and wire round the arms
    def thorn(at, L, r, lean, only=None, kind="iron"):
        p, n = own.snap(np.array([at]), 0)
        d = S.unit(n[0] + np.asarray(lean, float))
        out.append(hard(own, S.spike(-d * .03, d * L, r, (0, .006, 0), 7, 7), p[0], kind, only))

    for at, L, r, lean in (((.165, .345, .035), .150, .0130, (.25, .35, .2)), ((.195, .335, .045), .185, .0150, (.45, .25, .2)), ((.215, .325, .015), .170, .0140, (.6, .1, 0)), ((.232, .295, .040), .140, .0125, (.6, -.1, .3)),
                           ((.180, .345, -.035), .170, .0140, (.3, .4, -.4)), ((.215, .315, -.050), .150, .0130, (.5, .2, -.4)), ((.118, .352, .01), .095, .0095, (.2, .5, 0)), ((.135, .350, -.02), .105, .0095, (.3, .5, -.2)),
                           ((.095, .350, -.05), .095, .0090, (.1, .5, -.4))):
        thorn(at, L, r, lean)
    for name, s0, s1, laps, r in (("lowerarm_l", .22, .52, 2.4, .0021), ("lowerarm_l", .74, .90, 1.6, .0021), ("lowerarm_t", .28, .60, 2.3, .0018), ("upperarm_t", .62, .72, 1.2, .0018)):
        A, B = limb(name)
        n = int(26 * laps)
        path = round_limb(own, A, B, np.linspace(s0, s1, n), .0014, n, (.008, .004), laps, 1.0)
        out.append(cord(own, path, r, "wire", 4))
        for k in range(4, n - 2, 6):
            t = S.unit(path[k + 1] - path[k - 1])
            up = S.unit(path[k] - (A + (B - A) * ((path[k] - A) @ (B - A)) / ((B - A) @ (B - A))))
            for w in (.8, -.8):
                d = S.unit(up + t * w)
                out.append(hard(own, S.spike(-d * .008, d * .036, .0040, sides=4, n=3), path[k], "wire"))
    for sd in ("l", "r"):                                                          # twine over the wrappings
        A, B = limb(f"calf_{sd}")
        for s0, s1, ph in ((.40, .78, 0), (.76, .42, 1.6)):
            out.append(cord(own, round_limb(own, A, B, np.linspace(s0, s1, 90), .0068, 90, (.0, .003), 1.8, ph), .0024, "rope", 5))

    # ---- staples, and the nails he has left
    for path, gap, half in own.seams:
        out += [(v, f_, own.rigid(c, len(v)), "wire", a_ * rs) for v, f_, a_, c in staples(own, path, gap, half, .0013, rng) if hood.hem(c[None])[0] < -.004]
    import hands
    one = np.eye(len(rig.NAMES))
    out += [(v, f_, np.repeat(one[rig.INDEX[j]][None], len(v), 0), kind, v[:, 1] * rs) for v, f_, j, kind in hands.nails()]
    return out


def covered(own, q):
    """> 0 where cloth hides the skin for good."""
    return np.minimum(np.maximum(np.maximum(hood.hem(q), apron(q)) - .024, 0) * (chest(own, q) > .45), 1)
