"""Scoriath body definition: proportion skeleton + block-out volumes (Blender coordinates).

Blender space: Z up, the character faces -Y, his left side is +X. glTF export turns this into
Y up, facing +Z (what nine::PlayerAnimator expects). Units: metres. Height 2.30 m (horn tips).

Everything here is plain data + small bmesh helpers, so build_model.py stays readable and the
look can be tuned by editing numbers.
"""

from __future__ import annotations

import math

import bmesh
from mathutils import Euler, Matrix, Vector

HEIGHT = 2.30
ARM_ANGLE_DEG = 42.0  # A-pose: upper arm angle down from horizontal (matches the rig's rest pose)
HAND_SCALE = 1.6      # v0.13 (PLAYTEST #10): huge stone hands; scales palm, fingers and thumb
FOOT_SCALE = 1.2
HEAD_SCALE = 1.2     # the head and its horns, teeth and crest; it must not read as a pinhead


def _arm_dir(angle_deg: float, side: float) -> Vector:
    a = math.radians(angle_deg)
    return Vector((side * math.cos(a), 0.0, -math.sin(a)))


def skeleton(arm_angle_deg: float = ARM_ANGLE_DEG) -> dict[str, Vector]:
    """Joint positions. L = +X. Values for the left side are mirrored for the right."""
    # v0.13 (PLAYTEST #10): top-heavy. The head sits low and forward between the shoulders on a
    # short neck; wide shoulders; long arms (hanging, the hands reach the knees); a wider stance.
    j: dict[str, Vector] = {
        "pelvis": Vector((0.0, 0.0, 1.06)),
        "spine": Vector((0.0, 0.0, 1.25)),
        "chest": Vector((0.0, 0.0, 1.53)),
        "neck": Vector((0.0, -0.03, 1.83)),
        "head": Vector((0.0, -0.08, 1.93)),
        "crown": Vector((0.0, -0.07, 2.10)),
    }
    for side, tag in ((1.0, "L"), (-1.0, "R")):
        shoulder = Vector((side * 0.47, 0.03, 1.77))
        d = _arm_dir(arm_angle_deg, side)
        elbow = shoulder + d * 0.50 + Vector((0.0, 0.03, 0.0))
        wrist = elbow + d * 0.46 + Vector((0.0, -0.03, 0.0))
        j[f"clavicle_{tag}"] = Vector((side * 0.09, 0.0, 1.81))
        j[f"shoulder_{tag}"] = shoulder
        j[f"elbow_{tag}"] = elbow
        j[f"wrist_{tag}"] = wrist
        j[f"hip_{tag}"] = Vector((side * 0.19, 0.0, 1.01))
        j[f"knee_{tag}"] = Vector((side * 0.21, -0.05, 0.56))
        j[f"ankle_{tag}"] = Vector((side * 0.225, 0.05, 0.14))
        j[f"ball_{tag}"] = Vector((side * 0.24, -0.15, 0.055))
        j[f"toe_{tag}"] = Vector((side * 0.25, -0.30, 0.02))
    return j


# ---------------------------------------------------------------------------------------------
# bmesh primitives (all closed shells; overlaps are fused later by the voxel remesh)


