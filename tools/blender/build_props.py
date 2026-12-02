"""Accessoires tenus en main par les personnages (manette de jeu...), style illustré pastel.

À exécuter DANS Blender : onglet Scripting > Ouvrir ce fichier > Exécuter le script (▶), ou en ligne de commande :
blender -b --factory-startup --python tools/blender/build_props.py
Écrit assets/props/<id>.glb, en mètres. L'objet et le personnage sont modélisés à part ; chaque objet porte, exportés
avec lui (voir game/src/live/HeldProps.hpp) :
- un empty « grip » : où se place la paume. Repère de la paume : X vers le pouce (main droite), Y le long des doigts,
  Z hors de la paume (vers l'objet) ; origine dans le creux de la main fermée, sur la ligne des os, 1 cm avant
  l'articulation du majeur. La peau de la paume est à 2,5 cm en Z (mesuré sur les corps du créateur) : un manche de
  rayon r a son axe en (0 ; 0,005 ; 0,025 + r) de ce repère, la paume contre lui, les doigts autour.
- des empties « contact… » : formes sur lesquelles les doigts se referment (cube : demi-dimensions = échelle ;
  « contact_cyl… » : cylindre d'axe Z local, rayon = échelle X, demi-hauteur = échelle Z). La première par ordre
  alphabétique est la partie tenue (poignée de l'arrosoir).
- objet à deux mains (hand="both") : origine entre les mains, X vers la droite du personnage, Y vers l'avant, Z vers
  le haut ; « grip_l » / « grip_r » : paume de chaque main (les poignets y sont amenés quand props.xml donne reach).
Le jeu ferme les doigts jusqu'à la surface des formes (afl::grip::close) : rien ne traverse les doigts.
"""
import math
import os

import bpy
import bmesh
from mathutils import Matrix

PROJECT = r"c:\Users\GaelAHOUANVOEDO\Desktop\Github\sims-africa"
OUT = os.path.join(PROJECT, "assets", "props")
SCENE = "LifeAfri_Props"

PALM_SKIN = 0.025   # peau de la paume, hors de la ligne des os (repère « grip »)
FIST_Y = 0.005      # axe d'un manche tenu dans le poing, le long des doigts

COLORS = {
    "shell": "#F4EFF7", "shell_dark": "#CDBFDB", "stick": "#4A3F55", "button_a": "#7DC9A0", "button_b": "#F28C8C",
    "button_x": "#7FB4E6", "button_y": "#F6D776", "pad": "#5B4A63",
    "brush": "#7FB4E6", "bristle": "#FBFBF6", "wood": "#C9965E", "steel": "#D9DCE3", "handle": "#5B4A63",
    "bar_steel": "#C8CDD3", "plate_black": "#2B2B30", "plate_orange": "#E8893A", "collar": "#8E979E",
    "sponge": "#F6D776", "scrub": "#7DC9A0", "blanket": "#F2C4D6", "skin_baby": "#8D5A3C", "cap": "#FBEFF4",
    "can": "#5FA882", "can_dark": "#3F7F60", "rose": "#D9DCE3",
    "phone_shell": "#5C4569", "phone_screen": "#C7E0FA", "phone_lens": "#2B2B30",
}


def srgb(hex_value):
    h = hex_value.lstrip("#")
    rgb = [int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4)]
    return tuple(c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in rgb) + (1.0,)


_materials = {}


def material(name):
    if name in _materials:
        return _materials[name]
    mat = bpy.data.materials.new(f"Prop_{name}")
    mat.use_nodes = True
    bsdf = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    bsdf.inputs["Base Color"].default_value = srgb(COLORS[name])
    bsdf.inputs["Roughness"].default_value = 0.55
    _materials[name] = mat
    return mat


