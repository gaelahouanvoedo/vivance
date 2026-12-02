"""Vignettes du créateur pour les coiffures générées (tools/blender/build_hair.py) : la coiffure SEULE (sans tête ni
visage), comme les vignettes des coiffures de la communauté, vue de trois quarts, fond transparent.

    blender -b --factory-startup --python tools/blender/render_hair_thumbs.py [-- <coiffure> ...]
    -> assets/cas/thumbs/hair_<coiffure>.png (256 x 256)
"""
import math
import os
import sys

import bpy
from mathutils import Vector

PROJECT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
SOURCE_SET = "m_young_adult"   # le jeu de corps dont on montre la coiffure (toutes les tailles ont la même allure)
STYLES = ["afro_naturel", "court_naturel"]
SIZE = 256


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    for engine in ("BLENDER_EEVEE_NEXT", "BLENDER_EEVEE"):
        try:
            scene.render.engine = engine
            break
        except TypeError:
            continue
    scene.render.film_transparent = True
    scene.render.resolution_x = SIZE * 2
    scene.render.resolution_y = SIZE * 2
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    world = bpy.data.worlds.new("Monde")
    world.use_nodes = True
    bg = next(n for n in world.node_tree.nodes if n.type == "BACKGROUND")
    bg.inputs[0].default_value = (0.9, 0.9, 0.92, 1.0)
    bg.inputs[1].default_value = 0.9
    scene.world = world
    return scene


def render(style, scene):
    path = os.path.join(PROJECT, "assets", "cas", SOURCE_SET, f"hair_{style}.glb")
    bpy.ops.import_scene.gltf(filepath=path)
    # La coiffure seule : les autres maillages du fichier (forme d'affichage des os de l'armature) ne sont ni cadrés
    # ni rendus.
    meshes = [o for o in scene.objects if o.type == "MESH" and o.name.startswith("hair")]
    for o in scene.objects:
        if o.type == "MESH" and o not in meshes:
            o.hide_render = True
    # Boîte de la coiffure (pose de repos) : la caméra la cadre de trois quarts, un peu au-dessus.
    corners = [o.matrix_world @ Vector(c) for o in meshes for c in o.bound_box]
    lo = Vector((min(c.x for c in corners), min(c.y for c in corners), min(c.z for c in corners)))
    hi = Vector((max(c.x for c in corners), max(c.y for c in corners), max(c.z for c in corners)))
    center = (lo + hi) / 2
    radius = (hi - lo).length / 2
    cam_data = bpy.data.cameras.new("Camera")
    cam_data.lens = 85
    cam = bpy.data.objects.new("Camera", cam_data)
    scene.collection.objects.link(cam)
    direction = Vector((math.sin(math.radians(-30)), -math.cos(math.radians(-30)), 0.35)).normalized()
    cam.location = center + direction * radius * 5.2
    cam.rotation_euler = (center - cam.location).to_track_quat("-Z", "Y").to_euler()
    scene.camera = cam
    for name, energy, rot in (("Cle", 3.5, (math.radians(55), 0, math.radians(-40))),
                              ("Contre", 1.5, (math.radians(60), 0, math.radians(150)))):
        light = bpy.data.objects.new(name, bpy.data.lights.new(name, "SUN"))
        light.data.energy = energy
        light.rotation_euler = rot
        scene.collection.objects.link(light)
    out = os.path.join(PROJECT, "assets", "cas", "thumbs", f"hair_{style}.png")
    scene.render.filepath = out
    bpy.ops.render.render(write_still=True)
    return out


def main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    for style in args or STYLES:
        scene = reset()
        out = render(style, scene)
        # Mise à la taille des vignettes (rendu en double pour un bord net).
        img = bpy.data.images.load(out)
        img.scale(SIZE, SIZE)
        img.save()
        print("[vignette]", out)


if __name__ == "__main__":
    main()