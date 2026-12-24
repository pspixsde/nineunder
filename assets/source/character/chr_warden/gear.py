"""What he carries and what hangs on him, modelled clean after references/realistic-detailed-warden.jpeg:
the axe, the lantern, chain, rings and keys. Each function returns a list of (points, triangles, material),
in its own space; build_body.py puts them in his hands and on his belt."""
import numpy as np

import mesh as m

STEEL, IRON, LEATHER, CLOTH, MAIL, FLESH, TEETH, GLASS, KEY, BLADE, DARK, EYE, RIVET = range(13)
MATERIALS = ("steel", "iron", "leather", "cloth", "mail", "flesh", "teeth", "glass", "key", "blade", "dark", "eye", "rivet")

# ---- the axe -------------------------------------------------------------------------------------
# Outlines read off the painting in its own pixels, then turned so that the haft runs along +y (tip up)
# and the great crescent looks to +x.
_D = np.array([-.560, .828])
_S = np.array([.828, .560])
_AT = np.array([352.0, 820.0])          # on the haft, midway between the two collars
HEAD_K = 1.42                           # the head against the painting's: a long haft wants a heavy one
AXE_SCALE = .00112 * HEAD_K
HEAD_Y = 1.56                           # the middle of the head above the grip
TIP_Y, BUTT_Y = HEAD_Y + .44 * HEAD_K, -.80
GRIP_R = .031                           # the haft where he holds it

_CRESCENT = [(425, 690), (470, 742), (520, 793), (562, 806), (602, 776), (629, 720), (632, 790), (627, 868), (594, 868),
             (574, 930), (561, 1006), (546, 1000), (544, 1056), (520, 1078), (508, 1146), (486, 1138), (440, 1212), (380, 1276),
             (296, 1346), (338, 1250), (352, 1150), (344, 1075), (318, 1008), (262, 930)]
_CRESCENT_SHARP = (0, 5, 7, 8, 10, 11, 12, 13, 14, 15, 18, 23)
_CRESCENT_HOLE = [(436, 760), (482, 802), (513, 856), (519, 915), (500, 976), (462, 1030), (422, 1064), (394, 1064), (366, 1012), (326, 940)]
_HOOK = [(452, 690), (396, 622), (370, 560), (374, 474), (345, 548), (292, 580), (232, 620), (190, 682), (150, 744), (98, 766),
         (22, 751), (72, 808), (130, 832), (182, 852), (224, 902), (262, 950)]
_HOOK_SHARP = (0, 3, 10, 15)
_HOOK_HOLE = [(416, 700), (378, 642), (338, 628), (290, 642), (236, 690), (203, 738), (197, 776), (226, 802), (258, 846), (292, 896)]
# (root, tip) of the barbs on the frame
_BARBS = [((292, 584), (277, 546)), ((236, 622), (212, 588)), ((192, 690), (167, 645)), ((262, 676), (284, 728)), ((207, 803), (226, 778)),
          ((246, 850), (266, 824)), ((386, 662), (370, 690)), ((478, 988), (440, 936)), ((340, 988), (360, 956)), ((378, 1040), (391, 1012)),
          ((494, 812), (466, 822)), ((519, 872), (496, 868)), ((236, 886), (206, 884))]


def _axe2(p):
    q = np.asarray(p, float) - _AT
    return np.stack([q @ _S, q @ _D], -1) * AXE_SCALE + [0, HEAD_Y]


def _up(y):
    """Heights as they were on the short haft of the painting -> on this one. The grip stays, the head keeps its shape."""
    return float(np.interp(y, [.32, .60], [.32, HEAD_Y - .26 * HEAD_K])) if y < .60 else HEAD_Y + (y - .86) * HEAD_K


