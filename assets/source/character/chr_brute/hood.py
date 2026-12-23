"""His head: a sack of hide pulled over a skull that is too big for it, sewn shut and split open again. Modelled as
a field (smooth unions and cuts), so that holes, folds and lips are where the sheet has them. Sculpt units.

  field(q)  < 0 inside;   marks(q)  masks for the paint;   parts(own)  what build_body.py puts on him
"""
import numpy as np
from skimage import measure

import fast_simplification
import rig
import shapes as S

EYES = np.array([(.0295, .3830, .0985), (-.0300, .3812, .0980)])
EYE_R = .0108
MOUTH = np.array([.001, .3175, .125])
CORNER = .040                                # half the width of his mouth


def blend(a, b, k):
    h = np.clip(.5 + .5 * (b - a) / k, 0, 1)
    return b * (1 - h) + a * h - k * h * (1 - h)


def egg(q, c, r):
    p = (q - np.asarray(c)) / np.asarray(r)
    n = np.linalg.norm(p, axis=1)
    return (n - 1) * np.min(r) * np.clip(n, .6, 1.4) ** .5


def carve(a, b, k):
    return -blend(-a, b, k)


def lips(x):
    """Upper and lower edge of the split, above and below the middle of the mouth: crooked."""
    t = np.clip(1 - (np.abs(x) / CORNER) ** 2.2, 0, 1)
    return .0125 * t ** .7 + .0022 * np.sin(x * 210 + 1), -.0195 * t ** .6 + .0025 * np.sin(x * 170)


def field(q, folds=True):
    x, y, z = q.T
    f = egg(q, (0, .402, .036), (.0700, .0760, .0830))                                   # skull
    f = blend(f, egg(q, (0, .335, .060), (.0600, .0580, .0690)), .030)                   # muzzle and jaw
    f = blend(f, egg(q, (0, .325, .012), (.0690, .0620, .0660)), .030)                   # the sack, full at the neck
    f = blend(f, egg(q, (0, .4085, .1020), (.0480, .0100, .0160)), .016)                 # brow
    for sx in (-1, 1):
        f = blend(f, egg(q, (sx * .041, .352, .092), (.017, .013, .018)), .016)          # cheekbones
    f = blend(f, egg(q, (0, .366, .1240), (.0085, .0170, .0120)), .012)                  # what is left of a nose
    if folds:
        r = np.hypot(x, y - .352)
        pull = np.sin(np.arctan2(y - .352, x) * 21 + 2.0 * np.sin(r * 90)) * np.exp(-((r - .052) / .020) ** 2) * (z > .03)
        drape = np.sin(y * 330 + 3 * np.sin(x * 40) + 1.8 * np.cos(z * 60)) * np.clip((.352 - y) / .05, 0, 1) * np.clip((.075 - z) / .05, 0, 1)
        f = f + .0011 * pull + .0016 * drape
    for e in EYES:
        f = carve(f, egg(q, e + [0, -.0010, .0190], (.0192, .0160, .0250)), .007)
        f = carve(f, np.linalg.norm(q - e, axis=1) - EYE_R * 1.18, .003)
    for sx in (-1, 1):
        f = carve(f, egg(q, (sx * .0052, .3560 - .001 * sx, .1330), (.0046, .0095, .0130)), .004)
    up, low = lips(x)
    v = y - MOUTH[1]
    slot = np.maximum(np.maximum(v - up, low - v), np.abs(x) - CORNER)
    slot = np.maximum(slot, .078 - z)
    return carve(f, slot, .005)


def mesh(cell=.0016):
    lo, hi = np.array([-.095, .235, -.075]), np.array([.095, .495, .155])
    n = np.ceil((hi - lo) / cell).astype(int)
    q = np.stack(np.meshgrid(*[lo[k] + np.arange(n[k]) * cell for k in range(3)], indexing="ij"), -1).reshape(-1, 3)
    f = np.concatenate([field(p) for p in np.array_split(q, 12)]).reshape(n)
    V, F, _, _ = measure.marching_cubes(f, 0.0)
    V = V * cell + lo
    g = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]])
    return V, F if np.einsum("ij,ij->", g, V[F].mean(1) - [0, .37, .03]) > 0 else F[:, ::-1]


def surface(p, off=0.0, way=(0, 0, 1)):
    """Points moved along `way` on to the hood from outside, folds left out."""
    p, way = np.atleast_2d(np.asarray(p, float)), S.unit(np.asarray(way, float))
    t = np.linspace(.16, -.10, 400)
    q = p[:, None] + t[None, :, None] * way
    f = field(q.reshape(-1, 3), False).reshape(len(p), -1)
    return p + way * t[np.argmax(f < off, 1)][:, None]


def jaw(q):
    """0..1: how far a point goes with the lower lip."""
    x, y, z = q.T
    t = lambda a, b, v: np.clip((v - a) / (b - a), 0, 1) ** 2 * (3 - 2 * np.clip((v - a) / (b - a), 0, 1))  # noqa: E731
    return t(.3225, .3110, y + .10 * np.maximum(np.abs(x) - .03, 0)) * t(.020, .070, z) * t(.255, .285, y)


