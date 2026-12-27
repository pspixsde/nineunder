"""Step 1: sculpts the swarmer's pieces and brings each down to its game mesh -> build/hive/swarmer_pieces.npz

Every piece exists once. What it has several of (legs, jaws, wing cases) is the same piece set in several places,
so all the texture goes to one of them. Measured off references/arena-2-swarmer.jpeg.
"""
import numpy as np
from scipy import ndimage

import swarmer_rig as rig
from sculpt import *

LEG = {"thigh": .118, "shin": .190, "foot": .080, "toe": .072}      # the lengths the leg is modelled with, hanging down
HEAD_TILT = rot([1, 0, 0], 24)
HEAD_AT = np.array([0, -.014, .194])


# ---- pieces: each returns dense P, I and what the painter wants to know about every point -----------------------

def seam(a, b, r):
    """Two solids as one, with a groove along the line where they meet."""
    return np.maximum(np.minimum(a, b), r - np.hypot(a, b))


def shield():
    mid, big = np.array([0, -.044, .106]), np.array([.124, .106, .112])
    zs, ws = [.030, .046, .062, .092, .116, .142, .162, .180], [.034, .062, .092, .112, .108, .084, .060, .026]

    def top(x, z):
        return mid[1] + big[1] * np.sqrt(np.maximum(1 - (x / big[0]) ** 2 - ((z - mid[2]) / big[2]) ** 2, .02))

    def f(P):
        s = np.abs(P[:, 0])
        A = np.stack([s, P[:, 1], P[:, 2]], 1)
        d = ball(P, mid, big)
        inner = seam(d + .0015, ball(A, (.038, .040, .104), (.0385, .0310, .044)), .0040)
        inner = seam(inner, ball(A, (.089, .008, .090), (.0225, .030, .029)), .0034)
        inner = seam(inner, ball(A, (.069, .016, .137), (.0225, .025, .0185)), .0032)
        w = np.interp(P[:, 2], zs, ws)
        d = smax(inner, s - w, .006)
        d = smax(d, .050 - P[:, 2], .006)
        d = smax(d, P[:, 2] - .160, .006)
        d = smax(d, -ball(P, mid - [0, .024, 0], big - .0), .005)                                       # hollow below
        zz = np.r_[np.linspace(.160, .052, 9)]
        rim = [(0, .160)] + [(np.interp(z, zs, ws) - .003, z) for z in zz] + [(0, .049)]
        rim = np.array([(x, top(x, z) - .001, z) for x, z in rim])
        return smin(d, limb(A, curve(rim, 40), .0055), .005)
    P, I = biggest(*march(f, (-.13, -.05, .03), (.13, .09, .185), .0012))
    P = relax(P, I, 10)
    N = normals(P, I)
    P = P + N * (.0016 * (cloud(P, 60, 3) - .5) + .0004 * (noise(P, 420, 2) - .5))[:, None]
    p, i = fewer(P, I, 40000)
    return P, I, {"relief": crest(carry(P, p, folds_on(p, i, .034, 5)))}


