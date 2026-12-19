"""Blender 4.2, chr_hellhound_model.blend. Keyed in metres at 30 Hz, with planar leg IK."""
import math
import sys
from pathlib import Path

import bpy
from mathutils import Matrix, Vector

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from creature_rig import ual, add_bone, bind, finish

SIDES = (("l", 1), ("r", -1))


def skeleton():
    data = bpy.data.armatures.new("hellhound")
    rig = bpy.data.objects.new("hound_rig", data)
    bpy.context.scene.collection.objects.link(rig)
    bpy.context.view_layer.objects.active = rig
    rig.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    add_bone(rig, "root", (0, 0, 0), (0, 0, .2))

    def chain(parent, names, points):
        for name, a, b in zip(names.split(), points, points[1:]):
            add_bone(rig, name, a, b, parent)
            parent = name

    chain("root", "pelvis spine_1 spine_2 spine_3 chest neck_1 neck_2 head",
          [(0, .66, .87), (0, .48, .86), (0, .30, .87), (0, .10, .85),
           (0, -.10, .84), (0, -.33, .88), (0, -.48, 1.02), (0, -.63, 1.125), (0, -1.07, 1.01)])
    add_bone(rig, "jaw", (0, -.62, 1.085), (0, -1.04, .90), "head")
    chain("pelvis", "tail_1 tail_2 tail_3 tail_4 tail_5",
          [(0, .74, .90), (0, .91, .81), (0, .98, .69), (.05, 1.04, .52),
           (.11, 1.16, .40), (.195, 1.35, .33)])
    for side, s in SIDES:
        add_bone(rig, "ear_"+side, (.09*s, -.62, 1.19), (.25*s, -.55, 1.34), "head")
        for limb, parent, names, points in [
                ("front", "chest", "scapula upper lower paw toe",
                 [(.10,-.18,.97),(.156,-.318,.81),(.174,-.17,.57),(.172,-.228,.185),
                  (.175,-.277,.081),(.175,-.45,.04)]),
                ("hind", "pelvis", "thigh shin hock paw toe",
                 [(.132,.66,.87),(.143,.553,.572),(.16,.872,.35),(.165,.839,.093),
                  (.165,.766,.05),(.165,.627,.04)])]:
            chain(parent, " ".join(limb+"_"+n+"_"+side for n in names.split()),
                  [(s*x,y,z) for x,y,z in points])
    bpy.ops.object.mode_set(mode="OBJECT")
    rig.animation_data_create()
    return rig


# Frame, hip height offset, chest pitch, neck pitch, skull, jaw, tail, forepaw reach, hind reach.
# Positive pitch lowers the muzzle. Enter the locked set at 70%, then hold it until launch.
SET = (-.19, -4, 33, -25, 16, -52, .095, .08)
LAND = (-.085, 9, 18, -12, 0, -20, .24, -.12)
REST = (0,)*8
KEYS = {
    "growl": [(0, REST), (8, (-.045, 10, 15, -16, 11, -9, .06, 0)),
              (12, (-.06, 10, 20, -20, 15, -14, .06, 0)), (14, SET), (20, SET)],
    "lunge": [(0, SET), (2, (.10, -5, 6, 0, 27, -32, .32, -.31)),
              (5, (.19, 1, 0, -4, 33, -44, .45, -.40)),
              (7, (.07, 5, 4, -5, -4, -38, .36, -.31)), (9, LAND)],
    "recover": [(0, LAND), (3, (-.16, 12, 13, -8, 7, -4, .11, -.07)),
                (10, (-.05, 2, 6, -8, 14, -12, .02, 0)), (16, (0, 0, -4, 3, 5, 2, 0, 0)), (21, REST)],
    "hit": [(0, REST), (3, (-.065, -6, -9, -15, 13, 9, .04, 0)), (10, REST)],
    "rise": [(0, (-.20, -15, -6, -9, 17, 0, .31, 0)), (9, (-.15, -7, 10, -12, 4, 0, .17, .08)),
             (16, (.02, 1, 9, 1, 10, 0, -.06, 0)), (21, REST)],
    "death": [(0, REST), (5, (-.09, -6, -13, -16, 17, -16, .12, 0)),
              (15, (-.64, 0, 15, -4, 11, -8, 0, 0)), (20, (-.60, 0, 11, 2, 8, 2, 0, 0)),
              (27, (-.68, 0, 16, 1, 6, -3, 0, 0))]
}


def interpolate(keys, frame):
    for (a, v), (b, w) in zip(keys, keys[1:]):
        if frame <= b:
            t = (frame-a)/(b-a)
            t = t*t*(3-2*t)
            return [x+(y-x)*t for x, y in zip(v, w)]


def stride(name, phase, front, left):
    gallop = name == "gallop"
    if gallop:
        offset = (.51 if left else .38) if front else (0 if left else .13)
        stance, travel, height = .29, .66, .235
    else:
        offset = .5 if front == left else 0
        stance, travel, height = .46, .57, .125
    t = (phase-offset) % 1
    if t < stance:
        return travel*(.5-t/stance), 0
    swing = (t-stance)/(1-stance)
    return -.5*travel*math.cos(math.pi*swing), height*math.sin(math.pi*swing)**1.4


def ik(a, b, c, target, sign):
    # Intersect the two bone-length circles, choosing the elbow/stifle side.
    def angle(v):
        return math.atan2(v.z, v.y)
    d = target-a
    l1, l2 = (b-a).length, (c-b).length
    dist = max(abs(l1-l2)+.001, min(d.length, l1+l2-.001))
    theta = angle(d)+sign*math.acos((dist**2 + l1*l1 - l2*l2)/(2*dist*l1))
    joint = Vector((0, math.cos(theta), math.sin(theta)))*l1
    return math.degrees(theta-angle(b-a)), math.degrees(angle(d-joint)-angle(c-b))


