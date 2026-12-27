"""Shared by both creatures: one sheet for all pieces, and the sculpt's shape and colour carried over to it."""
from concurrent.futures import ThreadPoolExecutor

import moderngl
import numpy as np
import xatlas
from PIL import Image
from scipy import ndimage
from scipy.spatial import cKDTree

from sculpt import normals, say, unit


def open_sky(ctx, parts, X, N, rays=72, px=1400, lift=.004, low=-.75):
    """0..1 per point X: how much of what surrounds it is open past all the parts (P, I)."""
    pr = ctx.program(vertex_shader="#version 330\nin vec3 p;uniform mat4 m;void main(){gl_Position=m*vec4(p,1);}", fragment_shader="#version 330\nvoid main(){}")
    va = [ctx.vertex_array(pr, [(ctx.buffer(np.asarray(P, "f4").tobytes()), "3f", "p")], ctx.buffer(np.asarray(I, "u4").tobytes())) for P, I in parts]
    depth = ctx.depth_texture((px, px))
    fb = ctx.framebuffer(depth_attachment=depth)
    ctx.enable(moderngl.DEPTH_TEST)
    ctx.disable(moderngl.CULL_FACE)
    lo, hi = np.min([P.min(0) for P, _ in parts], 0), np.max([P.max(0) for P, _ in parts], 0)
    c, R = (lo + hi) / 2, np.linalg.norm(hi - lo) / 2 * 1.02
    k = np.arange(rays) + .5
    y, a = 1 - 2 * k / rays, k * np.pi * (1 + 5 ** .5)
    r = np.sqrt(1 - y * y)
    seen, most = np.zeros(len(X), "f4"), np.zeros(len(X), "f4")
    Q = X + N * lift
    for d in np.stack([r * np.cos(a), y, r * np.sin(a)], 1):
        if d[1] < low:
            continue
        s = unit(np.cross([0, 1, 0] if abs(d[1]) < .9 else [1, 0, 0], d))
        M = np.eye(4)
        M[:3, :3] = np.stack([s, np.cross(d, s), -d]) / R
        M[:3, 3] = -M[:3, :3] @ c
        fb.use()
        fb.clear(depth=1.0)
        pr["m"].write(M.T.astype("f4").tobytes())
        for v in va:
            v.render()
        z = np.frombuffer(depth.read(), "f4").reshape(px, px)
        q = Q @ M[:3, :3].T + M[:3, 3]
        i = np.clip(((q[:, :2] * .5 + .5) * px).astype(int), 0, px - 1)
        w = np.maximum(N @ d, 0).astype("f4")
        seen += w * (q[:, 2] * .5 + .5 <= z[i[:, 1], i[:, 0]] + 1.0e-3)
        most += w
    ctx.disable(moderngl.DEPTH_TEST)
    for v in va:
        v.release()
    return seen / np.maximum(most, 1e-6)


def unwrap(pieces, size, pad=6):
    """pieces: name -> (P, I, weight). weight: how much finer than the rest it is painted. Returns name -> (take, I, UV)."""
    at = xatlas.Atlas()
    for P, I, w in pieces.values():
        at.add_mesh((P * w).astype("f4"), np.asarray(I, "u4"), normals(P, I).astype("f4"))
    c = xatlas.ChartOptions()
    c.max_cost = 3.2
    c.normal_deviation_weight = 1.6
    p = xatlas.PackOptions()
    p.resolution, p.padding, p.bilinear, p.rotate_charts = size, pad, True, True
    p.bruteForce = False
    p.create_image = False
    at.generate(c, p)
    if at.atlas_count > 1:                                                   # it did not all fit: let it pick the density
        raise SystemExit("more than one sheet")
    say(f"sheet {at.width}x{at.height}, {at.chart_count} islands, {at.utilization * 100:.0f}% used")
    out = {}
    top = max(at.width, at.height)
    for k, name in enumerate(pieces):
        take, I, uv = at[k]
        out[name] = (take.astype(int), I.astype(int), np.asarray(uv, float) * [at.width / top, at.height / top] if uv.max() <= 1.001 else uv / top)
    return out


