"""Build Scoriath's game mesh and textures from the sculpted mold (v0.13.1, PLAYTEST #10).

The mold (mold/scoriath_mold_tripo.glb, an image-to-3D sculpt the owner generated from
references/scoriath_SECOND_REFERENCE.jpeg) has the right shape but a weak surface: glossy, a
muddy red-brown atlas with grey blotches, lava painted only on the chest, and a soft face. This
keeps its shape and rebuilds the surface from it:

  high   the mold, welded and scaled to 2.30 m. Per vertex: crevice depth (multi-scale mean
         curvature: the grooves between its rock plates), heat (where the lava runs hot:
         sternum, forearms, knuckles, knees, an X across the back), horn mask.
  low    a voxel remesh (watertight, so bone heat weighting works) decimated to LOW_TRIS.
  bake   onto the low mesh, float images: the mold's colour, the masks, and a tangent normal
         (the mold's own 4K normal map + a fine stone grain).
  compose  numpy, in texture space: matte charcoal basalt from the mold's colour (desaturated,
         blotches clamped, lighter worn plate rims), lava in the crevices where the heat allows,
         the mold's own painted lava blob scorched dark, glowing eyes and mouth, horns keep
         their colour.
         Writes scoriath_albedo / emissive / orm / normal.png, chr_scoriath_model.blend and
         skeleton.json (joints from mold/mold_joints.json, hand chains, rigid hands).

Usage (repo root):
  blender -b -P assets/source/character/chr_scoriath/build_from_mold.py -- [--preview DIR] [--bake]
  then rig_and_export.py as before (docs/CHARACTERS.md).

--preview renders the masks and the skeleton over the high mesh (fast, no bake).
"""

from __future__ import annotations

import json
import math
import sys
from pathlib import Path

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import bake_textures as bake  # noqa: E402

MOLD = HERE / "mold" / "scoriath_mold_tripo.glb"
JOINTS = HERE / "mold" / "mold_joints.json"
HEIGHT = 2.30
LOW_TRIS = 26000          # the export check allows 30k
VOXEL = 0.006             # remesh for the low mesh (m)
TEX = 2048

ORANGE = np.array([1.0, 0.33, 0.04])
YELLOW = np.array([1.0, 0.72, 0.22])

# Crevice / plate-edge thresholds (percentiles of the curvature) and the look.
CREVICE_LO, CREVICE_HI = 74.0, 95.0
EDGE_LO, EDGE_HI = 80.0, 97.0
GLOW_HEAT_LO, GLOW_HEAT_HI = 0.26, 0.68 # a crevice glows where the heat passes this
CRACK_CORE = (0.2, 0.7)                  # crevice depth over which the glow fades in: crisp seams
# Face (x, z at 2.30 m; found on the mold, see the face close-ups in docs/CHARACTERS.md)
EYES = ((-0.055, 1.937), (0.055, 1.937))
EYE_SIZE = (0.024, 0.011)     # half-length, half-height of the slit (m)
EYE_TILT_DEG = 22.0           # inner corner down: a scowl
EYE_DEPTH = 0.035
MOUTH = (0.0, 1.905)
MOUTH_SIZE = (0.05, 0.03)
BASALT_GAIN = 1.15        # darkens the mold's colour toward basalt (linear multiplier)
BASALT_CHROMA = 0.12      # how much of the mold's red-brown hue survives
EYE_GLOW = 1.0
EYE_COLOR = np.array([1.0, 0.86, 0.5])
EDGE_LIFT = 0.6           # plate rims this much lighter
UV_SMOOTH_FACTOR, UV_SMOOTH_ITERS, UV_ANGLE = 0.8, 20, 66.0


def args() -> list[str]:
    return sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def gauss(p, c, r):
    d = (p - np.asarray(c)) / np.asarray(r)
    return np.exp(-np.sum(d * d, axis=1))


