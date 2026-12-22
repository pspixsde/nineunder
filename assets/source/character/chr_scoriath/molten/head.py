"""Scoriath's head: one closed skull made from the sculpt, with an open jaw, teeth, eye sockets and ridged horns.

The sculpt's head is a thin shell full of holes, its mouth is shut and its horns run into his shoulders.
Here it becomes a solid (a distance field), mirrored from its cleaner left half, and is cut and meshed again.

build(...) returns pieces (vertices, triangles, material, heat, shade), all riding the Head joint:
heat 0..1 is lava, shade 0..1 darkens hollows. All in sculpt units.
"""
import fast_simplification
import numpy as np
from scipy import ndimage
from scipy.spatial import cKDTree
from skimage.measure import marching_cubes

CELL = 0.0011
SKULL_TRIS = 13000
# The horn of his left side: centre line and radius, base to tip. It follows the sculpt's, but its lower half
# comes forward beside his jaw instead of ending inside his shoulder.
HORN = np.array([[.026, .428, .034], [.054, .448, .012], [.084, .461, -.012], [.112, .456, -.030], [.133, .436, -.042],
                 [.142, .408, -.044], [.137, .380, -.034], [.122, .359, -.014], [.104, .350, .010], [.088, .353, .032]])
HORN_R = np.array([.026, .0275, .0268, .0245, .0215, .0180, .0143, .0104, .0062, .0012])
# Where the sculpt's own horn runs (removed).
OLD_HORN = np.array([[.060, .450, -.002], [.082, .460, -.016], [.109, .457, -.030], [.128, .443, -.045], [.139, .418, -.058],
                     [.137, .395, -.066], [.133, .372, -.073]])
# The line between his jaws, seen from the side: y over z.
BITE_Z = [-.030, .045, .060, .074, .086, .0945, .112]
BITE_Y = [.3850, .3840, .3800, .3620, .3460, .3335, .3285]
HINGE = (.384, .040)   # y, z
OPEN = np.radians(15)


def bite(z):
    return np.interp(z, BITE_Z, BITE_Y)


def neck(z):
    """The skull ends here; the rest belongs to the neck."""
    return np.interp(z, [-.06, .015, .033, .050, .066, .077, .090], [.374, .368, .357, .342, .328, .320, .315])


def segment_distance(P, line, radius):
    """Signed distance to a tube along a polyline whose radius varies."""
    out = np.full(len(P), 9.0)
    for a, b, ra, rb in zip(line[:-1], line[1:], radius[:-1], radius[1:]):
        t = np.clip((P - a) @ (b - a) / ((b - a) @ (b - a)), 0, 1)
        out = np.minimum(out, np.linalg.norm(P - a - t[:, None] * (b - a), axis=1) - ra - (rb - ra) * t)
    return out


def surface_points(P, I, spacing):
    """Points spread over a triangle mesh, at most about `spacing` apart."""
    a, b, c = P[I[:, 0]], P[I[:, 1]], P[I[:, 2]]
    n = np.ceil(np.maximum(np.linalg.norm(b - a, axis=1), np.linalg.norm(c - a, axis=1)) / spacing).astype(int) + 1
    out = []
    for k in np.unique(n):
        m = n == k
        i, j = np.meshgrid(np.arange(k + 1), np.arange(k + 1), indexing="ij")
        keep = i + j <= k
        u, v = i[keep] / k, j[keep] / k
        out.append((a[m][:, None] + u[None, :, None] * (b - a)[m][:, None] + v[None, :, None] * (c - a)[m][:, None]).reshape(-1, 3))
    return np.concatenate(out)


def curve(points, n):
    """n points spread evenly along a smooth curve through `points`, and where they lie between them."""
    from scipy.interpolate import CubicSpline
    s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(points, axis=0), axis=1))]
    f = CubicSpline(s, points)
    return f(np.linspace(0, s[-1], n)), np.linspace(0, s[-1], n), s


