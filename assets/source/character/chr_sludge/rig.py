"""The walking sludge's skeleton. Metres, Y up, it faces +Z, its left is +X. Every joint's bind rotation is
identity, so a joint's global rotation turns the bind shape directly.

Read off the sheet for Arena II (docs/PROMPTS.md, prompt 6): 2.0 m high, 2.5 m wide. Four legs carry it, on a floor,
a wall or a ceiling; its left shoulder has a thin arm with four claws, its right one the tentacle with the club.
"""
import numpy as np


def unit(v):
    v = np.asarray(v, float)
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


_CORE = [
    ("root", None, (0, 0, 0)),
    ("pelvis", "root", (0, .74, -.56)),
    ("spine_1", "pelvis", (0, .90, -.28)),
    ("spine_2", "spine_1", (0, 1.06, .00)),
    ("chest", "spine_2", (0, 1.24, .20)),
    ("head", "chest", (-.03, 1.52, .16)),       # the brow and the upper teeth
    ("jaw", "chest", (-.03, 1.24, .30)),        # the lower lip and its teeth
    ("belly", "spine_1", (0, .58, .02)),        # these three only wobble
    ("rump", "pelvis", (0, .78, -.78)),
    ("hump", "chest", (.02, 1.66, -.14)),
]
_FRONT = {"hip": (.36, .72, .22), "knee": (.64, .57, .46), "foot": (.73, .17, .52)}
_HIND = {"hip": (.34, .66, -.58), "knee": (.74, .54, -.44), "foot": (.86, .17, -.78)}
SOLE = .045                                     # the middle of a pad's thickness
# toes: degrees from straight ahead towards its outside, and length from under the ankle to the root of the claw
TOES = {"f": ((-34, .35), (6, .43), (46, .42), (90, .34)), "h": ((38, .33), (84, .41), (126, .43), (164, .36))}

TENTACLE_PATH = np.array([(-.47, 1.36, .12), (-.70, 1.38, .17), (-.93, 1.24, .24), (-1.07, 1.00, .31), (-1.11, .74, .37),
                          (-1.13, .50, .46), (-1.20, .33, .62), (-1.31, .26, .80)])
TENTACLE_JOINTS = 14                            # and one more for the club at the end
_ARM = [("arm_shoulder", "chest", (.42, 1.36, .10)), ("arm_upper", "arm_shoulder", (.62, 1.35, .13)), ("arm_lower", "arm_upper", (.98, .97, .19)),
        ("arm_hand", "arm_lower", (1.18, .60, .40))]
# fingers: where each leaves the palm, its knuckle and its tip
FINGERS = [((1.13, .515, .490), (1.09, .385, .610), (1.07, .235, .650)), ((1.18, .500, .495), (1.19, .355, .630), (1.18, .185, .670)),
           ((1.225, .505, .475), (1.29, .365, .585), (1.31, .195, .610)), ((1.25, .540, .430), (1.37, .425, .480), (1.42, .275, .485))]

# hanging slime: name, joint it hangs from, where, length, thickness, kind. `rope` runs from its belly down to whatever it
# stands on, `drip` hangs from it, `under` lies hidden in its back until that is the lowest part of it.
SLIME = [
    ("rope_1", "belly", (.13, .33, .20), .30, .021, "rope"), ("rope_2", "belly", (-.20, .33, .27), .30, .016, "rope"),
    ("rope_3", "belly", (.29, .37, -.04), .34, .017, "rope"), ("rope_4", "belly", (-.06, .31, -.20), .28, .020, "rope"),
    ("rope_5", "belly", (-.27, .37, -.08), .33, .013, "rope"),
    ("drip_1", "arm_upper", (.80, 1.09, .14), .40, .016, "drip"), ("drip_2", "arm_lower", (1.04, .79, .27), .27, .012, "drip"),
    ("drip_3", "tent_2", (-.80, 1.25, .20), .34, .015, "drip"), ("drip_4", "jaw", (.09, 1.07, .66), .24, .013, "drip"),
    ("drip_5", "jaw", (-.13, 1.08, .68), .17, .010, "drip"), ("drip_6", "chest", (.36, .87, .36), .30, .013, "drip"),
    ("drip_7", "rump", (-.24, .52, -.80), .26, .014, "drip"),
    ("under_1", "head", (.04, 1.93, .32), .46, .019, "under"), ("under_2", "hump", (-.26, 1.72, -.06), .34, .015, "under"),
    ("under_3", "hump", (.32, 1.70, -.06), .40, .016, "under"), ("under_4", "spine_1", (.04, 1.34, -.46), .28, .014, "under"),
]