def tangents(P, N, UV, I):
    a, b, c = P[I[:, 0]], P[I[:, 1]], P[I[:, 2]]
    u, v, w = UV[I[:, 0]], UV[I[:, 1]], UV[I[:, 2]]
    d = (v[:, 0] - u[:, 0]) * (w[:, 1] - u[:, 1]) - (w[:, 0] - u[:, 0]) * (v[:, 1] - u[:, 1])
    s = np.sign(d) * 1.0
    t = ((b - a) * (w[:, 1] - u[:, 1])[:, None] - (c - a) * (v[:, 1] - u[:, 1])[:, None]) * s[:, None]
    q = ((c - a) * (v[:, 0] - u[:, 0])[:, None] - (b - a) * (w[:, 0] - u[:, 0])[:, None]) * s[:, None]
    T, B = np.zeros_like(P), np.zeros_like(P)
    for k in range(3):
        for j in range(3):
            T[:, j] += np.bincount(I[:, k], t[:, j], len(P))
            B[:, j] += np.bincount(I[:, k], q[:, j], len(P))
    T = unit(T - N * (N * T).sum(1, keepdims=True))
    bad = np.linalg.norm(T, axis=1) < .5
    T[bad] = unit(np.cross(N[bad], [.31, .91, .27]))
    return np.concatenate([T, np.where((np.cross(N, T) * B).sum(1) < 0, -1.0, 1.0)[:, None]], 1)


def smooth_normals(P, I):
    """Normals that do not break where the sheet is cut: points in the same place share theirs."""
    q, w = np.unique(np.round(P, 6), axis=0, return_inverse=True)
    return normals(q, w.reshape(-1)[I])[w.reshape(-1)]


def texels(ctx, P, N, T, UV, I, size):
    """What lies under every texel: place, normal, tangent (with its sign) and whether it is covered."""
    pr = ctx.program(vertex_shader="""#version 330
in vec3 p; in vec3 n; in vec4 t; in vec2 uv; out vec3 P, N; out vec4 T; void main(){ P=p; N=n; T=t; gl_Position=vec4(uv*2-1,0,1); }""",
                     fragment_shader="#version 330\nin vec3 P,N; in vec4 T; layout(location=0) out vec4 a; layout(location=1) out vec4 b; layout(location=2) out vec4 c; void main(){ a=vec4(P,1); b=vec4(N,0); c=T; }")
    tex = [ctx.texture((size, size), 4, dtype="f4") for _ in range(3)]
    fb = ctx.framebuffer(tex)
    fb.use()
    fb.clear()
    ctx.disable(moderngl.DEPTH_TEST | moderngl.CULL_FACE | moderngl.BLEND)
    vb = ctx.buffer(np.concatenate([P, N, T, UV], 1).astype("f4").tobytes())
    va = ctx.vertex_array(pr, [(vb, "3f 3f 4f 2f", "p", "n", "t", "uv")], ctx.buffer(I.astype("i4").tobytes()))
    ctx.wireframe = True                                                     # the rims of the islands too
    va.render()
    ctx.wireframe = False
    va.render()
    out = [np.frombuffer(t.read(), "f4").reshape(size, size, 4) for t in tex]
    ctx.finish()
    for t in tex:
        t.release()
    return out[0][..., 3] > .5, out[0][..., :3], out[1][..., :3], out[2]


def grown(P, N, turn=.012):
    return cKDTree(np.concatenate([P, N * turn], 1), balanced_tree=False, compact_nodes=False)


