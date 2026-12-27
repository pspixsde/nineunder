"""Samples sculpt.glsl on the graphics card: distances on a grid, a mesh from them, and the look of single points."""
import hashlib
import re
from pathlib import Path

import moderngl
import numpy as np
from skimage import measure

import shape

HERE = Path(__file__).resolve().parent
OUT = HERE.parents[3] / "build" / "velmora"
PARTS = ("leg", "arm", "crest", "skull", "jaw", "mandible", "torso", "chest", "collar", "hive", "eyeball", "lid", "lid_low", "gore", "string", "slit")
# where each part lies, and how finely it is cut up
BOX = {
    "leg": ((-1.1, -8.1, -2.0), (8.2, 1.0, 2.0)), "arm": ((-1.1, -4.3, -1.2), (9.6, 4.4, 1.2)), "crest": ((-3.3, 9.0, 6.6), (3.3, 14.8, 12.7)),
    "skull": ((-2.0, 8.4, 7.8), (2.0, 12.6, 12.4)), "jaw": ((-1.2, 7.9, 8.9), (1.2, 9.9, 12.7)), "mandible": ((-.2, 7.6, 10.0), (2.4, 10.1, 13.1)),
    "torso": ((-5.4, 2.4, -1.4), (5.4, 15.4, 10.8)), "chest": ((-3.1, 4.6, 5.6), (3.1, 9.9, 10.1)), "collar": ((-4.3, 7.8, 4.7), (4.3, 13.3, 10.1)),
    "hive": ((-10.6, -.4, -2.2), (10.6, 18.6, 6.4)), "eyeball": ((-1.1,) * 3, (1.1,) * 3), "slit": ((-1.1,) * 3, (1.1,) * 3), "lid": ((-1.35,) * 3, (1.35,) * 3), "lid_low": ((-1.35,) * 3, (1.35,) * 3),
    "gore": ((-1.4, -2.3, -1.3), (1.4, 1.4, 1.4)), "string": ((-.09, -1.05, -.09), (.09, .05, .09)),
}
CTX = None


def context():
    global CTX
    if CTX is None:
        CTX = moderngl.create_standalone_context(require=430)
    return CTX


def _vecs(name, rows, n):
    return f"const vec{n} {name}[{len(rows)}] = vec{n}[{len(rows)}](" + ",".join(f"vec{n}(" + ",".join(f"{float(x):.5f}" for x in r) + ")" for r in rows) + ");\n"


def lists():
    s = "#define PI 3.14159265\n"
    for n, pts in (("CREST", shape.CREST), ("CHEST", shape.CHEST), ("COLLAR", shape.COLLAR)):
        o = shape.outline(pts, 400)
        keep = np.r_[True, np.linalg.norm(np.diff(o, axis=0), axis=1) > 1e-6]
        o = o[keep]
        s += f"const int N_{n} = {len(o)};\n" + _vecs(n, o, 2)
    for k, v in shape.LEG.items():
        s += f"const vec2 LEG_{k.upper()} = vec2({v[0]:.4f},{v[1]:.4f});\n"
    for k, v in shape.ARM.items():
        s += f"const vec2 ARM_{k.upper()} = vec2({v[0]:.4f},{v[1]:.4f});\n"
    s += _vecs("TOES", shape.TOES, 2)
    s += f"const int N_SACS = {len(shape.SACS)};\n" + _vecs("SACS", [c for c, _ in shape.SACS], 3) + _vecs("SACR", [r for _, r in shape.SACS], 3)
    s += f"const int N_WEBS = {len(shape.WEBS)};\n" + _vecs("WEB0", [(*w[0], w[3]) for w in shape.WEBS], 4) + _vecs("WEB1", [(*w[1], 0) for w in shape.WEBS], 4) + _vecs("WEB2", [(*w[2], 0) for w in shape.WEBS], 4)
    s += _vecs("EYES", [(*e[1], e[2]) for e in shape.EYES], 4) + _vecs("LOOK", [(*shape.unit(e[3]), e[4]) for e in shape.EYES], 4)
    for tag, key in (("CHEST", "chest"), ("HEAD", "head"), ("BODY", ("back", "flank"))):
        k = [i for i, e in enumerate(shape.EYES) if e[0].startswith(key)]
        s += f"const int {tag}0 = {k[0]}, {tag}1 = {k[-1] + 1};\n"
    s += _vecs("SOCK", [shape.LIMBS["front"][0], shape.LIMBS["rear"][0]], 3)
    return s


