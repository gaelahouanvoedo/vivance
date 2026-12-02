"""Portes et fenêtres de Life Afri : un modèle 3D par entrée <Opening> du catalogue, exporté pour le moteur.

À exécuter DANS Blender : onglet Scripting > Ouvrir ce fichier > Exécuter le script (▶).
Lit data/tuning/build_catalog.xml et écrit assets/openings/<id>.glb (cadre, vitres, volets) et, pour les portes,
assets/openings/<id>_battant.glb (le battant, origine sur la charnière). Recettes : tools/blender/city/ouvertures.py.
"""
import importlib
import os
import sys
import xml.etree.ElementTree as ET

import bpy

TOOLS = r"c:\Users\GaelAHOUANVOEDO\Desktop\Github\sims-africa\tools\blender"
if TOOLS not in sys.path:
    sys.path.insert(0, TOOLS)
for _name in ("common", "arbres", "verdure", "eclairage", "vehicules", "mobilier", "ouvertures"):
    importlib.reload(importlib.import_module("city." + _name))

from city import common, ouvertures  # noqa: E402

CATALOG = os.path.join(common.PROJECT, "data", "tuning", "build_catalog.xml")
OUT = os.path.join(common.PROJECT, "assets", "openings")


def collection(name):
    coll = bpy.data.collections.get(name)
    if coll is None:
        coll = bpy.data.collections.new(name)
        bpy.context.scene.collection.children.link(coll)
    for obj in list(coll.objects):
        data = obj.data
        bpy.data.objects.remove(obj, do_unlink=True)
        if data is not None and data.users == 0 and bpy.data.meshes.get(data.name) == data:
            bpy.data.meshes.remove(data)
    return coll


def export(obj, path):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    saved = obj.location.copy()
    obj.location = (0.0, 0.0, 0.0)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_yup=True,
                              export_apply=True, export_animations=False, export_skins=False, export_morph=False)
    obj.location = saved


def main():
    os.makedirs(OUT, exist_ok=True)
    coll = collection("LifeAfri_Ouvertures")
    x = 0.0
    done = []
    for item in ET.parse(CATALOG).getroot().iter("Opening"):
        oid, kind, color = item.get("id"), item.get("kind"), item.get("color", "#F8F6F2")
        b = common.MeshBuilder("Ouverture_" + oid)
        if kind == "door":
            ouvertures.door_frame(b, color)
        else:
            ouvertures.window(b, oid, color)
        obj = b.finish(coll)
        obj.location = (x, 0.0, 0.0)
        export(obj, os.path.join(OUT, oid + ".glb"))
        if kind == "door":
            leaf = common.MeshBuilder("Battant_" + oid)
            ouvertures.door_leaf(leaf, oid, color)
            leaf_obj = leaf.finish(coll)
            leaf_obj.location = (x - 0.42, 0.0, 0.0)
            export(leaf_obj, os.path.join(OUT, oid + "_battant.glb"))
        x += 1.6
        done.append(oid)
    print(f"[Life Afri] portes et fenêtres : {len(done)} modèles exportés dans {OUT}")


if __name__ == "__main__":
    main()
