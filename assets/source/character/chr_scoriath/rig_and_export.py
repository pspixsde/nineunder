"""Rig Scoriath on the Quaternius Universal Animation Library skeleton, retarget its clips and
export assets/models/character/chr_scoriath.glb.

  blender -b assets/source/character/chr_scoriath/chr_scoriath_model.blend \
      -P assets/source/character/chr_scoriath/rig_and_export.py -- [--sheets DIR] [--no-export]

Needs the UAL glTF files (CC0) extracted to assets/source/character/quaternius_ual/ual1|ual2/.

* The UAL armature is refitted to Scoriath's joints (skeleton.json, plus his finger and thumb
  chains: from skeleton.json when it has them, else from scoriath_body.py); bone rolls follow
  the original bones.
* Clips are retargeted by copying each bone's world rotation from the UAL armature (scaled so
  its pelvis height matches his) and baking at the source 30 fps. Only the pelvis keeps a
  translation channel, so the clips stay in place (the engine has no root motion).
* The upper arms are spread outward a few degrees so the slim mannequin's swing clears his bulk.
* The roar, reload, barrier and lava wave are keyed on the fitted rig.
* The body is skinned with automatic (bone heat) weights; hard parts (horns, claws, shards,
  teeth) are separate mesh islands and are weighted rigidly to their nearest bone.
* Then each vertex keeps only the bones of its own limb plus the torso next to it (bone heat on
  a one-piece body bleeds between a hanging hand and the thigh beside it, or between the legs).
* skeleton.json "rigid_hands" (the sculpted body, v0.13.1): the finger bones do not deform; the
  hand and its claws move with hand_l / hand_r as one piece.
"""

import json
import math
import struct
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Matrix, Vector

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import scoriath_body as body  # noqa: E402

REPO = HERE.parents[3]
UAL_DIR = HERE.parent / "quaternius_ual"
UAL1 = UAL_DIR / "ual1" / "UAL1_Standard.glb"
UAL2 = UAL_DIR / "ual2" / "UAL2_Standard.glb"
OUT = REPO / "assets" / "models" / "character" / "chr_scoriath.glb"

FPS = 30                    # UAL's authoring rate: frame ranges are whole numbers at 30
ARM_SPREAD_DEG = 11.0       # outward roll of the upper arms (clears the torso; v0.13: wider body, was 7)
EMISSIVE_STRENGTH = 8.0     # emissive map stores glow / 8 (scoriath_surface.py)
PART_ISLAND_MAX = 1500      # mesh islands smaller than this are rigid hard parts
TARGET_RUN_SPEED = 7.0      # m/s: the player's base move speed (CharacterDesc::moveSpeed)

# (clip id, UAL source action(s), loop). Several sources are played back to back.
CLIPS = [
    ("idle", ["Idle_Loop"], True),
    ("jog", ["Jog_Fwd_Loop"], True),
    ("sprint", ["Sprint_Loop"], True),
    ("cast", ["Spell_Simple_Shoot"], False),
    ("dash_fwd", ["Shield_Dash"], False),
    ("hit", ["Hit_Chest"], False),
    ("hit_heavy", ["Hit_Knockback"], False),
    ("death", ["Death01"], False),
    ("wake", ["LayToIdle"], False),
]


def args() -> list[str]:
    return sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []


# ---------------------------------------------------------------------------------------------
# Source


def import_ual() -> tuple[bpy.types.Object, dict[str, bpy.types.Action]]:
    """Imports both libraries; returns the UAL1 armature and every action by clean name."""
    actions: dict[str, bpy.types.Action] = {}
    armature = None
    for path in (UAL1, UAL2):
        if not path.exists():
            raise SystemExit(f"missing {path}: extract the UAL Standard zips (see docs/CHARACTERS.md)")
        before_obj = set(bpy.data.objects)
        before_act = set(bpy.data.actions)
        bpy.ops.import_scene.gltf(filepath=str(path))
        new_obj = [o for o in bpy.data.objects if o not in before_obj]
        for a in bpy.data.actions:
            if a not in before_act:
                name = a.name.split("_Armature")[0]
                actions.setdefault(name, a)
        arm = next(o for o in new_obj if o.type == "ARMATURE")
        for o in new_obj:
            if o.type == "MESH":
                bpy.data.objects.remove(o, do_unlink=True)
        if armature is None:
            armature = arm
        else:
            bpy.data.objects.remove(arm, do_unlink=True)
    # The importer keys at the scene rate (set to 30 in main()), where frame ranges are whole.
    for a in actions.values():
        a.use_frame_range = False
    armature.animation_data_create()
    return armature, actions


