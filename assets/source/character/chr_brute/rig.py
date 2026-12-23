"""The Brute's skeleton, read off the sculpt. Model space is the engine's: metres, Y up, he faces +Z, his left is
+X; every joint's bind rotation is identity. Sides: l, r, and t for the third arm, grafted to his ribs on the left.
The maths is Scoriath's (chr_scoriath/molten/rig.py)."""
from pathlib import Path

import numpy as np

OUT = Path(__file__).resolve().parents[4] / "build" / "brute"

SCALE = 2.65      # sculpt units -> metres
FLOOR = -0.497    # sculpt y of the soles

_CORE = [
    ("root", None, (0.0, FLOOR, 0.0)),
    ("pelvis", "root", (0.0, -0.005, -0.030)),
    ("spine_01", "pelvis", (0.0, 0.055, -0.035)),
    ("spine_02", "spine_01", (0.0, 0.130, -0.040)),
    ("spine_03", "spine_02", (0.0, 0.215, -0.045)),
    ("neck_01", "spine_03", (0.0, 0.330, -0.030)),
    ("Head", "neck_01", (0.0, 0.380, 0.000)),
    ("jaw", "Head", (0.0, 0.372, 0.040)),
]
_L = [
    ("clavicle", "spine_03", (0.035, 0.300, 0.015)),
    ("upperarm", "clavicle", (0.172, 0.285, -0.008)),
    ("lowerarm", "upperarm", (0.262, 0.097, -0.004)),
    ("hand", "lowerarm", (0.316, -0.028, 0.028)),
    ("thumb_01", "hand", (0.285, -0.055, 0.050)), ("thumb_02", "thumb_01", (0.267, -0.090, 0.056)),
    ("index_01", "hand", (0.334, -0.085, 0.049)), ("index_02", "index_01", (0.321, -0.130, 0.050)),
    ("middle_01", "hand", (0.345, -0.085, 0.027)), ("middle_02", "middle_01", (0.347, -0.140, 0.027)),
    ("ring_01", "hand", (0.350, -0.085, 0.004)), ("ring_02", "ring_01", (0.355, -0.138, -0.006)),
    ("pinky_01", "hand", (0.343, -0.085, -0.017)), ("pinky_02", "pinky_01", (0.344, -0.127, -0.033)),
]
_R = [
    ("clavicle", "spine_03", (-0.035, 0.300, 0.015)),
    ("upperarm", "clavicle", (-0.172, 0.285, -0.008)),
    ("lowerarm", "upperarm", (-0.257, 0.100, 0.008)),
    ("hand", "lowerarm", (-0.308, -0.028, 0.038)),
    ("thumb_01", "hand", (-0.281, -0.052, 0.060)), ("thumb_02", "thumb_01", (-0.262, -0.089, 0.063)),
    ("index_01", "hand", (-0.325, -0.085, 0.062)), ("index_02", "index_01", (-0.313, -0.133, 0.060)),
    ("middle_01", "hand", (-0.338, -0.085, 0.043)), ("middle_02", "middle_01", (-0.337, -0.140, 0.041)),
    ("ring_01", "hand", (-0.345, -0.085, 0.018)), ("ring_02", "ring_01", (-0.351, -0.142, 0.009)),
    ("pinky_01", "hand", (-0.343, -0.085, -0.006)), ("pinky_02", "pinky_01", (-0.345, -0.128, -0.021)),
    ("coffin", "hand", (-0.303, -0.105, 0.030)),     # the bar in his fist; the coffin hangs from here
]
_T = [
    ("upperarm", "spine_02", (0.130, 0.142, 0.012)),
    ("lowerarm", "upperarm", (0.172, 0.052, 0.046)),
    ("hand", "lowerarm", (0.208, -0.042, 0.046)),
    ("thumb_01", "hand", (0.194, -0.075, 0.045)), ("thumb_02", "thumb_01", (0.180, -0.098, 0.042)),
    ("index_01", "hand", (0.213, -0.105, 0.069)), ("index_02", "index_01", (0.203, -0.137, 0.078)),
    ("middle_01", "hand", (0.227, -0.105, 0.059)), ("middle_02", "middle_01", (0.228, -0.142, 0.059)),
    ("ring_01", "hand", (0.235, -0.105, 0.036)), ("ring_02", "ring_01", (0.233, -0.138, 0.032)),
    ("pinky_01", "hand", (0.230, -0.105, 0.019)), ("pinky_02", "pinky_01", (0.215, -0.138, 0.013)),
]
_LEG = [
    ("thigh", "pelvis", (0.085, -0.035, -0.022)),
    ("calf", "thigh", (0.099, -0.228, -0.024)),
    ("foot", "calf", (0.129, -0.437, -0.086)),
    ("ball", "foot", (0.156, -0.480, 0.000)),
]
# the skirt: front and back sheets of three, a flap of two at either hip
SHEETS = {"f": [(0, -.020, .088), (0, -.105, .100), (0, -.190, .104)], "b": [(0, -.020, -.100), (0, -.105, -.112), (0, -.190, -.112)],
          "l": [(.128, -.020, -.010), (.142, -.085, -.008)], "r": [(-.128, -.020, -.010), (-.142, -.085, -.008)]}
