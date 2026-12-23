"""Turns animation controls (trunk, spine, neck, jaw, tail, where each foot is) into joint rotations.
All channels are arrays over frames, or numbers. Angles in degrees, lengths in metres.

Leg channels take a suffix _fl _fr _hl _hr (front / hind, left / right); +x is always *outward*.
"""
import numpy as np

import rig
from rig import INDEX, NAMES, OFFSET, PARENT, REST, frame, rot, slerp, to_quat, unit, ypr

GAPE = 42.0  # the sculpt's jaws hang this far open

BASE = {
    # trunk: the point halfway between hips and withers, and how the whole of it is turned
    "x": 0.0, "y": -0.05, "z": 0.0, "yaw": 0.0, "pitch": 0.0, "roll": 0.0,
    # spine: arched up (+, haunches tucked under) or hollow (-); bent to its left; hips against shoulders
    "flex": 0.0, "bend": 0.0, "twist": 0.0,
    "np": 8.0, "ny": 0.0, "nr": 0.0,              # neck: down, to its left, tipped
    "hp": 4.0, "hy": 0.0, "hr": 0.0, "hw": 0.75,  # head: pitch in the world, yaw, roll; how level it keeps
    "jaw": 15.0,                                  # degrees open
    "tp": 4.0, "tc": 0.0, "ty": 0.0,              # tail: raised at the root, curled up per joint, swung per joint
}
_LEG = {
    "fx": 0.0, "fh": 0.0, "fz": 0.0,   # the ball of the foot from its place when it stands square
    "fp": 0.0,                         # the long bones above it: + tips them forward over the toes (heel off)
    "fy": 0.0,                         # foot turned out
    "tb": 0.0,                         # toes: + points them down
    "sc": 0.0,                         # shoulder blade swung back by hand (front only)
    "kx": 0.10,                        # elbows / stifles out
    "ride": 0.0,                       # 0: the foot stands in the world. 1: it goes with the trunk
}
LEGS = ("fl", "fr", "hl", "hr")
for _s in LEGS:
    for _k, _v in _LEG.items():
        BASE[f"{_k}_{_s}"] = _v

SPINE = (("spine_1", .20), ("spine_2", .25), ("spine_3", .25), ("chest", .30))


def _limb(p0, target, pole, a0, b0):
    """Two-bone IK. a0, b0: bind vectors of the bones. Returns their global rotations."""
    la, lb = np.linalg.norm(a0), np.linalg.norm(b0)
    d = target - p0
    dist = np.linalg.norm(d, axis=-1, keepdims=True)
    full = (la + lb) * 0.995   # soft reach: nears full stretch without ever snapping straight
    soft = full * 0.08
    x = dist - (full - soft)
    reach = np.where(x > 0, full - soft + soft * (1 - np.exp(-np.maximum(x, 0) / soft)), dist)
    reach = np.maximum(reach, abs(la - lb) + 0.04)
    u = unit(d)
    ca = np.clip((la * la + reach * reach - lb * lb) / (2 * la * reach), -1, 1)
    side = unit(pole - (pole * u).sum(-1, keepdims=True) * u)
    a = u * ca + side * np.sqrt(1 - ca * ca)
    b = unit(u * reach - a * la)
    n = np.cross(side, u)                       # hinge axis
    n0 = np.cross(b0, a0)
    n0 = (n0 / np.linalg.norm(n0))[None]
    Fa0, Fb0 = frame(a0[None], n0), frame(b0[None], n0)
    s = np.sign((np.cross(b, a) * n).sum(-1, keepdims=True))
    n = n * np.where(s == 0, 1, s)
    return frame(a, n) @ np.swapaxes(Fa0, -1, -2), frame(b, n) @ np.swapaxes(Fb0, -1, -2)