def horn(rings=24, steps=3, sides=14):
    """A ram's horn: overlapping growth rings on a tapering, slightly keeled tube."""
    n = rings * steps + 1
    c, at, knots = curve(HORN, n)
    r = np.interp(at, knots, HORN_R)
    t = np.gradient(c, axis=0)
    t /= np.linalg.norm(t, axis=1, keepdims=True)
    centre = np.array([.100, .408, -.01])
    out = c - centre                                     # the keel runs along the outside of the curl
    out -= (out * t).sum(1, keepdims=True) * t
    out /= np.linalg.norm(out, axis=1, keepdims=True)
    side = np.cross(t, out)
    rng = np.random.default_rng(3)
    V, shade = [], []
    ang = np.arange(sides) / sides * 2 * np.pi
    chip = 1 + .05 * rng.standard_normal((rings + 1, sides))
    for i in range(n):
        ring, k = divmod(i, steps)
        lip = (1.10, 1.0, .90)[k] if i < n - 1 else 1.0  # each ring steps down onto the next
        fade = np.clip((n - 1 - i) / 12, 0, 1)
        q = r[i] * (1 + (lip - 1) * fade) * (1 + .13 * np.maximum(np.cos(ang), 0) ** 3) * (1 + (chip[ring] - 1) * fade)
        V.append(c[i] + q[:, None] * (np.cos(ang)[:, None] * out[i] + .86 * np.sin(ang)[:, None] * side[i]))
        shade.append(np.full(sides, (0.0, .25, .85)[k] * fade))
    V.append(c[-1:] + t[-1:] * .004)
    shade.append(np.zeros(1))
    F = []
    for i in range(n - 1):
        for j in range(sides):
            a, b = i * sides + j, i * sides + (j + 1) % sides
            F += [[a, b, a + sides], [b, b + sides, a + sides]]
    tip = n * sides
    F += [[(n - 1) * sides + j, (n - 1) * sides + (j + 1) % sides, tip] for j in range(sides)]
    return np.concatenate(V), np.array(F), np.concatenate(shade)


def tooth(base, tip, width, sides=5):
    """A cone from `base` to `tip`."""
    d = (tip - base) / np.linalg.norm(tip - base)
    a = np.cross(d, [1, .2, .1])
    a /= np.linalg.norm(a)
    b = np.cross(d, a)
    w = np.arange(sides) / sides * 2 * np.pi
    ring = lambda at, k: at + width * k * (np.cos(w)[:, None] * a + np.sin(w)[:, None] * b)  # noqa: E731
    v = np.concatenate([ring(base, 1), ring(base + (tip - base) * .55, .62), tip[None], base[None]])
    f = []
    for j in range(sides):
        k = (j + 1) % sides
        f += [[j, k, j + sides], [k, k + sides, j + sides], [j + sides, k + sides, 2 * sides], [k, j, 2 * sides + 1]]
    return v, np.array(f)


def outward(v, f):
    """Flips the triangles if the closed mesh is inside out."""
    a, b, c = (v[f[:, k]] - v.mean(0) for k in range(3))
    return f if (np.cross(a, b) * c).sum() > 0 else f[:, ::-1]


def mirrored(v, f):
    return v * [-1, 1, 1], f[:, ::-1]


def drop(P):
    """Points of the lower jaw: from shut to open."""
    y, z = P[..., 1] - HINGE[0], P[..., 2] - HINGE[1]
    c, s = np.cos(OPEN), np.sin(OPEN)
    return np.stack([P[..., 0], HINGE[0] + y * c - z * s, HINGE[1] + y * s + z * c], -1)


def lift(P):
    """The inverse of drop()."""
    y, z = P[..., 1] - HINGE[0], P[..., 2] - HINGE[1]
    c, s = np.cos(OPEN), np.sin(OPEN)
    return np.stack([P[..., 0], HINGE[0] + y * c + z * s, HINGE[1] - y * s + z * c], -1)