def ball(c, r, n=16, m=11):
    t, a = np.meshgrid(np.linspace(0, np.pi, m), np.arange(n) / n * 2 * np.pi, indexing="ij")
    V = c + r * np.stack([np.sin(t) * np.cos(a), np.sin(t) * np.sin(a), np.cos(t)], -1).reshape(-1, 3)
    F = []
    for i in range(m - 1):
        for j in range(n):
            p, q = i * n + j, i * n + (j + 1) % n
            F += [[p, p + n, q + n]] * (i < m - 2) + [[p, q + n, q]] * (i > 0)
    return V, S.outward(V, np.array(F))


SEAM_PATHS = [                                # (way the points are pushed on to him, points)
    ((0, .35, 1), [(-.030, .470, .1), (-.026, .448, .1), (-.030, .425, .1), (-.036, .405, .1)]),                            # brow, his right
    ((0, .8, 1), [(-.030, .455, .09), (.0, .452, .09), (.030, .452, .09), (.052, .445, .08)]),
    ((1, .1, .2), [(.09, .458, .055), (.09, .430, .048), (.09, .400, .046), (.09, .370, .036), (.09, .342, .030)]),          # his left temple down to the jaw
    ((0, 1, -.2), [(.0, .45, .075), (0, .45, .040), (0, .45, .0), (0, .45, -.020)]),                                        # over the crown
    ((0, .1, -1), [(0, .462, 0), (0, .44, 0), (0, .41, 0), (0, .38, 0), (.002, .35, 0), (0, .325, 0)]),                     # and down the back
]


def seams():
    return [np.concatenate([surface([p], 0, w) for p in pts]) for w, pts in SEAM_PATHS]


