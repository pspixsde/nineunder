"""Step 3: his clothes fall on to him, once, in Blender (sculpt_cloth.npz). Only needed when their cut changes, or his
body does: everything after this reads the saved result.

  python cloth.py [sack] [skirt] [--again]          BLENDER in the environment if it is not where it usually is"""
import json
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

import numpy as np
from scipy.spatial import cKDTree

import anatomy
import hood
import rig
import shapes as S

SAVED = anatomy.sculpt_file.HERE / "sculpt_cloth.npz"
BLENDER = os.environ.get("BLENDER", r"C:\Program Files\Blender Foundation\Blender 4.2\blender.exe")
step = anatomy.step


def grid(lo, hi, cell):
    n = np.ceil((np.array(hi) - lo) / cell).astype(int)
    return n, np.stack(np.meshgrid(*[np.arange(k) for k in n], indexing="ij"), -1).reshape(-1, 3) * cell + lo


def net(field, lo, cell, rounds=12):
    """The surface field = 0 as even, nearly square triangles pairs: one point to a cell, then smoothed along the surface."""
    s = field < 0
    n = np.array(field.shape) - 1
    corner = [np.array([d & 1, d >> 1 & 1, d >> 2 & 1]) for d in range(8)]
    cut = lambda c: s[c[0]:n[0] + c[0], c[1]:n[1] + c[1], c[2]:n[2] + c[2]]  # noqa: E731
    total = sum(cut(c).astype("u1") for c in corner)
    on = (total > 0) & (total < 8)
    ids = np.full(on.shape, -1)
    ids[on] = np.arange(on.sum())
    P = (np.argwhere(on) + .5) * cell + lo
    F = []
    for a in range(3):
        b, c = (a + 1) % 3, (a + 2) % 3
        sl = lambda k: tuple(slice(1, m) if i != a else slice(k, m + k) for i, m in enumerate(n))  # noqa: E731
        p, q = s[sl(0)], s[sl(1)]
        for way, sign in ((p & ~q, 1), (~p & q, -1)):
            at = np.argwhere(way)
            if len(at) == 0:
                continue
            at[:, b] += 1
            at[:, c] += 1
            e = lambda i, j: ids[tuple((at - i * np.eye(3, dtype=int)[b] - j * np.eye(3, dtype=int)[c]).T)]  # noqa: E731
            quad = np.stack([e(1, 1), e(0, 1), e(0, 0), e(1, 0)], 1)
            F.append(quad if sign > 0 else quad[:, ::-1])
    F = np.concatenate(F)
    F = F[(F >= 0).all(1)]
    from scipy import ndimage
    from scipy.sparse import coo_matrix, diags
    e = np.concatenate([F[:, [0, 1]], F[:, [1, 2]], F[:, [2, 3]], F[:, [3, 0]]])
    A = coo_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), shape=(len(P),) * 2).tocsr()
    A = diags(1 / np.maximum(np.asarray(A.sum(1)).ravel(), 1)).dot(A)
    val = lambda q: ndimage.map_coordinates(field, ((q - lo) / cell).T, order=1, mode="nearest")  # noqa: E731
    for _ in range(rounds):
        P = P * .4 + (A @ P) * .6
        for _ in range(2):
            g = S.unit(np.stack([val(P + h) - val(P - h) for h in np.eye(3) * cell * .7], 1))
            P = P - g * np.clip(val(P), -cell, cell)[:, None]
    return P, F


def halves(F):
    """Triangles out of quads, the cut changing sides."""
    k = np.arange(len(F)) % 2 == 0
    return np.concatenate([F[k][:, [0, 1, 2]], F[k][:, [0, 2, 3]], F[~k][:, [0, 1, 3]], F[~k][:, [1, 2, 3]]])


def tidy(P, F, *more):
    """The largest connected piece, without points nothing uses."""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    e = np.concatenate([F[:, [k, (k + 1) % F.shape[1]]] for k in range(F.shape[1])])
    _, lab = connected_components(coo_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), shape=(len(P),) * 2))
    F = F[lab[F[:, 0]] == np.bincount(lab[F[:, 0]]).argmax()]
    u, inv = np.unique(F, return_inverse=True)
    return P[u], inv.reshape(F.shape), *[m[u] for m in more]


def fall(name, P, F, hold, slack, sew, body, **how):
    src, dst = rig.OUT / f"drape_{name}.npz", rig.OUT / f"drape_{name}.npy"
    m = rig.SCALE
    if "--again" in sys.argv and dst.exists():              # only what is done to it afterwards has changed
        return np.load(dst).astype(float) / m
    body = body() if callable(body) else body
    np.savez(src, P=P * m, F=F, hold=hold, slack=slack, sew=np.asarray(sew, int).reshape(-1, 2), CP=body[0] * m, CF=body[1], how=json.dumps(how))
    r = subprocess.run([BLENDER, "--background", "--factory-startup", "-t", "8", "--python-exit-code", "3", "--python", str(anatomy.sculpt_file.HERE / "drape.py"), "--", str(src), str(dst)],
                       capture_output=True, text=True)
    if r.returncode or "draped" not in r.stdout:
        raise RuntimeError(r.stdout[-1500:] + r.stderr[-1500:])
    print(name, [x for x in r.stdout.splitlines() if x.startswith("draped")][0], flush=True)
    return np.load(dst).astype(float) / m


