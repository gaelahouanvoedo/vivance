"""Socle commun des décors de la ville : palette, construction de maillages, géométrie, lecture du plan de ville.

Repère du jeu : X vers l'est, Z vers le sud (vers le spectateur), Y vers le haut, en mètres.
Dans Blender : X = X du jeu, Y = -Z du jeu, Z = hauteur (l'export glTF « +Y en haut » refait la conversion).
"""
import math
import os
import random
import xml.etree.ElementTree as ET

import bmesh
import bpy
from mathutils import Matrix, Vector, noise

PROJECT = r"c:\Users\GaelAHOUANVOEDO\Desktop\Github\sims-africa"
OUT = os.path.join(PROJECT, "assets", "city")
TUNING = os.path.join(PROJECT, "data", "tuning", "neighborhoods.xml")
SEED = 17

# ---------------------------------------------------------------- palette (sRGB), cohérente avec l'interface
PALETTE = {
    # littoral
    "sea": "#8EC9E8", "shallow": "#B4E0F2", "foam": "#FFFFFF", "sand": "#F2E2B8", "sand_wet": "#E6D3A3",
    "path": "#EDE4D6", "wood": "#B9835A", "wood_dark": "#946746", "white": "#F8F6F2", "lavender": "#A77BC4",
    "boat_a": "#F2A7A1", "boat_b": "#9CC3E6", "boat_c": "#F6D58E",
    # végétation
    "trunk": "#7A5236", "leaf_a": "#5E9F52", "leaf_b": "#78B060", "leaf_c": "#4E8A4C", "blossom": "#E7A6C9",
    "palm": "#6DAA5A", "palm_trunk": "#A8825C", "bush": "#6FA75E", "hedge": "#5F9B55", "grass": "#8DBF6E",
    "dune": "#C2C98C", "soil": "#9A7A5E", "flower_pink": "#F2A7C3", "flower_yellow": "#F6D776",
    "flower_white": "#FFF8EE", "flower_lavender": "#C3A3DE", "flower_coral": "#F4A58C",
    # routes
    "asphalt": "#6E7074", "sidewalk": "#DCD9D3", "kerb": "#C9C6C0", "marking": "#FFFFFF",
    "bike_lane": "#5FA77E",
    # roches
    "rock": "#B9AFA6", "rock_dark": "#9C9189", "rock_moss": "#ADA59A", "stone": "#CFC7BE", "pebble": "#E3DBD0", "moss": "#8DB06A",
    # éclairage
    "lamp_post": "#4A4E53", "lamp": "#FFE7B8",
    # faune
    "gull": "#FFFFFF", "gull_wing": "#C9CED6", "beak": "#F2B35E", "bird": "#9A8676", "bird_breast": "#E9A27A",
    "eye": "#392C43", "butterfly_a": "#F7C1D9", "butterfly_b": "#BFD7F5", "butterfly_c": "#F9E08A",
}
EMISSIVE = {"lamp"}  # verres des lampes : ils brillent la nuit (le moteur module l'émission selon l'heure)
FLOWERS = ("flower_pink", "flower_yellow", "flower_white", "flower_lavender", "flower_coral")

# Côte (coordonnées du jeu x, z), du nord au sud : la mer est à l'ouest.
# Une crique au nord pour le port, une anse sablée face à la plage, une pointe rocheuse au sud avec son phare.
COAST = [(-114, -300), (-113, -160), (-112, -120), (-116, -102), (-114, -88), (-108, -70), (-104, -50),
         (-101, -30), (-101, -5), (-104, 15), (-110, 35), (-118, 55), (-130, 68), (-137, 78), (-129, 90),
         (-116, 102), (-112, 140), (-114, 300)]
CITY_WEST = -99.5        # bord ouest du sol de la ville : le sable s'arrête là
SEA_FAR = -520.0         # la mer s'étend jusqu'à l'horizon
PROMENADE = (3.5, 6.0)   # bords de l'allée de la corniche, en mètres depuis le rivage
SIDEWALK = 0.9           # largeur des trottoirs
PORT_Z = -95.0           # jetée du port, dans la crique du nord
LIGHTHOUSE_Z = 78.0      # phare, sur la pointe rocheuse du sud


def hex_to_linear(value):
    value = value.lstrip("#")
    srgb = [int(value[i:i + 2], 16) / 255 for i in (0, 2, 4)]
    return [c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in srgb] + [1.0]


def _set_input(node, names, value):
    for name in names:
        if name in node.inputs:
            node.inputs[name].default_value = value
            return