def axe():
    out = []
    for line, sharp, hole, tris in ((_CRESCENT, _CRESCENT_SHARP, _CRESCENT_HOLE, 2600), (_HOOK, _HOOK_SHARP, _HOOK_HOLE, 2000)):
        o = m.smooth_poly(_axe2(line), sharp, 8)
        h = m.smooth_poly(_axe2(hole), (0, len(hole) - 1), 8)
        out.append((*m.forged(o, [h], .046, .62, .0030, tris), BLADE))
    for a, b in _BARBS:
        a, b = _axe2(a), _axe2(b)
        d = np.r_[b - a, 0]
        L = np.linalg.norm(d)
        out.append((*m.place(m.spike(L * 1.05, .0135 * HEAD_K, 6), m.basis(d), np.r_[a, 0]), BLADE))
    # the haft: grip bound in cord, then bare iron, two collars, the point
    R = GRIP_R
    y0, y1 = -.30, .32
    turns = np.linspace(y0, y1, 41)
    grip = [(R + .0015 + .0035 * (k % 2), y) for k, y in enumerate(turns)]
    out.append((*m.outward(*m.lathe([(0, y0 - .001)] + grip + [(0, y1 + .001)], 12)), LEATHER))
    out.append((*m.outward(*m.lathe([(0, BUTT_Y + .02), (R * .95, BUTT_Y + .02), (R * .95, y0), (0, y0)], 12)), IRON))
    out.append((*m.outward(*m.lathe([(0, BUTT_Y - .055), (.016, BUTT_Y - .035), (.036, BUTT_Y), (.036, BUTT_Y + .05), (.029, BUTT_Y + .06), (0, BUTT_Y + .06)], 10)), IRON))
    shaft = [(0, y1), (R * 1.10, y1), (R * 1.26, .62), (R * 1.22, _up(.60)), (R * 1.30, TIP_Y - .23), (0, TIP_Y - .23)]
    out.append((*m.outward(*m.lathe(shaft, 14)), IRON))
    # where a second hand would go, and the hoops that keep an old haft from splitting
    turns = np.linspace(.62, .92, 21)
    out.append((*m.outward(*m.lathe([(0, .619)] + [(R * 1.30 + .0035 * (k % 2), y) for k, y in enumerate(turns)] + [(0, .921)], 12)), LEATHER))
    for y, h, r in ((y1 + .012, .034, .041), (_up(.86) - .155 * HEAD_K, .105 * HEAD_K, .058), (HEAD_Y + .158 * HEAD_K, .105 * HEAD_K, .058), (y0 - .01, .026, .036),
                    (.605, .030, .046), (.935, .030, .046), (1.06, .022, .044), (-.55, .024, .036)):
        out.append((*m.outward(*m.lathe([(0, y - h / 2), (r * .93, y - h / 2), (r, y - h / 2 + .006), (r, y + h / 2 - .006), (r * .93, y + h / 2), (0, y + h / 2)], 14)), IRON))
        if h > .05:
            for a in (0, np.pi):
                out.append((*m.place(m.rivet(.015, 8), m.basis((0, 0, np.cos(a))), (0, y, np.cos(a) * r)), IRON))
    out.append((*m.outward(*m.lathe([(0, TIP_Y - .25), (.043, TIP_Y - .235), (.037, TIP_Y - .15), (.016, TIP_Y - .05), (0, TIP_Y)], 8)), BLADE))
    for y, a, L in ((.40, 90, .060), (.43, -78, .052), (.49, -100, .066), (.53, 82, .070), (.60, -86, .058), (.625, 96, .060),
                    (.76, 90, .044), (.90, -92, .050), (.95, 88, .046), (.46, 5, .046), (.57, 178, .046)):
        d = np.array([np.sin(np.radians(a)), -.12 if y < .7 else .1, np.cos(np.radians(a))])
        out.append((*m.place(m.spike(L * 1.25, .0165, 6), m.basis(d), d * [R * 1.12, 0, R * 1.12] + [0, _up(y), 0]), IRON))
    for y in (.38, .515, .645):
        out.append((*m.place(m.rivet(.010, 8), np.eye(3)[:, [0, 2, 1]] * [1, 1, 1], (0, _up(y), R * 1.20)), IRON))
    return out


# ---- the lantern ---------------------------------------------------------------------------------
RING_R = .088          # of the carrying ring, to the middle of its iron
LAMP_SIDES = 8
LAMP_TOP, LAMP_LOW = -.150, -.500       # rims of the cage below the ring's lowest point


