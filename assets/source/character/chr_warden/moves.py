"""Clips made after the model, in their own small file beside it (sidecar.py), one for him and one for his mirror image:

  python moves.py             chr_warden_moves.glb and chr_warden_twin_moves.glb
  python moves.py out.jpg 12 0,90 [from:to]     strips of frames of the snare, with the axe left where the game leaves it

How he comes out of the den is in emerge.py.

The snare: he drives the axe into the stone, tears the chains off his hip, whirls them over his head and throws. The game
holds the axe still from SNARE_PLANT to SNARE_TAKE (EnemyAnimator), so his fist has to be in the same place at both:
between them his feet do not move. The beats are those of game/include/snare.hpp.
"""
import sys
from pathlib import Path
from types import SimpleNamespace

import numpy as np

import clips
import emerge
import rig
import solver
from clips import STAND, add, clear_floor, on_feet, poses, shake, smooth

SNARE_PLANT, SNARE_DRAW, SNARE_WHIRL, SNARE_LOOSE, SNARE_TAKE, SNARE_DUR = .34, .52, .78, 1.52, 2.06, 2.65
TURNS = 2.6
SUNK = -.20                      # m: deep enough to stand there without him

FEET = {"bz_l": .36, "bx_l": .05, "fy_l": 6, "bh_l": 0.0, "bz_r": -.28, "bx_r": .10, "fy_r": 30, "bh_r": 0.0}
# the fist low out in front of his right knee, the crescent a long way off in the stone
PLANT = {**FEET, "py": -.30, "pz": .10, "px": -.05, "pyaw": -4, "ppitch": 14, "proll": -2, "sp": 27, "sy": 2, "sr": -7, "np": -2, "hp": 6, "hy": 2, "hr": 0, "jaw": 16,
         "cu_r": -4, "cf_r": 18, "hx_r": .34, "hh_r": -.68, "hz_r": .56, "ex_r": .9, "ey_r": -.1, "ez_r": -.5, "ae_r": -68, "ay_r": 44, "ar_r": 0, "af_r": 0.0, "grip_r": 0.0,
         "cu_l": 8, "cf_l": -4, "hx_l": .56, "hh_l": -.50, "hz_l": -.06, "ay_l": -34, "ey_l": -.1}


def turns(t):
    """snareTurns() in snare.hpp."""
    u = np.clip((t - SNARE_DRAW) / (SNARE_LOOSE - SNARE_DRAW), 0, 1)
    return TURNS * (.3 * u + .7 * u * u)


