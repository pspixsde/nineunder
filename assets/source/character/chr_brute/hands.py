"""His three hands and his toes, as fields (smooth unions of tapered bones, pads, tendons), and their nails. Every
hand is another man's: `who` is how lean, how long, and what was done to it. Sculpt units, < 0 inside.

  field(q, s)        a hand with its wrist, s = l, r, t;   toes(q, s)
  nails()            [(points, triangles, joint, kind)];   marks(q)  creases for the paint"""
import numpy as np

import rig
import shapes as S

WHO = {"l": dict(r=.0116, bony=.38, palm=.0165), "r": dict(r=.0122, bony=.22, palm=.0180), "t": dict(r=.0084, bony=.85, palm=.0118)}
THICK = {"thumb": 1.12, "index": 1.0, "middle": 1.04, "ring": .97, "pinky": .84}
DIGITS = ("thumb", *rig.FINGERS)
PLAIN = dict(thick=1.0, knob=(1.0, 1.0, 1.0), side=(0.0, 0.0, 0.0), along=0.0, bow=(0.0, 0.0, 0.0), waist=1.0, nail=1.0, sore=.3)


def _own():
    """What a life did to every finger, in its own thickness r: how big its three knuckles are (knob) and how far each
    sits off to a side, where the first one lies along the bone, how each bone bows, how lean it is between the
    joints, how long its nail is, how raw its knuckles are. No two alike; and a few that were broken and never set."""
    rng = np.random.default_rng(23)
    out = {}
    for s in "lrt":
        for f in DIGITS:
            out[s, f] = dict(thick=rng.uniform(.93, 1.07), knob=tuple(rng.uniform(.82, 1.16, 3)), side=tuple(rng.uniform(-.13, .13, 3)), along=rng.uniform(-.28, .22),
                             bow=tuple(rng.uniform(-.13, .13, 3)), waist=rng.uniform(.86, .98), nail=rng.uniform(.72, 1.25), sore=rng.uniform(.0, .55))
    hurt = {("l", "index"): dict(knob=(1.22, .98, 1.12), sore=.9), ("l", "middle"): dict(knob=(1.02, 1.42, .96), side=(.05, .26, -.05), bow=(.16, -.24, .05), sore=.7),
            ("l", "ring"): dict(knob=(.80, .92, 1.26), along=-.40, sore=.1), ("l", "pinky"): dict(thick=1.07, knob=(1.14, 1.24, .9), bow=(0, .28, .10)),
            ("l", "thumb"): dict(knob=(1.0, 1.24, .9), nail=1.3),
            ("r", "index"): dict(knob=(1.05, 1.32, .9), side=(-.08, -.20, 0), sore=.8), ("r", "middle"): dict(knob=(1.36, 1.0, 1.10), along=.24, sore=1.0),
            ("r", "ring"): dict(thick=.94, knob=(.86, 1.12, .84), sore=.2), ("r", "pinky"): dict(knob=(1.20, .88, 1.24), bow=(-.10, .22, 0), sore=.6), ("r", "thumb"): dict(thick=1.06, nail=.75),
            ("t", "index"): dict(knob=(.95, 1.30, 1.05), side=(0, .16, 0)), ("t", "ring"): dict(knob=(1.18, 1.05, 1.25), bow=(0, -.20, .12)), ("t", "middle"): dict(nail=1.5)}
    for k, v in hurt.items():
        out[k].update(v)
    return out


OWN = _own()


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def blend(a, b, k):
    h = np.clip(.5 + .5 * (b - a) / k, 0, 1)
    return b * (1 - h) + a * h - k * h * (1 - h)


def cone(q, a, b, ra, rb):
    """A bone from a to b, ra thick at one end and rb at the other."""
    ab = b - a
    t = np.clip(((q - a) @ ab) / (ab @ ab), 0, 1)
    return np.linalg.norm(q - a - t[:, None] * ab, axis=1) - (ra + (rb - ra) * t)


def pad(q, c, axes, r):
    """An ellipsoid; axes: rows, r: its half sizes along them."""
    p = (q - c) @ np.asarray(axes).T / np.asarray(r)
    n = np.linalg.norm(p, axis=1)
    return (n - 1) * np.min(r) * np.clip(n, .6, 1.5) ** .5