def seg_gauss(p, a, b, r):
    a, b = np.asarray(a), np.asarray(b)
    ab = b - a
    t = np.clip(((p - a) @ ab) / max(ab @ ab, 1e-9), 0.0, 1.0)
    d = p - (a + t[:, None] * ab)
    return np.exp(-np.sum(d * d, axis=1) / (r * r))


def load_joints() -> dict[str, np.ndarray]:
    data = json.loads(JOINTS.read_text())
    return {k: np.array(v, dtype=float) for k, v in data["joints"].items()}


# ---------------------------------------------------------------------------------------------
# High mesh


def import_mold() -> bpy.types.Object:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(MOLD), merge_vertices=True)
    ob = next(o for o in bpy.context.scene.objects if o.type == "MESH")
    ob.name = "mold"
    bpy.context.view_layer.objects.active = ob
    ob.select_set(True)
    top = max((ob.matrix_world @ Vector(c)).z for c in ob.bound_box)
    ob.scale = (HEIGHT / top,) * 3
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    bm.to_mesh(ob.data)
    bm.free()
    ob.data.update()
    return ob


def arrays(me: bpy.types.Mesh):
    n = len(me.vertices)
    co = np.empty(n * 3)
    no = np.empty(n * 3)
    me.vertices.foreach_get("co", co)
    me.vertices.foreach_get("normal", no)
    ed = np.empty(len(me.edges) * 2, dtype=np.int64)
    me.edges.foreach_get("vertices", ed)
    return co.reshape(-1, 3), no.reshape(-1, 3), ed.reshape(-1, 2)


def curvature(co, no, edges) -> tuple[np.ndarray, np.ndarray]:
    """Per vertex, 0..1: crevice (how deep it sits in a groove between plates) and edge (how sharply
    it sits on a plate's rim), from mean curvature at a fine scale; a coarse scale widens the deep
    valleys between big masses a little."""
    n = len(co)
    deg = np.bincount(edges.ravel(), minlength=n).astype(float)
    deg[deg == 0] = 1.0

    def nbr_mean(v):
        acc = np.zeros_like(v)
        np.add.at(acc, edges[:, 0], v[edges[:, 1]])
        np.add.at(acc, edges[:, 1], v[edges[:, 0]])
        return acc / (deg[:, None] if v.ndim == 2 else deg)

    elen = np.linalg.norm(co[edges[:, 0]] - co[edges[:, 1]], axis=1)
    mean_len = np.zeros(n)
    np.add.at(mean_len, edges[:, 0], elen)
    np.add.at(mean_len, edges[:, 1], elen)
    mean_len = np.maximum(mean_len / deg, 1e-5)
    curv = np.einsum("ij,ij->i", nbr_mean(co) - co, no) / mean_len  # > 0: concave

    def smooth(v, iters):
        for _ in range(iters):
            v = 0.5 * v + 0.5 * nbr_mean(v)
        return v

    fine = smooth(curv, 2)
    coarse = smooth(curv, 20)

    def norm(v, lo_pct, hi_pct):
        return smoothstep(np.percentile(v, lo_pct), np.percentile(v, hi_pct), v)

    cav = np.maximum(norm(fine, CREVICE_LO, CREVICE_HI), 0.5 * norm(coarse, 85.0, 99.0))
    cav = np.clip(smooth(cav, 1) * 1.15, 0.0, 1.0)            # a touch wider, so it survives 2K
    edge = smooth(norm(-fine, EDGE_LO, EDGE_HI), 1)
    return cav, edge