def action_end(a: bpy.types.Action) -> int:
    return int(round(max(kp.co.x for fc in a.fcurves for kp in fc.keyframe_points)))


# ---------------------------------------------------------------------------------------------
# Target skeleton


def target_bones() -> dict[str, tuple[Vector, Vector]]:
    """UAL bone name -> (head, tail) on Scoriath, in metres (Blender: Z up, facing -Y)."""
    sk = json.loads((HERE / "skeleton.json").read_text())
    k = sk["scale"]
    J = {n: Vector(v) for n, v in sk["joints"].items()}
    j0 = None if "hands" in sk else body.skeleton()
    b: dict[str, tuple[Vector, Vector]] = {}
    spine_mid = J["spine"].lerp(J["chest"], 0.5)
    b["pelvis"] = (J["pelvis"], J["spine"])
    b["spine_01"] = (J["spine"], spine_mid)
    b["spine_02"] = (spine_mid, J["chest"])
    b["spine_03"] = (J["chest"], J["neck"])
    b["neck_01"] = (J["neck"], J["head"])
    b["Head"] = (J["head"], J["crown"])
    for tag, s in (("L", "l"), ("R", "r")):
        b[f"clavicle_{s}"] = (J[f"clavicle_{tag}"], J[f"shoulder_{tag}"])
        b[f"upperarm_{s}"] = (J[f"shoulder_{tag}"], J[f"elbow_{tag}"])
        b[f"lowerarm_{s}"] = (J[f"elbow_{tag}"], J[f"wrist_{tag}"])
        if j0 is None:
            chains = {name: [Vector(p) for p in pts] for name, pts in sk["hands"][tag].items()}
        else:
            chains = {name: [p * k for p in pts] for name, pts in body.hand_chains(j0, tag).items()}
        b[f"hand_{s}"] = (chains["palm"][0], chains["palm"][1])
        for finger in (*body.FINGER_NAMES, "thumb"):
            pts = chains[finger]
            for seg in range(3):
                b[f"{finger}_0{seg + 1}_{s}"] = (pts[seg], pts[seg + 1])
            tip = (pts[3] - pts[2]).normalized()
            b[f"{finger}_04_leaf_{s}"] = (pts[3], pts[3] + tip * 0.03)
        b[f"thigh_{s}"] = (J[f"hip_{tag}"], J[f"knee_{tag}"])
        b[f"calf_{s}"] = (J[f"knee_{tag}"], J[f"ankle_{tag}"])
        b[f"foot_{s}"] = (J[f"ankle_{tag}"], J[f"ball_{tag}"])
        b[f"ball_{s}"] = (J[f"ball_{tag}"], J[f"toe_{tag}"])
        b[f"ball_leaf_{s}"] = (J[f"toe_{tag}"], J[f"toe_{tag}"] + (J[f"toe_{tag}"] - J[f"ball_{tag}"]) * 0.4)
    return b


def build_rig(src: bpy.types.Object, placement=None, rigid_hands=None) -> bpy.types.Object:
    rig = src.copy()
    rig.data = src.data.copy()
    rig.name = rig.data.name = "scoriath_rig"
    rig.animation_data_clear()
    bpy.context.scene.collection.objects.link(rig)
    if placement is None:
        placement = target_bones()
    bpy.ops.object.select_all(action="DESELECT")
    bpy.context.view_layer.objects.active = rig
    rig.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    for eb in rig.data.edit_bones:
        eb.use_connect = False
    missing = []
    for eb in rig.data.edit_bones:
        if eb.name not in placement:
            if eb.name != "root":
                missing.append(eb.name)
            continue
        head, tail = placement[eb.name]
        old_dir = (eb.tail - eb.head).normalized()
        old_z = eb.z_axis.copy()
        q = old_dir.rotation_difference((tail - head).normalized())
        eb.head, eb.tail = head.copy(), tail.copy()
        eb.align_roll(q @ old_z)
    bpy.ops.object.mode_set(mode="OBJECT")
    if rigid_hands is None:
        rigid_hands = json.loads((HERE / "skeleton.json").read_text()).get("rigid_hands", False)
    fingers = tuple(f"{f}_" for f in (*body.FINGER_NAMES, "thumb"))
    for bone in rig.data.bones:
        bone.use_deform = (bone.name != "root" and "_leaf" not in bone.name
                           and not (rigid_hands and bone.name.startswith(fingers)))
    if missing:
        print("rig: bones left at UAL placement:", missing)
    return rig


