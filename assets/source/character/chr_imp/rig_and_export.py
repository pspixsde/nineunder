"""Run in Blender with chr_imp_model.blend open. Optional -- --sheets DIR."""
import json
import sys
from pathlib import Path

import bpy
from mathutils import Vector

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from creature_rig import ual, add_bone, bind, finish


def fit(src):
    j = json.loads((HERE / "skeleton.json").read_text())
    placement = {}
    for chain in ("pelvis spine_01 spine_02 spine_03 neck_01 Head crown",
                  "clavicle upperarm lowerarm hand fingers", "thigh calf foot ball toe"):
        names = chain.split()
        for side, sign in ([("", 1)] if names[0] == "pelvis" else [("_l", 1), ("_r", -1)]):
            def point(n):
                x, y, z = j[n]
                return Vector((x*sign, y, z))
            for a, b in zip(names, names[1:]):
                placement[a+side] = point(a), point(b)
    rig = ual.build_rig(src, placement, rigid_hands=True)
    rig.name = rig.data.name = "imp_rig"
    bpy.ops.object.mode_set(mode="EDIT")
    for bone in list(rig.data.edit_bones):
        if bone.name not in placement and bone.name != "root":
            rig.data.edit_bones.remove(bone)
    add_bone(rig, "jaw", j["jaw"], j["chin"], "Head")
    bpy.ops.object.mode_set(mode="OBJECT")
    return rig


def bend(rig, pitch, head, jaw, flare, reach):
    def turn(n, axis, degrees):
        ual.rotate_about_head(rig.pose.bones[n], axis, degrees)
        bpy.context.view_layer.update()
    for n, weight in (("spine_01", .28), ("spine_02", .29), ("spine_03", .26), ("neck_01", .17)):
        turn(n, ual.X, pitch*weight)
    turn("Head", ual.X, head)
    turn("jaw", ual.X, jaw)
    for side, sign in (("l", -1), ("r", 1)):
        turn("upperarm_"+side, ual.Y, sign*flare)
        turn("upperarm_"+side, ual.X, reach)


def stoop(rig, clip, name):
    rig.animation_data.action = clip
    end = ual.action_end(clip)
    for f in range(end+1):
        bpy.context.scene.frame_set(f)
        k = max(0, 1-2*f/end) if name == "death" else 1
        # Zombie loops already droop at the neck. Lift the face to sight the player.
        zombie = name in ("idle", "walk")
        bend(rig, (12 if zombie else 26)*k, (-40 if zombie else -20)*k, 0, 10*k, -18*k)
        for pb in rig.pose.bones:
            pb.keyframe_insert("rotation_quaternion", frame=f)
    rig.animation_data.action = None


# Frame, extra spine flexion, skull pitch, jaw opening, arm spread and swing.
# The same release key bridges the last wind-up sample and the first frame of spit.
REST = (0, 0, 0, 0, 0)
RELEASE = (16, -16, 16, 29, 15)
KEYS = {
    "spit_windup": [(0, REST), (5, (13, -3, -6, 9, -18)), (13, (-30, -7, 11, 48, 4)),
                    (17, (-27, -6, 15, 50, 7)), (20, RELEASE)],
    "spit": [(0, RELEASE), (2, (24, -16, 19, 24, 21)), (6, (-8, 1, 3, 10, -15)), (12, REST)],
    "rise": [(0, (25, -9, 6, 26, -110)), (8, (16, -24, 10, 21, -90)),
             (15, (-13, -9, 5, 40, -26)), (21, REST)]
}


def keyed(rig, idle, name):
    rig.animation_data.action = idle
    bpy.context.scene.frame_set(0)
    rest = {pb.name: pb.matrix_basis.copy() for pb in rig.pose.bones}
    act = bpy.data.actions.new(name)
    rig.animation_data.action = act
    for f, key in KEYS[name]:
        for pb in rig.pose.bones:
            pb.matrix_basis = rest[pb.name]
        bpy.context.view_layer.update()
        bend(rig, *key)
        for pb in rig.pose.bones:
            pb.keyframe_insert("rotation_quaternion", frame=f)
        rig.pose.bones["pelvis"].keyframe_insert("location", frame=f)
    rig.animation_data.action = None
    return act


bpy.context.scene.render.fps = ual.FPS
mesh = bpy.data.objects["imp"]
src, library = ual.import_ual()
rig = fit(src)
scale = rig.data.bones["pelvis"].head_local.z / src.data.bones["pelvis"].head_local.z
src.scale = (scale,)*3
bpy.context.view_layer.update()
ual.setup_constraints(rig, src)
sources = {"idle": "Zombie_Idle_Loop", "walk": "Zombie_Walk_Fwd_Loop", "run": "Jog_Fwd_Loop",
           "hit": "Hit_Chest", "stagger": "Hit_Knockback", "death": "Death01"}
clips = {n: ual.bake_clip(rig, src, library[key]) for n, key in sources.items()}
ual.clear_constraints(rig)
bpy.data.objects.remove(src, do_unlink=True)
for name, clip in clips.items():
    stoop(rig, clip, name)
# The UAL knockback ends supine. Recover to the idle pose before AI control resumes.
rig.animation_data.action = clips["idle"]
bpy.context.scene.frame_set(0)
rest = {pb.name: pb.matrix_basis.copy() for pb in rig.pose.bones}
rig.animation_data.action = clips["stagger"]
for frame in range(10, 26):
    bpy.context.scene.frame_set(frame)
    for pb in rig.pose.bones:
        pb.matrix_basis = pb.matrix_basis.lerp(rest[pb.name], (frame-9)/16)
        pb.keyframe_insert("rotation_quaternion", frame=frame)
    rig.pose.bones["pelvis"].keyframe_insert("location", frame=frame)
rig.animation_data.action = None
for name in KEYS:
    clips[name] = keyed(rig, clips["idle"], name)
speeds = {n: ual.ground_speed(rig, clips[n])[0] for n in ("walk", "run")}
bind(mesh, rig)
finish(HERE, rig, mesh, clips, speeds)
