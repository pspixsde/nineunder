"""Render the saved game mesh (EEVEE): front / three-quarter / back, dark stage, ember bloom.

Usage: blender -b assets/source/character/chr_scoriath/chr_scoriath_model.blend \
           -P assets/source/character/chr_scoriath/render_review.py -- OUT_DIR
"""
import json
import sys
from pathlib import Path

import bpy
from mathutils import Vector

out = Path(sys.argv[sys.argv.index("--") + 1])
out.mkdir(parents=True, exist_ok=True)
scene = bpy.context.scene
scene.render.engine = "BLENDER_EEVEE_NEXT"
for mat in bpy.data.materials:  # the game shows the emissive map x8 (rig_and_export.EMISSIVE_STRENGTH)
    for node in (mat.node_tree.nodes if mat.use_nodes else []):
        if node.type == "BSDF_PRINCIPLED":
            node.inputs["Emission Strength"].default_value = 8.0
scene.eevee.use_bloom = True if hasattr(scene.eevee, "use_bloom") else None
scene.render.resolution_x, scene.render.resolution_y = 900, 1100
world = bpy.data.worlds.new("w")
world.use_nodes = True
world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.03, 0.035, 0.045, 1)
world.node_tree.nodes["Background"].inputs["Strength"].default_value = 1.0
scene.world = world
scene.view_settings.view_transform = "AgX"
scene.view_settings.look = "AgX - Punchy"
for name, loc, energy, col in (("key", (2.5, -3, 4), 3.0, (0.75, 0.8, 0.95)), ("rim", (-2.5, 3, 3), 4.0, (1.0, 0.55, 0.3))):
    ld = bpy.data.lights.new(name, "SUN")
    ld.energy = energy
    ld.color = col
    lo = bpy.data.objects.new(name, ld)
    scene.collection.objects.link(lo)
    lo.rotation_euler = (Vector((0, 0, 1.2)) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
cam_data = bpy.data.cameras.new("cam")
cam_data.lens = 70
cam = bpy.data.objects.new("cam", cam_data)
scene.collection.objects.link(cam)
scene.camera = cam
target = Vector((0, 0, 1.15))
head = Vector(json.loads((Path(__file__).resolve().parent / "skeleton.json").read_text())["joints"]["head"])
for tag, d in (("front", Vector((0, -1, 0.05))), ("three_q", Vector((0.75, -1, 0.15))), ("back", Vector((0.3, 1, 0.1))), ("face", None)):
    if d is None:
        cam.location = head + Vector((0.25, -1.1, 0.05))
        cam.rotation_euler = (head - cam.location).to_track_quat("-Z", "Y").to_euler()
    else:
        cam.location = target + d.normalized() * 6.2
        cam.rotation_euler = (target - cam.location).to_track_quat("-Z", "Y").to_euler()
    scene.render.filepath = str(out / f"{tag}.png")
    bpy.ops.render.render(write_still=True)
