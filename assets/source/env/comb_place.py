"""What stands, hangs and shines in Velmora's Comb (Arena II): writes assets/maps/arena_ii.json.

    python assets/source/env/comb_place.py

Places are found on the shape itself (comb_field.py): a prop stands on the floor, hangs from the ceiling or grows out of a
wall wherever that really is. Everything is relative to the hall's middle; Comb::build adds where the Comb lies. All of it
is random with a fixed seed: the same script gives the same file.
"""
import json
import math
from pathlib import Path

import numpy as np

import comb_field as cf
from comb_field import LAYOUT, Plan, Way

ROOT = Path(__file__).resolve().parents[3]
RNG = np.random.default_rng(2027)
OUT = dict(version=5, arena=2, spawn=[*cf.SPAWN, -90.0], props=[], lamps=[], mouths=[], vents=[], drips=[], seal=[], queen=[], places=[], objects=[], creatures=[])
ZONE = cf.ZONES


def r3(v, n=3):
    return [round(float(x), n) for x in v]


# ---- Where things are ----------------------------------------------------------------------------------------

def floor_at(x, z):
    return float(Plan(np.array([[x, z]], float)).floor[0])


def march(p, d, far=40.0, step=.25):
    """From the air at `p` along `d` to the hive: (point, the way back out of the wall), or None."""
    p, d = np.array(p, float), np.array(d, float)
    d /= np.linalg.norm(d)
    t = np.arange(0, far, step)
    q = p + d * t[:, None]
    f = cf.volume(Plan(q[:, [0, 2]]), np.arange(len(q)), q[:, 1])
    hit = np.flatnonzero(f > 0)
    if len(hit) == 0 or hit[0] == 0:
        return None
    k = hit[0]
    u = f[k - 1] / (f[k - 1] - f[k])
    at = q[k - 1] + (q[k] - q[k - 1]) * u
    e = .35
    s = np.array([at + e * a for a in (*np.eye(3), *-np.eye(3))])
    g = cf.volume(Plan(s[:, [0, 2]]), np.arange(6), s[:, 1])
    n = -(g[:3] - g[3:])
    return at, n / max(np.linalg.norm(n), 1e-9)


def turned(y=None, yaw=0.0):
    """Quaternion (x, y, z, w): a piece's +y along `y`, spun by `yaw` radians about itself."""
    y = np.array((0, 1, 0) if y is None else y, float)
    y /= np.linalg.norm(y)
    c = float(y[1])
    if c < -.9999:
        q = np.array((1, 0, 0, 0), float)
    else:
        q = np.array((y[2], 0, -y[0], 1 + c))
        q /= np.linalg.norm(q)
    s = np.array((0, math.sin(yaw / 2), 0, math.cos(yaw / 2)))
    x1, y1, z1, w1 = q
    x2, y2, z2, w2 = s
    return (w1 * x2 + x1 * w2 + y1 * z2 - z1 * y2, w1 * y2 - x1 * z2 + y1 * w2 + z1 * x2,
            w1 * z2 + x1 * y2 - y1 * x2 + z1 * w2, w1 * w2 - x1 * x2 - y1 * y2 - z1 * z2)


def prop(piece, at, turn, zone, scale=1.0, into='props', **more):
    OUT[into].append(dict(piece=piece, at=r3(at), turn=r3(turn, 4), scale=round(float(scale), 3), zone=ZONE[zone], **more))


DIRS = [np.array((math.cos(a) * c, s, math.sin(a) * c)) for s, c in ((0, 1), (.6, .8), (-.6, .8)) for a in np.arange(6) * math.pi / 3] + [np.array((0., 1, 0)), np.array((0., -1, 0))]


def lamp(at, radius, color, power, zone, flicker=0.0):
    at = np.array(at, float)
    for _ in range(4 if flicker == 0 else 0):                    # not so near a wall that it burns a spot into it
        push = np.zeros(3)
        for d in DIRS:
            hit = march(at, d, 3.6, .45)
            if hit is not None:
                push -= d * (3.4 - min(3.4, np.linalg.norm(hit[0] - at)))
        if np.linalg.norm(push) < .3:
            break
        at = at + np.clip(push, -1.2, 1.2)
    LIT.append((*at, .6 * math.sqrt(power)))
    OUT['lamps'].append(dict(at=r3(at, 2), radius=round(float(radius), 1), color=r3(color), power=round(float(power), 2), zone=ZONE[zone], flicker=flicker))


# ---- Light -----------------------------------------------------------------------------------------------------

ASHEN, BILE, PALE, COLD, OCHRE, CRIMSON, WARM = (.86, .76, .72), (.62, .60, .16), (.70, .74, .60), (.50, .72, 1.0), (1.0, .70, .36), (1.0, .085, .040), (1.0, .87, .78)


def along(name, color, power, radius, every=13.0, high=.62, start=6.0):
    """Lamps up along a tunnel, now on one side, now on the other."""
    way = LAYOUT[name]
    side = 1
    for s in np.arange(start, way.length - 3, every):
        (x, z, y, r, h), d = way.point(s)
        lamp((x - d[1] * side * r * .55, y + h * high, z + d[0] * side * r * .55), radius, color, power, way.zone)
        side = -side


