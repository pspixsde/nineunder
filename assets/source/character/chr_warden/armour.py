"""The Warden's plate, modelled piece by piece from references/warden-sheet-no-weapon-or-lantern.jpeg.

Every measure below was read off the sheet: 1 pixel of it (2576 wide) is 2.473 mm at rig.HEIGHT. Angles go round
the body from the front (0) to his left (+90). Pieces come back as (points, triangles, material, joints, weights,
uv or None): joints is a name for a rigid piece, or (N,4) indices with (N,4) weights for what bends.
"""
import numpy as np
from scipy.interpolate import PchipInterpolator as Curve
from scipy.ndimage import gaussian_filter1d

import mesh as m
import rig
from gear import CLOTH, IRON, KEY_RING_R, LEATHER, MAIL, RIVET, STEEL, chain, key, key_ring
from plates import Plate, band, buckle

R = np.radians
MAIL_TILE = .315                # metres one repeat of the ring texture covers


def mirror(piece):
    P, I, k, J, W, uv = piece
    swap = lambda n: n[:-2] + {"_l": "_r", "_r": "_l"}[n[-2:]] if n[-2:] in ("_l", "_r") else n  # noqa: E731
    if isinstance(J, str):
        J = swap(J)
    else:
        J = np.array([rig.INDEX[swap(n)] for n in rig.NAMES])[J]
    return P * [-1, 1, 1], I[:, ::-1], k, J, W, uv


def both(polygon):
    """The left half of an outline, middle to middle, and its mirror image."""
    p = np.asarray(polygon, float)
    q = p[::-1] * [-1, 1]
    return np.concatenate([p, q[np.abs(q[:, 0]) > 1e-6]])


def table(rows, soft=0.0):
    """Columns as smooth functions of the first one; soft: how far (metres) its corners are rounded."""
    a = np.array(rows, float)
    a = a[np.argsort(a[:, 0])]
    f = Curve(a[:, 0], a[:, 1:], extrapolate=False)
    lo, hi = a[0, 0], a[-1, 0]
    if soft:
        y = np.linspace(lo, hi, 300)
        f = Curve(y, gaussian_filter1d(f(y), soft / (y[1] - y[0]), axis=0, mode="nearest"))
    return lambda y: np.moveaxis(f(np.clip(y, lo, hi)), -1, 0)


def polar(a, rx, rz, n):
    """Radius of a superellipse at an angle from the front."""
    return (np.abs(np.sin(a) / rx) ** n + np.abs(np.cos(a) / rz) ** n) ** (-1 / n)


def blend(names, W):
    """(J, W) from a list of joints and a column of weights for each (at most four)."""
    W = np.stack(W, 1)
    W = W / W.sum(1, keepdims=True)
    J = np.tile([rig.INDEX[n] for n in names] + [0] * (4 - len(names)), (len(W), 1))
    return J, np.c_[W, np.zeros((len(W), 4 - len(names)))]


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


# ---- trunk -----------------------------------------------------------------------------------------
_CZ = .06
#            y     half width  front z  back z
_TRUNK = table([(1.36, .385, .335, -.315), (1.45, .400, .375, -.335), (1.53, .425, .440, -.350), (1.60, .440, .481, -.350), (1.712, .458, .503, -.345), (1.837, .458, .502, -.345),
                (1.93, .450, .470, -.358), (2.02, .440, .428, -.372), (2.10, .430, .405, -.388), (2.20, .420, .372, -.396), (2.30, .400, .325, -.390), (2.38, .352, .262, -.366),
                (2.44, .300, .205, -.330), (2.52, .235, .150, -.265)], .035)


def trunk(a, y, off=0.0):
    w, f, b = _TRUNK(y)
    rz = np.where(np.cos(a) > 0, f - _CZ, _CZ - b)
    r = polar(a, w, rz, 2.35)
    r = r + .010 * np.exp(-np.abs(r * np.sin(a)) / .030) * step(2.12, 1.95, y) * (np.cos(a) > 0)      # the keel of the belly
    r = r - .010 * np.exp(-((r * np.sin(a)) / .05) ** 2) * (np.cos(a) < 0) * step(1.7, 2.0, y)         # the groove of the back
    r = r + off
    return np.stack([np.sin(a) * r, y, np.cos(a) * r + _CZ], -1)


_U = .44                                     # metres to a radian round the trunk


def on_trunk(off, middle=0.0):
    return Plate(lambda uv: trunk(uv[:, 0] / _U + middle, uv[:, 1], off), (0, 1.9, _CZ))


def deg(points, u=_U):
    return [(R(a) * u, y) for a, y in points]


def gash(x, y, length, width, tilt, rng):
    """A torn slit, pointed at both ends."""
    t = np.linspace(-1, 1, 7)
    w = width / 2 * (1 - np.abs(t) ** 1.7) * (1 + rng.uniform(-.35, .35, 7))
    p = np.concatenate([np.stack([t * length / 2, w], 1), np.stack([t * length / 2, -w * .8], 1)[-2:0:-1]])
    c, s = np.cos(R(tilt)), np.sin(R(tilt))
    return p @ np.array([[c, s], [-s, c]]) + [x, y]