def ring():
    """In the xy plane; the fist closes on its top, its middle hangs RING_R below the grip."""
    a = np.arange(28) / 28 * 2 * np.pi
    w = .0115 * (1 + .10 * np.sin(a * 5) + .07 * np.sin(a * 9 + 1))
    p = np.stack([np.sin(a) * RING_R, np.cos(a) * RING_R - RING_R, 0 * a], 1)
    return [(*m.tube(p, w, 8, closed=True, up=(0, 0, 1)), IRON)]


def lantern():
    """Hangs from the origin, the lowest point of the ring."""
    out = []
    a = np.arange(16) / 16 * 2 * np.pi                       # the eye the ring runs through
    out.append((*m.tube(np.stack([0 * a, np.cos(a) * .027 - .012, np.sin(a) * .027], 1), .0115, 8, closed=True, up=(1, 0, 0)), IRON))
    n, half = LAMP_SIDES, np.pi / LAMP_SIDES
    dome = [(0, -.034), (.030, -.036), (.034, -.052), (.026, -.058), (.052, -.066), (.090, -.086), (.116, -.112), (.128, LAMP_TOP + .004), (0, LAMP_TOP + .004)]
    out.append((*m.outward(*m.lathe(dome[::-1], 24)), IRON))
    ro = .150
    for y, h, r in ((LAMP_TOP - .012, .034, ro), (LAMP_LOW + .008, .040, ro + .004)):      # the two heavy rims
        out.append((*m.outward(*m.lathe([(0, y - h / 2), (r - .006, y - h / 2), (r, y - h / 2 + .006), (r, y + h / 2 - .006), (r - .006, y + h / 2), (0, y + h / 2)], n, half)), IRON))
    pane = .118
    out.append((*m.outward(*m.lathe([(0, LAMP_LOW + .01), (pane, LAMP_LOW + .01), (pane, -.40), (pane, -.32), (pane, -.24), (pane, LAMP_TOP - .01), (0, LAMP_TOP - .01)], 32)), GLASS))
    for k in range(n):
        t = 2 * np.pi * k / n + half
        R = np.stack([[np.cos(t), 0, -np.sin(t)], [0, 1, 0], [np.sin(t), 0, np.cos(t)]], 1)
        L = LAMP_TOP - LAMP_LOW
        out.append((*m.place(m.box((.026, L, .013), .003), R, R @ [0, (LAMP_TOP + LAMP_LOW) / 2, .128]), IRON))
        rib = np.array([(.0, -.062, .040), (.0, -.080, .090), (.0, -.108, .120), (.0, -.142, .134)])
        out.append((*m.place(m.tube(rib, [.007, .007, .007, .007], 5), R), IRON))
        for y in (LAMP_TOP - .012, LAMP_LOW + .008):
            out.append((*m.place(m.rivet(.0075, 6), R @ m.basis((0, 0, 1)), R @ [0, y, ro * .995]), IRON))
        s = R @ np.array([0, 1.0, .32])
        if k % 2 == 0:
            out.append((*m.place(m.spike(.066, .0105, 6), m.basis(s), R @ [0, LAMP_TOP + .002, .138]), IRON))
        else:
            out.append((*m.place(m.spike(.072, .0125, 6), m.basis(R @ np.array([0, -1.0, .14])), R @ [0, LAMP_LOW - .008, .130]), IRON))
    for y in (-.262, -.378):                                                        # the thin hoops
        h, r = .017, .139
        out.append((*hoop(y, h, r, .016, n, half), IRON))
        for k in range(n):
            t = 2 * np.pi * k / n + half
            d = np.array([np.sin(t), 0, np.cos(t)])
            out.append((*m.place(m.rivet(.0075, 6), m.basis(d), d * r + [0, y, 0]), IRON))
    out.append((*m.outward(*m.lathe([(0, LAMP_LOW - .050), (.055, LAMP_LOW - .044), (.100, LAMP_LOW - .028), (.128, LAMP_LOW - .008), (0, LAMP_LOW - .006)], 16)), IRON))
    out.append((*m.place(m.spike(.075, .022, 8), m.basis((0, -1, 0)), (0, LAMP_LOW - .040, 0)), IRON))
    return out


