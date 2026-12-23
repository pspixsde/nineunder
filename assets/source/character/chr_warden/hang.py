"""What hangs on him moves by itself: the lantern on its ring, the loose chain ends, the keys, the torn cloth.
Weights on cords, stepped through the finished body motion and written back as joint rotations.

Loops are run for several rounds and the last one kept, so they close. A clip that is played once starts from
rest in its first pose and is led back to rest in its last one, so the next clip can take over.
"""
import numpy as np

import gear
import rig
from rig import INDEX, NAMES, PARENT, REST, arc, unit

DT, SUB, ITER = 1 / 60, 4, 6
LAMP_BOB = .34                     # from the foot of the ring to the weight of the lamp

_X, _pin, _edge, _len, _drag, _soft, _kind = [], [], [], [], [], [], []


def _point(x, pin=None, drag=.6, kind="chain"):
    _X.append(np.array(x, float))
    _pin.append(INDEX[pin] if pin else -1)
    _drag.append(drag)
    _kind.append(kind)
    return len(_X) - 1


def _tie(a, b, soft=1.0):
    _edge.append((a, b))
    _len.append(np.linalg.norm(_X[a] - _X[b]))
    _soft.append(soft)


BOB = _point(rig.LAMP_AT - [0, LAMP_BOB, 0], None, 1.6, "lamp")
_g = _point(rig.GRIP["l"], "hand_l", 0, "lamp")
_tie(_g, BOB)
SHEET = {}
for _s in "fb":
    _grid = np.zeros((rig.COLS, rig.ROWS + 1), int)
    for _c in range(rig.COLS):
        for _r in range(rig.ROWS + 1):
            _grid[_c, _r] = _point(rig.on_tabard(_s, -1 + 2 * _c / (rig.COLS - 1), _r / rig.ROWS), "pelvis" if _r == 0 else None, 2.2, "cloth_" + _s)
            if _r:
                _tie(_grid[_c, _r - 1], _grid[_c, _r])
            if _c and _r:
                _tie(_grid[_c - 1, _r], _grid[_c, _r], .5)
                _tie(_grid[_c - 1, _r - 1], _grid[_c, _r], .15)
                _tie(_grid[_c, _r - 1], _grid[_c - 1, _r], .15)
    SHEET[_s] = _grid
LINE = {}                          # joint name -> (point above, point below)
for _n, _pts in rig.LOOSE.items():
    _ids = [_point(p, None if k else "pelvis", .5) for k, p in enumerate(_pts)]
    for _k in range(len(_ids) - 1):
        _tie(_ids[_k], _ids[_k + 1])
        LINE[f"{_n}_{_k}"] = (_ids[_k], _ids[_k + 1])
for _n, _p in rig.KEY_RINGS.items():
    _p = np.array(_p)
    _a, _b = _point(_p, "pelvis"), _point(_p - [0, gear.KEY_RING_R, 0], None, .5)
    _c = _point(_p - [0, gear.KEY_RING_R + .16, 0], None, .5)
    _tie(_a, _b)
    _tie(_b, _c)
    LINE[_n], LINE[_n + "_keys"] = (_a, _b), (_b, _c)

X0, PIN, DRAG = np.array(_X), np.array(_pin), np.array(_drag)
EDGE, LEN, SOFT, KIND = np.array(_edge), np.array(_len), np.array(_soft), np.array(_kind)
FREE = PIN < 0
W = FREE.astype(float)
W[BOB] = .2
_wa, _wb = W[EDGE[:, 0]], W[EDGE[:, 1]]
_wa, _wb = _wa / np.maximum(_wa + _wb, 1e-9), _wb / np.maximum(_wa + _wb, 1e-9)
_count = np.maximum(np.bincount(EDGE.ravel(), minlength=len(X0)), 1)
# colours: ties that share no point can be pulled at once
_colour, _left = [], list(range(len(EDGE)))
while _left:
    used, now = set(), []
    for _e in list(_left):
        if not used & set(EDGE[_e].tolist()):
            used |= set(EDGE[_e].tolist())
            now.append(_e)
            _left.remove(_e)
    _colour.append(np.array(now))
SIDE = np.where(KIND == "cloth_b", -1.0, 1.0)
THIN = np.select([KIND == "lamp", KIND == "chain"], [.155, .030], .018)

# round bodies they lie against: joint, two ends in bind space, radius
BODY = []
for _s, _sx in (("l", 1), ("r", -1)):
    _h, _k, _f = rig.rest(f"thigh_{_s}"), rig.rest(f"shin_{_s}"), rig.rest(f"foot_{_s}")
    BODY += [(f"thigh_{_s}", _h + [_sx * .02, -.02, .02], _k + [0, .02, -.01], .185), (f"shin_{_s}", _k, _f + [0, .05, 0], .150)]
BODY.append(("pelvis", np.array([-.20, 1.40, .02]), np.array([.20, 1.40, .02]), .315))
BODY.append(("chest", np.array([-.12, 1.80, .02]), np.array([.12, 1.80, .02]), .43))
BJ = np.array([INDEX[b[0]] for b in BODY])
BA, BB, BR = (np.array([b[k] for b in BODY]) for k in (1, 2, 3))


def _carry(R, P, joints, points):
    return P[joints] + np.einsum("nab,nb->na", R[joints], points - REST[joints])


