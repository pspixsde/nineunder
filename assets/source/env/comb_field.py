"""Velmora's Comb as one volume: where its air is, how high its floor lies, what its flesh is like at a point.

Everything in Arena II comes out of this file's numbers: the shell (comb_shell.py), the ground he walks on and
where the props stand (comb_place.py). Metres, +Y up, the hall's middle at (0, 0); the game moves it all by AT.
Plain numpy: no Blender.
"""
import numpy as np

AT = (1000.0, 0.0)          # where the Comb lies in the world (x, z): kCombAt in game/include/comb.hpp
LANDING, HALL, SNOW, SAND, FIRE, QUEEN = range(6)
ZONES = ['landing', 'hall', 'snow', 'sand', 'fire', 'queen']

DROP_R, DROP_FLOOR = 16.5, -44.0


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def mix(a, b, t):
    return a + (b - a) * t


# ---- Noise ---------------------------------------------------------------------------------------------------

N = 64
_rng = np.random.default_rng(90210)
_LAT = _rng.random((N, N, N)).astype('f4')
_CELL = _rng.random((N, N, N, 3)).astype('f4')


def vnoise(p):
    """Smooth value noise, 0 .. 1. `p`: (n, 3)."""
    i = np.floor(p).astype(np.int32)
    f = (p - i).astype('f4')
    f = f * f * f * (f * (f * 6 - 15) + 10)
    i0, i1 = i % N, (i + 1) % N
    x0, y0, z0 = i0.T
    x1, y1, z1 = i1.T
    fx, fy, fz = f.T
    a = mix(mix(_LAT[x0, y0, z0], _LAT[x1, y0, z0], fx), mix(_LAT[x0, y1, z0], _LAT[x1, y1, z0], fx), fy)
    b = mix(mix(_LAT[x0, y0, z1], _LAT[x1, y0, z1], fx), mix(_LAT[x0, y1, z1], _LAT[x1, y1, z1], fx), fy)
    return mix(a, b, fz)


def fbm(p, octaves=3):
    out, amp, total = 0.0, .5, 0.0
    for k in range(octaves):
        out = out + vnoise(p * 2.03 ** k + 17.3 * k) * amp
        total += amp
        amp *= .5
    return out / total


def cells(p):
    """Voronoi: distance to the nearest point and to the border with the next cell, and a number per cell."""
    i = np.floor(p).astype(np.int32)
    f = (p - i).astype('f4')
    n = len(p)
    f1, f2 = np.full(n, 9., 'f4'), np.full(n, 9., 'f4')
    who = np.zeros(n, 'f4')
    for dx in (-1, 0, 1):
        for dy in (-1, 0, 1):
            for dz in (-1, 0, 1):
                j = (i + (dx, dy, dz)) % N
                c = _CELL[j[:, 0], j[:, 1], j[:, 2]]
                d = np.sqrt((((c * .86 + .07) + np.array((dx, dy, dz), 'f4') - f) ** 2).sum(1))
                near = d < f1
                f2 = np.where(near, f1, np.minimum(f2, d))
                f1 = np.where(near, d, f1)
                who = np.where(near, c[:, 0], who)
    return f1, f2 - f1, who


def hexes(u, v, size):
    """Hexagon tiling, `size` from side to side: distance in from the nearest side (0 on it, .5 in the middle), and a number per cell."""
    q = np.stack((u, v), 1) / size
    r = np.array((1.0, 1.7320508))
    a = (q + .5 * r) % r - .5 * r
    b = q % r - .5 * r
    pick = (a ** 2).sum(1) < (b ** 2).sum(1)
    g = np.where(pick[:, None], a, b)
    k = np.abs(g)
    edge = .5 - np.maximum(k @ (r * .5), k[:, 0])
    home = np.round((q - g) * 2).astype(int)
    return edge, _LAT[home[:, 0] % N, home[:, 1] % N, 7]


