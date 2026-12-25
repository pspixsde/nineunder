"""Clips of the Imp that lie in their own file, chr_imp_moves.glb (../sidecar.py):

  leap    down off a ledge. The game: LeapTiming in enemy_clips.hpp. He leaves the ground at GATHER and the last
          pose is held until he lands.
  land    over LeapTiming::land, ends in his stance.
  hatch   out of a husk, over enemies.imp.riseDuration; the husk goes to pieces on the first frame.

    python moves.py          # writes the file
"""
import sys
from pathlib import Path

import imp_clips
import imp_rig as rig
from imp_clips import both, left, poses, right, shiver
from imp_solver import solve

GATHER = .12


def leap():
    """He does not jump so much as let go: a hunch on the edge, then he is over it with every limb flung out, the claws
    raking for something to hold; halfway down he pulls the legs up under him."""
    ch, n = poses(.80, [
        (.08, dict(py=-.20, pz=.02, ppitch=14, sp=16, hp=-14, jw=8, **both(hx=.08, hh=.02, hz=-.24, cu=10, cf=-8, wf=-10, fc=10, fz=.03))),
        (GATHER, dict(py=-.14, pz=.06, ppitch=16, sp=4, hp=-6, jw=16, **both(hh=.10, hz=-.10), **left(fz=.10, fh=.04), **right(fz=-.08, fp=20, tb=16))),
        (.26, dict(py=.05, pz=.05, ppitch=2, sp=-24, sy=10, sr=5, pyaw=-8, hp=18, hr=8, hw=.6, jw=30,
                   **left(hx=.30, hh=.94, hz=.18, cu=24, cf=-4, ex=.2, ey=.3, wf=-22, wd=8, fc=-20, fs=16, tc=-12, fz=.30, fh=.26, fp=4),
                   **right(hx=.34, hh=.72, hz=-.10, cu=22, cf=-10, ex=.2, ey=.3, wf=-22, wd=4, fc=-20, fs=16, tc=-12, fz=-.34, fh=.24, fp=42, tb=14))),
        (.46, dict(py=.04, ppitch=8, sp=-6, sy=-8, sr=-4, pyaw=5, hp=20, hr=-6, jw=22,
                   **left(hx=.36, hh=.34, hz=-.14, wf=-10, fc=-12, fz=.16, fh=.30, fp=18), **right(hx=.28, hh=1.00, hz=.20, wf=-10, fc=-12, fz=.02, fh=.34, fp=24))),
        (.62, dict(py=.02, ppitch=10, sp=-4, sy=4, sr=2, pyaw=0, hp=24, hr=4, jw=26,
                   **left(hx=.32, hh=.86, hz=.12, fz=.16, fh=.12, fp=22), **right(hx=.38, hh=.46, hz=-.10, fz=-.08, fh=.18, fp=28))),
        (.80, dict(py=.02, ppitch=10, sp=-3, sy=-2, sr=-1, hp=24, hr=-2, jw=26,
                   **left(hx=.34, hh=.60, hz=.02, fz=.16, fh=.11, fp=22), **right(hx=.35, hh=.72, hz=.04, fz=-.08, fh=.17, fp=28)))], lag=.35, home=False)
    return shiver(ch, n, 1.2, 0, .5)


def land():
    """All bones: he folds up to his ears, one claw slaps the ground, and he unfolds joint by joint."""
    down = dict(**left(fz=.16, fx=.07, fh=0, fp=0), **right(fz=-.12, fx=.07, fh=.02, fp=14, tb=12))
    ch, n = poses(.36, [
        (0, dict(py=-.08, ppitch=10, sp=2, hp=20, jw=24, **down, **both(hx=.30, hh=.62, hz=.04, cu=16, cf=-6, wf=-10, fc=-10, fs=10, ex=.1, ey=.2))),
        (.06, dict(py=-.38, pz=-.06, ppitch=26, sp=26, sy=-5, hp=-2, hr=-6, hw=.6, jw=2, **down,
                   **left(hx=.16, hh=-.10, hz=.34, cu=6, cf=14, wf=-24, wd=36, fc=-14, fs=16), **right(hx=.32, hh=.22, hz=-.06, cu=10, wf=-6, fc=-6, fs=10))),
        (.13, dict(py=-.41, pz=-.05, ppitch=28, sp=30, sy=-6, hp=-14, hr=-7, jw=10, **down,
                   **left(hx=.16, hh=-.12, hz=.36, cu=4, cf=16, wf=-24, wd=38, fc=-14, fs=16), **right(hx=.24, hh=.06, hz=-.10, cu=6))),
        (.25, dict(py=-.13, pz=.03, ppitch=10, sp=8, sy=2, hp=-10, hr=3, jw=16, **left(fz=.10, fx=.03), **right(fz=-.06, fx=.03, fh=.01, fp=8, tb=6), **both(hx=.05, hh=.02, hz=.04, wf=-4, wd=6, fc=2)))],
        lag=.25)
    return shiver(ch, n, 1.2, 0, .5)


def hatch():
    """He sits in it as it was: folded round his knees. The back goes first; it throws him open, arms and jaw wide, a breath
    he has waited for since he died. Then the weight of the head pulls him forward onto his feet."""
    feet = dict(**left(fz=.10, fx=.06), **right(fz=-.02, fx=.06))
    fold = dict(py=-.66, pz=-.10, ppitch=30, sp=46, hp=34, hw=.2, jw=-14, **feet,
                **both(hx=.04, hh=.36, hz=.22, cu=14, cf=20, ex=.7, wf=20, wd=0, fc=22, fs=0, tc=10, kx=.05))
    ch, n = poses(.70, [
        (0, fold),
        (.07, dict(fold, py=-.63, sp=50, hp=38, sr=3)),
        (.22, dict(py=-.26, pz=-.09, ppitch=-6, sp=-30, sy=9, sr=5, hp=-34, hr=9, hw=0, jw=34, **feet,
                   **left(hx=.36, hh=.52, hz=.02, cu=22, cf=-8, ex=.1, ey=.2, wf=-26, wd=10, fc=-22, fs=18, tc=-12, kx=.2),
                   **right(hx=.42, hh=.34, hz=-.10, cu=20, cf=-12, ex=.1, ey=.2, wf=-26, wd=6, fc=-22, fs=18, tc=-12, kx=.2))),
        (.34, dict(py=-.16, pz=-.04, ppitch=2, sp=-18, sy=-5, sr=-3, hp=-18, hr=-8, hw=.3, jw=30, **left(fz=.12, fx=.04, hx=.30, hh=.36, hz=.12), **right(fz=-.04, fx=.04, hx=.30, hh=.26, hz=.04))),
        (.50, dict(py=-.17, pz=.05, ppitch=14, sp=16, sy=3, hp=8, hr=5, hw=.6, jw=8, **left(fz=.10, fx=.02), **right(fz=-.04, fx=.02),
                   **both(hx=.05, hh=.03, hz=.12, cu=4, cf=8, wf=4, fc=8, fs=2))),
        (.62, dict(py=-.04, pz=.01, ppitch=3, sp=2, hp=-4, hr=-2, jw=12, **left(fz=.03), **right(fz=-.01)))], lag=.45)
    return shiver(ch, n, 1.8, 0, .7)


CLIPS = {"leap": leap, "land": land, "hatch": hatch}
assert not set(CLIPS) & set(imp_clips.CLIPS)

if __name__ == "__main__":
    sys.path.append(str(Path(__file__).resolve().parent.parent))
    import sidecar
    sidecar.write("chr_imp", rig, solve, CLIPS, imp_clips.FPS)
