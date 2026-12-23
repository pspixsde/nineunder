"""Small solid shapes, as (points, triangles). Metres, outward faces counter-clockwise."""
import numpy as np
from scipy.spatial import ConvexHull


def unit(v):
    v = np.asarray(v, float)
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-12)


def join(parts):
    P, I, n = [], [], 0
    for p, i in parts:
        P.append(np.asarray(p, float))
        I.append(np.asarray(i, int) + n)
        n += len(p)
    return np.concatenate(P), np.concatenate(I)


def basis(y, hint=(0, 0, 1)):
    """Columns x, y, z with y along the given direction and z as near the hint as it gets."""
    y = unit(y)
    z = np.asarray(hint, float)
    if abs(unit(z) @ y) > .98:
        z = np.array([1.0, 0, 0]) if abs(y[0]) < .9 else np.array([0, 0, 1.0])
    z = unit(z - (z @ y) * y)
    return np.stack([np.cross(y, z), y, z], 1)


def place(part, R=np.eye(3), t=(0, 0, 0)):
    p, i = part
    p = np.asarray(p, float) @ np.asarray(R).T + np.asarray(t, float)
    return p, (i if np.linalg.det(R) > 0 else np.asarray(i)[:, ::-1])


def shell(P, I, Q):
    """An open sheet (P, I, seen from outside) closed with its inner side Q."""
    N = len(P)
    e = np.concatenate([I[:, [0, 1]], I[:, [1, 2]], I[:, [2, 0]]])
    k = {(a, b) for a, b in e.tolist()}
    rim = np.array([(a, b) for a, b in k if (b, a) not in k])
    a, b = rim[:, 0], rim[:, 1]
    return np.concatenate([P, Q]), np.concatenate([I, I[:, ::-1] + N, np.stack([b, a, a + N], 1), np.stack([b, a + N, b + N], 1)])


def grid(nu, nv, closed_u=True):
    """Triangles of a lattice of nv rings of nu points."""
    a = np.arange(nu if closed_u else nu - 1)
    b = (a + 1) % nu
    out = []
    for r in range(nv - 1):
        q, s = r * nu, (r + 1) * nu
        out += [np.stack([a + q, a + s, b + s], 1), np.stack([a + q, b + s, b + q], 1)]
    return np.concatenate(out)


def lathe(profile, n=16, phase=0.0, squash=1.0):
    """(r, y) from bottom to top, turned about y. A radius of 0 closes it."""
    pr = np.asarray(profile, float)
    a = np.arange(n) / n * 2 * np.pi + phase
    ring = np.stack([np.sin(a), np.zeros(n), np.cos(a) * squash], 1)
    P = np.concatenate([ring * r + [0, y, 0] for r, y in pr])
    I = grid(n, len(pr))[:, ::-1]
    # collapse the poles
    remap = np.arange(len(P))
    for k in (0, len(pr) - 1):
        if pr[k, 0] < 1e-9:
            remap[k * n:(k + 1) * n] = k * n
    I = remap[I]
    I = I[(I[:, 0] != I[:, 1]) & (I[:, 1] != I[:, 2]) & (I[:, 0] != I[:, 2])]
    return tidy(P, I)


def tidy(P, I):
    u, inv = np.unique(I, return_inverse=True)
    return P[u], inv.reshape(-1, 3)