def snare():
    up = {"cu_r": 24, "cf_r": 2, "hx_r": .20, "hh_r": .66, "hz_r": .10, "ex_r": 1.0, "ey_r": .1, "ez_r": .1, "af_r": 1.0}
    lamp = {"hx_l": .50, "hh_l": -.34, "hz_l": .46, "ay_l": -50, "cf_l": 14, "cu_l": 6}
    k = [(.05, {"bh_l": 0.0, "bz_l": .07}),
         # up it goes, no higher than his shoulder, and down with the step
         (.15, {"py": -.03, "pz": -.04, "ppitch": -3, "sp": 1, "sy": -14, "sr": -2, "hp": 6, "hy": 12, "jaw": 10, "cu_r": 14, "hx_r": .44, "hh_r": -.20, "hz_r": .30, "ae_r": 98, "ay_r": 34, "bh_l": .10, "bz_l": .22, "bx_l": .05,
                "bh_r": 0.0, "bz_r": -.05, "hx_l": .44, "hh_l": -.6, "hz_l": .3}),
         (.24, {"bh_r": .04, "bz_r": -.18, "ae_r": 60, "hh_r": -.26, "hz_r": .52, "sy": -4}),
         (.28, {"bh_l": 0.0, "bz_l": .36, "bx_l": .05}), (.30, {"bh_r": 0.0, "bz_r": -.28, "bx_r": .10}),
         (SNARE_PLANT - .03, PLANT), (.37, {**PLANT, "py": -.315, "sp": 28, "hp": 10}),
         # he leaves it there: the hand opens and goes back to his hip, his eyes stay on whom he wants
         (.45, {"grip_r": .85, "hx_r": .36, "hh_r": -.64, "hz_r": .44, "af_r": .3, "jaw": 8}),
         (.555, {"py": -.20, "pz": -.04, "pyaw": -12, "ppitch": 7, "sp": 14, "sy": -20, "sr": -3, "hp": 3, "hy": 26, "cu_r": 4, "cf_r": -16, "hx_r": .17, "hh_r": -.80, "hz_r": -.10, "ex_r": .7, "ey_r": 0.0, "ez_r": -.9,
                 "af_r": .8, "grip_r": .5, **lamp}),
         (.60, {"grip_r": 0.0, "hx_r": .18, "hh_r": -.80, "hz_r": -.10}),
         # torn loose: out to the side and up, the whole of him goes with it
         (.70, {"py": -.13, "pz": -.10, "ppitch": 0, "sp": 3, "sy": -28, "sr": -8, "hy": 28, "cu_r": 14, "hx_r": .66, "hh_r": -.16, "hz_r": -.16, "ex_r": .5, "ey_r": -.6, "ez_r": -.6, "af_r": 1.0, "jaw": 14}),
         (.84, {**up, "py": -.08, "pz": -.06, "pyaw": -8, "ppitch": -2, "sp": -5, "sy": -12, "sr": 4, "np": 8, "hp": 6, "hy": 16, "proll": 0}),
         (1.28, {**up, "py": -.10, "pz": -.05, "pyaw": -8, "ppitch": -2, "sp": -5, "sy": -10, "sr": 4, "hp": 6, "hy": 14, "jaw": 12, "fp_l": 0, "fp_r": 0}),
         # the last turn: he winds himself up under it ...
         (1.42, {"py": -.18, "pz": -.18, "pyaw": -20, "ppitch": -7, "sp": -13, "sy": -34, "sr": -4, "np": 12, "hp": 8, "hy": 44, "jaw": 24, "hx_r": .48, "hh_r": .50, "hz_r": -.26, "ex_r": .9, "ey_r": -.1, "ez_r": .4, "cf_r": -16, "fp_l": -9, **lamp, "hz_l": .62, "hh_l": -.22}),
         # ... and lets go of all of it at once
         (SNARE_LOOSE - .035, {"pz": .10, "pyaw": 6, "ppitch": 10, "sp": 8, "sy": 4, "hx_r": .26, "hh_r": .50, "hz_r": .50, "cf_r": 14, "fp_l": 0, "hy": 4}),
         (SNARE_LOOSE, {"grip_r": .3}),
         (1.57, {"py": -.27, "pz": .22, "pyaw": 14, "ppitch": 18, "sp": 24, "sy": 26, "sr": 5, "np": -6, "hp": 4, "hy": -22, "jaw": 26, "cu_r": 2, "cf_r": 30, "hx_r": -.02, "hh_r": .06, "hz_r": .84, "ex_r": .9, "ey_r": -.2, "ez_r": 0.0, "grip_r": .95,
                 "hx_l": .58, "hh_l": -.46, "hz_l": -.20, "cf_l": -10, "fp_r": 24}),
         (1.70, {"py": -.31, "pz": .20, "pyaw": 14, "ppitch": 19, "sp": 29, "sy": 32, "hx_r": -.24, "hh_r": -.34, "hz_r": .62, "grip_r": .7, "hy": -28, "fp_r": 20, "ez_r": -.2, "jaw": 14}),
         # back for the axe
         (1.90, {**{c: PLANT[c] for c in ("py", "pz", "ppitch", "sp")}, "pyaw": 2, "sy": 8, "sr": -3, "hx_r": .24, "hh_r": -.58, "hz_r": .56, "af_r": .3, "grip_r": .85, "hy": -4, "fp_r": 6, "ae_r": -54, "ay_r": 40}),
         (SNARE_TAKE - .08, {**PLANT, "grip_r": .7}), (SNARE_TAKE - .02, PLANT), (SNARE_TAKE + .04, PLANT),
         # it comes at the second pull
         (2.20, {"py": -.20, "pz": .0, "sp": 17, "sr": -3, "cu_r": 14, "hh_r": -.44, "hz_r": .50, "hx_r": .38, "ae_r": 4, "ay_r": 44, "jaw": 20, "ppitch": 7, "bh_l": 0.0, "bz_l": .36}),
         (2.36, {"bh_l": .06, "bz_l": .20, "py": -.10, "sp": 9, "ae_r": 46, "cu_r": 6, "ppitch": 3, "bh_r": 0.0, "bz_r": -.28, "fy_r": 30, "bx_r": .10}), (2.47, {"bh_l": 0.0, "bz_l": .07}),
         (2.54, {"bh_r": .05, "bz_r": -.15, "jaw": 6})]
    ch, n = poses(SNARE_DUR, k, lag=.25, start=STAND, end=STAND)
    t = np.arange(n) / clips.FPS
    # The whirl: his fist leads the chains round, his chest and hips lean against them.
    on = smooth((t - .72) / .14) * (1 - smooth((t - 1.30) / .10))
    a = np.radians(-90) - 2 * np.pi * (TURNS - turns(t))                  # where the ring is, from straight ahead of him to his left
    lead = a + .9
    ch = add(ch, n, hx_r=-.13 * on * np.sin(lead), hz_r=.13 * on * np.cos(lead), hh_r=.02 * on * np.cos(2 * a), px=-.05 * on * np.sin(a), pz=-.05 * on * np.cos(a),
             proll=2.6 * on * np.sin(a), ppitch=-2.6 * on * np.cos(a), sr=4.0 * on * np.sin(a - .3), sp=-4.0 * on * np.cos(a - .3), sy=5.0 * on * np.sin(a + .8), py=.014 * on * np.cos(2 * a),
             hz_l=.05 * on * np.cos(a + 2), hh_l=.04 * on * np.sin(a), cu_l=3 * on * np.sin(a), hr=-2 * on * np.sin(a))
    ch = add(ch, n, cu_r=shake(n, SNARE_PLANT, 5, 10, .09), sp=shake(n, SNARE_PLANT, 1.6, 9, .09))
    return ch, n


