"""HUD frames: basalt plates over a molten seam, like Scoriath's own body.

Every frame is rendered twice from straight above: `<name>_rock` (cold) and `<name>_heat` (only
what glows). The HUD lays the heat over the rock and fades it, so a frame cools and reheats.

    blender -b --factory-startup -P assets/source/ui/render_frames.py -- <layer dir> [name ...]
"""
import math
import random
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bmesh
import bpy
from mathutils import Vector, noise

import scoriath_scene as s

args = sys.argv[sys.argv.index("--") + 1:]
OUT, ONLY = Path(args[0]).resolve(), args[1:]


def rock_material():
    m = bpy.data.materials.new("basalt")
    m.use_nodes = True
    n, link = m.node_tree.nodes, m.node_tree.links.new
    b = n["Principled BSDF"]
    co = n.new("ShaderNodeTexCoord")
    big = n.new("ShaderNodeTexNoise")
    big.inputs["Scale"].default_value, big.inputs["Detail"].default_value = 5.0, 8.0
    ramp = n.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position, ramp.color_ramp.elements[0].color = 0.32, (0.018, 0.016, 0.018, 1)
    ramp.color_ramp.elements[1].position, ramp.color_ramp.elements[1].color = 0.75, (0.115, 0.105, 0.105, 1)
    fine = n.new("ShaderNodeTexNoise")
    fine.inputs["Scale"].default_value, fine.inputs["Detail"].default_value = 16.0, 8.0
    bump = n.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value, bump.inputs["Distance"].default_value = 0.65, 0.05
    link(co.outputs["Object"], big.inputs["Vector"])
    link(co.outputs["Object"], fine.inputs["Vector"])
    link(big.outputs[0], ramp.inputs[0])
    link(ramp.outputs[0], b.inputs["Base Color"])
    link(fine.outputs[0], bump.inputs["Height"])
    link(bump.outputs[0], b.inputs["Normal"])
    b.inputs["Roughness"].default_value = 0.46
    return m


def seam_material():
    m = bpy.data.materials.new("seam")
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (0.012, 0.009, 0.009, 1)
    co = nt.nodes.new("ShaderNodeTexCoord")
    t = nt.nodes.new("ShaderNodeTexNoise")
    t.inputs["Scale"].default_value, t.inputs["Detail"].default_value = 4.5, 3.0
    k = nt.nodes.new("ShaderNodeMath")
    k.operation = "MULTIPLY_ADD"
    k.inputs[1].default_value, k.inputs[2].default_value = 1.3, 0.12
    nt.links.new(co.outputs["Object"], t.inputs["Vector"])
    nt.links.new(t.outputs[0], k.inputs[0])
    nt.links.new(s.lava_ramp(nt, k.outputs[0]), b.inputs["Emission Color"])
    return m


def plate(outline, height, seed, mat, crown=0.35):
    """A chipped slab: `outline` (counter-clockwise, xy) lifted, bevelled, then worn by noise."""
    bm = bmesh.new()
    low = [bm.verts.new((x, y, 0.0)) for x, y in outline]
    cx = sum(p[0] for p in outline) / len(outline)
    cy = sum(p[1] for p in outline) / len(outline)
    top = [bm.verts.new((x + (cx - x) * crown * 0.35, y + (cy - y) * crown * 0.35, height)) for x, y in outline]
    count = len(outline)
    for i in range(count):
        j = (i + 1) % count
        bm.faces.new((low[i], low[j], top[j], top[i]))
    bm.faces.new(top)
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4])
    bmesh.ops.subdivide_edges(bm, edges=bm.edges[:], cuts=5, use_grid_fill=True)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    off = Vector((seed * 3.1, seed * 1.7, 0.0))
    for v in bm.verts:
        d = noise.noise_vector(v.co * 3.2 + off) * 0.045 + noise.noise_vector(v.co * 9.0 + off) * 0.018
        chip = noise.cell(v.co * 5.0 + off)
        v.co += d
        if v.co.z > height * 0.55:
            v.co.z += (chip - 0.5) * height * 0.22
    me = bpy.data.meshes.new("plate")
    bm.to_mesh(me)
    me.materials.append(mat)
    o = bpy.data.objects.new("plate", me)
    bpy.context.scene.collection.objects.link(o)
    return o


