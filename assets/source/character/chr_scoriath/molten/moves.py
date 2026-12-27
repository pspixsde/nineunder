"""What the ground does to him (wading in ink, dropping off a ledge, landing), the finisher on a Hellhound, and breaking a toll stone. Own file and own GLB
(`export.py moves` -> chr_scoriath_moves.glb), so that a new move does not cost another copy of the model in git.

The game: player_animator.cpp. Numbers it needs are in WADE_*; the clips are blended as part of his gait, so he can
still cast over them.
"""
import numpy as np

import clips
import rig
from clips import _feet, _run_foot, both, ground, hold, left, loop, mirror, poses, right, track

# Wading: the feet stay under the ink, so they may slide in it. What shows is the leg torn out of it at the knee.
WADE_SPEED = 2.4
WADE_DUR = 1.0
WADE_FEET = {"l": (0.06, 0.52), "r": (0.56, 0.52)}  # planted at, for how many seconds


def wade():
    """Every step is won: he throws his weight over the leg that stands, tears the other one out by the hip, the knee
    comes up to his belt, and he falls forward onto it. The claws are held clear of the ink and row."""
    d = WADE_DUR
    P = lambda p: p * d  # noqa: E731
    a = [  # over the left leg, the right one is torn out
        (P(.08), dict(py=-.16, px=.02, pz=.10, pyaw=-12, ppitch=20, proll=-4, sp=14, sy=16, sr=3, hp=2, hr=2)),
        (P(.24), dict(py=-.12, px=.09, pz=.02, pyaw=-4, ppitch=22, proll=9, sp=20, sy=4, sr=-12, hp=8, hr=-6)),
        (P(.40), dict(py=.01, px=.07, pz=.08, pyaw=8, ppitch=12, proll=8, sp=2, sy=-10, sr=-9, hp=-2, hr=-4)),
    ]
    arm = [
        (P(.10), {**right(hx=.12, hh=.24, hz=.34, cu=12, cf=14, wf=-14, wd=12, fc=-10, fs=10, ex=.2, ey=.3),
                  **left(hx=.24, hh=.30, hz=-.26, cu=18, cf=-10, wf=8, wd=-10, fc=6, fs=4, ex=.2, ey=.4)}),
        (P(.34), {**right(hx=.22, hh=.20, hz=.10, cu=8, cf=2, wf=10, wd=0, fc=14, fs=0, ex=.2, ey=.3),
                  **left(hx=.26, hh=.42, hz=.02, cu=22, cf=0, wf=-6, wd=2, fc=-4, fs=8, ex=.2, ey=.4)}),
    ]
    half = a + arm
    ch, n = loop(d, half + [(t + d / 2, mirror(p)) for t, p in half], lag=1.6)
    for s, (p, st) in WADE_FEET.items():
        ch.update(_run_foot(s, d, WADE_SPEED, p, st, .62, .05, n, lift=.56, push=.8))
    return ch, n


def fall():
    """Off the edge: the leading leg reaches out over nothing, the arms are flung up as the weight goes, then the legs
    come together under him and feel for the ground. The game holds the last frame for as long as he falls."""
    ch, n = poses(0.90, [
        (0.0, dict(py=-.02, ppitch=6, sp=-2, hp=6)),
        (0.13, dict(py=.05, pz=.03, ppitch=12, pyaw=-10, sp=-16, sy=10, sr=-4, hp=22, hr=2,
                    **_feet((.44, .40, -6, 10, .02), (-.46, .30, 42, 12, .03)))),
        (0.34, dict(py=.07, pz=.02, ppitch=6, pyaw=-4, sp=-20, sy=4, sr=2, hp=30, hr=-2,
                    **_feet((.24, .16, 16, 4, .10), (-.20, .24, 34, 4, .09)))),
        (0.62, dict(py=.05, pz=.0, ppitch=8, pyaw=0, sp=-14, sy=-2, sr=-2, hp=30, hr=2,
                    **_feet((.20, .10, 22, 0, .13), (-.14, .16, 30, 0, .12)))),
        (0.90, dict(py=.05, pz=.0, ppitch=8, pyaw=1, sp=-13, sy=0, sr=0, hp=30, hr=0,
                    **_feet((.20, .10, 22, 0, .13), (-.14, .15, 30, 0, .12)))),
        (0.10, both(hx=.24, hh=.40, hz=-.10, cu=14, cf=-12, wf=8, wd=-8, fc=-6, fs=8, ex=.2, ey=.5, ez=.2)),
        (0.30, {**left(hx=.26, hh=1.10, hz=.14, cu=26, cf=-8, wf=-14, wd=6, fc=-22, fs=20, tc=-10, ex=.2, ey=.4, ez=.2),
                **right(hx=.40, hh=.72, hz=-.16, cu=24, cf=-12, wf=-12, wd=2, fc=-20, fs=18, tc=-10, ex=.2, ey=.4, ez=.2)}),
        (0.62, {**left(hx=.32, hh=.98, hz=.08, cu=24, cf=-6, wf=-6, wd=4, fc=-18, fs=16, tc=-8, ex=.2, ey=.4, ez=.2),
                **right(hx=.34, hh=.88, hz=-.06, cu=26, cf=-8, wf=-8, wd=4, fc=-18, fs=16, tc=-8, ex=.2, ey=.4, ez=.2)}),
        (0.90, {**left(hx=.30, hh=1.02, hz=.10, cu=25, cf=-7, wf=-8, wd=4, fc=-18, fs=16, tc=-8, ex=.2, ey=.4, ez=.2),
                **right(hx=.36, hh=.84, hz=-.08, cu=25, cf=-9, wf=-8, wd=4, fc=-18, fs=16, tc=-8, ex=.2, ey=.4, ez=.2)}),
    ], lag=.4, end_base=False)
    return ch, n