def head():
    def f(P):
        s = np.abs(P[:, 0])
        A = np.stack([s, P[:, 1], P[:, 2]], 1)
        d = smin(ball(P, (0, .010, -.012), (.049, .042, .047)), ball(P, (0, .004, .018), (.040, .034, .036)), .014)       # skull
        d = smax(d, -limb(A, [(0, .058, -.03), (0, .046, .020), (0, .022, .058)], .0050), .008)                           # split along the top
        d = smin(d, limb(A, [(.010, .030, .040), (.024, .022, .042), (.036, .004, .040)], [.0070, .0075, .0055]), .008)   # brows
        d = seam(d, ball(A, (.0375, .004, .012), (.0215, .0235, .0255)), .0034)                                          # blind swellings where eyes would be
        snout = smin(ball(P, (0, -.012, .040), (.022, .022, .026)), ball(A, (.0085, -.020, .054), (.0095, .015, .014)), .006)
        d = smin(d, snout, .007)
        d = smin(d, ball(A, (.0290, -.027, .034), (.0165, .0150, .0180)), .006)                                          # where the jaws sit
        d = smin(d, limb(A, [(.046, -.014, .010), (.034, -.018, .034), (.018, -.010, .054)], [.006, .0062, .0045]), .006)  # cheekbone
        d = smax(d, -limb(A, [(.0215, .006, .058), (.0150, .000, .067), (.0150, -.016, .070)], [.0036, .0045, .0020]), .004)     # a skull's empty sockets, narrow
        d = smax(d, -ball(A, (.0055, -.012, .067), (.0028, .0062, .008)), .002)                                          # nose holes
        d = smax(d, -limb(A, [(.013, -.020, .068), (.012, -.034, .066)], .0013), .002)
        d = smax(d, -ball(P, (0, -.040, .054), (.018, .011, .020)), .004)                                                # maw
        for x, l in ((.0042, .015), (.0112, .021), (.0180, .013)):
            d = smin(d, limb(A, [(x, -.026, .060), (x * 1.08, -.036, .066), (x * .9, -.030 - l, .064)], [.0040, .0030, .0005]), .0015)
        return smin(d, ball(P, (0, .002, -.040), (.036, .034, .026)), .012)                                              # neck
    P, I = biggest(*march(f, (-.075, -.065, -.075), (.075, .06, .085), .00095))
    P = relax(P, I, 4)
    N = normals(P, I)
    P = P + N * (.0009 * (cloud(P, 70, 7) - .5) + .0003 * (noise(P, 480, 2) - .5))[:, None]
    return P, I, {}


def jaw():
    c = curve([(0, 0, 0), (.028, -.003, .026), (.037, -.008, .062), (.022, -.012, .098), (-.010, -.014, .118)], 30)
    r = np.interp(np.linspace(0, 1, 30), [0, .12, .35, .62, .82, 1], [.0175, .0170, .0165, .0125, .0065, .0006])

    def f(P):
        flat = np.array([1, 1.55, 1])                                                   # flat, like a blade
        q, p = P * flat, c * flat
        d = limb(q, p, r)
        for k, l, b in ((8, .020, .5), (12, .030, .62), (16, .019, .5), (20, .024, .55), (24, .012, .4)):       # teeth of uneven length
            d = smin(d, limb(q, [p[k], p[k] + [-l * .62, 0, l * .05], p[k] + [-l, 0, l * .42]], [r[k] * .8, r[k] * b * .75, .0004]), .0025)
        d = smax(d, -limb(q, [p[3] + [r[3] * .7, .012, 0], p[12] + [r[12] * .75, .013, 0], p[22] + [r[22] * .7, .009, 0]], .0035), .004)     # a flute along its back
        return smin(d, ball(q, (0, 0, -.004), .0185), .004) / 1.25
    P, I = biggest(*march(f, (-.050, -.035, -.03), (.066, .025, .13), .0009))
    N = normals(P, I)
    along = np.clip(P[:, 2] / .118, 0, 1)
    P = P + N * (.0005 * (cloud(P * [1, 1, .4], 200, 4) - .5))[:, None]
    return P, I, {"along": along}


def feeler():
    c = curve([(0, 0, 0), (.022, -.010, .010), (.034, -.034, .020), (.036, -.060, .022)], 7)

    def f(P):
        d = np.full(len(P), 1e3, "f4")
        for k in range(6):
            a, b = c[k], c[k + 1]
            d = np.minimum(d, limb(P, [a + (b - a) * .08, a + (b - a) * .55, b], [.0026 - .0002 * k, .0030 - .0002 * k, .0040 - .00030 * k]))
        return smin(d, ball(P, (0, 0, 0), .0055), .002)
    return *biggest(*march(f, (-.012, -.072, -.012), (.048, .012, .034), .0008)), {}


