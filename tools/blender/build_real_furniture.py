"""Meubles du catalogue tirés de vrais modèles (Poly Haven, CC0) au lieu des volumes assemblés par code.

  blender -b --factory-startup --python tools/blender/build_real_furniture.py -- [dossier de sortie] [aperçus] [ids...]

Pour chaque meuble de FURNITURE : import du modèle téléchargé par tools/library/fetch_polyhaven.py, réunion en un seul
objet « Meuble_<id> » (matériaux et textures gardés), rotation pour que la face avant regarde vers l'avant du jeu
(-Y dans Blender = +Z dans le jeu ; le dos du meuble contre le fond de son emprise), mise à l'échelle seulement s'il
dépasse son emprise du catalogue (build_catalog.xml w × d, marge de 4 cm ; sinon sa taille réelle), sol à zéro, puis
export .glb (textures intégrées). Sortie par défaut : assets/furniture/<id>.glb (remplace le meuble assemblé par code).
« aperçus » : un dossier où rendre une vue de face et une vue de 3/4 de chaque meuble (vérification).
"""
import math
import os
import sys
import xml.etree.ElementTree as ET

import bpy
from mathutils import Matrix, Vector

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
LIBRARY = os.path.join(ROOT, "assets", "source", "library", "polyhaven")
CATALOG = os.path.join(ROOT, "data", "tuning", "build_catalog.xml")

# id du catalogue -> (modèle Poly Haven, rotation en degrés autour de la verticale pour mettre sa face avant vers -Y,
# options). Options : « center » : centré dans sa case (chaises et tables basses : on s'assoit au milieu, comme les
# anciens modèles) au lieu du dos contre le fond ; « height » : hauteur imposée (échelle uniforme ; la cuisinière : plaques
# à la hauteur où le jeu pose la poêle, LiveMode kPot 0,92 m).
# Le meuble télé (modern_wooden_cabinet) attend : l'ancien modèle porte aussi le téléviseur, qui affiche les émissions.
FURNITURE = {
    "armchair": ("modern_arm_chair_01", 0.0, {}),
    "coffee_table": ("modern_coffee_table_01", 90.0, {"center": True}),
    "stove": ("electric_stove", 0.0, {"height": 0.92}),
    "nightstand": ("side_table_01", 0.0, {}),
    "dresser": ("vintage_wooden_drawer_01", 0.0, {}),
    "chair": ("dining_chair_02", 0.0, {"center": True}),
}
MARGIN = 0.04


def footprint(fid):
    for f in ET.parse(CATALOG).getroot().iter("Furniture"):
        if f.get("id") == fid:
            return float(f.get("w", "1")), float(f.get("d", "1"))
    raise KeyError(fid)


def clear():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def build(fid, out_dir):
    asset, yaw, options = FURNITURE[fid]
    clear()
    folder = os.path.join(LIBRARY, asset)
    gltf = next(os.path.join(folder, f) for f in os.listdir(folder) if f.endswith(".gltf"))
    bpy.ops.import_scene.gltf(filepath=gltf)
    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    # Transformations appliquées (parents compris), puis un seul objet.
    for o in meshes:
        o.data = o.data.copy()
        o.data.transform(o.matrix_world)
        o.parent = None
        o.matrix_world = Matrix.Identity(4)
    for o in [o for o in bpy.context.scene.objects if o.type != "MESH"]:
        bpy.data.objects.remove(o, do_unlink=True)
    bpy.ops.object.select_all(action="DESELECT")
    for o in meshes:
        o.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    if len(meshes) > 1:
        bpy.ops.object.join()
    obj = bpy.context.view_layer.objects.active
    obj.name = obj.data.name = "Meuble_" + fid
    me = obj.data
    me.transform(Matrix.Rotation(math.radians(yaw), 4, "Z"))
    lo = Vector((min(v.co[i] for v in me.vertices) for i in range(3)))
    hi = Vector((max(v.co[i] for v in me.vertices) for i in range(3)))
    size = hi - lo
    w, d = footprint(fid)
    scale = options["height"] / size.z if "height" in options else 1.0
    scale = min(scale, (w - 2 * MARGIN) / size.x, (d - 2 * MARGIN) / size.y)
    if options.get("center"):  # centré dans sa case, sol à zéro
        me.transform(Matrix.Translation(Vector((-(lo.x + hi.x) / 2, -(lo.y + hi.y) / 2, -lo.z))))
        me.transform(Matrix.Scale(scale, 4))
    else:  # centré en X, dos contre le fond de l'emprise (+Y dans Blender), sol à zéro
        me.transform(Matrix.Translation(Vector((-(lo.x + hi.x) / 2, -hi.y, -lo.z))))
        me.transform(Matrix.Scale(scale, 4))
        me.transform(Matrix.Translation(Vector((0.0, d / 2 - MARGIN, 0.0))))
    me.update()
    final = Vector((size.x * scale, size.y * scale, size.z * scale))
    print(f"[meuble] {fid} <- {asset} : {final.x:.2f} × {final.y:.2f} × {final.z:.2f} m (échelle {scale:.2f})")
    # Le moteur ne lit que la couleur : on retire les cartes de relief, rugosité et occlusion (poids inutile).
    for mat in obj.data.materials:
        if not mat or not mat.node_tree:
            continue
        bsdf = next((n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED"), None)
        keep = set()
        if bsdf:
            for link in bsdf.inputs["Base Color"].links:
                keep.add(link.from_node)
        for n in [n for n in mat.node_tree.nodes if n.type == "TEX_IMAGE" and n not in keep]:
            mat.node_tree.nodes.remove(n)
    os.makedirs(out_dir, exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=os.path.join(out_dir, fid + ".glb"), export_format="GLB", use_selection=True,
                              export_yup=True, export_apply=True)
    return obj


def preview(obj, fid, folder):
    os.makedirs(folder, exist_ok=True)
    scene = bpy.context.scene
    try:
        scene.render.engine = "BLENDER_WORKBENCH"
    except TypeError:
        pass
    scene.display.shading.light = "STUDIO"
    scene.display.shading.color_type = "TEXTURE"
    scene.render.resolution_x = scene.render.resolution_y = 360
    world = bpy.data.worlds.new("w")
    scene.world = world
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    scene.collection.objects.link(cam)
    scene.camera = cam
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = 2.4
    center = Vector((0.0, 0.0, 0.5))
    for name, direction in (("face", Vector((0.0, -1.0, 0.15))), ("trois_quarts", Vector((-0.8, -1.0, 0.7)))):
        cam.location = center + direction.normalized() * 6.0
        cam.rotation_euler = (center - cam.location).to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = os.path.join(folder, f"{fid}_{name}.png")
        bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    out_dir = args[0] if args and args[0] != "-" else os.path.join(ROOT, "assets", "furniture")
    previews = args[1] if len(args) > 1 and args[1] != "-" else None
    ids = args[2:] or list(FURNITURE)
    for fid in ids:
        o = build(fid, out_dir)
        if previews:
            preview(o, fid, previews)
