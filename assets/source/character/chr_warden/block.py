"""A stand-in body of plain drums, to judge a clip before (or without) the finished model."""
import numpy as np

import clips
import gear
import hands
import mesh as m
import rig


def drum(a, b, ra, rb, n=14, z=1.0):
    a, b = np.asarray(a, float), np.asarray(b, float)
    L = np.linalg.norm(b - a)
    pr = [(0, -.05), (ra * .8, -.03), (ra, .05), (rb, L - .05), (rb * .8, L + .03), (0, L + .05)]
    return m.place(m.outward(*m.lathe(pr, n, squash=z)), m.basis(b - a), a)


def parts():
    """[(points, triangles, material, joint)]"""
    r = rig.rest
    out = [(*drum((0, 1.62, .02), (0, 2.30, -.03), .42, .40), gear.STEEL, "chest"), (*drum((0, 1.28, 0), (0, 1.60, 0), .36, .40), gear.DARK, "pelvis"),
           (*drum((0, 2.42, .0), (0, 2.96, .02), .16, .17), gear.STEEL, "head")]
    out += held()
    for s, sx in (("l", 1), ("r", -1)):
        j = lambda n: r(f"{n}_{s}")  # noqa: E731
        out += [(*drum(j("upperarm") + [0, .10, 0], j("upperarm") + [sx * .1, -.22, 0], .22, .19), gear.STEEL, f"pauldron_{s}"), (*drum(j("upperarm"), j("forearm"), .13, .11), gear.DARK, f"upperarm_{s}"),
                (*drum(j("forearm") * .8 + j("hand") * .2, j("hand"), .13, .10), gear.STEEL, f"forearm_{s}"), (*drum(j("thigh"), j("shin"), .18, .15), gear.DARK, f"thigh_{s}"),
                (*drum(j("shin"), j("foot"), .15, .13), gear.STEEL, f"shin_{s}"), (*m.box((.20, .13, .26), .03, j("foot") + [0, -.13, .06]), gear.STEEL, f"foot_{s}"), (*m.box((.18, .10, .17), .03, j("toe") + [0, 0, .08]), gear.STEEL, f"toe_{s}"),
                (*m.box((.05, .38, .34), .02, j("tasset") + [sx * .03, -.18, 0]), gear.STEEL, f"tasset_{s}")]
    return out


def held():
    """Gauntlets, axe, lantern, in the bind pose."""
    out = []
    for p, i, k, j in hands.hand():
        q = p @ rig.HAND.T + rig.rest("hand_l")
        out += [(q, i, k, j + "_l"), (q * [-1, 1, 1], i[:, ::-1], k, j + "_r")]
    A = clips.axe_frame()
    out += [(*m.place((p, i), A, rig.GRIP["r"]), k, "axe") for p, i, k in gear.axe()]
    out += [(*m.place((p, i), rig.RING_FRAME, rig.GRIP["l"]), k, "ring") for p, i, k in gear.ring()]
    out += [(*m.place((p, i), rig.LAMP_FRAME, rig.LAMP_AT), k, "lantern") for p, i, k in gear.lantern()]
    return out
