"""Plats, en-cas et boissons de Life Afri (data/tuning/food.xml) en 3D, style illustré pastel.

Carte internationale (décision du joueur, 25 novembre 2026) : plats connus de tous les joueurs, plus le mafé et l'attiéké.

À exécuter DANS Blender : onglet Scripting > Ouvrir ce fichier > Exécuter le script (▶).
Écrit assets/food/<id>.glb (un modèle par plat ou boisson, origine au centre du dessous de l'assiette ou du verre,
Y vers le haut à l'export, en mètres). Le jeu les pose sur la table devant le personnage qui mange, dans sa main
quand il boit (voir LiveMode).

Chaque plat est composé de volumes simples et lisibles à petite taille (vue de dessus du jeu) : assiette, monticule de
riz ou de semoule, morceaux de poisson ou de viande, légumes, sauce. Les couleurs sont celles des vrais plats,
adoucies vers le pastel du jeu.
"""
import math
import os
import random

import bpy
import bmesh
from mathutils import Matrix, Vector

PROJECT = r"c:\Users\GaelAHOUANVOEDO\Desktop\Github\sims-africa"
OUT = os.path.join(PROJECT, "assets", "food")
SCENE = "LifeAfri_Food"

# Couleurs (sRGB) : vraies teintes, légèrement adoucies.
C = {
    "plate": "#FBF7F1", "plate_rim": "#D9CDE6", "bowl": "#F6EFE6", "glass": "#E8F3F8", "cup": "#F4EDE4",
    "rice_red": "#E39A4F", "rice_white": "#F6F0E2", "rice_jollof": "#E4652F", "rice_brown": "#C77B4A",
    "fish": "#C98A5A", "fish_skin": "#8E6A55", "chicken": "#D9A066", "meat": "#9B5A3C",
    "carrot": "#F08A3C", "cabbage": "#A8C66C", "cassava": "#EFE3C4", "eggplant": "#6E4A7E", "pepper": "#D9443A",
    "onion": "#F2E3B8", "lemon": "#F5D547", "sauce_peanut": "#B5673A", "sauce_green": "#5E8A3C", "okra": "#7E9A3E",
    "plantain": "#E58A2E", "attieke": "#F4EBD0", "millet": "#D8C08A", "pastry": "#E9B86A", "mango": "#F6B93B",
    "curd": "#F3ECDA", "parsley": "#6FA34A", "tomato": "#D9533A", "shrimp": "#F09A7A",
    "yam": "#F3EDE0", "sauce_graine": "#B8452A", "fries": "#F2C14E", "bone": "#F4EEE2", "ketchup": "#C8362B",
    "injera": "#D9C7A3", "wat": "#8E2F1F", "egg_white": "#FBF8F2", "egg_yolk": "#F2B53A", "semolina": "#EBD18F",
    "zucchini": "#8DB862", "chickpea": "#E8C98E", "sauce_palm": "#C2552A", "fried": "#D9953F", "wood": "#B98A5E",
    "sugar": "#FBF6EC",
    "pasta": "#F2D27A", "bolognese": "#A8432B", "cheese": "#F6D46B", "dough": "#E8B972", "basil": "#4F8A3A",
    "bun": "#D99A4E", "patty": "#6B3B24", "lettuce": "#9CCB5E", "potato": "#E9C98A", "crouton": "#E3B66A",
    "parmesan": "#F4EAC8", "curry": "#E0A23A", "fried_rice": "#E8CF8A", "peas": "#7DB24A", "egg": "#F4D35E",
    "bread": "#E2B06A", "ham": "#F0A7A0", "croissant": "#D9953F", "crepe": "#EBC27A", "chocolate": "#5A3420",
    "donut": "#D99A5A", "icing": "#F3A6C0", "cookie": "#C98A4E", "yogurt": "#FBF7EF", "strawberry": "#E0475B",
    "kiwi": "#8DB84A", "banana": "#F3DC7A", "chips": "#F0C64E", "sesame": "#F6EBCB",
}

# Boissons : couleur du liquide, récipient (glass : verre haut, cup : tasse, tea : petit verre à thé).
DRINKS = {
    "eau": ("#CFE8F7", "glass"), "jus_orange": ("#F5A030", "glass"), "limonade": ("#F3EFB0", "glass"),
    "soda": ("#4A2416", "glass"), "smoothie": ("#E77A9A", "glass"), "the": ("#B0532E", "small"),
    "cafe": ("#3B2418", "cup"), "chocolat_chaud": ("#6B3A22", "cup"),
    # Carte du bar à cocktails (Prendre un cocktail) : chaque boisson dans son verre.
    "champagne": ("#F3E3A0", "flute"), "whisky": ("#B8742A", "tumbler"), "vodka": ("#EAF4F7", "shot"),
    "rhum": ("#6A2E18", "tumbler"), "gin_tonic": ("#E4F2E4", "highball_lime"), "mojito": ("#D8EFC8", "mojito"),
    "pina_colada": ("#F5ECC8", "hurricane"), "margarita": ("#E8F0B0", "coupe"), "biere": ("#E0A030", "pint"),
    "jus_tropical": ("#F59A3A", "highball_orange"),
}


