"""Maillots de bain du jeu (tenues de circonstance « swim », mises par le mode vie pour nager).

À exécuter dans Blender : blender -b --factory-startup --python tools/blender/build_swimwear.py [-- <dossier des aperçus>]
(build_cas_assets.py l'appelle aussi à la fin : les maillots suivent toujours les corps).

Pour chaque jeu de corps (assets/cas/<set>/body.glb, sauf les bébés), le maillot est découpé dans le corps lui-même :
les faces de la zone couverte (choisies d'après les os qui les animent et leur hauteur), légèrement décollées de la
peau. Il garde ainsi le squelette, les poids, les formes (corpulence, musculature, visage) et l'animation du corps :
il colle à toutes les morphologies et suit chaque mouvement (nage comprise).
  - femmes et filles : maillot une pièce (assets/cas/<set>/outfit_swimsuit_onepiece.glb) ;
  - hommes et garçons : short de bain (assets/cas/<set>/bottom_swim_trunks.glb), torse nu.
Sommets du corps cachés sous le maillot : assets/cas/hide/<cat>_<nom>.json ; catalogue : data/tuning/cas_catalog.xml
(catégorie outfit / bottom, attribut occasion="swim" : hors de la garde-robe du créateur).
"""
import json
import os
import sys
import xml.etree.ElementTree as ET

import bmesh
import bpy
import numpy as np
from mathutils import Vector

PROJECT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(PROJECT, "assets", "cas")
CATALOG = os.path.join(PROJECT, "data", "tuning", "cas_catalog.xml")
AGES = ["child", "teen", "young_adult", "adult", "elder"]          # pas de bébé à la piscine
PIECES = {
    "F": ("outfit", "swimsuit_onepiece", "Maillot une pièce", (0.12, 0.55, 0.60)),   # turquoise profond
    "M": ("bottom", "swim_trunks", "Short de bain", (0.11, 0.20, 0.38)),             # bleu marine
}
OFFSET = 0.0045  # décollé de la peau (m)
# Ourlets nets (sous-vêtements) : fonction (corps, armature, sexe) -> liste de (hauteur z en mètres, garder dessous)
# appliquée après la sélection des faces : la pièce est tranchée par ces plans horizontaux (taille, cuisses) au lieu
# de garder un bord qui suit les triangles du corps (bord en escalier). None : pas de tranche.
CUTS = None


def clear():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def dominant_groups(obj):
    """Pour chaque sommet : nom de l'os qui l'anime le plus, et son poids."""
    names = {g.index: g.name.lower() for g in obj.vertex_groups}
    out = []
    for v in obj.data.vertices:
        best, weight = "", 0.0
        for g in v.groups:
            if g.weight > weight:
                best, weight = names.get(g.group, ""), g.weight
        out.append((best, weight))
    return out


def bone_z(rig, *keys):
    for b in rig.data.bones:
        n = b.name.lower()
        if all(k in n for k in keys):
            return (rig.matrix_world @ b.head_local).z
    return None


def select_region(body, rig, sex):
    """Sommets couverts par le maillot (repère du corps au repos, Z vers le haut après import)."""
    dom = dominant_groups(body)
    world = body.matrix_world
    zs = np.array([(world @ v.co).z for v in body.data.vertices])
    hip = bone_z(rig, "thigh", "l") or bone_z(rig, "thigh")
    pelvis = bone_z(rig, "pelvis")
    arm = bone_z(rig, "upperarm", "l") or bone_z(rig, "upperarm")
    neck = bone_z(rig, "neck")
    height = max(zs) - min(zs)
    s = height / 1.75
    keep = np.zeros(len(zs), dtype=bool)
    for i, (bone, _w) in enumerate(dom):
        z = zs[i]
        torso = "pelvis" in bone or "spine" in bone or "breast" in bone
        thigh = "thigh" in bone
        if sex == "M":
            # Short de bain : de la taille (un peu au-dessus des hanches) jusqu'à mi-cuisse.
            top = pelvis + 0.07 * s
            if (torso and z <= top) or (thigh and z >= hip - 0.2 * s):
                keep[i] = z <= top
        else:
            # Une pièce : échancrure haute aux jambes, jusque sous les aisselles (bandeau, sans bretelles).
            top = arm - 0.07 * s if arm else neck - 0.2 * s
            if (torso and z <= top) or (thigh and z >= hip - 0.05 * s):
                keep[i] = z <= top
    return keep


