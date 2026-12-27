"""Looks at the walking sludge without the game, shaded as the game shades it.

  python preview.py out.jpg                      in its bind pose beside the sheet's views
  python preview.py out.jpg walk [count]         a clip as a strip of frames, from its left and from in front
Clips that cling are drawn hanging from a ceiling.
"""
import sys

import moderngl
import numpy as np
from PIL import Image

import rig
import solver
from field import OUT, camera, sheet

VS = """#version 330
in vec3 p;in vec3 n;in vec4 t;in vec2 u;in vec4 j;in vec4 w;
uniform mat4 M;uniform mat4 bones[128];out vec3 P;out vec3 N;out vec4 T;out vec2 U;
void main(){mat4 S=bones[int(j.x)]*w.x+bones[int(j.y)]*w.y+bones[int(j.z)]*w.z+bones[int(j.w)]*w.w;
vec4 q=S*vec4(p,1);P=q.xyz;N=mat3(S)*n;T=vec4(mat3(S)*t.xyz,t.w);U=u;gl_Position=M*q;}"""
FS = """#version 330
in vec3 P;in vec3 N;in vec4 T;in vec2 U;uniform vec3 eye;uniform sampler2D A,B,O;out vec4 o;
vec3 lin(vec3 c){return pow(c,vec3(2.2));}
void main(){vec3 n=normalize(N);vec3 t=normalize(T.xyz-n*dot(n,T.xyz));vec3 b=cross(n,t)*T.w;vec3 m=texture(B,U).xyz*2-1;
n=normalize(t*m.x+b*m.y+n*m.z);vec3 alb=lin(texture(A,U).rgb);vec3 r=texture(O,U).rgb;vec3 V=normalize(eye-P);
float pw=mix(8.,64.,1.-r.g),sc=mix(.04,.35,r.b);vec3 c=mix(vec3(.12,.105,.10),vec3(.34,.35,.38),n.y*.5+.5)*alb*r.r;
vec3 L=normalize(vec3(.45,.80,.55));float d=dot(n,L);float s=mix(1.,r.r,.6);c+=s*vec3(1.6,1.52,1.42)*(clamp((d+.25)/1.25,0,1)*alb+pow(max(dot(n,normalize(L+V)),0),pw)*sc*step(0,d));
L=normalize(vec3(-.8,.2,-.5));d=dot(n,L);c+=s*vec3(1.0,.55,.28)*.7*(clamp((d+.25)/1.25,0,1)*alb+pow(max(dot(n,normalize(L+V)),0),pw)*sc*step(0,d));
c+=vec3(.55,.62,.7)*.2*pow(1-clamp(dot(n,V),0,1),3.)*.5*r.r;c=c/(1+c*.35);o=vec4(pow(c,vec3(1/2.2)),1);}"""