def around(name, color, power, radius, n, at=.68, high=.5, turn=0.0):
    room = LAYOUT[name]
    for k in range(n):
        a = turn + 2 * math.pi * k / n
        lamp((room.c[0] + math.cos(a) * room.r * at, room.y + room.h * high, room.c[1] + math.sin(a) * room.r * at), radius, color, power, room.zone)


def mouth(name, color, power, radius, s=7.0, high=.55):
    """The light that stands in the mouth of a way and tells from afar where it goes."""
    (x, z, y, r, h), _ = LAYOUT[name].point(s)
    lamp((x, y + h * high, z), radius, color, power, LAYOUT[name].zone)


def haze_in(name, color, size, s=9.0):
    """Bright haze in the mouth of a way, seen from the hall."""
    (x, z, y, r, h), _ = LAYOUT[name].point(s)
    OUT['mouths'].append(dict(at=r3((x, y + h * .42, z), 2), color=r3(color), size=size, zone=ZONE[LAYOUT[name].zone]))


def light():
    haze_in('snow_way1', (.42, .55, .74), 11)
    haze_in('sand_way1', (.60, .42, .19), 11)
    haze_in('fire_way1', (.070, .023, .018), 11)
    haze_in('queen', (.030, .018, .030), 9)
    x, z = cf.SPAWN
    lamp((x, 17.0, z), 22, PALE, 30, cf.LANDING)
    around('landing', BILE, 5, 9, 3, at=.75, high=.25, turn=.5)
    along('way_in', WARM, 9, 13, every=14)
    around('hall', WARM, 26, 25, 7, at=.80, high=.36, turn=.2)
    around('hall', BILE, 10, 15, 5, at=.86, high=.10, turn=.75)
    mouth('snow_way1', COLD, 46, 24)
    mouth('sand_way1', OCHRE, 46, 24)
    mouth('fire_way1', CRIMSON, 20, 22)
    for name in ('snow_way1', 'snow_way2'):
        along(name, COLD, 15, 17, start=16 if name.endswith('1') else 5)
    around('snow_mid', COLD, 20, 20, 4)
    around('snow_end', COLD, 26, 24, 5)
    lamp((-84, 26, 66), 30, (.62, .80, 1.0), 44, cf.SNOW)
    for name in ('sand_way1', 'sand_way2'):
        along(name, OCHRE, 15, 17, start=16 if name.endswith('1') else 5)
    around('sand_mid', OCHRE, 20, 22, 4)
    around('sand_end', OCHRE, 26, 26, 5)
    for name in ('fire_way1', 'fire_way2'):
        along(name, CRIMSON, 5, 13, start=16 if name.endswith('1') else 5, high=.25)
        along(name, ASHEN, 8, 15, start=10, high=.7)
    around('fire_mid', CRIMSON, 6, 16, 3, high=.2)
    around('fire_mid', ASHEN, 14, 20, 4, high=.6)
    around('fire_end', CRIMSON, 8, 18, 4, high=.2)
    around('fire_end', ASHEN, 18, 26, 5, high=.55)
    mouth('queen', (.62, .42, .56), 9, 15, s=9)
    # Her chamber: ashen from above her, violet at the sides, and enough low in front that he sees where he steps.
    along('queen_in', (.62, .42, .56), 9, 14, every=9, start=8)
    x, z = cf.QUEEN_AT
    lamp((x, 23, z + 17), 30, (.86, .74, .78), 40, cf.QUEEN)
    for s in (-1, 1):
        lamp((x + s * 14, 12, z + 9), 22, (.55, .40, .80), 26, cf.QUEEN)
        lamp((x + s * 12, 4.5, z + 21), 17, (.80, .58, .62), 16, cf.QUEEN)


# ---- Things ------------------------------------------------------------------------------------------------------

LIT = []                        # lamps, and how much room each wants: nothing hangs right in front of one
TAKEN = []                      # (x, z, radius) of what stands on the floor
WAYS = [w for w in LAYOUT.values() if isinstance(w, Way)]
RING = np.arange(0, 2 * math.pi, .06)
ENDS = [np.linspace(LAYOUT[w].p[-1, :2], LAYOUT[r].c, 12) for w, r in (('snow_way2', 'snow_end'), ('sand_way2', 'sand_end'), ('fire_way2', 'fire_end'))]
LANES = np.concatenate([w.p[:, :2] for w in WAYS] + ENDS + [25 * np.stack((np.cos(RING), np.sin(RING)), 1)])   # the middle of every tunnel and the way round the drop: they stay free


def pick(*names):
    return names[int(RNG.integers(len(names)))]


def inside(x, z):
    """Metres to the nominal wall, and to the rim of the drop."""
    plan = Plan(np.array([[x, z]], float))
    return -float(plan.reach[0]), -float(plan.drop[0])


def free(x, z, r, lane=1.9, gap=.5):
    if any(math.hypot(x - a, z - b) < r + c + gap for a, b, c in TAKEN):
        return False
    wall, rim = inside(x, z)
    return np.hypot(*(LANES - (x, z)).T).min() > r + lane and wall > r * .2 and rim > r + 1.2


