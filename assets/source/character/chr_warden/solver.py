"""Turns animation controls into joint rotations. All channels are arrays over frames, or numbers.
Angles in degrees, lengths in metres. Channels ending in _l / _r are mirrored: +x and + yaw are *outward*.

The hands are aimed, not bent: ae, ay, ar say where the haft (or the ring's bar) points, and the wrist takes
what is left over; check.py watches how much that is. What hangs (hang.py) is added after this.
"""
import numpy as np

import rig
from rig import FLIP, HAND, INDEX, NAMES, OFFSET, PARENT, REST, about, frame, rot, slerp, to_quat, unit, ypr

# How he stands: feet apart, belly out, shoulders heavy, the axe low at his side, the lantern hanging.
BASE = {
    "px": 0.0, "py": -.035, "pz": 0.0, "pyaw": 0.0, "ppitch": 1.0, "proll": 0.0,
    "sp": 5.0, "sy": 0.0, "sr": 0.0,               # the waist: bow, turn to his left, side bend
    "np": 6.0, "hp": 4.0, "hy": 0.0, "hr": 0.0, "hw": .75,  # neck; head in the world; how level it stays
    "jaw": 0.0,                                    # degrees open beyond the sculpt's snarl
    "carry": 1.0,                                  # how far the hands go round with the chest
}
_BASE_SIDE = {
    "cu": 0.0, "cf": 4.0,                          # shoulder: up, forward
    "hx": .30, "hh": -.80, "hz": .10,              # fist from the shoulder: out, up, forward (chest yaw space)
    "ex": .85, "ey": .0, "ez": -.60,               # elbow points: out, up, forward
    "ae": -40.0, "ay": 0.0, "ar": 0.0,             # the bar in the fist: raised, turned out, rolled (0: knuckles down)
    "af": 0.0,                                     # how much the hand gives up its aim and lies along the forearm
    "grip": 0.0,                                   # 1: hand open
    "fx": .03, "fh": 0.0, "fz": 0.0,               # ankle from its bind place: out, up, forward
    "fp": 0.0, "fy": 6.0, "fr": 0.0, "tb": 0.0,    # foot: toes down, turned out, rolled; toes bent up
    "kx": .30,                                     # knees out
}
for _s in "lr":
    for _k, _v in _BASE_SIDE.items():
        BASE[f"{_k}_{_s}"] = _v
BASE.update({"hx_r": .36, "hh_r": -.90, "hz_r": .15, "ae_r": -34.0, "ay_r": 10.0, "ar_r": 0.0,
             "hx_l": .42, "hh_l": -.90, "hz_l": .13, "ae_l": 0.0, "ay_l": -48.0, "ar_l": 0.0, "af_l": .35})


WRIST = 68.0
FINGERS = {"l": HAND @ [0, -1.0, 0], "r": FLIP @ HAND @ [0, -1.0, 0]}      # which way the closed fist's knuckles point


def _limb(p0, target, pole, a0, b0, soft=.08):
    """Two-bone IK. a0, b0: bind vectors of the bones. Returns their global rotations."""
    la, lb = np.linalg.norm(a0), np.linalg.norm(b0)
    d = target - p0
    dist = np.linalg.norm(d, axis=-1, keepdims=True)
    full = (la + lb) * .996          # soft reach: nears full stretch without ever snapping straight
    soft = full * soft
    x = dist - (full - soft)
    reach = np.where(x > 0, full - soft + soft * (1 - np.exp(-np.maximum(x, 0) / soft)), dist)
    reach = np.maximum(reach, abs(la - lb) + .05)
    u = unit(d)
    ca = np.clip((la * la + reach * reach - lb * lb) / (2 * la * reach), -1, 1)
    side = unit(pole - (pole * u).sum(-1, keepdims=True) * u)
    a = u * ca + side * np.sqrt(1 - ca * ca)
    b = unit(u * reach - a * la)
    n = np.cross(side, u)
    n0 = np.cross(b0, a0)
    n0 = (n0 / np.linalg.norm(n0))[None]
    Fa0, Fb0 = frame(a0[None], n0), frame(b0[None], n0)
    s = np.sign((np.cross(b, a) * n).sum(-1, keepdims=True))
    n = n * np.where(s == 0, 1, s)
    return frame(a, n) @ np.swapaxes(Fa0, -1, -2), frame(b, n) @ np.swapaxes(Fb0, -1, -2)


