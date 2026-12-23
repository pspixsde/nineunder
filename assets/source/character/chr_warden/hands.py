"""The gauntlets. Modelled closed, round a bar of radius gear.GRIP_R, so that the hold is exact when no finger
joint is turned: the haft on one side, the ring of the lantern on the other.

Space of the left hand: the wrist at the origin, +y up the forearm, +x out of the back of the hand, +z to the
thumb. The bar runs along z through GRIP. The right hand is the mirror image in x.
"""
import numpy as np

import mesh as m
from gear import GRIP_R, LEATHER, STEEL

GRIP = np.array([-.040 - GRIP_R, -.128, 0.0])
FINGERS = ("index", "middle", "ring", "pinky")
_Z = {"index": .0735, "middle": .0245, "ring": -.0245, "pinky": -.0725}
_LEN = {"index": .97, "middle": 1.03, "ring": 1.0, "pinky": .90}
THICK = .0235
# knuckle, first joint, second joint, tip round the bar: angle from +x (degrees, clockwise), distance beyond the bar
_WRAP = ((-28, .046), (-104, .031), (-178, .028), (-238, .027))


def chain_of(f):
    out = []
    for k, (a, d) in enumerate(_WRAP):
        a = np.radians(a * (1 if k < 1 else .5 + .5 * _LEN[f]))
        r = GRIP_R + d * (1 if k else _LEN[f])
        out.append(GRIP + [np.cos(a) * r, np.sin(a) * r, _Z[f] * (1 - .02 * k)])
    return np.array(out)


THUMB = np.array([(-.012, -.040, .070), (-.052, -.072, .116), (-.112, -.108, .126), (-.158, -.142, .104)])


def joints():
    """name -> (parent, position) in hand space; the tips are not joints."""
    out = {}
    for f in FINGERS + ("thumb",):
        c = chain_of(f) if f != "thumb" else THUMB
        for k in range(3):
            out[f"{f}_{k + 1}"] = (f"{f}_{k}" if k else "hand", c[k])
    return out


def _section(w, t, flat=.72):
    """An octagon, wide in z, thick in x."""
    return np.array([(t, w * flat), (t * flat, w), (-t * flat, w), (-t, w * flat), (-t, -w * flat), (-t * flat, -w), (t * flat, -w), (t, -w * flat)])


def _bone(a, b, w, t, out):
    """A glove finger between two joints. out: which way its back faces."""
    y = m.unit(b - a)
    x = m.unit(out - (out @ y) * y)
    z = np.cross(x, y)
    P = []
    L = np.linalg.norm(b - a)
    for s, k in ((-.10, .62), (.06, .96), (.5, 1.0), (.92, .92), (1.10, .58)):
        for u, v in _section(w * k, t * k):
            P.append(a + y * s * L + x * u * .90 + z * v * .93)
    return m.hull(P)


def _scale(a, b, w, t, out, lo=-.16, hi=.80, crest=.006, tip=False):
    """The steel plate on its back: an arched scale, keeled, thicker at its lower lip."""
    y = m.unit(b - a)
    x = m.unit(out - (out @ y) * y)
    z = np.cross(x, y)
    L = np.linalg.norm(b - a)
    P = []
    arc = np.radians([-96, -64, -32, 0, 32, 64, 96])
    rows = [(lo, .90, 0.0), (lo + .10, 1.02, .002), ((lo + hi) / 2, 1.0, .001), (hi - .08, 1.05, .0035), (hi, 1.03, .001)]
    if tip:
        rows = [(lo, .92, 0.0), (lo + .1, 1.03, .002), (.55, 1.0, .001), (.95, .86, .0), (1.16, .52, -.004)]
    for s, k, lift in rows:
        for a_ in arc:
            r = 1.0 + (crest / t if a_ == 0 else 0)
            P.append(a + y * s * L + x * (np.cos(a_) * (t * k + .0045 + lift) * r) + z * np.sin(a_) * (w * k + .0035))
    P = np.array(P)
    n = len(arc)
    I = m.grid(n, len(rows), closed_u=False)
    # give it a back: the same sheet, sunk in
    Q = P - np.concatenate([[x * np.cos(q) * .006 + z * np.sin(q) * .006 for q in arc]] * len(rows))
    return m.shell(P, I, Q)