def folds(p, size):
    """Brain folds: 0 in the furrows, 1 along the middle of the lobes, which wind about and are `size` metres wide."""
    q = np.asarray(p) / size
    q = q * np.pi + 2.1 * np.stack((vnoise(q * .55), vnoise(q * .55 + 17), vnoise(q * .55 + 39)), 1)
    s, c = np.sin(q), np.cos(q)
    g = s[:, 0] * c[:, 1] + s[:, 1] * c[:, 2] + s[:, 2] * c[:, 0]
    return np.clip(np.abs(g) / 1.25, 0, 1) ** .55


# ---- The layout ----------------------------------------------------------------------------------------------

class Room:
    """A round chamber. `cells`: how much of its wall is comb."""

    def __init__(self, zone, x, z, y, r, h, wobble=.08, low=.3, cells=.4):
        self.zone, self.c, self.y, self.r, self.h = zone, np.array((x, z), float), y, r, h
        self.wobble, self.low, self.cells = wobble, low, cells

    def at(self, q):
        d = q - self.c
        a = np.arctan2(d[:, 1], d[:, 0])
        k = self.c[0] * .37 + self.c[1] * .11
        r = self.r * (1 + self.wobble * (.6 * np.sin(2 * a + k) + .5 * np.sin(3 * a + 2.1 * k) + .35 * np.sin(5 * a + k)))
        return np.sqrt((d ** 2).sum(1)), a * self.r, np.full(len(q), self.y), r, np.full(len(q), self.h)

    def box(self):
        r = self.r * (1 + 2 * self.wobble)
        return self.c - r, self.c + r


class Hollow(Room):
    """Velmora's chamber: wide and shallow, with walls that stand up straight, so that her limbs have room (rx, rz: half its size)."""

    def __init__(self, zone, x, z, y, rx, rz, h, wobble=.03, low=.3, cells=.4):
        super().__init__(zone, x, z, y, (rx + rz) / 2, h, wobble, low, cells)
        self.half = np.array((rx, rz), float)

    def at(self, q):
        d, s, y, r, h = super().at(q)
        u = (q - self.c) / np.maximum(d, 1e-3)[:, None]
        return d, s, y, r / self.r * np.maximum((np.abs(u / self.half) ** 3).sum(1), 1e-9) ** (-1 / 3), h

    def box(self):
        r = self.half * (1 + 2 * self.wobble)
        return self.c - r, self.c + r


class Way:
    """A tunnel along points (x, z, floor height, half width, height)."""

    def __init__(self, zone, points, low=.3, cells=.25):
        self.zone, self.low, self.cells = zone, low, cells
        p = np.array(points, float)
        ends = np.concatenate((2 * p[:1] - p[1:2], p, 2 * p[-1:] - p[-2:-1]))
        out = []
        for k in range(1, len(ends) - 2):      # Catmull-Rom, a point every 1.2 m or so
            a, b, c, d = ends[k - 1:k + 3]
            n = max(2, int(np.linalg.norm(c[:2] - b[:2]) / 1.2))
            t = np.linspace(0, 1, n, endpoint=False)[:, None]
            out.append(.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t ** 2 + (3 * b - a - 3 * c + d) * t ** 3))
        self.p = np.concatenate((*out, p[-1:]))
        self.p[:, 2] = np.interp(np.arange(len(self.p)), np.arange(len(self.p)), self.p[:, 2])
        self.s = np.concatenate(([0], np.cumsum(np.linalg.norm(np.diff(self.p[:, :2], axis=0), axis=1))))
        self.length = self.s[-1]

    def at(self, q):
        best = np.full(len(q), 1e9)
        out = np.zeros((len(q), 4))
        for k in range(len(self.p) - 1):
            a, b = self.p[k], self.p[k + 1]
            ab = b[:2] - a[:2]
            t = np.clip(((q - a[:2]) @ ab) / (ab @ ab), 0, 1)
            d = ((q - a[:2] - ab * t[:, None]) ** 2).sum(1)
            hit = d < best
            best = np.where(hit, d, best)
            for c, (u, v) in enumerate(((self.s[k], self.s[k + 1]), (a[2], b[2]), (a[3], b[3]), (a[4], b[4]))):
                out[hit, c] = (u + (v - u) * t)[hit]
        # On the inside of a bend the nearest point jumps from one stretch to the next: how far along he is goes by all that are near.
        total, along = np.zeros(len(q)), np.zeros(len(q))
        near = np.flatnonzero(best < 30 ** 2)
        for k in range(len(self.p) - 1):
            a, b = self.p[k], self.p[k + 1]
            ab = b[:2] - a[:2]
            t = np.clip(((q[near] - a[:2]) @ ab) / (ab @ ab), 0, 1)
            w = np.exp(-np.minimum((((q[near] - a[:2] - ab * t[:, None]) ** 2).sum(1) - best[near]) / 5.0, 60))
            total[near] += w
            along[near] += w * (self.s[k] + (self.s[k + 1] - self.s[k]) * t)
        out[near, 0] = along[near] / total[near]
        return np.sqrt(best), out[:, 0], out[:, 1], out[:, 2], out[:, 3]

    def box(self):
        r = self.p[:, 3].max()
        return self.p[:, :2].min(0) - r, self.p[:, :2].max(0) + r

    def point(self, s):
        """(x, z, y, half width, height) and the direction (x, z) that far along."""
        p = np.array([np.interp(s, self.s, self.p[:, k]) for k in range(5)])
        e = np.array([np.interp(s + .5, self.s, self.p[:, k]) - np.interp(s - .5, self.s, self.p[:, k]) for k in range(2)])
        return p, e / np.linalg.norm(e)


