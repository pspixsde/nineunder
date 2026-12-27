"""Step 2 of the nest: cuts its skin into what stays, what peels back and what flies off, and paints everything
-> build/hive/nest_mesh.npz, nest_layout.json and nest_*.jpg.   python nest_bake.py [texture size]"""
import json
import sys

import moderngl
import numpy as np

import bake
import nest_body as body
import swarmer_bake
import swarmer_body
import swarmer_rig
from nest_body import FLAPS, CHIPS, MID, frame, hull, opening
from sculpt import *
from swarmer_bake import pores, vein

SIZE = int(sys.argv[1]) if len(sys.argv) > 1 else 4096
THICK, WALL = .085, .20                                                      # of a torn piece; how deep the edge of what stays goes
PEEKS = [(0, -.02), (1, .01), (7, .0), (8, -.03)]                            # holes with somebody at home, how far out it looks
LOBES = [(.95, 2.2, .0), (-.92, 2.0, .15), (.62, 1.45, .3), (-.72, 1.15, .2), (.45, 2.85, -.1), (-.5, 2.75, .1), (.75, 1.7, -.8), (-.7, 1.8, -.75)]


def paint(name, X, N, x):
    if name.startswith("sw_"):
        return swarmer_bake.paint(name[3:], X, N, x)
    c, *rest = made_of(name, X, N, x)
    if name == "comb":                                                       # nothing would be left to see of it
        x["open"] = .42 + .58 * x["open"]
    return c * (.52 + .48 * step(.06, .8, x["open"]))[:, None], *rest