def nearest(P, N, X, Y, turn=.012, k=4, tree=None):
    """Where on the sculpt (P, N) the points X looking along Y lie: indices and weights. The normal counts too, so the
    two faces of a thin shell do not mix."""
    tree = tree or grown(P, N, turn)
    d, i = tree.query(np.concatenate([X, Y * turn], 1), k=k, workers=8)
    w = 1 / np.maximum(d, 1e-6) ** 2
    return i, (w / w.sum(1, keepdims=True))


def spread(img, mask, far=24):
    """Paints outwards over the empty part of the sheet, so mipmaps do not pull the void in."""
    _, (a, b) = ndimage.distance_transform_edt(~mask, return_indices=True)
    return img[a, b]


SLICE = 400_000


def painted(name, s, tree, X, Y, T, paint, bump):
    """Colour, normal and surface of some of the texels."""
    T[:, :3] = unit(T[:, :3] - Y * (Y * T[:, :3]).sum(1, keepdims=True))
    B = np.cross(Y, T[:, :3]) * np.sign(T[:, 3:])
    i, w = nearest(s["P"], s["N"], X, Y, tree=tree)
    at = (s["P"][i] * w[..., None]).sum(1)
    n = unit((s["N"][i] * w[..., None]).sum(1))
    x = {k: (v[i] * w).sum(1) for k, v in s["x"].items()}
    x["N"] = n
    c, rough, shine, h = paint(name, at, n, x)
    e = 2.5e-4 * s.get("fine", 1.0)
    t = unit(np.cross(n, np.where(np.abs(n[:, 1:2]) < .9, [[0, 1.0, 0]], [[1.0, 0, 0]])))
    b = np.cross(n, t)
    if h is not None:                                                        # fine relief that the sculpt is too coarse for
        h0 = h(at)
        n = unit(n - bump * (t * ((h(at + t * e) - h0) / e)[:, None] + b * ((h(at + b * e) - h0) / e)[:, None]))
    q = np.stack([(n * T[:, :3]).sum(1), (n * B).sum(1), (n * Y).sum(1)], 1)
    q[:, 2] = np.maximum(q[:, 2], .15)
    return c.astype("f4"), unit(q).astype("f4"), np.stack([x["open"], rough, shine], 1).astype("f4")


def bake(ctx, sets, size, paint, out, prefix, bump=1.0):
    """sets: name -> dict(low=(P, N, T, UV, I), P, I, N, x={values per point}). paint(name, X, N, x) -> (colour 0..1 sRGB, rough, shine, height m).
    x['open'] must be among the values. Writes <prefix>_{albedo,normal,orm}.jpg."""
    alb, nrm, orm = np.zeros((size, size, 3), "f4"), np.zeros((size, size, 3), "f4"), np.zeros((size, size, 3), "f4")
    nrm[..., 2] = 1
    orm[...] = [1, .6, .5]
    alb[...] = .5
    done = np.zeros((size, size), bool)
    for name, s in sets.items():
        mask, X, Y, T = texels(ctx, *s["low"], size)
        mask &= ~done
        X, Y, T = X[mask], Y[mask], T[mask]
        tree = grown(s["P"], s["N"])
        parts = np.array_split(np.arange(len(X)), len(X) // SLICE + 1)       # a whole sheet at once takes many GB
        got = [painted(name, s, tree, X[p].astype(float), unit(Y[p]), T[p].astype(float), paint, bump) for p in parts if len(p)]
        if got:
            alb[mask], nrm[mask], orm[mask] = (np.concatenate(g) for g in zip(*got))
        del X, Y, T, tree, got
        done |= mask
        say(f"  {name}: {mask.sum() / 1000:.0f}k texels")
    pics = []
    for what, img in (("albedo", alb), ("normal", nrm * .5 + .5), ("orm", orm)):
        p = out / f"{prefix}_{what}.jpg"
        Image.fromarray((np.clip(spread(img, done), 0, 1) * 255 + .5).astype("u1")).save(p, quality=93 if what != "orm" else 90, subsampling=0)
        pics.append(p)
    return pics