def heat_map(p, n, J) -> np.ndarray:
    """How hot the lava runs. Sternum and chest, forearms and knuckles burn; legs and back cooler,
    with an X across the shoulder blades (the reference's back view)."""
    front = np.clip(-n[:, 1], 0.0, 1.0)
    back = np.clip(n[:, 1], 0.0, 1.0)
    h = 0.16 + 0.12 * front
    h += 0.55 * gauss(p, (0.0, -0.3, 1.58), (0.26, 0.2, 0.3))      # chest
    h += 0.45 * seg_gauss(p, (0.0, -0.32, 1.75), (0.0, -0.3, 1.2), 0.09)  # sternum line
    h += 0.25 * gauss(p, (0.0, -0.1, 1.82), (0.3, 0.3, 0.1))       # collar
    h += 0.2 * gauss(p, (0.0, -0.2, 1.25), (0.25, 0.2, 0.15))      # belly seams
    for t, s in (("L", 1.0), ("R", -1.0)):
        h += 0.55 * seg_gauss(p, J[f"elbow_{t}"], J[f"wrist_{t}"], 0.17)
        h += 0.5 * gauss(p, J[f"knuckles_{t}"], (0.13, 0.13, 0.13))
        h += 0.25 * seg_gauss(p, J[f"shoulder_{t}"], J[f"elbow_{t}"], 0.15)
        h += 0.35 * gauss(p, J[f"knee_{t}"], (0.13, 0.13, 0.13))
        h += 0.15 * seg_gauss(p, J[f"hip_{t}"], J[f"ankle_{t}"], 0.16) * (0.4 + 0.6 * front)
        # back X: from each shoulder blade down toward the opposite lower back, drawn across the
        # back seen from behind (x, z only), so the hunch does not push it off the surface
        on_back = smoothstep(0.0, 0.12, p[:, 1]) * back
        h += 0.75 * seg_gauss(p[:, [0, 2]], (s * 0.36, 1.86), (-s * 0.12, 1.3), 0.07) * on_back
    x, y, z = p[:, 0], p[:, 1], p[:, 2]
    wobble = np.sin(9.1 * x + 1.3) * np.sin(7.3 * y + 0.7) * np.sin(8.7 * z + 2.1)
    wobble += 0.5 * np.sin(17.0 * x - 2.0) * np.sin(13.0 * z + 0.4)
    return np.clip(h * 0.9 + 0.22 * wobble - 0.12 * back, 0.0, 1.0)


def horn_mask(p, J) -> np.ndarray:
    head = J["head"]
    z = p[:, 2] - head[2]
    side = np.abs(p[:, 0])
    return np.clip(smoothstep(0.17, 0.21, z) + smoothstep(0.13, 0.17, side) * smoothstep(0.03, 0.08, z), 0.0, 1.0)


def face_masks(ob, p, cav) -> tuple[np.ndarray, np.ndarray]:
    """Eyes and mouth. Each eye is an angry slit (inner corner low) centred where a ray from the
    front first meets the face at EYES; the mouth burns in its recesses behind MOUTH."""
    from mathutils.bvhtree import BVHTree

    bvh = BVHTree.FromObject(ob, bpy.context.evaluated_depsgraph_get())
    eyes = np.zeros(len(p))
    for x, z in EYES:
        hit, *_ = bvh.ray_cast(Vector((x, -2.0, z)), Vector((0.0, 1.0, 0.0)))
        if hit is None:
            raise RuntimeError(f"no face at eye ({x}, {z})")
        d = p - np.array(hit)
        tilt = math.radians(EYE_TILT_DEG) * (1.0 if x > 0 else -1.0)
        u = d[:, 0] * math.cos(tilt) + d[:, 2] * math.sin(tilt)
        v = -d[:, 0] * math.sin(tilt) + d[:, 2] * math.cos(tilt)
        r2 = (u / EYE_SIZE[0]) ** 2 + (v / EYE_SIZE[1]) ** 2
        depth = smoothstep(EYE_DEPTH, EYE_DEPTH * 0.5, np.abs(d[:, 1] + EYE_DEPTH * 0.3))
        eyes = np.maximum(eyes, smoothstep(1.0, 0.35, r2) * depth)
        print(f"eye at {tuple(round(c, 3) for c in hit)}")
    mx, mz = MOUTH
    hit, *_ = bvh.ray_cast(Vector((mx, -2.0, mz)), Vector((0.0, 1.0, 0.0)))
    d = p - np.array(hit)
    box = ((d[:, 0] / MOUTH_SIZE[0]) ** 2 + (d[:, 2] / MOUTH_SIZE[1]) ** 2)
    inner = smoothstep(-0.005, 0.02, d[:, 1]) * smoothstep(0.09, 0.05, d[:, 1])  # behind the lips
    mouth = smoothstep(1.0, 0.4, box) * np.maximum(inner, smoothstep(0.3, 0.7, cav))
    return eyes, mouth