# Couleurs de verre transparent (opacité) : vitrines, fenêtres et baies des lieux (on voit l'intérieur meublé).
TRANSPARENT = {"glass_clear": 0.22, "glass": 0.2, "glass_light": 0.18, "glass_dark": 0.32}
# Surfaces d'eau : le matériau s'appelle « EAU_<genre>_<couleur> » et le moteur leur applique son shader d'eau (vagues,
# reflets du ciel et du soleil ; piscine : fond carrelé vu au travers, reflets lumineux au fond ; nature : eau trouble).
WATER = {"sea": "mer", "shallow": "mer", "pool_water": "piscine", "pool_deep": "piscine", "wading_water": "pataugeoire", "water": "piscine",
         "water_deep": "piscine", "zoo_water": "nature", "croc_water": "nature"}
# Sable et roches : matériaux « SOL_<genre>_<couleur> » / « ROCHE_<genre>_<couleur> », détaillés par le moteur (sable :
# rides du vent, grain, débris, scintillement ; sable mouillé : sombre et brillant ; roches : veines, fissures, lichens,
# relief fin, pied plus sombre ; « mousse » : mousse sur le dessus).
MINERAL = {"sand": "SOL_sable", "zoo_sand": "SOL_sable", "sand_play": "SOL_sable", "play_sand": "SOL_sable",
           "sand_wet": "SOL_sablemouille", "rock": "ROCHE_roc", "rock_dark": "ROCHE_roc", "stone": "ROCHE_pierre",
           "pebble": "ROCHE_galet", "rock_moss": "ROCHE_mousse",
           # gazon et routes (détail du moteur : shaders/surface.glsl)
           "lawn": "SOL_gazon", "lawn_stripe": "SOL_gazon", "lawn_dark": "SOL_gazon", "grass_a": "SOL_gazon",
           "grass_b": "SOL_gazon", "zoo_grass": "SOL_gazon", "asphalt": "SOL_asphalte", "asphalt_lot": "SOL_asphalte",
           "asphalt_park": "SOL_asphalte", "apt_road": "SOL_asphalte", "sidewalk": "SOL_trottoir",
           "kerb": "SOL_bordure", "marking": "SOL_marquage",
           # murs et toits des lieux (détail du moteur : shaders/surface.glsl)
           "wall_shop": "MUR_enduit", "orange_wall": "MUR_enduit", "lib_wall": "MUR_enduit", "club_wall": "MUR_enduit",
           "boutique_wall": "MUR_enduit", "zoo_wall": "MUR_enduit", "bar_render": "MUR_enduit", "gym_render": "MUR_enduit",
           "bib_render": "MUR_enduit", "mairie_roof": "MUR_enduit", "apt_roof": "MUR_enduit", "resto_brick": "MUR_brique",
           "mairie_stone": "MUR_pierre", "mairie_stone_light": "MUR_pierre", "mairie_stone_dark": "MUR_pierre",
           "roof_tile": "TOIT_tuiles", "roof_tile_dark": "TOIT_tuiles", "col_roof": "TOIT_tole", "ecole_roof": "TOIT_tole",
           "deco_roof": "TOIT_tole", "roof_green": "TOIT_tole", "roof_green_dark": "TOIT_tole", "roof_blue": "TOIT_tole",
           "roof_museum": "TOIT_tole",
           # sols intérieurs des lieux (joints modélisés à part) et matières des meubles
           "lib_floor": "SOL_parquet", "bar_floor": "SOL_parquet", "carpet_lavender": "SOL_moquette",
           "bar_rug": "SOL_moquette", "boutique_rug": "SOL_moquette", "apt_floor": "SOL_carrelage",
           "bib_floor": "SOL_carrelage", "boutique_floor": "SOL_carrelage", "col_floor": "SOL_carrelage",
           "deco_floor": "SOL_carrelage", "ecole_floor": "SOL_carrelage", "elec_floor": "SOL_carrelage",
           "floor_shop": "SOL_carrelage", "jardin_floor": "SOL_carrelage", "lobby_floor": "SOL_carrelage",
           "museum_floor": "SOL_carrelage", "resto_floor": "SOL_carrelage", "super_floor": "SOL_carrelage",
           "ter_floor": "SOL_carrelage", "ter_floor_dark": "SOL_carrelage", "uni_floor": "SOL_carrelage",
           "club_floor": "SOL_carrelage", "vip_floor": "SOL_carrelage", "gym_floor_zone": "SOL_moquette",
           "marble": "MUR_pierre", "marble_white": "MUR_pierre",
           "wood": "MEUBLE_bois", "wood_dark": "MEUBLE_bois", "fabric_white": "MEUBLE_tissu", "cushion": "MEUBLE_tissu",
           "metal": "MEUBLE_metal", "porcelain": "MEUBLE_ceramique", "basin": "MEUBLE_ceramique",
           # véhicules (voitures, taxi, bus, camionnette, scooter, bateaux, avions) : shadeVehicle dans mesh.frag
           "car_coral": "VEHICULE_carrosserie", "car_sky": "VEHICULE_carrosserie", "car_mint": "VEHICULE_carrosserie",
           "car_lavender": "VEHICULE_carrosserie", "car_cream": "VEHICULE_carrosserie", "taxi": "VEHICULE_carrosserie",
           "taxi_black": "VEHICULE_carrosserie", "bus": "VEHICULE_carrosserie", "van": "VEHICULE_carrosserie",
           "plane_white": "VEHICULE_carrosserie", "plane_belly": "VEHICULE_carrosserie",
           "plane_lilac": "VEHICULE_carrosserie", "plane_lilac_light": "VEHICULE_carrosserie",
           "glass": "VEHICULE_vitre", "glass_light": "VEHICULE_vitre", "glass_dark": "VEHICULE_vitre",
           "plane_window": "VEHICULE_vitre", "tyre": "VEHICULE_pneu",
           "plane_tyre": "VEHICULE_pneu", "chrome": "VEHICULE_chrome", "plane_metal": "VEHICULE_chrome",
           "boat_a": "VEHICULE_coque", "boat_b": "VEHICULE_coque", "boat_c": "VEHICULE_coque", "hull_blue": "VEHICULE_coque",
           "sail": "MEUBLE_tissu",
           # ampoules et verres des lampes : brillent quand la lampe est allumée, ne font pas d'ombre
           "lamp": "LAMPE_lumiere"}
