"""Drone de livraison de Dlivr (dessin à nous, aucune marque copiée) -> assets/city/vehicules/drone_livraison.glb
(le corps : coque blanche à bandeau orange Dlivr, quatre bras, moteurs, patins, treuil sous le ventre, feux) et
drone_helice.glb (une hélice bipale, que le jeu fait tourner au bout de chaque bras : positions dans HELICES).

    blender -b --factory-startup --python tools/blender/build_drone.py

Repère : mètres, Z vers le haut, l'avant vers -Y (export glTF Y-up). Le drone vole bas (les repas ne montent pas
haut) : le jeu le fait voler à quelques mètres au-dessus des rues (LotScreen, livraisons).
"""
import math
import os

import bpy

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(ROOT, "assets", "city", "vehicules")
ARM = 0.42          # bout des bras (x, y), en m
ROTOR_Z = 0.36      # hauteur des hélices
HELICES = [(sx * ARM, sy * ARM, ROTOR_Z) for sx in (-1, 1) for sy in (-1, 1)]

# Matières : préfixes lus par le jeu (VEHICULE_carrosserie : vernis ; VEHICULE_chrome ; VEHICULE_pneu : mat ;
# VEHICULE_vitre ; LAMPE_lumiere : feux qui brillent).
COLORS = {"VEHICULE_carrosserie_drone_blanc": ("#F2F2EE", 0.35), "VEHICULE_carrosserie_drone_orange": ("#E2522A", 0.35),
          "VEHICULE_pneu_drone_noir": ("#1C1C20", 0.8), "VEHICULE_chrome_drone_metal": ("#9AA0A8", 0.25),
          "VEHICULE_vitre_drone_capteur": ("#10161C", 0.1), "LAMPE_lumiere_drone_feu_vert": ("#3CFF7A", 0.4),
          "LAMPE_lumiere_drone_feu_rouge": ("#FF3B3B", 0.4)}


def srgb(h):
    h = h.lstrip("#")
    c = [int(h[i:i + 2], 16) / 255 for i in (0, 2, 4)]
    return [x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4 for x in c] + [1.0]


def material(name):
    mat = bpy.data.materials.get(name)
    if mat:
        return mat
    color, rough = COLORS[name]
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    bsdf = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    bsdf.inputs["Base Color"].default_value = srgb(color)
    bsdf.inputs["Roughness"].default_value = rough
    if name.startswith("LAMPE_"):
        for key in ("Emission Color", "Emission"):
            if key in bsdf.inputs:
                bsdf.inputs[key].default_value = srgb(color)
                break
        if "Emission Strength" in bsdf.inputs:
            bsdf.inputs["Emission Strength"].default_value = 2.0
    return mat


def finish(obj, mat, bevel=0.0, smooth=True):
    obj.data.materials.append(material(mat))
    if bevel > 0:
        mod = obj.modifiers.new("biseau", "BEVEL")
        mod.width = bevel
        mod.segments = 3
        mod.limit_method = "ANGLE"
    if smooth:
        bpy.ops.object.select_all(action="DESELECT")
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        bpy.ops.object.shade_smooth()
    return obj


def box(name, size, loc, mat, bevel=0.0):
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=loc)
    obj = bpy.context.active_object
    obj.name = name
    obj.scale = size
    bpy.ops.object.transform_apply(scale=True)
    return finish(obj, mat, bevel)


def cylinder(name, radius, depth, loc, mat, rot=(0, 0, 0), verts=24, bevel=0.0):
    bpy.ops.mesh.primitive_cylinder_add(vertices=verts, radius=radius, depth=depth, location=loc, rotation=rot)
    obj = bpy.context.active_object
    obj.name = name
    return finish(obj, mat, bevel)


def sphere(name, radius, loc, mat, scale=(1, 1, 1)):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=24, ring_count=12, radius=radius, location=loc)
    obj = bpy.context.active_object
    obj.name = name
    obj.scale = scale
    bpy.ops.object.transform_apply(scale=True)
    return finish(obj, mat)


