"""Step 2: unwraps the body and paints it: build/sludge/mesh.npz and albedo / normal / orm.jpg.

Every texel asks the distance field itself for its shape, its light and dark and its colour. The game's plain material
reads metallic as "how much it shines", so everything wet has some.
  python bake.py [texture size]
"""
import sys
import time

import moderngl
import numpy as np
import xatlas
from PIL import Image
from scipy import ndimage

from field import OUT, Field
from pieces import BODY, SLIME, TOOTH

SIZE = int(sys.argv[1]) if len(sys.argv) > 1 else 2048


def smooth_normals(P, I):
    f = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]])
    n = np.zeros_like(P)
    for k in range(3):
        np.add.at(n, I[:, k], f)
    return n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-14)


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=1, keepdims=True), 1e-9)


def main():
    t0 = time.time()
    b = np.load(OUT / "body.npz")
    P, I, kind, along, J, W = (b[k] for k in ("P", "I", "kind", "along", "J", "W"))
    N = smooth_normals(P, I)
    big = np.where(kind == TOOTH, 1.25, np.where(kind == SLIME, .6, 1.0))[:, None]
    face = 1 + .30 * np.exp(-(((P - [-.03, 1.47, .75]) / [.55, .5, .45]) ** 2).sum(1))[:, None] * (kind == BODY)[:, None]   # its maw is looked at most
    atlas = xatlas.Atlas()
    atlas.add_mesh((P * big * face).astype("f4"), I.astype("u4"))
    co, po = xatlas.ChartOptions(), xatlas.PackOptions()
    co.max_cost, co.normal_deviation_weight = 10.0, .8
    po.resolution, po.padding, po.bilinear = SIZE, max(2, SIZE // 700), True
    atlas.generate(co, po)
    vmap, F, UV = atlas[0]
    print("charts", atlas.chart_count, "atlas", atlas.width, atlas.height, "use", round(float(atlas.utilization), 3), round(time.time() - t0, 1), "s", flush=True)
    UV = UV * np.array([atlas.width, atlas.height]) / max(atlas.width, atlas.height)
    F = F.astype(np.int64)
    X, Nn = P[vmap], N[vmap]
    d1, d2 = X[F[:, 1]] - X[F[:, 0]], X[F[:, 2]] - X[F[:, 0]]
    q1, q2 = UV[F[:, 1]] - UV[F[:, 0]], UV[F[:, 2]] - UV[F[:, 0]]
    det = q1[:, 0] * q2[:, 1] - q1[:, 1] * q2[:, 0]
    sg = np.sign(det) + (det == 0)
    tu, tv = (d1 * q2[:, 1:] - d2 * q1[:, 1:]) * sg[:, None], (d2 * q1[:, :1] - d1 * q2[:, :1]) * sg[:, None]
    T, B = np.zeros_like(X), np.zeros_like(X)
    for k in range(3):
        np.add.at(T, F[:, k], tu)
        np.add.at(B, F[:, k], tv)
    T -= Nn * (T * Nn).sum(1, keepdims=True)
    bad = np.linalg.norm(T, axis=1) < 1e-12
    T[bad] = np.cross(Nn[bad], np.where(np.abs(Nn[bad][:, 1:2]) < .9, [0.0, 1, 0], [1.0, 0, 0]))
    T = unit(T)
    hand = np.where((np.cross(Nn, T) * B).sum(1) < 0, -1.0, 1.0)
    np.savez(OUT / "mesh.npz", P=X, N=Nn, T=np.c_[T, hand], UV=UV, C=np.ones((len(X), 4)), J=J[vmap], W=W[vmap], I=F)
    print("final verts", len(X), "tris", len(F), flush=True)

    # ---- every texel: where on the body it lies
    f = Field()
    f.lumps = np.load(OUT / "lumps.npy")
    ctx = f.ctx
    pr = ctx.program(
        vertex_shader="#version 330\nin vec2 u;in vec4 a;in vec4 b;in vec4 c;out vec4 A;out vec4 B;out vec4 C;void main(){A=a;B=b;C=c;gl_Position=vec4(u*2-1,0,1);}",
        fragment_shader="#version 330\nin vec4 A;in vec4 B;in vec4 C;layout(location=0) out vec4 a;layout(location=1) out vec4 b;layout(location=2) out vec4 c;void main(){a=A;b=B;c=C;}")
    v = F.ravel()
    data = np.concatenate([UV[v], X[v], kind[vmap][v][:, None] + 1, Nn[v], along[vmap][v][:, None], T[v], hand[v][:, None]], 1)
    vao = ctx.vertex_array(pr, [(ctx.buffer(data.astype("f4").tobytes()), "2f 4f 4f 4f", "u", "a", "b", "c")])
    tex = [ctx.texture((SIZE, SIZE), 4, dtype="f4") for _ in range(3)]
    fb = ctx.framebuffer(tex)
    fb.use()
    fb.clear()
    ctx.disable(moderngl.DEPTH_TEST)
    vao.render()
    G = [np.frombuffer(t.read(), "f4").reshape(SIZE, SIZE, 4) for t in tex]
    mask = G[0][..., 3] > .5
    g0, g1, g2 = (a[mask] for a in G)
    pts, k, n, u, t, hs = g0[:, :3], np.round(g0[:, 3]) - 1, unit(g1[:, :3]), g1[:, 3], unit(g2[:, :3]), g2[:, 3]
    print("texels", mask.mean().round(3), flush=True)

    q = np.c_[n, k]
    flesh = f.at(pts, "vec3 at=p,n=normalize(q.xyz);if(q.w<.5){for(int i=0;i<4;++i){vec3 g=slope(p,.003);p-=g*clamp(map(p),-.012,.012)*.8;}if(length(p-at)>.03)p=at;"
                 "n=slope(p,.0014);if(dot(n,q.xyz)<.05)n=normalize(n+q.xyz*(.3-dot(n,q.xyz)));Paint c=paintFlesh(p,n,flesh(p));o1=vec4(c.color,c.rough);o2=vec4(c.shine,0,0,0);}"
                 "o0=vec4(n,0);o3=vec4(p,0);", 4, extra=q)
    piece = f.at(pts, "vec3 n=normalize(q.xyz);vec3 g=vec3(noise(p*150.+.3)-.5,noise(p*150.+9.)-.5,noise(p*150.+23.)-.5)*(q.w>4.5?.12:.42);n=normalize(n+g);"
                 "Paint c=paintPiece(p,n,q.w,0.);o0=vec4(n,0);", extra=q)
    paint = f.at(pts, "Paint c=paintPiece(p,vec3(0,q.z,0),q.x,q.y);o0=vec4(c.color,c.rough);o1=vec4(c.shine);", 2, extra=np.c_[k, u, n[:, 1]])
    hard = (k > .5)[:, None]
    nh = np.where(hard, piece[:, :3], flesh[0][:, :3])
    colour = np.where(hard, paint[0], flesh[1])
    shine = np.where(hard[:, 0], paint[1][:, 0], flesh[2][:, 0])
    at = np.where(hard, pts, flesh[3][:, :3])
    sky = f.at(at, "o0=vec4(air(p,q.xyz));", extra=n, plain=True)[:, 0]
    ao = np.clip(.22 + .98 * sky, 0, 1)
    ao = np.where(k == SLIME, np.maximum(ao, .75), ao)
    alb = colour[:, :3] * (.62 + .38 * np.clip(sky * 1.5, 0, 1))[:, None]
    print("painted", round(time.time() - t0, 1), "s", flush=True)

    near = ndimage.distance_transform_edt(~mask, return_distances=False, return_indices=True).astype(np.int32)

    def image(a):
        a = np.asarray(a, "f4")
        o = np.zeros((SIZE, SIZE) + a.shape[1:], "f4")
        o[mask] = a
        return o[near[0], near[1]]

    bt = np.cross(n, t) * hs[:, None]
    nh = unit(nh)
    tn = unit(np.stack([(nh * t).sum(1), (nh * bt).sum(1), np.maximum((nh * n).sum(1), .22)], 1))

    def save(name, a, size=SIZE, q_=93):
        im = Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype("u1"))
        if size != SIZE:
            im = im.resize((size, size), Image.BOX)
        im.save(OUT / f"{name}.jpg", quality=q_, subsampling=0)

    save("albedo", image(alb))
    save("normal", image(tn) * .5 + .5)
    save("orm", np.stack([image(ao), image(colour[:, 3]), image(shine)], -1), SIZE // 2)
    print("done", round(time.time() - t0, 1), "s")


main()
