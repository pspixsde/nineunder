"""Step 2: the two clean sculpts -> one Hellhound (build/hound/high.npz to bake from, body.npz to play).

It was made, not born, and has to show it: a skull too big for the neck it is stitched to, a foreleg off
something heavier, a thigh and a shank off something else, hide that covers only half of it, iron staples
over every join, spines driven out of its back, and no more than the bones of a tail.
Everything here is in sculpt units (rig.py) until the last line.
"""
import sys
from pathlib import Path

import fast_simplification
import numpy as np
from scipy import ndimage
from scipy.sparse import coo_matrix
from scipy.sparse.linalg import splu
from scipy.spatial import cKDTree

import rig
import sculpt_file
from rig import INDEX, NAMES, SCULPT

HERE = Path(__file__).resolve().parent
OUT = HERE.parents[4] / "build" / "hound"
BODY_TRIS, HEAD_TRIS = 27000, 17000
SOFT = .040   # how far the skin weights are blurred, sculpt units
BODY_PLANE = (.25399, -.01326, -.02439)   # the raw body's middle: turned, tipped, off centre
# what a surface is made of
FLESH, SKULL, SPIKE, VERTEBRA, IRON, THROAT = range(6)
RNG = np.random.default_rng(7)


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def bump(x, at, width):
    return np.exp(-np.square((x - at) / width))


def noise(P, scale, seed):
    """Value noise on points, 0..1."""
    q = P * scale + seed * 17.3
    c = np.floor(q).astype(np.int64)
    f = q - c
    f = f * f * (3 - 2 * f)
    out = np.zeros(len(P), "f4")
    for d in range(8):
        o = np.array([d & 1, d >> 1 & 1, d >> 2 & 1])
        h = ((c + o) * np.array([73856093, 19349663, 83492791])).sum(1) & 0xFFFFFFFF
        h = ((h ^ (h >> 13)) * 1274126177) & 0xFFFFFFFF
        h = (h ^ (h >> 16)) & 0xFFFFFF
        out += (np.where(o, f, 1 - f).prod(1) * (h / 16777216.0)).astype("f4")
    return out


def normals(P, I):
    f = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]])
    N = np.zeros_like(P)
    for k in range(3):
        for a in range(3):
            N[:, a] += np.bincount(I[:, k], f[:, a], len(P))
    return N / np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-20)


def keep(P, I, mask, *more):
    """Drops the faces with a vertex outside the mask."""
    I = I[mask[I].all(1)]
    u, inv = np.unique(I, return_inverse=True)
    return (P[u], inv.reshape(-1, 3)) + tuple(m[u] for m in more)


def close(P, I, C, rings=14):
    """Fills every hole with a slightly domed cap of raw meat."""
    e = np.concatenate([I[:, :2], I[:, 1:], I[:, [2, 0]]])
    n = len(P)
    there = np.isin(e[:, 1] * n + e[:, 0], e[:, 0] * n + e[:, 1])
    nxt = dict(e[~there][:, ::-1].tolist())            # the cap runs the other way round
    PP, II, CC, base = [P], [I], [C], n
    while nxt:
        a, loop = next(iter(nxt)), []
        while a in nxt:
            loop.append(a)
            a = nxt.pop(a)
        if len(loop) < 3:
            continue
        L, m = P[loop], len(loop)
        c = L.mean(0)
        out = np.cross(L - c, np.roll(L, -1, 0) - c).sum(0)
        out /= np.linalg.norm(out)
        R = np.linalg.norm(L - c, axis=1).mean()
        prev = np.array(loop)
        for k in range(1, rings + 1):
            t = 1 - k / rings
            soft = ndimage.gaussian_filter1d(L, m * .06 * (1 - t) + .1, axis=0, mode="wrap")
            ring = c + (soft - c) * t + out * R * .35 * np.sqrt(1 - t * t)
            cur = np.arange(m) + base
            II.append(np.stack([prev, np.roll(prev, -1), cur], 1))
            II.append(np.stack([np.roll(prev, -1), np.roll(cur, -1), cur], 1))
            PP.append(ring)
            CC.append(np.tile(np.array([[.16, .09, .05]], "f4"), (m, 1)))
            prev, base = cur, base + m
    return np.concatenate(PP), np.concatenate(II), np.concatenate(CC)