def build(P, I, solid, lo, cell, material):
    """`material`: {"skull", "horn"} ids for the pieces."""
    T = P[I]
    near = (T[:, :, 1] > .27).all(1) & (T[:, :, 0] > -.01).all(1) & (T[:, :, 0] < .09).all(1) & (T[:, :, 2] > -.08).all(1)
    wall = cKDTree(surface_points(P, I[near], .0011))
    inside = ndimage.distance_transform_edt(~solid) - ndimage.distance_transform_edt(solid)

    def skull(q):
        """Signed distance to the sculpt's head, without horns (his left half)."""
        d = ndimage.map_coordinates(inside, ((q - lo) / cell - .5).T, order=1, mode="nearest") * cell
        d = np.maximum(d, np.where(q[:, 1] > .398, q[:, 0] - .046, q[:, 0] - .078))
        d = np.maximum(d, neck(q[:, 2]) - q[:, 1])
        close = (d > -.004) & (d < .008)
        w, _ = wall.query(q[close], distance_upper_bound=.006, workers=-1)
        e = np.minimum(d[close], np.minimum(w, .006) - .0012)
        q = q[close]
        e = np.maximum(e, .004 - segment_distance(q, OLD_HORN, np.full(len(OLD_HORN), .034)))
        e = np.maximum(e, np.where(q[:, 1] > .398, q[:, 0] - .046, q[:, 0] - .078))
        d[close] = np.maximum(e, neck(q[:, 2]) - q[:, 1])
        return d

    g0 = np.array([CELL / 2, .282, -.066])
    dim = np.ceil((np.array([.080, .488, .112]) - g0) / CELL).astype(int)
    G = g0 + np.stack(np.meshgrid(*(np.arange(k) for k in dim), indexing="ij"), -1).reshape(-1, 3) * CELL
    shut = skull(G)
    # Jaws: cut along the bite, the lower one swung open about its hinge.
    under = lift(G)
    lower = skull(under)
    lip = .0012
    top = np.maximum(shut, bite(G[:, 2]) + lip - G[:, 1])
    low = np.maximum(lower, under[:, 1] + lip - bite(under[:, 2]))
    # the back of the throat joins them
    throat = np.maximum(np.maximum(shut, G[:, 2] - .050), np.abs(G[:, 0]) - .030)
    d = np.minimum(np.minimum(top, low), throat)
    # eye sockets, slanting down to the nose
    ax = np.abs(G[:, 0])
    ez = EYE[2]
    u, v = ax - EYE[0], G[:, 1] - EYE[1]
    c, s = np.cos(np.radians(24)), np.sin(np.radians(24))
    eye = np.sqrt(((u * c + v * s) / .0098) ** 2 + ((v * c - u * s) / .0044) ** 2 + ((G[:, 2] - ez) / .0085) ** 2)
    d = np.maximum(d, (1 - eye) * .0044)
    field = d.reshape(dim)
    field = ndimage.gaussian_filter(np.concatenate([field[::-1], field]), 1.05)
    v, f, _, _ = marching_cubes(np.pad(field, 1, constant_values=.01).astype("f4"), 0.0)
    v = g0 + (v - 1) * CELL - [dim[0] * CELL, 0, 0]
    # only the skull itself, no crumbs
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    e = np.concatenate([f[:, :2], f[:, 1:]])
    _, cc = connected_components(coo_matrix((np.ones(len(e)), e.T), shape=(len(v),) * 2), directed=False)
    f = f[cc[f[:, 0]] == np.bincount(cc).argmax()]
    u, inv = np.unique(f, return_inverse=True)
    v, f = fast_simplification.simplify(v[u].astype("f4"), inv.reshape(-1, 3).astype("i4"), target_count=SKULL_TRIS)
    v, f = np.asarray(v, float), outward(np.asarray(v, float), np.asarray(f, np.int64))

    out = [(v, f, material["skull"])]
    hv, hf, hs = horn()
    hf = outward(hv, hf)
    out += [(hv, hf, material["horn"], hs), (*mirrored(hv, hf), material["horn"], hs)]
    # Teeth along the edge of each jaw: (z on the bite, half width of the jaw there, length).
    upper = [(.0640, .0225, .0070), (.0690, .0197, .0090), (.0745, .0168, .0085), (.0800, .0143, .0110), (.0862, .0118, .0160), (.0920, .0068, .0095), (.0950, .0022, .0080)]
    below = [(.0615, .0262, .0060), (.0668, .0232, .0075), (.0720, .0205, .0085), (.0775, .0178, .0085), (.0830, .0152, .0120), (.0885, .0098, .0085), (.0912, .0040, .0070)]
    pale = -1.2
    for row, up in ((upper, False), (below, True)):
        for z, x, length in row:
            slope = (bite(z + .002) - bite(z - .002)) / .004
            n = np.array([0, 1, -slope]) / np.hypot(1, slope)   # across the bite, upwards
            at = np.array([max(x - .0022, .0015), bite(z), z - .0008])
            lean = np.array([.10 if up else .16, 0, 0])
            to = (n if up else -n) + lean
            a, b = at - to * .0060, at + to * length
            if up:
                a, b = drop(a), drop(b)
            tv, tf = tooth(a, b, .20 * length + .0007)
            tf = outward(tv, tf)
            out += [(tv, tf, material["horn"], np.full(len(tv), pale)), (*mirrored(tv, tf), material["horn"], np.full(len(tv), pale))]
    a, b = np.array([.0060, .3240, .0830]), np.array([.0115, .3020, .0935])  # two tusks under the chin
    tv, tf = tooth(drop(a), drop(b), .0048, 7)
    tf = outward(tv, tf)
    return out + [(tv, tf, material["horn"], np.full(len(tv), pale)), (*mirrored(tv, tf), material["horn"], np.full(len(tv), pale))]