def land():
    """The mass arrives: knees and hips give until he is nearly sitting, both arms come down past his knees and the left
    claw strikes the ground; a beat of nothing; then he heaves it all up again, back first."""
    stand = _feet((.30, 0, 0, 0, .16), (-.24, .02, 12, 10, .15))
    ch, n = poses(0.86, [
        (0.0, dict(py=-.10, pz=.0, ppitch=10, sp=-8, hp=18, **_feet((.24, 0, 4, 0, .14), (-.18, .02, 14, 8, .14)),
                   **both(hx=.42, hh=.50, hz=.06, cu=18, cf=-4, fc=-16, fs=14, ex=.2, ey=.3, ez=.2))),
        (0.075, dict(py=-.58, pz=-.12, ppitch=30, sp=16, hp=2, pyaw=4, sy=-6, sr=-4, **stand,
                     **left(hx=.14, hh=-.22, hz=.44, cu=-6, cf=16, wf=-20, wd=26, fc=-20, fs=18, ex=.1, ey=.2, ez=.1),
                     **right(hx=.40, hh=.02, hz=-.10, cu=0, cf=0, wf=6, wd=0, fc=4, fs=8, ex=.1, ey=.3, ez=.1))),
        (0.15, dict(py=-.66, pz=-.10, ppitch=33, sp=22, hp=-2, pyaw=5, sy=-8, sr=-5, **stand,
                    **left(hx=.13, hh=-.24, hz=.46, cu=-8, cf=18, wf=-22, wd=28, fc=-20, fs=20, ex=.1, ey=.2, ez=.1),
                    **right(hx=.36, hh=-.06, hz=-.24, cu=-2, cf=-6, wf=10, wd=-4, fc=8, fs=6, ex=.1, ey=.3, ez=.1))),
        (0.24, dict(py=-.60, pz=-.08, ppitch=31, sp=22, hp=-6, pyaw=5, sy=-7, sr=-4, **stand,
                    **left(hx=.13, hh=-.20, hz=.44, cu=-6, cf=17, wf=-20, wd=26, fc=-10, fs=14, ex=.1, ey=.2, ez=.1))),
        (0.46, dict(py=-.14, pz=.04, ppitch=8, sp=2, hp=-8, pyaw=1, sy=2, sr=1, **_feet((.28, 0, 0, 0, .12), (-.20, .03, 10, 8, .11)),
                    **both(hx=.10, hh=.02, hz=.06, cu=8, cf=4, wf=4, wd=0, fc=8, fs=2, ex=0, ey=.1, ez=0))),
        (0.60, dict(py=.03, pz=.0, ppitch=-2, sp=-7, hp=-4, **_feet((.16, .07, 6, 0, .07), (-.06, .02, 4, 2, .06)),
                    **both(cu=6, cf=-3))),
        (0.72, dict(**_feet((.0, .0, 0, 0, .0), (.0, .0, 0, 0, .0)))),
    ], lag=.35)
    return ground(ch, n)


# Seconds into the clip (game: kHoundFinisher in finisher.hpp). The Hellhound's half is solved against this one:
# chr_hellhound/flayed/moves.py, run after `export.py moves`.
HOUND_DUR = 1.40
HOUND_GRAB, HOUND_PIN, HOUND_BLOW, HOUND_RIP, HOUND_LET_GO = 0.18, 0.34, 0.68, 0.86, 0.94
HOUND_GAP = 1.55  # from him to the Hellhound, metres


