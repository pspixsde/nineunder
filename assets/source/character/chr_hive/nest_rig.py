"""The nest's joints. Where its holes, flaps and chips are comes from the sculpt (build/hive/nest_layout.json)."""
import json

import numpy as np

from sculpt import BUILD

LAYOUT = json.loads((BUILD / "nest_layout.json").read_text())
HOLES, FLAPS, CHIPS, DRIPS, PEEKS, LOBES = (LAYOUT[k] for k in ("holes", "flaps", "chips", "drips", "peeks", "lobes"))
J = {"root": (None, (0, 0, 0)), "body": ("root", (0, .95, 0)), "half_l": ("body", (.30, 1.0, 0)), "half_r": ("body", (-.30, 1.0, 0))}


def side(p):
    return "half_l" if p[0] > .02 else "half_r"


for k, h in enumerate(HOLES):
    J[f"hole_{k}"] = (side(h["at"]), h["at"])
for k, p in enumerate(LOBES):
    J[f"lobe_{k}"] = (side(p), p)
for k, f in enumerate(FLAPS):
    J[f"flap_{k}"] = (side(f["hinge"]), f["hinge"])
    J[f"curl_{k}"] = (f"flap_{k}", f["fold"])
for k, c in enumerate(CHIPS):
    J[f"chip_{k}"] = ("root", c["at"])                      # they fly on their own
for k, d in enumerate(DRIPS):
    J[f"drip_{k}"] = (f"hole_{d['hole']}", d["at"])
for k, p in enumerate(PEEKS):
    J[f"peek_{k}"] = (side(p["at"]), p["at"])
    J[f"bite_{k}_l"] = (f"peek_{k}", p["jaw_l"])
    J[f"bite_{k}_r"] = (f"peek_{k}", p["jaw_r"])

NAMES = list(J)
INDEX = {n: i for i, n in enumerate(NAMES)}
PARENT = [-1 if J[n][0] is None else INDEX[J[n][0]] for n in NAMES]
REST = np.array([J[n][1] for n in NAMES], float)
OFFSET = np.array([REST[i] - (REST[p] if p >= 0 else 0) for i, p in enumerate(PARENT)])
