"""What shots can break in Arena I: urns, husks, tally slabs, braziers, cages, bones.

Every breakable `<piece>` comes with
    <piece>_hurt        cracked or bent, shown once it has taken a hit or two (not bones: one hit)
    <piece>_shard_<k>   its parts, modelled where they sat; the game throws them (game/src/breakables.cpp)
    <piece>_rest        what stays on the ground
"""
import math

import numpy as np
from kit_lib import *

PI = math.pi
IRON = (.95, .93, .92)
INK = (.035, .033, .045)


def rnd(seed):
    return np.random.default_rng(seed)


class Thing:
    """A breakable made of parts in its own space; parts of one group fly off together."""

    def __init__(self, name, reach=.6):
        self.name, self.reach = name, reach
        self.whole, self.groups = [], {}

    def add(self, group, m, mat, tint=(1, 1, 1), loc=(0, 0, 0), rot=(0, 0, 0), **kw):
        part = (move(m, loc, rot), mat, tint, kw)
        self.whole.append(part)
        if group is not None:
            self.groups.setdefault(group, []).append(part)

    def shatter(self, group, seeds, inner):
        """Replaces a group (closed meshes) by the cells around `seeds`. `inner`: tint of a fresh break."""
        solids = self.groups.pop(group)
        for k, cell in enumerate(fracture([s[0] for s in solids], seeds)):
            for which, outer, broken in cell:
                _, mat, tint, kw = solids[which]
                own = self.groups.setdefault(f'{group}{k:02d}', [])
                own.append((outer, mat, tint, kw))
                own.append((broken, mat, tuple(np.array(tint) * inner), dict(sharp=20)))

    def centre(self, group):
        v = np.concatenate([m[0][m[1]].reshape(-1, 3) for m, *_ in self.groups[group] if len(m[1])])
        return (v.min(0) + v.max(0)) / 2

    def piece(self, suffix, parts):
        p = Piece(self.name + suffix, reach=self.reach)
        for m, mat, tint, kw, *at in parts:
            r, d = at if at else (np.eye(3), np.zeros(3))
            p.add(m, mat, tint, rot=r, loc=d, **kw)
        return p

    def moved(self, group, r=np.eye(3), shift=(0, 0, 0)):
        """The group's parts turned by `r` about its centre, then shifted."""
        c = self.centre(group)
        return [(*part, r, c + np.array(shift) - r @ c) for part in self.groups[group]]

    def laid(self, group, at, yaw, face, tilt=0.0, sink=.012):
        """The group lying on the ground at (x, z): its direction `face` turned to the sky."""
        up = np.array(Vector(face).rotation_difference(Vector((0, 1, 0))).to_matrix())
        r = euler((tilt, yaw, 0)) @ up
        c = self.centre(group)
        low = min(((m[0][m[1]].reshape(-1, 3) - c) @ r.T)[:, 1].min() for m, *_ in self.groups[group] if len(m[1]))
        return [(*part, r, np.array([at[0], -low - sink, at[1]]) - r @ c) for part in self.groups[group]]

    def pieces(self, hurt, rest, stay=(), flying=None):
        """`stay`: groups that are part of the rest and never fly. `flying`: groups to throw instead of the whole ones."""
        out = [self.piece('', self.whole)]
        if hurt is not None:
            out.append(self.piece('_hurt', hurt))
        out.append(self.piece('_rest', rest))
        flying = {g: parts for g, parts in (flying or self.groups).items() if g not in stay}
        return out + [self.piece(f'_shard_{k:02d}', parts) for k, parts in enumerate(flying.values())]


