"""Finds where one can look into him: from all round and from above, in the poses he fights in, every pixel whose
nearest surface is the inside of a piece is a hole. The game draws no insides, so there he would be empty.

  python holes.py [out.jpg] [clip:seconds,...]      a table, and the worst views with the holes in magenta
"""
import sys

import moderngl
import numpy as np
from PIL import Image, ImageDraw

import clips
import rig
from build_body import OUT

VS = """#version 330
in vec3 p;in vec3 n;in vec4 j;in vec4 w;in float k;uniform mat4 M;uniform mat4 bones[128];out vec3 N;flat out float K;
void main(){mat4 S=bones[int(j.x)]*w.x+bones[int(j.y)]*w.y+bones[int(j.z)]*w.z+bones[int(j.w)]*w.w;N=mat3(S)*n;K=k;gl_Position=M*(S*vec4(p,1));}"""
FS = """#version 330
in vec3 N;flat in float K;uniform vec3 d;out vec4 o;
void main(){float l=.25+.7*abs(dot(normalize(N),d));o=gl_FrontFacing?vec4(l,l,l*.95,1):vec4(1,0,1,1);}"""
POSES = "bind:0,idle:1,walk:.35,run:.2,chop_windup:1.25,chop:.3,sweep_windup:1.05,sweep:.2,sweep:.55"
SIZE = 560


def views():
    return [(y, p) for p in (4, 35, 62, 84) for y in range(0, 360, 30 if p < 80 else 90)]


class Eye:
    def __init__(self):
        q = np.load(OUT / "mesh.npz")
        self.ctx = moderngl.create_standalone_context()
        self.ctx.enable(moderngl.DEPTH_TEST)
        self.pr = self.ctx.program(vertex_shader=VS, fragment_shader=FS)
        v = np.concatenate([q["P"], q["N"], q["J"], q["W"], np.zeros((len(q["P"]), 1))], 1).astype("f4")
        self.va = self.ctx.vertex_array(self.pr, [(self.ctx.buffer(v.tobytes()), "3f 3f 4f 4f 1f", "p", "n", "j", "w", "k")], self.ctx.buffer(q["I"].astype("u4").tobytes()), skip_errors=True)
        self.fb = self.ctx.simple_framebuffer((SIZE, SIZE), 4)

    def look(self, R, X, yaw, pitch, dist=7.2, at=(0, 1.55, .05), fov=30):
        B = np.tile(np.eye(4), (128, 1, 1))
        B[:len(R), :3, :3] = R
        B[:len(R), :3, 3] = X - np.einsum("jab,jb->ja", R, rig.REST)
        y, p = np.radians(yaw), np.radians(pitch)
        d = np.array([np.sin(y) * np.cos(p), np.sin(p), np.cos(y) * np.cos(p)])
        s = np.cross([0, 1, 0], d)
        s /= np.linalg.norm(s)
        V = np.eye(4)
        V[:3, :3] = np.stack([s, np.cross(d, s), d])
        V[:3, 3] = -V[:3, :3] @ (np.asarray(at, float) + d * dist)
        f, n, z = 1 / np.tan(np.radians(fov) / 2), .05, 60
        M = np.array([[f, 0, 0, 0], [0, f, 0, 0], [0, 0, (z + n) / (n - z), 2 * z * n / (n - z)], [0, 0, -1, 0]]) @ V
        self.fb.use()
        self.fb.clear(.10, .14, .18, 1)
        self.pr["M"].write(M.T.astype("f4").tobytes())
        self.pr["bones"].write(np.swapaxes(B, 1, 2).astype("f4").tobytes())
        self.pr["d"] = tuple(d)
        self.va.render()
        return Image.frombytes("RGB", (SIZE, SIZE), self.fb.read(components=3)).transpose(1)


def pose(name, at):
    if name == "bind":
        return np.tile(np.eye(3), (len(rig.NAMES), 1, 1)), rig.REST
    R, X = clips.solved(name)
    k = min(int(round(at * clips.FPS)), len(R) - 1)
    return R[k], X[k]


def main():
    eye, seen = Eye(), []
    for q in (sys.argv[2] if len(sys.argv) > 2 else POSES).split(","):
        name, at = q.split(":")
        R, X = pose(name, float(at))
        total = 0
        for y, p in views():
            im = eye.look(R, X, y, p)
            a = np.asarray(im).astype(int)
            bad = int(((a[..., 0] > 250) & (a[..., 1] < 5)).sum())
            body = int((np.abs(a - [25, 36, 46]).sum(2) > 6).sum())
            total += bad
            seen.append((bad, f"{q} yaw {y} pitch {p}: {bad} px, {100 * bad / max(body, 1):.2f} %", im))
        print(f"{q:18s} {total / len(views()):8.1f} px a view")
    seen.sort(key=lambda s: -s[0])
    print("worst", *[s[1] for s in seen[:6]], sep="\n  ")
    if len(sys.argv) > 1:
        out = Image.new("RGB", (SIZE * 4, SIZE * 2))
        for k, (_, label, im) in enumerate(seen[:8]):
            ImageDraw.Draw(im).text((6, 6), label, fill=(255, 235, 120))
            out.paste(im, (k % 4 * SIZE, k // 4 * SIZE))
        out.save(sys.argv[1], quality=90)


if __name__ == "__main__":
    main()
