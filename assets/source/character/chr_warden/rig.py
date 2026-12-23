"""The Warden's skeleton. Metres, Y up, he faces +Z, his left is +X. Every joint's bind rotation is identity,
so a joint's global rotation turns the bind shape directly.

Positions are read off references/warden-sheet-no-weapon-or-lantern.jpeg and the sculpt made from it, at
HEIGHT metres from sole to crown. The bind pose is the sheet's, but with both fists closed: the right one on
the haft, the left one on the ring of the lantern. The twin is made from the finished model in export.py.
"""
import numpy as np

import gear
import hands

HEIGHT = 3.0

_CORE = [
    ("root", None, (0, 0, 0)),
    ("pelvis", "root", (0, 1.46, -.02)),
    ("spine", "pelvis", (0, 1.60, -.03)),       # under the breastplate: all of his bending is here ...
    ("chest", "spine", (0, 1.80, -.04)),        # ... and the breastplate is one piece above it
    ("neck", "chest", (0, 2.46, -.05)),
    ("head", "neck", (0, 2.58, -.01)),
    ("jaw", "head", (0, 2.63, .06)),
]
_SIDE = [
    ("clavicle", "chest", (.12, 2.36, -.06)),
    ("pauldron", "clavicle", (.40, 2.38, -.10)),
    ("upperarm", "clavicle", (.43, 2.33, -.11)),
    ("couter", "upperarm", (.690, 1.94, -.195)),
    ("forearm", "upperarm", (.690, 1.94, -.195)),
    ("hand", "forearm", (.885, 1.585, .005)),
    ("thigh", "pelvis", (.215, 1.36, -.02)),
    ("tasset", "pelvis", (.40, 1.47, -.02)),
    ("poleyn", "thigh", (.350, .80, .035)),
    ("shin", "thigh", (.350, .80, .035)),
    ("foot", "shin", (.400, .205, -.105)),
    ("toe", "foot", (.425, .060, .125)),
]


def _bind_hand():
    p = {n: np.array(v, float) for n, _, v in _SIDE}
    y = p["forearm"] - p["hand"]
    y /= np.linalg.norm(y)
    z = np.array([0, 0, 1.0]) - y[2] * y
    z /= np.linalg.norm(z)
    return np.stack([np.cross(y, z), y, z], 1)


HAND = _bind_hand()                              # hand space -> model space, left hand
FLIP = np.diag([-1.0, 1.0, 1.0])
_wrist = np.array(dict((n, v) for n, _, v in _SIDE)["hand"])
for _n, (_p, _v) in hands.joints().items():
    _SIDE.append((_n, _p, tuple(HAND @ _v + _wrist)))
GRIP = {"l": HAND @ hands.GRIP + _wrist}         # the middle of each fist
GRIP["r"] = GRIP["l"] * [-1, 1, 1]

# the lantern's ring: its bar lies in the fist (BAR), it hangs along -RING_UP, and the lamp hangs plumb from its foot
BAR = HAND[:, 2]
RING_UP = np.array([0, 1.0, 0]) - BAR[1] * BAR
RING_UP /= np.linalg.norm(RING_UP)
RING_FRAME = np.stack([BAR, RING_UP, np.cross(BAR, RING_UP)], 1)
_x = np.array([BAR[0], 0, BAR[2]]) / np.hypot(BAR[0], BAR[2])
LAMP_FRAME = np.stack([_x, [0, 1.0, 0], np.cross(_x, [0, 1.0, 0])], 1)
LAMP_AT = GRIP["l"] - RING_UP * (2 * gear.RING_R - .010)

# ---- what hangs --------------------------------------------------------------------------------------
# The torn cloth: columns of joints, row 0 sewn to the belt. (sheet, middle x, half width, z at the belt, z at the hem, top, length)
TABARD = {"f": (.030, .235, .385, .330, 1.44, .84), "b": (-.030, .300, -.330, -.375, 1.50, .92)}
COLS, ROWS = 3, 5


