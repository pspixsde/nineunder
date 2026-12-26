"""How he comes out of the den: he walks up to the two chains across its mouth, gets the notch under the axe's crescent
over them, hauls, and goes on through. moves.py exports it; `python emerge.py out.jpg 12 0,60 [from:to]` shows it with
the mouth and the chains drawn in, and without arguments it measures it.

The axe stays upright from the first step to the last: behind the piers there is no room to let it trail.
The game moves him by travel() and works the chains by the beats (den_chains.hpp): keep them in step.
"""
import sys

import numpy as np
from scipy.interpolate import PchipInterpolator

import clips
import rig
from clips import STAND, WALK_SPEED, add, clear_floor, on_feet, poses, shake
from solver import solve

HOOK, FIRST, SECOND, BITES, DUR = 3.28, 3.62, 4.50, 4.68, 8.0
# (seconds, metres a second), straight in between
PACE = [(0, WALK_SPEED), (2.0, WALK_SPEED), (2.5, 0), (3.36, 0), (3.60, .55), (3.85, .10), (4.42, .16), (4.52, 1.9), (4.74, 1.5), (4.95, .15), (5.10, .15), (5.40, WALK_SPEED), (7.30, WALK_SPEED), (7.80, 0), (DUR, 0)]
NOTCH = np.array([.135, 1.30, 0.0])     # in the axe's own space: between the haft and the crescent's lower horn
SCALE, SCENE = 4 / 3, 1.16               # model -> game; the den's kit -> game


def travel(t):
    """Metres he has come since the start. emergeTravel() in den_chains.cpp."""
    kt, v = np.array(PACE, float).T
    t = np.asarray(t, float)
    s = np.concatenate(([0], np.cumsum(np.diff(kt) * (v[1:] + v[:-1]) / 2)))
    i = np.clip(np.searchsorted(kt, t, "right") - 1, 0, len(kt) - 2)
    d = np.clip(t, kt[0], kt[-1]) - kt[i]
    return s[i] + v[i] * d + (v[i + 1] - v[i]) / (kt[i + 1] - kt[i]) * d * d / 2


clips.GO["emerge"] = travel

# He holds it to himself, the crescent ahead of him.
MARCH = {"hx_r": .36, "hh_r": -.56, "hz_r": .46, "ae_r": 81.0, "ay_r": 28.0, "ar_r": 0.0, "ex_r": .9, "ey_r": -.3, "ez_r": -.7}


def footfalls():
    """foot -> [(leaves, lands, where, how high)]; the stride of walk(), set down where the scene needs it."""
    at = lambda t: float(travel(t))  # noqa: E731
    land = .54
    stop, end = at(2.5), at(DUR)
    out = {"l": [(.868, 1.40, at(1.40) + land, .13), (2.20, 2.62, stop + .30, .10)],
           "r": [(.168, .70, at(.70) + land, .13), (1.568, 2.10, stop - .26, .11)]}
    # He throws himself into it, and it lets go: the right foot has to catch all of him.
    out["l"] += [(3.42, 3.72, stop + .62, .06), (4.98, 5.42, at(5.42) + land, .12)]
    out["r"] += [(4.44, 4.70, at(4.95) + .36, .12)]
    t, s = 5.60, "r"
    while t + .53 < 7.30:
        out[s].append((t, t + .53, at(t + .53) + land, .13))
        t, s = t + .70, "l" if s == "r" else "r"
    out[s].append((t, min(t + .50, 7.60), end + (STAND["bz_l"] if s == "l" else STAND["bz_r"]), .09))
    s = "l" if s == "r" else "r"
    out[s].append((7.37, 7.75, end + (STAND["bz_l"] if s == "l" else STAND["bz_r"]), .06))
    return out