def _layout():
    r = {}
    r['landing'] = Room(LANDING, 0, 100, 5, 13.5, 17, wobble=.10, cells=.25)
    r['hall'] = Room(HALL, 0, 0, 0, 41, 37, wobble=.035, low=.24, cells=.55)
    r['way_in'] = Way(HALL, [(0, 90, 5, 5.4, 8.5), (-5, 80, 4.6, 5.4, 8.6), (-13, 69, 3.2, 6.0, 9.4), (-11, 56, 1.5, 6.4, 10), (-3, 45, .3, 7.4, 12), (0, 36, 0, 8.5, 13)])
    # Ways out of the landing that lead nowhere yet: they close after a bend.
    r['blind_w'] = Way(LANDING, [(-10, 104, 5, 3.6, 6.2), (-19, 107, 5.3, 3.2, 5.4), (-25, 113, 5.9, 2.6, 4.4)])
    r['blind_e'] = Way(LANDING, [(10, 96, 5, 4.2, 7), (20, 93, 4.7, 3.8, 6.2), (28, 97, 4.2, 3.0, 5)])
    r['blind_s'] = Way(LANDING, [(4, 111, 5, 3.2, 5.6), (8, 120, 5.5, 2.8, 4.8), (4, 127, 6.2, 2.2, 3.8)])
    # Snow: climbs, bends back along the hall and ends in the ice.
    r['snow_way1'] = Way(SNOW, [(-31, -17, 0, 8.2, 13), (-46, -25, .5, 7, 11), (-61, -27, 1.6, 7, 11), (-74, -21, 2.6, 8, 12)])
    r['snow_mid'] = Room(SNOW, -83, -14, 3, 15.5, 17, wobble=.10, cells=.35)
    r['snow_way2'] = Way(SNOW, [(-88, -5, 3.2, 7.5, 11), (-100, 9, 4.2, 6.4, 9.5), (-103, 24, 5.6, 6.2, 9), (-94, 38, 7, 6.6, 10), (-86, 50, 8, 8, 12)])
    r['snow_end'] = Room(SNOW, -84, 66, 8.2, 21, 25, wobble=.09, cells=.4)
    # Sand: out over the dunes, down and round to the ribs.
    r['sand_way1'] = Way(SAND, [(-10, -34, 0, 8.6, 13), (-17, -50, -.4, 7.4, 11.5), (-19, -66, -1.4, 7.4, 11), (-22, -78, -2, 9, 13)])
    r['sand_mid'] = Room(SAND, -24, -90, -2.4, 18, 18, wobble=.12, cells=.2)
    r['sand_way2'] = Way(SAND, [(-14, -100, -2.6, 7.5, 12), (-6, -114, -3.4, 7, 10.5), (-12, -129, -4.6, 6.8, 10), (-28, -139, -5.6, 7, 10.5), (-46, -140, -6, 8.4, 13)])
    r['sand_end'] = Room(SAND, -69, -134, -6.4, 24, 25, wobble=.10, cells=.25)
    # Eruption: down between the vents.
    r['fire_way1'] = Way(FIRE, [(31, -17, 0, 8.2, 13), (47, -27, -1, 7, 11), (62, -31, -2.4, 7, 10.5), (74, -29, -3.4, 8, 12)])
    r['fire_mid'] = Room(FIRE, 85, -30, -4, 16, 17, wobble=.12, cells=.2)
    r['fire_way2'] = Way(FIRE, [(94, -38, -4.2, 7.5, 11), (104, -54, -5.4, 6.4, 9.5), (101, -71, -7, 6.3, 9.2), (86, -83, -8.2, 6.6, 10), (72, -92, -9, 8.2, 12)])
    r['fire_end'] = Room(FIRE, 62, -110, -9.4, 22, 24, wobble=.10, cells=.25)
    # The way to Velmora, grown shut at the end of its first part until the branches are done (Comb::setSeal), and her chamber.
    # She hangs in its far wall: QUEEN_AT is her origin (docs/CHARACTERS.md), and she looks back along the way (+z).
    r['queen'] = Way(QUEEN, [(12, -35, 0, 7.6, 12.5), (19, -48, .2, 6.6, 10.5), (25, -57, .4, 6, 9.5)], cells=.5)
    r['queen_in'] = Way(QUEEN, [(25, -57, .4, 6, 9.5), (25, -65, .5, 6.4, 10.5), (23.5, -74, .5, 7.5, 13)], cells=.5)
    r['queen_room'] = Hollow(QUEEN, 23.5, -84.5, .5, 19, 14.5, 27, cells=.5)
    return r