def hoop(y, h, r, w, n, phase):
    """A flat band, open inside."""
    pr = [(r - w, y - h / 2), (r, y - h / 2), (r, y + h / 2), (r - w, y + h / 2)]
    a = np.arange(n) / n * 2 * np.pi + phase
    P = np.concatenate([np.stack([np.sin(a) * q, np.full(n, z), np.cos(a) * q], 1) for q, z in pr])
    k, k1 = np.arange(n), (np.arange(n) + 1) % n
    I = []
    for s in range(4):
        u, v = s * n, (s + 1) % 4 * n
        I += [np.stack([k + u, k1 + u, k1 + v], 1), np.stack([k + u, k1 + v, k + v], 1)]
    return m.outward(P, np.concatenate(I))


# ---- chain, rings, keys --------------------------------------------------------------------------
KEY_RING_R = .058
LINK = dict(length=.090, width=.058, wire=.0100)      # as the sheet's belt chain
PITCH = .070


def chain(points, normals=None, pitch=PITCH, scale=1.0, n=7, seg=5, twist=0.0):
    """Links along a line, every other one on edge. normals: which way a flat link faces, per point of the line."""
    p = m.polyline(points, pitch * scale)
    out, at = [], []
    if normals is not None:
        s = np.linspace(0, 1, len(normals))
        N = np.stack([np.interp(np.linspace(0, 1, len(p)), s, np.asarray(normals, float)[:, k]) for k in range(3)], 1)
    for k in range(len(p) - 1):
        c, d = (p[k] + p[k + 1]) / 2, p[k + 1] - p[k]
        R = m.basis(d, (N[k] + N[k + 1]) if normals is not None else (0, 0, 1))
        a = np.radians(twist + (90 if k % 2 else 0) + (18 if normals is not None else 0) * (1 if k % 4 < 2 else -1))
        turn = np.array([[np.cos(a), 0, np.sin(a)], [0, 1, 0], [-np.sin(a), 0, np.cos(a)]])
        out.append((*m.place(m.link(LINK["length"] * scale, LINK["width"] * scale, LINK["wire"] * scale, n, seg), R @ turn, c), IRON))
        at.append(c)
    return out, np.array(at)


def key_ring(radius=KEY_RING_R, wire=.0078):
    """In the xy plane about its own middle."""
    a = np.arange(22) / 22 * 2 * np.pi
    return [(*m.tube(np.stack([np.sin(a) * radius, np.cos(a) * radius, 0 * a], 1), wire, 7, closed=True, up=(0, 0, 1)), KEY)]


def key(length=.215, teeth=0, flip=1):
    """Hangs from the origin (where its bow runs over the ring), bit at the bottom."""
    out = []
    a = np.arange(12) / 12 * 2 * np.pi
    out.append((*m.tube(np.stack([0 * a, np.cos(a) * .019 - .012, np.sin(a) * .019], 1), .0058, 6, closed=True, up=(1, 0, 0)), KEY))
    r = .0098
    pr = [(0, -length), (r, -length), (r, -.075), (r * 1.55, -.071), (r * 1.55, -.062), (r, -.058), (r * 1.5, -.053), (r * 1.5, -.045), (r, -.041),
          (r * 1.35, -.036), (r, -.028), (0, -.026)]
    out.append((*m.outward(*m.lathe(pr, 9)), KEY))
    # the bit: a plate with wards cut out of it, no two alike
    y1, y0, w = -length + .066, -length + .012, .046
    cuts = [[(.40, .30, .70), (.75, .0, .24)], [(.35, .55, .85), (.35, .12, .34)], [(.55, .36, .62)], [(.30, .10, .30), (.62, .5, .74), (.30, .86, 1.0)], [(.45, .20, .44), (.45, .62, .80)]][teeth % 5]
    ys = sorted({0.0, 1.0, *[c for q in cuts for c in q[1:]]})
    for lo, hi in zip(ys[:-1], ys[1:]):
        reach = min([1.0] + [c[0] for c in cuts if c[1] <= lo + 1e-6 and hi <= c[2] + 1e-6])
        out.append((*m.box((w * reach, (y1 - y0) * (hi - lo) + .0006, .0085), .0014, (flip * (r * .6 + w * reach / 2), y0 + (y1 - y0) * (lo + hi) / 2, 0)), KEY))
    return out