def at(name):
    return SCULPT[INDEX[name]]


def straight(P):
    a, b, o = BODY_PLANE
    n = np.array([np.sin(a) * np.cos(b), np.sin(b), np.cos(a) * np.cos(b)])
    f = np.cross([0, 1.0, 0], n)
    f /= np.linalg.norm(f)
    Q = P @ np.stack([f, np.cross(n, f), n]).T
    Q[:, 2] -= o
    return Q


# ---- which flesh follows which bone ---------------------------------------------------------------

def leg_share(P):
    """How much of a point is foreleg, and how much hind leg."""
    x, y, z = P.T
    z = np.abs(z)
    fore = step(.040, .078, z + .5 * step(.02, -.06, y) * .05) * step(-.045, -.085, x) * step(.245, .13, y)
    low = step(-.015, -.055, y)
    fore = fore * (1 - low) + low * step(-.02, -.06, x)
    hind = step(.018, .060, z + .02 * step(.05, -.02, y)) * step(.165, .215, x) * step(.185, .085, y)
    low = step(.02, -.03, y)
    hind = hind * (1 - low) + low * step(.12, .16, x)
    return fore, hind


def weights(P):
    W = np.zeros((len(P), len(NAMES)))
    x, y, z = P.T
    fore, hind = leg_share(P)
    trunk = np.clip(1 - fore - hind, 0, 1)

    def chain(amount, names, bands, start):
        """Walks down a chain: past a joint (across the bisector of its bones) the next bone takes over."""
        left = amount
        W[:, INDEX[start]] += 0
        prev = start
        for n, (axis, band) in zip(names, bands):
            a = np.asarray(axis, float)
            t = step(-band, band, (P - at(n)) @ (a / np.linalg.norm(a)))
            W[:, INDEX[prev]] += left * (1 - t)
            left = left * t
            prev = n
        W[:, INDEX[prev]] += left

    chain(trunk, ["spine_1", "spine_2", "spine_3", "chest", "neck_1", "neck_2", "head"],
          [((-1, 0, 0), .05)] * 4 + [((-1, .45, 0), .035), ((-1, .5, 0), .028), ((-1, .3, 0), .02)], "pelvis")
    for s, side in (("l", z > 0), ("r", z <= 0)):
        chain(fore * side, [f"front_upper_{s}", f"front_lower_{s}", f"front_paw_{s}", f"front_toe_{s}"],
              [((.35, -1, 0), .055), ((-.15, -1, 0), .026), ((-.1, -1, 0), .022), ((-1, -.55, 0), .016)], f"front_scapula_{s}")
        chain(hind * side, [f"hind_shin_{s}", f"hind_hock_{s}", f"hind_toe_{s}"],
              [((.5, -1, 0), .036), ((-.45, -1, 0), .024), ((-1, -.55, 0), .016)], f"hind_thigh_{s}")
    return W / np.maximum(W.sum(1, keepdims=True), 1e-9)


def spread(P, I, W, far):
    """Weights blurred over the skin by `far` (sculpt units, per point), whatever the size of its triangles."""
    e = np.concatenate([I[:, :2], I[:, 1:], I[:, [2, 0]]])
    a, b = np.r_[e[:, 0], e[:, 1]], np.r_[e[:, 1], e[:, 0]]
    pull = 1 / np.maximum(np.square(P[a] - P[b]).sum(1), .003 ** 2)
    n = np.maximum(np.bincount(a, minlength=len(P)), 1)
    pull *= 2 * np.square(far)[a] / n[a]
    total = np.bincount(a, pull, len(P))
    M = coo_matrix((np.r_[1 + total, -pull], (np.r_[np.arange(len(P)), a], np.r_[np.arange(len(P)), b])), shape=(len(P),) * 2)
    return np.clip(splu(M.tocsc()).solve(W), 0, 1)