# Couleurs du catalogue de meubles « c_<hex>_<rôle> » (city/mobilier.col) : matière selon le rôle.
FURNITURE_ROLES = {"bois": "MEUBLE_bois", "tissu": "MEUBLE_tissu", "peint": "MEUBLE_peint", "abatjour": "LAMPE_abatjour"}


def material(name):
    if name.startswith("meuble:"):  # meubles détaillés posés à la place des objets Kenney (city/kenney.py REAL)
        from . import kenney
        return kenney.MATERIALS[name]
    if name.startswith("plante:"):  # végétation : matériaux texturés partagés (tools/blender/plantes.py)
        import plantes
        return plantes.material(name[len("plante:"):])
    role = name.rsplit("_", 1)[-1] if name.startswith("c_") else None
    full = f"EAU_{WATER[name]}_{name}" if name in WATER else f"{MINERAL[name]}_{name}" if name in MINERAL else \
        f"{FURNITURE_ROLES[role]}_{name}" if role in FURNITURE_ROLES else "CITY_" + name
    mat = bpy.data.materials.get(full)
    if mat is None:
        mat = bpy.data.materials.new(full)
        mat.use_nodes = True
        bsdf = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
        bsdf.inputs["Base Color"].default_value = hex_to_linear(PALETTE[name])
        bsdf.inputs["Roughness"].default_value = 0.9
        if name in TRANSPARENT:  # verre : exporté en glTF « BLEND », le jeu le dessine par-dessus (on voit au travers)
            _set_input(bsdf, ("Alpha",), TRANSPARENT[name])
            bsdf.inputs["Roughness"].default_value = 0.1
            for attr, value in (("surface_render_method", "BLENDED"), ("blend_method", "BLEND")):
                try:
                    setattr(mat, attr, value)
                except (AttributeError, TypeError):
                    pass
        if name in EMISSIVE:
            _set_input(bsdf, ("Emission Color", "Emission"), hex_to_linear(PALETTE[name]))
            _set_input(bsdf, ("Emission Strength",), 1.0)
    return mat


def to_blender(x, z, y=0.0):
    return Vector((x, -z, y))


