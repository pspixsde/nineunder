"""Turns animation controls into joints. All channels are arrays over frames, or numbers. Degrees and metres.
Channels ending in _l / _r belong to a side and are mirrored: +x and + yaw are *outward*.

Her claws and, when she strikes, the tips of her scythes are held where they are in the room; the limbs follow.
What hangs, sags and lags is added after this (hang.py).
"""
import numpy as np
from scipy.ndimage import gaussian_filter1d

import rig
import shape
from rig import ARMS, INDEX, LEGS, NAMES, OFFSET, PARENT, REST, rot
from shape import unit

BASE = {
    "ax": 0.0, "ay": 0.0, "az": 0.0, "ap": 0.0, "aw": 0.0, "ar": 0.0,             # abdomen: moved; bowed (+ down), turned to her left, rolled
    "hz": 0.0, "hp": 0.0, "hw": 0.0,                                              # waist: stretched out, bowed, turned
    "tx": 0.0, "ty": 0.0, "tz": 0.0, "tp": 0.0, "tw": 0.0, "tr": 0.0,             # the front of her
    "cp": 0.0, "cr": 0.0,                                                         # collar: lifted off her back at the rim (+), tipped
    "nz": 0.0, "np": 0.0, "nw": 0.0, "nr": 0.0,                                   # neck: stretched, bowed, turned, tilted
    "fp": 0.0, "fw": 0.0, "fr": 0.0,                                              # head on the end of it
    "jaw": 0.0, "breath": 0.0, "pulse": 0.0,                                      # jaw open; how full she is of air; where the beat of the sacs is (turns)
    "beat": 1.0,                                                                  # how hard they beat
    "gx": 0.0, "gy": 0.0, "blink": 0.0, "wide": 0.0, "late": 1.0,                              # all eyes: look to her left, up; shut (0..1), torn open (0..1); how far from together
}
SIDE = {
    "mo": 0.0, "mp": 0.0,                                                         # mandible: opened outward, dropped
    # scythe: tip and wrist-to-tip direction (out, up, forward) and elbow, given as she stands at rest
    "x": 0.0, "y": 0.0, "z": 0.0, "bx": 0.0, "by": 0.0, "bz": 0.0, "ex": 0.0, "ey": 1.0, "ez": 0.0,
    "roll": 0.0, "hold": 0.0,                                                     # blade turned about its length; 1: the numbers are the room's, 0: they ride on her chest
    "sm": 0.0,                                                                    # small claw at the wrist: folded in
}
LEG = {"lx": 0.0, "ly": 0.0, "lz": 0.0, "lp": 0.0, "lc": 0.0, "lt": 0.0}         # each leg (fl fr rl rr): ankle moved out, up, forward; claws down; hip lifted; toes curled in
for _s in "lr":
    BASE |= {f"{k}_{_s}": v for k, v in SIDE.items()}
for _s in LEGS:
    BASE |= {f"{k}_{_s}": v for k, v in LEG.items()}
_R, _t = rig.limb_frame("arm", 1)
TIP = _R @ np.array([*shape.ARM["t"], 0]) + _t
AIM = unit(TIP - REST[INDEX["arm_l_blade"]])
for _s in "lr":
    BASE |= dict(zip((f"x_{_s}", f"y_{_s}", f"z_{_s}", f"bx_{_s}", f"by_{_s}", f"bz_{_s}"), map(float, (*TIP, *AIM))))
BLADE = float(np.linalg.norm(TIP - REST[INDEX["arm_l_blade"]]))


def frame(a, b):
    """Columns: a, b squared up to it, and the third."""
    a = unit(a)
    b = unit(b - a * (a * b).sum(-1, keepdims=True))
    return np.stack([a, b, np.cross(a, b)], -1)


def slerp(A, B, t):
    """From turn A to turn B, t of the way."""
    from scipy.spatial.transform import Rotation
    q = Rotation.from_matrix(np.swapaxes(A, -1, -2) @ B).as_rotvec()
    return A @ Rotation.from_rotvec(q * np.reshape(t, (-1, 1))).as_matrix()


def soft(d, far, k):
    """A distance that never quite reaches the far end."""
    a = far - k
    return np.where(d > a, a + k * (1 - np.exp(-(d - a) / k)), d)