def thorax():
    hips = [rig.LEGS[k][0] for k in "abc"]

    def f(P):
        s = np.abs(P[:, 0])
        A = np.stack([s, P[:, 1], P[:, 2]], 1)
        d = ball(P, (0, -.004, .004), (.062, .054, .088))
        d = smin(d, ball(P, (0, -.008, .120), (.044, .042, .052)), .02)
        d = smin(d, ball(A, (.046, .036, .006), (.022, .020, .026)), .012)              # the root of the wing
        d = smin(d, limb(A, [(.030, .050, .046), (.040, .050, .000), (.030, .040, -.046)], .012), .010)
        for h in hips:
            h = np.array(h)
            d = smin(d, ball(A, h * [.86, .9, 1], (.024, .025, .022)), .010)
            d = smax(d, -limb(A, [h * [1.02, 1.05, 1] + [.012, -.012, 0], h + [.03, -.03, 0]], .010), .006)
        for z in (.046, -.012, -.062):                                                   # creases between the rings of the chest
            q = P - [0, 0, z]
            d = smax(d, -(np.abs(q[:, 2]) - .0022 + .06 * np.maximum(P[:, 1], 0)), .010)
        return d
    P, I = biggest(*march(f, (-.095, -.09, -.105), (.095, .075, .185), .0013))
    P = relax(P, I, 3)
    N = normals(P, I)
    p, i = fewer(P, I, 40000)
    u = crest(carry(P, p, folds_on(p, i, .030, 9)))
    P = P + N * (.0060 * bulge(u) - .004 + .0016 * (cloud(P, 70, 5) - .5))[:, None]
    return P, I, {"relief": u}


TAIL = curve([(0, -.004, -.040), (0, -.008, -.120), (0, -.018, -.215), (0, -.036, -.300), (0, -.064, -.380)], 400)
RINGS = 9
COARSE = {}                                        # a thinner lattice over a dense one: the decimator chokes on their slivers


def lattice(P, shape, dv, du, pole, first):
    """Every dv-th row and du-th column of a closed-around grid of points, and its pole."""
    nv, nu = shape
    rows = np.unique(np.r_[np.arange(0, nv, dv), nv - 1])
    cols = np.arange(0, nu, du)
    G = P[first + rows[:, None] * nu + cols[None]].reshape(-1, 3)
    n, k = len(cols), np.arange(len(cols))
    I = [np.stack([np.full(n, len(G)), k, (k + 1) % n], 1)]
    for r in range(len(rows) - 1):
        a, b = r * n, (r + 1) * n
        I += [np.stack([a + k, b + k, b + (k + 1) % n], 1), np.stack([a + k, b + (k + 1) % n, a + (k + 1) % n], 1)]
    return np.concatenate([G, P[pole:pole + 1]]), np.concatenate(I)


def tail():
    nu, nv = 560, 760
    t = np.linspace(0, 1, nv)
    a = np.arange(nu) / nu * 2 * np.pi                                                   # 0 on top, pi/2 on its left
    T, A = np.meshgrid(t, a, indexing="ij")
    R = np.interp(T, [0, .06, .2, .42, .62, .8, .92, .98, 1], [.034, .064, .090, .103, .097, .072, .043, .022, .0])
    q = np.clip(T * 1.02 - .02, 0, 1) ** .92 * RINGS
    ring, w = np.floor(q), q - np.floor(q)
    top = .5 + .5 * np.cos(A)
    side = np.abs(np.sin(A))
    lap = np.clip(1 - np.abs(2 * np.clip(w * 1.04, 0, 1) - 1.12) ** 3.0, 0, 1) ** .6 * (1 - .9 * step(.93, 1.0, w))                                 # each ring swells towards its back edge and tucks under it
    h = .0085 * lap
    flank = np.hypot((np.abs(np.where(A > np.pi, 2 * np.pi - A, A)) - 1.45) * R / .017, (w - .52) / .40)
    h = h + .0062 * np.clip(1 - flank ** 2, 0, 1) ** .7 * (T > .05) * np.clip(R / .06, 0, 1)       # a swelling on either flank...
    d = np.hypot((np.abs(np.where(A > np.pi, 2 * np.pi - A, A)) - 1.45) * R, (w - .52) / RINGS * .42)
    h = h + (T > .06) * (T < .9) * (.0022 * np.exp(-((d - .0060) / .0018) ** 2) - .0065 * step(.0050, .0024, d))                # ...with a breathing hole in it
    belly = step(.2, -.6, np.cos(A))
    h = h + belly * .0012 * np.sin(w * 2 * np.pi * 3 + 2 * np.sin(A * 3))
    R = R + h * np.clip(R / .05, 0, 1)
    c = np.stack([np.interp(t, np.linspace(0, 1, 400), TAIL[:, k]) for k in range(3)], 1)
    d_ = unit(np.gradient(c, axis=0))
    up = unit(np.cross(d_, np.cross([0, 1, 0], d_)))
    lf = np.cross(up, d_)
    lf *= np.sign(lf[:, :1])
    P = c[:, None] + (R * np.cos(A) * .94)[..., None] * up[:, None] + (R * np.sin(A) * 1.03)[..., None] * lf[:, None]
    P = P.reshape(-1, 3)
    P[:, 1] -= .0
    k = np.arange(nu)
    I = []
    for r in range(nv - 1):
        x, y, x1, y1 = r * nu + k, (r + 1) * nu + k, r * nu + (k + 1) % nu, (r + 1) * nu + (k + 1) % nu
        I += [np.stack([x, y, y1], 1), np.stack([x, y1, x1], 1)]
    P = np.concatenate([P, c[:1]])
    I.append(np.stack([np.full(nu, len(P) - 1), k, (k + 1) % nu], 1))
    P, I = outward(P, np.concatenate(I))
    N = normals(P, I)
    P = P + N * (.0013 * (cloud(P, 75, 11) - .5) + .0003 * (noise(P, 420, 3) - .5))[:, None]
    z = np.r_[0.0]
    COARSE["tail"] = lattice(P, (nv, nu), 4, 5, len(P) - 1, 0)
    return P, I, {"pit": np.r_[(step(.0066, .0030, d) * (T > .06) * (T < .9)).ravel(), z], "ring": np.r_[w.ravel(), z], "belly": np.r_[belly.ravel(), z],
                  "along": np.r_[T.ravel(), z]}