class MeshBuilder:
    """Accumule la géométrie d'un ensemble dans de simples listes, converties en un seul maillage à la fin
    (mesh.from_pydata : quelques secondes même pour des milliers d'arbres ; les opérateurs bmesh, eux,
    reparcourent tout le maillage à chaque appel). Pour les animaux, `group` range les sommets dans des
    groupes de sommets (os de l'armature)."""

    def __init__(self, name):
        self.name = name
        self.verts = []
        self.faces = []
        self.face_material = []
        self.vert_group = []
        self.vert_normal = []   # normale imposée par sommet (végétation) ou None
        self.face_uv = []       # coordonnées de texture par coin de face (végétation) ou None
        self.face_smooth = []
        self.materials = []
        self.groups = []
        self.group = None

    def set_group(self, name):
        if name not in self.groups:
            self.groups.append(name)
        self.group = name

    def slot(self, color):
        if color not in self.materials:
            self.materials.append(color)
        return self.materials.index(color)

    def add(self, verts, faces, color):
        """Ajoute des sommets (coordonnées Blender) et des faces (indices locaux, sens trigonométrique vu de
        l'extérieur). Renvoie l'indice du premier sommet."""
        base = len(self.verts)
        index = self.slot(color)
        group = None if self.group is None else self.groups.index(self.group)
        self.verts.extend(verts)
        self.vert_group.extend([group] * len(verts))
        self.vert_normal.extend([None] * len(verts))
        for f in faces:
            self.faces.append(tuple(base + i for i in f))
            self.face_material.append(index)
            self.face_uv.append(None)
            self.face_smooth.append(False)
        return base

    def surface(self, verts, faces, color, uvs=None, normals=None, smooth=False):
        """Géométrie complète (végétation, plantes.py) : sommets Blender, faces, coordonnées de texture par coin,
        normales par sommet, ombrage lisse."""
        base = self.add(verts, faces, color)
        if normals is not None:
            self.vert_normal[base:base + len(verts)] = [Vector(n) for n in normals]
        first = len(self.faces) - len(faces)
        for i in range(len(faces)):
            self.face_smooth[first + i] = smooth
            if uvs is not None:
                self.face_uv[first + i] = uvs[i]

    def _template(self, template, matrix, color):
        verts, faces = template[0], template[1]
        self.add([matrix @ v for v in verts], faces, color)
        if len(template) > 2:   # faces lisses du gabarit (flancs des cylindres, boules)
            first = len(self.faces) - len(faces)
            for i, smooth in enumerate(template[2]):
                self.face_smooth[first + i] = smooth

    def polygon(self, points, y, color):
        area = sum(x0 * -z1 - x1 * -z0 for (x0, z0), (x1, z1) in zip(points, points[1:] + points[:1]))
        pts = points if area > 0 else points[::-1]  # face tournée vers le haut
        self.add([to_blender(x, z, y) for x, z in pts], [tuple(range(len(pts)))], color)

    def face3d(self, points, color):
        """Face libre (points du jeu x, z, y), dans l'ordre donné."""
        self.add([to_blender(x, z, y) for x, z, y in points], [tuple(range(len(points)))], color)

    def quad_strip(self, left, right, y, color):
        for i in range(len(left) - 1):
            self.polygon([left[i], left[i + 1], right[i + 1], right[i]], y, color)

    def box(self, center, size, color, rotation=0.0):
        """Pavé posé sur center (x, z, y du bas), taille (le long de la rotation, en travers, hauteur)."""
        m = Matrix.Translation(to_blender(center[0], center[1], center[2] + size[2] / 2)) @ \
            Matrix.Rotation(rotation, 4, "Z") @ Matrix.Diagonal((size[0], size[1], size[2], 1.0))
        if WATER.get(color) in ("piscine", "pataugeoire"):
            # Eau d'un bassin : le dessus porte des coordonnées 0..1 d'un bord à l'autre ; le moteur en déduit la taille
            # et l'orientation du bassin et dessine ses parois et son fond vus au travers de l'eau (mesh.frag).
            verts, faces = _CUBE
            self.surface([m @ v for v in verts], faces, color, [[(0.0, 0.0)] * 4, [(0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0)]] + [[(0.0, 0.0)] * 4] * 4, None, False)
            return
        self._template(_CUBE, m, color)

    def rbox(self, center, size, color, rotation=0.0, bevel=0.015, segments=2):
        """Pavé aux arêtes arrondies (biseau) : un meuble, pas un bloc. Même placement que box ; ombrage lisse sur les
        arrondis (les grandes faces restent planes)."""
        sx, sy, sz = size
        b = max(0.0, min(bevel, sx * 0.45, sy * 0.45, sz * 0.45))
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=1.0)
        bmesh.ops.scale(bm, vec=Vector((sx, sy, sz)), verts=bm.verts)
        if b > 0.0005:
            bmesh.ops.bevel(bm, geom=list(bm.edges), offset=b, segments=segments, profile=0.5, affect="EDGES")
        m = Matrix.Translation(to_blender(center[0], center[1], center[2] + sz / 2)) @ Matrix.Rotation(rotation, 4, "Z")
        bm.verts.ensure_lookup_table()
        verts = [m @ v.co for v in bm.verts]
        faces = [tuple(v.index for v in f.verts) for f in bm.faces]
        bm.free()
        self.surface(verts, faces, color, None, None, True)

    def segment_box(self, p0, p1, width, height, color, y0=0.0):
        """Pavé allongé de p0 à p1 (coordonnées du jeu x, z)."""
        dx, dz = p1[0] - p0[0], p1[1] - p0[1]
        length = math.hypot(dx, dz)
        if length > 1e-3:
            self.box(((p0[0] + p1[0]) / 2, (p0[1] + p1[1]) / 2, y0), (length, width, height), color,
                     math.atan2(-dz, dx))

    def cone(self, matrix, segments, radius, top_radius, depth, color):
        """Cylindre ou cône d'axe Z local, centré sur l'origine du repère `matrix`."""
        self._template(_cone(segments, radius, top_radius, depth), matrix, color)

    def cylinder(self, base, radius, height, color, segments=8, top_radius=None):
        segments = max(segments, 10 if radius < 0.08 else 16)     # jamais de faux cercle à facettes
        m = Matrix.Translation(to_blender(base[0], base[1], base[2] + height / 2))
        self.cone(m, segments, radius, radius if top_radius is None else top_radius, height, color)

    def blob(self, center, radius, color, squash=(1.0, 1.0, 1.0)):
        """Volume arrondi ; squash dans les axes de Blender (x, y = -z du jeu, hauteur)."""
        m = Matrix.Translation(to_blender(*center)) @ \
            Matrix.Diagonal((squash[0] * radius, squash[1] * radius, squash[2] * radius, 1.0))
        self._template(_sphere(2 if radius < 0.6 else 3, smooth=True), m, color)

    def rock(self, center, radius, color, rng, squash=(1.0, 1.0, 0.65)):
        """Rocher : sphère finement découpée (plus pour les gros blocs), surface bosselée par un bruit fractal à graine
        propre, cassures nettes (plans de clivage qui tranchent la pierre), base aplatie posée au sol ; ombrage lisse.
        Le moteur ajoute veines, fissures, lichens et mousse (matériaux « ROCHE_… »)."""
        c = to_blender(*center)
        m = Matrix.Rotation(rng.uniform(0, math.tau), 3, "Z") @ \
            Matrix.Diagonal((squash[0] * radius, squash[1] * radius, squash[2] * radius))
        verts, faces = _sphere(3 if radius > 1.1 else 2 if radius > 0.3 else 1)
        seed = Vector((rng.uniform(-50, 50), rng.uniform(-50, 50), rng.uniform(-50, 50)))
        planes = []
        for _ in range(rng.randint(3, 6)):
            z = rng.uniform(-0.6, 1.0)
            a = rng.uniform(0, math.tau)
            r = math.sqrt(1 - z * z)
            planes.append((Vector((r * math.cos(a), r * math.sin(a), z)), rng.uniform(0.55, 0.85)))
        floor = c.z - radius * squash[2] * 0.55
        moved = []
        for v in verts:
            d = 1.0 + 0.22 * noise.noise(v * 1.4 + seed) + 0.08 * noise.noise(v * 3.5 + seed * 1.3) + \
                0.03 * noise.noise(v * 8.0 + seed * 0.7)
            p = v * d
            for n, offset in planes:
                k = p.dot(n) - offset
                if k > 0.0:
                    p = p - n * k
            p = c + m @ p
            p.z = max(p.z, floor)
            moved.append(p)
        self.surface(moved, faces, color, None, None, True)

    def finish(self, collection):
        mesh = bpy.data.meshes.new(self.name)
        mesh.from_pydata(self.verts, [], self.faces)
        mesh.polygons.foreach_set("material_index", self.face_material)
        for color in self.materials:
            mesh.materials.append(material(color))
        apply_surface(mesh, self.face_uv, self.vert_normal, self.face_smooth)
        mesh.validate(clean_customdata=False)
        mesh.update()
        obj = bpy.data.objects.new(self.name, mesh)
        for g, group in enumerate(self.groups):
            members = [i for i, vg in enumerate(self.vert_group) if vg == g]
            obj.vertex_groups.new(name=group).add(members, 1.0, "REPLACE")
        collection.objects.link(obj)
        return obj


