"""Aperçu d'un coin de la ville exportée (assets/city/*.glb) : importe les fichiers donnés et rend une vue de 3/4 en
hauteur autour d'un point du jeu.

    blender -b --factory-startup --python tools/blender/preview_ville.py -- <sortie.png> <x> <z> <distance> <azimut>
        routes rue eclairage verdure ...
"""
import math
import os
import sys

import bpy
from mathutils import Vector

args = sys.argv[sys.argv.index("--") + 1:]
out, gx, gz, dist, az = args[0], float(args[1]), float(args[2]), float(args[3]), float(args[4])
names = args[5:]
root = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "assets", "city")
bpy.ops.wm.read_factory_settings(use_empty=True)
for n in names:
    bpy.ops.import_scene.gltf(filepath=os.path.join(root, n + ".glb"))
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
sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
sun.data.energy = 4.0
sun.rotation_euler = (math.radians(40), math.radians(15), math.radians(30))
scene.collection.objects.link(sun)
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
cam.data.lens = 35
cam.data.clip_end = 2000
scene.collection.objects.link(cam)
scene.camera = cam
center = Vector((gx, -gz, 0.5))                      # repère du jeu (x, z) -> Blender (x, -z)
a = math.radians(az)
cam.location = center + Vector((math.cos(a) * dist, math.sin(a) * dist, dist * 0.55))
cam.rotation_euler = (center - cam.location).to_track_quat("-Z", "Y").to_euler()
scene.render.filepath = out
bpy.ops.render.render(write_still=True)