# ---------------------------------------------------------------------------------------------
# Retarget


def setup_constraints(rig: bpy.types.Object, src: bpy.types.Object) -> None:
    for pb in rig.pose.bones:
        if pb.name not in src.pose.bones:
            continue
        c = pb.constraints.new("COPY_ROTATION")
        c.target, c.subtarget = src, pb.name
        c.target_space = c.owner_space = "WORLD"
        if pb.name == "pelvis":
            c = pb.constraints.new("COPY_LOCATION")
            c.target, c.subtarget = src, pb.name
            c.target_space = c.owner_space = "WORLD"


def clear_constraints(rig: bpy.types.Object) -> None:
    for pb in rig.pose.bones:
        for c in list(pb.constraints):
            pb.constraints.remove(c)


def bake_clip(rig, src, source: bpy.types.Action) -> bpy.types.Action:
    src.animation_data.action = source
    end = action_end(source)
    rig.animation_data_create()
    rig.animation_data.action = None
    bpy.ops.object.select_all(action="DESELECT")
    bpy.context.view_layer.objects.active = rig
    rig.select_set(True)
    bpy.ops.object.mode_set(mode="POSE")
    bpy.ops.pose.select_all(action="SELECT")
    bpy.ops.nla.bake(frame_start=0, frame_end=end, step=1, only_selected=True, visual_keying=True,
                     clear_constraints=False, clear_parents=False, use_current_action=False,
                     clean_curves=False, bake_types={"POSE"})
    bpy.ops.object.mode_set(mode="OBJECT")
    baked = rig.animation_data.action
    rig.animation_data.action = None
    # In place: rotation everywhere, translation on the pelvis only, no scale.
    for fc in list(baked.fcurves):
        bone = fc.data_path.split('"')[1] if '"' in fc.data_path else ""
        if fc.data_path.endswith("scale") or (fc.data_path.endswith("location") and bone != "pelvis"):
            baked.fcurves.remove(fc)
    return baked


def append_action(dst: bpy.types.Action, extra: bpy.types.Action, offset: int) -> None:
    for fc in extra.fcurves:
        target = dst.fcurves.find(fc.data_path, index=fc.array_index)
        if target is None:
            target = dst.fcurves.new(fc.data_path, index=fc.array_index)
        for kp in fc.keyframe_points:
            target.keyframe_points.insert(kp.co.x + offset, kp.co.y, options={"FAST"})
        target.update()


def rotate_about_head(pb: bpy.types.PoseBone, axis: Vector, degrees: float) -> None:
    """Rotates a posed bone in armature space about its own head."""
    m = pb.matrix.copy()
    head = m.to_translation()
    r = Matrix.Rotation(math.radians(degrees), 4, axis)
    pb.matrix = Matrix.Translation(head) @ r @ Matrix.Translation(-head) @ m


def spread_arms(rig, action: bpy.types.Action) -> None:
    if abs(ARM_SPREAD_DEG) < 1e-3:
        return
    rig.animation_data.action = action
    scene = bpy.context.scene
    for f in range(0, action_end(action) + 1):
        scene.frame_set(f)
        for s, sign in (("l", -1.0), ("r", 1.0)):
            pb = rig.pose.bones[f"upperarm_{s}"]
            rotate_about_head(pb, Vector((0.0, 1.0, 0.0)), sign * ARM_SPREAD_DEG)
            bpy.context.view_layer.update()
            pb.keyframe_insert("rotation_quaternion", frame=f)
    rig.animation_data.action = None


# ---------------------------------------------------------------------------------------------
# Hand-keyed ult: gather, then a roar with the arms flung wide and the head thrown back.

ULT_BONES = ["spine_01", "spine_02", "spine_03", "neck_01", "Head", "clavicle_l", "clavicle_r",
             "upperarm_l", "upperarm_r", "lowerarm_l", "lowerarm_r", "hand_l", "hand_r"]
