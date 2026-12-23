"""Turns the Imp's animation controls (hips, spine, head, jaw, claw / foot targets, fingers) into joint
rotations. All channels are arrays over frames, or numbers; angles in degrees, lengths in metres.
Side channels take _l / _r and are mirrored: +x is always outward. The maths is Scoriath's."""
import sys
from pathlib import Path

import numpy as np

sys.path.append(str(Path(__file__).resolve().parent.parent / "chr_scoriath" / "molten"))

import imp_rig as rig  # noqa: E402
from imp_rig import INDEX, NAMES, OFFSET, PARENT, REST  # noqa: E402
from rig import rot, slerp_half, to_quat, unit, ypr  # noqa: E402  (Scoriath's)
from solver import _limb  # noqa: E402

# The stance every clip leaves from and falls back to: starved, hunched over an aching belly, arms dangling
# from the shoulders with no strength left in them, face up at what he hunts.
BASE = {
    "px": 0.0, "py": -0.075, "pz": -0.03, "pyaw": 0.0, "ppitch": 13.0, "proll": 0.0,
    "sp": 17.0, "sy": 0.0, "sr": 0.0,                    # spine: curl forward, twist, side bend
    "carry": 1.0,                                        # how much the chest's twist carries the claws round
    "hp": -4.0, "hy": 0.0, "hr": 0.0, "hw": 0.85,  # head: pitch, yaw, roll; how level it stays
    "dr": 1.0,                                           # sludge strings: 1 hang, 0 lie where the jaw does
    "jw": -12.0,                                         # jaw: + gapes, - shuts (0 = as sculpted, open)
}
_SIDE = {
    "cu": 1.0, "cf": 12.0,                               # clavicle: shrug up, roll forward
    "hx": 0.115, "hh": -0.530, "hz": 0.13,               # claw from the shoulder: out, up, forward
    "ex": 0.40, "ey": 0.0, "ez": -1.0,                   # elbow pole: back, hardly out
    "wf": 7.0, "wd": 3.0,  "wt": 0.0,                    # wrist: flex to the palm, raise, twist inwards
    "fc": 5.0, "fs": 1.0,  "tc": 0.0,                    # finger curl per knuckle, spread, thumb
    "fx": 0.02, "fh": 0.0, "fz": 0.0,                    # ankle from its bind place: out, up, forward
    "fp": 0.0, "fy": 8.0, "fr": 0.0, "tb": 0.0,          # foot: toes down, toes out, roll; toes bent up
    "kx": 0.25,                                          # knees splay
}
for _s in "lr":
    for _k, _v in _SIDE.items():
        BASE[f"{_k}_{_s}"] = _v


def hang(at):
    """Rotations of something that hangs from the points `at` (T,3): plumb, and trailing behind when they move."""
    T = len(at)
    ring = T > 30 and np.linalg.norm(at[0] - at[-1]) < 1e-4
    p = np.concatenate([at[-17:-1], at, at[1:17]]) if ring else np.pad(at, ((16, 16), (0, 0)), mode="edge")
    w = np.exp(-.5 * (np.arange(-7, 8) / 3.5) ** 2)
    v = np.gradient(np.stack([np.convolve(p[:, k], w / w.sum(), "same") for k in range(3)], 1), axis=0) * 60
    v = v[11:11 + T]                            # it follows five frames later
    tip = np.stack([-v[:, 0], np.full(T, -2.6), -v[:, 2]], 1)
    side, fore = np.degrees(np.arctan2(tip[:, 0], 2.6)), np.degrees(np.arctan2(tip[:, 2], 2.6))
    return rot("x", -np.clip(fore, -40, 40)) @ rot("z", np.clip(side, -40, 40))


