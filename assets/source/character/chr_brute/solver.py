"""Turns the Brute's animation controls into joint rotations. All channels are arrays over frames, or numbers;
angles in degrees, lengths in metres. Side channels take _l / _r / _t (the third arm); +x is always outward.

The coffin is solved first: the right hand's target is the bar, not the wrist, and the fist turns with the bar.
`gr_r` is how he holds it: 0 from above, palm down and the thumb out; 180 from below, palm up. Between the two his
forearm turns clockwise, as he sees it, and the thumb goes over the top. `we_r` bends the hand back at the wrist. While
the fist is open, `gx_r` / `gy_r` / `gz_r` take it off the bar (metres, the world's axes) and the coffin stays where it is.
With `bw` 1 the bar is at bx, by, bz in the world, and no longer goes where his shoulder goes.
`cd` 1 lets the far end of the box lie on the floor, behind him (`cs` 1) or in front (-1), whatever height he holds
it at; at `cd` 0 it points where `cp` says: 0 hangs, 90 straight back, 180 up, 270 straight ahead.
The maths is Scoriath's."""
import sys
from pathlib import Path

import numpy as np

sys.path.append(str(Path(__file__).resolve().parent.parent / "chr_scoriath" / "molten"))

import rig  # noqa: E402
from rig import INDEX, NAMES, OFFSET, PARENT, REST  # noqa: E402


def _scoriath():
    """His rig.py and ours share a name: his modules are loaded under other ones."""
    import importlib.util
    ours, home = sys.modules["rig"], Path(__file__).resolve().parent.parent / "chr_scoriath" / "molten"
    out = []
    try:
        for n in ("rig", "solver"):
            spec = importlib.util.spec_from_file_location(f"scoriath_{n}", home / f"{n}.py")
            m = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(m)
            out.append(m)
            sys.modules["rig"] = out[0]
    finally:
        sys.modules["rig"] = ours
    return out


_rig, _solver = _scoriath()
rot, slerp_half, to_quat, unit, ypr, _limb = _rig.rot, _rig.slerp_half, _rig.to_quat, _rig.unit, _rig.ypr, _solver._limb

# How he stands: legs apart, back bowed, head low and forward, the coffin at his side with its foot on the ground.
BASE = {
    "px": 0.0, "py": -0.10, "pz": -0.03, "pyaw": 0.0, "ppitch": 9.0, "proll": 0.0,
    "sp": 24.0, "sy": 0.0, "sr": 0.0,                    # spine: curl forward, twist, side bend
    "carry": 1.0,                                        # how much the chest's twist carries the hands round
    "hp": 4.0, "hy": 0.0, "hr": 0.0, "hw": 0.9,          # head: pitch, yaw, roll; how level it stays
    "jw": 0.0,                                           # jaw: + gapes, - shuts (0 = as sculpted)
    "cd": 1.0, "cs": 1.0, "cp": 60.0, "cy": 0.0, "over": 0.0,   # the coffin; over: turns it has made over his head
    "bw": 0.0, "bx": 0.0, "by": 0.0, "bz": 0.0,          # the bar in the world
}
_ARM = {"cu": 0.0, "cf": 6.0, "wf": 0.0, "wd": 0.0, "wt": 0.0, "fc": 10.0, "fs": 2.0, "tc": 0.0}
_SIDE = {"l": _ARM | {"hx": 0.30, "hh": -0.70, "hz": 0.22, "ex": 1.0, "ey": 0.0, "ez": -0.7},
         "r": _ARM | {"hx": 0.28, "hh": -0.80, "hz": -0.44, "ex": 1.0, "ey": 0.0, "ez": -0.6, "fc": 100.0, "fs": 0.0, "tc": 100.0,       # fc, tc: % shut
               "gr": 0.0, "we": 34.0, "gx": 0.0, "gy": 0.0, "gz": 0.0},
         "t": _ARM | {"hx": 0.13, "hh": -0.24, "hz": 0.30, "ex": 1.0, "ey": -0.2, "ez": -0.5, "wf": 6.0, "wd": 20.0}}