def torso():
    out = []
    rng = np.random.default_rng(4)
    add = lambda part, k, j: out.append((*part, k, j, None, None))  # noqa: E731
    f = on_trunk(.004)
    outline = both(deg([(0, 1.528), (18, 1.536), (40, 1.556), (70, 1.590), (94, 1.600), (95, 1.80), (92, 1.955), (84, 2.015), (75, 2.080), (70, 2.180), (68, 2.280), (62, 2.360), (50, 2.400), (0, 2.400)]))
    outline = outline[~((outline[:, 1] == 1.528) & (np.arange(len(outline)) > 0))]
    holes = [gash(.115, 1.735, .150, .020, 57, rng), gash(.165, 1.700, .085, .015, 40, rng), gash(-.120, 1.765, .070, .013, -50, rng), gash(-.215, 1.79, .04, .016, 20, rng)]
    lower = lambda uv, d: .010 * np.exp(-np.maximum(uv[:, 1] - 1.53, 0) / .018) * (uv[:, 1] < 1.62)  # noqa: E731
    add(f.cut(outline, holes, h=.030, rim=1, nicks=5, seed=1, lip=(.013, .005), flare=lower, dent=.0026, lines=[[(0, 1.54), (0, 2.12)]]), STEEL, "chest")
    add(f.rivets(deg([(s * a, y) for s in (-1, 1) for a, y in ((11, 1.945), (88, 1.66), (88, 1.90), (66, 2.05), (62, 2.20))]), .013), RIVET, "chest")
    b = on_trunk(.0, np.pi)
    outline = both(deg([(0, 1.690), (89, 1.690), (90, 1.90), (84, 1.985), (66, 2.030), (53, 2.110), (45, 2.240), (42, 2.360), (39, 2.47), (0, 2.50)]))
    add(b.cut(outline, [gash(.17, 2.02, .06, .012, -35, rng)], h=.032, rim=1, nicks=4, seed=2, lip=(.013, .005), dent=.0026), STEEL, "chest")
    # the band across the small of his back, its two lips turned out
    w = on_trunk(.013, np.pi)
    turned = lambda uv, d: .016 * np.exp(-np.minimum(uv[:, 1] - 1.632, 1.795 - uv[:, 1]) / .014)  # noqa: E731
    add(w.cut(both(deg([(0, 1.632), (93, 1.640), (94, 1.790), (0, 1.795)])), h=.028, rim=1, nicks=6, seed=3, flare=turned), STEEL, "spine")
    add(w.rivets(deg([(a, 1.665) for a in (-80, -52, -26, 0, 26, 52, 80)]), .010), RIVET, "spine")
    # the leather under the lip of the breastplate, and the belt
    for lo, hi, off, j in ((1.505, 1.560, -.010, "spine"), (1.425, 1.490, .012, "pelvis")):
        ring = lambda a, v, off=off: (trunk(a, v, off), np.stack([np.sin(a), 0 * a, np.cos(a)], -1))  # noqa: E731
        add(band(ring, lo, hi, .010, 60), LEATHER, j)
    ring = lambda a, v: (trunk(a, v, .012), np.stack([np.sin(a), 0 * a, np.cos(a)], -1))  # noqa: E731
    for a in (-34, -12, 14, 38, 62, -62):                                # stitched loops of the belt
        c = trunk(np.array([R(a)]), np.array([1.458]), .021)[0]
        n = m.unit(np.array([np.sin(R(a)), 0, np.cos(R(a))]))
        add(m.place(m.box((.026, .078, .010), .003), np.stack([np.cross([0, 1.0, 0], n), [0, 1.0, 0], n], 1), c), LEATHER, "pelvis")
    # a tongue of steel under either roundel, and what is left of a hook on one of them
    tab = on_trunk(.013)
    for s in (1, -1):
        c = np.array([s * R(40.5) * _U, 2.262])
        t = np.linspace(np.pi, 2 * np.pi, 11)
        add(tab.cut(np.concatenate([c + np.stack([np.cos(t) * .036, np.sin(t) * .036], 1), [c + [.030, .085], c + [-.030, .085]]]), h=.02, lip=(.007, .003), seed=2), STEEL, "chest")
        add(tab.rivets([c], .012, .005), RIVET, "chest")
    S, n = tab.at([(-R(40.5) * _U, 2.215)])
    q = np.linspace(0, 2 * np.pi, 15)[:-1]
    add(m.tube(S[0] + n[0] * .010 + np.stack([np.sin(q) * .021, np.cos(q) * .024, 0 * q], 1), .0042, 6, closed=True, up=(0, 0, 1)), IRON, "chest")
    add(m.tube(S[0] + n[0] * .012 + np.array([(0, -.020, 0), (.001, -.050, .001), (0, -.085, .004), (.010, -.100, .006), (.017, -.090, .006)]), [.005, .0045, .004, .0035, .002], 6), IRON, "chest")
    # mail under it all
    a, y = np.linspace(-np.pi, np.pi, 49), np.linspace(1.34, 2.46, 19)
    A, Y = np.meshgrid(a, y)
    A, Y = A.ravel(), Y.ravel()
    P = trunk(A, Y, -.026)
    I = m.grid(49, 19, closed_u=False)
    f_ = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]])
    I = I if (f_ * (P[I].mean(1) - [0, 1.9, _CZ])).sum() > 0 else I[:, ::-1]
    J, W = blend(("pelvis", "spine", "chest"), (step(1.62, 1.48, Y), step(1.48, 1.62, Y) * step(1.86, 1.72, Y), step(1.72, 1.86, Y)))
    out.append((P, I, MAIL, J, W, np.stack([A * .42 / MAIL_TILE, -Y / MAIL_TILE + .02 * np.sin(A * 7)], 1)))
    return out


# ---- gorget ----------------------------------------------------------------------------------------
def _collar(a, s, off=0.0, sink=0.0):
    """s 0..1: down the standing collar, 1..2: out over the shoulders."""
    c, sn = np.cos(a), np.sin(a)
    T = np.stack([.232 * sn, 2.585 - .130 * c - sink, .050 + .262 * c], -1)
    B = np.stack([.243 * sn, 2.505 - .130 * c, .050 + .272 * c], -1)
    front = np.maximum(c, 0) ** 1.5
    O = np.stack([.312 * sn, 2.478 - .185 * front - .022 * np.exp(-np.abs(a) / .16) + .015 * np.maximum(-c, 0), np.where(c > 0, .020 + .330 * c, .020 + .305 * c)], -1)
    s1, s2 = np.clip(s, 0, 1)[:, None], np.clip(s - 1, 0, 1)[:, None]
    P = T + (B - T) * s1 + (O - B) * s2
    n = m.unit(np.stack([sn, 0 * a, c], -1))
    up = np.array([0, 1.0, 0])
    k = np.exp(-((s - 1) / .22) ** 2)[:, None] * .010                                   # no sharp corner where they meet
    return P + (n * .5 + up) * k + n * off + up * (.014 * np.sin(np.pi * s2)) - n * (.010 * (1 - s1))


def gorget():
    out = []
    for half, sd in ((0.0, 5), (np.pi, 6)):
        w = .30
        for kind in ("inner", "outer", "cape"):
            if kind == "cape":
                L = .15 if half == 0 else .19
                g = Plate(lambda uv, L=L: _collar(uv[:, 0] / w + half, 1 + uv[:, 1] / L), (0, 2.2, 0))
                p = g.cut([(-R(91) * w, 0), (R(91) * w, 0), (R(91) * w, L), (0, L), (-R(91) * w, L)],
                          h=.026, nicks=7, seed=sd, lip=(.012, .005), rim=1)
                out.append((*p, STEEL, "chest", None, None))
                out.append((*g.rivets([(R(a) * w, L - .024) for a in (-78, -52, -26, 0, 26, 52, 78)], .0125), RIVET, "chest", None, None))
            else:
                off, sink, L = (.0, .0, .09) if kind == "inner" else (.019, .046, .055)
                g = Plate(lambda uv, off=off, sink=sink, L=L: _collar(uv[:, 0] / w + half, uv[:, 1] / L, off, sink), (0, 2.5, .05))
                out.append((*g.cut([(-R(91) * w, 0), (R(91) * w, 0), (R(91) * w, L * 1.05), (-R(91) * w, L * 1.05)], h=.028, nicks=3, seed=sd + 9, lip=(.010, .005), rim=1), STEEL, "chest", None, None))
    # the mail about his neck: a mantle that lies over the top of the shirt, under the steel, and fills the collar
    a, v = np.linspace(-np.pi, np.pi, 49), np.r_[np.linspace(0, 1, 15), 1.12, 1.26, 1.36]
    A, V = [q.ravel() for q in np.meshgrid(a, v)]
    c, sn = np.cos(A), np.sin(A)
    front = np.maximum(c, 0)
    knots = [0, .22, .42, .60, .80, 1.0, 1.12, 1.26, 1.36]            # and closes inside the helmet
    r = np.interp(V, knots, [.318, .262, .205, .168, .142, .125, .118, .080, .004])
    tall = np.interp(V, knots, [2.400, 2.452, 2.482, 2.512, 2.570, 2.640, 2.720, 2.790, 2.815]) - front * np.interp(V, knots, [.150, .125, .085, .040, .010, 0, 0, 0, 0])
    slack = np.sin(np.pi * np.clip(V / .85, 0, 1))                                      # it sags in folds where it is loose
    fold = slack * (.010 * np.sin(A * 7 + 2.2 * np.sin(A * 2)) + .006 * np.sin(A * 13 + V * 9))
    deep = np.interp(V, knots, [.020, .030, .042, .045, .045, .045, .050, .055, .055])
    P = np.stack([sn * (r + fold), tall + .6 * fold, deep + c * (r + fold) * 1.05], 1)
    J, W = blend(("chest", "neck", "head"), (step(.66, .36, V), step(.36, .66, V) * step(.97, .78, V), step(.78, .97, V)))
    out.append((P, m.grid(49, len(v), closed_u=False)[:, ::-1], MAIL, J, W, np.stack([A * .19 / MAIL_TILE, -(2.4 + V * .34) / MAIL_TILE], 1)))
    return out


