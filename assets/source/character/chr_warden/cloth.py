"""The torn tabard and the skirt of mail. Rips and holes are cut into the mesh: the depth and shadow passes see
only geometry. Shapes read off references/warden-sheet-no-weapon-or-lantern.jpeg."""
import numpy as np
from scipy.sparse import csr_matrix
from scipy.sparse.csgraph import connected_components

import mesh as m
import rig
from gear import CLOTH, IRON, MAIL

_PX = .000967 * 1.0
# the hem, left to right as he is seen from the front, in the pixels of the sheet's front view; v from y = 400
_HEM_F = [(425, 1000), (440, 1080), (468, 1100), (478, 1190), (490, 1085), (520, 1215), (531, 1110), (550, 1165), (562, 1120), (578, 1130), (590, 1255), (601, 1215),
          (625, 1300), (645, 1385), (665, 1310), (690, 1290), (700, 1180), (718, 1200), (725, 1262), (740, 1150), (752, 1060), (770, 1140), (785, 1100), (795, 1190),
          (806, 1120), (822, 1080), (850, 1100), (858, 1150), (880, 1060), (893, 985)]
_HOLES_F = [((612, 545), (652, 742), 9), ((603, 975), (604, 1000), 13), ((597, 1040), (612, 1060), 9), ((706, 1040), (708, 1062), 8), ((562, 905), (564, 920), 7), ((655, 1280), (658, 1330), 6)]
_HEM_B = [(-1.0, .60), (-.94, .74), (-.88, .67), (-.80, .80), (-.72, .70), (-.62, .72), (-.55, .86), (-.47, .80), (-.40, .88), (-.30, .84), (-.22, 1.0), (-.14, .94), (-.05, 1.05), (.02, .97),
          (.08, 1.10), (.15, .96), (.24, 1.0), (.33, .86), (.40, .93), (.48, .78), (.55, .87), (.63, .74), (.72, .80), (.80, .66), (.88, .71), (.95, .58), (1.0, .55)]
_HOLES_B = [((.35, .42), (.37, .45), .030), ((-.20, .72), (-.18, .78), .035), ((-.55, .52), (-.50, .56), .02), ((.10, .84), (.12, .92), .022), ((.55, .60), (.58, .66), .024)]


def _cut(P, I, d):
    """Keeps the part of a flat mesh where d > 0, cutting triangles along the line."""
    out_P, out_I, cache = [P], [], {}
    n = len(P)

    def edge(a, b):
        nonlocal n
        k = (min(a, b), max(a, b))
        if k not in cache:
            t = d[a] / (d[a] - d[b])
            out_P.append((P[a] + (P[b] - P[a]) * t)[None])
            cache[k] = n
            n += 1
        return cache[k]

    s = d > 0
    full = s[I].all(1)
    out_I += I[full].tolist()
    for tri in I[~full & s[I].any(1)]:
        k = [int(v) for v in tri]
        while not (s[k[0]] and not s[k[2]]):
            k = k[1:] + k[:1]
        if s[k[1]]:
            a, b = edge(k[1], k[2]), edge(k[0], k[2])
            out_I += [[k[0], k[1], a], [k[0], a, b]]
        else:
            out_I.append([k[0], edge(k[0], k[1]), edge(k[0], k[2])])
    P, I = np.concatenate(out_P), np.array(out_I)
    g = csr_matrix((np.ones(2 * len(I)), (I[:, :2].ravel(), I[:, 1:].ravel())), shape=(len(P), len(P)))
    part = connected_components(g, directed=False)[1][I[:, 0]]           # crumbs that hang on nothing
    return m.tidy(P, I[part == np.bincount(part).argmax()])


def _lattice(u, v):
    """Triangles over a grid, diagonals alternating."""
    U, V = np.meshgrid(u, v, indexing="ij")
    nu, nv = len(u), len(v)
    i = np.arange(nu * nv).reshape(nu, nv)
    a, b, c, d = i[:-1, :-1].ravel(), i[1:, :-1].ravel(), i[1:, 1:].ravel(), i[:-1, 1:].ravel()
    flip = (np.add.outer(np.arange(nu - 1), np.arange(nv - 1)) % 2).ravel().astype(bool)
    I = np.concatenate([np.where(flip[:, None], np.stack([a, b, c], 1), np.stack([a, b, d], 1)), np.where(flip[:, None], np.stack([a, c, d], 1), np.stack([b, c, d], 1))])
    return np.stack([U.ravel(), V.ravel()], 1), I


