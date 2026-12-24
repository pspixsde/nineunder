"""Clips of the Hellhound that lie in their own file, chr_hellhound_moves.glb (../../sidecar.py):

  leap    down off a ledge. The game: LeapTiming in enemy_clips.hpp. It leaves the ground at GATHER and the last
          pose is held until it lands.
  land    over LeapTiming::land, ends standing.
  finished  its half of Scoriath's finisher_hound (chr_scoriath/molten/moves.py): solved against his left hand, so run
          this again after a change there. Its clock is his.

    python moves.py          # writes the file
"""
import importlib
import sys
from pathlib import Path

import numpy as np

import clips
import rig
import solver
from clips import STAND, poses

GATHER = 6      # frames on the edge
GRIP = np.array([-.045, -.175, .045])   # what his left hand closes on, in the hand joint (game: kFinisherGrip)
SKULL = np.array([0, 1.38, .70])        # the same point on its head, bind pose (game: kHoundFinisher.anchor)
BACK = .17                              # the game draws it this far behind its position (placement() in enemy_animator.cpp)
FINISHED = 100                          # frames


def his_hand():
    """Where his left hand closes, frame by frame, in this model's space; and his beats. His modules share names with ours."""
    names, home = ("rig", "solver", "clips", "moves"), str(Path(__file__).resolve().parents[2] / "chr_scoriath" / "molten")
    ours = {n: sys.modules.pop(n) for n in names if n in sys.modules}
    sys.path.insert(0, home)
    try:
        his = importlib.import_module("moves")
        ch, n = his.finisher_hound()
        _, _, R, X = importlib.import_module("solver").solve(ch, n)
        h = importlib.import_module("rig").INDEX["hand_l"]
    finally:
        sys.path.remove(home)
        for k in names:
            sys.modules.pop(k, None)
        sys.modules.update(ours)
    at = X[:, h] + R[:, h] @ GRIP
    at = np.stack([-at[:, 0], at[:, 1], his.HOUND_GAP + BACK - at[:, 2]], 1)
    return at[np.minimum(np.arange(FINISHED), n - 1)], his


def leap():
    """It bunches on the edge, pours over it with the forelegs reaching, folds up in the air, then stretches for the
    ground: nose and paws first, the haunches still high behind it."""
    n = 49
    bunch = dict(STAND, y=-.25, z=-.06, pitch=9, flex=30, np=30, hp=22, jaw=20, tp=22, fz_fl=.20, fz_fr=.10, fz_hl=.12, fz_hr=.20,
                 fp_hl=16, fp_hr=16, kx_fl=.45, kx_fr=.45)
    over = dict(STAND, y=-.02, z=.10, pitch=-8, flex=-16, np=4, hp=16, jaw=36, tp=30, tc=-4, fz_fl=.50, fz_fr=.40, fh_fl=.34, fh_fr=.42,
                fp_fl=34, fp_fr=40, tb_fl=-10, tb_fr=-10, fz_hl=-.50, fz_hr=-.40, fh_hl=.06, fh_hr=.12, fp_hl=70, fp_hr=70, tb_hl=30, tb_hr=34)
    fold = dict(STAND, y=.06, z=.04, pitch=10, flex=20, np=14, hp=20, jaw=28, tp=46, tc=6, fz_fl=.34, fz_fr=.24, fh_fl=.34, fh_fr=.40,
                fp_fl=50, fp_fr=56, tb_fl=16, tb_fr=20, fz_hl=-.10, fz_hr=.02, fh_hl=.38, fh_hr=.42, fp_hl=62, fp_hr=58, tb_hl=40, tb_hr=40)
    reach = dict(STAND, y=.05, z=.02, pitch=21, flex=-4, np=-8, hp=16, jaw=22, tp=58, tc=10, fz_fl=.36, fz_fr=.27, fh_fl=.06, fh_fr=.12,
                 fp_fl=0, fp_fr=6, tb_fl=-16, tb_fr=-16, fz_hl=-.34, fz_hr=-.24, fh_hl=.52, fh_hr=.58, fp_hl=66, fp_hr=62, tb_hl=46, tb_hr=46)
    drift = dict(reach, pitch=23, flex=0, tp=62, ty=3, fz_hl=-.30, fz_hr=-.26)
    return poses(n, (0, STAND), (GATHER - 1, bunch), (GATHER + 6, over), (GATHER + 15, fold), (GATHER + 26, reach), (n - 1, drift)), n


