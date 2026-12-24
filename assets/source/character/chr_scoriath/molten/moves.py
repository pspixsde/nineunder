"""What the ground does to him (wading in ink, dropping off a ledge, landing), and the finisher on a Hellhound. Own file and own GLB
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


CLIPS = {"wade": wade, "fall": fall, "land": land, "finisher_hound": finisher_hound}
LOOPS = {"wade"}
assert not set(CLIPS) & set(clips.CLIPS)