def finisher_hound():
    """Butchery, not a feast. He slaps the left claw over its skull and drives the head to the stone with all his weight,
    kneels on the arm while it scrabbles, and puts the right fist down through the nape. He tears it out and is
    already getting up; nothing in there was worth the stoop."""
    from solver import solve
    d = HOUND_DUR
    g, p, b, r, o = HOUND_GRAB, HOUND_PIN, HOUND_BLOW, HOUND_RIP, HOUND_LET_GO
    stand = _feet((.44, 0, 0, 0, .10), (-.42, .10, 30, 30, .12))
    keys = [
        (0.0, dict(py=-.08, ppitch=8, sp=6)),
        (.09, dict(py=-.16, pz=.04, ppitch=14, sp=-8, hp=6, pyaw=8, sy=16, sr=4, **_feet((.42, .13, -12, 0, .04), (-.52, .10, 46, 30, .06)))),
        (g, dict(py=-.14, pz=.10, ppitch=10, sp=-4, hp=14, pyaw=-4, sy=-8, sr=-3, **stand)),
        (p, dict(py=-.34, pz=.12, ppitch=20, sp=4, hp=20, pyaw=-8, sy=-14, sr=-6, hr=4, **stand)),
        (p + .06, dict(py=-.33, pz=.12, ppitch=19, sp=2, hp=20, pyaw=-9, sy=-16, sr=-6, hr=5, **stand)),
        (.52, dict(py=-.24, pz=.10, ppitch=12, sp=-12, hp=24, pyaw=-14, sy=-30, sr=-12, hr=8, **stand)),
        (.56, dict(py=-.23, pz=.09, ppitch=11, sp=-14, hp=25, pyaw=-15, sy=-32, sr=-13, hr=8, **stand)),
        (b, dict(py=-.34, pz=.20, ppitch=19, sp=8, hp=20, pyaw=4, sy=8, sr=2, hr=-4, **stand)),
        (b + .10, dict(py=-.35, pz=.19, ppitch=19, sp=9, hp=18, pyaw=5, sy=9, sr=2, hr=-5, **stand)),
        (r - .03, dict(py=-.32, pz=.16, ppitch=18, sp=5, hp=18, pyaw=4, sy=6, sr=1, hr=-3, **stand)),
        (o, dict(py=-.26, pz=.02, ppitch=13, sp=-6, hp=14, pyaw=-10, sy=-22, sr=-6, hr=4, **_feet((.40, 0, 0, 0, .09), (-.34, .05, 24, 22, .10)))),
        (1.12, dict(py=-.12, pz=.0, ppitch=4, sp=-8, hp=6, pyaw=-3, sy=-6, sr=-2, hr=2, **_feet((.20, .05, 6, 0, .05), (-.10, .03, 10, 8, .05)))),
        (1.26, dict(py=.01, ppitch=-1, sp=-4, hp=-2, **_feet((.04, .03, 3, 0, .02), (-.02, .02, 4, 2, .02)))),
        # the left claw wide over the skull, then shut on it; the right one a fist that opens as it comes out
        (0.0, left(cu=6, cf=10)),
        (.10, left(cu=22, cf=10, wf=-20, wd=26, fc=-24, fs=22, tc=-16, ex=.3, ey=0, ez=.2)),
        (g + .02, left(cu=8, cf=20, wf=-4, wd=18, fc=2, fs=16, tc=4, ex=.2, ey=0, ez=.1)),
        (p, left(cu=0, cf=22, wf=-2, wd=22, fc=10, fs=16, tc=10, ex=.2, ey=0, ez=.1)),
        (r, left(cu=0, cf=22, wf=-2, wd=22, fc=10, fs=16, tc=10, ex=.2, ey=0, ez=.1)),
        (o + .10, left(cu=6, cf=4, wf=-12, wd=8, fc=-16, fs=14, tc=-8, ex=.1, ey=0, ez=0)),
        (g, right(cu=6, cf=-6, wf=4, wd=-4, fc=8, fs=0, tc=0, ex=.1, ey=.1, ez=0)),
        (.50, right(cu=24, cf=-20, wf=0, wd=0, fc=46, fs=-4, tc=34, ex=.47, ey=.26, ez=-.27)),
        (.58, right(ex=.47, ey=.26, ez=-.27)),
        (b, right(cu=2, cf=26, wf=0, wd=0, fc=52, fs=-6, tc=38, ex=.41, ey=-.22, ez=.28)),
        (r, right(cu=4, cf=24, wf=0, wd=0, fc=50, fs=-6, tc=36, ex=.41, ey=-.22, ez=.28)),
        (o + .06, right(cu=18, cf=-10, wf=-18, wd=10, fc=-14, fs=18, tc=-6, ex=.3, ey=.2, ez=-.1)),
    ]
    merged = {}
    for at, pose in keys:
        merged.setdefault(round(at, 4), {}).update(pose)
    ch, n = poses(d, sorted(merged.items(), key=lambda k: k[0]), lag=0.0)
    t = np.arange(n) / clips.FPS
    X = solve(ch, n)[3]
    own = {k: X[0, rig.INDEX[f"hand_{k}"]] * [1 if k == "l" else -1, 1, 1] for k in "lr"}
    press = track(n, [(0, own["l"]), (.10, (.42, 1.48, .98)), (g, (.15, 1.33, .99)), (p, (.13, .43, .80)), (p + .05, (.13, .455, .80)),
                      (.52, (.13, .56, .80)), (b, (.13, .435, .80)), (b + .06, (.13, .46, .80)), (o, (.14, .58, .79)), (o + .12, (.34, .86, .58)), (d, own["l"])])
    fist = track(n, [(0, own["r"]), (g, (.58, 1.12, .14)), (p, (.56, 1.00, .16)), (.48, (.70, 1.34, -.06)), (.55, (.70, 1.40, -.11)),
                     (b - .05, (.69, 1.50, .74)), (b, (.07, .54, 1.12)), (b + .06, (.06, .52, 1.13)), (r - .02, (.07, .56, 1.12)),
                     (o, (.50, .98, .74)), (o + .12, (.70, 1.02, .30)), (d, own["r"])])

    def fade(a, z):
        u = np.interp(t, [a, z], [1, 0])
        return u * u * (3 - 2 * u)

    into = np.interp(t, [0, .06], [0, 1])
    ch, n = hold(ch, n, {"l": (press, into * fade(o + .06, d - .10)), "r": (fist, into * fade(o + .06, d - .06))})
    # it bucks under his hand until the fist arrives
    load = np.interp(t, [p, p + .06, b - .04, b], [0, 1, 1, 0])
    buck = np.sin(2 * np.pi * 9 * t) + .5 * np.sin(2 * np.pi * 15 * t + 1)
    return clips.add(ch, sr=.7 * load * buck, hh_l=.012 * load * np.roll(buck, 2)), n


