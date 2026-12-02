"""Photos des voitures de l'appli Tukki (une par gamme de data/tuning/transport.xml), rendues depuis les modèles du jeu
(assets/city/vehicules/<vehicle>.glb), vue de trois quarts avant, fond transparent :

    blender -b --factory-startup --python tools/blender/render_tukki_cars.py

Sortie : assets/ui/apps/tukki_<gamme>.png (posées sur les cartes des gammes).
"""
import math
import os
import xml.etree.ElementTree as ET

import bpy
from mathutils import Vector

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))


def setup():
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj)
    scene = bpy.context.scene
    try:
        scene.render.engine = "BLENDER_EEVEE_NEXT"
    except TypeError:
        scene.render.engine = "BLENDER_EEVEE"
    scene.render.film_transparent = True
    scene.render.resolution_x, scene.render.resolution_y = 520, 300
    scene.view_settings.view_transform = "Standard"
    world = bpy.data.worlds.new("ciel")
    scene.world = world
    world.use_nodes = True
    bg = next(n for n in world.node_tree.nodes if n.type == "BACKGROUND")
    bg.inputs[0].default_value = (0.85, 0.88, 0.92, 1.0)
    bg.inputs[1].default_value = 0.9
    for rot, energy in (((math.radians(50), 0, math.radians(35)), 3.2), ((math.radians(70), 0, math.radians(-140)), 1.0)):
        sun = bpy.data.objects.new("soleil", bpy.data.lights.new("soleil", "SUN"))
        sun.data.energy = energy
        sun.rotation_euler = rot
        scene.collection.objects.link(sun)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    cam.data.lens = 70
    scene.collection.objects.link(cam)
    scene.camera = cam
    return scene, cam


def shoot(scene, cam, model, out):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=model)
    objs = [o for o in bpy.data.objects if o not in before and o.type == "MESH"]
    for mat in {s.material for o in objs for s in o.material_slots if s.material}:
        bsdf = next((n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED"), None)
        if bsdf and "carrosserie" in mat.name:     # vernis : brillant comme dans le jeu
            bsdf.inputs["Roughness"].default_value = 0.25
            bsdf.inputs["Metallic"].default_value = 0.3
    pts = [o.matrix_world @ Vector(c) for o in objs for c in o.bound_box]
    lo = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    hi = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    mid = (lo + hi) / 2
    length = max(hi.x - lo.x, hi.y - lo.y)
    cam.location = mid + Vector((-1.0, 0.72, 0.38)).normalized() * length * 3.0
    cam.rotation_euler = (mid - cam.location).to_track_quat("-Z", "Y").to_euler()
    scene.render.filepath = out
    bpy.ops.render.render(write_still=True)
    for o in [o for o in bpy.data.objects if o not in before]:
        bpy.data.objects.remove(o)
    print("[tukki] photo :", out)


def main():
    scene, cam = setup()
    tree = ET.parse(os.path.join(ROOT, "data", "tuning", "transport.xml"))
    for c in tree.getroot().iter("Class"):
        model = os.path.join(ROOT, "assets", "city", "vehicules", c.get("vehicle") + ".glb")
        shoot(scene, cam, model, os.path.join(ROOT, "assets", "ui", "apps", "tukki_" + c.get("id") + ".png"))


main()