class Prop:
    def __init__(self, name):
        self.name = name
        self.parts = []
        self.empties = []

    def _add(self, maker, color, matrix):
        bm = bmesh.new()
        maker(bm)
        bm.transform(matrix)
        mesh = bpy.data.meshes.new(f"{self.name}_part")
        bm.to_mesh(mesh)
        bm.free()
        for poly in mesh.polygons:
            poly.use_smooth = True
        obj = bpy.data.objects.new(f"{self.name}_part", mesh)
        obj.data.materials.append(material(color))
        self.parts.append(obj)
        return obj

    def blob(self, x, y, z, size, color, scale=(1.0, 1.0, 1.0)):
        return self._add(lambda bm: bmesh.ops.create_icosphere(bm, subdivisions=3, radius=size), color,
                         Matrix.Translation((x, y, z)) @ Matrix.Diagonal((*scale, 1.0)))

    def box(self, x, y, z, size, color):
        return self._add(lambda bm: bmesh.ops.create_cube(bm, size=1.0), color,
                         Matrix.Translation((x, y, z)) @ Matrix.Diagonal((*size, 1.0)))

    def cylinder(self, x, y, z, radius, height, color, axis="Z"):
        rot = (Matrix.Rotation(math.radians(90), 4, "X") if axis == "Y"
               else Matrix.Rotation(math.radians(90), 4, "Y") if axis == "X" else Matrix.Identity(4))
        return self._add(lambda bm: bmesh.ops.create_cone(bm, cap_ends=True, segments=20, radius1=radius, radius2=radius,
                                                          depth=height), color, Matrix.Translation((x, y, z)) @ rot)

    # --- Points d'attache et formes de contact (empties exportés avec l'objet)
    def _empty(self, name, kind, location, rotation, scale):
        obj = bpy.data.objects.new(name, None)
        obj.empty_display_type = kind
        obj.empty_display_size = 1.0 if kind == "CUBE" else 0.03
        obj.location = location
        obj.rotation_euler = tuple(math.radians(a) for a in rotation)
        obj.scale = scale
        self.empties.append(obj)
        return obj

    def grip(self, x, y, z, rotation=(0.0, 0.0, 0.0), name="grip"):
        """Paume : origine et axes de la main qui tient (X pouce, Y doigts, Z hors de la paume)."""
        return self._empty(name, "PLAIN_AXES", (x, y, z), rotation, (1.0, 1.0, 1.0))

    def fist(self, x, radius, name="grip"):
        """Manche le long de X, de demi-épaisseur radius en Z, centré en (x, 0, 0) : tenu dans le poing, l'outil sort côté
        pouce (+X)."""
        return self.grip(x, -FIST_Y, -(PALM_SKIN + radius), name=name)

    def contact(self, name, x, y, z, half, rotation=(0.0, 0.0, 0.0)):
        return self._empty("contact_" + name, "CUBE", (x, y, z), rotation, half)

    def contact_cyl(self, name, x, y, z, radius, half_height, rotation=(0.0, 0.0, 0.0)):
        return self._empty("contact_cyl_" + name, "CUBE", (x, y, z), rotation, (radius, radius, half_height))

    def finish(self, collection):
        for obj in self.parts + self.empties:
            collection.objects.link(obj)
        bpy.ops.object.select_all(action="DESELECT")
        for obj in self.parts:
            obj.select_set(True)
        bpy.context.view_layer.objects.active = self.parts[0]
        bpy.ops.object.join()
        joined = bpy.context.view_layer.objects.active
        joined.name = self.name
        return joined