# ---- helmet ----------------------------------------------------------------------------------------
_HZ = .075
_HELM = table([(2.40, .200, .225, .240), (2.47, .200, .226, .240), (2.54, .200, .229, .240), (2.62, .190, .231, .240), (2.70, .175, .232, .238), (2.735, .1715, .232, .230), (2.76, .170, .230, .212),
               (2.82, .1645, .220, .190), (2.86, .156, .206, .173), (2.90, .140, .184, .150), (2.93, .121, .158, .124), (2.96, .094, .121, .090), (2.98, .066, .084, .060), (2.992, .036, .045, .034), (2.998, .002, .002, .002)])


def helm(a, y, off=0.0):
    w, f, b = _HELM(y)
    r = polar(a, w, np.where(np.cos(a) > 0, f, b), 2.12) + off
    return np.stack([np.sin(a) * r, y, np.cos(a) * r + _HZ], -1)


_HC = np.array([0, 2.76, _HZ])


def _on_helm(uv, off, side):
    """Seen from his side: uv is laid out round the point straight out from the ear."""
    th = np.linalg.norm(uv, axis=1) / .20
    ph = np.arctan2(uv[:, 0], uv[:, 1])
    d = np.stack([side * np.cos(th), np.sin(th) * np.cos(ph), np.sin(th) * np.sin(ph)], 1)
    lo, hi = np.zeros(len(d)), np.full(len(d), .55)
    for _ in range(30):
        k = (lo + hi) / 2
        p = _HC + d * k[:, None]
        q = p - [0, 0, _HZ]
        w, f, b = _HELM(p[:, 1])
        a = np.arctan2(q[:, 0], q[:, 2])
        rr = np.where((p[:, 1] < 2.998), polar(a, w, np.where(np.cos(a) > 0, f, b), 2.12), 0)
        inside = np.hypot(q[:, 0], q[:, 2]) < rr
        lo, hi = np.where(inside, k, lo), np.where(inside, hi, k)
    return _HC + d * (lo + off)[:, None]


def _helm_uv(P, side):
    d = m.unit(np.asarray(P, float) - _HC)
    th = np.arccos(np.clip(d[:, 0] * side, -1, 1))
    n = np.hypot(d[:, 1], d[:, 2])
    return np.stack([d[:, 2] / n, d[:, 1] / n], 1) * (th * .20)[:, None]


def _face(points):
    """Points given as seen from the front (x, y) -> on the front of the helmet."""
    out = []
    A = np.linspace(0, np.pi / 2, 400)
    for x, y in points:
        q = helm(A, np.full(400, y))
        out.append(helm(np.array([np.interp(abs(x), q[:, 0], A)]) * np.sign(x + 1e-9), np.array([y]))[0])
    return np.array(out)


def helmet():
    out = []
    add = lambda part, k: out.append((*part, k, "head", None, None))  # noqa: E731
    rng = np.random.default_rng(9)
    for side in (1, -1):
        h = Plate(lambda uv, s=side: _on_helm(uv, 0, s), _HC)
        jag = [(0, 2.717), (.030, 2.708), (.050, 2.690), (.062, 2.686), (.066, 2.702), (.074, 2.680), (.088, 2.690), (.100, 2.683), (.108, 2.672), (.104, 2.640), (.109, 2.622), (.105, 2.600), (.113, 2.570), (.118, 2.535), (.127, 2.522),
               (.133, 2.498), (.148, 2.478)] if side > 0 else \
              [(0, 2.717), (.028, 2.710), (.055, 2.686), (.066, 2.676), (.071, 2.693), (.080, 2.676), (.098, 2.681), (.108, 2.668), (.106, 2.632), (.112, 2.612), (.108, 2.590), (.116, 2.552), (.124, 2.530), (.131, 2.505), (.146, 2.474)]
        front = _face([(x * side, y) for x, y in jag])
        low = np.array([helm(np.array([side * R(a)]), np.array([y]))[0] for a, y in ((52, 2.492), (60, 2.520), (70, 2.575), (84, 2.620), (105, 2.655), (130, 2.700), (155, 2.728), (179, 2.735))])
        over = np.array([helm(np.array([0.0 if k < 9 else np.pi]) + side * 1e-3, np.array([y]))[0] for k, y in enumerate(list(np.linspace(2.725, 2.994, 9)) + list(np.linspace(2.99, 2.745, 9)))])
        outline = _helm_uv(np.concatenate([front, low, over[::-1]]), side)
        t = np.linspace(0, 2 * np.pi, 15)[:-1]
        eye = [(side * (.079 + .0365 * np.cos(q) * (1 + .05 * np.sin(3 * q))), 2.762 + (.0255 * np.sin(q) + .006 * np.cos(q)) * (1 + .10 * np.cos(5 * q + side))) for q in t]
        holes = [_helm_uv(_face(eye), side)]
        # punched through: two holes over the brow, and a split that runs up the crown
        for x, y, r in ((.062, 2.838, .0085), (.118, 2.850, .0070)) if side > 0 else ((.047, 2.835, .0055),):
            holes.append(_helm_uv(_face([(side * x + r * np.cos(q), y + r * np.sin(q)) for q in t[::2]]), side))
        c = _helm_uv(_face([(side * .135, 2.885 if side > 0 else 2.878)]), side)[0]
        holes.append(gash(*c, .075 if side > 0 else .058, .011, 62 * side + 20, rng))
        flare = lambda uv, d: .010 * np.exp(-d / .022) * (uv[:, 1] < -.02) * (uv[:, 0] < -.09)  # noqa: E731  the lip over his nape
        add(h.cut(outline, holes, t=.0065, h=.019, lip=(.0085, .0032), nicks=5, seed=20 + side, rim=.3, dent=.0014, flare=flare), STEEL)
        ear = Plate(lambda uv, s=side: _on_helm(uv, .006, s), _HC)
        e = _helm_uv(np.array([[side * .17, 2.779, .051]]), side)[0]
        q = np.linspace(0, 2 * np.pi, 25)[:-1]
        add(ear.cut(np.stack([e[0] + .034 * np.cos(q), e[1] + .034 * np.sin(q) - .030 * np.maximum(-np.sin(q), 0) ** 3], 1), h=.016, lip=(.007, .003), seed=2), STEEL)
        add(ear.rivets([e], .0115, .006), RIVET)
        nail = _helm_uv(np.array([helm(np.array([side * R(a)]), np.array([y]))[0] for a, y in ((36, 2.700), (47, 2.560), (75, 2.640), (118, 2.708), (42, 2.810))]), side)
        add(h.rivets(nail, .0065), RIVET)
    # the riveted band from brow to nape
    prof = np.concatenate([[(0, y) for y in np.r_[np.linspace(2.712, 2.93, 12), 2.955, 2.975, 2.988]], [(0, 2.998)], [(np.pi, y) for y in np.r_[2.988, 2.975, 2.955, np.linspace(2.93, 2.755, 9)]]])
    mid = helm(prof[:, 0], prof[:, 1])
    s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(mid, axis=0), axis=1))]
    crest = Curve(s, mid)
    tan = crest.derivative()

    def strip(uv):
        q = np.clip(uv[:, 1], 0, s[-1])
        t = m.unit(tan(q))
        n = np.cross(t, [1.0, 0, 0])
        n *= np.sign((n * (crest(q) - _HC)).sum(1))[:, None]
        return crest(q) + n * (.0075 - .9 * uv[:, :1] ** 2 / .20) + np.array([1.0, 0, 0]) * uv[:, :1]
    b = Plate(strip, _HC)
    w = .0245
    add(b.cut([(-w, .003), (w, .003), (w, s[-1]), (-w, s[-1])], t=.010, h=.018, lip=(.006, .0022), nicks=3, seed=3, rim=.0, dent=.0008), STEEL)
    add(b.rivets([(0, v) for v in np.linspace(.030, s[-1] - .04, 10)], .0115), RIVET)
    return out


