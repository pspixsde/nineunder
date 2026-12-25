"""Turns animation controls (hips, spine curl, shoulders, hand / foot targets, fingers) into joint
rotations. All channels are arrays over frames, or numbers. Angles in degrees, lengths in metres.

Side channels take a suffix _l / _r and are mirrored: +x is always *outward*.
"""
import numpy as np

import rig
from rig import INDEX, NAMES, OFFSET, PARENT, REST, frame, rot, slerp_half, to_quat, unit, ypr

# The base stance: a deep hunch, head low and thrust forward, knees bent, arms hanging heavy and
# out in front with half-open claws. Every clip starts from here.
BASE = {
    "px": 0.0, "py": -0.20, "pz": -0.10, "pyaw": 0.0, "ppitch": 20.0, "proll": 0.0,
    "sp": 38.0, "sy": 0.0, "sr": 0.0,          # spine: curl forward, twist, side bend (chest vs hips)
    "ku": 0.0,                                  # degrees his knees point up from straight ahead (on his back)
    "carry": 1.0,                               # how much the chest's twist carries the hand targets round
    "hp": 6.0, "hy": 0.0, "hr": 0.0, "hw": 0.86, # head: absolute pitch / yaw / roll; hw = how level it stays
}
_BASE_SIDE = {
    "cu": 6.0, "cf": 14.0,                      # clavicle: shrug up, roll forward
    "hx": 0.19, "hh": -0.71, "hz": 0.16,         # hand from the shoulder: out, up, forward (chest yaw space)
    "ex": 0.9, "ey": 0.10, "ez": -0.75,         # elbow pole: out, up, forward
    "wf": 6.0, "wd": 0.0, "wt": 0.0,             # wrist: flex to the palm, tilt forward, twist inwards
    "gw": 0.0, "gy": 0.0, "gt": 0.0,             # hand on the ground whatever the arm does: how much (0..1),
                                                # claws turned out, wrist raised over the claws
    "fc": -8.0, "fs": 0.0, "tc": 0.0,             # finger curl per knuckle (0 = sculpted claw), spread, thumb
    "fx": 0.07, "fh": 0.0, "fz": 0.0,           # ankle from its bind place: out, up, forward
    "fp": 0.0, "fy": 10.0, "fr": 0.0, "tb": 0.0,  # foot: toes down, toes out, roll; toe bend up
    "kx": 0.42,                                 # knees splay outwards
}
for _s in "lr":
    for _k, _v in _BASE_SIDE.items():
        BASE[f"{_k}_{_s}"] = _v

SOLE_PITCH = 7.0  # the sculpt stands on a sole tipped toes-down: level it
SOLE_DROP = 0.042  # ... and lowers the ankle by this


def _limb(p0, target, pole, a0, b0):
    """Two-bone IK. a0, b0: bind vectors of the bones. Returns the two bones' global rotations."""
    la, lb = np.linalg.norm(a0), np.linalg.norm(b0)
    d = target - p0
    dist = np.linalg.norm(d, axis=-1, keepdims=True)
    # Soft reach: approaches full extension without ever snapping straight.
    full = (la + lb) * 0.995
    soft = full * 0.10
    x = dist - (full - soft)
    reach = np.where(x > 0, full - soft + soft * (1 - np.exp(-np.maximum(x, 0) / soft)), dist)
    reach = np.maximum(reach, abs(la - lb) + 0.05)
    u = unit(d)
    ca = np.clip((la * la + reach * reach - lb * lb) / (2 * la * reach), -1, 1)
    side = unit(pole - (pole * u).sum(-1, keepdims=True) * u)
    a = u * ca + side * np.sqrt(1 - ca * ca)
    b = unit(u * reach - a * la)
    n = np.cross(side, u)                       # hinge axis
    n0 = np.cross(b0, a0) / np.linalg.norm(np.cross(b0, a0))
    n0 = n0[None]
    Fa0, Fb0 = frame(a0[None], n0), frame(b0[None], n0)
    # sign: the bind bend must map to the solved bend
    s = np.sign((np.cross(b, a) * n).sum(-1, keepdims=True))
    s = np.where(s == 0, 1, s)
    n = n * s
    return frame(a, n) @ np.swapaxes(Fa0, -1, -2), frame(b, n) @ np.swapaxes(Fb0, -1, -2)


