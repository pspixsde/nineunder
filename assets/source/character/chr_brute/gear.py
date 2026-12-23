"""What he wears, stitched on to the naked sculpt: collar, apron, skirt, belt, bracer, wrappings, the bones and
hooks he has gathered, and the staples that hold him together. Sculpt units, except inside shapes.py.

Cloth that lies on him is an offset of his own skin, smoothed so that it spans the hollows, and torn along its edges;
cloth that hangs is a sheet on the skirt joints; hard things are rigid and ride on the skin under them.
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
    def __init__(self, P, I, p, f, W):
        self.P, self.p, self.f, self.W = P, p, f, W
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


def collar(q):
    x, y, z = q.T
    a = np.arctan2(x, z + .01)
    front = z > .02
    low = np.where(front, .246, .252) + .010 * np.cos(2 * a)
    e = 1 - (x / .176) ** 2 - (np.maximum(.350 - y, 0) / (.350 - low)) ** 2
    return np.minimum(e * .06 + .013 * wave(a * 5.2, 3), .420 - y)


def apron(q):
    x, y, z = q.T
    ax = np.abs(x + .006)
    wide = np.interp(y, [-.03, .02, .06, .10, .15, .21], [.30, .30, .150, .112, .088, .078])
    top = .206 - .020 * (1 - (ax / .08) ** 2) - .012 * step(-.01, .05, x) * step(.07, .03, x)
    bib = np.minimum(np.minimum(wide - ax, top - y) + .006 * wave(y * 46 + np.sign(x) * 3, 5) * (z > 0), np.where(z > .015, .05, (z - .0) * 1.0 + .3 * step(.055, .035, y)))
    band = .046 + .009 * wave(np.arctan2(x, z) * 5.5, 9) - y
    # what is left of a strap across his back
    d = np.array([-.13, -.105]) / np.hypot(.13, .105)
    t = (x + .005) * d[0] + (y - .150) * d[1]
    tail = np.where(z < 0, np.minimum(.015 * step(-.01, .05, t) + .005 * wave(t * 60, 12) - np.abs((x + .005) * d[1] - (y - .150) * d[0]), np.minimum(t, .17 - t)), -1)
    return np.minimum(np.maximum(np.maximum(bib, band), tail), y + .035)


def shin(q):
    x, y, z = q.T
    a = np.arctan2(np.abs(x) - .12, z + .07) * 3.1 + (x > 0) * 5
    return np.minimum(-.302 + .012 * wave(a, 15) - y, y + .446 - .012 * wave(a, 17) - .10 * np.maximum(z + .02, 0))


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
        f, b = step(62, 36, np.abs(a)), step(118, 144, np.abs(a))
        side = 1 - f - b
        for s, w in (("f", f), ("b", b), ("l", side * (a > 0)), ("r", side * (a < 0))):
            line = rig.SHEETS[s]
            ys = [.012] + [p[1] for p in line]
            names = ["pelvis"] + [f"skirt_{s}{k + 1}" for k in range(len(line))]
            t = np.interp(-y - .022, [-v for v in ys], np.arange(len(ys)))         # a joint takes hold a little below itself
            for k, n in enumerate(names):
                W[:, rig.INDEX[n]] += w * np.clip(1 - np.abs(t - k), 0, 1)
        # what lies on a thigh goes with the thigh; the tongues between them hang free
        go = lap * step(8, 34, np.abs(a)) * step(180, 158, np.abs(a)) * step(-.030, -.105, np.asarray(y))
        W *= (1 - go)[:, None]
        W[:, rig.INDEX["thigh_l"]] += go * (a > 0)
        W[:, rig.INDEX["thigh_r"]] += go * (a <= 0)
        return W


def sheet(own, hips, a0, a1, long, off, seed, folds=.007, cols=40, rows=16, holes=0, top=.012, lap=.62):
    """A hanging cloth between two angles; long(a): its lowest point. Two faces and an edge."""
    s, t = np.meshgrid(np.linspace(0, 1, cols), np.linspace(0, 1, rows), indexing="ij")
    whole = a1 - a0 > 6.2
    a = a0 + (a1 - a0) * s
    end = long(a[:, 0])[:, None]
    y = top + (end - top) * t ** .92
    fold = np.sin(a * 11 + 2.2 * wave(a * 2, seed)) + .5 * np.sin(a * 23 + seed)
    r = off + folds * fold * step(0, .55, t) + .012 * t * t + .003 * wave(a * 8 + t * 4, seed + 1)
    V = hips.point(a.ravel(), y.ravel(), r.ravel())
    n = rows
    F = []
    rng = np.random.default_rng(seed)
    gone = [(rng.uniform(.15, .85), rng.uniform(.55, .88), rng.uniform(.012, .03), rng.uniform(.03, .06)) for _ in range(holes)]
    for i in range(cols - 1):
        for j in range(rows - 1):
            u, v = (i + .5) / (cols - 1), (j + .5) / (rows - 1)
            if any(((u - p) / ru) ** 2 + ((v - q) / rv) ** 2 < 1 for p, q, ru, rv in gone):
                continue
            k = i * n + j
            quad = [[k, k + 1, k + n], [k + 1, k + n + 1, k + n]] if (i + j) % 2 else [[k, k + 1, k + n + 1], [k, k + n + 1, k + n]]
            F += quad
    F = np.array(F)
    if whole:
        F = np.where(F >= (cols - 1) * n, F - (cols - 1) * n, F)
    W = hips.weights(a.ravel(), y.ravel(), lap)
    up = step(-.050, -.005, V[:, 1])[:, None]              # its hem at the belt bends with his belly
    W = W * (1 - up) + own.weigh(V, own.arm < .1, 24) * up
    N = normals(V, F)
    if ((V - [0, 0, MID[2]]) * N * [1, 0, 1]).sum() < 0:
        F, N = F[:, ::-1], -N
    m, th = len(V), .0028
    V2, F2 = np.concatenate([V, V - N * th]), np.concatenate([F, F[:, ::-1] + m])
    W = np.concatenate([W, W])
    e = np.concatenate([F[:, [0, 1]], F[:, [1, 2]], F[:, [2, 0]]])
    key = np.sort(e, 1) @ np.array([1 << 32, 1])
    _, first, c = np.unique(key, return_index=True, return_counts=True)
    e = e[first[c == 1]]
    k = len(V2)
    V2 = np.concatenate([V2, V2[e[:, 0]], V2[e[:, 1]], V2[e[:, 0] + m], V2[e[:, 1] + m]])
    W = np.concatenate([W, W[e[:, 0]], W[e[:, 1]], W[e[:, 0]], W[e[:, 1]]])
    q = np.arange(len(e))
    p0, p1, p2, p3 = (k + q + j * len(e) for j in range(4))
    F2 = np.concatenate([F2, np.stack([p1, p0, p2], 1), np.stack([p1, p2, p3], 1)])
    u, inv = np.unique(F2, return_inverse=True)
    return V2[u], inv.reshape(-1, 3), W[u], "cloth", V2[u][:, 1] * rig.SCALE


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
    fine = np.stack([np.interp(np.linspace(0, s[-1], max(12, int(s[-1] / .004))), s, path[:, k]) for k in range(3)], 1)
    line, n = own.snap(fine, off)
    s = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))])
    out = []
    for c in np.arange(gap * .6, s[-1], gap):
        i = min(int(np.searchsorted(s, c)), len(line) - 2)
        i = max(i, 1)
        t = S.unit(line[i + 1] - line[i - 1])
        across = S.unit(S.unit(np.cross(n[i], t)) + t * rng.uniform(-.35, .35))
        h = half * rng.uniform(.75, 1.2)
        q, m = own.snap(line[i] + across * np.array([-1, -.92, 0, .92, 1])[:, None] * h, 0)
        q += m * np.array([-.0025, .0016, .0030, .0016, -.0025])[:, None]
        out.append((*S.tube(q, r, 4), line[i]))
    return line, out


# seams, as rough points near his skin
SEAMS = [
    ([(0, .262, -.13), (0, .20, -.13), (.002, .12, -.13), (0, .05, -.11)], .0165, .0085),                          # the spine
    ([(-.075, .235, -.13), (-.085, .19, -.13), (-.075, .15, -.12)], .017, .008), ([(.085, .23, -.13), (.098, .17, -.13), (.075, .10, -.11), (.055, .055, -.10)], .017, .008),
    ([(-.150, .325, .03), (-.125, .285, .10), (-.098, .235, .11), (-.105, .19, .11)], .0165, .0090),              # his right breast
    ([(.185, .345, .0), (.155, .305, .08), (.135, .265, .09), (.118, .225, .11)], .0165, .0095),                   # his left shoulder
    ([(.205, .315, .06), (.232, .27, .05), (.252, .235, .03)], .018, .008),
    ([(-.078, .16, .12), (-.100, .12, .10), (-.112, .075, .08)], .018, .007), ([(.118, .175, .08), (.112, .125, .08)], .017, .007),
    ([(.070, -.115, .08), (.10, -.15, .08), (.125, -.185, .05)], .017, .009), ([(-.055, -.125, .08), (-.095, -.15, .08), (-.13, -.165, .04)], .017, .009),
    ([(.150, .10, .075), (.166, .06, .085), (.180, .02, .08)], .016, .0065),                                        # the arm that is not his
    ([(.13, -.27, -.13), (.115, -.30, -.13)], .016, .007),
]
RINGS = [("upperarm_l", .66, (.012, .004), .0165, .0090), ("upperarm_t", .16, (.004, .010), .0145, .0085), ("lowerarm_t", .80, (.0, .006), .014, .006), ("upperarm_r", .93, (.01, 0), .018, .008)]


def dress(own, cut):
    rng = np.random.default_rng(7)
    out, seams = [], []
    trunk = own.arm < .35
    rs = rig.SCALE

    # ---- cloth on the skin
    wrap = own.soft(.0055, .010)
    out.append(shell(own, cut, wrap, lambda q: np.minimum(apron(q), chest(own, q) * .1), "leather", .0110, trunk, .0045, 2))
    out.append(shell(own, cut, own.soft(.0095, .011, own.bust), lambda q: np.minimum(collar(q), .03), "hood", .0105, own.arm < .75, .0055, 4, .010))
    out.append(shell(own, cut, own.soft(.0050, .005), lambda q: np.minimum(shin(q), .12 - np.abs(np.abs(q[:, 0]) - .12)), "cloth", .0110, None, .0042, 6))

    # ---- the skirt: a short one all round, a long tongue before and behind
    hips = Hips(own)
    deg = np.radians
    ragged = lambda at, amp, f, s: lambda a: at(a) + amp * wave(a * f, s, 1.3)  # noqa: E731
    out.append(sheet(own, hips, -np.pi, np.pi, ragged(lambda a: -.150 - .020 * np.abs(np.sin(a)), .030, 7.5, 21), .0075, 3, .0055, 121, 10))
    out.append(sheet(own, hips, deg(-31), deg(27), ragged(lambda a: -.300 + .105 * np.abs((a + .03) / .52) ** 1.6, .034, 15, 23), .0150, 5, .0050, 35, 17, holes=3))
    out.append(sheet(own, hips, deg(180 - 36), deg(180 + 36), ragged(lambda a: -.272 + .080 * np.abs((a - np.pi) / .62) ** 1.6, .036, 13, 25), .0140, 8, .0055, 35, 16, holes=4))
    out.append(sheet(own, hips, deg(52), deg(104), ragged(lambda a: -.185 + 0 * a, .022, 12, 27), .0125, 11, .0045, 21, 11, holes=1))
    out.append(sheet(own, hips, deg(-112), deg(-58), ragged(lambda a: -.180 + 0 * a, .022, 12, 29), .0125, 13, .0045, 21, 11, holes=1))

    # ---- belt: two turns of rope and a chain
    a = np.linspace(-np.pi, np.pi, 72, endpoint=False)
    for k, (y, tilt, ph) in enumerate(((.020, .004, .4), (.006, .006, 2.0))):
        out.append(cord(own, hips.point(a, y + tilt * np.sin(a + ph), .0185 + .001 * np.sin(a * 5)), .0068, "rope", 7, ring=True, only=own.arm < .1))
    line = hips.point(a, -.012 - .020 * np.cos(a - .5) - .008 * np.cos(2 * a), .0245)
    v, f, al = S.chain(np.concatenate([line, line[:1]]) * rs, .062, .0062)
    out.append((v / rs, f, own.weigh(np.repeat(v.reshape(-1, 60, 3).mean(1), 60, 0) / rs, own.arm < .1, 24), "iron", al))

    def hang(deg_, y, made, kind, off=.026, cordlen=0.0):
        """Something on a cord from the belt; it swings with the cloth behind it."""
        a = np.radians([deg_])
        top = hips.point(a, np.array([y]), off)[0]
        w = hips.weights(a, np.array([-.070]))[0]
        face = np.array([np.sin(a[0]), 0, np.cos(a[0])])
        low = top - [0, cordlen, 0]
        if cordlen:
            out.append(cord(own, [top + [0, .008, 0] - face * .006, top, low - [0, .002, 0]], .0022, "rope", 5, weights=w))
        for m, kd in (made(face) if kind is None else [(made(face), kind)]):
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
    c = hips.point(np.radians([88.0]), np.array([-.045]), .034)[0]
    g = np.stack(np.meshgrid(np.linspace(0, np.pi, 11), np.linspace(0, 2 * np.pi, 16, endpoint=False), indexing="ij"), -1).reshape(-1, 2)
    ball = np.stack([np.sin(g[:, 0]) * np.cos(g[:, 1]), np.cos(g[:, 0]), np.sin(g[:, 0]) * np.sin(g[:, 1])], 1)
    ball *= (1 + .10 * wave(g[:, 1] * 2.5, 3) * np.sin(g[:, 0]) - .30 * step(.35, .85, ball[:, 1]))[:, None]
    bf = []
    for i in range(10):
        for j in range(16):
            p, q = i * 16 + j, i * 16 + (j + 1) % 16
            bf += [[p, q, q + 16], [p, q + 16, p + 16]]
    v = c + ball * [.026, .036, .034]
    out.append((v, S.outward(v, np.array(bf)), np.repeat(hips.weights(np.array([np.radians(88.)]), np.array([-.05])), len(v), 0), "leather", v[:, 1] * rs))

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
    a = np.linspace(-np.pi, np.pi, 40, endpoint=False)
    over = own.soft(.0095, .011, own.bust)
    ys = np.arange(.400, .250, -.002)
    for k in (0, 1):                                         # where the sack goes into the collar
        d = np.stack([np.sin(a), 0 * a, np.cos(a)], 1)
        t = np.arange(.02, .13, .0015)
        q = (np.stack([0 * ys, ys, .030 + 0 * ys], 1)[None, :, None] + d[:, None, None] * t[None, None, :, None]).reshape(-1, 3)
        r = t[np.argmax(hood.field(q, False).reshape(40, len(ys), -1) > 0, 2)]
        on = np.stack([0 * ys, ys, .030 + 0 * ys], 1)[None] + d[:, None] * r[..., None]
        i = np.maximum(np.argmax(own.at(on.reshape(-1, 3), over).reshape(40, -1) < .002, 1) - 1 - 4 * k, 0)
        ringp = on[np.arange(40), i] + d * (.0042 - .0008 * k) + [0, .002, 0]
        ringp = ndimage.gaussian_filter1d(ringp, 1.6, axis=0, mode="wrap")
        out.append(cord(own, ringp, .0052, "rope", 6, own.arm < .3, ring=True))
        if k == 0:
            neck = ringp
    for d, L, kind in ((-46, .13, 0), (-30, .10, 1), (-15, .12, 0), (0, .165, 1), (14, .10, 0), (29, .13, 0), (44, .10, 1)):
        i = int(np.argmin(np.abs(np.degrees(a) - d)))
        way = np.array([np.sin(np.radians(d * .8)), 0, np.cos(np.radians(d * .8))])
        lie = [np.array([0, y, .02]) + way * np.arange(.02, .2, .001)[np.argmax(own.at(np.array([0, y, .02]) + way * np.arange(.02, .2, .001)[:, None], over) > .0035 + .15 * (.272 - y))] for y in (.272, .232)]
        top, lay = lie[0], lie[1] - lie[0]
        w = own.weigh(top[None] * [1, 1, .8], own.arm < .3)[0]
        m = S.bone(zero, S.unit(lay) * L, .0085) if kind else S.spike(zero, S.unit(lay) * L, .0115, (.012, 0, .012), 7, 8)
        out.append(hard(own, m, top + S.unit(lay) * .010, "bone", weights=w))
        out.append(cord(own, [neck[i], neck[i] * .45 + top * .55 + way * .004, top, top + S.unit(lay) * .014], .0024, "rope", 5, weights=w))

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
        out.append(cord(own, round_limb(own, A, B, s, .0045, 26, (.016, .006)), .0085, "leather", 6, None, .42, (0, 1, 0), True))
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
        for s0, s1, ph in ((.38, .86, 0), (.80, .42, 1.6)):
            out.append(cord(own, round_limb(own, A, B, np.linspace(s0, s1, 44), .0088, 44, (.0, .010), 1.8, ph), .0027, "rope", 5))

    # ---- staples
    for pts, gap, half in SEAMS:
        line, st = staples(own, pts, gap, half, .0015, rng)
        seams.append(line)
        out += [(v, f_, own.rigid(c, len(v)), "wire", a_ * rs) for v, f_, a_, c in st if collar(c[None])[0] < -.004]
    for name, s, tilt, gap, half in RINGS:
        A, B = limb(name)
        ring = round_limb(own, A, B, s, .0, 30, tilt)
        line, st = staples(own, np.concatenate([ring, ring[:1]]), gap, half, .0015, rng)
        seams.append(line)
        out += [(v, f_, own.rigid(c, len(v)), "wire", a_ * rs) for v, f_, a_, c in st]
    rig.OUT.mkdir(parents=True, exist_ok=True)
    np.savez(rig.OUT / "seams.npz", **{f"s{k}": v for k, v in enumerate(seams)})
    return out


def covered(own, q):
    """> 0 where cloth hides the skin for good."""
    return np.minimum(np.maximum(np.maximum(collar(q), apron(q)) - .022, 0) * (chest(own, q) > .45), 1) + np.maximum(shin(q) - .022, 0) * (np.abs(q[:, 1] + .37) < .1)