def edges(F):
    """Every edge once, and how many faces it has."""
    e = np.sort(np.concatenate([F[:, [k, (k + 1) % F.shape[1]]] for k in range(F.shape[1])]), 1)
    return np.unique(e, axis=0, return_counts=True)


def neighbours(F, n):
    """A matrix that takes the mean of a point's neighbours."""
    from scipy.sparse import coo_matrix, diags
    u, _ = edges(F)
    A = coo_matrix((np.ones(len(u) * 2), (np.r_[u[:, 0], u[:, 1]], np.r_[u[:, 1], u[:, 0]])), shape=(n, n)).tocsr()
    return diags(1 / np.maximum(np.asarray(A.sum(1)).ravel(), 1)).dot(A).tocsr()


def ease(P, F, rounds):
    """Takes the finest ripples out; edges stay as they are."""
    u, n = edges(F)
    A = neighbours(F, len(P))
    edge = np.zeros(len(P), bool)
    edge[u[n == 1]] = True
    for k in range(rounds):
        for w in (.55, -.35):                                # out and most of the way back: it does not shrink
            P = P + (A @ P - P) * np.where(edge, 0, w)[:, None]
    return P


def solid(lo, hi, cell, field):
    """What the cloth falls on, as a mesh."""
    import fast_simplification
    from skimage import measure
    n, q = grid(lo, hi, cell)
    f = np.pad(field(q).reshape(n), 1, constant_values=.02)
    V, F, _, _ = measure.marching_cubes(f, 0.0)
    V = (V - 1) * cell + lo
    g = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]])
    if np.einsum("ij,ij->", g, V[F].mean(1) - V.mean(0)) < 0:
        F = F[:, ::-1]
    v, F = fast_simplification.simplify(V.astype("f4"), F.astype("i4"), target_count=9000, agg=3)
    return v.astype(float), F.astype(int)


# ---- the sack ------------------------------------------------------------------------------------------------
def torn(P, F, where, cell):
    """Points on an edge that was cut along the cells go to where it is torn: where(P) = 0."""
    e = np.sort(np.concatenate([F[:, [k, (k + 1) % F.shape[1]]] for k in range(F.shape[1])]), 1)
    u, n = np.unique(e, axis=0, return_counts=True)
    b = np.unique(u[n == 1])
    P = P.copy()
    for _ in range(3):
        v = where(P[b])
        g = np.stack([where(P[b] + h) - where(P[b] - h) for h in np.eye(3) * cell * .3], 1) / (cell * .6)
        d = -g * (v / np.maximum((g * g).sum(1), .2))[:, None]
        P[b] += d * np.minimum(1, cell * .45 / np.maximum(np.linalg.norm(d, axis=1), 1e-9))[:, None]
    return P