def srgb(hex_value):
    h = hex_value.lstrip("#")
    rgb = [int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4)]
    return tuple(c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in rgb) + (1.0,)


_materials = {}


def material(name, alpha=1.0):
    key = (name, alpha)
    if key in _materials:
        return _materials[key]
    mat = bpy.data.materials.new(f"Food_{name}")
    mat.use_nodes = True
    bsdf = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    bsdf.inputs["Base Color"].default_value = srgb(C.get(name, name if name.startswith("#") else "#FFFFFF"))
    bsdf.inputs["Roughness"].default_value = 0.65
    if alpha < 1.0:
        bsdf.inputs["Alpha"].default_value = alpha
        if hasattr(mat, "surface_render_method"):  # Blender 4.2+ (EEVEE Next)
            mat.surface_render_method = "BLENDED"
        else:
            mat.blend_method = "BLEND"
    _materials[key] = mat
    return mat


class Dish:
    """Un modèle : ses pièces sont jointes en un seul objet (un matériau par couleur)."""

    def __init__(self, name, seed):
        self.name = name
        self.parts = []
        self.rng = random.Random(seed)

    def _add(self, mesh_maker, color, matrix, alpha=1.0):
        bm = bmesh.new()
        mesh_maker(bm)
        bm.transform(matrix)
        mesh = bpy.data.meshes.new(f"{self.name}_part")
        bm.to_mesh(mesh)
        bm.free()
        for poly in mesh.polygons:
            poly.use_smooth = True
        obj = bpy.data.objects.new(f"{self.name}_part", mesh)
        obj.data.materials.append(material(color, alpha))
        self.parts.append(obj)
        return obj

    # Volumes de base (z vers le haut dans Blender ; l'export passe en Y vers le haut).
    def cylinder(self, x, y, z, radius, height, color, segments=24, top=None, alpha=1.0):
        top = radius if top is None else top

        def make(bm):
            bmesh.ops.create_cone(bm, cap_ends=True, segments=segments, radius1=radius, radius2=top, depth=height)

        return self._add(make, color, Matrix.Translation((x, y, z + height / 2)), alpha)

    def blob(self, x, y, z, size, color, scale=(1.0, 1.0, 1.0), subdiv=2):
        def make(bm):
            bmesh.ops.create_icosphere(bm, subdivisions=subdiv, radius=size)

        return self._add(make, color, Matrix.Translation((x, y, z)) @ Matrix.Diagonal((*scale, 1.0)))

    def box(self, x, y, z, size, color, angle=0.0):
        def make(bm):
            bmesh.ops.create_cube(bm, size=1.0)

        m = Matrix.Translation((x, y, z + size[2] / 2)) @ Matrix.Rotation(angle, 4, "Z") @ Matrix.Diagonal((*size, 1.0))
        return self._add(make, color, m)

    def plate(self, radius=0.13):
        self.cylinder(0, 0, 0, radius * 0.62, 0.008, "plate_rim", 32)
        self.cylinder(0, 0, 0.008, radius, 0.012, "plate", 40, top=radius * 0.98)
        return 0.02  # hauteur du dessus de l'assiette

    def bowl(self, radius=0.09):
        self.cylinder(0, 0, 0, radius * 0.55, 0.01, "bowl", 28)
        self.cylinder(0, 0, 0.01, radius * 0.72, 0.05, "bowl", 28, top=radius)
        return 0.064  # bol plein (volume simple) : le contenu se pose à ras du bord, visible d'en haut

    def scatter(self, count, radius, z, size, colors, scale=(1.0, 1.0, 0.7)):
        for _ in range(count):
            a = self.rng.uniform(0, math.tau)
            r = radius * math.sqrt(self.rng.random())
            self.blob(r * math.cos(a), r * math.sin(a), z, size * self.rng.uniform(0.8, 1.2), self.rng.choice(colors), scale)

    def fish(self, x, y, z, length, angle=0.0, color="fish"):
        body = self.blob(x, y, z, length / 2, color, (1.0, 0.38, 0.28))
        body.rotation_euler.z = angle
        tail = self.blob(x - math.cos(angle) * length * 0.55, y - math.sin(angle) * length * 0.55, z, length * 0.16, "fish_skin", (0.6, 1.0, 0.25))
        tail.rotation_euler.z = angle

    def finish(self, collection):
        for obj in self.parts:
            collection.objects.link(obj)
        bpy.ops.object.select_all(action="DESELECT")
        for obj in self.parts:
            obj.select_set(True)
        bpy.context.view_layer.objects.active = self.parts[0]
        bpy.ops.object.transform_apply(location=False, rotation=True, scale=False)
        bpy.ops.object.join()
        joined = bpy.context.view_layer.objects.active
        joined.name = self.name
        return joined


