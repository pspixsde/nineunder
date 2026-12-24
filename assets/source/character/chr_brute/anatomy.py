"""Step 2: the raw sculpt -> the flesh he is made of (build/brute/anatomy.npz): one closed skin again, with hands and
toes of its own (hands.py), the hole in his back closed, the graft parted from the arm beside it, and every suture
cut into it: a furrow between two swollen lips, drawn in where a stitch bites.

  python anatomy.py          load() makes it when it is missing or older than what it is made of"""
import hashlib
from concurrent.futures import ThreadPoolExecutor

import numpy as np
from scipy import ndimage
from scipy.spatial import cKDTree
from skimage import measure

import hands
import rig
import sculpt_file
import shapes as S

CELL = .0014
BAND = .0085
blend, step = hands.blend, hands.step


def normals(P, F):
    g = np.cross(P[F[:, 1]] - P[F[:, 0]], P[F[:, 2]] - P[F[:, 0]])
    n = np.zeros((len(P), 3))
    for k in range(3):
        for a in range(3):
            n[:, a] += np.bincount(F[:, k], g[:, a], len(P))
    return S.unit(n)


def beside(y, z, s):
    """x (outwards) of the gap between an arm and the trunk, graft included, below the armpit."""
    if s == "r":
        return np.interp(y, [.10, .15, .18], [.166, .161, .153])
    return np.interp(y, [-.06, -.03, 0, .04, .06, .08, .10, .12, .15, .18], [.2455, .262, .247, .228, .214, .199, .187, .177, .164, .154]) + np.interp(y, [.10, .13, .155, .17], [.004, .012, .016, .0]) * np.exp(-((z - .022) / .022) ** 2)


class Skin:
    """Signed distance to a triangle skin, from its points and normals."""

    def __init__(self, P, F):
        self.P, self.N, self.tree = P, normals(P, F), cKDTree(P)

    def __call__(self, q, k=6):
        out = np.empty(len(q), "f4")
        for a in range(0, len(q), 400_000):
            p = q[a:a + 400_000]
            d, i = self.tree.query(p, k=np.arange(1, k + 1), workers=2)
            w = 1 / (d + 6e-4) ** 2
            out[a:a + 400_000] = (np.einsum("tkc,tkc->tk", p[:, None] - self.P[i], self.N[i]) * w).sum(1) / w.sum(1)
        return out


# ---- what the Crafter did -----------------------------------------------------------------------------------
# seams, as rough points near his skin: (points, gap between stitches, half a stitch's length)
SEAMS = [
    ([(0, .262, -.13), (0, .20, -.13), (.002, .12, -.13), (0, .05, -.11)], .0165, .0085),                          # the spine
    ([(-.075, .235, -.13), (-.085, .19, -.13), (-.075, .15, -.12)], .017, .008), ([(.085, .23, -.13), (.098, .17, -.13), (.075, .10, -.11), (.055, .055, -.10)], .017, .008),
    ([(-.150, .325, .03), (-.125, .285, .10), (-.098, .235, .11), (-.105, .19, .11)], .0165, .0090),              # his right breast
    ([(.185, .345, .0), (.155, .305, .08), (.135, .265, .09), (.118, .225, .11)], .0165, .0095),                   # his left shoulder
    ([(.205, .315, .06), (.232, .27, .05), (.252, .235, .03)], .018, .008),
    ([(-.078, .16, .12), (-.100, .12, .10), (-.112, .075, .08)], .018, .007), ([(.118, .175, .08), (.112, .125, .08)], .017, .007),
    ([(.070, -.115, .08), (.10, -.15, .08), (.125, -.185, .05)], .017, .009), ([(-.055, -.125, .08), (-.095, -.15, .08), (-.13, -.165, .04)], .017, .009),
    ([(.13, -.27, -.13), (.115, -.30, -.13)], .016, .007),
]
# and right round a limb: where one man ends and the next begins. (bone, how far down it, how it leans, gap, half)
RINGS = [("upperarm_l", .66, (.012, .004), .0165, .0090), ("lowerarm_t", .80, (.0, .006), .014, .006), ("upperarm_r", .93, (.01, 0), .018, .008),
         ("lowerarm_l", .955, (.006, -.004), .0135, .0070), ("thigh_l", .60, (.010, .012), .0175, .0090), ("calf_r", .30, (.008, .006), .016, .008)]
# the socket of the third arm, sewn into his ribs: a loop round its root
SOCKET = np.array([(.126, .166, .030), (.142, .163, .006), (.140, .140, -.014), (.134, .108, -.010), (.134, .083, .010), (.136, .078, .034), (.128, .092, .056), (.116, .124, .066), (.114, .152, .055)])


