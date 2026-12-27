"""A first look at the sculpt itself, not yet thinned, skinned or painted, in the views of the modelling sheet.

  python rough.py out.jpg [cell] [parts]           front, left side, top and three quarters
"""
import sys

import moderngl
import numpy as np
from PIL import Image

import gpu
import shape

def _look(part, P):
    """Normals and painted colours, as linear light darkened where it is shut in."""
    N = gpu.look(part, P)[:, :3]
    L = gpu.paint(part, P, N, np.ones(len(P)), .006, .004)
    return L[:, 4:7], L[:, 8:11] ** 2.2 * (.25 + .75 * L[:, 12:13])


def limb_frame(kind, side):
    """Drawn-flat limb -> her: rotation and place."""
    at, yaw, size = shape.LIMBS[kind]
    c, s = np.cos(np.radians(yaw)), np.sin(np.radians(yaw))
    R = np.array([[c, 0, -s], [0, 1, 0], [s, 0, c]]) * size                         # x out -> forward by yaw
    X = np.diag([side, 1.0, 1.0])
    return X @ R, np.array(at) * [side, 1, 1]


def eye_frame(i):
    _, c, r, g, _ = shape.EYES[i]
    g = shape.unit(g)
    up = shape.unit(np.array([0, 1, 0]) - g * g[1])
    return np.stack([np.cross(up, g), up, g], 1) * r, np.array(c)


def pieces(cell, only=None):
    out = []
    for part in gpu.PARTS[:10]:
        if only and part not in only:
            continue
        P, I = gpu.mesh(part, cell * (.6 if part in ("jaw", "mandible", "skull") else 1.6 if part == "hive" else 1))
        n, c = _look(part, P)
        frames = {"leg": [limb_frame(k, s) for k in ("front", "rear") for s in (1, -1)], "arm": [limb_frame("arm", s) for s in (1, -1)],
                  "mandible": [(np.eye(3), np.zeros(3)), (np.diag([-1.0, 1, 1]), np.zeros(3))]}.get(part, [(np.eye(3), np.zeros(3))])
        for R, t in frames:
            f = I if np.linalg.det(R) > 0 else I[:, ::-1]
            out.append((P @ R.T + t, shape.unit(n @ np.linalg.inv(R)), c, f))
        print(part, len(I), P.min(0).round(2), P.max(0).round(2), flush=True)
    if not only or "eyes" in only:
        for part in ("eyeball", "slit", "lid", "lid_low"):
            P, I = gpu.mesh(part, .03)
            n, c = _look(part, P)
            for i in range(len(shape.EYES)):
                if part in ("eyeball", "slit") and shape.EYES[i][0].startswith("head") != (part == "slit"):
                    continue
                R, t = eye_frame(i)
                a = np.radians({"lid": -46, "lid_low": 20}.get(part, 0)) * shape.EYES[i][4]
                T = R @ np.array([[1, 0, 0], [0, np.cos(a), -np.sin(a)], [0, np.sin(a), np.cos(a)]])
                out.append((P @ T.T + t, shape.unit(n @ np.linalg.inv(T)), c, I))
    return out