LAYOUT = _layout()
PARTS = list(LAYOUT.values())
SPAWN = (0.0, 100.0)
QUEEN_AT = (23.5, -97.0)


# ---- The plan (everything that depends on x and z only) --------------------------------------------------------

def drop_edge(q):
    """Metres in from the ragged rim of the drop, negative on the floor round it."""
    a = np.arctan2(q[:, 1], q[:, 0])
    ragged = (vnoise(np.stack((np.cos(a) * 3.1 + 9, np.sin(a) * 3.1 + 9, a * 0), 1)) - .5) * 5.2 + \
             (vnoise(np.stack((np.cos(a) * 9 + 30, np.sin(a) * 9 + 30, a * 0), 1)) - .5) * 1.8
    return DROP_R + ragged - np.sqrt((q ** 2).sum(1))


def _canals():
    """The ink's channels: from the puddle outward, forking, as polylines (x, z, half width)."""
    rng = np.random.default_rng(12)
    out = []

    def run(p, a, w, length, forks):
        pts = [(p[0], p[1], w)]
        for k in range(int(length / .7)):
            a += rng.normal(0, .23)
            p = p + .7 * np.array((np.cos(a), np.sin(a)))
            w = max(.10, w * .965)
            pts.append((p[0], p[1], w))
            if forks and k > 2 and rng.random() < .13:
                run(p, a + rng.choice((-1, 1)) * rng.uniform(.5, .9), w * .75, length * .5, forks - 1)
        out.append(np.array(pts))
    for k in range(11):
        a = 2 * np.pi * (k + rng.uniform(-.25, .25)) / 11
        run(np.array(SPAWN) + 2.6 * np.array((np.cos(a), np.sin(a))), a, rng.uniform(.26, .42), rng.uniform(5, 10), 2)
    return out


CANALS = _canals()


