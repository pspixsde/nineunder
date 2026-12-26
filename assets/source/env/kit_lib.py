"""Modelling tools for the Arena I kit: worn stone, boards, iron, masonry panels, GLB output.

Everything is modelled in game space: metres, +Y up, a wall's visible face toward +Z, triangles
counter-clockwise from outside. Texture coordinates are metres / tile size, so every surface keeps
the same texel density; the game assigns the shared materials by name (game/src/env_art.cpp).
"""
import json
import math
import struct
from pathlib import Path

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

ROOT = Path(__file__).resolve().parents[3]
OUT = ROOT / 'assets' / 'models' / 'env'
CACHE = ROOT / 'build' / 'env'
# Tile sizes in metres; must match kEnvTiles in game/src/env_art.cpp.
TILE = dict(limestone=2.0, rubble=3.77, mud=3.0, slate=2.0, rock=4.0, wood=1.0, iron=1.0, plaster=2.0, bone=2.0, glow=1.0, clay=1.0)


# ---- Noise ------------------------------------------------------------------------------------------

def hash3(i, seed):
    n = (i[:, 0] * 374761393 + i[:, 1] * 668265263 + i[:, 2] * 2147483647 + seed * 1274126177) & 0xffffffff
    n = ((n ^ (n >> 13)) * 1274126177) & 0xffffffff
    return ((n ^ (n >> 16)) & 0xffff) / 65535.0


def vnoise(p, seed=0):
    c = np.floor(p).astype(np.int64)
    f = p - c
    f = f * f * (3 - 2 * f)
    out = 0
    for k in range(8):
        o = np.array([k & 1, k >> 1 & 1, k >> 2])
        w = np.prod(np.where(o, f, 1 - f), 1)
        out = out + w * hash3(c + o, seed)
    return out


def fbm(p, freq, seed=0, octaves=3):
    s = a = 0
    for o in range(octaves):
        s = s + vnoise(p * freq * 2.03 ** o + 7.3 * o, seed + o) * .5 ** o
        a += .5 ** o
    return s / a


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


# ---- Meshes as (vertices, triangles) ------------------------------------------------------------------

def from_bm(bm):
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.verts.index_update()
    v = np.array([x.co[:] for x in bm.verts])
    f = np.array([[x.index for x in t.verts] for t in bm.faces])
    bm.free()
    return v, f


def euler(rot):
    return np.array(Matrix.Rotation(rot[2], 3, 'Z') @ Matrix.Rotation(rot[1], 3, 'Y') @ Matrix.Rotation(rot[0], 3, 'X'))


def move(m, loc=(0, 0, 0), rot=(0, 0, 0)):
    """Rotate (euler XYZ, radians) then translate."""
    v, f = m
    return v @ euler(rot).T + np.array(loc), f


def join(*ms):
    vs, fs, n = [], [], 0
    for v, f in ms:
        vs.append(v)
        fs.append(f + n)
        n += len(v)
    return np.concatenate(vs), np.concatenate(fs)


def box(sx, sy, sz, bevel=0.0, seg=1):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1)
    bmesh.ops.scale(bm, vec=(sx, sy, sz), verts=bm.verts)
    if bevel:
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=bevel, segments=seg, affect='EDGES', profile=.6)
    return from_bm(bm)


def lathe(profile, sides=48, radius=None):
    """Revolve [(r, y), ...] (bottom to top) about Y. `radius(angle, r, y)` may shape each ring."""
    a = np.arange(sides) / sides * 2 * math.pi
    rows = []
    for r, y in profile:
        rr = radius(a, r, y) if radius else np.full(sides, r)
        rows.append(np.stack((np.cos(a) * rr, np.full(sides, y), np.sin(a) * rr), 1))
    v = np.concatenate(rows + [np.array([[0, profile[0][1], 0], [0, profile[-1][1], 0]])])
    n, k = len(profile), np.arange(sides)
    k2 = (k + 1) % sides
    f = []
    for i in range(n - 1):
        b, t = i * sides, (i + 1) * sides
        f += [np.stack((b + k, t + k, t + k2), 1), np.stack((b + k, t + k2, b + k2), 1)]
    lo, hi = n * sides, n * sides + 1
    f += [np.stack((np.full(sides, lo), k, k2), 1), np.stack((np.full(sides, hi), (n - 1) * sides + k2, (n - 1) * sides + k), 1)]
    return v, np.concatenate(f)


