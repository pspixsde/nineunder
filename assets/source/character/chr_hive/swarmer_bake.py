"""Step 2: one sheet for the whole swarmer, its colours and relief, and the clear wings -> build/hive/swarmer_mesh.npz + textures"""
import sys
from concurrent.futures import ThreadPoolExecutor

import moderngl
import numpy as np
from PIL import Image
from scipy import ndimage

import bake
import swarmer_body as body
import swarmer_rig as rig
from sculpt import *

SIZE = int(sys.argv[1]) if len(sys.argv) > 1 else 2048
FINE = {"head": 1.55, "jaw": 1.25, "shield": 1.15, "case": 1.05, "tail": .85, "thorax": .8, "feeler": 1.0, "thigh": .95, "shin": .95, "foot": .95, "toe": 1.0, "ribs": .5, "bristles": .2}
IVORY, BONE, WINE = rgb(236, 226, 204), rgb(212, 188, 156), rgb(112, 58, 58)


def vein(P, scale, seed, wide=.05):
    """1 on thin lines that branch and wander over the surface."""
    q = P + .35 / scale * np.stack([noise(P, scale * 2.1, seed + 7) - .5, noise(P, scale * 2.1, seed + 8) - .5, noise(P, scale * 2.1, seed + 9) - .5], 1)
    a = np.abs(noise(q, scale, seed) - .5)
    b = np.abs(noise(q, scale * 2.3, seed + 3) - .5)
    fat = wide * (.35 + 1.1 * noise(P, scale * .7, seed + 5))
    return np.maximum(1 - step(fat * .4, fat, a), .75 * (1 - step(fat * .3, fat * .8, b)) * step(.42, .6, noise(P, scale * .9, seed + 4)))


def pores(scale, deep, seed):
    return lambda P: deep * (noise(P, scale, seed) + .5 * noise(P, scale * 2.1, seed + 1))


def paint(name, X, N, x):
    """What each piece is made of. A little of the shade in its hollows is painted in: the game only dims the sky with it."""
    c, *rest = made_of(name, X, N, x)
    return c * (.60 + .40 * step(.10, .85, x["open"]))[:, None], *rest


