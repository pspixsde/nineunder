"""Ability icon layers: Scoriath in his own clips. compose_icons.py puts the fire round them.

    blender -b --factory-startup -P assets/source/ui/render_icons.py -- <layer dir> [name ...]
"""
import math
import random
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bmesh
import bpy
from mathutils import Vector

import scoriath_scene as s

args = sys.argv[sys.argv.index("--") + 1:]
OUT, ONLY = Path(args[0]).resolve(), args[1:]
SIZE = 512

# name: clip, time, bone it frames, offset, yaw, pitch, distance
SHOTS = {
    "wave": ("lava_wave", 0.21, "spine_03", (0, 0, -0.62), 0, 6, 3.35),
    "dash": ("dash_fwd", 0.14, "spine_03", (-0.42, -0.30, -0.22), 48, 6, 4.0),
    "barrier": ("idle", 0.0, "spine_03", (0, 0, 0.06), 0, 2, 4.0),
    "ult": ("idle", 0.0, "Head", (0, 0, 0.10), 0, -16, 1.45),
}


def shell(centre, radius):
    """The barrier: obsidian plates on a sphere, open towards the camera."""
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=2, radius=radius)
    rng = random.Random(4)
    bmesh.ops.split_edges(bm, edges=bm.edges[:])
    for f in list(bm.faces):
        c = f.calc_center_median()
        n = c.normalized()
        front = math.degrees(math.acos(max(-1.0, min(1.0, -n.y))))
        if front < 50 or front > 88:
            bm.faces.remove(f)
            continue
        k = rng.uniform(0.80, 0.95)
        lift = rng.uniform(0.97, 1.05)
        for v in f.verts:
            v.co = (c + (v.co - c) * k) * lift
    loose = [v for v in bm.verts if not v.link_faces]
    bmesh.ops.delete(bm, geom=loose, context="VERTS")
    me = bpy.data.meshes.new("shell")
    bm.to_mesh(me)
    o = bpy.data.objects.new("shell", me)
    o.location = centre
    o.scale = (0.92, 0.92, 1.0)
    bpy.context.scene.collection.objects.link(o)
    solid = o.modifiers.new("t", "SOLIDIFY")
    solid.thickness = 0.13
    solid.material_offset_rim = 1
    bev = o.modifiers.new("b", "BEVEL")
    bev.width = 0.02
    rock = bpy.data.materials.new("obsidian")
    rock.use_nodes = True
    b = rock.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (0.02, 0.016, 0.018, 1)
    b.inputs["Roughness"].default_value = 0.22
    hot = bpy.data.materials.new("rim")
    hot.use_nodes = True
    h = hot.node_tree.nodes["Principled BSDF"]
    h.inputs["Emission Color"].default_value = (1.0, 0.22, 0.025, 1)
    h.inputs["Emission Strength"].default_value = 1.5
    me.materials.append(rock)
    me.materials.append(hot)
    return o


for name, (clip, t, bone, off, yaw, pitch, dist) in SHOTS.items():
    if ONLY and name not in ONLY:
        continue
    s.reset(SIZE, 20)
    arm, body = s.load(2.6 if name == "ult" else 1.9)
    s.pose(arm, clip, t)
    c = s.bone(arm, bone) + Vector(off)
    s.camera(c, yaw, pitch, dist)
    # A cold key from above, fire from behind on both sides: the silhouette carries the icon.
    s.light("AREA", c + Vector((-1.6, -2.6, 2.8)), 210, (0.62, 0.78, 1.0), 1.5, c)
    s.light("AREA", c + Vector((2.6, 1.9, 1.0)), 620, (1.0, 0.42, 0.12), 1.2, c)
    s.light("AREA", c + Vector((-2.6, 1.9, 0.8)), 620, (1.0, 0.42, 0.12), 1.2, c)
    if name == "wave":
        for side in ("hand_l", "hand_r"):
            s.light("POINT", s.bone(arm, side) + Vector((0, -0.45, -0.25)), 60, (1.0, 0.45, 0.1), 0.2)
    if name == "ult":
        s.light("POINT", c + Vector((0, -0.7, -0.55)), 26, (1.0, 0.5, 0.15), 0.2)
    s.render(OUT / f"{name}.png")
    if name == "barrier":
        body.hide_render = True
        shell(c, 1.36)
        s.render(OUT / "barrier_shell.png")