def finish(c):
    ch, n = on_feet(*c)
    ae = np.broadcast_to(ch["ae_r"], (n,)).copy()
    ch, n = clear_floor(ch, n, SUNK)
    t = np.arange(n) / clips.FPS
    empty = smooth((t - SNARE_PLANT) / .06) * (1 - smooth((t - SNARE_TAKE + .10) / .06))      # then the axe is not in his hand
    hold = np.interp(t, [SNARE_PLANT, SNARE_TAKE], ch["ae_r"][[round(SNARE_PLANT * 60), round(SNARE_TAKE * 60)]])
    near = smooth((t - 1.80) / .12) * (t < SNARE_TAKE)
    ch["ae_r"] = ch["ae_r"] * (1 - empty) + (ae * (1 - near) + hold * near) * empty
    return ch, n


CLIPS = {"snare": lambda: finish(snare()), "emerge": emerge.finish}
clips.CLIPS.update(CLIPS)                         # solved() looks there; export.py does not import this file


def left_standing(R, P):
    """As the game shows it: the axe stays where he drove it in."""
    R, P, i = R.copy(), P.copy(), rig.INDEX["axe"]
    a, b = round(SNARE_PLANT * 60), round(SNARE_TAKE * 60)
    R[a:b, i], P[a:b, i] = R[a, i], P[a, i]
    return R, P


def report():
    R, P = clips.solved("snare")
    i = rig.INDEX["axe"]
    a, b = round(SNARE_PLANT * 60), round(SNARE_TAKE * 60)
    X = clips.axe_points() - rig.rest("axe")
    low = lambda f: (X @ R[f, i].T + P[f, i])[:, 1].min()  # noqa: E731
    turn = np.degrees(np.arccos(np.clip((np.trace(R[a, i].T @ R[b, i]) - 1) / 2, -1, 1)))
    print(f"axe between plant and take: {np.linalg.norm(P[a, i] - P[b, i]) * 100:.1f} cm, {turn:.1f} deg; its edge {low(a):.3f} m in, before that {min(low(f) for f in range(a - 3)):.3f}, after {min(low(f) for f in range(b + 12, len(R))):.3f}")
    for s in "lr":
        q = P[a:b, rig.INDEX[f"toe_{s}"]]
        print(f"toe_{s} moves {np.ptp(q[:, [0, 2]], 0).max() * 100:.1f} cm between them")


def export():
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
    import sidecar
    from export import mirrored_name
    for model, x in (("chr_warden", 1.0), ("chr_warden_twin", -1.0)):
        X, turn = np.array([x, 1, 1]), np.array([1, x, x, 1])
        side = SimpleNamespace(NAMES=[mirrored_name(n) for n in rig.NAMES] if x < 0 else rig.NAMES, PARENT=rig.PARENT, REST=rig.REST * X, OFFSET=rig.OFFSET * X, INDEX={"pelvis": rig.INDEX["pelvis"]})

        def solve(name, _):
            q, t = solver.local(*clips.solved(name))
            return q * turn, t * X
        sidecar.write(model, side, solve, {k: (lambda k=k: (k, clips.CLIPS[k]()[1])) for k in CLIPS}, clips.FPS)


if __name__ == "__main__":
    report()
    if len(sys.argv) < 2:
        export()
    else:
        import preview
        from PIL import ImageDraw
        count, yaws = int(sys.argv[2]), [float(y) for y in sys.argv[3].split(",")]
        a, b = [float(v) for v in sys.argv[4].split(":")] if len(sys.argv) > 4 else (0, SNARE_DUR)
        R, X = left_standing(*clips.solved("snare"))
        stage, ims = preview.Stage(330, 380), []
        for y in yaws:
            for f in np.round(np.linspace(a, b, count) * 60).astype(int):
                im = stage.shot(R[f], X[f], y, dist=9.6, look=(-.2, 1.65, .3))
                ImageDraw.Draw(im).text((6, 6), f"{f / 60:.2f}", fill=(255, 235, 120))
                ims.append(im)
        preview.sheet(ims, count).save(sys.argv[1], quality=90)
