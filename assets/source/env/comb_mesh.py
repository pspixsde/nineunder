"""From a volume to triangles, and from triangles to a GLB file: for the Comb's walls (comb_shell.py) and its kit (comb_kit.py)."""
import json
import struct

import numpy as np

CORNERS = np.array([(a, b, d) for a in (0, 1) for b in (0, 1) for d in (0, 1)])


def nets(F, lo=None, hi=None):
    """Surface nets over a grid that is below zero in the air: a vertex in every cell the surface passes, a quad across every
    edge it cuts. Edges from `lo` up to `hi` are used. Returns vertices in cells and triangles that face the air."""
    nx, ny, nz = F.shape
    lo, hi = lo or [1, 1, 1], hi or [nx - 2, ny - 2, nz - 2]
    neg = F < 0
    c = [neg[a:nx - 1 + a, b:ny - 1 + b, d:nz - 1 + d] for a, b, d in CORNERS]
    active = np.logical_or.reduce(c) & ~np.logical_and.reduce(c)
    cell = np.argwhere(active)
    none = np.zeros((0, 3)), np.zeros((0, 3), int)
    if len(cell) == 0:
        return none
    index = np.full(active.shape, -1, np.int32)
    index[tuple(cell.T)] = np.arange(len(cell))
    total, count = np.zeros((len(cell), 3)), np.zeros(len(cell))
    val = np.stack([F[tuple((cell + o).T)] for o in CORNERS], 1)
    for a in range(8):
        for b in range(a + 1, 8):
            if np.abs(CORNERS[a] - CORNERS[b]).sum() != 1:
                continue
            cut = (val[:, a] < 0) != (val[:, b] < 0)
            t = val[cut, a] / (val[cut, a] - val[cut, b])
            total[cut] += CORNERS[a] + (CORNERS[b] - CORNERS[a]) * t[:, None]
            count[cut] += 1
    v = cell + total / count[:, None]
    quads = []
    for axis in range(3):
        u, w = (axis + 1) % 3, (axis + 2) % 3
        step = np.eye(3, dtype=int)[axis]
        A = neg[tuple(slice(lo[a], hi[a]) for a in range(3))]
        B = neg[tuple(slice(lo[a] + step[a], hi[a] + step[a]) for a in range(3))]
        for flip, cross in ((False, A & ~B), (True, ~A & B)):
            e = np.argwhere(cross) + lo
            if len(e) == 0:
                continue
            du, dw = np.eye(3, dtype=int)[u], np.eye(3, dtype=int)[w]
            q = np.stack([index[tuple((e - o).T)] for o in (0 * du, du, du + dw, dw)], 1)
            quads.append(q if flip else q[:, ::-1])
    if not quads:
        return none
    q = np.concatenate(quads)
    q = q[(q >= 0).all(1)]
    if len(q) == 0:
        return none
    # Split along the shorter diagonal.
    d1 = ((v[q[:, 0]] - v[q[:, 2]]) ** 2).sum(1)
    d2 = ((v[q[:, 1]] - v[q[:, 3]]) ** 2).sum(1)
    short = (d1 <= d2)[:, None]
    tri = np.concatenate((np.where(short, q[:, [0, 1, 2]], q[:, [0, 1, 3]]), np.where(short, q[:, [0, 2, 3]], q[:, [1, 2, 3]])))
    used, inv = np.unique(tri, return_inverse=True)
    return v[used], inv.reshape(-1, 3)


def trilinear(F, p):
    i = np.clip(np.floor(p).astype(int), 0, np.array(F.shape) - 2)
    f = np.clip(p - i, 0, 1)
    out = 0
    for o in CORNERS:
        out = out + F[tuple((i + o).T)] * np.prod(np.where(o, f, 1 - f), 1)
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
                    TEXCOORD_0=acc(np.round(uv * 32767).astype('i2'), 5122, 'VEC2', normalized=True) if np.abs(uv).max(initial=0) <= 1 else
                    acc(uv.astype('f4'), 5126, 'VEC2'), COLOR_0=acc(c, 5121, 'VEC4', normalized=True))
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
