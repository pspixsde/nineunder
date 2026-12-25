"""Clips of the Brute that lie in their own file, chr_brute_moves.glb (../sidecar.py):

  leap    down off a ledge. The game: LeapTiming in enemy_clips.hpp. He leaves the ground at GATHER and the last
          pose is held until he lands.
  land    over LeapTiming::land, ends in his stance.

    python moves.py          # writes the file
"""
import sys
from pathlib import Path

import clips
import rig
from clips import left, poses, right, third, twitch
from solver import solve

GATHER = .34
# The coffin off the ground, hugged against his side with its foot swinging out behind him.
CARRIED = dict(cd=0, cs=1, over=0, cy=6, **right(hx=.12, hh=.17, hz=.3, cu=14, cf=-6, ez=.4))


def leap():
    """He looks down, plants one boot past the edge, heaves the coffin up behind him and simply steps off: a dead
    weight that falls feet first, the free hands out for balance."""
    ch, n = poses(.80, [
        (0, dict(cd=1, cp=60)),
        (.16, dict(py=-.17, pz=.02, ppitch=14, sp=14, sy=-8, hp=20, jw=-4, cd=1, cp=60, **right(hx=.06, hh=.03, hz=.22, cu=8), **left(hx=.10, hh=.10, hz=.12, fz=.16, fh=.05, fp=-6), **third(hx=.06, hh=.12, hz=.08))),
        (GATHER, dict(CARRIED, py=-.06, pz=.12, ppitch=10, sp=4, sy=-10, proll=3, hp=22, jw=12, cp=74, **left(hx=.18, hh=.42, hz=.16, cu=10, fz=.40, fh=.10, fp=-4), **third(hx=.12, hh=.30, hz=.10))),
        (.50, dict(CARRIED, py=.05, pz=.05, ppitch=-2, sp=-14, sy=-4, sr=4, proll=1, hp=28, hr=5, jw=26, cp=82, **left(hx=.30, hh=.92, hz=.14, cu=22, wf=-14, wd=10, fc=-8, fs=8, fz=.24, fh=.16, fp=8),
                   **third(hx=.24, hh=.56, hz=.04, fc=-8, fs=8))),
        (.66, dict(CARRIED, py=.04, pz=.02, ppitch=2, sp=-8, sy=0, sr=-3, proll=0, hp=30, hr=-4, jw=20, cp=96, **right(fz=-.10, fh=.12, fp=16), **left(hx=.32, hh=.74, hz=.06, fz=.18, fh=.10, fp=16), **third(hx=.26, hh=.62, hz=.06))),
        (.80, dict(CARRIED, py=.04, pz=.02, ppitch=2, sp=-7, sy=1, sr=-2, proll=0, hp=30, hr=-2, jw=20, cp=98, **right(fz=-.10, fh=.11, fp=16), **left(hx=.32, hh=.80, hz=.08, fz=.18, fh=.09, fp=16), **third(hx=.26, hh=.58, hz=.06)))],
        lag=.35, home=False)
    return twitch(ch, n, .6)


def land():
    """It goes through him from the boots up: the knees give, the coffin comes down a beat after him and he is dragged
    down over it; then he straightens the whole ruin, one end after the other."""
    down = dict(**left(fz=.20, fx=.08, fh=0, fp=0), **right(fz=-.14, fx=.08, fh=0, fp=0, tb=0))
    ch, n = poses(.85, [
        (0, dict(CARRIED, py=-.09, pz=.0, ppitch=6, sp=-4, hp=24, jw=18, cp=92, **left(hx=.30, hh=.62, hz=.08, cu=12, fz=.20, fx=.08), **third(hx=.24, hh=.48, hz=.06), **{k: v for k, v in down.items() if k.endswith("_r")})),
        (.08, dict(py=-.36, pz=-.10, ppitch=22, sp=16, sy=-4, sr=-3, proll=-2, hp=-2, hr=-6, jw=-4, cd=.5, cp=76, **down, **left(hx=.22, hh=.10, hz=.20, cu=-2), **right(hx=.12, hh=.09, hz=.28, cu=4, ez=.2), **third(hx=.10, hh=-.04, hz=.12))),
        (.16, dict(py=-.44, pz=-.10, ppitch=27, sp=22, sy=-8, sr=-5, proll=-3, hp=-8, hr=-8, jw=12, cd=1, cp=60, cy=3, **down, **left(hx=.14, hh=-.10, hz=.30, cu=-4, wf=-10, wd=16), **right(hx=.08, hh=-.03, hz=.3), **third(hx=.02, hh=-.10, hz=.14, fc=12))),
        (.34, dict(py=-.38, pz=-.07, ppitch=25, sp=22, sy=-7, sr=-3, proll=-2, hp=-2, hr=-4, jw=8, cd=1, cp=60, **down, **left(hx=.12, hh=-.08, hz=.26))),
        (.58, dict(py=-.12, pz=.02, ppitch=6, sp=4, sy=-3, hp=-8, hr=2, jw=14, cd=1, cp=60, **left(hx=.06, hh=.04, hz=.06, fz=.14, fx=.03, fh=.0), **right(hx=.05, hh=-.1, hz=.32, fz=-.10, fx=.03, fh=.01, fp=6, tb=6))),
        (.72, dict(py=-.02, sp=-3, hp=2, jw=6, **left(fz=.05, fh=.04, fp=4), **right(fz=-.04, fh=.0, fp=0, tb=0))),
        (.85, dict(cd=1, cs=1, cp=60, over=0))], lag=.3)
    return twitch(ch, n, .8)


CLIPS = {"leap": leap, "land": land}
assert not set(CLIPS) & set(clips.CLIPS)

if __name__ == "__main__":
    sys.path.append(str(Path(__file__).resolve().parent.parent))
    import sidecar
    sidecar.write("chr_brute", rig, solve, CLIPS, clips.FPS, shifts=("pelvis", "coffin"))