X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))
# pose -> list of (bone, axis, degrees) in armature space, applied parents-first.
ULT_POSES = {
    "gather": [("spine_01", X, 10), ("spine_02", X, 10), ("spine_03", X, 8), ("Head", X, 12),
               ("upperarm_l", Y, 12), ("upperarm_r", Y, -12), ("upperarm_l", Z, -25), ("upperarm_r", Z, 25),
               ("lowerarm_l", Z, -45), ("lowerarm_r", Z, 45)],
    "roar": [("spine_01", X, -8), ("spine_02", X, -10), ("spine_03", X, -10), ("neck_01", X, -12),
             ("Head", X, -22), ("clavicle_l", Y, -12), ("clavicle_r", Y, 12),
             ("upperarm_l", Y, -95), ("upperarm_r", Y, 95), ("upperarm_l", Z, 10), ("upperarm_r", Z, -10),
             ("lowerarm_l", Y, -20), ("lowerarm_r", Y, 20)],
    "roar2": [("spine_01", X, -9), ("spine_02", X, -11), ("spine_03", X, -11), ("neck_01", X, -10),
              ("Head", X, -26), ("clavicle_l", Y, -14), ("clavicle_r", Y, 14),
              ("upperarm_l", Y, -100), ("upperarm_r", Y, 100), ("upperarm_l", Z, 12), ("upperarm_r", Z, -12),
              ("lowerarm_l", Y, -25), ("lowerarm_r", Y, 25)],
}
ULT_KEYS = [(9, "gather"), (16, "roar"), (28, "roar2"), (40, "roar"), (52, "roar2")]
ULT_END = 66


def make_ult(rig, idle: bpy.types.Action) -> bpy.types.Action:
    ult = idle.copy()
    ult.name = "ult"
    rig.animation_data.action = ult
    scene = bpy.context.scene
    scene.frame_set(0)
    bpy.context.view_layer.update()
    rest_local = {n: rig.pose.bones[n].rotation_quaternion.copy() for n in ULT_BONES}
    poses = {}
    order = [pb.name for pb in rig.pose.bones if pb.name in ULT_BONES]  # parents first
    for pose_name, moves in ULT_POSES.items():
        for n in ULT_BONES:
            rig.pose.bones[n].rotation_quaternion = rest_local[n]
        bpy.context.view_layer.update()
        for bone in order:
            for b, axis, deg in moves:
                if b == bone:
                    rotate_about_head(rig.pose.bones[b], axis, deg)
                    bpy.context.view_layer.update()
        poses[pose_name] = {n: rig.pose.bones[n].rotation_quaternion.copy() for n in ULT_BONES}
    # Replace the idle keys of the acting bones with the authored ones; trim to ULT_END.
    for fc in ult.fcurves:
        bone = fc.data_path.split('"')[1] if '"' in fc.data_path else ""
        for kp in list(reversed(fc.keyframe_points)):
            if kp.co.x > ULT_END or (bone in ULT_BONES and 0 < kp.co.x < ULT_END):
                fc.keyframe_points.remove(kp)
    for frame, pose_name in ULT_KEYS:
        for n, q in poses[pose_name].items():
            pb = rig.pose.bones[n]
            pb.rotation_quaternion = q
            pb.keyframe_insert("rotation_quaternion", frame=frame)
    for n in ULT_BONES:
        rig.pose.bones[n].rotation_quaternion = rest_local[n]
        rig.pose.bones[n].keyframe_insert("rotation_quaternion", frame=ULT_END)
    rig.animation_data.action = None
    return ult


# ---------------------------------------------------------------------------------------------
# Hand-keyed two-handed actions