def case():
    """The left wing case, shut."""
    nr, na = 230, 900
    r = np.linspace(0, 1, nr) ** .8
    a = np.arange(na) / na * 2 * np.pi
    R, A = np.meshgrid(r[1:], a, indexing="ij")
    k = R / (np.abs(np.cos(A)) ** 2.7 + np.abs(np.sin(A)) ** 2.7) ** (1 / 2.7)
    X, Y = np.r_[0, (k * np.cos(A)).ravel()], np.r_[0, (k * np.sin(A)).ravel()]
    rr = np.r_[0, R.ravel()]
    phi = np.radians(49 + 47.5 * X)
    z = -.135 + .197 * Y
    phi = phi - np.radians(13) * step(-.1, -1.0, Y) * (X * .5 + .5)                       # narrows towards its tip
    rho = np.clip(1 - np.abs((z + .120) / .228) ** 2.5, 1e-4, 1) ** (1 / 2.3)

    def at(lift):
        return np.stack([(.119 * rho + lift) * np.sin(phi) + .0012, -.004 + (.115 * rho + lift) * np.cos(phi), z], 1)
    base = at(0.0)
    I = [np.stack([np.zeros(na, int), 1 + np.arange(na), 1 + (np.arange(na) + 1) % na], 1)]
    for q in range(nr - 2):
        x, y = 1 + q * na + np.arange(na), 1 + (q + 1) * na + np.arange(na)
        x1, y1 = 1 + q * na + (np.arange(na) + 1) % na, 1 + (q + 1) * na + (np.arange(na) + 1) % na
        I += [np.stack([x, y, y1], 1), np.stack([x, y1, x1], 1)]
    I = np.concatenate(I)
    if np.mean(normals(base, I)[:, 1]) < 0:
        I = I[:, ::-1]
    edge = (1 - rr) * .085                                                                  # about how far from its rim
    cell = .0011
    field = folds_flat((300, 460), cell, .0250, 21, 70, .95)
    s, t = (phi * .112 + .03) / cell, (z + .37) / cell
    u = crest(field)
    u = ndimage.map_coordinates(ndimage.gaussian_filter(u, 1.0), [s, t], order=1, mode="wrap")
    wander = .012 * (noise(base, 34, 6) - .5)
    inside = step(.010, .019, edge + wander)
    fat = .75 + .5 * noise(base, 22, 8)
    lift = inside * (.0138 * fat * bulge(u) ** .85 - .0020) + .0030 * np.exp(-((edge - .0035) / .0030) ** 2)
    # veins that run out of the folds over the clear margin
    top = at(lift)
    n = normals(top, I)
    top = top + n * (.0007 * (cloud(top, 110, 4) - .5) * inside)[:, None]
    under = at(-.0055 - .001 * noise(base, 40, 3))
    m = len(top)
    rim = 1 + (nr - 2) * na + np.arange(na)
    r1 = np.roll(rim, -1)
    P = np.concatenate([top, under])
    J = np.concatenate([I, I[:, ::-1] + m, *(lambda a, b: (np.stack([a, a + m, b + m], 1), np.stack([a, b + m, b], 1)))(rim, r1)])
    if volume(P, J) < 0:
        J[2 * len(I):] = J[2 * len(I):, ::-1]
    z0 = np.zeros(m)
    a, b = (lattice(q, (nr - 1, na), 5, 10, 0, 1) for q in (top, under))
    n = na // 10
    r0 = len(a[0]) - 1 - n + np.arange(n)
    r1, k = np.roll(r0, -1), len(a[0])
    skirt = np.concatenate([np.stack([r0, r0 + k, r1 + k], 1), np.stack([r0, r1 + k, r1], 1)])
    low, tri = np.concatenate([a[0], b[0]]), np.concatenate([a[1], b[1][:, ::-1] + k, skirt])
    COARSE["case"] = low, tri
    return P, J, {"relief": np.r_[u * inside, z0], "edge": np.r_[edge, edge], "inner": np.r_[z0, z0 + 1], "inside": np.r_[inside, z0]}


