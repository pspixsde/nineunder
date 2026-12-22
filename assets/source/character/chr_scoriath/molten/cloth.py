"""Scoriath's clothes: a leather belt with a stone buckle, plates over the hips and four sheets of torn cloth.

build(profile) returns pieces (vertices, triangles, material, weights, shade, burn) in sculpt units.
shade 0..1 darkens folds and undersides, burn 0..1 chars the hems. `profile(degrees)` is how far his
body reaches round the belt in every clip, so the belt never sinks into him.
"""
import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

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
    bite = [np.clip(lattice(np.arange(n) * 72 / n * .9, int(q)) * 2.4 - 1.1, 0, 1) for q in RNG.integers(1, 9999, 2)]  # nicks
    for t, k, low, high in zip(a, worn, *bite):
        y = belt_y(t) + drop + tilt * np.cos(np.radians(t)) + .0012 * k
        V.append(wrap(profile, np.full(len(s), t), y + s[:, 1] * (1 - .42 * np.where(s[:, 1] < 0, low, high)) * height / 2,
                      lift + s[:, 0] * thick * (1 - .5 * np.maximum(low, high)) + .0011 * k))
        S.append(dark)
    f = grid_faces(n, len(s), True)
    return np.concatenate(V), f, np.concatenate(S)


def fringe(profile, n=168):
    """What is left of the cloth folded over the belt: a crumpled roll, torn to nothing in places."""
    a = np.arange(n) / n * 360
    stand = .010 + .010 * lattice(a * .055, 71) + .006 * lattice(a * .16, 72) + .0045 * lattice(a * .47, 73)
    top = belt_y(a) + .016 + np.clip(stand, -.004, .024)
    low = belt_y(a) - .004
    flop = .006 + .005 * lattice(a * .09, 74) + .002 * lattice(a * .4, 75)
    rows = [wrap(profile, a, low, .0045), wrap(profile, a, (low + top) / 2, .0050 + .6 * flop), wrap(profile, a, top, .0030 + flop),
            wrap(profile, a, top - .0015, .0010 + flop), wrap(profile, a, low, .0005)]
    v = np.stack(rows, 1).reshape(-1, 3)
    return v, grid_faces(n, 5, True), np.tile([.8, .25, .10, .5, 1.0], n)


def chipped(outline, seed, deep=.0045):
    """A cut stone's outline after a long fall: corners gone, bites out of its edges."""
    rng = np.random.default_rng(seed)
    o = np.array(outline, float)
    c, out = o.mean(0), []
    for p, q in zip(o, np.roll(o, -1, 0)):
        for t in (0, rng.uniform(.22, .40), rng.uniform(.58, .80)):
            m = p + (q - p) * t
            out.append(m + (c - m) / np.linalg.norm(c - m) * deep * rng.uniform(0, 1) ** 2.2 * (1.5 if t else 1))
    return [tuple(q) for q in out]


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


def lattice(x, seed):
    """Smooth 1D noise, -1..1."""
    c = np.floor(x).astype(int)
    f = x - c
    f = f * f * (3 - 2 * f)
    table = np.random.default_rng(seed).uniform(-1, 1, 256)
    return table[c % 256] * (1 - f) + table[(c + 1) % 256] * f


def lattice2(x, y, seed):
    """Smooth 2D noise, -1..1."""
    cx, cy = np.floor(x).astype(int), np.floor(y).astype(int)
    fx, fy = x - cx, y - cy
    fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
    table = np.random.default_rng(seed).uniform(-1, 1, (64, 64))
    at = lambda i, j: table[(cx + i) % 64, (cy + j) % 64]  # noqa: E731
    return (at(0, 0) * (1 - fx) + at(1, 0) * fx) * (1 - fy) + (at(0, 1) * (1 - fx) + at(1, 1) * fx) * fy