# ---- shoulders -------------------------------------------------------------------------------------
_SC = np.array([.372, 2.345, -.090])                     # the middle of the shoulder guard
_SA = np.array([.318, .292, .283])


def _dome(uv, off=0.0):
    th = np.linalg.norm(uv, axis=1) / .30
    ph = np.arctan2(uv[:, 0], uv[:, 1])
    d = np.stack([np.cos(th), np.sin(th) * np.cos(ph), np.sin(th) * np.sin(ph)], 1)
    n = 2.35
    r = ((np.abs(d) / (_SA + off)) ** n).sum(1) ** (-1 / n)
    return _SC + d * r[:, None]


def _dome_uv(P):
    d = m.unit(np.asarray(P, float) - _SC)
    n = np.maximum(np.hypot(d[:, 1], d[:, 2]), 1e-9)
    return np.stack([d[:, 2] / n, d[:, 1] / n], 1) * (np.arccos(np.clip(d[:, 0], -1, 1)) * .30)[:, None]


class Limb:
    """Round a straight line from A to B: angle 0 points away from the body, + to the front."""

    def __init__(self, A, B, out=(1, 0, 0), y=None):
        self.A, self.B = np.asarray(A, float), np.asarray(B, float)
        self.L = np.linalg.norm(self.B - self.A)
        self.d = m.unit(self.B - self.A) if y is None else m.unit(y)
        o = np.asarray(out, float)
        self.o = m.unit(o - (o @ self.d) * self.d)
        self.f = np.cross(self.d, self.o)
        if self.f[2] < 0:
            self.f = -self.f

    def dir(self, a):
        return np.cos(a)[:, None] * self.o + np.sin(a)[:, None] * self.f

    def at(self, a, t, r):
        return self.A + t[:, None] * self.d + self.dir(a) * np.broadcast_to(r, a.shape)[:, None]


def shoulder(seed):
    out = []
    rng = np.random.default_rng(seed)
    add = lambda part, k, j: out.append((*part, k, j, None, None))  # noqa: E731
    G = Plate(_dome, _SC)
    rim = [(np.sin(R(p)) * 1.50 * .30, np.cos(R(p)) * 1.50 * .30) for p in np.linspace(-104, 98, 24)]          # against the standing plate
    low = _dome_uv([(.500, 2.268, .175), (.545, 2.232, .135), (.640, 2.300, .080), (.700, 2.352, .000), (.715, 2.366, -.110), (.700, 2.356, -.220), (.640, 2.312, -.300), (.550, 2.255, -.350), (.480, 2.285, -.365)])
    q = np.linspace(0, 2 * np.pi, 5)[:-1]
    holes = [_dome_uv([(.64, y, z)])[0] + np.stack([np.cos(q), np.sin(q)], 1) * .017 for z, y in ((-.005, 2.452), (-.212, 2.458))]
    lip = _dome_uv([(.72, 2.36, -.10)])[0]
    turned = lambda uv, d: .030 * np.exp(-d / .024) * step(-.02, -.10, uv[:, 1] - .10) * (np.abs(uv[:, 0]) < .30)  # noqa: E731
    add(G.cut(np.concatenate([rim, low]), holes, t=.008, h=.027, lip=(.012, .0045), nicks=9, seed=seed, dent=.0026, flare=turned, rim=1), STEEL, "pauldron_l")
    for z, y, L, r in ((.082, 2.523, .115, .031), (-.105, 2.590, .150, .034), (-.300, 2.523, .115, .031)):
        add(G.spike(_dome_uv([(.60, y, z)])[0], L * rng.uniform(.94, 1.06), r, (.15, .35, 0)), IRON, "pauldron_l")
    add(G.rivets(_dome_uv([(.66, 2.385, .055), (.55, 2.295, .150), (.66, 2.385, -.255), (.55, 2.31, -.340), (.70, 2.402, -.10)]), .012), RIVET, "pauldron_l")
    edge = [(np.sin(R(p)) * 1.40 * .30, np.cos(R(p)) * 1.40 * .30) for p in np.linspace(-98, 92, 9)]
    add(Plate(lambda uv: _dome(uv, .005), _SC).cut([(x * k, y * k) for k, ps in ((1.05, 1), (.945, -1)) for x, y in [(np.sin(R(p)) * 1.40 * .30, np.cos(R(p)) * 1.40 * .30) for p in np.linspace(-102, 96, 26)[::ps]]],
                                                    h=.026, lip=(.008, .003), nicks=2, seed=seed + 5), STEEL, "pauldron_l")
    # the plate that stands up beside his neck
    c = np.array([0, 2.345, -.090])

    def stand(uv):
        p, r = uv[:, 0] / .33, .262 + uv[:, 1]
        x = .408 - .52 * uv[:, 1] - .052 * (np.abs(p) / 1.75) ** 2.2
        return c + np.stack([x, np.cos(p) * r, np.sin(p) * r], 1)
    S = Plate(stand, (1.2, 2.45, -.09))                                    # its smooth face looks at his neck
    S.sign = 0
    top = [(p, .112 - .050 * (abs(p) / 112) ** 3.0) for p in np.linspace(-108, 102, 20)]
    piece = S.cut([(R(p) * .33, v) for p, v in top] + [(R(102) * .33, .0), (0, -.008), (-R(108) * .33, .0)], t=.013, h=.027, lip=(.012, .004), nicks=10, seed=seed + 1, rim=1)
    add(piece, STEEL, "pauldron_l")
    # two lames under it
    arm = Limb(rig.rest("upperarm_l"), rig.rest("forearm_l"))
    for t0, t1, r0, r1, j, sd in ((.060, .222, .212, .219, "pauldron_l", 2), (.165, .312, .196, .207, "upperarm_l", 3)):
        A = Plate(lambda uv, t0=t0, t1=t1, r0=r0, r1=r1: arm.at(uv[:, 0] / .2, uv[:, 1], np.interp(uv[:, 1], [t0, t1], [r0, r1])), arm.A + arm.d * .2)
        turned = lambda uv, d, t1=t1: .012 * np.exp(-(t1 - uv[:, 1]) / .012) * (d < .05)  # noqa: E731
        ends = [(-104, t1 - .052), (-92, t1 - .020), (-50, t1 - .012), (0, t1), (50, t1 - .012), (88, t1 - .026), (100, t1 - .060)]
        add(A.cut([(R(a) * .2, t) for a, t in ends] + [(R(96) * .2, t0), (-R(100) * .2, t0)], t=.007, h=.028, lip=(.011, .004), nicks=6, seed=seed + sd, flare=turned, rim=1), STEEL, j)
        add(A.rivets([(R(a) * .2, t1 - .042) for a in (-84, 78)], .0115), STEEL, j)
    # the roundel over the front of the armpit
    n = m.unit([.50, -.05, .86])
    D = np.array([.392, 2.338, .232])
    pr = [(0, -.012), (.080, -.012), (.086, -.004), (.086, .004), (.080, .0085), (.073, .004), (.045, .012), (.020, .015), (.019, .021), (.012, .028), (0, .030)]
    add(m.place(m.outward(*m.lathe(pr, 28)), m.basis(n), D), STEEL, "clavicle_l")
    x = m.basis(n)
    add(m.join([m.place(m.rivet(.0055, 7), x, D + x[:, 0] * np.sin(q) * .064 + x[:, 2] * np.cos(q) * .064 + n * .0085) for q in rng.uniform(0, .5) + np.arange(5) / 5 * 6.28]), RIVET, "clavicle_l")
    return out