def made_of(name, X, N, x):
    hol = x["hollow"]
    pit, ridge = step(.10, 1.0, hol), step(.05, .9, -hol)
    big, mid = cloud(X, 2.6, 1), cloud(X, 13, 2)
    small = cloud(X, 60, 5, 3)
    if name == "skin":
        t, rim, tube, bile, cleft = x["relief"], x["rim"], x["tube"], x["bile"], x["cleft"]
        c = mix(rgb(222, 197, 172), rgb(243, 228, 206), step(.55, 1.0, t) * .8 + .2 * mid)
        c = mix(c, rgb(214, 178, 156), .6 * step(.45, .8, big))
        c = mix(c, rgb(188, 142, 124), step(.55, .18, t) * .75)
        c = mix(c, rgb(136, 78, 72), step(.24, .03, t) * .85)
        c = mix(c, rgb(178, 92, 86), .55 * vein(X, 7.5, 3, .030) * step(.2, .5, t))
        c = mix(c, rgb(162, 86, 82), .5 * vein(X, 17, 13, .030))
        near = step(.42, .10, np.abs(X[:, 0] - .02))                          # flesh is redder towards the groove
        c = mix(c, rgb(200, 138, 126), .45 * near)
        c = mix(c, mix(rgb(148, 62, 62), rgb(196, 112, 104), ridge), cleft)
        lip = mix(rgb(204, 138, 130), rgb(236, 192, 176), ridge)
        lip = mix(lip, rgb(150, 76, 74), pit * .85)
        c = mix(c, lip, rim)
        way = mix(rgb(148, 78, 72), rgb(186, 116, 100), ridge * .8)
        way = mix(way, rgb(20, 9, 9), step(.10, .62, tube) ** .8)
        c = mix(c, way, step(.02, .10, tube))
        low = step(1.35, .95, X[:, 1])
        c = mix(c, rgb(150, 104, 90), .55 * low)
        slime = step(.30, .42, bile + .30 * (cloud(X * [1, .22, 1], 14, 6) - .5)) * (bile > .02) * step(.5, .2, tube)
        c = mix(c, mix(rgb(142, 102, 34), rgb(196, 158, 70), step(.30, .75, bile + .3 * (big - .5))), slime * .80)
        rough = mix(.27 + .20 * mid + .15 * pit, .09, slime)
        fine = pores(150, 6.0e-4, 4)
        return c * (.92 + .14 * small[:, None]), rough, np.clip(.72 + .2 * slime + .1 * cleft, 0, 1), fine
    if name == "comb":
        deep = x["deep"]
        c = mix(rgb(226, 194, 136), rgb(192, 148, 92), step(.0, .5, deep + .3 * (mid - .5)))
        c = mix(c, rgb(96, 56, 34), step(.40, 1.0, deep) * .8)
        c = mix(c, rgb(150, 86, 62), .5 * step(.5, .8, big))
        c = mix(c, rgb(232, 206, 140), .5 * ridge)
        c = mix(c, rgb(110, 60, 36), .6 * pit)
        wet = step(.55, .8, cloud(X, 6, 9))
        c = mix(c, rgb(206, 168, 64), .5 * wet)
        return c * (.9 + .2 * small[:, None]), mix(.45, .12, wet), .55 + .35 * wet, pores(120, 9.0e-4, 6)
    if name == "roots":
        h = X[:, 1]
        c = mix(rgb(176, 122, 108), rgb(214, 170, 146), ridge * .8 + .2 * mid)
        c = mix(c, rgb(150, 86, 80), .5 * step(.4, .75, big))
        c = mix(c, rgb(112, 62, 56), pit * .8)
        c = mix(c, rgb(92, 66, 54), .75 * step(.20, -.02, h + .10 * (mid - .5)))
        run = step(.60, .74, cloud(X * [1, .12, 1], 9, 4)) * step(.05, .3, h)
        c = mix(c, rgb(164, 126, 52), .7 * run)
        fibre = lambda P: 1.6e-3 * noise(P * [1, .14, 1], 60, 3) + 5e-4 * noise(P, 170, 2)
        return c * (.9 + .2 * small[:, None]), mix(.36 + .2 * mid, .10, run), .62 + .3 * run, fibre
    if name == "flesh":                                                      # torn edges and the backs of what tore off
        k = x["layer"]                                                       # 0 at the skin .. 1 within
        k2 = k + .22 * (cloud(X, 18, 7) - .5)
        c = mix(rgb(224, 190, 164), rgb(204, 136, 120), step(.05, .22, k2))
        c = mix(c, rgb(150, 76, 70), step(.25, .5, k2))
        c = mix(c, rgb(170, 92, 72), step(.7, .95, k2) * .7)
        c = mix(c, rgb(226, 186, 158), .35 * vein(X, 16, 5, .05))
        c = mix(c, rgb(104, 46, 44), .5 * step(.5, .75, mid))
        return c * (.88 + .22 * small[:, None]), .16 + .22 * mid, np.full(len(X), .92), lambda P: 3.5e-3 * noise(P, 40, 3) + 1.4e-3 * noise(P * [1, .3, 1], 110, 2)
    if name == "strands":
        c = mix(rgb(214, 180, 112), rgb(176, 112, 84), mid)
        return c, .16 + .1 * mid, np.full(len(X), .88), lambda P: 6e-4 * noise(P, 120, 2)
    c = mix(rgb(158, 116, 36), rgb(206, 170, 78), step(.2, .9, small))      # bile
    return c, np.full(len(X), .07), np.full(len(X), 1.0), None


