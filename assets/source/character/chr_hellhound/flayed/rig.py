"""The Hellhound's skeleton. Every joint's bind rotation is identity, so a joint's global rotation turns the
bind shape directly.

Model space is the engine's: metres, Y up, it faces +Z, its left is +X. Joints are read off the straightened
sculpt (nose toward -x, up +y, its left +z; one unit nose to tail) and scaled by SCALE. The legs are
measured one by one: it is not symmetrical, and was never meant to be.
"""
import numpy as np

SCALE = 1.97      # sculpt units -> metres: 1.2 m at the shoulder
FLOOR = -0.352    # sculpt y of the soles
HEAD_SCALE = 0.325                     # head sculpt -> body sculpt
HEAD_AT = np.array([-.383, .212, 0.0])  # where the head sculpt's origin lies

_CORE = [
    ("root", None, (0, FLOOR, 0)),
    ("pelvis", "root", (.215, .185, 0)),
    ("spine_1", "pelvis", (.130, .195, 0)),
    ("spine_2", "spine_1", (.045, .195, 0)),
    ("spine_3", "spine_2", (-.040, .200, 0)),
    ("chest", "spine_3", (-.115, .195, 0)),
    ("neck_1", "chest", (-.205, .225, 0)),
    ("neck_2", "neck_1", (-.255, .255, 0)),
    ("head", "neck_2", (-.305, .280, 0)),
    ("jaw", "head", tuple(HEAD_AT + HEAD_SCALE * np.array([.20, .10, 0]))),
    ("tail_1", "pelvis", (.322, .168, 0)),
    ("tail_2", "tail_1", (.384, .152, 0)),
    ("tail_3", "tail_2", (.440, .122, 0)),
    ("tail_4", "tail_3", (.494, .085, 0)),
    ("tail_5", "tail_4", (.548, .050, 0)),
    ("tail_6", "tail_5", (.604, .024, 0)),
]
TAIL_TIP = (.680, .004, 0)
_LEGS = {
    "l": {"scapula": (-.125, .205, .055), "upper": (-.195, .100, .085), "lower": (-.125, -.030, .100),
          "paw": (-.135, -.255, .109), "toe": (-.185, -.335, .135),
          "thigh": (.255, .135, .062), "shin": (.225, -.045, .115), "hock": (.362, -.185, .143), "htoe": (.305, -.335, .187)},
    "r": {"scapula": (-.130, .205, .055), "upper": (-.205, .100, .085), "lower": (-.148, -.030, .115),
          "paw": (-.158, -.255, .123), "toe": (-.210, -.335, .140),
          "thigh": (.250, .135, .062), "shin": (.222, -.045, .105), "hock": (.352, -.185, .117), "htoe": (.295, -.335, .153)},
}


def metres(p):
    """Sculpt space -> the engine's."""
    p = np.asarray(p, float)
    return np.stack([p[..., 2], p[..., 1] - FLOOR, -p[..., 0]], -1) * SCALE


def _build():
    rows = list(_CORE)
    for s, sx in (("l", 1.0), ("r", -1.0)):
        g = {k: (x, y, z * sx) for k, (x, y, z) in _LEGS[s].items()}
        rows += [(f"front_scapula_{s}", "chest", g["scapula"]), (f"front_upper_{s}", f"front_scapula_{s}", g["upper"]),
                 (f"front_lower_{s}", f"front_upper_{s}", g["lower"]), (f"front_paw_{s}", f"front_lower_{s}", g["paw"]),
                 (f"front_toe_{s}", f"front_paw_{s}", g["toe"]),
                 (f"hind_thigh_{s}", "pelvis", g["thigh"]), (f"hind_shin_{s}", f"hind_thigh_{s}", g["shin"]),
                 (f"hind_hock_{s}", f"hind_shin_{s}", g["hock"]), (f"hind_toe_{s}", f"hind_hock_{s}", g["htoe"])]
    return rows