def ceiling(x, z):
    hit = march((x, floor_at(x, z) + 2.2, z), (0, 1, 0), 45)
    return hit[0][1] if hit else None


def stand(piece, x, z, zone, r, scale=1.0, yaw=None, tall=None, sink=.06, lean=None, claim=True):
    """On the floor. `r`: how wide it is at scale 1; `tall`: it stops him, up to this height."""
    more = {} if tall is None else dict(post=[round(r * scale * .86, 2), round(tall * scale + .3, 2)])
    prop(piece, (x, floor_at(x, z) - sink * scale, z), turned(lean, RNG.uniform(0, 6.28) if yaw is None else yaw), zone, scale, **more)
    if claim:
        TAKEN.append((x, z, r * scale))


def spots(name, n, r, lo=.55, hi=.95, tries=60, lane=1.9):
    """`n` free places in a room (between the shares `lo` and `hi` of its radius) or along a tunnel's sides."""
    part = LAYOUT[name]
    found = 0
    for _ in range(n * tries):
        if found == n:
            return
        if isinstance(part, Way):
            (x, z, _, half, _), d = part.point(RNG.uniform(3, part.length - 2))
            u = RNG.choice((-1, 1)) * half * RNG.uniform(lo, hi)
            x, z = x - d[1] * u, z + d[0] * u
        else:
            a, u = RNG.uniform(0, 6.283), part.r * RNG.uniform(lo, hi)
            x, z = part.c[0] + math.cos(a) * u, part.c[1] + math.sin(a) * u
        if free(x, z, r, lane):
            found += 1
            yield x, z


def scatter(name, n, pieces, r, tall=None, scale=(.8, 1.2), lo=.55, hi=.95, **more):
    for x, z in list_first(spots(name, n, r * scale[1], lo, hi)):
        stand(pick(*pieces), x, z, LAYOUT[name].zone, r, RNG.uniform(*scale), tall=tall, **more)


def list_first(it):
    """One at a time: a place counts as taken before the next is looked for."""
    yield from it


def hang(name, n, pieces, scale=(.8, 1.2), lo=0.0, hi=.85, apart=3.5, drip=None, room=3.6, up=.25, shadow=False):
    """From the ceiling. `room`: metres it leaves free over the floor; `drip`: how far down (at scale 1) its slime falls from."""
    part, hung = LAYOUT[name], []
    for _ in range(n * 40):
        if len(hung) == n:
            break
        if isinstance(part, Way):
            (x, z, _, half, _), d = part.point(RNG.uniform(2, part.length - 1))
            u = RNG.choice((-1, 1)) * half * RNG.uniform(lo, hi)
            x, z = x - d[1] * u, z + d[0] * u
        else:
            a, u = RNG.uniform(0, 6.283), part.r * math.sqrt(RNG.uniform(lo * lo, hi * hi))
            x, z = part.c[0] + math.cos(a) * u, part.c[1] + math.sin(a) * u
        if any(math.hypot(x - a, z - b) < apart for a, b in hung) or (name == 'hall' and math.hypot(x, z) < 20):
            continue
        top = ceiling(x, z)
        k = RNG.uniform(*scale)
        piece = pick(*pieces)
        long = LONG.get(piece, 4) * k
        if top is None or top - long - floor_at(x, z) < room:
            continue
        if any(np.hypot(x - q[0], z - q[2]) < 2.2 * k + 1.6 + q[3] and top - long - 2 - q[3] < q[1] < top + 2 for q in LIT):
            continue
        hung.append((x, z))
        prop(piece, (x, top + up * k, z), turned(None, RNG.uniform(0, 6.28)), part.zone, k, shadow=shadow)
        if drip and inside(x, z)[1] > 1:
            for _ in range(2):
                q = x + RNG.uniform(-.9, .9) * k, z + RNG.uniform(-.9, .9) * k
                OUT['drips'].append(dict(at=r3((q[0], top - long * drip, q[1])), floor=round(floor_at(*q), 2)))


LONG = dict(comb_lump_a=6.5, comb_lump_b=5, comb_lump_c=8.5, comb_icicles_a=3.6, comb_icicles_b=5.4, comb_icicles_c=2.6)
LUMPS = ('comb_lump_a', 'comb_lump_b', 'comb_lump_c')
BRAINS = ('comb_brain_a', 'comb_brain_b', 'comb_brain_c')
SACS = ('comb_sacs_a', 'comb_sacs_b', 'comb_sacs_c')
ICE = ('comb_icicles_a', 'comb_icicles_b', 'comb_icicles_c')
ROOTS = ('comb_roots_a', 'comb_roots_b')
PILLARS = ('comb_pillar_a', 'comb_pillar_b', 'comb_pillar_c')


def pillar(x, z, zone):
    """From the floor right up to the ceiling."""
    top, low = ceiling(x, z), floor_at(x, z)
    if top is None:
        return
    k = min(max((top - low) / 13.6, .5), 2.1)
    prop(pick(*PILLARS), (x, low - .1, z), turned(None, RNG.uniform(0, 6.28)), zone, k, post=[round(1.15 * k, 2), 6.0])
    TAKEN.append((x, z, 2.2 * k))