_LEG = {"fx": 0.05, "fh": 0.0, "fz": 0.0,                # ankle from its bind place: out, up, forward
        "fp": 0.0, "fy": 10.0, "fr": 0.0, "tb": 0.0,     # foot: toes down, toes out, roll; toes bent up
        "kx": 0.35}                                      # knees splay
for _s, _d in _SIDE.items():
    for _k, _v in (_d | (_LEG if _s != "t" else {})).items():
        BASE[f"{_k}_{_s}"] = _v

BOX = np.array([(sx * w, y, sz * .245) for w, y in ((.255, -.165), (.365, -.605), (.215, -1.862)) for sx in (-1, 1) for sz in (-1, 1)])   # its corners


def floor_angle(h):
    """How far the box leans when the bar is h above the ground and its foot lies on it."""
    a = np.linspace(0, 100, 401)
    low = np.stack([(rot("x", a) @ p[:, None])[:, 1, 0] for p in BOX], 1).min(1)     # below the bar, per angle
    first = np.maximum.accumulate(low)
    return np.interp(-np.asarray(h), first, a)


def smooth(x, w):
    k = np.exp(-.5 * (np.arange(-2 * w, 2 * w + 1) / w) ** 2)
    return np.convolve(np.pad(x, 2 * w, mode="edge"), k / k.sum(), "valid")


def matrix(q):
    x, y, z, w = (q / np.maximum(np.linalg.norm(q, axis=1, keepdims=True), 1e-6)).T
    return np.stack([1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), 2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w),
                     2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)], -1).reshape(-1, 3, 3)


def about(d, a):
    """Turned about d by a, radians."""
    return matrix(np.concatenate([np.sin(a / 2)[:, None] * d, np.cos(a / 2)[:, None]], 1))


def between(A, B, d, share):
    """Halfway from A to B as a limb along d swings; and how far that limb is wrung round itself, share(twist)."""
    q = to_quat(np.swapaxes(A, -1, -2) @ B)
    v, w = q[:, :3], q[:, 3:]
    a = 2 * np.arctan2(v @ d, w[:, 0])
    s, c = -np.sin(a / 2)[:, None] * d, np.cos(a / 2)[:, None]          # the swing alone
    swing = np.concatenate([w * s + c * v + np.cross(v, s), w * c - (v * s).sum(1, keepdims=True)], 1)
    swing *= np.sign(swing[:, 3:] + 1e-9)
    return A @ matrix(swing + [0, 0, 0, 1]) @ about(d, share(a)), a