def curve(points, n):
    """A Catmull-Rom curve through 2D points, `n` samples evenly spaced along it."""
    p = np.array(points, float)
    q = np.concatenate((2 * p[:1] - p[1:2], p, 2 * p[-1:] - p[-2:-1]))
    out = []
    for i in range(1, len(q) - 2):
        for t in np.linspace(0, 1, 12, endpoint=False):
            a, b, c, d = q[i - 1:i + 3]
            out.append(.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    out = np.array(out + [p[-1]])
    s = np.concatenate(([0], np.cumsum(np.linalg.norm(np.diff(out, axis=0), axis=1))))
    return np.stack([np.interp(np.linspace(0, s[-1], n), s, out[:, k]) for k in range(2)], 1)


def puddle(radius, seed, height=.022):
    """Spilt ink: a low dome whose rim dips under the ground, so the ground draws its outline."""
    n, rings = 72, 7
    a = np.arange(n) / n * 2 * PI
    edge = radius * (.45 + 1.1 * fbm(np.stack((np.cos(a), np.sin(a), a * 0), 1) + 3, 1.1, seed, 2))
    v = [np.array([[0, height, 0]])]
    for i in range(1, rings + 1):
        t = i / rings
        v.append(np.stack((np.cos(a) * edge * t, np.full(n, height * (1 - t ** 4) - .012 * t ** 6), np.sin(a) * edge * t), 1))
    k = np.arange(n)
    k2 = (k + 1) % n
    f = [np.stack((k * 0, 1 + k2, 1 + k), 1)]
    for i in range(rings - 1):
        b, t = 1 + i * n, 1 + (i + 1) * n
        f += [np.stack((b + k, b + k2, t + k2), 1), np.stack((b + k, t + k2, t + k), 1)]
    return np.concatenate(v), np.concatenate(f)


# ---- Urns: clay for the ashes, long since filled with ink ---------------------------------------------------

def urn(name, outline, rings, seed, mouth, level, tint, handles=0, lid=None, cells=13, gone=1, band=None, runs=4, stump=.10):
    """`outline`: (r, y) up the outside, over the lip and down the inside. `mouth`: radius of the ink at `level`."""
    r = rnd(seed)
    t = Thing(name, reach=.5)
    height = max(y for _, y in outline)
    lean = r.uniform(0, 2 * PI)

    def hand(a, rr, y):   # thrown by hand: never quite round
        c = np.stack((np.cos(a), np.full(len(a), y * 3), np.sin(a)), 1)
        return rr * (1 + .022 * np.cos(a - lean - y * 2) + .035 * (fbm(c, 1.3, seed) - .5)) + .0018 * math.sin(y * 210)

    # Ink has run over the lip for centuries: broad stains, then the thick runs themselves.
    where = r.uniform(0, 2 * PI, runs)
    drop = height * r.uniform(.3, .8, runs)

    def stained(p, n):
        a = np.arctan2(p[:, 2], p[:, 0])
        radial = (n[:, [0, 2]] * p[:, [0, 2]]).sum(1) > -.02
        s = np.zeros(len(p))
        for w, d in zip(where, drop):
            off = abs((a - w + PI) % (2 * PI) - PI) * np.hypot(p[:, 0], p[:, 2])
            wide = .055 * (1 - .6 * np.clip((height - p[:, 1]) / d, 0, 1)) * (.6 + fbm(p, 9, seed + 1))
            s = np.maximum(s, smooth(1.25, .6, off / np.maximum(wide, .005)) * smooth(d * 1.1, d * .8, height - p[:, 1]))
        s = np.where(radial, s, 1.0)                                                  # all of the inside
        s = np.maximum(s, smooth(.03, .0, height - p[:, 1]) * .8)                     # and the lip
        return 1 - s[:, None] * (1 - np.array(INK) * 3), s * .85

    body = curve(outline, rings)
    # both ends close on the axis, under the foot and on the inner floor
    t.add('body', lathe(body, 44, hand), 'clay', tint, sharp=50, uv=('cyl', .27), paint=stained)
    if band:
        rr, y = band
        a = np.linspace(0, 2 * PI, 97)
        q = hand(a, np.full(97, rr), y)
        t.add('body', tube(np.stack((np.cos(a) * q, np.full(97, y), np.sin(a) * q), 1), .011 + .0045 * np.sin(a * 48), 5), 'clay', tuple(np.array(tint) * .86), sharp=70, paint=stained)
    for k in range(handles):
        a = lean + .6 + k * 2 * PI / handles
        d = np.array([math.cos(a), 0, math.sin(a)])
        up = np.array([0, 1, 0])
        path = {2: [(.225, .715), (.30, .75), (.335, .83), (.305, .905), (.22, .925), (.125, .90)],
                3: [(.27, .40), (.345, .425), (.365, .475), (.33, .52), (.255, .515)]}[handles]
        t.add('body', tube(np.stack([d * x + up * y for x, y in curve(path, 13)]), np.interp(np.arange(13), [0, 6, 12], [.026, .017, .023]), 7), 'clay', tint, sharp=70, paint=stained)
    if lid is not None:
        m = lathe(curve(lid, 22), 32, hand)
        t.add('lid', m, 'clay', tuple(np.array(tint) * .92), loc=(.018, 0, .01), rot=(.05, 0, -.075), sharp=50, uv=('cyl', .2), paint=lambda p, n: (np.ones((len(p), 1)), np.zeros(len(p))))
    t.add(None, lathe([(mouth, level - .01), (mouth, level)], 24), 'clay', INK, wet=1.0, ao=1.0)
    side = body[:np.argmax(body[:, 1])]
    for w, d in zip(where, drop):
        ys = np.linspace(height - .004, height - d, 12)
        rs = np.interp(ys, side[:, 1], side[:, 0])
        w = w + np.cumsum(r.normal(0, .02, 12))
        q = hand(w, rs, .5) + .001
        thick = np.interp(np.arange(12), [0, 2, 9, 10.6, 11], [.013, .009, .006, .011, .002])
        t.add('body', tube(np.stack((np.cos(w) * q, ys, np.sin(w) * q), 1), thick, 6), 'clay', INK, sharp=70, wet=1.0)

    outer = np.array([(math.cos(a) * q, y, math.sin(a) * q) for a in np.linspace(0, 2 * PI, 40) for q, y in side if y > stump * 2.2])
    seeds = spread(outer, cells, seed + 3, [(0, stump, 0)])
    t.shatter('body', seeds, (1.15, 1.0, .86))
    base = 'body00'
    names = [g for g in t.groups if g not in (base, 'lid')]
    high = sorted(names, key=lambda g: -t.centre(g)[1])
    out = lambda g: t.centre(g) * [1, 0, 1] / max(np.linalg.norm(t.centre(g) * [1, 0, 1]), 1e-3)
    hurt = t.moved(base)
    for g in names:
        if g not in high[1:1 + gone]:
            push = r.uniform(.002, .009) + .012 * t.centre(g)[1] / height
            hurt += t.moved(g, euler(r.normal(0, .035, 3)), out(g) * push + [0, r.uniform(-.003, .004), 0])
    if lid is not None:
        hurt += t.moved('lid', euler((.12, .3, -.22)), (.05, .004, .02))
    rest = t.moved(base) + [(puddle(.62, seed + 5), 'clay', INK, dict(wet=1.0, ao=1.0, sharp=180)), (puddle(.2, seed + 6), 'clay', INK, dict(wet=1.0, ao=1.0, sharp=180), np.eye(3), np.array([.62, 0, -.3]))]
    for k, g in enumerate(r.permutation(names)[:7]):
        a, d = k * .9 + r.uniform(0, .5), r.uniform(.30, .72)
        rest += t.laid(g, (math.cos(a) * d, math.sin(a) * d), r.uniform(0, 6), out(g) * r.choice([-1, 1]) + [0, .15, 0], r.normal(0, .08))
    return t.pieces(hurt, rest, (base,))


def urns():
    tall = [(.02, .0), (.128, .0), (.136, .018), (.125, .045), (.098, .066), (.112, .10), (.172, .175), (.232, .29), (.270, .42), (.282, .54), (.268, .65), (.222, .745),
            (.158, .81), (.121, .85), (.112, .89), (.124, .917), (.160, .934), (.177, .952), (.171, .972), (.146, .978),
            (.116, .955), (.093, .915), (.090, .865), (.120, .82), (.190, .745), (.240, .65), (.254, .54), (.243, .42), (.204, .30), (.142, .20), (.07, .15), (.01, .145)]
    squat = [(.02, .0), (.165, .0), (.176, .02), (.170, .04), (.215, .085), (.272, .17), (.303, .27), (.305, .36), (.280, .45), (.232, .52), (.196, .548),
             (.190, .565), (.206, .585), (.222, .60), (.218, .615), (.200, .62),
             (.176, .60), (.166, .57), (.175, .535), (.215, .50), (.258, .43), (.279, .35), (.277, .27), (.248, .185), (.19, .115), (.10, .08), (.01, .076)]
    lid = [(.01, .612), (.15, .612), (.205, .618), (.222, .632), (.212, .650), (.150, .672), (.075, .686), (.038, .694), (.030, .706), (.042, .722), (.046, .738), (.030, .752), (.004, .756)]
    return (urn('urn_0', tall, 58, 201, .091, .885, (.98, .93, .88), handles=2, band=(.265, .665))
            + urn('urn_1', squat, 50, 217, .150, .585, (.86, .84, .82), handles=3, lid=lid, band=(.287, .435), runs=3, cells=12, stump=.08))


# ---- Relics: what the Pit's neglect left standing ------------------------------------------------------------

HUSK = 1.36   # big enough for an Imp folded up in it; breakables.cpp and prop_shapes.cpp know the size


def husks():
    """husk_0 is empty: the split in its back stands open. husk_1 still holds an Imp: the same body, the split only a seam."""
    return husk('husk_0', 1.0) + husk('husk_1', .24)


def husk(name, gape):
    """The shell a forgotten soul leaves when it collapses inward into an Imp: huddled, split along the back.
    `gape`: how far the split has opened."""
    parts = [tube([(0, .16, -.21), (0, .34, -.25), (0, .50, -.17), (0, .585, -.03), (0, .575, .09)], [.150, .142, .160, .128, .066], 14),
             move(ball(.165, 3, (1.08, .92, 1)), (0, .15, -.20)), move(ball(.112, 3, (.86, 1.14, 1.0)), (0, .575, .165), (.95, 0, 0)),
             tube([(-.17, .545, -.05), (0, .575, -.045), (.17, .545, -.05)], [.070, .085, .070], 12)]
    for s in (-1, 1):
        parts += [tube([(s * .095, .14, -.15), (s * .115, .30, .06), (s * .098, .455, .235)], [.098, .086, .064], 12),
                  tube([(s * .098, .455, .235), (s * .088, .26, .275), (s * .080, .05, .255)], [.062, .056, .038], 10),
                  tube([(s * .080, .035, .225), (s * .084, .032, .33), (s * .090, .022, .41)], [.040, .036, .022], 10),
                  tube([(s * .175, .54, -.045), (s * .245, .44, .06), (s * .235, .335, .185)], [.068, .052, .044], 12),
                  tube([(s * .235, .335, .185), (s * .165, .285, .315), (s * .055, .275, .365)], [.043, .038, .030], 10)]
        for k in range(4):   # hands locked around the shins
            parts.append(tube([(s * .07, .292 - k * .016, .365), (s * .005, .290 - k * .016, .385), (-s * .045, .284 - k * .016, .372)], [.013, .013, .008], 6))
    for k in range(10):      # knuckles of the spine
        a = k / 9
        parts.append(move(ball(.023, 2), (0, .20 + .46 * a, -.375 + .33 * max(0, a - .38) ** 1.35)))
    v, f = remesh(join(*parts), .0125)
    v = v + (relax(v, f, 5) - v) * .8
    n = normals((v, f))
    ribs = np.sin(np.arctan2(v[:, 1] - .30, v[:, 2] + .02) * 26) * smooth(.02, .07, abs(v[:, 0])) * smooth(-.10, -.20, v[:, 2]) * smooth(.2, .32, v[:, 1])
    v = v + n * (.0055 * ribs + (fbm(v, 9, 301) - .5) * .020 + (fbm(v, 30, 302, 2) - .5) * .007 - .010 * smooth(.42, .5, 1 - abs(fbm(v, 7, 303) - .5) * 2) * smooth(.9, 1.0, 1 - abs(fbm(v, 7, 303) - .5) * 2))[:, None]
    hollow = [tube([(0, .17, -.21), (0, .34, -.25), (0, .49, -.17), (0, .54, -.09)], [.105, .108, .118, .070], 14)]
    # The split: a jagged leaf from the neck to the small of the back.
    zig = np.array([(.010, .20), (.034, .26), (.012, .30), (.058, .345), (.030, .39), (.066, .44), (.024, .49), (.004, .56), (-.022, .50), (-.050, .45), (-.026, .41), (-.064, .35), (-.030, .31), (-.040, .25)])
    front, back = np.column_stack((zig * [gape, 1], np.full(len(zig), -.17))), np.column_stack((zig * [1.5 * gape, 1], np.full(len(zig), -.55)))
    m = len(zig)
    k = np.arange(m)
    k2 = (k + 1) % m
    wedge = np.concatenate((front, back, [front.mean(0)], [back.mean(0)])), np.concatenate((np.stack((k, k + m, k2 + m), 1), np.stack((k, k2 + m, k2), 1), np.stack((np.full(m, 2 * m), k, k2), 1), np.stack((np.full(m, 2 * m + 1), k2 + m, k + m), 1)))
    a, b, c = (wedge[0][wedge[1][:, i]] for i in range(3))
    if (a * np.cross(b, c)).sum() < 0:
        wedge = wedge[0], wedge[1][:, ::-1]
    shell = decimate(largest(remesh(cut(remesh((v, f), .010), remesh(join(*hollow, wedge), .010)), .010)), 7000)
    shell = shell[0] * HUSK, shell[1]
    line = np.array([(0, .17, -.21), (0, .34, -.25), (0, .48, -.175)])
    core = np.concatenate([np.linspace(a, b, 12) for a, b in zip(line, line[1:])]) * HUSK

    def charred(p, nn):
        d = np.min([np.linalg.norm(p - q, axis=1) for q in core], axis=0)
        inside = smooth(.146, .134, d / HUSK * 1.16 + (fbm(p, 14, 305) - .5) * .012)
        weep = smooth(.62, .74, fbm(p * [1, .35, 1], 8, 306)) * smooth(.14, -.06, p[:, 2]) * .7
        s = np.maximum(inside, weep)
        return 1 - s[:, None] * (1 - np.array(INK) * 2.4), s * .9

    t = Thing(name, reach=.4)
    t.add('body', shell, 'bone', (.56, .52, .50), sharp=48, paint=charred)
    seeds = spread(shell[0][shell[0][:, 1] > .24], 14, 310, [(0, .06, -.14), (.23, .07, .21), (-.23, .07, .21)])
    t.shatter('body', seeds, (1.12, 1.08, 1.02))
    r = rnd(311)
    base = tuple(g for g in ('body00', 'body01', 'body02') if g in t.groups)
    names = [g for g in t.groups if g not in base]
    mid = np.array([0, .41, 0])
    hurt = sum((t.moved(g) for g in base), [])
    lost = max(names, key=lambda g: t.centre(g)[1])
    for g in names:
        if g != lost:
            d = t.centre(g) - mid
            hurt += t.moved(g, euler(r.normal(0, .05, 3)), d / np.linalg.norm(d) * r.uniform(.006, .022) - [0, .006, 0])
    rest = sum((t.moved(g) for g in base), []) + [(puddle(.48, 312), 'clay', INK, dict(wet=1.0, ao=1.0, sharp=180))]
    for k, g in enumerate(r.permutation(names)[:7]):
        a, d = k * .9 + r.uniform(0, .5), r.uniform(.42, .88)
        rest += t.laid(g, (math.cos(a) * d, math.sin(a) * d), r.uniform(0, 6), (t.centre(g) - mid) * r.choice([-1, 1]), r.normal(0, .1))
    return t.pieces(hurt, rest, base)


def tally():
    """A Warden's count of the souls it should have sent on. It lost interest in the seventh row."""
    w, h, d = .92, 1.36, .19
    chip = lambda x, z: np.where(x > .12, 1.30 - (x - .12) * 1.15, 1.34)
    slab = wear(move(box(w, h, d, .012), (0, h / 2 - .1, 0)), 401, .024, chips=22, chip=.13, rough=.005, tris=2600, broken=chip)
    r = rnd(402)
    strokes, slashes, lines = [], [], []
    face = d / 2
    for row in range(7):
        y = 1.10 - row * .128
        for group in range(4):
            x0 = -.375 + group * .197 + r.normal(0, .004) * (1 + row * .4)
            if row == 6 and group > 1:
                break
            count = 3 if row == 6 and group == 1 else 5
            for k in range(min(count, 4)):
                x, slope, tall = x0 + k * .034 + r.normal(0, .002 + .0008 * row), r.normal(0, .03 + .018 * row), .088 * r.uniform(.86, 1.08)
                if y + tall / 2 > chip(np.array([x + .03]), 0)[0] - .07:
                    continue
                strokes.append(move(box(.015, tall, .015), (x, y, face + .001), (0, PI / 4, 0)))
                strokes[-1] = move((strokes[-1][0] - [x, y, 0], strokes[-1][1]), (x, y, 0), (0, 0, slope))
                lines.append((x - math.sin(slope) * tall / 2 * -1, y - tall / 2, x - math.sin(slope) * tall / 2, y + tall / 2))
            if count == 5 and y + .05 < chip(np.array([x0 + .13]), 0)[0] - .07:
                a, b = (x0 - .022, y - .026), (x0 + .124, y + .028 + r.normal(0, .006))
                ang, long = math.atan2(b[1] - a[1], b[0] - a[0]), math.hypot(b[0] - a[0], b[1] - a[1])
                m = move(box(long, .015, .015), (0, 0, 0), (PI / 4, 0, 0))
                slashes.append(move(m, ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2, face + .001), (0, 0, ang)))
                lines.append((*a, *b))
    slab = cut(slab, join(*strokes), join(*slashes), crossing=True)
    lines = np.array(lines)

    def soot(p, n):   # centuries of dirt sit in the cuts
        a, b = lines[:, :2], lines[:, 2:]
        q = p[:, None, :2] - a[None]
        ab = b - a
        u = np.clip((q * ab).sum(2) / (ab * ab).sum(1), 0, 1)
        near = np.linalg.norm(q - u[..., None] * ab, axis=2).min(1) < .0135
        s = (near & (p[:, 2] > face - .03) & (n[:, 2] < .93)) * .78
        run = smooth(.60, .72, fbm(p * [1, .12, 1], 9, 403)) * smooth(.3, 1.0, p[:, 1]) * .45     # ink wept down the face
        return 1 - np.maximum(s, run)[:, None] * (1 - np.array(INK) * 3), run

    t = Thing('tally', reach=.5)
    t.add('body', slab, 'limestone', (.80, .79, .77), sharp=32, paint=soot)
    for k, (x, z, s) in enumerate(((-.40, .16, .30), (-.05, .20, .34), (.36, .15, .27), (.30, -.18, .33), (-.22, -.19, .36))):   # packing stones
        t.add('foot', rock(410 + k, (s, s * .7, s * .8), 8, 150), 'limestone', (.70, .69, .67), loc=(x, .04, z), rot=(0, k * 1.3, 0))
    front = np.array([(x, y, 0) for x in np.linspace(-.4, .4, 20) for y in np.linspace(.42, 1.25, 30)])
    t.shatter('body', spread(front, 11, 420, [(-.2, .12, 0), (.24, .14, 0)]), (1.12, 1.08, 1.0))
    base = ('body00', 'body01', 'foot')
    names = [g for g in t.groups if g not in base]
    corner = max(names, key=lambda g: t.centre(g)[1] + t.centre(g)[0] * .4)
    hurt = sum((t.moved(g) for g in base), [])
    for g in names:
        if g != corner:
            c = t.centre(g) - [0, .5, 0]
            hurt += t.moved(g, euler((r.normal(0, .03), r.normal(0, .02), r.normal(0, .02))), c / np.linalg.norm(c) * r.uniform(.004, .014) * [1, 1, 0] + [0, 0, r.normal(0, .012)])
    rest = sum((t.moved(g) for g in base), [])
    for k, g in enumerate(r.permutation(names)[:6]):
        a, dd = k * 1.05 + r.uniform(0, .4), r.uniform(.45, .85)
        rest += t.laid(g, (math.cos(a) * dd * .9, math.sin(a) * dd), r.uniform(0, 6), (0, 0, r.choice([-1, 1, 1])), r.normal(0, .09), sink=.02)
    return t.pieces(hurt, rest, base)