def sack(own):
    from scipy import ndimage

    import gear
    cell = .0040
    lo, hi = np.array([-.225, .205, -.175]), np.array([.225, .505, .175])
    n, q = grid(lo, hi, cell)
    kept = rig.OUT / "bust.npy"
    if "--again" in sys.argv and kept.exists():
        bust = np.load(kept)
    else:
        bust = np.maximum(own(q, 3), gear.headless(q) * .7).reshape(n)
        np.save(kept, bust.astype("f4"))
    bust = np.minimum(ndimage.gaussian_filter(bust, .014 / cell) - .002, bust).ravel()                  # it spans the hollows
    body = lambda: solid(lo, hi, .0040, lambda p: np.minimum(hood.form(p), np.maximum(own(p, 3), gear.headless(p) * .7)))
    P, F = net(hood.sack(q, bust).reshape(n), lo, cell, 8)

    def there(p):
        up = hood.tie(p) > .006
        return np.where(up, -np.maximum(hood.eyeholes(p), hood.tear(p)), np.minimum(hood.hem(p), .02))
    F = F[there(P[F].mean(1)) > 0]
    P, F = tidy(P, F)
    P = torn(P, F, there, cell)
    t = hood.tie(P)
    hold = np.exp(-(t / .0050) ** 2)
    hold = np.where(hold < .2, 0, np.minimum(1, 1.4 * hold))
    slack = np.where(t > 0, .008, .0) * (1 - hold)
    face = np.maximum(np.exp(-(np.hypot(P[:, 0], (P[:, 1] - hood.MOUTH[1] - .004) * 2.2) / .044) ** 4), .8 * np.exp(-(np.abs(P[:, 1] - hood.EYES[0, 1]) / .020) ** 4))
    face = np.maximum(.60 * face * (P[:, 2] > .055), .55 * step(.352, .372, P[:, 1]) * step(.015, .030, t))
    hold = np.maximum(hold, face)                              # his face stays where his eyes and teeth are
    # the thread: from a point a little above the rip to one a little below it
    front = np.flatnonzero((P[:, 2] > .06) & (t > .004))
    near = lambda x, y: front[np.argmin(np.hypot(P[front, 0] - x, P[front, 1] - y))]  # noqa: E731
    sew = []
    for a, b, up, dn, _ in hood.STITCHES:
        (ya, wa), (yb, wb) = hood.rip(a), hood.rip(b)
        sew.append((near(a, ya + wa + up), near(b, yb - wb - dn)))
    for s, half in hood.CAUGHT:
        y = hood.UP[0, 1] + s * (hood.UP[-1, 1] - hood.UP[0, 1])
        x = np.interp(y, hood.UP[:, 1], hood.UP[:, 0])
        sew.append((near(x - half, y + .001), near(x + half, y - .001)))
    X = fall("sack", P, halves(F), hold, slack, sew, body, frames=36, mass=.8, stiff=25, shear=12, bend=5, thread=1.6, quality=7, care=2)
    X = ease(X, F, 9)
    # between two stitches it gapes: the upper lip has shrunk, the lower one hangs
    x = P[:, 0]
    mid, wide = hood.rip(x)
    up = P[:, 1] > mid
    held = np.max([np.exp(-((x - (a * up + b * ~up)) / .0052) ** 2) for a, b, *_ in hood.STITCHES], 0)
    free = np.sqrt(np.clip(1 - (x / hood.CORNER) ** 2, 0, 1)) * (1 - .85 * held) * np.exp(-(np.maximum(np.abs(P[:, 1] - mid) - wide, 0) / .013) ** 2) * (P[:, 2] > .06) * (t > .004)
    X = X + np.outer(free, [0, 1, 0]) * np.where(up, .0018, -.0050)[:, None] + np.outer(free * ~up, [0, 0, .0016])
    return dict(P=X, F=F, sew=np.array(sew), rest=P)


# ---- the skirt -----------------------------------------------------------------------------------------------
def rag(hips, a0, a1, long, off, seed, cell, folds, gone=0, top=.014):
    """A sheet wound round his hips between two angles, already in loose folds; long(a): its lowest point."""
    import gear
    whole = a1 - a0 > 6.2
    nc, nr = int((a1 - a0) * .155 / cell), int((top + .23) / cell) if not whole else int((top + .17) / cell)
    s, t = np.meshgrid(np.linspace(0, 1, nc, endpoint=not whole), np.linspace(0, 1, nr), indexing="ij")
    a = a0 + (a1 - a0) * s
    y = top + (long(a[:, 0])[:, None] - top) * t
    fold = np.sin(a * 10 + 2.4 * np.sin(a * 2 + seed)) + .5 * np.sin(a * 17 + seed)
    r = off + folds * (.8 + fold) * step(-.05, .7, t) + .010 * t
    V = hips.point(a.ravel(), y.ravel(), r.ravel())
    i, j = np.meshgrid(np.arange(nc if whole else nc - 1), np.arange(nr - 1), indexing="ij")
    i, j = i.ravel(), j.ravel()
    F = np.stack([i * nr + j, i * nr + j + 1, (i + 1) % nc * nr + j + 1, (i + 1) % nc * nr + j], 1)
    rng = np.random.default_rng(seed)
    at, keep = np.stack([(i + .5) / nc, (j + .5) / nr], 1), np.ones(len(F), bool)
    for _ in range(gone):
        d = (at - [rng.uniform(.15, .85), rng.uniform(.50, .85)]) / [rng.uniform(.04, .08), rng.uniform(.03, .08)]
        keep &= np.hypot(*d.T) > 1 + .25 * gear.wave(np.arctan2(*d.T) * 1.5, seed)
    F = F[keep]
    n = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 3]] - V[F[:, 0]])
    if (n * (V[F].mean(1) - gear.MID) * [1, 0, 1]).sum() < 0:
        F = F[:, ::-1]
    u, inv = np.unique(F, return_inverse=True)
    return V[u], inv.reshape(-1, 4), t.ravel()[u]