def set_masks(ob, J) -> np.ndarray:
    me = ob.data
    co, no, ed = arrays(me)
    cav, edge = curvature(co, no, ed)
    heat = heat_map(co, no, J)
    horn = horn_mask(co, J)
    eyes, mouth = face_masks(ob, co, cav)
    masks = np.stack([cav, heat, horn], axis=1)
    masks2 = np.stack([edge, eyes, mouth], axis=1)
    for name, m in (("masks", masks), ("masks2", masks2)):
        attr = me.color_attributes.get(name) or me.color_attributes.new(name, "FLOAT_COLOR", "POINT")
        rgba = np.ones((len(co), 4))
        rgba[:, :3] = m
        attr.data.foreach_set("color", rgba.ravel())
    print(f"masks: crevice>0.5 {np.mean(cav > 0.5):.1%}, hot crevice {np.mean((cav > 0.5) & (heat > 0.45)):.1%}, "
          f"edge>0.5 {np.mean(edge > 0.5):.1%}, eyes {np.sum(eyes > 0.5)} verts, mouth {np.sum(mouth > 0.5)} verts, "
          f"heat p10/50/90 {np.percentile(heat, 10):.2f}/{np.percentile(heat, 50):.2f}/{np.percentile(heat, 90):.2f}")
    return np.concatenate([masks, masks2], axis=1)


def preview_attrs(ob, masks) -> list[str]:
    """Greyscale views of each mask (stored so the display shows the value itself)."""
    cav, heat, edge, eyes, mouth = masks[:, 0], masks[:, 1], masks[:, 3], masks[:, 4], masks[:, 5]
    glow = np.maximum(cav * smoothstep(GLOW_HEAT_LO, GLOW_HEAT_HI, heat), np.maximum(eyes, mouth))
    names = []
    for name, v in (("v_crevice", cav), ("v_edge", edge), ("v_heat", heat), ("v_glow", glow)):
        lin = np.where(v <= 0.04045, v / 12.92, ((v + 0.055) / 1.055) ** 2.4)
        attr = ob.data.color_attributes.new(name, "FLOAT_COLOR", "POINT")
        rgba = np.ones((len(v), 4))
        rgba[:, :3] = lin[:, None]
        attr.data.foreach_set("color", rgba.ravel())
        names.append(name)
    return names


# ---------------------------------------------------------------------------------------------
# Preview


def joint_markers(J) -> None:
    mat = bpy.data.materials.new("joint")
    mat.diffuse_color = (0.1, 0.9, 1.0, 1.0)
    bm = bmesh.new()
    for p in J.values():
        bmesh.ops.create_uvsphere(bm, u_segments=10, v_segments=6, radius=0.025,
                                  matrix=Matrix.Translation(Vector(p)))
    links = [("pelvis", "spine"), ("spine", "chest"), ("chest", "neck"), ("neck", "head"), ("head", "crown")]
    for t in ("L", "R"):
        links += [("chest", f"clavicle_{t}"), (f"clavicle_{t}", f"shoulder_{t}"), (f"shoulder_{t}", f"elbow_{t}"),
                  (f"elbow_{t}", f"wrist_{t}"), (f"wrist_{t}", f"knuckles_{t}"), ("pelvis", f"hip_{t}"),
                  (f"hip_{t}", f"knee_{t}"), (f"knee_{t}", f"ankle_{t}"), (f"ankle_{t}", f"ball_{t}"),
                  (f"ball_{t}", f"toe_{t}")]
    for a, b in links:
        a, b = Vector(J[a]), Vector(J[b])
        q = (b - a).normalized().to_track_quat("Z", "Y")
        m = Matrix.Translation((a + b) * 0.5) @ q.to_matrix().to_4x4()
        bmesh.ops.create_cone(bm, cap_ends=True, segments=6, radius1=0.01, radius2=0.01, depth=(b - a).length, matrix=m)
    me = bpy.data.meshes.new("joints")
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new("joints", me)
    ob.data.materials.append(mat)
    ob.show_in_front = True
    bpy.context.scene.collection.objects.link(ob)