def bone(length, r, bow=0.0, knob=1.0, hair=True):
    """A finger bone, from the joint above at 0 down to -length."""
    n = 14
    t = np.linspace(0, 1, n)
    c = np.stack([bow * np.sin(np.pi * t), -length * t, 0 * t], 1)
    w = r * np.interp(t, [0, .10, .24, .55, .80, .92, 1], [1.15 * knob, 1.18 * knob, .86, .74, .84, 1.22, 1.10])

    def f(P):
        d = limb(P, c, w)
        d = smin(d, ball(P, (0, -length * .955, r * .75), r * .82), r * .4)
        d = smin(d, ball(P, (0, -length * .955, -r * .75), r * .82), r * .4)
        return smax(d, -limb(P, [(r * 1.3, -length * .2, 0), (r * .98, -length * .5, 0), (r * 1.3, -length * .8, 0)], r * .28), r * .3)
    m = 2.4 * r + abs(bow)
    P, I = biggest(*march(f, (-m, -length - 2 * r, -m), (m, 2 * r, m), max(.0007, r / 12)))
    N = normals(P, I)
    P = P + N * (r * .07 * (cloud(P * [1, .35, 1], 130, 2) - .5) + r * .025 * (noise(P, 700, 3) - .5))[:, None]
    along = np.clip(-P[:, 1] / length, 0, 1)
    return P, I, {"joint": np.maximum(step(.10, .0, along), step(.95, 1.02, -P[:, 1] / length))}


def beads(length, r, n, claws):
    """Part of the foot: short joints that flare at their lower end; the last one ends in two hooks."""
    e = np.linspace(0, length * (.72 if claws else 1), n + 1)

    def f(P):
        d = np.full(len(P), 1e3, "f4")
        for k in range(n):
            a, b = e[k], e[k + 1]
            s = r * (1 - .10 * k)
            d = smin(d, limb(P, [(0, -a - .0015, 0), (0, -a - (b - a) * .5, 0), (0, -b + s * .9, 0)], [s * .62, s * .72, s * 1.15]), .0012)
        if claws:
            for x in (-1, 1):
                c = curve([(x * r * .5, -e[-1] + r * .6, 0), (x * r * 1.4, -length * .80, r * .9), (x * r * 1.7, -length * .95, r * 1.9), (x * r * 1.4, -length * 1.0, r * 3.6)], 9)
                d = smin(d, limb(P, c, np.linspace(r * .62, .0004, 9)), .001)
        return d
    P, I = biggest(*march(f, (-.022, -length - .012, -.018), (.022, .012, .034), .0007))
    claw = step(length * .74, length * .82, -P[:, 1]) if claws else np.zeros(len(P))
    return P, I, {"claw": claw, "joint": np.minimum(1, sum(np.exp(-((-P[:, 1] - x) / .0022) ** 2) for x in e[:n]))}