def parts(count):
    """[(points, triangles, weights, kind, along)]"""
    J = {n: rig.INDEX[n] for n in ("Head", "jaw", "neck_01", "spine_03")}
    one = np.eye(len(rig.NAMES))
    out = []
    V, F = mesh()
    # the face gets its share of the triangles
    big = lambda z: 1 + .9 / (1 + np.exp(-(z - .070) / .010))  # noqa: E731
    c = np.array([0, .36, .06])
    s = big(V[:, 2])[:, None]
    table = np.linspace(-.1, .2, 3000)
    zz = np.cumsum(big(table)) * (table[1] - table[0])
    W_ = np.c_[(V[:, :2] - c[:2]) * s, np.interp(V[:, 2], table, zz)]
    p, F = fast_simplification.simplify(W_.astype("f4"), F.astype("i4"), target_count=count, agg=3)
    z = np.interp(p[:, 2], zz, table)
    V, F = np.c_[p[:, :2] / big(z)[:, None] + c[:2], z], F.astype(int)
    j = jaw(V)[:, None]
    nape = np.clip((.335 - V[:, 1]) / .06, 0, 1)[:, None] * np.clip((.055 - V[:, 2]) / .05, 0, 1)[:, None]
    W = (one[J["Head"]] * (1 - nape) + one[J["neck_01"]] * nape) * (1 - j) + one[J["jaw"]] * j
    out.append((V, F, W, "hood", V[:, 1] * rig.SCALE))
    for e in EYES:
        v, f = ball(e, EYE_R)
        out.append((v, f, np.repeat(one[J["Head"]][None], len(v), 0), "eye", 0 * v[:, 0]))
    # the back of his throat, and a tongue
    v, f = ball(np.array([0, MOUTH[1] - .002, .088]), .030, 14, 9)
    v = (v - [0, MOUTH[1], .088]) * [1.35, .85, .45] + [0, MOUTH[1], .088]
    out.append((v, f, np.repeat(one[J["Head"]][None], len(v), 0), "flesh", 0 * v[:, 0]))
    v, f = ball(np.array([0, 0, 0]), 1.0, 12, 8)
    v = v * [.017, .0065, .020] + [.003, MOUTH[1] - .0135, .103]
    v[:, 1] += -.12 * np.maximum(v[:, 2] - .108, 0)
    out.append((v, f, np.repeat(one[J["jaw"]][None], len(v), 0), "flesh", 0 * v[:, 0]))

    rng = np.random.default_rng(3)
    def add(made, w, kind):
        v, f, a = made
        out.append((v, f, np.repeat(w[None], len(v), 0), kind, np.broadcast_to(a, len(v)) * rig.SCALE))

    depth = lambda x: surface([(x, MOUTH[1] + (.022), .1)], 0)[0, 2]  # noqa: E731
    for side, n in ((1, 9), (-1, 8)):                                      # teeth, long and few
        for k, x in enumerate(np.linspace(-.031, .031, n)):
            up, low = lips(np.array([x]))
            z = depth(x) - .0085
            y = MOUTH[1] + (up[0] + .004 if side > 0 else low[0] - .004)
            L = rng.uniform(.012, .0185) * (1.25 if k in (1, n - 2) else 1) * (.86 if side < 0 else 1)
            add(S.spike((x, y, z - .002), (x * .96 + rng.uniform(-.002, .002), y - side * L, z + .003), .0030 * rng.uniform(.85, 1.15), (0, 0, .0015), 6, 6), one[J["Head"] if side > 0 else J["jaw"]], "tooth")
    # pins through both lips; some hold, some have torn out of one
    for x, lean, torn in ((-.036, .006, 0), (-.027, -.005, 0), (-.018, .004, 1), (-.0085, .002, 0), (.001, -.003, 0), (.0105, .005, 0), (.020, -.004, -1), (.029, .004, 0), (.0375, -.006, 0)):
        up, low = lips(np.array([x]))
        a = surface([(x - lean, MOUTH[1] + up[0] + .0085, .1)], .0004)[0]
        b = surface([(x + lean, MOUTH[1] + low[0] - .0090, .1)], .0004)[0]
        mid = (a + b) / 2 + [0, 0, .0035]
        if torn:
            a, b = (a, a * .25 + b * .75 + [.004, 0, .006]) if torn > 0 else (b, b * .3 + a * .7 + [-.004, 0, .007])
            mid = (a + b) / 2 + [0, 0, .004]
        t = np.linspace(0, 1, 7)[:, None]
        line = a * (1 - t) ** 2 + 2 * mid * t * (1 - t) + b * t * t
        line = np.concatenate([[line[0] - [0, 0, .004]], line, [line[-1] - [0, 0, .004]]])
        v, f, al = S.tube(line, .00115, 5)
        hang = np.clip((MOUTH[1] + .006 - v[:, 1]) / .016, 0, 1)[:, None] if not torn else np.full((len(v), 1), 0.0 if torn > 0 else 1.0)
        out.append((v, f, one[J["Head"]] * (1 - hang) + one[J["jaw"]] * hang, "wire", al * rig.SCALE))
    # long pins in the cheeks
    for p, d, L in (((-.052, .335, .08), (-.80, -.10, .55), .034), ((-.050, .322, .08), (-.75, -.45, .5), .036), ((-.046, .309, .08), (-.65, -.75, .4), .034), ((-.056, .350, .07), (-.95, .10, .4), .028),
                    ((.050, .330, .08), (.75, -.25, .55), .034), ((.046, .312, .08), (.62, -.70, .45), .036), ((.054, .345, .07), (.9, .10, .45), .030)):
        a = surface([p], 0, d)[0]
        d = S.unit(np.array(d))
        add(S.spike(a - d * .010, a + d * L, .0013, sides=5, n=4), one[J["Head"]] * .5 + one[J["jaw"]] * .5, "wire")
    # thorns of iron and horn through the sack
    for p, d, L, r in (((-.05, .438, .010), (-1, .55, -.1), .036, .0085), ((.05, .438, .010), (1, .55, -.1), .036, .0085), ((.06, .405, .000), (1, .1, -.3), .021, .0040), ((.06, .385, .005), (1, -.1, -.3), .018, .0036),
                       ((-.055, .41, -.02), (-1, .1, -.7), .019, .0038), ((.03, .455, -.01), (.55, 1, -.5), .017, .0036), ((.045, .425, -.025), (.8, .3, -.9), .020, .0038)):
        a = surface([p], 0, d)[0]
        d = S.unit(np.array(d))
        add(S.spike(a - d * .006, a + d * L, r, (0, .004, 0), 8, 7), one[J["Head"]], "horn")
    # a cord across his brow and cheek
    t = np.linspace(0, 1, 26)
    pts = np.stack([np.interp(t, [0, .45, .6, 1], [.052, .010, -.002, -.034]), np.interp(t, [0, .45, .6, 1], [.436, .398, .378, .352]), np.full(26, .1)], 1)
    v, f, al = S.tube(surface(pts, .0016, (0, .1, 1)), .0019, 5)
    out.append((v, f, np.repeat(one[J["Head"]][None], len(v), 0), "rope", al * rig.SCALE))
    # staples
    for line in seams():
        s = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))])
        for c in np.arange(.006, s[-1], .0105):
            p, q = (np.array([np.interp(c + e, s, line[:, k]) for k in range(3)]) for e in (-.003, .003))
            m = (p + q) / 2
            g = S.unit(np.array([(field((m + h)[None], False) - field((m - h)[None], False))[0] for h in np.eye(3) * .002]))
            on = S.unit(np.cross(g, S.unit(q - p)) + S.unit(q - p) * rng.uniform(-.3, .3))
            h = rng.uniform(.0058, .0085)
            add(S.tube(np.array([m + on * h * k + g * l for k, l in ((-1, -.002), (-.9, .0018), (0, .0021), (.9, .0018), (1, -.002))]), .0010, 4), one[J["Head"]], "wire")
    return out