def skirt(_):
    import build_body
    import gear
    own = build_body.naked()
    hips = gear.Hips(own)
    deg, wave = np.radians, gear.wave
    f = own.f[(own.arm[own.f] < .3).all(1) & (own.p[own.f][:, :, 1] < .09).all(1)]
    u, inv = np.unique(f, return_inverse=True)
    body = own.p[u], inv.reshape(-1, 3)
    how = dict(frames=34, mass=.7, stiff=22, shear=10, bend=3.0, quality=6, care=2, thread=1.0, air=3)

    def lay(name, parts, body):
        P, F, T, C, n = [], [], [], [], 0
        for k, (v, f_, t) in enumerate(parts):
            P.append(v), F.append(f_ + n), T.append(t), C.append(np.full(len(v), k))
            n += len(v)
        P, F, T = np.concatenate(P), np.concatenate(F), np.concatenate(T)
        hold = np.where(P[:, 1] > -.004, 1.0, 0)
        return fall(name, P, halves(F), hold, np.full(len(P), .0), [], body, **how), F, np.concatenate(C), P
    long = lambda at, amp, f, s: lambda a: at(a) + amp * wave(a * f, s, 1.3)  # noqa: E731
    X, F, C, R = lay("under", [rag(hips, -np.pi, np.pi, long(lambda a: -.152 - .022 * np.abs(np.sin(a)), .026, 6.5, 21), .0070, 3, .0068, .0095)], body)
    tri = halves(F)
    both = np.concatenate([body[0], X]), np.concatenate([body[1], tri + len(body[0])])
    X2, F2, C2, R2 = lay("over", [
        rag(hips, deg(-33), deg(28), long(lambda a: -.300 + .115 * np.abs((a + .03) / .54) ** 1.6, .030, 12, 23), .0190, 5, .0060, .0060, 2),
        rag(hips, deg(180 - 38), deg(180 + 38), long(lambda a: -.272 + .080 * np.abs((a - np.pi) / .66) ** 1.6, .032, 11, 25), .0190, 8, .0062, .0065, 3),
        rag(hips, deg(50), deg(104), long(lambda a: -.190 + 0 * a, .022, 10, 27), .0180, 11, .0062, .0055, 1),
        rag(hips, deg(-112), deg(-56), long(lambda a: -.182 + 0 * a, .022, 10, 29), .0180, 13, .0062, .0055, 1)], both)
    # what still pokes through the upper layer goes back under it
    m = gear.MID
    ang = lambda q: np.arctan2(q[:, 0] - m[0], q[:, 2] - m[2])  # noqa: E731
    flat = lambda q: np.stack([ang(q) * .16, q[:, 1]], 1)  # noqa: E731
    r = lambda q: np.hypot(q[:, 0] - m[0], q[:, 2] - m[2])  # noqa: E731
    d, i = cKDTree(flat(X)).query(flat(X2), k=5)
    need = np.where(d < .012, r(X)[i] + .0040, 0).max(1)
    k = np.maximum(need / np.maximum(r(X2), 1e-6), 1)[:, None]
    X, X2 = ease(X, F, 12), ease(X2, F2, 12)
    X2 = (X2 - m) * np.where([[True, False, True]], k, 1) + m
    X2 = ease(X2, F2, 6)
    return dict(P=np.concatenate([X, X2]), F=np.concatenate([F, F2 + len(X)]), part=np.concatenate([C, C2 + 1]), rest=np.concatenate([R, R2]))


GARMENTS = {"sack": sack, "skirt": skirt}


def load(name):
    """dict: P where it lies, F quads or triangles, rest (where its points were before it fell), and its own things."""
    z = np.load(SAVED)
    out = {k.split(".")[1]: z[k] for k in z.files if k.split(".")[0] == name}
    out["P"] = out["P"].astype(float) / 65535 * out["P_"][1] + out["P_"][0]
    out["rest"] = out["rest"].astype(float) / 65535 * out["rest_"][1] + out["rest_"][0]
    return out


def main():
    names = [n for n in sys.argv[1:] if n in GARMENTS] or list(GARMENTS)
    own = anatomy.Skin(*anatomy.load()[:2]) if "sack" in names else None
    with ThreadPoolExecutor(3) as pool:
        made = dict(zip(names, pool.map(lambda n: GARMENTS[n](own), names)))
    old = dict(np.load(SAVED)) if SAVED.exists() else {}
    old = {k: v for k, v in old.items() if k.split(".")[0] in GARMENTS and k.split(".")[0] not in made}
    for n, g in made.items():
        for k, v in g.items():
            if k in ("P", "rest"):
                lo, size = v.min(0), np.ptp(v, 0)
                old[f"{n}.{k}"], old[f"{n}.{k}_"] = np.round((v - lo) / size * 65535).astype("u2"), np.stack([lo, size])
            else:
                old[f"{n}.{k}"] = v.astype("i4") if v.dtype.kind == "i" else v
    np.savez_compressed(SAVED, **old)
    print(SAVED.name, SAVED.stat().st_size // 1024, "KB", {n: len(g["P"]) for n, g in made.items()})


if __name__ == "__main__":
    main()