# ---- reshaping ------------------------------------------------------------------------------------

def reshape(P):
    x, y, z = P.T.copy()
    fore, hind = leg_share(P)
    # not a dog's back: a hump over the shoulders, a waist drawn in to nothing, haunches slung low
    y += .050 * bump(x, -.115, .085) * step(.02, .20, y)
    y -= .016 * bump(x, .11, .09) * step(.12, .20, y)
    waist = bump(x, .135, .070) * (1 - hind) * step(-.06, -.02, y)
    y += .034 * waist * step(.12, .03, y)
    z *= 1 - .20 * waist
    y += np.where((np.abs(z) < .055) & (x > .10) & (x < .215), np.maximum(0, .078 - y) * step(.10, .13, x) * step(.215, .19, x), 0)
    # a chest like a barrel
    keel = bump(x, -.10, .11) * (1 - fore) * step(-.2, -.02, y)
    z *= 1 + .12 * keel
    y -= .018 * keel * step(.08, .0, y)
    Q = np.stack([x, y, z], 1)
    # its right foreleg is off something heavier
    heavy = fore * (z < 0) * step(.16, .02, y)
    line = np.array([at(f"front_{n}_r") for n in ("upper", "lower", "paw", "toe")])
    c = np.stack([np.interp(-Q[:, 1], -line[:, 1], line[:, a]) for a in (0, 2)], 1)   # the bone at its height
    k = 1 + (np.interp(-Q[:, 1], [-.10, .03, .25, .34], [1.08, 1.24, 1.46, 1.34]) - 1) * heavy
    Q[:, [0, 2]] = c + (Q[:, [0, 2]] - c) * k[:, None]
    return Q


# ---- what it is sewn together from ----------------------------------------------------------------

def seams(P):
    """Signed distance from each join (sculpt units), where that join runs, and which side is the graft."""
    x, y, z = P.T
    fore, hind = leg_share(P)
    wave = (noise(P, 22, 3) - .5) * .020 + (noise(P, 60, 4) - .5) * .008

    def plane(p, n):
        n = np.asarray(n, float)
        return (P - np.asarray(p, float)) @ (n / np.linalg.norm(n)) + wave

    neck = plane((-.236, .245, 0), (-1, .55, 0))
    arm = plane((-.185, .055, 0), (.40, -1, 0))
    thigh = plane((.25, .070, 0), (.25, -1, .1))
    shank = plane((.300, -.118, 0), (.75, -1, 0))
    flank = y - (.150 - .30 * (x + .02) + .035 * np.sin(x * 26)) + wave
    ribs = y - (.055 + .25 * (x + .02)) + wave * 1.3
    belly = z + wave * .8
    return {
        "neck": (neck, np.ones(len(P), bool) & (y > .05), neck > 0),
        "arm": (arm, (z < 0) & (fore > .45), arm > 0),
        "thigh": (thigh, (z > 0) & (hind > .45), thigh > 0),
        "shank": (shank, (z < 0) & (hind > .6), shank > 0),
        "flank": (flank, (z > .02) & (x > -.055) & (x < .175), None),
        "ribs": (ribs, (z < -.02) & (x > -.065) & (x < .10), None),
        "belly": (belly, (y < .06) & (x > -.10) & (x < .20) & (fore < .3) & (hind < .3), None),
    }


def hide(P):
    """0..1: scraps of its old burnt hide still on it. Signed so that the edge can be curled up."""
    x, y, z = P.T
    f = noise(P, 8.5, 11) * .80 + noise(P, 26, 12) * .13 + noise(P, 75, 13) * .07
    where = (.30 * bump(x, .27, .10) * step(.02, .16, y) + .20 * bump(x, -.12, .10) * step(.08, .2, y) * (z > 0)
             + .22 * step(-.06, -.16, y) * (x > 0) + .10 * step(-.18, -.24, x) - .25 * bump(x, .0, .07) * step(.21, .19, y))
    return f + where - .72