def rod(a, b, r, sides=7, r2=None):
    """A bar from a to b."""
    a, b = Vector(a), Vector(b)
    d = b - a
    v, f = lathe([(r, 0), (r if r2 is None else r2, d.length)], sides)
    q = np.array(Vector((0, 1, 0)).rotation_difference(d.normalized()).to_matrix())
    return v @ q.T + np.array(a), f


def tube(points, radii, sides=8):
    """A bent bar through `points`."""
    p = np.array(points, float)
    d = np.gradient(p, axis=0)
    d /= np.maximum(np.linalg.norm(d, axis=1), 1e-9)[:, None]
    up = np.array([0, 0, 1.0]) if abs(d[0][2]) < .9 else np.array([1.0, 0, 0])
    a = np.arange(sides) / sides * 2 * math.pi
    rings = []
    for q, t, r in zip(p, d, np.broadcast_to(radii, len(p))):
        s = np.cross(up if abs(up @ t) < .97 else up[[1, 2, 0]], t)
        s /= np.linalg.norm(s)
        w = np.cross(t, s)
        rings.append(q + r * (np.cos(a)[:, None] * s + np.sin(a)[:, None] * w))
    v = np.concatenate(rings + [p[:1], p[-1:]])
    n, k = len(p), np.arange(sides)
    k2 = (k + 1) % sides
    f = []
    for i in range(n - 1):
        b, t = i * sides, (i + 1) * sides
        f += [np.stack((b + k, t + k2, t + k), 1), np.stack((b + k, b + k2, t + k2), 1)]
    f += [np.stack((np.full(sides, n * sides), k2, k), 1),
          np.stack((np.full(sides, n * sides + 1), (n - 1) * sides + k, (n - 1) * sides + k2), 1)]
    return v, np.concatenate(f)


def ball(r, subdiv=3, scale=(1, 1, 1)):
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=subdiv, radius=r)
    v, f = from_bm(bm)
    return v * np.array(scale), f


def _object(m):
    me = bpy.data.meshes.new('m')
    me.from_pydata(m[0].tolist(), [], m[1].tolist())
    ob = bpy.data.objects.new('o', me)
    bpy.context.collection.objects.link(ob)
    return ob


def _evaluated(ob):
    me = bpy.data.meshes.new_from_object(ob.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    me.calc_loop_triangles()
    v = np.empty(len(me.vertices) * 3)
    me.vertices.foreach_get('co', v)
    f = np.empty(len(me.loop_triangles) * 3, int)
    me.loop_triangles.foreach_get('vertices', f)
    bpy.data.objects.remove(ob)
    return v.reshape(-1, 3), f.reshape(-1, 3)


def remesh(m, voxel):
    ob = _object(m)
    mod = ob.modifiers.new('r', 'REMESH')
    mod.mode, mod.voxel_size, mod.adaptivity = 'VOXEL', voxel, 0
    return _evaluated(ob)


def cut(m, *tools, crossing=False):
    """Subtract closed meshes. `crossing`: a tool may run through itself (slower)."""
    ob = _object(m)
    others = []
    for t in tools:
        o = _object(t)
        others.append(o)
        mod = ob.modifiers.new('b', 'BOOLEAN')
        mod.operation, mod.object, mod.solver, mod.use_self = 'DIFFERENCE', o, 'EXACT', crossing
    out = _evaluated(ob)
    for o in others:
        bpy.data.objects.remove(o)
    return out


def largest(m):
    """Drops loose crumbs: only the biggest connected part stays."""
    v, f = m
    label = np.arange(len(v))
    while True:
        low = label[f].min(1)
        new = label.copy()
        for k in range(3):
            np.minimum.at(new, f[:, k], low)
        new = new[new]
        if (new == label).all():
            break
        label = new
    keep = np.bincount(label).argmax()
    return _compact(v, f[label[f[:, 0]] == keep])


def resting(m):
    """The ways `m` can lie on level ground without rolling: rotations, the steadiest first."""
    v = m[0]
    bm = bmesh.new()
    for q in v[:: max(1, len(v) // 1500)]:
        bm.verts.new(q)
    bmesh.ops.convex_hull(bm, input=bm.verts)
    bmesh.ops.dissolve_limit(bm, angle_limit=math.radians(7), verts=bm.verts, edges=bm.edges)
    middle = v.mean(0)
    found = []
    for face in bm.faces:
        n = np.array(face.normal)
        loop = np.array([x.co[:] for x in face.verts])
        foot = middle + n * ((loop.mean(0) - middle) @ n)      # straight under its middle when this face is down
        inside = min(np.cross(b - a, foot - a) @ n / max(np.linalg.norm(b - a), 1e-9) for a, b in zip(loop, np.roll(loop, -1, 0)))
        if inside > 0:
            turn = np.array(Vector(n).rotation_difference(Vector((0, -1, 0))).to_matrix())
            found.append((-inside / (.1 + (foot - middle) @ n), len(found), turn))
    bm.free()
    return [turn for *_, turn in sorted(found, key=lambda t: t[:2])]


def decimate(m, tris):
    if len(m[1]) <= tris:
        return m
    ob = _object(m)
    mod = ob.modifiers.new('d', 'DECIMATE')
    mod.ratio = tris / len(m[1])
    return _evaluated(ob)


def normals(m):
    v, f = m
    n = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]])
    out = np.zeros_like(v)
    for k in range(3):
        for c in range(3):
            out[:, c] += np.bincount(f[:, k], n[:, c], len(v))
    return out / np.maximum(np.linalg.norm(out, axis=1), 1e-12)[:, None]