# ---- Bones ----------------------------------------------------------------------------------------------

def femur(length, seed):
    r = .033
    m = join(tube([(-length / 2, 0, 0), (-length / 4, .012, 0), (0, .018, 0), (length / 4, .012, 0), (length / 2, 0, 0)], [r * 1.15, r * .85, r * .8, r * .85, r * 1.2], 10),
             move(ball(r * 1.5, 2), (length / 2, 0, r * .8)), move(ball(r * 1.35, 2), (length / 2, 0, -r * .8)),
             move(ball(r * 1.55, 2), (-length / 2, .01, r * .9)), move(ball(r * 1.15, 2), (-length / 2 + .02, 0, -r * .8)))
    return decimate(remesh(m, .011), 420)


def skull(seed):
    """A horned lesser-demon skull, 0.42 m long, face toward +Z, resting on its jaw."""
    head = join(move(ball(.155, 3, (1, .95, 1.12)), (0, .21, -.05)), move(ball(.10, 3, (1.05, .8, 1.2)), (0, .13, .10)),
                move(box(.15, .07, .16, .02, 2), (0, .075, .15)), move(ball(.05, 2, (1.2, .7, 1)), (.09, .17, .09)), move(ball(.05, 2, (1.2, .7, 1)), (-.09, .17, .09)),
                move(box(.23, .035, .06, .012, 2), (0, .235, .095)))
    head = remesh(head, .013)
    head = cut(head, move(ball(.044, 2, (1.1, .95, 1.3)), (.062, .185, .15)), move(ball(.044, 2, (1.1, .95, 1.3)), (-.062, .185, .15)),
               move(ball(.024, 2, (.8, 1.3, 1.5)), (0, .12, .215)), move(box(.12, .012, .1), (0, .066, .20)))
    v, f = remesh(head, .009)
    v = v + normals((v, f)) * ((fbm(v, 26, seed) - .5) * .008)[:, None]
    return decimate((v, f), 1500)