# ---- wings -----------------------------------------------------------------------------------------------------
# A wing lies flat: x along it from its hinge (0 .. 1 of SPAN), z behind it. The same curves cut the texture (swarmer_bake.py).
SPAN = .540


def wing_edges(s):
    """Front and back edge (m, + is forward) at s along the wing."""
    front = np.interp(s, [0, .1, .3, .55, .8, .93, 1], [.012, .018, .030, .040, .030, .004, -.052])
    back = np.interp(s, [0, .06, .2, .4, .6, .8, .93, 1], [-.022, -.060, -.145, -.188, -.182, -.146, -.102, -.056])
    return front, back


def wing_veins():
    """Polylines (s, z) with their thickness: the strong one along the front, and what branches off it."""
    s = np.linspace(0, 1, 24)
    f = wing_edges(s)[0]
    out = [(np.stack([s, f - .004], 1), .0062, .0014)]
    root = (.02, -.004)
    out.append((curve([root, (.22, .004), (.45, .008), (.70, .002), (.88, -.020)], 20), .0046, .0010))
    out.append((curve([(.16, .002), (.32, -.022), (.55, -.046), (.78, -.062), (.95, -.070)], 20), .0036, .0008))
    out.append((curve([(.10, -.004), (.24, -.044), (.42, -.090), (.62, -.122), (.80, -.138)], 20), .0034, .0008))
    out.append((curve([root, (.12, -.040), (.24, -.092), (.38, -.146), (.48, -.186)], 20), .0034, .0008))
    out.append((curve([root, (.06, -.040), (.13, -.090), (.18, -.138)], 14), .0028, .0008))
    for a, b in (((.30, .014), (.33, -.024)), ((.52, .010), (.55, -.046)), ((.70, .004), (.74, -.060)), ((.36, -.030), (.33, -.068)), ((.56, -.050), (.53, -.108)),
                 ((.40, -.088), (.35, -.134)), ((.62, -.054), (.70, -.128)), ((.19, -.030), (.17, -.066)), ((.46, .028), (.50, .006)), ((.84, -.018), (.88, -.066))):
        out.append((np.array([a, b]), .0016, .0011))
    return out


def ribs():
    """The three strongest veins as solid rods, so the wing keeps an edge from every side."""
    parts = []
    for line, a, b in wing_veins()[:4]:
        c = curve(np.stack([line[:, 0] * SPAN, 0 * line[:, 0], line[:, 1]], 1), 12)
        parts.append(rod(c, np.linspace(a * .62, b * .7, len(c)), 5))
    return join(parts)


def rod(c, r, n):
    t = unit(np.gradient(c, axis=0))
    x = unit(np.cross(t, [0, 1, 0]))
    y = np.cross(t, x)
    a = np.arange(n) / n * 2 * np.pi
    P = (c[:, None] + r[:, None, None] * (np.cos(a)[None, :, None] * x[:, None] + np.sin(a)[None, :, None] * y[:, None])).reshape(-1, 3)
    I, k = [], np.arange(n)
    for q in range(len(c) - 1):
        I += [np.stack([q * n + k, (q + 1) * n + k, (q + 1) * n + (k + 1) % n], 1), np.stack([q * n + k, (q + 1) * n + (k + 1) % n, q * n + (k + 1) % n], 1)]
    P = np.concatenate([P, c[:1], c[-1:]])
    I += [np.stack([np.full(n, len(P) - 2), k, (k + 1) % n], 1), np.stack([np.full(n, len(P) - 1), (len(c) - 1) * n + (k + 1) % n, (len(c) - 1) * n + k], 1)]
    return outward(P, np.concatenate(I))


def hairs(P, N, pick, length, seed):
    """Stiff bristles standing on some of the points."""
    rng = np.random.default_rng(seed)
    parts = []
    for i in rng.choice(np.flatnonzero(pick), 1 if pick.sum() < 2 else min(int(pick.sum()), length[1]), replace=False):
        l = length[0] * rng.uniform(.6, 1.3)
        d = unit(N[i] + np.array([0, .1, -.55]) + rng.normal(0, .2, 3))
        parts.append(rod(np.stack([P[i] - d * .002, P[i] + d * l * .55, P[i] + d * l + [0, -.12 * l, 0]]), np.array([.0010, .0007, .0001]), 3))
    return join(parts)