# Frame, spine pitch, upper arm, forearm and claw directions in rig space (+X left, -Y forward).
# Mirror the left arm. Stagger the wrists in depth at the cross to clear the thick gauntlets.
HAND_KEYS = {
    "reload": (40, [
        (6, 12, (.6, .2, -1), (.3, -.9, -.6), (.3, -1, -.4)),
        (14, -4, (.8, -.3, -.7), (.2, -.55, 1), (.3, -.95, .65)),
        (21, 4, (.7, -.4, -.8), (.1, -.8, 1), (.12, -1, .6)),
        (22, -9, (1, -.28, -.35), (.25, -.45, 1), (.4, -.8, 1)),
        (25, -12, (1, -.1, -.2), (.4, -.2, 1), (.5, -.6, 1)),
        (30, -4, (1, -.1, -.6), (.35, -.65, .9), (.45, -1, .46)),
        (36, 7, (.55, 0, -1), (.1, -1, -.4), (.15, -1, -.7))]),
    "barrier": (26, [
        (3, 5, (.5, -.35, -1), (-.4, -1, -.2), (-.6, -1, -.3)),
        (7, 10, (-.5, -.94, -1.42), (-1, -.48, .57), (-1, -.08, .68)),
        (9, 14, (-.6, -.92, -1.5), (-1, -.44, .64), (-1, 0, .8)),
        (16, 10, (-.5, -.94, -1.42), (-1, -.48, .57), (-1, -.08, .68)),
        (21, 4, (.2, -.6, -1), (-.4, -1, .08), (-.3, -1, -.12))]),
    "lava_wave": (23, [
        (2, 14, (.6, .6, -1), (.5, .15, -1), (.3, -.2, -1)),
        (4, 33, (.55, .28, -1), (.3, -.42, -1), (.12, -.3, -1)),
        (6, 39, (.24, -.8, -1), (-.1, -1, -.7), (-.3, -1, -.8)),
        (9, 26, (-.18, -1, -.3), (-.38, -1, .1), (-.42, -1, -.15)),
        (12, 17, (-.06, -1, -.12), (-.26, -1, .16), (-.24, -1, .05)),
        (17, 10, (.55, -.65, -1), (.15, -1, -.65), (.12, -.6, -1))]),
}


def make_hands(rig, idle, name):
    end, keys = HAND_KEYS[name]
    act = idle.copy()
    act.name = name
    rig.animation_data.action = act
    bpy.context.scene.frame_set(0)
    bones = rig.pose.bones
    rest = {n: bones[n].rotation_quaternion.copy() for n in ULT_BONES}
    for fc in act.fcurves:
        acting = fc.data_path.split('"')[1] in rest
        for kp in list(reversed(fc.keyframe_points)):
            if kp.co.x > end or (acting and kp.co.x > 0):
                fc.keyframe_points.remove(kp)
    previous = rest.copy()
    for frame, pitch, upper, lower, hand in keys + [(end, 0, None, None, None)]:
        for n in rest:
            bones[n].rotation_quaternion = rest[n]
        bpy.context.view_layer.update()
        if upper:
            for n, share in (("spine_01", .35), ("spine_02", .35), ("spine_03", .3), ("Head", -.5)):
                rotate_about_head(bones[n], X, pitch * share)
                bpy.context.view_layer.update()
            for side, sign in (("l", 1), ("r", -1)):
                for part, (x, y, z) in zip(("upperarm", "lowerarm", "hand"), (upper, lower, hand)):
                    pb = bones[part + "_" + side]
                    if name == "barrier" and 7 <= frame <= 16 and part == "lowerarm":
                        y -= sign * .34
                    delta = pb.vector.rotation_difference(Vector((sign * x, y, z)))
                    rotate_about_head(pb, delta.axis, math.degrees(delta.angle))
                    bpy.context.view_layer.update()
                    if name == "reload" and part == "lowerarm" and 14 <= frame <= 30:
                        rotate_about_head(pb, pb.vector.normalized(), sign * 78)
                    bpy.context.view_layer.update()
        for n in rest:
            pb = bones[n]
            if pb.rotation_quaternion.dot(previous[n]) < 0:
                pb.rotation_quaternion.negate()
            previous[n] = pb.rotation_quaternion.copy()
            pb.keyframe_insert("rotation_quaternion", frame=frame)
    rig.animation_data.action = None
    return act


def ground_speed(rig, action: bpy.types.Action) -> tuple[float, list[float]]:
    """(m/s the planted foot slides backwards = how fast the clip runs over the ground,
    [left, right] foot-plant phase 0..1 within the loop)."""
    rig.animation_data.action = action
    scene = bpy.context.scene
    end = action_end(action)
    speeds = []
    contacts = []
    for s in ("l", "r"):
        track = []
        for f in range(0, end + 1):
            scene.frame_set(f)
            track.append(rig.matrix_world @ rig.pose.bones[f"ball_{s}"].head)
        zmin = min(p.z for p in track)
        planted = [p.z < zmin + 0.03 for p in track]
        for a, b in zip(track, track[1:]):
            if a.z < zmin + 0.03 and b.z < zmin + 0.03:
                speeds.append(abs(b.y - a.y) * FPS)
        # Plant = first planted frame after a lifted one (wrapping around the loop).
        n = len(track) - 1  # last frame repeats the first
        plant = next((f for f in range(n) if planted[f] and not planted[f - 1]), 0)
        contacts.append(round(plant / n, 3))
    rig.animation_data.action = None
    return sum(speeds) / max(1, len(speeds)), contacts