EYE = np.array([.0225, .3868, .0755])


def heat(P):
    """Lava on the skull: the furnace between his jaws, the eyes, two thin cracks up the brow."""
    ax = np.abs(P[:, 0])
    under = lift(P)
    # inside the mouth: between the open jaws and away from the lips
    gap = np.minimum(bite(P[:, 2]) + .0035 - P[:, 1], under[:, 1] + .0035 - bite(under[:, 2]))
    width = np.interp(P[:, 2], [.040, .060, .074, .086, .094], [.030, .0235, .0165, .0115, .004])
    deep = np.clip((width - .0005 - ax) / .005, 0, 1)
    maw = np.clip(gap / .0025, 0, 1) * (.35 + .65 * deep) * np.clip((P[:, 2] - .057) / .012, 0, 1)
    c, s = np.cos(np.radians(24)), np.sin(np.radians(24))
    u, v = ax - EYE[0], P[:, 1] - EYE[1]
    r = np.sqrt(((u * c + v * s) / .0100) ** 2 + ((v * c - u * s) / .0050) ** 2 + ((P[:, 2] - EYE[2]) / .012) ** 2)
    eyes = np.clip((1.12 - r) / .30, 0, 1)
    line = np.interp(P[:, 1], [.392, .410, .430, .455, .475], [.0040, .0085, .0060, .0100, .0070])
    line = line + .0016 * np.sin(P[:, 1] * 430) + .0010 * np.sin(P[:, 1] * 1130 + 1)
    crack = np.clip(.55 + .6 * np.sin(P[:, 1] * 250 + 2), 0, 1) * np.exp(-((ax - line) / .0013) ** 2) * np.clip((P[:, 1] - .394) / .01, 0, 1) * np.clip((.472 - P[:, 1]) / .03, 0, 1) * (P[:, 2] > 0)
    return np.maximum(np.maximum(maw, eyes * 1.0), crack * .62)
