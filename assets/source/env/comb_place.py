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
OUT = dict(spawn=[*cf.SPAWN, -90.0], props=[], lamps=[], vents=[], drips=[])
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


def prop(piece, at, turn, zone, scale=1.0, **more):
    OUT['props'].append(dict(piece=piece, at=r3(at), turn=r3(turn, 4), scale=round(float(scale), 3), zone=ZONE[zone], **more))


def lamp(at, radius, color, power, zone, flicker=0.0):
    OUT['lamps'].append(dict(at=r3(at, 2), radius=round(float(radius), 1), color=r3(color), power=round(float(power), 2), zone=ZONE[zone], flicker=flicker))


# ---- Light -----------------------------------------------------------------------------------------------------

BILE, PALE, COLD, OCHRE, CRIMSON, WARM = (.62, .60, .16), (.70, .74, .60), (.50, .72, 1.0), (1.0, .66, .30), (1.0, .10, .045), (1.0, .72, .52)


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


def light():
    x, z = cf.SPAWN
    lamp((x, 17.0, z), 22, PALE, 30, cf.LANDING)
    around('landing', BILE, 5, 9, 3, at=.75, high=.25, turn=.5)
    along('way_in', WARM, 9, 13, every=14)
    around('hall', WARM, 26, 25, 7, at=.80, high=.36, turn=.2)
    around('hall', BILE, 10, 15, 5, at=.86, high=.10, turn=.75)
    mouth('snow_way1', COLD, 46, 24)
    mouth('sand_way1', OCHRE, 46, 24)
    mouth('fire_way1', CRIMSON, 60, 24)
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
        along(name, CRIMSON, 15, 15, start=16 if name.endswith('1') else 5, high=.25)
        along(name, WARM, 5, 13, start=10, high=.7)
    around('fire_mid', CRIMSON, 18, 18, 4, high=.2)
    around('fire_mid', WARM, 7, 18, 3, high=.7)
    around('fire_end', CRIMSON, 24, 22, 5, high=.2)
    around('fire_end', WARM, 9, 22, 4, high=.6)
    mouth('queen', (.72, .34, .62), 12, 15, s=9)


if __name__ == '__main__':
    light()
    with open(ROOT / 'assets/maps/arena_ii.json', 'w', newline='\n') as f:
        f.write('{\n' + ',\n'.join(
            f'"{k}": ' + (json.dumps(v) if k == 'spawn' else '[\n' + ',\n'.join('  ' + json.dumps(i) for i in v) + '\n]')
            for k, v in OUT.items()) + '\n}\n')
    print({k: len(v) for k, v in OUT.items()})