def build_piece(set_id, sex, preview_dir=None):
    path = os.path.join(OUT, set_id, "body.glb")
    if not os.path.exists(path):
        print(f"[maillots] {set_id} : pas de corps ({path})")
        return None
    clear()
    bpy.ops.import_scene.gltf(filepath=path)
    rig = next(o for o in bpy.context.scene.objects if o.type == "ARMATURE")
    body = next(o for o in bpy.context.scene.objects if o.type == "MESH")
    cat, name, _label, color = PIECES[sex]
    keep = select_region(body, rig, sex)
    # Copie du corps, puis on ne garde que les faces entièrement dans la zone (formes et poids conservés).
    piece = body.copy()
    piece.data = body.data.copy()
    piece.name = f"{cat}_{name}"
    bpy.context.scene.collection.objects.link(piece)
    bm = bmesh.new()
    bm.from_mesh(piece.data)
    bm.verts.ensure_lookup_table()
    drop = [f for f in bm.faces if not all(keep[v.index] for v in f.verts)]
    bmesh.ops.delete(bm, geom=drop, context="FACES_ONLY")
    loose = [v for v in bm.verts if not v.link_faces]
    bmesh.ops.delete(bm, geom=loose, context="VERTS")
    if CUTS:
        # Tranches horizontales (repère de l'objet) : un ourlet droit à la taille et aux cuisses. Les nouveaux sommets
        # reprennent les poids, les formes et les attributs de l'arête coupée (interpolés par bmesh).
        to_local = piece.matrix_world.inverted()
        for z, keep_below in CUTS(body, rig, sex):
            origin = to_local @ Vector((0.0, 0.0, z))
            normal = (to_local.to_3x3() @ Vector((0.0, 0.0, 1.0))).normalized()
            geom = bm.verts[:] + bm.edges[:] + bm.faces[:]
            bmesh.ops.bisect_plane(bm, geom=geom, plane_co=origin, plane_no=normal,
                                   clear_outer=keep_below, clear_inner=not keep_below)
        loose = [v for v in bm.verts if not v.link_faces]
        bmesh.ops.delete(bm, geom=loose, context="VERTS")
    bm.to_mesh(piece.data)
    bm.free()
    piece.data.update()
    # Décollé de la peau le long des normales, pour la forme de base et chacune des formes (même déplacement).
    normals = [Vector(v.normal) for v in piece.data.vertices]
    if piece.data.shape_keys:
        for key in piece.data.shape_keys.key_blocks:
            for i, d in enumerate(key.data):
                d.co = d.co + normals[i] * OFFSET
    else:
        for i, v in enumerate(piece.data.vertices):
            v.co = v.co + normals[i] * OFFSET
    # Sommets du corps cachés : ceux de l'intérieur de la zone (pas le bord, pour ne jamais laisser de jour).
    tags = piece.data.attributes.get("_BODYVERT")
    hidden = []
    if tags:
        bm = bmesh.new()
        bm.from_mesh(piece.data)
        border = {v.index for e in bm.edges if len(e.link_faces) < 2 for v in e.verts}
        bm.free()
        values = np.empty(len(piece.data.vertices), dtype=np.float32)
        tags.data.foreach_get("value", values)
        hidden = sorted({int(round(values[i])) for i in range(len(values)) if i not in border})
        piece.data.attributes.remove(tags)
    # Matière : une couleur unie (petite texture, comme les autres vêtements).
    image = bpy.data.images.new(f"{name}_couleur", 8, 8)
    image.pixels = [c for _ in range(64) for c in (*color, 1.0)]
    image.file_format = "PNG"
    mat = bpy.data.materials.new(f"{name}_matiere")
    mat.use_nodes = True
    bsdf = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    tex = mat.node_tree.nodes.new("ShaderNodeTexImage")
    tex.image = image
    mat.node_tree.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 0.45
    mat.diffuse_color = (*color, 1.0)  # aperçus (Workbench)
    piece.data.materials.clear()
    piece.data.materials.append(mat)
    # Export : le squelette et le maillot (formes, poids, animation du corps).
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    piece.select_set(True)
    bpy.context.view_layer.objects.active = rig
    out = os.path.join(OUT, set_id, f"{cat}_{name}.glb")
    bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", use_selection=True, export_apply=False,
                              export_animations=True, export_skins=True, export_morph=True, export_morph_normal=False,
                              export_attributes=False, export_yup=True, export_image_format="JPEG")
    print(f"[maillots] {set_id} : {name} ({len(piece.data.vertices)} sommets, {len(hidden)} cachés sur le corps)")
    if preview_dir:
        body.hide_render = False
        scene = bpy.context.scene
        scene.render.engine = "BLENDER_WORKBENCH"
        scene.display.shading.color_type = "MATERIAL"
        cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
        scene.collection.objects.link(cam)
        scene.camera = cam
        cam.location = (0.0, -3.4, 1.0)
        cam.rotation_euler = (Vector((0.0, 0.0, 0.95)) - cam.location).to_track_quat("-Z", "Y").to_euler()
        scene.render.resolution_x, scene.render.resolution_y = 600, 800
        scene.render.filepath = os.path.join(preview_dir, f"{set_id}.png")
        bpy.ops.render.render(write_still=True)
    return cat, name, hidden