def feet(ch, n):
    t = np.arange(n) / clips.FPS
    go = travel(t)
    first = {"l": .54, "r": -WALK_SPEED * .70 + .54}
    for s, falls in footfalls().items():
        z, h, p, here = np.full(n, first[s]), np.zeros(n), np.zeros(n), first[s]
        for off, on, to, high in falls:
            u = np.clip((t - off) / (on - off), 0, 1)
            far = min(1.0, abs(to - here) / 1.4)
            z = np.where(t >= off, here + (to - here) * PchipInterpolator([0, .12, .5, .88, 1], [0, .05, .56, .985, 1])(u), z)
            h += np.where((u > 0) & (u < 1), high * np.sin(np.pi * u ** .85) ** 1.5, 0)
            # up on his toes before it leaves, down on the heel
            rise = np.clip((t - off + .34) / .34, 0, 1) ** 1.8 * 32 * far * (t < off)
            swing = PchipInterpolator([0, .22, .62, 1], [32, 36, -6, -15])(u) * far * ((t >= off) & (t < on))
            p += rise + swing + np.where(t >= on, -15 * far * np.maximum(1 - (t - on) / .13, 0) ** 1.5, 0)
            here = to
        ch[f"bz_{s}"], ch[f"bh_{s}"], ch[f"fp_{s}"] = z - go, h, p
        ch[f"bx_{s}"] = np.full(n, .0)
        ch[f"fy_{s}"] = np.full(n, 8.0)
    return ch, n