# ---- arms ------------------------------------------------------------------------------------------
def arm(seed):
    out = []
    add = lambda part, k, j: out.append((*part, k, j, None, None))  # noqa: E731
    S, E, H = rig.rest("upperarm_l"), rig.rest("forearm_l"), rig.rest("hand_l")
    U, F = Limb(S, E), Limb(E, H)
    # the mail sleeve, bunched over the elbow
    path = m.polyline([[.170, 2.360, -.075], [.300, 2.395, -.095], S + [-.045, .030, .005], S + (E - S) * .10, S + (E - S) * .55, E + [.012, -.004, -.012], E + (H - E) * .45, E + (H - E) * .8], .021)
    t = np.r_[0, np.cumsum(np.linalg.norm(np.diff(path, axis=0), axis=1))]
    k0 = np.argmin(np.linalg.norm(path - E, axis=1))
    g = t - t[k0]                                                       # metres down the arm, from the elbow
    top = g[0]
    n = 34
    a = np.arange(n + 1) / n * 2 * np.pi
    T = m.unit(np.gradient(path, axis=0))
    r = np.interp(g, [top, top + .10, top + .22, -.33, -.20, -.10, 0, .10, .20, .40], [.105, .135, .158, .170, .152, .146, .142, .134, .118, .104])
    rows = []
    for k in range(len(path)):
        o = m.unit(U.o * 1.0 - (U.o @ T[k]) * T[k])
        fr = np.cross(T[k], o)
        bunch = .0085 * np.sin(g[k] * 92 + 1.6 * np.sin(a) + .8 * np.sin(2 * a + 1)) * np.interp(g[k], [-.30, -.20, .12, .2], [0, 1, 1, .2]) + .004 * np.sin(3 * a + g[k] * 40)
        rows.append(path[k] + ((np.cos(a)[:, None] * o + np.sin(a)[:, None] * fr) * (r[k] + bunch)[:, None]))
    P = np.concatenate(rows)
    I = m.grid(n + 1, len(path), closed_u=False)
    c = np.repeat(path, n + 1, 0)
    fn = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]])
    I = I if (fn * (P[I].mean(1) - c[I].mean(1))).sum() > 0 else I[:, ::-1]
    G = np.repeat(g, n + 1)
    low = step(-.085, .085, G)
    cl = step(-.36, -.52, G)
    ch = step(top + .20, top + .06, G)
    J, W = blend(("chest", "clavicle_l", "upperarm_l", "forearm_l"), (ch, cl * (1 - ch), (1 - cl) * (1 - low), low))
    out.append((P, I, MAIL, J, W, np.stack([np.tile(a, len(path)) * .150 / MAIL_TILE + .010 * np.sin(G * 31), G / MAIL_TILE + .014 * np.sin(np.tile(a, len(path)) * 3 + G * 9)], 1)))
    # a strap over the sleeve
    ring = lambda a, v: (U.at(a, v, .158), U.dir(a))  # noqa: E731
    add(band(ring, .330, .366, .007, 34), LEATHER, "upperarm_l")
    q = np.array([R(100)])
    add(buckle(U.at(q, np.array([.348]), .167)[0], U.dir(q)[0], np.cross(U.d, U.dir(q)[0])), IRON, "upperarm_l")
    # the elbow
    K = Limb(E, H, y=U.d + F.d)
    tip = np.arctan2(m.unit([.30, 0, -.95]) @ K.f, m.unit([.30, 0, -.95]) @ K.o)

    def cop(uv):
        b, v = uv[:, 0] / .17, uv[:, 1]
        r = .168 + .034 * np.exp(-(b / .55) ** 2) * np.exp(-np.abs(v) / .075) + .014 * np.exp(-np.abs(v) / .03) * np.exp(-(b / 1.3) ** 2) - .06 * np.maximum(np.abs(v) - .09, 0)
        return K.at(b + tip, v, r)
    C = Plate(cop, E)
    half = [(-128, .030), (-95, .044), (-62, .080), (-30, .108), (0, .118), (30, .110), (66, .084), (92, .092), (112, .070), (134, .034)]
    turned = lambda uv, d: .010 * np.exp(-d / .014) * (np.abs(uv[:, 0]) < .30)  # noqa: E731
    add(C.cut([(R(b) * .17, -v) for b, v in half] + [(R(b) * .17, v) for b, v in half[::-1]], t=.008, h=.026, lip=(.012, .0045), nicks=9, seed=seed + 4, flare=turned, rim=1, lines=[[(-.30, 0), (.30, 0)]]), STEEL, "couter_l")
    add(C.rivets([(R(b) * .17, v) for b, v in ((78, .050), (84, .005), (80, -.045), (-70, .045), (-70, -.045))], .011), RIVET, "couter_l")
    ring = lambda a, v: (K.at(a, v, .160), K.dir(a))  # noqa: E731
    add(band(ring, -.022, .026, .009, 40), LEATHER, "couter_l")
    # the forearm: a leather sleeve, a flared plate over the outside of it, two straps
    pr = lambda v: np.interp(v, [.10, .16, .30, .40, .46], [.128, .126, .112, .104, .104])  # noqa: E731
    a = np.arange(30) / 30 * 2 * np.pi
    vs = np.linspace(.115, .445, 9)
    P = np.concatenate([F.at(a, np.full(30, v), pr(v)) for v in vs] + [F.at(a, np.full(30, .115), .110)])
    order = np.r_[9, np.arange(9)]
    P = P.reshape(10, 30, 3)[order].reshape(-1, 3)
    I = m.grid(30, 10)
    fn = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]])
    I = I if (fn * (P[I].mean(1) - F.A - ((P[I].mean(1) - F.A) @ F.d)[:, None] * F.d)).sum() > 0 else I[:, ::-1]
    end = len(P) - 30
    P = np.concatenate([P, [F.A + F.d * .445]])
    k = np.arange(30)
    cap = np.stack([k + end, (k + 1) % 30 + end, np.full(30, len(P) - 1)], 1)
    if np.cross(P[cap[0, 1]] - P[cap[0, 0]], P[cap[0, 2]] - P[cap[0, 0]]) @ F.d < 0:
        cap = cap[:, ::-1]
    add((P, np.concatenate([I, cap])), LEATHER, "forearm_l")
    prof = Curve([.02, .06, .11, .20, .30, .37, .42, .455], [.178, .163, .150, .139, .131, .131, .140, .156])

    def vam(uv):
        b = uv[:, 0] / .145
        return F.at(b + .12, uv[:, 1], prof(np.clip(uv[:, 1], .02, .455)) + .010 * np.exp(-np.abs(b) / .12))
    V = Plate(vam, F.A + F.d * .25)
    edge = [(-94, .070), (-60, .046), (-20, .036), (20, .036), (60, .048), (90, .074), (86, .20), (82, .32), (88, .425), (50, .436), (0, .452), (-50, .440), (-92, .428), (-84, .32), (-88, .20)]
    add(V.cut([(R(b) * .145, v) for b, v in edge], t=.008, h=.028, lip=(.012, .0048), nicks=9, seed=seed + 6, dent=.0022, lines=[[(0, .04), (0, .45)]], rim=1), STEEL, "forearm_l")
    add(V.rivets([(R(b) * .145, v) for b, v in ((-72, .095), (-30, .072), (30, .072), (70, .10), (-70, .405), (66, .40), (64, .25), (-66, .25))], .011), RIVET, "forearm_l")
    for v in (.185, .335):
        ring = lambda a, w: (F.at(a, w, np.array([pr(x) for x in w])), F.dir(a))  # noqa: E731
        add(band(ring, v - .019, v + .019, .0075, 34), LEATHER, "forearm_l")
        q = np.array([R(132)])
        add(buckle(F.at(q, np.array([v]), pr(v) + .009)[0], F.dir(q)[0], np.cross(F.d, F.dir(q)[0])), IRON, "forearm_l")
    return out


