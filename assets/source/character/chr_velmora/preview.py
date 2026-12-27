"""Looks at her without the game, shaded as the game shades her. The little man is Scoriath's height.

  python preview.py out.jpg                              the bind pose from all sides
  python preview.py out.jpg slam_l_windup,idle 8 35,90    clips as strips of frames, one row per angle
  python preview.py out.gif idle 0 35                     a clip as a film (jpg strip when count > 0)
"""
import sys

import moderngl
import numpy as np
from PIL import Image, ImageDraw

import gpu
import rig
from build_body import OUT, SHEETS

VS = """#version 430
in vec3 p;in vec3 n;in vec4 t;in vec2 u;in vec3 c;in vec4 j;in vec4 w;
layout(std430,binding=0) readonly buffer Bones{mat4 bones[];};
uniform mat4 M;out vec3 P;out vec3 N;out vec4 T;out vec2 U;out vec3 K;
void main(){mat4 S=bones[int(j.x)]*w.x+bones[int(j.y)]*w.y+bones[int(j.z)]*w.z+bones[int(j.w)]*w.w;
vec4 q=S*vec4(p,1);P=q.xyz;N=mat3(S)*n;T=vec4(mat3(S)*t.xyz,t.w);U=u;K=c;gl_Position=M*q;}"""
FS = """#version 430
in vec3 P;in vec3 N;in vec4 T;in vec2 U;in vec3 K;uniform vec3 eye;uniform sampler2D A,B,O,E;uniform float boost;uniform sampler2DShadow Z;uniform mat4 SM;uniform int flat_;out vec4 o;
vec3 lin(vec3 c){return pow(c,vec3(2.2));}
void main(){vec3 n=normalize(N);vec3 t=normalize(T.xyz-n*dot(n,T.xyz));vec3 b=cross(n,t)*T.w;vec3 m=texture(B,U).xyz*2-1;
vec3 V=normalize(eye-P);vec3 g=n;n=normalize(t*m.x+b*m.y+n*m.z);vec3 alb=lin(texture(A,U).rgb)*K;vec3 r=texture(O,U).rgb;if(flat_==1){alb=vec3(.55);n=g;}
float pw=mix(8.,64.,1.-r.g),sc=mix(.04,.35,r.b);vec3 c=mix(vec3(.10,.085,.08),vec3(.30,.31,.34),n.y*.5+.5)*alb*r.r*1.15;
vec4 q=SM*vec4(P+g*.05,1);float lit=0.;for(int i=-1;i<2;i++)for(int k=-1;k<2;k++)lit+=texture(Z,vec3(q.xy*.5+.5+vec2(i,k)/2048.,q.z*.5+.5-.0015))/9.;
vec3 L=normalize(vec3(.45,.75,.55));float d=dot(n,L);c+=vec3(1.5,1.4,1.3)*lit*(clamp((d+.15)/1.15,0,1)*alb+pow(max(dot(n,normalize(L+V)),0),pw)*sc*step(0,d));
L=normalize(vec3(-.8,.25,.1));d=dot(n,L);c+=vec3(.42,.55,.75)*.55*(clamp((d+.25)/1.25,0,1)*alb+pow(max(dot(n,normalize(L+V)),0),pw)*sc*step(0,d));
c+=vec3(.55,.62,.7)*.10*pow(1-clamp(dot(n,V),0,1),3.);c+=lin(texture(E,U).rgb)*boost;c=c/(1+c*.35);o=vec4(pow(c,vec3(1/2.2)),1);}"""
MAN = 3.0                                                  # metres; the men of this game are that tall


def _box(lo, hi):
    lo, hi = np.array(lo, float), np.array(hi, float)
    c = np.array([[(hi if k >> a & 1 else lo)[a] for a in range(3)] for k in range(8)])
    f = [(0, 2, 3, 1), (4, 5, 7, 6), (0, 1, 5, 4), (2, 6, 7, 3), (0, 4, 6, 2), (1, 3, 7, 5)]
    return np.concatenate([c[[q[0], q[1], q[2], q[0], q[2], q[3]]] for q in f])