def made_of(name, X, N, x):
    hol = x["hollow"]
    pit, ridge = step(.12, 1.0, hol), step(.05, .9, -hol)
    big, mid, fine = cloud(X, 24, 1), cloud(X, 95, 2), noise(X, 900, 3)
    if name == "case":
        t, inside, inner, edge = x["relief"], x["inside"], x["inner"], x["edge"]
        fold = mix(rgb(240, 232, 225), rgb(221, 199, 194), step(.75, .22, t))
        fold = mix(fold, rgb(188, 134, 130), step(.30, .06, t) * .8)
        fold = mix(fold, rgb(120, 54, 57), step(.13, .015, t) * .95)
        fold = mix(fold, rgb(214, 172, 166), .5 * vein(X, 70, 11, .030) * step(.25, .5, t))
        clear = mix(rgb(196, 196, 196), rgb(214, 206, 198), big)
        clear = mix(clear, rgb(152, 74, 74), .85 * vein(X, 42, 21, .040) * step(.002, .010, edge))
        c = mix(clear, fold, step(.35, .75, inside))
        c = mix(c, rgb(150, 92, 90), .55 * np.exp(-((inside - .35) / .16) ** 2))
        c = mix(c, rgb(232, 220, 198), step(.0058, .0036, edge))
        under = mix(rgb(158, 136, 134), rgb(182, 162, 158), big)
        under = mix(under, rgb(128, 72, 74), .7 * vein(X, 36, 31, .06))
        c = mix(c, under, step(.4, .6, inner))
        rough = .30 + .10 * mid + .22 * step(.3, .05, t) * inside - .06 * (1 - inside)
        return c * (.95 + .10 * mid[:, None]), rough, np.full(len(X), .78), pores(1500, 2.0e-5, 4)
    if name == "shield":
        c = mix(rgb(222, 212, 188), IVORY, ridge)
        c = mix(c, rgb(206, 198, 186), .5 * big)
        c = mix(c, rgb(178, 118, 108), .5 * vein(X, 40, 5, .026))
        c = mix(c, rgb(138, 96, 82), pit * .85)
        c = mix(c, rgb(120, 78, 72), step(.0, -.6, N[:, 1]))
        return c * (.93 + .13 * mid[:, None]), .30 + .16 * mid + .2 * pit, np.full(len(X), .66), pores(1300, 3.0e-5, 6)
    if name == "head":
        eye = np.minimum(1, sum(step(1.02, .90, np.linalg.norm((X - [s * .0375, .004, .012]) / [.0232, .0252, .0272], axis=1)) for s in (1, -1)))
        c = mix(rgb(224, 210, 180), IVORY, ridge)
        c = mix(c, rgb(196, 170, 138), .55 * step(.45, .8, mid))
        blind = mix(rgb(240, 233, 222), rgb(206, 158, 150), .5 * vein(X, 75, 3, .05))
        c = mix(c, blind, eye)
        c = mix(c, rgb(120, 78, 62), pit * .92)
        c = mix(c, rgb(62, 32, 30), step(.55, .15, x["open"]) * step(.030, .046, X[:, 2]))
        tooth = step(-.034, -.040, X[:, 1]) * step(.050, .058, X[:, 2])
        c = mix(c, mix(rgb(226, 210, 170), rgb(150, 112, 76), step(-.040, -.050, X[:, 1])), tooth)
        return c * (.93 + .12 * mid[:, None]), mix(.42, .20, eye) + .12 * mid + .12 * pit, mix(.55, .85, eye), pores(1500, 3.4e-5, 8)
    if name == "jaw":
        c = mix(rgb(104, 58, 44), rgb(40, 20, 19), step(.0, .75, x["along"] + .25 * (mid - .5)))
        c = mix(c, rgb(150, 98, 72), .4 * ridge * step(.25, .6, mid))
        c = mix(c, rgb(38, 18, 18), .7 * pit)
        return c * (.88 + .24 * noise(X * [1, 1, .25], 700, 5)[:, None]), .24 + .16 * mid, np.full(len(X), .85), lambda P: 4e-5 * noise(P * [1, 1, .2], 900, 2)
    if name == "tail":
        c = mix(rgb(166, 144, 141), rgb(196, 176, 170), step(.2, 1.0, .5 * ridge + .5 * big))
        c = mix(c, rgb(202, 184, 170), .6 * x["belly"])
        c = mix(c, rgb(136, 104, 104), .5 * step(.5, .85, mid))
        c = mix(c, rgb(140, 78, 78), .45 * vein(X, 44, 9, .05))
        c = mix(c, rgb(96, 60, 60), step(.80, .97, x["ring"]) * .85)
        c = mix(c, rgb(88, 52, 52), pit * .7)
        c = mix(c, rgb(44, 20, 22), x["pit"])
        return c * (.93 + .13 * mid[:, None]), .30 + .2 * mid + .1 * pit, np.full(len(X), .74), pores(1000, 5.0e-5, 12)
    if name == "thorax":
        c = mix(rgb(118, 84, 82), rgb(170, 136, 130), step(.1, 1, ridge * .7 + .3 * mid))
        c = mix(c, rgb(66, 32, 34), pit * .9)
        c = mix(c, rgb(150, 62, 60), .4 * vein(X, 50, 2, .06))
        return c * (.9 + .2 * mid[:, None]), .20 + .2 * mid, np.full(len(X), .9), pores(900, 6.0e-5, 13)
    if name in ("thigh", "shin", "foot", "toe"):
        c = mix(BONE, rgb(234, 216, 188), ridge * .8)
        c = mix(c, rgb(168, 130, 98), .55 * step(.4, .75, cloud(X * [1, .3, 1], 120, 4)))
        c = mix(c, rgb(150, 86, 74), .75 * x["joint"])
        c = mix(c, rgb(138, 100, 76), pit * .7)
        rough = .40 + .15 * mid
        if name == "toe":
            c, rough = mix(c, mix(rgb(96, 56, 44), rgb(40, 22, 20), step(.055, .072, -X[:, 1])), x["claw"]), mix(rough, .24, x["claw"])
        return c * (.92 + .14 * mid[:, None]), rough, np.full(len(X), .6), lambda P: 5e-5 * noise(P * [1, .25, 1], 1100, 3)
    if name == "feeler":
        c = mix(rgb(190, 152, 120), rgb(98, 58, 46), step(-.01, -.06, X[:, 1]))
        return c * (.9 + .2 * mid[:, None]), .4 + 0 * mid, np.full(len(X), .6), None
    c = {"ribs": mix(rgb(120, 84, 64), rgb(78, 48, 40), step(0, .5, X[:, 0])), "bristles": np.broadcast_to(rgb(116, 84, 66), X.shape)}[name]
    return c, np.full(len(X), .38), np.full(len(X), .6), None