# ---------------------------------------------------------------- recettes


def attieke_poisson(d):
    top = d.plate()
    d.blob(-0.035, 0.0, top + 0.012, 0.06, "attieke", (1.0, 1.0, 0.45), 3)
    d.fish(0.04, 0.0, top + 0.02, 0.12, 1.6, "fish_skin")
    d.scatter(6, 0.04, top + 0.03, 0.009, ["tomato", "onion", "pepper"])


def stew(d, sauce, pieces, side=None):
    top = d.bowl()
    d.cylinder(0, 0, top - 0.004, 0.082, 0.004, sauce, 28)
    d.scatter(len(pieces), 0.05, top + 0.006, 0.022, pieces, (1.2, 1.0, 0.7))
    if side:  # riz servi à côté, sur une petite assiette
        d.cylinder(0.14, 0, 0, 0.06, 0.012, "plate", 28)
        d.blob(0.14, 0, 0.02, 0.04, side, (1.0, 1.0, 0.4), 3)


def mafe(d):
    stew(d, "sauce_peanut", ["meat", "meat", "carrot", "cassava", "meat"], "rice_white")


def poulet_frites(d):
    top = d.plate()
    for _ in range(16):  # frites en tas
        a = d.rng.uniform(0, math.tau)
        r = 0.045 * math.sqrt(d.rng.random())
        d.box(-0.035 + r * math.cos(a), r * math.sin(a), top + d.rng.uniform(0, 0.012), (0.055, 0.011, 0.011), "fries",
              d.rng.uniform(0, math.pi))
    leg = d.blob(0.05, 0.0, top + 0.022, 0.035, "chicken", (1.35, 0.95, 0.7))  # cuisse de poulet
    leg.rotation_euler.z = 0.5
    d.box(0.09, 0.025, top + 0.012, (0.04, 0.012, 0.012), "bone", 0.5)
    d.blob(0.0, -0.075, top + 0.004, 0.016, "ketchup", (1.2, 1.0, 0.35))


# ---------------------------------------------------------------- carte internationale
def fries_heap(d, cx, cy, top, count=16, radius=0.045):
    for _ in range(count):
        a = d.rng.uniform(0, math.tau)
        r = radius * math.sqrt(d.rng.random())
        d.box(cx + r * math.cos(a), cy + r * math.sin(a), top + d.rng.uniform(0, 0.012), (0.055, 0.011, 0.011), "fries",
              d.rng.uniform(0, math.pi))


def spaghetti_bolognaise(d):
    top = d.plate()
    for _ in range(46):  # nid de spaghettis : brins fins couchés en spirale
        a = d.rng.uniform(0, math.tau)
        r = 0.075 * math.sqrt(d.rng.random())
        d.box(r * math.cos(a), r * math.sin(a), top + d.rng.uniform(0, 0.016) * (1 - r / 0.08), (0.07, 0.005, 0.005), "pasta",
              a + math.pi / 2 + d.rng.uniform(-0.4, 0.4))
    d.blob(0, 0, top + 0.022, 0.04, "bolognese", (1.0, 1.0, 0.4), 3)
    d.scatter(8, 0.03, top + 0.034, 0.006, ["bolognese", "tomato"])
    d.scatter(10, 0.035, top + 0.036, 0.004, ["parmesan"], (1, 1, 0.6))
    d.blob(0.012, -0.01, top + 0.038, 0.01, "basil", (1.3, 0.8, 0.3))