def _close():
    """How his right hand shuts on the bar: (where in the hand the bar lies, {finger: its three bends}, the thumb's four).
    Every bone lies against the bar, as far off it as both are thick."""
    import hands
    from scipy.optimize import least_squares
    at = {n: (REST[INDEX[n]] - REST[INDEX["hand_r"]]) for n in NAMES if n.endswith("_r") and n[:-5] in ("thumb", *rig.FINGERS)}
    tip = {f: (rig.metres(rig.TIPS[f"{f}_03_r"]) - REST[INDEX["hand_r"]]) for f in ("thumb", *rig.FINGERS)}
    thick = lambda f: hands.WHO["r"]["r"] * hands.THICK[f] * rig.SCALE  # noqa: E731
    line = lambda f: np.array([*(at[f"{f}_0{k}_r"] for k in (1, 2, 3)), tip[f]])  # noqa: E731

    def bent(f, turns):
        p, R, out = line(f), np.eye(3), [line(f)[0]]
        for k in range(3):
            R = R @ turns[k]
            out.append(out[-1] + R @ (p[k + 1] - p[k]))
        return np.array(out)

    def gap(a, b, h):                                            # from the bar (it runs along z through h) to a bone
        d = (b - a)[:2]
        t = np.clip(((h - a[:2]) @ d) / (d @ d), 0, 1)
        return np.linalg.norm(a[:2] + d * t - h)
    curl = lambda v: [rot("z", x)[0] for x in v]  # noqa: E731
    knuckle = line("middle")[0]
    palm = hands.WHO["r"]["palm"] * rig.SCALE * .80 + BAR

    def fit(v):
        q = bent("middle", curl(v[2:]))
        far = BAR + thick("middle") * .92
        return np.r_[[(gap(q[k], q[k + 1], v[:2]) - far) * 10 for k in range(3)], (gap(np.zeros(3), knuckle, v[:2]) - palm) * 10,
                     .06 * (v[2:] - [84, 80, 56]) / 57]
    s = least_squares(fit, np.r_[knuckle[0] + .09, knuckle[1] + .02, 84, 80, 56], bounds=([-.03, -.25, *LEAST], [.09, -.05, *MOST]))
    hold = np.array([*s.x[:2], -.021])
    out = {}
    for f in rig.FINGERS:
        far = BAR + thick(f) * .92
        out[f] = least_squares(lambda v: np.r_[[(gap(*bent(f, curl(v))[k:k + 2], hold[:2]) - far) * 10 for k in range(3)], .06 * (v - s.x[2:]) / 57], s.x[2:], bounds=(LEAST, MOST)).x
    turns = lambda v: [rot("y", v[0])[0] @ rot("z", v[1])[0], rot("z", v[2])[0], rot("z", v[3])[0]]  # noqa: E731

    def oppose(v):                                               # the thumb goes round the other way, over the fingers' nails
        q, far = bent("thumb", turns(v)), BAR + thick("thumb") * .95
        return np.r_[[(np.linalg.norm(q[k, :2] - hold[:2]) - far) * 6 for k in (2, 3)], (q[3, 2] - hold[2] - .075) * 5, (q[3, 1] - hold[1] + .06) * 3, .10 * (v - [0, -10, -25, -30]) / 57]
    return hold, out, least_squares(oppose, [0, -10., -25, -30]).x


BAR = .027                       # the bar and what is wound round it: its radius
LEAST, MOST = [55, 55, 25], [97, 105, 80]                      # how far a finger bends
HOLD, SHUT, THUMB = _close()


def fist(place, put, hand, shut, thumb):
    """His right hand's fingers; shut, thumb: 0 open .. 1 round the bar."""
    for i, f in enumerate(rig.FINGERS):
        g = hand
        for k in range(3):
            place(f"{f}_0{k + 1}_r")
            g = g @ rot("z", shut * SHUT[f][k]) @ (rot("x", (1.5 - i) * -9 * np.clip(1 - shut, 0, 1)) if k == 0 else np.eye(3))
            put(f"{f}_0{k + 1}_r", g)
    g = hand @ rot("y", thumb * THUMB[0]) @ rot("z", thumb * THUMB[1])
    for k in range(3):
        place(f"thumb_0{k + 1}_r")
        g = g @ rot("z", thumb * THUMB[k + 1]) if k else g
        put(f"thumb_0{k + 1}_r", g)