# ---- the clear wings -------------------------------------------------------------------------------------------
# One picture: above, the wing laid flat (u along it, v from its front edge back); below, the smear of its beat.
W0, W1, VSPAN = .050, -.200, .66                    # front and back of the picture (m), and how much of its height it takes


def wing_uv(s, z):
    return np.stack([.01 + .98 * np.asarray(s), .005 + (W0 - np.asarray(z)) / (W0 - W1) * VSPAN], -1)


def camber(s, z):
    """The wing is not flat: it is pleated between its veins, arched, and its tip hangs."""
    front, back = body.wing_edges(np.clip(s, 0, 1))
    t = np.clip((front - z) / np.maximum(front - back, 1e-4), 0, 1)
    return .010 * np.sin(np.pi * np.clip(s, 0, 1)) - .016 * s ** 3 + .0045 * np.sin(t * np.pi * 3) * step(0, .25, s) - .014 * t * t


def wing_picture(n=1024):
    h = int(n * VSPAN)
    s, z = np.meshgrid((np.arange(n) + .5) / n, W0 - (np.arange(h) + .5) / h * (W0 - W1))
    s = (s - .01) / .98
    p = np.stack([s.ravel() * body.SPAN, 0 * s.ravel(), z.ravel()], 1)
    f = lambda k, seed, o=4: cloud(p, k, seed, o).reshape(s.shape)
    front, back = body.wing_edges(np.clip(s, 0, 1))
    # torn: bites out of the back edge, deep where the noise is high, frayed at every scale
    along = np.clip(s, 0, 1)
    tear = .150 * np.clip(noise(np.stack([along.ravel() * 1, 0 * along.ravel(), 0 * along.ravel()], 1), 9.5, 13).reshape(s.shape) - .34, 0, 1) ** 1.2 * step(.10, .3, along)
    tear = tear + .045 * np.clip(f(38, 5) - .45, 0, 1) + .010 * (f(150, 6) - .3)
    d = z - (back + tear * 1.35)                                               # metres inside the back edge
    d = np.minimum(d, (front + .0015) - z)
    d = np.minimum(d, (1 - s) * body.SPAN)
    d = np.minimum(d, s * body.SPAN + .002)
    hole = np.zeros_like(s)
    for hs, hz, r in ((.47, -.108, .0075), (.70, -.070, .0070)):
        q = np.hypot((s - hs) * body.SPAN, (z - hz) * .7) - r * (.55 + 1.1 * f(120, 9))
        hole = np.maximum(hole, step(.0008, -.0008, q))
        d = np.minimum(d, np.maximum(q, 0) + .0006 * (q > 0))
    solid = step(-.0002, .0008, d) * (1 - hole)
    # its veins
    vm, vd = np.zeros_like(s), np.full(s.shape, 9.0)
    P2 = np.stack([s.ravel() * body.SPAN, z.ravel()], 1)
    for line, a, b in body.wing_veins():
        q = line * [body.SPAN, 1]
        q[1:-1] += .0016 * np.random.default_rng(len(q)).normal(0, 1, (len(q) - 2, 2)) * (len(q) < 21)
        best, r = np.full(len(P2), 9.0), np.zeros(len(P2))
        for k in range(len(q) - 1):
            e = q[k + 1] - q[k]
            t = np.clip(((P2 - q[k]) @ e) / (e @ e), 0, 1)
            m = np.linalg.norm(P2 - q[k] - t[:, None] * e, axis=1)
            near = m < best
            best[near], r[near] = m[near], (a + (b - a) * (k + t[near]) / (len(q) - 1)) * .62
        best, r = best.reshape(s.shape), r.reshape(s.shape)
        vm = np.maximum(vm, step(r * 1.15, r * .55, best))
        vd = np.minimum(vd, best - r)
    cap = vein(p, 46, 17, .040).reshape(s.shape) * step(.05, .2, s)              # the finest network
    film = mix(rgb(208, 200, 186).reshape(1, 3), rgb(176, 168, 164).reshape(1, 3), f(26, 1).ravel()).reshape(s.shape + (3,))
    sheen = .5 + .5 * np.sin(f(14, 2, 2) * 16 + s * 5)
    film = film + .055 * np.stack([sheen - .5, .3 - .3 * sheen, .7 - sheen], -1)
    dark = rgb(96, 62, 50)
    rim = step(.0040, .0008, d)
    smoke = step(.42, .8, f(11, 4)) * .16 + .10 * np.exp(-np.maximum(vd, 0) / .006)
    c = film
    alpha = .30 + smoke + .10 * f(60, 3) + .16 * step(.35, .02, s)
    for m, col, a in ((cap * .75, rgb(132, 96, 82), .55), (rim, rgb(112, 80, 64), .72), (vm, dark, .97)):
        c = c * (1 - m[..., None]) + col * m[..., None]
        alpha = alpha * (1 - m) + np.maximum(a, alpha) * m
    alpha = np.clip(alpha, 0, 1) * solid
    height = .0011 * np.exp(-np.maximum(vd, 0) / .0012) + .0010 * f(90, 8) + .0016 * np.sin(np.clip(vd, 0, .02) * 500)
    gx, gz = np.gradient(ndimage.gaussian_filter(height, 1.2), body.SPAN * .98 / n, axis=1), np.gradient(ndimage.gaussian_filter(height, 1.2), (W0 - W1) / h, axis=0)
    img, nrm = np.zeros((n, n, 4), "f4"), np.zeros((n, n, 3), "f4")
    nrm[..., 2] = 1
    img[:h, :, :3], img[:h, :, 3] = c, alpha
    nrm[:h] = unit(np.stack([-gx * .8, -gz * .8, np.ones_like(gx)], -1))
    # below: the beat seen as a smear, u over the stroke, v outwards from the hinge
    g = n - h - 12
    u, v = np.meshgrid((np.arange(n) + .5) / n, (np.arange(g) + .5) / g)
    q = np.stack([u.ravel() * .6, v.ravel() * .02, 0 * u.ravel()], 1)
    streak = cloud(q, 60, 6).reshape(u.shape) * .7 + .3 * cloud(q * [1, 9, 1], 60, 2).reshape(u.shape)
    ends = np.exp(-(u / .10) ** 2) + np.exp(-((1 - u) / .10) ** 2)
    a = (.10 + .16 * streak + .26 * ends * step(.25, .5, streak + .2)) * step(.0, .02, np.minimum(u, 1 - u)) * step(.05, .45, v) * step(1.0, .90, v + .05 * (streak - .5))
    img[h + 6:h + 6 + g, :, :3], img[h + 6:h + 6 + g, :, 3] = rgb(214, 205, 194), a
    img[h:h + 6, :, :3] = img[h - 1:h, :, :3]
    Image.fromarray((np.clip(img, 0, 1) * 255 + .5).astype("u1"), "RGBA").save(BUILD / "wing_albedo.png", optimize=True)
    Image.fromarray(((nrm * .5 + .5) * 255 + .5).astype("u1")).save(BUILD / "wing_normal.jpg", quality=92, subsampling=0)
    Image.fromarray(np.broadcast_to(np.array([255, 70, 215], "u1"), (8, 8, 3)).copy()).save(BUILD / "wing_orm.jpg", quality=95)
    return h + 6, g, n


