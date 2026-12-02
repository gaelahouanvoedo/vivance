"""Décor du créateur de personnage : dressing chaleureux façon « maison de poupée » (thème Paralives).

À exécuter DANS Blender : onglet Scripting > Ouvrir ce fichier > Exécuter le script.
Produit assets/models/dressing_room.glb (objets fixes, couleurs unies), rendu par le moteur avec le même
ombrage illustré (aplats doux + contours) que les personnages.

Repère du jeu : le personnage est à l'origine sur l'estrade (rayon 1,5 m), la caméra regarde depuis +Y Blender
(= +Z jeu)... Dans Blender : X droite, Y profondeur (le mur du fond est vers +Y), Z haut.
"""
import math
import os

import bpy

PROJECT = r"c:\Users\GaelAHOUANVOEDO\Desktop\Github\sims-africa"
OUTPUT = os.path.join(PROJECT, "assets", "models", "dressing_room.glb")
COLLECTION = "DressingRoom"

# Palette chaude et douce (cohérente avec l'interface : crème, lavande, bois miel, verts tendres).
PALETTE = {
    "wall": "#F3E7DA", "wainscot": "#DCCBE6", "trim": "#FBF6F1", "floor": "#D7A574", "floor_dark": "#C38E5F",
    "rug": "#EBC9B8", "rug_border": "#B98FC9", "wood": "#B9835A", "wood_light": "#D9AE7E", "gold": "#E2B865",
    "mirror": "#CFE1EA", "window": "#FFF2D2", "window_frame": "#FFFFFF", "pot": "#D9876A", "leaf": "#7FB069",
    "leaf_dark": "#5E9658", "fabric_rose": "#F2A7A1", "fabric_lavender": "#B7A0D9", "fabric_mint": "#A8D5BA",
    "fabric_butter": "#F6D58E", "fabric_sky": "#9CC3E6", "fabric_cream": "#F7EBDD", "chair": "#E59F7D",
    "lamp_shade": "#FFE7B8", "metal": "#5B4A63", "frame_a": "#A77BC4", "frame_b": "#F0B8A0", "frame_c": "#8CC6B4",
}


def hex_to_linear(value):
    value = value.lstrip("#")
    srgb = [int(value[i:i + 2], 16) / 255 for i in (0, 2, 4)]
    return [c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in srgb] + [1.0]


def material(name):
    mat = bpy.data.materials.get("DR_" + name)
    if mat is None:
        mat = bpy.data.materials.new("DR_" + name)
        mat.use_nodes = True
        bsdf = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
        bsdf.inputs["Base Color"].default_value = hex_to_linear(PALETTE[name])
        bsdf.inputs["Roughness"].default_value = 0.85
    return mat


def finish(obj, color, bevel=0.0):
    obj.data.materials.clear()
    obj.data.materials.append(material(color))
    if bevel > 0:  # arêtes douces : aspect « jouet / illustration »
        mod = obj.modifiers.new("Bevel", "BEVEL")
        mod.width = bevel
        mod.segments = 3
        mod.limit_method = "ANGLE"
    for poly in obj.data.polygons:
        poly.use_smooth = bevel > 0
    bpy.context.collection.objects.unlink(obj) if obj.name in bpy.context.collection.objects else None
    bpy.data.collections[COLLECTION].objects.link(obj)
    return obj


def box(name, color, size, location, bevel=0.02, rotation=(0, 0, 0)):
    bpy.ops.mesh.primitive_cube_add(size=1, location=location, rotation=rotation)
    obj = bpy.context.active_object
    obj.name = name
    obj.scale = size
    bpy.ops.object.transform_apply(scale=True)
    return finish(obj, color, bevel)


def cylinder(name, color, radius, depth, location, bevel=0.01, vertices=32, rotation=(0, 0, 0)):
    bpy.ops.mesh.primitive_cylinder_add(radius=radius, depth=depth, vertices=vertices, location=location, rotation=rotation)
    obj = bpy.context.active_object
    obj.name = name
    return finish(obj, color, bevel)


def blob(name, color, radius, location, scale=(1, 1, 1)):
    bpy.ops.mesh.primitive_uv_sphere_add(radius=radius, location=location, segments=16, ring_count=10)
    obj = bpy.context.active_object
    obj.name = name
    obj.scale = scale
    bpy.ops.object.transform_apply(scale=True)
    finish(obj, color)
    for poly in obj.data.polygons:
        poly.use_smooth = True
    return obj