def render_preview(ob, J, masks, out: Path) -> None:
    out.mkdir(parents=True, exist_ok=True)
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.light = "STUDIO"
    scene.display.shading.show_cavity = True
    scene.render.resolution_x, scene.render.resolution_y = 900, 1100
    cam_d = bpy.data.cameras.new("cam")
    cam_d.type = "ORTHO"
    cam_d.ortho_scale = 2.5
    cam = bpy.data.objects.new("cam", cam_d)
    scene.collection.objects.link(cam)
    scene.camera = cam
    target = Vector((0.0, 0.0, 1.15))
    me = ob.data
    scene.display.shading.color_type = "VERTEX"
    scene.view_settings.view_transform = "Standard"
    for attr in ["masks", *preview_attrs(ob, masks)]:
        me.color_attributes.active_color = me.color_attributes[attr]
        for name, d in (("front", Vector((0, -1, 0))), ("side", Vector((1, 0, 0))), ("back", Vector((0, 1, 0)))):
            cam.location = target + d * 8.0
            cam.rotation_euler = (target - cam.location).to_track_quat("-Z", "Y").to_euler()
            scene.render.filepath = str(out / f"{attr}_{name}.png")
            bpy.ops.render.render(write_still=True)
    joint_markers(J)
    scene.display.shading.color_type = "MATERIAL"
    ob.hide_render = False
    for name, d in (("front", Vector((0, -1, 0))), ("side", Vector((1, 0, 0)))):
        cam.location = target + d * 8.0
        cam.rotation_euler = (target - cam.location).to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = str(out / f"joints_{name}.png")
        bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(bpy.data.objects["joints"])


# ---------------------------------------------------------------------------------------------
# Low mesh + bake


def make_low(high) -> bpy.types.Object:
    low = high.copy()
    low.data = high.data.copy()
    low.name = low.data.name = "scoriath"
    bpy.context.scene.collection.objects.link(low)
    mod = low.modifiers.new("remesh", "REMESH")
    mod.mode = "VOXEL"
    mod.voxel_size = VOXEL
    mod.adaptivity = 0.0
    dg = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new_from_object(low.evaluated_get(dg))
    low.modifiers.clear()
    old = low.data
    low.data = me
    bpy.data.meshes.remove(old)
    tris = sum(len(p.vertices) - 2 for p in me.polygons)
    dec = low.modifiers.new("dec", "DECIMATE")
    dec.decimate_type = "COLLAPSE"
    dec.ratio = min(1.0, LOW_TRIS / max(tris, 1))
    dec.use_collapse_triangulate = True
    dg = bpy.context.evaluated_depsgraph_get()
    me2 = bpy.data.meshes.new_from_object(low.evaluated_get(dg))
    low.modifiers.clear()
    low.data = me2
    bpy.data.meshes.remove(me)
    for p in me2.polygons:
        p.use_smooth = True
    print(f"low: remesh {tris} tris -> {sum(len(p.vertices) - 2 for p in me2.polygons)} tris")
    return low