def dress(P, N):
    """Cuts the joins and lays the scraps of hide on the high mesh. Returns it, and what the painter needs."""
    d = np.zeros(len(P))
    cut = np.full(len(P), 1.0)
    graft = np.zeros(len(P))
    along = noise(P, 75, 21)
    for name, (s, on, far) in seams(P).items():
        s = np.where(on, s, 1.0)
        deep = {"neck": 1.5, "flank": 1.15}.get(name, 1.0)
        d += deep * (-.0085 * bump(s, 0, .0038) + .0050 * bump(np.abs(s), .0110, .0062) * (.45 + 1.0 * along))
        cut = np.minimum(cut, np.abs(s))
        if far is not None:
            graft = np.where(on & far, {"neck": 1, "arm": 2, "thigh": 3, "shank": 4}[name], graft)
    h = hide(P)
    h = np.where((graft == 2) | (cut < .013), -.2, h)
    on = step(-.004, .010, h)
    curl = bump(h, .012, .012)
    d += on * (.0024 + .0016 * noise(P, 160, 22)) + curl * .0022
    return P + N * d[:, None], np.stack([cut, graft, h], 1)


# ---- bones and iron -------------------------------------------------------------------------------

def tube(path, radii, sides=7, flat=1.0, up=(0, 1, 0), cap=True):
    """A closed tube along a path. flat < 1 squeezes it sideways."""
    path, radii = np.asarray(path, float), np.asarray(radii, float)
    t = np.gradient(path, axis=0)
    t /= np.linalg.norm(t, axis=1, keepdims=True)
    u = np.asarray(up, float) - t * (t @ np.asarray(up, float))[:, None]
    u /= np.maximum(np.linalg.norm(u, axis=1, keepdims=True), 1e-9)
    v = np.cross(t, u)
    a = np.arange(sides) / sides * 2 * np.pi
    V = (path[:, None] + radii[:, None, None] * (np.cos(a)[None, :, None] * u[:, None] + flat * np.sin(a)[None, :, None] * v[:, None])).reshape(-1, 3)
    F = []
    for i in range(len(path) - 1):
        for k in range(sides):
            p, q = i * sides + k, i * sides + (k + 1) % sides
            F += [[p, q, q + sides], [p, q + sides, p + sides]]
    if cap:
        for i, turn in ((0, -1), (len(path) - 1, 1)):
            c = len(V)
            V = np.vstack([V, path[i]])
            F += [[c, i * sides + (k if turn > 0 else (k + 1) % sides), i * sides + ((k + 1) % sides if turn > 0 else k)] for k in range(sides)]
    return outward(V, np.array(F))


def outward(V, F):
    g = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]])
    return V, F if np.einsum("ij,ij->", g, V[F].mean(1) - V.mean(0)) > 0 else F[:, ::-1]


def spike(base, tip, r, bend, sides=7, n=6, flat=.75):
    """A horn of bone from base to tip, bowed by `bend`."""
    t = np.linspace(0, 1, n)
    p = np.asarray(base)[None] * (1 - t)[:, None] + np.asarray(tip)[None] * t[:, None] + np.asarray(bend)[None] * (4 * t * (1 - t))[:, None]
    knob = 1 + .28 * bump(t, .16, .09)
    return tube(p, r * (1 - t ** 1.25 * .96) * knob, sides, flat, up=(0, 0, 1))


