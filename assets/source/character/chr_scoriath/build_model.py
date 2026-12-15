"""Build Scoriath's mesh in headless Blender.

Usage (repo root):
  blender -b -P assets/source/character/chr_scoriath/build_model.py -- [--preview out_dir]

Stages: block-out volumes -> voxel remesh (one watertight body) -> rock plating -> hard parts
(horns, spikes, claws, teeth). With --preview it renders front / side / back views.
"""

from __future__ import annotations

import json
import math
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Euler, Vector

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

import numpy as np  # noqa: E402

import scoriath_body as body  # noqa: E402
import bake_textures as bake  # noqa: E402
import scoriath_parts as parts_mod  # noqa: E402
import scoriath_surface as surface  # noqa: E402
from mathutils.bvhtree import BVHTree  # noqa: E402

VOXEL = 0.0055  # remesh resolution (m); cracks need ~5 mm


def args() -> list[str]:
    return sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []


def new_object(name: str, bm: bmesh.types.BMesh) -> bpy.types.Object:
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def apply_modifiers(ob: bpy.types.Object) -> None:
    dg = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new_from_object(ob.evaluated_get(dg))
    ob.modifiers.clear()
    old = ob.data
    ob.data = me
    bpy.data.meshes.remove(old)


def remesh(ob: bpy.types.Object, voxel: float) -> None:
    mod = ob.modifiers.new("remesh", "REMESH")
    mod.mode = "VOXEL"
    mod.voxel_size = voxel
    mod.adaptivity = 0.0
    mod.use_smooth_shade = True
    sm = ob.modifiers.new("smooth", "CORRECTIVE_SMOOTH")
    sm.iterations = 6
    sm.smooth_type = "SIMPLE"
    sm.use_only_smooth = True
    apply_modifiers(ob)