def apply_surface(mesh, face_uv, vert_normal, face_smooth):
    """Après from_pydata : ombrage (plat par défaut), coordonnées de texture et normales imposées (végétation).
    Les normales sont posées par coin de face : imposée si le sommet en a une, sinon celle de la face (plat) ou du
    sommet (lisse) ; toutes les faces passent alors en « lisse » pour que Blender garde ces normales."""
    has_uv = any(uv is not None for uv in face_uv)
    has_normals = any(n is not None for n in vert_normal)
    mesh.polygons.foreach_set("use_smooth", [bool(s) or has_normals for s in face_smooth])
    if has_uv:
        layer = mesh.uv_layers.new(name="UVMap")
        flat = []
        for poly, uv in zip(mesh.polygons, face_uv):
            if uv is None:
                flat.extend((0.0, 0.0) * poly.loop_total)
            else:
                for u, v in uv:
                    flat.extend((u, v))
        layer.data.foreach_set("uv", flat)
    if has_normals:
        mesh.update()
        loops = mesh.loops
        corner = []
        for poly, smooth in zip(mesh.polygons, face_smooth):
            for li in poly.loop_indices:
                vi = loops[li].vertex_index
                n = vert_normal[vi]
                if n is None:
                    n = mesh.vertices[vi].normal if smooth else poly.normal
                corner.append(tuple(n))
        mesh.normals_split_custom_set(corner)


