"""What is hard or hangs on the walking sludge: teeth, claws, ribs, the club's studs, spittle and strings of bile.
Each piece is (points, triangles, u along it 0..1, joint weights as {name: array or number})."""
import numpy as np

import rig
from field import spikes
from rig import unit

BODY, TOOTH, CLAW, RIB, STUD, SLIME = range(6)


def tube(path, radius, n=8, squash=None):
    """A tube along `path`, closed at both ends; its normals point out."""
    path, radius = np.asarray(path, float), np.broadcast_to(radius, len(path))
    t = unit(np.gradient(path, axis=0))
    up = np.array([0, 0, 1.0]) if abs(t[0, 2]) < .8 else np.array([1.0, 0, 0])
    P, u = [], []
    a = np.arange(n) / n * 2 * np.pi
    for i, p in enumerate(path):
        up = unit(up - (up @ t[i]) * t[i])
        side = np.cross(t[i], up)
        P.append(p + radius[i] * (np.cos(a)[:, None] * up * (squash or 1) + np.sin(a)[:, None] * side))
        u += [i / (len(path) - 1)] * n
    m = len(path)
    P = np.vstack([*P, path[:1], path[-1:]])
    I = []
    for i in range(m - 1):
        for k in range(n):
            q, r = i * n + k, i * n + (k + 1) % n
            I += [(q, r, r + n), (q, r + n, q + n)]
    for k in range(n):
        I += [((k + 1) % n, k, m * n), ((m - 1) * n + k, (m - 1) * n + (k + 1) % n, m * n + 1)]
    return P, np.array(I), np.r_[u, 0, 1]


def horn(root, way, bend, length, radius, n=9, rings=9, blunt=0.0):
    """A curved cone from `root` along `way`, its tip pulled towards `bend`."""
    s = np.linspace(0, 1, rings)
    way, bend = unit(way), np.asarray(bend, float)
    path = np.asarray(root) + length * (s[:, None] * way + (s**2)[:, None] * bend * .5)
    r = radius * np.maximum((1 - s**1.35) ** .82, blunt) * (1 + .06 * np.sin(s * 19))
    r[-1] = radius * max(blunt * .8, .03)
    return tube(path, r, n)


def _rim(field, angles, inside=.012):
    """Points of the lip at these angles (degrees; 0 its left, 90 up) round the maw."""
    a = np.radians(angles)
    p = np.stack([-.03 + .30 * np.cos(a), 1.47 + .29 * np.sin(a), np.full(len(a), .70)], 1)
    g = field.at(p, "for(int i=0;i<24;++i){vec2 k=vec2(.004,0);float a=bulk(p),b=maw(p)+%f;"
                 "vec3 u=vec3(bulk(p+k.xyy),bulk(p+k.yxy),bulk(p+k.yyx))-a,v=vec3(maw(p+k.xyy),maw(p+k.yxy),maw(p+k.yyx))-b+%f;"
                 "p-=.6*(normalize(u)*a+normalize(v)*b);}o0=vec4(p,0);" % (inside, inside), plain=True)
    return g[:, :3].copy()


def teeth(field, rng):
    out = []
    # angle, length, thickness; the long ones first
    top = [(92, .115, .021), (68, .150, .025), (113, .160, .026), (46, .120, .021), (134, .130, .023), (80, .070, .015), (102, .075, .016), (28, .080, .016), (152, .085, .017)]
    low = [(-72, .135, .024), (-108, .125, .023), (-48, .115, .021), (-130, .120, .022), (-90, .070, .016), (-60, .065, .014), (-119, .060, .014), (-30, .070, .015), (-150, .075, .016)]
    for row, sign, joint in ((top, -1, "head"), (low, 1, "jaw")):
        at = _rim(field, [r[0] for r in row])
        for p, (_, length, r) in zip(at, row):
            p = p + np.array([0, -sign * .022, -.020])
            lean = np.array([(-.03 - p[0]) * .9 + rng.uniform(-.12, .12), sign, .38 + rng.uniform(-.08, .1)])
            out.append((TOOTH, *horn(p, lean, (0, 0, -.55), length + .02, r), {joint: 1.0}))
        # a second row further in, small and crooked
        for a in np.linspace(35, 145, 8) * -sign + rng.uniform(-6, 6, 8):
            p = _rim(field, [a])[0] + np.array([0, -sign * .012, -.115 - rng.uniform(0, .04)])
            lean = np.array([(-.03 - p[0]) * 1.6, sign, rng.uniform(-.2, .3)])
            out.append((TOOTH, *horn(p, lean, (0, 0, -.4), rng.uniform(.045, .075), .011, 7, 6), {joint: 1.0}))
    return out


