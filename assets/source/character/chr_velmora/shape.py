"""Velmora's measures: the outlines of her plates, where limbs, sacs, eyes and webs sit. Metres, bind pose.

y = 0 is the floor, z = 0 the wall she has grown out of, +z into the room, +x her left. Read off the modelling
sheet (references/arena-2-velmora-sheet.jpeg, only on the owner's PC): 46 of its pixels are a metre.
"""
import numpy as np
from scipy.interpolate import CubicSpline


def unit(v):
    v = np.asarray(v, float)
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-12)


def outline(points, count):
    """Half an outline (x, y, 1 = a corner) from the middle line round to it again, mirrored and closed."""
    p = np.array([q[:2] for q in points], float)
    sharp = [k for k, q in enumerate(points) if len(q) > 2 or k in (0, len(points) - 1)]
    half = []
    for a, b in zip(sharp[:-1], sharp[1:]):
        q = p[a:b + 1]
        s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(q, axis=0), axis=1))]
        t = np.linspace(0, s[-1], max(3 * (b - a), 3), endpoint=False)
        half.append(CubicSpline(s, q)(t) if len(q) > 2 else np.stack([np.interp(t, s, q[:, c]) for c in (0, 1)], 1))
    half = np.concatenate(half + [p[-1:]])
    # the two halves are not quite each other's mirror image: she grew
    rng = np.random.default_rng(3)
    other = half[1:-1][::-1] * [-1, 1] + rng.normal(0, .018, (len(half) - 2, 2))
    full = np.concatenate([half, other])
    assert len(full) <= count, len(full)
    return np.concatenate([full, np.repeat(full[-1:], count - len(full), 0)]).astype("f4")


def _head(px, py):
    return (431 - px) / 102, 9.64 + (525 - py) / 102


# the crest as the front view shows it: her left half, from the tip down to the snout
CREST = [(0, 14.30, 1)] + [(*_head(x, y), *c) for x, y, *c in [
    (404, 96), (386, 114, 1), (377, 138), (350, 160), (315, 163), (286, 152), (270, 128), (262, 106, 1), (246, 140), (236, 163),
    (219, 180, 1), (229, 200), (236, 222), (226, 248), (200, 262), (170, 262), (146, 243, 1), (153, 284), (166, 310), (184, 343, 1), (206, 340), (228, 356),
    (247, 384), (249, 424, 1), (276, 424), (300, 432), (320, 456), (303, 487, 1), (330, 490), (356, 504), (376, 520), (398, 530)]] + [(0, 9.60, 1)]


def _front(px, py):
    return (955 - px) / 91.8, (1415 - py) / 91.8


# the plate on her chest; x here runs round the chest (degrees / 27)
CHEST = [(0, 7.75, 1)] + [(*_front(x, y), *c) for x, y, *c in [
    (930, 672), (884, 668), (850, 650), (815, 626), (796, 566, 1), (780, 606), (762, 622), (738, 580, 1), (738, 632), (716, 646), (672, 640, 1), (700, 684),
    (712, 730), (704, 780), (684, 812, 1), (716, 838), (742, 870), (790, 896), (820, 938, 1), (836, 896), (858, 884), (884, 904, 1), (898, 866), (922, 848)]] + [(0, 6.22, 1)]

# the collar over her shoulders: x runs over her back from the middle (metres), y is z
COLLAR = [(0, 5.15, 1), (.45, 5.62), (.95, 5.80), (1.35, 5.70, 1), (1.55, 6.25), (2.1, 6.55), (2.7, 6.45), (3.35, 5.95, 1), (3.55, 6.50), (4.0, 6.62), (4.75, 6.25, 1),
          (4.72, 6.95), (4.95, 7.30), (5.35, 7.45, 1), (5.10, 7.95), (5.05, 8.40), (5.30, 8.85, 1), (4.75, 8.95), (4.35, 9.20), (3.9, 9.55, 1), (3.3, 9.15), (2.6, 9.10), (1.9, 9.35, 1),
          (1.3, 8.85), (.6, 8.75), (0, 8.95, 1)]

# ---- limbs: drawn flat, x out from the body and y up, the joints of a leg and of a scythe arm ------------------------
LEG = {"s": (0, 0), "e": (.50, -2.35), "k": (4.15, -1.10), "a": (5.85, -5.62), "f": (6.05, -7.45)}
ARM = {"s": (0, 0), "l": (3.05, 2.62), "w": (6.95, 1.18), "c": (9.00, -.35), "t": (8.05, -4.05), "m": (6.30, .995)}
TOES = ((0.0, 1.12), (78.0, .92), (-82.0, .88))         # degrees round the ankle from straight out, size

# where each limb grows out of her left side, the way it points round y (0: straight out, 90: to the front), its size
LIMBS = {"front": ((2.75, 7.80, 6.35), 54.0, 1.00), "rear": ((3.05, 7.75, 3.95), 4.0, 1.00), "arm": ((2.83, 9.30, 7.30), 38.0, 1.00)}

