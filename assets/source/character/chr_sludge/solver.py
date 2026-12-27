"""Turns animation controls (trunk, maw, arm, tentacle, where each pad is) into joint rotations.
All channels are arrays over frames, or numbers. Angles in degrees, lengths in metres. The surface it stands on is
y = 0, whichever way that faces in the game.

Leg channels take a suffix _fl _fr _hl _hr (front / hind, left / right); +x is always *outward*.
Its belly, rump and hump are not posed: they follow the trunk on springs (jelly()). The strings of bile hang still
here; the game swings them, and gives the tentacle its weight (sludge_rig.hpp).
"""
import numpy as np

import rig
from rig import INDEX, LEGS, NAMES, OFFSET, PARENT, REST, frame, rot, slerp, to_quat, unit, ypr

BASE = {
    # trunk: moved and turned about the middle of its spine
    "x": 0.0, "y": 0.0, "z": 0.0, "yaw": 0.0, "pitch": 0.0, "roll": 0.0,
    # spine: bowed over the maw (+) or reared back (-); bent to its left; shoulders against hips
    "flex": 0.0, "bend": 0.0, "twist": 0.0,
    "hp": 0.0, "hy": 0.0, "hr": 0.0,              # brow: down, to its left, tipped
    "jaw": 0.0,                                   # degrees open, on top of the sculpt's
    # arm: shoulder raised sideways, swung forward, turned in; elbow and wrist bent; fingers curled, spread
    "ar": 0.0, "af": 0.0, "at": 0.0, "ae": 0.0, "ax": 0.0, "aw": 0.0, "ac": 0.0, "as": 0.0,
    # tentacle: its root as a yaw / pitch / roll, then what each joint adds: curled in (+z of the roll) and forward (x),
    # and the same for its outer half alone
    "ty": 0.0, "tp": 0.0, "tr": 0.0, "tcz": 0.0, "tcx": 0.0, "tcy": 0.0, "tez": 0.0, "tex": 0.0,
}
_LEG = {
    "fx": 0.0, "fh": 0.0, "fz": 0.0,   # the pad from its place when it stands square
    "fp": 0.0, "fr": 0.0,              # pad tipped: + toes down; + its outer edge up
    "fy": 0.0,                         # pad turned out
    "tc": 0.0,                         # toes: + curled down, - lifted
    "ts": 0.0,                         # toes spread
    "kx": 0.0, "ky": 0.0,              # the knee swung out, and off the ground, from where it points
    "ride": 0.0,                       # 0: the pad stands on the surface. 1: it goes with the trunk
}
for _s in LEGS:
    for _k, _v in _LEG.items():
        BASE[f"{_k}_{_s}"] = _v

SPINE = (("spine_1", .30), ("spine_2", .35), ("chest", .35))
MID = REST[INDEX["spine_1"]] * .5 + REST[INDEX["spine_2"]] * .5
STRETCHES = [f"{leg}_{k}" for leg in LEGS for k in ("knee", "foot")]
JELLY = {"belly": (55, .16, .085), "rump": (70, .14, .07), "hump": (95, .16, .05)}   # stiffness 1/s^2, damping, most metres


def _limb(p0, target, pole, a0, b0):
    """Two-bone IK. a0, b0: bind vectors of the bones. Returns their global rotations, and how much longer than in the
    bind pose both are: it has no bones, so a leg that is too short stretches."""
    la, lb = np.linalg.norm(a0), np.linalg.norm(b0)
    d = target - p0
    dist = np.linalg.norm(d, axis=-1, keepdims=True)
    full = (la + lb) * 0.995   # soft reach: nears full stretch without ever snapping straight
    soft = full * 0.10
    x = dist - (full - soft)
    reach = np.where(x > 0, full - soft + soft * (1 - np.exp(-np.maximum(x, 0) / soft)), dist)
    reach = np.maximum(reach, np.abs(la - lb) + 0.05)
    longer = np.clip(dist / reach, 1.0, 1.4)
    u = unit(d)
    ca = np.clip((la * la + reach * reach - lb * lb) / (2 * la * reach), -1, 1)
    side = unit(pole - (pole * u).sum(-1, keepdims=True) * u)
    a = u * ca + side * np.sqrt(1 - ca * ca)
    b = unit(u * reach - a * la)
    n = np.cross(u, side)
    n0 = np.cross(b0, a0)
    n0 = (n0 / np.linalg.norm(n0))[None]
    Fa0, Fb0 = frame(a0[None], n0), frame(b0[None], n0)
    return frame(a, n) @ np.swapaxes(Fa0, -1, -2), frame(b, n) @ np.swapaxes(Fb0, -1, -2), longer


