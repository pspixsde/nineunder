"""Runs sculpt.glsl on the graphics card: the body's distance field on a grid, at points, and shaded pictures of it."""
from pathlib import Path

import moderngl
import numpy as np
from skimage import measure

import rig

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[3]
OUT = REPO / "build" / "sludge"

# what is stretched between its lips: from, to, thickness
SINEW = [((.165, 1.690, .690), (.180, 1.235, .660), .014), ((.225, 1.660, .620), (.232, 1.270, .600), .018), ((.262, 1.600, .560), (.262, 1.330, .545), .020),
         ((-.215, 1.695, .690), (-.235, 1.240, .650), .013), ((-.280, 1.650, .610), (-.288, 1.280, .590), .019), ((-.322, 1.590, .550), (-.318, 1.340, .540), .020),
         ((.120, 1.715, .600), (.205, 1.290, .560), .009), ((-.200, 1.700, .570), (-.265, 1.300, .540), .010)]


def spikes(n=17):
    """Where the bone studs stand on the club: root points and directions, none where the tentacle comes in."""
    way = rig.unit(rig.rest("club") - rig.rest(f"tent_{rig.TENTACLE_JOINTS - 1}"))
    k = np.arange(n) + .5
    y, a = 1 - 2 * k / n, k * np.pi * (1 + 5**.5)
    d = np.stack([np.sqrt(1 - y * y) * np.cos(a), y, np.sqrt(1 - y * y) * np.sin(a)], 1)
    d = d[d @ way > -.62]
    return rig.rest("club") + way * .055 + d * .150, d


def _vec(v):
    return "vec3(" + ",".join(f"{x:.5f}" for x in v) + ")"


def _array(name, kind, items):
    return f"const {kind} {name}[{len(items)}] = {kind}[]({','.join(items)});\n"


def prelude():
    legs = [rig.rest(f"{l}_{k}") for l in rig.LEGS for k in ("hip", "knee", "foot")]
    toes = [rig.toe(l[0], i, 1.0 if l[1] == "l" else -1.0, rig.TOES[l[0]][i][1]) for l in rig.LEGS for i in range(4)]
    tent = [rig.rest(f"tent_{i}") for i in range(rig.TENTACLE_JOINTS)] + [rig.rest("club")]
    arm = [rig.rest(n) for n in ("arm_shoulder", "arm_upper", "arm_lower", "arm_hand")]
    s = "#version 330\n"
    for n, v in (("LEG", legs), ("TOE", toes), ("TENT", tent), ("ARM", arm), ("FINGER", [p for f in rig.FINGERS for p in f]),
                 ("SINEW", [p for f in SINEW for p in f[:2]])):
        s += _array(n, "vec3", [_vec(p) for p in v])
    at, _ = spikes()
    s += _array("SPIKE", "vec3", [_vec(p) for p in at]) + f"const int SPIKES = {len(at)};\n"
    s += _array("SINEW_R", "float", [f"{f[2]:.4f}" for f in SINEW]) + f"const int SINEWS = {len(SINEW)};\n"
    s += f"const vec3 CLUB_WAY = {_vec(rig.unit(tent[-1] - tent[-2]))};\n"
    return s + (HERE / "sculpt.glsl").read_text(encoding="utf-8")


_SCREEN = "#version 330\nvoid main(){vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);gl_Position=vec4(p*2-1,0,1);}"


