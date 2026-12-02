"""Mobilier des maisons de Life Afri : un modèle 3D par meuble du catalogue, exporté en glTF pour le moteur.

À exécuter DANS Blender : onglet Scripting > Ouvrir ce fichier > Exécuter le script (▶).
Lit data/tuning/build_catalog.xml (identifiants, emprises, couleurs) et écrit assets/furniture/<id>.glb.
Ajouter un meuble : une ligne <Furniture> dans le catalogue + sa recette dans tools/blender/city/mobilier.py.
Dans Blender, les meubles sont rangés en ligne dans la collection LifeAfri_Mobilier pour les comparer.
"""
import importlib
import os
import sys
import xml.etree.ElementTree as ET

import bpy

TOOLS = r"c:\Users\GaelAHOUANVOEDO\Desktop\Github\sims-africa\tools\blender"
if TOOLS not in sys.path:
    sys.path.insert(0, TOOLS)
for _name in ("common", "arbres", "verdure", "eclairage", "vehicules", "mobilier"):
    importlib.reload(importlib.import_module("city." + _name))

from city import common, mobilier  # noqa: E402

CATALOG = os.path.join(common.PROJECT, "data", "tuning", "build_catalog.xml")
OUT = os.path.join(common.PROJECT, "assets", "furniture")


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
    obj.location = (0.0, 0.0, 0.0)  # le fichier garde l'origine du meuble au centre de son emprise
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_yup=True,
                              export_apply=True, export_animations=False, export_skins=False, export_morph=False)
    obj.location = saved


def main():
    os.makedirs(OUT, exist_ok=True)
    coll = collection("LifeAfri_Mobilier")
    x = 0.0
    done, missing = [], []
    for item in ET.parse(CATALOG).getroot().iter("Furniture"):
        fid = item.get("id")
        recipe = mobilier.RECIPES.get(fid)
        if recipe is None:
            missing.append(fid)
            continue
        w, d = float(item.get("w", 1)), float(item.get("d", 1))
        b = common.MeshBuilder("Meuble_" + fid)
        recipe(b, w, d, mobilier.col(item.get("color", "#B7A0D9"), mobilier.ROLE.get(fid, "peint")))
        obj = b.finish(coll)
        obj.location = (x + w / 2, 0.0, 0.0)
        export(obj, os.path.join(OUT, fid + ".glb"))
        x += w + 0.6
        done.append(fid)
    print(f"[Life Afri] mobilier : {len(done)} meubles exportés dans {OUT}")
    if missing:
        print("[Life Afri] sans recette (volume simple dans le jeu) :", ", ".join(missing))


if __name__ == "__main__":
    main()