def emerge():
    held = {"hx_l": .40, "hh_l": -.72, "hz_l": .30, "ex_l": .8, "ez_l": -.8}
    start = {**MARCH, **held, "py": -.13, "ppitch": 7, "sp": 14, "np": 4, "hp": 8, "jaw": 4}
    haul = {"py": -.27, "pz": .0, "ppitch": 9, "sp": 17, "np": 2, "hp": -16, "hy": 6, "jaw": 20, "cu_r": 2, "cf_r": 14, "hx_r": .20, "hh_r": -.66, "hz_r": .44, "ae_r": 79, "ay_r": 6, "sy": 4}
    k = [(1.9, {**start, "hp": 4}),
         # there they are: he comes to a stand and looks up at them
         (2.45, {**MARCH, "py": -.085, "ppitch": 2, "sp": 6, "hp": -12, "np": 0, "jaw": 6, "hy": -3, "hx_l": .44, "hh_l": -.70, "hz_l": .22}),
         # up with it, as high as the shoulder, over the upper one ...
         (2.98, {"py": -.03, "pz": -.05, "ppitch": -4, "sp": -5, "sy": -10, "sr": -3, "np": 2, "hp": -14, "hy": 6, "jaw": 10, "cu_r": 14, "cf_r": 0, "hx_r": .26, "hh_r": -.12, "hz_r": .44, "ae_r": 84, "ay_r": 8, "ex_r": 1.0, "ey_r": -.2, "ez_r": -.2,
                 "hx_l": .56, "hh_l": -.62, "hz_l": .02}),
         # ... and down on both of them
         (HOOK, {"py": -.09, "pz": .0, "ppitch": 5, "sp": 9, "sy": -2, "sr": 0, "hp": -10, "cu_r": 6, "cf_r": 8, "hx_r": .24, "hh_r": -.40, "hz_r": .44, "ae_r": 82, "ay_r": 6, "jaw": 14}),
         (3.50, {**haul, "py": -.17, "hh_r": -.52, "ae_r": 81}),
         # the upper one goes; the other holds him
         (FIRST + .05, {**haul, "py": -.20, "hh_r": -.57, "ae_r": 80}), (3.90, haul),
         (4.18, {**haul, "py": -.37, "pz": -.03, "sp": 20, "ppitch": 10, "ae_r": 78, "hp": -6, "jaw": 27, "hx_l": .62, "hh_l": -.50, "hz_l": -.12}), (SECOND - .04, {**haul, "py": -.42, "pz": -.04, "sp": 22, "ppitch": 11, "ae_r": 77, "hp": -4, "jaw": 32}),
         # it breaks: all that weight goes down after the axe, into the stone
         (BITES, {"py": -.34, "pz": .20, "ppitch": 20, "sp": 34, "sy": 14, "sr": 3, "np": -4, "hp": 12, "hy": -4, "jaw": 24, "cu_r": 0, "cf_r": 24, "hx_r": .04, "hh_r": -.68, "hz_r": .68, "ae_r": -26, "ay_r": 16, "ex_r": .8, "ey_r": 0.0, "ez_r": -.5,
                  "hx_l": .64, "hh_l": -.44, "hz_l": -.20}),
         (4.86, {"py": -.36, "sp": 36, "hp": 14, "ae_r": -25, "jaw": 12}),
         # he looks at what is out there, and takes it up again
         (5.12, {"py": -.27, "pz": .10, "ppitch": 13, "sp": 24, "sy": 4, "hp": -2, "hy": 0, "jaw": 10, "cu_r": 10, "hx_r": .22, "hh_r": -.56, "hz_r": .60, "ae_r": 14, "ay_r": 22}),
         (5.50, {**MARCH, **held, "py": -.14, "pz": 0.0, "ppitch": 7, "sp": 14, "sy": 0, "np": 4, "hp": 4, "jaw": 6, "ae_r": 74, "cf_r": 4, "cu_r": 0}),
         (6.0, {**MARCH, **held, "py": -.13}), (7.2, {**MARCH, **held, "py": -.13, "ppitch": 7, "sp": 14, "np": 4, "hp": 6})]
    ch, n = poses(DUR, k, lag=.6, start=start, end=STAND)
    ch, n = feet(ch, n)
    t = np.arange(n) / clips.FPS
    # the walk on top of it: his weight from foot to foot, for as long as he is under way
    pace = np.interp(t, *np.array(PACE, float).T)
    on = np.clip(pace / WALK_SPEED, 0, 1) * np.where((t > 3.0) & (t < 5.0), 0, 1)
    w = 2 * np.pi / 1.40
    late = lambda d: w * (t - np.where(t > 4.9, 5.43 - 1.40, 0) - d)  # noqa: E731   (the second walk starts on the left foot at 5.42)
    ch = add(ch, n, px=.055 * on * np.sin(late(.05)), py=-.030 * on * np.cos(2 * late(.10)), proll=-3.0 * on * np.sin(late(.13)), pyaw=-6 * on * np.cos(late(0)), sy=9 * on * np.cos(late(.10)), sr=3.5 * on * np.sin(late(.20)),
             sp=2.0 * on * np.cos(2 * late(.22)), hy=-3 * on * np.cos(late(.12)), hr=-1.6 * on * np.sin(late(.05)), hz_l=-.10 * on * np.cos(late(.14)), hh_l=.025 * on * np.cos(2 * late(.22)), hh_r=.018 * on * np.cos(2 * late(.2)),
             ae_r=1.5 * on * np.cos(2 * late(.28)), cu_l=2.5 * on * np.cos(2 * late(.24)), cu_r=2.5 * on * np.cos(2 * late(.24)))
    # the strain runs through all of him
    hard = np.clip((t - FIRST - .10) / .35, 0, 1) * (t < SECOND)
    j = lambda hz, ph=0.0: hard * hard * np.sin(2 * np.pi * hz * t + ph)  # noqa: E731
    ch = add(ch, n, hh_r=.010 * j(10.5), hz_r=.008 * j(8.3, 1), ae_r=.8 * j(11.2, 2), cu_r=2.2 * j(9.4), sp=.8 * j(7.7), hr=2.0 * j(8.8, 1), jaw=2.0 * j(9.9), py=.006 * j(7.1))
    ch = add(ch, n, ae_r=shake(n, FIRST, 2.2) + shake(n, BITES, 2.6), hh_r=shake(n, FIRST, .02, 9) + shake(n, BITES, .018, 13), cu_l=shake(n, BITES, 6, 7), cu_r=shake(n, FIRST, 5, 9) + shake(n, BITES, 4, 9), hp=shake(n, BITES, 4, 8), py=shake(n, BITES, -.02, 6, .12))
    return ch, n


