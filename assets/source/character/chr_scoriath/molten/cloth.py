"""Scoriath's clothes: a leather belt with a stone buckle, plates over the hips and four sheets of torn cloth.

build(profile) returns pieces (vertices, triangles, material, weights, shade, burn) in sculpt units.
shade 0..1 darkens folds and undersides, burn 0..1 chars the hems. `profile(degrees)` is how far his
body reaches round the belt in every clip, so the belt never sinks into him.
"""
import numpy as np

import rig
from rig import INDEX, NAMES, SHEETS, on_sheet

RNG = np.random.default_rng(21)


def one(name, n):
    w = np.zeros((n, len(NAMES)))
    w[:, INDEX[name]] = 1
    return w


def wrap(profile, a, y, h):
    """A point `h` off the belt line at angle a (degrees) and height y."""
    r = profile(a) + h
    return np.stack([np.cos(np.radians(a)) * r, np.broadcast_to(y, np.shape(a)) * 1.0, np.sin(np.radians(a)) * r], -1)


def belt_y(a):
    return .052 - .007 * np.sin(np.radians(a))


def grid_faces(n, m, closed=False):
    """Quads of an n x m vertex grid as triangles; `closed` joins the last row to the first."""
    i, j = np.meshgrid(np.arange(n if closed else n - 1), np.arange(m - 1), indexing="ij")
    a, b = i * m + j, (i + 1) % n * m + j
    return np.concatenate([np.stack([a, b, a + 1], -1).reshape(-1, 3), np.stack([b, b + 1, a + 1], -1).reshape(-1, 3)])


def belt(profile, height=.036, lift=.004, thick=.0085, drop=0.0, tilt=0.0, n=72):
    """A strap with raised, stitched rims."""
    s = np.array([(-.6, -1.0), (.55, -1.0), (1.0, -.86), (.95, -.70), (.62, -.60), (.66, 0), (.62, .60), (.95, .70), (1.0, .86), (.55, 1.0), (-.6, 1.0)])
    dark = np.array([1, .5, .1, .25, .75, .25, .75, .25, .1, .5, 1])
    a = np.arange(n) / n * 360
    V, S = [], []
    worn = np.convolve(np.tile(RNG.standard_normal(n), 3), np.hanning(7) / 3.5, "same")[n:2 * n]
    for t, k in zip(a, worn):
        y = belt_y(t) + drop + tilt * np.cos(np.radians(t)) + .0012 * k
        V.append(wrap(profile, np.full(len(s), t), y + s[:, 1] * height / 2, lift + s[:, 0] * thick + .0006 * k))
        S.append(dark)
    f = grid_faces(n, len(s), True)
    return np.concatenate(V), f, np.concatenate(S)


def fringe(profile, n=110):
    """Torn cloth standing up behind the belt."""
    a = np.arange(n) / n * 360
    top = belt_y(a) + .018 + np.where(np.arange(n) % 2 == 0, .010, .002) * RNG.uniform(.5, 1.5, n)
    low = belt_y(a) - .004
    rows = [wrap(profile, a, low, .0045), wrap(profile, a, top, .0075), wrap(profile, a, top - .0015, .0045), wrap(profile, a, low, .0005)]
    v = np.stack(rows, 1).reshape(-1, 3)
    return v, grid_faces(n, 4, True), np.tile([.8, .15, .5, 1.0], n)