def pizza(d):
    top = d.plate(0.14)
    d.cylinder(0, 0, top, 0.125, 0.014, "dough", 40)                       # pâte et bord doré
    d.cylinder(0, 0, top + 0.014, 0.108, 0.003, "tomato", 40)
    for _ in range(9):  # mozzarella fondue
        a = d.rng.uniform(0, math.tau)
        r = 0.08 * math.sqrt(d.rng.random())
        d.blob(r * math.cos(a), r * math.sin(a), top + 0.017, 0.022, "cheese", (1.0, 1.0, 0.18))
    d.scatter(6, 0.08, top + 0.021, 0.011, ["basil"], (1.3, 0.8, 0.2))
    for k in range(4):  # traits de découpe
        d.box(0, 0, top + 0.0175, (0.22, 0.002, 0.002), "dough", k * math.pi / 4)


def burger(d):
    top = d.plate()
    x = -0.03
    d.cylinder(x, 0, top, 0.05, 0.016, "bun", 28)                          # pain du dessous
    d.cylinder(x, 0, top + 0.016, 0.054, 0.004, "lettuce", 28)
    d.cylinder(x, 0, top + 0.02, 0.05, 0.016, "patty", 28)
    d.box(x, 0, top + 0.036, (0.075, 0.075, 0.003), "cheese", 0.4)          # tranche de fromage
    d.cylinder(x, 0, top + 0.039, 0.045, 0.005, "tomato", 28)
    bun = d.blob(x, 0, top + 0.046, 0.052, "bun", (1.0, 1.0, 0.55), 3)       # chapeau bombé
    d.scatter(10, 0.03, top + 0.072, 0.003, ["sesame"], (1.4, 0.8, 0.6))
    fries_heap(d, 0.065, 0.0, top, 12, 0.03)


def poulet_roti(d):
    top = d.plate()
    body = d.blob(-0.01, 0, top + 0.03, 0.05, "chicken", (1.25, 0.95, 0.7), 3)
    for side in (-1, 1):  # cuisses
        leg = d.blob(0.035, side * 0.035, top + 0.022, 0.022, "chicken", (1.5, 0.9, 0.8))
        leg.rotation_euler.z = side * 0.5
        d.box(0.065, side * 0.05, top + 0.018, (0.022, 0.009, 0.009), "bone", side * 0.5)
    d.scatter(7, 0.1, top + 0.01, 0.016, ["potato"], (1.2, 1.0, 0.8))
    for k in range(4):
        a = 2.2 + k * 0.35
        d.box(0.09 * math.cos(a), 0.09 * math.sin(a), top, (0.04, 0.014, 0.014), "carrot", a)
    d.scatter(6, 0.08, top + 0.03, 0.006, ["parsley"])


def salade_cesar(d):
    top = d.bowl(0.1)
    for _ in range(14):  # feuilles de romaine
        a = d.rng.uniform(0, math.tau)
        r = 0.06 * math.sqrt(d.rng.random())
        leaf = d.blob(r * math.cos(a), r * math.sin(a), top + d.rng.uniform(0, 0.01), 0.026, "lettuce", (1.4, 0.7, 0.2))
        leaf.rotation_euler.z = a
    for _ in range(6):
        a = d.rng.uniform(0, math.tau)
        d.box(0.04 * math.cos(a), 0.04 * math.sin(a), top + 0.012, (0.03, 0.014, 0.01), "chicken", a)
    for _ in range(7):
        a = d.rng.uniform(0, math.tau)
        d.box(0.05 * math.cos(a), 0.05 * math.sin(a), top + 0.014, (0.012, 0.012, 0.012), "crouton", a)
    d.scatter(12, 0.06, top + 0.022, 0.004, ["parmesan"], (1.2, 1, 0.4))


def curry_poulet(d):
    top = d.plate()
    d.blob(-0.045, 0, top + 0.012, 0.052, "rice_white", (1.0, 1.0, 0.45), 3)
    d.blob(0.04, 0, top + 0.004, 0.06, "curry", (1.0, 1.2, 0.12), 3)       # sauce nappée
    d.scatter(6, 0.04, top + 0.014, 0.014, ["chicken"], (1.2, 1.0, 0.8))
    d.scatter(4, 0.045, top + 0.02, 0.006, ["parsley", "pepper"])


def lasagnes(d):
    top = d.plate()
    h = top
    for k, color in enumerate(["pasta", "bolognese", "pasta", "bolognese", "pasta"]):
        d.box(0, 0, h, (0.11, 0.08, 0.01 if color == "pasta" else 0.008), color, 0.15)
        h += 0.01 if color == "pasta" else 0.008
    d.box(0, 0, h, (0.112, 0.082, 0.006), "cheese", 0.15)                  # gratin
    d.scatter(9, 0.04, h + 0.006, 0.008, ["croissant", "cheese"], (1.3, 1.0, 0.3))
    d.blob(0.0, 0.0, h + 0.01, 0.009, "basil", (1.3, 0.8, 0.3))