def wall_at(name, a, high=2.5):
    """The wall of a room at the angle `a`: (x, z) and the way back into the room."""
    part = LAYOUT[name]
    d = np.array((math.cos(a), 0, math.sin(a)))
    from_ = part.c + d[[0, 2]] * part.r * .55
    hit = march((from_[0], floor_at(*from_) + high, from_[1]), d)
    return None if hit is None else (hit[0][[0, 2]], -d[[0, 2]])


def fans(name, angles, pieces=('comb_fan_a', 'comb_fan_b', 'comb_fan_c'), scale=(.8, 1.2)):
    """Webs down a room's wall."""
    for a in angles:
        for _ in range(6):
            hit = wall_at(name, a + RNG.uniform(-.14, .14), 3)
            if hit is not None and web(*hit, LAYOUT[name].zone, pick(*pieces), RNG.uniform(*scale)):
                break


def web(p, n, zone, piece, k):
    """A skirt of roots against the wall at `p`. It grows until it meets the ceiling there, so its top never ends in the air."""
    foot = p + n * 1.2 * k
    top = ceiling(*(p + n * .7))
    if top is None:
        return False
    k = (top - floor_at(*foot)) / (12.0 if piece.endswith('c') else 10.2)
    if not .5 < k < 1.9:
        return False
    n3, y = np.array((n[0], 0, n[1])), floor_at(*foot)
    high = 7.0 * k                                               # it leans as the wall does up there
    hit = march(np.array((p[0], y + high, p[1])) + n3 * 4, -n3, 12)
    back = 0 if hit is None else float((hit[0][[0, 2]] - p) @ n)
    if back < -2.2:                                              # nothing up there to hang from
        return False
    lean = n3 * (min(back, 2.5) - .5) / high
    prop(piece, (p[0] - n[0] * .6, y - .15, p[1] - n[1] * .6), turned((lean[0], 1, lean[2]), math.atan2(n[0], n[1])), zone, k,
         box=[[[0, 2, .5], [2.3, 2.2, .9]]])
    return True


def tunnel_webs(name, every=7.0, scale=(.7, 1.0)):
    part, side = LAYOUT[name], 1
    for s in np.arange(4, part.length - 2, every):
        (x, z, y, half, _), d = part.point(s + RNG.uniform(-1, 1))
        side = -side
        out = np.array((-d[1], 0, d[0])) * side
        hit = march((x, floor_at(x, z) + 2.5, z), out)
        if hit is not None:
            web(hit[0][[0, 2]], -out[[0, 2]], part.zone, pick('comb_fan_a', 'comb_fan_c'), RNG.uniform(*scale))


def column(x, z, zone, lean=.12, coiled=True, scale=1.0, sink=.1):
    """One of the old columns, off its true, the hive wound about it."""
    a = RNG.uniform(0, 6.28)
    up = (math.cos(a) * lean, 1, math.sin(a) * lean)
    yaw, y = RNG.uniform(0, 6.28), floor_at(x, z)
    prop('pillar_0', (x, y - sink, z), turned(up, yaw), zone, scale, post=[round(.85 * scale, 2), 4.0])
    if coiled:
        prop('comb_coil_a', (x, y - .1, z), turned(up, yaw), zone, scale)
    TAKEN.append((x, z, 1.4 * scale))


def shrine(name, a, piece, steps):
    p, n = wall_at(name, a, 3.5)
    yaw = math.atan2(n[0], n[1])
    p = p + n * .5
    foot = p + n * (2.5 + steps * .42 + .4)
    rise, run, top = .25, .42, steps * .25
    box = [[[0, top / 2 - .5, 1.2], [3.45, top / 2 + .48, 1.3]], [[0, top + 3, .1], [3.4, 3, .5]]]
    box += [[[0, rise * (steps - k) / 2 - .5, 2.5 + run * (k + .5)], [2.0, rise * (steps - k) / 2 + .5, run / 2]] for k in range(steps)]
    box += [[[s * 2.3, top / 2, 2.5 + run * steps / 2], [.28, top / 2 + .3, run * steps / 2 + .4]] for s in (-1, 1)]
    prop(piece, (p[0], floor_at(*foot) - .05, p[1]), turned(None, yaw), LAYOUT[name].zone, 1.0, box=[[r3(c), r3(h)] for c, h in box])
    for u in (1.0, 4.0):
        TAKEN.append((*(p + n * u), 3.6 if u < 2 else 2.8))


def arch(x, z, zone, piece, yaw, lean=None, sink=.1, scale=1.0):
    legs = [[[s * 2.55, 2, 0], [.75, 2.3, .65]] for s in (-1, 1)]
    prop(piece, (x, floor_at(x, z) - sink, z), turned(lean, yaw), zone, scale, box=legs)
    for s in (-1, 1):
        TAKEN.append((x + math.cos(yaw) * 2.55 * s * scale, z - math.sin(yaw) * 2.55 * s * scale, 1.4 * scale))


def ledge(a, piece):
    """Slabs of the old floor out over the drop."""
    u = np.array((math.cos(a), math.sin(a)))
    r = next(r for r in np.arange(8, 26, .1) if cf.drop_edge(np.array([u * r]))[0] < 0)
    p = u * (r + .5)
    prop(piece, (p[0], floor_at(*(u * (r + 2.5))) - .20, p[1]), turned(None, math.atan2(-u[0], -u[1])), cf.HALL)