def vertebra(p, q, r):
    """One bone of the tail from joint p to q: a waisted body with a barb above and two stubs at its sides."""
    d = q - p
    L = np.linalg.norm(d)
    d = d / L
    up = np.array([0, 1.0, 0]) - d * d[1]
    up /= np.linalg.norm(up)
    side = np.cross(d, up)
    t = np.array([-.10, .06, .28, .55, .80, .95, 1.04])
    parts = [tube(p + d * (t * L)[:, None], r * np.array([.55, 1.05, .78, .62, .74, 1.0, .5]), 8, 1.0, up)]
    parts.append(spike(p + d * L * .30, p + d * L * .95 + up * r * 3.0, r * .55, up * r * .5, 5, 4))
    for s in (-1, 1):
        parts.append(spike(p + d * L * .35 + side * s * r * .4, p + d * L * .62 + side * s * r * 2.0 - up * r * .4, r * .45, (0, 0, 0), 5, 3))
    parts.append(spike(p + d * L * .30, p + d * L * .5 - up * r * 1.7, r * .42, (0, 0, 0), 5, 3))
    return parts


def staple(p, n, across, w, lift, r):
    path = [p - across * w - n * lift * 1.3, p - across * w * .97 + n * lift * .55, p - across * w * .62 + n * lift, p + across * w * .62 + n * lift,
            p + across * w * .97 + n * lift * .55, p + across * w - n * lift * 1.3]
    return tube(path, [r] * 6, 5, 1.0, up=np.cross(n, across), cap=False)


def staples(P, N):
    """Iron over the joins: [(vertices, faces, anchor)]."""
    out = []
    tree = cKDTree(P)
    for name, (s, on, _) in seams(P).items():
        k = np.flatnonzero(on & (np.abs(s) < .0025))
        if not len(k):
            continue
        gap = {"neck": .023, "belly": .030}.get(name, .026)
        big = {"neck": 1.25}.get(name, 1.0)
        k = k[RNG.permutation(len(k))]
        taken = np.zeros((0, 3))
        for i in k:
            if len(taken) and np.linalg.norm(taken - P[i], axis=1).min() < gap * (1 + .5 * (RNG.random() - .3)):
                continue
            taken = np.vstack([taken, P[i]])
            if RNG.random() < .13:
                continue                                        # torn out
            j = tree.query_ball_point(P[i], .016)
            n = N[j].mean(0)
            n /= np.linalg.norm(n)
            g = np.linalg.lstsq(np.c_[P[j] - P[i], np.ones(len(j))], s[j], rcond=None)[0][:3]   # which way crosses the join
            g -= n * (g @ n)
            if np.linalg.norm(g) < 1e-6:
                continue
            g /= np.linalg.norm(g)
            g += np.cross(n, g) * RNG.normal(0, .22)
            g /= np.linalg.norm(g)
            v, f = staple(P[i], n, g, .0185 * big * RNG.uniform(.85, 1.15), .0076 * big, .0028 * big)
            out.append((v, f, P[i]))
    return out