def claws():
    out = []
    for leg in rig.LEGS:
        sx = 1.0 if leg[1] == "l" else -1.0
        for i, (a, r) in enumerate(rig.TOES[leg[0]]):
            way = np.array([np.sin(np.radians(a)) * sx, 0, np.cos(np.radians(a))])
            p = rig.toe(leg[0], i, sx, r - .012) + np.array([0, .006, 0])
            out.append((CLAW, *horn(p, way + [0, .42, 0], (0, -1.25, 0), .125, .0265), {f"{leg}_toe_{i + 1}": 1.0}))
    for i, (_, b, c) in enumerate(rig.FINGERS):
        b, c = np.array(b), np.array(c)
        way = unit(c - b)
        out.append((CLAW, *horn(c - way * .035, way + [0, 0, .25], (0, 0, -.7), .105, .0165, 8, 8), {f"finger_{i + 1}_tip": 1.0}))
    return out


def ribs(field):
    """Laid along the trunk at one depth: they show where the flesh is open and go under it at both ends."""
    out = []

    def lay(p, depth, r, weights, broken=False):
        p = np.asarray(p, float)
        g = field.at(p, "for(int i=0;i<30;++i)p-=slope(p,.006)*(map(p)-q.x)*.7;o0=vec4(p,0);", extra=np.asarray(depth, float)[:, None], plain=True, shut=True)[:, :3].copy()
        g[1:-1] = (g[:-2] + 2 * g[1:-1] + g[2:]) / 4
        s = np.linspace(0, 1, len(g))
        rad = r * (1 + .12 * np.sin(s * 9 + p[0, 1] * 40)) * (1 if not broken else np.where(s > .97, .25, 1))
        out.append((RIB, *tube(g, rad, 8, .8), weights))

    s = np.linspace(0, 1, 15)
    for sx in (1, -1):
        for i in range(5):           # from its breastbone round to its sides, rising
            y = .955 - .054 * i
            x = .030 + s * (.50 - .03 * i)
            lay(np.stack([sx * x, y + .085 * np.sin(s * 2.2) - .03 * i * s, .62 - .30 * s**2], 1), -.030 + .022 * np.sin(s * np.pi), .0185 - .0012 * i, {"chest": .6, "spine_2": .4})
        for i in range(6):           # down its flanks, leaning back
            z = .03 - .083 * i
            snapped = i == 3 and sx > 0
            q = s * (.60 if snapped else 1)
            depth = -.034 + .020 * np.sin(q * np.pi) + (np.maximum(q - .42, 0) * .40 if snapped else 0)
            lay(np.stack([np.full(15, sx * .62), 1.36 - .60 * q, z + .10 * q + .04 * np.sin(q * 3)], 1), depth, .0180, {"spine_1": .5, "spine_2": .5}, snapped)
    return out


def studs(rng):
    at, way = spikes()
    way0 = unit(rig.rest("club") - rig.rest(f"tent_{rig.TENTACLE_JOINTS - 1}"))
    return [(STUD, *horn(p - w * .012, w, np.cross(w, way0) * rng.uniform(-.5, .5) - way0 * .25, rng.uniform(.085, .135), rng.uniform(.026, .034), 9, 7,
                         rng.choice([0, 0, .32, .42])), {"club": 1.0}) for p, w in zip(at, way)]


def spittle(field, rng):
    """Strings between its teeth: they part and stretch with its jaws."""
    out = []
    for a, b in ((62, -70), (76, -62), (118, -112), (100, -98), (128, -121)):
        p, q = _rim(field, [a, b]) + [[0, -.02, -.03], [0, .02, -.03]]
        s = np.linspace(0, 1, 11)
        path = p + (q - p) * s[:, None]
        r = .0024 + .0100 * np.abs(2 * s - 1) ** 6 + .0018 * np.exp(-((s - rng.uniform(.3, .7)) / .06) ** 2)
        P, I, u = tube(path, r, 6)
        out.append((SLIME, P, I, u * 0 - 1, {"head": 1 - u, "jaw": u}))
    return out


def slime():
    out = []
    for name, _, at, length, r, kind in rig.SLIME:
        s = np.linspace(0, 1, 15)
        sign = 1 if kind == "under" else -1
        wander = .012 * np.sin(s * 5 + length * 40) * np.sin(s * np.pi)
        path = np.array(at) + np.stack([wander, sign * (length * (s * 1.12 - .12)), wander * .6], 1)
        neck = .42 + .10 * np.sin(s * 11 + length * 70)
        if kind == "rope":           # spreads out again where it meets the ground
            rad = r * (neck + 1.9 * np.exp(-s / .13) + 2.6 * np.exp(-(1 - s) / .045))
        else:                        # ends in a drop
            rad = r * (neck * (1.05 - .45 * s) + 2.0 * np.exp(-s / .13) + .50 * np.exp(-((s - .88) / .10) ** 2)) * np.sqrt(np.clip((1.03 - s) / .10, 0, 1))
        P, I, u = tube(path, rad, 8)
        k = np.clip((u - .22) / .40, 0, 1)
        k = k * k * (3 - 2 * k)
        out.append((SLIME, P, I, u, {f"{name}_a": 1 - k, f"{name}_b": k}))
    return out


def everything(field):
    rng = np.random.default_rng(11)
    return teeth(field, rng) + claws() + ribs(field) + studs(rng) + spittle(field, rng) + slime()