def cloth(P, R, T, put, place):
    """The skirt hangs plumb and trails; a leg that swings forward takes its sheet along."""
    ring = T > 30 and np.linalg.norm(P[0, INDEX["pelvis"]] - P[-1, INDEX["pelvis"]]) < 1e-4
    yaw = np.arctan2(R[:, INDEX["pelvis"], 0, 2], R[:, INDEX["pelvis"], 2, 2])
    Y = rot("y", np.degrees(yaw))
    down = lambda s: np.einsum("tba,tb->ta", Y, P[:, INDEX[f"calf_{s}"]] - P[:, INDEX[f"thigh_{s}"]])  # noqa: E731
    leg = {s: down(s) for s in "lr"}
    fore = {s: np.degrees(np.arctan2(v[:, 2], np.maximum(-v[:, 1], .12))) for s, v in leg.items()}
    out = {s: np.degrees(np.arctan2(v[:, 0] * (1 if s == "l" else -1), np.maximum(-v[:, 1], .12))) for s, v in leg.items()}
    tip = np.einsum("tab,b->ta", R[:, INDEX["pelvis"]], [0, 0, 1.0])
    pitch = np.degrees(np.arcsin(np.clip(-tip[:, 1], -1, 1)))                     # hips tipped forward
    f0, b0 = np.maximum(np.maximum(fore["l"], fore["r"]) * .80 + 2, 0), np.minimum(np.minimum(fore["l"], fore["r"]) * .80 - 2, 0)
    want = {"f": f0, "b": np.minimum(b0, -np.maximum(pitch, 0) * .25), "l": np.maximum(out["l"] * .6 - 8, 0), "r": np.maximum(out["r"] * .6 - 8, 0)}
    for s, a in want.items():
        for k, share in enumerate((1.0, .92, .70)[:len(rig.SHEETS[s])]):
            lag, w = 2 + 4 * k, 2 + 2 * k
            v = np.concatenate([a[-41:-1], a, a[1:41]]) if ring else np.pad(a, 40, mode="edge")
            v = smooth(np.roll(v, lag), w)[40:40 + T] * share
            if k == 0 and s in "fb":
                v = np.maximum(v, a * .85) if s == "f" else np.minimum(v, a * .85)
            name = f"skirt_{s}{k + 1}"
            place(name)
            turn = rot("x", -v) if s in "fb" else rot("z", v * (1 if s == "l" else -1))
            hip = R[:, INDEX["pelvis"]]
            put(name, np.stack([slerp_half(hip[t], (Y @ turn)[t], (.75, .95, 1.0)[k]) for t in range(T)]))