# ---------------------------------------------------------------------------------------------
# Skinning


def mesh_islands(me: bpy.types.Mesh) -> list[list[int]]:
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.verts.ensure_lookup_table()
    seen = [False] * len(bm.verts)
    islands = []
    for v in bm.verts:
        if seen[v.index]:
            continue
        stack, island = [v], []
        seen[v.index] = True
        while stack:
            cur = stack.pop()
            island.append(cur.index)
            for e in cur.link_edges:
                o = e.other_vert(cur)
                if not seen[o.index]:
                    seen[o.index] = True
                    stack.append(o)
        islands.append(island)
    bm.free()
    return islands


def nearest_bone(rig, p: Vector) -> str:
    best, best_d = "pelvis", 1e9
    for bone in rig.data.bones:
        if not bone.use_deform:
            continue
        a, b = bone.head_local, bone.tail_local
        ab = b - a
        t = max(0.0, min(1.0, (p - a).dot(ab) / max(ab.length_squared, 1e-9)))
        d = (a + ab * t - p).length
        if d < best_d:
            best, best_d = bone.name, d
    return best


def skin(mesh_ob: bpy.types.Object, rig: bpy.types.Object, rigid_bone=None, cleanup=None) -> None:
    if rigid_bone is None:
        mesh_ob.vertex_groups.clear()
    # Triangulate first (tangents need tris / quads) and drop anything degenerate.
    bm = bmesh.new()
    bm.from_mesh(mesh_ob.data)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.to_mesh(mesh_ob.data)
    bm.free()
    mesh_ob.data.validate()
    islands = mesh_islands(mesh_ob.data)
    parts = [i for i in islands if len(i) < PART_ISLAND_MAX]
    print(f"skin: {len(islands)} islands, {len(parts)} rigid parts")
    # Split the parts off, weight the body with bone heat, then join them back.
    part_verts = {v for i in parts for v in i}
    bpy.ops.object.select_all(action="DESELECT")
    bpy.context.view_layer.objects.active = mesh_ob
    mesh_ob.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="DESELECT")
    bpy.ops.object.mode_set(mode="OBJECT")
    for v in mesh_ob.data.vertices:
        v.select = v.index in part_verts
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.separate(type="SELECTED")
    bpy.ops.object.mode_set(mode="OBJECT")
    parts_ob = next(o for o in bpy.context.selected_objects if o != mesh_ob)

    if rigid_bone:
        mesh_ob.vertex_groups.clear()
        tags = {v.index: parts_ob.vertex_groups[v.groups[0].group].name for v in parts_ob.data.vertices}
        parts_ob.vertex_groups.clear()
    # Rigid parts: one bone per island (by its centroid; the head takes anything above the neck).
    for island in mesh_islands(parts_ob.data):
        c = sum((parts_ob.data.vertices[i].co for i in island), Vector()) / len(island)
        if rigid_bone:
            bone = rigid_bone(tags[island[0]], c)
        else:
            bone = "Head" if c.z > rig.data.bones["neck_01"].head_local.z + 0.05 and abs(c.x) < 0.45 else nearest_bone(rig, c)
        vg = parts_ob.vertex_groups.get(bone) or parts_ob.vertex_groups.new(name=bone)
        vg.add(island, 1.0, "REPLACE")

    bpy.ops.object.select_all(action="DESELECT")
    mesh_ob.select_set(True)
    rig.select_set(True)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.object.parent_set(type="ARMATURE_AUTO")

    bpy.ops.object.select_all(action="DESELECT")
    parts_ob.select_set(True)
    mesh_ob.select_set(True)
    bpy.context.view_layer.objects.active = mesh_ob
    bpy.ops.object.join()

    (cleanup or keep_own_limb)(mesh_ob)
    bpy.ops.object.vertex_group_limit_total(group_select_mode="ALL", limit=4)
    bpy.ops.object.vertex_group_normalize_all(lock_active=False)
    unweighted = sum(1 for v in mesh_ob.data.vertices if not any(g.weight > 1e-4 for g in v.groups))
    print(f"skin: unweighted vertices: {unweighted}")