def on_tabard(sheet, u, v):
    """Rest position on a sheet: u -1..1 to his left, v 0..1 down."""
    x, w, z0, z1, top, length = TABARD[sheet]
    u, v = np.broadcast_arrays(np.asarray(u, float), np.asarray(v, float))
    bow = (.055 if sheet == "f" else -.05) * (1 - u * u)      # it lies round his belly, and round his seat
    return np.stack([x + u * w * (1 - .10 * v), top - length * v, z0 + (z1 - z0) * v + bow * (1 - .5 * v)], -1)


_HANG = [("axe", "hand_r", tuple(GRIP["r"])), ("ring", "hand_l", tuple(GRIP["l"])),
         ("lantern", "ring", tuple(LAMP_AT))]
for _s in "fb":
    for _c in range(COLS):
        for _r in range(ROWS):
            _HANG.append((f"cloth_{_s}{_c}_{_r}", "pelvis" if _r == 0 else f"cloth_{_s}{_c}_{_r - 1}",
                          tuple(on_tabard(_s, -1 + 2 * _c / (COLS - 1), _r / ROWS))))
# loose chain ends: name -> the points of the line they hang along
LOOSE = {"chain_f": [(-.164, 1.450 - .133 * k, .478 - .006 * k) for k in range(5)],
         "chain_h": [(.512, 1.500, .10), (.590, 1.375, .06), (.622, 1.250, .02), (.632, 1.125, -.01), (.634, 1.000, -.03)]}
for _n, _pts in LOOSE.items():
    for _k, _p in enumerate(_pts[:-1]):
        _HANG.append((f"{_n}_{_k}", f"{_n}_{_k - 1}" if _k else "pelvis", _p))
KEY_RINGS = {"kr0": (.165, 1.378, .500), "kr1": (.255, 1.396, .478), "kr2": (.338, 1.424, .432), "krb": (.215, 1.440, -.440)}
for _n, _p in KEY_RINGS.items():
    _HANG += [(_n, "pelvis", _p), (_n + "_keys", _n, (_p[0], _p[1] - gear.KEY_RING_R, _p[2]))]


def _build():
    rows = list(_CORE)
    own = {n for n, _, _ in _SIDE}
    for s, sx in (("l", 1), ("r", -1)):
        rows += [(f"{n}_{s}", f"{p}_{s}" if p in own else p, (v[0] * sx, v[1], v[2])) for n, p, v in _SIDE]
    return rows + _HANG


_ROWS = _build()
NAMES = [r[0] for r in _ROWS]
INDEX = {n: i for i, n in enumerate(NAMES)}
PARENT = [INDEX[r[1]] if r[1] else -1 for r in _ROWS]
REST = np.array([r[2] for r in _ROWS], float)
OFFSET = np.array([REST[i] - (REST[p] if p >= 0 else 0) for i, p in enumerate(PARENT)])
assert all(p < i for i, p in enumerate(PARENT))


def rest(name):
    return REST[INDEX[name]]


# ---- rotations, vectorised over frames -----------------------------------------------------------


def rot(axis, deg):
    """(T,3,3) rotation about a fixed axis ('x','y','z') by degrees (T,)."""
    a = np.radians(np.atleast_1d(np.asarray(deg, float)))
    c, s, o, z = np.cos(a), np.sin(a), np.ones_like(a), np.zeros_like(a)
    m = {"x": [[o, z, z], [z, c, -s], [z, s, c]],
         "y": [[c, z, s], [z, o, z], [-s, z, c]],
         "z": [[c, -s, z], [s, c, z], [z, z, o]]}[axis]
    return np.moveaxis(np.array(m), -1, 0)


def about(axis, deg):
    """(T,3,3) rotation about axes (T,3) by degrees (T,)."""
    a = unit(np.asarray(axis, float))
    a = np.broadcast_to(a, (max(len(np.atleast_1d(deg)), a.shape[0] if a.ndim > 1 else 1), 3))
    t = np.radians(np.broadcast_to(deg, (len(a),)))[:, None, None]
    z = np.zeros(len(a))
    K = np.stack([np.stack([z, -a[:, 2], a[:, 1]], -1), np.stack([a[:, 2], z, -a[:, 0]], -1), np.stack([-a[:, 1], a[:, 0], z], -1)], 1)
    return np.eye(3) + np.sin(t) * K + (1 - np.cos(t)) * (K @ K)