# How each sheet was torn. Lengths in fractions of the sheet: u across, v down.
# strips: (right edge in u, length left, how pointed its end is); rips: (u, how far up it starts, lean);
# holes: (u, v, half width, half height). A patch is a second, shorter layer over a sheet.
TORN = {
    "f": dict(strips=[(.13, .52, .3), (.27, .74, .8), (.52, 1.0, .9), (.66, .83, .5), (.82, .93, 1.0), (.90, .60, .4), (1.0, .42, .6)],
              rips=[(.13, .30, .05), (.27, .52, -.06), (.52, .66, .10), (.66, .44, .03), (.82, .60, -.05), (.90, .25, .04)],
              holes=[(.38, .44, .034, .040), (.43, .56, .016, .022), (.60, .30, .018, .030), (.74, .68, .034, .034), (.40, .82, .022, .028),
                     (.21, .56, .018, .024), (.72, .47, .012, .014), (.35, .70, .013, .016)]),
    "b": dict(strips=[(.09, .56, .5), (.20, .80, .9), (.31, .69, .4), (.47, .98, 1.0), (.60, .86, .5), (.71, 1.0, .9), (.83, .66, .4), (.93, .78, .9), (1.0, .50, .5)],
              rips=[(.09, .34, .04), (.20, .60, -.05), (.31, .42, .07), (.47, .62, .05), (.60, .56, -.08), (.71, .36, .03), (.83, .52, .06), (.93, .40, -.03)],
              holes=[(.26, .56, .022, .034), (.40, .66, .026, .030), (.43, .52, .010, .014), (.54, .40, .013, .020), (.65, .72, .024, .036), (.67, .55, .012, .013),
                     (.77, .42, .020, .030), (.15, .47, .014, .022), (.52, .74, .014, .018), (.36, .82, .012, .020)]),
    "l": dict(strips=[(.16, .70, .8), (.34, .92, .6), (.50, .74, .9), (.72, 1.0, .8), (.87, .66, .5), (1.0, .86, .9)],
              rips=[(.16, .44, .05), (.34, .62, -.06), (.50, .36, .05), (.72, .58, -.04), (.87, .46, .06)],
              holes=[(.25, .55, .020, .050), (.60, .62, .028, .060), (.42, .46, .012, .024), (.79, .42, .014, .034)]),
    "r": dict(strips=[(.13, .88, .9), (.31, .64, .4), (.55, 1.0, .9), (.69, .72, .6), (.86, .94, .9), (1.0, .60, .5)],
              rips=[(.13, .54, -.04), (.31, .40, .06), (.55, .64, -.07), (.69, .38, .04), (.86, .56, .05)],
              holes=[(.44, .60, .026, .060), (.22, .42, .013, .030), (.62, .44, .014, .024), (.77, .66, .020, .050)]),
}
PATCH = {  # sheet: (its middle, half width) on the sheet, how it was torn
    "b": (.52, .33, dict(strips=[(.22, .40, .4), (.40, .54, .7), (.66, .66, 1.0), (.84, .47, .7), (1.0, .34, .5)],
                         rips=[(.22, .30, .10), (.40, .40, -.08), (.66, .42, .05), (.84, .26, -.10)],
                         holes=[(.52, .38, .040, .026), (.33, .30, .024, .018), (.72, .30, .020, .028)])),
    "f": (.20, .22, dict(strips=[(.30, .46, .7), (.62, .60, .9), (1.0, .36, .6)],
                         rips=[(.30, .32, .10), (.62, .30, -.10)], holes=[(.47, .33, .060, .026)])),
}


def cloth_left(torn, u, v, wide, long, seed):
    """Sculpt units of cloth between each point and the nearest torn edge; below 0 there is none."""
    x, y = u * wide, v * long
    wob = lattice2(x * 95, y * 95, seed) * .0030 + lattice2(x * 260, y * 200, seed + 1) * .0016
    edges = np.array([0] + [e for e, _, _ in torn["strips"]])
    k = np.clip(np.searchsorted(edges, u, side="right") - 1, 0, len(torn["strips"]) - 1)
    end, tip = (np.array([q[i] for q in torn["strips"]])[k] for i in (1, 2))
    mid, half = (edges[k] + edges[k + 1]) / 2, (edges[k + 1] - edges[k]) / 2
    off = (u - mid) / half + .35 * np.sin(k * 2.4)      # the point of a tatter sits to one side
    thread = np.maximum(lattice(x * 420, seed + 2), 0) * .012 + lattice(x * 130, seed + 5) * .007
    d = (end - v) * long - tip * half * wide * np.abs(off) ** 1.4 * 1.1 + thread
    for at, top, lean in torn["rips"]:                    # opens downwards, wandering along the weave
        down = np.maximum(v - top, 0)
        middle = at + lean * down + .010 * lattice(v * 13, seed + int(at * 97))
        d = np.minimum(d, np.where(v > top, np.abs(u - middle) * wide - .0012 - .030 * down * long / .3, 1))
    for hu, hv, ru, rv in torn["holes"]:
        a = np.arctan2((v - hv) / rv, (u - hu) / ru)
        r = np.hypot((u - hu) / ru, (v - hv) / rv) - .30 * lattice(a * 2.6 + 9, seed + int(hu * 991)) - .14 * lattice(a * 7, seed + int(hv * 991))
        d = np.minimum(d, (r - 1) * min(ru * wide, rv * long) * 1.1)
    side = np.minimum(u, 1 - u) * wide - .0035 * (1 + lattice(y * 150, seed + 8)) * np.clip(v * 9, 0, 1)
    d = np.minimum(d, side + .002) + wob * np.clip(v * 7, 0, 1)
    return np.where(v < .035, np.maximum(d, .004), d)       # sewn into the belt