# ---------------------------------------------------------------- gabarits de formes (sommets, faces)
_CUBE = ([Vector(v) for v in ((-.5, -.5, -.5), (.5, -.5, -.5), (.5, .5, -.5), (-.5, .5, -.5),
                              (-.5, -.5, .5), (.5, -.5, .5), (.5, .5, .5), (-.5, .5, .5))],
         [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)])
_CACHE = {}


def _cone(segments, r1, r2, depth):
    key = ("cone", segments, round(r1, 4), round(r2, 4), round(depth, 4))
    if key not in _CACHE:
        # Flancs lisses avec leurs propres sommets (la normale reste radiale), couvercles plats à part.
        ring = [(math.cos(i / segments * math.tau), math.sin(i / segments * math.tau)) for i in range(segments)]
        n = segments
        verts = [Vector((r1 * c, r1 * s, -depth / 2)) for c, s in ring]                 # 0 : bas des flancs
        faces, smooth = [], []
        if r2 <= 1e-4:
            verts.append(Vector((0.0, 0.0, depth / 2)))
            faces += [(i, (i + 1) % n, n) for i in range(n)]
            smooth += [True] * n
            base = len(verts)
        else:
            verts += [Vector((r2 * c, r2 * s, depth / 2)) for c, s in ring]             # n : haut des flancs
            faces += [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)]
            smooth += [True] * n
            base = len(verts)
            verts += [Vector((r2 * c, r2 * s, depth / 2)) for c, s in ring]             # dessus
            faces.append(tuple(range(base, base + n)))
            smooth.append(False)
            base = len(verts)
        verts += [Vector((r1 * c, r1 * s, -depth / 2)) for c, s in ring]                # fond
        faces.append(tuple(reversed(range(base, base + n))))
        smooth.append(False)
        _CACHE[key] = (verts, faces, smooth)
    return _CACHE[key]


def _sphere(subdivisions=1, smooth=False):
    """Icosphère de rayon 1 (calculée une fois par finesse avec bmesh, puis réutilisée) ; smooth : faces lisses."""
    key = ("sphere", subdivisions, smooth)
    if key not in _CACHE:
        bm = bmesh.new()
        bmesh.ops.create_icosphere(bm, subdivisions=subdivisions, radius=1.0)
        bm.verts.index_update()
        faces = [tuple(v.index for v in f.verts) for f in bm.faces]
        _CACHE[key] = ([v.co.copy() for v in bm.verts], faces) + (([True] * len(faces),) if smooth else ())
        bm.free()
    return _CACHE[key]


class Spacing:
    """Évite que deux éléments décoratifs se chevauchent (grille de hachage, rayon par élément)."""

    def __init__(self, cell=4.0):
        self.cell = cell
        self.grid = {}

    def _key(self, x, z):
        return int(math.floor(x / self.cell)), int(math.floor(z / self.cell))

    def free(self, x, z, radius):
        kx, kz = self._key(x, z)
        for i in range(kx - 2, kx + 3):
            for j in range(kz - 2, kz + 3):
                for ox, oz, r in self.grid.get((i, j), ()):
                    if math.hypot(x - ox, z - oz) < radius + r:
                        return False
        return True

    def take(self, x, z, radius):
        if not self.free(x, z, radius):
            return False
        self.grid.setdefault(self._key(x, z), []).append((x, z, radius))
        return True


# ---------------------------------------------------------------- géométrie
def coast_x(z):
    """Abscisse de la côte à une profondeur z (interpolation linéaire)."""
    for (x0, z0), (x1, z1) in zip(COAST, COAST[1:]):
        if z0 <= z <= z1:
            t = (z - z0) / (z1 - z0) if z1 != z0 else 0.0
            return x0 + (x1 - x0) * t
    return COAST[0][0] if z < COAST[0][1] else COAST[-1][0]