def riz_cantonais(d):
    top = d.bowl()
    d.blob(0, 0, top + 0.004, 0.08, "fried_rice", (1.0, 1.0, 0.42), 3)
    d.scatter(10, 0.055, top + 0.03, 0.007, ["peas", "peas", "carrot"], (1, 1, 1))
    d.scatter(7, 0.05, top + 0.03, 0.01, ["egg", "ham"], (1.2, 1.0, 0.5))


def omelette(d):
    top = d.plate()
    om = d.blob(-0.015, 0, top + 0.006, 0.07, "egg", (1.0, 0.62, 0.22), 3)  # omelette pliée en demi-lune
    om.rotation_euler.z = 0.3
    d.scatter(7, 0.05, top + 0.02, 0.005, ["parsley", "tomato"], (1, 1, 0.6))
    for k in range(2):  # tartines
        d.box(0.075, -0.03 + k * 0.05, top + k * 0.004, (0.05, 0.04, 0.01), "bread", 0.2 + k * 0.3)


def sandwich(d):
    top = d.plate(0.11)
    for k, (dx, dy, a) in enumerate([(-0.02, 0.0, 0.3), (0.03, 0.01, 2.1)]):
        h = top
        for color, t in (("bread", 0.012), ("lettuce", 0.004), ("ham", 0.006), ("cheese", 0.004), ("bread", 0.012)):
            tri = d.cylinder(dx, dy, h, 0.045, t, color, 3)
            tri.rotation_euler.z = a
            h += t


def croissant(d):
    top = d.plate(0.11)
    for k in range(2):
        cx = -0.035 + k * 0.07
        for i in range(7):  # croissant : chaîne de boules sur un arc, plus grosses au centre
            t = i / 6
            a = math.pi * (0.15 + 0.7 * t)
            size = 0.012 + 0.012 * math.sin(math.pi * t)
            seg = d.blob(cx + 0.03 * math.cos(a), -0.02 + 0.03 * math.sin(a), top + size * 0.7, size, "croissant", (1.0, 1.0, 0.75))
            seg.rotation_euler.z = a


def crepe(d):
    top = d.plate()
    for k in range(2):  # crêpes pliées en triangle
        tri = d.cylinder(-0.02 + k * 0.045, -0.01 + k * 0.02, top + k * 0.006, 0.07, 0.006, "crepe", 3)
        tri.rotation_euler.z = 0.4 + k * 0.5
    d.scatter(10, 0.05, top + 0.014, 0.006, ["chocolate"], (1.6, 0.6, 0.3))
    d.scatter(4, 0.05, top + 0.016, 0.01, ["strawberry"], (1, 1, 0.8))


def donut(d):
    top = d.plate(0.11)
    for k, (cx, cy) in enumerate([(-0.035, 0.0), (0.04, 0.01)]):
        for i in range(12):  # anneau de beignet
            a = i / 12 * math.tau
            d.blob(cx + 0.026 * math.cos(a), cy + 0.026 * math.sin(a), top + 0.012, 0.014, "donut", (1, 1, 0.85))
            d.blob(cx + 0.026 * math.cos(a), cy + 0.026 * math.sin(a), top + 0.02, 0.0125, "icing" if k == 0 else "chocolate",
                   (1, 1, 0.45))
        d.scatter(6, 0.03, top + 0.026, 0.003, ["sugar", "strawberry", "kiwi"], (1.6, 0.6, 0.6))


def cookies(d):
    top = d.plate(0.11)
    for i in range(4):
        a = i / 4 * math.tau + 0.3
        cx, cy = 0.042 * math.cos(a), 0.042 * math.sin(a)
        d.cylinder(cx, cy, top + i * 0.002, 0.03, 0.008, "cookie", 24)
        for _ in range(4):
            b = d.rng.uniform(0, math.tau)
            r = 0.02 * math.sqrt(d.rng.random())
            d.blob(cx + r * math.cos(b), cy + r * math.sin(b), top + i * 0.002 + 0.009, 0.004, "chocolate", (1, 1, 0.7))


def yaourt(d):
    d.cylinder(0, 0, 0, 0.035, 0.075, "plate", 28, top=0.04)               # pot
    d.cylinder(0, 0, 0.072, 0.037, 0.004, "yogurt", 28)
    d.scatter(3, 0.018, 0.08, 0.008, ["strawberry"], (1, 1, 0.9))
    d.box(0.02, 0.0, 0.07, (0.11, 0.008, 0.004), "plate_rim", 0.5)        # cuillère


