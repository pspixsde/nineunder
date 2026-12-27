"""The swarmer's joints. Rest pose: standing, wing cases shut, wings spread flat to the sides."""
import numpy as np

STAND = 0.30                                       # how high its middle is when it stands
J = {}                                             # name: (parent, place from its middle)
J["root"] = (None, (0, -STAND, 0))
J["body"] = ("root", (0, 0, 0))
J["head"] = ("body", (0, -.004, .150))
J["ant_l"] = ("head", (.043, -.026, .216))
J["ant_r"] = ("head", (-.043, -.026, .216))
J["jaw_l"] = ("head", (.030, -.046, .226))
J["jaw_r"] = ("head", (-.030, -.046, .226))
J["tail_1"] = ("body", (0, -.006, -.060))
J["tail_2"] = ("tail_1", (0, -.010, -.150))
J["tail_3"] = ("tail_2", (0, -.022, -.245))
J["tail_4"] = ("tail_3", (0, -.038, -.330))
for s, x in (("l", 1), ("r", -1)):
    J[f"case_{s}"] = ("body", (.034 * x, .058, .052))
    J[f"wing1_{s}"] = ("body", (.048 * x, .046, .008))
    J[f"wing2_{s}"] = (f"wing1_{s}", (.225 * x, .046, .002))
    J[f"wing3_{s}"] = (f"wing2_{s}", (.395 * x, .046, -.012))
    J[f"blur_{s}"] = ("body", (.048 * x, .046, .008))
LEGS = {                                           # hip, knee, ankle, middle of the foot, tip
    "a": [(.045, -.046, .072), (.128, .004, .128), (.166, -.170, .172), (.170, -.236, .206), (.166, -.297, .232)],
    "b": [(.054, -.050, .014), (.166, .010, .010), (.218, -.172, .004), (.232, -.236, -.004), (.240, -.297, -.006)],
    "c": [(.050, -.048, -.040), (.150, .022, -.118), (.206, -.166, -.214), (.224, -.232, -.262), (.236, -.297, -.296)],
}
for k, pts in LEGS.items():
    for s, x in (("l", 1), ("r", -1)):
        up = "body"
        for part, p in zip(("hip", "knee", "foot", "toe"), pts):
            J[f"{part}_{k}_{s}"] = (up, (p[0] * x, p[1], p[2]))
            up = f"{part}_{k}_{s}"

NAMES = list(J)
INDEX = {n: i for i, n in enumerate(NAMES)}
PARENT = [-1 if J[n][0] is None else INDEX[J[n][0]] for n in NAMES]
REST = np.array([J[n][1] for n in NAMES], float) + [0, STAND, 0]
OFFSET = np.array([REST[i] - (REST[p] if p >= 0 else 0) for i, p in enumerate(PARENT)])