def ink_at(q):
    """1 in the puddle and its canals, 0 on dry floor."""
    out = np.zeros(len(q))
    d = q - SPAWN
    r = np.sqrt((d ** 2).sum(1))
    near = r < 16
    if not near.any():
        return out
    a = np.arctan2(d[:, 1], d[:, 0])
    rim = 3.1 + .35 * np.sin(3 * a + 1) + .25 * np.sin(5 * a) + .15 * np.sin(11 * a + 2)
    out = smooth(.35, -.25, r - rim)
    k = np.flatnonzero(near)
    p = q[k]
    best = np.zeros(len(k))
    for line in CANALS:
        for u, v in zip(line[:-1], line[1:]):
            ab = v[:2] - u[:2]
            t = np.clip(((p - u[:2]) @ ab) / (ab @ ab), 0, 1)
            e = np.sqrt(((p - u[:2] - ab * t[:, None]) ** 2).sum(1)) - (u[2] + (v[2] - u[2]) * t)
            best = np.maximum(best, smooth(.16, -.08, e))
    out[k] = np.maximum(out[k], best)
    return out


class Plan:
    """What the parts say at points (x, z): per part its distance, place along it, radius and height; and the floor."""

    def __init__(self, q):
        self.q = q
        n = len(q)
        self.parts = []
        weight, floor = np.zeros(n), np.zeros(n)
        zone_w = np.zeros((len(ZONES), n))
        reach = np.full(n, 1e9)
        for part in PARTS:
            lo, hi = part.box()
            if (q.max(0) < lo - 14).any() or (q.min(0) > hi + 14).any():
                continue
            d, s, y, r, h = part.at(q)
            rel = d / r
            w = smooth(1.5, .55, rel) ** 2 + 1e-5 / (1 + rel ** 4)
            weight += w
            floor += w * y
            zone_w[part.zone] = np.maximum(zone_w[part.zone], smooth(1.6, .8, rel) + 1e-4 / (.2 + rel ** 3) + (.02 if part.zone == HALL else 0) * (rel < 1.3))
            self.parts.append((part, d, s, r, h))
            reach = np.minimum(reach, d - r)
        self.reach = reach                                       # metres outside the nominal walls
        self.zone = zone_w.argmax(0)
        self.zone_w = zone_w / np.maximum(zone_w.sum(0), 1e-9)
        q3 = np.stack((q[:, 0], q[:, 0] * 0, q[:, 1]), 1)
        self.wall = smooth(-4.5, -.5, reach)                     # 1 by the wall
        self.cover = self._cover(q3)
        self.ink = ink_at(q)
        bump = (fbm(q3 * .16 + 3, 3) - .5) * .9 + (vnoise(q3 * .55 + 40) - .5) * .22
        calm = 1 - .85 * smooth(17, 9, np.sqrt(((q - SPAWN) ** 2).sum(1)))
        calm = calm * (1 - .85 * smooth(3, -2, self._hollow(q)))        # she strikes at a level floor
        self.floor = floor / np.maximum(weight, 1e-9) + bump * calm * .55
        z = self.zone_w
        # Snow lies in drifts against the walls, sand in dunes across the way, ash in low heaps.
        self.floor += z[SNOW] * self.cover * (.85 * self.wall + .55 * (vnoise(q3 * .21 + 7) - .3))
        along = q[:, 0] * .81 + q[:, 1] * .58 + 5 * (vnoise(q3 * .07 + 50) - .5)
        phase = (along / 11.5) % 1
        dune = np.where(phase < .72, smooth(0, .72, phase), smooth(1, .72, phase))
        self.floor += z[SAND] * self.cover * (1.25 * (dune - .3) * (.45 + .9 * vnoise(q3 * .09 + 12)) + .6 * self.wall)
        self.floor += z[FIRE] * (.7 * (vnoise(q3 * .19 + 90) - .45) + .35 * self.wall) * self.cover
        self.floor += -.17 * self.ink
        # Bile gathers in the hollows of the hall.
        pool = smooth(.60, .67, vnoise(q3 * .115 + 77) * .8 + .2 * vnoise(q3 * .4 + 5))
        self.bile = pool * (z[HALL] + .8 * z[QUEEN] + .5 * z[LANDING] * (self.ink < .02) * smooth(9, 12, np.sqrt(((q - SPAWN) ** 2).sum(1)))) * smooth(-1.2, -3.2, reach)
        self.drop = drop_edge(q)
        self.bile *= smooth(-1.4, -2.6, self.drop)
        self.floor -= .13 * self.bile
        self.floor += .30 * smooth(-3.2, -.6, self.drop) * smooth(2, 0, self.drop)     # the rim swells a little

    @staticmethod
    def _hollow(q):
        """Metres outside her chamber."""
        d, _, _, r, _ = LAYOUT['queen_room'].at(q)
        return d - r

    def _cover(self, q3):
        """How thick snow, sand or ash lies: none where the hall begins."""
        ways = {SNOW: 'snow_way1', SAND: 'sand_way1', FIRE: 'fire_way1'}
        out = np.zeros(len(q3))
        for zone, name in ways.items():
            hall = np.sqrt((self.q ** 2).sum(1))
            start = smooth(31, 47, hall + 7 * (vnoise(q3 * .24 + 31) - .5))
            out += (self.zone_w[zone] > .35) * start * smooth(.35, .6, self.zone_w[zone])
        return np.clip(out, 0, 1)