def add_ellipsoid(bm: bmesh.types.BMesh, center, radii, rot_deg=(0.0, 0.0, 0.0), segs: int = 24) -> None:
    m = (
        Matrix.Translation(Vector(center))
        @ Euler([math.radians(r) for r in rot_deg]).to_matrix().to_4x4()
        @ Matrix.Diagonal((*radii, 1.0))
    )
    bmesh.ops.create_uvsphere(bm, u_segments=segs, v_segments=max(8, segs // 2), radius=1.0, matrix=m)


def add_capsule(bm: bmesh.types.BMesh, a, b, ra: float, rb: float, segs: int = 20) -> None:
    """Tapered capsule from a (radius ra) to b (radius rb)."""
    a, b = Vector(a), Vector(b)
    axis = b - a
    length = axis.length
    if length < 1e-5:
        add_ellipsoid(bm, a, (ra, ra, ra), segs=segs)
        return
    q = axis.normalized().to_track_quat("Z", "Y")
    m = Matrix.Translation((a + b) * 0.5) @ q.to_matrix().to_4x4()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=segs, radius1=ra, radius2=rb, depth=length, matrix=m)
    add_ellipsoid(bm, a, (ra, ra, ra), segs=segs)
    add_ellipsoid(bm, b, (rb, rb, rb), segs=segs)


def add_cone(bm: bmesh.types.BMesh, base, tip, r: float, segs: int = 5, twist: float = 0.0):
    """A jagged spike: `segs`-sided cone from base to tip. Returns the new verts."""
    base, tip = Vector(base), Vector(tip)
    axis = tip - base
    q = axis.normalized().to_track_quat("Z", "Y")
    m = (
        Matrix.Translation((base + tip) * 0.5)
        @ q.to_matrix().to_4x4()
        @ Matrix.Rotation(twist, 4, "Z")
    )
    res = bmesh.ops.create_cone(bm, cap_ends=True, segments=segs, radius1=r, radius2=0.0, depth=axis.length, matrix=m)
    return res["verts"]


# ---------------------------------------------------------------------------------------------
# Block-out


def mirror(v, side: float) -> Vector:
    v = Vector(v)
    return Vector((v.x * side, v.y, v.z))


MB_SCALE = 1.0 / 0.575  # metaball radius -> visible radius at stiffness 2 (measured, isolated element)


class Elements(list):
    """Metaball elements: (center, visible radii xyz, rotation deg xyz, negative)."""

    def ell(self, c, r, rot=(0.0, 0.0, 0.0), neg=False):
        self.append((Vector(c), tuple(r), tuple(rot), neg))

    def chain(self, a, b, ra: float, rb: float, spacing: float = 0.22):
        """Tapered limb: balls from a to b, blended into a smooth tube."""
        a, b = Vector(a), Vector(b)
        n = max(2, int((a - b).length / (spacing * min(ra, rb))) + 1)
        for k in range(n):
            t = k / (n - 1)
            r = (ra + (rb - ra) * t) * 0.7  # overlap thickens the tube; compensate
            self.ell(a.lerp(b, t), (r, r, r))


def build_blockout(e: Elements, j: dict[str, Vector]) -> None:
    """Masses as metaballs, after references/scoriath_SECOND_REFERENCE.jpeg: a top-heavy rock
    body. A barrel chest and a high, hunched back; traps rising to frame the low head; a thick
    waist (no six-pack: the belly is slabs); forearms thicker than the upper arms; thick legs."""
    # Torso
    e.ell((0.0, 0.03, 1.59), (0.31, 0.21, 0.25))              # ribcage
    e.ell((0.0, 0.13, 1.70), (0.27, 0.13, 0.20))              # hunched upper back
    e.ell((0.0, -0.01, 1.36), (0.22, 0.16, 0.17))             # belly
    e.ell((0.0, 0.01, 1.12), (0.27, 0.16, 0.15))              # pelvis / waist (blocky, no hourglass)
    e.ell((0.0, 0.0, 1.24), (0.25, 0.16, 0.10))               # waist slab bridging belly and hips
    e.ell((0.0, -0.01, 0.93), (0.05, 0.17, 0.07), neg=True)   # crotch gap
    e.ell((0.0, 0.0, 1.83), (0.13, 0.12, 0.09))               # neck, mostly buried in the traps
    for s in (1.0, -1.0):
        e.ell(mirror((0.15, -0.09, 1.66), s), (0.17, 0.085, 0.125), (0, s * 12, s * -8))  # pec slab
        e.ell(mirror((0.23, 0.06, 1.52), s), (0.12, 0.14, 0.22))                           # lats
        e.ell(mirror((0.17, 0.04, 1.84), s), (0.20, 0.13, 0.11), (0, s * -22, 0))          # traps
        e.ell(mirror((0.20, -0.01, 1.30), s), (0.10, 0.13, 0.19))                          # flanks
        e.ell(mirror((0.10, 0.10, 1.08), s), (0.11, 0.09, 0.11))                           # glutes
        e.ell(mirror((0.08, -0.13, 1.40), s), (0.09, 0.05, 0.11))                          # belly slab

    for s, t in ((1.0, "L"), (-1.0, "R")):
        sh, el, wr = j[f"shoulder_{t}"], j[f"elbow_{t}"], j[f"wrist_{t}"]
        tilt = -s * (90.0 - ARM_ANGLE_DEG)  # long (z) axis along the arm
        e.ell(sh + Vector((s * 0.02, 0.0, 0.02)), (0.17, 0.16, 0.15))                    # deltoid
        e.chain(sh, el, 0.12, 0.10)
        mid = sh.lerp(el, 0.5)
        e.ell(mid + Vector((0.0, -0.04, 0.0)), (0.085, 0.075, 0.15), (0, tilt, 0))       # biceps
        e.ell(mid + Vector((0.0, 0.04, 0.0)), (0.09, 0.075, 0.16), (0, tilt, 0))         # triceps
        e.chain(el, wr, 0.11, 0.10)
        e.ell(el.lerp(wr, 0.38), (0.15, 0.13, 0.23), (0, tilt, 0))                        # forearm block
        e.ell(el.lerp(wr, 0.8), (0.12, 0.11, 0.11), (0, tilt, 0))                         # wrist cuff

        hip, kn, an = j[f"hip_{t}"], j[f"knee_{t}"], j[f"ankle_{t}"]
        e.chain(hip + Vector((0.0, 0.0, 0.03)), kn, 0.19, 0.13)
        e.ell(hip.lerp(kn, 0.42) + Vector((0.0, -0.05, 0.0)), (0.15, 0.14, 0.22))       # quads
        e.ell(hip.lerp(kn, 0.38) + Vector((s * 0.05, 0.02, 0.0)), (0.11, 0.11, 0.2))    # outer thigh
        e.ell(kn + Vector((0.0, -0.035, 0.0)), (0.095, 0.085, 0.085))                     # knee
        e.chain(kn, an, 0.125, 0.085)
        e.ell(kn.lerp(an, 0.28) + Vector((0.0, 0.05, 0.0)), (0.115, 0.105, 0.17))        # calf
        e.ell(kn.lerp(an, 0.35) + Vector((0.0, -0.05, 0.0)), (0.09, 0.07, 0.17))         # shin plate


def build_head(e: Elements, j: dict[str, Vector]) -> None:
    """Demonic skull: heavy brow, deep sockets, long jaw. Eyes / mouth glow comes from the bake."""
    h = j["head"]
    k = HEAD_SCALE
    e.ell(h + Vector((0.0, 0.03, 0.075)) * k, (0.09 * k, 0.10 * k, 0.09 * k))           # cranium
    e.ell(h + Vector((0.0, -0.045, -0.075)) * k, (0.085 * k, 0.06 * k, 0.04 * k))      # heavy lower jaw (v0.13)
    e.ell(h + Vector((0.0, -0.045, 0.02)) * k, (0.075 * k, 0.07 * k, 0.06 * k))         # mid face
    e.ell(h + Vector((0.0, -0.085, 0.075)) * k, (0.09 * k, 0.035 * k, 0.026 * k), (10, 0, 0))  # brow ridge
    e.ell(h + Vector((0.0, -0.06, -0.04)) * k, (0.072 * k, 0.07 * k, 0.045 * k))        # jaw
    e.ell(h + Vector((0.0, -0.105, -0.06)) * k, (0.042 * k, 0.035 * k, 0.03 * k))       # chin
    e.ell(h + Vector((0.0, -0.11, 0.02)) * k, (0.03 * k, 0.03 * k, 0.035 * k))          # snout ridge
    for s in (1.0, -1.0):
        e.ell(h + mirror((0.065, -0.06, 0.02), s) * k, (0.035 * k, 0.045 * k, 0.03 * k))    # cheekbone
        e.ell(h + mirror((0.07, -0.02, -0.03), s) * k, (0.03 * k, 0.06 * k, 0.04 * k))      # jaw hinge
        e.ell(h + mirror((0.036, -0.115, 0.045), s) * k, (0.022 * k, 0.02 * k, 0.016 * k), neg=True)  # eye socket
    e.ell(h + Vector((0.0, -0.12, -0.028)) * k, (0.05 * k, 0.03 * k, 0.009 * k), neg=True)          # mouth slit


def eye_positions(j: dict[str, Vector]) -> list[Vector]:
    h = j["head"]
    return [h + mirror((0.036, -0.105, 0.045), s) * HEAD_SCALE for s in (1.0, -1.0)]


def mouth_position(j: dict[str, Vector]) -> Vector:
    return j["head"] + Vector((0.0, -0.11, -0.028)) * HEAD_SCALE


def hand_frame(j: dict[str, Vector], tag: str, arm_angle_deg: float = ARM_ANGLE_DEG):
    """(wrist, along-arm d, palm normal n (toward the thigh), spread axis w (front = -Y))."""
    s = 1.0 if tag == "L" else -1.0
    a = math.radians(arm_angle_deg)
    d = Vector((s * math.cos(a), 0.0, -math.sin(a)))
    n = Vector((-s * math.sin(a), 0.0, -math.cos(a)))
    w = Vector((0.0, -1.0, 0.0))
    return j[f"wrist_{tag}"], d, n, w


# (spread offset along w, length, radius, curl) per finger at HAND_SCALE 1; thumb separately.
FINGERS = [(0.04, 0.14, 0.03, 0.45), (0.0, 0.15, 0.031, 0.5), (-0.04, 0.14, 0.03, 0.55), (-0.074, 0.115, 0.026, 0.6)]
FINGER_NAMES = ("index", "middle", "ring", "pinky")
PALM_LENGTH = 0.155  # wrist -> knuckles, at HAND_SCALE 1


def finger_chain(base: Vector, d: Vector, n: Vector, length: float, curl: float) -> list[Vector]:
    """Three phalanges bending toward the palm (n); returns 4 points."""
    pts = [base]
    seg = (0.42, 0.33, 0.25)
    direction = d.copy()
    for k in range(3):
        bend = curl * (k + 1) * 0.5
        direction = (d * math.cos(bend) + n * math.sin(bend)).normalized()
        pts.append(pts[-1] + direction * length * seg[k])
    return pts


def hand_chains(j: dict[str, Vector], tag: str) -> dict[str, list[Vector]]:
    """Knuckle end of the palm ("palm": [wrist, knuckles]) and 4 points per finger and the thumb.
    Shared by the mesh (build_hand) and the rig (rig_and_export.target_bones)."""
    wr, d, n, w = hand_frame(j, tag)
    k = HAND_SCALE
    out = {"palm": [wr, wr + d * PALM_LENGTH * k]}
    for name, (off, length, _r, curl) in zip(FINGER_NAMES, FINGERS):
        out[name] = finger_chain(wr + d * PALM_LENGTH * k + w * off * k, d, n, length * k, curl)
    tb = wr + (d * 0.05 + w * 0.05 + n * 0.01) * k
    td = (d * 0.5 + w * 0.7 + n * 0.3).normalized()
    out["thumb"] = finger_chain(tb, td, n, 0.11 * k, 0.35)
    return out


def build_hand(bm: bmesh.types.BMesh, j: dict[str, Vector], tag: str, claws: list) -> None:
    """Palm, four thick fingers, thumb. Claw (base, tip, radius) tuples are appended to `claws`."""
    wr, d, n, w = hand_frame(j, tag)
    k = HAND_SCALE
    chains = hand_chains(j, tag)
    palm_c = wr + d * 0.08 * k
    q = Matrix((d, w, d.cross(w))).transposed().to_quaternion()
    m = Matrix.Translation(palm_c) @ q.to_matrix().to_4x4() @ Matrix.Diagonal((0.095 * k, 0.088 * k, 0.05 * k, 1.0))
    bmesh.ops.create_uvsphere(bm, u_segments=20, v_segments=10, radius=1.0, matrix=m)
    add_capsule(bm, wr - d * 0.03, palm_c, 0.068 * k, 0.066 * k)
    for fi, name in enumerate(FINGER_NAMES):
        r = FINGERS[fi][2] * k
        pts = chains[name]
        for s in range(3):
            add_capsule(bm, pts[s], pts[s + 1], r * (1.0 - 0.12 * s), r * (0.88 - 0.12 * s), segs=10)
        tipdir = (pts[3] - pts[2]).normalized()
        claws.append((f"finger_{tag}_{fi}", pts[3] - tipdir * 0.01, pts[3] + (tipdir + n * 0.6).normalized() * 0.08 * k, r * 0.75))
    pts = chains["thumb"]
    for s in range(3):
        add_capsule(bm, pts[s], pts[s + 1], 0.025 * k * (1.0 - 0.15 * s), 0.022 * k * (1.0 - 0.15 * s), segs=10)
    tipdir = (pts[3] - pts[2]).normalized()
    claws.append((f"thumb_{tag}", pts[3] - tipdir * 0.01, pts[3] + (tipdir + n * 0.5).normalized() * 0.065 * k, 0.017 * k))


def build_foot(bm: bmesh.types.BMesh, j: dict[str, Vector], tag: str, claws: list) -> None:
    """Heavy talon foot: heel, broad metatarsal block, three forward toes and a dew-claw."""
    s = 1.0 if tag == "L" else -1.0
    k = FOOT_SCALE
    an, ball = j[f"ankle_{tag}"], j[f"ball_{tag}"]
    add_ellipsoid(bm, an + Vector((0.0, 0.035, -0.07)), (0.065 * k, 0.07 * k, 0.065))      # heel
    add_capsule(bm, an + Vector((0.0, 0.0, -0.03)), ball, 0.075 * k, 0.06 * k)              # instep
    add_ellipsoid(bm, an.lerp(ball, 0.55) + Vector((0.0, 0.0, -0.02)), (0.085 * k, 0.1 * k, 0.05))  # sole mass
    for off, yaw in ((-0.055, -14.0), (0.0, 0.0), (0.055, 14.0)):
        base = ball + Vector((s * off * k, 0.0, 0.0))
        dirv = Vector((math.sin(math.radians(yaw * s)), -1.0, -0.15)).normalized()
        mid = base + dirv * 0.05 * k
        tip = mid + (dirv + Vector((0, 0, -0.35))).normalized() * 0.04 * k
        add_capsule(bm, base, mid, 0.038 * k, 0.033 * k, segs=10)
        add_capsule(bm, mid, tip, 0.033 * k, 0.027 * k, segs=10)
        claws.append((f"toe_{tag}", tip, tip + (dirv + Vector((0, 0, -0.9))).normalized() * 0.08 * k, 0.024 * k))
    dew = an + Vector((-s * 0.05, -0.02, -0.06))
    claws.append((f"foot_{tag}", dew, dew + Vector((-s * 0.03, 0.03, -0.06)), 0.016))
