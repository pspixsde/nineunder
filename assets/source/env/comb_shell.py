"""Builds the walls and the ground of Arena II, Velmora's Comb (comb_field.py says what they are).

    python assets/source/env/comb_shell.py            # a minute or so, all cores
    python assets/source/env/comb_shell.py --rough    # coarse, a few seconds: to try a layout

Writes assets/models/env/comb_shell.glb (one mesh per zone and square, '<zone>_<x>_<z>') and
assets/maps/arena_ii.ground (GroundField: height and walkable distance, game/src/level_ground.cpp).

Vertex data of the shell, read by kMapFlesh in shaders/mesh.slang: colour = tint with the occlusion in it, its alpha
= 1 - standing ink; uv.x = snow, sand or ash; uv.y = bile, or below zero how hot the cracks are.
"""
import json
import struct
import sys
import time
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from comb_field import *

ROOT = Path(__file__).resolve().parents[3]
ROUGH = '--rough' in sys.argv
CELL = .8 if ROUGH else .40
TILE = 25.6
PAD = 6 if ROUGH else 10          # cells kept round a square, for its occlusion

WEB = np.array((.44, .365, .295))        # cartilage
MEAT = np.array((.235, .150, .118))     # damp flesh
DEEP = np.array((.105, .038, .030))     # down in a hole
TINT = {LANDING: (1.10, 1.03, .84), HALL: (1, 1, 1), SNOW: (.86, .98, 1.16), SAND: (1.24, 1.10, .84), FIRE: (.50, .42, .42), QUEEN: (.86, .70, .74)}