def bone_region(name: str) -> str:
    """Which limb a bone belongs to: arm_l / arm_r / leg_l / leg_r, or core."""
    side = name.rsplit("_", 1)[-1]
    if side in ("l", "r"):
        if name.startswith(("thigh", "calf", "foot", "ball")):
            return f"leg_{side}"
        return f"arm_{side}"
    return "core"


# Bones of a neighbouring region a vertex may still blend with (the joints where limbs meet).
JOINT_BLEND = {
    "core": {"clavicle_l", "clavicle_r", "upperarm_l", "upperarm_r", "thigh_l", "thigh_r"},
    "arm_l": {"spine_03", "spine_02", "neck_01"},
    "arm_r": {"spine_03", "spine_02", "neck_01"},
    "leg_l": {"pelvis", "spine_01"},
    "leg_r": {"pelvis", "spine_01"},
}


def keep_own_limb(mesh_ob) -> None:
    """Each vertex keeps the bones of the region its strongest bone belongs to, plus that region's
    joint neighbours; the rest of its weight (bleed into another limb) is dropped."""
    names = {vg.index: vg.name for vg in mesh_ob.vertex_groups}
    dropped = 0
    for v in mesh_ob.data.vertices:
        if not v.groups:
            continue
        top = max(v.groups, key=lambda g: g.weight)
        region = bone_region(names[top.group])
        for g in list(v.groups):
            n = names[g.group]
            if g.weight > 0.0 and bone_region(n) != region and n not in JOINT_BLEND[region]:
                mesh_ob.vertex_groups[g.group].remove([v.index])
                dropped += 1
    print(f"skin: dropped {dropped} cross-limb weights")


# ---------------------------------------------------------------------------------------------
# Review sheets


def render_sheets(rig, actions: dict[str, bpy.types.Action], out_dir: Path, frames: int = 8) -> None:
    out_dir.mkdir(parents=True, exist_ok=True)
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.light = "STUDIO"
    scene.display.shading.color_type = "MATERIAL"
    scene.render.resolution_x, scene.render.resolution_y = 360, 460
    scene.render.film_transparent = False
    cam_data = bpy.data.cameras.new("sheet_cam")
    cam_data.lens = 50
    cam = bpy.data.objects.new("sheet_cam", cam_data)
    scene.collection.objects.link(cam)
    scene.camera = cam
    aim = bpy.data.objects.new("sheet_aim", None)
    scene.collection.objects.link(aim)
    aim.location = (0.0, 0.0, 1.05)
    cam.location = (2.9, -5.6, 1.7)  # front three-quarter (he faces -Y), his left side
    track = cam.constraints.new("TRACK_TO")
    track.target = aim
    track.track_axis, track.up_axis = "TRACK_NEGATIVE_Z", "UP_Y"
    for name, act in actions.items():
        rig.animation_data.action = act
        end = action_end(act)
        for i in range(frames):
            f = round(end * i / max(1, frames - 1))
            scene.frame_set(f)
            scene.render.filepath = str(out_dir / f"{name}_{i}.png")
            bpy.ops.render.render(write_still=True)
    rig.animation_data.action = None


# ---------------------------------------------------------------------------------------------
# Export + checks


def set_material_strength(mesh_ob) -> None:
    for slot in mesh_ob.material_slots:
        for node in slot.material.node_tree.nodes:
            if node.type == "BSDF_PRINCIPLED":
                node.inputs["Emission Strength"].default_value = EMISSIVE_STRENGTH


def export(rig, mesh_ob, actions: dict[str, bpy.types.Action], out=OUT) -> None:
    keep = set(actions.values())
    for a in list(bpy.data.actions):
        if a not in keep:
            bpy.data.actions.remove(a)
    rig.animation_data_create()
    for name, a in actions.items():
        a.name = name
        a.use_fake_user = True
        track = rig.animation_data.nla_tracks.new()
        track.name = name
        track.strips.new(name, 0, a)
    rig.animation_data.action = None
    bpy.context.scene.frame_set(0)
    bpy.context.scene.render.fps = FPS
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    mesh_ob.select_set(True)
    bpy.context.view_layer.objects.active = rig
    out.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.export_scene.gltf(
        filepath=str(out), export_format="GLB", use_selection=True,
        export_animations=True, export_animation_mode="ACTIONS", export_force_sampling=True,
        export_skins=True, export_all_influences=False, export_def_bones=False,
        export_yup=True, export_tangents=True, export_materials="EXPORT", export_morph=False,
        export_anim_single_armature=True, export_reset_pose_bones=True)
    print(f"exported {out}")