def line(s, f):
    """The joints of a finger, and its tip."""
    return np.array([rig.SCULPT[rig.INDEX[f"{f}_0{k}_{s}"]] for k in (1, 2, 3)] + [rig.TIPS[f"{f}_03_{s}"]], float)


def palm(s):
    """Wrist, frame of the hand: rows towards the index, out of the back of it, down it."""
    w = rig.SCULPT[rig.INDEX[f"hand_{s}"]]
    m = [line(s, f)[0] for f in rig.FINGERS]
    down = S.unit((m[1] + m[2]) / 2 - w)
    side = S.unit(m[0] - m[3])
    side = S.unit(side - down * (side @ down))
    back = np.cross(down, side)
    out = np.array([-1.0 if s == "r" else 1.0, 0, 0])
    return w, np.stack([side, back if back @ out > 0 else -back, down]), m


def digit(s, f):
    """Its joints, how thick it is at each, and the way its back faces at every bone."""
    J, (_, A, _), who = line(s, f), palm(s), WHO[s]
    r = who["r"] * THICK[f] * OWN[s, f]["thick"]
    d = S.unit(np.diff(J, axis=0))
    b = A[1] if f != "thumb" else S.unit(A[1] * .35 + A[0] * .95)
    back = S.unit(b - d * (d @ b)[:, None])
    return J, r, d, back


def meat(q, s, f):
    """One finger."""
    J, r, d, b = digit(s, f)
    bony, mine = WHO[s]["bony"], OWN[s, f]
    big = [1.12, 1.0, .91, .82] if f != "thumb" else [1.35, 1.12, 1.04, .86]
    big = [b * (.72 + .28 * mine["knob"][k]) if k < 3 else b for k, b in enumerate(big)]
    thin = (1 - .13 * bony) * mine["waist"]
    h = None
    for k in range(3):
        end = J[k + 1] - (d[k] * r * .55 if k == 2 else 0)
        lat = np.cross(d[k], b[k])
        half = (J[k] + end) / 2 + lat * r * mine["bow"][k]
        c = np.minimum(cone(q, J[k], half, r * big[k], r * big[k] * thin * .95), cone(q, half, end, r * big[k] * thin * .95, r * big[k + 1]))
        h = c if h is None else blend(h, c, r * .5)
        ax = np.stack([d[k], lat, b[k]])
        ln = np.linalg.norm(end - J[k])
        soft = 1 - .35 * bony
        h = blend(h, pad(q, half - b[k] * r * .34 * soft, ax, (ln * .46, r * .90 * big[k + 1], r * .82 * big[k + 1])), r * .45)          # the soft side
        if k:                                                # a knuckle stands up
            n = mine["knob"][k]
            at = J[k] + (b[k] + b[k - 1]) * r * (.17 + .13 * (n - 1) + .04 * bony) + lat * r * mine["side"][k]
            h = blend(h, pad(q, at, ax, np.array((r * (.86 + .16 * n), r * (.80 + .16 * bony) * (.55 + .45 * n), r * (.74 + .12 * bony) * (.5 + .5 * n))) * big[k]), r * .40)
    # the last bone flattens under its nail
    ax = np.stack([d[2], np.cross(d[2], b[2]), b[2]])
    h = blend(h, pad(q, J[3] - d[2] * r * .95 - b[2] * r * .10, ax, (r * 1.0, r * .92, r * .74)), r * .3)
    return h