def bones(name, count, skulls, spread, seed):
    t = Thing(name, reach=.35)
    r = rnd(seed)
    tone = lambda: tuple(np.array([.98, .93, .80]) * r.uniform(.72, 1.0))
    for k in range(count):
        a, d = r.uniform(0, 2 * PI), r.uniform(0, spread)
        t.add(f'femur{k}', femur(r.uniform(.38, .66), k), 'bone', tone(), loc=(math.cos(a) * d, .04 + .03 * (k % 3), math.sin(a) * d), rot=(r.uniform(0, 6), r.uniform(0, PI), r.normal(0, .08)))
    for k in range(count):
        a, d, s = r.uniform(0, 2 * PI), r.uniform(0, spread), r.uniform(.16, .24)
        arc = [(math.cos(q) * s, .012 * math.sin(3 * q), math.sin(q) * s * 1.2) for q in np.linspace(.2, 2.6, 9)]
        t.add(f'rib{k // 2}', tube(arc, np.linspace(.013, .007, 9), 6), 'bone', tone(), loc=(math.cos(a) * d, .025, math.sin(a) * d), rot=(r.normal(0, .3), r.uniform(0, 6), r.normal(0, .3)))
    for k in range(skulls):
        a, d = r.uniform(0, 2 * PI), spread * r.uniform(.25, .7)
        yaw, tilt = r.uniform(-1.2, 1.2), r.normal(0, .18)
        at = (math.cos(a) * d, 0, math.sin(a) * d)
        t.add(f'skull{k}', skull(seed + k), 'bone', (.95, .90, .78), loc=at, rot=(tilt, yaw, r.normal(0, .15)))
        for s in (-1, 1):
            horn = [(s * (.10 + .17 * math.sin(q)), .28 + .13 * q, -.06 - .16 * q * q) for q in np.linspace(0, 1.5 if k or s > 0 else .8, 9)]
            t.add(f'skull{k}', tube(horn, np.linspace(.034, .006, 9), 8), 'bone', (.42, .38, .33), loc=at, rot=(tilt, yaw, 0))
    if name == 'cage_bones':   # stays with the cage's floor, or falls out of the hanging one
        return [t.piece('', t.whole)] + [t.piece(f'_shard_{k:02d}', parts) for k, parts in enumerate(t.groups.values())]
    # What is left: snapped lengths, splinters and one half of a skull.
    rest = []
    for k in range(count + 3):
        a, d, long = r.uniform(0, 2 * PI), r.uniform(.1, spread * 1.25), r.uniform(.3, .5)
        m = fracture([femur(long, k + 40)], [(-long * r.uniform(.2, .35), r.normal(0, .02), 0), (long * .3, r.normal(0, .02), 0)])[k % 2]
        for _, outer, broken in m:
            at = euler((r.uniform(0, 6), r.uniform(0, 6), r.normal(0, .08))), np.array([math.cos(a) * d, .022, math.sin(a) * d])
            rest += [(outer, 'bone', tone(), {}, *at), (broken, 'bone', (.6, .5, .4), {}, *at)]
    for k in range(count * 2):
        a, d, s = r.uniform(0, 2 * PI), r.uniform(0, spread * 1.3), r.uniform(.05, .13)
        rest.append((rod((-s / 2, 0, 0), (s / 2, 0, 0), .011, 5, .002), 'bone', tone(), dict(sharp=60), euler((0, r.uniform(0, 6), r.normal(0, .15))), np.array([math.cos(a) * d, .012, math.sin(a) * d])))
    if skulls:
        for _, outer, broken in fracture([skull(seed)], [(-.08, .2, 0), (.08, .22, .03)])[0]:
            at = euler((.4, 1.1, 1.2)), np.array([.3, .02, -.15])
            rest += [(outer, 'bone', (.95, .90, .78), {}, *at), (broken, 'bone', (.55, .46, .38), {}, *at)]
    return t.pieces(None, rest)


