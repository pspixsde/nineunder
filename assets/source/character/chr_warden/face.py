"""What shows of him under the torn mask: a scarred jaw, bared teeth, and the eyes behind the holes. One smooth
blend of simple solids, meshed. Metres, model space, measured off the sheet like armour.py."""
import numpy as np
from scipy.interpolate import PchipInterpolator as Curve

import mesh as m
from armour import blend, step
from gear import DARK, EYE, FLESH, TEETH

MOUTH = np.array([0, 2.622])
_W = .0530
_HIGH = Curve([-1, -.80, -.45, -.12, 0, .14, .48, .82, 1], [.0010, .0125, .0215, .0255, .0238, .0268, .0282, .0190, .0040])   # x over _W -> the upper lip above
_DEEP = Curve([-1, -.80, -.45, 0, .45, .80, 1], [.0010, .0110, .0190, .0232, .0205, .0120, .0040])                              # MOUTH, the lower one below it


def gape(p):
    """How far (metres) inside the opening of the mouth a point is, seen from the front. He sneers: the left side
    of the lip is hitched up, the right corner sags."""
    x, y = np.clip(p[:, 0] / _W, -1, 1), p[:, 1] - MOUTH[1] - .0030 * p[:, 0] / _W
    out = np.maximum(np.abs(p[:, 0]) - _W, 0)
    up, low = _HIGH(x) - y, y + _DEEP(x)
    steep = np.sqrt(1 + (np.where(up < low, _HIGH(x, 1), _DEEP(x, 1)) / _W) ** 2)
    return np.minimum(up, low) / steep - out


def _ball(p, c, r):
    q = p - np.asarray(c)
    r = np.asarray(r, float)
    a, b = np.linalg.norm(q / r, axis=1), np.linalg.norm(q / r ** 2, axis=1)
    return a * (a - 1) / np.maximum(b, 1e-9)


def _rope(p, path, r):
    path = np.asarray(path, float)
    r = np.broadcast_to(r, (len(path),))
    d = np.full(len(p), 9.0)
    for a, b, ra, rb in zip(path[:-1], path[1:], r[:-1], r[1:]):
        e = b - a
        t = np.clip((p - a) @ e / (e @ e), 0, 1)
        d = np.minimum(d, np.linalg.norm(p - a - t[:, None] * e, axis=1) - (ra + (rb - ra) * t))
    return d


def _add(a, b, k):
    h = np.clip(.5 + .5 * (a - b) / k, 0, 1)
    return a + (b - a) * h - k * h * (1 - h)


def _cut(a, b, k):
    return -_add(-a, b, k)


def _lipline(n=28):
    t = np.arange(n + 1) / n * 2 * np.pi
    c, s = np.cos(t), np.sin(t)
    x = c * _W
    y = np.where(s >= 0, _HIGH(c), -_DEEP(c)) + .0030 * c
    return np.stack([x, MOUTH[1] + y, .2805 - 5.2 * x * x - .009 * c ** 6 - .010 * (s < 0) * np.abs(s)], 1), s