def check(expected: list[str]) -> None:
    data = OUT.read_bytes()
    length = struct.unpack_from("<I", data, 12)[0]
    gltf = json.loads(data[20 : 20 + length])
    skins = len(gltf.get("skins", []))
    anims = [a["name"] for a in gltf.get("animations", [])]
    tris = 0
    for m in gltf["meshes"]:
        for p in m["primitives"]:
            tris += gltf["accessors"][p["indices"]]["count"] // 3
    ymax = max(gltf["accessors"][p["attributes"]["POSITION"]]["max"][1] for m in gltf["meshes"] for p in m["primitives"])
    ext = gltf.get("extensionsUsed", [])
    print(f"check: skins={skins} tris={tris} height={ymax:.3f} anims={anims} ext={ext}")
    problems = []
    if skins != 1:
        problems.append("expected one skin")
    if tris > 30000:
        problems.append("over 30k tris")
    if abs(ymax - 2.30) > 0.02:
        problems.append("height not 2.30 +- 0.02")
    missing = [c for c in expected if c not in anims]
    if missing:
        problems.append(f"missing clips {missing}")
    if problems:
        raise SystemExit("check FAILED: " + "; ".join(problems))
    print("check: OK")


def main() -> None:
    a = args()
    scene = bpy.context.scene
    scene.render.fps = FPS
    mesh_ob = bpy.data.objects["scoriath"]
    src, ual = import_ual()
    src_pelvis = src.data.bones["pelvis"].head_local.z
    rig = build_rig(src)
    s = rig.data.bones["pelvis"].head_local.z / src_pelvis
    src.scale = (s, s, s)
    bpy.context.view_layer.update()
    print(f"retarget: source scaled x{s:.3f}")
    setup_constraints(rig, src)

    clips: dict[str, bpy.types.Action] = {}
    loops: dict[str, bool] = {}
    for clip_id, sources, loop in CLIPS:
        baked = None
        for name in sources:
            part = bake_clip(rig, src, ual[name])
            if baked is None:
                baked = part
            else:
                append_action(baked, part, action_end(baked))
                bpy.data.actions.remove(part)
        baked.name = clip_id
        clips[clip_id] = baked
        loops[clip_id] = loop
        print(f"clip {clip_id}: {sources} -> {action_end(baked) + 1} frames")
    clear_constraints(rig)
    for act in clips.values():
        spread_arms(rig, act)
    clips["ult"] = make_ult(rig, clips["idle"])

    for name in HAND_KEYS:
        clips[name] = make_hands(rig, clips["idle"], name)

    measured = {c: ground_speed(rig, clips[c]) for c in ("jog", "sprint")}
    speeds = {c: m[0] for c, m in measured.items()}
    print(f"ground speed (m/s at 1x): {speeds}")
    run = min(speeds, key=lambda c: abs(speeds[c] - TARGET_RUN_SPEED))
    clips["run_fwd"] = clips.pop(run)
    other = "sprint" if run == "jog" else "jog"
    bpy.data.actions.remove(clips.pop(other))
    run_speed = speeds[run]
    print(f"run_fwd <- {run} ({run_speed:.2f} m/s)")

    skin(mesh_ob, rig)
    set_material_strength(mesh_ob)
    if "--hands-sheets" in a:
        render_sheets(rig, {n: clips[n] for n in HAND_KEYS}, Path(a[a.index("--hands-sheets") + 1]), 10)
    if "--sheets" in a:
        render_sheets(rig, clips, Path(a[a.index("--sheets") + 1]))
    bpy.data.objects.remove(src, do_unlink=True)

    meta = {"fps": FPS, "run_clip": run, "run_speed": round(run_speed, 3), "run_contacts": measured[run][1],
            "clips": {n: round((action_end(c)) / FPS, 3) for n, c in clips.items()}}
    (HERE / "clips.json").write_text(json.dumps(meta, indent=1))
    if "--no-export" not in a:
        export(rig, mesh_ob, clips)
        check(list(clips))
        bpy.ops.wm.save_as_mainfile(filepath=str(HERE / "chr_scoriath_rigged.blend"), relative_remap=True)


if __name__ == "__main__":
    main()