def update_catalog(done):
    """Ajoute (ou met à jour) les maillots au catalogue du créateur, marqués occasion="swim"."""
    tree = ET.parse(CATALOG)
    root = tree.getroot()
    for (cat, name), (sexes, ages) in done.items():
        node = next((c for c in root.findall("Category") if c.get("id") == cat), None)
        if node is None:
            node = ET.SubElement(root, "Category", id=cat)
        item = next((i for i in node.findall("Item") if i.get("id") == name), None)
        if item is None:
            item = ET.SubElement(node, "Item", id=name)
        label = next(p[2] for p in PIECES.values() if p[1] == name)
        item.set("label", label)
        item.set("sex", "".join(sorted(sexes)))
        item.set("ages", " ".join(a for a in AGES if a in ages))
        item.set("thumb", f"cas/thumbs/{cat}_{name}.png")
        item.set("occasion", "swim")
    ET.indent(root)
    tree.write(CATALOG, encoding="utf-8", xml_declaration=True)


def main():
    preview = sys.argv[sys.argv.index("--") + 1] if "--" in sys.argv and len(sys.argv) > sys.argv.index("--") + 1 else None
    if preview:
        os.makedirs(preview, exist_ok=True)
    done = {}
    hides = {}
    for sex in ("F", "M"):
        for age in AGES:
            result = build_piece(f"{sex.lower()}_{age}", sex, preview)
            if not result:
                continue
            cat, name, hidden = result
            sexes, ages = done.setdefault((cat, name), (set(), set()))
            sexes.add(sex)
            ages.add(age)
            # Même maillage de base pour toutes les morphologies : on ne cache que ce que tous les âges couvrent.
            hides[(cat, name)] = set(hidden) if (cat, name) not in hides else hides[(cat, name)] & set(hidden)
    os.makedirs(os.path.join(OUT, "hide"), exist_ok=True)
    for (cat, name), hidden in hides.items():
        with open(os.path.join(OUT, "hide", f"{cat}_{name}.json"), "w", encoding="utf-8") as f:
            json.dump({"vertices": sorted(hidden)}, f)
    update_catalog(done)
    print("[maillots] terminé :", ", ".join(f"{c}_{n}" for c, n in done))


if __name__ == "__main__":
    main()