class Field:
    def __init__(self):
        self.ctx = moderngl.create_standalone_context()
        self.lib = prelude()
        self.lumps = np.zeros((0, 4))
        self._made = {}

    def program(self, vs, fs):
        key = vs + fs
        if key not in self._made:
            self._made[key] = self.ctx.program(vertex_shader=vs, fragment_shader=self.lib + fs)
        pr = self._made[key]
        self.dress(pr)
        return pr

    def dress(self, pr, plain=False, shut=False):
        if "lumps" in pr:
            pr["lumps"] = len(self.lumps)
            full = np.zeros((260, 4), "f4")
            full[:len(self.lumps)] = self.lumps
            pr["lump"].write(full.tobytes())
        for k, v in (("plain", plain), ("shut", shut)):
            if k in pr:
                pr[k] = v

    def grid(self, lo, hi, h, plain=False):
        lo, n = np.asarray(lo, float), np.ceil((np.asarray(hi, float) - lo) / h).astype(int) + 1
        pr = self.program(_SCREEN, "uniform vec3 lo;uniform float h;uniform float z;out float o;void main(){o=map(lo+h*vec3(gl_FragCoord.xy-.5,z));}")
        self.dress(pr, plain)
        pr["lo"], pr["h"] = tuple(lo), h
        va = self.ctx.vertex_array(pr, [])
        tex = self.ctx.texture((int(n[0]), int(n[1])), 1, dtype="f4")
        fb = self.ctx.framebuffer([tex])
        fb.use()
        self.ctx.disable(moderngl.DEPTH_TEST)
        v = np.empty((n[2], n[1], n[0]), "f4")
        for k in range(n[2]):
            pr["z"] = float(k)
            va.render(moderngl.TRIANGLES, 3)
            v[k] = np.frombuffer(tex.read(), "f4").reshape(n[1], n[0])
        return v, lo, h

    def surface(self, lo, hi, h, plain=False):
        """The body as triangles, one connected piece, wound outwards."""
        v, lo, h = self.grid(lo, hi, h, plain)
        P, I, _, _ = measure.marching_cubes(v, 0.0)
        return P[:, ::-1] * h + lo, I[:, ::-1].astype(np.int64)

    def at(self, P, body, outs=1, extra=None, plain=False, shut=False):
        """Runs `body` for every point: p (and q, its extra) in, vec4 o0.. out."""
        P = np.asarray(P, "f4")
        w = 2048
        rows = -(-len(P) // w)
        pad = np.zeros((rows * w, 4), "f4")
        pad[:len(P), :3] = P
        q = np.zeros((rows * w, 4), "f4")
        if extra is not None:
            q[:len(P), :extra.shape[1]] = extra
        A, B = (self.ctx.texture((w, rows), 4, a.tobytes(), dtype="f4") for a in (pad, q))
        pr = self.program(_SCREEN, "uniform sampler2D A,B;" + "".join(f"layout(location={i}) out vec4 o{i};" for i in range(outs))
                          + "void main(){vec3 p=texelFetch(A,ivec2(gl_FragCoord.xy),0).xyz;vec4 q=texelFetch(B,ivec2(gl_FragCoord.xy),0);" + body + "}")
        self.dress(pr, plain, shut)
        A.use(0)
        B.use(1)
        for n, i in (("A", 0), ("B", 1)):
            if n in pr:
                pr[n] = i
        tex = [self.ctx.texture((w, rows), 4, dtype="f4") for _ in range(outs)]
        fb = self.ctx.framebuffer(tex)
        fb.use()
        self.ctx.disable(moderngl.DEPTH_TEST)
        va = self.ctx.vertex_array(pr, [])
        step = 64                      # in strips, so the card stays free for the screen
        for y in range(0, rows, step):
            self.ctx.scissor = (0, y, w, min(step, rows - y))
            va.render(moderngl.TRIANGLES, 3)
            self.ctx.finish()
        self.ctx.scissor = None
        got = [np.frombuffer(t.read(), "f4").reshape(-1, 4)[:len(P)] for t in tex]
        for t in (*tex, A, B, fb):
            t.release()
        return got[0] if outs == 1 else got

    def settle(self, P, plain=False, steps=3):
        """Points onto the surface, and the way out of it there."""
        g = self.at(P, "vec3 n=vec3(0,1,0);for(int i=0;i<%d;++i){n=slope(p,.004);p-=n*map(p)*.8;}o0=vec4(p,0);o1=vec4(slope(p,.004),0);" % steps, 2, plain=plain)
        return g[0][:, :3], g[1][:, :3]


def camera(yaw, pitch, dist, look, fov, aspect):
    """yaw 0: from in front, 90: from its left."""
    y, p = np.radians(yaw), np.radians(pitch)
    d = np.array([np.sin(y) * np.cos(p), np.sin(p), np.cos(y) * np.cos(p)])
    eye = np.asarray(look, float) + d * dist
    s = rig.unit(np.cross([0, 1, 0], d))
    V = np.eye(4)
    V[:3, :3] = np.stack([s, np.cross(d, s), d])
    V[:3, 3] = -V[:3, :3] @ eye
    f, n, z = 1 / np.tan(np.radians(fov) / 2), .05, 60
    return np.array([[f / aspect, 0, 0, 0], [0, f, 0, 0], [0, 0, (z + n) / (n - z), 2 * z * n / (n - z)], [0, 0, -1, 0]]) @ V, eye


LIGHT = """
vec3 lin(vec3 c){return pow(c,vec3(2.2));}
vec3 shade(vec3 P,vec3 n,vec3 V,vec3 alb,float ao,float rough,float shine){
 float pw=mix(8.,64.,1.-rough),sc=mix(.04,.35,shine);vec3 c=mix(vec3(.13,.115,.105),vec3(.40,.41,.44),n.y*.5+.5)*alb*ao;
 vec3 L=normalize(vec3(.45,.80,.55));float d=dot(n,L);float s=mix(1.,ao,.7);
 c+=s*vec3(1.75,1.68,1.55)*(clamp((d+.25)/1.25,0,1)*alb+pow(max(dot(n,normalize(L+V)),0),pw)*sc*step(0,d));
 L=normalize(vec3(-.8,.25,-.5));d=dot(n,L);c+=s*vec3(.9,.55,.32)*.7*(clamp((d+.25)/1.25,0,1)*alb+pow(max(dot(n,normalize(L+V)),0),pw)*sc*step(0,d));
 c=c/(1+c*.35);return pow(c,vec3(1/2.2));}
"""


def pictures(field, P, I, sky, views, size=(900, 900), fs=None):
    """The finished field painted live on a mesh of it."""
    from PIL import Image
    ctx = field.ctx
    pr = field.program("#version 330\nin vec3 v;in float s;uniform mat4 M;out vec3 P;out float S;void main(){P=v;S=s;gl_Position=M*vec4(v,1);}",
                       LIGHT + "in vec3 P;in float S;uniform vec3 eye;out vec4 o;void main(){vec3 p=P;vec3 n=slope(p,.002);p-=n*map(p)*.8;n=slope(p,.0016);"
                       "Flesh f=flesh(p);Paint c=paintFlesh(p,n,f);o=vec4(shade(p,n,normalize(eye-p),lin(c.color),clamp(.25+.95*S,0.,1.),c.rough,c.shine),1);}")
    va = ctx.vertex_array(pr, [(ctx.buffer(np.c_[P, sky].astype("f4").tobytes()), "3f 1f", "v", "s")], ctx.buffer(I.astype("u4").tobytes()))
    W, H = size[0] * 2, size[1] * 2
    fb = ctx.framebuffer(ctx.renderbuffer((W, H), 4), ctx.depth_renderbuffer((W, H)))
    ims = []
    for yaw, pitch, dist, look, fov in views:
        M, eye = camera(yaw, pitch, dist, look, fov, W / H)
        fb.use()
        ctx.enable(moderngl.DEPTH_TEST)
        fb.clear(.62, .62, .62, 1)
        pr["M"].write(M.T.astype("f4").tobytes())
        pr["eye"] = tuple(eye)
        va.render()
        ims.append(Image.frombytes("RGB", (W, H), fb.read(components=3)).transpose(1).resize(size, Image.LANCZOS))
    return ims


def sheet(ims, cols):
    from PIL import Image
    w, h = ims[0].size
    o = Image.new("RGB", (w * cols, h * -(-len(ims) // cols)))
    for i, im in enumerate(ims):
        o.paste(im, (i % cols * w, i // cols * h))
    return o


def boils(field, seed=5):
    """Boils all over its back and sides, big ones first, none on the brain, in the maw or on the ribs."""
    rng = np.random.default_rng(seed)
    field.lumps = np.zeros((0, 4))
    P, _ = field.surface(LO, HI, .03, plain=True)
    P, N = field.settle(P, plain=True)
    g = field.at(P, "Flesh f=flesh(p);o0=vec4(f.brain,max(f.mouth,maw(p)<.10?1.:0.),max(f.raw,gap(p)<.03?1.:0.),max(f.red,f.limb*.5));", plain=True)
    free = (g[:, :3].max(1) < .1) & (g[:, 3] < .55) & (P[:, 1] > .3)
    P, N, limb = P[free], N[free], g[free, 3]
    want = .45 + .8 * np.clip(-P[:, 2] / .7, -.4, 1) + .4 * np.clip((P[:, 1] - 1.3) / .5, 0, 1)
    out = []
    for i in rng.permutation(np.repeat(np.arange(len(P)), 3)):
        if len(out) >= 230:
            break
        if rng.random() > want[i]:
            continue
        r = (.030 + .085 * rng.random() ** 2.2) * (1 - .5 * limb[i])
        at = P[i] - N[i] * r * rng.uniform(.25, .55)
        if all(np.linalg.norm(at - o[:3]) > (r + o[3]) * .82 for o in out):
            out.append((*at, r))
    field.lumps = np.array(out)
    return field.lumps


LO, HI = (-1.62, -.02, -1.45), (1.62, 2.10, 1.10)
VIEWS = [(0, 3, 7.2, (0, .98, 0), 20), (90, 3, 7.2, (0, .98, -.2), 20), (180, 3, 7.2, (0, .98, 0), 20)]

if __name__ == "__main__":
    import sys
    import time
    t0 = time.time()
    f = Field()
    print("boils", len(boils(f)))
    P, I = f.surface(LO, HI, .010)
    print("surface", len(P), len(I), round(time.time() - t0, 1))
    _, N = f.settle(P, steps=1)
    sky = f.at(P, "o0=vec4(air(p,q.xyz));", extra=N, plain=True)[:, 0]
    print("sky", round(time.time() - t0, 1))
    v = VIEWS + [(35, 12, 6.6, (0, 1.0, 0), 20), (20, 5, 2.6, (0, 1.45, .4), 24), (-35, 0, 2.6, (-.2, .9, .4), 26), (145, 25, 4.0, (0, 1.3, -.2), 22), (60, 5, 2.6, (.5, 1.2, 0), 26)]
    sheet(pictures(f, P, I, sky, v, (860, 700)), 4).save(sys.argv[1], quality=90)
    print("done", round(time.time() - t0, 1))