def salade_fruits(d):
    top = d.bowl()
    d.scatter(7, 0.06, top + 0.006, 0.014, ["strawberry"], (1, 1, 1))
    d.scatter(5, 0.06, top + 0.006, 0.016, ["kiwi"], (1, 1, 0.5))
    d.scatter(5, 0.06, top + 0.006, 0.015, ["banana"], (1, 1, 0.5))
    d.scatter(5, 0.06, top + 0.006, 0.014, ["mango"], (1, 1, 1))


def chips(d):
    top = d.bowl()
    for _ in range(26):
        a = d.rng.uniform(0, math.tau)
        r = 0.065 * math.sqrt(d.rng.random())
        chip = d.blob(r * math.cos(a), r * math.sin(a), top + d.rng.uniform(0, 0.02), 0.018, "chips", (1.0, 0.85, 0.12))
        chip.rotation_euler = (d.rng.uniform(-0.5, 0.5), d.rng.uniform(-0.5, 0.5), a)


DISHES = {
    # Plats (Cuisiner, restaurants, livraison).
    "mafe": mafe, "attieke_poisson": attieke_poisson, "poulet_frites": poulet_frites,
    "spaghetti_bolognaise": spaghetti_bolognaise, "pizza": pizza, "burger": burger, "poulet_roti": poulet_roti,
    "salade_cesar": salade_cesar, "curry_poulet": curry_poulet, "lasagnes": lasagnes, "riz_cantonais": riz_cantonais,
    "omelette": omelette,
    # En-cas.
    "sandwich": sandwich, "croissant": croissant, "crepe": crepe, "donut": donut, "cookies": cookies,
    "yaourt": yaourt, "salade_fruits": salade_fruits, "chips": chips,
}

def drink(d, liquid, vessel):
    if vessel == "flute":  # flûte à champagne : pied, jambe fine, calice étroit, bulles
        d.cylinder(0, 0, 0, 0.03, 0.004, "glass", 24, alpha=0.3)
        d.cylinder(0, 0, 0.004, 0.004, 0.07, "glass", 12, alpha=0.3)
        d.cylinder(0, 0, 0.074, 0.012, 0.11, "glass", 24, top=0.024, alpha=0.22)
        d.cylinder(0, 0, 0.078, 0.011, 0.085, liquid, 24, top=0.021)
        for k in range(6):
            d.blob(0.004 * (k % 2), 0.0, 0.09 + k * 0.012, 0.002, "#FFFFFF")
        return
    if vessel == "coupe":  # coupe à cocktail (martini) : pied, cône, cerise
        d.cylinder(0, 0, 0, 0.032, 0.004, "glass", 24, alpha=0.3)
        d.cylinder(0, 0, 0.004, 0.004, 0.08, "glass", 12, alpha=0.3)
        d.cylinder(0, 0, 0.084, 0.004, 0.05, "glass", 24, top=0.05, alpha=0.22)
        d.cylinder(0, 0, 0.09, 0.008, 0.04, liquid, 24, top=0.044)
        d.blob(0.018, 0, 0.135, 0.008, "#C8102E")
        d.cylinder(0.018, 0, 0.14, 0.001, 0.03, "#3E7A2E", 6)
        return
    if vessel == "shot":  # petit verre épais
        d.cylinder(0, 0, 0, 0.018, 0.05, "glass", 16, top=0.021, alpha=0.3)
        d.cylinder(0, 0, 0.01, 0.016, 0.034, liquid, 16, top=0.019, alpha=0.7)
        return
    if vessel == "tumbler":  # verre bas, glaçons
        d.cylinder(0, 0, 0, 0.036, 0.075, "glass", 24, top=0.038, alpha=0.22)
        d.cylinder(0, 0, 0.006, 0.033, 0.04, liquid, 24)
        for k, (x, y) in enumerate(((0.01, 0.008), (-0.012, -0.004), (0.002, -0.014))):
            d.box(x, y, 0.03 + k * 0.006, (0.018, 0.018, 0.018), "#E8F6FA", angle=0.4 * k)
        return
    if vessel == "pint":  # chope de bière, mousse
        d.cylinder(0, 0, 0, 0.035, 0.13, "glass", 24, top=0.04, alpha=0.22)
        d.cylinder(0, 0, 0.004, 0.033, 0.11, liquid, 24, top=0.037)
        d.cylinder(0, 0, 0.114, 0.038, 0.016, "#FBF4E2", 24)
        d.blob(0.045, 0, 0.065, 0.02, "glass", (0.4, 0.3, 1.4))
        return
    if vessel == "hurricane":  # verre tulipe, ombrelle, ananas
        d.cylinder(0, 0, 0, 0.025, 0.005, "glass", 24, alpha=0.3)
        d.cylinder(0, 0, 0.005, 0.02, 0.06, "glass", 24, top=0.032, alpha=0.22)
        d.cylinder(0, 0, 0.065, 0.032, 0.07, "glass", 24, top=0.026, alpha=0.22)
        d.cylinder(0, 0, 0.008, 0.02, 0.115, liquid, 24, top=0.025)
        d.box(0.025, 0, 0.13, (0.02, 0.008, 0.02), "#F2C230")
        d.cylinder(-0.01, 0.0, 0.1, 0.0015, 0.08, "#E8E0D0", 6)
        d.cylinder(-0.01, 0.0, 0.175, 0.03, 0.012, "#E0534C", 12, top=0.002)
        return
    if vessel in ("highball_lime", "highball_orange", "mojito"):  # verre haut, paille, rondelle, menthe
        d.cylinder(0, 0, 0, 0.03, 0.14, "glass", 24, top=0.032, alpha=0.22)
        d.cylinder(0, 0, 0.004, 0.028, 0.115, liquid, 24, alpha=0.85 if vessel != "highball_orange" else 1.0)
        d.cylinder(0.012, 0.0, 0.03, 0.003, 0.15, "#2E9A4E" if vessel == "mojito" else "#E0534C", 8)
        slice_ = "#9BCB4E" if vessel != "highball_orange" else "#F59A3A"
        d.cylinder(0.03, 0, 0.12, 0.018, 0.004, slice_, 16)
        if vessel == "mojito":
            for k in range(5):
                d.blob(-0.008 + 0.006 * k, 0.006 * (k % 2), 0.118, 0.008, "#3E9A4E", (1.0, 0.5, 0.2))
        for k, (x, y) in enumerate(((0.008, 0.006), (-0.01, -0.006))):
            d.box(x, y, 0.08 + k * 0.012, (0.015, 0.015, 0.015), "#E8F6FA", angle=0.5 * k)
        return
    if vessel == "cup":  # tasse de café
        d.cylinder(0, 0, 0, 0.034, 0.06, "cup", 24, top=0.04)
        d.cylinder(0, 0, 0.058, 0.037, 0.004, liquid, 24)
        handle = d.blob(0.045, 0, 0.035, 0.016, "cup", (0.5, 0.3, 1.0))
        return
    radius, height = (0.026, 0.06) if vessel in ("tea", "small") else (0.033, 0.12)
    d.cylinder(0, 0, 0, radius * 0.9, height, "glass", 24, top=radius, alpha=0.22)
    d.cylinder(0, 0, 0.004, radius * 0.86, height * 0.78, liquid, 24, top=radius * 0.95)
    if vessel == "tea":  # mousse du thé à la menthe
        d.cylinder(0, 0, height * 0.78, radius * 0.95, 0.008, "#F3EAD2", 24)


