"""Voitures réalistes (tools/blender/city/voitures.py) -> assets/city/vehicules/<nom>.glb.

    blender -b --factory-startup --python tools/blender/build_voitures.py [-- nom1 nom2 ...]

Sans nom : toutes les voitures de voitures.MODELS (taxi, Tukki Confort et Van, trafic, voitures à acheter).
"""
import importlib
import os
import sys

import bpy

TOOLS = os.path.dirname(os.path.abspath(__file__))
if TOOLS not in sys.path:
    sys.path.insert(0, TOOLS)

from city import common  # noqa: E402
from city import voitures  # noqa: E402

importlib.reload(voitures)
voitures.register()


def export(objects, path):
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    os.makedirs(os.path.dirname(path), exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_yup=True,
                              export_apply=True, export_animations=False, export_skins=False, export_morph=False)
    print("[voitures] exporté :", path)


def main(names):
    coll = bpy.data.collections.new("Voitures")
    bpy.context.scene.collection.children.link(coll)
    for name in names:
        spec, paint, taxi = voitures.MODELS[name]
        objs = voitures.build(coll, name, spec, paint, taxi)
        export(objs, os.path.join(common.OUT, "vehicules", name + ".glb"))
        for obj in objs:
            obj.hide_set(True)


args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
main(args or list(voitures.MODELS))
