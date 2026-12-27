import sys
import numpy as np
import look
from sculpt import BUILD, normals
d = np.load(BUILD / "nest_pieces.npz")
a, b = ("P", "I") if "low" not in sys.argv else ("p", "i")
s = look.Studio(900, 900)
def part(n, c):
    P, I = d[f"{n}/{a}"].astype(float), d[f"{n}/{b}"]
    C = np.broadcast_to(np.array(c), P.shape).copy()
    if a == "P":
        C *= (1 - .45 * np.clip(d[f"{n}/hollow"], 0, 1))[:, None]
    return {"P": P, "N": normals(P, I), "I": I, "C": C}
sk, co, ro = part("skin", (.62, .5, .42)), part("comb", (.55, .4, .22)), part("roots", (.42, .25, .2))
al = [sk, ro]
look.sheet([s.shot(al, 0, 6, 7.2, (0, 1.5, 0)), s.shot(al, 90, 6, 7.2, (0, 1.5, 0)), s.shot(al, 180, 6, 7.2, (0, 1.5, 0)), s.shot(al, 25, 15, 3.6, (0, 2.0, .3)), s.shot(al, 40, -2, 3.4, (0, .6, .4)), s.shot([co, ro], 0, 40, 4.5, (0, 1.6, 0))], 3).save(sys.argv[1])
