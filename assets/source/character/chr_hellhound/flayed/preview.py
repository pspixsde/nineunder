"""Looks at the Hellhound without the game, shaded as the game shades it.

  python preview.py out.jpg                      stands still, from all sides
  python preview.py out.jpg gallop [count]       a clip as a strip of frames, from its left and from in front
"""
import sys

import moderngl
import numpy as np
from PIL import Image

import clips
import rig
import solver
from build_body import OUT

VS = """#version 330
in vec3 p;in vec3 n;in vec4 t;in vec2 u;in vec4 j;in vec4 w;
uniform mat4 M;uniform mat4 bones[64];out vec3 P;out vec3 N;out vec4 T;out vec2 U;
void main(){mat4 S=bones[int(j.x)]*w.x+bones[int(j.y)]*w.y+bones[int(j.z)]*w.z+bones[int(j.w)]*w.w;
vec4 q=S*vec4(p,1);P=q.xyz;N=mat3(S)*n;T=vec4(mat3(S)*t.xyz,t.w);U=u;gl_Position=M*q;}"""
FS = """#version 330
in vec3 P;in vec3 N;in vec4 T;in vec2 U;uniform vec3 eye;uniform sampler2D A,B,O,E;uniform float boost;out vec4 o;
vec3 lin(vec3 c){return pow(c,vec3(2.2));}
void main(){vec3 n=normalize(N);vec3 t=normalize(T.xyz-n*dot(n,T.xyz));vec3 b=cross(n,t)*T.w;vec3 m=texture(B,U).xyz*2-1;
n=normalize(t*m.x+b*m.y+n*m.z);vec3 alb=lin(texture(A,U).rgb);vec3 r=texture(O,U).rgb;vec3 V=normalize(eye-P);
float pw=mix(8.,64.,1.-r.g),sc=mix(.04,.35,r.b);vec3 c=mix(vec3(.10,.085,.08),vec3(.30,.31,.34),n.y*.5+.5)*alb*r.r;
vec3 L=normalize(vec3(.55,.75,.45));float d=dot(n,L);c+=vec3(1.5,1.4,1.3)*(clamp((d+.25)/1.25,0,1)*alb+pow(max(dot(n,normalize(L+V)),0),pw)*sc*step(0,d));
L=normalize(vec3(-.8,.2,-.5));d=dot(n,L);c+=vec3(1.1,.42,.16)*.8*(clamp((d+.25)/1.25,0,1)*alb+pow(max(dot(n,normalize(L+V)),0),pw)*sc*step(0,d));
c+=vec3(.55,.62,.7)*.28*pow(1-clamp(dot(n,V),0,1),3.)*.5;c+=lin(texture(E,U).rgb)*boost;c=c/(1+c*.35);o=vec4(pow(c,vec3(1/2.2)),1);}"""