def arc(a0, a1, r0, r1, rng, steps=6, jag=0.022, skew=(0.0, 0.0)):
    """Outline of a ring segment, angles in degrees, edges knocked about; `skew` slants its two ends."""
    pts = []
    for i in range(steps + 1):
        a = math.radians(a0 + skew[0] + (a1 + skew[1] - a0 - skew[0]) * i / steps)
        r = r1 + rng.uniform(-jag, jag)
        pts.append((math.cos(a) * r, math.sin(a) * r))
    for i in range(steps, -1, -1):
        a = math.radians(a0 + (a1 - a0) * i / steps)
        r = r0 + rng.uniform(-jag, jag) * 0.4
        pts.append((math.cos(a) * r, math.sin(a) * r))
    return pts


def seam_ring(r0, r1, mat, z=0.05):
    bm = bmesh.new()
    n = 160
    ring = [[bm.verts.new((math.cos(2 * math.pi * i / n) * r, math.sin(2 * math.pi * i / n) * r, z)) for i in range(n)]
            for r in (r0, r1)]
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new((ring[0][i], ring[1][i], ring[1][j], ring[0][j]))
    return finish(bm, mat)


def finish(bm, mat):
    me = bpy.data.meshes.new("seam")
    bm.to_mesh(me)
    me.materials.append(mat)
    o = bpy.data.objects.new("seam", me)
    bpy.context.scene.collection.objects.link(o)
    return o


def ring(seed, count, r0, r1, gap, spikes=()):
    """Plates round a circle; `spikes` = (angle, reach, width): horns of rock growing out of it."""
    rng = random.Random(seed)
    rock, seam = rock_material(), seam_material()
    cuts = [360.0 * i / count + rng.uniform(-0.36, 0.36) * 360.0 / count for i in range(count)]
    skew = [rng.uniform(-7.0, 7.0) for _ in range(count)]
    for i in range(count):
        j = (i + 1) % count
        a0, a1 = cuts[i] + gap / 2, (cuts[j] + (360.0 if j == 0 else 0.0)) - gap / 2
        plate(arc(a0, a1, r0 + 0.035 + rng.uniform(0, 0.014), r1 + rng.uniform(-0.035, 0.03), rng, skew=(skew[i], skew[j])),
              rng.uniform(0.15, 0.24), seed + i, rock)
    for k, (ang, reach, width) in enumerate(spikes):
        a = math.radians(ang)
        d, n = Vector((math.cos(a), math.sin(a))), Vector((-math.sin(a), math.cos(a)))
        base = d * (r1 - 0.09)
        tip = d * (r1 + reach) + n * reach * 0.22 * (1 if math.cos(a) < 0 else -1)
        mid = d * (r1 + reach * 0.45)
        pts = [base - n * width, mid - n * width * 0.55, tip, mid + n * width * 0.55, base + n * width]
        plate([tuple(p) for p in pts], 0.30, seed + 50 + k, rock, 0.8)
    seam_ring(r0, r1 - 0.05, seam)
    return seam


def bar(seed):
    """The vitals trough, x -4..4: plates above and below a slot, a wedge at each end."""
    rng = random.Random(seed)
    rock, seam = rock_material(), seam_material()
    inner, outer = 0.225, 0.385
    for side in (1, -1):
        x, lean, k = -3.66, 0.0, 0
        while x < 3.5:
            w = min(rng.uniform(0.45, 1.5), 3.66 - x)
            x1 = x + w
            next_lean = rng.uniform(-0.10, 0.10)
            hi = [outer + rng.uniform(-0.045, 0.05) for _ in range(4)]
            lo = inner + 0.022
            pts = [(x + 0.012, lo), ((x + x1) / 2, lo + rng.uniform(0, 0.012)), (x1 - 0.012, lo)]
            pts += [(x1 - 0.012 + next_lean, hi[0]), (x + w * 0.66, hi[1]), (x + w * 0.33, hi[2]), (x + 0.012 + lean, hi[3])]
            if side < 0:
                pts = [(p[0], -p[1]) for p in reversed(pts)]
            plate(pts, rng.uniform(0.13, 0.20), seed + k + (40 if side < 0 else 0), rock)
            x, lean, k = x1, next_lean, k + 1
    plate([(-3.63, -0.38), (-3.57, 0.0), (-3.63, 0.40), (-3.76, 0.52), (-3.86, 0.18), (-3.98, 0.0), (-3.86, -0.20), (-3.76, -0.50)], 0.32, seed + 90, rock)
    plate([(3.60, 0.34), (3.55, 0.0), (3.60, -0.34), (3.72, -0.24), (3.99, 0.0), (3.72, 0.26)], 0.28, seed + 91, rock)
    bm = bmesh.new()
    for y0, y1 in ((inner, outer - 0.05), (-outer + 0.05, -inner)):
        bm.faces.new([bm.verts.new(p) for p in ((-3.6, y0, 0.05), (3.6, y0, 0.05), (3.6, y1, 0.05), (-3.6, y1, 0.05))])
    finish(bm, seam)
    return seam