def relax(v, f, rounds):
    """Laplacian smoothing: how far a vertex moves tells how sharp its edge is."""
    a = np.concatenate((f[:, 0], f[:, 1], f[:, 2], f[:, 1], f[:, 2], f[:, 0]))
    b = np.concatenate((f[:, 1], f[:, 2], f[:, 0], f[:, 0], f[:, 1], f[:, 2]))
    count = np.bincount(a, minlength=len(v))[:, None]
    p = v.copy()
    for _ in range(rounds):
        p = np.stack([np.bincount(a, p[b, c], len(v)) for c in range(3)], 1) / np.maximum(count, 1)
    return p


def wear(m, seed, voxel=.03, edge=.9, chips=12, chip=.16, rough=.008, tris=6000, broken=None, rounds=7):
    """Turns clean solids into weathered stone: fuse, erode the arrises unevenly, knock flat chips
    off them, roughen, then reduce. `broken(x, z)` gives a height the stone was snapped off at."""
    rng = np.random.default_rng(seed)
    v, f = remesh(m, voxel)
    if broken is not None:
        top = broken(v[:, 0], v[:, 2]) + (fbm(v * [1, 0, 1], 3.1, seed + 5) - .5) * .5 + (fbm(v * [1, 0, 1], 11, seed + 6, 2) - .5) * .12
        v = v.copy()
        v[:, 1] = np.minimum(v[:, 1], top)
        v, f = remesh((v, f), voxel)
    soft = relax(v, f, rounds)
    n = normals((v, f))
    d = soft - v
    convex = -(d * n).sum(1)
    where = smooth(.35, .75, fbm(v, 1.7, seed + 1)) * .75 + .25
    v = v + d * (edge * where * (convex > 0) + .25 * (convex <= 0))[:, None]
    edges = np.flatnonzero(convex > np.quantile(convex, .93))
    if len(edges):
        for c in rng.choice(edges, min(chips, len(edges)), replace=False):
            r = chip * rng.uniform(.4, 1.25)
            axis = -d[c] / max(np.linalg.norm(d[c]), 1e-9) + rng.normal(0, .35, 3)
            axis /= np.linalg.norm(axis)
            q = v - v[c]
            near = np.linalg.norm(q, axis=1) < r * 1.6
            over = (q @ axis) + r * rng.uniform(.18, .42) + (vnoise(v * 14, seed + 9) - .5) * r * .22
            hit = near & (over > 0)
            v[hit] -= axis * (over[hit] * smooth(1.6, 1.05, np.linalg.norm(q[hit], axis=1) / r))[:, None]
    n = normals((v, f))
    v = v + n * ((fbm(v, 4.5, seed + 2) - .5) * rough * 3 + (fbm(v, 17, seed + 3, 2) - .5) * rough * 1.6)[:, None]
    return decimate((v, f), tris)