def ribs(centre, d, n, zone, half, every=2.1, scale=(1.0, 1.5), missing=.12):
    """A ribcage in the sand: pairs of ribs that lean in over a line."""
    d = np.array(d, float) / np.hypot(*d)
    side = np.array((-d[1], d[0]))
    for k in range(n):
        t = k / max(n - 1, 1)
        big = scale[0] + (scale[1] - scale[0]) * math.sin(math.pi * (.15 + .75 * t))
        for s in (-1, 1):
            if RNG.random() < missing:
                continue
            p = np.array(centre) + d * every * (k - (n - 1) / 2) + side * s * half * (.8 + .2 * big / scale[1]) + RNG.normal(0, .12, 2)
            wall, _ = inside(*p)
            if wall < .3:
                continue
            into = -side * s
            lean = (d[0] * RNG.normal(0, .10), 1, d[1] * RNG.normal(0, .10))
            k2 = big * RNG.uniform(.9, 1.1)
            prop(pick('comb_rib_a', 'comb_rib_b', 'comb_rib_b', 'comb_rib_c'), (p[0], floor_at(*p) - .1, p[1]), turned(lean, math.atan2(-into[1], into[0])), zone, k2,
                 post=[round(.3 * k2, 2), 3.0])
            TAKEN.append((p[0], p[1], .5 * k2))


def vents(name, n, lo=.3, hi=.85, scale=(.8, 1.3)):
    for x, z in spots(name, n, 2.2, lo, hi, lane=1.6):
        k = RNG.uniform(*scale)
        piece = pick('comb_vent_a', 'comb_vent_a', 'comb_vent_b')
        r = 1.35 if piece.endswith('a') else .95
        stand(piece, x, z, cf.FIRE, r * 1.5, k, tall=1.3, sink=.12)
        y = floor_at(x, z)
        OUT['vents'].append(dict(at=r3((x, y + .3, z)), size=round(r * k * .8, 2)))
        lamp((x, y + 1.3, z), 8.5 * k, CRIMSON, 8 * k, cf.FIRE, .8)


def deg(*a):
    return [math.radians(x) for x in a]