def wing_sheet():
    """The clear part of the left wing, from its hinge: points, uv, s."""
    s, t = np.meshgrid(np.r_[0, .05, .12, .2, .3, .4, .5, .6, .7, .8, .88, .95, 1.0], np.linspace(0, 1, 8), indexing="ij")
    front, back = body.wing_edges(s)
    z = (front + .002) * (1 - t) + back * t
    P = np.stack([s * body.SPAN, camber(s, z), z], -1).reshape(-1, 3)
    n, m = s.shape
    k = np.arange(n * m).reshape(n, m)
    a, b, c, d = k[:-1, :-1].ravel(), k[1:, :-1].ravel(), k[1:, 1:].ravel(), k[:-1, 1:].ravel()
    return P, np.concatenate([np.stack([a, b, c], 1), np.stack([a, c, d], 1)]), wing_uv(s, z).reshape(-1, 2), s.ravel()


def fan(v0, g, n, lean):
    """The smear: a sector that the wing sweeps, standing across the body at its hinge."""
    a, r = np.meshgrid(np.linspace(-46, 74, 13), np.r_[.1, .4, .7, 1.0], indexing="ij")
    A = np.radians(a)
    R = r * body.SPAN * 1.0
    P = np.stack([R * np.cos(A), R * np.sin(A), -.050 * r + lean * r * np.sin(A * 1.5)], -1).reshape(-1, 3)
    k = np.arange(a.size).reshape(a.shape)
    p, q, s, t = k[:-1, :-1].ravel(), k[1:, :-1].ravel(), k[1:, 1:].ravel(), k[:-1, 1:].ravel()
    uv = np.stack([.01 + .98 * (a + 46) / 120, (v0 + 2 + r * (g - 4)) / n], -1).reshape(-1, 2)
    return P, np.concatenate([np.stack([p, q, s], 1), np.stack([p, s, t], 1)]), uv