def solve(ch, frames):
    """Returns (local quats (T,J,4) xyzw, local translations (T,J,3), global rotations, global positions)."""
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

    pel = ypr(c["pyaw"], c["ppitch"], c["proll"])
    P[:, INDEX["pelvis"]] = rig.rest("pelvis") + np.stack([c["px"], c["py"], c["pz"]], -1)
    put("pelvis", pel)
    g = pel
    for name, k in (("spine_01", .30), ("spine_02", .36), ("spine_03", .34)):
        place(name)
        g = g @ ypr(c["sy"] * k, c["sp"] * k, c["sr"] * k)
        put(name, g)
    chest = g
    Yaw = rot("y", c["pyaw"] + c["sy"])
    Hand = rot("y", c["pyaw"] + c["sy"] * c["carry"])
    look = Yaw @ ypr(c["hy"], c["hp"], c["hr"])
    ride = chest @ ypr(c["hy"], c["hp"] - 18, c["hr"])
    head = np.stack([slerp_half(ride[t], look[t], c["hw"][t]) for t in range(T)])
    place("neck_01")
    put("neck_01", slerp_half(chest, head, 0.5))
    place("Head")
    put("Head", head)
    place("jaw")
    put("jaw", head @ rot("x", c["jw"]))
    chin = place("drool").copy()
    put("drool", slerp_half(head @ rot("x", c["jw"]), hang(chin), c["dr"][:, None]))

    for s, sx in (("l", 1.0), ("r", -1.0)):
        S = np.array([sx, 1.0, 1.0])
        q = lambda k: c[f"{k}_{s}"]  # noqa: E731
        place(f"clavicle_{s}")
        put(f"clavicle_{s}", chest @ rot("z", sx * q("cu")) @ rot("y", -sx * q("cf")))
        sh = place(f"upperarm_{s}")
        v = np.stack([q("hx"), q("hh"), q("hz")], -1) * S
        target = sh + (Hand @ v[..., None])[..., 0]
        pole = (Yaw @ (np.stack([q("ex"), q("ey"), q("ez")], -1) * S)[..., None])[..., 0]
        a0, b0 = OFFSET[INDEX[f"lowerarm_{s}"]], OFFSET[INDEX[f"hand_{s}"]]
        Ra, Rb = _limb(sh, target, pole, a0, b0)
        put(f"upperarm_{s}", Ra)
        place(f"lowerarm_{s}")
        ax = unit(b0)
        K = np.array([[0, -ax[2], ax[1]], [ax[2], 0, -ax[0]], [-ax[1], ax[0], 0]])
        turn = lambda d: np.eye(3) + np.sin(np.radians(d))[:, None, None] * K + (1 - np.cos(np.radians(d)))[:, None, None] * (K @ K)  # noqa: E731
        put(f"lowerarm_{s}", Rb @ turn(sx * q("wt") * .5))       # half of the twist lies in the forearm
        place(f"hand_{s}")
        hand = Rb @ turn(sx * q("wt")) @ rot("z", -sx * q("wf")) @ rot("x", -q("wd"))
        put(f"hand_{s}", hand)
        for i, f in enumerate(rig.FINGERS):
            stagger = 1.0 + (i - 1.0) * 0.18
            place(f"{f}_01_{s}")
            g = hand @ rot("z", -sx * q("fc") * stagger) @ rot("x", -(1.0 - i) * q("fs"))
            put(f"{f}_01_{s}", g)
            place(f"{f}_02_{s}")
            put(f"{f}_02_{s}", g @ rot("z", -sx * q("fc") * 1.25 * stagger))
        place(f"thumb_01_{s}")
        g = hand @ rot("z", sx * q("tc") * .6) @ rot("x", -.5 * q("fs"))
        put(f"thumb_01_{s}", g)
        place(f"thumb_02_{s}")
        put(f"thumb_02_{s}", g @ rot("z", sx * q("tc")))

        hip = place(f"thigh_{s}")
        ank0 = rig.rest(f"foot_{s}")
        foot = ypr(sx * q("fy"), q("fp"), sx * q("fr"))
        target = ank0 + np.stack([sx * q("fx"), q("fh"), q("fz")], -1)
        # the knee points between where the hips and the toes do, and swings with them when he goes down
        pole = (rot("y", c["pyaw"] * 0.6 + sx * q("fy") * 0.5) @ rot("x", np.clip(c["ppitch"] - 30, 0, 90)) @
                np.stack([sx * q("kx"), np.zeros(T), np.ones(T)], -1)[..., None])[..., 0]
        Ra, Rb = _limb(hip, target, pole, OFFSET[INDEX[f"calf_{s}"]], OFFSET[INDEX[f"foot_{s}"]])
        put(f"thigh_{s}", Ra)
        place(f"calf_{s}")
        put(f"calf_{s}", Rb)
        place(f"foot_{s}")
        put(f"foot_{s}", foot)
        place(f"ball_{s}")
        put(f"ball_{s}", foot @ rot("x", -q("tb")))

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