def dress():
    L, H, S, D, F, Q = range(6)
    # Landing: what is left of the ink fall comes down in the middle.
    x, z = cf.SPAWN
    top = ceiling(x, z)
    prop('comb_spout', (x, top + .3, z), turned(), L, 1.0, shadow=False)
    for k in range(5):
        OUT['drips'].append(dict(at=r3((x + RNG.uniform(-.2, .2), top - 8.4, z + RNG.uniform(-.2, .2))), floor=round(floor_at(x, z), 2), ink=True))
    fans('landing', deg(25, 60, 118, 158, 205, 325), scale=(.75, 1.05))
    scatter('landing', 5, BRAINS, 1.9, 1.5, (.7, 1.1), .62, .92)
    scatter('landing', 4, SACS, 1.7, .9, (.6, .95), .70, .95)
    scatter('landing', 5, ROOTS, 1.6, None, (.7, 1.0), .5, .9)
    hang('landing', 6, LUMPS, (.7, 1.05), .45, .85, 4.5, drip=.8)
    # Hall.
    for piece, a, steps in (('comb_shrine_a', 152, 8), ('comb_shrine_b', 14, 6)):
        shrine('hall', math.radians(a), piece, steps)
    for a, r in ((38, 31), (62, 35), (118, 34), (133, 29), (180, 32), (231, 33), (309, 32), (352, 33)):
        pillar(math.cos(math.radians(a)) * r, math.sin(math.radians(a)) * r, H)
    for a, piece in ((68, 'comb_ledge_a'), (128, 'comb_ledge_b'), (196, 'comb_ledge_a'), (262, 'comb_ledge_b'), (335, 'comb_ledge_a')):
        ledge(math.radians(a), piece)
    arch(-23.5, 21.5, H, 'comb_warch_a', .9)
    arch(27.5, 9.5, H, 'comb_warch_b', 1.9, lean=(.05, 1, -.04))
    for a, r in ((78, 29.5), (104, 30), (168, 29.5), (216, 29.5), (243, 29.5), (299, 30), (321, 29.5)):
        column(math.cos(math.radians(a)) * r, math.sin(math.radians(a)) * r, H, RNG.uniform(.05, .22), scale=RNG.uniform(1.0, 1.35))
    fans('hall', deg(24, 48, 74, 106, 126, 166, 192, 224, 240, 268, 276, 301, 317, 345), scale=(1.0, 1.5))
    hang('hall', 24, LUMPS, (1.1, 2.1), .5, .93, 6.0, drip=.8, room=7)
    scatter('hall', 11, BRAINS, 1.9, 1.5, (.8, 1.35), .55, .92)
    scatter('hall', 11, SACS, 1.7, .9, (.7, 1.25), .60, .95)
    scatter('hall', 16, ROOTS, 1.5, None, (.8, 1.3), .5, .95)
    scatter('hall', 14, ('block_0', 'block_1', 'block_2', 'rock_1', 'rock_3'), .8, None, (.8, 1.5), .5, .9)
    # The way in, and the shut one.
    tunnel_webs('way_in')
    hang('way_in', 9, LUMPS, (.55, .85), .2, .8, 4, drip=.8, room=3.2)
    scatter('way_in', 5, SACS, 1.4, .9, (.5, .8), .75, .95)
    scatter('way_in', 5, ROOTS, 1.3, None, (.6, .9), .6, .95)
    for blind in ('blind_w', 'blind_e', 'blind_s'):
        tunnel_webs(blind, 4, (.4, .55))
    tunnel_webs('queen', 5, (.8, 1.0))
    hang('queen', 5, LUMPS, (.6, .85), .2, .8, 4, drip=.8, room=3.2)
    scatter('queen', 5, SACS, 1.6, .9, (.7, 1.1), .6, .95)
    (x, z, *_), d = LAYOUT['queen'].point(LAYOUT['queen'].length - .6)
    side = np.array((-d[1], d[0]))
    for u, k in ((-2.6, 1.0), (0, 1.15), (2.6, .95)):                         # grown shut from floor to ceiling until the nests are gone (Comb::setSeal)
        p = np.array((x, z)) + side * u + d * 1.4
        prop(pick('comb_fan_a', 'comb_fan_c'), (p[0], floor_at(x, z) - .2, p[1]), turned(None, math.atan2(-d[0], -d[1])), Q, k, into='seal', box=[[[0, 3, .9], [2.6, 3.4, 1.0]]])
    # Snow.
    for name, n in (('snow_way1', 16), ('snow_mid', 18), ('snow_way2', 22), ('snow_end', 34)):
        end = name.endswith('end')
        hang(name, n, ICE, (.7, 1.25) if not end else (1.0, 2.2), .25, .95, 2.0, room=3.4, up=.1, shadow=False)
        scatter(name, max(4, n // 3), ('comb_shards_a', 'comb_shards_b'), 1.3, 1.6, (.7, 1.4), .62, .97)
        scatter(name, max(3, n // 5), BRAINS, 1.9, 1.5, (.7, 1.25), .6, .92)
        hang(name, max(2, n // 7), LUMPS, (.6, .9) if not end else (1.0, 1.7), .3, .8, 4.5, drip=None, room=3.6)
        scatter(name, 3, ROOTS, 1.4, None, (.7, 1.1), .5, .9)
    tunnel_webs('snow_way1', 9)
    tunnel_webs('snow_way2', 9)
    for name, at in (('snow_mid', ((40, .55), (170, .6), (262, .58))), ('snow_end', ((20, .5), (100, .62), (165, .5), (235, .6), (318, .62)))):
        for a, u in at:
            q = LAYOUT[name].c + LAYOUT[name].r * u * np.array((math.cos(math.radians(a)), math.sin(math.radians(a))))
            if free(*q, 1.6, 1.2):
                pillar(*q, S)
    scatter('snow_end', 3, SACS, 1.7, .9, (.8, 1.1), .6, .9)
    fans('snow_end', deg(40, 75, 130, 200, 290), scale=(.9, 1.3))
    q = LAYOUT['snow_end'].c
    arch(q[0] + 2, q[1] + 3, S, 'comb_warch_a', .25)
    # Sand.
    (x, z, *_), d = LAYOUT['sand_way1'].point(22)
    ribs((x, z), d, 8, D, 4.6, 2.4, (.9, 1.35))
    q = LAYOUT['sand_mid'].c
    ribs((q[0] - 7, q[1] - 3), (.5, 1), 9, D, 3.4, 2.0, (.8, 1.5))
    (x, z, *_), d = LAYOUT['sand_way2'].point(34)
    ribs((x, z), d, 9, D, 4.4, 2.5, (.9, 1.3))
    q = LAYOUT['sand_end'].c
    ribs((q[0] - 1, q[1] + 1), (-1, .35), 12, D, 5.6, 2.7, (1.3, 2.7))
    for name, n in (('sand_way1', 2), ('sand_mid', 5), ('sand_way2', 3), ('sand_end', 8)):
        scatter(name, n, ('rock_0', 'rock_1', 'rock_3', 'rock_4'), .9, 1.0, (1.6, 3.6), .6, .95, sink=.15)
        scatter(name, max(2, n // 2), ('comb_rib_a', 'comb_rib_c'), .6, 2.5, (.7, 1.2), .5, .9)
        scatter(name, max(2, n // 2), BRAINS, 1.9, 1.5, (.6, 1.1), .65, .95, sink=.3)
        hang(name, max(3, n), LUMPS, (.6, .9) if n < 8 else (1.0, 1.8), .2, .85, 4.5, room=4)
    for name, at in (('sand_mid', ((15, .6), (330, .5), (75, .62))), ('sand_end', ((70, .66), (140, .7), (250, .62), (330, .66)))):
        for k, (a, u) in enumerate(at):
            q = LAYOUT[name].c + LAYOUT[name].r * u * np.array((math.cos(math.radians(a)), math.sin(math.radians(a))))
            if free(*q, 1.5, 1.2):
                column(*q, D, RNG.uniform(.2, .45), coiled=k % 2 == 0, scale=RNG.uniform(1.1, 1.5), sink=1.2)
    q = LAYOUT['sand_end'].c
    arch(q[0] + 8, q[1] - 12, D, 'comb_warch_b', .5, lean=(.10, 1, .05), sink=1.1)
    fans('sand_end', deg(30, 110, 200, 285), scale=(.9, 1.4))
    # Eruption.
    for name, n in (('fire_way1', 3), ('fire_mid', 5), ('fire_way2', 5), ('fire_end', 9)):
        vents(name, n, *((.3, .85) if 'way' not in name else (.55, .85)), scale=(.8, 1.3) if 'way' not in name else (.6, .85))
        scatter(name, max(3, n // 2 + 1), BRAINS, 1.9, 1.5, (.7, 1.2), .6, .95)
        scatter(name, max(3, n // 2), ('rock_0', 'rock_1', 'rock_3', 'rock_4'), .9, 1.0, (1.2, 2.6), .6, .95, sink=.15)
        hang(name, n + 1, LUMPS, (.55, .85) if n < 9 else (1.0, 1.7), .2, .85, 4.5, room=3.6)
        scatter(name, 3, ROOTS, 1.4, None, (.7, 1.1), .5, .9)
    tunnel_webs('fire_way1', 9)
    tunnel_webs('fire_way2', 8)
    for name, at in (('fire_mid', ((60, .6), (190, .55), (300, .6))), ('fire_end', ((30, .6), (110, .58), (200, .62), (280, .55)))):
        for a, u in at:
            q = LAYOUT[name].c + LAYOUT[name].r * u * np.array((math.cos(math.radians(a)), math.sin(math.radians(a))))
            if free(*q, 1.6, 1.2):
                pillar(*q, F)
    fans('fire_end', deg(70, 150, 240, 320), scale=(.9, 1.3))


# ---- Velmora's chamber ----------------------------------------------------------------------------------------

def chamber():
    """Its floor stays bare: all that stands there stands at the walls, and nothing behind her."""
    tunnel_webs('queen_in', 6, (.8, 1.1))
    hang('queen_in', 3, LUMPS, (.6, .85), .3, .8, 4, drip=.8, room=4)
    fans('queen_room', deg(8, 28, 48, 68, 112, 132, 152, 172, 350, 190), scale=(1.0, 1.6))
    for a, r in ((20, 17.5), (42, 16.5), (138, 16.5), (160, 17.5)):
        q = LAYOUT['queen_room'].c + r * np.array((math.cos(math.radians(a)), math.sin(math.radians(a))))
        stand(pick(*SACS), *q, cf.QUEEN, 1.7, RNG.uniform(.8, 1.1), tall=.9)
    for a, r in ((6, 17.5), (56, 15.5), (124, 15.5), (174, 17.5)):
        q = LAYOUT['queen_room'].c + r * np.array((math.cos(math.radians(a)), math.sin(math.radians(a))))
        stand(pick(*ROOTS), *q, cf.QUEEN, 1.5, RNG.uniform(.8, 1.2))
    x, z = cf.QUEEN_AT
    for u, v in ((-15, 14), (15, 15), (-12, 22), (12.5, 22), (-16, 6), (16, 7)):
        top = ceiling(x + u, z + v)
        if top is not None:
            k = RNG.uniform(1.0, 1.5)
            prop(pick(*LUMPS), (x + u, top + .25 * k, z + v), turned(None, RNG.uniform(0, 6.28)), cf.QUEEN, k, shadow=False)
    OUT['queen'] = r3((x, floor_at(x, z + 13), z))


# ---- Who lives here ------------------------------------------------------------------------------------------------

def place(id_, name, line, x, z, sx, sz, imps=(), last=False):
    """A stop on the way (MapPlace). `imps`: so many in each of its waves, out of its husks."""
    OUT['places'].append(dict(id=id_, name=name, line=line, pos=[x, 0, z], size=[sx, 0, sz], last=last, waves=[dict(imp=n) for n in imps]))


def creature(kind, x, z, yaw=None):
    OUT['creatures'].append(dict(type=kind, at=r3((x, z), 2), yaw=round(float(RNG.uniform(-180, 180) if yaw is None else yaw), 1)))


def live(name, kind, n, r=.8, lo=.15, hi=.8, keep=1.2):
    """`n` of a kind in a room or along a tunnel, each at a free spot of its own."""
    for x, z in spots(name, n, r, lo, hi, lane=.2):
        creature(kind, x, z)
        TAKEN.append((x, z, keep))


def husks(name, full, empty=1, lo=.55, hi=.88):
    for k, (x, z) in enumerate(spots(name, full + empty, .7, lo, hi)):
        into = math.degrees(math.atan2(LAYOUT[name].c[0] - x, LAYOUT[name].c[1] - z))
        OUT['objects'].append(dict(type='husk', pos=r3((x, floor_at(x, z), z)), radius=1, yaw=round(into + RNG.uniform(-40, 40), 1), scale=round(RNG.uniform(.95, 1.15), 2), variant=int(k < full)))
        TAKEN.append((x, z, .8))


def nest(name, x, z):
    """On the most level free spot near (x, z), its face to the way in."""
    q = np.array([(x + r * math.cos(a), z + r * math.sin(a)) for r in np.arange(0, 7, .5) for a in np.arange(0, 2 * math.pi, max(.3, .5 / max(r, .5)))])
    q = q[[all(math.hypot(u - a, v - b) > 2.1 + c for a, b, c in TAKEN) for u, v in q]]
    ring = 1.3 * np.stack((np.cos(np.arange(8) * math.pi / 4), np.sin(np.arange(8) * math.pi / 4)), 1)
    y = Plan((q[:, None] + ring).reshape(-1, 2)).floor.reshape(len(q), 8)
    uneven = np.ptp(y, axis=1)
    k = int(np.argmin(uneven + .06 * np.hypot(q[:, 0] - x, q[:, 1] - z)))
    q = q[k]
    assert ceiling(*q) - floor_at(*q) > 6
    d = LAYOUT[name + '_way2'].p[-1, :2] - q
    creature('nest', *q, yaw=math.degrees(math.atan2(d[0], d[1])))
    TAKEN.append((*q, 3.2))
    print(f'nest in {name}: ({q[0]:.1f}, {q[1]:.1f}), uneven by {uneven[k]:.2f} m')


SOULS = ((-11.5, 19.0), (11.5, 19.0), (-14.8, 13.5), (14.8, 13.5), (-7.5, 23.0), (7.8, 23.0))
QUEEN_X, QUEEN_Z = cf.QUEEN_AT


def people():
    """Many Imps, fewer Hellhounds than Arena I, sludges on the ceilings, a nest at the end of every branch (LORE.md)."""
    c = {k: v.c for k, v in LAYOUT.items() if isinstance(v, cf.Room)}
    place('landing', 'Velmora\'s Comb', '', *map(float, c['landing']), 30, 30)
    place('hall', 'The Main Hall', 'Three ways lead out of it. The fourth has grown shut.', 0, 0, 86, 86, (3,))
    place('snow', 'The Snow', '', *map(float, c['snow_mid']), 36, 36, (2,))
    place('snow_end', 'The End of the Snow', 'A nest hangs on here.', *map(float, c['snow_end']), 48, 48, (3,))
    place('sand', 'The Sand', '', *map(float, c['sand_mid']), 42, 42, (3,))
    place('sand_end', 'The End of the Sand', 'A nest hangs on here.', *map(float, c['sand_end']), 54, 54, (3,))
    place('fire', 'The Eruption', '', *map(float, c['fire_mid']), 38, 38, (2,))
    place('fire_end', 'The End of the Eruption', 'A nest hangs on here.', *map(float, c['fire_end']), 48, 48, (3,))
    place('queen', 'Velmora', '', *map(float, c['queen_room']), 42, 33, last=True)
    nest('snow', *(c['snow_end'] + (0, 7)))
    nest('sand', *c['sand_end'])
    nest('fire', *(c['fire_end'] + (-6, -4)))
    husks('hall', 3, 2, .6, .85)
    for name, n in (('snow_mid', 2), ('snow_end', 3), ('sand_mid', 3), ('sand_end', 3), ('fire_mid', 2), ('fire_end', 3)):
        husks(name, n)
    for name, imps, hounds, sludges in (('way_in', 2, 0, 0), ('hall', 5, 2, 0), ('snow_way1', 0, 0, 1), ('snow_mid', 3, 0, 1), ('snow_way2', 1, 0, 1), ('snow_end', 2, 0, 1),
                                        ('sand_way1', 1, 0, 0), ('sand_mid', 2, 1, 0), ('sand_way2', 1, 0, 1), ('sand_end', 2, 1, 0),
                                        ('fire_way1', 1, 0, 1), ('fire_mid', 3, 0, 0), ('fire_way2', 0, 1, 1), ('fire_end', 1, 0, 1)):
        low = .7 if name == 'hall' else .15
        live(name, 'imp', imps, lo=low, hi=.88)
        live(name, 'hellhound', hounds, 1.1, lo=low, hi=.88)
        live(name, 'sludge', sludges, 1.0, .1, .5, keep=3.0)
    for x, z in SOULS:                                           # they kneel before her, and she drinks from them
        x, z = QUEEN_X + x, QUEEN_Z + z
        OUT['objects'].append(dict(type='husk', pos=r3((x, floor_at(x, z), z)), radius=1, yaw=round(math.degrees(math.atan2(QUEEN_X - x, QUEEN_Z + 4 - z)), 1), scale=1.05, variant=0))


if __name__ == '__main__':
    light()
    dress()
    RNG = np.random.default_rng(2028)                            # its own, so that nothing above moves when something here changes
    chamber()
    people()
    with open(ROOT / 'assets/maps/arena_ii.json', 'w', newline='\n') as f:
        f.write('{\n' + ',\n'.join(
            f'"{k}": ' + (json.dumps(v) if not isinstance(v, list) or not v or not isinstance(v[0], dict) else '[\n' + ',\n'.join('  ' + json.dumps(i) for i in v) + '\n]')
            for k, v in OUT.items()) + '\n}\n')
    print({k: len(v) for k, v in OUT.items() if isinstance(v, list)})