def controller(p):
    """Manette de console : corps arrondi, deux poignées, deux sticks, croix et quatre boutons de couleur.
    Blender : X vers la droite, Y vers l'avant (l'écran), Z vers le haut (dessus de la manette). Paumes contre les
    poignées, côté intérieur, doigts vers l'avant et dessous, pouces sur les sticks."""
    p.blob(0.0, 0.0, 0.0, 0.05, "shell", (1.45, 0.62, 0.32))            # corps
    for side in (-1, 1):
        g = p.blob(side * 0.052, -0.022, -0.006, 0.026, "shell_dark", (0.85, 1.35, 0.85))  # poignées
        g.rotation_euler.z = side * 0.35
        p.cylinder(side * 0.022, -0.008, 0.014, 0.008, 0.012, "stick")  # sticks
        p.blob(side * 0.022, -0.008, 0.021, 0.0085, "stick", (1.0, 1.0, 0.45))
    # Croix directionnelle (à gauche) et boutons (à droite).
    p.blob(-0.045, 0.012, 0.012, 0.012, "pad", (1.0, 0.32, 0.35))
    p.blob(-0.045, 0.012, 0.012, 0.012, "pad", (0.32, 1.0, 0.35))
    for (dx, dy), color in zip(((0.0, 0.011), (0.011, 0.0), (0.0, -0.011), (-0.011, 0.0)),
                               ("button_y", "button_b", "button_a", "button_x")):
        p.blob(0.045 + dx, 0.012 + dy, 0.013, 0.0055, color, (1.0, 1.0, 0.6))
    p.contact("0_corps", 0.0, 0.0, 0.0, (0.0725, 0.031, 0.016))
    for side, name in ((-1, "l"), (1, "r")):
        p.contact(f"1_poignee_{name}", side * 0.052, -0.022, -0.006, (0.021, 0.034, 0.021), (0.0, 0.0, math.degrees(side * 0.35)))
        # Paume contre la poignée, du côté intérieur de la main (gauche : paume vers +X ; droite : vers -X).
        p.grip(side * (0.052 + PALM_SKIN + 0.021), -0.03, -0.006, (0.0, -side * 90.0, 0.0), name=f"grip_{name}")


def toothbrush(p):
    """Brosse à dents : manche le long de X, tête côté pouce (+X), poils vers +Z."""
    p.box(0.035, 0.0, 0.0, (0.17, 0.012, 0.009), "brush")
    p.box(0.112, 0.0, 0.009, (0.024, 0.011, 0.011), "bristle")
    p.fist(0.0, 0.0045)
    p.contact("0_manche", 0.035, 0.0, 0.0, (0.085, 0.006, 0.0045))
    p.contact("1_tete", 0.112, 0.0, 0.009, (0.012, 0.0055, 0.0055))


def wooden_spoon(p):
    """Cuillère en bois : manche le long de X, cuilleron côté pouce (+X)."""
    p.box(0.07, 0.0, 0.0, (0.22, 0.014, 0.008), "wood")
    p.blob(0.2, 0.0, 0.0, 0.026, "wood", (1.25, 0.95, 0.32))
    p.fist(0.0, 0.004)
    p.contact("0_manche", 0.07, 0.0, 0.0, (0.11, 0.007, 0.004))
    p.contact("1_cuilleron", 0.2, 0.0, 0.0, (0.0325, 0.025, 0.0085))


def knife(p):
    """Couteau de cuisine : manche dans le poing, lame côté pouce (+X), tranchant vers -Z."""
    p.box(0.0, 0.0, 0.0, (0.1, 0.02, 0.016), "handle")
    p.box(0.11, 0.0, -0.008, (0.13, 0.003, 0.03), "steel")
    p.fist(0.0, 0.008)
    p.contact("0_manche", 0.0, 0.0, 0.0, (0.05, 0.01, 0.008))
    p.contact("1_lame", 0.11, 0.0, -0.008, (0.065, 0.0015, 0.015))


def fork(p):
    """Fourchette : manche le long de X, dents côté pouce (+X)."""
    p.box(0.03, 0.0, 0.0, (0.13, 0.01, 0.004), "steel")
    for k in (-1.5, -0.5, 0.5, 1.5):
        p.box(0.115, k * 0.005, 0.0, (0.04, 0.0025, 0.003), "steel")
    p.fist(0.0, 0.002)
    p.contact("0_manche", 0.03, 0.0, 0.0, (0.065, 0.005, 0.002))
    p.contact("1_dents", 0.115, 0.0, 0.0, (0.02, 0.01, 0.0015))