def metaball_mesh(elements: body.Elements, resolution: float) -> bpy.types.Mesh:
    mb = bpy.data.metaballs.new("mb")
    mb.resolution = resolution
    mb.render_resolution = resolution
    mb.threshold = 0.6
    for center, radii, rot, neg in elements:
        el = mb.elements.new()
        el.type = "ELLIPSOID"
        el.co = center
        el.radius = body.MB_SCALE
        el.size_x, el.size_y, el.size_z = radii
        el.rotation = Euler([math.radians(r) for r in rot]).to_quaternion()
        el.stiffness = 2.0
        el.use_negative = neg
    ob = bpy.data.objects.new("mb", mb)
    bpy.context.scene.collection.objects.link(ob)
    me = bpy.data.meshes.new_from_object(ob.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    bpy.data.objects.remove(ob)
    return me


def build_body(j) -> bpy.types.Object:
    elements = body.Elements()
    body.build_blockout(elements, j)
    body.build_head(elements, j)
    bm = bmesh.new()
    bm.from_mesh(metaball_mesh(elements, 0.008))
    claws: list = []
    for tag in ("L", "R"):
        body.build_hand(bm, j, tag, claws)
        body.build_foot(bm, j, tag, claws)
    ob = new_object("body", bm)
    remesh(ob, VOXEL)
    build_body.claws = claws
    return ob


def mesh_arrays(me: bpy.types.Mesh):
    n = len(me.vertices)
    co = np.empty(n * 3)
    no = np.empty(n * 3)
    me.vertices.foreach_get("co", co)
    me.vertices.foreach_get("normal", no)
    return co.reshape(-1, 3), no.reshape(-1, 3)


def set_point_colour(me: bpy.types.Mesh, name: str, rgb: np.ndarray) -> None:
    attr = me.color_attributes.get(name) or me.color_attributes.new(name, "FLOAT_COLOR", "POINT")
    rgba = np.ones((len(rgb), 4))
    rgba[:, :3] = rgb
    attr.data.foreach_set("color", rgba.ravel())


def set_orm(me: bpy.types.Mesh, rough: np.ndarray) -> None:
    """glTF ORM: R occlusion (1), G roughness, B metallic (0)."""
    orm = np.zeros((len(rough), 3))
    orm[:, 0] = 1.0
    orm[:, 1] = rough
    set_point_colour(me, "orm", orm)


def apply_plating(ob: bpy.types.Object, jn: dict) -> None:
    me = ob.data
    co, no = mesh_arrays(me)
    new_co, crack, core, rnd = surface.plate_surface(co, no, jn)
    me.vertices.foreach_set("co", new_co.ravel())
    me.update()
    heat = surface.heat_map(co, no, jn)
    albedo, emis, rough = surface.colours(crack, core, rnd, heat, np.zeros(len(co)))
    # Eyes and the grin burn at full heat.
    face = np.zeros(len(co))
    for eye in body.eye_positions(body.skeleton()):
        face = np.maximum(face, surface.gauss(co, np.array(eye), (0.017, 0.02, 0.012)))
    face = np.maximum(face, surface.gauss(co, np.array(body.mouth_position(body.skeleton())), (0.05, 0.03, 0.011)))
    face = surface.smoothstep(0.35, 0.8, face)[:, None]
    emis = emis * (1.0 - face) + surface.YELLOW * face
    albedo = albedo * (1.0 - face) + surface.ORANGE * 0.3 * face
    set_point_colour(me, "albedo", albedo)
    set_point_colour(me, "emissive", emis)
    set_orm(me, rough)
    set_point_colour(me, "preview", np.clip(albedo * 4.0 + emis * 1.2, 0.0, 1.0))
    me.color_attributes.active_color = me.color_attributes["preview"]



def build_parts(ob_body: bpy.types.Object, j, jn) -> bpy.types.Object:
    bvh = BVHTree.FromObject(ob_body, bpy.context.evaluated_depsgraph_get())
    p = parts_mod.Parts(bvh)
    parts_mod.build_horns(p, j)
    parts_mod.build_crest(p, j)
    parts_mod.build_teeth(p, j)
    parts_mod.build_shards(p, j)
    parts_mod.build_claws(p, build_body.claws)
    parts_mod.build_drips(p, j)
    bm = p.bm
    bm.verts.ensure_lookup_table()
    info = [p.vert_info[id(v)] for v in bm.verts]
    me = bpy.data.meshes.new("parts")
    bm.normal_update()
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new("parts", me)
    bpy.context.scene.collection.objects.link(ob)
    for poly in me.polygons:
        poly.use_smooth = False
    # Horns are smooth; shards, claws and teeth stay faceted.
    # Joint key per vertex -> vertex groups (mapped to bones by the rig step).
    for k, (joint, _kind, _t) in enumerate(info):
        vg = ob.vertex_groups.get(joint) or ob.vertex_groups.new(name=joint)
        vg.add([k], 1.0, "REPLACE")
    kinds = np.array([i[1] for i in info])
    t = np.array([i[2] for i in info])
    for poly in me.polygons:
        poly.use_smooth = bool(np.all(np.isin(kinds[list(poly.vertices)], (parts_mod.HORN, parts_mod.DRIP))))
    co, _ = mesh_arrays(me)
    heat = surface.heat_map(co, np.zeros_like(co), jn)
    albedo = np.tile([0.055, 0.05, 0.048], (len(info), 1))
    rough = np.full(len(info), 0.75)
    emis = np.zeros((len(info), 3))
    base_glow = surface.smoothstep(0.35, 0.0, t)[:, None]
    shard = kinds == parts_mod.SHARD
    emis[shard] = (surface.ORANGE * base_glow[shard] * (0.3 + 0.7 * heat[shard, None]))
    horn = kinds == parts_mod.HORN
    albedo[horn] = [0.04, 0.037, 0.035]
    rough[horn] = 0.62
    emis[horn] = surface.ORANGE * surface.smoothstep(0.12, 0.0, t[horn])[:, None] * 0.6
    claw = kinds == parts_mod.CLAW
    albedo[claw] = [0.012, 0.011, 0.011]
    rough[claw] = 0.4
    tooth = kinds == parts_mod.TOOTH
    albedo[tooth] = [0.3, 0.12, 0.03]
    emis[tooth] = surface.ORANGE * 0.8 + surface.YELLOW * 0.2
    drip = kinds == parts_mod.DRIP  # molten: hotter toward the bead
    albedo[drip] = [0.35, 0.1, 0.02]
    rough[drip] = 0.3
    emis[drip] = surface.ORANGE * (1.0 - t[drip, None]) * 0.7 + surface.YELLOW * t[drip, None]
    set_point_colour(me, "albedo", albedo)
    set_point_colour(me, "emissive", emis)
    set_orm(me, rough)
    set_point_colour(me, "preview", np.clip(albedo * 4.0 + emis * 1.2, 0.0, 1.0))
    me.color_attributes.active_color = me.color_attributes["preview"]
    return ob


# ---------------------------------------------------------------------------------------------
# Preview renders (Workbench, orthographic)


def render_views(out_dir: Path, tag: str = "") -> None:
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.light = "STUDIO"
    scene.display.shading.color_type = "VERTEX" if any(
        o.type == "MESH" and o.data.color_attributes for o in scene.objects) else "MATERIAL"
    scene.display.shading.show_cavity = True
    scene.display.shading.cavity_type = "BOTH"
    scene.render.resolution_x = 900
    scene.render.resolution_y = 1100
    scene.render.film_transparent = False
    scene.world = scene.world or bpy.data.worlds.new("w")
    cam_data = bpy.data.cameras.new("cam")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = 3.0
    cam = bpy.data.objects.new("cam", cam_data)
    scene.collection.objects.link(cam)
    scene.camera = cam
    target = Vector((0.0, 0.0, 1.15))
    out_dir.mkdir(parents=True, exist_ok=True)
    for name, direction in (("front", Vector((0, -1, 0))), ("side", Vector((1, 0, 0))),
                            ("back", Vector((0, 1, 0))), ("three_q", Vector((0.7, -1, 0.15)).normalized())):
        cam.location = target + direction * 8.0
        cam.rotation_euler = (target - cam.location).to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = str(out_dir / f"{tag}{name}.png")
        bpy.ops.render.render(write_still=True)


def main() -> None:
    """--preview DIR: render views of the high mesh. --bake: build the game mesh, bake, save."""
    a = args()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    j = body.skeleton()
    jn = {k: np.array(v) for k, v in j.items()}
    ob = build_body(j)
    smooth = ob.data.copy()
    apply_plating(ob, jn)
    parts = build_parts(ob, j, jn)
    print(f"body: {len(ob.data.vertices)} verts; parts: {len(parts.data.polygons)} faces")
    if "--preview" in a:
        render_views(Path(a[a.index("--preview") + 1]))
    if "--bake" not in a:
        return

    low_parts = parts.copy()
    low_parts.data = parts.data.copy()
    bpy.context.scene.collection.objects.link(low_parts)
    low = bake.join([bake.make_low_body(smooth), low_parts], "scoriath")
    bake.unwrap(low)
    tex = bake.bake_all([ob, parts], low, HERE)
    bake.final_material(low, tex)
    for o in (ob, parts):
        bpy.data.objects.remove(o)
    for o in [o for o in bpy.context.scene.objects if o.type != "MESH"]:
        bpy.data.objects.remove(o)

    # Normalise to exactly HEIGHT (horn tips) and record the matching joints for the rig step.
    top = max(v.co.z for v in low.data.vertices)
    k = body.HEIGHT / top
    for v in low.data.vertices:
        v.co *= k
    joints = {name: [c * k for c in v] for name, v in j.items()}
    (HERE / "skeleton.json").write_text(json.dumps({"scale": k, "joints": joints}, indent=1))
    tris = sum(len(p.vertices) - 2 for p in low.data.polygons)
    print(f"game mesh: {tris} tris, height {body.HEIGHT:.2f} m (scale {k:.4f})")
    bpy.ops.wm.save_as_mainfile(filepath=str(HERE / "chr_scoriath_model.blend"), relative_remap=True)


if __name__ == "__main__":
    main()