def curve(points, n, smooth=24):
    """n points evenly along a Catmull-Rom curve through `points`."""
    p = np.asarray(points, float)
    q = np.vstack([2 * p[0] - p[1], p, 2 * p[-1] - p[-2]])
    t = np.linspace(0, 1, smooth, endpoint=False)[:, None]
    fine = [.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t**2 + (3 * b - a - 3 * c + d) * t**3)
            for a, b, c, d in zip(q[:-3], q[1:-2], q[2:-1], q[3:])]
    fine = np.vstack([*fine, p[-1:]])
    s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(fine, axis=0), axis=1))]
    return np.stack([np.interp(np.linspace(0, s[-1], n), s, fine[:, k]) for k in range(3)], 1)


def toe(kind, i, sx, r):
    """A point r metres out along a toe, seen from under the ankle; on the ground."""
    ankle = np.array((_FRONT if kind == "f" else _HIND)["foot"])
    a = np.radians(TOES[kind][i][0])
    return np.array([(ankle[0] + np.sin(a) * r) * sx, SOLE, ankle[2] + np.cos(a) * r])


def _build():
    rows = list(_CORE)
    for kind, g in (("f", _FRONT), ("h", _HIND)):
        for s, sx in (("l", 1.0), ("r", -1.0)):
            at = {k: (v[0] * sx, v[1], v[2]) for k, v in g.items()}
            n = lambda k: f"{kind}{s}_{k}"  # noqa: E731, B023
            rows += [(n("hip"), "spine_2" if kind == "f" else "pelvis", at["hip"]), (n("knee"), n("hip"), at["knee"]), (n("foot"), n("knee"), at["foot"])]
            rows += [(n(f"toe_{i + 1}"), n("foot"), tuple(toe(kind, i, sx, .11))) for i in range(4)]
    t = curve(TENTACLE_PATH, TENTACLE_JOINTS + 1)
    for i in range(TENTACLE_JOINTS):
        rows.append((f"tent_{i}", f"tent_{i - 1}" if i else "chest", tuple(t[i])))
    rows.append(("club", f"tent_{TENTACLE_JOINTS - 1}", tuple(t[-1])))
    rows += _ARM
    for i, (a, b, _) in enumerate(FINGERS):
        rows += [(f"finger_{i + 1}", "arm_hand", a), (f"finger_{i + 1}_tip", f"finger_{i + 1}", b)]
    for name, parent, at, length, _, kind in SLIME:
        way = np.array([0, 1.0, 0]) if kind == "under" else np.array([0, -1.0, 0])
        rows += [(f"{name}_a", parent, at), (f"{name}_b", f"{name}_a", tuple(np.array(at) + way * length * .42))]
    return rows


_ROWS = _build()
NAMES = [r[0] for r in _ROWS]
INDEX = {n: i for i, n in enumerate(NAMES)}
PARENT = [INDEX[r[1]] if r[1] else -1 for r in _ROWS]
REST = np.array([r[2] for r in _ROWS], float)
OFFSET = np.array([REST[i] - (REST[p] if p >= 0 else 0) for i, p in enumerate(PARENT)])
LEGS = ("fl", "fr", "hl", "hr")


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


def ypr(yaw, pitch, roll):
    """Yaw about Y (+ turns to its left), pitch about X (+ bows forward), roll about Z (+ tips to
    its right: the left shoulder rises)."""
    return rot("y", yaw) @ rot("x", pitch) @ rot("z", roll)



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