def _slits(uv, holes, su, sv):
    """How far (in v units) each point is from the holes; negative inside."""
    d = np.full(len(uv), 9.0)
    q = uv * [su, sv]
    for a, b, r in holes:
        a, b = np.array(a) * [su, sv], np.array(b) * [su, sv]
        e = b - a
        t = np.clip((q - a) @ e / (e @ e), 0, 1)
        w = r * (1 - .75 * np.abs(2 * t - 1) ** 3) * (1 + .25 * np.sin(q[:, 1] * 260 + q[:, 0] * 170))
        d = np.minimum(d, np.linalg.norm(q - a - t[:, None] * e, axis=1) - w)
    return d


def _weave(P, sheet, u, v):
    """Weights of the points of a sheet on its lattice of joints: [(joint, weight) x 4]."""
    c = np.clip((u + 1) / 2, 0, 1) * (rig.COLS - 1)
    c0 = np.minimum(c.astype(int), rig.COLS - 2)
    fc = c - c0
    r = np.clip(v * rig.ROWS - .5, 0, rig.ROWS - 1)
    r0 = np.minimum(r.astype(int), rig.ROWS - 2)
    fr = r - r0
    J = np.array([[rig.INDEX[f"cloth_{sheet}{a}_{b}"] for b in range(rig.ROWS)] for a in range(rig.COLS)])
    return (np.stack([J[c0, r0], J[c0 + 1, r0], J[c0, r0 + 1], J[c0 + 1, r0 + 1]], 1),
            np.stack([(1 - fc) * (1 - fr), fc * (1 - fr), (1 - fc) * fr, fc * fr], 1))


def tabard(sheet):
    """(points, triangles, material, joints (N,4), weights (N,4))"""
    _, half, _, _, _, length = rig.TABARD[sheet]
    if sheet == "f":
        hem = np.array([((x - 652) * _PX / half, (y - 400) * _PX / length) for x, y in _HEM_F])
        holes = [(((a[0] - 652) * _PX / half, (a[1] - 400) * _PX / length), ((b[0] - 652) * _PX / half, (b[1] - 400) * _PX / length), r * _PX) for a, b, r in _HOLES_F]
    else:
        hem, holes = np.array(_HEM_B), _HOLES_B
    lo, hi = hem[0, 0], hem[-1, 0]
    uv, I = _lattice(np.linspace(lo, hi, 33), np.linspace(-.06, hem[:, 1].max() + .01, 43))
    rng = np.random.default_rng(3)
    fray = np.interp(uv[:, 0], np.linspace(lo, hi, 90), rng.normal(0, .012, 90))
    d = np.minimum(np.interp(uv[:, 0], hem[:, 0], hem[:, 1]) + fray - uv[:, 1], _slits(uv, holes, half, length))
    side = np.minimum(uv[:, 0] - lo, hi - uv[:, 0]) * half - .012 * np.maximum(0, np.sin(uv[:, 1] * 23 + 4 * np.sign(uv[:, 0]))) * (uv[:, 1] > .3) + .0005
    P, I = _cut(np.c_[uv, 0 * uv[:, :1]], I, np.minimum(d, side))
    u, v = P[:, 0], P[:, 1]

    def shape(u, v):
        X = rig.on_tabard(sheet, u, v)
        s = 1 if sheet == "f" else -1
        # folds that fall from the belt, deeper towards the hem
        fold = .020 * np.sin(u * 8.2 + .6 + .5 * np.sin(v * 3)) + .011 * np.sin(u * 17 + 1.9 - v * 1.5)
        X[..., 2] += s * fold * (.35 + .9 * np.clip(v, 0, 1))
        X[..., 0] += .012 * np.sin(v * 9 + u * 4) * np.clip(v, 0, 1)
        return X
    X = shape(u, v)
    e = 1e-3
    n = m.unit(np.cross(shape(u + e, v) - X, shape(u, v - e) - X)) * (1 if sheet == "f" else -1)
    Q = X - n * .0045
    X = X + n * .0045
    f = np.cross(X[I[:, 1]] - X[I[:, 0]], X[I[:, 2]] - X[I[:, 0]])
    I = np.where(((f * n[I[:, 0]]).sum(1) < 0)[:, None], I[:, ::-1], I)
    J, W = _weave(X, sheet, u, v)
    Y, K = m.shell(X, I, Q)
    return Y, K, CLOTH, np.concatenate([J, J]), np.concatenate([W, W])


# ---- mail ----------------------------------------------------------------------------------------
MAIL_TILE = .315                # metres one repeat of the ring texture covers


def around(a, y):
    """The outside of his hips at an angle (0 = front, + to his left) and a height."""
    k = np.clip((1.50 - y) / .55, 0, 1.2)
    rx, rz = .445 + .105 * k, .345 + .010 * k
    r = (np.abs(np.sin(a) / rx) ** 2.7 + np.abs(np.cos(a) / rz) ** 2.7) ** (-1 / 2.7)
    return np.stack([np.sin(a) * r, y, np.cos(a) * r - .005], -1)