def solid(p):
    s = p * [1, 1, 1]
    a = np.abs(p[:, 0])
    q = np.c_[a, p[:, 1:]]                                              # the two sides alike, then set apart by the folds
    d = _ball(s, (0, 2.700, .100), (.122, .185, .148))
    d = _add(d, _ball(s, (0, 2.594, .182), (.094, .066, .080)), .030)    # jaw
    d = _add(d, _ball(s, (0, 2.553, .228), (.040, .026, .036)), .020)    # chin
    d = _add(d, _ball(q, (.026, 2.543, .222), (.022, .020, .030)), .012)
    d = _add(d, _ball(s, (0, 2.522, .160), (.092, .034, .080)), .034)    # and the one under it
    d = _add(d, _ball(q, (.080, 2.652, .190), (.040, .046, .046)), .026) # cheeks, pushed up by the snarl
    d = _add(d, _ball(q, (.094, 2.592, .155), (.030, .046, .054)), .025)
    d = _add(d, _rope(p, [(0, 2.770, .245), (.001, 2.725, .278), (.002, 2.697, .300)], [.016, .017, .0195]), .016)
    d = _add(d, _ball(q, (.0215, 2.691, .281), (.013, .0115, .017)), .009)                      # wings of the nose
    d = _cut(d, _ball(q, (.0105, 2.6815, .294), (.0055, .0060, .012)), .004)
    d = _add(d, _rope(q, [(.030, 2.690, .262), (.056, 2.672, .245), (.078, 2.640, .216), (.082, 2.600, .196)], [.007, .010, .010, .006]), .012)
    d = _cut(d, _rope(q, [(.027, 2.681, .277), (.050, 2.664, .266), (.071, 2.636, .240), (.073, 2.600, .220), (.060, 2.575, .222)], [.0025, .0035, .004, .0035, .002]), .009)
    d = _cut(d, _rope(q, [(.088, 2.660, .222), (.097, 2.620, .200), (.092, 2.575, .185)], .0025), .007)
    d = _add(d, _ball(q, (.054, 2.622, .222), (.031, .036, .040)), .018)      # what the corners of the mouth are sunk into
    ring, u = _lipline()
    # the mouth, then its lips
    hole = np.maximum(.0010 - gape(p), .175 - p[:, 2])
    d = _cut(d, hole, .006)
    # full in the middle, gone to nothing at the corners, and cracked
    thick = np.where(u > 0, .0048, .0072) * (.62 + .38 * np.abs(u) ** .6) * (1 + .13 * np.sin(np.arange(len(u)) * 2.3) + .10 * np.sin(np.arange(len(u)) * .9 + 1))
    d = _add(d, _rope(p, ring, thick), .0085)
    for x, up in ((-.031, 1), (.012, 1), (.036, 1), (-.017, -1), (.006, -1), (.028, -1)):
        c = MOUTH[1] + (float(_HIGH(x / _W)) if up > 0 else -float(_DEEP(x / _W)))
        z = .2835 - 5.2 * x * x
        d = _cut(d, _rope(p, [(x, c - up * .004, z), (x + .0012, c + up * .009, z + .004)], [.0011, .0005]), .0025)
    # the flesh gathers beside the hitched corner
    d = _cut(d, _rope(p, [(.063, 2.650, .252), (.071, 2.630, .243), (.070, 2.606, .240)], [.0012, .0022, .0012]), .006)
    d = _cut(d, _rope(p, [(-.064, 2.632, .248), (-.069, 2.612, .243), (-.064, 2.594, .243)], [.0010, .0018, .0010]), .006)
    d = _cut(d, _rope(p, [(-.040, 2.574, .262), (0, 2.571, .276), (.040, 2.574, .262)], .003), .010)                     # under the lower lip
    # wrinkles of the lip and the chin, old cuts
    r = np.hypot(p[:, 0] / 1.3, p[:, 1] - 2.560)
    lump = np.sin(p @ [190, 60, 90] + 1) * np.sin(p @ [-50, 210, 70]) + .6 * np.sin(p @ [330, -240, 160]) * np.sin(p @ [120, 380, -90] + 2)
    d = d + .0011 * lump * step(2.64, 2.58, p[:, 1]) + .0004 * np.sin(r * 700 + 3 * lump) * step(2.590, 2.560, p[:, 1])
    d = _cut(d, _rope(p, [(.052, 2.600, .262), (.040, 2.566, .268), (.046, 2.535, .250)], .0016), .004)
    d = _cut(d, _rope(p, [(-.086, 2.665, .235), (-.070, 2.640, .246), (-.074, 2.612, .236)], .0016), .004)
    return d


