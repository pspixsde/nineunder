"""Offscreen preview for the clips: skins a mesh on the CPU and renders contact sheets.

preview.sheet(body, clip_result, out, ...) where body = (positions, colours, triangles, joints, weights).
"""
import numpy as np
import moderngl
from PIL import Image, ImageDraw

_VS = """#version 330
in vec3 p; in vec3 c; uniform mat4 m; out vec3 w; out vec3 k;
void main(){ w=p; k=c; gl_Position=m*vec4(p,1); }"""
_FS = """#version 330
in vec3 w; in vec3 k; uniform vec3 v; uniform vec3 r; out vec4 o;
void main(){ vec3 n=normalize(cross(dFdx(w),dFdy(w))); if(dot(n,v)<0) n=-n;
 vec3 l=normalize(v*.6+r*.8+vec3(0,1.1,0)); float d=max(dot(n,l),0.)*1.1+.22+.25*max(n.y,0.);
 float hot=clamp((k.r-k.b)*2.2-.35,0.,1.); vec3 q=k*mix(d*1.7,1.8,hot); o=vec4(pow(q,vec3(1/2.2)),1); }"""


class View:
    def __init__(self, w=300, h=380):
        self.ctx = moderngl.create_standalone_context()
        self.ctx.enable(moderngl.DEPTH_TEST)
        self.pr = self.ctx.program(vertex_shader=_VS, fragment_shader=_FS)
        self.w, self.h = w, h
        self.fb = self.ctx.framebuffer(self.ctx.renderbuffer((w, h), 4, samples=4),
                                       self.ctx.depth_renderbuffer((w, h), samples=4))
        self.out = self.ctx.framebuffer(self.ctx.renderbuffer((w, h), 4))
        self.key = None

    def mesh(self, P, C, I):
        self.vb = self.ctx.buffer(P.astype("f4").tobytes())
        cb, ib = self.ctx.buffer(C.astype("f4").tobytes()), self.ctx.buffer(I.astype("u4").tobytes())
        self.vao = self.ctx.vertex_array(self.pr, [(self.vb, "3f", "p"), (cb, "3f", "c")], ib)
        n = 24  # floor grid lines for judging foot contact
        g = []
        for a in np.linspace(-3, 3, n + 1):
            for q in ((a, -3, a + .012, 3), (-3, a, 3, a + .012)):
                x0, z0, x1, z1 = q
                g += [(x0, 0, z0), (x1, 0, z0), (x1, 0, z1), (x0, 0, z0), (x1, 0, z1), (x0, 0, z1)]
        g = np.array(g, "f4")
        self.grid = self.ctx.vertex_array(self.pr, [(self.ctx.buffer(g.tobytes()), "3f", "p"),
                                                    (self.ctx.buffer(np.full_like(g, .16).tobytes()), "3f", "c")])

    def shot(self, P, yaw, center=(0, 1.15, 0), height=3.0, pitch=8):
        t, e = np.radians(yaw), np.radians(pitch)
        v = np.array([np.sin(t) * np.cos(e), np.sin(e), np.cos(t) * np.cos(e)])
        r = np.array([np.cos(t), 0, -np.sin(t)])
        u = np.cross(v, r)
        s = 2 / height
        M = np.eye(4)
        M[0, :3], M[1, :3], M[2, :3] = r * s * self.h / self.w, u * s, -v * .1
        M[:3, 3] = -M[:3, :3] @ np.asarray(center, float)
        self.vb.write(P.astype("f4").tobytes())
        self.fb.use()
        self.fb.clear(.36, .38, .42, 1)
        self.pr["m"].write(M.T.astype("f4").tobytes())
        self.pr["v"], self.pr["r"] = tuple(v), tuple(r)
        self.vao.render()
        self.grid.render()
        self.ctx.copy_framebuffer(self.out, self.fb)
        return Image.frombytes("RGB", (self.w, self.h), self.out.read(components=3)).transpose(1)


def skin(P0, J, W, R, P, rest):
    """R (J,3,3), P (J,3): global pose."""
    T = P - np.einsum("jab,jb->ja", R, rest)
    out = np.zeros_like(P0)
    for k in range(J.shape[1]):
        j = J[:, k]
        out += W[:, k:k + 1] * (np.einsum("vab,vb->va", R[j], P0) + T[j])
    return out


def sheet(view, body, res, rest, out, n=10, yaws=(90, 180), fps=60, span=None, travel=0.0, **kw):
    P0, J, W = body
    _, _, R, P = res
    T = len(R)
    a, b = span or (0, T - 1)
    ims = []
    for y in yaws:
        for f in np.linspace(a, b, n).round().astype(int):
            im = view.shot(skin(P0, J, W, R[f], P[f], rest), y, **kw)
            ImageDraw.Draw(im).text((4, 4), f"{f / fps:.2f}", fill=(255, 255, 0))
            ims.append(im)
    w, h = ims[0].size
    o = Image.new("RGB", (w * n, h * len(yaws)))
    for i, im in enumerate(ims):
        o.paste(im, (i % n * w, i // n * h))
    o.save(out)
