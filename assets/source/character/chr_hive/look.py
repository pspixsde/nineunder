"""Draws meshes and finished GLBs to a picture, lit roughly the way the game lights them. For looking, not for shipping."""
import json
import struct
import sys
from io import BytesIO

import moderngl
import numpy as np
from PIL import Image

VERT = """#version 330
in vec3 p; in vec3 n; in vec4 t; in vec2 uv; in vec3 c; uniform mat4 vp; out vec3 P, N, C; out vec4 T; out vec2 U;
void main(){ P=p; N=n; T=t; U=uv; C=c; gl_Position=vp*vec4(p,1); }"""
FRAG = """#version 330
in vec3 P, N, C; in vec4 T; in vec2 U; out vec4 o;
uniform vec3 eye; uniform int maps; uniform sampler2D base, nrm, orm; uniform sampler2DShadow shade; uniform mat4 sun; uniform vec3 key; uniform float alpha;
uniform float gloss;
void main(){
  vec4 b = vec4(C,1); vec3 n = normalize(N); vec3 m = vec3(1,.6,0);
  if(maps==1){ b = texture(base,U); b.rgb=pow(b.rgb,vec3(2.2)); m = texture(orm,U).rgb; vec3 q=texture(nrm,U).xyz*2-1;
    vec3 t=normalize(T.xyz-n*dot(n,T.xyz)); vec3 B=cross(n,t)*T.w; n=normalize(t*q.x+B*q.y+n*q.z); } else m=vec3(1,gloss,.7);
  vec3 v=normalize(eye-P); if(dot(n,v)<0. && alpha<1.) n=-n;
  vec4 s=sun*vec4(P+normalize(N)*.004,1); float sh=0; for(int i=-1;i<=1;i++)for(int j=-1;j<=1;j++) sh+=texture(shade,vec3(s.xy*.5+.5+vec2(i,j)/1500.,s.z*.5+.5-.0015)); sh/=9.;
  vec3 h=normalize(key+v); float r=max(m.g,.05), a=r*r; float nh=max(dot(n,h),0.), nl=max(dot(n,key),0.), nv=max(dot(n,v),.02);
  float D=a*a/(3.1416*pow(nh*nh*(a*a-1)+1,2)); float F=mix(.04,.35,m.b); F=F+(1-F)*pow(1-max(dot(h,v),0.),5);
  float V=1./(4.*mix(nl,1,a*.5)*mix(nv,1,a*.5)+.02);
  vec3 amb=mix(vec3(.10,.095,.10),vec3(.27,.285,.32),n.y*.5+.5)*m.r;
  vec3 col=b.rgb*(amb+nl*sh*vec3(1.25,1.2,1.1))+D*F*V*nl*sh*vec3(1.6);
  vec3 rr=reflect(-v,n); col+=F*m.r*mix(vec3(.05),vec3(.7,.74,.8),smoothstep(-.2,.9,rr.y))*(1-r)*.8;
  col+=pow(1-nv,3.)*.12*m.r;
  col=col/(1+col*.35); o=vec4(pow(col,vec3(1/2.2)), maps==1&&alpha<1.? b.a:1.); }"""
SHADOW = "#version 330\nin vec3 p; uniform mat4 sun; void main(){ gl_Position=sun*vec4(p,1); }"


def looking(eye, at, up=(0, 1, 0)):
    f = np.subtract(at, eye).astype(float)
    f /= np.linalg.norm(f)
    s = np.cross(f, up)
    s /= np.linalg.norm(s)
    u = np.cross(s, f)
    m = np.eye(4)
    m[0, :3], m[1, :3], m[2, :3] = s, u, -f
    m[:3, 3] = -m[:3, :3] @ eye
    return m


def lens(fov, aspect, near, far):
    f = 1 / np.tan(np.radians(fov) / 2)
    m = np.zeros((4, 4))
    m[0, 0], m[1, 1], m[2, 2], m[2, 3], m[3, 2] = f / aspect, f, (far + near) / (near - far), 2 * far * near / (near - far), -1
    return m