class Stage:
    def __init__(self, w, h, flat=False, wall=True):
        q = np.load(OUT / "mesh.npz")
        self.size, self.flat = (w, h), flat
        c = self.ctx = gpu.context()
        self.pr = c.program(vertex_shader=VS, fragment_shader=FS)
        self.dark = c.program(vertex_shader=VS, fragment_shader="#version 430\nvoid main(){}")
        v = np.concatenate([q["P"], q["N"], q["T"], q["UV"], q["C"][:, :3], q["J"], q["W"]], 1).astype("f4")
        buf = c.buffer(v.tobytes())
        at = [(buf, "3f 3f 4f 2f 3f 4f 4f", "p", "n", "t", "u", "c", "j", "w")]
        self.parts = [(k, c.vertex_array(self.pr, at, c.buffer(q["I"][q["sheet"] == k].astype("u4").tobytes()))) for k in range(4) if wall or k != 2]
        self.all = c.vertex_array(self.dark, [(buf, "3f 48x 4f 4f", "p", "j", "w")], c.buffer(q["I"].astype("u4").tobytes()))
        g = np.array([[-24, 0, -1], [24, 0, -1], [24, 0, 34], [-24, 0, 34]], "f4")[[0, 2, 1, 0, 3, 2]]
        self.floor = c.program(vertex_shader="#version 430\nin vec3 p;uniform mat4 M;uniform vec3 at;out vec3 P;void main(){P=p+at;gl_Position=M*vec4(P,1);}",
                               fragment_shader="#version 430\nin vec3 P;uniform sampler2DShadow Z;uniform mat4 SM;uniform vec4 tint;out vec4 o;void main(){vec2 f=abs(fract(P.xz*.5)-.5);"
                               "float l=smoothstep(.485,.495,max(f.x,f.y));vec4 q=SM*vec4(P,1);float s=0.;for(int i=-1;i<2;i++)for(int k=-1;k<2;k++)s+=texture(Z,vec3(q.xy*.5+.5+vec2(i,k)/2048.,q.z*.5+.5-.001))/9.;"
                               "vec3 c=mix(vec3(.30,.27,.25),vec3(.19,.17,.16),l)*(.35+.65*s);o=vec4(mix(c,tint.rgb,tint.a),1);}")
        self.ground = c.vertex_array(self.floor, [(c.buffer(g.tobytes()), "3f", "p")])
        k = MAN / 3
        man = np.concatenate([_box((-.30 * k, 0, -.16), (-.06, 1.45 * k, .16)), _box((.06, 0, -.16), (.30 * k, 1.45 * k, .16)), _box((-.42 * k, 1.45 * k, -.22), (.42 * k, 2.5 * k, .22)), _box((-.17, 2.55 * k, -.17), (.17, 3.0 * k, .17))])
        self.man = c.vertex_array(self.floor, [(c.buffer(man.astype("f4").tobytes()), "3f", "p")])
        for i, k in enumerate(f"{s}_{m}" for s in SHEETS for m in ("albedo", "normal", "orm")):
            self._map(k, i)
        self._map("eyes_emissive", 12)
        c.texture((1, 1), 3, bytes(3)).use(13)
        self.z = c.depth_texture((2048, 2048))
        self.z.compare_func = "<="
        self.zb = c.framebuffer(depth_attachment=self.z)
        self.bones = c.buffer(reserve=len(rig.NAMES) * 64)
        self.fb = c.framebuffer(c.renderbuffer((w, h), 4, samples=8), c.depth_renderbuffer((w, h), samples=8))
        self.out = c.framebuffer(c.renderbuffer((w, h), 4))

    def _map(self, k, i):
        im = Image.open(OUT / f"{k}.jpg").convert("RGB")
        t = self.ctx.texture(im.size, 3, im.tobytes())
        t.build_mipmaps()
        t.anisotropy = 8
        t.use(i)

    def shot(self, pose, yaw, pitch=8, dist=34.0, look=(0, 6.3, 6.5), fov=34, boost=1.8, man=(0, 17)):
        """yaw 0: from in front; 90: from her left. pose: turns, places and sizes of the joints."""
        R, X, S = pose
        B = np.tile(np.eye(4), (len(R), 1, 1))
        B[:, :3, :3] = R * S[:, None, None]
        B[:, :3, 3] = X - np.einsum("jab,jb->ja", B[:, :3, :3], rig.REST)
        self.bones.write(np.swapaxes(B, 1, 2).astype("f4").tobytes())
        self.bones.bind_to_storage_buffer(0)
        c = self.ctx
        c.enable(moderngl.DEPTH_TEST | moderngl.CULL_FACE)
        L = np.array([.45, .75, .55])
        L /= np.linalg.norm(L)
        s = np.cross([0, 1, 0], L)
        s /= np.linalg.norm(s)
        SM = np.eye(4)
        SM[:3, :3] = np.stack([s / 19, np.cross(L, s) / 19, -L / 40])
        SM[:3, 3] = -SM[:3, :3] @ np.array([0, 6, 8.0])
        self.zb.use()
        self.zb.clear(depth=1.0)
        self.dark["M"].write(SM.T.astype("f4").tobytes())
        self.all.render()
        y, p = np.radians(yaw), np.radians(pitch)
        d = np.array([np.sin(y) * np.cos(p), np.sin(p), np.cos(y) * np.cos(p)])
        eye = np.asarray(look, float) + d * dist
        s = np.cross([0, 1, 0], d)
        s /= np.linalg.norm(s)
        V = np.eye(4)
        V[:3, :3] = np.stack([s, np.cross(d, s), d])
        V[:3, 3] = -V[:3, :3] @ eye
        f, a, n, z = 1 / np.tan(np.radians(fov) / 2), self.size[0] / self.size[1], .3, 140
        M = np.array([[f / a, 0, 0, 0], [0, f, 0, 0], [0, 0, (z + n) / (n - z), 2 * z * n / (n - z)], [0, 0, -1, 0]]) @ V
        self.fb.use()
        self.fb.clear(.17, .15, .145, 1)
        self.z.use(15)
        for pr in (self.floor, self.pr):
            pr["M"].write(M.T.astype("f4").tobytes())
            pr["SM"].write(SM.T.astype("f4").tobytes())
            pr["Z"] = 15
        self.floor["at"], self.floor["tint"] = (0, 0, 0), (0, 0, 0, 0)
        self.ground.render()
        if man is not None:
            self.floor["at"], self.floor["tint"] = (man[0], 0, man[1]), (.75, .25, .12, .8)
            self.man.render()
        self.pr["eye"], self.pr["boost"], self.pr["flat_"] = tuple(eye), boost, int(self.flat)
        for k, va in self.parts:
            self.pr["A"], self.pr["B"], self.pr["O"], self.pr["E"] = 3 * k, 3 * k + 1, 3 * k + 2, 12 if k == 3 else 13
            va.render()
        c.copy_framebuffer(self.out, self.fb)
        c.disable(moderngl.DEPTH_TEST | moderngl.CULL_FACE)
        return Image.frombytes("RGB", self.size, self.out.read(components=3)).transpose(1)


