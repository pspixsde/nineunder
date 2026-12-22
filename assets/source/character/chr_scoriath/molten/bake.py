"""Step 3: unwrap everything but the core and bake textures: rock from the sculpt's full-resolution
colours, horns, leather, cloth and buckles from noise.

Writes build/scoriath/mesh.npz (final vertices) and albedo / normal / orm / heat images. The heat
map holds lava temperature, not colour: shaders/mesh.slang (kMapMolten) turns it into moving fire.
"""
import sys
from pathlib import Path

import moderngl
import numpy as np
import xatlas
from PIL import Image
from scipy import ndimage
from scipy.spatial import cKDTree

import head
import rig
from build_body import CLOTH, CORE, HORN, LEATHER, OUT, PLATE, SKIRT, SKULL, STONE, hot

HERE = Path(__file__).parent
SIZE = int(sys.argv[1]) if len(sys.argv) > 1 else 2048  # 2.2 mm a texel; he is ~4 mm a pixel on screen


def split_normals(P, I, deg=38):
    """Hard edges where faces meet sharply. Returns corner normals (T,3,3)."""
    f = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]])
    a = np.linalg.norm(f, axis=1, keepdims=True)
    u = f / np.maximum(a, 1e-12)
    c = np.cos(np.radians(deg))
    order = np.argsort(I.ravel(), kind="stable")
    v = I.ravel()[order]
    start = np.flatnonzero(np.r_[True, v[1:] != v[:-1], True])
    out = np.empty((len(I) * 3, 3))
    for s, e in zip(start[:-1], start[1:]):
        k = order[s:e]
        t = k // 3
        m = (u[t] @ u[t].T) > c
        out[k] = m.astype(float) @ f[t]
    out /= np.maximum(np.linalg.norm(out, axis=1, keepdims=True), 1e-12)
    return out.reshape(-1, 3, 3)


def noise(P, scale, seed):
    """Value noise on points."""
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
        w = np.where(o, f, 1 - f).prod(1)
        out += (w * (h / 16777216.0)).astype("f4")
    return out


