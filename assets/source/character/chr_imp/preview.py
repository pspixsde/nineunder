"""Contact sheets of the Imp without the game: build/imp/mesh.npz and its textures, in any pose.

  python preview.py out.jpg                      the model from all sides, and close up
  python preview.py out.jpg CLIP [N] [yaw]       N frames of a clip
"""
import sys
from pathlib import Path

import moderngl
import numpy as np
from PIL import Image, ImageDraw

import imp_rig as rig

HERE = Path(__file__).resolve().parent
OUT = HERE.parents[3] / "build" / "imp"
VS = """#version 330
in vec3 p; in vec3 n; in vec4 t; in vec2 u; uniform mat4 m; out vec3 N; out vec4 T; out vec2 U; out vec3 P;
void main(){N=n;T=t;U=u;P=p;gl_Position=m*vec4(p,1);}"""
FS = """#version 330
in vec3 N; in vec4 T; in vec2 U; in vec3 P; uniform vec3 v; uniform vec3 r; uniform float ground;
uniform sampler2D A, B, C, E; out vec4 o;
vec3 lit(vec3 n, vec3 l, vec3 a, float rough, float sh){
  vec3 h=normalize(l+v); float al=rough*rough, nh=max(dot(n,h),0.), d=nh*nh*(al*al-1.)+1.;
  float s=al*al/(3.14159*d*d)*.25/max(.1,mix(max(dot(n,l),0.),1.,rough*.5));
  return (a/3.14159+vec3(.04)*s*sh)*max(dot(n,l),0.);}
void main(){
  if(ground>.5){float g=.10+.02*step(.5,fract(P.x*2.))+.02*step(.5,fract(P.z*2.));o=vec4(pow(vec3(g,g*1.02,g*1.08),vec3(1/2.2)),1);return;}
  vec3 n0=normalize(N),t=normalize(T.xyz-n0*dot(T.xyz,n0)),q=texture(B,U).xyz*2.-1.;
  vec3 n=normalize(t*q.x+cross(n0,t)*T.w*q.y+n0*q.z); vec3 a=pow(texture(A,U).rgb,vec3(2.2)); vec3 orm=texture(C,U).rgb;
  vec3 k=normalize(v*.5+r*.8+vec3(0,1.1,0)), b=normalize(-r-v*.2+vec3(0,.5,0));
  vec3 c=lit(n,k,a,orm.g,1.)*vec3(1.,.93,.84)*5.2+lit(n,b,a,orm.g,1.)*vec3(.6,.75,1.)*2.2;
  c+=a*mix(vec3(.10,.09,.09),vec3(.30,.32,.36),n.y*.5+.5)*orm.r; c+=pow(texture(E,U).rgb,vec3(2.2))*2.;
  c=c*(2.51*c+.03)/(c*(2.43*c+.59)+.14); o=vec4(pow(c,vec3(1/2.2)),1);}"""


