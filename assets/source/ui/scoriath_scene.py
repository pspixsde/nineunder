"""Scoriath in Blender as the game shows him: the shipped model, its clips and its molten surface.

Shared by render_icons.py. Run headless (`blender -b --factory-startup -P <script>`).
"""
import math
from pathlib import Path

import bpy
from mathutils import Matrix, Vector

ROOT = Path(__file__).resolve().parents[3]
MODEL = ROOT / "assets/models/character/chr_scoriath.glb"


def reset(size, samples=48, threads=6):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = samples
    sc.cycles.use_denoising = True
    sc.cycles.max_bounces = 3
    sc.render.threads_mode = "FIXED"
    sc.render.threads = threads
    sc.render.resolution_x = sc.render.resolution_y = size
    sc.render.film_transparent = True
    sc.render.image_settings.file_format = "PNG"
    sc.render.image_settings.color_mode = "RGBA"
    sc.view_settings.view_transform = "Standard"
    world = bpy.data.worlds.new("w")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.10, 0.13, 0.18, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = 0.5
    sc.world = world
    return sc


def lava_ramp(nt, heat):
    """heat (socket) -> (colour, strength): the game's lavaColor, dull red to white hot."""
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    e = ramp.color_ramp.elements
    e[0].position, e[0].color = 0.0, (0, 0, 0, 1)
    e[1].position, e[1].color = 1.0, (1.0, 0.80, 0.36, 1)
    for pos, c in ((0.18, (0.10, 0.006, 0.001, 1)), (0.42, (0.75, 0.085, 0.008, 1)), (0.70, (1.0, 0.33, 0.04, 1))):
        k = e.new(pos)
        k.color = c
    nt.links.new(heat, ramp.inputs[0])
    return ramp.outputs[0]


def molten(mat, glow=1.0):
    """After `shadeMolten`: heat map in the cracks, hot plate edges, lava core (vertex colour g)."""
    nt = mat.node_tree
    n, link = nt.nodes, nt.links.new
    bsdf = next(x for x in n if x.type == "BSDF_PRINCIPLED")
    heat_img = next(x for x in n if x.type == "TEX_IMAGE" and "heat" in x.image.name)
    for l in list(bsdf.inputs["Emission Color"].links) + list(bsdf.inputs["Base Color"].links):
        nt.links.remove(l)
    albedo = next(x for x in n if x.type == "TEX_IMAGE" and "albedo" in x.image.name)
    link(albedo.outputs[0], bsdf.inputs["Base Color"])  # the importer multiplies the masks into it
    attr = n.new("ShaderNodeVertexColor")
    attr.layer_name = "Color"
    sep = n.new("ShaderNodeSeparateColor")
    link(attr.outputs[0], sep.inputs[0])

    def math_node(op, a, b=0.0, c=None, clamp=False):
        m = n.new("ShaderNodeMath")
        m.operation, m.use_clamp = op, clamp
        for i, v in enumerate((a, b) if c is None else (a, b, c)):
            if isinstance(v, (int, float)):
                m.inputs[i].default_value = v
            else:
                link(v, m.inputs[i])
        return m.outputs[0]

    noise = n.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 9.0
    noise.inputs["Detail"].default_value = 3.0
    coord = n.new("ShaderNodeTexCoord")
    link(coord.outputs["Object"], noise.inputs["Vector"])
    flow = math_node("MULTIPLY_ADD", noise.outputs[0], 1.3, 0.05)
    bw = n.new("ShaderNodeRGBToBW")
    link(heat_img.outputs[0], bw.inputs[0])
    crack = math_node("MULTIPLY", bw.outputs[0], flow)
    core = math_node("MULTIPLY_ADD", sep.outputs[1], 2.0, -1.0, clamp=True)
    rock = math_node("MULTIPLY_ADD", sep.outputs[1], -2.0, 1.0, clamp=True)
    edge = math_node("MULTIPLY", math_node("POWER", sep.outputs[0], 5.0), rock)
    heat = math_node("MULTIPLY_ADD", edge, 0.16, crack)
    core_heat = math_node("MULTIPLY", core, math_node("MULTIPLY_ADD", noise.outputs[0], 2.0, -0.45))
    heat = math_node("MAXIMUM", heat, core_heat)
    link(lava_ramp(nt, heat), bsdf.inputs["Emission Color"])
    bsdf.inputs["Emission Strength"].default_value = glow
    bsdf.inputs["Specular IOR Level"].default_value = 0.35


def load(glow=1.0):
    bpy.ops.import_scene.gltf(filepath=str(MODEL))
    arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    body = next(o for o in bpy.data.objects if o.type == "MESH" and o.name.startswith("Scoriath"))
    for o in list(bpy.data.objects):
        if o.type == "MESH" and o is not body:
            bpy.data.objects.remove(o)
    molten(body.data.materials[0], glow)
    return arm, body


def pose(arm, clip, seconds):
    act = bpy.data.actions.get(clip + "_Scoriath") or bpy.data.actions[clip]
    arm.animation_data_create()
    for t in arm.animation_data.nla_tracks:
        t.mute = True
    arm.animation_data.action = act
    sc = bpy.context.scene
    f = act.frame_range[0] + seconds * sc.render.fps
    sc.frame_set(int(f), subframe=f - int(f))
    bpy.context.view_layer.update()


def bone(arm, name):
    return arm.matrix_world @ arm.pose.bones[name].head


def camera(target, yaw, pitch, dist, lens=60.0, roll=0.0):
    """yaw 0 looks him in the face; positive yaw goes round to his left."""
    sc = bpy.context.scene
    cam = sc.camera
    if cam is None:
        cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
        sc.collection.objects.link(cam)
        sc.camera = cam
    y, p = math.radians(yaw), math.radians(pitch)
    off = Vector((math.sin(y) * math.cos(p), -math.cos(y) * math.cos(p), math.sin(p))) * dist
    cam.location = Vector(target) + off
    rot = (-off).to_track_quat("-Z", "Y").to_matrix().to_4x4() @ Matrix.Rotation(math.radians(roll), 4, "Z")
    cam.rotation_euler = rot.to_euler()
    cam.data.lens = lens
    return cam


def light(kind, loc, energy, colour, size=1.0, target=None):
    d = bpy.data.lights.new("l", kind)
    d.energy, d.color = energy, colour
    if kind == "AREA":
        d.size = size
    elif kind == "POINT":
        d.shadow_soft_size = size
    o = bpy.data.objects.new("l", d)
    o.location = loc
    if target is not None:
        o.rotation_euler = (Vector(target) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
    bpy.context.scene.collection.objects.link(o)
    return o


def render(path):
    bpy.context.scene.render.filepath = str(path)
    bpy.ops.render.render(write_still=True)