def tube(path, radius, n=8, closed=False, up=None, caps=True):
    path = np.asarray(path, float)
    m = len(path)
    t = np.roll(path, -1, 0) - np.roll(path, 1, 0) if closed else np.gradient(path, axis=0)
    t = unit(t)
    r = np.broadcast_to(np.asarray(radius, float), (m,))
    x = unit(np.cross(t[0], up if up is not None else ([0, 1, 0] if abs(t[0][1]) < .9 else [1, 0, 0])))
    a = np.arange(n) / n * 2 * np.pi
    P = []
    for k in range(m):
        x = unit(x - (x @ t[k]) * t[k])
        y = np.cross(t[k], x)
        P.append(path[k] + r[k] * (np.cos(a)[:, None] * x + np.sin(a)[:, None] * y))
    P = np.concatenate(P)
    I = grid(n, m)[:, ::-1]
    if closed:
        a0 = np.arange(n) + (m - 1) * n
        # best twist to close on
        d = [np.linalg.norm(P[a0] - P[np.roll(np.arange(n), -s)], axis=1).sum() for s in range(n)]
        b0 = np.roll(np.arange(n), -int(np.argmin(d)))
        a1, b1 = np.roll(a0, -1), np.roll(b0, -1)
        I = np.concatenate([I, np.stack([a0, b1, b0], 1), np.stack([a0, a1, b1], 1)])
    elif caps:
        c0, c1 = len(P), len(P) + 1
        P = np.concatenate([P, path[:1], path[-1:]])
        k = np.arange(n)
        k1 = (k + 1) % n
        I = np.concatenate([I, np.stack([np.full(n, c0), k1, k], 1), np.stack([np.full(n, c1), k + (m - 1) * n, k1 + (m - 1) * n], 1)])
    return outward(P, I) if closed or caps else (P, I)


def volume(P, I):
    a, b, c = P[I[:, 0]], P[I[:, 1]], P[I[:, 2]]
    return np.einsum("ij,ij->", a, np.cross(b, c)) / 6


def outward(P, I):
    return (P, I) if volume(P - P.mean(0), I) > 0 else (P, I[:, ::-1])


def hull(points):
    p = np.asarray(points, float)
    h = ConvexHull(p)
    I = h.simplices.copy()
    n = np.cross(p[I[:, 1]] - p[I[:, 0]], p[I[:, 2]] - p[I[:, 0]])
    flip = np.einsum("ij,ij->i", n, h.equations[:, :3]) < 0
    I[flip] = I[flip][:, ::-1]
    return tidy(p, I)


def box(size, bevel=.004, at=(0, 0, 0)):
    s = np.asarray(size, float) / 2
    b = min(bevel, s.min() * .8)
    g = np.array(np.meshgrid([-1, 1], [-1, 1], [-1, 1])).reshape(3, -1).T
    return hull(np.concatenate([g * (s - b * (1 - np.eye(3)[k])) for k in range(3)]) + np.asarray(at, float))


def spike(length, radius, n=8, bend=0.0):
    """Stands on y = 0, slightly waisted like drawn-out iron, with a base ring sunk in."""
    y = np.array([-.25, 0, .16, .48, .80, 1.0]) * length
    r = np.array([1.0, 1.0, .74, .40, .15, 0.0]) * radius
    P, I = lathe(np.stack([r, y], 1), n)
    P[:, 0] += bend * np.clip(P[:, 1] / length, 0, 1) ** 2 * length
    return outward(P, I)


def rivet(radius, n=8, height=.55):
    h = radius * height
    return outward(*lathe([(radius, -h * .6), (radius * .90, h * .50), (radius * .48, h * .95), (0, h * 1.05)], n))


def link(length, width, wire, n=7, m=5):
    """One chain link in the xy plane, long in y. n round the wire, m along each bend."""
    r = width / 2 - wire
    h = length / 2 - width / 2
    a = np.linspace(0, np.pi, m)
    top = np.stack([r * np.cos(a), h + r * np.sin(a), 0 * a], 1)
    bot = np.stack([-r * np.cos(a), -h - r * np.sin(a), 0 * a], 1)
    return tube(np.concatenate([top, bot]), wire, n, closed=True, up=(0, 0, 1))


def polyline(points, step):
    """Even points along a smooth line through the given ones."""
    from scipy.interpolate import CubicSpline
    p = np.asarray(points, float)
    s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))]
    c = CubicSpline(s, p)
    q = c(np.linspace(0, s[-1], 2000))
    l = np.r_[0, np.cumsum(np.linalg.norm(np.diff(q, axis=0), axis=1))]
    n = max(int(round(l[-1] / step)), 1)
    t = np.linspace(0, l[-1], n + 1)
    return np.stack([np.interp(t, l, q[:, k]) for k in range(3)], 1)