# ---- The volume ----------------------------------------------------------------------------------------------

def bare(part, d, r, h, v):
    """Signed distance to one part's own wall."""
    low = part.low * h
    up = h - low
    if isinstance(part, Hollow):
        return (((d / r) ** 3.5 + (np.abs(v - low) / up) ** 3.5) ** (1 / 3.5) - 1) * np.minimum(r, up)
    return (np.sqrt((d / r) ** 2 + ((v - low) / up) ** 2) - 1) * np.minimum(r, up)


def base(plan, k, y):
    """Signed distance to the bare walls (negative: air) at height `y` over the points `k` of the plan."""
    v = y - plan.floor[k]
    air = np.full(len(k), 1e3)
    for part, d, s, r, h in plan.parts:
        a = bare(part, d[k], r[k], h[k], v)
        t = np.clip(.5 + .5 * (air - a) / 2.2, 0, 1)
        air = air + (a - air) * t - 2.2 * t * (1 - t)
    ground = -v
    m = np.clip(.5 + .5 * (air - ground) / 1.1, 0, 1)
    out = ground + (air - ground) * m + 1.1 * m * (1 - m)        # the floor sweeps up into the wall
    shaft = -plan.drop[k] + .8 * smooth(0, -9, y) - 5 * smooth(-10, -40, y)
    shaft = np.maximum(shaft, y - 1.5)
    shaft = np.maximum(shaft, DROP_FLOOR - y)
    t = np.clip(.5 + .5 * (out - shaft) / .9, 0, 1)
    return out + (shaft - out) * t - .9 * t * (1 - t)