# ---- hips and legs -----------------------------------------------------------------------------------
def tasset(seed):
    def f(uv):
        a, y = uv[:, 0] / .42, uv[:, 1]
        k = (1.52 - y) / .40
        r = polar(a, .492 + .098 * k + .02 * k * k, .362 + .012 * k, 2.1)
        return np.stack([np.sin(a) * r, y, np.cos(a) * r], 1)
    T = Plate(f, (0, 1.3, 0))
    p = [(43, 1.485), (90, 1.555), (138, 1.500), (140, 1.38), (134, 1.36), (137, 1.215), (118, 1.170), (92, 1.108), (66, 1.165), (47, 1.205), (50, 1.340), (42, 1.375)]
    turned = lambda uv, d: .012 * np.exp(-d / .014) * (uv[:, 1] < 1.24)  # noqa: E731
    uv = [(R(a) * .42, y) for a, y in p]
    riv = [(R(a) * .42, y) for a, y in ((49, 1.455), (55, 1.375), (55, 1.235), (131, 1.470), (128, 1.36), (130, 1.24), (92, 1.165))]
    rng = np.random.default_rng(seed)
    return [(*T.cut(uv, [gash(R(105) * .42, 1.40, .09, .010, 60, rng)], t=.009, h=.030, lip=(.013, .005), nicks=9, seed=seed + 7, flare=turned, dent=.0026, rim=1), STEEL, "tasset_l", None, None),
            (*T.rivets(riv, .0125), RIVET, "tasset_l", None, None),
            *[(*m.place(m.box((.045, .13, .012), .004), m.basis((0, 1, 0), (np.sin(R(a)), 0, np.cos(R(a)))), f(np.array([[R(a) * .42, 1.512]]))[0] - [0, 0, 0]), LEATHER, "pelvis", None, None) for a in (62, 90, 118)]]


#             y     cx    rx    cz     rz
_LEG = table([(1.42, .200, .200, -.005, .250), (1.15, .295, .172, .000, .222), (1.00, .333, .152, .004, .205), (.90, .345, .142, .000, .190), (.80, .350, .134, -.012, .172), (.70, .345, .132, -.050, .160),
              (.60, .338, .140, -.080, .165), (.42, .351, .125, -.100, .140), (.30, .367, .108, -.100, .125), (.20, .380, .105, -.100, .125), (.10, .390, .105, -.105, .130)], .02)
_GREAVE = table([(.72, .340, .160, -.085, .180), (.627, .337, .172, -.080, .188), (.515, .342, .169, -.090, .192), (.42, .351, .157, -.100, .172), (.30, .367, .133, -.100, .150), (.23, .376, .137, -.100, .160), (.17, .382, .152, -.100, .178),
                 (.10, .386, .170, -.100, .200)], .020)
_KNEE = table([(.48, .346, .150, .010, .108), (.56, .348, .153, .015, .135), (.62, .350, .155, .018, .162), (.70, .352, .157, .020, .202), (.777, .352, .158, .020, .222), (.85, .352, .156, .020, .219), (.90, .350, .158, .020, .226), (.96, .350, .162, .020, .238)], .014)


def leg_at(tab, a, y, off=0.0, keel=0.0):
    cx, rx, cz, rz = tab(y)
    r = polar(a, rx, rz, 2.2) + off + keel * np.exp(-np.abs(a) / .11)
    return np.stack([cx + np.sin(a) * r, y, cz + np.cos(a) * r], -1)


