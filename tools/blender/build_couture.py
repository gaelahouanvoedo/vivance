"""Atelier de couture virtuel (tools/blender/couture) : fabrique les vêtements de patrons.GARMENTS, étape par étape.

À exécuter dans Blender : blender -b --factory-startup --python tools/blender/build_couture.py -- <dossier> <étape> [options]
  étapes : mesures    -> mensurations de chaque corps (journal, mesures_<set>.json ; patrons dessinés ensuite par
                         python tools/couture/draw_patterns.py)
           pose       -> pièces posées autour du corps (images de contrôle)
           simulation -> tissu simulé (images de contrôle)
  options : set=m_adult (un seul corps), <vêtement> (chemise par défaut)
"""
import importlib
import json
import math
import os
import sys

import bpy
from mathutils import Vector

PROJECT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
sys.path.insert(0, os.path.join(PROJECT, "tools", "blender"))
import couture  # noqa: E402
from couture import assemblage, mesures, patrons, simulation  # noqa: E402

for _mod in (mesures, patrons, assemblage, simulation):
    importlib.reload(_mod)

OUT = os.path.join(PROJECT, "assets", "cas")
SETS = [f"{s}_{a}" for s in ("f", "m") for a in ("child", "teen", "young_adult", "adult", "elder")]


def load_body(set_id):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=os.path.join(OUT, set_id, "body.glb"))
    rig = next(o for o in bpy.context.scene.objects if o.type == "ARMATURE")
    body = next(o for o in bpy.context.scene.objects if o.type == "MESH" and o.vertex_groups)
    # Pose de repos (en A) : celle des mesures, de la couture et de l'export (l'import applique l'animation « Idle »).
    rig.animation_data_clear()
    rig.data.pose_position = "REST"
    bpy.context.view_layer.update()
    for o in bpy.context.scene.objects:
        if o.type == "MESH" and o is not body:
            o.hide_render = True
    return rig, body


def render(folder, name, center_z=1.15, scale=1.25):
    """Images de contrôle (Workbench, une couleur par objet) : face, trois quarts, profil."""
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.light = "STUDIO"
    scene.display.shading.color_type = "RANDOM"
    scene.display.shading.show_backface_culling = False
    scene.render.resolution_x, scene.render.resolution_y = 700, 900
    cam = scene.camera
    if cam is None:
        cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
        scene.collection.objects.link(cam)
        scene.camera = cam
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = scale
    for label, yaw in (("face", 0.0), ("34", 40.0), ("profil", 90.0)):
        a = math.radians(yaw)
        cam.location = Vector((math.sin(a) * 4, -math.cos(a) * 4, center_z))
        cam.rotation_euler = (Vector((0, 0, center_z)) - cam.location).to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = os.path.join(folder, f"{name}_{label}.png")
        bpy.ops.render.render(write_still=True)


def main():
    args = sys.argv[sys.argv.index("--") + 1:]
    folder, step = args[0], args[1]
    options = args[2:]
    sets = [o[4:] for o in options if o.startswith("set=")] or SETS
    garment = next((o for o in options if o in patrons.GARMENTS), "chemise")
    log = open(os.path.join(folder, f"couture_{step}.txt"), "w", encoding="utf-8")
    for set_id in sets:
        rig, body = load_body(set_id)
        m, marks = mesures.measure(body, rig)
        if step == "mesures":
            log.write(f"{set_id} : {mesures.describe(m)}\n")
            json.dump(m, open(os.path.join(folder, f"mesures_{set_id}.json"), "w"), indent=1)
            continue
        pieces, seams = patrons.GARMENTS[garment](m)
        obj, sewing = assemblage.build(pieces, seams, m, marks, body, garment)
        log.write(f"{set_id} : {garment} posé ({len(obj.data.vertices)} sommets, {sewing} points de couture)\n")
        log.flush()
        if step == "simulation":
            import time
            t0 = time.time()
            simulation.run(obj, body, report=lambda msg: log.write(msg + chr(10)))
            log.write(f"  simulé en {time.time() - t0:.0f} s, {len(obj.data.vertices)} sommets" + chr(10))
            log.flush()
            render(folder, f"simulation_{garment}_{set_id}", center_z=m["neck_z"] - 0.35 * m["scale"],
                   scale=1.25 * m["scale"])
        if step == "pose":
            render(folder, f"pose_{garment}_{set_id}", center_z=m["neck_z"] - 0.35 * m["scale"],
                   scale=1.25 * m["scale"])
    log.close()


if __name__ == "__main__":
    try:
        main()
    except Exception:
        import traceback
        args = sys.argv[sys.argv.index("--") + 1:]
        with open(os.path.join(args[0], "couture_erreur.txt"), "w", encoding="utf-8") as f:
            f.write(traceback.format_exc())
        raise