def clip(uv, f, d):
    """Cuts the triangles f along d = 0. Returns points, triangles and d; crumbs cut off the belt are gone."""
    keep = d > 0
    cut = {}
    pts, dist, out = list(uv), list(d), []

    def across(a, b):
        key = (min(a, b), max(a, b))
        if key not in cut:
            t = np.clip(d[a] / (d[a] - d[b]), .02, .98)
            cut[key] = len(pts)
            pts.append(uv[a] + (uv[b] - uv[a]) * t)
            dist.append(0.0)
        return cut[key]
    for t in f:
        n = keep[t].sum()
        if n == 3:
            out.append(tuple(t))
        elif n:
            i = int(np.argmax(keep[t] if n == 1 else ~keep[t]))
            a, b, c = (int(t[(i + q) % 3]) for q in range(3))
            p, q = across(a, b), across(a, c)
            out += [(a, p, q)] if n == 1 else [(p, b, c), (p, c, q)]
    pts, dist, out = np.array(pts), np.array(dist), np.array(out)
    m = coo_matrix((np.ones(len(out) * 2), (np.r_[out[:, 0], out[:, 1]], np.r_[out[:, 1], out[:, 2]])), shape=(len(pts),) * 2)
    _, part = connected_components(m, directed=False)
    sewn = np.unique(part[out.ravel()][pts[out.ravel(), 1] < 1e-6])
    out = out[np.isin(part[out[:, 0]], sewn)]
    used, inv = np.unique(out, return_inverse=True)
    return pts[used], inv.reshape(-1, 3), dist[used]