_ROWS = _build()
NAMES = [r[0] for r in _ROWS]
INDEX = {n: i for i, n in enumerate(NAMES)}
PARENT = [INDEX[r[1]] if r[1] else -1 for r in _ROWS]
SCULPT = np.array([r[2] for r in _ROWS], float)
REST = metres(SCULPT)
OFFSET = np.array([REST[i] - (REST[p] if p >= 0 else 0) for i, p in enumerate(PARENT)])


def rest(name):
    return REST[INDEX[name]]


HOME = {f"{a[0]}{s}": rest(f"{a}_toe_{s}") for a in ("front", "hind") for s in "lr"}
# standing square: the same place left and right, or it would limp
for _a in "fh":
    _z = (HOME[_a + "l"][2] + HOME[_a + "r"][2]) / 2
    HOME[_a + "l"], HOME[_a + "r"] = (HOME[_a + _s] * [1, 1, 0] + [0, 0, _z] for _s in "lr")


# ---- rotations, vectorised over frames -----------------------------------------------------------


def rot(axis, deg):
    """(T,3,3) rotation about a fixed axis ('x','y','z') by degrees (T,)."""
    a = np.radians(np.atleast_1d(np.asarray(deg, float)))
    c, s, o, z = np.cos(a), np.sin(a), np.ones_like(a), np.zeros_like(a)
    m = {"x": [[o, z, z], [z, c, -s], [z, s, c]],
         "y": [[c, z, s], [z, o, z], [-s, z, c]],
         "z": [[c, -s, z], [s, c, z], [z, z, o]]}[axis]
    return np.moveaxis(np.array(m), -1, 0)


def ypr(yaw, pitch, roll):
    """Yaw about Y (+ turns to its left), pitch about X (+ bows forward), roll about Z (+ tips to
    its right: the left shoulder rises)."""
    return rot("y", yaw) @ rot("x", pitch) @ rot("z", roll)


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


def frame(d, n):
    """Orthonormal frame (columns) from direction d and an approximate normal n."""
    d = unit(d)
    n = unit(n - (n * d).sum(-1, keepdims=True) * d)
    return np.stack([d, n, np.cross(d, n)], -1)


def to_quat(R):
    """(...,3,3) -> (...,4) xyzw."""
    R = np.asarray(R)
    m = R.reshape(-1, 3, 3)
    q = np.empty((len(m), 4))
    t = np.trace(m, axis1=1, axis2=2)
    K = np.stack([t, m[:, 0, 0], m[:, 1, 1], m[:, 2, 2]], 1)
    c = K.argmax(1)
    for i in range(4):
        k = c == i
        a = m[k]
        if not len(a):
            continue
        if i == 0:
            w = np.sqrt(np.maximum(1 + t[k], 1e-12)) / 2
            q[k] = np.stack([(a[:, 2, 1] - a[:, 1, 2]) / (4 * w), (a[:, 0, 2] - a[:, 2, 0]) / (4 * w),
                             (a[:, 1, 0] - a[:, 0, 1]) / (4 * w), w], 1)
        else:
            x, y, z = [(0, 1, 2), (1, 2, 0), (2, 0, 1)][i - 1]
            r = np.sqrt(np.maximum(1 + a[:, x, x] - a[:, y, y] - a[:, z, z], 1e-12)) / 2
            o = np.empty((len(a), 4))
            o[:, x] = r
            o[:, y] = (a[:, y, x] + a[:, x, y]) / (4 * r)
            o[:, z] = (a[:, z, x] + a[:, x, z]) / (4 * r)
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
    """Rotation `w` (T,1) of the way from Ra to Rb."""
    qa, qb = to_quat(Ra), to_quat(Rb)
    d = (qa * qb).sum(-1, keepdims=True)
    qb = np.where(d < 0, -qb, qb)
    th = np.arccos(np.clip(np.abs(d), 0, 1))
    s = np.sin(th)
    small = s < 1e-5
    s = np.where(small, 1, s)
    q = qa * np.where(small, 1 - w, np.sin((1 - w) * th) / s) + qb * np.where(small, w, np.sin(w * th) / s)
    return from_quat(q / np.linalg.norm(q, axis=-1, keepdims=True))