def simulate(R, P, loop=False, wind=(0, 0, 0), rounds=4, settle=100):
    """Positions (T,N,3) of all points through the motion. wind: air going past him, metres a second."""
    T = len(R)
    x = X0 + P[0, INDEX["pelvis"]] - REST[INDEX["pelvis"]]
    prev = x.copy()
    wind = np.asarray(wind, float)
    g = np.array([0, -9.81, 0])
    h = DT / SUB
    last = T - 1
    if loop:
        frames = [0] * 30 + [k % last for k in range(rounds * last)] + [0]
    else:
        frames = [0] * settle + list(range(T)) + [T - 1] * settle
    out = np.zeros((len(frames), len(x), 3))
    r0, p0 = R[0], P[0]
    for f, k in enumerate(frames):
        r1, p1 = R[k], P[k]
        for s in range(1, SUB + 1):
            w = s / SUB
            r, p = r0 * (1 - w) + r1 * w, p0 * (1 - w) + p1 * w
            fixed = _carry(r, p, PIN[~FREE], X0[~FREE])
            v = (x - prev) / h
            air = wind - v
            acc = g + air * (DRAG * (1 + .35 * np.linalg.norm(air, axis=1)))[:, None]
            new = x + (x - prev) * .9985 + acc * h * h
            prev, x = x, np.where(FREE[:, None], new, x)
            x[~FREE] = fixed
            A, B = _carry(r, p, BJ, BA), _carry(r, p, BJ, BB)
            ahead = r[INDEX["pelvis"]] @ np.array([0, 0, 1.0])
            for it in range(ITER):
                for col in _colour:
                    a, b = EDGE[col, 0], EDGE[col, 1]
                    d = x[b] - x[a]
                    l = np.maximum(np.linalg.norm(d, axis=1), 1e-9)
                    c = d * ((l - LEN[col]) / l * SOFT[col])[:, None]
                    x[a] += c * _wa[col, None]
                    x[b] -= c * _wb[col, None]
                if it % 2:
                    for q in range(len(BR)):
                        ab = B[q] - A[q]
                        t = np.clip((x - A[q]) @ ab / (ab @ ab), 0, 1)
                        d = x - (A[q] + t[:, None] * ab)
                        away = (d @ ahead) * SIDE
                        cloth = (KIND != "lamp") & (KIND != "chain")
                        d = np.where((cloth & (away < .3 * BR[q]))[:, None], d + ahead * ((.3 * BR[q] - away) * SIDE)[:, None], d)
                        l = np.maximum(np.linalg.norm(d, axis=1), 1e-9)
                        need = BR[q] + THIN - l
                        hit = (need > 0) & FREE
                        x[hit] += (d / l[:, None] * np.minimum(need, .02)[:, None])[hit]
                        prev[hit] += (x[hit] - prev[hit]) * .12                     # it drags along what it lies on
                    low = FREE & (x[:, 1] < THIN)
                    x[low, 1] = THIN[low]
                    prev[low] += (x[low] - prev[low]) * .5
        out[f] = x
        r0, p0 = r1, p1
    if loop:
        O = out[-(last + 1):].copy()
        gap = O[0] - O[-1]                                    # what is left of the seam, spread over the round
        t = np.linspace(0, 1, T)[:, None, None]
        return O + gap * (t * t * (3 - 2 * t))
    O = out[settle:settle + T].copy()
    rest = out[-1] - O[-1]
    m = min(T - 1, 24)
    t = np.clip((np.arange(T) - (T - 1 - m)) / m, 0, 1)[:, None, None]
    return O + rest * (t * t * (3 - 2 * t))


def frames(x, y):
    """Columns x, y, z from a true y and an approximate x."""
    y = unit(y)
    x = unit(x - (x * y).sum(-1, keepdims=True) * y)
    return np.stack([x, y, np.cross(x, y)], -1)


def hang(R, P, loop=False, wind=(0, 0, 0)):
    """Fills in the hanging joints of a solved clip, in place."""
    X = simulate(R, P, loop, wind)
    T = len(R)

    def at(n):
        i = INDEX[n]
        p = PARENT[i]
        P[:, i] = P[:, p] + (R[:, p] @ rig.OFFSET[i][None, :, None])[..., 0]
        return P[:, i]

    grip = at("ring").copy()
    bar = (R[:, INDEX["hand_l"]] @ rig.BAR[None, :, None])[..., 0]
    bob = X[:, BOB]
    up = unit(grip - bob)
    # a bar held steeply lets the ring slide round: keep the ring's plane sane
    R[:, INDEX["ring"]] = frames(bar, up - (up * bar).sum(-1, keepdims=True) * bar) @ rig.RING_FRAME.T
    foot = at("lantern")
    flat = bar * [1, 0, 1] + (R[:, INDEX["ring"]] @ rig.RING_FRAME[:, 2][None, :, None])[..., 0] * 1e-3
    R[:, INDEX["lantern"]] = frames(flat, foot - bob) @ rig.LAMP_FRAME.T
    at("axe")
    for s, G in SHEET.items():
        for c in range(rig.COLS):
            for r in range(rig.ROWS):
                n = f"cloth_{s}{c}_{r}"
                a, b = max(c - 1, 0), min(c + 1, rig.COLS - 1)
                across = (X[:, G[b, r]] + X[:, G[b, r + 1]]) - (X[:, G[a, r]] + X[:, G[a, r + 1]])
                across0 = (X0[G[b, r]] + X0[G[b, r + 1]]) - (X0[G[a, r]] + X0[G[a, r + 1]])
                F0 = frames(across0[None], (X0[G[c, r]] - X0[G[c, r + 1]])[None])
                at(n)
                R[:, INDEX[n]] = frames(across, X[:, G[c, r]] - X[:, G[c, r + 1]]) @ np.swapaxes(F0, -1, -2)
    for n, (a, b) in LINE.items():
        i = INDEX[n]
        at(n)
        Rp = R[:, PARENT[i]]
        d0 = (Rp @ unit(X0[b] - X0[a])[None, :, None])[..., 0]
        R[:, i] = arc(d0, unit(X[:, b] - X[:, a])) @ Rp
    return R, P