def jelly(at, loop, fps=60):
    """How far soft flesh lags behind a point that moves as `at` (T,3): a damped spring for each kind."""
    out = {}
    T = len(at)
    acc = np.zeros_like(at)
    if T > 2:
        if loop:
            q = at[:-1]
            acc[:-1] = (np.roll(q, -1, 0) - 2 * q + np.roll(q, 1, 0)) * fps * fps
            acc[-1] = acc[0]
        else:
            acc[1:-1] = (at[2:] - 2 * at[1:-1] + at[:-2]) * fps * fps
    for name, (k, damp, most) in JELLY.items():
        x, v = np.zeros(3), np.zeros(3)
        path = np.zeros((T, 3))
        n = T - 1 if loop else T
        w = np.sqrt(k)
        for lap in range(5 if loop else 1):
            for f in range(n):
                for _ in range(2):
                    v += (-k * x - 2 * damp * w * v - acc[f]) * (.5 / fps)
                    x = x + v * (.5 / fps)
                path[f] = x
        if loop:
            path[-1] = path[0]
        size = np.linalg.norm(path, axis=1, keepdims=True)
        out[name] = path * (most * np.tanh(size / most) / np.maximum(size, 1e-9))
    return out


def solve(ch, frames, loop=False):
    """ch: channel dict (missing -> BASE). Returns (local quats (T,J,4) xyzw, local translations (T,J,3),
    global rotations, global positions)."""
    T = frames
    unknown = set(ch) - set(BASE)
    assert not unknown, unknown
    c = {k: np.broadcast_to(np.asarray(ch.get(k, v), float), (T,)).copy() for k, v in BASE.items()}
    J = len(NAMES)
    R = np.broadcast_to(np.eye(3), (T, J, 3, 3)).copy()
    P = np.broadcast_to(REST, (T, J, 3)).copy()
    shift = np.zeros((T, J, 3))

    def place(name):
        i = INDEX[name]
        p = PARENT[i]
        P[:, i] = P[:, p] + (R[:, p] @ (OFFSET[i] + shift[:, i])[..., None])[..., 0]
        return P[:, i]

    def put(name, Rg):
        R[:, INDEX[name]] = Rg

    def mul(M, v):
        return (M @ v[..., None])[..., 0]

    # trunk
    trunk = ypr(c["yaw"], c["pitch"], c["roll"])
    g = trunk @ ypr(-c["bend"] / 2, -c["flex"] / 2, -c["twist"] / 2)
    put("pelvis", g)
    for name, k in SPINE:
        place(name)
        g = g @ ypr(c["bend"] * k, c["flex"] * k, c["twist"] * k)
        put(name, g)
    move = MID + np.stack([c["x"], c["y"], c["z"]], -1) - (P[:, INDEX["spine_1"]] + P[:, INDEX["spine_2"]]) / 2
    for name in ("pelvis", "spine_1", "spine_2", "chest"):
        P[:, INDEX[name]] += move
    chest = g
    for name, parent in (("belly", "spine_1"), ("rump", "pelvis"), ("hump", "chest")):
        at = P[:, INDEX[parent]] + mul(R[:, INDEX[parent]], np.broadcast_to(OFFSET[INDEX[name]], (T, 3)))
        lagged = jelly(at, loop)[name]
        if name == "belly":                       # on the ground it is pressed up into the body
            on = 1 - np.max([c[f"ride_{leg}"] for leg in LEGS], 0)
            low = .30 - at[:, 1]
            lagged = lagged + np.stack([np.zeros(T), on * .5 * (low + np.sqrt(low**2 + .04**2)), np.zeros(T)], -1)
        shift[:, INDEX[name]] = mul(np.swapaxes(R[:, INDEX[parent]], -1, -2), lagged)
        place(name)
        put(name, R[:, INDEX[parent]])
    place("head")
    put("head", chest @ ypr(c["hy"], c["hp"], c["hr"]))
    place("jaw")
    put("jaw", chest @ rot("x", c["jaw"]))

    # arm
    place("arm_shoulder")
    s = chest @ ypr(0, -c["af"] * .35, c["ar"] * .35)
    put("arm_shoulder", s)
    place("arm_upper")
    u = chest @ ypr(c["at"], -c["af"], c["ar"])
    put("arm_upper", u)
    place("arm_lower")
    lo = u @ ypr(c["ax"], -c["ae"], 0)
    put("arm_lower", lo)
    place("arm_hand")
    h = lo @ rot("x", c["aw"])
    put("arm_hand", h)
    for i in range(4):
        fan = (i - 1.5) * c["as"]
        place(f"finger_{i + 1}")
        k = h @ rot("z", fan) @ rot("x", c["ac"])
        put(f"finger_{i + 1}", k)
        place(f"finger_{i + 1}_tip")
        put(f"finger_{i + 1}_tip", k @ rot("x", c["ac"] * .9))

    # tentacle
    g = chest @ ypr(c["ty"], c["tp"], c["tr"])
    n = rig.TENTACLE_JOINTS
    for i in range(n + 1):
        name = f"tent_{i}" if i < n else "club"
        place(name)
        if i:
            outer = np.clip((i / n - .45) / .3, 0, 1)
            g = g @ ypr(c["tcy"], c["tcx"] + c["tex"] * outer, c["tcz"] + c["tez"] * outer)
        put(name, g)

    # legs
    mid = MID + np.stack([c["x"], c["y"], c["z"]], -1)
    for leg in LEGS:
        sx = 1.0 if leg[1] == "l" else -1.0
        q = lambda k: c[f"{k}_{leg}"]  # noqa: E731, B023
        hip, knee, foot = (f"{leg}_{k}" for k in ("hip", "knee", "foot"))
        parent = R[:, PARENT[INDEX[hip]]]
        home = REST[INDEX[foot]]
        want = home + np.stack([sx * q("fx"), q("fh"), q("fz")], -1)
        carried = mid + mul(trunk, want - MID)
        w = q("ride")[:, None]
        want = want * (1 - w) + carried * w
        turn = slerp(rot("y", np.zeros(T)), trunk, w)
        pad = turn @ rot("y", sx * q("fy")) @ rot("x", q("fp")) @ rot("z", sx * q("fr"))
        # a tipped pad stands on its lowest toe, not in the ground
        lowest = np.full(T, 9.0)
        for i in range(4):
            ax = rot("y", sx * rig.TOES[leg[0]][i][0])
            root_ = REST[INDEX[f"{leg}_toe_{i + 1}"]]
            tip = rig.toe(leg[0], i, sx, rig.TOES[leg[0]][i][1] + .05)
            bent = ax @ rot("x", q("tc")) @ np.swapaxes(ax, -1, -2)
            lowest = np.minimum(lowest, mul(pad, root_ - home + mul(bent, np.broadcast_to(tip - root_, (T, 3))))[:, 1])
        sunk = -(want[:, 1] + lowest - .038)
        want = want + np.stack([np.zeros(T), (1 - w[:, 0]) * .5 * (sunk + np.sqrt(sunk**2 + .02**2) - .02), np.zeros(T)], -1)
        root = place(hip)
        long = unit(home - REST[INDEX[hip]])
        pole = REST[INDEX[knee]] - REST[INDEX[hip]]
        pole = unit(pole - (pole @ long) * long) + np.stack([sx * q("kx"), q("ky"), np.zeros(T)], -1)
        Ra, Rb, longer = _limb(root, want, mul(slerp(turn, parent, np.full((T, 1), .5)), pole), REST[INDEX[knee]] - REST[INDEX[hip]], home - REST[INDEX[knee]])
        for name in (knee, foot):
            shift[:, INDEX[name]] = OFFSET[INDEX[name]] * (longer - 1)
        put(hip, Ra)
        place(knee)
        put(knee, Rb)
        place(foot)
        put(foot, pad)
        for i in range(4):
            a = rig.TOES[leg[0]][i][0]
            name = f"{leg}_toe_{i + 1}"
            place(name)
            axis = rot("y", sx * a)
            put(name, pad @ axis @ rot("y", sx * (i - 1.5) * q("ts")) @ rot("x", q("tc")) @ np.swapaxes(axis, -1, -2))

    for name, *_ in rig.SLIME:
        for part in "ab":
            i = INDEX[f"{name}_{part}"]
            place(NAMES[i])
            R[:, i] = R[:, PARENT[i]]

    L = np.empty_like(R)
    for i, p in enumerate(PARENT):
        L[:, i] = R[:, i] if p < 0 else np.swapaxes(R[:, p], -1, -2) @ R[:, i]
    quat = to_quat(L)
    for f in range(1, T):  # the same hemisphere from frame to frame
        flip = (quat[f] * quat[f - 1]).sum(-1) < 0
        quat[f, flip] *= -1
    t = np.broadcast_to(OFFSET, (T, J, 3)) + shift
    t[:, INDEX["pelvis"]] = P[:, INDEX["pelvis"]]
    return quat, t, R, P
