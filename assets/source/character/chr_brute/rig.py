"""The Brute's skeleton, read off the sculpt. Model space is the engine's: metres, Y up, he faces +Z, his left is
+X; every joint's bind rotation is identity. Sides: l, r, and t for the third arm, grafted to his ribs on the left.
The maths is Scoriath's (chr_scoriath/molten/rig.py)."""
from pathlib import Path

import numpy as np

OUT = Path(__file__).resolve().parents[4] / "build" / "brute"

SCALE = 2.65      # sculpt units -> metres
FLOOR = -0.497    # sculpt y of the soles

FINGERS = ("index", "middle", "ring", "pinky")


def _hand(s):
    """Where the bones of a hand begin, and its fingertips: {finger: four points}. Three joints to a finger; a thumb's first
    is at the root of it. The fingers bend round Z, inwards."""
    sx = -1 if s == "r" else 1
    if s == "t":                                      # the graft: narrow, long and thin
        c, u, pitch = np.array([.2265, -.103, .045]), np.array([-.30, 0, .954]), .0166
        size, thumb = .84, [(.2000, -.066, .058), (.1860, -.088, .0700), (.1755, -.107, .0745), (.1690, -.1255, .0725)]
    else:
        c, u, pitch = np.array([.3440 if s == "l" else .3400, -.086, .0160 if s == "l" else .0290]), np.array([-.10, 0, .995]), .0236
        size, thumb = 1.0, [(.3020, -.052, .048), (.2820, -.076, .0660), (.2690, -.101, .0710), (.2600, -.1270, .0680)]
        thumb = [(x - (0 if s == "l" else .004), y, z + (0 if s == "l" else .012)) for x, y, z in thumb]
    out = {"thumb": np.array(thumb) * [sx, 1, 1]}
    for i, (f, scale, low) in enumerate(zip(FINGERS, (.93, 1.0, .95, .77), (.002, -.002, .001, .008))):
        p = [c + u * pitch * (1.5 - i) + [0, low * size, 0]]
        for bone, bend in ((.0425, 5), (.0290, 17), (.0225, 27)):
            splay = np.radians((1.5 - i) * 3.2)
            b = np.radians(bend)
            p.append(p[-1] + bone * scale * size * 1.04 * np.array([-np.sin(b), -np.cos(b) * np.cos(splay), np.cos(b) * np.sin(splay)]))
        out[f] = np.array(p) * [sx, 1, 1]
    return out


_DIGITS = {s: _hand(s) for s in "lrt"}


def _fingers(s):
    return [(f"{f}_0{k + 1}", f"{f}_0{k}" if k else "hand", tuple(p[k])) for f, p in _DIGITS[s].items() for k in range(3)]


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
# a shoulder and a hip turn half as far as the limb that hangs from them, and carry the skin over the joint
_L = [
    ("clavicle", "spine_03", (0.035, 0.300, 0.015)),
    ("shoulder", "clavicle", (0.172, 0.285, -0.008)),
    ("upperarm", "clavicle", (0.172, 0.285, -0.008)),
    ("lowerarm", "upperarm", (0.262, 0.097, -0.004)),
    ("hand", "lowerarm", (0.316, -0.028, 0.028)),
    *_fingers("l"),
]
_R = [
    ("clavicle", "spine_03", (-0.035, 0.300, 0.015)),
    ("shoulder", "clavicle", (-0.172, 0.285, -0.008)),
    ("upperarm", "clavicle", (-0.172, 0.285, -0.008)),
    ("lowerarm", "upperarm", (-0.257, 0.100, 0.008)),
    ("hand", "lowerarm", (-0.308, -0.028, 0.038)),
    *_fingers("r"),
    ("coffin", "hand", (-0.303, -0.105, 0.030)),     # the bar in his fist; the coffin hangs from here
]
_T = [
    ("shoulder", "spine_02", (0.130, 0.142, 0.012)),
    ("upperarm", "spine_02", (0.130, 0.142, 0.012)),
    ("lowerarm", "upperarm", (0.172, 0.052, 0.046)),
    ("hand", "lowerarm", (0.208, -0.042, 0.046)),
    *_fingers("t"),
]
_LEG = [
    ("hip", "pelvis", (0.085, -0.035, -0.022)),
    ("thigh", "pelvis", (0.085, -0.035, -0.022)),
    ("calf", "thigh", (0.099, -0.228, -0.024)),
    ("foot", "calf", (0.129, -0.437, -0.086)),
    ("ball", "foot", (0.156, -0.480, 0.000)),
]
# the skirt: front and back sheets of three, a flap of two at either hip
SHEETS = {"f": [(0, -.020, .088), (0, -.105, .100), (0, -.190, .104)], "b": [(0, -.020, -.100), (0, -.105, -.112), (0, -.190, -.112)],
          "l": [(.128, -.020, -.010), (.142, -.085, -.008)], "r": [(-.128, -.020, -.010), (-.142, -.085, -.008)]}
# where a bone without a child ends, for the skin weights
TIPS = {
    "Head": (0.0, 0.480, 0.020), "jaw": (0.0, 0.325, 0.095),
    **{f"{f}_03_{s}": tuple(p[3]) for s in "lrt" for f, p in _DIGITS[s].items()},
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
              **{f"{f}_0{k}": f"{f}_0{k + 1}" for f in ("thumb", *FINGERS) for k in (1, 2)}}
    half = {"shoulder": ("upperarm", .36), "hip": ("thigh", .30)}
    out = []
    for i, n in enumerate(NAMES):
        if n in ("root", "coffin") or n.startswith("skirt"):
            continue
        base, s = (n[:-2], n[-2:]) if n[-2:] in ("_l", "_r", "_t") else (n, "")
        if n in TIPS:
            tail = np.array(TIPS[n], float)
        else:
            k = follow[half[base][0] if base in half else base]
            tail = SCULPT[INDEX[k + s if k + s in INDEX else k]]
        head = SCULPT[i]
        for b, (limb, share) in half.items():                # they share the bone
            if base == b:
                tail = head + (tail - head) * share
            elif base == limb:
                head = head + (tail - head) * share
        out.append((i, head, tail))
    return out