class View:
    def __init__(self, w=520, h=900):
        m = np.load(OUT / "mesh.npz")
        self.P, self.N, self.T, self.J, self.W, self.I, self.UV = (m[k] for k in ("P", "N", "T", "J", "W", "I", "UV"))
        self.w, self.h = w, h
        c = self.ctx = moderngl.create_standalone_context()
        self.pr = c.program(vertex_shader=VS, fragment_shader=FS)
        for k, n in enumerate(("albedo", "normal", "orm", "emissive")):
            im = Image.open(OUT / f"{n}.jpg").convert("RGB")
            t = c.texture(im.size, 3, im.tobytes())
            t.build_mipmaps()
            t.anisotropy = 8
            t.use(k)
            setattr(self, n, t)
            self.pr["ABCE"[k]] = k
        self.vb = c.buffer(reserve=len(self.P) * 48, dynamic=True)
        self.va = c.vertex_array(self.pr, [(self.vb, "3f 3f 4f 2f", "p", "n", "t", "u")], c.buffer(self.I.astype("u4").tobytes()))
        g = np.array([[-3, 0, -3], [3, 0, -3], [3, 0, 3], [-3, 0, 3]], "f4")
        g = np.concatenate([g, np.tile([0, 1, 0, 1, 0, 0, 1, 0, 0], (4, 1))], 1).astype("f4")
        self.gd = c.vertex_array(self.pr, [(c.buffer(g.tobytes()), "3f 3f 4f 2f", "p", "n", "t", "u")], c.buffer(np.array([0, 1, 2, 0, 2, 3], "u4").tobytes()))
        self.fb = c.framebuffer(c.renderbuffer((w, h), 4, samples=8), c.depth_renderbuffer((w, h), samples=8))
        self.out = c.framebuffer(c.renderbuffer((w, h), 4))
        self.pose()

    def pose(self, R=None, X=None):
        """R (J,3,3), X (J,3): global rotations and positions of the joints; none: as sculpted."""
        P, N, T = self.P, self.N, self.T[:, :3]
        if R is not None:
            off = X - np.einsum("jab,jb->ja", R, rig.REST)
            M = np.einsum("vk,vkab->vab", self.W, R[self.J])
            P = np.einsum("vab,vb->va", M, P) + np.einsum("vk,vka->va", self.W, off[self.J])
            N, T = np.einsum("vab,vb->va", M, N), np.einsum("vab,vb->va", M, T)
        self.at = P
        self.vb.write(np.concatenate([P, N, T, self.T[:, 3:], self.UV], 1).astype("f4").tobytes())
        return P

    def shot(self, yaw=0, pitch=5, centre=(0, .93, 0), height=2.0, text=None):
        c = self.ctx
        c.enable(moderngl.DEPTH_TEST)
        t, e = np.radians(yaw), np.radians(pitch)
        v = np.array([np.sin(t) * np.cos(e), np.sin(e), np.cos(t) * np.cos(e)])
        r = np.array([np.cos(t), 0, -np.sin(t)])
        u, s = np.cross(v, r), 2 / height
        M = np.eye(4)
        M[0, :3], M[1, :3], M[2, :3] = r * s * self.h / self.w, u * s, -v * .15
        M[:3, 3] = -M[:3, :3] @ np.array(centre, float)
        self.fb.use()
        self.fb.clear(.16, .165, .18, 1)
        self.pr["m"].write(M.T.astype("f4").tobytes())
        self.pr["v"], self.pr["r"] = tuple(v), tuple(r)
        self.pr["ground"] = 1
        self.gd.render()
        self.pr["ground"] = 0
        self.va.render()
        c.copy_framebuffer(self.out, self.fb)
        im = Image.frombytes("RGB", (self.w, self.h), self.out.read(components=3)).transpose(1)
        if text:
            ImageDraw.Draw(im).text((6, 6), text, fill=(255, 255, 0))
        return im


def sheet(ims, cols):
    w, h = ims[0].size
    o = Image.new("RGB", (w * cols, h * -(-len(ims) // cols)))
    for i, im in enumerate(ims):
        o.paste(im, (i % cols * w, i // cols * h))
    return o


def main():
    out = Path(sys.argv[1])
    if len(sys.argv) == 2:
        v = View()
        sheet([v.shot(yaw) for yaw in (0, 40, 90, 180)], 4).save(out, quality=92)
        v = View(640, 640)
        near = [((0, 1.64, .1), .42, 0), ((0, 1.62, .1), .42, 40), ((0, 1.62, .1), .42, 90), ((0, 1.25, 0), .7, 15), ((0, 1.2, 0), .7, 190), ((.45, .82, .06), .42, 60)]
        sheet([v.shot(yaw, 3, c, h) for c, h, yaw in near], 3).save(out.with_name(out.stem + "_near.jpg"), quality=92)
        return
    import imp_clips
    import imp_solver
    ch, n = imp_clips.CLIPS[sys.argv[2]]()
    _, _, R, X = imp_solver.solve(ch, n)
    count = int(sys.argv[3]) if len(sys.argv) > 3 else 8
    yaws = [float(a) for a in sys.argv[4].split(",")] if len(sys.argv) > 4 else [90, 25]
    v = View(330, 420)
    ims = []
    for yaw in yaws:
        for f in np.linspace(0, n - 1, count).round().astype(int):
            v.pose(R[f], X[f])
            ims.append(v.shot(yaw, 6, (0, .9, X[f][1][2] * .8), 2.1, f"{sys.argv[2]} {f / imp_clips.FPS:.2f}"))
    sheet(ims, count).save(out, quality=88)


if __name__ == "__main__":
    main()