FINGERS = ("index", "middle", "ring", "pinky")
# where a bone without a child ends, for the skin weights
TIPS = {
    "Head": (0.0, 0.480, 0.020), "jaw": (0.0, 0.325, 0.095),
    "thumb_02_l": (.262, -.127, .053), "index_02_l": (.297, -.175, .036), "middle_02_l": (.326, -.193, .007), "ring_02_l": (.337, -.183, -.029), "pinky_02_l": (.326, -.156, -.050),
    "thumb_02_r": (-.257, -.125, .061), "index_02_r": (-.289, -.175, .045), "middle_02_r": (-.321, -.193, .018), "ring_02_r": (-.335, -.188, -.017), "pinky_02_r": (-.326, -.162, -.042),
    "thumb_02_t": (.173, -.122, .039), "index_02_t": (.196, -.172, .070), "middle_02_t": (.209, -.190, .044), "ring_02_t": (.211, -.163, .025), "pinky_02_t": (.198, -.172, .021),
    "ball_l": (.172, -.488, .045), "ball_r": (-.172, -.488, .045)}


def _build():
    rows = list(_CORE)
    for s, limb in (("l", _L), ("r", _R), ("t", _T)):
        own = {n for n, _, _ in limb}
        rows += [(f"{n}_{s}", f"{p}_{s}" if p in own else p, at) for n, p, at in limb]
    for s, sx in (("l", 1), ("r", -1)):
        own = {n for n, _, _ in _LEG}
        rows += [(f"{n}_{s}", f"{p}_{s}" if p in own else p, (x * sx, y, z)) for n, p, (x, y, z) in _LEG]
    for s, line in SHEETS.items():
        rows += [(f"skirt_{s}{k + 1}", f"skirt_{s}{k}" if k else "pelvis", at) for k, at in enumerate(line)]
    return [("coffin", *r[1:]) if r[0] == "coffin_r" else r for r in rows]


def metres(p):
    p = np.asarray(p, float)
    return (p - [0, FLOOR, 0]) * SCALE


ROWS = _build()
NAMES = [r[0] for r in ROWS]
INDEX = {n: i for i, n in enumerate(NAMES)}
PARENT = [INDEX[p] if p else -1 for _, p, _ in ROWS]
SCULPT = np.array([r[2] for r in ROWS], float)
REST = metres(SCULPT)
OFFSET = np.array([REST[i] - (REST[PARENT[i]] if PARENT[i] >= 0 else 0) for i in range(len(ROWS))])


def rest(name):
    return REST[INDEX[name]]


def bones():
    """(joint, head, tail) of every bone that carries skin, in sculpt units."""
    follow = {"pelvis": "spine_01", "spine_01": "spine_02", "spine_02": "spine_03", "spine_03": "neck_01", "neck_01": "Head", "clavicle": "upperarm",
              "upperarm": "lowerarm", "lowerarm": "hand", "hand": "middle_01", "thigh": "calf", "calf": "foot", "foot": "ball",
              **{f"{f}_01": f"{f}_02" for f in ("thumb", *FINGERS)}}
    out = []
    for i, n in enumerate(NAMES):
        if n in ("root", "coffin") or n.startswith("skirt"):
            continue
        base, s = (n[:-2], n[-2:]) if n[-2:] in ("_l", "_r", "_t") else (n, "")
        if n in TIPS:
            tail = np.array(TIPS[n], float)
        else:
            k = follow[base]
            tail = SCULPT[INDEX[k + s if k + s in INDEX else k]]
        out.append((i, SCULPT[i], tail))
    return out