def leg(seed):
    out = []
    add = lambda part, k, j: out.append((*part, k, j, None, None))  # noqa: E731
    w = .17
    # trousers, creased behind the knee
    a, y = np.linspace(-np.pi, np.pi, 31), np.linspace(1.42, .56, 30)
    A, Y = [q.ravel() for q in np.meshgrid(a, y)]
    fold = .007 * np.sin(Y * 62 + 1.7 * np.sin(A) + np.sin(2 * A)) * step(1.15, .95, Y) + .004 * np.sin(5 * A + Y * 14)
    P = leg_at(_LEG, A, Y, fold)
    J, W = blend(("pelvis", "thigh_l", "shin_l"), (step(1.28, 1.42, Y), step(1.42, 1.28, Y) * step(.72, .88, Y), step(.88, .72, Y)))
    I = m.grid(31, 30, closed_u=False)
    fn = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]])
    c = np.stack([_LEG(Y)[0], Y, _LEG(Y)[2]], 1)
    I = I if (fn * (P[I].mean(1) - c[I].mean(1))).sum() > 0 else I[:, ::-1]
    out.append((P, I, CLOTH, J, W, None))
    plate = lambda tab, off, keel, mid=0.0: Plate(lambda uv: leg_at(tab, uv[:, 0] / w + mid, uv[:, 1], off, keel), (.35, .7, -.02))  # noqa: E731
    o = lambda pts: [(R(a) * w, y) for a, y in pts]  # noqa: E731
    # boiled leather over the thigh
    C = plate(_LEG, .018, .0)
    add(C.cut(o([(-92, 1.24), (100, 1.24), (103, .905), (72, .872), (30, .850), (0, .862), (-40, .850), (-88, .885)]), t=.012, h=.034, lip=(.010, .003), nicks=3, seed=seed, dent=.002, rim=1), LEATHER, "thigh_l")
    add(C.rivets(o([(96, 1.02), (97, .965), (96, 1.10)]), .012), RIVET, "thigh_l")
    # the knee: a keeled cup between a collar and a pointed skirt
    turned = lambda uv, d: .012 * np.exp(-d / .012)  # noqa: E731
    N = plate(_KNEE, .0, .012)
    add(N.cut(o([(-84, .845), (-40, .872), (0, .905), (40, .872), (84, .845), (84, .700), (40, .640), (0, .578), (-40, .640), (-84, .700)]), t=.008, h=.027, rim=1, lip=(.010, .003), seed=seed + 1, dent=.0026, lines=[[(0, .56), (0, .92)]]), STEEL, "poleyn_l")
    N2 = plate(_KNEE, .007, .010)
    add(N2.cut(o([(-86, .880), (-42, .898), (0, .934), (42, .898), (86, .880), (86, .828), (42, .850), (0, .884), (-42, .850), (-86, .828)]), t=.009, h=.026, rim=1, lip=(.010, .004), nicks=5, seed=seed + 2, lines=[[(0, .87), (0, .95)]], flare=lambda uv, d: .014 * step(.84, .93, uv[:, 1])), STEEL, "poleyn_l")
    add(N2.rivets(o([(-62, .866), (-24, .882), (24, .882), (62, .866)]), .0095), RIVET, "poleyn_l")
    N3 = plate(_KNEE, .010, .012)
    add(N3.cut(o([(-86, .722), (-42, .655), (0, .592), (42, .655), (86, .722), (87, .668), (44, .592), (0, .522), (-44, .592), (-87, .668)]), t=.009, h=.026, rim=1, lip=(.010, .004), nicks=6, seed=seed + 3, lines=[[(0, .5), (0, .6)]]), STEEL, "poleyn_l")
    add(N3.rivets(o([(-66, .667), (-22, .590), (22, .590), (66, .667)]), .0095), RIVET, "poleyn_l")
    fan = m.smooth_poly([(.544 - x * .0012474, 1.5753 - y_ * .0012474) for x, y_ in ((418, 625), (470, 562), (525, 548), (568, 588), (556, 640), (586, 684), (568, 728), (512, 736), (450, 704))], (0, 4), 5)
    for s, cx in ((1, .508), (-1, .194)):
        Z = Plate(lambda uv, s=s, cx=cx: np.stack([cx + s * (.012 - 1.1 * (uv[:, 0] + .095) ** 2 - .5 * (uv[:, 1] - .77) ** 2 + .006 * np.sin((uv[:, 1] - .775) * 40)), uv[:, 1], uv[:, 0]], 1), (.35, .77, -.09))
        shape = fan if s > 0 else (fan - fan.mean(0)) * [.82, .80] + fan.mean(0)
        add(Z.cut(shape, t=.009, h=.024, lip=(.010, .0045), nicks=4 if s > 0 else 1, seed=seed + 4, rim=1), STEEL, "poleyn_l")
        add(Z.rivets([(-.012, .800), (-.010, .776), (-.115, .815)], .0095), RIVET, "poleyn_l")
    ring = lambda a, v: (leg_at(_LEG, a, v, .004), np.stack([np.sin(a), 0 * a, np.cos(a)], -1))  # noqa: E731
    add(band(ring, .782, .824, .008, 36), LEATHER, "poleyn_l")
    # the greave: two halves hinged down the sides
    G = plate(_GREAVE, .0, .010)
    turned = lambda uv, d: .010 * np.exp(-np.maximum(d, 0) / .014) * (uv[:, 1] < .30)  # noqa: E731
    add(G.cut(o([(-101, .690), (101, .690), (101, .136), (70, .168), (35, .222), (0, .248), (-35, .222), (-70, .168), (-101, .136)]), t=.008, h=.030, rim=1, lip=(.011, .0045), nicks=6, seed=seed + 5, flare=turned, dent=.0026, lines=[[(0, .24), (0, .70)]]), STEEL, "shin_l")
    B = plate(_GREAVE, -.002, .0, np.pi)
    add(B.cut(o([(-80, .668), (-40, .655), (0, .650), (40, .655), (80, .668), (80, .140), (40, .190), (0, .212), (-40, .190), (-80, .140)]), t=.008, h=.032, rim=1, lip=(.011, .0045), nicks=5, seed=seed + 6, flare=turned, dent=.0026), STEEL, "shin_l")
    add(B.rivets(o([(0, .620), (-66, .628), (66, .628)]), .0125), RIVET, "shin_l")
    add(G.rivets(o([(86, .640), (-86, .640), (90, .178), (-90, .178), (50, .245), (-50, .245)]), .0105), RIVET, "shin_l")
    H = plate(_GREAVE, .010, .0)
    for s in (1, -1):
        for y0 in (.525, .285):
            q = lambda da, dy: (R(s * 101 + da) * w, y0 + dy)  # noqa: E731
            add(H.cut([q(-13, -.017), q(13, -.017), q(13, .017), q(-13, .017)], t=.012, h=.02, lip=(.004, .0015), seed=1), LEATHER, "shin_l")
            add(H.rivets([q(-8.5, 0), q(8.5, 0)], .0075), RIVET, "shin_l")
    return out + foot(seed)


#            along    z     height  half width
_FOOT = table([(.000, .318, .012, .012), (.020, .314, .040, .046), (.050, .298, .074, .080), (.090, .268, .104, .108), (.140, .224, .128, .130), (.200, .168, .150, .141), (.270, .102, .176, .143), (.330, .048, .205, .138),
               (.390, -.008, .225, .130), (.460, -.078, .230, .121), (.540, -.158, .225, .114), (.600, -.216, .212, .104), (.640, -.252, .196, .086), (.662, -.270, .180, .062), (.680, -.279, .165, .034), (.690, -.281, .155, .003)], .006)


def _foot(b, s, off=0.0, keel=0.0):
    """b 0..pi from the outer edge of the sole over the instep to the inner one."""
    z, h, w = _FOOT(s)
    cx = .392 + .075 * np.clip((z + .28) / .59, 0, 1) ** 1.2
    c, sn = np.cos(b), np.sin(b)
    r = (np.abs(c / (w + off)) ** 2.5 + np.abs(sn / (h + off)) ** 2.5) ** (-1 / 2.5) + keel * np.exp(-np.abs(b - np.pi / 2) / .10)
    return np.stack([cx + c * r, .012 + sn * r, z + off * .8 * step(.12, 0, s)], -1)


