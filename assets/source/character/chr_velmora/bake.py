"""Step 2: unwraps her and paints her from the full sculpt -> build/velmora/mesh.npz and four sheets of texture
(<sheet>_albedo/normal/orm.jpg, eyes_emissive.jpg).

Every texel asks the sculpt, on the graphics card, what the surface under it looks like (paint.glsl): its true normal,
colour, how shut in it is. The game's plain material reads metallic as "how much it shines", so that is where wet goes.
  python bake.py [share of the full texture size]
"""
import hashlib
import sys
import time
from concurrent.futures import ProcessPoolExecutor

import moderngl
import numpy as np
from PIL import Image
from scipy import ndimage

import gpu
from build_body import MAKE, SHEETS
from gpu import OUT
from shape import unit

SHARE = float(sys.argv[1]) if len(sys.argv) > 1 else 1.0
SIZE = {"shell": 4096, "flesh": 4096, "hive": 2048, "eyes": 1024}
ROOM = {"crest": 1.25, "mandible": 1.5, "skull": 1.7, "jaw": 1.9, "chest": 1.15, "arm": 1.05, "leg": .92, "collar": .85, "torso": 1.0, "string": 1.5, "gore": .55, "lid": .8, "lid_low": .8}
# how far the thin mesh may lie from the sculpt; the width over which a normal is measured
REACH = {"hive": (.12, .010), "crest": (.045, .003), "skull": (.030, .0025), "jaw": (.022, .002), "mandible": (.025, .0025), "string": (.010, .003), "eyeball": (.05, .006), "slit": (.05, .006), "lid": (.05, .006),
         "lid_low": (.05, .006), "gore": (.05, .006)}
T0 = time.time()


def say(*a):
    print(f"{time.time() - T0:5.1f}s", *a, flush=True)


