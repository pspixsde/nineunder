"""Runs inside Blender, in the background: lets a cloth fall. cloth.py calls it; nothing here knows the Brute.

  blender --background --factory-startup --python drape.py -- in.npz out.npy

in: P, F the cloth (Y up); hold 0..1 how firmly a point is kept; slack: how much longer the cloth is than it lies;
sew: pairs of points a thread pulls together; CP, CF what it falls on; how: json of the settings."""
import json
import sys
import time

import bpy
import numpy as np

src, dst = sys.argv[sys.argv.index("--") + 1:]
z = np.load(src)
how = json.loads(str(z["how"]))
UP = np.array([[1, 0, 0], [0, 0, -1], [0, 1, 0]], float)          # Y up -> Z up


def add(name, P, F, E=()):
    m = bpy.data.meshes.new(name)
    m.from_pydata((P @ UP.T).tolist(), [tuple(e) for e in E], F.tolist())
    m.update()
    o = bpy.data.objects.new(name, m)
    bpy.context.scene.collection.objects.link(o)
    return o


ground = add("body", z["CP"], z["CF"])
ground.modifiers.new("c", "COLLISION")
ground.collision.thickness_outer = how.get("skin", .004)
ground.collision.cloth_friction = how.get("grip", 15)
ground.collision.use_culling = False
c = add("cloth", z["P"], z["F"], z["sew"])


def group(name, w):
    g = c.vertex_groups.new(name=name)
    for v in np.unique(np.round(w, 2)):
        if v > 0:
            g.add(np.flatnonzero(np.round(w, 2) == v).tolist(), float(v), "REPLACE")
    return name


mod = c.modifiers.new("cloth", "CLOTH")
s, k = mod.settings, mod.collision_settings
if z["hold"].any():
    s.vertex_group_mass = group("hold", z["hold"])
    s.pin_stiffness = how.get("pin", 1.0)
top = float(z["slack"].max())
s.vertex_group_shrink = group("slack", z["slack"] / max(top, 1e-6))
s.shrink_min, s.shrink_max = 0.0, -top
s.quality, s.mass, s.air_damping = how.get("quality", 6), how.get("mass", .35), how.get("air", 2.0)
s.tension_stiffness = s.compression_stiffness = how.get("stiff", 18)
s.shear_stiffness, s.bending_stiffness = how.get("shear", 6), how.get("bend", .6)
s.tension_damping = s.compression_damping = s.shear_damping = 8
s.bending_damping = 1.0
s.use_sewing_springs, s.sewing_force_max = len(z["sew"]) > 0, how.get("thread", 4)
k.use_collision, k.collision_quality, k.distance_min = True, how.get("care", 3), how.get("skin", .004)
k.use_self_collision, k.self_distance_min, k.self_friction = how.get("self", True), how.get("thick", .004), 8
bpy.context.scene.gravity = (0, 0, -9.81)
n = how.get("frames", 60)
mod.point_cache.frame_start, mod.point_cache.frame_end = 1, n
t0 = time.time()
for f in range(1, n + 1):
    bpy.context.scene.frame_set(f)
    if f % 10 == 1:
        print("frame", f, round(time.time() - t0, 1), "s", flush=True)
e = c.evaluated_get(bpy.context.evaluated_depsgraph_get()).data
P = np.empty(len(e.vertices) * 3, "f4")
e.vertices.foreach_get("co", P)
np.save(dst, P.reshape(-1, 3) @ UP)
print("draped", len(P) // 3, "points", n, "frames")