def foot(seed):
    out = []
    add = lambda part, k, j: out.append((*part, k, j, None, None))  # noqa: E731
    w = .14
    sh = lambda off, keel: Plate(lambda uv: _foot(np.clip(uv[:, 0], 0, np.pi * w) / w, uv[:, 1], off, keel), (.43, .02, .0))  # noqa: E731
    e = np.pi * w
    m_ = e / 2
    turned = lambda edge: (lambda uv, d: .006 * np.exp(-np.abs(uv[:, 1] - edge) / .010))  # noqa: E731
    add(sh(.0, .007).cut([(0, .002), (e, .002), (e, .225), (m_, .185), (0, .225)], t=.007, h=.024, lip=(.009, .003), nicks=2, seed=seed + 8, dent=.0022, lines=[[(m_, .0), (m_, .24)]]), STEEL, "toe_l")
    add(sh(.0, .007).rivets([(.05, .205), (e - .05, .205)], .011), RIVET, "toe_l")
    for s0, s1, off, sd in ((.175, .300, .007, 9), (.250, .385, .014, 10)):
        q = sh(off, .006)
        add(q.cut([(.015, s0 + .035), (m_ * .5, s0 + .018), (m_, s0), (e - m_ * .5, s0 + .018), (e - .015, s0 + .035), (e - .005, s1 + .03), (e - m_ * .5, s1), (m_, s1), (m_ * .5, s1), (.005, s1 + .03)], t=.007, h=.026, lip=(.010, .004), nicks=3, seed=seed + sd,
                  flare=turned(s0), lines=[[(m_, s0), (m_, s1)]]), STEEL, "foot_l")
        add(q.rivets([(.050, s1 - .005), (e - .050, s1 - .005)], .0095), RIVET, "foot_l")
    H = sh(.004, 0)
    add(H.cut([(0, .455), (m_ * .5, .43), (m_, .42), (e - m_ * .5, .43), (e, .455), (e, .689), (0, .689)], t=.006, h=.030, lip=(.008, .003), nicks=2, seed=seed + 11), STEEL, "foot_l")
    add(m.box((.040, .150, .016), .005, (.392, .100, -.284)), STEEL, "foot_l")
    add(m.join([m.place(m.rivet(.0075, 7), m.basis((0, 0, -1)), (.392, y, -.292)) for y in (.055, .145)]), RIVET, "foot_l")
    # the boot inside, and its sole
    b, s = np.linspace(0, np.pi, 17), np.linspace(.004, .689, 24)
    A, S = [q.ravel() for q in np.meshgrid(b, s)]
    P = _foot(A, S, -.007)
    I = m.grid(17, 24, closed_u=False)
    fn = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]])
    I = I if (fn * (P[I].mean(1) - [.42, .0, 0])).sum() > 0 else I[:, ::-1]
    toe = step(.225, .200, S)
    J, W = blend(("foot_l", "toe_l"), (1 - toe, toe))
    out.append((P, I, LEATHER, J, W, None))
    z, _, half = _FOOT(s)
    cx = .392 + .075 * np.clip((z + .28) / .59, 0, 1) ** 1.2
    for lo, hi, keep, j in ((.0, .030, z > .125, "toe_l"), (.0, .030, (z < .140) & (z > -.13), "foot_l"), (.0, .034, z < -.10, "foot_l")):
        ring = np.concatenate([np.stack([cx + half + .007, z], 1)[keep], np.stack([cx - half - .007, z], 1)[keep][::-1]])
        add(m.hull(np.concatenate([np.c_[ring[:, 0], np.full(len(ring), y), ring[:, 1]] * [1, 1, 1] for y in (lo, hi)])), LEATHER, j)
    # the ankle, inside the greave
    a, y = np.linspace(-np.pi, np.pi, 21), np.linspace(.36, .12, 7)
    A, Y = [q.ravel() for q in np.meshgrid(a, y)]
    P = leg_at(_LEG, A, Y)
    I = m.grid(21, 7, closed_u=False)
    fn = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]])
    I = I if (fn * (P[I].mean(1) - [.375, .25, -.10])).sum() > 0 else I[:, ::-1]
    J, W = blend(("shin_l", "foot_l"), (step(.16, .28, Y), step(.28, .16, Y)))
    out.append((P, I, LEATHER, J, W, None))
    return out


# ---- chains ------------------------------------------------------------------------------------------
def _wrapped(points, off, swell=None):
    """A chain laid over the trunk along (angle, height) points; swell lifts it where another crosses."""
    p = m.polyline([(np.radians(a) * .45, y, 0) for a, y in points], .012)[:, :2]
    s = np.linspace(0, 1, len(p))
    o = off + (0 if swell is None else np.interp(s, *swell))
    L = Plate(lambda uv: trunk(uv[:, 0] / .45, uv[:, 1]), (0, 1.9, _CZ))
    S, n = L.at(p)
    P = S + n * np.broadcast_to(o, len(S))[:, None]
    return P, n


def chains():
    out = []

    def lay(P, normals, j, **k):
        links, at = chain(P[::4], normals[::4], **k)
        out.extend((p, i, IRON, j if isinstance(j, str) else j(c), None, None) for (p, i, _), c in zip(links, at))
    for s in (1, -1):
        lift = .020 if s > 0 else 0
        P, n = _wrapped([(s * 48, 2.36), (s * 30, 2.275), (0, 2.145), (-s * 34, 2.02), (-s * 62, 1.930), (-s * 92, 1.885), (-s * 122, 1.930), (-s * 150, 2.04), (-s * 180, 2.180), (-s * 206, 2.31), (-s * 222, 2.40)],
                        .018, ([0, .18, .24, .30, .62, .74, .80, .86, 1], [0, 0, lift, 0, 0, 0, lift, 0, 0]))
        lay(P, n, "chest", n=6, seg=4, scale=1.02)
    ring = [(a, y) for a, y in ((0, 1.633), (40, 1.655), (75, 1.690), (100, 1.705), (140, 1.722), (180, 1.728), (220, 1.722), (260, 1.705), (285, 1.690), (320, 1.655), (360, 1.633))]
    P, n = _wrapped(ring, .024, ([0, .26, .32, .68, .74, 1], [0, 0, .014, .014, 0, 0]))
    lay(P, n, lambda c: "chest" if c[2] > -.05 else "spine", n=6, seg=4)
    # the one that carries the keys hangs on his hips
    hip = [(-.455, 1.655, -.02), (-.462, 1.625, .16), (-.400, 1.585, .30), (-.262, 1.530, .430), (-.135, 1.480, .490), (.014, 1.448, .512), (.115, 1.436, .508), (.205, 1.440, .498), (.300, 1.468, .455), (.400, 1.525, .350), (.470, 1.575, .19), (.490, 1.590, .02),
           (.478, 1.580, -.14), (.404, 1.533, -.29), (.300, 1.505, -.375), (.215, 1.498, -.418), (.130, 1.520, -.425), (-.070, 1.575, -.418), (-.240, 1.615, -.395), (-.380, 1.645, -.30), (-.450, 1.660, -.16)]
    P = m.polyline(hip + hip[:1], .0175)
    lay(P, m.unit(P * [1, 0, 1]), "pelvis", n=6, seg=4)
    for name, pts in rig.LOOSE.items():
        links, at = chain(pts, [(0, 0, 1) if name == "chain_f" else (1, 0, 0)] * 2, n=6, seg=4)
        top = np.array(pts)[:, 1]
        for (p, i, _), c in zip(links, at):
            out.append((p, i, IRON, f"{name}_{int(np.clip(np.searchsorted(-top, -c[1]) - 1, 0, len(pts) - 2))}", None, None))
    for name, fan in (("kr0", (-15, -1, 9)), ("kr1", (4,)), ("kr2", (13,)), ("krb", (-13, 0, 11))):
        c = np.array(rig.KEY_RINGS[name])
        big = 1.25 if name == "krb" else 1.0
        face = m.basis((0, 1, 0), (.25, 0, 1) if c[2] > 0 else (0, 0, -1))
        out += [(*m.place((p * [big, 1, 1] + [0, 0, 0], i), face, c), k, name, None, None) for p, i, k in key_ring()]
        for q, a in enumerate(fan):
            t = np.radians(a)
            T = np.array([[np.cos(t), -np.sin(t), 0], [np.sin(t), np.cos(t), 0], [0, 0, 1]])
            low = np.array([np.sin(t) * .5, -.98, 0]) * KEY_RING_R + [0, 0, (q - 1) * .012 if len(fan) > 1 else 0]
            sd = (q * 2 + len(name) + ord(name[2])) % 5
            out += [(*m.place((p * 1.16, i), face @ T, c + face @ low), k, name + "_keys", None, None) for p, i, k in key(teeth=sd, flip=1 if q % 2 else -1)]
    return out


def pieces():
    import face
    out = torso() + gorget() + helmet() + face.pieces() + chains()
    for make, sd in ((shoulder, 31), (arm, 41), (tasset, 51), (leg, 61)):
        out += make(sd) + [mirror(q) for q in make(sd + 100)]
    return out