def cut(P, I, holes):
    """Which piece every triangle of the skin belongs to: -1 stays, 0.. flaps, then chips."""
    mid = P[I].mean(1)
    seeds = np.array(FLAPS + CHIPS)
    left = mid[:, 0] > .02
    q = mid + .16 * np.stack([noise(mid, 5, k) - .5 for k in range(3)], 1)
    d = np.linalg.norm(q[:, None] - seeds[None], axis=2)
    d[:, :len(FLAPS)] *= .80
    d += 9 * (left[:, None] != (seeds[None, :, 0] > .02))
    # a triangle that straddles the groove goes with its middle
    own = np.where(opening(mid, holes) > 0, d.argmin(1), -1)
    small = np.array([np.linalg.norm(mid - holes[k][0], axis=1) < holes[k][1] * 1.75 for k in body.SMALL])
    for s in small:                                                          # a small hole goes whole
        own[s & (np.sign(mid[:, 0] - .02) == np.sign(mid[s, 0].mean() - .02))] = np.bincount(np.maximum(own[s], 0)).argmax()
    # no crumbs: whatever is not joined to the main part of its piece goes to a neighbour
    e = np.sort(np.concatenate([I[:, [0, 1]], I[:, [1, 2]], I[:, [2, 0]]]), 1)
    t = np.tile(np.arange(len(I)), 3)
    o = np.lexsort((e[:, 1], e[:, 0]))
    e, t = e[o], t[o]
    same = np.flatnonzero((e[1:] == e[:-1]).all(1))
    a, b = t[same], t[same + 1]
    from scipy.sparse.csgraph import connected_components
    for _ in range(400):                                                     # one ring of triangles a time
        k = own[a] == own[b]
        _, c = connected_components(coo_matrix((np.ones(k.sum()), (a[k], b[k])), (len(I),) * 2), False)
        n = np.bincount(c)
        keep = np.zeros(len(n), bool)
        for p in np.unique(own):
            u = np.unique(c[own == p])
            keep[u[np.argmax(n[u])]] = True
        crumb = ~keep[c]
        if not crumb.any():
            break
        for x, y in ((a, b), (b, a)):
            s = crumb[x] & ~crumb[y]
            own[x[s]] = own[y[s]]
    return own


def shells(P, I, own):
    """Sides and backs for the torn pieces, sides for the hole they leave. Returns points, triangles, owner, layer."""
    pts, tri, who, lay = [], [], [], []
    n = 0
    down = unit(MID - P)

    def add(p, i, w, l):
        nonlocal n
        pts.append(p)
        tri.append(i + n)
        who.append(np.full(len(i), w))
        lay.append(l)
        n += len(p)
    for k in np.unique(own):
        T = I[own == k]
        deep = WALL if k < 0 else THICK
        e = np.concatenate([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]])
        key, back = e[:, 0] * len(P) + e[:, 1], e[:, 1] * len(P) + e[:, 0]
        rim = e[~np.isin(key, back)]
        ids, r = np.unique(rim, return_inverse=True)
        r = r.reshape(-1, 2)
        m = len(ids)
        rng = np.random.default_rng(int(k) + 5)
        rag = rng.uniform(.8, 1.15, m)[:, None]
        rows = [P[ids], P[ids] + down[ids] * deep * .45 * rag, P[ids] + down[ids] * deep]
        i = []
        for a in range(2):
            x, y = r[:, 0] + a * m, r[:, 1] + a * m
            i += [np.stack([y, x, x + m], 1), np.stack([y, x + m, y + m], 1)]
        add(np.concatenate(rows), np.concatenate(i), k, np.repeat([0, .5, 1.0], m))
        if k >= 0:
            T = T[(unit(np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])) * -down[T[:, 0]]).sum(1) > .12]     # no backs for what already looks inwards
            ids, r = np.unique(T, return_inverse=True)
            wob = .85 + .3 * noise(P[ids], 9, 3)[:, None]
            edge = np.isin(ids, rim)[:, None]
            add(P[ids] + down[ids] * deep * np.where(edge, 1, wob), r.reshape(-1, 3)[:, ::-1], k, np.full(len(ids), .9))
    return np.concatenate(pts), np.concatenate(tri), np.concatenate(who), np.concatenate(lay)