def slab(profile, mid, outline, height, ridge, thick=.006, lift=.010, flare=0.0):
    """A cut stone plate lying on the curve of his hips. outline: (across, y) points, counter-clockwise seen
    from outside; `ridge`: (across, y) of its raised centre line, top to bottom."""
    o, r = np.array(outline, float), np.array(ridge, float)
    c = r.mean(0)
    k = len(o)
    inner = c + (o - c) * .80
    top = o[:, 1].max()

    def put(q, h):
        base = float(profile(mid))
        a = mid - np.degrees(q[:, 0] / (base + lift))    # seen from outside, right is a smaller angle
        h = np.asarray(h) + flare * (top - q[:, 1])
        return wrap(lambda t: np.full(np.shape(t), base) * .55 + .45 * profile(t), a, q[:, 1], lift + h)
    V = np.concatenate([put(o, np.full(k, -thick * .6)), put(o, np.full(k, thick * .35)), put(inner, np.full(k, thick)),
                        put(r, np.full(len(r), thick + height))])
    F = []
    for i in range(k):
        j = (i + 1) % k
        F += [[i, j, i + k], [j, j + k, i + k], [i + k, j + k, i + 2 * k], [j + k, j + 2 * k, i + 2 * k]]
    # from the inner outline to the ridge: each edge goes to the nearest ridge point
    near = np.abs(inner[:, None, 1] - r[None, :, 1]).argmin(1)
    for i in range(k):
        j = (i + 1) % k
        a, b = near[i], near[j]
        F.append([i + 2 * k, j + 2 * k, 3 * k + a])
        step = 1 if b > a else -1
        for q in range(a, b, step):
            F.append([j + 2 * k, 3 * k + q + step, 3 * k + q])
    F += [[0, i + 1, i] for i in range(1, k - 1)]  # the back
    shade = np.r_[np.full(k, .9), np.full(k, .05), np.full(k, .35), np.full(len(r), .0)]
    return V, np.array(F), shade


def hem(sheet, u):
    """How much of its full length the cloth has left at u: torn into tongues."""
    side = {"f": .30, "b": .36, "l": .22, "r": .22}[sheet]
    base = 1 - side * np.abs(2 * u - 1) ** 1.3
    n = {"f": 6, "b": 9, "l": 7, "r": 7}[sheet]
    at = np.sort((np.arange(n) + RNG.uniform(.25, .75, n)) / n)
    tear = np.zeros_like(u)
    for t in at:                          # V-shaped tears
        tear = np.maximum(tear, RNG.uniform(.07, .24) * np.clip(1 - np.abs(u - t) / RNG.uniform(.030, .055), 0, 1))
    saw = np.interp(u * 38, np.arange(39), RNG.uniform(0, .055, 39))
    return np.clip(base - tear - saw, .3, 1)


def sheet(name, nu, nv):
    _, half, cols, rows, length, (rx, rz), _ = SHEETS[name]
    u = np.linspace(0, 1, nu)
    left = hem(name, u)
    v = np.linspace(0, 1, nv)[None, :] ** .9 * left[:, None]
    # frayed sides
    fray = .012 * np.interp(v, np.linspace(0, 1, 14), RNG.uniform(-1, 1, 14))
    U = np.broadcast_to(u[:, None], v.shape) + fray * (np.abs(2 * u[:, None] - 1) ** 8)
    folds = {"f": 5, "b": 8, "l": 5, "r": 5}[name]
    ph = RNG.uniform(0, 6.28, 3)
    wave = .5 + .5 * np.sin(2 * np.pi * folds * U + ph[0] + .8 * np.sin(3 * v + ph[1]) + .7 * np.sin(2 * np.pi * U * 1.7 + ph[2]))
    deep = .0045 + .0100 * v / v.max()
    P = on_sheet(name, U, v)
    out = P * [1, 0, 1]
    out /= np.linalg.norm(out, axis=-1, keepdims=True)
    face = P + out * (deep * wave + .0022)[..., None]
    back = P + out * (deep * wave - .0022)[..., None]
    n = nu * nv
    V = np.concatenate([face.reshape(-1, 3), back.reshape(-1, 3)])
    f = grid_faces(nu, nv)
    rim = np.r_[np.arange(nv), (np.arange(1, nu) + 1) * nv - 1, (nu - 1) * nv + np.arange(nv - 2, -1, -1), np.arange(nu - 2, 0, -1) * nv]
    a, b = rim, np.roll(rim, -1)
    F = np.concatenate([f, f[:, ::-1] + n, np.stack([a, b, a + n], 1)[:, ::-1], np.stack([b, b + n, a + n], 1)[:, ::-1]])
    # weights: bilinear between the four joints around a point
    x, y = np.clip(U, 0, 1).reshape(-1) * (cols - 1), np.clip(v, 0, 1).reshape(-1) * rows
    c, r = np.minimum(x.astype(int), cols - 2), np.minimum(y.astype(int), rows - 1)
    W = np.zeros((n, len(NAMES)))
    for dc in (0, 1):
        for dr in (0, 1):
            j = np.array([INDEX[f"skirt_{name}{q}_{k}"] for q, k in zip(c + dc, r + dr)])
            W[np.arange(n), j] += np.abs(1 - dc - (x - c)) * np.abs(1 - dr - (y - r))
    shade = np.clip((1 - wave) * .85 + .45 * np.clip(1 - v / .10, 0, 1), 0, 1).reshape(-1)
    burn = np.clip(1 - (left[:, None] - v) / .13, 0, 1).reshape(-1)
    return V, F, np.concatenate([W, W]), np.r_[shade, np.maximum(shade, .75)], np.r_[burn, burn]


