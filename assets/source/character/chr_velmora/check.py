"""Measures the clips. Everything is in metres and degrees, on her scale: a scythe is 5 m long.
  python check.py [clips]        a line each; what is out of bounds is marked with <
"""
import sys

import numpy as np

import clips
import gpu
import rig
import shape
import solver
from build_body import OUT
from rig import ARMS, INDEX, LEGS, NAMES, REST

b = np.load(OUT / "body.npz")
RNG = np.random.default_rng(1)


def _some(part, count):
    P = b[f"{part}_P"]
    return P[RNG.choice(len(P), min(count, len(P)), False)]


ARMP = {}
for s, c in (("l", 0), ("r", 1)):
    P = b["arm_P"] @ b["arm_R"][c].T + b["arm_t"][c]
    j, w = b["arm_J"][c][:, 0], b["arm_W"][c][:, 0]
    ARMP[s] = {q: P[(j == INDEX[f"arm_{s}_{q}"]) & (w > .98)] for q in ("fore", "blade")}
    ARMP[s] = {q: v[RNG.choice(len(v), 260, False)] for q, v in ARMP[s].items()}


def into(R, X, j, P):
    """Points of the room as they lie in the bind pose of joint j. P: (frames, points, 3)."""
    return np.einsum("nji,nkj->nki", R[:, j], P - X[:, j][:, None]) + REST[j]


def out_of(R, X, j, P):
    return np.einsum("nij,kj->nki", R[:, j], P - REST[j]) + X[:, j][:, None]


def deep(part, Q):
    """How deep the worst point sits in a part, per frame."""
    lo, hi = (np.array(v) for v in gpu.BOX[part])
    q = Q.reshape(-1, 3)
    d = np.full(len(q), 9.0)
    near = ((q > lo) & (q < hi)).all(1)
    if near.any():
        d[near] = gpu.dist(part, q[near])
    return -d.reshape(Q.shape[:2]).min(1)


def through(R, X):
    """{pair: (depth, frame)} of scythes in the rest of her."""
    out = {}

    def note(k, d):
        f = int(d.argmax())
        if d[f] > out.get(k, (.0, 0))[0]:
            out[k] = (float(d[f]), f)
    for s in ARMS:
        for q in ("fore", "blade"):
            W = out_of(R, X, INDEX[f"arm_{s}_{q}"], ARMP[s][q])
            H = into(R, X, INDEX["head"], W)
            for p in ("crest", "skull"):
                note(f"{q}_{s} in {p}", deep(p, H))
            A, T = into(R, X, INDEX["abdomen"], W), into(R, X, INDEX["thorax"], W)
            for Q, m in ((A, A[..., 2] < 4.6), (T, T[..., 2] > 5.4)):
                note(f"{q}_{s} in torso", deep("torso", np.where(m[..., None], Q, 99.0)))
            note(f"{q}_{s} in chest", deep("chest", T))
            note(f"{q}_{s} in collar", deep("collar", into(R, X, INDEX["collar"], W)))
            for n, (kind, g) in LEGS.items():
                M, t = rig.limb_frame(kind, g)
                for j, (lo, hi) in (("femur", (-.3, 9)), ("shin", (-9, .6))):
                    L = (into(R, X, INDEX[f"leg_{n}_{j}"], W) - t) @ np.linalg.inv(M).T
                    x0, y0 = shape.LEG["k"]
                    mask = L[..., 0] < x0 - .1 if j == "femur" else (L[..., 1] < y0 - .1) & (L[..., 0] > 3.4)
                    note(f"{q}_{s} in leg {n}", deep("leg", np.where(mask[..., None], L, 99.0)))
            o = "r" if s == "l" else "l"
            M, t = rig.limb_frame("arm", ARMS[o])
            for j in ("fore", "blade"):
                L = (into(R, X, INDEX[f"arm_{o}_{j}"], W) - t) @ np.linalg.inv(M).T
                mask = L[..., 0] < shape.ARM["w"][0] + .1 if j == "fore" else L[..., 0] > shape.ARM["w"][0]
                mask &= L[..., 0] > shape.ARM["l"][0]
                note(f"{q}_{s} in arm {o}", deep("arm", np.where(mask[..., None], L, 99.0)))
    return out