# ---- Iron --------------------------------------------------------------------------------------------

def leaning(angle, base, yaw=0.0):
    """Bends everything above `base` over by `angle` (reached 0.5 m higher)."""
    def f(v):
        k = smooth(base, base + .5, v[:, 1]) * angle
        x, z = v[:, 0] * math.cos(yaw) + v[:, 2] * math.sin(yaw), -v[:, 0] * math.sin(yaw) + v[:, 2] * math.cos(yaw)
        y = v[:, 1] - base
        x, y = x * np.cos(k) + y * np.sin(k), -x * np.sin(k) + y * np.cos(k)
        return np.stack((x * math.cos(yaw) - z * math.sin(yaw), y + base, x * math.sin(yaw) + z * math.cos(yaw)), 1)
    return f


def bent(parts, f):
    return [((f(m[0]), m[1]), mat, tint, kw) for m, mat, tint, kw in parts]


def coal_bed(seed=3):
    r = rnd(seed)
    out = []
    for k in range(34):
        a, d = r.uniform(0, 2 * PI), math.sqrt(r.random()) * .48
        s = r.uniform(.10, .19)
        out.append(move(rock(300 + k, (s, s * .8, s), 7, 44), (math.cos(a) * d, 1.17 + .09 * (1 - d / .5) + r.uniform(0, .03), math.sin(a) * d), (r.uniform(0, 6), r.uniform(0, 6), 0)))
    return out