def sheet(ims, cols):
    w, h = ims[0].size
    o = Image.new("RGB", (w * cols, h * -(-len(ims) // cols)))
    for i, im in enumerate(ims):
        o.paste(im, (i % cols * w, i // cols * h))
    return o


def rest():
    import solver
    return tuple(a[0] for a in solver.solve({}))


def main():
    out = sys.argv[1]
    if len(sys.argv) < 3:
        s = Stage(960, 860)
        p = rest()
        return sheet([s.shot(p, 0, 4), s.shot(p, 90, 4), s.shot(p, 35, 10), s.shot(p, -28, 2, 15, (0, 9.6, 9), 40), s.shot(p, 8, -4, 9, (0, 10, 10.5), 40), s.shot(p, 120, 25)], 3).save(out, quality=92)
    import clips
    count, yaws = int(sys.argv[3]), [float(y) for y in sys.argv[4].split(",")]
    if out.endswith(".gif"):
        s = Stage(560, 470)
        ims = [s.shot(tuple(a[f] for a in P), y, dist=43, look=(0, 7.6, 7.5)) for name in sys.argv[2].split(",") for P in [clips.solved(name)] for y in yaws for f in range(0, len(P[0]), 3)]
        return ims[0].save(out, save_all=True, append_images=ims[1:], duration=50, loop=0)
    s, ims = Stage(480, 420), []
    for name in sys.argv[2].split(","):
        P = clips.solved(name)
        last = len(P[0]) - 1 if name not in clips.LOOPS else (len(P[0]) - 1) * (count - 1) / count
        for y in yaws:
            for f in np.round(np.linspace(0, last, count)).astype(int):
                im = s.shot(tuple(a[f] for a in P), y, dist=43, look=(0, 7.6, 7.5))
                ImageDraw.Draw(im).text((6, 6), f"{name} {f / clips.FPS:.2f}", fill=(255, 235, 120))
                ims.append(im)
    sheet(ims, count).save(out, quality=90)


if __name__ == "__main__":
    main()