# Seconds into the clip (game: knockdown.hpp, which moves him by the same beats): his back strikes the ground, he
# stops sliding, he starts to get up.
KNOCK_DUR = 1.90
KNOCK_DOWN, KNOCK_STILL, KNOCK_RISE = 0.44, 0.86, 1.08


def knockdown():
    """The Warden's boot. He folds round it, is carried off the ground hips first with arms and legs trailing, and comes
    down flat on his back; it knocks his legs up and his head back. He slides, lies there for a breath, and then he is
    in a hurry: up on one arm, a foot under him, and out of the crouch."""
    from clips import BASE

    def at(**k):                                    # absolute values; poses() wants them from the stance
        return {c: v - BASE[c] for c, v in k.items()}

    def feet(l, r):
        return at(**{f"{k}_{s}": v for s, p in (("l", l), ("r", r)) for k, v in zip(("fz", "fh", "fp", "fx"), p)})

    def arm(s, hx, hh, hz, ex=.6, ey=.1, ez=-.6, **k):
        return at(**{f"{c}_{s}": v for c, v in dict(hx=hx, hh=hh, hz=hz, ex=ex, ey=ey, ez=ez, **k).items()})

    D, S, U = KNOCK_DOWN, KNOCK_STILL, KNOCK_RISE
    lie = at(ku=100, py=-.93, pz=-.22, pyaw=3, ppitch=-84, proll=0, sp=8, sy=-4, sr=3, hp=-82, hy=0, hr=10, hw=.7)
    ch, n = poses(KNOCK_DUR, [
        # folded round the boot: the hips are gone already, everything else is still where it was
        (.045, {**at(py=-.16, pz=-.30, ppitch=34, sp=70, sy=8, hp=44, hr=4), **feet((.10, .03, 14, .06), (.02, .08, 24, .06)),
                **arm("l", .10, -.30, .60, fc=8, fs=10), **arm("r", .14, -.24, .62, fc=8, fs=10)}),
        (.13, {**at(ku=10, py=.10, pz=-.32, ppitch=2, proll=3, sp=68, sy=10, sr=-4, hp=30, hr=6), **feet((.50, .42, -4, .06), (.34, .26, 14, .12)),
               **arm("l", .16, -.10, .68, fc=-10, fs=16), **arm("r", .24, -.02, .66, fc=-10, fs=16)}),
        (.26, {**at(ku=62, py=.08, pz=-.30, pyaw=5, ppitch=-42, proll=5, sp=48, sy=6, sr=-6, hp=-6, hr=8), **feet((.86, .88, -24, .08), (.66, .62, -6, .20)),
               **arm("l", .34, .18, .52, ey=-.5, fc=-20, fs=20), **arm("r", .46, .30, .40, ey=-.5, fc=-20, fs=20)}),
        (.37, {**at(ku=95, py=-.42, pz=-.26, ppitch=-72, proll=3, sp=22, sy=0, sr=-2, hp=-46, hr=8), **feet((.82, .98, -34, .10), (.62, .86, -20, .24)),
               **arm("l", .52, .34, .12, ex=.1, ey=-.9, ez=.2), **arm("r", .58, .42, .02, ex=.1, ey=-.9, ez=.2)}),
        (D, {**lie, **at(py=-.96, sp=-4, hp=-104), **feet((.74, .96, -40, .10), (.56, .92, -30, .26)),
             **arm("l", .58, .10, -.10, ex=.1, ey=-.9, ez=.4, fc=-20, fs=20), **arm("r", .60, .12, -.16, ex=.1, ey=-.9, ez=.4, fc=-20, fs=20)}),
        # the stone gives it back: the small of his back comes up again, the arms slap down
        (.52, {**lie, **at(py=-.84, ppitch=-78, sp=20, hp=-66), **feet((.80, .72, -44, .10), (.58, .80, -24, .26)),
               **arm("l", .60, -.24, -.14, ex=.1, ey=-.5, ez=.5, wf=-20, fc=-14, fs=18), **arm("r", .60, -.22, -.24, ex=.1, ey=-.5, ez=.5, wf=-20, fc=-14, fs=18)}),
        (.62, {**lie, **at(py=-.95, sp=2, hp=-94), **feet((.94, .24, -60, .12), (.60, .40, -14, .24)),
               **arm("l", .60, -.18, -.12, ex=.1, ey=-.5, ez=.5), **arm("r", .60, -.20, -.26, ex=.1, ey=-.5, ez=.5)}),
        (.72, {**lie, **at(py=-.92, hp=-78), **feet((1.00, -.05, -72, .14), (.60, .0, 0, .20)),
               **arm("l", .60, -.24, -.14, ex=.1, ey=-.5, ez=.5, fc=0, fs=8), **arm("r", .58, -.24, -.28, ex=.1, ey=-.5, ez=.5, fc=0, fs=8)}),
        (S, {**lie, **feet((1.00, -.06, -72, .14), (.60, .0, 0, .20)), **arm("l", .60, -.24, -.12, ex=.1, ey=-.5, ez=.5), **arm("r", .58, -.24, -.28, ex=.1, ey=-.5, ez=.5)}),
        (U, {**lie, **at(py=-.88, sp=14, hp=-66, hr=4), **feet((.96, -.05, -60, .13), (.52, .0, 0, .18)), **arm("l", .56, -.26, -.06, ex=.1, ey=-.45, ez=.3, fc=10), **arm("r", .50, -.20, -.04, ex=.2, ey=-.5, ez=.1, fc=16)}),
        # up on the left arm, the right foot already flat and pulling
        (1.24, {**at(ku=60, py=-.90, pz=-.20, pyaw=16, ppitch=-46, proll=-8, sp=42, sy=8, sr=-4, hp=2, hy=-14, hr=0, hw=.86), **feet((.66, .0, -10, .16), (.36, .0, 0, .14)),
                **arm("l", .42, -.62, -.30, ex=.3, ey=-.1, ez=-.9, fc=16, fs=10), **arm("r", .22, -.10, .52, ex=.6, ey=-.5, ez=-.4, fc=-14, fs=16)}),
        (1.40, {**at(ku=22, py=-.78, pz=-.10, pyaw=22, ppitch=-2, proll=-12, sp=48, sy=4, sr=-4, hp=12, hy=-14), **feet((.20, .05, 34, .20), (.22, .0, 0, .13)),
                **arm("l", .40, -.78, -.22, ey=.2, ez=-.6, fc=16, fs=10), **arm("r", .20, -.30, .56, ey=0, ez=-.2, fc=0, fs=8)}),
        (1.54, {**at(ku=0, py=-.60, pz=.02, pyaw=10, ppitch=38, proll=-4, sp=44, sy=-2, sr=0, hp=16, hy=-4), **feet((-.16, .06, 40, .12), (.20, .0, 0, .11)),
                **arm("l", .34, -.66, .04, ey=.1, ez=-.8, fc=6), **arm("r", .16, -.62, .34, ey=.1, ez=-.6, fc=8)}),
        (1.70, {**at(py=-.30, pz=.0, pyaw=2, ppitch=32, proll=1, sp=34, sy=-3, hp=4, hy=0), **feet((-.06, .08, 14, .08), (.10, .0, 0, .08)),
                **both(hx=.10, hh=.10, hz=-.04, cu=8, cf=-6, wf=-8, fc=-10, fs=8)}),
        (1.80, {**at(py=-.19, pz=-.08, ppitch=19, sp=34, hp=4), **feet((.0, .0, 0, .07), (.03, .015, 3, .07)), **both(hx=.02, hh=.02, cu=0, fc=4)}),
    ], lag=.12)
    return ground(ch, n)