def main():
    B, BI, BC = sculpt_file.load("body")
    B = straight(B)
    H, HI, HC = sculpt_file.load("head")

    # off with the head, and the tail
    x, y, zz = B.T
    neck_end = x + .292 + .10 * (y - .28)
    tail = (x > .336 + .35 * np.clip(.13 - y, 0, .1)) & (y > -.17) & ~((y < .06) & (x < .345)) | (x > .345) & (y > .0) | (x > .392)
    tail &= ~((y < -.10) & (x < .40) & (np.abs(zz) > .09))
    B, BI, BC = keep(B, BI, (neck_end > 0) & ~tail & ~((x < -.255) & (y > .1) & (np.abs(zz) > .058)), BC)
    B, BI, BC = close(B, BI, BC)
    B = reshape(B)
    N = normals(B, BI)
    B, BF = dress(B, N)
    N = normals(B, BI)

    H[:, 2] *= 1.10                                             # broader than it was painted
    H = H * rig.HEAD_SCALE + rig.HEAD_AT
    HN = normals(H, HI)
    print("high", len(B), len(BI), len(H), len(HI), flush=True)

    parts = []   # vertices, faces, kind, weights (one row: rigid)

    def rigid(name):
        w = np.zeros(len(NAMES))
        w[INDEX[name]] = 1
        return w

    v, f = fast_simplification.simplify(B.astype("f4"), BI.astype("i4"), target_count=BODY_TRIS, agg=5)
    v, f = np.asarray(v, float), np.asarray(f, np.int64)
    w = weights(v)
    w = spread(v, f, w, SOFT * step(-.30, -.24, v[:, 1]))
    parts.append((v, f, FLESH, w))

    v, f = fast_simplification.simplify(H.astype("f4"), HI.astype("i4"), target_count=HEAD_TRIS, agg=4)
    v, f = np.asarray(v, float), np.asarray(f, np.int64)
    hinge = at("jaw")
    a = np.degrees(np.arctan2(v[:, 1] - hinge[1], v[:, 0] - hinge[0])) % 360
    j = step(203, 224, a) * step(318, 285, a)
    w = np.zeros((len(v), len(NAMES)))
    w[:, INDEX["jaw"]], w[:, INDEX["head"]] = j, 1 - j
    parts.append((v, f, SKULL, w))

    # what is behind the teeth: the neck's meat, all the way into the skull
    t = np.linspace(0, 1, 9)
    path = np.array([-.235, .262, 0]) * (1 - t)[:, None] + np.array([-.372, .216, 0]) * t[:, None]
    v, f = tube(path, .060 * np.sqrt(np.maximum(1 - np.square(np.maximum(t - .45, 0) / .58), .02)), 14, .80)
    v += (noise(v, 60, 31)[:, None] - .5) * .010
    parts.append((v, f, THROAT, weights(v)))

    tree = cKDTree(B)
    anchor_w = weights(B[::7])
    near = cKDTree(B[::7])

    def follows(p):
        return anchor_w[near.query(p, k=12)[1]].mean(0)

    # spines out of its back: long over the shoulders, broken off here and there
    ridge = np.arange(-.215, .30, .0235)
    for i, x0 in enumerate(ridge):
        m = (np.abs(B[:, 0] - x0) < .008) & (np.abs(B[:, 2]) < .02) & (B[:, 1] > .1)
        if not m.any():
            continue
        top = B[m][B[m][:, 1].argmax()]
        L = .030 + .078 * bump(x0, -.10, .085) + .022 * bump(x0, .20, .06)
        L *= RNG.uniform(.72, 1.2) * (.45 if i in (4, 9, 15) else 1)
        side = RNG.normal(0, .010)
        base = np.array([x0, top[1] - .016, RNG.normal(0, .003)])
        tip = base + np.array([.62 * L, L + .012, side])
        v, f = spike(base, tip, .0098 + .060 * L, np.array([-.05 * L, .10 * L, 0]))
        parts.append((v, f, SPIKE, follows(base + [0, .012, 0])))
    # ribs that came through, and spurs on the heavy leg
    for p, d, L, r, b in (((.018, .118, -.10), (.55, .10, -1), .062, .0066, (0, .012, -.012)), ((.052, .108, -.09), (.62, -.05, -1), .054, .0060, (0, .010, -.012)),
                          ((-.012, .096, -.10), (.45, -.12, -1), .050, .0062, (0, .010, -.010)), ((.084, .122, .08), (.70, .15, 1), .046, .0056, (0, .010, .010)),
                          ((-.105, -.022, -.135), (1, .35, -.45), .074, .0120, (0, .012, 0)), ((-.118, -.075, -.14), (1, .10, -.55), .046, .0090, (0, .006, 0)),
                          ((-.118, -.120, -.14), (1, .0, -.45), .032, .0074, (0, .004, 0)), ((.312, .02, .10), (1, .3, .5), .040, .0076, (0, .008, 0)),
                          ((-.135, .20, -.10), (.25, .75, -1), .070, .0105, (0, .012, -.008)), ((-.165, .175, -.105), (.1, .55, -1), .052, .0086, (0, .010, -.006)),
                          ((-.105, .215, -.09), (.45, .8, -1), .048, .0080, (0, .008, -.006))):
        i = tree.query(p)[1]
        d = np.asarray(d, float) / np.linalg.norm(d)
        v, f = spike(B[i] - d * .016, B[i] + d * L, r, b)
        parts.append((v, f, SPIKE, follows(B[i])))
    # the bones of a tail
    chain = [at(f"tail_{i}") for i in range(1, 7)] + [np.array(rig.TAIL_TIP)]
    for i in range(6):
        p, q = chain[i], chain[i + 1]
        for k, (a_, b_) in enumerate(((0, .5), (.5, 1))):
            r = .0150 * (1 - .115 * (i + k * .5))
            for v, f in vertebra(p + (q - p) * a_, p + (q - p) * b_, r):
                parts.append((v, f, VERTEBRA, rigid(f"tail_{i + 1}")))
    d = chain[6] - chain[5]
    d /= np.linalg.norm(d)
    parts.append((*spike(chain[6] - d * .01, chain[6] + d * .075 + [0, .022, 0], .0088, (0, -.008, 0)), VERTEBRA, rigid("tail_6")))
    v, f = tube([at("tail_1") + [-.045, .002, 0], at("tail_1") + [-.01, 0, 0], at("tail_1") + [.018, -.003, 0]], [.034, .026, .012], 10)
    parts.append((v, f, THROAT, rigid("pelvis")))

    iron = staples(B, N)
    for v, f, p in iron:
        parts.append((v, f, IRON, follows(p)))
    # rivets where the skull is held on: half in bone, half in meat
    skull = cKDTree(H)
    for a_ in np.linspace(-2.0, 2.0, 9):
        o, ray = np.array([-.262, .262, 0]), np.array([0, np.cos(a_), np.sin(a_)])
        ts = np.linspace(.03, .16, 60)
        rear, front = o + [.012, 0, 0], o + [-.036, .002, 0]
        def hit(c, tr):
            q = c + ts[:, None] * ray
            dd = tr.query(q)[0]
            return q[np.flatnonzero(dd < .004)[-1]] if (dd < .004).any() else None
        p0, p1 = hit(rear, tree), hit(front, skull)
        if p0 is None or p1 is None or np.linalg.norm(p1 - p0) > .11:
            continue
        lift = ray * .010
        v, f = tube([p0 - ray * .006, p0 + lift * .8, (p0 + p1) / 2 + lift * 1.7, p1 + lift, p1 - ray * .006], [.0034] * 5, 6, 1.0, up=np.cross(p1 - p0, ray), cap=False)
        parts.append((v, f, IRON, rigid("neck_2") * .5 + rigid("head") * .5))
    print("staples", len(iron), flush=True)

    PP, FF, KK, WW, TT = [], [], [], [], []
    base = 0
    for v, f, k, w in parts:
        PP.append(v)
        FF.append(f + base)
        KK.append(np.full(len(f), k))
        t = np.full(len(v), .5)
        if k == SPIKE:                                # how far along the horn
            rings = (len(v) - 2) // 7
            t = np.r_[np.repeat(np.linspace(0, 1, rings), 7), 0, 1]
        TT.append(t)
        WW.append(np.broadcast_to(w, (len(v), len(NAMES))))
        base += len(v)
    P, F, K, W = (np.concatenate(a) for a in (PP, FF, KK, WW))
    o = np.argsort(-W, 1)[:, :4]
    w = np.take_along_axis(W, o, 1)
    w[w < .015] = 0
    w /= w.sum(1, keepdims=True)
    print("verts", len(P), "tris", len(F), {k: int((K == k).sum()) for k in range(6)}, "extent m", rig.metres(P).min(0).round(2), rig.metres(P).max(0).round(2))
    np.savez(OUT / "body.npz", P=rig.metres(P), S=P, I=F, kind=K, J=o, W=w, along=np.concatenate(TT))
    np.savez(OUT / "high.npz", BP=B.astype("f4"), BN=N.astype("f4"), BC=BC, BF=BF.astype("f4"), BI=BI.astype("i4"),
             HP=H.astype("f4"), HN=HN.astype("f4"), HC=HC, HI=HI.astype("i4"))


if __name__ == "__main__":
    sys.exit(main())