def main():
    b = np.load(OUT / "body.npz")
    P, src, I, kind, vk, J, W, plate = (b[k] for k in ("P", "src", "I", "kind", "vkind", "J", "W", "plate"))
    shade = b["shade"]
    # rim closeness: 1 on a plate's edge
    rim = np.zeros(len(P))
    S = I[kind == PLATE]
    e = np.sort(np.concatenate([S[:, :2], S[:, 1:], S[:, [2, 0]]]), 1)
    u, ct = np.unique(e, axis=0, return_counts=True)
    rim[np.unique(u[ct == 1])] = 1

    N = split_normals(P, I)
    # soft normals on the core, it is a liquid
    core = kind == CORE
    N[core] = split_normals(P, I[core], 180)

    tex = (kind != CORE) & (kind != SKIRT)
    T = I[tex]
    vv, ti = np.unique(T, return_inverse=True)
    atlas = xatlas.Atlas()
    atlas.add_mesh((src[vv] * rig.SCALE).astype("f4"), ti.reshape(-1, 3).astype("u4"))
    co = xatlas.ChartOptions()
    co.max_cost = 4.0
    co.normal_deviation_weight = 1.2
    po = xatlas.PackOptions()
    po.resolution = SIZE
    po.padding = max(2, SIZE // 1024)
    po.bilinear = True
    atlas.generate(co, po)
    vmap, F, UV = atlas[0]
    print("charts", atlas.chart_count, "atlas", atlas.width, atlas.height, "use", round(float(atlas.utilization), 3))
    UV = UV * np.array([atlas.width, atlas.height]) / max(atlas.width, atlas.height)

    # one vertex per corner, then weld identical ones
    corner_v = I.reshape(-1).copy()
    uv = np.zeros((len(I) * 3, 2))
    ci = np.flatnonzero(np.repeat(tex, 3))
    uv[ci] = UV[F.reshape(-1)]
    assert (vv[vmap[F.reshape(-1)]] == corner_v[ci]).all()
    nn = N.reshape(-1, 3)
    key = np.concatenate([corner_v[:, None], np.round(nn * 200), np.round(uv * 65535)], 1).astype(np.int64)
    _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
    inv = inv.reshape(-1)
    V = corner_v[first]
    X, Nn, Uu = P[V], nn[first], uv[first]
    Fi = inv.reshape(-1, 3)
    # tangents
    d1, d2 = X[Fi[:, 1]] - X[Fi[:, 0]], X[Fi[:, 2]] - X[Fi[:, 0]]
    q1, q2 = Uu[Fi[:, 1]] - Uu[Fi[:, 0]], Uu[Fi[:, 2]] - Uu[Fi[:, 0]]
    det = q1[:, 0] * q2[:, 1] - q1[:, 1] * q2[:, 0]
    sg = np.sign(det) + (det == 0)
    tu = (d1 * q2[:, 1:] - d2 * q1[:, 1:]) * sg[:, None]
    tv = (d2 * q1[:, :1] - d1 * q2[:, :1]) * sg[:, None]
    TT, BB = np.zeros_like(X), np.zeros_like(X)
    for k in range(3):
        np.add.at(TT, Fi[:, k], tu)
        np.add.at(BB, Fi[:, k], tv)
    TT -= Nn * (TT * Nn).sum(1, keepdims=True)
    bad = np.linalg.norm(TT, axis=1) < 1e-10
    TT[bad] = np.cross(Nn[bad] + [0, 1e-3, 0], np.where(np.abs(Nn[bad][:, 1:2]) < .9, [0.3, 0.9, 0.2], [0.9, 0.1, 0.3]))
    TT /= np.linalg.norm(TT, axis=1, keepdims=True)
    hand = np.where((np.cross(Nn, TT) * BB).sum(1) < 0, -1.0, 1.0)
    kv = vk[V]
    depth = np.zeros(len(V))
    # skirts: the second half of each skirt block is its buried ring
    sk = np.flatnonzero(vk == SKIRT)
    if len(sk):
        d = np.zeros(len(P))
        cuts = np.flatnonzero(np.r_[True, (np.diff(sk) != 1) | (plate[sk][1:] != plate[sk][:-1]), True])
        for a, c in zip(cuts[:-1], cuts[1:]):
            block = sk[a:c]
            d[block[len(block) // 2:]] = 1
        depth = d[V]
    col = np.stack([np.where(kv == SKIRT, 1, rim[V]), np.choose(kv, [0, .5, 1, 0, 0, 0, .5, 0]), depth, np.ones(len(V))], 1)
    np.savez(OUT / "mesh.npz", P=X, N=Nn, T=np.concatenate([TT, hand[:, None]], 1), UV=Uu, C=col,
             J=J[V], W=W[V], I=Fi)
    print("final verts", len(X), "tris", len(Fi))

    # ---- rasterise the atlas ----------------------------------------------------------------------
    ctx = moderngl.create_standalone_context()
    pr = ctx.program(
        vertex_shader="#version 330\nin vec2 u;in vec3 p;in vec4 k;out vec3 P;out vec4 K;"
                      "void main(){P=p;K=k;gl_Position=vec4(u*2-1,0,1);}",
        fragment_shader="#version 330\nin vec3 P;in vec4 K;layout(location=0) out vec4 o;layout(location=1) out vec4 q;"
                        "void main(){o=vec4(P,1);q=K;}")
    ft = Fi[tex].ravel()
    data = np.concatenate([Uu[ft], src[V][ft], rim[V][ft][:, None], kv[ft][:, None], shade[V][ft]], 1).astype("f4")
    vao = ctx.vertex_array(pr, [(ctx.buffer(data.tobytes()), "2f 3f 4f", "u", "p", "k")])
    t0, t1 = ctx.texture((SIZE, SIZE), 4, dtype="f4"), ctx.texture((SIZE, SIZE), 4, dtype="f4")
    fb = ctx.framebuffer([t0, t1])
    fb.use()
    fb.clear()
    vao.render()
    G = np.frombuffer(t0.read(), "f4").reshape(SIZE, SIZE, 4)
    K = np.frombuffer(t1.read(), "f4").reshape(SIZE, SIZE, 4)
    mask = G[..., 3] > .5
    print("texels", mask.mean().round(3))
    pts = G[mask][:, :3].astype("f4")
    rk, mat, dark, burn = K[mask].T
    mat = np.round(mat).astype(int)
    cl = ((mat == CLOTH) | (mat == LEATHER)).astype("f4")
    rocky = (mat == PLATE) | (mat == SKULL)

    z = np.load(HERE / "sculpt_colour.npz")
    CP, CC = z["P"].astype("f4") / 65535 * z["span"] + z["lo"], (z["C"].astype("f4") / 255) ** 2.2
    z = np.load(OUT / "clothing.npz")
    skin = ~z["cloth"][cKDTree(z["P"]).query(CP, workers=-1)[1]]
    CP, CC = CP[skin], CC[skin]
    c = np.full((len(pts), 3), .03, "f4")
    side = pts[rocky] * np.where((mat[rocky] == SKULL)[:, None] & (pts[rocky] < 0) & [True, False, False], -1, 1)  # mirrored skull
    d, q = cKDTree(CP).query(side.astype("f4"), k=4, workers=-1)
    w = 1 / (d + 4e-4) ** 2
    bare = np.clip((d[:, 0] - .004) / .006, 0, 1)[:, None]  # never painted: under the old clothes
    c[rocky] = (CC[q] * w[..., None]).sum(1) / w.sum(1, keepdims=True) * (1 - bare) + bare * np.array([.018, .019, .021])
    del d, q, w, side, bare
    n1, n2, n3 = noise(pts, 90, 1), noise(pts, 260, 2), noise(pts, 700, 3)
    crack = 1 - np.abs(noise(pts, 55, 5) + .35 * n2 - .67) * 9    # hairline cracks between lava veins
    crack = np.clip(crack, 0, 1) ** 2
    lum = c @ np.array([.3, .5, .2], "f4")
    H = hot(c) * rocky
    heat = np.clip(H * 1.2 - .08, 0, 1) ** 1.2
    k = mat == SKULL
    H[k] *= .45
    heat[k] = np.maximum(head.heat(pts[k]) * (.70 + .45 * n1[k]), heat[k] * .30)
    edge = np.clip((rk - .62) / .38, 0, 1) * (mat == PLATE)
    # charred basalt: keep the sculpt's painted form, lose its painted light
    rock = np.clip(lum / .05, 0, 2.2)                # 0.4 is a typical face of stone
    tone = .030 + .150 * rock ** 1.1
    tint = c / np.maximum(lum, 1e-3)[:, None]
    grey = np.array([.93, .98, 1.08], "f4")
    tint = grey * .7 + .3 * np.clip(tint, .6, 1.35)
    alb = tone[:, None] * tint * (.72 + .40 * n1 + .22 * n2)[:, None]
    alb *= (1 - .55 * crack * rocky)[:, None]
    alb *= (1 - .72 * np.clip(heat * 1.4, 0, 1))[:, None]
    scorch = np.clip(H * 2.2, 0, 1) * (1 - heat)          # baked red-brown around the veins
    alb = alb * (1 - .5 * scorch[:, None]) + scorch[:, None] * np.array([.030, .010, .005], "f4")
    alb += (edge ** 2 * .035 * (.5 + n2))[:, None] * np.array([1, .97, .92], "f4")   # chipped, ashen edges
    h = (np.clip(rock, 0, 1.6) ** .6 * .017 + .0050 * n1 + .0030 * n2 + .0012 * n3
         - .0045 * crack * rocky - .012 * np.clip(H * 1.3, 0, 1) - .003 * edge)  # metres
    rough = np.where(cl > .5, .93, .66 + .22 * n1 - .20 * np.clip(rock, 0, 1) * n2)
    rough = np.clip(rough + .1 * crack, .35, 1)
    ao = np.clip(1 - .55 * crack - .35 * np.clip(H * 1.5, 0, 1) - .25 * edge, .25, 1) * np.clip(.55 + .9 * rock, 0, 1)

    # everything he wears, and his horns
    grain = noise(pts * [1, .12, 1], 420, 4)              # threads hang down
    for kind_, tone_, vary, base_rough in ((HORN, (.058, .054, .052), .7, .62), (STONE, (.066, .066, .070), .8, .72),
                                          (LEATHER, (.074, .043, .026), 1.1, .78), (CLOTH, (.112, .084, .058), .9, .95)):
        k = mat == kind_
        mix = (n1 * .5 + n2 * .3 + n3 * .2)[k] if kind_ != CLOTH else (n1 * .45 + grain * .55)[k]
        a_ = np.array(tone_, "f4") * (1 - vary * .5 + vary * mix * 1.1)[:, None]
        if kind_ == CLOTH:                                # centuries in the river, then his own fire
            q = pts[k]
            blot, tide, dust = noise(q, 16, 6), noise(q * [1, .5, 1], 40, 7), noise(q, 34, 8)
            rust = np.clip((blot - .42) * 3.2, 0, 1)[:, None]
            a_ = a_ * (1 - rust) + rust * np.array([.150, .062, .028], "f4") * (.55 + .8 * grain[k])[:, None]
            soak = np.clip((-.13 - q[:, 1]) / .16 + (tide - .5) * 1.5, 0, 1)[:, None]   # ink, drawn up from the hem
            a_ = a_ * (1 - .78 * soak) + soak * np.array([.010, .012, .016], "f4")
            ash = (np.clip((dust - .50) * 3.4, 0, 1) * np.clip(1 - 1.5 * dark[k], 0, 1) * (.35 + .65 * n2[k]))[:, None]
            a_ = a_ * (1 - .62 * ash) + ash * np.array([.110, .102, .092], "f4")        # and ash caught on the folds
            bare_ = np.clip((n1[k] * .6 + n2[k] * .4 - .60) * 7, 0, 1)[:, None]          # threadbare
            a_ = a_ * (1 + .55 * bare_ * (grain[k] > .5)[:, None]) * (1 - .30 * bare_)
            b_ = np.clip(burn[k] + (n2[k] - .5) * .5, 0, 1)[:, None]                     # singed: rust, then char
            a_ = a_ * (1 + 1.3 * np.clip(1 - np.abs(b_ - .30) / .30, 0, 1) * np.array([1, .42, .16], "f4")) * (1 - .90 * np.clip(b_ * 1.25, 0, 1) ** 2)
            heat[k] = np.clip((burn[k] - .80) / .20, 0, 1) * np.clip((n1[k] - .50) / .2, 0, 1) * .60
        alb[k] = a_ * (1 - .72 * dark[k])[:, None]
        h[k] = {CLOTH: .0050 * grain[k] + .0040 * n1[k] + .0022 * n2[k], LEATHER: .0040 * n1[k] + .0036 * n2[k] + .0014 * n3[k]}.get(
            kind_, .0060 * n1[k] + .0035 * n2[k] + .0014 * n3[k])
        rough[k] = np.clip(base_rough + .15 * (mix - .5), .3, 1)
        ao[k] = 1 - .65 * dark[k]

    near = ndimage.distance_transform_edt(~mask, return_distances=False, return_indices=True).astype(np.int32)

    def image(v):
        v = np.asarray(v, "f4")
        o = np.zeros((SIZE, SIZE) + v.shape[1:], "f4")
        o[mask] = v
        return o[near[0], near[1]]

    hm = image(h)
    hm = ndimage.gaussian_filter(hm, SIZE / 8192)
    # metres per texel along u and v, from the atlas itself
    gm = image(pts * rig.SCALE)
    du = np.linalg.norm(np.roll(gm, -1, 1) - gm, axis=2)
    mpt = float(np.median(du[mask & np.roll(mask, -1, 1)]))
    print("mm per texel", round(mpt * 1000, 2))
    gx = (np.roll(hm, -1, 1) - np.roll(hm, 1, 1)) / (2 * mpt)
    gy = (np.roll(hm, -1, 0) - np.roll(hm, 1, 0)) / (2 * mpt)
    seam = ndimage.binary_erosion(mask, iterations=1)
    gx, gy = np.where(seam, gx, 0), np.where(seam, gy, 0)
    nrm = np.stack([-gx, -gy, np.ones_like(gx)], -1)
    mag = np.linalg.norm(nrm[..., :2], axis=-1, keepdims=True)
    nrm[..., :2] *= np.minimum(1, 1.3 / np.maximum(mag, 1e-6))
    nrm /= np.linalg.norm(nrm, axis=-1, keepdims=True)

    def srgb(x):
        x = np.clip(x, 0, 1)
        return np.where(x < .0031308, 12.92 * x, 1.055 * x ** (1 / 2.4) - .055)

    def save(name, a, size=SIZE, q=93):
        im = Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype("u1"))
        if size != SIZE:
            im = im.resize((size, size), Image.BOX)
        im.save(OUT / f"{name}.jpg", quality=q, subsampling=0)

    save("albedo", srgb(image(alb)))
    save("normal", nrm * .5 + .5)
    save("orm", np.stack([image(ao), image(rough), np.zeros_like(hm)], -1), SIZE // 2)
    ht = image(heat)
    save("heat", np.stack([srgb(ht)] * 3, -1), SIZE // 2)


main()
