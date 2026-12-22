"""Scoriath's skeleton (v0.16, "molten" body) and the forward kinematics every clip uses.

Model space is the engine's: metres, Y up, he faces +Z, his left is +X. Every joint's bind
rotation is identity, so a joint's global rotation turns the bind shape directly.
Positions are read off the sculpt (unit height, origin at its centre) and scaled by SCALE.

Joints named *_h are helpers at a hinge: they take half of the hinge's rotation, so the small
plates over an elbow or knee ride between the two bones instead of stretching.
"""
import numpy as np

SCALE = 2.62      # sculpt units -> metres: 2.55 m standing straight, about 2.3 m in his hunch
FLOOR = -0.490    # sculpt y of the soles

# name, parent, sculpt position (left side; right side is mirrored)
_CORE = [
    ("root", None, (0.0, FLOOR, 0.0)),
    ("pelvis", "root", (0.0, 0.005, -0.005)),
    ("spine_01", "pelvis", (0.0, 0.070, -0.010)),
    ("spine_02", "spine_01", (0.0, 0.140, -0.012)),
    ("spine_03", "spine_02", (0.0, 0.215, -0.022)),
    ("neck_01", "spine_03", (0.0, 0.320, -0.020)),
    ("Head", "neck_01", (0.0, 0.365, 0.020)),
]
_SIDE = [
    ("clavicle", "spine_03", (0.045, 0.285, -0.030)),
    ("upperarm_h", "clavicle", (0.165, 0.262, -0.030)),
    ("upperarm", "clavicle", (0.165, 0.262, -0.030)),
    ("lowerarm_h", "upperarm", (0.224, 0.120, -0.035)),
    ("lowerarm", "upperarm", (0.224, 0.120, -0.035)),
    ("hand", "lowerarm", (0.262, -0.015, 0.000)),
    ("thumb_01", "hand", (0.238, -0.058, 0.055)),
    ("thumb_02", "thumb_01", (0.211, -0.088, 0.064)),
    ("thumb_03", "thumb_02", (0.207, -0.111, 0.060)),
    ("thigh_h", "pelvis", (0.075, -0.010, -0.005)),
    ("thigh", "pelvis", (0.075, -0.010, -0.005)),
    ("calf_h", "thigh", (0.116, -0.225, 0.010)),
    ("calf", "thigh", (0.116, -0.225, 0.010)),
    ("foot", "calf", (0.136, -0.405, -0.052)),
    ("ball", "foot", (0.152, -0.462, 0.040)),
]
FINGERS = ("index", "middle", "ring")  # three claws and a thumb
# z along the knuckles, and how far down each claw reaches
_FINGER = {"index": (0.060, 0.0), "middle": (0.028, -0.014), "ring": (-0.018, 0.0)}
for _f, (_z, _dy) in _FINGER.items():
    _SIDE += [
        (f"{_f}_01", "hand", (0.285, -0.100, _z)),
        (f"{_f}_02", f"{_f}_01", (0.280, -0.134 + _dy, _z)),
        (f"{_f}_03", f"{_f}_02", (0.248, -0.152 + _dy, _z)),
    ]
# The clothes. Two stone plates hang on each hip; the cloth is four sheets, each a grid of joints
# skirt_<sheet><column>_<row> (row 0 is sewn to the belt). The game moves the free rows (cloth.cpp).
_CLOTH = [
    ("tasset_l1", "pelvis", (0.126, 0.040, 0.0)),
    ("tasset_l2", "tasset_l1", (0.146, -0.038, 0.0)),
    ("tasset_r1", "pelvis", (-0.126, 0.040, 0.0)),
    ("tasset_r2", "tasset_r1", (-0.146, -0.038, 0.0)),
]
SKIRT_TOP = 0.036
# sheet: middle and half width in degrees round the hips (0 = his left, 90 = front), columns, free rows,
# length, radius at the belt (left-right, front-back) and how far it flares at the hem
SHEETS = {
    "f": (90, 40, 3, 4, .315, (.112, .112), .020),
    "b": (270, 52, 4, 4, .290, (.120, .118), .026),
    "l": (0, 50, 3, 3, .185, (.118, .110), .048),
    "r": (180, 50, 3, 3, .185, (.118, .110), .048),
}


def on_sheet(sheet, u, v):
    """Rest position on a sheet: u 0..1 across, v 0..1 down. Arrays welcome."""
    mid, half, _, _, length, (rx, rz), flare = SHEETS[sheet]
    a = np.radians(mid + (2 * np.asarray(u, float) - 1) * half)
    v = np.asarray(v, float)
    r = flare * np.sin(np.clip(v, 0, 1) * np.pi / 2)
    return np.stack([np.cos(a) * (rx + r), np.broadcast_to(SKIRT_TOP - length * v, a.shape) * 1.0, np.sin(a) * (rz + r)], -1)


for _s, (_, _, _cols, _rows, *_rest) in SHEETS.items():
    for _c in range(_cols):
        for _r in range(_rows + 1):
            _p = "pelvis" if _r == 0 else f"skirt_{_s}{_c}_{_r - 1}"
            _CLOTH.append((f"skirt_{_s}{_c}_{_r}", _p, tuple(on_sheet(_s, _c / (_cols - 1), _r / _rows))))


def _build():
    rows = list(_CORE)
    side_names = {n for n, _, _ in _SIDE}
    for s, sx in (("l", 1.0), ("r", -1.0)):
        for n, p, (x, y, z) in _SIDE:
            rows.append((f"{n}_{s}", f"{p}_{s}" if p in side_names else p, (x * sx, y, z)))
    return rows + _CLOTH


ROWS = _build()
NAMES = [r[0] for r in ROWS]
INDEX = {n: i for i, n in enumerate(NAMES)}
PARENT = [INDEX[p] if p else -1 for _, p, _ in ROWS]
REST = np.array([[x * SCALE, (y - FLOOR) * SCALE, z * SCALE] for _, _, (x, y, z) in ROWS])
OFFSET = np.array([REST[i] - (REST[PARENT[i]] if PARENT[i] >= 0 else 0) for i in range(len(ROWS))])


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
    """Yaw about Y (+ turns to his left), pitch about X (+ bows forward), roll about Z (+ tips to
    his right... his left shoulder rises)."""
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


def slerp_half(Ra, Rb, t=0.5):
    """Rotation t of the way from Ra to Rb."""
    qa, qb = to_quat(Ra), to_quat(Rb)
    d = (qa * qb).sum(-1, keepdims=True)
    qb = np.where(d < 0, -qb, qb)
    th = np.arccos(np.clip(np.abs(d), -1, 1))
    s = np.sin(th)
    small = s < 1e-5
    s = np.where(small, 1, s)
    wa = np.where(small, 1 - t, np.sin((1 - t) * th) / s)
    wb = np.where(small, t, np.sin(t * th) / s)
    q = qa * wa + qb * wb
    return from_quat(q / np.linalg.norm(q, axis=-1, keepdims=True))