def two_bones(A, C, la, lb, pole):
    """Middle joint, end joint and the normal of their plane."""
    v = C - A
    d = np.linalg.norm(v, axis=-1, keepdims=True)
    u = v / np.maximum(d, 1e-9)
    d = np.maximum(soft(d, la + lb - .01, .30), abs(la - lb) + .3)
    n = unit(np.cross(u, pole))
    side = np.cross(n, u)
    c = np.clip((la * la + d * d - lb * lb) / (2 * la * d), -1, 1)
    return A + u * la * c + side * la * np.sqrt(1 - c * c), A + u * d, n


class Body:
    def __init__(self, n):
        self.n = n
        self.R = np.tile(np.eye(3), (n, len(NAMES), 1, 1))
        self.X = np.tile(REST, (n, 1, 1)).astype(float)
        self.S = np.ones((n, len(NAMES)))

    def hang(self, name, turn=None, move=None):
        """A joint on its parent: turned in the parent's space, moved in the parent's space."""
        i = INDEX[name]
        p = PARENT[i]
        o = OFFSET[i] + (0 if move is None else move)
        self.X[:, i] = self.X[:, p] + np.einsum("nij,nj->ni", self.R[:, p], np.broadcast_to(o, (self.n, 3)))
        self.R[:, i] = self.R[:, p] if turn is None else self.R[:, p] @ turn
        return i

    def put(self, name, R):
        """A joint on its parent, turned as the room sees it."""
        i = self.hang(name)
        self.R[:, i] = R
        return i


def channels(c):
    n = max([np.size(v) for v in c.values()] + [1])
    c = {**BASE, **c}
    return n, {k: np.broadcast_to(np.asarray(v, float), (n,)) for k, v in c.items()}


# when each eye blinks, compared with the rest of them (s), and how it feels about it
BLINK = np.array([0, .03, .22, .12, .16, .27, .25, .45, .52, .38, .60])