def limb(n):
    """Its joint and the next one."""
    kids = {"upperarm": "lowerarm", "lowerarm": "hand", "thigh": "calf", "calf": "foot"}
    return rig.SCULPT[rig.INDEX[n]], rig.SCULPT[rig.INDEX[kids[n[:-2]] + n[-2:]]]


def cast(own, o, d, off, far):
    """From points inside him outwards: where he ends, plus off."""
    t = np.arange(0, far, .0015)
    s = own((o[:, None] + d[:, None] * t[None, :, None]).reshape(-1, 3), 3).reshape(len(o), -1)
    return o + d * t[np.argmax(s > off, 1)][:, None]


def ring(own, name, s, tilt, n=60):
    a, b = limb(name)
    f = S.frame(b - a, (0, 0, 1))
    w = np.arange(n) / n * 2 * np.pi
    d = np.cos(w)[:, None] * f[1] + np.sin(w)[:, None] * f[0]
    wob = .0022 * np.sin(3 * w + 5 * s) + .0016 * np.sin(5 * w + 1)
    o = a + (b - a) * s + f[2] * (np.cos(w) * tilt[0] + np.sin(w) * tilt[1] + wob)[:, None]
    p = cast(own, o, d, 0, .11)
    return ndimage.gaussian_filter1d(np.concatenate([p, p[:1]]), 1.0, axis=0, mode="wrap")


def even(p, gap=.0015):
    """The same path, a point every gap."""
    s = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))])
    t = np.linspace(0, s[-1], max(8, int(s[-1] / gap)))
    return np.stack([np.interp(t, s, p[:, k]) for k in range(3)], 1)


def lines(own):
    """Every suture as a fine path on the skin: [(points, gap, half)]."""
    out = []
    rng = np.random.default_rng(12)
    paths = [(np.array(p, float), g, h) for p, g, h in SEAMS] + [(ring(own, n, s, t), g, h) for n, s, t, g, h in RINGS]
    loop = np.concatenate([SOCKET, SOCKET[:2]])
    from scipy.interpolate import CubicSpline
    paths.append((CubicSpline(np.arange(len(SOCKET) + 1), np.concatenate([SOCKET, SOCKET[:1]]), bc_type="periodic")(np.linspace(0, len(SOCKET), 90)), .0150, .0080))
    del loop
    for p, g, h in paths:
        q = even(p)
        if len(p) < 10:                                       # an unsteady hand
            q = q + ndimage.gaussian_filter1d(rng.normal(0, 1, q.shape), 7, axis=0) * .0075
        for _ in range(5):
            d, i = own.tree.query(q, k=8)
            n = S.unit(own.N[i].mean(1))
            q = q - n * ((q[:, None] - own.P[i]) * n[:, None]).sum(2).mean(1)[:, None]
        out.append((ndimage.gaussian_filter1d(q, 1.5, axis=0), g, h))
    return out