def rock(seed, size=(1, .7, .9), cuts=11, tris=420, rough=.10):
    """A split boulder: a ball cut by random planes, broken into ledges along its bedding, roughened."""
    rng = np.random.default_rng(seed)
    v, f = ball(1, 5)
    for _ in range(cuts):
        a = rng.normal(0, 1, 3)
        a /= np.linalg.norm(a)
        over = v @ a - rng.uniform(.42, .80)
        v = v - a * np.maximum(over, 0)[:, None]
    bed = np.array([rng.normal(0, .35), 1, rng.normal(0, .35)])
    bed /= np.linalg.norm(bed)
    layer = (v @ bed) * 3.4 + (fbm(v, 1.3, seed + 2) - .5) * 1.6
    ledge = layer - np.floor(layer)
    strength = smooth(.35, .7, fbm(v, 1.1, seed + 3))
    v = v * (1 - .13 * strength * smooth(.55, 1.0, ledge) + (fbm(v, 1.6, seed) - .5) * rough * 2.6
             - abs(fbm(v, 3.2, seed + 4) - .5) * rough * 2.2 + (fbm(v, 9, seed + 1) - .5) * rough * .9)[:, None]
    return decimate((v * np.array(size) * .5 / .8, f), tris)


def fracture(solids, seeds):
    """Breaks closed meshes into the cells around `seeds`: per seed [(solid, outer faces, broken faces)]."""
    seeds = np.array(seeds, float)
    out = []
    for i, s in enumerate(seeds):
        others = sorted((j for j in range(len(seeds)) if j != i), key=lambda j: np.linalg.norm(seeds[j] - s))
        cell = []
        for which, (v, f) in enumerate(solids):
            bm = bmesh.new()
            vs = [bm.verts.new(q) for q in v]
            for t in f:
                try:
                    bm.faces.new([vs[k] for k in t])
                except ValueError:
                    pass
            cutl = bm.faces.layers.int.new('cut')
            for j in others:
                n = Vector(seeds[j] - s).normalized()
                r = bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], dist=1e-6, plane_co=Vector((seeds[j] + s) / 2),
                                           plane_no=n, clear_outer=True)
                if not bm.faces:
                    break
                edges = [e for e in r['geom_cut'] if isinstance(e, bmesh.types.BMEdge) and e.is_valid and e.is_boundary]
                if edges:
                    for g in bmesh.ops.triangle_fill(bm, edges=edges, use_beauty=True, normal=n)['geom']:
                        if isinstance(g, bmesh.types.BMFace):
                            g[cutl] = 1
                            g.normal_update()
                            if g.normal.dot(n) < 0:
                                g.normal_flip()
            if bm.faces:
                bmesh.ops.triangulate(bm, faces=bm.faces)
                bm.verts.index_update()
                cutl = bm.faces.layers.int['cut']
                p = np.array([x.co[:] for x in bm.verts])
                tri = np.array([[x.index for x in t.verts] for t in bm.faces])
                broken = np.array([t[cutl] for t in bm.faces], bool)
                cell.append((which, *[_compact(p, tri[m]) for m in (~broken, broken)]))
            bm.free()
        out.append(cell)
    return out


def _compact(v, f):
    used, inv = np.unique(f, return_inverse=True)
    return v[used], inv.reshape(-1, 3)


def spread(points, n, seed, first=()):
    """`n` well-spaced points out of `points`, starting from `first`."""
    r = np.random.default_rng(seed)
    pts = np.asarray(points, float)
    pts = pts[r.choice(len(pts), min(len(pts), 900), replace=False)]
    out = [np.array(q, float) for q in first] or [pts[0]]
    while len(out) < n:
        d = np.min([np.linalg.norm(pts - q, axis=1) for q in out], axis=0) * r.uniform(.55, 1, len(pts))
        out.append(pts[np.argmax(d)])
    return out


# ---- Pieces: triangles with normals, texture coordinates and baked colour ------------------------------------