def export(obj, path):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, use_active_scene=True, export_yup=True, export_apply=True,
                              export_animations=False)


ICONS = os.path.join(PROJECT, "assets", "ui", "food")
ICON_SIZE = 256


def render_icons(objects):
    """Une image par plat / boisson pour les fenêtres de choix : vue de trois quarts, fond transparent, lumière douce."""
    scene = bpy.context.scene
    os.makedirs(ICONS, exist_ok=True)
    try:
        scene.render.engine = "BLENDER_EEVEE_NEXT"
    except TypeError:
        try:
            scene.render.engine = "BLENDER_EEVEE"
        except TypeError:
            pass
    scene.render.resolution_x = scene.render.resolution_y = ICON_SIZE
    scene.render.resolution_percentage = 100
    scene.render.film_transparent = True
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    try:
        scene.view_settings.view_transform = "Standard"  # couleurs fidèles aux teintes pastel
    except TypeError:
        pass
    world = scene.world or bpy.data.worlds.new("LifeAfri_FoodWorld")
    scene.world = world
    world.use_nodes = True
    bg = next(n for n in world.node_tree.nodes if n.type == "BACKGROUND")
    bg.inputs["Color"].default_value = (1.0, 0.97, 0.93, 1.0)
    bg.inputs["Strength"].default_value = 0.35
    sun_data = bpy.data.lights.new("FoodSun", "SUN")
    sun_data.energy = 2.2
    sun_data.angle = math.radians(25)  # ombres douces
    sun = bpy.data.objects.new("FoodSun", sun_data)
    sun.rotation_euler = (math.radians(40), math.radians(10), math.radians(-35))
    scene.collection.objects.link(sun)
    cam_data = bpy.data.cameras.new("FoodCam")
    cam_data.type = "ORTHO"
    cam = bpy.data.objects.new("FoodCam", cam_data)
    scene.collection.objects.link(cam)
    scene.camera = cam
    homes = {o.name: o.location.copy() for o in objects}
    for obj in objects:
        for other in objects:
            other.hide_render = other is not obj
        obj.location = (0, 0, 0)
        bpy.context.view_layer.update()
        corners = [obj.matrix_world @ Vector(c) for c in obj.bound_box]
        lo = Vector((min(c.x for c in corners), min(c.y for c in corners), min(c.z for c in corners)))
        hi = Vector((max(c.x for c in corners), max(c.y for c in corners), max(c.z for c in corners)))
        centre = (lo + hi) / 2
        radius = max((hi - lo).length / 2, 0.03)
        direction = Vector((0.0, -1.0, 1.5)).normalized()  # de face, en plongée (comme on regarde son assiette)
        cam.location = centre + direction * radius * 6
        cam.rotation_euler = (-direction).to_track_quat("-Z", "Y").to_euler()
        cam_data.ortho_scale = radius * 2.15
        scene.render.filepath = os.path.join(ICONS, obj.name + ".png")
        bpy.ops.render.render(write_still=True)
        obj.location = homes[obj.name]
    for other in objects:
        other.hide_render = False
    print(f"[Life Afri] {len(objects)} images -> {ICONS}")