def poly_sdf(pts, poly):
    """Signed distance in the plane, positive inside a closed polygon."""
    a, b = np.asarray(poly, float), np.roll(np.asarray(poly, float), -1, 0)
    best = np.full(len(pts), np.inf)
    inside = np.zeros(len(pts), bool)
    for p, q in zip(a, b):
        e, w = q - p, pts - p
        t = np.clip(w @ e / max(e @ e, 1e-12), 0, 1)
        best = np.minimum(best, ((w - t[:, None] * e) ** 2).sum(1))
        c = (p[1] <= pts[:, 1]) != (q[1] <= pts[:, 1])
        with np.errstate(divide="ignore", invalid="ignore"):
            x = p[0] + (pts[:, 1] - p[1]) / (q[1] - p[1]) * (q[0] - p[0])
        inside ^= c & (pts[:, 0] < x)
    return np.where(inside, 1, -1) * np.sqrt(best)


def smooth_poly(poly, sharp=(), n=6):
    """Rounds a closed outline through its points, except at those listed as sharp."""
    from scipy.interpolate import CubicSpline
    p = np.asarray(poly, float)
    k = sorted(sharp)
    if not k:
        q = np.r_[p, p[:1]]
        s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(q, axis=0), axis=1))]
        return CubicSpline(s, q, bc_type="periodic")(np.linspace(0, s[-1], n * len(p), endpoint=False))
    out = []
    for a, b in zip(k, k[1:] + [k[0] + len(p)]):
        q = p[np.arange(a, b + 1) % len(p)]
        s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(q, axis=0), axis=1))]
        t = np.linspace(0, s[-1], max(n * (b - a), 2), endpoint=False)
        out.append(CubicSpline(s, q)(t) if len(q) > 2 else np.stack([np.interp(t, s, q[:, c]) for c in range(2)], 1))
    return np.concatenate(out)


def forged(outline, holes, thick, slope, cell, triangles, edge=.0008):
    """A flat piece in the xy plane that thins to an edge along every outline and hole."""
    import fast_simplification
    from skimage import measure
    o = np.asarray(outline)
    lo, hi = o.min(0) - 4 * cell, o.max(0) + 4 * cell
    nx, ny = np.ceil((hi - lo) / cell).astype(int) + 1
    X = np.stack(np.meshgrid(np.arange(nx), np.arange(ny), indexing="ij"), -1).reshape(-1, 2) * cell + lo
    d = poly_sdf(X, o)
    for h in holes:
        d = np.minimum(d, -poly_sdf(X, h))
    half = np.minimum(edge + slope * d, thick / 2).reshape(nx, ny)          # rises from the edge to the flat
    dd = d.reshape(nx, ny)
    zc = cell * .5
    nz = int(np.ceil(thick / 2 / zc)) + 3
    z = np.arange(-nz, nz + 1) * zc
    f = np.minimum((half[..., None] - np.abs(z)) / np.sqrt(1 + slope * slope), dd[..., None] + edge)
    V, F, _, _ = measure.marching_cubes(f.astype("f4"), 0.0)
    V = V * [cell, cell, zc] + [lo[0], lo[1], z[0]]
    for agg in (4, 7, 9):                       # it stops early on flat work: ask again
        if len(F) > triangles * 1.1:
            V, F = fast_simplification.simplify(V.astype("f4"), F.astype("i4"), max(0, 1 - triangles / len(F)), agg=agg)
    return outward(V.astype(float), F.astype(int))


def corner_normals(P, I, crease=36.0):
    """(T,3,3): a normal for every corner of every triangle, smooth except over edges sharper than the crease."""
    from scipy.sparse import csr_matrix
    _, w = np.unique(np.round(P / 2e-5).astype(np.int64), axis=0, return_inverse=True)
    w = w.reshape(-1)
    f = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]])
    fn = unit(f)
    T = len(I)
    c = np.arange(3 * T)
    v = w[I].reshape(-1)
    inc = csr_matrix((np.ones(3 * T), (v, c // 3)), shape=(v.max() + 1, T))
    fan = csr_matrix((np.ones(3 * T), (c, v)), shape=(3 * T, v.max() + 1)) @ inc
    fan = fan.tocoo()
    ok = (fn[fan.row // 3] * fn[fan.col]).sum(1) > np.cos(np.radians(crease))
    out = np.zeros((3 * T, 3))
    for k in range(3):
        out[:, k] = np.bincount(fan.row[ok], f[fan.col[ok], k], 3 * T)
    return unit(out).reshape(T, 3, 3)