def outward(v, f, inside):
    """Orients a strip of triangles so it faces away from `inside` (a point or one per triangle)."""
    a, b, c = v[f[:, 0]], v[f[:, 1]], v[f[:, 2]]
    s = (np.cross(b - a, c - a) * ((a + b + c) / 3 - inside)).sum()
    return f if s > 0 else f[:, ::-1]


def tidy(v, f):
    a, b, c = v[f[:, 0]], v[f[:, 1]], v[f[:, 2]]
    return f[np.linalg.norm(np.cross(b - a, c - a), axis=1) > 1e-10]


def build(profile, material):
    """`material`: ids for "leather", "cloth", "stone"."""
    out = []

    def add(v, f, mat, w, shade, burn=None):
        out.append((v, tidy(v, f), material[mat], w, shade, np.zeros(len(v)) if burn is None else burn))

    def rigid(piece, mat, joint="pelvis", centre=True):
        v, f, s = piece
        if centre is True:
            f = outward(v, f, np.array([0, v[:, 1].mean(), 0]))
        add(v, f, mat, one(joint, len(v)), s)

    rigid(belt(profile), "leather")
    rigid(belt(profile, height=.017, lift=.0085, thick=.006, drop=-.010, tilt=.010), "leather")
    rigid(fringe(profile), "cloth")
    # the buckle: a cut shield, and a smaller point hanging under it
    buckle = [(0, .092), (-.016, .076), (-.043, .080), (-.037, .056), (-.050, .034), (-.027, .012), (0, -.016)]
    mirror = [(-x, y) for x, y in buckle[1:-1]]
    rigid(slab(profile, 90, buckle + mirror[::-1], .0075, [(0, .080), (0, .050), (0, .004)], .009, .015), "stone")
    drop = [(0, .010), (-.024, .016), (-.030, -.010), (-.017, -.034), (0, -.062)]
    mirror = [(-x, y) for x, y in drop[1:-1]]
    rigid(slab(profile, 90, drop + mirror[::-1], .0055, [(0, .004), (0, -.020), (0, -.050)], .006, .011, .10), "stone")
    gem = [(0, .078), (-.017, .054), (0, .026), (.017, .054)]
    for a in (38, 142, 270, 218, 322):
        k = 1.35 if a == 270 else 1.0
        rigid(slab(profile, a, [(x * k, .052 + (y - .052) * k) for x, y in gem], .005, [(0, .060), (0, .044)], .006, .013), "stone")
    # hip plates, two a side
    for s, mid in (("l", 0), ("r", 180)):
        up = [(-.040, .052), (-.058, .020), (-.050, -.018), (-.020, -.040), (.004, -.052), (.030, -.036), (.054, -.012), (.056, .024), (.038, .054), (0, .062)]
        low = [(-.046, -.018), (-.056, -.048), (-.044, -.080), (-.014, -.098), (.006, -.118), (.026, -.094), (.050, -.072), (.054, -.042), (.042, -.014), (0, -.006)]
        if s == "r":
            up, low = ([(-x, y) for x, y in q][::-1] for q in (up, low))
        rigid(slab(profile, mid, up, .0085, [(0, .046), (0, .008), (0, -.036)], .008, .034, .26), "stone", f"tasset_{s}1")
        rigid(slab(profile, mid, low, .0075, [(0, -.018), (0, -.056), (0, -.100)], .007, .050, .30), "stone", f"tasset_{s}2")
    for name, nu, nv in (("f", 46, 16), ("b", 64, 16), ("l", 48, 11), ("r", 48, 11)):
        v, f, w, shade, burn = sheet(name, nu, nv)
        half = len(v) // 2
        g = f[(f < half).all(1)]
        if (outward(v, g, np.array([0, -.1, 0])) != g).any():
            f = f[:, ::-1]
        add(v, f, "cloth", w, shade, burn)
    return out