PROGRAMS = {}


def program(part, kernel):
    key = (part, kernel)
    if key not in PROGRAMS:
        body = (HERE / "sculpt.glsl").read_text()
        extra = (HERE / "paint.glsl").read_text() if kernel == "paint" else ""
        src = f"#version 430\n#define PART {PARTS.index(part)}\n" + lists() + body + extra + KERNEL[kernel]
        try:
            PROGRAMS[key] = context().compute_shader(src)
        except Exception as e:                                                   # say which line it was
            t = str(e)
            for n in sorted({int(x) for x in re.findall(r"0\((\d+)\)", t)})[:6]:
                t += f"\n{n}: {src.splitlines()[n - 1][:200]}"
            raise SystemExit(part + "\n" + t)
    return PROGRAMS[key]


KERNEL = {
    "grid": """
layout(local_size_x = 8, local_size_y = 8, local_size_z = 8) in;
layout(std430, binding = 0) writeonly buffer B { float v[]; };
uniform vec3 lo; uniform float cell; uniform ivec3 n;
void main() { ivec3 i = ivec3(gl_GlobalInvocationID); if (any(greaterThanEqual(i, n))) return;
  v[(i.z * n.y + i.y) * n.x + i.x] = field(lo + vec3(i) * cell).d; }
""",
    "look": """
layout(local_size_x = 256) in;
struct Q { vec4 p; vec4 n; }; struct A { vec4 n; vec4 a; vec4 b; };
layout(std430, binding = 0) readonly buffer I { Q q[]; };
layout(std430, binding = 1) writeonly buffer O { A o[]; };
uniform int count; uniform float eps;
void main() { uint i = gl_GlobalInvocationID.x; if (i >= count) return; vec3 p = q[i].p.xyz; vec2 e = vec2(1, -1) * eps;
  vec3 g = e.xyy * field(p + e.xyy).d + e.yyx * field(p + e.yyx).d + e.yxy * field(p + e.yxy).d + e.xxx * field(p + e.xxx).d;
  M m = field(p); o[i].n = vec4(normalize(g), float(SEG)); o[i].a = m.a; o[i].b = m.b; }
""",
    "dist": """
layout(local_size_x = 256) in;
struct Q { vec4 p; vec4 n; };
layout(std430, binding = 0) readonly buffer I { Q q[]; };
layout(std430, binding = 1) writeonly buffer O { float o[]; };
uniform int count; uniform float eps;
void main() { uint i = gl_GlobalInvocationID.x; if (i >= count) return; o[i] = field(q[i].p.xyz).d + eps; }
""",
    "paint": """
layout(local_size_x = 256) in;
struct Q { vec4 p; vec4 n; }; struct A { vec4 at; vec4 n; vec4 colour; vec4 orm; };
layout(std430, binding = 0) readonly buffer I { Q q[]; };
layout(std430, binding = 1) writeonly buffer O { A o[]; };
uniform int count; uniform float eps; uniform float reach;
void main() { uint i = gl_GlobalInvocationID.x; if (i >= count) return; Look l = look(q[i].p.xyz, normalize(q[i].n.xyz), q[i].p.w, eps, reach);
  o[i].at = vec4(l.p, l.glow); o[i].n = vec4(l.n, 0); o[i].colour = vec4(l.colour, l.wet); o[i].orm = vec4(l.ao, l.rough, l.shine, 0); }
""",
}