# Where the notch has to be while he is at the chains (game metres from the den's middle: out from it, up, forward): over
# them before it is among them, down on the upper one (3.95 up, .49 forward where he hooks it) until that goes, then on the
# lower one (3.4), then what that gives.
GUIDE = [(1.90, 1.36, 4.22, -.40), (2.25, 1.40, 4.42, .0), (2.62, 1.42, 4.50, .34), (2.98, 1.44, 4.50, .46), (HOOK, 1.46, 4.18, .52), (3.38, 1.47, 3.98, .55), (3.50, 1.48, 3.82, .62), (FIRST, 1.48, 3.72, .70), (3.76, 1.48, 3.44, .88), (4.10, 1.48, 3.38, .98), (4.30, 1.48, 3.36, 1.02),
         (SECOND, 1.48, 3.30, 1.10)]


def guided(ch, n):
    """Moves the fist until the notch is on GUIDE."""
    t = np.arange(n) / clips.FPS
    kt, *want = np.array(GUIDE).T
    want = np.stack([PchipInterpolator(kt, w)(np.clip(t, kt[0], kt[-1])) for w in want], -1)
    on = clips.smooth((t - 1.60) / .60) * (1 - clips.smooth((t - SECOND) / .05))
    for _ in range(6):
        R, P = solve(ch, n)
        d = want - ((notch(R, P) + travel(t)[:, None] * [0, 0, 1]) * SCALE + [SIDE[0], 0, START])
        d = (d / SCALE)[..., None]
        yaw = np.broadcast_to(ch.get("pyaw", 0) + np.asarray(ch.get("sy", 0)), (n,))
        d = (np.swapaxes(rig.rot("y", yaw), -1, -2) @ d)[..., 0] * on[:, None]
        for c, v in (("hx_r", -d[:, 0]), ("hh_r", d[:, 1]), ("hz_r", d[:, 2])):
            ch[c] = np.broadcast_to(ch[c], (n,)) + v
    return ch, n


def finish():
    return clear_floor(*guided(*on_feet(*emerge())), clips.BITE)


def notch(R, P):
    """Where a chain lies in the axe, in the clip's own metres."""
    i = rig.INDEX["axe"]
    return P[:, i] + (R[:, i] @ (clips.axe_frame() @ NOTCH)[:, None])[..., 0]


START = -4.75           # m, game: where he starts from, along the den's axis (kDenStart)
SIDE = (2.2, 2.6)       # m, game: how far from its middle, inside and at the end
RING = np.array([4.05, 3.95, .42]) * SCENE