def sponge(p):
    """Éponge de 9 × 6,5 × 3 cm tenue paume à plat dessus, en travers de la main ; les doigts passent par-dessus son bord
    (côté doigts) ; face grattante verte à l'extérieur, contre ce qu'on nettoie."""
    p.box(0.0, 0.0, 0.0, (0.09, 0.065, 0.03), "sponge")
    p.box(0.0, 0.0, 0.0185, (0.09, 0.065, 0.007), "scrub")
    p.grip(0.0, 0.01, -(PALM_SKIN + 0.015))   # éponge centrée 1 cm vers le poignet, contre la peau de la paume
    p.contact("0_eponge", 0.0, 0.0, 0.0035, (0.045, 0.0325, 0.0185))


def baby(p):
    """Bébé emmailloté dans les bras (deux mains) : couverture rose, tête vers la gauche du porteur."""
    p.blob(0.04, 0.0, 0.0, 0.17, "blanket", (1.0, 0.55, 0.5))
    p.blob(-0.17, 0.0, 0.035, 0.07, "skin_baby", (1.0, 1.0, 1.0))
    p.blob(-0.19, 0.0, 0.06, 0.07, "cap", (1.0, 1.0, 0.75))
    p.contact_cyl("0_corps", 0.04, 0.0, 0.0, 0.088, 0.17, (0.0, 90.0, 0.0))
    p.contact("1_tete", -0.18, 0.0, 0.045, (0.065, 0.065, 0.065))


def barbell(p):
    """Barre de musculation tenue à deux mains sur les épaules : barre le long de X (1,8 m), disques orange et noirs,
    colliers ; origine entre les mains. Paumes vers l'avant, derrière la barre, doigts vers le haut."""
    p.cylinder(0.0, 0.0, 0.0, 0.016, 1.8, "bar_steel", axis="X")
    for s in (-1, 1):
        p.cylinder(s * 0.62, 0.0, 0.0, 0.026, 0.36, "bar_steel", axis="X")   # manchons
        p.cylinder(s * 0.5, 0.0, 0.0, 0.04, 0.03, "collar", axis="X")
        p.cylinder(s * 0.56, 0.0, 0.0, 0.21, 0.045, "plate_orange", axis="X")
        p.cylinder(s * 0.61, 0.0, 0.0, 0.17, 0.04, "plate_black", axis="X")
        p.cylinder(s * 0.66, 0.0, 0.0, 0.04, 0.03, "collar", axis="X")
    p.contact_cyl("0_barre", 0.0, 0.0, 0.0, 0.016, 0.9, (0.0, 90.0, 0.0))
    for s, name in ((-1, "l"), (1, "r")):
        p.grip(s * 0.42, -(PALM_SKIN + 0.016), -FIST_Y, (90.0, 0.0, 180.0), name=f"grip_{name}")


def watering_can(p):
    """Arrosoir en plastique (10 l), tenu d'une main par la poignée du dessus : origine dans le poing, au milieu de la
    poignée ; Y vers l'avant (le bec), Z vers le haut. Le jeu le pend à la main droite par sa poignée, droit et tourné
    comme le personnage, et l'incline vers l'avant pour verser (props.xml hold="hang") ; le bout de la pomme est en
    (0 ; 0,36 ; -0,06)."""
    p.cylinder(0.0, -0.02, -0.19, 0.085, 0.2, "can")                     # cuve
    p.blob(0.0, -0.02, -0.09, 0.085, "can", (1.0, 1.0, 0.28))            # dessus bombé
    p.cylinder(0.0, -0.02, -0.29, 0.087, 0.016, "can_dark")              # pied
    p.box(0.0, -0.01, 0.0, (0.022, 0.15, 0.024), "can_dark")             # poignée (dans le poing)
    for y in (-0.08, 0.06):
        p.box(0.0, y, -0.045, (0.02, 0.02, 0.09), "can_dark")            # montants de la poignée
    p.cylinder(0.0, -0.02, -0.075, 0.03, 0.02, "can_dark")               # bouchon de remplissage
    # Bec : part du bas de la cuve, monte vers l'avant ; pomme d'arrosoir au bout.
    steps = 8
    for k in range(steps):
        t = (k + 0.5) / steps
        y = 0.06 + t * 0.26
        z = -0.25 + t * 0.17
        tube(p, y, z, 0.013 - 0.003 * t, 0.045, "can")
    tube(p, 0.345, -0.07, 0.03, 0.03, "rose")
    # Poignée en travers de la paume (le long de son Y), la paume au-dessus, les doigts autour.
    # (paume au-dessus, pouce vers le bec : son axe (0 ; 0,005 ; 0,037) tombe au centre de la poignée).
    p.grip(-FIST_Y, -0.01, PALM_SKIN + 0.012, (180.0, 0.0, 90.0))
    p.contact("0_poignee", 0.0, -0.01, 0.0, (0.011, 0.075, 0.012))
    for k, y in enumerate((-0.08, 0.06)):
        p.contact(f"1_montant_{k}", 0.0, y, -0.045, (0.01, 0.01, 0.045))
    p.contact_cyl("2_cuve", 0.0, -0.02, -0.19, 0.085, 0.12)