def field(q, s):
    w, A, m = palm(s)
    who = WHO[s]
    r0, bony, thick = who["r"], who["bony"], who["palm"]
    side, back, down = A
    L = np.linalg.norm(m[1] - w)
    arm = S.unit(w - rig.SCULPT[rig.INDEX[f"lowerarm_{s}"]])
    # wrist: an oval that comes out of the forearm
    wr = r0 * 2.45
    g = pad(q, w - arm * r0 * .6, np.stack([side, np.cross(side, arm), arm]), (wr, wr * .80, r0 * 4.4))
    for i, f in enumerate(rig.FINGERS):                          # the bones of the palm
        a = w + side * r0 * (1.05 - .72 * i) + down * L * .10
        g = blend(g, cone(q, a, m[i] - down * r0 * .3, thick * .95, thick * (.74 if i < 3 else .66)), r0 * 1.1)
    front = -back
    th = line(s, "thumb")
    e = S.unit(th[1] - th[0])
    o = S.unit(back - e * (back @ e))
    g = blend(g, pad(q, (th[0] + th[1]) / 2 + (m[1] - th[1]) * .10 + e * r0 * .2, np.stack([e, np.cross(e, o), o]), (r0 * 2.2, r0 * 1.35, r0 * 1.25)), r0 * 1.4)
    g = blend(g, pad(q, w * .52 + m[3] * .48 + front * r0 * .55, np.stack([down, side, back]), (r0 * 2.5, r0 * 1.25, r0 * 1.20)), r0 * 1.1)
    g = -blend(-g, pad(q, (m[1] + m[2]) / 2 - down * L * .40 + front * thick * 1.95, np.stack([down, side, back]), (r0 * 2.1, r0 * 1.35, r0 * 1.0)), r0 * .8)   # its hollow
    for i in range(4):                                           # tendons fan out over the back
        a = w + side * r0 * (.55 - .36 * i) + back * wr * .62
        b = m[i] + back * thick * .60
        mid = (a + b) / 2 + back * r0 * (.02 + .10 * bony)
        for p, e in ((a, mid), (mid, b)):
            g = blend(g, cone(q, p, e, r0 * .20, r0 * .24), r0 * (.50 - .20 * bony))
    for f in DIGITS:
        J, r, d, b = digit(s, f)
        h = meat(q, s, f)
        ax = np.stack([d[2], np.cross(d[2], b[2]), b[2]])
        if f != "thumb":
            i = rig.FINGERS.index(f)
            mine = OWN[s, f]
            n = mine["knob"][0]
            at = J[0] + b[0] * r * (.34 + .16 * bony + .42 * (n - 1)) + d[0] * r * mine["along"] + np.cross(d[0], b[0]) * r * mine["side"][0]
            h = blend(h, pad(q, at, ax, (r * (.75 + .38 * n), r * .84 * (.5 + .5 * n), r * .88 * (.6 + .4 * n))), r * .58)                     # the row of knuckles
            h = np.maximum(h, -((q - J[0]) @ d[0]) - r * 1.6)
            g = blend(g, h, r * .42)
            if i < 3:                                            # the web between two fingers
                n = line(s, rig.FINGERS[i + 1])
                g = blend(g, pad(q, (J[0] + n[0]) / 2 + d[0] * r * 1.0 - b[0] * r * .15, ax, (r * .75, r * .80, r * .52)), r * .45)
        else:
            g = blend(g, h, r * .60)
    _, c = finger(q, s)
    s_ = "lrt".index(s) * 2.1
    c = c + r0 * .030 * (np.sin(q @ [310., 170, 90] + s_ + 1.7 * np.sin(q @ [-90., 210, 150])) * np.sin(q @ [120., -260, 210] + 2 * s_) + .7 * np.sin(q @ [-610., 330, 420] + s_) * np.sin(q @ [280., 520, -470]))     # lumpy
    return g + c * step(0, .0025, r0 * .2 + .003 - np.abs(g))