def unwrap_smoothed(low) -> None:
    """Smart UV on a smoothed twin (same topology), copied back. Unwrapped as it is, the plate bumps
    split the charts into thousands of slivers and the normal bake breaks up along them."""
    twin = low.copy()
    twin.data = low.data.copy()
    bpy.context.scene.collection.objects.link(twin)
    sm = twin.modifiers.new("smooth", "SMOOTH")
    sm.factor = UV_SMOOTH_FACTOR
    sm.iterations = UV_SMOOTH_ITERS
    dg = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new_from_object(twin.evaluated_get(dg))
    twin.modifiers.clear()
    old = twin.data
    twin.data = me
    bpy.data.meshes.remove(old)
    bake._select_only([twin], twin)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(UV_ANGLE), island_margin=0.003, area_weight=0.0,
                             scale_to_bounds=False)
    bpy.ops.uv.pack_islands(margin=0.003, rotate=True)
    bpy.ops.object.mode_set(mode="OBJECT")
    uv = np.empty(len(me.loops) * 2)
    me.uv_layers.active.data.foreach_get("uv", uv)
    while low.data.uv_layers:
        low.data.uv_layers.remove(low.data.uv_layers[0])
    low.data.uv_layers.new(name="UVMap").data.foreach_set("uv", uv)
    bm = bmesh.new()
    bm.from_mesh(me)
    islands = len(bmesh_uv_islands(bm))
    bm.free()
    bpy.data.objects.remove(twin)
    bpy.data.meshes.remove(me)
    print(f"uv: {islands} islands")


def bmesh_uv_islands(bm) -> list[set[int]]:
    uv = bm.loops.layers.uv.active
    bm.faces.ensure_lookup_table()
    seen, islands = set(), []
    for f in bm.faces:
        if f.index in seen:
            continue
        stack, isl = [f], set()
        seen.add(f.index)
        while stack:
            g = stack.pop()
            isl.add(g.index)
            for loop in g.loops:
                for other in loop.edge.link_loops:
                    h = other.face
                    if h.index in seen:
                        continue
                    # same island if the shared edge has the same UVs on both sides
                    a0, a1 = loop[uv].uv, loop.link_loop_next[uv].uv
                    b0, b1 = other.link_loop_next[uv].uv, other[uv].uv
                    if (a0 - b0).length < 1e-6 and (a1 - b1).length < 1e-6:
                        seen.add(h.index)
                        stack.append(h)
        islands.append(isl)
    return islands


