"""Studio lighting for the actual saved low meshes. Render from each render_review.py."""
import math
from pathlib import Path

import bpy
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[3]
OUT = ROOT / "build/dev/creatures"
OUT.mkdir(parents=True, exist_ok=True)


def load(name):
    file = Path(__file__).parent / ('chr_'+name) / ('chr_'+name+'_model.blend')
    with bpy.data.libraries.load(str(file)) as (src, dst):
        dst.objects = [name]
    ob = dst.objects[0]
    bpy.context.scene.collection.objects.link(ob)
    if name == 'scoriath':
        ob.active_material.node_tree.nodes["Principled BSDF"].inputs["Emission Strength"].default_value = 8
    return ob


def studio():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = 'CYCLES'
    scene.cycles.samples = 8
    scene.cycles.max_bounces = 3
    scene.cycles.use_denoising = True
    scene.world = bpy.data.worlds.new("Slate")
    scene.world.color = (.31,.325,.355)
    scene.view_settings.look = "AgX - Medium High Contrast"
    bpy.ops.mesh.primitive_plane_add(size=200)
    floor = bpy.context.object
    mat = bpy.data.materials.new('grey')
    mat.diffuse_color = (.26,.27,.29,1)
    floor.data.materials.append(mat)
    for pos,power,tint,size in [((-3,-4,5),400,(1,.89,.78),3),((2.5,-2,3),180,(.76,.86,1),2),
                               ((1,2.4,4),460,(.93,.94,1),2)]:
        bpy.ops.object.light_add(type='AREA', location=pos)
        lamp = bpy.context.object
        lamp.data.energy = power
        lamp.data.size = size
        lamp.data.color = tint
        lamp.rotation_euler = (Vector((0,0,1))-lamp.location).to_track_quat('-Z','Y').to_euler()
    bpy.ops.object.camera_add()
    scene.camera = bpy.context.object
    scene.camera.data.type = 'ORTHO'


def shot(label, target, direction, width, height, metres):
    scene = bpy.context.scene
    cam = scene.camera
    cam.location = Vector(target) + Vector(direction).normalized()*6
    cam.rotation_euler = (Vector(target)-cam.location).to_track_quat('-Z','Y').to_euler()
    cam.data.ortho_scale = metres * max(1,width/height)
    scene.render.resolution_x = width
    scene.render.resolution_y = height
    scene.render.filepath = str(OUT / (label+'.png'))
    bpy.ops.render.render(write_still=True)


def review(name):
    studio()
    load(name)
    imp = name == 'imp'
    if imp:
        shot('imp_face',(0,-.093,1.598),(.39,-1,.055),1000,1000,.51)
    else:
        shot('hellhound_face',(0,-.805,1.16),(-.83,-1,.13),1000,1000,.84)
    for tag,d in [('front',(0,-1,.048)), ('side',((-1 if imp else 1),0,.048)), ('back',(0,1,.048))]:
        center = (0,0,.9) if imp else (0,.13 if tag=='side' else 0,.75)
        shot(name+'_'+tag,center,d,690 if imp else (1670 if tag=='side' else 610),1120,2.05 if imp else 1.88)


def lineup():
    studio()
    for name,x,angle in [('scoriath',-1.6,15),('imp',.08,-12),('hellhound',1.69,-60)]:
        ob = load(name)
        ob.location.x = x
        ob.rotation_euler.z = math.radians(angle)
    shot('lineup',(.17,0,1.11),(0,-1,.105),2400,1120,2.74)