def grid(part, cell):
    lo, hi = (np.array(x, float) for x in BOX[part])
    n = np.ceil((hi - lo) / cell).astype(int) + 1
    ctx, pr = context(), program(part, "grid")
    out = np.empty((n[2], n[1], n[0]), "f4")
    slab = max(8, int(24e6 // (n[0] * n[1])) // 8 * 8)
    buf = ctx.buffer(reserve=int(n[0] * n[1] * min(slab, n[2])) * 4)
    buf.bind_to_storage_buffer(0)
    for z in range(0, n[2], slab):
        k = min(slab, n[2] - z)
        pr["lo"], pr["cell"], pr["n"] = tuple(lo + [0, 0, z * cell]), cell, (int(n[0]), int(n[1]), int(k))
        pr.run(*[int(-(-q // 8)) for q in (n[0], n[1], k)])
        ctx.finish()
        out[z:z + k] = np.frombuffer(buf.read(int(n[0] * n[1] * k) * 4), "f4").reshape(k, n[1], n[0])
    return out, lo


def mesh(part, cell, islands=.02):
    """(points, triangles, outward) of a part. Loose crumbs smaller than a share of the whole are dropped. Kept until the sculpt changes."""
    key = hashlib.sha1((lists() + (HERE / "sculpt.glsl").read_text() + str(BOX[part]) + f"{cell}{islands}").encode()).hexdigest()[:12]
    f = OUT / "parts" / f"{part}_{key}.npz"
    if f.exists():
        q = np.load(f)
        return q["P"], q["I"]
    P, I = _mesh(part, cell, islands)
    f.parent.mkdir(parents=True, exist_ok=True)
    np.savez(f, P=P, I=I)
    return P, I


def _mesh(part, cell, islands):
    v, lo = grid(part, cell)
    for ax in range(3):                                                         # closed at the edge of its box
        s = [slice(None)] * 3
        for e in (0, -1):
            s[ax] = e
            v[tuple(s)] = np.maximum(v[tuple(s)], cell)
    P, I, _, _ = measure.marching_cubes(v, 0.0)
    P = P[:, ::-1] * cell + lo
    a, b, c = P[I[:, 0]], P[I[:, 1]], P[I[:, 2]]
    if np.einsum("ij,ij->", a - lo, np.cross(b - lo, c - lo)) < 0:
        I = I[:, ::-1]
    if islands:
        from scipy.sparse import coo_matrix
        from scipy.sparse.csgraph import connected_components
        e = np.concatenate([I[:, :2], I[:, 1:]])
        lab = connected_components(coo_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), shape=(len(P), len(P))), directed=False)[1]
        size = np.bincount(lab)
        I = I[(size[lab] > islands * size.max())[I[:, 0]]]
        u, I = np.unique(I, return_inverse=True)
        P, I = P[u], I.reshape(-1, 3)
    return P, I


def look(part, P, N=None, eps=.004):
    """Normal, piece of the limb and material weights at points."""
    q = np.zeros((len(P), 8), "f4")
    q[:, :3] = P
    return _run(part, "look", q, 12, eps)


def dist(part, P):
    """How far outside the sculpt points are; below 0 inside it. Only near its surface is this a true length."""
    q = np.zeros((len(P), 8), "f4")
    q[:, :3] = P
    return _run(part, "dist", q, 1, 0.0)[:, 0]


def paint(part, P, N, sky, eps, reach):
    """[surface point, glow], [normal], [colour, wet], [ao, roughness, shine] of the full sculpt under each point of the thin mesh."""
    q = np.c_[P, sky, N, np.zeros(len(P))].astype("f4")
    return _run(part, "paint", q, 16, eps, reach)


def _run(part, kernel, q, width, eps, reach=None, chunk=1 << 19):
    ctx, pr = context(), program(part, kernel)
    out = np.empty((len(q), width), "f4")
    a, b = ctx.buffer(reserve=chunk * 32), ctx.buffer(reserve=chunk * width * 4)
    a.bind_to_storage_buffer(0), b.bind_to_storage_buffer(1)
    pr["eps"] = eps
    if reach is not None:
        pr["reach"] = reach
    for s in range(0, len(q), chunk):
        k = min(chunk, len(q) - s)
        a.write(q[s:s + k].tobytes())
        pr["count"] = k
        pr.run(-(-k // 256))
        ctx.finish()
        out[s:s + k] = np.frombuffer(b.read(k * width * 4), "f4").reshape(k, width)
    return out