def ypr(yaw, pitch, roll):
    """Yaw about Y (+ turns to his left), pitch about X (+ bows forward), roll about Z (+ tips to
    his right: the left shoulder rises)."""
    return rot("y", yaw) @ rot("x", pitch) @ rot("z", roll)


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


def frame(d, n):
    """Orthonormal frame (columns) from direction d and an approximate normal n."""
    d = unit(d)
    n = unit(n - (n * d).sum(-1, keepdims=True) * d)
    return np.stack([d, n, np.cross(d, n)], -1)


def arc(a, b):
    """The shortest rotation (T,3,3) that takes unit vectors a to b."""
    a, b = np.broadcast_arrays(unit(a), unit(b))
    v, c = np.cross(a, b), (a * b).sum(-1)
    z = np.zeros(len(a))
    K = np.stack([np.stack([z, -v[:, 2], v[:, 1]], -1), np.stack([v[:, 2], z, -v[:, 0]], -1), np.stack([-v[:, 1], v[:, 0], z], -1)], 1)
    return np.eye(3) + K + (K @ K) / np.maximum(1 + c, 1e-6)[:, None, None]


def to_quat(R):
    """(...,3,3) -> (...,4) xyzw."""
    R = np.asarray(R)
    m = R.reshape(-1, 3, 3)
    q = np.empty((len(m), 4))
    t = np.trace(m, axis1=1, axis2=2)
    c = np.stack([t, m[:, 0, 0], m[:, 1, 1], m[:, 2, 2]], 1).argmax(1)
    for i in range(4):
        k = c == i
        a = m[k]
        if not len(a):
            continue
        if i == 0:
            w = np.sqrt(np.maximum(1 + t[k], 1e-12)) / 2
            q[k] = np.stack([(a[:, 2, 1] - a[:, 1, 2]) / (4 * w), (a[:, 0, 2] - a[:, 2, 0]) / (4 * w), (a[:, 1, 0] - a[:, 0, 1]) / (4 * w), w], 1)
        else:
            x, y, z = [(0, 1, 2), (1, 2, 0), (2, 0, 1)][i - 1]
            r = np.sqrt(np.maximum(1 + a[:, x, x] - a[:, y, y] - a[:, z, z], 1e-12)) / 2
            o = np.empty((len(a), 4))
            o[:, x], o[:, y], o[:, z] = r, (a[:, y, x] + a[:, x, y]) / (4 * r), (a[:, z, x] + a[:, x, z]) / (4 * r)
            o[:, 3] = (a[:, z, y] - a[:, y, z]) / (4 * r)
            q[k] = o
    q /= np.linalg.norm(q, axis=1, keepdims=True)
    return q.reshape(R.shape[:-2] + (4,))


def from_quat(q):
    x, y, z, w = np.moveaxis(np.asarray(q), -1, 0)
    return np.moveaxis(np.array([
        [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
        [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
        [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]), (0, 1), (-2, -1))


def slerp(Ra, Rb, w):
    """Rotation w (a number, or (T,)) of the way from Ra to Rb."""
    qa, qb = np.broadcast_arrays(to_quat(Ra), to_quat(Rb))
    w = np.broadcast_to(np.asarray(w, float), qa.shape[:-1])[..., None]
    d = (qa * qb).sum(-1, keepdims=True)
    qb = np.where(d < 0, -qb, qb)
    th = np.arccos(np.clip(np.abs(d), 0, 1))
    s = np.sin(th)
    small = s < 1e-5
    s = np.where(small, 1, s)
    q = qa * np.where(small, 1 - w, np.sin((1 - w) * th) / s) + qb * np.where(small, w, np.sin(w * th) / s)
    return from_quat(q / np.linalg.norm(q, axis=-1, keepdims=True))