def unwrap(sets, size):
    """[(P, I, room)] of one sheet -> UV per corner of each."""
    key = OUT / "parts" / ("uv_" + hashlib.sha1(b"".join(np.ascontiguousarray(a).tobytes() for p, i, r in sets for a in (p.astype("f4"), i, r)) + str(size).encode()).hexdigest()[:12] + ".npz")
    if key.exists():
        q = np.load(key)
        return [q[f"a{k}"] for k in range(len(sets))], float(q["use"])
    import xatlas
    atlas, back = xatlas.Atlas(), []
    for k, (P, I, room) in enumerate(sets):
        for r in np.unique(room):
            t = np.flatnonzero(room == r)
            u, inv = np.unique(I[t], return_inverse=True)
            atlas.add_mesh((P[u] * r).astype("f4"), inv.reshape(-1, 3).astype("u4"))
            back.append((k, t))
    co, po = xatlas.ChartOptions(), xatlas.PackOptions()
    co.max_cost, co.normal_deviation_weight, co.max_iterations = 6.0, 1.2, 1
    po.resolution, po.padding, po.bilinear, po.create_image = size, max(3, size // 700), True, False
    atlas.generate(co, po)
    big = max(atlas.width, atlas.height)
    out = [np.zeros((len(I), 3, 2)) for _, I, _ in sets]
    for n, (k, t) in enumerate(back):
        _, F, uv = atlas[n]
        out[k][t] = (uv * [atlas.width, atlas.height] / big)[F]
    use = float(atlas.utilization)
    np.savez(key, use=use, **{f"a{k}": a for k, a in enumerate(out)})
    return out, use


def open_sky(P, N, I, rays=90, px=2048):
    """0..1 per point: how much of the room it sees past the rest of her. The wall behind her takes nothing away."""
    ctx = gpu.context()
    pr = ctx.program(vertex_shader="#version 330\nin vec3 p;uniform mat4 m;void main(){gl_Position=m*vec4(p,1);}", fragment_shader="#version 330\nvoid main(){}")
    va = ctx.vertex_array(pr, [(ctx.buffer(P.astype("f4").tobytes()), "3f", "p")], ctx.buffer(I.astype("u4").tobytes()))
    depth = ctx.depth_texture((px, px))
    fb = ctx.framebuffer(depth_attachment=depth)
    ctx.enable(moderngl.DEPTH_TEST)
    c, R = (P.min(0) + P.max(0)) / 2, np.linalg.norm(np.ptp(P, 0)) / 2 * 1.02
    k = np.arange(rays) + .5
    y, a = 1 - 2 * k / rays, k * np.pi * (1 + 5 ** .5)
    r = np.sqrt(1 - y * y)
    seen, most = np.zeros(len(P)), np.zeros(len(P))
    X = P + N * .07
    for d in np.stack([r * np.cos(a), y, r * np.sin(a)], 1):
        if d[1] < -.55 or d[2] < -.35:
            continue
        s = unit(np.cross([0, 1, 0] if abs(d[1]) < .9 else [1, 0, 0], d))
        M = np.eye(4)
        M[:3, :3] = np.stack([s, np.cross(d, s), -d]) / R
        M[:3, 3] = -M[:3, :3] @ c
        fb.use()
        fb.clear(depth=1.0)
        pr["m"].write(M.T.astype("f4").tobytes())
        va.render()
        z = np.frombuffer(depth.read(), "f4").reshape(px, px)
        q = X @ M[:3, :3].T + M[:3, 3]
        i = np.clip(((q[:, :2] * .5 + .5) * px).astype(int), 0, px - 1)
        w = np.maximum(N @ d, 0) * (1.0 if d[1] > -.1 else .5) + 1e-4
        seen += w * (q[:, 2] * .5 + .5 <= z[i[:, 1], i[:, 0]] + 1.2e-3)
        most += w
    ctx.disable(moderngl.DEPTH_TEST)
    return seen / most


def tangents(X, N, U, F):
    d1, d2 = X[F[:, 1]] - X[F[:, 0]], X[F[:, 2]] - X[F[:, 0]]
    q1, q2 = U[F[:, 1]] - U[F[:, 0]], U[F[:, 2]] - U[F[:, 0]]
    det = q1[:, 0] * q2[:, 1] - q1[:, 1] * q2[:, 0]
    sg = np.sign(det) + (det == 0)
    tu, tv = (d1 * q2[:, 1:] - d2 * q1[:, 1:]) * sg[:, None], (d2 * q1[:, :1] - d1 * q2[:, :1]) * sg[:, None]
    T, B = np.zeros_like(X), np.zeros_like(X)
    for k in range(3):
        for a in range(3):
            T[:, a] += np.bincount(F[:, k], tu[:, a], len(X))
            B[:, a] += np.bincount(F[:, k], tv[:, a], len(X))
    T -= N * (T * N).sum(1, keepdims=True)
    bad = np.linalg.norm(T, axis=1) < 1e-13
    T[bad] = np.cross(N[bad], np.where(np.abs(N[bad][:, 1:2]) < .9, [0.0, 1, 0], [1.0, 0, 0]))
    T = unit(T)
    return T, np.where((np.cross(N, T) * B).sum(1) < 0, -1.0, 1.0)


def texels(size, tri):
    """Position, open sky, normal, tangent and side of every texel, each corner given as 12 numbers."""
    ctx = gpu.context()
    pr = ctx.program(vertex_shader="#version 330\nin vec2 u;in vec4 a;in vec3 b;in vec4 c;out vec4 A;out vec3 B;out vec4 C;void main(){A=a;B=b;C=c;gl_Position=vec4(u*2-1,0,1);}",
                     fragment_shader="#version 330\nin vec4 A;in vec3 B;in vec4 C;layout(location=0) out vec4 a;layout(location=1) out vec4 b;layout(location=2) out vec4 c;void main(){a=A;b=vec4(B,1);c=C;}")
    vao = ctx.vertex_array(pr, [(ctx.buffer(tri.astype("f4").tobytes()), "2f 4f 3f 4f", "u", "a", "b", "c")])
    tex = [ctx.texture((size, size), 4, dtype="f4") for _ in range(3)]
    fb = ctx.framebuffer(tex)
    fb.use()
    fb.clear()
    vao.render()
    G = [np.frombuffer(t.read(), "f4").reshape(size, size, 4) for t in tex]
    m = np.flatnonzero(G[1][..., 3].ravel() > .5)
    out = m, *(g.reshape(-1, 4)[m] for g in G)
    fb.release()
    for t in tex:
        t.release()
    return out


def main():
    b = np.load(OUT / "body.npz")
    parts = list(MAKE)
    P, I, N = ({k: b[f"{k}_{q}"] for k in parts} for q in "PIN")
    # ---- all of her as she stands
    where, X, Nn, F, at = [], [], [], [], 0
    for k in parts:
        for c in range(len(b[f"{k}_R"])):
            R, t = b[f"{k}_R"][c], b[f"{k}_t"][c]
            X.append(P[k] @ R.T + t)
            Nn.append(unit(N[k] @ np.linalg.inv(R)))
            if k != "gore":
                F.append((I[k] if np.linalg.det(R) > 0 else I[k][:, ::-1]) + at)
            where.append((k, c, at))
            at += len(P[k])
    sky = open_sky(np.concatenate(X), np.concatenate(Nn), np.concatenate(F))
    skies = {k: np.array([sky[a:a + len(P[k])] for q, c, a in where if q == k]) for k in parts}
    skies["gore"][:] = 1
    for k in ("eyeball", "slit"):
        skies[k][:] = np.maximum(skies[k], .7)
    best = {k: v.max(0) for k, v in skies.items()}
    say("sky")
    sets = {}
    for sh in SHEETS:
        for k in (k for k in parts if MAKE[k][2] == sh):
            room = np.full(len(I[k]), ROOM.get(k, 1.0))
            if sh in ("shell", "flesh"):                                                      # what nobody sees gets little room
                f = best[k][I[k]].mean(1)
                n = np.zeros(len(P[k]))
                cnt = np.bincount(I[k].ravel(), minlength=len(P[k]))
                for _ in range(12):
                    n = np.bincount(I[k].ravel(), np.repeat(f, 3), len(P[k])) / np.maximum(cnt, 1)
                    f = n[I[k]].mean(1)
                room[f < .05] *= .35
            sets.setdefault(sh, []).append((k, (P[k], I[k], room)))
    with ProcessPoolExecutor(4) as pool:
        res = dict(zip(SHEETS, pool.map(unwrap, [[s for _, s in sets[sh]] for sh in SHEETS], [int(SIZE[sh] * SHARE) for sh in SHEETS])))
    say("unwrapped", {k: round(v[1], 3) for k, v in res.items()})

    out = {q: [] for q in ("P", "N", "T", "UV", "C", "J", "W", "I", "sheet", "part")}
    at = 0
    for s, sh in enumerate(SHEETS):
        size = int(SIZE[sh] * SHARE)
        tri, who = [], []
        for (k, _), uv in zip(sets[sh], res[sh][0]):
            key = np.concatenate([I[k].reshape(-1, 1), np.round(uv.reshape(-1, 2) * 65535)], 1).astype(np.int64)
            _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
            V, G, U = I[k].ravel()[first], inv.reshape(-1, 3), uv.reshape(-1, 2)[first]
            T, hand = tangents(P[k][V], N[k][V], U, G)
            g = G.ravel()
            tri.append(np.concatenate([U[g], P[k][V][g], best[k][V][g, None], N[k][V][g], T[g], hand[g, None]], 1))
            who.append(k)
            for c in range(len(b[f"{k}_R"])):
                R, t = b[f"{k}_R"][c], b[f"{k}_t"][c]
                flip = np.linalg.det(R) < 0
                shade = (.35 + .65 * skies[k][c][V]) / (.35 + .65 * best[k][V])
                for q, v in (("P", P[k][V] @ R.T + t), ("N", unit(N[k][V] @ np.linalg.inv(R))), ("T", np.c_[unit(T @ R.T), hand * (-1 if flip else 1)]), ("UV", U),
                             ("C", np.c_[shade, shade, shade, np.ones(len(V))]), ("J", b[f"{k}_J"][c][V]), ("W", b[f"{k}_W"][c][V]), ("I", (G[:, ::-1] if flip else G) + at),
                             ("sheet", np.full(len(G), s)), ("part", np.full(len(G), parts.index(k)))):
                    out[q].append(v)
                at += len(V)
        # ---- the paint
        images = {q: np.zeros((size * size, 3), "u1") for q in ("albedo", "normal", "orm", "emissive")}
        mask = np.zeros(size * size, bool)
        for k, t in zip(who, tri):
            m, A, B, C = texels(size, t)
            n = unit(B[:, :3]).astype("f4")
            tg = unit(C[:, :3] - n * (n * C[:, :3]).sum(1, keepdims=True)).astype("f4")
            bt = np.cross(n, tg) * np.sign(C[:, 3:])
            reach, eps = REACH.get(k, (.05, .0035))
            q = gpu.paint(k, A[:, :3], n, np.clip(A[:, 3], 0, 1), eps / SHARE ** .5, reach)
            v = q[:, 4:7]
            tn = np.stack([(v * tg).sum(1), (v * bt).sum(1), np.maximum((v * n).sum(1), .12)], 1)
            byte = lambda a: (np.clip(a, 0, 1) * 255 + .5).astype("u1")  # noqa: E731
            images["albedo"][m] = byte(q[:, 8:11])
            images["normal"][m] = byte(unit(tn) * .5 + .5)
            images["orm"][m] = byte(q[:, 12:15])
            images["emissive"][m] = byte(q[:, 3:4] * np.array([1.0, .94, .62]))
            mask[m] = True
            if sh in ("shell", "flesh"):
                big = np.median(np.linalg.norm(np.diff(A[:, :3], axis=0), axis=1))
                say(k, "mm per texel", round(float(big) * 1000, 1), "far from the sculpt", round(float((np.linalg.norm(q[:, :3] - A[:, :3], axis=1) > reach * .95).mean()), 4))
        near = ndimage.distance_transform_edt(~mask.reshape(size, size), return_distances=False, return_indices=True)
        near = near[0].astype(np.int64) * size + near[1]
        for q, a in images.items():
            if q == "emissive" and sh != "eyes":
                continue
            im = Image.fromarray(a[near])
            if q == "orm" and sh != "eyes":
                im = im.resize((size // 2, size // 2), Image.BOX)
            im.save(OUT / f"{sh}_{q}.jpg", quality=91, subsampling=0)
        say(sh, "saved")
    q = {k: np.concatenate(v) for k, v in out.items()}
    np.savez(OUT / "mesh.npz", **q)
    say("vertices", len(q["P"]), "triangles", len(q["I"]))


if __name__ == "__main__":
    main()