def solve(ch, frames):
    """ch: channel dict (missing -> BASE). Returns (local quats (T,J,4) xyzw, local translations (T,J,3),
    global rotations, global positions)."""
    T = frames
    c = {k: np.broadcast_to(np.asarray(ch.get(k, v), float), (T,)).copy() for k, v in BASE.items()}
    J = len(NAMES)
    R = np.broadcast_to(np.eye(3), (T, J, 3, 3)).copy()
    P = np.broadcast_to(REST, (T, J, 3)).copy()

    def place(name):
        i = INDEX[name]
        p = PARENT[i]
        P[:, i] = P[:, p] + (R[:, p] @ OFFSET[i][None, :, None])[..., 0]
        return P[:, i]

    def put(name, Rg):
        R[:, INDEX[name]] = Rg

    # hips, spine
    pel = ypr(c["pyaw"], c["ppitch"], c["proll"])
    P[:, INDEX["pelvis"]] = rig.rest("pelvis") + np.stack([c["px"], c["py"], c["pz"]], -1)
    put("pelvis", pel)
    g = pel
    for name, k in (("spine_01", 0.26), ("spine_02", 0.36), ("spine_03", 0.38)):
        place(name)
        g = g @ ypr(c["sy"] * k, c["sp"] * k, c["sr"] * k)
        put(name, g)
    chest = g
    chest_yaw = c["pyaw"] + c["sy"]
    Yaw = rot("y", chest_yaw)
    Hand = rot("y", c["pyaw"] + c["sy"] * c["carry"])
    # head: mostly level in the world, whatever the spine does
    look = Yaw @ ypr(c["hy"], c["hp"], c["hr"])
    ride = chest @ ypr(c["hy"], c["hp"] - 24, c["hr"])
    head = np.stack([slerp_half(ride[t], look[t], c["hw"][t]) for t in range(T)])
    place("neck_01")
    put("neck_01", slerp_half(chest, head, 0.5))
    place("Head")
    put("Head", head)

    for s, sx in (("l", 1.0), ("r", -1.0)):
        S = np.array([sx, 1.0, 1.0])
        q = lambda k: c[f"{k}_{s}"]  # noqa: E731
        # shoulder girdle
        place(f"clavicle_{s}")
        clav = chest @ rot("z", sx * q("cu")) @ rot("y", -sx * q("cf"))
        put(f"clavicle_{s}", clav)
        sh = place(f"upperarm_{s}")
        P[:, INDEX[f"upperarm_h_{s}"]] = sh
        v = np.stack([q("hx"), q("hh"), q("hz")], -1) * S
        target = sh + (Hand @ v[..., None])[..., 0]
        pole = (Yaw @ (np.stack([q("ex"), q("ey"), q("ez")], -1) * S)[..., None])[..., 0]
        a0 = rig.rest(f"lowerarm_{s}") - rig.rest(f"upperarm_{s}")
        b0 = rig.rest(f"hand_{s}") - rig.rest(f"lowerarm_{s}")
        Ra, Rb = _limb(sh, target, pole, a0, b0)
        put(f"upperarm_{s}", Ra)
        put(f"upperarm_h_{s}", slerp_half(clav, Ra))
        el = place(f"lowerarm_{s}")
        P[:, INDEX[f"lowerarm_h_{s}"]] = el
        put(f"lowerarm_{s}", Rb)
        put(f"lowerarm_h_{s}", slerp_half(Ra, Rb))
        place(f"hand_{s}")
        ax = unit(b0)
        # wrist: twist about the forearm, then flex (z), then tilt (x)
        K = np.array([[0, -ax[2], ax[1]], [ax[2], 0, -ax[0]], [-ax[1], ax[0], 0]])
        th = np.radians(sx * q("wt"))[:, None, None]
        tw = np.eye(3) + np.sin(th) * K + (1 - np.cos(th)) * (K @ K)
        hand = Rb @ tw @ rot("z", -sx * q("wf")) @ rot("x", -q("wd"))
        if q("gw").max() > 0:  # palm down, claws forward
            flat = np.array([[0, 0, -sx], [sx, 0, 0], [0, -1, 0]], float)
            hand = slerp_half(hand, Yaw @ rot("y", sx * q("gy")) @ rot("x", q("gt")) @ flat, np.clip(q("gw"), 0, 1)[:, None])
        put(f"hand_{s}", hand)
        for i, f in enumerate(rig.FINGERS):
            spread = (1.0 - i) * q("fs")
            stagger = 1.0 + (i - 1.0) * 0.14
            g = hand
            for seg, amount in ((1, 0.8), (2, 1.1), (3, 0.9)):
                place(f"{f}_0{seg}_{s}")
                g = g @ rot("z", -sx * q("fc") * amount * stagger)
                if seg == 1:
                    g = g @ rot("x", -spread)
                put(f"{f}_0{seg}_{s}", g)
        g = hand
        for seg, amount in ((1, 0.5), (2, 1.0), (3, 1.0)):
            place(f"thumb_0{seg}_{s}")
            g = g @ rot("z", sx * q("tc") * amount) @ rot("x", (-0.5 * q("fs") if seg == 1 else 0 * q("fs")))
            put(f"thumb_0{seg}_{s}", g)

        # leg
        hip = place(f"thigh_{s}")
        P[:, INDEX[f"thigh_h_{s}"]] = hip
        ank0 = rig.rest(f"foot_{s}")
        foot = ypr(sx * q("fy"), q("fp") - SOLE_PITCH, sx * q("fr"))
        target = ank0 + np.stack([sx * q("fx"), q("fh") - SOLE_DROP, q("fz")], -1)
        pole = (rot("y", c["pyaw"] * 0.6 + sx * q("fy") * 0.5) @ rot("x", -c["ku"]) @
                np.stack([sx * q("kx"), np.zeros(T), np.ones(T)], -1)[..., None])[..., 0]
        a0 = rig.rest(f"calf_{s}") - rig.rest(f"thigh_{s}")
        b0 = ank0 - rig.rest(f"calf_{s}")
        Ra, Rb = _limb(hip, target, pole, a0, b0)
        put(f"thigh_{s}", Ra)
        put(f"thigh_h_{s}", slerp_half(pel, Ra))
        kn = place(f"calf_{s}")
        P[:, INDEX[f"calf_h_{s}"]] = kn
        put(f"calf_{s}", Rb)
        put(f"calf_h_{s}", slerp_half(Ra, Rb))
        place(f"foot_{s}")
        put(f"foot_{s}", foot)
        place(f"ball_{s}")
        put(f"ball_{s}", foot @ rot("x", -q("tb")))

    # cloth hangs from the hips; the game adds the swing
    down = np.clip((c["py"] + 0.95) / 0.35, 0, 1)  # lying, it lies along him instead of hanging
    for n in NAMES:
        if n.startswith(("skirt", "tasset")):
            place(n)
            hang = pel @ rot("x", -c["ppitch"] * down * (0.0 if n.endswith("_0") else 0.85 if n.endswith("1") else 1.0))
            if n.startswith("tasset"):  # the hip plates give way to his thighs
                hang = slerp_half(hang, R[:, INDEX[f"thigh_{n[7]}"]], 0.35)
            put(n, hang)

    L = np.empty_like(R)
    for i, p in enumerate(PARENT):
        L[:, i] = R[:, i] if p < 0 else np.swapaxes(R[:, p], -1, -2) @ R[:, i]
    quats = to_quat(L)
    for t in range(1, T):  # shortest path between frames
        flip = (quats[t] * quats[t - 1]).sum(-1) < 0
        quats[t][flip] *= -1
    trans = np.broadcast_to(OFFSET, (T, J, 3)).copy()
    trans[:, INDEX["pelvis"]] = P[:, INDEX["pelvis"]] - REST[INDEX["root"]]
    return quats, trans, R, P
