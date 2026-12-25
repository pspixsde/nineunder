"""The Wardens' chain snare: the ring its three chains meet in, one link, and the ball at the end of each. The game puts
them together link by link (game/src/game_snare_fx.cpp); the sizes must match kSnareLink and kSnareBall in snare.hpp.
"""
import math

import numpy as np
from kit_lib import *

PI = math.pi
PITCH, BAR = .150, .0195               # from one link to the next; half the thickness of the iron
BALL = .17
STEEL = (.88, .84, .80)
WORN = (1.0, .97, .93)


def _oval(length, width, n):
    """Points round a link's middle line: two straight sides and two half circles, evenly spaced."""
    r, half = width / 2, (length - width) / 2
    full = 4 * half + 2 * PI * r
    out = []
    for s in np.linspace(0, full, n, endpoint=False):
        if s < 2 * half:
            out.append((-half + s, -r, 0))
        elif s < 2 * half + PI * r:
            a = -PI / 2 + (s - 2 * half) / r
            out.append((half + r * math.cos(a), r * math.sin(a), 0))
        elif s < 4 * half + PI * r:
            out.append((half - (s - 2 * half - PI * r), r, 0))
        else:
            a = PI / 2 + (s - 4 * half - PI * r) / r
            out.append((-half + r * math.cos(a), r * math.sin(a), 0))
    return np.array(out)


def link():
    """Bent from a bar and welded shut: thick at the weld in the middle of one side, worn thin and bright where the next
    ones pull at it."""
    p = Piece('snare_link', ground=False)
    pts = _oval(PITCH + 2 * BAR, .104, 26)
    pts = np.concatenate((pts, pts[:1]))
    x, y = pts[:, 0], pts[:, 1]
    weld = np.exp(-(x / .022) ** 2) * (y > 0)
    pull = np.clip((np.abs(x) - .062) / .03, 0, 1)
    p.add(tube(pts, BAR * (1 + .20 * weld - .10 * pull), 8), 'iron', STEEL, sharp=62, ao=.94)
    return p


def ring():
    """In the XZ plane, thick as a wrist, with a stop on either side of every chain."""
    p = Piece('snare_ring', ground=False)
    a = np.linspace(0, 2 * PI, 33)
    p.add(tube([(math.cos(q) * .098, 0, math.sin(q) * .098) for q in a], .031, 10), 'iron', STEEL, sharp=60)
    for k in range(6):
        q = k * PI / 3 + PI / 6
        d = np.array([math.cos(q), 0, math.sin(q)])
        t = np.array([-d[2], 0, d[0]])
        p.add(tube([d * .098 - t * .013, d * .098 + t * .013], .042, 10), 'iron', WORN, sharp=40)
    return p


def shackle_ball():
    """What a prisoner drags behind him, with teeth: a cast ball in two iron straps, blunt spikes where they cross and
    between them, and the eye its chain hangs in at +X."""
    p = Piece('snare_ball', ground=False, reach=.2)
    p.add(wear(ball(BALL * .90, 4), 4100, .013, chips=9, chip=.05, rough=.0035, tris=1100, rounds=5), 'iron', (.70, .66, .63), sharp=50)
    a = np.linspace(0, 2 * PI, 41)
    for u, v in (((1, 0, 0), (0, 1, 0)), ((1, 0, 0), (0, 0, 1))):
        u, v = np.array(u, float), np.array(v, float)
        w = np.cross(u, v)
        rows = []
        for q in a:
            d = u * math.cos(q) + v * math.sin(q)
            rows.append([d * BALL * .86 + w * .030, d * BALL * .965 + w * .030, d * BALL * .985 + w * .022,
                         d * BALL * .985 - w * .022, d * BALL * .965 - w * .030, d * BALL * .86 - w * .030])
        rows = np.array(rows)
        n = rows.shape[1]
        verts = rows[:-1].reshape(-1, 3)
        m = len(rows) - 1
        f = []
        for i in range(m):
            for k in range(n):
                b0, b1 = i * n + k, i * n + (k + 1) % n
                t0, t1 = (i + 1) % m * n + k, (i + 1) % m * n + (k + 1) % n
                f += [(b0, b1, t1), (b0, t1, t0)]
        f = np.array(f)
        c = verts[f].mean(1)
        out = np.cross(verts[f[:, 1]] - verts[f[:, 0]], verts[f[:, 2]] - verts[f[:, 0]])
        inside = (c / np.linalg.norm(c, axis=1)[:, None]) * BALL * .92
        if (out * (c - inside)).sum() < 0:
            f = f[:, ::-1]
        p.add((verts, f), 'iron', STEEL, sharp=30)
    dirs = [(-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1)]
    dirs += [(x * .62, y * .55, z * .55) for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)]
    for k, d in enumerate(dirs):
        d = np.array(d, float)
        d /= np.linalg.norm(d)
        size = 1.0 if k < 5 else .82
        p.add(tube([d * BALL * .86, d * BALL * 1.02, d * (BALL + .058 * size), d * (BALL + .066 * size)],
                   np.array([.036, .031, .0085, .001]) * size, 6), 'iron', WORN, sharp=28)
    p.add(tube([(BALL * .80, 0, 0), (BALL * 1.06, 0, 0)], .040, 10), 'iron', STEEL, sharp=40)
    e = np.linspace(-.25, PI + .25, 15)
    p.add(tube([(BALL * 1.03 + math.sin(q) * .052, math.cos(q) * .036, 0) for q in e], .0155, 7), 'iron', STEEL, sharp=62)
    return p


def snare():
    return [link(), ring(), shackle_ball()]