def tile(at):
    ix, iz = at
    n = int(round(TILE / CELL))
    gx = np.arange(ix * n - PAD, (ix + 1) * n + PAD + 1)
    gz = np.arange(iz * n - PAD, (iz + 1) * n + PAD + 1)
    X, Z = np.meshgrid(gx * CELL, gz * CELL, indexing='ij')
    plan = Plan(np.stack((X.ravel(), Z.ravel()), 1))
    if plan.reach.min() > 3 and plan.drop.max() < -3:
        return []
    inner = plan.reach < 4
    tops = [(plan.floor + h)[(d < r * 1.2)].max(initial=-99) for _, d, _, r, h in plan.parts]
    bottom = DROP_FLOOR - 2 if plan.drop.max() > -4 else plan.floor[inner].min() - 3
    j0, j1 = int(np.floor(bottom / CELL)), int(np.ceil((max(tops) + 5) / CELL))
    gy = np.arange(j0, j1 + 1)
    nx, ny, nz = len(gx), len(gy), len(gz)
    F = np.empty((nx * nz, ny), 'f4')
    every = np.arange(nx * nz)
    for j, y in enumerate(gy):
        F[:, j] = volume(plan, every, np.full(nx * nz, y * CELL))
    F = F.reshape(nx, nz, ny).transpose(0, 2, 1)     # x, y, z

    # Surface nets: a vertex in every cell the surface passes, a quad across every edge it cuts.
    neg = F < 0
    c = [neg[a:nx - 1 + a, b:ny - 1 + b, d:nz - 1 + d] for a in (0, 1) for b in (0, 1) for d in (0, 1)]
    active = np.logical_or.reduce(c) & ~np.logical_and.reduce(c)
    cell = np.argwhere(active)
    if len(cell) == 0:
        return []
    index = np.full(active.shape, -1, np.int32)
    index[tuple(cell.T)] = np.arange(len(cell))
    total, count = np.zeros((len(cell), 3)), np.zeros(len(cell))
    corners = np.array([(a, b, d) for a in (0, 1) for b in (0, 1) for d in (0, 1)])
    val = np.stack([F[tuple((cell + o).T)] for o in corners], 1)
    for a in range(8):
        for b in range(a + 1, 8):
            if np.abs(corners[a] - corners[b]).sum() != 1:
                continue
            cut = (val[:, a] < 0) != (val[:, b] < 0)
            t = val[cut, a] / (val[cut, a] - val[cut, b])
            total[cut] += corners[a] + (corners[b] - corners[a]) * t[:, None]
            count[cut] += 1
    v = (cell + total / count[:, None])

    quads = []
    for axis in range(3):
        u, w = (axis + 1) % 3, (axis + 2) % 3
        step = np.zeros(3, int)
        step[axis] = 1
        lo = [slice(PAD, PAD + n) if a != 1 else slice(1, ny - 2) for a in range(3)]
        hi = [slice(s.start + step[a], s.stop + step[a]) for a, s in enumerate(lo)]
        A, B = neg[tuple(lo)], neg[tuple(hi)]
        for flip, cross in ((False, A & ~B), (True, ~A & B)):
            e = np.argwhere(cross) + [s.start for s in lo]
            if len(e) == 0:
                continue
            du, dw = np.eye(3, dtype=int)[u], np.eye(3, dtype=int)[w]
            q = np.stack([index[tuple((e - o).T)] for o in (0 * du, du, du + dw, dw)], 1)
            quads.append(q if flip else q[:, ::-1])
    if not quads:
        return []
    q = np.concatenate(quads)
    q = q[(q >= 0).all(1)]
    if len(q) == 0:
        return []
    # Split along the shorter diagonal.
    d1 = ((v[q[:, 0]] - v[q[:, 2]]) ** 2).sum(1)
    d2 = ((v[q[:, 1]] - v[q[:, 3]]) ** 2).sum(1)
    short = (d1 <= d2)[:, None]
    tri = np.concatenate((np.where(short, q[:, [0, 1, 2]], q[:, [0, 1, 3]]), np.where(short, q[:, [0, 2, 3]], q[:, [1, 2, 3]])))
    used, inv = np.unique(tri, return_inverse=True)
    tri = inv.reshape(-1, 3)
    v = v[used]

    def sample(p):
        i = np.clip(np.floor(p).astype(int), 0, np.array(F.shape) - 2)
        f = np.clip(p - i, 0, 1)
        out = 0
        for o in corners:
            out = out + F[tuple((i + o).T)] * np.prod(np.where(o, f, 1 - f), 1)
        return out
    e = np.eye(3) * .8
    normal = -np.stack([sample(v + e[a]) - sample(v - e[a]) for a in range(3)], 1)   # into the air
    normal /= np.maximum(np.linalg.norm(normal, axis=1), 1e-9)[:, None]
    # Occlusion: how much nearer the walls are than they would be from flat ground.
    occ, weigh = np.zeros(len(v)), 0
    for m, w in ((.45, .9), (.95, .8), (1.9, .7), (3.6, .55)):
        occ += w * np.clip((m + np.minimum(sample(v + normal * m / CELL), 0)) / m, 0, 1)
        weigh += w
    ao = np.clip(1 - 1.25 * occ / weigh, .08, 1) ** 1.25

    world = np.stack((gx[0] + v[:, 0], gy[0] + v[:, 1], gz[0] + v[:, 2]), 1) * CELL
    here = Plan(world[:, [0, 2]])
    k = np.arange(len(world))
    _, web, pit, comb, fold = flesh(here, k, world.astype('f4'))
    up = normal[:, 1]
    height = world[:, 1] - here.floor
    flat = smooth(.35, .8, up) * (height < 2.5)
    col = mix(MEAT, WEB, (np.clip(web * 1.1, 0, 1) ** .8)[:, None])
    pale = smooth(.35, .75, fold) * (1 - web)
    col = mix(col, np.array((.36, .27, .215)), (pale * .55)[:, None])
    col = mix(col, DEEP, (pit * .92)[:, None])
    col = mix(col, np.array((.335, .262, .212)), (flat * .6)[:, None])                # trodden skin
    stain = vnoise(world * .19 + 14)
    col = col * mix(np.array((1.06, .88, .84)), np.array((.94, 1.03, .92)), smooth(.3, .7, stain)[:, None])   # redder here, more bile there
    col = col * (np.array([TINT[z] for z in range(len(ZONES))]).T @ here.zone_w).T
    col = col * (.70 + .60 * fbm(world * .45 + 5, 2))[:, None]
    shade = .16 + .84 * ao
    shaft = smooth(-1, -26, world[:, 1]) * (here.drop > -2)
    col = col * shade[:, None] * (1 - .88 * shaft)[:, None]
    # What lies on it: thick on the floor, thin on anything that faces up.
    lies = smooth(.30, .72, up + .25 * (vnoise(world * .8 + 3) - .5)) * mix(1, .75, smooth(1, 6, height))
    cover = here.cover * np.maximum(lies, .55 * smooth(3, .3, height) * smooth(-.1, .4, up))
    cover = np.where(here.zone == FIRE, cover * .85, cover)
    heat = here.zone_w[FIRE] * smooth(33, 50, np.sqrt((world[:, [0, 2]] ** 2).sum(1)))
    bile = here.bile * smooth(.5, .85, up) * (height < 1) * (1 - here.cover)
    bile = np.maximum(bile, .35 * pit * comb * (here.zone == HALL) * smooth(.62, .7, vnoise(world * .3 + 55)))
    second = np.where(heat > .02, -heat, bile)
    dry = 1 - here.ink * smooth(.4, .8, up) * (height < 1)
    # The mesh of each zone apart: they are drawn and lit by where he is.
    out = []
    mid = here.zone[tri[:, 0]]
    for z in np.unique(mid):
        t = tri[mid == z]
        use, inv = np.unique(t, return_inverse=True)
        out.append((f'{ZONES[z]}_{ix}_{iz}', world[use].astype('f4'), normal[use].astype('f4'),
                    np.stack((cover, second), 1)[use].astype('f4'),
                    np.round(np.clip(np.concatenate((col, dry[:, None]), 1)[use], 0, 1) * 255).astype('u1'), inv.reshape(-1, 3).astype('u4')))
    return out