class Piece:
    def __init__(self, name, ground=True, reach=.9):
        self.name, self.ground, self.reach = name, ground, reach
        self.parts = []

    def add(self, m, mat, tint=(1, 1, 1), loc=(0, 0, 0), rot=(0, 0, 0), sharp=38, uv='box', shift=None, seed=0, wet=0.0,
            keep_uv=False, up=False, ao=None, paint=None):
        """`uv`: 'box' (planar per face, before loc / rot so grain follows a board), ('cyl', radius), ('grain', axis) for
        a board whose fibres run along that axis, or metres per triangle corner.
        `rot`: euler angles or a 3 x 3 matrix. `ao`: a fixed occlusion instead of the traced one.
        `paint(points, normals)` gives (colour factor, wetness) before loc / rot: stains."""
        v, f = m
        if len(f) == 0:
            return self
        me = bpy.data.meshes.new('n')
        me.from_pydata(v.tolist(), [], f.tolist())
        me.polygons.foreach_set('use_smooth', np.ones(len(f), bool))
        me.set_sharp_from_angle(angle=math.radians(sharp))
        nrm = np.empty(len(me.loops) * 3, 'f4')
        me.corner_normals.foreach_get('vector', nrm)
        nrm = nrm.reshape(-1, 3)
        bpy.data.meshes.remove(me)
        if up:  # two-sided blades: lit like the ground they grow from, bent a little outward
            nrm = v[f].reshape(-1, 3) * [1, 0, 1] * .8 + [0, .6, 0]
            nrm /= np.linalg.norm(nrm, axis=1)[:, None]
        p = v[f].reshape(-1, 3)
        fn = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]])
        fn /= np.maximum(np.linalg.norm(fn, axis=1), 1e-12)[:, None]
        fn = np.repeat(fn, 3, 0)
        t = (uv if isinstance(uv, np.ndarray) else self.project(p, fn, uv)) / TILE[mat]
        if shift is None:
            shift = (0, 0)
        t = t + np.array(shift)
        r = rot if isinstance(rot, np.ndarray) else euler(rot)
        tint, wet = np.broadcast_to(np.array(tint, float), p.shape), np.full(len(p), float(wet))
        if paint is not None:
            stain, soaked = paint(p, nrm)
            tint, wet = tint * stain, np.maximum(wet, soaked)
        self.parts.append((mat, p @ r.T + np.array(loc), nrm @ r.T, t, tint, wet, ao))
        return self

    @staticmethod
    def project(p, n, uv):
        x, y, z = p.T
        out = np.zeros((len(p), 2))
        a = np.abs(n)
        ax = np.argmax(a * [1, .98, 1.02], 1)
        sx, sy, sz = np.where(n >= 0, 1, -1).T
        if uv[0] == 'grain':
            across = [k for k in range(3) if k != uv[1]]
            end = ax == uv[1]
            out[:, 1] = p[:, uv[1]]
            for i, j in (across, across[::-1]):                  # a face that looks along i is as wide as j
                out[ax == i, 0] = p[ax == i, j]
            out[end] = p[end][:, across]
            return out
        if uv != 'box' and uv[0] == 'cyl':
            side = a[:, 1] < .72
            ang = np.arctan2(z, x)
            # keep each triangle on one side of the seam
            tri = ang.reshape(-1, 3)
            tri = np.where(tri - tri[:, :1] > math.pi, tri - 2 * math.pi, tri)
            tri = np.where(tri - tri[:, :1] < -math.pi, tri + 2 * math.pi, tri)
            out[side] = np.stack((-tri.reshape(-1) * uv[1], -y), 1)[side]
            rest = ~side
        else:
            m = ax == 2
            out[m] = np.stack((sz * x, -y), 1)[m]
            m = ax == 0
            out[m] = np.stack((-sx * z, -y), 1)[m]
            rest = ax == 1
        out[rest] = np.stack((x, sy * z), 1)[rest]
        return out

    def finish(self):
        """Bakes occlusion, ground grime and dust into the vertex colours; returns {material: arrays}."""
        allp = np.concatenate([q[1] for q in self.parts])
        tris = np.arange(len(allp)).reshape(-1, 3)
        tree = BVHTree.FromPolygons(allp.tolist(), tris.tolist())
        rng = np.random.default_rng(5)
        dirs = rng.normal(0, 1, (18, 3))
        dirs /= np.linalg.norm(dirs, axis=1)[:, None]
        cache = {}

        def open_sky(p, n):
            key = (round(p[0], 3), round(p[1], 3), round(p[2], 3), round(n[0], 1), round(n[1], 1), round(n[2], 1))
            if key in cache:
                return cache[key]
            o = Vector(p + n * .012)
            total = 0.0
            for d in dirs:
                w = d + n * 1.02
                w = w / np.linalg.norm(w)
                hit = tree.ray_cast(o, Vector(w), self.reach)[3]
                if self.ground and w[1] < -.05:
                    g = max(p[1], 0) / -w[1]
                    hit = min(hit, g) if hit is not None else (g if g < self.reach else None)
                total += 1 if hit is None else (hit / self.reach) ** .7
            cache[key] = total / len(dirs)
            return cache[key]

        out = {}
        for mat, p, n, t, tint, wet, fixed in self.parts:
            if mat == 'glow' or fixed is not None:
                ao = np.full(len(p), 1.0 if fixed is None else fixed)
            else:
                ao = np.array([open_sky(a, b) for a, b in zip(p, n)])
            shade = .32 + .68 * ao
            col = tint * shade[:, None]
            if mat in ('limestone', 'rubble', 'plaster', 'rock', 'slate', 'bone', 'clay'):
                blotch = fbm(p, .9, 3)
                if self.ground:  # splashed mud and rising damp
                    damp = smooth(1.1, .0, p[:, 1] + (blotch - .5) * 1.1)[:, None]
                    col = col * (1 - damp * .42 * np.array([.82, 1.0, 1.25]))
                dust = (smooth(.55, .95, n[:, 1]) * .16)[:, None]   # ash settles on ledges
                col = col * (1 + dust) * (.86 + .28 * blotch)[:, None]
            rgba = np.concatenate((np.clip(col, 0, 1.0), (1 - wet)[:, None]), 1)
            row = np.concatenate((p, n, t, rgba), 1).astype('f4')
            out.setdefault(mat, []).append(row)
        done = {}
        for mat, rows in out.items():
            a = np.concatenate(rows)
            key = np.round(a * np.array([2000] * 3 + [60] * 3 + [2000] * 2 + [100] * 4)).astype(np.int32)
            _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
            idx = inv.reshape(-1, 3)
            idx = idx[(idx[:, 0] != idx[:, 1]) & (idx[:, 1] != idx[:, 2]) & (idx[:, 0] != idx[:, 2])]
            done[mat] = (a[first], idx)
        return done


