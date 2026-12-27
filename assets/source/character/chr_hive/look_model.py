"""Pictures of a finished GLB. python look_model.py model.glb out.png "clip@time yaw pitch dist y fov" ... (across=3)"""
import sys

import numpy as np

import look

m = look.Model(sys.argv[1])
s = look.Studio(1000, 760)
out = []
R = 6.0
floor = {'P': np.array([[-R, 0, -R], [-R, 0, R], [R, 0, R], [R, 0, -R]]), 'N': np.tile([0, 1.0, 0], (4, 1)), 'I': np.array([[0, 1, 2], [0, 2, 3]]), 'C': np.full((4, 3), .08)}
ground = []
across = 3
for a in sys.argv[3:]:
    if a.startswith("across="):
        across = int(a[7:])
        continue
    if a == 'floor':
        ground = [floor]
        continue
    c, yaw, pitch, dist, y, *fov = a.split()
    clip, _, t = c.partition("@")
    out.append(s.shot(m.meshes(None if clip == "-" else clip, float(t or 0)) + ground, float(yaw), float(pitch), float(dist), (0, float(y), 0), float(fov[0]) if fov else 30))
look.sheet(out, across).save(sys.argv[2])