# ---- all of it -------------------------------------------------------------------------------------------------

def chain(value, stops):
    """Weights over neighbouring joints of a chain: `value` runs through the stops (one per joint)."""
    x = np.clip(np.interp(value, stops, np.arange(len(stops))), 0, len(stops) - 1 - 1e-6)
    k = np.floor(x).astype(int)
    f = step(.12, .88, x - k)
    return k, f


def main():
    d = np.load(BUILD / "swarmer_pieces.npz")
    ctx = moderngl.create_standalone_context()
    names = list(FINE)
    low = {n: (d[f"{n}/p"].astype(float), d[f"{n}/i"].astype(int)) for n in names}
    # a rib and its wing bend alike
    q = low["ribs"][0]
    q[:, 1] += camber(q[:, 0] / body.SPAN, q[:, 2])
    with ThreadPoolExecutor(1) as pool:
        wing = pool.submit(wing_picture)
        sheet = bake.unwrap({n: (*low[n], FINE[n]) for n in names}, SIZE)
        mesh = {}
        for n in names:
            take, I, uv = sheet[n]
            P = low[n][0][take]
            N = smooth = bake.smooth_normals(P, I)
            mesh[n] = (P, smooth, bake.tangents(P, N, uv, I), uv, I)
        # how open every point lies, with the wing cases lifted
        first, parts = {}, []
        lift = rot([0, 1, 0], -26) @ rot([1, 0, 0], 52) @ rot([0, 0, 1], -14)
        dense = {n: (d[f"{n}/P"].astype(float), d[f"{n}/I"].astype(int)) if f"{n}/P" in d else low[n] for n in names}
        for piece, joint, R, s, at, m in body.places():
            if piece in ("ribs", "bristles"):
                continue
            P, I = dense[piece]
            P = P @ R.T + at
            turn = np.asarray(R)
            if piece == "case":
                piv = np.array(rig.J["case_l"][1])
                P, turn = (P - piv) @ lift.T + piv, lift
            if m:
                P, I = P * [-1, 1, 1], I[:, ::-1]
            parts.append((P, I))
            if not m and (piece not in first or joint.split("_")[1:2] == ["b"]):
                first[piece] = (P, turn)
        sets = {}
        for n in names:
            P, I = dense[n]
            N = normals(P, I)
            x = {k.split("/x/")[1]: d[k].astype("f4") for k in d.files if k.startswith(n + "/x/")}
            if n in first:
                Q, turn = first[n]
                M = unit(N @ np.linalg.inv(turn))
                x["open"] = bake.open_sky(ctx, parts, Q, M) ** .8
                x["hollow"] = d[f"{n}/hollow"]
            else:
                x["open"], x["hollow"] = np.ones(len(P), "f4"), np.zeros(len(P), "f4")
            sets[n] = {"low": mesh[n], "P": P, "N": N, "x": x}
        say("occlusion")
        bake.bake(ctx, sets, SIZE, paint, BUILD, "swarmer")
        v0, g, n = wing.result()
    # put together in rest pose, each piece on its joint
    out = {k: [] for k in ("P", "N", "T", "UV", "J", "W", "I")}
    clear = {k: [] for k in out}

    def put(to, P, N, T, UV, I, J, W, mirrored):
        P, N, T = P.copy(), unit(N), T.copy()
        if mirrored:
            P, N, T, I = P * [-1, 1, 1], N * [-1, 1, 1], T * [-1, 1, 1, -1], I[:, ::-1]
        for k, v in zip(("P", "N", "T", "UV", "J", "W"), (P + [0, rig.STAND, 0], N, T, UV, J, W)):
            to[k].append(v)
        to["I"].append(I + sum(len(p) for p in to["P"][:-1]))

    def one(joint, count):
        J, W = np.zeros((count, 4), int), np.zeros((count, 4))
        J[:, 0], W[:, 0] = rig.INDEX[joint], 1
        return J, W

    def many(names_, k, f):
        J, W = np.zeros((len(k), 4), int), np.zeros((len(k), 4))
        ids = np.array([rig.INDEX[q] for q in names_])
        J[:, 0], J[:, 1] = ids[k], ids[np.minimum(k + 1, len(ids) - 1)]
        W[:, 0], W[:, 1] = 1 - f, f
        return J, W
    tail = ["body", "tail_1", "tail_2", "tail_3", "tail_4"]
    for piece, joint, R, s, at, m in body.places():
        P, N, T, UV, I = mesh[piece]
        side = "r" if m else "l"
        if joint is None:
            J, W = many(tail, *chain(-P[:, 2], [.045, .095, .180, .270, .345]))
        elif joint.startswith("wing_"):
            J, W = many([f"wing{k}_{side}" for k in (1, 2, 3)], *chain(P[:, 0], [.06, .24, .42]))
        else:
            J, W = one(joint, len(P))
        T = np.concatenate([unit(T[:, :3] @ np.asarray(R).T), T[:, 3:]], 1)
        put(out, P @ np.asarray(R).T + at, N @ np.linalg.inv(R), T, UV, I, J, W, m)
    for m, side in ((False, "l"), (True, "r")):
        at = np.array(rig.J["wing1_l"][1])
        P, I, UV, s = wing_sheet()
        N = normals(P, I)
        if N[:, 1].mean() < 0:
            I, N = I[:, ::-1], -N
        J, W = many([f"wing{k}_{side}" for k in (1, 2, 3)], *chain(P[:, 0], [.06, .24, .42]))
        sheets = [(P, I, UV, N, J, W)]
        for lean in (.035, -.03):
            P, I, UV = fan(v0, g, n, lean)
            sheets.append((P, I, UV, normals(P, I), *one(f"blur_{side}", len(P))))
        for P, I, UV, N, J, W in sheets:
            for flip in (1, -1):                                              # the game does not draw backs
                T = bake.tangents(P, N * flip, UV, I[:, ::flip])
                put(clear, P + at, N * flip, T, UV, I[:, ::flip], J, W, m)
    keep = {f"body/{k}": np.concatenate(v) for k, v in out.items()} | {f"wing/{k}": np.concatenate(v) for k, v in clear.items()}
    np.savez(BUILD / "swarmer_mesh.npz", **keep)
    say("triangles", len(keep["body/I"]), "+", len(keep["wing/I"]), "points", len(keep["body/P"]))


if __name__ == "__main__":
    main()
