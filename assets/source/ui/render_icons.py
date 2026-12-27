"""Ability icon layers: Scoriath in his own clips. compose.py puts the fire round them.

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
    "barrier": ("idle", 0.0, "Head", (0, 0, -0.30), 0, -6, 2.5),
    "ult": ("idle", 0.0, "Head", (0, 0, 0.10), 0, -16, 1.45),
}


def shield():
    """The barrier: a great shield of obsidian plates over a molten core, in a thick iron-dark rim. 2 wide, facing -Y."""
    def material(name, colour, rough, glow=None, strength=0.0):
        m = bpy.data.materials.new(name)
        m.use_nodes = True
        p = m.node_tree.nodes["Principled BSDF"]
        p.inputs["Base Color"].default_value = (*colour, 1)
        p.inputs["Roughness"].default_value = rough
        if glow:
            p.inputs["Emission Color"].default_value = (*glow, 1)
            p.inputs["Emission Strength"].default_value = strength
        return m

    def weathered(m, bumps, cracks=0.0):
        """Broken rock; with `cracks`, the melt shows through it as it does through his own skin."""
        n, link = m.node_tree.nodes, m.node_tree.links.new
        p = n["Principled BSDF"]
        at = n.new("ShaderNodeTexCoord").outputs["Object"]
        rough = n.new("ShaderNodeTexNoise")
        rough.inputs["Scale"].default_value, rough.inputs["Detail"].default_value = 5.0, 9.0
        link(at, rough.inputs["Vector"])
        bump = n.new("ShaderNodeBump")
        bump.inputs["Strength"].default_value, bump.inputs["Distance"].default_value = bumps, 0.12
        link(rough.outputs[0], bump.inputs["Height"])
        link(bump.outputs[0], p.inputs["Normal"])
        if cracks > 0:
            bend = n.new("ShaderNodeMixRGB")
            bend.inputs[0].default_value = 0.10
            link(at, bend.inputs[1])
            link(rough.outputs[1], bend.inputs[2])
            cells = n.new("ShaderNodeTexVoronoi")
            cells.feature = "DISTANCE_TO_EDGE"
            cells.inputs["Scale"].default_value = 3.4
            link(bend.outputs[0], cells.inputs["Vector"])
            ramp = n.new("ShaderNodeValToRGB")
            ramp.color_ramp.elements[0].position, ramp.color_ramp.elements[0].color = 0.0, (1.0, 0.42, 0.06, 1)
            ramp.color_ramp.elements[1].position, ramp.color_ramp.elements[1].color = cracks, (0, 0, 0, 1)
            link(cells.outputs[0], ramp.inputs[0])
            link(ramp.outputs[0], p.inputs["Emission Color"])
            p.inputs["Emission Strength"].default_value = 1.7
        return m

    rock = weathered(material("obsidian", (0.022, 0.019, 0.022), 0.42), 0.55, 0.045)
    iron = weathered(material("rim", (0.075, 0.060, 0.056), 0.42), 0.35)
    lava = material("core", (0.1, 0.01, 0.0), 0.8, (1.0, 0.30, 0.035), 2.6)

    # Half of the outline, from the middle of the top edge to the point.
    half = [(0.0, 1.00), (0.34, 0.93), (0.66, 0.90), (0.98, 1.02), (1.00, 0.62), (0.97, 0.22), (0.86, -0.20), (0.66, -0.60), (0.38, -0.94), (0.0, -1.24)]
    outline = half + [(-x, z) for x, z in reversed(half[1:-1])]

    def bulge(x, z):  # it curves away from us at its sides, with a ridge down the middle
        return 0.34 * x * x + 0.06 * z * z - 0.10 * max(0.0, 1 - abs(x) / 0.30)

    def mesh(name, mat, bm, bend=True):
        if bend:
            for v in bm.verts:
                v.co.y += bulge(v.co.x, v.co.z)
        me = bpy.data.meshes.new(name)
        bm.to_mesh(me)
        me.materials.append(mat)
        o = bpy.data.objects.new(name, me)
        bpy.context.scene.collection.objects.link(o)
        return o

    def sheet():
        bm = bmesh.new()
        bm.faces.new([bm.verts.new((x * 0.95, 0, z * 0.95)) for x, z in outline])
        return bm

    def slice_all(bm, planes):
        for co, no in planes:
            bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=co, plane_no=no)

    # Few and large plates: a ridge, and two broken bands across it.
    seams = [((0, 0, 0), (1, 0, 0)), ((0, 0, 0.30), (0.34, 0, 1)), ((0, 0, 0.30), (-0.34, 0, 1)), ((0, 0, -0.42), (0.42, 0, 1)), ((0, 0, -0.42), (-0.42, 0, 1))]
    bm = sheet()
    for (co, no), side in zip(seams, (0, 1, -1, 1, -1)):
        geom = [f for f in bm.faces if side == 0 or f.calc_center_median().x * side > 0]
        geom += list({e for f in geom for e in f.edges}) + list({v for f in geom for v in f.verts})
        bmesh.ops.bisect_plane(bm, geom=geom, plane_co=co, plane_no=no)
    bmesh.ops.split_edges(bm, edges=[e for e in bm.edges if len(e.link_faces) > 1])
    rng = random.Random(3)
    for f in bm.faces:
        c = f.calc_center_median()
        for v in f.verts:
            d = v.co - c
            v.co = c + d * max(0.5, 1 - 0.040 / max(d.length, 0.1))
            v.co.y -= 0.05 + rng.uniform(0.0, 0.03)
    plates = mesh("plates", rock, bm)
    solid = plates.modifiers.new("t", "SOLIDIFY")
    solid.thickness = 0.12
    bevel = plates.modifiers.new("b", "BEVEL")
    bevel.width, bevel.segments = 0.035, 2

    bm = sheet()  # the melt behind them, cut fine enough to bend with the shield
    slice_all(bm, [((x / 8, 0, 0), (1, 0, 0)) for x in range(-7, 8)] + [((0, 0, z / 5), (0, 0, 1)) for z in range(-6, 5)])
    mesh("core", lava, bm)

    path = bpy.data.curves.new("rim", "CURVE")
    path.dimensions = "3D"
    path.bevel_depth, path.bevel_resolution = 0.092, 1
    line = path.splines.new("POLY")
    fine = []
    for (ax, az), (bx, bz) in zip(outline, outline[1:] + outline[:1]):
        fine += [(ax + (bx - ax) * k / 4, az + (bz - az) * k / 4) for k in range(4)]
    line.points.add(len(fine) - 1)
    for q, (x, z) in zip(line.points, fine):
        q.co = (x, bulge(x, z) - 0.07, z, 1)
    line.use_cyclic_u = True
    path.materials.append(iron)
    bpy.context.scene.collection.objects.link(bpy.data.objects.new("rim", path))

    for x, z in ((0, 0.98), (0.92, 0.92), (-0.92, 0.92), (0.92, 0.10), (-0.92, 0.10), (0, -1.16)):  # rivets
        bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=2, radius=0.085, location=(x, bulge(x, z) - 0.14, z))
        bpy.context.object.data.materials.append(iron)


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
        s.reset(SIZE, 32)
        c = Vector((0, 0, -0.10))
        shield()
        s.camera(c, 0, 4, 5.5)
        s.light("AREA", c + Vector((-2.2, -3.0, 3.0)), 330, (0.66, 0.80, 1.0), 1.4, c)
        s.light("AREA", c + Vector((3.0, -1.0, 1.2)), 230, (1.0, 0.46, 0.14), 1.0, c)
        s.light("AREA", c + Vector((-3.0, -0.6, -0.6)), 170, (1.0, 0.42, 0.12), 1.0, c)
        s.render(OUT / "barrier_shield.png")