def write_glb(path, meshes):
    blob, views, accs, out = bytearray(), [], [], []

    def acc(a, ctype, kind, target=34962, **extra):
        data = a.tobytes()
        views.append(dict(buffer=0, byteOffset=len(blob), byteLength=len(data), target=target))
        blob.extend(data + b'\0' * (-len(data) % 4))
        accs.append(dict(bufferView=len(views) - 1, componentType=ctype, count=len(a) if kind != 'SCALAR' else a.size, type=kind, **extra))
        return len(accs) - 1
    for name, p, n, uv, c, t in meshes:
        n = np.concatenate((np.round(n * 127), 0 * n[:, :1]), 1).astype('i1')
        views_n = acc(n, 5120, 'VEC3', normalized=True)
        views[-1]['byteStride'] = 4
        attr = dict(POSITION=acc(p, 5126, 'VEC3', min=p.min(0).tolist(), max=p.max(0).tolist()), NORMAL=views_n,
                    TEXCOORD_0=acc(np.round(uv * 32767).astype('i2'), 5122, 'VEC2', normalized=True), COLOR_0=acc(c, 5121, 'VEC4', normalized=True))
        out.append(dict(name=name, primitives=[dict(attributes=attr, indices=acc(t.reshape(-1).astype('u2'), 5123, 'SCALAR', 34963) if len(p) < 65536 else acc(t.reshape(-1), 5125, 'SCALAR', 34963))]))
    js = json.dumps(dict(asset=dict(version='2.0', generator="Velmora's Comb"), extensionsUsed=['KHR_mesh_quantization'],
                         extensionsRequired=['KHR_mesh_quantization'], scene=0, scenes=[dict(nodes=list(range(len(out))))],
                         nodes=[dict(mesh=k, name=m['name']) for k, m in enumerate(out)], meshes=out, accessors=accs, bufferViews=views,
                         buffers=[dict(byteLength=len(blob))])).encode()
    js += b' ' * (-len(js) % 4)
    with open(path, 'wb') as f:
        f.write(struct.pack('<III', 0x46546C67, 2, 28 + len(js) + len(blob)))
        f.write(struct.pack('<II', len(js), 0x4E4F534A) + js)
        f.write(struct.pack('<II', len(blob), 0x004E4942) + blob)


def ground_rows(args):
    x, zs = args
    plan = Plan(np.stack((np.full(len(zs), x), zs), 1))
    k = np.arange(len(zs))
    room = np.min([-volume(plan, k, plan.floor + up) for up in (.8, 1.4, 2.0)], 0) - .35
    room = np.where(plan.reach > 0, np.minimum(room, -plan.reach), room)
    return plan.floor, np.minimum(room, -plan.drop - .45)


def main():
    began = time.time()
    lo = np.min([p.box()[0] for p in PARTS], 0) - 4
    hi = np.max([p.box()[1] for p in PARTS], 0) + 4
    tiles = [(x, z) for x in range(int(np.floor(lo[0] / TILE)), int(np.ceil(hi[0] / TILE)))
             for z in range(int(np.floor(lo[1] / TILE)), int(np.ceil(hi[1] / TILE)))]
    xs = np.arange(np.floor(lo[0]), np.ceil(hi[0]) + .25, .5)
    zs = np.arange(np.floor(lo[1]), np.ceil(hi[1]) + .25, .5)
    tiles.sort(key=lambda t: np.hypot(t[0] + .5, t[1] + .5))   # the hall's are the longest
    with ProcessPoolExecutor(16) as pool:
        shell = pool.map(tile, tiles)
        ground = pool.map(ground_rows, [(x, zs) for x in xs], chunksize=8)
        meshes = [m for part in shell for m in part]
        height, walk = (np.stack(a, 1) for a in zip(*ground))   # rows along z
    write_glb(ROOT / 'assets/models/env/comb_shell.glb', meshes)
    with open(ROOT / 'assets/maps/arena_ii.ground', 'wb') as f:
        f.write(struct.pack('<4sii2f', b'NUGF', len(xs), len(zs), xs[0] + AT[0], zs[0] + AT[1]))
        f.write(height.astype('<f4').tobytes() + walk.astype('<f4').tobytes())
    # Whose air it is, every 2 m: the light, the haze and the weather go by it (Comb::zonesAt).
    X, Z = np.meshgrid(xs[::4], zs[::4])
    air = Plan(np.stack((X.ravel(), Z.ravel()), 1)).zone_w
    with open(ROOT / 'assets/maps/arena_ii.air', 'wb') as f:
        f.write(struct.pack('<2i2f', X.shape[1], X.shape[0], xs[0] + AT[0], zs[0] + AT[1]))
        f.write(np.round(air.T * 255).astype('u1').tobytes())
    print(f'{len(meshes)} meshes, {sum(len(m[5]) for m in meshes) / 1e3:.0f}k tris, {sum(len(m[1]) for m in meshes) / 1e3:.0f}k vertices, '
          f'ground {len(xs)} x {len(zs)}, {(walk > 0).sum() * .25:.0f} m2 to walk on, {time.time() - began:.0f} s')


if __name__ == '__main__':
    main()