def pieces():
    import fast_simplification
    from skimage import measure
    c = .0026
    lo, hi = np.array([-.132, 2.462, .060]), np.array([.132, 2.800, .330])
    n = np.ceil((hi - lo) / c).astype(int) + 1
    ax = [lo[k] + c * np.arange(n[k]) for k in range(3)]
    f = np.empty(n, "f4")
    for i, x in enumerate(ax[0]):                                       # a slice at a time: it stays small in memory
        Y, Z = np.meshgrid(ax[1], ax[2], indexing="ij")
        f[i] = solid(np.stack([np.full(Y.size, x), Y.ravel(), Z.ravel()], 1)).reshape(Y.shape)
    f[:, :, 0] = np.maximum(f[:, :, 0], .001)
    f[:, 0] = np.maximum(f[:, 0], .001)
    f[:, -1] = np.maximum(f[:, -1], .001)
    f[0], f[-1] = np.maximum(f[0], .001), np.maximum(f[-1], .001)
    V, F, _, _ = measure.marching_cubes(f, 0.0, spacing=(c,) * 3)
    V, F = fast_simplification.simplify(V.astype("f4"), F.astype("i4"), 1 - 8500 / len(F), agg=3)
    V, F = m.outward(V.astype(float) + lo, F.astype(int))
    jaw = step(2.630, 2.612, V[:, 1]) * step(.12, .20, V[:, 2])
    out = [(V, F, FLESH, *blend(("head", "jaw"), (1 - jaw, jaw)), None)]
    add = lambda part, k, j: out.append((*part, k, j, None, None))  # noqa: E731
    rng = np.random.default_rng(3)
    arc = lambda x, z0: z0 - 4.6 * x * x  # noqa: E731
    for up, y0, z0, j, widths in ((1, 2.6350, .2745, "head", [.0136, .0112, .0116, .0106]), (-1, 2.6075, .2705, "jaw", [.0104, .0108, .0114, .0110])):
        for s in (1, -1):
            x = .0004
            for k, w in enumerate(widths):
                xc = x + w / 2
                x += w + .0004
                if (up, s, k) in ((-1, 1, 3),):                          # one is gone
                    continue
                h = (.030 if up > 0 else .025) * rng.uniform(.80, 1.04) * (1.14 if k == 2 else 1)
                a = np.arctan(9.2 * xc) * s
                pr = [(.36, -.5), (.44, -.2), (.50, .12), (.48, .34), (.40, .46), (.24, .50)] if k != 2 else [(.38, -.5), (.46, -.2), (.48, .08), (.38, .32), (.20, .50)]
                q = []
                for f_, t in pr:                                         # from the gum to the biting edge
                    for b in np.arange(8) / 8 * 2 * np.pi + .39:
                        q.append((np.cos(b) * w * f_ * 1.04, -up * t * h, np.sin(b) * w * (.42 - .22 * max(t, 0))))
                P, I = m.hull(np.array(q))
                R = np.array([[np.cos(a), 0, np.sin(a)], [0, 1, 0], [-np.sin(a), 0, np.cos(a)]])
                t = np.radians(rng.normal(0, 6.5))
                R = R @ np.array([[np.cos(t), -np.sin(t), 0], [np.sin(t), np.cos(t), 0], [0, 0, 1]])
                add(m.place((P, I), R, (s * xc, y0 + rng.normal(0, .0013), arc(xc, z0) - .0035 * (k == 3) - .0015 + rng.normal(0, .0012))), TEETH, j)
        x = np.linspace(-.041, .041, 33)                                # the gum creeps down between the teeth
        creep = .0022 * np.abs(np.sin(x * 262))
        add(m.tube(np.stack([x, y0 + up * (.0142 - creep), arc(np.abs(x), z0) - .0040 - .011 * (np.abs(x) / .054) ** 3 + .0010 * np.sin(x * 520 + 1)], 1), (.0080 + .4 * creep) * (1 - .45 * (np.abs(x) / .054) ** 2), 8), FLESH, j)
    # the dark behind the teeth, and the eyes
    add(m.place(m.outward(*m.lathe([(0, -.030), (.05, -.026), (.058, 0), (.05, .026), (0, .030)], 16, squash=.5)), np.eye(3), (0, 2.622, .205)), DARK, "head")
    for s in (1, -1):
        add(m.place(m.outward(*m.lathe([(0, -.0165), (.0095, -.0135), (.0155, -.006), (.0165, 0), (.0155, .006), (.0095, .0135), (0, .0165)], 14)), np.eye(3), (s * .074, 2.7600, .226)), EYE, "head")
    return out