def mul(M, v):
    return (M @ np.asarray(v)[..., None])[..., 0]


def twist_of(R, axis):
    """Degrees R turns about axis (T,3), whatever else it does."""
    q = to_quat(R)
    return np.degrees(2 * np.arctan2((q[:, :3] * axis).sum(-1), q[:, 3]) + np.pi) % 360 - 180


def solve(ch, frames):
    """ch: channel dict (missing -> BASE). Returns global rotations (T,J,3,3) and positions (T,J,3) of
    everything but what hangs, which rides stiffly on its parent."""
    T = frames
    unknown = set(ch) - set(BASE)
    assert not unknown, unknown
    c = {k: np.broadcast_to(np.asarray(ch.get(k, v), float), (T,)).copy() for k, v in BASE.items()}
    J = len(NAMES)
    R = np.broadcast_to(np.eye(3), (T, J, 3, 3)).copy()
    P = np.broadcast_to(REST, (T, J, 3)).copy()

    def at(name):
        i = INDEX[name]
        p = PARENT[i]
        P[:, i] = P[:, p] + mul(R[:, p], OFFSET[i])
        return P[:, i]

    def put(name, Rg):
        R[:, INDEX[name]] = Rg

    pel = ypr(c["pyaw"], c["ppitch"], c["proll"])
    P[:, INDEX["pelvis"]] = rig.rest("pelvis") + np.stack([c["px"], c["py"], c["pz"]], -1)
    put("pelvis", pel)
    at("spine")
    put("spine", pel @ ypr(c["sy"] * .45, c["sp"] * .45, c["sr"] * .45))
    at("chest")
    chest = R[:, INDEX["spine"]] @ ypr(c["sy"] * .55, c["sp"] * .55, c["sr"] * .55)
    put("chest", chest)
    yaw = c["pyaw"] + c["sy"]
    Yaw, Hands = rot("y", yaw), rot("y", c["pyaw"] + c["sy"] * c["carry"])
    look = Yaw @ ypr(c["hy"], c["hp"], c["hr"])
    ride = chest @ ypr(c["hy"], c["np"] + c["hp"] - 6, c["hr"])
    head = slerp(ride, look, c["hw"])
    at("neck")
    put("neck", slerp(chest, head, .45))
    at("head")
    put("head", head)
    at("jaw")
    put("jaw", head @ rot("x", c["jaw"]))

    for s, sx in (("l", 1.0), ("r", -1.0)):
        S = np.array([sx, 1.0, 1.0])
        q = lambda k: c[f"{k}_{s}"]  # noqa: E731
        at(f"clavicle_{s}")
        clav = chest @ rot("z", sx * q("cu")) @ rot("y", -sx * q("cf"))
        put(f"clavicle_{s}", clav)
        at(f"pauldron_{s}")
        sh = at(f"upperarm_{s}").copy()
        v = np.stack([q("hx"), q("hh"), q("hz")], -1) * S
        grip = sh + mul(Hands, v)
        # the fist first: where its bar points
        aim = Hands @ rot("y", sx * q("ay")) @ rot("x", -q("ae")) @ rot("z", sx * q("ar"))
        B = HAND.T if s == "l" else FLIP @ HAND.T @ FLIP
        hand = aim @ B
        pole = mul(Yaw, np.stack([q("ex"), q("ey"), q("ez")], -1) * S)
        a0 = rig.rest(f"forearm_{s}") - rig.rest(f"upperarm_{s}")
        b0 = rig.rest(f"hand_{s}") - rig.rest(f"forearm_{s}")
        g0 = rig.GRIP[s] - rig.rest(f"hand_{s}")
        for _ in range(3):                            # the hand's aim moves the wrist, which moves the hand's aim
            Ra, Rb = _limb(sh, grip - mul(hand, g0), pole, a0, b0)
            fore = mul(Rb, unit(b0))
            along = arc_along(hand, fore, s)
            off = np.degrees(np.arccos(np.clip((mul(aim @ B, FINGERS[s]) * fore).sum(-1), -1, 1)))
            most = off * (1 - q("af"))                # a wrist gives 45 degrees freely and hardly more than WRIST
            most = np.where(most > 45, 45 + (WRIST - 45) * (1 - np.exp(-(most - 45) / (WRIST - 45))), most)
            hand = slerp(aim @ B, along, 1 - most / np.maximum(off, 1e-6))
        # half of the wrist's twist is the forearm's
        tw = twist_of(np.swapaxes(Rb, -1, -2) @ hand, unit(b0))
        put(f"upperarm_{s}", Ra)
        put(f"pauldron_{s}", slerp(clav, Ra, .34))
        at(f"couter_{s}")
        put(f"couter_{s}", slerp(Ra, Rb, .5))
        at(f"forearm_{s}")
        put(f"forearm_{s}", about(fore, tw * .5) @ Rb)
        at(f"hand_{s}")
        put(f"hand_{s}", hand)
        axis = mul(hand, (HAND if s == "l" else FLIP @ HAND) @ [0, 0, 1.0])       # the bar; fingers open about it
        for f in ("index", "middle", "ring", "pinky"):
            for k, deg in ((1, 34), (2, 62), (3, 40)):
                at(f"{f}_{k}_{s}")
                put(f"{f}_{k}_{s}", about(axis, sx * q("grip") * deg) @ R[:, PARENT[INDEX[f"{f}_{k}_{s}"]]])
        for k, deg in ((1, 18), (2, 24), (3, 20)):
            at(f"thumb_{k}_{s}")
            put(f"thumb_{k}_{s}", about(axis, -sx * q("grip") * deg) @ R[:, PARENT[INDEX[f"thumb_{k}_{s}"]]])

        hip = at(f"thigh_{s}")
        ank0 = rig.rest(f"foot_{s}")
        foot = ypr(sx * q("fy"), q("fp"), sx * q("fr"))
        target = ank0 + np.stack([sx * q("fx"), q("fh"), q("fz")], -1)
        pole = mul(rot("y", c["pyaw"] * .5 + sx * q("fy") * .6), np.stack([sx * q("kx"), 0 * yaw, 0 * yaw + 1], -1))
        a0 = rig.rest(f"shin_{s}") - rig.rest(f"thigh_{s}")
        b0 = ank0 - rig.rest(f"shin_{s}")
        Ra, Rb = _limb(hip, target, pole, a0, b0, .05)
        put(f"thigh_{s}", Ra)
        at(f"poleyn_{s}")
        put(f"poleyn_{s}", slerp(Ra, Rb, .5))
        at(f"shin_{s}")
        put(f"shin_{s}", Rb)
        at(f"foot_{s}")
        put(f"foot_{s}", foot)
        at(f"toe_{s}")
        put(f"toe_{s}", foot @ rot("x", -q("tb")))
        at(f"tasset_{s}")                              # the hip plate is pushed out of the thigh's way
        put(f"tasset_{s}", slerp(pel, Ra, .42))

    for i, n in enumerate(NAMES):                      # what hangs, for now
        if n in ("axe", "ring", "lantern") or n.startswith(("cloth", "chain", "kr")):
            at(n)
            R[:, i] = R[:, PARENT[i]]
    return R, P


def arc_along(hand, fore, s):
    """The hand turned the short way until its fingers point down the forearm."""
    return rig.arc(mul(hand, FINGERS[s]), fore) @ hand


def local(R, P):
    """Global rotations and positions -> the glTF's local quaternions and translations."""
    L = np.empty_like(R)
    for i, p in enumerate(PARENT):
        L[:, i] = R[:, i] if p < 0 else np.swapaxes(R[:, p], -1, -2) @ R[:, i]
    q = to_quat(L)
    for t in range(1, len(q)):
        flip = (q[t] * q[t - 1]).sum(-1) < 0
        q[t][flip] *= -1
    t = np.broadcast_to(OFFSET, P.shape).copy()
    t[:, INDEX["pelvis"]] = P[:, INDEX["pelvis"]]
    return q, t