class Stage:
    def __init__(self, w, h):
        m = np.load(OUT / "mesh.npz")
        self.size = (w, h)
        self.ctx = moderngl.create_standalone_context()
        self.ctx.enable(moderngl.DEPTH_TEST | moderngl.CULL_FACE)
        self.pr = self.ctx.program(vertex_shader=VS, fragment_shader=FS)
        v = np.concatenate([m["P"], m["N"], m["T"], m["UV"], m["J"], m["W"]], 1).astype("f4")
        self.va = self.ctx.vertex_array(self.pr, [(self.ctx.buffer(v.tobytes()), "3f 3f 4f 2f 4f 4f", "p", "n", "t", "u", "j", "w")],
                                        self.ctx.buffer(m["I"].astype("u4").tobytes()))
        g = np.array([[-9, 0, -9], [9, 0, -9], [9, 0, 9], [-9, 0, 9]], "f4")
        self.floor = self.ctx.program(vertex_shader="#version 330\nin vec3 p;uniform mat4 M;out vec3 P;void main(){P=p;gl_Position=M*vec4(p,1);}",
                                      fragment_shader="#version 330\nin vec3 P;uniform float slide;out vec4 o;void main(){vec2 q=vec2(P.x,P.z+slide);vec2 f=abs(fract(q*2.)-.5);"
                                                      "float l=smoothstep(.47,.49,max(f.x,f.y));o=vec4(mix(vec3(.36,.34,.32),vec3(.25,.23,.22),l),1);}")
        self.ground = self.ctx.vertex_array(self.floor, [(self.ctx.buffer(g.tobytes()), "3f", "p")], self.ctx.buffer(np.array([0, 2, 1, 0, 3, 2], "u4").tobytes()))
        for i, k in enumerate(("albedo", "normal", "orm")):
            im = Image.open(OUT / f"{k}.jpg").convert("RGB")
            t = self.ctx.texture(im.size, 3, im.tobytes())
            t.build_mipmaps()
            t.anisotropy = 8
            t.use(i)
            self.pr["ABO"[i]] = i
        self.fb = self.ctx.framebuffer(self.ctx.renderbuffer((w, h), 4, samples=8), self.ctx.depth_renderbuffer((w, h), samples=8))
        self.out = self.ctx.framebuffer(self.ctx.renderbuffer((w, h), 4))

    def shot(self, R, X, yaw, pitch, dist, look, fov=24, slide=0.0, hang=None, floor=True):
        """hang: height of a ceiling it hangs from, instead of standing on the floor."""
        B = np.tile(np.eye(4), (128, 1, 1))
        B[:len(R), :3, :3] = R
        B[:len(R), :3, 3] = X - np.einsum("jab,jb->ja", R, rig.REST)
        for name, *_, kind in rig.SLIME:          # as the game does: what cannot hang is drawn in
            if kind == ("under" if hang is None else "none"):
                for part in "ab":
                    B[rig.INDEX[f"{name}_{part}"], :3, :3] = 0
                    B[rig.INDEX[f"{name}_{part}"], :3, 3] = X[rig.INDEX[f"{name}_a"]]
        under = np.eye(4)
        if hang is not None:
            under[:3, :3] = np.diag([-1.0, -1.0, 1.0])
            under[1, 3] = hang
        B = under @ B
        M, eye = camera(yaw, pitch, dist, look, fov, self.size[0] / self.size[1])
        self.fb.use()
        self.fb.clear(.62, .62, .62, 1)
        if floor:
            self.floor["M"].write((M @ under).T.astype("f4").tobytes())
            self.floor["slide"] = float(slide)
            self.ground.render()
        self.pr["M"].write(M.T.astype("f4").tobytes())
        self.pr["bones"].write(np.swapaxes(B, 1, 2).astype("f4").tobytes())
        self.pr["eye"] = tuple(eye)
        self.va.render()
        self.ctx.copy_framebuffer(self.out, self.fb)
        return Image.frombytes("RGB", self.size, self.out.read(components=3)).transpose(1)


def strip(s, name, count, views=(90, 25)):
    import clips
    ch, n = clips.CLIPS[name]()
    _, _, R, X = solver.solve(ch, n, name in clips.LOOPS)
    last = n - 1 if name not in clips.LOOPS else (n - 1) * (count - 1) / count
    speed = clips.SPEED.get(name, 0)
    hang = 3.0 if name.startswith("cling") else None
    k = np.round(np.linspace(0, last, count)).astype(int)
    return [s.shot(R[f], X[f], yaw, 6 if hang is None else -4, 8.6, (0, 1.0 if hang is None else 1.9, 0), slide=speed * f / clips.FPS, hang=hang) for yaw in views for f in k]


if __name__ == "__main__":
    out = sys.argv[1]
    if len(sys.argv) < 3:
        s = Stage(1000, 800)
        R, X = np.tile(np.eye(3), (len(rig.NAMES), 1, 1)), rig.REST
        c = (0, .95, -.1)
        sheet([s.shot(R, X, 0, 3, 7.4, c, 21, floor=False), s.shot(R, X, 90, 3, 7.4, c, 21, floor=False), s.shot(R, X, 180, 3, 7.4, c, 21, floor=False),
               s.shot(R, X, 28, 4, 3.0, (0, 1.3, .3)), s.shot(R, X, -50, 6, 4.6, (-.3, 1.0, .2)), s.shot(R, X, 140, 24, 4.6, (0, 1.2, -.3))], 3).save(out, quality=92)
    else:
        names, count = sys.argv[2].split(","), int(sys.argv[3]) if len(sys.argv) > 3 else 8
        s = Stage(480, 400)
        sheet([im for name in names for im in strip(s, name, count)], count).save(out, quality=88)