def report():
    ch, n = finish()
    R, P = solve(ch, n)
    t = np.arange(n) / clips.FPS
    print(f"travel {travel(DUR):.3f} m, in the game {START:.2f} .. {START + travel(DUR) * SCALE:.2f}")
    H = notch(R, P)
    for s in (2.1, 2.3, 2.45, 2.8, 2.98, 3.1, HOOK, 3.4, 3.5, FIRST, 3.8, 4.2, 4.4, SECOND, 4.55, 4.6, BITES, 5.0):
        f = round(s * 60)
        g = (H[f] + [0, 0, travel(t[f])]) * SCALE + [SIDE[0], 0, START]          # his axe is on the side of the middle
        taut = 2 * np.hypot(np.hypot(RING[1] - g[1], g[2] - RING[2]), RING[0] - g[0]) + 2 * g[0]
        print(f"{s:.2f}  notch x {g[0]:.2f} y {g[1]:.2f} z {g[2]:.2f}  taut {taut:.2f}  body z {START + travel(t[f]) * SCALE:.2f}  hand y {P[f, rig.INDEX['axe'], 1] * SCALE:.2f}")
    X = np.einsum("tij,pj->tpi", R[:, rig.INDEX["axe"]], clips.axe_points() - rig.rest("axe")) + P[:, rig.INDEX["axe"], None]
    G = X * SCALE + np.stack([np.interp(t, [SECOND, DUR], SIDE), 0 * t, START + travel(t) * SCALE], -1)[:, None]
    print("axe: lowest", round(G[..., 1].min(), 3), "nearest the middle", round(G[..., 0].min(), 2), "outermost", round(G[..., 0].max(), 2))
    under = (G[..., 2] > -2.7) & (G[..., 2] < .55)
    print("highest under the lintel", round(np.where(under, G[..., 1], 0).max(), 2), "of", round(5.2 * SCENE, 2))
    for s in "lr":                                      # does a planted foot stay where it is?
        q = P[:, rig.INDEX[f"toe_{s}"]] + travel(t)[:, None] * [0, 0, 1]
        still = (np.asarray(ch[f"fh_{s}"]) < .02) & (P[:, rig.INDEX[f"toe_{s}"], 1] < rig.rest(f"toe_{s}")[1] + .004)
        v = np.abs(np.diff(q[:, 2]) * 60)[still[1:] & still[:-1]]
        print(f"toe_{s}: slides at most {v.max():.3f} m/s on the ground")


def show(out, count, yaws, span):
    import preview
    from PIL import ImageDraw
    ch, n = finish()
    R, P = solve(ch, n)
    H, ims = notch(R, P), []
    stage = preview.Stage(400, 460)
    for y in yaws:
        for f in np.round(np.linspace(*span, count) * 60).astype(int):
            go = float(travel(f / 60))
            look, dist, fov = np.array([-.5, 1.75, .3]), 10.5, 30
            im = stage.shot(R[f], P[f], y, pitch=2, dist=dist, look=tuple(look), slide=go)
            a, b = np.radians(y), np.radians(2)
            d = np.array([np.sin(a) * np.cos(b), np.sin(b), np.cos(a) * np.cos(b)])
            s = np.cross([0, 1, 0], d)
            s /= np.linalg.norm(s)
            u, eye, foc = np.cross(d, s), look + d * dist, 230 / np.tan(np.radians(fov) / 2)

            def px(p):
                q = np.asarray(p, float) - eye
                return 200 + (q @ s) / -(q @ d) * foc, 230 - (q @ u) / -(q @ d) * foc
            # the mouth, moved into his space: he is the one with the axe toward -x, standing at +x
            here = np.array([SIDE[0], 0, START + go * SCALE])
            local = lambda p: (np.asarray(p, float) - here) / SCALE  # noqa: E731
            w = ImageDraw.Draw(im)
            post = [local(np.array(p) * SCENE) for p in ((3.5, 0, .3), (3.5, 5.2, .3), (-3.5, 5.2, .3), (-3.5, 0, .3))]
            w.line([px(p) for p in post], fill=(120, 150, 190), width=2)
            if HOOK <= f / 60 < SECOND:
                h = H[f]
                m = h.copy()
                m[0] = 2 * local([0, 0, 0])[0] - h[0]
                w.line([px(p) for p in (local(RING), h, m, local(RING * [-1, 1, 1]))], fill=(230, 160, 90), width=3)
            w.text((6, 6), f"{f / 60:.2f}", fill=(255, 235, 120))
            ims.append(im)
    preview.sheet(ims, count).save(out, quality=88)


if __name__ == "__main__":
    if len(sys.argv) < 2:
        report()
    else:
        a, b = [float(v) for v in sys.argv[4].split(":")] if len(sys.argv) > 4 else (0, DUR)
        show(sys.argv[1], int(sys.argv[2]), [float(v) for v in sys.argv[3].split(",")], (a, b))