def land():
    """Forelegs first, chest nearly to the stone, the haunches crash in behind; it is already coming up into its run."""
    n = 19
    touch = dict(STAND, y=-.10, z=.04, pitch=19, flex=4, np=-2, hp=14, jaw=20, tp=60, tc=9, fz_fl=.36, fz_fr=.27, fp_fl=-10, fp_fr=-10,
                 fz_hl=-.28, fz_hr=-.18, fh_hl=.30, fh_hr=.36, fp_hl=60, fp_hr=56, tb_hl=40, tb_hr=40, kx_fl=.35, kx_fr=.35)
    crush = dict(touch, y=-.37, z=.06, pitch=13, flex=34, np=22, hp=20, jaw=8, tp=64, tc=14, fz_hl=.16, fz_hr=.26, fh_hl=0, fh_hr=.02, fp_hl=6, fp_hr=8,
                 tb_hl=0, tb_hr=4, kx_fl=.65, kx_fr=.65, fp_fl=-18, fp_fr=-18)
    rise = dict(STAND, y=-.17, z=.04, pitch=2, flex=20, np=24, hp=6, jaw=26, tp=26, fz_fl=.22, fz_fr=.10, fz_hl=.06, fz_hr=.16, fp_hl=10, fp_hr=10)
    return poses(n, (0, touch), (5, crush), (12, rise), (n - 1, STAND)), n