class Stage:
    def __init__(self, w, h):
        m = np.load(OUT / "mesh.npz")
        self.size = (w, h)
        self.ctx = moderngl.create_standalone_context()
        self.ctx.enable(moderngl.DEPTH_TEST)
        self.pr = self.ctx.program(vertex_shader=VS, fragment_shader=FS)
        v = np.concatenate([m["P"], m["N"], m["T"], m["UV"], m["J"], m["W"]], 1).astype("f4")
        self.va = self.ctx.vertex_array(self.pr, [(self.ctx.buffer(v.tobytes()), "3f 3f 4f 2f 4f 4f", "p", "n", "t", "u", "j", "w")],
                                        self.ctx.buffer(m["I"].astype("u4").tobytes()))
        g = np.array([[-9, 0, -9], [9, 0, -9], [9, 0, 9], [-9, 0, 9]], "f4")
        self.floor = self.ctx.program(vertex_shader="#version 330\nin vec3 p;uniform mat4 M;out vec3 P;void main(){P=p;gl_Position=M*vec4(p,1);}",
                                      fragment_shader="#version 330\nin vec3 P;uniform float slide;out vec4 o;void main(){vec2 q=vec2(P.x,P.z+slide);vec2 f=abs(fract(q*2.)-.5);"
                                                      "float l=smoothstep(.47,.49,max(f.x,f.y));o=vec4(mix(vec3(.21,.18,.17),vec3(.12,.10,.10),l),1);}")
        self.ground = self.ctx.vertex_array(self.floor, [(self.ctx.buffer(g.tobytes()), "3f", "p")], self.ctx.buffer(np.array([0, 1, 2, 0, 2, 3], "u4").tobytes()))
        for i, k in enumerate(("albedo", "normal", "orm", "emissive")):
            im = Image.open(OUT / f"{k}.jpg").convert("RGB")
            t = self.ctx.texture(im.size, 3, im.tobytes())
            t.build_mipmaps()
            t.anisotropy = 8
            t.use(i)
            self.pr["ABOE"[i]] = i
        self.fb = self.ctx.framebuffer(self.ctx.renderbuffer((w, h), 4, samples=8), self.ctx.depth_renderbuffer((w, h), samples=8))
        self.out = self.ctx.framebuffer(self.ctx.renderbuffer((w, h), 4))

    def shot(self, R, X, yaw, pitch, dist, look, fov=32, boost=1.0, slide=0.0):
        """yaw 0: from in front; 90: from its left."""
        B = np.tile(np.eye(4), (64, 1, 1))
        B[:len(R), :3, :3] = R
        B[:len(R), :3, 3] = X - np.einsum("jab,jb->ja", R, rig.REST)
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
        self.fb.clear(.20, .16, .15, 1)
        self.floor["M"].write(M.T.astype("f4").tobytes())
        self.floor["slide"] = float(slide)
        self.ground.render()
        self.pr["M"].write(M.T.astype("f4").tobytes())
        self.pr["bones"].write(np.swapaxes(B, 1, 2).astype("f4").tobytes())
        self.pr["eye"], self.pr["boost"] = tuple(eye), boost
        self.va.render()
        self.ctx.copy_framebuffer(self.out, self.fb)
        return Image.frombytes("RGB", self.size, self.out.read(components=3)).transpose(1)


def sheet(ims, cols):
    w, h = ims[0].size
    o = Image.new("RGB", (w * cols, h * -(-len(ims) // cols)))
    for i, im in enumerate(ims):
        o.paste(im, (i % cols * w, i // cols * h))
    return o


if __name__ == "__main__":
    out = sys.argv[1]
    if len(sys.argv) < 3:
        s = Stage(860, 640)
        ch, n = clips.CLIPS["idle"]()
        _, _, R, X = solver.solve(ch, n)
        R, X = R[0], X[0]
        c, h = (0, .68, -.05), X[rig.INDEX["head"]] + [0, -.02, .22]
        sheet([s.shot(R, X, 90, 5, 3.9, c), s.shot(R, X, -90, 5, 3.9, c), s.shot(R, X, 40, 14, 3.7, c), s.shot(R, X, -145, 22, 3.8, c),
               s.shot(R, X, 0, 6, 3.4, (0, .7, .2)), s.shot(R, X, 35, 6, 1.6, h), s.shot(R, X, -70, 4, 1.7, h), s.shot(R, X, 130, 14, 2.0, (0, .85, -.1))], 4).save(out, quality=92)
    else:
        name, count = sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 8
        s = Stage(520, 400)
        ch, n = clips.CLIPS[name]()
        _, _, R, X = solver.solve(ch, n)
        last = n - 1 if name not in clips.LOOPS else (n - 1) * (count - 1) / count
        speed = {"gallop": clips.GALLOP_SPEED, "trot": clips.TROT_SPEED}.get(name, 0)
        k = np.round(np.linspace(0, last, count)).astype(int)
        ims = [s.shot(R[f], X[f], yaw, 8, 4.3, (0, .62, -.05), slide=speed * f / clips.FPS) for yaw in (90, 25) for f in k]
        sheet(ims, count if count <= 8 else (count + 1) // 2).save(out, quality=90)