def slag(seed):
    """One round of the clip: a lump torn off him, molten in the cracks."""
    m = rock_material()
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    co = nt.nodes.new("ShaderNodeTexCoord")
    v = nt.nodes.new("ShaderNodeTexVoronoi")
    v.feature = "DISTANCE_TO_EDGE"
    v.inputs["Scale"].default_value = 2.3
    k = nt.nodes.new("ShaderNodeMapRange")
    k.inputs["From Min"].default_value, k.inputs["From Max"].default_value = 0.0, 0.17
    k.inputs["To Min"].default_value, k.inputs["To Max"].default_value = 1.0, 0.0
    nt.links.new(co.outputs["Object"], v.inputs["Vector"])
    nt.links.new(v.outputs[0], k.inputs[0])
    nt.links.new(s.lava_ramp(nt, k.outputs[0]), b.inputs["Emission Color"])
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=5, radius=0.78)
    off = Vector((seed * 2.3, 0.7, 1.9))
    for q in bm.verts:
        d = q.co.normalized()
        q.co += d * (noise.noise(d * 1.6 + off) * 0.30 + (noise.cell(d * 2.6 + off) - 0.5) * 0.10 + noise.noise(d * 6.0 + off) * 0.05)
    finish(bm, m)
    return m


FRAMES = {  # name: (builder, width px, height px, ortho width)
    "ring": (lambda: ring(3, 15, 0.80, 0.985, 1.5), 512, 512, 2.3),
    "ring_level": (lambda: ring(21, 17, 0.82, 0.97, 1.4, ((90, 0.16, 0.10), (270, 0.16, 0.10), (0, 0.13, 0.08), (180, 0.13, 0.08))), 512, 512, 2.3),
    "ring_ult": (lambda: ring(8, 17, 0.72, 0.90, 1.6, ((90, 0.24, 0.12), (57, 0.21, 0.10), (123, 0.21, 0.10), (24, 0.14, 0.08), (156, 0.14, 0.08), (270, 0.13, 0.11))), 640, 640, 2.4),
    "bar": (lambda: bar(5), 1280, 176, 8.0),
    "slag": (lambda: slag(2), 128, 128, 2.1),
}

for name, (build, w, h, ortho) in FRAMES.items():
    if ONLY and name not in ONLY:
        continue
    sc = s.reset(w, 24)
    sc.render.resolution_y = h
    seam = build()
    cam = s.camera((0, 0, 0), 0, 90, 6, roll=180.0)
    cam.data.type, cam.data.ortho_scale = "ORTHO", ortho
    key = s.light("SUN", (0, 0, 5), 5.5, (0.80, 0.88, 1.0), 1, None)
    key.rotation_euler = Vector((1.1, -1.5, -1.25)).to_track_quat("-Z", "Y").to_euler()
    fill = s.light("SUN", (0, 0, 5), 1.6, (1.0, 0.55, 0.28), 1, None)
    fill.rotation_euler = Vector((-1.0, 1.4, -0.7)).to_track_quat("-Z", "Y").to_euler()
    strength = seam.node_tree.nodes["Principled BSDF"].inputs["Emission Strength"]
    strength.default_value = 0.0
    s.render(OUT / f"{name}_rock.png")
    key.hide_render = fill.hide_render = True
    sc.world.node_tree.nodes["Background"].inputs[1].default_value = 0.0
    strength.default_value = 2.2
    s.render(OUT / f"{name}_heat.png")