def hand():
    """[(points, triangles, material, joint)] of the left hand."""
    out = []
    # palm and heel of the glove
    P = []
    for y, w0, w1, t0, t1 in ((.075, -.056, .056, -.044, .044), (.0, -.062, .064, -.044, .046), (-.055, -.088, .090, -.042, .046), (-.115, -.097, .097, -.038, .044), (-.150, -.094, .094, -.018, .036)):
        zc, w = (w0 + w1) / 2, (w1 - w0) / 2
        xc, t = (t0 + t1) / 2, (t1 - t0) / 2
        P += [(xc + u, y, zc + v) for u, v in _section(w, t, .74)]
    out.append((*m.hull(P), LEATHER, "hand"))
    out.append((*m.hull([p * np.array([1, 1, 1]) for p in np.concatenate([[THUMB[0] + d * .030 for d in m.unit(np.array([(1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1), (.6, .6, .5), (-.6, -.6, .4), (-.6, .6, .4)], float))],
                                                                           [THUMB[1] + d * .024 for d in m.unit(np.array([(1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1)], float))]])]), LEATHER, "thumb_1"))
    # the plate over the back of the hand, arched and flared at the knuckles, with four rivets
    rows = [(.050, .060, .056, .002), (.015, .070, .057, .0), (-.050, .094, .058, .0), (-.105, .104, .060, .002), (-.140, .108, .063, .006), (-.156, .106, .060, .008)]
    arc = np.linspace(-1, 1, 11)
    S, B = [], []
    for y, w, h, flare in rows:
        for u in arc:
            top = h - .030 * abs(u) ** 2.6 + .004 * (1 - abs(u)) + flare
            zig = .012 * abs(((u * 2 + 4) % 1) * 2 - 1) if y < -.15 else 0       # its lip follows the knuckles
            S.append((top, y - zig, u * w))
            B.append((top - .008, y - zig, u * (w - .004)))
    out.append((*m.shell(np.array(S), m.grid(len(arc), len(rows), closed_u=False)[:, ::-1], np.array(B)), STEEL, "hand"))
    for f in FINGERS:
        out.append((*m.place(m.rivet(.0085, 7), m.basis((1, -.1, 0)), (.0665 - (.012 if f in ("index", "pinky") else 0), -.128, _Z[f] * 1.12)), STEEL, "hand"))
    for f in FINGERS:
        c = chain_of(f)
        w = .0225 if f != "pinky" else .0205
        for k in range(3):
            mid = (c[k] + c[k + 1]) / 2
            back = m.unit((mid - GRIP) * [1, 1, 0])
            t = THICK * (1.0, .96, .88)[k]
            out.append((*_bone(c[k], c[k + 1], w * (1, .97, .92)[k], t, back), LEATHER, f"{f}_{k + 1}"))
            out.append((*_scale(c[k], c[k + 1], w * (1, .97, .92)[k], t, back, tip=k == 2), STEEL, f"{f}_{k + 1}"))
    back = m.unit(np.array([.35, .25, 1.0]))
    for k in range(1, 3):
        o = m.unit(back * (1, 1, 1) + [-.3 * (k - 1), .5, 0])
        out.append((*_bone(THUMB[k], THUMB[k + 1], .0245, .024, o), LEATHER, f"thumb_{k + 1}"))
        out.append((*_scale(THUMB[k], THUMB[k + 1], .0245, .024, o, tip=k == 2), STEEL, f"thumb_{k + 1}"))
    out.append((*_scale(THUMB[0], THUMB[1], .030, .027, back, lo=.15, hi=.98), STEEL, "thumb_1"))
    return out