class Studio:
    def __init__(self, w=900, h=700):
        self.g = moderngl.create_standalone_context()
        self.w, self.h = w, h
        self.p = self.g.program(vertex_shader=VERT, fragment_shader=FRAG)
        self.ps = self.g.program(vertex_shader=SHADOW, fragment_shader="#version 330\nvoid main(){}")
        self.ms = self.g.framebuffer([self.g.renderbuffer((w, h), 4, samples=8)], self.g.depth_renderbuffer((w, h), samples=8))
        self.fb = self.g.framebuffer([self.g.renderbuffer((w, h), 4)])
        self.sd = self.g.depth_texture((3000, 3000))
        self.sd.compare_func = "<="
        self.sf = self.g.framebuffer(depth_attachment=self.sd)
        self.tex = {}

    def texture(self, img):
        k = id(img)
        if k not in self.tex:
            t = self.g.texture(img.size, len(img.getbands()), img.tobytes())
            t.build_mipmaps()
            t.anisotropy = 8
            self.tex[k] = (t, img)
        return self.tex[k][0]

    def shot(self, meshes, yaw, pitch, dist, at=(0, 0, 0), fov=30, back=(.16, .165, .18), key=(.45, .8, .55), gloss=.45, wire=False):
        """meshes: dicts P N I and C, or UV T maps(base, normal, orm) alpha."""
        g = self.g
        y, x = np.radians(yaw), np.radians(pitch)
        at = np.asarray(at, float)
        eye = at + dist * np.array([np.sin(y) * np.cos(x), np.sin(x), np.cos(y) * np.cos(x)])
        vp = lens(fov, self.w / self.h, dist * .02, dist * 6) @ looking(eye, at, (0, 1, 0) if abs(pitch) < 89 else (0, 0, 1))
        key = np.array(key) / np.linalg.norm(key)
        ext = max(np.abs(m["P"] - at).max() for m in meshes if len(m["P"]) > 4) * 1.6
        o = np.diag([1 / ext, 1 / ext, -1 / (2 * ext), 1.0])
        sun = o @ looking(at + key * ext * .01, at)
        self.p["vp"].write(vp.T.astype("f4").tobytes())
        self.p["sun"].write(sun.T.astype("f4").tobytes())
        self.ps["sun"].write(sun.T.astype("f4").tobytes())
        self.p["eye"].value, self.p["key"].value, self.p["gloss"].value = tuple(eye), tuple(key), gloss
        va = []
        for m in meshes:
            n = len(m["P"])
            data = np.concatenate([m["P"], m["N"], m.get("T", np.tile([1, 0, 0, 1], (n, 1))), m.get("UV", np.zeros((n, 2))), np.broadcast_to(m.get("C", (.75, .73, .7)), (n, 3))], 1).astype("f4")
            vb, ib = g.buffer(data.tobytes()), g.buffer(np.asarray(m["I"], "i4").tobytes())
            va.append((m, g.vertex_array(self.p, [(vb, "3f 3f 4f 2f 3f", "p", "n", "t", "uv", "c")], ib), g.vertex_array(self.ps, [(vb, "3f 48x", "p")], ib)))
        g.enable(moderngl.DEPTH_TEST)
        self.sf.use()
        self.sf.clear(depth=1.0)
        for m, _, s in va:
            if m.get("alpha", 1) >= 1:
                s.render()
        self.ms.use()
        self.ms.clear(*back, 1.0)
        self.sd.use(3)
        for k, u in enumerate(("base", "nrm", "orm", "shade")):
            self.p[u].value = k
        g.blend_func = g.SRC_ALPHA, g.ONE_MINUS_SRC_ALPHA
        g.wireframe = wire
        for m, a, _ in sorted(va, key=lambda q: -q[0].get("alpha", 1)):
            clear = m.get("alpha", 1) < 1
            (g.disable if clear else g.enable)(moderngl.CULL_FACE)
            (g.enable if clear else g.disable)(moderngl.BLEND)
            self.ms.depth_mask = not clear
            self.p["maps"].value = int("maps" in m)
            self.p["alpha"].value = m.get("alpha", 1)
            for k, t in enumerate(m.get("maps", ())):
                self.texture(t).use(k)
            a.render()
        self.ms.depth_mask = True
        g.wireframe = False
        g.disable(moderngl.BLEND)
        g.copy_framebuffer(self.fb, self.ms)
        for _, a, s in va:
            a.release()
            s.release()
        return Image.frombytes("RGB", (self.w, self.h), self.fb.read(components=3)).transpose(Image.FLIP_TOP_BOTTOM)