def feet(R, X):
    """The furthest a claw that should stand still has gone, and the lowest any has been."""
    slip, low = 0, 9
    for n in LEGS:
        for t in range(3):
            j = INDEX[f"leg_{n}_claw{t}"]
            M, at = rig.limb_frame(*LEGS[n])
            tip = out_of(R, X, j, (rig.toe_line(t)[2] @ M.T + at)[None])[:, 0]
            low = min(low, tip[:, 1].min())
            a = X[:, INDEX[f"leg_{n}_foot"]]
            still = np.linalg.norm(a - REST[INDEX[f"leg_{n}_foot"]], axis=1) < .25
            slip = max(slip, np.linalg.norm(a - REST[INDEX[f"leg_{n}_foot"]], axis=1)[still].max(initial=0))
    return slip, low


def jumps(R, X):
    """The sharpest change of speed between two frames (m/s) of any joint, and which."""
    v = np.diff(X, axis=0) * clips.FPS
    a = np.linalg.norm(np.diff(v, axis=0), axis=-1) * ~np.array([k.startswith(("spit", "bile")) for k in NAMES])                    # strings may whip
    if not len(a):
        return 0, "", 0
    f, j = np.unravel_index(a.argmax(), a.shape)
    return a[f, j], NAMES[j], (f + 1) / clips.FPS


def apart(A, B):
    """Two poses: the furthest any joint is from itself."""
    turn = np.degrees(np.arccos(np.clip((np.einsum("jab,jab->j", A[0], B[0]) - 1) / 2, -1, 1))).max()
    return np.linalg.norm(A[1] - B[1], axis=1).max(), turn, np.abs(A[2] - B[2]).max()


def main():
    names = [k for k in clips.CLIPS if any(k.startswith(q) for q in sys.argv[1].split(","))] if len(sys.argv) > 1 else [k for k in clips.CLIPS if not k.startswith("eyes")]
    bad = 0
    mark = lambda v, m: " <" if v > m else ""  # noqa: E731
    for k in names:
        R, X, S = clips.solved(k)
        assert np.isfinite(R).all() and np.isfinite(X).all()
        assert np.abs(np.swapaxes(R, -1, -2) @ R - np.eye(3)).max() < 1e-6, k                       # every turn a proper one
        slip, low = feet(R, X)
        dv, who, at = jumps(R, X)
        t = through(R[::2], X[::2])
        worst = sorted(t.items(), key=lambda q: -q[1][0])[:3]
        tips = min(solver.tip(R, X, s)[:, 1].min() for s in "lr")
        line = f"{k:17s} slip {slip:.3f}{mark(slip, .02)}  claws {low:5.2f}  tips {tips:5.2f}{mark(-tips, 1.2)}  change of speed {dv:5.1f} {who} at {at:.2f}"
        if k in clips.LOOPS:
            d = apart([a[0] for a in (R, X, S)], [a[-1] for a in (R, X, S)])
            v0, v1 = X[1] - X[0], X[-1] - X[-2]
            line += f"  closes {d[0]:.4f} m {d[1]:.2f} deg, speed {np.linalg.norm(v0 - v1, axis=1).max() * 60:.2f}{mark(d[0], .004)}"
        print(line)
        for p, (d, f) in worst:
            if d > .15:
                bad += 1
                print(f"                  {p} {d:.2f} at {f * 2 / clips.FPS:.2f}")
    for a, c in (("slam_l", 0), ("sweep_l", 0), ("pierce_l", 0), ("crush", 0), ("stomp_l", 0), ("snap", 0), ("storm", 1), ("drain", 1), ("stagger", 1), ("panic", 1)):
        ks = [f"{a}_{q}" for q in (("start", "loop", "end") if c else ("windup", "strike", "recover"))]
        if len(sys.argv) > 1 and ks[0] not in names:
            continue
        for p, q in zip(ks[:-1], ks[1:]):
            d = apart([v[-1] for v in clips.solved(p)], [v[0] for v in clips.solved(q)])
            print(f"{p} -> {q}: {d[0]:.4f} m {d[1]:.2f} deg {mark(d[0], .004)}")
    if len(sys.argv) < 2:
        i = [v[0] for v in clips.solved("idle")]
        for k in clips.CLIPS:
            if k.endswith(("_windup", "_start")) or k in ("roar", "flinch_l", "death"):
                d = apart(i, [v[0] for v in clips.solved(k)])
                print(f"idle -> {k}: {d[0]:.3f} m {d[1]:.1f} deg {mark(d[0], .1)}")
            if k.endswith(("_recover", "_end")) or k in ("roar", "flinch_l", "wake"):
                d = apart(i, [v[-1] for v in clips.solved(k)])
                print(f"{k} -> idle: {d[0]:.3f} m {d[1]:.1f} deg {mark(d[0], .1)}")
    print("scythes through her:", bad)


if __name__ == "__main__":
    main()