def solve(ch, frames):
    """Returns (local quats (T,J,4) xyzw, local translations (T,J,3), global rotations, global positions)."""
    T = frames
    unknown = set(ch) - set(BASE)
    assert not unknown, unknown
    c = {k: np.broadcast_to(np.asarray(ch.get(k, v), float), (T,)).copy() for k, v in BASE.items()}
    J = len(NAMES)
    R = np.broadcast_to(np.eye(3), (T, J, 3, 3)).copy()
    P = np.broadcast_to(REST, (T, J, 3)).copy()

    def place(name):
        i = INDEX[name]
        p = PARENT[i]
        P[:, i] = P[:, p] + (R[:, p] @ OFFSET[i][None, :, None])[..., 0]
        return P[:, i]

    def put(name, Rg):
        R[:, INDEX[name]] = Rg

    pel = ypr(c["pyaw"], c["ppitch"], c["proll"])
    P[:, INDEX["pelvis"]] = rig.rest("pelvis") + np.stack([c["px"], c["py"], c["pz"]], -1)
    put("pelvis", pel)
    g = pel
    for name, k in (("spine_01", .28), ("spine_02", .34), ("spine_03", .38)):
        place(name)
        g = g @ ypr(c["sy"] * k, c["sp"] * k, c["sr"] * k)
        put(name, g)
    chest = g
    Yaw = rot("y", c["pyaw"] + c["sy"])
    Hand = rot("y", c["pyaw"] + c["sy"] * c["carry"])
    look = Yaw @ ypr(c["hy"], c["hp"], c["hr"])
    ride = chest @ ypr(c["hy"], c["hp"] - 14, c["hr"])
    head = np.stack([slerp_half(ride[t], look[t], c["hw"][t]) for t in range(T)])
    place("neck_01")
    put("neck_01", np.stack([slerp_half(chest[t], head[t], .5) for t in range(T)]))
    place("Head")
    put("Head", head)
    place("jaw")
    put("jaw", head @ rot("x", c["jw"]))

    for s, sx in (("l", 1.0), ("r", -1.0), ("t", 1.0)):
        S = np.array([sx, 1.0, 1.0])
        q = lambda k: c[f"{k}_{s}"]  # noqa: E731
        if s != "t":
            place(f"clavicle_{s}")
            put(f"clavicle_{s}", chest @ rot("z", sx * q("cu")) @ rot("y", -sx * q("cf")))
        sh = place(f"upperarm_{s}")
        v = np.stack([q("hx"), q("hh"), q("hz")], -1) * S
        target = sh + (Hand @ v[..., None])[..., 0]
        pole = (Yaw @ (np.stack([q("ex"), q("ey"), q("ez")], -1) * S)[..., None])[..., 0]
        a0, b0 = OFFSET[INDEX[f"lowerarm_{s}"]], OFFSET[INDEX[f"hand_{s}"]]
        ax = unit(b0)
        K = np.array([[0, -ax[2], ax[1]], [ax[2], 0, -ax[0]], [-ax[1], ax[0], 0]])
        turn = lambda d: np.eye(3) + np.sin(np.radians(d))[:, None, None] * K + (1 - np.cos(np.radians(d)))[:, None, None] * (K @ K)  # noqa: E731
        if s == "r":
            target[:, 1] = np.maximum(target[:, 1], .325)        # the bar when the box lies flat on its lashings
            lean = c["cs"] * floor_angle(target[:, 1]) + 360 * c["over"]
            box = rot("y", c["cy"]) @ rot("x", c["cd"] * lean + (1 - c["cd"]) * c["cp"])
            bar = box[:, :, 0]
            if c["bw"].any():
                world = np.stack([c["bx"], c["by"], c["bz"]], -1)
                target += (world - target) * c["bw"][:, None]
            off = np.stack([q("gx"), q("gy"), q("gz")], -1)
            roll, bend = np.radians(q("gr"))[:, None], np.radians(q("we"))[:, None]
            arm = unit(sh - target)
            for _ in range(14):                                  # the fist lies on the bar, bent back at the wrist
                y = unit(arm - bar * (arm * bar).sum(-1, keepdims=True))
                thumb = -bar * np.cos(roll) + np.cross(y, bar) * np.sin(roll)
                palm = np.cross(y, thumb)
                hand = np.stack([palm * np.cos(bend) - y * np.sin(bend), y * np.cos(bend) + palm * np.sin(bend), thumb], -1)
                Ra, Rb = _limb(sh, target + off - (hand @ HOLD[:, None])[..., 0], pole, a0, b0)
                arm = unit(arm - unit((Rb @ b0[:, None])[..., 0]))
            inner = np.einsum("tba,tbc->tac", Rb, hand)
            twist = np.degrees(2 * np.arctan2(np.einsum("ab,tba->t", K, inner) * -1, 1 + np.einsum("tii->t", inner)))
            twist = np.degrees(np.unwrap(np.radians(twist)))     # it may go over the top, but it may not jump
        else:
            Ra, Rb = _limb(sh, target, pole, a0, b0)
            twist = sx * q("wt")
            hand = Rb @ turn(twist) @ rot("z", -sx * q("wf")) @ rot("x", -q("wd"))
        # his right arm goes right round when he swings the box: its shoulder may not count the turns
        round_ = lambda a: (a - .5) % (2 * np.pi) + .5  # noqa: E731
        share = {"l": lambda a: .5 * ((a + np.pi) % (2 * np.pi) - np.pi), "r": lambda a: .75 * np.sin(a), "t": lambda a: .25 * round_(a)}[s]
        place(f"shoulder_{s}")
        half, wrung = between(chest if s == "t" else R[:, INDEX[f"clavicle_{s}"]], Ra, unit(a0), share)
        put(f"shoulder_{s}", half)
        wrung = round_(wrung) if s == "t" else np.zeros(T)       # the graft was sewn on the wrong way round: spread over its length
        put(f"upperarm_{s}", Ra @ about(unit(a0), -.5 * wrung))
        place(f"lowerarm_{s}")
        put(f"lowerarm_{s}", Rb @ turn(twist * .5) @ about(ax, -.25 * wrung))              # half of the twist lies in the forearm
        place(f"hand_{s}")
        put(f"hand_{s}", hand)
        if s == "r":
            fist(place, put, hand, q("fc") / 100, q("tc") / 100)
            P[:, INDEX["coffin"]] = P[:, INDEX["hand_r"]] + (hand @ HOLD[:, None])[..., 0] - off
            put("coffin", box)
            continue
        for i, f in enumerate(rig.FINGERS):
            stagger = 1.0 + (i - 1.5) * 0.14
            place(f"{f}_01_{s}")
            g = hand @ rot("z", -sx * q("fc") * stagger) @ rot("x", -(1.5 - i) * q("fs"))
            put(f"{f}_01_{s}", g)
            for k, more in ((2, 1.05), (3, .62)):                # it rolls up: the middle joint most, the last one least
                place(f"{f}_0{k}_{s}")
                g = g @ rot("z", -sx * q("fc") * more * stagger)
                put(f"{f}_0{k}_{s}", g)
        place(f"thumb_01_{s}")
        g = hand @ rot("z", sx * q("tc") * .35) @ rot("x", -.5 * q("fs"))
        put(f"thumb_01_{s}", g)
        for k, more in ((2, .65), (3, .60)):
            place(f"thumb_0{k}_{s}")
            g = g @ rot("z", sx * q("tc") * more)
            put(f"thumb_0{k}_{s}", g)

    for s, sx in (("l", 1.0), ("r", -1.0)):
        q = lambda k: c[f"{k}_{s}"]  # noqa: E731
        hip = place(f"thigh_{s}")
        foot = ypr(sx * q("fy"), q("fp"), sx * q("fr"))
        target = rig.rest(f"foot_{s}") + np.stack([sx * q("fx"), q("fh"), q("fz")], -1)
        # the knee points between where the hips and the toes do, and swings with them when he goes down
        pole = (rot("y", c["pyaw"] * 0.6 + sx * q("fy") * 0.5) @ rot("x", np.clip(c["ppitch"] - 30, 0, 90)) @
                np.stack([sx * q("kx"), np.zeros(T), np.ones(T)], -1)[..., None])[..., 0]
        Ra, Rb = _limb(hip, target, pole, OFFSET[INDEX[f"calf_{s}"]], OFFSET[INDEX[f"foot_{s}"]])
        put(f"thigh_{s}", Ra)
        place(f"hip_{s}")
        put(f"hip_{s}", between(pel, Ra, unit(OFFSET[INDEX[f"calf_{s}"]]), lambda a: .5 * ((a + np.pi) % (2 * np.pi) - np.pi))[0])
        place(f"calf_{s}")
        put(f"calf_{s}", Rb)
        place(f"foot_{s}")
        put(f"foot_{s}", foot)
        place(f"ball_{s}")
        put(f"ball_{s}", foot @ rot("x", -q("tb")))
    cloth(P, R, T, put, place)

    L = np.empty_like(R)
    for i, p in enumerate(PARENT):
        L[:, i] = R[:, i] if p < 0 else np.swapaxes(R[:, p], -1, -2) @ R[:, i]
    quats = to_quat(L)
    for t in range(1, T):  # shortest path between frames
        flip = (quats[t] * quats[t - 1]).sum(-1) < 0
        quats[t][flip] *= -1
    trans = np.broadcast_to(OFFSET, (T, J, 3)).copy()
    trans[:, INDEX["pelvis"]] = P[:, INDEX["pelvis"]] - REST[INDEX["root"]]
    h, k = INDEX["hand_r"], INDEX["coffin"]
    trans[:, k] = np.einsum("tba,tb->ta", R[:, h], P[:, k] - P[:, h])
    return quats, trans, R, P