def finished():
    """Its head is slapped to the stone and held there. The haunches are still up and shoving, the claws rake; the fist
    comes down, everything lets go at once, and it tips over onto its side."""
    n = FINISHED
    hand, his = his_hand()
    F = lambda t: int(round(t * clips.FPS))  # noqa: E731
    g, p, b, r, o = (F(t) for t in (his.HOUND_GRAB, his.HOUND_PIN, his.HOUND_BLOW, his.HOUND_RIP, his.HOUND_LET_GO))
    start = dict(STAND)
    flinch = dict(STAND, y=-.20, z=-.05, pitch=-4, flex=22, np=6, hp=-14, jaw=44, tp=30, fz_fl=.12, fz_fr=.02, kx_fl=.4, kx_fr=.4)
    pinned = dict(STAND, y=-.34, z=-.02, pitch=25, flex=18, np=44, hp=14, hw=.6, jaw=30, tp=56, tc=8, fz_fl=.34, fz_fr=.12, fx_fl=.16, fx_fr=.10,
                  fp_fl=-14, fp_fr=10, kx_fl=.9, kx_fr=.9, fz_hl=.08, fz_hr=.22, fp_hl=26, fp_hr=18)
    shove = dict(pinned, y=-.26, z=-.06, pitch=29, flex=26, bend=12, hr=9, jaw=48, tp=64, ty=6, fz_fl=.20, fz_fr=.30, fz_hl=.18, fz_hr=.04)
    wrench = dict(pinned, y=-.30, z=-.03, pitch=27, flex=16, bend=-14, hr=-10, jaw=24, tp=50, ty=-7, fz_fl=.38, fz_fr=.12, fz_hl=.02, fz_hr=.18)
    struck = dict(pinned, y=-.34, pitch=17, flex=-10, np=40, hp=20, jaw=54, tp=30, tc=-6, fz_fl=.44, fz_fr=.36, fh_fl=.10, fh_fr=.12, fp_fl=30, fp_fr=30,
                  fz_hl=-.24, fz_hr=-.18, fh_hl=.10, fh_hr=.14, fp_hl=70, fp_hr=70, tb_hl=30, tb_hr=30)
    slack = dict(pinned, y=-.60, pitch=9, roll=9, flex=4, bend=-4, np=26, hp=16, hr=6, hw=.4, jaw=30, tp=-2, tc=-4, fz_fl=.36, fz_fr=.22, fx_fl=.26, fx_fr=.16,
                 fp_fl=60, fp_fr=70, tb_fl=40, tb_fr=50, fz_hl=-.20, fz_hr=-.10, fx_hl=.20, fx_hr=.10, fp_hl=74, fp_hr=74, tb_hl=40, tb_hr=40)
    # as it lies at the end of `death`
    lie = dict(y=-.665, x=-.10, z=.04, pitch=2, roll=clips.SIDE, flex=16, bend=-6, np=2, hp=4, hw=0, jaw=30, tp=-8, tc=-4,
               ride_fl=1, ride_fr=1, ride_hl=1, ride_hr=1, fz_fl=.26, fz_fr=.08, fh_fl=.14, fh_fr=.22, fx_fl=-.12, fx_fr=-.02, fp_fl=30, fp_fr=50, tb_fl=30, tb_fr=40,
               fz_hl=.10, fz_hr=-.10, fh_hl=.16, fh_hr=.10, fx_hl=-.12, fx_hr=-.02, fp_hl=30, fp_hr=40, tb_hl=30, tb_hr=34)
    tip = dict(lie, y=-.58, x=-.05, roll=48, jaw=26, tp=8, fh_fl=.24, fh_fr=.62, fx_fr=-.06, fh_hr=.52, fx_hr=-.10)
    limp = dict(lie, y=-.695, roll=clips.SIDE + 1, np=9, flex=20, jaw=24, fz_hl=.05)
    ch = poses(n, (0, start), (g - 4, flinch), (p, pinned), (p + 7, shove), (p + 13, wrench), (b - 2, shove), (b + 3, struck), (r, slack),
               (o + 2, dict(slack, roll=14, fh_fr=.06, fh_hr=.06, fh_fl=.06)), (o + 13, tip), (o + 21, lie), (o + 28, dict(lie, y=-.645, roll=clips.SIDE - 5, jaw=40)), (o + 34, limp), (n - 1, limp))
    f = np.arange(n)
    # the claws rake for a hold while it can
    fight = np.interp(f, [p, p + 4, b - 2, b], [0, 1, 1, 0])
    for k, leg in enumerate(("fl", "hr", "fr", "hl")):
        w = 2 * np.pi * (f / 9.0 + k / 4)
        ch[f"fz_{leg}"] = ch[f"fz_{leg}"] + fight * .10 * np.sin(w)
        ch[f"fh_{leg}"] = np.asarray(ch.get(f"fh_{leg}", np.zeros(n))) + fight * .09 * np.maximum(np.cos(w), 0)
    ch["ty"] = ch["ty"] + fight * 9 * np.sin(f * .9)
    # The head goes where his hand goes; the trunk is carried along (its feet stay where they stand).
    _, _, R, X = solver.solve(ch, n)
    h = rig.INDEX["head"]
    skull = X[:, h] + R[:, h] @ (SKULL - rig.REST[h])
    grab = np.interp(f, [g - 5, g + 1], [0, 1]) * np.interp(f, [o, o + 10], [1, 0])
    grab = grab * grab * (3 - 2 * grab)
    for k, c in enumerate("xyz"):
        ch[c] = np.broadcast_to(ch.get(c, 0.0), (n,)) + (hand - skull)[:, k] * grab
    return ch, n


CLIPS = {"leap": leap, "land": land, "finished": finished}
assert not set(CLIPS) & set(clips.CLIPS)

if __name__ == "__main__":
    sys.path.append(str(Path(__file__).resolve().parents[2]))
    import sidecar
    sidecar.write("chr_hellhound", rig, solver.solve, CLIPS, clips.FPS)