def solve(c, eyes=None, pins=()):
    """-> world turns, places and sizes of all joints. eyes: {eye name: {open, x, y, ball, gore}} on top.
    pins: frames where a clip may be cut."""
    n, c = channels(c)
    b = Body(n)
    v3 = lambda *k: np.stack([c[q] if isinstance(q, str) else np.full(n, q) for q in k], 1)  # noqa: E731
    air = c["breath"]
    b.hang("abdomen", rot("y", c["aw"]) @ rot("x", c["ap"]) @ rot("z", c["ar"]), v3("ax", "ay", "az") + np.stack([0 * air, .05 * air, .03 * air], 1))
    b.hang("hip", rot("y", c["hw"]) @ rot("x", c["hp"]), v3(0., 0., "hz"))
    t = b.hang("thorax", rot("y", c["tw"]) @ rot("x", c["tp"]) @ rot("z", c["tr"]), v3("tx", "ty", "tz") + np.stack([0 * air, .10 * air, .04 * air], 1))
    b.hang("collar", rot("x", c["cp"] - 1.2 * air) @ rot("z", c["cr"]), np.stack([0 * air, .04 * air, 0 * air], 1))
    for k, name in enumerate(("neck1", "neck2")):
        b.hang(name, rot("y", .5 * c["nw"]) @ rot("x", .5 * c["np"]) @ rot("z", .5 * c["nr"]), v3(0., 0., "nz") * (.35, .65)[k])
    h = b.hang("head", rot("y", c["fw"]) @ rot("x", c["fp"]) @ rot("z", c["fr"]))
    b.hang("jaw", rot("x", c["jaw"]), np.stack([0 * air, -.0035 * c["jaw"], .0025 * c["jaw"]], 1))
    for s, g in ARMS.items():
        b.hang(f"mand_{s}", rot("y", g * c[f"mo_{s}"]) @ rot("x", c[f"mp_{s}"]))
    for name in NAMES:                                                                              # what beats
        if name.startswith("sac_"):
            k = int(name[4:])
            u = (c["pulse"] - .043 * k * 1.7) % 1.0
            lift = np.exp(-((u - .16) / .075) ** 2) + .55 * np.exp(-((u - .40) / .09) ** 2)
            b.S[:, b.hang(name)] = 1 + .055 * c["beat"] * (lift - .20) + .016 * air
        elif name.startswith("swell"):
            b.S[:, b.hang(name)] = 1 + (.050 if name == "swell_belly" else .040) * air

    # ---- scythes
    M, at = b.R[:, t], b.X[:, t]
    for s, g in ARMS.items():
        m = np.array([g, 1.0, 1.0])
        hold = c[f"hold_{s}"][:, None]
        tip0, aim0, pole0 = v3(f"x_{s}", f"y_{s}", f"z_{s}") * m, v3(f"bx_{s}", f"by_{s}", f"bz_{s}") * m, v3(f"ex_{s}", f"ey_{s}", f"ez_{s}") * m
        ride = lambda p, o: np.einsum("nij,nj->ni", M, p - o) + (at if np.any(o) else 0)  # noqa: E731
        tip = tip0 * hold + ride(tip0, REST[t]) * (1 - hold)
        aim = unit(unit(aim0) * hold + ride(unit(aim0), np.zeros(3)) * (1 - hold))
        pole = unit(pole0 * hold + ride(pole0, np.zeros(3)) * (1 - hold))
        iu, il, iw = (INDEX[f"arm_{s}_{q}"] for q in ("upper", "fore", "blade"))
        A = b.X[:, b.hang(f"arm_{s}_upper")]
        la, lb = np.linalg.norm(REST[il] - REST[iu]), np.linalg.norm(REST[iw] - REST[il])
        u = unit(tip - aim * BLADE - A)                                                                # reaching along its own elbow's way it goes out instead
        k = np.clip((np.abs((u * pole).sum(1, keepdims=True)) - .60) / .38, 0, 1)
        pole = unit(pole + 2.5 * k * k * (3 - 2 * k) * np.array([g, 0, -.25]))
        if n > 1:                                                                                      # the elbow swings round, it never flips
            q = unit(np.cross(u, pole))
            k = np.min([np.abs(np.arange(n) - f) for f in (0, n - 1, *pins)], 0)[:, None] / 14.0
            k = np.clip(k, 0, 1) ** 2 * (3 - 2 * np.clip(k, 0, 1))
            q = unit(q + (gaussian_filter1d(q, 8.0, axis=0, mode="nearest") - q) * k)
            pole = np.cross(q, u)
        elbow, wrist, nrm = two_bones(A, tip - aim * BLADE, la, lb, pole)
        n0 = unit(np.cross(unit(REST[iw] - REST[iu]), REST[il] - REST[iu]))
        turn = lambda a, a0: frame(a, nrm) @ frame(a0, n0).T  # noqa: E731
        b.put(f"arm_{s}_upper", turn(unit(elbow - A), unit(REST[il] - REST[iu])))
        b.put(f"arm_{s}_fore", turn(unit(wrist - elbow), unit(REST[iw] - REST[il])))
        w = b.put(f"arm_{s}_blade", rot_about(aim, g * c[f"roll_{s}"]) @ turn(aim, AIM * m))
        assert np.allclose(b.X[:, w], wrist, atol=1e-6)
        axis = rig.limb_frame("arm", g)[0] @ [0, 0, 1.0]
        b.hang(f"arm_{s}_small", rot(axis, g * -c[f"sm_{s}"]))

    # ---- legs
    for s, (kind, g) in LEGS.items():
        m = np.array([g, 1.0, 1.0])
        ic, ie, ik, ia = (INDEX[f"leg_{s}_{q}"] for q in ("coxa", "femur", "shin", "foot"))
        axis = rig.limb_frame(kind, g)[0] @ [0, 0, 1.0] * g                                            # about this, + lifts the leg on her left
        R0 = b.R[:, PARENT[ic]]
        still = slerp(R0, np.tile(np.eye(3), (n, 1, 1)), np.full(n, .45))
        b.put(f"leg_{s}_coxa", still @ rot(axis, g * c[f"lc_{s}"]))
        E = b.X[:, b.hang(f"leg_{s}_femur")]
        ankle = REST[ia] + v3(f"lx_{s}", f"ly_{s}", f"lz_{s}") * m
        la, lb = np.linalg.norm(REST[ik] - REST[ie]), np.linalg.norm(REST[ia] - REST[ik])
        out = REST[ia] - REST[ie]
        pole = unit(np.array([0, 1.0, 0]) + .12 * unit(out * [1, 0, 1]))
        knee, end, nrm = two_bones(E, ankle, la, lb, np.tile(pole, (n, 1)))
        n0 = unit(np.cross(unit(REST[ia] - REST[ie]), pole))
        turn = lambda a, a0: frame(a, nrm) @ frame(a0, n0).T  # noqa: E731
        b.put(f"leg_{s}_femur", turn(unit(knee - E), unit(REST[ik] - REST[ie])))
        b.put(f"leg_{s}_shin", turn(unit(end - knee), unit(REST[ia] - REST[ik])))
        b.put(f"leg_{s}_foot", rot(axis, g * -c[f"lp_{s}"]))
        for q in range(3):
            a = np.radians(shape.TOES[q][0])
            u = rig.limb_frame(kind, g)[0] @ np.array([np.sin(a), 0, -np.cos(a)])                    # across the toe
            b.hang(f"leg_{s}_toe{q}", rot(u, g * .55 * c[f"lt_{s}"]))
            b.hang(f"leg_{s}_claw{q}", rot(u, g * .8 * c[f"lt_{s}"]))

    # ---- eyes
    for i, (name, _, _, _, wide) in enumerate(shape.EYES):
        e = (eyes or {}).get(name, {})
        fr = rig.eye_frame(i)[0]
        late = lambda a, k=.4: _late(a, BLINK[i] * k)  # noqa: E731
        shut = np.clip(late(c["blink"], c["late"].max()), 0, 1)
        gap = np.clip(e.get("open", 1 - shut), -.1, 1.4) * (1 + .28 * late(c["wide"]))
        k = .35 + .65 * (1 - .5 * i / 10)
        lx, ly = e.get("x", late(c["gx"]) * k), e.get("y", late(c["gy"]) * k)
        ball = b.hang(f"eye_{name}", fr @ rot("y", np.broadcast_to(lx, (n,))) @ rot("x", -np.broadcast_to(ly, (n,))) @ fr.T)
        b.S[:, ball] = e.get("ball", 1.0)
        # a lid follows the ball a little; the bind pose has it open
        up, lo = 47.0 * wide, 21.0 * wide
        b.hang(f"lidu_{name}", fr @ rot("x", np.broadcast_to(up - up * gap - .35 * np.asarray(ly), (n,))) @ fr.T)
        b.hang(f"lidl_{name}", fr @ rot("x", np.broadcast_to(-lo + lo * gap - .25 * np.asarray(ly), (n,))) @ fr.T)
        b.S[:, b.hang(f"gore_{name}")] = e.get("gore", rig.HIDDEN)
    for name, *_ in rig.STRINGS:
        for q in range(3):
            j = b.hang(f"{name}_{q}")
            b.R[:, j] = np.eye(3)
    for name, *_ in rig.STRINGS:                                                                       # they hang straight down
        for q in range(3):
            j = INDEX[f"{name}_{q}"]
            b.X[:, j] = b.X[:, PARENT[j]] + np.einsum("nij,j->ni", b.R[:, PARENT[j]], OFFSET[j])
    return b.R, b.X, b.S


