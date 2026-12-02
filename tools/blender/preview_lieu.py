"""Aperçu d'un lieu (ou d'un objet, d'un véhicule) exporté : importe <lieu>*.glb, rend 4 vues de 3/4 en hauteur (une par côté).
blender -b --factory-startup --python preview_lieu.py -- <dossier assets/city/lieux> <lieu> <sortie_prefixe>"""
import glob
import math
import os
import sys

import bpy
from mathutils import Vector

folder, lot, out = sys.argv[sys.argv.index("--") + 1:][:3]
bpy.ops.wm.read_factory_settings(use_empty=True)
for path in sorted(glob.glob(os.path.join(folder, lot + "*.glb"))):
    bpy.ops.import_scene.gltf(filepath=path)
for m in bpy.data.materials:                          # verre : transparent dans l'aperçu
    if m.node_tree and ("vitre" in m.name.lower()):
        bsdf = next((n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED"), None)
        if bsdf:
            bsdf.inputs["Alpha"].default_value = min(bsdf.inputs["Alpha"].default_value, 0.6)
            m.blend_method = "BLEND" if hasattr(m, "blend_method") else None
objs = [o for o in bpy.context.scene.objects if o.type == "MESH"]
lo = Vector((min(min((o.matrix_world @ Vector(c)).x for c in o.bound_box) for o in objs),
             min(min((o.matrix_world @ Vector(c)).y for c in o.bound_box) for o in objs), 0))
hi = Vector((max(max((o.matrix_world @ Vector(c)).x for c in o.bound_box) for o in objs),
             max(max((o.matrix_world @ Vector(c)).y for c in o.bound_box) for o in objs),
             max(max((o.matrix_world @ Vector(c)).z for c in o.bound_box) for o in objs)))
center = (lo + hi) / 2
center.z = min(2.5, hi.z * 0.45)
radius = max(hi.x - lo.x, hi.y - lo.y, hi.z * 1.5) * (1.05 if hi.z > 4.0 else 1.25)
scene = bpy.context.scene
try:
    scene.render.engine = "BLENDER_EEVEE_NEXT"
except TypeError:
    scene.render.engine = "BLENDER_EEVEE"
scene.render.resolution_x, scene.render.resolution_y = 1400, 900
world = bpy.data.worlds.new("w")
scene.world = world
world.use_nodes = True
bg = next(n for n in world.node_tree.nodes if n.type == "BACKGROUND")
bg.inputs[0].default_value = (0.75, 0.85, 1.0, 1)
bg.inputs[1].default_value = 1.0
sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
sun.data.energy = 4.0
sun.rotation_euler = (math.radians(40), math.radians(15), math.radians(30))
scene.collection.objects.link(sun)
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
cam.data.lens = 38
scene.collection.objects.link(cam)
scene.camera = cam
views = [int(x) for x in (sys.argv[sys.argv.index("--") + 4:] or ["0", "90", "180", "270"])]
zoom = 1.0
for k, az in enumerate(views):
    a = math.radians(az + 25)
    cam.location = center + Vector((math.cos(a) * radius, math.sin(a) * radius, radius * 0.42))
    d = center - cam.location
    cam.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
    scene.render.filepath = f"{out}_{k}.png"
    bpy.ops.render.render(write_still=True)