def plant(prefix, x, y, size=1.0):
    cylinder(prefix + "_pot", "pot", 0.22 * size, 0.38 * size, (x, y, 0.19 * size), bevel=0.03)
    for i, (dx, dy, dz, s) in enumerate(((0, 0, 0.75, 1.0), (-0.16, 0.05, 0.6, 0.75), (0.17, -0.04, 0.62, 0.8),
                                          (0.05, 0.12, 0.95, 0.7), (-0.08, -0.1, 0.9, 0.65))):
        blob(f"{prefix}_leaf{i}", "leaf" if i % 2 == 0 else "leaf_dark", 0.22 * s * size,
             (x + dx * size, y + dy * size, dz * size), scale=(1.0, 0.7, 1.35))


def build():
    for obj in list(bpy.data.collections[COLLECTION].objects) if COLLECTION in bpy.data.collections else []:
        bpy.data.objects.remove(obj, do_unlink=True)
    if COLLECTION not in bpy.data.collections:
        bpy.context.scene.collection.children.link(bpy.data.collections.new(COLLECTION))

    W, D, H = 12.0, 7.0, 4.2          # largeur, profondeur, hauteur de la pièce
    back = 3.6                        # mur du fond (derrière le personnage)
    front = back - D

    # --- pièce
    box("floor", "floor", (W, D, 0.1), (0, back - D / 2, -0.05), bevel=0)
    for i in range(-5, 6):  # lames de parquet
        box(f"floor_plank{i}", "floor_dark", (0.02, D, 0.004), (i * 1.0 + 0.5, back - D / 2, 0.001), bevel=0)
    box("wall_back", "wall", (W, 0.12, H), (0, back + 0.06, H / 2), bevel=0)
    box("wall_left", "wall", (0.12, D, H), (-W / 2 - 0.06, back - D / 2, H / 2), bevel=0)
    box("wall_right", "wall", (0.12, D, H), (W / 2 + 0.06, back - D / 2, H / 2), bevel=0)
    box("wainscot_back", "wainscot", (W, 0.06, 1.05), (0, back - 0.02, 0.525), bevel=0.01)
    box("rail_back", "trim", (W, 0.1, 0.07), (0, back - 0.05, 1.08), bevel=0.02)
    box("skirting_back", "trim", (W, 0.08, 0.12), (0, back - 0.06, 0.06), bevel=0.01)
    for side in (-1, 1):
        box(f"wainscot_side{side}", "wainscot", (0.06, D, 1.05), (side * (W / 2 - 0.02), back - D / 2, 0.525), bevel=0.01)
        box(f"rail_side{side}", "trim", (0.1, D, 0.07), (side * (W / 2 - 0.05), back - D / 2, 1.08), bevel=0.02)

    # --- tapis rond sous l'estrade
    cylinder("rug_border", "rug_border", 2.55, 0.012, (0, 0, 0.006), bevel=0, vertices=64)
    cylinder("rug", "rug", 2.4, 0.016, (0, 0, 0.008), bevel=0, vertices=64)

    # --- grand miroir en arche (mur du fond, à gauche)
    mx = -2.6
    box("mirror_frame", "gold", (1.2, 0.08, 1.9), (mx, back - 0.08, 1.35), bevel=0.04)
    cylinder("mirror_arch_frame", "gold", 0.6, 0.08, (mx, back - 0.08, 2.3), bevel=0.02, vertices=48, rotation=(math.pi / 2, 0, 0))
    box("mirror_glass", "mirror", (1.04, 0.05, 1.8), (mx, back - 0.12, 1.36), bevel=0.01)
    cylinder("mirror_arch_glass", "mirror", 0.52, 0.05, (mx, back - 0.12, 2.3), bevel=0, vertices=48, rotation=(math.pi / 2, 0, 0))

    # --- fenêtre lumineuse (mur du fond, à droite)
    wx = 2.9
    box("window_frame", "window_frame", (1.7, 0.1, 1.9), (wx, back - 0.06, 2.2), bevel=0.03)
    box("window_light", "window", (1.5, 0.06, 1.7), (wx, back - 0.1, 2.2), bevel=0)
    box("window_bar_v", "window_frame", (0.06, 0.08, 1.7), (wx, back - 0.12, 2.2), bevel=0.01)
    box("window_bar_h", "window_frame", (1.5, 0.08, 0.06), (wx, back - 0.12, 2.4), bevel=0.01)
    box("window_sill", "trim", (1.9, 0.25, 0.08), (wx, back - 0.15, 1.24), bevel=0.02)
    plant("sill_plant", wx + 0.55, back - 0.2, size=0.45)
    blob("sill_plant_base", "pot", 0.01, (wx, back - 0.2, 1.3))

    # --- portant avec vêtements (à droite)
    rx, ry = 4.4, 1.2
    for dx in (-1.1, 1.1):
        cylinder(f"rack_post{dx}", "metal", 0.03, 1.8, (rx + dx, ry, 0.9), bevel=0)
        box(f"rack_foot{dx}", "metal", (0.06, 0.6, 0.05), (rx + dx, ry, 0.03), bevel=0.01)
    cylinder("rack_rail", "metal", 0.03, 2.3, (rx, ry, 1.78), bevel=0, rotation=(0, math.pi / 2, 0))
    garments = ["fabric_rose", "fabric_lavender", "fabric_mint", "fabric_butter", "fabric_sky", "fabric_cream", "fabric_rose"]
    for i, color in enumerate(garments):
        x = rx - 0.9 + i * 0.3
        length = 0.9 if i % 2 == 0 else 1.15
        box(f"garment{i}", color, (0.08, 0.5, length), (x, ry, 1.72 - length / 2), bevel=0.04)

    # --- étagères avec vêtements pliés (à gauche)
    sx, sy = -4.5, 2.6
    box("shelf_unit", "wood_light", (1.6, 0.5, 2.2), (sx, sy, 1.1), bevel=0.03)
    for level, z in enumerate((0.55, 1.15, 1.75)):
        box(f"shelf_hole{level}", "wood", (1.45, 0.42, 0.48), (sx, sy - 0.05, z), bevel=0.02)
        for k in range(3):
            color = garments[(level * 3 + k) % len(garments)]
            for h in range(2 + (k + level) % 2):
                box(f"folded{level}_{k}_{h}", color, (0.38, 0.32, 0.08), (sx - 0.45 + k * 0.45, sy - 0.12, z - 0.2 + h * 0.09), bevel=0.02)

    # --- fauteuil (avant gauche)
    cx, cy = -3.4, -0.6
    box("chair_seat", "chair", (1.0, 0.9, 0.35), (cx, cy, 0.42), bevel=0.12)
    box("chair_back", "chair", (1.0, 0.25, 0.85), (cx, cy + 0.38, 0.85), bevel=0.12)
    for side in (-1, 1):
        box(f"chair_arm{side}", "chair", (0.22, 0.9, 0.55), (cx + side * 0.5, cy, 0.55), bevel=0.1)
    for fx in (-0.4, 0.4):
        for fy in (-0.35, 0.35):
            cylinder(f"chair_leg{fx}{fy}", "wood", 0.04, 0.25, (cx + fx, cy + fy, 0.12), bevel=0)
    blob("cushion", "fabric_mint", 0.24, (cx + 0.15, cy + 0.15, 0.72), scale=(1.2, 0.5, 1.0))

    # --- lampadaire (entre le fauteuil et les étagères)
    lx, ly = -4.9, 0.9
    cylinder("lamp_base", "metal", 0.2, 0.04, (lx, ly, 0.02), bevel=0.01)
    cylinder("lamp_pole", "metal", 0.025, 1.6, (lx, ly, 0.82), bevel=0)
    cylinder("lamp_shade", "lamp_shade", 0.32, 0.38, (lx, ly, 1.75), bevel=0.02)

    # --- plantes
    plant("plant_big", 5.3, 2.9, size=1.6)
    plant("plant_small", -1.2, 3.2, size=0.9)

    # --- cadres au mur
    for i, (x, z, w, h, color) in enumerate(((-0.9, 2.6, 0.55, 0.7, "frame_a"), (-0.2, 2.4, 0.45, 0.45, "frame_b"),
                                             (0.45, 2.75, 0.5, 0.65, "frame_c"))):
        box(f"frame{i}", "trim", (w + 0.08, 0.04, h + 0.08), (x, back - 0.04, z), bevel=0.015)
        box(f"art{i}", color, (w, 0.03, h), (x, back - 0.07, z), bevel=0.005)


def export():
    bpy.ops.object.select_all(action="DESELECT")
    for obj in bpy.data.collections[COLLECTION].objects:
        obj.select_set(True)
    os.makedirs(os.path.dirname(OUTPUT), exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=OUTPUT, export_format="GLB", use_selection=True, export_apply=True,
                              export_animations=False, export_skins=False, export_morph=False, export_yup=True)
    print("[AfriLife] dressing exporté :", OUTPUT)


if __name__ == "__main__":
    build()
    export()