def brazier():
    """Tripod fire bowl, rim at 1.3 m; `coals` are a piece of their own, as they glow."""
    t = Thing('brazier', reach=.9)
    bowl = [(.05, .84), (.24, .87), (.42, .97), (.545, 1.11), (.60, 1.25), (.625, 1.255), (.63, 1.31), (.585, 1.315), (.565, 1.24), (.49, 1.12), (.36, 1.02), (.05, .97)]
    t.add('bowl', lathe(bowl, 36), 'iron', IRON, sharp=30, uv=('cyl', .5))
    for k in range(18):
        a = k * PI / 9
        t.add('bowl', move(ball(.02, 1), (math.cos(a) * .625, 1.28, math.sin(a) * .625)), 'iron', IRON)
    for k in range(3):
        a = k * 2 * PI / 3 + .3
        c, s = math.cos(a), math.sin(a)
        leg = [(.50, 1.02), (.55, .86), (.44, .66), (.30, .46), (.29, .28), (.40, .12), (.52, .03)]
        t.add(f'leg{k}', tube([(c * d, y, s * d) for d, y in leg], [.034, .038, .036, .034, .034, .038, .03], 8), 'iron', IRON, sharp=60)
        t.add(f'leg{k}', move(ball(.055, 2, (1.2, .55, 1.2)), (c * .54, .03, s * .54)), 'iron', IRON)
        t.add('bowl', tube([(c * .60, 1.27, s * .60), (c * .70, 1.32, s * .70), (c * .73, 1.42, s * .73), (c * .67, 1.50, s * .67)], [.03, .026, .02, .004], 7), 'iron', IRON, sharp=60)
    t.add('ring', tube([(math.cos(a) * .285, .40, math.sin(a) * .285) for a in np.linspace(0, 2 * PI, 25)], .022, 6), 'iron', IRON, sharp=60)

    # Hurt: one leg has buckled and the bowl hangs over it, its rim stove in on the far side.
    lean = leaning(.33, .5, .3)

    def dent(v):
        a = np.arctan2(v[:, 2], v[:, 0])
        k = np.exp(-(((a - 3.45 + PI) % (2 * PI) - PI) / .42) ** 2) * smooth(.95, 1.3, v[:, 1]) * smooth(.3, .6, np.hypot(v[:, 0], v[:, 2]))
        v = v - np.stack((np.cos(a) * k * .15, k * .07, np.sin(a) * k * .15), 1)
        return lean(v)

    hurt = bent(t.whole, dent)
    beds = coal_bed()
    coals = Piece('coals', ground=False, reach=.2)
    slumped = Piece('coals_hurt', ground=False, reach=.2)
    for m in beds:
        coals.add(m, 'rock', (.5, .45, .42))
        slumped.add((lean(m[0]) - [0, .01, 0], m[1]), 'rock', (.5, .45, .42))
    # Embers: the coals in handfuls, thrown hot.
    embers = []
    centres = np.array([m[0].mean(0) for m in beds])
    for k in range(8):
        a = k * PI / 4
        near = np.argsort(np.linalg.norm(centres - [math.cos(a) * .33, 1.2, math.sin(a) * .33], axis=1))[:3]
        p = Piece(f'brazier_ember_{k:02d}', ground=False, reach=.2)
        for i in near:
            p.add(beds[i], 'rock', (.5, .45, .42))
        embers.append(p)

    rim = [(math.cos(k * 2 * PI / 5) * .45, 1.15, math.sin(k * 2 * PI / 5) * .45) for k in range(5)]
    t.shatter('bowl', rim, (1.3, 1.25, 1.2))
    r = rnd(505)
    rest = t.laid('leg0', (-.35, .3), .8, (0, 0, 1), sink=.0) + t.laid('bowl00', (.12, -.05), 2.2, (1, .5, 0), .1) + t.laid('bowl02', (-.45, -.42), .4, (.8, -.6, -.6), -.1) + t.laid('ring', (.5, .42), .3, (0, 1, 0), .1, sink=.0)
    ash = puddle(.6, 506, .03)
    rest.append((ash, 'rock', (.16, .155, .15), dict(sharp=180, ao=1.0)))
    for k in range(26):      # the dead coals
        a, d, s = r.uniform(0, 2 * PI), abs(r.normal(0, .42)), r.uniform(.07, .16)
        rest.append((rock(300 + k, (s, s * .8, s), 7, 44), 'rock', (.20, .185, .175), {}, euler((r.uniform(0, 6), r.uniform(0, 6), 0)), np.array([math.cos(a) * d, s * .22, math.sin(a) * d])))
    return t.pieces(hurt, rest) + [coals, slumped] + embers