def main():
    if bpy.context.window is not None:      # dans Blender ouvert : une scène à part
        scene = bpy.data.scenes.get(SCENE) or bpy.data.scenes.new(SCENE)
        bpy.context.window.scene = scene
    else:                                    # en ligne de commande (blender -b) : la scène courante
        scene = bpy.context.scene
    for obj in list(scene.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
    os.makedirs(OUT, exist_ok=True)
    collection = scene.collection
    made = []
    objects = []
    spacing = 0.4
    items = list(DISHES.items()) + [(k, None) for k in DRINKS]
    for i, (item_id, recipe) in enumerate(items):
        d = Dish(item_id, seed=i * 17 + 3)
        if recipe:
            recipe(d)
        else:
            drink(d, *DRINKS[item_id])
        obj = d.finish(collection)
        export(obj, os.path.join(OUT, item_id + ".glb"))
        obj.location = ((i % 6) * spacing, (i // 6) * spacing, 0.0)  # présentoir pour les voir tous dans Blender
        made.append(item_id)
        objects.append(obj)
    render_icons(objects)
    print(f"[Life Afri] {len(made)} plats et boissons exportés : {OUT}")
    return made


# ---------------------------------------------------------------- vaisselle du service (restaurants)
# Exportée dans assets/props (le jeu la tient en main ou la laisse sur la table) : l'assiette d'un client qui a fini de
# manger (restes de sauce, os, couverts croisés), que le serveur débarrasse.
PROPS = os.path.join(PROJECT, "assets", "props")


def assiette_sale(d):
    top = d.plate()
    for k in range(5):  # traînées de sauce et miettes
        a = d.rng.uniform(0, math.tau)
        r = d.rng.uniform(0.02, 0.08)
        d.blob(r * math.cos(a), r * math.sin(a), top, d.rng.uniform(0.012, 0.022), d.rng.choice(["sauce_peanut", "sauce_palm", "ketchup"]),
               (1.6, 0.9, 0.12))
    d.scatter(9, 0.07, top + 0.002, 0.005, ["rice_white", "fried", "onion"])
    d.blob(0.035, -0.03, top + 0.006, 0.012, "bone", (2.2, 0.6, 0.5))
    # Fourchette et couteau posés en travers (manche argenté).
    d.box(-0.01, 0.0, top + 0.004, (0.19, 0.012, 0.004), "#C9CDD2", angle=0.55)
    d.box(0.01, 0.012, top + 0.004, (0.2, 0.014, 0.004), "#B7BCC2", angle=0.35)


SERVICE = {"assiette_sale": assiette_sale}


def build_service():
    scene = bpy.context.scene
    for obj in list(scene.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
    os.makedirs(PROPS, exist_ok=True)
    for i, (item_id, recipe) in enumerate(SERVICE.items()):
        d = Dish(item_id, seed=900 + i)
        recipe(d)
        obj = d.finish(scene.collection)
        export(obj, os.path.join(PROPS, item_id + ".glb"))
    print(f"[Vivance] vaisselle du service exportée : {PROPS}")


if __name__ == "__main__":
    import sys
    if "service" in sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else False:
        build_service()
    else:
        main()