# ---- eyes: name, middle, radius, the way it looks, how much of the ball a lid leaves free when open (1 = wide) --------
EYES = [
    ("chest_l", (1.30, 7.18, 8.98), .62, (.30, -.10, 1.0), 1.0),
    ("chest_r", (-1.33, 7.15, 8.98), .60, (-.30, -.10, 1.0), .95),
    ("chest_s", (2.02, 5.98, 8.18), .33, (.62, -.22, .85), .9),
    ("head_lo_l", (1.15, 11.28, 10.62), .27, (.45, .42, .85), .8),
    ("head_lo_r", (-1.15, 11.28, 10.62), .27, (-.45, .42, .85), .8),
    ("head_hi_l", (1.52, 11.96, 9.95), .21, (.50, .42, .80), .8),
    ("head_hi_r", (-1.52, 11.96, 9.95), .21, (-.50, .42, .80), .8),
    ("back_l", (3.02, 12.05, 5.30), .74, (.72, .38, .62), .8),
    ("back_r", (-2.92, 12.20, 5.20), .70, (-.72, .38, .62), .85),
    ("flank_l", (3.78, 9.85, 5.05), .50, (.86, .05, .52), .95),
    ("flank_r", (-3.72, 9.70, 5.25), .52, (-.86, .05, .56), .95),
]

# ---- sacs in her abdomen: middle, radii; the first ones have a joint and beat ----------------------------------------
SACS = [
    ((0.0, 13.35, 4.55), (1.75, 1.35, 1.55)), ((0.15, 13.45, 2.10), (1.95, 1.45, 1.35)), ((2.15, 13.05, 3.15), (1.10, 1.15, 1.20)), ((-2.25, 13.00, 3.25), (1.15, 1.10, 1.25)),
    ((3.55, 11.10, 3.35), (1.00, 1.15, 1.10)), ((-3.60, 11.25, 3.10), (1.00, 1.20, 1.10)), ((3.85, 8.75, 3.35), (.90, 1.30, 1.10)), ((-3.85, 8.65, 3.30), (.95, 1.30, 1.15)),
    ((3.70, 9.90, 1.25), (1.00, 1.60, .95)), ((-3.70, 9.95, 1.20), (1.00, 1.55, 1.00)), ((1.62, 12.35, 6.00), (.80, .75, .80)), ((-1.72, 12.30, 6.00), (.85, .70, .80)),
    ((3.05, 12.50, 1.45), (1.05, 1.10, .95)), ((-3.05, 12.55, 1.40), (1.05, 1.05, .95)), ((.95, 11.95, 6.72), (.55, .50, .55)), ((-.75, 12.05, 6.78), (.60, .50, .55)),
    ((3.98, 10.55, 4.35), (.42, .42, .42)), ((-4.00, 10.75, 4.35), (.45, .40, .42)), ((2.62, 10.95, 6.25), (.55, .60, .50)), ((-2.62, 10.90, 6.25), (.55, .60, .50)),
    ((2.90, 6.35, 2.35), (1.15, 1.35, 1.15)), ((-2.90, 6.40, 2.35), (1.15, 1.30, 1.15)), ((3.30, 7.10, 1.00), (1.00, 1.15, .90)), ((-3.30, 7.05, 1.00), (1.00, 1.15, .90)),
]
BEATING = 14

# ---- the webs that hold her: from her, by way of, to the wall or the floor, half width where they start -----------------------
WEBS = [
    ((1.55, 13.35, 1.90), (2.2, 15.2, 1.45), (3.30, 17.00, -1.10), .50), ((2.60, 13.00, 2.50), (3.9, 14.3, 1.8), (5.80, 15.10, -1.10), .48),
    ((3.70, 11.80, 2.50), (4.9, 12.4, 1.6), (7.00, 12.30, -1.10), .48), ((4.10, 10.40, 2.40), (5.2, 10.5, 1.4), (7.10, 9.90, -1.10), .46),
    ((4.05, 8.60, 2.50), (5.0, 8.1, 1.4), (6.90, 7.10, -1.10), .48), ((3.50, 6.70, 2.70), (4.3, 5.6, 1.6), (6.00, 4.10, -1.10), .46), ((2.9, 5.5, 2.9), (3.5, 3.7, 2.2), (4.70, 1.60, -1.00), .46),
    ((2.10, 4.70, 4.30), (2.5, 2.5, 4.2), (3.70, -.35, 4.60), .44), ((2.35, 4.90, 3.60), (3.1, 2.6, 3.2), (5.20, -.35, 3.10), .42), ((1.10, 3.75, 3.30), (1.2, 1.9, 2.5), (1.70, -.35, 1.90), .42), ((.65, 14.1, 1.6), (.8, 15.6, 1.1), (1.10, 17.3, -1.10), .42),
]