def phone(p):
    """Téléphone de 7,2 × 15 × 0,95 cm : X la largeur, Y la longueur, écran vers +Z. Tenu le dos dans la paume, sa
    longueur le long des doigts, l'écran vers l'extérieur de la paume (vers le visage quand il lit, contre l'oreille
    quand il appelle) ; les doigts se referment derrière et sur les bords, le pouce devant."""
    p.box(0.0, 0.0, 0.0, (0.072, 0.15, 0.0095), "phone_shell")
    p.box(0.0, 0.002, 0.0049, (0.064, 0.134, 0.0012), "phone_screen")
    p.cylinder(0.022, 0.06, -0.0052, 0.006, 0.0016, "phone_lens")      # objectif au dos
    p.grip(0.0, 0.02, -(PALM_SKIN + 0.00475))
    p.contact("0_telephone", 0.0, 0.0, 0.0, (0.036, 0.075, 0.00475))


def tube(p, y, z, radius, length, color, slope=33.0):
    """Tronçon de cylindre centré en (0, y, z), son axe monte vers l'avant de « slope » degrés."""
    rot = Matrix.Rotation(math.radians(slope - 90.0), 4, "X")
    return p._add(lambda bm: bmesh.ops.create_cone(bm, cap_ends=True, segments=16, radius1=radius, radius2=radius, depth=length),
                  color, Matrix.Translation((0.0, y, z)) @ rot)


PROPS = {"controller": controller, "toothbrush": toothbrush, "wooden_spoon": wooden_spoon, "knife": knife,
         "fork": fork, "sponge": sponge, "baby": baby, "barbell": barbell, "watering_can": watering_can, "phone": phone}


def main():
    if bpy.context.window is not None:      # dans Blender ouvert : une scène à part
        scene = bpy.data.scenes.get(SCENE) or bpy.data.scenes.new(SCENE)
        bpy.context.window.scene = scene
    else:                                    # en ligne de commande (blender -b) : la scène courante
        scene = bpy.context.scene
    for obj in list(scene.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
    os.makedirs(OUT, exist_ok=True)
    made = []
    for i, (name, build) in enumerate(PROPS.items()):
        p = Prop(name)
        build(p)
        obj = p.finish(scene.collection)
        bpy.ops.object.select_all(action="DESELECT")
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
        for empty in p.empties:              # points d'attache et formes de contact : exportés avec l'objet
            empty.select_set(True)
        bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, name + ".glb"), export_format="GLB", use_selection=True,
                                  use_active_scene=True, export_yup=True, export_apply=True, export_animations=False)
        # Empties retirés après l'export : le suivant reprend les mêmes noms (« grip », pas « grip.001 »).
        for empty in p.empties:
            bpy.data.objects.remove(empty, do_unlink=True)
        obj.location = (i * 0.3, 0.0, 0.0)    # rangés côte à côte dans la scène (aperçu)
        made.append(name)
    print(f"[Life Afri] {len(made)} accessoire(s) exporté(s) : {OUT}")
    return made


if __name__ == "__main__":
    main()