# ---- the Wardens' chain snare -------------------------------------------------------------------------
# Beats of game/include/snare.hpp, in seconds from the moment it reaches him.
BOUND_WRAPPED, BOUND_STRAINS, BOUND_BURST, BOUND_FREE, BOUND_DUR = .20, (.52, .92), 1.34, 1.62, 1.86


def snared():
    """It folds him up and slams his arms to his body. Twice he throws himself against it, the second time with all he
    has; then he goes down into his knees, and up out of the chains with both arms at once."""
    def feet(l, r):
        return {f"{c}_{s}": v for s, f in (("l", l), ("r", r)) for c, v in zip(("fz", "fh", "fp", "fx"), f)}
    fists = {**left(hx=-.42, hh=.27, hz=.20, ex=-.35, ey=-.25, ez=-.25, cu=2, cf=6, wf=16, wd=4, fc=30, fs=-4),
             **right(hx=-.38, hh=.12, hz=.22, ex=-.35, ey=-.25, ez=-.25, cu=2, cf=6, wf=16, wd=4, fc=30, fs=-4)}
    ground_l, ground_r = (.04, 0, 0, -.02), (-.30, 0, 0, .06)
    stand = {**fists, **dict(py=.05, pz=-.04, ppitch=-9, sp=-14, sy=0, sr=0, hp=4, hy=0, hr=0, pyaw=0, proll=0, px=0), **feet(ground_l, ground_r)}
    d1, d2 = BOUND_STRAINS
    ch, n = poses(BOUND_DUR, [
        # it takes him in the chest: he folds over it, his arms are still where they were
        (.045, {**dict(py=-.06, pz=-.10, ppitch=8, sp=16, hp=22, sy=5), **both(hx=.10, hh=.16, hz=.22, ey=.2, fc=-6, fs=14), **feet((.0, 0, 0, 0), (.0, .03, 8, .02))}),
        (.11, {**fists, **dict(py=-.08, pz=-.18, ppitch=2, sp=6, hp=16, sy=-7, sr=5, hr=7, pyaw=-6), **feet((.0, 0, 0, 0), (-.20, .09, 14, .05))}),
        (BOUND_WRAPPED, {**stand, **dict(py=-.03, pz=-.16, ppitch=-14, sp=-24, hp=-14, sy=-3, sr=-5, hr=-7, proll=3, pyaw=-4), **feet((.0, 0, -5, 0), ground_r)}),
        (.32, {**stand, **dict(py=-.07, pz=-.06, ppitch=0, sp=-2, hp=20, hr=4, sr=2), **feet(ground_l, ground_r)}),
        (.42, {**stand, **dict(py=-.13, pz=-.02, ppitch=5, sp=8, hp=24, sy=-9, hy=-6)}),
        # the first time, with his shoulders
        (d1, {**stand, **dict(py=.07, pz=-.05, ppitch=-15, sp=-27, hp=-20, sy=13, sr=7, hy=8, hr=8, pyaw=5, proll=-3), **left(hx=-.36, hh=.29, hz=.23, cu=16, cf=-8), **right(hx=-.32, hh=.14, hz=.25, cu=18, cf=-8)}),
        (.62, {**stand, **dict(py=.05, ppitch=-13, sp=-23, hp=-16, sy=10, sr=5, hr=5), **both(cu=12, cf=-4)}),
        (.72, {**stand, **dict(py=-.10, pz=.02, ppitch=3, sp=6, hp=24, sy=2, sr=-3, hr=-4)}),
        # the second time with everything: bent back like a bow, half off his feet
        (.82, {**stand, **dict(py=-.20, pz=.04, ppitch=9, sp=14, hp=28, sy=12, sr=-3, hy=6)}),
        (d2, {**stand, **dict(py=.11, pz=-.07, ppitch=-19, sp=-35, hp=-32, sy=-17, sr=-9, hy=-8, hr=-11, pyaw=-7, proll=4), **left(hx=-.33, hh=.31, hz=.24, cu=20, cf=-12), **right(hx=-.29, hh=.16, hz=.26, cu=20, cf=-12), **feet((.04, .01, 12, -.02), (-.30, .02, 18, .06))}),
        (1.04, {**stand, **dict(py=.07, ppitch=-15, sp=-29, hp=-26, sy=-12, sr=-6, hr=-7), **both(cu=15, cf=-7), **feet(ground_l, ground_r)}),
        # down, gathering it
        (1.18, {**stand, **dict(py=-.24, pz=.03, ppitch=14, sp=20, hp=26, sy=0, sr=0), **both(cu=-4, cf=14)}),
        (1.27, {**stand, **dict(py=-.29, pz=.03, ppitch=17, sp=25, hp=24), **both(cu=-6, cf=18), **left(hx=-.44), **right(hx=-.40)}),
        # and out
        (BOUND_BURST + .02, {**dict(py=.09, pz=-.02, ppitch=-15, sp=-32, hp=-24, sy=0, sr=0, hr=0, hy=0), **both(hx=.42, hh=.46, hz=.02, ex=-.8, ey=-.7, ez=-.2, cu=14, cf=-20, wf=-22, wd=-8, fc=-16, fs=22), **feet((.04, .01, 10, 0), (-.30, .02, 14, .06))}),
        (BOUND_BURST + .09, {**dict(py=.06, ppitch=-17, sp=-37, hp=-30), **both(hx=.50, hh=.38, hz=-.20, ex=-.8, ey=-.7, ez=-.2, cu=12, cf=-26, wf=-26, wd=-8, fc=-20, fs=26), **feet((.04, 0, 0, 0), (-.30, 0, 0, .06))}),
        (BOUND_BURST + .20, {**dict(py=.0, pz=0, ppitch=-9, sp=-20, hp=-14), **both(hx=.40, hh=.18, hz=-.14, ex=-.6, ey=-.5, ez=-.1, cu=6, cf=-14, wf=-12, wd=0, fc=-10, fs=16), **feet((.04, 0, 0, 0), (-.28, .0, 6, .05))}),
        (BOUND_FREE + .02, {**dict(py=-.05, pz=.03, ppitch=3, sp=4, hp=4), **both(hx=.12, hh=.02, hz=.04, ex=0, ey=0, ez=0, cu=0, cf=0, wf=0, fc=0, fs=4), **feet((.02, 0, 0, 0), (-.10, .08, 12, .03))}),
        (BOUND_FREE + .12, feet((0, 0, 0, 0), (0, 0, 0, 0))),
    ], lag=.18)
    # held, every muscle of him shakes; most right before they give
    t = np.arange(n) / clips.FPS
    grip = np.interp(t, [.44, d1, d1 + .14, .80, d2, d2 + .16, 1.10, 1.28, BOUND_BURST, BOUND_BURST + .02], [0, 1, .2, .2, 1.3, .4, .5, 1.7, 1.7, 0])
    buzz = lambda f, p: grip * np.sin(2 * np.pi * f * t + p)  # noqa: E731
    clips.add(ch, sy=.9 * buzz(13, 0), sr=.8 * buzz(11, 1), hr=1.6 * buzz(12, 2), hp=1.3 * buzz(14, .5), cu_l=1.4 * buzz(13, 1), cu_r=1.4 * buzz(12, 2.4), hx_l=.005 * buzz(14, 0), hx_r=.005 * buzz(13, 2))
    return ground(ch, n)