# where links have let go: (a, b, width) in half turns from the front and shares of the length
_RIPS = [((.335, .52), (.350, .74), .020), ((-.395, .60), (-.375, .84), .022), ((-.62, .40), (-.60, .58), .015), ((.70, .55), (.715, .80), .022), ((.215, .30), (.222, .40), .010),
         ((-.21, .66), (-.205, .82), .013)]


def skirt():
    """The mail that hangs from his belt, down to the thighs, its hem gone in points."""
    a = np.linspace(-np.pi, np.pi, 145)
    v = np.linspace(0, 1, 23)
    uv, I = _lattice(a, v)
    ang, t = uv[:, 0], uv[:, 1]
    hem = np.interp(ang, np.linspace(-np.pi, np.pi, 34), 1.0 - .20 * (np.arange(34) % 2) - np.random.default_rng(5).uniform(0, .24, 34)) + .022 * np.sin(ang * 61) + .016 * np.sin(ang * 97 + 1)
    d = np.minimum(hem - t, _slits(np.c_[ang / np.pi, t], _RIPS, 1.30, .60) / .60)
    P2, I = _cut(np.c_[uv, 0 * ang], I, d)
    ang, t = P2[:, 0], P2[:, 1]
    y = 1.51 - .60 * t

    def shape(ang, y):
        X = around(ang, y)
        k = np.clip((1.51 - y) / .6, 0, 1)
        # it hangs in heavy, uneven folds
        hang = .014 * np.sin(ang * 13 + 1.6 * np.sin(ang * 3)) * k + .007 * np.sin(ang * 23 + y * 11) * k + .005 * np.sin(y * 47 + 2.4 * np.sin(ang * 5)) * k
        X += np.stack([np.sin(ang), 0 * ang, np.cos(ang)], -1) * hang[..., None]
        return X
    X = shape(ang, y)
    n = m.unit(np.cross(shape(ang + 1e-3, y) - X, shape(ang, y + 1e-3) - X))
    n *= np.where((n * [1, 0, 1] * X).sum(1) < 0, -1, 1)[:, None]
    f = np.cross(X[I[:, 1]] - X[I[:, 0]], X[I[:, 2]] - X[I[:, 0]])
    I = np.where(((f * n[I[:, 0]]).sum(1) < 0)[:, None], I[:, ::-1], I)
    # belt -> thigh; in front and behind it goes with whichever leg is nearer
    k = np.clip((1.45 - y) / .30, 0, 1)
    k = k * k * (3 - 2 * k)
    left = np.clip(.5 + X[:, 0] / .22, 0, 1)
    J = np.tile([rig.INDEX["pelvis"], rig.INDEX["thigh_l"], rig.INDEX["thigh_r"], rig.INDEX["pelvis"]], (len(X), 1))
    W = np.stack([1 - .86 * k, .86 * k * left, .86 * k * (1 - left), 0 * k], 1)
    Y, K = m.shell(X, I, X - n * .008)
    UV = np.stack([ang * .40 / MAIL_TILE + .012 * np.sin(y * 19 + ang * 3), (1.51 - y) / MAIL_TILE + .016 * np.sin(ang * 9 + 1.3 * np.sin(ang * 4))], 1)
    return Y, K, MAIL, np.concatenate([J, J]), np.concatenate([W, W]), np.concatenate([UV, UV])


def loose_rings():
    """Rings that hang by a neighbour from the torn hem: [(points, triangles, material, joints, weights, None)]."""
    P, I, _, J, W, _ = skirt()
    half = len(P) // 2
    P, J, W = P[:half], J[:half], W[:half]
    ang = np.arctan2(P[:, 0], P[:, 2])
    rng = np.random.default_rng(12)
    out = []
    for a in np.sort(rng.uniform(-np.pi, np.pi, 46)):
        near = np.flatnonzero(np.abs(np.angle(np.exp(1j * (ang - a)))) < .022)
        if not len(near):
            continue
        k = near[P[near, 1].argmin()]                                   # the lowest point of the hem there
        at, n = P[k].copy(), m.unit(P[k] * [1, 0, 1])
        for link in range(rng.integers(1, 4)):
            t = np.linspace(0, 2 * np.pi, 9)[:-1]
            r = .0085 * rng.uniform(.9, 1.15)
            y = m.unit(np.array([0, 1.0, 0]) + n * rng.normal(0, .25))
            x = m.unit(np.cross(y, n) + n * (rng.normal(0, .5) + 1.2 * (link % 2)))
            ring = at - y * r * .8 + r * (np.cos(t)[:, None] * y + np.sin(t)[:, None] * x)
            p, i = m.tube(ring, .0020, 4, closed=True, up=np.cross(x, y))
            out.append((p, i, IRON, np.tile(J[k], (len(p), 1)), np.tile(W[k], (len(p), 1)), None))
            at = at - y * r * 1.65
    return out