# ---- all of it -------------------------------------------------------------------------------------------------

BUDGET = {"shield": 1500, "head": 2600, "jaw": 900, "feeler": 260, "thorax": 1500, "tail": 2600, "case": 1900, "thigh": 240, "shin": 280, "foot": 170, "toe": 300}
MAKE = {"shield": shield, "head": head, "jaw": jaw, "feeler": feeler, "thorax": thorax, "tail": tail, "case": case,
        "thigh": lambda: bone(LEG["thigh"], .0105, .004), "shin": lambda: bone(LEG["shin"], .0082, .007, 1.12),
        "foot": lambda: beads(LEG["foot"], .0068, 2, False), "toe": lambda: beads(LEG["toe"], .0056, 2, True)}


def aim(a, b, hint):
    """Turns a bone modelled hanging down so that it points from a to b, its front (z) towards the hint."""
    y = -unit(np.subtract(b, a))
    z = unit(np.asarray(hint, float) - (np.asarray(hint, float) @ y) * y)
    return np.stack([np.cross(y, z), y, z], 1)


def places():
    """(piece, joint, turn, scale, place, mirrored) for everything it is put together from."""
    out = [("shield", "body", np.eye(3), 1.0, np.zeros(3), False), ("thorax", "body", np.eye(3), 1.0, np.zeros(3), False), ("tail", None, np.eye(3), 1.0, np.zeros(3), False),
           ("bristles", None, np.eye(3), 1.0, np.zeros(3), False), ("head", "head", HEAD_TILT, 1.0, HEAD_AT, False)]
    for s, m in (("l", False), ("r", True)):
        out.append(("case", f"case_{s}", np.eye(3), 1.0, np.zeros(3), m))
        out.append(("jaw", f"jaw_{s}", HEAD_TILT, 1.0, np.array(rig.J["jaw_l"][1]), m))
        out.append(("feeler", f"ant_{s}", HEAD_TILT, 1.0, np.array(rig.J["ant_l"][1]), m))
        out.append(("ribs", "wing_" + s, np.eye(3), 1.0, np.array(rig.J["wing1_l"][1]), m))
        for k, p in rig.LEGS.items():
            p = np.array(p)
            out_ = unit(p[1] - p[0]) * [1, 0, 1]
            for part, name, a, b in (("thigh", "hip", 0, 1), ("shin", "knee", 1, 2), ("foot", "foot", 2, 3), ("toe", "toe", 3, 4)):
                grow = np.linalg.norm(p[b] - p[a]) / LEG[part]
                fat = {"a": .95, "b": 1.0, "c": 1.12}[k]
                hint = np.cross(p[b] - p[a], np.cross(out_, [0, 1, 0])) if part == "thigh" else (out_ if part != "toe" else unit(p[4] - p[3]) * [1, 0, 1] + out_)
                out.append((part, f"{name}_{k}_{s}", aim(p[a], p[b], hint) * [fat, grow, fat], 1.0, p[a], m))
    return out


def main():
    BUILD.mkdir(parents=True, exist_ok=True)
    keep = {}
    for name, make in MAKE.items():
        P, I, extra = make()
        N = normals(P, I)
        p, i = fewer(*outward(*COARSE.get(name, (P, I))), BUDGET[name])
        say(f"{name:8s} {len(I):8d} -> {len(i)}")
        keep |= {f"{name}/P": P.astype("f4"), f"{name}/I": I.astype("i4"), f"{name}/p": p, f"{name}/i": i,
                 f"{name}/hollow": hollows(P, I, N).astype("f4")} | {f"{name}/x/{k}": np.asarray(v, "f4") for k, v in extra.items()}
        if name == "tail":
            pick = (extra["along"] > .55) & (np.abs(extra["ring"] - .8) < .06) & (N[:, 1] > -.3)
            keep["bristles/p"], keep["bristles/i"] = hairs(P, N, pick, (.026, 46), 2)
    keep["ribs/p"], keep["ribs/i"] = ribs()
    np.savez(BUILD / "swarmer_pieces.npz", **keep)
    count = {n: len(keep[f"{n}/i"]) for n in list(MAKE) + ["bristles", "ribs"]}
    say("triangles in all:", sum(count[p[0]] for p in places()))


if __name__ == "__main__":
    main()