def sheet(name, nu, nv, patch=False):
    """One torn sheet: rags of uneven length, rips, burnt holes and folds that never repeat."""
    _, half, cols, rows, length, (rx, rz), _ = SHEETS[name]
    seed = 100 * "fblr".index(name) + 50 * patch + 11
    mid, span, torn = PATCH[name] if patch else (.5, .5, TORN[name])
    wide = 2 * np.radians(half) * (rx + rz) / 2 * 2 * span
    g = np.stack(np.meshgrid(np.linspace(0, 1, nu), np.linspace(0, 1.02, nv), indexing="ij"), -1).reshape(-1, 2)
    inner = (g[:, 0] > 0) & (g[:, 0] < 1) & (g[:, 1] > 0)
    g += np.random.default_rng(seed).uniform(-.28, .28, g.shape) * inner[:, None] / [nu, nv]  # no combed edges
    if patch:  # it ends early: put the points where the cloth is
        g[:, 1] *= .72
    uv, f, d = clip(g, grid_faces(nu, nv), cloth_left(torn, g[:, 0], g[:, 1], wide, length, seed))
    u, v = uv.T
    U = mid + (2 * u - 1) * span
    # folds: gathered at the belt in uneven bunches, some dying out on the way down, some only starting there
    x = u * wide * 100
    lean = .55 * lattice2(x * .12, v * 1.6, seed + 20) + v * .5 * lattice(x * .10, seed + 21)
    big = lattice(x * .21 + lean, seed + 22)
    fine = lattice(x * .52 + 1.5 * lean, seed + 23) * np.clip(1.25 - v * lattice(x * .15, seed + 24) * 2 - .5 * v, 0, 1)
    crease = lattice2(x * .30 + v * 5, v * 9 - x * .16, seed + 25)          # crumpled across, not only pleated
    wave = np.clip(.5 + .50 * big + .30 * fine + .17 * crease * np.clip(v * 4, 0, 1), 0, 1)
    deep = .0062 + .0145 * np.clip(v * 1.5, 0, 1)
    # every rag hangs by itself: some curl off his legs, some lie close
    edges = np.array([0] + [e for e, _, _ in torn["strips"]])
    k = np.clip(np.searchsorted(edges, u, side="right") - 1, 0, len(edges) - 2)
    loose = np.random.default_rng(seed + 30).uniform(0, 1, len(edges)) ** 1.6
    curl = np.clip((v - .45) / .55, 0, 1) ** 2
    lift = curl * (.016 * np.interp(u, (edges[1:] + edges[:-1]) / 2, loose[:-1]) + .006 * np.sin(k * 2.1 + (u - edges[k]) * 40))
    P = on_sheet(name, U, v)
    out = P * [1, 0, 1]
    out /= np.linalg.norm(out, axis=-1, keepdims=True)
    h = deep * wave + np.maximum(lift, 0) + (.0075 if patch else 0)
    thin = .0005 + .0011 * np.clip(d / .006, 0, 1)                         # worn to threads at the edge
    V = np.concatenate([P + out * (h + thin)[:, None], P + out * (h - thin)[:, None]])
    n = len(P)
    e = np.concatenate([f[:, :2], f[:, 1:], f[:, [2, 0]]])
    _, first, count = np.unique(np.sort(e, 1), axis=0, return_index=True, return_counts=True)
    a, b = e[first[count == 1]].T
    F = np.concatenate([f, f[:, ::-1] + n, np.stack([b, a, a + n], 1), np.stack([b, a + n, b + n], 1)])
    # weights: bilinear between the four joints around a point
    x, y = np.clip(U, 0, 1) * (cols - 1), np.clip(v, 0, 1) * rows
    c, r = np.minimum(x.astype(int), cols - 2), np.minimum(y.astype(int), rows - 1)
    W = np.zeros((n, len(NAMES)))
    for dc in (0, 1):
        for dr in (0, 1):
            j = np.array([INDEX[f"skirt_{name}{q}_{t}"] for q, t in zip(c + dc, r + dr)])
            W[np.arange(n), j] += np.abs(1 - dc - (x - c)) * np.abs(1 - dr - (y - r))
    shade = np.clip((1 - wave) * .85 + .45 * np.clip(1 - v / .10, 0, 1), 0, 1)
    burn = np.clip(1 - np.maximum(d, 0) / .017, 0, 1) * np.clip(.62 + .5 * lattice2(U * 7, v * 5, seed + 40) + .35 * v, .15, 1)
    burn *= np.clip((v - .04) / .10, 0, 1)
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
    rigid(belt(profile, height=.017, lift=.0085, thick=.006, drop=-.010, tilt=.017), "leather")
    rigid(fringe(profile), "cloth")
    # the buckle: a cut shield, and a smaller point hanging under it
    buckle = [(0, .092), (-.016, .076), (-.043, .080), (-.037, .056), (-.050, .034), (-.027, .012), (0, -.016)]
    mirror = [(-x, y) for x, y in buckle[1:-1]]
    rigid(slab(profile, 90, chipped(buckle + mirror[::-1], 5, .0030), .0075, [(0, .080), (0, .050), (0, .004)], .009, .015), "stone")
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
        rigid(slab(profile, mid, chipped(up, mid + 1), .0085, [(0, .046), (0, .008), (0, -.036)], .008, .034, .26), "stone", f"tasset_{s}1")
        rigid(slab(profile, mid, chipped(low, mid + 2), .0075, [(0, -.018), (0, -.056), (0, -.100)], .007, .050, .30), "stone", f"tasset_{s}2")
    for name, nu, nv, patch in (("f", 58, 34, False), ("b", 78, 32, False), ("l", 58, 20, False), ("r", 58, 20, False),
                                ("b", 48, 18, True), ("f", 26, 16, True)):
        v, f, w, shade, burn = sheet(name, nu, nv, patch)
        half = len(v) // 2
        g = f[(f < half).all(1)]
        if (outward(v, g, np.array([0, -.1, 0])) != g).any():
            f = f[:, ::-1]
        add(v, f, "cloth", w, shade, burn)
    return out