def write_glb(name, pieces):
    """One mesh per piece and material, named '<piece>:<material>'."""
    blob, views, accs, meshes = bytearray(), [], [], []

    def view(data, target):
        while len(blob) % 4:
            blob.append(0)
        views.append(dict(buffer=0, byteOffset=len(blob), byteLength=len(data), target=target))
        blob.extend(data)
        return len(views) - 1

    def acc(a, ctype, kind, target=34962, **extra):
        accs.append(dict(bufferView=view(a.tobytes(), target), componentType=ctype, count=len(a) if kind != 'SCALAR' else a.size, type=kind, **extra))
        return len(accs) - 1

    total = 0
    for p in pieces:
        for mat, (v, i) in p.finish().items():
            total += len(i)
            attr = dict(POSITION=acc(v[:, :3], 5126, 'VEC3', min=v[:, :3].min(0).tolist(), max=v[:, :3].max(0).tolist()),
                        NORMAL=acc(v[:, 3:6], 5126, 'VEC3'), TEXCOORD_0=acc(v[:, 6:8], 5126, 'VEC2'),
                        COLOR_0=acc(np.round(v[:, 8:12] * 255).astype('u1'), 5121, 'VEC4', normalized=True))
            meshes.append(dict(name=f'{p.name}:{mat}', primitives=[dict(attributes=attr, indices=acc(i.astype('u4').reshape(-1), 5125, 'SCALAR', 34963))]))
            print(f'  {p.name}:{mat}  {len(i)} tris', flush=True)
    js = json.dumps(dict(asset=dict(version='2.0', generator='Nine Under arena kit'), scene=0, scenes=[dict(nodes=list(range(len(meshes))))],
                         nodes=[dict(mesh=k, name=m['name']) for k, m in enumerate(meshes)], meshes=meshes, accessors=accs, bufferViews=views,
                         buffers=[dict(byteLength=len(blob))])).encode()
    js += b' ' * (-len(js) % 4)
    blob.extend(b'\0' * (-len(blob) % 4))
    OUT.mkdir(parents=True, exist_ok=True)
    with open(OUT / f'{name}.glb', 'wb') as f:
        f.write(struct.pack('<III', 0x46546C67, 2, 28 + len(js) + len(blob)))
        f.write(struct.pack('<II', len(js), 0x4E4F534A) + js)
        f.write(struct.pack('<II', len(blob), 0x004E4942) + blob)
    print(f'{name}.glb: {len(meshes)} meshes, {total} tris', flush=True)
