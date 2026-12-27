"""Builds the walls and the ground of Arena II, Velmora's Comb (comb_field.py says what they are).

    python assets/source/env/comb_shell.py            # a minute or so, all cores
    python assets/source/env/comb_shell.py --rough    # coarse, a few seconds: to try a layout

Writes assets/models/env/comb_shell.glb (one mesh per zone and square, '<zone>_<x>_<z>') and
assets/maps/arena_ii.ground (GroundField: height and walkable distance, game/src/level_ground.cpp).

Vertex data of the shell, read by kMapFlesh in shaders/mesh.slang: colour = tint with the occlusion in it, its alpha
= 1 - standing ink; uv.x = snow, sand or ash; uv.y = bile, or below zero how hot the cracks are.
"""
import struct
import sys
import time
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from comb_field import *
from comb_mesh import nets, trilinear, write_glb

ROOT = Path(__file__).resolve().parents[3]
ROUGH = '--rough' in sys.argv
CELL = .8 if ROUGH else .40
TILE = 25.6
PAD = 6 if ROUGH else 10          # cells kept round a square, for its occlusion

WEB = np.array((.44, .365, .295))        # cartilage
MEAT = np.array((.212, .152, .124))     # damp flesh
DEEP = np.array((.105, .038, .030))     # down in a hole
TINT = {LANDING: (1.10, 1.03, .84), HALL: (.84, .93, .95), SNOW: (.86, .98, 1.16), SAND: (1.24, 1.10, .84), FIRE: (.50, .42, .42), QUEEN: (.86, .70, .74)}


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
    for a in range(3):                               # nothing steeper than the grid can follow: no fins, no steps
        G = np.moveaxis(F, a, 0)
        G[1:-1] = .11 * (G[:-2] + G[2:]) + .78 * G[1:-1]

    lo = [PAD, 1, PAD]
    hi = [PAD + n, ny - 2, PAD + n]
    v, tri = nets(F, lo, hi)
    if len(tri) == 0:
        return []

    def sample(p):
        return trilinear(F, p)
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
    col = mix(col, np.array((.335, .272, .222)), (pale * .55)[:, None])
    col = mix(col, DEEP, (pit * .92)[:, None])
    col = mix(col, np.array((.300, .250, .205)), (flat * .6)[:, None])                # trodden skin
    stain = vnoise(world * .19 + 14)
    col = col * mix(np.array((1.05, .92, .87)), np.array((.93, 1.02, .90)), smooth(.3, .7, stain)[:, None])   # redder here, more bile there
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