def solve(ch, frames):
    """ch: channel dict (missing -> BASE). Returns (local quats (T,J,4) xyzw, local translations (T,J,3),
    global rotations, global positions)."""
    T = frames
    unknown = set(ch) - set(BASE)
    assert not unknown, unknown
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

    def mul(M, v):
        return (M @ v[..., None])[..., 0]

    # trunk
    trunk = ypr(c["yaw"], c["pitch"], c["roll"])
    pel = trunk @ ypr(-c["bend"] / 2, -c["flex"] / 2, -c["twist"] / 2)
    put("pelvis", pel)
    g = pel
    for name, k in SPINE:
        place(name)
        g = g @ ypr(c["bend"] * k, c["flex"] * k, c["twist"] * k)
        put(name, g)
    mid0 = (rig.rest("pelvis") + rig.rest("chest")) / 2
    mid = mid0 + np.stack([c["x"], c["y"], c["z"]], -1)
    shift = mid - (P[:, INDEX["pelvis"]] + P[:, INDEX["chest"]]) / 2
    P[:, INDEX["pelvis"]] += shift
    for name, _ in SPINE:
        P[:, INDEX[name]] += shift

    # neck and head: the head stays level in the world as far as hw says
    chest = g
    n1 = chest @ ypr(c["ny"] * .5, c["np"] * .5, c["nr"] * .5)
    place("neck_1")
    put("neck_1", n1)
    n2 = n1 @ ypr(c["ny"] * .5, c["np"] * .5, c["nr"] * .5)
    place("neck_2")
    put("neck_2", n2)
    flat = ypr(c["yaw"] + c["bend"] / 2 + c["ny"], 0, 0)
    look = flat @ ypr(c["hy"], c["hp"], c["hr"])
    ride = n2 @ ypr(c["hy"], c["hp"], c["hr"])
    place("head")
    put("head", slerp(ride, look, c["hw"][:, None]))
    place("jaw")
    put("jaw", R[:, INDEX["head"]] @ rot("x", c["jaw"] - GAPE))
    g = pel
    for i in range(1, 7):
        place(f"tail_{i}")
        g = g @ ypr(c["ty"], c["tp"] if i == 1 else c["tc"], 0)
        put(f"tail_{i}", g)

    for s in LEGS:
        front, sx = s[0] == "f", 1.0 if s[1] == "l" else -1.0
        q = lambda k: c[f"{k}_{s}"]  # noqa: E731
        side = s[1]
        ball = f"front_toe_{side}" if front else f"hind_toe_{side}"
        home = rig.HOME[s]
        want = home + np.stack([sx * q("fx"), q("fh"), q("fz")], -1)
        carried = mid + mul(trunk, want - mid0)
        w = q("ride")[:, None]
        want = want * (1 - w) + carried * w
        turn = slerp(rot("y", np.zeros(T)), trunk, w)
        foot = turn @ rot("y", sx * q("fy"))
        # thrown on its side, its elbows and stifles point where its own body does
        own = np.maximum(q("ride"), np.clip(np.abs(c["roll"]) / 40 - .3, 0, 1))[:, None]
        bend = slerp(turn, trunk, own)
        if front:
            place(f"front_scapula_{side}")
            local = mul(np.swapaxes(trunk, -1, -2), want - mid) + mid0
            swing = np.degrees(np.arctan2(local[:, 2] - home[2], 0.85))
            put(f"front_scapula_{side}", chest @ rot("x", -0.38 * swing + q("sc")))
            a, b, e = f"front_upper_{side}", f"front_lower_{side}", f"front_paw_{side}"
            pole = np.array([sx * 1.0, 0.0, 0.0]) * q("kx")[:, None] + np.array([0.0, 0.1, -1.0])
        else:
            a, b, e = f"hind_thigh_{side}", f"hind_shin_{side}", f"hind_hock_{side}"
            pole = np.array([sx * 1.0, 0.0, 0.0]) * q("kx")[:, None] + np.array([0.0, 0.1, 1.0])
        long_ = foot @ rot("x", q("fp"))
        up = OFFSET[INDEX[ball]]
        joint = want - mul(long_, np.broadcast_to(up, (T, 3)))
        root = place(a)
        a0, b0 = rig.rest(b) - rig.rest(a), rig.rest(e) - rig.rest(b)
        Ra, Rb = _limb(root, joint, mul(bend, pole), a0, b0)
        put(a, Ra)
        place(b)
        put(b, Rb)
        place(e)
        put(e, long_)
        place(ball)
        put(ball, foot @ rot("x", q("tb")))

    L = np.empty_like(R)
    for i, p in enumerate(PARENT):
        L[:, i] = R[:, i] if p < 0 else np.swapaxes(R[:, p], -1, -2) @ R[:, i]
    quat = to_quat(L)
    for f in range(1, T):  # the same hemisphere from frame to frame
        flip = (quat[f] * quat[f - 1]).sum(-1) < 0
        quat[f, flip] *= -1
    t = np.broadcast_to(OFFSET, (T, J, 3)).copy()
    t[:, INDEX["pelvis"]] = P[:, INDEX["pelvis"]]
    return quat, t, R, P