def animate(rig, name):
    action = bpy.data.actions.new(name)
    rig.animation_data.action = action
    bones = rig.data.bones
    end = {"idle": 72, "trot": 16, "gallop": 11}.get(name) or KEYS[name][-1][0]
    gait = name in ("trot", "gallop")
    for frame in range(end+1):
        t = frame/end
        cycle = math.tau*t
        if name == "idle":
            breath = math.sin(cycle)
            values = (.008*breath, -.7*breath, 1.5*breath, -.9*breath, 2+2*math.cos(cycle*2), 0, 0, 0)
        elif gait:
            flex = (9 if name == "gallop" else 2)*math.sin(cycle)
            values = (-.046+.036*math.cos(2*cycle), flex, 8-flex, -7, 6, -21, 0, 0)
        else:
            values = interpolate(KEYS[name], frame)
        dz, pitch, neck, skull, jaw, tail, fore, hind = values
        roll = interpolate([(0,[0]), (5,[9]), (15,[99]), (20,[84]), (27,[92])], frame)[0] if name == "death" else 0
        delta = {}

        def pose(n, degrees=0, yaw=0, absolute=False):
            bone = bones[n]
            p = bone.head_local
            parent = delta[bone.parent.name] if bone.parent and bone.parent.name in delta else Matrix.Identity(4)
            head = parent @ p
            rotation = Matrix.Rotation(math.radians(degrees), 4, "X") @ Matrix.Rotation(math.radians(yaw), 4, "Z")
            if n == "pelvis":
                head.z += dz
                rotation = Matrix.Rotation(math.radians(-roll), 4, "Y") @ rotation
            elif not absolute:
                rotation = parent.to_3x3().to_4x4() @ rotation
            delta[n] = Matrix.Translation(head) @ rotation @ Matrix.Translation(-p)
            # Convert the posed world transform back into this bone's local rest basis.
            pb = rig.pose.bones[n]
            pb.matrix_basis = bone.matrix_local.inverted() @ parent.inverted() @ delta[n] @ bone.matrix_local
            pb.keyframe_insert("rotation_quaternion", frame=frame)
            if n == "pelvis":
                pb.keyframe_insert("location", frame=frame)

        pose("pelvis")
        for n, weight in (("spine_1", .45), ("spine_2", .3), ("spine_3", .25), ("chest", 0)):
            pose(n, pitch*weight)
        pose("neck_1", neck*.55)
        pose("neck_2", neck*.45)
        pose("head", skull)
        pose("jaw", jaw)
        for i in range(5):
            sway = 8*math.sin(cycle-i*.5) if name == "idle" else 0
            pose(f"tail_{i+1}", -tail*(.63 if i == 0 else .08), sway)
        for side, s in SIDES:
            twitch = max(0, math.sin(cycle*3+s))**10*18 if name == "idle" else 0
            pose("ear_"+side, twitch-neck*.35, s*twitch)
            for front in (True, False):
                def limb(n):
                    return ("front_" if front else "hind_")+n+"_"+side
                reach, lift = (fore if front else hind), 0
                if gait:
                    reach, lift = stride(name, t, front, s == 1)
                elif name == "lunge":
                    lift = (.32 if front else .34)*math.sin(math.pi*t)
                elif name == "rise" and front:
                    lift = max(0, s*math.sin(2*cycle))*.23
                if front:
                    pose(limb("scapula"), -reach*39)
                upper, lower = (limb("upper"), limb("lower")) if front else (limb("thigh"), limb("shin"))
                if name == "death":
                    pose(upper, (17 if front else -11)*t)
                    pose(lower, (-49 if front else 42)*t)
                    if not front:
                        pose(limb("hock"), -32*t)
                    pose(limb("paw"), 16*t)
                else:
                    a, b, c = bones[upper].head_local, bones[lower].head_local, bones[lower].tail_local
                    moved = delta[bones[upper].parent.name] @ a
                    target = c+Vector((0, -reach, lift))
                    first, second = ik(moved, b+(moved-a), c+(moved-a), target, 1 if front else -1)
                    pose(upper, first, absolute=True)
                    pose(lower, second, absolute=True)
                    if not front:
                        pose(limb("hock"), -lift*32, absolute=True)
                    pose(limb("paw"), lift*90, absolute=True)
                pose(limb("toe"), -lift*50)
    rig.animation_data.action = None
    return action


def ground_speed(rig, act):
    rig.animation_data.action = act
    samples = []
    for limb in ("front", "hind"):
        for side, _ in SIDES:
            points = []
            for frame in range(ual.action_end(act)+1):
                bpy.context.scene.frame_set(frame)
                points.append(rig.pose.bones[f"{limb}_toe_{side}"].head.copy())
            floor = min(p.z for p in points)
            for a, b in zip(points, points[1:]):
                if max(a.z, b.z) < floor+.025 and b.y > a.y:
                    samples.append((b.y-a.y)*ual.FPS)
    rig.animation_data.action = None
    return sum(samples)/len(samples)


bpy.context.scene.render.fps = ual.FPS
mesh = bpy.data.objects["hellhound"]
rig = skeleton()
bind(mesh, rig, hound=True)
clips = {n: animate(rig, n) for n in ("idle", "trot", "gallop", *KEYS)}
speeds = {n: ground_speed(rig, clips[n]) for n in ("trot", "gallop")}
finish(HERE, rig, mesh, clips, speeds)