def flesh(plan, k, p):
    """How far the flesh stands out from the bare wall at `p`, and what it is there: (metres, web, pit, comb, stone-dry)."""
    v = p[:, 1] - plan.floor[k]
    zone = plan.zone_w[:, k]
    shaft = smooth(-.6, -3, v) * (plan.drop[k] > -3)
    wall = np.maximum(smooth(.25, 2.4, v), shaft)
    # Swollen lobes.
    lobes = fbm(p * .13 + 2, 2) - .5
    out = 1.9 * lobes * wall
    warp = p + 1.7 * np.stack((vnoise(p * .31), vnoise(p * .31 + 20), vnoise(p * .31 + 40)), 1)
    # Cartilage: a net of strands round holes, two sizes, stretched up the wall.
    f1, edge, who = cells(warp * (.42, .27, .42))
    f1b, edge2, who2 = cells(warp * (1.05, .75, 1.05) + 9)
    patch = smooth(.40, .62, vnoise(p * .085 + 60) * .75 + .25 * vnoise(p * .3 + 3))
    low = smooth(7, 1.5, v) * (1 - shaft)                        # it roots in the floor
    net = np.clip(.25 + .75 * patch + .5 * low + .5 * shaft, 0, 1) * (1 - .55 * zone[SAND]) * (1 - .35 * zone[FIRE])
    strand = smooth(.30, .05, edge)
    fine = smooth(.26, .06, edge2) * smooth(.3, .7, patch)
    pit = smooth(.34, .75, edge) * smooth(.30, .75, who + .35 * net)
    out += wall * net * (.75 * strand + .26 * fine - 1.35 * pit)
    # Brain folds where there is no net.
    fold = folds(p, 1.55)
    brain = (1 - net * .8) * wall
    out += .62 * brain * (fold - .6)
    # Ribs: arches round a tunnel, buttresses round a chamber. A part's pattern lies on its own wall only.
    comb = np.zeros(len(k))
    ribs = np.zeros(len(k))
    walls = [bare(part, d[k], r[k], h[k], v) for part, d, s, r, h in plan.parts]
    front = np.min(walls, 0) if walls else 0
    for (part, d, s, r, h), a in zip(plan.parts, walls):
        s, r, h, d = s[k], r[k], h[k], d[k]
        near = smooth(2.6, 1.1, np.abs(a)) * (1 - shaft) * smooth(1.6, .3, a - front)     # its own wall, not one that ends in another's air
        if near.max() < .01:
            continue
        room = isinstance(part, Room)
        around = 2 * np.pi * part.r if room else None
        gap = around / round(around / 11.0) if room else 6.6
        sway = 1.3 * (vnoise(p * .17 + 80) - .5) * 2
        x = ((s + sway) / gap) % 1
        wide = .105 * (1 + .9 * smooth(3.5, .2, v))
        rib = smooth(wide, wide * .25, np.abs(x - .5)) * near
        ribs = np.maximum(ribs, rib * (.75 + .5 * zone[SAND]))
        # Comb: rows of six-sided cells sunk into the wall between the ribs, laid out along the wall and up over it.
        size = 1.95 if room and part.r > 30 else 1.7
        up = np.arctan2(v - part.low * h, d) * (.5 * (r + h) if room else r)
        e, cell = hexes(s + .9 * lobes, up + .6 * lobes, size)
        where = smooth(.50, .58, vnoise(p * .075 + 130 + part.zone) * .8 + .2 * vnoise(p * .21 + 8) + .30 * (part.cells - .4))
        where = where * near * smooth(1.2, 3.0, v) * (1 - rib) * smooth(1.0, .82, v / h)
        if room:                                                 # the pattern does not meet itself behind the room
            where = where * smooth(.6, 2.6, np.pi * r - np.abs(s))
        open_ = smooth(.05, .19, e) * smooth(.06, .16, cell)
        comb = np.maximum(comb, where)
        out = out * (1 - .75 * where) + where * (.25 - (1.35 * open_ * (.45 + .75 * cell)))
        pit = np.where(where > .4, open_ * .9, pit)
    out += ribs * wall * (.95 + .5 * smooth(4, .5, v))
    # The floor: low folds and flat strands, nothing he stumbles over.
    ground = 1 - wall
    soft = 1 - .85 * plan.cover[k]
    out += ground * soft * (.07 * (fold - .6) + .10 * smooth(.16, .03, edge2) + .05 * strand) * (1 - np.maximum(plan.ink[k], plan.bile[k]))
    web = np.clip(np.maximum.reduce([net * np.maximum(strand, fine * .7), ribs, comb * (1 - pit)]), 0, 1)
    out *= 1 - .35 * zone[SNOW] * plan.cover[k] * smooth(6, 0, v)
    return out, web, np.clip(pit * np.maximum(wall * net, comb), 0, 1), comb, fold


def volume(plan, k, y, detail=True):
    p = np.stack((plan.q[k, 0], y, plan.q[k, 1]), 1).astype('f4')
    b = base(plan, k, y)
    if not detail:
        return b
    near = np.abs(b) < 3.4
    if near.any():
        b = b.copy()
        b[near] += flesh(plan, k[near], p[near])[0]
    return b