# ---- the skin -----------------------------------------------------------------------------------------------
def volume(own):
    lo = own.P.min(0) - .02
    lo[1] = rig.FLOOR - .02
    dim = np.ceil((own.P.max(0) + [.035, .02, .03] - lo) / CELL).astype(int)
    pts = np.concatenate([own.P] + [np.concatenate([hands.line(s, f) for f in hands.DIGITS]) for s in "lrt"])
    near = np.zeros(-(-dim // 5) + 1, bool)
    near[tuple(((own.P - lo) / (5 * CELL)).astype(int).T)] = True
    near = ndimage.binary_dilation(near, iterations=2)
    for s in "lrt":                                            # room for the new fingers
        w, _, m = hands.palm(s)
        for p in np.concatenate([even(np.array([w, b]), .006) for b in (*m, hands.line(s, "thumb")[1])]):
            a = ((p - lo) / (5 * CELL)).astype(int)
            near[tuple(slice(max(k - 5, 0), k + 6) for k in a)] = True
        for f in hands.DIGITS:
            for p in even(hands.line(s, f), .004):
                a = ((p - lo) / (5 * CELL)).astype(int)
                near[tuple(slice(max(k - 4, 0), k + 5) for k in a)] = True
    for s in "lr":
        for i in range(5):
            for p in hands.toe(i, s)[0]:
                a = ((p - lo) / (5 * CELL)).astype(int)
                near[tuple(slice(max(k - 4, 0), k + 5) for k in a)] = True
    del pts
    # far cells only need the right sign
    c = np.stack(np.meshgrid(*[np.arange(n) for n in near.shape], indexing="ij"), -1).reshape(-1, 3)
    sign = np.where(own((c + .5) * 5 * CELL + lo, 1) < 0, -BAND, BAND).reshape(near.shape).astype("f4")
    V = np.repeat(np.repeat(np.repeat(sign, 5, 0), 5, 1), 5, 2)[:dim[0], :dim[1], :dim[2]].copy()
    cells = c[near.ravel()]
    o = np.stack(np.meshgrid(*[np.arange(5)] * 3, indexing="ij"), -1).reshape(-1, 3)

    def fill(part):
        i = (part[:, None] * 5 + o).reshape(-1, 3)
        i = i[(i < dim).all(1)]
        V[tuple(i.T)] = np.clip(flesh(own, i * CELL + lo), -BAND, BAND)
    with ThreadPoolExecutor(6) as pool:
        list(pool.map(fill, np.array_split(cells, max(1, len(cells) // 2500))))
    return V, lo


def flesh(own, q):
    f = own(q).astype(float)
    x, y, z = q.T
    # the graft and the arm above it are two things
    for s, sx in (("l", 1), ("r", -1)):
        on = (y < .172) & (y > .05) & (sx * x > .12) & (sx * x < .22)
        if on.any():
            gap = .0022 * step(.172, .160, y[on]) - np.abs(sx * x[on] - beside(y[on], z[on], s)) * .9
            f[on] = np.maximum(f[on], gap)
    for s, sx in (("l", 1), ("r", -1), ("t", 1)):
        w, A, _ = hands.palm(s)
        r = hands.WHO[s]["r"]
        on = np.flatnonzero((np.abs(q - w - A[2] * r * 7) < r * np.array([11, 13, 11])).all(1) & ((x - beside(y, z, "l") + .02 > 0) if s == "l" else (x < .275) if s == "t" else True))
        if len(on) == 0:
            continue
        if s == "t":
            on = on[x[on] > .150 + .032 * step(.066, .046, z[on])]                    # not his thigh, which hangs beside it
        p = q[on]
        arm = S.unit(w - rig.SCULPT[rig.INDEX[f"lowerarm_{s}"]])
        t = (w - p) @ arm                                       # the forearm narrows to meet the wrist
        keep = np.maximum(f[on] + r * 1.9 * step(r * 5.5, -r * 1.0, t), -t - r * .5)
        f[on] = blend(keep, hands.field(p, s), r * 1.1)
        if s == "t":
            f[on] = np.minimum(f[on], hands.field(p, "l"))      # the thumb of the hand beside it
    for s, sx in (("l", 1), ("r", -1)):
        on = np.flatnonzero((y < -.425) & (z > -.035) & (sx * x > .08))
        if len(on):
            p = q[on]
            way = hands.WAY * [sx, 1, 1]
            i = np.array([hands.toe(k, s)[0][1] for k in range(5)])
            front = np.interp(sx * p[:, 0], np.sort(sx * i[:, 0]), (i @ way)[np.argsort(sx * i[:, 0])])
            f[on] = blend(np.maximum(f[on] + .021 * step(-.012, .018, p @ way - front), p @ way - front - .018), hands.toes(p, s), .0075)
            f[on] = np.maximum(f[on], rig.FLOOR - p[:, 1])
    return f


def close(V, lo, at, size, r):
    """Fills a hole or a slot narrower than r in one place."""
    a = np.maximum(((np.array(at) - size - lo) / CELL).astype(int), 0)
    b = ((np.array(at) + size - lo) / CELL).astype(int)
    box = tuple(slice(i, j) for i, j in zip(a, b))
    solid = V[box] < 0
    grown = ndimage.distance_transform_edt(~solid) * CELL < r
    shut = ndimage.distance_transform_edt(grown) * CELL - r             # inside: how deep
    c = np.stack(np.meshgrid(*[np.linspace(-1, 1, n) for n in solid.shape], indexing="ij"), -1)
    fade = step(1.0, .7, np.linalg.norm(c, axis=-1))
    V[box] = np.minimum(V[box], np.where(fade > 0, ndimage.gaussian_filter(-shut, 1.2) + (1 - fade) * .02, 9)).astype("f4")


def make():
    P, I, C = sculpt_file.load("body")
    own = Skin(P, I)
    V, lo = volume(own)
    close(V, lo, (-.130, .258, -.085), .042, .011)
    close(V, lo, (-.205, .240, -.030), .040, .008)
    for at, r in (((-.235, .254, .025), .009), ((-.122, .338, .010), .009), ((-.058, .213, -.100), .006)):
        close(V, lo, at, .030, r)
    air, _ = ndimage.label(V[::2, ::2, ::2] > 0)
    void = (air > 0) & (air != air[0, 0, 0])
    void = np.repeat(np.repeat(np.repeat(ndimage.binary_dilation(void, iterations=2), 2, 0), 2, 1), 2, 2)[:V.shape[0], :V.shape[1], :V.shape[2]]
    pad = [(0, a - b) for a, b in zip(V.shape, void.shape)]
    void = np.pad(void, pad)
    out = air[0, 0, 0]
    keep = np.repeat(np.repeat(np.repeat(ndimage.binary_dilation(air == out, iterations=3), 2, 0), 2, 1), 2, 2)[:V.shape[0], :V.shape[1], :V.shape[2]]
    V[void & ~np.pad(keep, pad)] = -BAND
    del air, void, keep
    p, f, _, _ = measure.marching_cubes(V, 0.0)
    del V
    p = p * CELL + lo
    g = np.cross(p[f[:, 1]] - p[f[:, 0]], p[f[:, 2]] - p[f[:, 0]])
    if np.einsum("ij,ij->", g, p[f].mean(1)) < 0:
        f = f[:, ::-1]
    # the largest piece only
    from scipy import sparse
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    _, lab = connected_components(coo_matrix((np.ones(len(f) * 2), (np.r_[f[:, 0], f[:, 1]], np.r_[f[:, 1], f[:, 2]])), shape=(len(p),) * 2))
    f = f[lab[f[:, 0]] == np.bincount(lab).argmax()]
    u, inv = np.unique(f, return_inverse=True)
    p, f = p[u], inv.reshape(-1, 3)

    # sutures: a furrow, lips that swell beside it, a pucker at every stitch
    skin = Skin(p, f)
    seams = lines(skin)
    N = skin.N
    push = np.zeros(len(p))
    for path, gap, half in seams:
        s = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(path, axis=0), axis=1))])
        d, i = cKDTree(path).query(p, distance_upper_bound=.024)
        on = np.flatnonzero(np.isfinite(d))
        n = S.unit(N[skin.tree.query(path)[1]])
        on = on[(N[on] * n[i[on]]).sum(1) > .2]
        dd, at = d[on], s[i[on]]
        fade = step(0, .012, at) * step(0, .012, s[-1] - at) if np.linalg.norm(path[0] - path[-1]) > .01 else 1
        bite = np.exp(-(((at - gap * .6 + gap / 2) % gap - gap / 2) / (gap * .22)) ** 2)
        lip = np.exp(-((dd - .0058) / .0030) ** 2)
        push[on] += fade * (.0012 * lip * (1 - .8 * bite) - .0036 * np.exp(-(dd / .0019) ** 2) - .0009 * bite * np.exp(-(dd / .0085) ** 2) + .0011 * np.exp(-(dd / .013) ** 2))
    e = np.concatenate([f[:, :2], f[:, 1:]])
    A = coo_matrix((np.ones(len(e) * 2, "f4"), (np.r_[e[:, 0], e[:, 1]], np.r_[e[:, 1], e[:, 0]])), shape=(len(p),) * 2).tocsr()
    A = sparse.diags(1 / np.asarray(A.sum(1)).ravel()).dot(A)
    for _ in range(3):
        push = A @ push
    p = p + N * push[:, None]
    c = np.empty((len(p), 3), "f4")
    for a in range(0, len(p), 400_000):
        c[a:a + 400_000] = C[own.tree.query(p[a:a + 400_000], workers=8)[1]]
    return p, f, c, seams


def load():
    """Points, triangles, colours, seams [(path, gap, half)]."""
    key = hashlib.md5(b"".join((sculpt_file.HERE / n).read_bytes() for n in ("sculpt_body.npz", "rig.py", "hands.py", "anatomy.py"))).hexdigest()
    kept = rig.OUT / "anatomy.npz"
    if kept.exists():
        z = np.load(kept)
        if str(z["key"]) == key:
            return z["P"], z["I"], z["C"], [(z[f"s{k}"], *z["how"][k]) for k in range(len(z["how"]))]
    P, I, C, seams = make()
    rig.OUT.mkdir(parents=True, exist_ok=True)
    np.savez(kept, key=key, P=P, I=I, C=C, how=np.array([(g, h) for _, g, h in seams]), **{f"s{k}": p for k, (p, _, _) in enumerate(seams)})
    return P, I, C, seams


if __name__ == "__main__":
    P, I, _, seams = load()
    print("anatomy", len(P), "points", len(I), "triangles", len(seams), "seams", P.min(0).round(3), P.max(0).round(3))