def resample(points, step):
    """Points régulièrement espacés le long d'une ligne brisée."""
    out = []
    for (x0, z0), (x1, z1) in zip(points, points[1:]):
        n = max(1, int(math.hypot(x1 - x0, z1 - z0) / step))
        for i in range(n):
            t = i / n
            out.append((x0 + (x1 - x0) * t, z0 + (z1 - z0) * t))
    out.append(points[-1])
    return out


def offset_coast(distance, step=4.0):
    """Ligne parallèle à la côte, décalée vers la terre (distance > 0) ou vers la mer (< 0)."""
    return [(coast_x(z) + distance, z) for _x, z in resample(COAST, step)]


def seafront_runs(width, min_points=4):
    """Tronçons de côte où la bande de terre entre la mer et la ville fait au moins « width » mètres
    (listes de points de côte consécutifs, du nord au sud)."""
    runs, current = [], []
    for x, z in resample(COAST, 2.0):
        if x + width <= CITY_WEST - 0.3 and abs(z) <= 250:
            current.append((x, z))
        else:
            if len(current) >= min_points:
                runs.append(current)
            current = []
    if len(current) >= min_points:
        runs.append(current)
    return runs


def lighthouse():
    return coast_x(LIGHTHOUSE_Z) + 7.0, LIGHTHOUSE_Z


def distance_to_polyline(p, points):
    best = 1e9
    for (x0, z0), (x1, z1) in zip(points, points[1:]):
        dx, dz = x1 - x0, z1 - z0
        length2 = dx * dx + dz * dz or 1e-6
        t = max(0.0, min(1.0, ((p[0] - x0) * dx + (p[1] - z0) * dz) / length2))
        best = min(best, math.hypot(p[0] - (x0 + dx * t), p[1] - (z0 + dz * t)))
    return best


# ---------------------------------------------------------------- plan de la ville (neighborhoods.xml)
class Road:
    def __init__(self, points, width):
        self.points = points
        self.half = width / 2

    def segments(self):
        for p0, p1 in zip(self.points, self.points[1:]):
            dx, dz = p1[0] - p0[0], p1[1] - p0[1]
            length = math.hypot(dx, dz)
            if length > 1e-3:
                yield p0, p1, (dx / length, dz / length), length


