"""Looks at the Warden without the game, shaded as the game shades him.

  python preview.py out.jpg                                   the bind pose from all sides
  python preview.py out.jpg walk,chop 8 35,90 [nohang]         clips as strips of frames, one row per angle
"""
import sys

import moderngl
import numpy as np
from PIL import Image, ImageDraw

import clips
import rig
import solver
from build_body import OUT

VS = """#version 330
in vec3 p;in vec3 n;in vec4 t;in vec2 u;in vec3 c;in vec4 j;in vec4 w;
uniform mat4 M;uniform mat4 bones[128];out vec3 P;out vec3 N;out vec4 T;out vec2 U;out vec3 K;
void main(){mat4 S=bones[int(j.x)]*w.x+bones[int(j.y)]*w.y+bones[int(j.z)]*w.z+bones[int(j.w)]*w.w;
vec4 q=S*vec4(p,1);P=q.xyz;N=mat3(S)*n;T=vec4(mat3(S)*t.xyz,t.w);U=u;K=c;gl_Position=M*q;}"""
FS = """#version 330
in vec3 P;in vec3 N;in vec4 T;in vec2 U;in vec3 K;uniform vec3 eye;uniform vec3 lamp;uniform vec3 side;uniform sampler2D A,B,O,E;uniform float boost;out vec4 o;
vec3 lin(vec3 c){return pow(c,vec3(2.2));}
void main(){vec3 n=normalize(N);vec3 t=normalize(T.xyz-n*dot(n,T.xyz));vec3 b=cross(n,t)*T.w;vec3 m=texture(B,U).xyz*2-1;
n=normalize(t*m.x+b*m.y+n*m.z);vec3 alb=lin(texture(A,U).rgb)*K;vec3 r=texture(O,U).rgb;vec3 V=normalize(eye-P);
float pw=mix(8.,64.,1.-r.g),sc=mix(.04,.35,r.b);vec3 c=mix(vec3(.10,.085,.08),vec3(.30,.31,.34),n.y*.5+.5)*alb*r.r;
vec3 L=normalize(vec3(.55*side.x,.75,.45));float d=dot(n,L);c+=vec3(1.5,1.4,1.3)*(clamp((d+.25)/1.25,0,1)*alb+pow(max(dot(n,normalize(L+V)),0),pw)*sc*step(0,d));
L=normalize(vec3(-.8*side.x,.2,-.5));d=dot(n,L);c+=vec3(1.1,.42,.16)*.8*(clamp((d+.25)/1.25,0,1)*alb+pow(max(dot(n,normalize(L+V)),0),pw)*sc*step(0,d));
vec3 q=lamp-P;float f=.55/(dot(q,q)+.12)*smoothstep(2.6,.4,length(q));L=normalize(q);d=dot(n,L);c+=vec3(1.0,.50,.16)*f*(max(d,0)*alb+pow(max(dot(n,normalize(L+V)),0),pw)*sc*step(0,d));
c+=vec3(.55,.62,.7)*.28*pow(1-clamp(dot(n,V),0,1),3.)*.5;c+=lin(texture(E,U).rgb)*boost;c=c/(1+c*.35);o=vec4(pow(c,vec3(1/2.2)),1);}"""


