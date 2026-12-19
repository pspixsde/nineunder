"""Shared creature skinning, contact renders and GLB validation. Blender Z up, -Y forward."""
import json
import struct
import sys
from pathlib import Path

import bpy
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).parent / "chr_scoriath"))
import rig_and_export as ual


def add_bone(rig, name, a, b, parent=None):
    bone = rig.data.edit_bones.new(name)
    bone.head, bone.tail = a, b
    if parent:
        bone.parent = rig.data.edit_bones[parent]
    bone.use_deform = bool(parent)
    return bone


def bind(mesh, rig, hound=False):
    def rigid(tag, c):
        side = "_l" if c.x > 0 else "_r"
        if tag.startswith("jaw"):
            return "jaw"
        if tag == "ear":
            return "ear" + side
        if tag == "ink":
            return "spine_01" if c.z > 1 else "pelvis"
        if tag == "claws":
            if c.z > .1:
                return "front_paw"+side
            return ("front_toe" if c.y < 0 else "hind_toe") + side
        if tag == "talons":
            return ("hand" if c.z > .4 else "ball") + side
        return "head" if hound else "Head"

    def cleanup(obj):
        names = {vg.index: vg.name for vg in obj.vertex_groups}

        def region(name):
            if name.startswith(("front_", "hind_")):
                return name.split("_")[0] + name[-1]
            return "core"

        for v in obj.data.vertices:
            top = names[max(v.groups, key=lambda g: g.weight).group]
            limb = region(top)
            drop = []
            for g in v.groups:
                n = names[g.group]
                if limb == region(n):
                    continue
                if limb == "core" and n.startswith(("front_scapula", "front_upper", "hind_thigh")):
                    continue
                if limb.startswith("front") and n in ("chest", "spine_3", "neck_1"):
                    continue
                if limb.startswith("hind") and n in ("pelvis", "spine_1"):
                    continue
                drop.append(g.group)
            for i in drop:
                obj.vertex_groups[i].remove([v.index])

    ual.skin(mesh, rig, rigid, cleanup if hound else None)
    for v in mesh.data.vertices:
        assert 1 <= len(v.groups) <= 4 and abs(sum(g.weight for g in v.groups)-1) < .001
    # Match the review renders.
    for node in mesh.active_material.node_tree.nodes:
        if node.type == "BSDF_PRINCIPLED":
            node.inputs["Emission Strength"].default_value = 1.0


def sheets(rig, clips, folder, hound):
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.light = "STUDIO"
    scene.display.shading.color_type = "TEXTURE"
    scene.render.resolution_x, scene.render.resolution_y = (440, 290) if hound else (340, 380)
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    cam = bpy.data.objects.new("review", bpy.data.cameras.new("review"))
    scene.collection.objects.link(cam)
    scene.camera = cam
    cam.data.type = "ORTHO"
    cam.location = (5, -2.6, 1.6) if hound else (3.5, -5, 1.8)
    for name, act in clips.items():
        rig.animation_data.action = act
        center = Vector((0, .08, .73) if hound else (0, 0, .92))
        cam.data.ortho_scale = 3.25 if hound else 2.25
        if name == "death":
            cam.data.ortho_scale += .65
        cam.rotation_euler = (center - cam.location).to_track_quat("-Z", "Y").to_euler()
        for i in range(8):
            scene.frame_set(round(ual.action_end(act)*i/7))
            scene.render.filepath = str(folder / f"{name}_{i}.png")
            bpy.ops.render.render(write_still=True)
    rig.animation_data.action = None
    bpy.data.objects.remove(cam, do_unlink=True)


def check(path, clips, hound):
    data = path.read_bytes()
    length = struct.unpack_from("<I", data, 12)[0]
    doc = json.loads(data[20:20+length])
    assert len(doc["skins"]) == 1
    assert {a["name"] for a in doc["animations"]} == set(clips)
    tris, height = 0, 0
    for m in doc["meshes"]:
        for p in m["primitives"]:
            tris += doc["accessors"][p["indices"]]["count"] // 3
            for attr, fmt in (("POSITION", "3f"), ("WEIGHTS_0", "4f")):
                a = doc["accessors"][p["attributes"][attr]]
                view = doc["bufferViews"][a["bufferView"]]
                base = 28+length+view.get("byteOffset", 0)+a.get("byteOffset", 0)
                stride = view.get("byteStride", struct.calcsize(fmt))
                for i in range(a["count"]):
                    value = struct.unpack_from("<"+fmt, data, base+i*stride)
                    if attr == "POSITION":
                        if not hound or .17 < value[2] < .30:
                            height = max(height, value[1])
                    else:
                        assert abs(sum(value)-1) < .001
    print("GLB", path.name, tris, "triangles, height/shoulder", height, "m", flush=True)
    assert tris <= (15000 if hound else 12000)
    assert abs(height-1.10) <= .033 if hound else abs(height-1.80) <= .036


def finish(folder, rig, mesh, clips, speeds):
    hound = mesh.name == "hellhound"
    args = ual.args()
    if "--sheets" in args:
        sheets(rig, clips, Path(args[args.index("--sheets")+1]).resolve(), hound)
    path = ual.OUT.with_name(folder.name + ".glb")
    ual.export(rig, mesh, clips, path)
    check(path, clips, hound)
    meta = {"fps": ual.FPS, **{n+"_speed": round(s, 3) for n, s in speeds.items()},
            "clips": {n: round(ual.action_end(a)/ual.FPS, 3) for n, a in clips.items()}}
    print(meta, flush=True)
    (folder / "clips.json").write_text(json.dumps(meta, indent=2)+"\n")
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(folder / (folder.name+"_rigged.blend")), compress=True)