def finger(q, s):
    """(which finger a point is on, what the skin does there): folds over the knuckles, creases inside the joints."""
    best, out, which = np.full(len(q), 9.0), np.zeros(len(q)), np.full(len(q), -1)
    for i, f in enumerate(DIGITS):
        J, r, d, b = digit(s, f)
        for k in range(3):
            t = (q - J[k]) @ d[k]
            ln = np.linalg.norm(J[k + 1] - J[k])
            dist = np.linalg.norm(q - J[k] - np.clip(t, 0, ln)[:, None] * d[k], axis=1) / r
            on = (dist < best) & (dist < 1.9)
            up = ((q - J[k]) @ b[k]) / r
            lat = ((q - J[k]) @ np.cross(d[k], b[k])) / r
            c = np.zeros(len(q))
            for j, sgn in ((k, 1), (k + 1, -1)):                 # the joints at either end of this bone
                if j in (0, 3) and not (j == 0 and sgn > 0):
                    continue
                e = (t if sgn > 0 else ln - t) / r
                bow = e * sgn - .10 * lat ** 2 * sgn
                if j > 0:
                    folds = np.exp(-(bow / .55) ** 2) * np.sin(bow * 13 + 1.4 * np.sin(lat * 3 + i)) * step(.35, .8, up)
                    c = c + .00026 * folds * (r / .0116) * (.45 if f == "thumb" else 1)
                inner = np.exp(-((e * sgn - (.0 if j else 1.35)) / .10) ** 2) * step(-.25, -.60, up)
                c = c + .0011 * inner * (r / .0116)
            best, out, which = np.where(on, dist, best), np.where(on, c, out), np.where(on, i, which)
    return which, out


# ---- toes ---------------------------------------------------------------------------------------------------
TOES = np.array([(.1235, .0640, .0128), (.1465, .0640, .0092), (.1640, .0560, .0086), (.1800, .0450, .0082), (.1945, .0305, .0080)])     # tips: x, z, how thick
WAY = np.array([np.sin(np.radians(13)), 0, np.cos(np.radians(13))])


def toe(i, s):
    x, z, r = TOES[i]
    tip = np.array([x, rig.FLOOR + r * .95, z])
    root = tip - WAY * (.056 if i else .060) + [0, .0085, 0]
    mid = root * .40 + tip * .60 + [0, r * .50, 0]
    sx = np.array([1 if s == "l" else -1, 1, 1])
    return [(p * sx) for p in (root, mid, tip - WAY * r)], r, WAY * sx


def toes(q, s):
    g = None
    for i in range(5):
        (a, b, c), r, way = toe(i, s)
        h = blend(cone(q, a, b, r * 1.12, r * .88), cone(q, b, c, r * .88, r), r * .5)
        h = blend(h, pad(q, b + [0, r * .26, 0], np.eye(3), (r * .8, r * .82, r * .8)), r * .3)
        h = blend(h, pad(q, c + [0, -r * .14, 0], np.stack([np.cross([0, 1, 0], way), [0, 1, 0], way]), (r * 1.02, r * .84, r * 1.02)), r * .3)
        g = h if g is None else np.minimum(blend(g, h, r * .12), np.minimum(g, h))
    return g


# ---- nails --------------------------------------------------------------------------------------------------
def nail(root, way, up, w, L, seed, thick=.0011):
    """A curved plate, broken off at its end: old, ridged, too long."""
    rng = np.random.default_rng(seed)
    n, m = 7, 6
    u, v = np.meshgrid(np.linspace(-1, 1, n), np.linspace(0, 1, m), indexing="ij")
    side = np.cross(up, way)
    edge = 1 + .10 * np.interp(np.linspace(-1, 1, n), np.linspace(-1, 1, 6), rng.uniform(-1, 1, 6))[:, None] * step(.5, 1, v) - .10 * u ** 2 * step(.6, 1, v)
    wide = w * (.90 + .10 * np.sin(np.pi * v)) * (1 - .10 * step(.7, 1, v))
    drop = (1 - np.cos(u * 1.15)) * w * .80 + v ** 2.4 * L * .12
    P = root + side * (np.sin(u * 1.15) / np.sin(1.15) * wide)[..., None] + way * (v * L * edge)[..., None] - up * drop[..., None]
    P = P.reshape(-1, 3)
    F = []
    for i in range(n - 1):
        for j in range(m - 1):
            a, b, c, d = i * m + j, i * m + j + 1, (i + 1) * m + j, (i + 1) * m + j + 1
            F += [[a, c, d], [a, d, b]]
    F, k = np.array(F), n * m
    if (np.cross(P[F[0, 1]] - P[F[0, 0]], P[F[0, 2]] - P[F[0, 0]]) @ up) < 0:
        F = F[:, ::-1]
    rim = [j for j in range(m)] + [i * m + m - 1 for i in range(1, n)] + [(n - 1) * m + j for j in range(m - 2, -1, -1)] + [i * m for i in range(n - 2, 0, -1)]
    R = []
    for a, b in zip(rim, rim[1:] + rim[:1]):
        R += [[a, b, b + k], [a, b + k, a + k]]
    R = np.array(R)
    V = np.concatenate([P + up * thick * .5, P - up * thick])
    c = V[R].mean(1) - P.mean(0)
    if (np.cross(V[R[:, 1]] - V[R[:, 0]], V[R[:, 2]] - V[R[:, 0]]) * c).sum() < 0:
        R = R[:, ::-1]
    return V, np.concatenate([F, F[:, ::-1] + k, R])