class City:
    """Parcelles et routes lues dans data/tuning/neighborhoods.xml : les décors s'adaptent tout seuls au plan."""

    def __init__(self):
        city = ET.parse(TUNING).getroot().find("Neighborhood")
        self.half = (float(city.get("width")) / 2, float(city.get("depth")) / 2)
        decor = city.find("Decor")
        forest = decor.find("Forest")
        self.margin = float(forest.get("margin", 170)) if forest is not None else 170.0
        self.lots = []
        for l in city.iter("Lot"):
            buildings = [{"w": float(b.get("w", 8)), "d": float(b.get("d", 8)), "floors": int(b.get("floors", 1)),
                          "wall": b.get("wall", "#F3E6CF"), "roof": b.get("roof", "#9A7BB8"),
                          "roof_type": b.get("roof_type", "gable"), "ox": float(b.get("offset_x", 0)),
                          "oz": float(b.get("offset_z", 0))} for b in l.iter("Building")]
            self.lots.append({"id": l.get("id"), "kind": l.get("kind"), "house_model": l.get("house_model", ""),
                              "x": float(l.get("x")), "z": float(l.get("z")),
                              "w": float(l.get("w")), "d": float(l.get("d")), "buildings": buildings,
                              "features": [f.get("type") for f in l.iter("Feature")]})
        self.roads = []
        for r in decor.iter("Road"):
            pts = [tuple(float(v) for v in p.split(",")) for p in r.get("points").split()]
            self.roads.append(Road(self._extend(pts), float(r.get("width", 6))))

    def _extend(self, points):
        """Les routes qui touchent le bord de la ville continuent dans la forêt (comme dans le moteur)."""
        pts = list(points)

        def push(end, prev):
            if abs(end[0]) >= self.half[0] - 1 or abs(end[1]) >= self.half[1] - 1:
                dx, dz = end[0] - prev[0], end[1] - prev[1]
                n = math.hypot(dx, dz) or 1.0
                return end[0] + dx / n * (self.margin + 10), end[1] + dz / n * (self.margin + 10)
            return end
        if len(pts) >= 2:
            pts[0] = push(pts[0], pts[1])
            pts[-1] = push(pts[-1], pts[-2])
        return pts

    def lot(self, lot_id):
        return next(l for l in self.lots if l["id"] == lot_id)

    def inside(self, p, pad=0.0):
        return abs(p[0]) <= self.half[0] - pad and abs(p[1]) <= self.half[1] - pad and p[0] >= CITY_WEST + pad

    def lot_clearance(self, p):
        """Distance au bord de la parcelle la plus proche (négative à l'intérieur d'une parcelle)."""
        best = 1e9
        for lot in self.lots:
            dx = abs(p[0] - lot["x"]) - lot["w"] / 2
            dz = abs(p[1] - lot["z"]) - lot["d"] / 2
            outside = math.hypot(max(dx, 0.0), max(dz, 0.0))
            best = min(best, outside + min(max(dx, dz), 0.0))
        return best

    def road_clearance(self, p, skip=None):
        """Distance au bord de chaussée le plus proche (négative sur la chaussée)."""
        best = 1e9
        for i, road in enumerate(self.roads):
            if i != skip:
                best = min(best, distance_to_polyline(p, road.points) - road.half)
        return best

    def on_land(self, p, margin=0.0):
        return p[0] >= coast_x(p[1]) + margin

    def in_forest(self, p, pad=1.0):
        """Ceinture boisée : hors de la ville, sur la terre ferme, dans la marge de forêt."""
        outer = (self.half[0] + self.margin, self.half[1] + self.margin)
        return (abs(p[0]) <= outer[0] and abs(p[1]) <= outer[1]
                and not (abs(p[0]) < self.half[0] + pad and abs(p[1]) < self.half[1] + pad))

    def random_forest_point(self, rng):
        outer = (self.half[0] + self.margin, self.half[1] + self.margin)
        return rng.uniform(-outer[0], outer[0]), rng.uniform(-outer[1], outer[1])

    def crossings(self):
        """Carrefours : (point, route i, route j) pour chaque croisement ou raccord en T."""
        out = []
        for i, a in enumerate(self.roads):
            for j in range(i + 1, len(self.roads)):
                b = self.roads[j]
                for p0, _p1, da, la in a.segments():
                    for q0, _q1, db, lb in b.segments():
                        den = da[0] * db[1] - da[1] * db[0]
                        if abs(den) < 1e-6:
                            continue
                        wx, wz = q0[0] - p0[0], q0[1] - p0[1]
                        t = (wx * db[1] - wz * db[0]) / den
                        u = (wx * da[1] - wz * da[0]) / den
                        if -b.half - 0.5 <= t <= la + b.half + 0.5 and -a.half - 0.5 <= u <= lb + a.half + 0.5:
                            out.append(((p0[0] + da[0] * t, p0[1] + da[1] * t), i, j))
        return out


def rng_for(offset):
    return random.Random(SEED + offset)


def poster(collection, f, lx, lz, y, w, h, image_id, folder=("ui", "posters")):
    """Affiche ou tableau : plan texturé (assets/<folder>/<image_id>.png ; affiches : tools/posters, tableaux :
    tools/art) collé sur un mur, centré en lx, au repère f (face tournée vers +lz), du bas y, largeur w, hauteur h.
    Sans image : un aplat gris."""
    import os
    root = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
    path = os.path.join(root, "assets", *folder, image_id + ".png")
    corners = [f.at(lx - w / 2, lz), f.at(lx + w / 2, lz)]
    verts = [to_blender(corners[0][0], corners[0][1], y), to_blender(corners[1][0], corners[1][1], y),
             to_blender(corners[1][0], corners[1][1], y + h), to_blender(corners[0][0], corners[0][1], y + h)]
    mesh = bpy.data.meshes.new("Affiche_" + image_id)
    mesh.from_pydata(verts, [], [(0, 1, 2, 3)])
    uv = mesh.uv_layers.new(name="UVMap")
    for loop, (u, v) in zip(mesh.loops, ((0, 0), (1, 0), (1, 1), (0, 1))):
        uv.data[loop.index].uv = (u, v)
    mat = bpy.data.materials.new("Affiche_" + image_id)
    mat.use_nodes = True
    bsdf = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    bsdf.inputs["Roughness"].default_value = 0.6
    if os.path.exists(path):
        tex = mat.node_tree.nodes.new("ShaderNodeTexImage")
        tex.image = bpy.data.images.load(path, check_existing=True)
        mat.node_tree.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    else:
        bsdf.inputs["Base Color"].default_value = (0.6, 0.6, 0.6, 1.0)
    mesh.materials.append(mat)
    obj = bpy.data.objects.new("Affiche_" + image_id, mesh)
    collection.objects.link(obj)
    return obj
