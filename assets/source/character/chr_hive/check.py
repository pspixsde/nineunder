"""Measures the clips on the finished models: do loops close, does anything pop, what stands or lies on the ground and
how deep. Prints a table, exits 1 when a limit is broken.   python check.py"""
import sys

import numpy as np

import look
from sculpt import MODELS

LOOPS = {"swarmer": ("idle", "crawl", "fly", "dash", "dive"), "nest": ("idle", "awake")}
GROUND = {("swarmer", "idle"): (-.03, .01), ("swarmer", "crawl"): (-.045, .01), ("swarmer", "land"): (-.05, .03)}
JOINS = {"swarmer": (("rear", "dive"), ("dive", "bite"), ("bite", "fly"), ("hit", "fly"), ("emerge", "fly"), ("death", "land")), "nest": (("wake", "awake"),)}
bad = 0
for who, fps in (("swarmer", 60), ("nest", 30)):
    m = look.Model(MODELS / f"chr_{who}.glb")
    solid = [p for p in m.parts if p["name"] != "wing"][0]
    pick = np.random.default_rng(1).choice(len(solid["P"]), 5000, replace=False)
    m.parts = [solid | {k: solid[k][pick] for k in ("P", "N", "T", "J", "W")}]
    # wings beat too fast to be judged by how far they jump
    names = [m.nodes[j]["name"] for j in m.joints]
    calm = ~np.isin(np.array(names)[solid["J"][pick][np.arange(len(pick)), solid["W"][pick].argmax(1)]], [n for n in names if n.startswith(("wing", "chip"))])
    ends = {}
    for clip, (length, _) in m.clips.items():
        n = int(round(length * fps)) + 1
        X = np.stack([m.meshes(clip, k / fps)[0]["P"] for k in range(n)])
        ends[clip] = X[0], X[-1]
        v = np.linalg.norm(np.diff(X[:, calm], axis=0), axis=2) * fps
        low = X[:, calm, 1].min(1)
        gap = np.linalg.norm(X[0] - X[-1], axis=1).max() if clip in LOOPS[who] else 0
        note = []
        if gap > .002:
            note.append(f"does not close: {gap:.3f} m")
        if (who, clip) in GROUND:
            a, b = GROUND[who, clip]
            end = low if clip != "land" else low[-20:]
            if end.min() < a or end.max() > b:
                note.append(f"off the ground: {end.min():.3f}..{end.max():.3f}")
        if not np.isfinite(X).all():
            note.append("not a number")
        bad += len(note)
        print(f"{who:8s}{clip:8s}{length:5.2f} s  fastest {v.max():6.1f} m/s  lowest {low.min():6.3f}  at the end {low[-1]:6.3f}  {'; '.join(note)}")
    if who == "nest":                                                        # the wreck: nothing hangs in the air
        X, main = m.meshes("death", 4.0)[0]["P"], np.array(names)[solid["J"][pick][np.arange(len(pick)), solid["W"][pick].argmax(1)]]
        body = X[~np.array([n.startswith(("flap", "curl", "chip")) for n in main])]
        for k in sorted({n for n in main if n.startswith(("flap", "curl", "chip"))}):
            p = X[main == k]
            off = min(np.linalg.norm(p[:, None] - q[None], axis=2).min() for q in (body, X[main == k.replace("curl", "flap")]) if len(q) and q is not p and not np.array_equal(p, q))
            if off > .25 and p[:, 1].min() > .06:
                bad += 1
                print(f"nest    {k} hangs in the air, {off:.2f} m from the rest")
    for a, b in JOINS[who]:
        g = np.linalg.norm(ends[a][1] - ends[b][0], axis=1)[calm].max()
        print(f"{who:8s}{a} -> {b}: {g:.3f} m apart")
sys.exit(bad > 0)
