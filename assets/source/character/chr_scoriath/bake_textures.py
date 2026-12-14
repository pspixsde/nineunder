"""Game mesh + texture bake for Scoriath (called from build_model.py, inside Blender).

high: the plated, remeshed body + parts (colour attributes albedo / emissive / orm)
low:  the smooth body decimated to budget + the same parts, one UV atlas

Bakes (Cycles, selected -> active): base colour, emissive (sRGB), ORM, tangent normal.
"""

from __future__ import annotations

import math
from pathlib import Path

import bpy

TEX = 2048
LOW_BODY_TRIS = 17000


def _select_only(objs, active) -> None:
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = active


def make_low_body(smooth_mesh: bpy.types.Mesh) -> bpy.types.Object:
    ob = bpy.data.objects.new("low_body", smooth_mesh)
    bpy.context.scene.collection.objects.link(ob)
    tris = sum(len(p.vertices) - 2 for p in smooth_mesh.polygons)
    mod = ob.modifiers.new("dec", "DECIMATE")
    mod.decimate_type = "COLLAPSE"
    mod.ratio = min(1.0, LOW_BODY_TRIS / max(tris, 1))
    mod.use_collapse_triangulate = True
    dg = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new_from_object(ob.evaluated_get(dg))
    ob.modifiers.clear()
    ob.data = me
    for p in me.polygons:
        p.use_smooth = True
    return ob


def join(objs, name: str) -> bpy.types.Object:
    _select_only(objs, objs[0])
    bpy.ops.object.join()
    ob = bpy.context.view_layer.objects.active
    ob.name = name
    ob.data.name = name
    return ob


def unwrap(ob: bpy.types.Object) -> None:
    _select_only([ob], ob)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(60.0), island_margin=0.002, area_weight=0.0,
                             scale_to_bounds=False)
    bpy.ops.uv.pack_islands(margin=0.002, rotate=True)
    bpy.ops.object.mode_set(mode="OBJECT")


def _use_gpu() -> None:
    prefs = bpy.context.preferences.addons["cycles"].preferences
    for kind in ("OPTIX", "CUDA"):
        try:
            prefs.compute_device_type = kind
            prefs.get_devices()
            if any(d.type == kind for d in prefs.devices):
                for d in prefs.devices:
                    d.use = d.type == kind
                bpy.context.scene.cycles.device = "GPU"
                print(f"bake: Cycles on {kind}")
                return
        except TypeError:
            continue
    print("bake: Cycles on CPU")


def _attr_emission_material(attr: str) -> bpy.types.Material:
    mat = bpy.data.materials.get(f"bake_{attr}") or bpy.data.materials.new(f"bake_{attr}")
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    a = nt.nodes.new("ShaderNodeAttribute")
    a.attribute_name = attr
    e = nt.nodes.new("ShaderNodeEmission")
    o = nt.nodes.new("ShaderNodeOutputMaterial")
    nt.links.new(a.outputs["Color"], e.inputs["Color"])
    nt.links.new(e.outputs["Emission"], o.inputs["Surface"])
    return mat


def _target_material(low: bpy.types.Object) -> tuple[bpy.types.Material, bpy.types.ShaderNodeTexImage]:
    mat = bpy.data.materials.new("scoriath")
    mat.use_nodes = True
    node = mat.node_tree.nodes.new("ShaderNodeTexImage")
    mat.node_tree.nodes.active = node
    low.data.materials.clear()
    low.data.materials.append(mat)
    return mat, node


def bake_all(high_objs, low: bpy.types.Object, out_dir: Path) -> dict[str, Path]:
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    _use_gpu()
    scene.cycles.samples = 4
    bake = scene.render.bake
    bake.use_selected_to_active = True
    bake.cage_extrusion = 0.03
    bake.max_ray_distance = 0.08
    bake.margin = 8
    _mat, node = _target_material(low)
    outputs: dict[str, Path] = {}
    out_dir.mkdir(parents=True, exist_ok=True)

    jobs = [("albedo", "EMIT", "sRGB"), ("emissive", "EMIT", "sRGB"), ("orm", "EMIT", "Non-Color"),
            ("normal", "NORMAL", "Non-Color")]
    for name, kind, space in jobs:
        img = bpy.data.images.new(f"scoriath_{name}", TEX, TEX, alpha=False, float_buffer=False)
        img.colorspace_settings.name = space
        node.image = img
        if kind == "EMIT":
            mat = _attr_emission_material(name)
            for o in high_objs:
                o.data.materials.clear()
                o.data.materials.append(mat)
        _select_only(list(high_objs) + [low], low)
        bpy.ops.object.bake(type=kind, normal_space="TANGENT")
        path = out_dir / f"scoriath_{name}.png"
        img.filepath_raw = str(path)
        img.file_format = "PNG"
        img.save()
        outputs[name] = path
        print(f"bake: {name} -> {path}")
    return outputs


def final_material(low: bpy.types.Object, tex: dict[str, Path]) -> None:
    """Principled material wired the way the glTF exporter understands."""
    mat = bpy.data.materials.new("scoriath_basalt")
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes["Principled BSDF"]

    def image(name: str, space: str):
        n = nt.nodes.new("ShaderNodeTexImage")
        n.image = bpy.data.images.load(str(tex[name]), check_existing=True)
        n.image.colorspace_settings.name = space
        return n

    base = image("albedo", "sRGB")
    nt.links.new(base.outputs["Color"], bsdf.inputs["Base Color"])
    emis = image("emissive", "sRGB")
    nt.links.new(emis.outputs["Color"], bsdf.inputs["Emission Color"])
    bsdf.inputs["Emission Strength"].default_value = 1.0
    orm = image("orm", "Non-Color")
    sep = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(orm.outputs["Color"], sep.inputs["Color"])
    nt.links.new(sep.outputs["Green"], bsdf.inputs["Roughness"])
    nt.links.new(sep.outputs["Blue"], bsdf.inputs["Metallic"])
    nrm = image("normal", "Non-Color")
    nm = nt.nodes.new("ShaderNodeNormalMap")
    nt.links.new(nrm.outputs["Color"], nm.inputs["Color"])
    nt.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
    low.data.materials.clear()
    low.data.materials.append(mat)