class Scene:
    def __init__(self, parts, w, h):
        c = self.ctx = gpu.context()
        self.size = (w, h)
        self.pr = c.program(vertex_shader="#version 330\nin vec3 p;in vec3 n;in vec3 c;uniform mat4 M;out vec3 N;out vec3 C;out vec3 P;void main(){N=n;C=c;P=p;gl_Position=M*vec4(p,1);}",
                            fragment_shader="#version 330\nin vec3 N;in vec3 C;in vec3 P;uniform vec3 V;out vec4 o;void main(){vec3 n=normalize(N);vec3 L=normalize(vec3(.35,.8,.55)+V*.5);"
                                            "float d=max(dot(n,L),0.)*.85+.25*(n.y*.5+.5)+.10;float s=pow(max(dot(n,normalize(L+V)),0.),40.)*.25;o=vec4(pow(C*d*1.15+s,vec3(1./2.2)),1);}")
        self.va = []
        for P, N, C, I in parts:
            v = np.c_[P, N, C].astype("f4")
            self.va.append(c.vertex_array(self.pr, [(c.buffer(v.tobytes()), "3f 3f 3f", "p", "n", "c")], c.buffer(I.astype("u4").tobytes())))
        self.fb = c.framebuffer(c.renderbuffer((w, h), 4, samples=8), c.depth_renderbuffer((w, h), samples=8))
        self.out = c.framebuffer(c.renderbuffer((w, h), 4))

    def ortho(self, right, up, look, middle, high):
        """look: from her toward the eye."""
        w, h = self.size
        R = np.stack([right, up, look]).astype(float)
        M = np.eye(4)
        M[:3, :3] = R / np.array([[high * w / h / 2], [high / 2], [-60.0]])
        M[:3, 3] = -M[:3, :3] @ np.asarray(middle, float)
        return self.draw(M, look)

    def persp(self, eye, at, fov=40):
        eye, at = np.asarray(eye, float), np.asarray(at, float)
        d = shape.unit(eye - at)
        s = shape.unit(np.cross([0, 1, 0], d))
        V = np.eye(4)
        V[:3, :3] = np.stack([s, np.cross(d, s), d])
        V[:3, 3] = -V[:3, :3] @ eye
        f, a, n, z = 1 / np.tan(np.radians(fov) / 2), self.size[0] / self.size[1], .3, 120
        return self.draw(np.array([[f / a, 0, 0, 0], [0, f, 0, 0], [0, 0, (z + n) / (n - z), 2 * z * n / (n - z)], [0, 0, -1, 0]]) @ V, d)

    def draw(self, M, V):
        self.ctx.enable(moderngl.DEPTH_TEST | moderngl.CULL_FACE)
        self.fb.use()
        self.fb.clear(.70, .70, .70, 1)
        self.pr["M"].write(M.T.astype("f4").tobytes())
        self.pr["V"] = tuple(V)
        for v in self.va:
            v.render()
        self.ctx.copy_framebuffer(self.out, self.fb)
        self.ctx.disable(moderngl.DEPTH_TEST | moderngl.CULL_FACE)
        return Image.frombytes("RGB", self.size, self.out.read(components=3)).transpose(1)


def main():
    cell = float(sys.argv[2]) if len(sys.argv) > 2 else .05
    only = sys.argv[3].split(",") if len(sys.argv) > 3 and sys.argv[3] != "all" else None
    s = Scene(pieces(cell, only), 970, 850)
    if len(sys.argv) > 4:                                                     # x,y,z,at x,y,z,fov/... : close looks instead
        ims = [s.persp(v[:3], v[3:6], v[6]) for v in ([float(x) for x in q.split(",")] for q in sys.argv[4].split("/"))]
        o = Image.new("RGB", (970 * min(len(ims), 2), 850 * -(-len(ims) // 2)))
        for i, im in enumerate(ims):
            o.paste(im, (i % 2 * 970, i // 2 * 850))
        return o.save(sys.argv[1], quality=92)
    H = 850 / 45.9
    ims = [s.ortho((1, 0, 0), (0, 1, 0), (0, 0, 1), (0, 7.6, 0), H), s.ortho((0, 0, -1), (0, 1, 0), (1, 0, 0), (0, 7.6, 7.0), H),
           s.ortho((1, 0, 0), (0, 0, -1), (0, 1, 0), (0, 0, 7.6), H), s.persp((11, 6.0, 25), (0, 7.6, 5.5), 40)]
    o = Image.new("RGB", (1940, 1700))
    for i, im in enumerate(ims):
        o.paste(im, (i % 2 * 970, i // 2 * 850))
    o.save(sys.argv[1], quality=92)


if __name__ == "__main__":
    main()