GONE = {("l", "ring"), ("r", "index"), ("t", "pinky")}            # torn out


def nail_seat(s, f):
    J, r, d, b = digit(s, f)
    big = 1.0 if f != "thumb" else 1.12
    at = J[3] - d[2] * r * 1.55
    t = np.linspace(.3, 1.7, 80) * r
    out = t[np.argmax(meat(at + b[2] * t[:, None], s, f) > 0)]          # it lies on the flesh
    far = t[np.argmax(meat(at + d[2] * r * .9 + b[2] * t[:, None], s, f) > 0)]
    way = S.unit(d[2] * r * .9 + b[2] * (far - out) * .7)
    return at + b[2] * (out + r * .03), way, S.unit(b[2] - way * (b[2] @ way)), r * .70 * big, r


def nails():
    out = []
    for s in "lrt":
        for i, f in enumerate(DIGITS):
            if (s, f) in GONE:
                continue
            at, way, up, w, r = nail_seat(s, f)
            v, t = nail(at, S.unit(way - up * (way @ up)), up, w, r * (1.95 if s == "t" else 1.62) * OWN[s, f]["nail"], 7 * i + ord(s))
            out.append((v, t, f"{f}_03_{s}", "nail"))
    for s in "lr":
        for i in range(5):
            (_, _, c), r, way = toe(i, s)
            if (s, i) == ("r", 3):
                continue
            up = S.unit(np.array([0, 1.0, 0]) + way * .42)
            h = np.linspace(.2, 1.8, 90) * r
            at = c - way * r * .35 + up * (h[np.argmax(toes(c - way * r * .35 + up * h[:, None], s) > 0)] + r * .02)
            v, t = nail(at, S.unit(way - up * (way @ up)), up, r * .72, r * 1.35, 31 * i + ord(s))
            out.append((v, t, f"ball_{s}", "nail"))
    return out


def beds(q):
    """0..1 round every nail and where one has been torn out: sore, dark skin."""
    out = np.zeros(len(q), "f4")
    raw = np.zeros(len(q), "f4")
    for s in "lrt":
        for f in DIGITS:
            at, way, up, w, r = nail_seat(s, f)
            d = np.linalg.norm((q - at - way * r * .7) / np.array([1, 1, 1]), axis=1) / r
            out = np.maximum(out, step(1.35, .8, d))
            if (s, f) in GONE:
                raw = np.maximum(raw, step(.95, .70, d) * (((q - at) @ up) > -r * .45))
    for s in "lr":
        for i in range(5):
            (_, _, c), r, way = toe(i, s)
            out = np.maximum(out, step(1.5, .9, np.linalg.norm(q - c - [0, r * .6, 0], axis=1) / r))
    return out, raw


def worn(q):
    """0..1 over the knuckles: skinned, scabbed, each as much as it had to take."""
    out = np.zeros(len(q), "f4")
    for s in "lrt":
        for f in DIGITS:
            J, r, d, b = digit(s, f)
            mine = OWN[s, f]
            for k, much in ((0, 1.0), (1, .8), (2, .35)):
                if f == "thumb" and k == 0:
                    continue
                at = J[k] + b[k] * r * 1.05 + d[k] * r * .25 * mine["side"][k] / .13
                out = np.maximum(out, mine["sore"] * much * step(1.05, .30, np.linalg.norm(q - at, axis=1) / (r * mine["knob"][k])))
    return out
