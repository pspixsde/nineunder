"""The Imp's skeleton, read off the sculpt. Model space is the engine's: metres, Y up, he faces +Z, his
left is +X; every joint's bind rotation is identity. The maths is Scoriath's (chr_scoriath/molten/rig.py)."""
from pathlib import Path

import numpy as np

OUT = Path(__file__).resolve().parents[4] / "build" / "imp"

SCALE = 1.80      # sculpt units -> metres
FLOOR = -0.4985   # sculpt y of the soles

_CORE = [
    ("root", None, (0.0, FLOOR, 0.0)),
    ("pelvis", "root", (0.0, 0.062, -0.052)),
    ("spine_01", "pelvis", (0.0, 0.118, -0.052)),
    ("spine_02", "spine_01", (0.0, 0.190, -0.046)),
    ("spine_03", "spine_02", (0.0, 0.265, -0.054)),
    ("neck_01", "spine_03", (0.0, 0.345, -0.040)),
    ("Head", "neck_01", (0.0, 0.396, 0.004)),
    ("jaw", "Head", (0.0, 0.390, 0.034)),
    ("drool", "jaw", (0.0, 0.322, 0.088)),      # the strings of sludge: they hang, whatever the jaw does
]
_SIDE = [
    ("clavicle", "spine_03", (0.022, 0.318, -0.022)),
    ("upperarm", "clavicle", (0.119, 0.305, -0.040)),
    ("lowerarm", "upperarm", (0.206, 0.147, -0.036)),
    ("hand", "lowerarm", (0.262, 0.016, 0.036)),
    ("thumb_01", "hand", (0.243, 0.002, 0.054)),
    ("thumb_02", "thumb_01", (0.225, -0.028, 0.066)),
    ("index_01", "hand", (0.284, -0.050, 0.080)),
    ("index_02", "index_01", (0.272, -0.086, 0.081)),
    ("middle_01", "hand", (0.285, -0.050, 0.056)),
    ("middle_02", "middle_01", (0.287, -0.084, 0.058)),
    ("ring_01", "hand", (0.279, -0.052, 0.038)),
    ("ring_02", "ring_01", (0.284, -0.084, 0.028)),
    ("thigh", "pelvis", (0.062, 0.040, -0.056)),
    ("calf", "thigh", (0.094, -0.176, 0.002)),
    ("foot", "calf", (0.119, -0.436, -0.048)),
    ("ball", "foot", (0.136, -0.484, 0.040)),
]
FINGERS = ("index", "middle", "ring")
# where a bone without a child ends, for the skin weights
TIPS = {"Head": (0.0, 0.470, 0.045), "jaw": (0.0, 0.326, 0.094), "thumb_02": (0.218, -0.075, 0.072), "index_02": (0.240, -0.128, 0.058),
        "middle_02": (0.255, -0.110, 0.034), "ring_02": (0.262, -0.088, 0.000), "ball": (0.146, -0.490, 0.090)}


def _build():
    rows = list(_CORE)
    side = {n for n, _, _ in _SIDE}
    for s, sx in (("l", 1.0), ("r", -1.0)):
        for n, p, (x, y, z) in _SIDE:
            rows.append((f"{n}_{s}", f"{p}_{s}" if p in side else p, (x * sx, y, z)))
    return rows


def metres(p):
    p = np.asarray(p, float)
    return (p - [0, FLOOR, 0]) * SCALE


ROWS = _build()
NAMES = [r[0] for r in ROWS]
INDEX = {n: i for i, n in enumerate(NAMES)}
PARENT = [INDEX[p] if p else -1 for _, p, _ in ROWS]
SCULPT = np.array([r[2] for r in ROWS])
REST = metres(SCULPT)
OFFSET = np.array([REST[i] - (REST[PARENT[i]] if PARENT[i] >= 0 else 0) for i in range(len(ROWS))])


def rest(name):
    return REST[INDEX[name]]


def bones():
    """(joint, head, tail) of every bone that carries skin, in sculpt units."""
    out = []
    follow = {"pelvis": "spine_01", "spine_01": "spine_02", "spine_02": "spine_03", "spine_03": "neck_01", "neck_01": "Head", "clavicle": "upperarm",
              "upperarm": "lowerarm", "lowerarm": "hand", "hand": "middle_01", "thumb_01": "thumb_02", "index_01": "index_02", "middle_01": "middle_02",
              "ring_01": "ring_02", "thigh": "calf", "calf": "foot", "foot": "ball"}
    for i, n in enumerate(NAMES):
        if n in ("root", "drool"):
            continue
        base, s = (n[:-2], n[-2:]) if n[-2:] in ("_l", "_r") else (n, "")
        if base in TIPS:
            tail = np.array(TIPS[base]) * [(-1 if s == "_r" else 1), 1, 1]
        else:
            k = follow[base]
            tail = SCULPT[INDEX[k + s if k + s in INDEX else k]]
        out.append((i, SCULPT[i], tail))
    return out