def cage(variant):
    """0 stands straight, 1 has sprung bars, 2 hangs: nothing carries it but its ring."""
    hangs = variant == 2
    t = Thing(f'cage_{variant}', reach=.9)
    half, top = .8, 2.3
    levels = ((.07, 'floor', .11), (1.18, 'rail', .07), (top - .05, 'roof', .11))
    for y, group, tall in levels:
        for i, s in enumerate((-1, 1)):
            t.add(f'rail{i}' if group == 'rail' else group, box(half * 2 + .13, tall, .05, .008), 'iron', IRON, loc=(0, y, s * (half + .02)))
            t.add(f'rail{i + 2}' if group == 'rail' else group, box(.05, tall, half * 2 + .13, .008), 'iron', IRON, loc=(s * (half + .02), y, 0))
    t.add('floor', box(half * 2, .05, half * 2, .01), 'iron', IRON, loc=(0, .04, 0))
    r = rnd(11 + variant)
    for side in range(4):
        for k in range(8):
            q = -half + (k + .5) * half / 4
            bow = r.normal(0, .02) + (.16 if variant and side == 0 and k in (3, 4) else 0) * (1 if k == 4 else -1)
            name = f'bar{side}{k}'   # they come down one by one
            pts = [(q + bow * math.sin(PI * h), .07 + h * (top - .1), half + r.normal(0, .004)) for h in np.linspace(0, 1, 6)]
            if variant and side == 0 and k == 5:
                pts = pts[:3]
            t.add(name, tube(pts, .021, 7), 'iron', IRON, rot=(0, side * PI / 2, 0), sharp=60, shift=(r.random(), r.random()))
    for i, (x, z) in enumerate(((-1, -1), (-1, 1), (1, -1), (1, 1))):
        t.add(f'post{i}', box(.075, top, .075, .01), 'iron', IRON, loc=(x * half, top / 2, z * half))
        t.add('roof', tube([(x * half, top, z * half), (x * half * .75, top + .2, z * half * .75), (x * .1, top + .36, z * .1), (0, top + .38, 0)], .026, 7), 'iron', IRON, sharp=60)
        for y, group, _ in levels:
            group = f'post{i}' if group == 'rail' else group
            t.add(group, move(ball(.03, 1), (x * (half + .045), y, z * (half - .1))), 'iron', IRON)
            t.add(group, move(ball(.03, 1), (x * (half - .1), y, z * (half + .045))), 'iron', IRON)
    t.add('roof', tube([(math.cos(a) * .1, top + .48 + math.sin(a) * .1, 0) for a in np.linspace(0, 2 * PI, 17)], .02, 6), 'iron', IRON, sharp=60)
    t.add('rail1', box(.16, .22, .07, .015), 'iron', IRON, loc=(.5, 1.18, half + .07))   # lock

    # Hurt: racked sideways, its bars sprung. A hanging one only twists: its ring stays on the chain. The pieces
    # it breaks into are cut from this one, so that nothing jumps when it goes.
    rack = (lambda v: v) if hangs else leaning(.13, .1, .7)
    bend = {}
    for g, parts in t.groups.items():
        push = r.uniform(.03, .13) * r.choice([-1, 1, 1]) if g.startswith('bar') else 0.0
        side = int(g[3]) * PI / 2 if g.startswith('bar') else 0.0
        off = np.array([math.sin(side), 0, math.cos(side)]) * push
        slide = np.array([math.cos(side), 0, -math.sin(side)]) * r.normal(0, .035) * bool(push)

        def spring(v, off=off + slide):
            v = v + np.sin(np.clip((v[:, 1] - .07) / 2.2, 0, 1) * PI)[:, None] * off
            twist = smooth(.1, 2.2, v[:, 1]) * .09
            x, z = v[:, 0] * np.cos(twist) - v[:, 2] * np.sin(twist), v[:, 0] * np.sin(twist) + v[:, 2] * np.cos(twist)
            return rack(np.stack((x, v[:, 1], z), 1))

        if g.startswith('bar'):   # long straight tubes need rings to bend at; they have six
            bend[g] = bent(parts, spring)
        elif g == 'floor':
            bend[g] = parts
        else:
            fine = [((lambda m: remesh_long(m))(m), mat, tint, kw) for m, mat, tint, kw in parts]
            bend[g] = bent(fine, spring)
    hurt = [part for parts in bend.values() for part in parts]
    if not hangs:   # its floor stays where it stood; the rest lies where it falls
        return t.pieces(hurt, t.moved('floor'), ('floor',), bend)
    t.groups['ring'] = [(tube([(math.cos(a) * .1, top + .48 + math.sin(a) * .1, 0) for a in np.linspace(.35, 2.5, 9)], .02, 6), 'iron', IRON, dict(sharp=60))]
    return t.pieces(hurt, t.moved('ring'), (), bend)   # torn off below the ring


def remesh_long(m, step=.4):
    """Adds cross-sections to long boxes, so they can bend."""
    v, f = m
    if np.ptp(v[:, 1]) < 1.0:
        return m
    bm = bmesh.new()
    vs = [bm.verts.new(q) for q in v]
    for t in f:
        bm.faces.new([vs[k] for k in t])
    for y in np.arange(v[:, 1].min() + step, v[:, 1].max() - .05, step):
        bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=(0, y, 0), plane_no=(0, 1, 0))
    return from_bm(bm)


def iron():
    return brazier() + cage(0) + cage(1) + cage(2) + bones('bones_0', 7, 1, .75, 41) + bones('bones_1', 9, 2, .85, 57) + bones('cage_bones', 5, 1, .42, 73)