def inner_strands(holes):
    """Webs across the hollow: knots of membrane slung between the walls, thick where they grip, thin between."""
    rng = np.random.default_rng(16)
    parts = []

    def wall(a, s, up):
        d = unit([s * up, np.sin(a), np.cos(a)])
        q = MID + d * np.linspace(.2, 1.3, 200)[:, None]
        return q[np.argmax(hull(q) > -.15)]
    for a, z, legs in ((92, .30, 6), (55, .52, 6), (14, .60, 6), (-30, .45, 6), (128, -.15, 6), (155, -.45, 6)):
        a = np.radians(a)
        knot = MID + np.array([rng.uniform(-.10, .10), np.sin(a) * z * 1.05 - .13, np.cos(a) * z * 1.05])
        ends = [wall(a + np.radians(rng.uniform(-38, 38)), s, rng.uniform(.45, 1.5)) for s in (1, -1) * (legs // 2)]
        fat = rng.uniform(.75, 1.25)
        for e in ends:
            sag = np.array([0, -rng.uniform(.03, .11), 0]) + rng.normal(0, .025, 3)
            c = curve([knot, knot * .62 + e * .38 + sag, knot * .28 + e * .72 + sag * .6, e], 10)
            t = np.linspace(0, 1, 10)
            parts.append(swarmer_body.rod(c, (.007 + .020 * (1 - t) ** 4 + .046 * t ** 7) * fat * rng.uniform(.7, 1.3), 5))
        for i in range(len(ends) - 2):                                       # a skin of thinner strings between two of them
            if rng.uniform() < .6:
                e, f = ends[i], ends[i + 2]
                for u in (.35, .62):
                    p, q = knot * (1 - u) + e * u + [0, -.05, 0], knot * (1 - u) + f * u + [0, -.05, 0]
                    c = curve([p, (p + q) / 2 + (knot - (p + q) / 2) * .18, q], 6)
                    parts.append(swarmer_body.rod(c, np.array([.011, .006, .0045, .0045, .006, .011]) * fat, 4))
    return join(parts)


def main():
    d = np.load(BUILD / "nest_pieces.npz")
    ctx = moderngl.create_standalone_context()
    holes3 = [(h[:3], h[3:6], h[6]) for h in d["holes"]]
    holes = [(c, r) for c, n, r in holes3]
    P, I = d["skin/p"].astype(float), d["skin/i"].astype(int)
    own = cut(P, I, holes)
    fp, fi, fw, fl = shells(P, I, own)
    say("skin cut:", {int(k): int((own == k).sum()) for k in np.unique(own)}, "sides and backs", len(fi))
    cp, ci = d["comb/p"].astype(float), d["comb/i"].astype(int)
    keep = opening(MID + (cp[ci].mean(1) - MID) * 1.14, holes) < .06
    for c, n, r in holes3:                                                   # nothing of it stands in the ways in
        q = cp[ci].mean(1) - c
        t = q @ n
        a, b, e = (cp[ci[:, j]] for j in range(3))
        keep &= ~((np.linalg.norm(q - t[:, None] * n, axis=1) < r * 1.45) & (t < .2) & (t > -.42) & (np.cross(b - a, e - a) @ n > 0))      # what is seen from within may stay
    ci = ci[keep]
    sp, si = inner_strands(holes)
    rp, ri = d["roots/p"].astype(float), d["roots/i"].astype(int)
    ri = ri[hull(rp[ri].mean(1)) > -.13]                                      # their tops end in the shell, not in the hollow
    low = {"skin": (P, I, 1.0), "comb": (cp, ci, .55), "roots": (rp, ri, .72), "flesh": (fp, fi, .42), "strands": (sp, si, .35), "drop": (d["drop/p"].astype(float), d["drop/i"].astype(int), 1.0)}
    sw = np.load(BUILD / "swarmer_pieces.npz")
    for n, w in (("head", 4.5), ("shield", 3.2), ("jaw", 3.5), ("feeler", 2.5)):
        low["sw_" + n] = (*fewer(sw[f"{n}/p"], sw[f"{n}/i"], {"head": 800, "shield": 420, "jaw": 220, "feeler": 80}[n]), w)
    sheet = bake.unwrap(low, SIZE, 8)
    mesh, src = {}, {}
    for n, (p, i, w) in low.items():
        take, i2, uv = sheet[n]
        q = p[take]
        N = bake.smooth_normals(q, i2)
        mesh[n] = (q, N, bake.tangents(q, N, uv, i2), uv, i2)
        src[n] = take
    skin, comb, roots_ = [(d[f"{n}/P"].astype(float), d[f"{n}/I"].astype(int)) for n in ("skin", "comb", "roots")]
    c2 = comb[1][opening(MID + (comb[0][comb[1]].mean(1) - MID) * 1.14, holes) < .06]
    s2 = skin[1][opening(skin[0][skin[1]].mean(1), holes) < 0]
    sets = {}
    for n, (Pd, Id), parts, low_ in (("skin", skin, [skin, roots_], -.9), ("roots", roots_, [skin, roots_], -.4), ("comb", comb, [(comb[0], c2), (skin[0], s2)], -.9)):
        N = normals(Pd, Id)
        x = {k.split("/x/")[1]: d[k].astype("f4") for k in d.files if k.startswith(n + "/x/")}
        x["open"] = bake.open_sky(ctx, parts, Pd, N, rays=64, px=1800, lift=.012, low=low_) ** .8
        x["hollow"] = d[f"{n}/hollow"]
        sets[n] = {"low": mesh[n], "P": Pd, "N": N, "x": x, "fine": 5}
    say("occlusion")
    # the torn sides follow their own low mesh, only finer
    q, i = fp, fi
    lay = fl
    for _ in range(2):
        m = len(q)
        e = [(q[i[:, a]] + q[i[:, b]]) / 2 for a, b in ((0, 1), (1, 2), (2, 0))]
        l = [(lay[i[:, a]] + lay[i[:, b]]) / 2 for a, b in ((0, 1), (1, 2), (2, 0))]
        k = np.arange(len(i))
        x0, x1, x2 = m + k, m + len(i) + k, m + 2 * len(i) + k
        q, lay = np.concatenate([q, *e]), np.concatenate([lay, *l])
        i = np.concatenate([np.stack([i[:, 0], x0, x2], 1), np.stack([x0, i[:, 1], x1], 1), np.stack([x2, x1, i[:, 2]], 1), np.stack([x0, x1, x2], 1)])
    N = bake.smooth_normals(q, i)
    sets["flesh"] = {"low": mesh["flesh"], "P": q, "N": N, "x": {"layer": lay.astype("f4"), "open": np.full(len(q), .8, "f4"), "hollow": np.zeros(len(q), "f4")}, "fine": 5}
    for n, p, i in (("strands", sp, si), ("drop", d["drop/P"].astype(float), d["drop/I"].astype(int))):
        sets[n] = {"low": mesh[n], "P": p, "N": normals(p, i), "x": {"open": np.ones(len(p), "f4"), "hollow": np.zeros(len(p), "f4")}, "fine": 5}
    for n in ("head", "shield", "jaw", "feeler"):
        p, i = sw[f"{n}/P"].astype(float), sw[f"{n}/I"].astype(int)
        x = {k.split("/x/")[1]: sw[k].astype("f4") for k in sw.files if k.startswith(n + "/x/")}
        N = normals(p, i)
        x["open"], x["hollow"] = bake.open_sky(ctx, [(p, i)], p, N, rays=32, px=900) ** .8, sw[f"{n}/hollow"]
        sets["sw_" + n] = {"low": mesh["sw_" + n], "P": p, "N": N, "x": x}
    bake.bake(ctx, sets, SIZE, paint, BUILD, "nest")

    # ---- the joints' places ----
    layout = {"holes": [{"at": c.tolist(), "out": n.tolist(), "wide": float(r)} for c, n, r in holes3], "lobes": [], "flaps": [], "chips": [], "drips": [], "peeks": []}
    for p in LOBES:
        layout["lobes"].append(P[np.argmin(np.linalg.norm(P - p, axis=1))].tolist())
    still = np.unique(I[own == -1])
    for k in range(len(FLAPS)):
        ids = np.unique(I[own == k])
        hinge_pts = P[np.intersect1d(ids, still)]
        mid = P[ids].mean(0)
        far = np.sign(mid[0] - .02) * (hinge_pts[:, 0] - .02) - .5 * np.abs(hinge_pts[:, 2] - mid[2])
        h = hinge_pts[far > np.percentile(far, 60)]
        hinge = h.mean(0)
        out = unit(mid - MID)
        way = mid - hinge
        way = unit(way - out * (way @ out))
        axis = np.cross(way, out)                                            # turning about it lifts the free end outwards
        reach = float(((P[ids] - hinge) @ way).max())
        layout["flaps"].append({"hinge": (hinge - out * .03).tolist(), "fold": (hinge + way * reach * .45).tolist(), "way": way.tolist(), "axis": axis.tolist(), "out": out.tolist(), "reach": reach})
    for k in range(len(CHIPS)):
        ids = np.unique(I[own == len(FLAPS) + k])
        p = P[ids] if len(ids) else np.array([CHIPS[k]])
        layout["chips"].append({"at": (p.mean(0) + unit(MID - p.mean(0)) * .04).tolist(), "size": float(np.linalg.norm(p - p.mean(0), axis=1).max())})
    for h, l in body.DROPS:
        c, n, r = holes3[h]
        R = frame(n)
        v = (P - c) @ R
        lip = P[(np.abs(v[:, 0]) < r * .35) & (v[:, 1] < -r * .8) & (v[:, 1] > -r * 1.7) & (v[:, 2] > 0)]
        at = lip[np.argmax(lip @ unit(n * [1, 0, 1]))] if len(lip) else c - R[:, 1] * r * 1.2
        layout["drips"].append({"hole": h, "at": (at - unit(n * [1, 0, 1]) * .012).tolist(), "long": l})
    heads = []
    for h, out_ in PEEKS:
        c, n, r = holes3[h]
        f = unit(n * [1, .45, 1] + [0, -.12, 0])
        R = np.stack([unit(np.cross([0, 1, 0], f)), np.cross(f, unit(np.cross([0, 1, 0], f))), f], 1) * 1.22
        at = c + n * out_ - R[:, 2] * .10 - R[:, 1] * .015
        joint = at + R @ [0, 0, .02]
        heads.append((R, at))
        jaw = [(at + R @ np.array(swarmer_rig.J[f"jaw_{s}"][1])).tolist() for s in "lr"]
        layout["peeks"].append({"at": joint.tolist(), "hole": h, "out": f.tolist(), "jaw_l": jaw[0], "jaw_r": jaw[1]})
    (BUILD / "nest_layout.json").write_text(json.dumps(layout))
    import nest_rig as rig

    # ---- weights ----
    out = {k: [] for k in ("P", "N", "T", "UV", "J", "W", "I")}

    def put(P, N, T, UV, I, J, W):
        for k, v in zip(("P", "N", "T", "UV", "J", "W"), (P, N, T, UV, J, W)):
            out[k].append(v)
        out["I"].append(I + sum(len(p) for p in out["P"][:-1]))

    def shared(P):
        """What holds a point of the body that stays: its half, a hole's rim, a breathing lobe, the ground."""
        W = np.zeros((len(P), len(rig.NAMES)))
        half = step(-.03, .07, P[:, 0])
        hole = np.zeros(len(P))
        for k, (c, n, r) in enumerate(holes3):
            q = np.linalg.norm(P - c - n * np.clip((P - c) @ n, -.4, .1)[:, None], axis=1)
            w = .85 * step(r * 1.72, r * 1.15, q) * step(-.45, -.10, (P - c) @ n)
            new = w > hole
            W[new, rig.INDEX["hole_0"]:rig.INDEX["hole_0"] + len(holes3)] = 0
            W[new, rig.INDEX[f"hole_{k}"]] = w[new]
            hole = np.maximum(hole, w)
        calm = step(.0, -.16, opening(P, holes)) * step(1.0, 1.25, P[:, 1])
        best, who = np.zeros(len(P)), np.zeros(len(P), int)
        for k, p in enumerate(rig.LOBES):
            w = .8 * step(.62, .10, np.linalg.norm(P - p, axis=1))
            who[w > best] = k
            best = np.maximum(best, w)
        best *= calm * (1 - hole / .85)
        W[np.arange(len(P)), rig.INDEX["lobe_0"] + who] = best
        rest = 1 - hole - best
        W[:, rig.INDEX["half_l"]], W[:, rig.INDEX["half_r"]] = rest * half, rest * (1 - half)
        return W

    def four(W):
        J = np.argsort(-W, axis=1)[:, :4]
        w = np.take_along_axis(W, J, 1)
        return np.where(w > 0, J, 0), w / w.sum(1, keepdims=True)

    def torn(P, k):
        W = np.zeros((len(P), len(rig.NAMES)))
        if k < len(FLAPS):
            f = rig.FLAPS[k]
            s = ((P - f["hinge"]) @ np.array(f["way"])) / f["reach"]
            c = step(.22, .72, s)
            W[:, rig.INDEX[f"flap_{k}"]], W[:, rig.INDEX[f"curl_{k}"]] = 1 - c, c
        else:
            W[:, rig.INDEX[f"chip_{k - len(FLAPS)}"]] = 1
        return W
    for name, owner in (("skin", own), ("flesh", fw)):
        P_, N_, T_, UV_, I_ = mesh[name]
        for k in np.unique(owner):
            use, i = np.unique(I_[owner == k], return_inverse=True)
            W = shared(P_[use]) if k < 0 else torn(P_[use], k)
            put(P_[use], N_[use], T_[use], UV_[use], i.reshape(-1, 3), *four(W))
    P_ = mesh["comb"][0]
    h = step(-.10, .10, P_[:, 0])
    W = np.zeros((len(P_), len(rig.NAMES)))
    W[:, rig.INDEX["half_l"]], W[:, rig.INDEX["half_r"]] = h, 1 - h
    put(*mesh["comb"], *four(W))
    P_ = mesh["strands"][0]
    h = step(-.62, .62, P_[:, 0])
    W = np.zeros((len(P_), len(rig.NAMES)))
    W[:, rig.INDEX["half_l"]], W[:, rig.INDEX["half_r"]] = h, 1 - h
    put(*mesh["strands"], *four(W))
    P_ = mesh["roots"][0]
    u, h = step(.45, 1.12, P_[:, 1]), step(-.25, .25, P_[:, 0])
    W = np.zeros((len(P_), len(rig.NAMES)))
    W[:, rig.INDEX["root"]], W[:, rig.INDEX["half_l"]], W[:, rig.INDEX["half_r"]] = 1 - u, u * h, u * (1 - h)
    put(*mesh["roots"], *four(W))
    for k, dr in enumerate(rig.DRIPS):
        P_, N_, T_, UV_, I_ = mesh["drop"]
        W = np.zeros((len(P_), len(rig.NAMES)))
        W[:, rig.INDEX[f"drip_{k}"]] = 1
        a = k * 1.3
        R = rot([0, 1, 0], np.degrees(a)) @ np.diag([1, 1, 1.0])
        s = np.array([1, dr["long"] / .5, 1])
        put((P_ * s) @ R.T + dr["at"], unit(N_ / s) @ R.T, np.concatenate([unit(T_[:, :3] * s) @ R.T, T_[:, 3:]], 1), UV_, I_, *four(W))
    for k, (R, at) in enumerate(heads):
        for piece, joint, turn, _, spot, m in swarmer_body.places():
            if piece not in ("head", "shield", "jaw", "feeler"):
                continue
            P_, N_, T_, UV_, I_ = mesh["sw_" + piece]
            P_, N_, T_ = P_ @ turn.T + spot, N_ @ turn.T, np.concatenate([T_[:, :3] @ turn.T, T_[:, 3:]], 1)
            if m:
                P_, N_, T_, I_ = P_ * [-1, 1, 1], N_ * [-1, 1, 1], T_ * [-1, 1, 1, -1], I_[:, ::-1]
            W = np.zeros((len(P_), len(rig.NAMES)))
            W[:, rig.INDEX[f"bite_{k}_{joint[-1]}" if piece == "jaw" else f"peek_{k}"]] = 1
            put(P_ @ R.T + at, unit(N_ @ R.T), np.concatenate([unit(T_[:, :3] @ R.T), T_[:, 3:]], 1), UV_, I_, *four(W))
    np.savez(BUILD / "nest_mesh.npz", **{k: np.concatenate(v) for k, v in out.items()})
    say("triangles", sum(len(i) for i in out["I"]), "points", sum(len(p) for p in out["P"]), "joints", len(rig.NAMES))


if __name__ == "__main__":
    main()
