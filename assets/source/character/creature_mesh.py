"""Shared sculpt, atlas and mesh checks. Coordinates in metres, facing -Y."""
import math
import sys
from pathlib import Path

import bmesh
import bpy
import numpy as np
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).parent / "chr_scoriath"))
import bake_textures as bake
import build_model as sculpt
from scoriath_body import Elements, add_ellipsoid, add_capsule, add_cone, mirror


class Sculpt:
    """Metaballs establish broad masses. Fuse smaller anatomical forms at a finer voxel size."""
    def __init__(self):
        self.mass = Elements()
        self.mesh = bmesh.new()
        self.parts = {}

    def ell(self, center, radii, rot=(0, 0, 0)):
        add_ellipsoid(self.mesh, center, radii, rot, 16)

    def muscle(self, a, b, ra, rb):
        add_capsule(self.mesh, a, b, ra, rb, 12)

    def part(self, name):
        if name not in self.parts:
            self.parts[name] = bmesh.new()
        return self.parts[name]

    def spike(self, name, a, b, radius, sides=6):
        add_cone(self.part(name), a, b, radius, sides)

    def bead(self, name, center, radii, rot=(0, 0, 0), sides=8):
        add_ellipsoid(self.part(name), center, radii, rot, sides)

    def sweep(self, name, path, sides=6):
        """A closed, curved tapered horn, drip, tendon or tooth. Radii can be elliptical."""
        bm = self.mesh if name == 'skin' else self.part(name)
        points = [Vector(v[:3]) for v in path]
        previous = None
        axis = Vector((1, 0, 0))
        for i, (p, key) in enumerate(zip(points, path)):
            tangent = (points[min(i+1, len(path)-1)] - points[max(i-1, 0)]).normalized()
            if abs(axis.dot(tangent)) > .96:
                axis = tangent.orthogonal()
            cross = tangent.cross(axis).normalized()
            axis = cross.cross(tangent)
            ring = []
            for j in range(sides):
                a = math.tau*j/sides
                ring.append(bm.verts.new(p + axis*(math.cos(a)*key[3]) + cross*(math.sin(a)*key[-1])))
            if previous:
                for j in range(sides):
                    bm.faces.new([previous[j-1], previous[j], ring[j], ring[j-1]])
            else:
                bm.faces.new(ring[::-1])
            previous = ring
        bm.faces.new(previous)

    def finish(self, name, budget):
        self.mesh.from_mesh(sculpt.metaball_mesh(self.mass, .008))
        body = sculpt.new_object(name, self.mesh)
        sculpt.remesh(body, .004)
        # Discard any sub-voxel fragments left in deep creases.
        bm = bmesh.new()
        bm.from_mesh(body.data)
        seen = set()
        groups = []
        for v in bm.verts:
            if v in seen:
                continue
            group, stack = [], [v]
            while stack:
                a = stack.pop()
                if a not in seen:
                    seen.add(a)
                    group.append(a)
                    stack.extend(e.other_vert(a) for e in a.link_edges)
            groups.append(group)
        groups.sort(key=len, reverse=True)
        print("Skin components", [len(g) for g in groups[:12]], flush=True)
        bmesh.ops.delete(bm, geom=[v for g in groups[1:] for v in g], context='VERTS')
        bm.to_mesh(body.data)
        bm.free()
        extras = []
        for tag, bm in self.parts.items():
            bmesh.ops.triangulate(bm, faces=list(bm.faces))
            part = sculpt.new_object(tag, bm)
            part.vertex_groups.new(name=tag).add(list(range(len(part.data.vertices))), 1, 'REPLACE')
            extras.append(part)
        bake.LOW_BODY_TRIS = budget - sum(len(o.data.polygons) for o in extras) - 8
        print("Body allowance", bake.LOW_BODY_TRIS, flush=True)
        low = bake.make_low_body(body.data)
        bpy.data.objects.remove(body, do_unlink=True)
        mesh = bake.join([low] + extras, name)
        for f in mesh.data.polygons:
            f.use_smooth = True
        tris = sum(len(f.vertices)-2 for f in mesh.data.polygons)
        print(name, "triangles", tris, flush=True)
        assert tris <= budget and bake.LOW_BODY_TRIS > budget * .55
        return mesh


def build(folder, body, surface):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.preferences.filepaths.save_version = 0
    model = Sculpt()
    body.sculpt(model)
    obj = model.finish(body.NAME, body.BUDGET)
    body.fit(obj)
    bpy.context.view_layer.update()
    print("Dimensions", list(obj.dimensions), flush=True)
    bake.unwrap(obj)
    from creature_surface import paint
    bake.final_material(obj, paint(folder, obj, surface))
    obj.active_material.name = body.NAME + "_skin"
    for img in bpy.data.images:
        if img.source == 'FILE':
            img.pack()
    bpy.ops.outliner.orphans_purge(do_recursive=True)
    bpy.ops.wm.save_as_mainfile(filepath=str(folder / (folder.name + "_model.blend")), compress=True)
