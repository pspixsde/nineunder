"""Velmora's joints in the bind pose (metres, y up, she faces +z, her left is +x).

No joint is turned in the bind pose: a joint is a point. The first one never moves, it is the wall. Joints whose names
start with sac_, swell_, eye_, gore_ are ends of their branch and may also be scaled.
"""
import numpy as np

import shape
from shape import unit

NAMES, PARENT, REST = [], [], []
INDEX = {}


def joint(name, parent, at):
    INDEX[name] = len(NAMES)
    NAMES.append(name)
    PARENT.append(-1 if parent is None else INDEX[parent])
    REST.append(np.asarray(at, float))
    return name


def limb_frame(kind, side):
    """Rotation (with the mirror) and place that take a limb as drawn flat to where it grows out of her."""
    at, yaw, size = shape.LIMBS[kind]
    c, s = np.cos(np.radians(yaw)), np.sin(np.radians(yaw))
    return np.diag([side, 1.0, 1.0]) @ np.array([[c, 0, -s], [0, 1, 0], [s, 0, c]]) * size, np.array(at) * [side, 1, 1]


def eye_frame(i):
    """Columns: across, up, gaze, of eye i; its middle; its radius."""
    _, c, r, g, _ = shape.EYES[i]
    g = unit(g)
    up = unit(np.array([0, 1, 0]) - g * g[1])
    return np.stack([np.cross(up, g), up, g], 1), np.array(c, float), r


joint("root", None, (0, 0, 0))
joint("abdomen", "root", (0, 9.2, .6))
joint("hip", "abdomen", (0, 7.9, 3.3))
joint("thorax", "hip", (0, 8.4, 4.9))
joint("collar", "thorax", (0, 10.4, 6.6))
joint("neck1", "thorax", (0, 9.6, 7.3))
joint("neck2", "neck1", (0, 10.2, 8.5))
joint("head", "neck2", (0, 10.5, 9.7))
joint("jaw", "head", (0, 9.35, 9.85))
joint("mand_l", "head", (.62, 9.32, 10.60))
joint("mand_r", "head", (-.62, 9.32, 10.60))
for k in range(shape.BEATING):
    joint(f"sac_{k:02d}", "abdomen", shape.SACS[k][0])
joint("swell_belly", "abdomen", (0, 5.7, 3.4))
joint("swell_l", "thorax", (1.7, 8.0, 6.2))
joint("swell_r", "thorax", (-1.7, 8.0, 6.2))
EYE_HOST = {"ches": "thorax", "head": "head", "back": "abdomen", "flan": "abdomen"}
for _n, _c, *_ in shape.EYES:
    for _k in ("eye", "lidu", "lidl", "gore"):
        joint(f"{_k}_{_n}", EYE_HOST[_n[:4]], _c)

LEGS = {"fl": ("front", 1), "fr": ("front", -1), "rl": ("rear", 1), "rr": ("rear", -1)}
ARMS = {"l": 1, "r": -1}
_L, _A = ({k: np.array([*v, 0.0]) for k, v in d.items()} for d in (shape.LEG, shape.ARM))
_F = _L["a"] + (_L["f"] - _L["a"]) * .66


def toe_line(k):
    """Root of toe k and of its claw, and the claw's tip, as drawn flat."""
    a, s = np.radians(shape.TOES[k][0]), shape.TOES[k][1]
    u = np.array([np.cos(a), 0, np.sin(a)])
    root = _F + u * .16 - [0, .10, 0]
    k1 = _F + u * .72 * s - [0, .18, 0]
    k2 = k1 + u * .22 * s - [0, .02, 0]
    tip = k2 + u * .88 * s
    return root, k1, np.array([tip[0], -7.80, tip[2]])


for _n, (_k, _s) in LEGS.items():
    R, t = limb_frame(_k, _s)
    up = joint(f"leg_{_n}_coxa", "thorax" if _k == "front" else "hip", R @ _L["s"] + t)
    for _j, _p in (("femur", "e"), ("shin", "k"), ("foot", "a")):
        up = joint(f"leg_{_n}_{_j}", up, R @ _L[_p] + t)
    for _q in range(3):
        a, b, _ = toe_line(_q)
        joint(f"leg_{_n}_toe{_q}", up, R @ a + t)
        joint(f"leg_{_n}_claw{_q}", f"leg_{_n}_toe{_q}", R @ b + t)
for _n, _s in ARMS.items():
    R, t = limb_frame("arm", _s)
    up = joint(f"arm_{_n}_upper", "thorax", R @ _A["s"] + t)
    for _j, _p in (("fore", "l"), ("blade", "w")):
        up = joint(f"arm_{_n}_{_j}", up, R @ _A[_p] + t)
    joint(f"arm_{_n}_small", f"arm_{_n}_fore", R @ (_A["w"] + [.05, -.34, 0]) + t)

# strings of spit and bile: where they hang from, on which joint, how long, how thick (1 as drawn)
STRINGS = [("spit0", "jaw", (.27, 8.24, 11.98), 1.15, 1.0), ("spit1", "jaw", (-.27, 8.24, 11.98), .75, .85), ("spit2", "head", (.36, 9.12, 11.80), .95, .7), ("spit3", "mand_r", (-.55, 7.98, 12.66), .85, .8),
           ("bile0", "thorax", (1.55, 5.23, 8.55), 1.30, 1.5), ("bile1", "thorax", (-1.45, 5.24, 8.60), .80, 1.3), ("bile2", "thorax", (2.12, 5.66, 8.22), 1.0, 1.2)]
for _n, _p, _at, _len, _ in STRINGS:
    up = _p
    for _q in range(3):
        up = joint(f"{_n}_{_q}", up, np.array(_at) - [0, _len * _q / 3, 0])

REST = np.array(REST)
PARENT = np.array(PARENT)
OFFSET = np.where(PARENT[:, None] < 0, REST, REST - REST[np.maximum(PARENT, 0)])
SCALED = [i for i, n in enumerate(NAMES) if n.startswith(("sac_", "swell_", "eye_", "gore_"))]
HIDDEN = .02                        # the size of what is not there: a wound that is not open yet, an eye that is gone


def rot(axis, deg):
    """Turns about x, y, z or a vector; deg may be an array."""
    a = np.asarray({"x": (1, 0, 0), "y": (0, 1, 0), "z": (0, 0, 1)}[axis] if isinstance(axis, str) else axis, float)
    a = unit(a)
    d = np.radians(np.asarray(deg, float))[..., None, None]
    K = np.array([[0, -a[2], a[1]], [a[2], 0, -a[0]], [-a[1], a[0], 0]])
    return np.eye(3) + np.sin(d) * K + (1 - np.cos(d)) * (K @ K)


assert len(NAMES) < 256
if __name__ == "__main__":
    print(len(NAMES), "joints")