def sheet(pictures, across):
    w, h = pictures[0].size
    s = Image.new("RGB", (w * across, h * -(-len(pictures) // across)))
    for k, p in enumerate(pictures):
        s.paste(p, (k % across * w, k // across * h))
    return s


# ---- finished files --------------------------------------------------------------------------------------------

def quat(q):
    x, y, z, w = np.moveaxis(q, -1, 0)
    return np.stack([1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), 2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w),
                     2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)], -1).reshape(q.shape[:-1] + (3, 3))


class Model:
    """A GLB as the game reads it: skinned, posed at any time of any clip."""

    def __init__(self, path):
        raw = open(path, "rb").read()
        n = struct.unpack("<I", raw[12:16])[0]
        d = self.d = json.loads(raw[20:20 + n])
        self.b = raw[20 + n + 8:]
        self.nodes, self.joints = d["nodes"], d["skins"][0]["joints"]
        self.inv = self.read(d["skins"][0]["inverseBindMatrices"]).reshape(-1, 4, 4).transpose(0, 2, 1).astype(float)
        self.up = {k: i for i, m in enumerate(self.nodes) for k in m.get("children", [])}
        img = []
        for i in d["images"]:
            v = d["bufferViews"][i["bufferView"]]
            img.append(Image.open(BytesIO(self.b[v.get("byteOffset", 0):v.get("byteOffset", 0) + v["byteLength"]])))
            img[-1].load()
        self.parts = []
        for p in d["meshes"][0]["primitives"]:
            a, m = p["attributes"], d["materials"][p["material"]]
            pbr = m["pbrMetallicRoughness"]
            t = [pbr["baseColorTexture"]["index"], m["normalTexture"]["index"], pbr["metallicRoughnessTexture"]["index"]]
            t = [img[d["textures"][k]["source"]] for k in t]
            self.parts.append({"P": self.read(a["POSITION"]), "N": self.read(a["NORMAL"]), "T": self.read(a["TANGENT"]), "UV": self.read(a["TEXCOORD_0"]), "J": self.read(a["JOINTS_0"]),
                               "W": self.read(a["WEIGHTS_0"]) / 255.0, "I": self.read(p["indices"]).reshape(-1, 3), "maps": t, "alpha": .5 if m.get("alphaMode") == "BLEND" else 1, "name": m["name"]})
        self.clips = {}
        for a in d.get("animations", []):
            s = [(self.read(k["input"]), self.read(k["output"])) for k in a["samplers"]]
            self.clips[a["name"]] = (max(k[0][-1] for k in s), [(c["target"]["node"], c["target"]["path"], *s[c["sampler"]]) for c in a["channels"]])

    def read(self, k):
        a = self.d["accessors"][k]
        v = self.d["bufferViews"][a["bufferView"]]
        n = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[a["type"]]
        x = np.frombuffer(self.b, {5126: "<f4", 5123: "<u2", 5125: "<u4", 5121: "u1"}[a["componentType"]], a["count"] * n, v.get("byteOffset", 0) + a.get("byteOffset", 0))
        return x.reshape(-1, n) if n > 1 else x

    def pose(self, clip=None, time=0.0):
        """World matrix of every joint."""
        n = len(self.nodes)
        t = np.array([m.get("translation", (0, 0, 0)) for m in self.nodes], float)
        q = np.array([m.get("rotation", (0, 0, 0, 1)) for m in self.nodes], float)
        s = np.array([m.get("scale", (1, 1, 1)) for m in self.nodes], float)
        if clip:
            for node, what, at, v in self.clips[clip][1]:
                k = np.clip(np.searchsorted(at, time, "right") - 1, 0, max(len(at) - 2, 0))
                f = 0 if len(at) < 2 else np.clip((time - at[k]) / (at[k + 1] - at[k]), 0, 1)
                a, b = v[k].astype(float), v[min(k + 1, len(v) - 1)].astype(float)
                if what == "rotation" and a @ b < 0:
                    b = -b
                x = a * (1 - f) + b * f
                if what == "rotation":
                    q[node] = x / np.linalg.norm(x)
                elif what == "translation":
                    t[node] = x
                else:
                    s[node] = x
        M = np.tile(np.eye(4), (n, 1, 1))
        M[:, :3, :3] = quat(q) * s[:, None, :]
        M[:, :3, 3] = t
        W, done = M.copy(), set()

        def world(i):
            if i not in done:
                if i in self.up:
                    world(self.up[i])
                    W[i] = W[self.up[i]] @ M[i]
                done.add(i)
        for i in range(n):
            world(i)
        return W[self.joints]

    def meshes(self, clip=None, time=0.0, place=None, skip=()):
        S = self.pose(clip, time) @ self.inv
        if place is not None:
            S = place @ S
        out = []
        for p in self.parts:
            if p["name"] in skip:
                continue
            M = np.einsum("nk,nkij->nij", p["W"], S[p["J"]])
            R = np.linalg.inv(M[:, :3, :3] + np.eye(3) * 1e-9).transpose(0, 2, 1)
            N = np.einsum("nij,nj->ni", R, p["N"])
            T = np.einsum("nij,nj->ni", M[:, :3, :3], p["T"][:, :3])
            out.append(p | {"P": np.einsum("nij,nj->ni", M[:, :3, :3], p["P"]) + M[:, :3, 3], "N": N / np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9),
                            "T": np.concatenate([T / np.maximum(np.linalg.norm(T, axis=1, keepdims=True), 1e-9), p["T"][:, 3:]], 1)})
        return out