def high_material(high) -> dict:
    """Materials on the high mesh for each bake pass. Returns pass -> material."""
    src = high.data.materials[0]
    bsdf_src = next(n for n in src.node_tree.nodes if n.type == "BSDF_PRINCIPLED")

    def upstream_image(socket):
        node = socket.links[0].from_node
        while node.type != "TEX_IMAGE":
            node = next(i for i in node.inputs if i.is_linked).links[0].from_node
        return node.image

    color_img = upstream_image(bsdf_src.inputs["Base Color"])
    normal_img = upstream_image(bsdf_src.inputs["Normal"])
    normal_img.colorspace_settings.name = "Non-Color"

    def emit_mat(name, build):
        m = bpy.data.materials.new(name)
        m.use_nodes = True
        nt = m.node_tree
        nt.nodes.clear()
        e = nt.nodes.new("ShaderNodeEmission")
        o = nt.nodes.new("ShaderNodeOutputMaterial")
        nt.links.new(build(nt), e.inputs["Color"])
        nt.links.new(e.outputs["Emission"], o.inputs["Surface"])
        return m

    def color(nt):
        t = nt.nodes.new("ShaderNodeTexImage")
        t.image = color_img
        return t.outputs["Color"]

    def attr(name):
        def build(nt):
            a = nt.nodes.new("ShaderNodeAttribute")
            a.attribute_name = name
            return a.outputs["Color"]
        return build

    nm = bpy.data.materials.new("bake_normal")
    nm.use_nodes = True
    nt = nm.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = normal_img
    nmap = nt.nodes.new("ShaderNodeNormalMap")
    nt.links.new(tex.outputs["Color"], nmap.inputs["Color"])
    # Fine stone grain on top of the mold's detail.
    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 90.0
    noise.inputs["Detail"].default_value = 8.0
    noise.inputs["Roughness"].default_value = 0.65
    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.18
    bump.inputs["Distance"].default_value = 0.002
    nt.links.new(noise.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(nmap.outputs["Normal"], bump.inputs["Normal"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    return {"color": emit_mat("bake_color", color), "masks": emit_mat("bake_masks", attr("masks")),
            "masks2": emit_mat("bake_masks2", attr("masks2")), "normal": nm}


def bake_passes(high, low) -> dict[str, np.ndarray]:
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    bake._use_gpu()
    scene.cycles.samples = 4
    b = scene.render.bake
    b.use_selected_to_active = True
    b.cage_extrusion = 0.03
    b.max_ray_distance = 0.08
    b.margin = 12
    mats = high_material(high)
    target = bpy.data.materials.new("bake_target")
    target.use_nodes = True
    node = target.node_tree.nodes.new("ShaderNodeTexImage")
    target.node_tree.nodes.active = node
    low.data.materials.clear()
    low.data.materials.append(target)
    out = {}
    for name, kind in (("color", "EMIT"), ("masks", "EMIT"), ("masks2", "EMIT"), ("normal", "NORMAL")):
        img = bpy.data.images.new(f"bake_{name}", TEX, TEX, alpha=False, float_buffer=True)
        img.colorspace_settings.name = "Non-Color"
        node.image = img
        high.data.materials.clear()
        high.data.materials.append(mats[name])
        bake._select_only([high, low], low)
        bpy.ops.object.bake(type=kind, normal_space="TANGENT")
        px = np.empty(TEX * TEX * 4, dtype=np.float32)
        img.pixels.foreach_get(px)
        out[name] = px.reshape(TEX, TEX, 4)[..., :3].copy()
        print(f"bake: {name}")
    return out


def to_srgb(x):
    x = np.clip(x, 0.0, 1.0)
    return np.where(x <= 0.0031308, x * 12.92, 1.055 * np.power(x, 1 / 2.4) - 0.055)


def compose(b: dict[str, np.ndarray]) -> dict[str, np.ndarray]:
    C = np.clip(b["color"], 0.0, 1.0)              # linear
    cav, heat, horn = b["masks"][..., 0], b["masks"][..., 1], b["masks"][..., 2]
    edge, eyes, mouth = b["masks2"][..., 0], b["masks2"][..., 1], b["masks2"][..., 2]
    S = to_srgb(C)
    lum = C @ np.array([0.2126, 0.7152, 0.0722])
    valid = lum > 1e-4
    cap = np.percentile(lum[valid], 70) * 1.3
    lum_c = np.minimum(lum, cap)                    # the grey blotches become plain rock
    chroma = C / np.maximum(lum, 1e-4)[..., None]
    gray = lum_c[..., None] * np.array([1.0, 0.95, 0.9])
    basalt = BASALT_GAIN * ((1.0 - BASALT_CHROMA) * gray + BASALT_CHROMA * chroma * lum_c[..., None])
    basalt *= (0.8 + EDGE_LIFT * edge)[..., None]   # worn, lighter plate rims
    # Lava the mold painted (a blob on the chest): becomes scorched rock; the crevices glow there.
    painted = np.clip((S[..., 1] - 0.3) * 4.0, 0, 1) * np.clip((S[..., 0] - S[..., 2] - 0.4) * 4.0, 0, 1)
    painted = np.maximum(painted, smoothstep(0.55, 0.8, S[..., 0]) * smoothstep(0.35, 0.55, S[..., 1]))
    scorched = np.array([0.045, 0.03, 0.022]) * (0.8 + EDGE_LIFT * edge)[..., None]
    basalt = basalt * (1 - painted[..., None]) + scorched * painted[..., None]
    core = smoothstep(CRACK_CORE[0], CRACK_CORE[1], cav)   # only the bottom of a groove burns
    glow = core * smoothstep(GLOW_HEAT_LO, GLOW_HEAT_HI, heat)
    glow = np.maximum(glow, mouth * 0.85)
    glow *= (1 - horn)
    lit = smoothstep(0.0, 0.3, glow)[..., None]
    crack_col = ORANGE * 0.22 * lit + 0.015 * (1 - lit)
    albedo = basalt * (1 - cav[..., None]) + crack_col * cav[..., None]
    albedo = albedo * (1 - horn[..., None]) + C * 0.7 * horn[..., None]
    temp = np.clip(glow * heat * 1.3, 0.0, 1.0)[..., None]
    emis = (ORANGE * (1 - temp) + YELLOW * temp) * glow[..., None]
    emis = np.maximum(emis, EYE_COLOR * (EYE_GLOW * eyes)[..., None])
    albedo = albedo * (1 - eyes[..., None]) + YELLOW * 0.5 * eyes[..., None]
    rough = 0.86 - 0.35 * cav * lit[..., 0] - 0.1 * edge
    rough = rough * (1 - horn) + 0.6 * horn
    orm = np.stack([np.ones_like(rough), np.clip(rough, 0.3, 0.95), np.zeros_like(rough)], axis=-1)
    normal = np.clip(b["normal"], 0.0, 1.0)
    return {"albedo": to_srgb(albedo), "emissive": to_srgb(emis), "orm": orm, "normal": normal}


def save_png(name: str, rgb: np.ndarray, space: str) -> Path:
    img = bpy.data.images.new(f"scoriath_{name}", TEX, TEX, alpha=False, float_buffer=False)
    img.colorspace_settings.name = space
    rgba = np.ones((TEX, TEX, 4), dtype=np.float32)
    rgba[..., :3] = rgb
    img.pixels.foreach_set(rgba.ravel())
    path = HERE / f"scoriath_{name}.png"
    img.filepath_raw = str(path)
    img.file_format = "PNG"
    img.save()
    return path


def hand_chains(J) -> dict:
    """Palm wrist -> knuckles, then short finger chains fanned along the hand. The fingers do not
    deform (the hands are rigid stone claws), they only keep the UAL rig complete."""
    out = {}
    for t, s in (("L", 1.0), ("R", -1.0)):
        wr, kn = Vector(J[f"wrist_{t}"]), Vector(J[f"knuckles_{t}"])
        d = (kn - wr).normalized()
        w = d.cross(Vector((0.0, 0.0, 1.0)))
        if w.length < 1e-3:
            w = Vector((0.0, -1.0, 0.0))
        w.normalize()
        chains = {"palm": [list(wr), list(kn)]}
        for i, name in enumerate(("index", "middle", "ring", "pinky")):
            base = kn + w * (0.045 - 0.03 * i)
            chains[name] = [list(base + d * (0.05 * k)) for k in range(4)]
        tb = wr + d * 0.06 + w * 0.07
        chains["thumb"] = [list(tb + (d + w).normalized() * (0.04 * k)) for k in range(4)]
        out[t] = chains
    return out


def main() -> None:
    a = args()
    J = load_joints()
    high = import_mold()
    print(f"high: {len(high.data.vertices)} verts, {len(high.data.polygons)} faces")
    masks = set_masks(high, J)
    if "--preview" in a:
        render_preview(high, J, masks, Path(a[a.index("--preview") + 1]))
    if "--bake" not in a:
        return
    low = make_low(high)
    unwrap_smoothed(low)
    baked = bake_passes(high, low)
    maps = compose(baked)
    tex = {"albedo": save_png("albedo", maps["albedo"], "sRGB"),
           "emissive": save_png("emissive", maps["emissive"], "sRGB"),
           "orm": save_png("orm", maps["orm"], "Non-Color"),
           "normal": save_png("normal", maps["normal"], "Non-Color")}
    bake.final_material(low, tex)
    bpy.data.objects.remove(high)
    for o in [o for o in bpy.context.scene.objects if o.type != "MESH"]:
        bpy.data.objects.remove(o)
    joints = {k: [float(c) for c in v] for k, v in J.items()}
    (HERE / "skeleton.json").write_text(json.dumps(
        {"scale": 1.0, "source": "mold", "rigid_hands": True, "joints": joints, "hands": hand_chains(J)}, indent=1))
    zmax = max(v.co.z for v in low.data.vertices)
    tris = sum(len(p.vertices) - 2 for p in low.data.polygons)
    print(f"game mesh: {tris} tris, height {zmax:.3f} m")
    bpy.ops.wm.save_as_mainfile(filepath=str(HERE / "chr_scoriath_model.blend"), relative_remap=True)


if __name__ == "__main__":
    main()