# Seconds into the clip (game: toll_break.hpp): his palms hit the stone, his hands are in it to the wrists, the heat has it, it bursts.
TOLL_DUR = 3.50
TOLL_PLANT, TOLL_SUNK, TOLL_HOT, TOLL_BURST, TOLL_FREE = .50, 1.22, 1.50, 2.45, 3.10
TOLL_FACE = 1.16                    # metres from his middle to the side of the stone, as high as his hands (kTollStand)
TOLL_HANDS = (.215, 1.20)           # out and up


def toll_break():
    """A stone that holds up a bridge, and no tool but himself. He steps into it and both palms land like a hammer. Then
    the weight comes: hips under it, back foot digging, and the claws go in, hand by hand, up to the wrists. He stands there and lets the heat
    go down his arms, shaking with it, sinks under it, rears up. It bursts in his hands and throws his arms wide."""
    from solver import solve
    d = TOLL_DUR
    p, s, h, b, f = TOLL_PLANT, TOLL_SUNK, TOLL_HOT, TOLL_BURST, TOLL_FREE
    stand = _feet((.40, 0, 0, 0, .10), (-.52, .07, 26, 24, .10))
    deep = _feet((.42, 0, 0, 0, .12), (-.66, .10, 34, 32, .12))
    flat = dict(cu=6, cf=20, wf=-46, wd=0, fc=-14, fs=22, tc=-12, ex=.75, ey=-.45, ez=-.15)       # palms on the stone
    sunk = dict(cu=8, cf=26, wf=-14, wd=0, fc=10, fs=16, tc=4, ex=.85, ey=-.30, ez=-.10)
    ch, n = poses(d, [
        # he winds up as he steps in: chest open, both hands back at his ribs
        (.0, dict(py=0)),
        (.20, {**dict(py=-.02, pz=-.06, ppitch=-8, sp=-26, hp=-2, sy=6, pyaw=4), **_feet((.24, .20, -10, 0, .08), (-.20, .02, 10, 8, .08)),
               **both(cu=16, cf=-22, wf=-40, fc=-22, fs=22, ex=.8, ey=.1, ez=-.8)}),
        (.34, {**dict(py=-.03, pz=-.03, ppitch=-6, sp=-28, hp=2, sy=5, pyaw=3), **_feet((.42, .16, -8, 0, .10), (-.40, .04, 20, 16, .10)),
               **both(cu=18, cf=-24, wf=-52, fc=-24, fs=24, ex=.8, ey=.1, ez=-.8)}),
        (p, {**dict(py=-.13, pz=.13, ppitch=0, sp=-20, hp=10, sy=0, pyaw=0), **stand, **both(**flat)}),
        (p + .07, {**dict(py=-.16, pz=.16, ppitch=2, sp=-14, hp=18), **both(cu=0)}),
        (p + .16, {**dict(py=-.12, pz=.12, ppitch=0, sp=-20, hp=6), **stand, **both(**flat)}),
        # the weight: first the left hand goes in, then the right, then both to the wrists
        (.80, {**dict(py=-.20, pz=.17, ppitch=4, sp=-16, sy=-12, sr=-6, hp=14, hr=6, pyaw=-5), **stand, **left(cu=2, cf=28, wf=-30, fc=0), **right(cu=12, cf=14)}),
        (1.02, {**dict(py=-.24, pz=.20, ppitch=6, sp=-16, sy=11, sr=6, hp=14, hr=-6, pyaw=4), **deep, **left(cu=8, cf=20, wf=-18, fc=8), **right(cu=2, cf=30, wf=-22, fc=4)}),
        (s, {**dict(py=-.27, pz=.23, ppitch=7, sp=-15, sy=0, sr=0, hp=18, hr=0, pyaw=0), **deep, **both(**sunk)}),
        # the heat goes down his arms: his back rounds over it, his head sinks between them
        (h, {**dict(py=-.28, pz=.21, ppitch=8, sp=-10, hp=26), **deep, **both(cu=14, cf=24)}),
        (1.86, {**dict(py=-.32, pz=.19, ppitch=10, sp=-3, sy=4, hp=36, hr=4), **deep, **both(cu=18, cf=22)}),
        (2.08, {**dict(py=-.31, pz=.19, ppitch=9, sp=-5, sy=-4, hp=32, hr=-4), **deep, **both(cu=18, cf=22)}),
        # and up: he rears back with his hands still in it, and tears it open from inside
        (b - .10, {**dict(py=-.20, pz=.27, ppitch=2, sp=-24, sy=0, hp=-14, hr=0), **deep, **both(cu=10, cf=12, wf=-10, fc=26)}),
        (b, {**dict(py=-.17, pz=.30, ppitch=1, sp=-30, hp=-24), **deep, **both(cu=10, cf=4, wf=-6, fc=30)}),
        (b + .09, {**dict(py=-.09, pz=.0, ppitch=-12, sp=-48, hp=-34), **_feet((.40, .02, -8, 0, .12), (-.62, .06, 22, 18, .12)),
                   **both(cu=16, cf=-24, wf=-24, wd=-6, fc=-24, fs=28, tc=-14, ex=.4, ey=-.75, ez=-.3)}),
        (b + .22, {**dict(py=-.11, pz=-.05, ppitch=-13, sp=-50, hp=-30), **stand, **both(cu=12, cf=-28, wf=-28, wd=-8, fc=-24, fs=30, tc=-14, ex=.4, ey=-.7, ez=-.3)}),
        (b + .44, {**dict(py=-.10, pz=-.03, ppitch=-9, sp=-38, hp=-16), **stand, **both(cu=8, cf=-18, wf=-16, wd=-4, fc=-16, fs=22, tc=-8, ex=.5, ey=-.4, ez=-.4)}),
        # the arms sink, he looks at what is left of it
        (f, {**dict(py=-.05, pz=.0, ppitch=-2, sp=-14, hp=8), **_feet((.26, .06, 6, 0, .06), (-.20, .02, 12, 8, .06)), **both(cu=3, cf=-4, wf=-4, wd=0, fc=-6, fs=8, tc=0, ex=.1, ey=-.1, ez=-.1)}),
        (f + .20, _feet((.04, .02, 3, 0, .02), (-.03, .03, 5, 2, .02))),
    ], lag=.25)
    t = np.arange(n) / clips.FPS
    X = solve(ch, n)[3]
    own = {k: X[0, rig.INDEX[f"hand_{k}"]] * [1 if k == "l" else -1, 1, 1] for k in "lr"}
    x, y, on, z = *TOLL_HANDS, TOLL_FACE - .09, TOLL_FACE
    back = [(.0, None), (.22, (.42, 1.34, .02)), (.36, (.40, 1.40, .06)), (p, (x, y, on)), (p + .10, (x, y, on))]
    way = {"l": [(.68, (x, y, on)), (.82, (x, y - .01, z + .01)), (.98, (x, y - .01, z + .02))],          # in, hand after hand
           "r": [(.86, (x, y, on)), (1.02, (x, y - .01, z + .02)), (1.10, (x, y - .01, z + .03))]}
    after = [(s, (x, y - .02, z + .09)), (h, (x, y - .02, z + .10)), (b - .10, (x + .01, y - .01, z + .09)), (b, (x + .04, y + .01, z + .07)),
             (b + .09, (.76, 1.52, .66)), (b + .22, (.92, 1.50, .16)), (b + .44, (.80, 1.30, .14)), (f, (.50, .96, .24)), (d, None)]
    into = np.interp(t, [0, .10], [0, 1])
    out = np.interp(t, [b + .50, d - .06], [1, 0])
    amount = into * out * out * (3 - 2 * out)
    ch, n = hold(ch, n, {k: (track(n, [(at, own[k] if q is None else q) for at, q in back + way[k] + after]), amount) for k in "lr"})
    # it fights him: a slow heave while he drives his hands in, then every muscle shakes, harder and harder until it gives
    load = np.interp(t, [.62, .74, s, h, b - .06, b], [0, .5, .5, .6, 1.9, 0])
    buzz = lambda q, o: load * np.sin(2 * np.pi * q * t + o)  # noqa: E731
    clips.add(ch, sy=.6 * buzz(12, 0), sr=.7 * buzz(10.5, 1), hr=1.2 * buzz(11, 2), hp=1.1 * buzz(13, .5), cu_l=1.5 * buzz(12, 1), cu_r=1.5 * buzz(11, 2.4),
              hx_l=.004 * buzz(13, 0), hx_r=.004 * buzz(12, 2), py=.004 * buzz(11.5, 1.4))
    return ground(ch, n)


CLIPS = {"snared": snared, "toll_break": toll_break, "knockdown": knockdown, "wade": wade, "fall": fall, "land": land, "finisher_hound": finisher_hound}
LOOPS = {"wade"}
assert not set(CLIPS) & set(clips.CLIPS)