class Stage:
    """mesh: arrays as bake.py leaves them. side -1: lights from the other side, for the twin."""

    def __init__(self, w, h, mesh=None, side=1):
        q = dict(np.load(OUT / "mesh.npz")) if mesh is None else mesh
        self.size, self.side = (w, h), side
        self.ctx = moderngl.create_standalone_context()
        self.ctx.enable(moderngl.DEPTH_TEST | moderngl.CULL_FACE)
        self.pr = self.ctx.program(vertex_shader=VS, fragment_shader=FS)
        v = np.concatenate([q["P"], q["N"], q["T"], q["UV"], q["C"][:, :3], q["J"], q["W"]], 1).astype("f4")
        buf = self.ctx.buffer(v.tobytes())
        self.parts = [(self.ctx.vertex_array(self.pr, [(buf, "3f 3f 4f 2f 3f 4f 4f", "p", "n", "t", "u", "c", "j", "w")], self.ctx.buffer(q["I"][k].astype("u4").tobytes())), a)
                      for k, a in ((q["sheet"] == 0, 0), (q["sheet"] == 1, 3), (q["sheet"] == 2, 7))]
        g = np.array([[-9, 0, -9], [9, 0, -9], [9, 0, 9], [-9, 0, 9]], "f4")
        self.floor = self.ctx.program(vertex_shader="#version 330\nin vec3 p;uniform mat4 M;out vec3 P;void main(){P=p;gl_Position=M*vec4(p,1);}",
                                      fragment_shader="#version 330\nin vec3 P;uniform float slide;out vec4 o;void main(){vec2 q=vec2(P.x,P.z+slide);vec2 f=abs(fract(q*1.)-.5);"
                                                      "float l=smoothstep(.48,.49,max(f.x,f.y));o=vec4(mix(vec3(.21,.19,.18),vec3(.12,.10,.10),l),1);}")
        self.ground = self.ctx.vertex_array(self.floor, [(self.ctx.buffer(g.tobytes()), "3f", "p")], self.ctx.buffer(np.array([0, 2, 1, 0, 3, 2], "u4").tobytes()))
        for i, k in enumerate(("plate_albedo", "plate_normal", "plate_orm", "gear_albedo", "gear_normal", "gear_orm", "gear_emissive", "mail_albedo", "mail_normal", "mail_orm")):
            im = Image.open(OUT / f"{k}.jpg").convert("RGB")
            t = self.ctx.texture(im.size, 3, im.tobytes())
            t.build_mipmaps()
            t.anisotropy = 8
            t.use(i)
        self.ctx.texture((1, 1), 3, bytes(3)).use(10)
        self.fb = self.ctx.framebuffer(self.ctx.renderbuffer((w, h), 4, samples=8), self.ctx.depth_renderbuffer((w, h), samples=8))
        self.out = self.ctx.framebuffer(self.ctx.renderbuffer((w, h), 4))

    def shot(self, R, X, yaw, pitch=8, dist=8.0, look=(0, 1.5, 0.1), fov=30, boost=1.6, slide=0.0, rest=None, lit=1.0):
        """yaw 0: from in front; 90: from his left."""
        rest = rig.REST if rest is None else rest
        B = np.tile(np.eye(4), (128, 1, 1))
        B[:len(R), :3, :3] = R
        B[:len(R), :3, 3] = X - np.einsum("jab,jb->ja", R, rest)
        y, p = np.radians(yaw), np.radians(pitch)
        d = np.array([np.sin(y) * np.cos(p), np.sin(p), np.cos(y) * np.cos(p)])
        eye = np.asarray(look, float) + d * dist
        s = np.cross([0, 1, 0], d)
        s /= np.linalg.norm(s)
        V = np.eye(4)
        V[:3, :3] = np.stack([s, np.cross(d, s), d])
        V[:3, 3] = -V[:3, :3] @ eye
        f, a, n, z = 1 / np.tan(np.radians(fov) / 2), self.size[0] / self.size[1], .05, 60
        M = np.array([[f / a, 0, 0, 0], [0, f, 0, 0], [0, 0, (z + n) / (n - z), 2 * z * n / (n - z)], [0, 0, -1, 0]]) @ V
        self.fb.use()
        self.fb.clear(.17, .15, .145, 1)
        self.floor["M"].write(M.T.astype("f4").tobytes())
        self.floor["slide"] = float(slide)
        self.ground.render()
        self.pr["M"].write(M.T.astype("f4").tobytes())
        self.pr["bones"].write(np.swapaxes(B, 1, 2).astype("f4").tobytes())
        L = rig.INDEX["lantern"]
        self.pr["lamp"] = tuple(X[L] + R[L] @ np.array([0, -.33, 0]) + (0 if lit else 99))
        self.pr["eye"], self.pr["boost"], self.pr["side"] = tuple(eye), boost, (self.side, 1, 1)
        for va, a in self.parts:
            self.pr["A"], self.pr["B"], self.pr["O"], self.pr["E"] = a, a + 1, a + 2, 6 if a == 3 else 10
            va.render()
        self.ctx.copy_framebuffer(self.out, self.fb)
        return Image.frombytes("RGB", self.size, self.out.read(components=3)).transpose(1)


def sheet(ims, cols):
    w, h = ims[0].size
    o = Image.new("RGB", (w * cols, h * -(-len(ims) // cols)))
    for i, im in enumerate(ims):
        o.paste(im, (i % cols * w, i // cols * h))
    return o


def strip(name, count, yaws, stage, hang=True):
    if hang:
        R, X = clips.solved(name)
    else:
        R, X = solver.solve(*clips.CLIPS[name]())
    n = len(R)
    last = n - 1 if name not in clips.LOOPS else (n - 1) * (count - 1) / count
    ims = []
    for y in yaws:
        for f in np.round(np.linspace(0, last, count)).astype(int):
            im = stage.shot(R[f], X[f], y, slide=clips.SPEED.get(name, 0) * f / clips.FPS)
            ImageDraw.Draw(im).text((6, 6), f"{name} {f / clips.FPS:.2f}", fill=(255, 235, 120))
            ims.append(im)
    return ims


if __name__ == "__main__":
    out = sys.argv[1]
    if len(sys.argv) < 3:
        s = Stage(760, 900)
        R, X = np.tile(np.eye(3), (len(rig.NAMES), 1, 1)), rig.REST
        sheet([s.shot(R, X, 0, 3, 6.4), s.shot(R, X, 90, 3, 6.4), s.shot(R, X, 180, 5, 6.4), s.shot(R, X, -35, 8, 6.4), s.shot(R, X, 12, 2, 2.0, (0, 2.6, .1)), s.shot(R, X, 38, 6, 3.4, (.1, 2.3, .1)), s.shot(R, X, 10, 0, 3.4, (0, 1.2, .1)),
               s.shot(R, X, -140, 10, 3.6, (0, 2.1, 0))], 4).save(out, quality=92)
    else:
        count, yaws = int(sys.argv[3]), [float(y) for y in sys.argv[4].split(",")]
        s = Stage(380, 440)
        ims = [im for name in sys.argv[2].split(",") for im in strip(name, count, yaws, s, "nohang" not in sys.argv)]
        sheet(ims, count).save(out, quality=90)