def _late(a, s, fps=60):
    f = np.arange(len(a)) - s * fps
    return np.interp(f, np.arange(len(a)), a) if len(a) > 1 else a


def rot_about(axis, deg):
    """Turns about an axis that changes over the frames."""
    d = np.radians(np.asarray(deg, float))[..., None, None]
    z = np.zeros(len(axis))
    x, y, w = axis.T
    K = np.stack([np.stack([z, -w, y], 1), np.stack([w, z, -x], 1), np.stack([-y, x, z], 1)], 1)
    return np.eye(3) + np.sin(d) * K + (1 - np.cos(d)) * (K @ K)


def tip(R, X, s):
    """Where the point of a scythe is."""
    i = INDEX[f"arm_{s}_blade"]
    p = TIP * [ARMS[s], 1, 1]
    return X[:, i] + np.einsum("nij,j->ni", R[:, i], p - REST[i])


def quats(R):
    from scipy.spatial.transform import Rotation
    q = Rotation.from_matrix(R.reshape(-1, 3, 3)).as_quat().reshape(R.shape[0], R.shape[1], 4)
    for k in range(1, len(q)):                                                                         # the short way round
        q[k] *= np.where((q[k] * q[k - 1]).sum(-1, keepdims=True) < 0, -1, 1)
    return q


def local(R, X, S):
    """World -> quaternions, places and sizes on the parent, as the file wants them. Sized joints have no children."""
    P = np.maximum(PARENT, 0)
    top = PARENT < 0
    Rp = np.where(top[None, :, None, None], np.eye(3), R[:, P])
    q = quats(np.swapaxes(Rp, -1, -2) @ R)
    d = np.where(top[None, :, None], X, X - X[:, P])
    return q, np.einsum("njba,njb->nja", Rp, d), S