def body():
    parts = []
    # Coque : capsule aplatie blanche, bandeau orange tout autour, dôme de capteurs à l'avant.
    parts.append(sphere("coque", 0.3, (0, 0, 0.3), "VEHICULE_carrosserie_drone_blanc", (1.0, 1.25, 0.42)))
    parts.append(cylinder("bandeau", 0.305, 0.05, (0, 0, 0.29), "VEHICULE_carrosserie_drone_orange", verts=48))
    bpy.context.active_object.scale = (1.0, 1.25, 1.0)
    bpy.ops.object.transform_apply(scale=True)
    parts.append(sphere("capteurs", 0.07, (0, -0.36, 0.27), "VEHICULE_vitre_drone_capteur", (1.4, 0.8, 0.8)))
    # Quatre bras en croix (diagonales), moteurs et carénages au bout.
    for i, (x, y, _) in enumerate(HELICES):
        length = math.hypot(x, y)
        angle = math.atan2(y, x)
        parts.append(cylinder(f"bras{i}", 0.022, length, (x / 2, y / 2, 0.31), "VEHICULE_carrosserie_drone_blanc",
                              rot=(0, math.pi / 2, angle), verts=16))
        parts.append(cylinder(f"moteur{i}", 0.045, 0.07, (x, y, 0.32), "VEHICULE_chrome_drone_metal", verts=24, bevel=0.006))
        parts.append(cylinder(f"axe{i}", 0.012, 0.04, (x, y, 0.365), "VEHICULE_pneu_drone_noir", verts=12))
        # Garde d'hélice : anneau fin orange (sécurité en ville, au-dessus des passants)
        bpy.ops.mesh.primitive_torus_add(major_radius=0.215, minor_radius=0.008, location=(x, y, ROTOR_Z), major_segments=48, minor_segments=8)
        ring = bpy.context.active_object
        ring.name = f"garde{i}"
        parts.append(finish(ring, "VEHICULE_carrosserie_drone_orange"))
        # Feux : vert à droite, rouge à gauche (comme les avions)
        parts.append(sphere(f"feu{i}", 0.014, (x, y, 0.285), "LAMPE_lumiere_drone_feu_vert" if x > 0 else "LAMPE_lumiere_drone_feu_rouge"))
    # Patins d'atterrissage : deux arceaux et deux tubes.
    for sx in (-1, 1):
        parts.append(cylinder(f"patin{sx}", 0.012, 0.5, (sx * 0.17, 0, 0.012), "VEHICULE_pneu_drone_noir", rot=(math.pi / 2, 0, 0), verts=12))
        for sy in (-1, 1):
            parts.append(cylinder(f"jambe{sx}{sy}", 0.01, 0.2, (sx * 0.15, sy * 0.13, 0.11), "VEHICULE_pneu_drone_noir",
                                  rot=(0, sx * 0.2, 0), verts=10))
    # Treuil sous le ventre (le colis y pend pendant le vol).
    parts.append(box("treuil", (0.12, 0.12, 0.06), (0, 0, 0.16), "VEHICULE_chrome_drone_metal", bevel=0.01))
    return parts


def helice():
    parts = []
    for k in range(2):   # deux pales vrillées
        bpy.ops.mesh.primitive_cube_add(size=1.0, location=(0, 0, 0))
        blade = bpy.context.active_object
        blade.name = f"pale{k}"
        blade.scale = (0.19, 0.022, 0.004)
        bpy.ops.object.transform_apply(scale=True)
        blade.location = ((0.1 if k == 0 else -0.1), 0, 0)
        blade.rotation_euler = (0.18 if k == 0 else -0.18, 0, 0)
        parts.append(finish(blade, "VEHICULE_pneu_drone_noir", bevel=0.002))
    parts.append(cylinder("moyeu", 0.02, 0.02, (0, 0, 0), "VEHICULE_chrome_drone_metal", verts=16))
    return parts


def export(objects, path):
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    bpy.ops.object.join()
    joined = bpy.context.active_object
    os.makedirs(os.path.dirname(path), exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    joined.select_set(True)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_yup=True, export_apply=True,
                              export_animations=False, export_skins=False, export_morph=False)
    print("[drone] exporté :", path)
    joined.hide_set(True)


bpy.ops.object.select_all(action="SELECT")
bpy.ops.object.delete()
export(body(), os.path.join(OUT, "drone_livraison.glb"))
export(helice(), os.path.join(OUT, "drone_helice.glb"))
