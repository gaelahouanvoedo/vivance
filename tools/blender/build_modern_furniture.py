"""Meubles modernes modélisés pour Life Afri (remplacent les volumes assemblés de tools/blender/city/mobilier.py).

  blender -b --factory-startup --python tools/blender/build_modern_furniture.py -- [sortie|-] [aperçus|-] [ids...]

Modélisation : boîtes aux arêtes biseautées (bevel, 2 à 4 segments : les arêtes accrochent la lumière comme un vrai
meuble), coussins arrondis, pieds fuselés, poignées, et matières scannées de Poly Haven (CC0, couleur seulement :
tools/library/fetch_polyhaven.py -> assets/source/library/polyhaven/textures) posées en projection « boîte » à leur
taille réelle (le grain du bois ne s'étire pas). Matériaux nommés pour le moteur : MEUBLE_bois / tissu / peint / metal /
ceramique (brillance et détail), LAMPE_ (abat-jour lumineux), CITY_screen (écran).

Repère Blender : X largeur, -Y = devant (le dos contre le fond de l'emprise, +Y), Z en haut ; sol à 0. Les cotes d'usage
reprennent celles du jeu (build_catalog.xml : assise, matelas, plan de travail ; écran de la télé où LiveMode dessine
l'image : 1,14 × 0,61 m, de 0,69 à 1,30 m, plan à 0,228 m derrière le centre).
"""
import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gammes  # noqa: E402  (gammes de meubles : formes, prix, coloris ; lits.py, sieges.py…)

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
TEX = os.path.join(ROOT, "assets", "source", "library", "polyhaven", "textures")

# ----------------------------------------------------------------------------------------------- matériaux
# nom -> (couleur RVB 0..1, texture ou None, taille d'un carreau de texture en m[, teinte]). Avec une teinte, la texture
# est ramenée à sa luminance puis teintée (on garde le grain du tissu scanné, dans une couleur de maison) : copie dans
# assets/source/library/polyhaven/textures/teintes/.
MATERIALS = {
    "MEUBLE_bois_clair": ((1.0, 1.0, 1.0), "ash_veneer.jpg", 1.0),
    "MEUBLE_bois_noyer": ((1.0, 1.0, 1.0), "american_walnut_veneer.jpg", 1.0),
    "MEUBLE_tissu_canape": ((1.0, 1.0, 1.0), "jersey_melange.jpg", 0.5, (0.80, 0.75, 0.67)),
    "MEUBLE_tissu_drap": ((1.0, 1.0, 1.0), "cotton_jersey.jpg", 0.5),
    "MEUBLE_tissu_plaid": ((1.0, 1.0, 1.0), "gingham_check.jpg", 0.6),
    "MEUBLE_tissu_coussin": ((1.0, 1.0, 1.0), "fabric_pattern_07.jpg", 0.4, (0.78, 0.45, 0.32)),
    "MEUBLE_tissu_cuir_blanc": ((1.0, 1.0, 1.0), "leather_white.jpg", 0.6),
    "MEUBLE_ceramique_marbre": ((1.0, 1.0, 1.0), "vivance_marbre.jpg", 1.2),  # tools/art/paint_marble.py
    "MEUBLE_peint_blanc": ((0.93, 0.92, 0.9), None, 1.0),
    "MEUBLE_peint_creme": ((0.9, 0.86, 0.79), None, 1.0),
    "MEUBLE_peint_sauge": ((0.62, 0.7, 0.62), None, 1.0),
    "MEUBLE_metal_inox": ((0.72, 0.73, 0.75), None, 1.0),
    "MEUBLE_metal_noir": ((0.08, 0.08, 0.09), None, 1.0),
    "MEUBLE_ceramique_blanc": ((0.95, 0.95, 0.94), None, 1.0),
    "CITY_dark": ((0.05, 0.05, 0.06), None, 1.0),
    "CITY_mirror": ((0.82, 0.86, 0.9), None, 1.0),
    "VEHICULE_vitre_douche": ((0.85, 0.92, 0.95), None, 1.0),  # verre clair (transparent : alpha 0,25)
    "MEUBLE_peint_carreau": ((0.9, 0.9, 0.88), None, 1.0),
    "MEUBLE_peint_bleu_bebe": ((0.72, 0.82, 0.9), None, 1.0),
    # salle de sport
    "MEUBLE_metal_gris": ((0.32, 0.33, 0.35), None, 1.0),
    "MEUBLE_metal_fonte": ((0.12, 0.12, 0.13), None, 1.0),
    "MEUBLE_tissu_skai_noir": ((0.06, 0.06, 0.07), None, 1.0),
    "MEUBLE_peint_caoutchouc": ((0.07, 0.07, 0.08), None, 1.0),
    "MEUBLE_peint_orange": ((0.93, 0.45, 0.13), None, 1.0),
    "MEUBLE_peint_rouge": ((0.78, 0.16, 0.14), None, 1.0),
    "MEUBLE_peint_bleu": ((0.16, 0.36, 0.7), None, 1.0),
    "MEUBLE_peint_jaune": ((0.93, 0.76, 0.16), None, 1.0),
    "MEUBLE_peint_vert": ((0.2, 0.55, 0.3), None, 1.0),
    "CITY_screen": ((0.02, 0.025, 0.03), None, 1.0),
    "MEUBLE_peint_ardoise": ((0.11, 0.2, 0.16), None, 1.0),  # tableau à craie
    "MEUBLE_peint_carton": ((0.62, 0.48, 0.32), None, 1.0),  # boîtes d'archives
    "MEUBLE_peint_piano": ((0.015, 0.015, 0.018), None, 1.0),  # laque noire
    "MEUBLE_metal_laiton": ((0.78, 0.6, 0.3), None, 1.0),
    "LAMPE_reglette": ((1.0, 0.92, 0.78), None, 1.0),       # réglette lumineuse le soir
    "LAMPE_abatjour_lin": ((0.96, 0.93, 0.86), None, 1.0),
    "LAMPE_frigo": ((0.95, 0.97, 1.0), None, 1.0),           # lumière du réfrigérateur (allumée porte ouverte)
    "MEUBLE_peint_interieur_frigo": ((0.9, 0.92, 0.93), None, 1.0),
    "MEUBLE_peint_livre_a": ((0.55, 0.22, 0.2), None, 1.0),
    "MEUBLE_peint_livre_b": ((0.2, 0.32, 0.45), None, 1.0),
    "MEUBLE_peint_livre_c": ((0.85, 0.75, 0.55), None, 1.0),
    "MEUBLE_peint_livre_d": ((0.3, 0.45, 0.35), None, 1.0),
}


MATERIALS.update(gammes.materials())


def tinted(texture, tint):
    """Copie teintée préparée par tools/library/fetch_polyhaven.py (TINTS)."""
    out = os.path.join(TEX, "teintes", "%s_%02x%02x%02x.jpg" % (texture.rsplit(".", 1)[0], *(int(c * 255) for c in tint)))
    if not os.path.exists(out):
        raise RuntimeError("texture teintée absente (lancer tools/library/fetch_polyhaven.py) : " + out)
    return bpy.data.images.load(out, check_existing=True)


def material(name):
    if name in bpy.data.materials:
        return bpy.data.materials[name]
    color, texture = MATERIALS[name][0], MATERIALS[name][1]
    tint = MATERIALS[name][3] if len(MATERIALS[name]) > 3 else None
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    bsdf = next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    bsdf.inputs["Base Color"].default_value = (*color, 1.0)
    bsdf.inputs["Roughness"].default_value = 0.55
    if name.startswith("VEHICULE_vitre"):  # verre : transparent (mélangé), le moteur le dessine en dernier
        bsdf.inputs["Alpha"].default_value = 0.25
        try:
            m.surface_render_method = "BLENDED"
        except AttributeError:
            m.blend_method = "BLEND"
    if texture:
        img = m.node_tree.nodes.new("ShaderNodeTexImage")
        img.image = tinted(texture, tint) if tint else bpy.data.images.load(os.path.join(TEX, texture), check_existing=True)
        m.node_tree.links.new(img.outputs["Color"], bsdf.inputs["Base Color"])
    return m


# ----------------------------------------------------------------------------------------------- géométrie
class Piece:
    """Les morceaux d'un meuble (bmesh par matériau), réunis à la fin en un seul objet."""

    def __init__(self, name, detail=1.0):
        self.name = name
        self.parts = []  # (bmesh, nom du matériau)
        self.detail = detail  # < 1 : moins de segments (petits objets posés par dizaines dans les lieux)

    def add(self, bm, mat):
        self.parts.append((bm, mat))
        return bm

    def box(self, x0, y0, z0, x1, y1, z1, mat, bevel=0.01, segments=3):
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=1.0)
        bmesh.ops.scale(bm, vec=Vector((x1 - x0, y1 - y0, z1 - z0)), verts=bm.verts)
        bmesh.ops.translate(bm, vec=Vector(((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2)), verts=bm.verts)
        b = min(bevel, (x1 - x0) * 0.45, (y1 - y0) * 0.45, (z1 - z0) * 0.45)
        segments = max(1, round(segments * self.detail))
        if b > 0.0005:
            bmesh.ops.bevel(bm, geom=list(bm.edges), offset=b, segments=segments, profile=0.5, affect="EDGES")
        return self.add(bm, mat)

    def cushion(self, x0, y0, z0, x1, y1, z1, mat, round_=0.06):
        """Coussin : arêtes très arrondies et faces légèrement bombées."""
        bm = self.box(x0, y0, z0, x1, y1, z1, mat, bevel=round_, segments=5)
        cz = (z0 + z1) / 2
        hz = (z1 - z0) / 2
        cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
        hx, hy = (x1 - x0) / 2, (y1 - y0) / 2
        for v in bm.verts:  # bombé : le milieu des faces ressort un peu
            u = 1.0 - min(1.0, ((v.co.x - cx) / hx) ** 2)
            w = 1.0 - min(1.0, ((v.co.y - cy) / hy) ** 2)
            v.co.z = cz + (v.co.z - cz) * (1.0 + 0.12 * u * w)
        return bm

    def cylinder(self, x, y, z0, z1, r0, r1, mat, segments=20, axis="Z"):
        bm = bmesh.new()
        segments = max(8, round(segments * self.detail))
        bmesh.ops.create_cone(bm, cap_ends=True, segments=segments, radius1=r0, radius2=r1, depth=z1 - z0)
        bmesh.ops.translate(bm, vec=Vector((0, 0, (z0 + z1) / 2)), verts=bm.verts)
        if axis == "X":
            bmesh.ops.rotate(bm, cent=Vector((0, 0, 0)), matrix=Matrix.Rotation(math.pi / 2, 3, "Y"), verts=bm.verts)
        elif axis == "Y":
            bmesh.ops.rotate(bm, cent=Vector((0, 0, 0)), matrix=Matrix.Rotation(math.pi / 2, 3, "X"), verts=bm.verts)
        bmesh.ops.translate(bm, vec=Vector((x, y, 0)) if axis == "Z" else Vector((x, y, z0)), verts=bm.verts)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        return self.add(bm, mat)

    def sphere(self, x, y, z, r, mat, squash=1.0, segments=16):
        bm = bmesh.new()
        segments = max(8, round(segments * self.detail))
        bmesh.ops.create_uvsphere(bm, u_segments=segments, v_segments=max(6, segments // 2), radius=r)
        bmesh.ops.scale(bm, vec=Vector((1.0, 1.0, squash)), verts=bm.verts)
        bmesh.ops.translate(bm, vec=Vector((x, y, z)), verts=bm.verts)
        return self.add(bm, mat)

    def bar(self, a, b, r, mat, segments=12):
        """Tube droit de a à b (points 3D)."""
        a, b = Vector(a), Vector(b)
        d = b - a
        segments = max(6, round(segments * self.detail))
        bm = bmesh.new()
        bmesh.ops.create_cone(bm, cap_ends=True, segments=segments, radius1=r, radius2=r, depth=d.length)
        q = Vector((0, 0, 1)).rotation_difference(d.normalized())
        bmesh.ops.rotate(bm, cent=Vector((0, 0, 0)), matrix=q.to_matrix(), verts=bm.verts)
        bmesh.ops.translate(bm, vec=(a + b) / 2, verts=bm.verts)
        return self.add(bm, mat)

    def disc(self, x, y, z, r, depth, mat, segments=28):
        """Disque vertical d'axe X (disques de fonte, volants d'inertie)."""
        bm = self.cylinder(0.0, 0.0, -depth / 2, depth / 2, r, r, mat, segments, axis="X")
        # cylinder() décale de z0 après rotation (axe X) : on compense pour centrer le disque en (x, y, z).
        bmesh.ops.translate(bm, vec=Vector((x, y, z + depth / 2)), verts=bm.verts)
        return bm

    def handle(self, x, y, z, length, vertical, mat="MEUBLE_metal_inox"):
        """Poignée barre : une tige et ses deux pattes."""
        if vertical:
            self.box(x - 0.008, y - 0.035, z - length / 2, x + 0.008, y - 0.02, z + length / 2, mat, 0.006)
            for dz in (-length / 2 + 0.01, length / 2 - 0.01):
                self.box(x - 0.006, y - 0.03, z + dz - 0.006, x + 0.006, y + 0.002, z + dz + 0.006, mat, 0.003)
        else:
            self.box(x - length / 2, y - 0.035, z - 0.008, x + length / 2, y - 0.02, z + 0.008, mat, 0.006)
            for dx in (-length / 2 + 0.01, length / 2 - 0.01):
                self.box(x + dx - 0.006, y - 0.03, z - 0.006, x + dx + 0.006, y + 0.002, z + 0.006, mat, 0.003)

    def prism(self, points, z0, z1, mat):
        """Volume droit à contour quelconque (points (x, y) dans le sens trigonométrique), de z0 à z1."""
        bm = bmesh.new()
        bottom = [bm.verts.new((x, y, z0)) for x, y in points]
        top = [bm.verts.new((x, y, z1)) for x, y in points]
        bm.faces.new(list(reversed(bottom)))
        bm.faces.new(top)
        n = len(points)
        for i in range(n):
            j = (i + 1) % n
            bm.faces.new((bottom[i], bottom[j], top[j], top[i]))
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        return self.add(bm, mat)

    def build(self):
        """Un seul objet : chaque morceau avec son matériau, UV en projection boîte à la taille réelle."""
        mesh = bpy.data.meshes.new("Meuble_" + self.name)
        out = bmesh.new()
        mats = []
        for bm, mat in self.parts:
            if mat not in mats:
                mats.append(mat)
            index = mats.index(mat)
            tile = MATERIALS[mat][2]
            uv = bm.loops.layers.uv.verify()
            for f in bm.faces:
                f.material_index = index
                n = f.normal
                a = max(range(3), key=lambda i: abs(n[i]))
                for loop in f.loops:
                    co = loop.vert.co
                    u, v = ((co.y, co.z) if a == 0 else (co.x, co.z) if a == 1 else (co.x, co.y))
                    loop[uv].uv = (u / tile, v / tile)
            tmp = bpy.data.meshes.new("tmp")
            bm.to_mesh(tmp)
            out.from_mesh(tmp)
            bpy.data.meshes.remove(tmp)
            bm.free()
        out.to_mesh(mesh)
        out.free()
        for m in mats:
            mesh.materials.append(material(m))
        for poly in mesh.polygons:
            poly.use_smooth = True
        # Arêtes vives au-delà de 40° (dessus d'un cylindre, angle d'une boîte sans biseau) : sans elles, l'ombrage lissé
        # bombe les faces planes. Les arrondis des biseaux (3 segments : 30° chacun) restent lisses.
        try:
            mesh.set_sharp_from_angle(angle=math.radians(40))
        except AttributeError:  # Blender < 4.1
            mesh.use_auto_smooth = True
            mesh.auto_smooth_angle = math.radians(40)
        obj = bpy.data.objects.new("Meuble_" + self.name, mesh)
        bpy.context.scene.collection.objects.link(obj)
        return obj


# ----------------------------------------------------------------------------------------------- meubles
def fridge(p):
    """Réfrigérateur combiné blanc : congélateur en bas, réfrigérateur en haut. Caisse creuse avec son intérieur
    (parois claires, clayettes de verre, bac à légumes, lumière, quelques courses) ; les deux portes sont des pièces à
    part, montées sur charnière à gauche (le jeu les ouvre quand on se sert : <id>.parts.json)."""
    W, D, H = 0.66, 0.66, 1.82
    y0, y1 = 0.495 - D, 0.495        # devant (porte fermée contre la caisse), fond contre le mur
    t = 0.04                         # épaisseur des parois
    split = 0.72                     # séparation congélateur / réfrigérateur
    front = y0 + 0.05                # face avant de la caisse (les portes font 5 cm)
    shell, liner = "MEUBLE_peint_blanc", "MEUBLE_peint_interieur_frigo"
    # Caisse : côtés, dessus, dessous, fond, séparation (arêtes avant arrondies).
    p.box(-W / 2, front, 0.06, -W / 2 + t, y1, H, shell, 0.012)
    p.box(W / 2 - t, front, 0.06, W / 2, y1, H, shell, 0.012)
    p.box(-W / 2, front, H - t, W / 2, y1, H, shell, 0.012)
    p.box(-W / 2, front, 0.06, W / 2, y1, 0.06 + t, shell, 0.012)
    p.box(-W / 2, y1 - t, 0.06, W / 2, y1, H, shell, 0.006)
    p.box(-W / 2 + t, front, split - 0.025, W / 2 - t, y1 - t, split + 0.025, shell, 0.006)
    p.box(-W / 2 + 0.02, y0 + 0.07, 0.0, W / 2 - 0.02, y0 + 0.12, 0.06, "CITY_dark", 0.005)  # socle
    # Intérieur : parois claires (un peu en retrait), lumière en haut, clayettes de verre, bac à légumes.
    xi0, xi1, yi1 = -W / 2 + t + 0.004, W / 2 - t - 0.004, y1 - t - 0.004
    p.box(xi0, front + 0.01, split + 0.03, xi0 + 0.003, yi1, H - t, liner, 0.0)
    p.box(xi1 - 0.003, front + 0.01, split + 0.03, xi1, yi1, H - t, liner, 0.0)
    p.box(xi0, yi1 - 0.003, split + 0.03, xi1, yi1, H - t, liner, 0.0)
    p.box(xi0, yi1 - 0.003, 0.06 + t, xi1, yi1, split - 0.03, liner, 0.0)
    p.box(-0.12, front + 0.15, H - t - 0.025, 0.12, front + 0.3, H - t, "LAMPE_frigo", 0.008)
    for z in (split + 0.28, split + 0.58, split + 0.86):
        p.box(xi0, front + 0.02, z, xi1, yi1, z + 0.006, "VEHICULE_vitre_douche", 0.0)
    p.box(xi0 + 0.01, front + 0.03, split + 0.03, xi1 - 0.01, yi1 - 0.01, split + 0.24, "VEHICULE_vitre_douche", 0.01)
    for z in (0.3, 0.52):  # tiroirs du congélateur
        p.box(xi0 + 0.01, front + 0.02, z - 0.2, xi1 - 0.01, yi1 - 0.02, z, "MEUBLE_peint_interieur_frigo", 0.01)
    # Quelques courses : bouteilles, pots, boîtes (couleurs franches, pas de marque).
    z = split + 0.286
    p.cylinder(-0.17, front + 0.2, z, z + 0.24, 0.035, 0.035, "MEUBLE_peint_vert", 16)
    p.cylinder(-0.17, front + 0.2, z + 0.24, z + 0.28, 0.015, 0.012, "MEUBLE_peint_blanc", 12)
    p.box(-0.06, front + 0.12, z, 0.08, front + 0.26, z + 0.09, "MEUBLE_peint_rouge", 0.01)
    p.cylinder(0.17, front + 0.18, z, z + 0.11, 0.05, 0.05, "MEUBLE_peint_jaune", 16)
    z = split + 0.586
    p.box(-0.2, front + 0.1, z, -0.02, front + 0.3, z + 0.07, "MEUBLE_peint_bleu", 0.01)
    p.cylinder(0.12, front + 0.16, z, z + 0.15, 0.045, 0.045, "MEUBLE_peint_orange", 16)
    for i in range(3):  # légumes dans le bac
        p.sphere(-0.15 + i * 0.13, front + 0.2, split + 0.1, 0.055, ("MEUBLE_peint_vert", "MEUBLE_peint_rouge", "MEUBLE_peint_orange")[i], 0.9, 12)

    def door(name, z0, z1, handle_z, handle_len, bins):
        """Porte : panneau extérieur, joint, contre-porte claire et balconnets ; repère du réfrigérateur, charnière
        à gauche sur le devant (-W/2, y0)."""
        d = Piece("fridge_" + name)
        d.box(-W / 2, y0, z0, W / 2, y0 + 0.035, z1, shell, 0.02)
        g0, g1 = y0 + 0.035, y0 + 0.05   # joint : un cadre de caoutchouc sur le pourtour
        d.box(-W / 2 + 0.015, g0, z0 + 0.015, -W / 2 + 0.03, g1, z1 - 0.015, "CITY_dark", 0.003)
        d.box(W / 2 - 0.03, g0, z0 + 0.015, W / 2 - 0.015, g1, z1 - 0.015, "CITY_dark", 0.003)
        d.box(-W / 2 + 0.015, g0, z0 + 0.015, W / 2 - 0.015, g1, z0 + 0.03, "CITY_dark", 0.003)
        d.box(-W / 2 + 0.015, g0, z1 - 0.03, W / 2 - 0.015, g1, z1 - 0.015, "CITY_dark", 0.003)
        d.box(-W / 2 + 0.035, g0, z0 + 0.035, W / 2 - 0.035, y0 + 0.048, z1 - 0.035, liner, 0.004)   # contre-porte
        d.handle(W / 2 - 0.06, y0, handle_z, handle_len, True)
        for bz in bins:  # balconnets : fond et rebord, ils entrent dans la caisse porte fermée (entre les clayettes)
            d.box(-W / 2 + 0.05, y0 + 0.048, bz, W / 2 - 0.05, y0 + 0.14, bz + 0.008, "VEHICULE_vitre_douche", 0.003)
            d.box(-W / 2 + 0.05, y0 + 0.13, bz, W / 2 - 0.05, y0 + 0.14, bz + 0.06, "VEHICULE_vitre_douche", 0.003)
            d.cylinder(-W / 2 + 0.12, y0 + 0.095, bz + 0.008, bz + 0.2, 0.032, 0.032, "MEUBLE_peint_blanc", 14)  # lait
            d.cylinder(W / 2 - 0.12, y0 + 0.095, bz + 0.008, bz + 0.16, 0.03, 0.03, "MEUBLE_peint_rouge", 14)
        return d

    hinge = (-W / 2, y0, 0.0)
    return {"parts": [
        ("door_top", door("door_top", split + 0.006, H - 0.01, split + 0.45, 0.42, (split + 0.06, split + 0.36, split + 0.64)),
         hinge, -105.0),
        ("door_bottom", door("door_bottom", 0.07, split - 0.006, split - 0.2, 0.3, ()), hinge, -100.0),
    ]}


def kitchen_cabinet(p, sink):
    # Meuble bas : caisson blanc, façades en bois clair, plinthe sombre en retrait, plan en marbre débordant.
    W, D, top = 0.96, 0.6, 0.9
    y0, y1 = 0.46 - D, 0.46
    p.box(-W / 2, y0 + 0.05, 0.0, W / 2, y1, 0.1, "CITY_dark", 0.004)
    p.box(-W / 2, y0 + 0.02, 0.1, W / 2, y1, top - 0.04, "MEUBLE_peint_blanc", 0.01)
    if not sink:  # tiroir en haut, porte en dessous
        p.box(-W / 2 + 0.01, y0, top - 0.24, W / 2 - 0.01, y0 + 0.025, top - 0.05, "MEUBLE_bois_clair", 0.006)
        p.box(-W / 2 + 0.01, y0, 0.11, W / 2 - 0.01, y0 + 0.025, top - 0.26, "MEUBLE_bois_clair", 0.006)
        p.handle(0.0, y0, top - 0.1, 0.32, False)
        p.handle(0.0, y0, top - 0.32, 0.32, False)
    else:  # deux portes
        for x0, x1 in ((-W / 2 + 0.01, -0.006), (0.006, W / 2 - 0.01)):
            p.box(x0, y0, 0.11, x1, y0 + 0.025, top - 0.05, "MEUBLE_bois_clair", 0.006)
        p.handle(-0.06, y0, top - 0.16, 0.18, True)
        p.handle(0.06, y0, top - 0.16, 0.18, True)
    t0 = top - 0.04
    if not sink:
        p.box(-W / 2 - 0.005, y0 - 0.02, t0, W / 2 + 0.005, y1, top, "MEUBLE_ceramique_marbre", 0.006)
        return
    # Évier : plan percé d'une cuve inox, robinet col de cygne.
    bx0, bx1, by0, by1 = -0.3, 0.3, y0 + 0.08, y1 - 0.1
    p.box(-W / 2 - 0.005, y0 - 0.02, t0, W / 2 + 0.005, by0, top, "MEUBLE_ceramique_marbre", 0.005)
    p.box(-W / 2 - 0.005, by1, t0, W / 2 + 0.005, y1, top, "MEUBLE_ceramique_marbre", 0.005)
    p.box(-W / 2 - 0.005, by0, t0, bx0, by1, top, "MEUBLE_ceramique_marbre", 0.003)
    p.box(bx1, by0, t0, W / 2 + 0.005, by1, top, "MEUBLE_ceramique_marbre", 0.003)
    p.box(bx0, by0, top - 0.2, bx1, by1, top - 0.19, "MEUBLE_metal_inox", 0.002)   # fond de la cuve
    for (x0, yy0, x1, yy1) in ((bx0, by0, bx1, by0 + 0.01), (bx0, by1 - 0.01, bx1, by1),
                               (bx0, by0, bx0 + 0.01, by1), (bx1 - 0.01, by0, bx1, by1)):
        p.box(x0, yy0, top - 0.2, x1, yy1, top, "MEUBLE_metal_inox", 0.002)
    fy = by1 + 0.04
    p.cylinder(0.0, fy, top, top + 0.3, 0.018, 0.014, "MEUBLE_metal_inox")
    p.cylinder(0.0, fy, top + 0.27, top + 0.3, 0.016, 0.016, "MEUBLE_metal_inox")
    spout = p.cylinder(0.0, 0.0, 0.0, 0.2, 0.012, 0.012, "MEUBLE_metal_inox", axis="Y")
    bmesh.ops.translate(spout, vec=Vector((0.0, fy - 0.2, top + 0.285)), verts=spout.verts)
    p.cylinder(0.0, fy - 0.2, top + 0.22, top + 0.29, 0.012, 0.012, "MEUBLE_metal_inox")
    p.box(0.04, fy - 0.01, top + 0.05, 0.12, fy + 0.01, top + 0.07, "MEUBLE_metal_inox", 0.005)  # mitigeur


def kitchen_counter(p):
    kitchen_cabinet(p, False)


def kitchen_sink(p):
    kitchen_cabinet(p, True)


def dining_table(p):
    # Table en bois clair : plateau aux bords adoucis, ceinture, quatre pieds fuselés.
    L, Wd, H = 1.6, 0.85, 0.76
    p.box(-L / 2, -Wd / 2, H - 0.035, L / 2, Wd / 2, H, "MEUBLE_bois_clair", 0.012)
    p.box(-L / 2 + 0.07, -Wd / 2 + 0.07, H - 0.11, L / 2 - 0.07, Wd / 2 - 0.07, H - 0.035, "MEUBLE_bois_clair", 0.005)
    for sx in (-1, 1):
        for sy in (-1, 1):
            p.cylinder(sx * (L / 2 - 0.1), sy * (Wd / 2 - 0.1), 0.0, H - 0.035, 0.022, 0.032, "MEUBLE_bois_clair", 16)


def sofa(p):
    # Canapé trois places en tissu chiné : socle, accoudoirs arrondis, trois coussins d'assise (dessus à 0,45 m) et
    # trois de dossier, deux coussins à motif, pieds en bois foncé.
    W, y0, y1 = 2.84, -0.30, 0.46   # assise de 50 cm du dossier au bord : les genoux dépassent, les jambes restent devant
    arm = 0.18
    p.box(-W / 2, y0 + 0.02, 0.12, W / 2, y1, 0.3, "MEUBLE_tissu_canape", 0.04)
    for sx in (-1, 1):
        x0, x1 = (-W / 2, -W / 2 + arm) if sx < 0 else (W / 2 - arm, W / 2)
        p.cushion(x0, y0, 0.12, x1, y1, 0.66, "MEUBLE_tissu_canape", 0.07)
    p.cushion(-W / 2 + arm - 0.02, y1 - 0.24, 0.3, W / 2 - arm + 0.02, y1, 0.62, "MEUBLE_tissu_canape", 0.06)
    seat_w = (W - 2 * arm) / 3
    for k in range(3):
        x0 = -W / 2 + arm + k * seat_w
        p.cushion(x0 + 0.005, y0, 0.3, x0 + seat_w - 0.005, y1 - 0.22, 0.45, "MEUBLE_tissu_canape", 0.05)
        p.cushion(x0 + 0.01, y1 - 0.26, 0.45, x0 + seat_w - 0.01, y1 - 0.06, 0.88, "MEUBLE_tissu_canape", 0.07)
    for x in (-W / 2 + arm + 0.22, W / 2 - arm - 0.22):
        p.cushion(x - 0.2, y1 - 0.34, 0.45, x + 0.2, y1 - 0.2, 0.8, "MEUBLE_tissu_coussin", 0.06)
    for sx in (-1, 1):
        for y in (y0 + 0.08, y1 - 0.06):
            p.cylinder(sx * (W / 2 - 0.08), y, 0.0, 0.12, 0.022, 0.03, "MEUBLE_bois_noyer", 14)


def bed(p, W):
    # Lit : cadre en noyer sur pieds, tête de lit capitonnée, matelas (dessus à 0,58 m), drap, couette à carreaux sur
    # les deux tiers côté pieds, oreillers.
    L, y0, y1 = 1.98, -0.98, 0.98
    p.box(-W / 2, y0 + 0.02, 0.12, W / 2, y1 - 0.06, 0.34, "MEUBLE_bois_noyer", 0.015)
    for sx in (-1, 1):
        for y in (y0 + 0.08, y1 - 0.12):
            p.box(sx * (W / 2 - 0.05) - 0.03, y - 0.03, 0.0, sx * (W / 2 - 0.05) + 0.03, y + 0.03, 0.12, "MEUBLE_bois_noyer", 0.008)
    p.cushion(-W / 2 - 0.02, y1 - 0.08, 0.2, W / 2 + 0.02, y1, 1.05, "MEUBLE_tissu_canape", 0.05)
    p.cushion(-W / 2 + 0.03, y0 + 0.05, 0.34, W / 2 - 0.03, y1 - 0.09, 0.56, "MEUBLE_tissu_drap", 0.05)
    p.cushion(-W / 2 + 0.01, y0 + 0.03, 0.4, W / 2 - 0.01, y0 + 1.2, 0.6, "MEUBLE_tissu_plaid", 0.05)
    n = 2 if W > 1.2 else 1
    pw = (W - 0.2) / n
    for k in range(n):
        x0 = -W / 2 + 0.1 + k * pw
        p.cushion(x0 + 0.02, y1 - 0.5, 0.56, x0 + pw - 0.02, y1 - 0.14, 0.7, "MEUBLE_tissu_drap", 0.07)


def bed_double(p):
    bed(p, 1.72)


def bed_single(p):
    bed(p, 0.92)


def wardrobe(p):
    """Armoire en noyer à trois portes en bois clair. Caisse creuse : penderie (tringle, cintres, vêtements) derrière
    les deux portes de droite, étagère de linge plié au-dessus, chaussures en bas ; ces deux portes sont des pièces à
    part (le jeu les ouvre quand on se change : <id>.parts.json), celle de gauche reste fermée."""
    W, D, H = 1.76, 0.58, 2.02
    y0, y1 = 0.46 - D, 0.46
    t, front = 0.025, y0 + 0.025
    wood = "MEUBLE_bois_noyer"
    p.box(-W / 2, front, 0.0, -W / 2 + t, y1, H, wood, 0.01)            # côtés
    p.box(W / 2 - t, front, 0.0, W / 2, y1, H, wood, 0.01)
    p.box(-W / 2, front, H - 0.05, W / 2, y1, H, wood, 0.01)            # dessus et corniche
    p.box(-W / 2, front, 0.0, W / 2, y1, 0.1, wood, 0.008)              # socle
    p.box(-W / 2, y1 - 0.012, 0.0, W / 2, y1, H, wood, 0.004)           # fond
    dw = (W - 0.06) / 3
    xs = -W / 2 + 0.03 + dw                                              # séparation porte de gauche / penderie
    p.box(xs - 0.01, front, 0.1, xs + 0.01, y1, H - 0.05, wood, 0.004)
    p.box(-W / 2 + 0.03 + 0.004, y0, 0.1, xs - 0.004, y0 + 0.025, H - 0.06, "MEUBLE_bois_clair", 0.006)  # porte fixe
    p.handle(xs - 0.06, y0, 1.05, 0.3, True)
    # Penderie : étagère haute de linge plié, tringle, cintres et vêtements, chaussures en bas.
    xi0, xi1, depth = xs + 0.012, W / 2 - t, (front + y1) / 2
    p.box(xi0, front + 0.02, 1.78, xi1, y1 - 0.012, 1.8, wood, 0.004)
    stacks = ("MEUBLE_tissu_drap", "MEUBLE_tissu_coussin", "MEUBLE_tissu_plaid", "MEUBLE_tissu_canape")
    for k, mat in enumerate(stacks):
        x = xi0 + 0.1 + k * (xi1 - xi0 - 0.2) / 3
        for j in range(3):
            p.cushion(x - 0.12, depth - 0.14, 1.8 + j * 0.045, x + 0.12, depth + 0.14, 1.8 + (j + 1) * 0.045 - 0.004, mat, 0.015)
    p.bar((xi0, depth, 1.68), (xi1, depth, 1.68), 0.012, "MEUBLE_metal_inox")   # tringle
    clothes = ("MEUBLE_tissu_coussin", "MEUBLE_peint_bleu", "MEUBLE_tissu_drap", "MEUBLE_tissu_plaid", "MEUBLE_peint_vert",
               "MEUBLE_tissu_canape", "MEUBLE_peint_rouge", "MEUBLE_tissu_drap", "MEUBLE_peint_jaune", "MEUBLE_tissu_coussin")
    n = len(clothes)
    for k, mat in enumerate(clothes):
        x = xi0 + 0.06 + k * (xi1 - xi0 - 0.12) / (n - 1)
        long_ = 0.55 if k % 3 else 0.95                                   # chemises et vestes, robes ou manteaux
        p.bar((x, depth, 1.68), (x, depth, 1.62), 0.004, "MEUBLE_metal_inox")
        p.bar((x - 0.2, depth, 1.6), (x, depth, 1.64), 0.006, "MEUBLE_bois_clair")   # cintre
        p.bar((x + 0.2, depth, 1.6), (x, depth, 1.64), 0.006, "MEUBLE_bois_clair")
        p.cushion(x - 0.022, depth - 0.21, 1.6 - long_, x + 0.022, depth + 0.21, 1.61, mat, 0.02)
    for k in range(3):                                                    # chaussures
        x = xi0 + 0.15 + k * 0.32
        for side in (-1, 1):
            p.cushion(x + side * 0.05 - 0.04, depth - 0.13, 0.1, x + side * 0.05 + 0.04, depth + 0.13, 0.2,
                      ("CITY_dark", "MEUBLE_tissu_cuir_blanc", "MEUBLE_peint_rouge")[k], 0.03)

    def door(name, x0, x1, handle_x):
        d = Piece("wardrobe_" + name)
        d.box(x0 + 0.004, y0, 0.1, x1 - 0.004, y0 + 0.025, H - 0.06, "MEUBLE_bois_clair", 0.006)
        d.handle(handle_x, y0, 1.05, 0.3, True)
        return d

    x1 = xs + dw
    return {"parts": [
        ("door_middle", door("door_middle", xs, x1, x1 - 0.06), (xs, y0, 0.0), -100.0),         # charnière à gauche
        ("door_right", door("door_right", x1, W / 2 - 0.03, x1 + 0.06), (W / 2 - 0.03, y0, 0.0), 100.0),  # à droite
    ]}


def bookshelf(p):
    # Bibliothèque en noyer : montants, six tablettes, livres de hauteurs et couleurs variées, quelques objets.
    W, D, H = 0.88, 0.34, 1.96
    y0, y1 = 0.46 - D, 0.46
    for x0, x1 in ((-W / 2, -W / 2 + 0.03), (W / 2 - 0.03, W / 2)):
        p.box(x0, y0, 0.0, x1, y1, H, "MEUBLE_bois_noyer", 0.006)
    p.box(-W / 2, y1 - 0.012, 0.0, W / 2, y1, H, "MEUBLE_bois_noyer", 0.002)
    shelves = [0.05 + k * 0.38 for k in range(6)]
    for z in shelves:
        p.box(-W / 2 + 0.03, y0, z, W / 2 - 0.03, y1, z + 0.025, "MEUBLE_bois_noyer", 0.004)
    p.box(-W / 2, y0, H - 0.03, W / 2, y1, H, "MEUBLE_bois_noyer", 0.006)
    colors = ["MEUBLE_peint_livre_a", "MEUBLE_peint_livre_b", "MEUBLE_peint_livre_c", "MEUBLE_peint_livre_d"]
    seed = 7
    for row, z in enumerate(shelves[:-1]):
        x = -W / 2 + 0.05
        limit = W / 2 - 0.05 - (0.18 if row % 2 else 0.0)
        while x < limit - 0.03:
            seed = (seed * 1103515245 + 12345) % 2147483648
            t = 0.025 + (seed % 25) / 1000.0
            h = 0.2 + (seed % 120) / 1000.0
            p.box(x, y0 + 0.04, z + 0.025, x + t, y1 - 0.03, z + 0.025 + h, colors[seed % 4], 0.0)  # arêtes vives : invisibles à cette taille
            x += t + 0.002


def tv_stand(p):
    # Meuble télé bas en noyer (deux portes à lattes en bois clair) et téléviseur plat noir : son écran est exactement là
    # où LiveMode dessine l'image (plan à 0,263 m derrière le centre, 1,14 × 0,61 m, de 0,69 à 1,30 m : catalogue screen).
    W, y0, y1, H = 1.8, -0.165, 0.495, 0.5   # dos contre le mur (bord de la case moins 5 mm)
    p.box(-W / 2, y0, 0.08, W / 2, y1, H, "MEUBLE_bois_noyer", 0.012)
    for sx in (-1, 1):
        for y in (y0 + 0.06, y1 - 0.06):
            p.box(sx * (W / 2 - 0.08) - 0.015, y - 0.015, 0.0, sx * (W / 2 - 0.08) + 0.015, y + 0.015, 0.08, "MEUBLE_metal_noir", 0.004)
    for x0, x1 in ((-W / 2 + 0.03, -0.01), (0.01, W / 2 - 0.03)):
        for k in range(12):
            lx = x0 + (x1 - x0) * k / 12
            p.box(lx + 0.004, y0 - 0.012, 0.12, lx + (x1 - x0) / 12 - 0.004, y0 + 0.004, H - 0.04, "MEUBLE_bois_clair", 0.003)
    screen_y = 0.263
    p.box(-0.6, screen_y + 0.003, 0.655, 0.6, screen_y + 0.04, 1.335, "CITY_dark", 0.008)     # cadre et dos
    p.box(-0.57, screen_y + 0.001, 0.69, 0.57, screen_y + 0.006, 1.3, "CITY_screen", 0.0)    # dalle
    p.box(-0.04, screen_y + 0.02, H, 0.04, screen_y + 0.06, 0.66, "MEUBLE_metal_noir", 0.005)   # pied
    p.box(-0.25, screen_y - 0.08, H, 0.25, screen_y + 0.12, H + 0.012, "MEUBLE_metal_noir", 0.004)


def desk(p):
    # Bureau : plateau en bois clair, piètement en acier noir, caisson à tiroirs, ordinateur portable ouvert.
    W, D, H = 1.4, 0.65, 0.75
    y0, y1 = 0.46 - D, 0.46
    p.box(-W / 2, y0, H - 0.03, W / 2, y1, H, "MEUBLE_bois_clair", 0.008)
    for sx in (-1, 1):
        x = sx * (W / 2 - 0.04)
        for y in (y0 + 0.04, y1 - 0.04):
            p.box(x - 0.02, y - 0.02, 0.0, x + 0.02, y + 0.02, H - 0.03, "MEUBLE_metal_noir", 0.004)
        p.box(x - 0.015, y0 + 0.04, 0.05, x + 0.015, y1 - 0.04, 0.08, "MEUBLE_metal_noir", 0.004)
    p.box(W / 2 - 0.46, y0 + 0.05, H - 0.2, W / 2 - 0.08, y1 - 0.02, H - 0.03, "MEUBLE_peint_blanc", 0.006)
    p.handle(W / 2 - 0.27, y0 + 0.05, H - 0.11, 0.14, False)
    lx, ly = -0.1, y0 + 0.3  # ordinateur portable
    p.box(lx - 0.17, ly - 0.12, H, lx + 0.17, ly + 0.12, H + 0.015, "MEUBLE_metal_inox", 0.004)
    p.box(lx - 0.15, ly - 0.08, H + 0.0151, lx + 0.15, ly + 0.08, H + 0.016, "CITY_dark", 0.0)
    lid = p.box(lx - 0.17, -0.006, 0.0, lx + 0.17, 0.006, 0.23, "MEUBLE_metal_inox", 0.004)
    bmesh.ops.rotate(lid, cent=Vector((0, 0, 0)), matrix=Matrix.Rotation(math.radians(-15), 3, "X"), verts=lid.verts)
    bmesh.ops.translate(lid, vec=Vector((0.0, ly + 0.12, H + 0.015)), verts=lid.verts)
    scr = p.box(lx - 0.155, -0.0075, 0.015, lx + 0.155, -0.0065, 0.215, "CITY_screen", 0.0)
    bmesh.ops.rotate(scr, cent=Vector((0, 0, 0)), matrix=Matrix.Rotation(math.radians(-15), 3, "X"), verts=scr.verts)
    bmesh.ops.translate(scr, vec=Vector((0.0, ly + 0.12, H + 0.015)), verts=scr.verts)


def office_chair(p):
    # Fauteuil de bureau : piètement étoile à roulettes, vérin, assise en cuir blanc (dessus à 0,5 m), dossier galbé.
    for k in range(5):
        a = k * 2 * math.pi / 5
        arm = p.box(-0.015, 0.0, 0.05, 0.015, 0.3, 0.08, "MEUBLE_metal_noir", 0.008)
        bmesh.ops.rotate(arm, cent=Vector((0, 0, 0)), matrix=Matrix.Rotation(a, 3, "Z"), verts=arm.verts)
        p.cylinder(0.28 * math.sin(-a), 0.28 * math.cos(a), 0.0, 0.05, 0.025, 0.025, "CITY_dark", 12)
    p.cylinder(0.0, 0.0, 0.08, 0.42, 0.025, 0.025, "MEUBLE_metal_inox", 16)
    p.cushion(-0.25, -0.24, 0.42, 0.25, 0.22, 0.5, "MEUBLE_tissu_cuir_blanc", 0.04)
    p.box(-0.03, 0.2, 0.44, 0.03, 0.25, 0.62, "MEUBLE_metal_noir", 0.006)
    back = p.cushion(-0.23, 0.2, 0.6, 0.23, 0.28, 1.02, "MEUBLE_tissu_cuir_blanc", 0.05)
    bmesh.ops.rotate(back, cent=Vector((0, 0.24, 0.6)), matrix=Matrix.Rotation(math.radians(-8), 3, "X"), verts=back.verts)


def floor_lamp(p):
    # Lampadaire : socle rond en métal noir, tige fine, abat-jour conique en lin (lumineux le soir : LAMPE_).
    p.cylinder(0.0, 0.0, 0.0, 0.025, 0.16, 0.15, "MEUBLE_metal_noir", 28)
    p.cylinder(0.0, 0.0, 0.025, 1.45, 0.011, 0.011, "MEUBLE_metal_noir", 12)
    p.cylinder(0.0, 0.0, 1.3, 1.62, 0.22, 0.15, "LAMPE_abatjour_lin", 32)


def toilet(p):
    # WC suspendu-posé en céramique blanche : cuvette ovale, abattant (assise à 0,46 m), réservoir contre le mur, bouton.
    bowl = p.cylinder(0.0, -0.02, 0.0, 0.4, 0.15, 0.19, "MEUBLE_ceramique_blanc", 28)
    bmesh.ops.scale(bowl, vec=Vector((1.0, 1.3, 1.0)), verts=bowl.verts)
    seat = p.cylinder(0.0, -0.05, 0.4, 0.44, 0.2, 0.2, "MEUBLE_ceramique_blanc", 28)
    bmesh.ops.scale(seat, vec=Vector((1.0, 1.25, 1.0)), verts=seat.verts)
    ring = p.cylinder(0.0, -0.05, 0.44, 0.46, 0.2, 0.19, "MEUBLE_peint_blanc", 28)
    bmesh.ops.scale(ring, vec=Vector((1.0, 1.25, 1.0)), verts=ring.verts)
    p.box(-0.19, 0.16, 0.0, 0.19, 0.42, 0.42, "MEUBLE_ceramique_blanc", 0.04)
    p.box(-0.2, 0.26, 0.42, 0.2, 0.43, 0.82, "MEUBLE_ceramique_blanc", 0.03)
    p.cylinder(0.0, 0.345, 0.82, 0.83, 0.035, 0.035, "MEUBLE_metal_inox", 20)


def bathroom_sink(p):
    # Meuble vasque : caisson en bois clair à tiroir, vasque blanche posée, mitigeur, miroir rond au-dessus.
    W, y0, y1 = 0.6, -0.02, 0.44
    p.box(-W / 2, y0, 0.25, W / 2, y1, 0.8, "MEUBLE_bois_clair", 0.01)
    p.handle(0.0, y0, 0.7, 0.2, False)
    p.box(-W / 2 - 0.01, y0 - 0.01, 0.8, W / 2 + 0.01, y1, 0.83, "MEUBLE_peint_blanc", 0.006)
    basin = p.cylinder(0.0, 0.17, 0.83, 0.95, 0.19, 0.21, "MEUBLE_ceramique_blanc", 32)
    bmesh.ops.scale(basin, vec=Vector((1.0, 0.75, 1.0)), verts=basin.verts)
    p.cylinder(0.0, 0.38, 0.95, 1.12, 0.014, 0.012, "MEUBLE_metal_inox", 16)
    spout = p.cylinder(0.0, 0.0, 0.0, 0.12, 0.01, 0.01, "MEUBLE_metal_inox", 12, axis="Y")
    bmesh.ops.translate(spout, vec=Vector((0.0, 0.26, 1.11)), verts=spout.verts)
    mirror = p.cylinder(0.0, 0.0, -0.01, 0.01, 0.3, 0.3, "CITY_mirror", 40, axis="Y")
    bmesh.ops.translate(mirror, vec=Vector((0.0, 0.435, 1.5)), verts=mirror.verts)
    frame = p.cylinder(0.0, 0.0, -0.012, 0.0, 0.32, 0.32, "MEUBLE_metal_noir", 40, axis="Y")
    bmesh.ops.translate(frame, vec=Vector((0.0, 0.445, 1.5)), verts=frame.verts)


def shower(p):
    # Douche : receveur blanc, mur du fond carrelé, parois de verre sur les côtés (on entre par devant), colonne inox et
    # pomme de douche au centre à 2 m (là où le jeu fait tomber l'eau).
    p.box(-0.44, -0.44, 0.0, 0.44, 0.44, 0.06, "MEUBLE_ceramique_blanc", 0.015)
    p.box(-0.06, -0.06, 0.061, 0.06, 0.06, 0.064, "MEUBLE_metal_inox", 0.0)  # bonde
    p.box(-0.44, 0.4, 0.06, 0.44, 0.44, 2.1, "MEUBLE_peint_carreau", 0.004)
    for k in range(1, 9):  # joints du carrelage
        p.box(-0.44, 0.398, 0.06 + k * 0.25, 0.44, 0.4, 0.063 + k * 0.25, "MEUBLE_peint_blanc", 0.0)
    for sx in (-1, 1):
        p.box(sx * 0.44 - 0.006, -0.44, 0.06, sx * 0.44 + 0.006, 0.4, 2.0, "VEHICULE_vitre_douche", 0.0)
        p.box(sx * 0.44 - 0.01, -0.44, 0.06, sx * 0.44 + 0.01, -0.42, 2.0, "MEUBLE_metal_inox", 0.004)
        p.box(sx * 0.44 - 0.01, -0.44, 1.98, sx * 0.44 + 0.01, 0.4, 2.0, "MEUBLE_metal_inox", 0.004)
    p.cylinder(0.25, 0.385, 0.9, 2.1, 0.012, 0.012, "MEUBLE_metal_inox", 12)
    arm = p.cylinder(0.0, 0.0, 0.0, 0.4, 0.011, 0.011, "MEUBLE_metal_inox", 12, axis="Y")
    bmesh.ops.translate(arm, vec=Vector((0.0, 0.0, 2.08)), verts=arm.verts)
    p.cylinder(0.0, 0.0, 2.02, 2.08, 0.11, 0.1, "MEUBLE_metal_inox", 32)
    p.box(0.2, 0.37, 1.0, 0.3, 0.4, 1.1, "MEUBLE_metal_inox", 0.01)  # mitigeur


def bathtub(p):
    # Baignoire blanche : coque aux bords arrondis (rebord à 0,56 m, fond intérieur à 0,2 m : on y est allongé à 0,3 m),
    # tablier, robinetterie inox au bout.
    L, y0, y1 = 1.72, -0.4, 0.42
    H, t = 0.56, 0.07
    p.box(-L / 2, y0, 0.0, L / 2, y1, 0.2, "MEUBLE_ceramique_blanc", 0.03)
    for (x0, yy0, x1, yy1) in ((-L / 2, y0, L / 2, y0 + t), (-L / 2, y1 - t, L / 2, y1),
                               (-L / 2, y0, -L / 2 + t + 0.05, y1), (L / 2 - t, y0, L / 2, y1)):
        p.box(x0, yy0, 0.15, x1, yy1, H, "MEUBLE_ceramique_blanc", 0.03)
    p.box(L / 2 - 0.2, y1 - 0.06, H, L / 2 - 0.12, y1 - 0.02, H + 0.05, "MEUBLE_metal_inox", 0.01)
    spout = p.cylinder(0.0, 0.0, 0.0, 0.16, 0.014, 0.014, "MEUBLE_metal_inox", 12, axis="Y")
    bmesh.ops.translate(spout, vec=Vector((L / 2 - 0.16, y1 - 0.2, H + 0.04)), verts=spout.verts)
    p.cushion(-L / 2 + 0.08, -0.12, H - 0.1, -L / 2 + 0.2, 0.12, H - 0.02, "MEUBLE_tissu_drap", 0.03)  # appui-tête


def crib(p):
    # Lit de bébé en bois clair : montants, barreaux ronds, matelas (dessus à 0,5 m) et petite couverture bleue.
    W, D, H = 0.66, 0.98, 0.95
    for sx in (-1, 1):
        for sy in (-1, 1):
            p.box(sx * W / 2 - 0.025, sy * D / 2 - 0.025, 0.0, sx * W / 2 + 0.025, sy * D / 2 + 0.025, H, "MEUBLE_bois_clair", 0.008)
    for z in (0.3, H - 0.04):
        for sy in (-1, 1):
            p.box(-W / 2, sy * D / 2 - 0.018, z, W / 2, sy * D / 2 + 0.018, z + 0.04, "MEUBLE_bois_clair", 0.006)
        for sx in (-1, 1):
            p.box(sx * W / 2 - 0.018, -D / 2, z, sx * W / 2 + 0.018, D / 2, z + 0.04, "MEUBLE_bois_clair", 0.006)
    for k in range(1, 7):
        x = -W / 2 + k * W / 7
        for sy in (-1, 1):
            p.cylinder(x, sy * D / 2, 0.34, H - 0.04, 0.011, 0.011, "MEUBLE_bois_clair", 10)
    for k in range(1, 10):
        y = -D / 2 + k * D / 10
        for sx in (-1, 1):
            p.cylinder(sx * W / 2, y, 0.34, H - 0.04, 0.011, 0.011, "MEUBLE_bois_clair", 10)
    p.box(-W / 2 + 0.02, -D / 2 + 0.02, 0.3, W / 2 - 0.02, D / 2 - 0.02, 0.34, "MEUBLE_bois_clair", 0.004)
    p.cushion(-W / 2 + 0.03, -D / 2 + 0.03, 0.34, W / 2 - 0.03, D / 2 - 0.03, 0.47, "MEUBLE_tissu_drap", 0.03)
    p.cushion(-W / 2 + 0.04, -D / 2 + 0.05, 0.46, W / 2 - 0.04, 0.1, 0.5, "MEUBLE_peint_bleu_bebe", 0.02)


def monitor(p):
    # Écran d'ordinateur (décor des lieux : guichets, caisses, bureaux) : pied plat, colonne, dalle fine à bord noir.
    p.box(-0.11, -0.09, 0.0, 0.11, 0.09, 0.012, "MEUBLE_metal_noir", 0.005)
    p.box(-0.02, 0.02, 0.012, 0.02, 0.05, 0.22, "MEUBLE_metal_noir", 0.006)
    p.box(-0.29, -0.005, 0.12, 0.29, 0.025, 0.46, "CITY_dark", 0.006)
    p.box(-0.275, -0.008, 0.135, 0.275, -0.004, 0.445, "CITY_screen", 0.0)


def round_table(p):
    # Table ronde de café : plateau en bois clair, colonne et pied en acier noir.
    p.cylinder(0.0, 0.0, 0.725, 0.75, 0.45, 0.45, "MEUBLE_bois_clair", 40)
    p.cylinder(0.0, 0.0, 0.02, 0.725, 0.035, 0.035, "MEUBLE_metal_noir", 16)
    p.cylinder(0.0, 0.0, 0.0, 0.02, 0.26, 0.24, "MEUBLE_metal_noir", 32)


def decor_chair(p):
    # Chaise moderne légère (décor des lieux, où elles sont alignées par dizaines) : pieds en bois clair, assise et
    # dossier rembourrés en tissu chiné ; quelques centaines de sommets seulement.
    for sx in (-1, 1):
        for sy in (-1, 1):
            p.box(sx * 0.19 - 0.018, sy * 0.19 - 0.018, 0.0, sx * 0.19 + 0.018, sy * 0.19 + 0.018, 0.44, "MEUBLE_bois_clair", 0.006, 2)
    p.box(-0.22, -0.22, 0.42, 0.22, 0.22, 0.47, "MEUBLE_tissu_canape", 0.02, 2)
    p.box(-0.21, 0.17, 0.47, 0.21, 0.22, 0.9, "MEUBLE_tissu_canape", 0.02, 2)
    for sx in (-1, 1):
        p.box(sx * 0.19 - 0.016, 0.185, 0.44, sx * 0.19 + 0.016, 0.215, 0.88, "MEUBLE_bois_clair", 0.005, 2)


def decor_armchair(p):
    # Fauteuil léger pour les lieux (bars, salons, mairie) : cadre en bois clair, coussins d'assise et de dossier en lin.
    for sx in (-1, 1):
        p.box(sx * 0.34 - 0.03, -0.36, 0.0, sx * 0.34 + 0.03, 0.36, 0.62, "MEUBLE_bois_clair", 0.012, 2)
    p.box(-0.31, -0.34, 0.2, 0.31, 0.34, 0.26, "MEUBLE_bois_clair", 0.01, 2)
    p.box(-0.31, -0.36, 0.26, 0.31, 0.26, 0.42, "MEUBLE_tissu_canape", 0.05, 2)
    back = p.box(-0.31, 0.2, 0.3, 0.31, 0.34, 0.86, "MEUBLE_tissu_canape", 0.05, 2)
    bmesh.ops.rotate(back, cent=Vector((0, 0.27, 0.3)), matrix=Matrix.Rotation(math.radians(-10), 3, "X"), verts=back.verts)


# ----------------------------------------------------------------------------------------------- salle de sport
# Repère commun : -Y = devant (côté de l'usager), comme les appareils qu'ils remplacent dans city/loisirs.gym.
def _tilted(p, bm, angle, at):
    bmesh.ops.rotate(bm, cent=Vector((0, 0, 0)), matrix=Matrix.Rotation(math.radians(angle), 3, "X"), verts=bm.verts)
    bmesh.ops.translate(bm, vec=Vector(at), verts=bm.verts)


def gym_treadmill(p):
    # Tapis de course : châssis gris, bande en caoutchouc (dessus à 0,2 m), capot moteur à l'avant, montants, mains
    # courantes, console à écran inclinée vers le coureur.
    p.box(-0.4, -0.9, 0.04, 0.4, 0.9, 0.17, "MEUBLE_metal_gris", 0.03)
    p.box(-0.3, -0.7, 0.17, 0.3, 0.88, 0.2, "MEUBLE_peint_caoutchouc", 0.01)
    for sx in (-1, 1):
        p.box(sx * 0.35 - 0.05, -0.7, 0.15, sx * 0.35 + 0.05, 0.9, 0.21, "MEUBLE_metal_inox", 0.02)
        p.box(sx * 0.33 - 0.03, 0.8, 0.0, sx * 0.33 + 0.03, 0.88, 0.05, "MEUBLE_peint_caoutchouc", 0.01)
    p.box(-0.4, -0.95, 0.0, 0.4, -0.68, 0.3, "MEUBLE_metal_gris", 0.06)
    for sx in (-1, 1):
        p.bar((sx * 0.35, -0.82, 0.25), (sx * 0.35, -0.62, 1.2), 0.03, "MEUBLE_metal_fonte")
        p.bar((sx * 0.35, -0.62, 1.05), (sx * 0.35, -0.2, 1.02), 0.022, "MEUBLE_metal_inox")
    _tilted(p, p.box(-0.36, -0.1, -0.05, 0.36, 0.1, 0.05, "MEUBLE_metal_fonte", 0.02), 35, (0.0, -0.66, 1.25))
    _tilted(p, p.box(-0.22, -0.07, 0.051, 0.22, 0.07, 0.055, "CITY_screen", 0.0), 35, (0.0, -0.66, 1.25))


def gym_elliptical(p):
    # Vélo elliptique : rail au sol, carter de volant à l'arrière, pédales, bras mobiles, console à l'avant.
    p.box(-0.08, -0.75, 0.0, 0.08, 0.8, 0.1, "MEUBLE_metal_fonte", 0.02)
    p.box(-0.3, 0.45, 0.0, 0.3, 0.55, 0.06, "MEUBLE_metal_fonte", 0.02)
    p.disc(0.0, 0.55, 0.38, 0.3, 0.24, "MEUBLE_metal_gris")
    for sx in (-1, 1):
        p.box(sx * 0.16 - 0.06, -0.2, 0.32, sx * 0.16 + 0.06, 0.2, 0.36, "MEUBLE_peint_caoutchouc", 0.015)
        p.bar((sx * 0.16, 0.45, 0.4), (sx * 0.16, -0.1, 0.34), 0.025, "MEUBLE_metal_inox")
        p.bar((sx * 0.22, -0.45, 0.4), (sx * 0.25, -0.6, 1.5), 0.02, "MEUBLE_metal_inox")
    p.bar((0.0, -0.7, 0.1), (0.0, -0.55, 1.3), 0.04, "MEUBLE_metal_fonte")
    p.box(-0.2, -0.65, 1.25, 0.2, -0.5, 1.45, "MEUBLE_metal_fonte", 0.02)
    p.box(-0.15, -0.66, 1.3, 0.15, -0.651, 1.42, "CITY_screen", 0.0)


def gym_bike(p):
    # Vélo d'appartement : piètement, cadre, volant d'inertie rouge à l'avant, selle, guidon, console.
    p.box(-0.25, -0.5, 0.0, 0.25, -0.4, 0.06, "MEUBLE_metal_fonte", 0.02)
    p.box(-0.25, 0.4, 0.0, 0.25, 0.5, 0.06, "MEUBLE_metal_fonte", 0.02)
    p.bar((0.0, 0.45, 0.05), (0.0, -0.1, 0.45), 0.035, "MEUBLE_metal_gris")
    p.bar((0.0, -0.45, 0.05), (0.0, -0.1, 0.45), 0.035, "MEUBLE_metal_gris")
    p.bar((0.0, 0.15, 0.4), (0.0, 0.25, 0.85), 0.03, "MEUBLE_metal_gris")
    p.cushion(-0.1, 0.12, 0.85, 0.1, 0.38, 0.92, "MEUBLE_tissu_skai_noir", 0.03)
    p.disc(0.0, -0.32, 0.4, 0.25, 0.1, "MEUBLE_peint_rouge")
    p.bar((0.0, -0.3, 0.45), (0.0, -0.38, 1.0), 0.03, "MEUBLE_metal_gris")
    p.bar((-0.22, -0.4, 1.02), (0.22, -0.4, 1.02), 0.018, "MEUBLE_metal_inox")
    p.box(-0.12, -0.46, 1.02, 0.12, -0.38, 1.12, "MEUBLE_metal_fonte", 0.01)
    for sx in (-1, 1):
        p.box(sx * 0.12 - 0.05, -0.08, 0.3, sx * 0.12 + 0.05, 0.02, 0.32, "MEUBLE_peint_caoutchouc", 0.008)


def gym_bench(p):
    # Banc de musculation plat : rembourrage en skaï noir, châssis acier, pieds.
    p.cushion(-0.15, -0.62, 0.38, 0.15, 0.62, 0.46, "MEUBLE_tissu_skai_noir", 0.03)
    p.box(-0.04, -0.5, 0.1, 0.04, 0.5, 0.38, "MEUBLE_metal_gris", 0.01)
    for y in (-0.5, 0.5):
        p.box(-0.22, y - 0.04, 0.0, 0.22, y + 0.04, 0.1, "MEUBLE_metal_gris", 0.015)


def gym_bench_press(p):
    # Développé couché : banc, deux montants à l'arrière (+Y) avec supports, barre chargée de disques.
    p.cushion(-0.15, -0.75, 0.38, 0.15, 0.45, 0.46, "MEUBLE_tissu_skai_noir", 0.03)
    p.box(-0.04, -0.6, 0.1, 0.04, 0.4, 0.38, "MEUBLE_metal_gris", 0.01)
    p.box(-0.22, -0.66, 0.0, 0.22, -0.58, 0.1, "MEUBLE_metal_gris", 0.015)
    for sx in (-1, 1):
        p.box(sx * 0.5 - 0.035, 0.45, 0.0, sx * 0.5 + 0.035, 0.52, 1.25, "MEUBLE_metal_fonte", 0.01)
        p.box(sx * 0.5 - 0.06, 0.38, 1.08, sx * 0.5 + 0.06, 0.45, 1.12, "MEUBLE_metal_inox", 0.01)
    p.box(-0.5, 0.45, 0.0, 0.5, 0.52, 0.06, "MEUBLE_metal_fonte", 0.01)
    p.bar((-0.95, 0.42, 1.15), (0.95, 0.42, 1.15), 0.016, "MEUBLE_metal_inox")
    for sx in (-1, 1):
        p.disc(sx * 0.66, 0.42, 1.15, 0.22, 0.05, "MEUBLE_peint_rouge")
        p.disc(sx * 0.72, 0.42, 1.15, 0.17, 0.05, "MEUBLE_metal_fonte")


def _dumbbell(p, x, y, z, r, length=0.28):
    p.bar((x - length / 2 + 0.04, y, z), (x + length / 2 - 0.04, y, z), 0.016, "MEUBLE_metal_inox", 10)
    for sx in (-1, 1):
        p.disc(x + sx * (length / 2 - 0.02), y, z, r, 0.08, "MEUBLE_peint_caoutchouc", 6)


def gym_dumbbell_rack(p):
    # Râtelier d'haltères (2,4 m, dos au mur) : deux étages inclinés, haltères hexagonales de poids croissants.
    L = 2.4
    for x in (-L / 2 + 0.05, 0.0, L / 2 - 0.05):
        p.box(x - 0.03, -0.25, 0.0, x + 0.03, 0.25, 0.9, "MEUBLE_metal_fonte", 0.01)
    for k, (z, y) in enumerate(((0.45, -0.08), (0.85, 0.08))):
        _tilted(p, p.box(-L / 2, -0.2, -0.02, L / 2, 0.2, 0.02, "MEUBLE_metal_gris", 0.008), -12, (0.0, y, z))
        for i in range(7):
            r = 0.055 + 0.01 * i + 0.015 * k
            _dumbbell(p, -L / 2 + 0.2 + i * (L - 0.4) / 6, y, z + r + 0.02, r)


def gym_cable_station(p):
    # Station à poulies : base, deux colonnes avec piles de plaques, poulies, câbles, poignées, traverse haute.
    p.box(-0.75, -0.5, 0.0, 0.75, 0.5, 0.08, "MEUBLE_metal_fonte", 0.01)
    for sx in (-1, 1):
        x = sx * 0.6
        p.box(x - 0.06, 0.15, 0.08, x + 0.06, 0.27, 2.3, "MEUBLE_metal_fonte", 0.01)
        p.box(x - 0.1, 0.1, 0.12, x + 0.1, 0.32, 1.0, "MEUBLE_metal_gris", 0.006)
        for k in range(10):
            p.box(x - 0.1, 0.085, 0.15 + k * 0.08, x + 0.1, 0.1, 0.16 + k * 0.08, "MEUBLE_metal_inox", 0.0)
        p.disc(x, 0.0, 2.15, 0.07, 0.06, "MEUBLE_metal_inox", 16)
        p.bar((x, 0.0, 2.1), (x * 0.9, -0.1, 1.2), 0.004, "CITY_dark", 6)
        p.bar((x * 0.9 - 0.08, -0.1, 1.2), (x * 0.9 + 0.08, -0.1, 1.2), 0.015, "MEUBLE_peint_caoutchouc", 8)
    p.box(-0.66, 0.15, 2.3, 0.66, 0.27, 2.4, "MEUBLE_metal_fonte", 0.01)


def gym_plate_tree(p):
    # Arbre à disques : pied, mât, disques de couleur sur leurs tiges.
    p.cylinder(0.0, 0.0, 0.0, 0.05, 0.3, 0.3, "MEUBLE_metal_fonte", 24)
    p.cylinder(0.0, 0.0, 0.05, 1.1, 0.03, 0.03, "MEUBLE_metal_fonte", 12)
    for k, (mat, r) in enumerate((("MEUBLE_peint_rouge", 0.225), ("MEUBLE_peint_bleu", 0.225),
                                   ("MEUBLE_peint_jaune", 0.2), ("MEUBLE_peint_vert", 0.18))):
        z = 0.28 + k * 0.22
        sx = 1 if k % 2 else -1
        p.bar((0.0, 0.0, z), (sx * 0.2, 0.0, z), 0.018, "MEUBLE_metal_inox", 10)
        p.disc(sx * 0.12, 0.0, z, r, 0.06, mat)


def gym_kettlebell_rack(p):
    # Étagère basse en métal, plateau en bois, kettlebells de couleur (boule et anse).
    p.box(-0.65, -0.22, 0.0, 0.65, 0.22, 0.32, "MEUBLE_metal_fonte", 0.01)
    p.box(-0.67, -0.24, 0.32, 0.67, 0.24, 0.35, "MEUBLE_bois_clair", 0.008)
    for k, mat in enumerate(("MEUBLE_peint_jaune", "MEUBLE_peint_rouge", "MEUBLE_peint_vert", "MEUBLE_peint_bleu",
                             "MEUBLE_peint_orange")):
        x = -0.5 + k * 0.25
        r = 0.08 + 0.006 * k
        top = 0.35 + 2 * r
        p.sphere(x, 0.0, 0.35 + r, r, mat, 0.95, 14)
        p.bar((x - 0.05, 0.0, top - 0.01), (x - 0.04, 0.0, top + 0.07), 0.012, mat, 8)
        p.bar((x + 0.05, 0.0, top - 0.01), (x + 0.04, 0.0, top + 0.07), 0.012, mat, 8)
        p.bar((x - 0.045, 0.0, top + 0.07), (x + 0.045, 0.0, top + 0.07), 0.012, mat, 8)


def gym_squat_rack(p):
    # Cage à squat (2,2 × 2 m) : plateforme en bois, quatre montants, traverses, crochets, barre chargée devant.
    p.box(-1.1, -1.0, 0.0, 1.1, 1.0, 0.09, "MEUBLE_bois_clair", 0.01)
    for x in (-0.7, 0.7):
        for y in (-0.6, 0.6):
            p.box(x - 0.04, y - 0.04, 0.09, x + 0.04, y + 0.04, 2.3, "MEUBLE_metal_fonte", 0.008)
        p.box(x - 0.04, -0.64, 2.26, x + 0.04, 0.64, 2.34, "MEUBLE_metal_fonte", 0.008)
        p.box(x - 0.05, -0.7, 1.32, x + 0.05, -0.62, 1.36, "MEUBLE_metal_inox", 0.008)
    p.box(-0.74, 0.56, 2.26, 0.74, 0.64, 2.34, "MEUBLE_metal_fonte", 0.008)
    p.bar((-1.05, -0.66, 1.4), (1.05, -0.66, 1.4), 0.018, "MEUBLE_metal_inox")
    for sx in (-1, 1):
        p.disc(sx * 0.82, -0.66, 1.4, 0.23, 0.06, "MEUBLE_peint_orange")
        p.disc(sx * 0.89, -0.66, 1.4, 0.18, 0.06, "MEUBLE_metal_fonte")


def gym_reception(p):
    # Comptoir d'accueil : caisson noir, plan orange, liseré, écran côté personnel (+Y).
    p.box(-1.3, -0.35, 0.0, 1.3, 0.35, 1.05, "MEUBLE_metal_fonte", 0.02)
    p.box(-1.35, -0.4, 1.05, 1.35, 0.4, 1.1, "MEUBLE_peint_orange", 0.01)
    p.box(-1.3, -0.36, 0.95, 1.3, -0.35, 0.98, "MEUBLE_peint_orange", 0.0)
    p.box(-0.08, 0.05, 1.1, 0.08, 0.15, 1.12, "MEUBLE_metal_noir", 0.005)
    p.box(-0.02, 0.1, 1.12, 0.02, 0.13, 1.3, "MEUBLE_metal_noir", 0.005)
    p.box(-0.28, 0.12, 1.22, 0.28, 0.15, 1.5, "CITY_dark", 0.005)
    p.box(-0.26, 0.119, 1.24, 0.26, 0.12, 1.48, "CITY_screen", 0.0)


GYM = {"gym_treadmill": gym_treadmill, "gym_elliptical": gym_elliptical, "gym_bike": gym_bike, "gym_bench": gym_bench,
       "gym_bench_press": gym_bench_press, "gym_dumbbell_rack": gym_dumbbell_rack,
       "gym_cable_station": gym_cable_station, "gym_plate_tree": gym_plate_tree,
       "gym_kettlebell_rack": gym_kettlebell_rack, "gym_squat_rack": gym_squat_rack, "gym_reception": gym_reception}


# ----------------------------------------------------------------------------------------------- électroménager, petits objets
# Décor des lieux (boutique d'électronique, bars, cafés, écoles) : remplacent les derniers modèles Kenney.
def _round_door(p, x, y, z, r, glass=True):
    """Hublot de lave-linge (axe Y, face avant en y) : couronne chromée, verre fumé bombé, tambour derrière."""
    p.disc(0.0, 0.0, 0.0, r, 0.03, "MEUBLE_metal_inox", 40)
    ring = p.parts[-1][0]
    bmesh.ops.rotate(ring, cent=Vector((0, 0, 0)), matrix=Matrix.Rotation(math.pi / 2, 3, "Z"), verts=ring.verts)
    bmesh.ops.translate(ring, vec=Vector((x, y - 0.012, z)), verts=ring.verts)
    if glass:
        p.disc(0.0, 0.0, 0.0, r * 0.78, 0.01, "CITY_dark", 40)
        g = p.parts[-1][0]
        bmesh.ops.rotate(g, cent=Vector((0, 0, 0)), matrix=Matrix.Rotation(math.pi / 2, 3, "Z"), verts=g.verts)
        bmesh.ops.translate(g, vec=Vector((x, y - 0.03, z)), verts=g.verts)
        p.sphere(x, y - 0.02, z, r * 0.74, "VEHICULE_vitre_douche", 0.35, 24)
        sph = p.parts[-1][0]
        bmesh.ops.rotate(sph, cent=Vector((x, y - 0.02, z)), matrix=Matrix.Rotation(math.pi / 2, 3, "X"), verts=sph.verts)
    else:
        p.disc(0.0, 0.0, 0.0, r * 0.8, 0.02, "MEUBLE_peint_blanc", 40)
        g = p.parts[-1][0]
        bmesh.ops.rotate(g, cent=Vector((0, 0, 0)), matrix=Matrix.Rotation(math.pi / 2, 3, "Z"), verts=g.verts)
        bmesh.ops.translate(g, vec=Vector((x, y - 0.03, z)), verts=g.verts)


def _laundry_unit(p, z0, dryer):
    # Un appareil de 0,6 × 0,6 × 0,85 m posé à z0 : caisse blanche, bandeau de commande (bac à lessive, écran, bouton).
    W, y0, y1, H = 0.6, -0.3, 0.3, 0.85
    p.box(-W / 2, y0 + 0.01, z0 + 0.02, W / 2, y1, z0 + H, "MEUBLE_peint_blanc", 0.02)
    p.box(-W / 2 + 0.03, y0 + 0.05, z0, W / 2 - 0.03, y1 - 0.03, z0 + 0.03, "CITY_dark", 0.004)
    p.box(-W / 2 + 0.01, y0, z0 + H - 0.14, W / 2 - 0.01, y0 + 0.012, z0 + H - 0.015, "MEUBLE_peint_blanc", 0.006)
    p.box(-W / 2 + 0.03, y0 - 0.004, z0 + H - 0.12, -0.08, y0 + 0.002, z0 + H - 0.04, "MEUBLE_metal_inox", 0.004)
    p.box(0.0, y0 - 0.004, z0 + H - 0.1, 0.12, y0 + 0.002, z0 + H - 0.055, "CITY_screen", 0.003)
    knob = p.cylinder(0.0, 0.0, 0.0, 0.035, 0.03, 0.028, "MEUBLE_metal_inox", 24, axis="Y")
    bmesh.ops.translate(knob, vec=Vector((0.2, y0, z0 + H - 0.08)), verts=knob.verts)
    _round_door(p, 0.0, y0, z0 + 0.38, 0.2, glass=not dryer)
    p.box(0.17, y0 - 0.03, z0 + 0.33, 0.2, y0 - 0.012, z0 + 0.43, "MEUBLE_metal_inox", 0.006)   # poignée du hublot


def washer(p):
    # Lave-linge hublot blanc.
    _laundry_unit(p, 0.0, False)


def dryer(p):
    # Sèche-linge : même caisse, porte pleine.
    _laundry_unit(p, 0.0, True)


def washer_dryer(p):
    # Colonne lave-linge + sèche-linge superposés, cale entre les deux.
    _laundry_unit(p, 0.0, False)
    p.box(-0.29, -0.28, 0.85, 0.29, 0.28, 0.88, "MEUBLE_metal_gris", 0.004)
    _laundry_unit(p, 0.88, True)


def microwave(p):
    # Micro-ondes posable : caisse inox, porte vitrée fumée à gauche, panneau de touches à droite, pieds.
    W, y0, y1, H = 0.5, -0.19, 0.19, 0.29
    p.box(-W / 2, y0 + 0.01, 0.01, W / 2, y1, H, "MEUBLE_metal_inox", 0.012)
    p.box(-W / 2 + 0.01, y0, 0.02, W / 2 - 0.13, y0 + 0.015, H - 0.01, "MEUBLE_metal_noir", 0.006)
    p.box(-W / 2 + 0.04, y0 - 0.002, 0.05, W / 2 - 0.17, y0 + 0.005, H - 0.04, "CITY_dark", 0.004)
    p.box(W / 2 - 0.12, y0 - 0.001, 0.02, W / 2 - 0.01, y0 + 0.012, H - 0.01, "MEUBLE_metal_noir", 0.004)
    p.box(W / 2 - 0.105, y0 - 0.004, H - 0.07, W / 2 - 0.025, y0 + 0.002, H - 0.035, "CITY_screen", 0.002)
    for r in range(3):
        for c in range(2):
            p.box(W / 2 - 0.1 + c * 0.04, y0 - 0.006, 0.07 + r * 0.04, W / 2 - 0.07 + c * 0.04, y0 + 0.002, 0.095 + r * 0.04,
                  "MEUBLE_metal_inox", 0.003)
    p.box(W / 2 - 0.16, y0 - 0.03, 0.08, W / 2 - 0.145, y0 - 0.005, H - 0.06, "MEUBLE_metal_inox", 0.005)   # poignée
    for sx in (-1, 1):
        for sy in (-1, 1):
            p.cylinder(sx * (W / 2 - 0.04), sy * 0.14, 0.0, 0.012, 0.015, 0.015, "CITY_dark", 10)


def toaster(p):
    # Grille-pain deux fentes : coque inox arrondie, fentes noires, manette, bouton.
    p.box(-0.14, -0.09, 0.02, 0.14, 0.09, 0.2, "MEUBLE_metal_inox", 0.045, 4)
    p.box(-0.14, -0.085, 0.0, 0.14, 0.085, 0.025, "MEUBLE_metal_noir", 0.008)
    for sy in (-0.035, 0.035):
        p.box(-0.1, sy - 0.013, 0.17, 0.1, sy + 0.013, 0.205, "CITY_dark", 0.004)
    p.box(0.14, -0.02, 0.1, 0.17, 0.02, 0.12, "MEUBLE_metal_noir", 0.006)
    knob = p.cylinder(0.0, 0.0, 0.0, 0.012, 0.014, 0.014, "MEUBLE_metal_noir", 14, axis="Y")
    bmesh.ops.translate(knob, vec=Vector((-0.07, -0.088, 0.07)), verts=knob.verts)


def kitchen_blender(p):
    # Blender : socle noir, bouton, bol de verre conique gradué, couvercle noir.
    p.box(-0.08, -0.08, 0.0, 0.08, 0.08, 0.12, "MEUBLE_metal_noir", 0.025)
    knob = p.cylinder(0.0, 0.0, 0.0, 0.012, 0.02, 0.02, "MEUBLE_metal_inox", 16, axis="Y")
    bmesh.ops.translate(knob, vec=Vector((0.0, -0.079, 0.06)), verts=knob.verts)
    p.cylinder(0.0, 0.0, 0.12, 0.14, 0.06, 0.065, "MEUBLE_metal_noir", 20)
    p.cylinder(0.0, 0.0, 0.14, 0.36, 0.055, 0.075, "VEHICULE_vitre_douche", 24)
    p.cylinder(0.0, 0.0, 0.36, 0.385, 0.078, 0.074, "MEUBLE_metal_noir", 24)
    p.box(0.07, -0.015, 0.17, 0.1, 0.015, 0.33, "MEUBLE_metal_noir", 0.008)   # anse


def coffee_machine(p):
    # Machine à expresso de comptoir : caisse inox, groupe et porte-filtre, buse vapeur, manomètre, grille, tasses.
    W, y0, y1 = 0.34, -0.2, 0.2
    p.box(-W / 2, y0 + 0.06, 0.0, W / 2, y1, 0.42, "MEUBLE_metal_inox", 0.015)
    p.box(-W / 2, y0, 0.0, W / 2, y0 + 0.08, 0.04, "MEUBLE_metal_inox", 0.01)
    p.box(-W / 2 + 0.03, y0 + 0.005, 0.04, W / 2 - 0.03, y0 + 0.07, 0.045, "CITY_dark", 0.0)   # grille
    p.box(-W / 2 + 0.01, y0 + 0.05, 0.3, W / 2 - 0.01, y0 + 0.065, 0.4, "MEUBLE_metal_noir", 0.006)
    p.cylinder(0.0, y0 + 0.02, 0.24, 0.3, 0.04, 0.045, "MEUBLE_metal_inox", 20)                # groupe
    p.bar((0.0, y0 + 0.0, 0.235), (0.0, y0 - 0.12, 0.235), 0.012, "MEUBLE_metal_noir", 10)     # manche du porte-filtre
    p.bar((W / 2 - 0.04, y0 + 0.05, 0.3), (W / 2 - 0.04, y0 + 0.02, 0.12), 0.006, "MEUBLE_metal_inox", 8)   # buse
    gauge = p.cylinder(0.0, 0.0, 0.0, 0.01, 0.025, 0.025, "MEUBLE_peint_blanc", 20, axis="Y")
    bmesh.ops.translate(gauge, vec=Vector((-0.09, y0 + 0.052, 0.35)), verts=gauge.verts)
    for k in range(3):                                                                         # tasses sur le dessus
        p.cylinder(-0.08 + k * 0.08, 0.05, 0.42, 0.48, 0.028, 0.034, "MEUBLE_ceramique_blanc", 16)
    p.cylinder(0.0, y0 + 0.03, 0.045, 0.11, 0.03, 0.036, "MEUBLE_ceramique_blanc", 16)        # tasse sous le groupe


def radio(p):
    # Poste de radio rétro : caisse en noyer, grille du haut-parleur, cadran, deux boutons, antenne.
    p.box(-0.16, -0.06, 0.0, 0.16, 0.06, 0.19, "MEUBLE_bois_noyer", 0.02, 3)
    p.box(-0.14, -0.063, 0.03, 0.02, -0.055, 0.16, "MEUBLE_tissu_canape", 0.006)
    p.box(0.04, -0.063, 0.11, 0.14, -0.055, 0.16, "MEUBLE_peint_creme", 0.004)
    for x in (0.06, 0.12):
        k = p.cylinder(0.0, 0.0, 0.0, 0.015, 0.016, 0.014, "MEUBLE_metal_inox", 16, axis="Y")
        bmesh.ops.translate(k, vec=Vector((x, -0.058, 0.06)), verts=k.verts)
    p.bar((0.12, 0.03, 0.19), (0.2, 0.03, 0.42), 0.003, "MEUBLE_metal_inox", 6)


def _speaker_cone(p, x, y, z, r):
    ring = p.cylinder(0.0, 0.0, 0.0, 0.012, r, r, "MEUBLE_metal_fonte", 28, axis="Y")
    bmesh.ops.translate(ring, vec=Vector((x, y, z)), verts=ring.verts)
    cone = p.cylinder(0.0, 0.0, 0.0, 0.02, r * 0.3, r * 0.85, "MEUBLE_metal_gris", 28, axis="Y")
    bmesh.ops.translate(cone, vec=Vector((x, y + 0.008, z)), verts=cone.verts)
    p.sphere(x, y - 0.01, z, r * 0.25, "MEUBLE_metal_inox", 0.6, 14)


def speaker(p):
    # Enceinte colonne (1 m) : caisse noire mate, trois haut-parleurs, tweeter, socle et pointes.
    p.box(-0.12, -0.15, 0.04, 0.12, 0.15, 1.0, "MEUBLE_metal_fonte", 0.012)
    p.box(-0.15, -0.18, 0.0, 0.15, 0.18, 0.03, "MEUBLE_metal_noir", 0.008)
    for z, r in ((0.3, 0.075), (0.52, 0.075), (0.74, 0.075)):
        _speaker_cone(p, 0.0, -0.15, z, r)
    _speaker_cone(p, 0.0, -0.15, 0.9, 0.035)


def speaker_small(p):
    # Petite enceinte d'étagère : caisse en noyer, façade noire, un boomer, un tweeter.
    p.box(-0.09, -0.12, 0.0, 0.09, 0.12, 0.3, "MEUBLE_bois_noyer", 0.01)
    p.box(-0.085, -0.125, 0.005, 0.085, -0.11, 0.295, "MEUBLE_metal_fonte", 0.006)
    _speaker_cone(p, 0.0, -0.125, 0.11, 0.06)
    _speaker_cone(p, 0.0, -0.125, 0.235, 0.025)


def laptop(p):
    # Ordinateur portable ouvert : coque alu, clavier sombre, pavé tactile, écran incliné.
    p.box(-0.17, -0.12, 0.0, 0.17, 0.12, 0.016, "MEUBLE_metal_inox", 0.005)
    p.box(-0.15, -0.02, 0.0161, 0.15, 0.1, 0.017, "CITY_dark", 0.0)
    p.box(-0.05, -0.105, 0.0161, 0.05, -0.04, 0.017, "MEUBLE_metal_gris", 0.0)
    lid = p.box(-0.17, -0.006, 0.0, 0.17, 0.006, 0.23, "MEUBLE_metal_inox", 0.004)
    bmesh.ops.rotate(lid, cent=Vector((0, 0, 0)), matrix=Matrix.Rotation(math.radians(-15), 3, "X"), verts=lid.verts)
    bmesh.ops.translate(lid, vec=Vector((0.0, 0.12, 0.016)), verts=lid.verts)
    scr = p.box(-0.155, -0.0075, 0.015, 0.155, -0.0065, 0.215, "CITY_screen", 0.0)
    bmesh.ops.rotate(scr, cent=Vector((0, 0, 0)), matrix=Matrix.Rotation(math.radians(-15), 3, "X"), verts=scr.verts)
    bmesh.ops.translate(scr, vec=Vector((0.0, 0.12, 0.016)), verts=scr.verts)


def bar_stool(p):
    # Tabouret de bar : pied rond lesté, colonne chromée, repose-pieds annulaire, assise ronde rembourrée (dessus à 0,76 m).
    p.cylinder(0.0, 0.0, 0.0, 0.025, 0.21, 0.2, "MEUBLE_metal_inox", 40)
    p.cylinder(0.0, 0.0, 0.025, 0.68, 0.028, 0.028, "MEUBLE_metal_inox", 20)
    n = 20
    for k in range(n):
        a0, a1 = k * 2 * math.pi / n, (k + 1) * 2 * math.pi / n
        p.bar((0.17 * math.cos(a0), 0.17 * math.sin(a0), 0.3), (0.17 * math.cos(a1), 0.17 * math.sin(a1), 0.3), 0.01,
              "MEUBLE_metal_inox", 8)
    for k in range(3):
        a = k * 2 * math.pi / 3
        p.bar((0.0, 0.0, 0.3), (0.17 * math.cos(a), 0.17 * math.sin(a), 0.3), 0.008, "MEUBLE_metal_inox", 8)
    p.cylinder(0.0, 0.0, 0.66, 0.69, 0.12, 0.12, "MEUBLE_metal_noir", 28)
    seat = p.cushion(-0.19, -0.19, 0.68, 0.19, 0.19, 0.76, "MEUBLE_tissu_cuir_blanc", 0.04)
    for v in seat.verts:  # assise ronde : le carré arrondi ramené sur un disque
        d = math.hypot(v.co.x, v.co.y)
        m = max(abs(v.co.x), abs(v.co.y))
        if d > 1e-6:
            v.co.x *= m / d
            v.co.y *= m / d


def ceiling_fan(p):
    # Ventilateur de plafond : platine, tige, carter du moteur, cinq pales en bois sur leurs bras, globe.
    H = 0.5
    p.cylinder(0.0, 0.0, H - 0.03, H, 0.07, 0.07, "MEUBLE_peint_blanc", 24)
    p.cylinder(0.0, 0.0, H - 0.3, H - 0.03, 0.012, 0.012, "MEUBLE_peint_blanc", 12)
    p.cylinder(0.0, 0.0, 0.1, H - 0.3, 0.13, 0.08, "MEUBLE_peint_blanc", 32)
    for k in range(5):
        a = k * 2 * math.pi / 5
        blade = p.box(0.16, -0.065, 0.13, 0.72, 0.065, 0.142, "MEUBLE_bois_noyer", 0.004)
        arm = p.box(0.08, -0.02, 0.12, 0.24, 0.02, 0.135, "MEUBLE_metal_inox", 0.004)
        for bm in (blade, arm):
            bmesh.ops.rotate(bm, cent=Vector((0, 0, 0.13)), matrix=Matrix.Rotation(math.radians(8), 3, "X"), verts=bm.verts)
            bmesh.ops.rotate(bm, cent=Vector((0, 0, 0)), matrix=Matrix.Rotation(a, 3, "Z"), verts=bm.verts)
    p.sphere(0.0, 0.0, 0.08, 0.08, "LAMPE_abatjour_lin", 0.8, 20)


def table_lamp(p):
    # Lampe à poser : pied en céramique bombé, tige, abat-jour en lin (lumineux le soir : LAMPE_).
    p.sphere(0.0, 0.0, 0.11, 0.1, "MEUBLE_ceramique_blanc", 1.1, 24)
    p.cylinder(0.0, 0.0, 0.0, 0.02, 0.07, 0.07, "MEUBLE_metal_inox", 24)
    p.cylinder(0.0, 0.0, 0.2, 0.34, 0.008, 0.008, "MEUBLE_metal_inox", 10)
    p.cylinder(0.0, 0.0, 0.3, 0.48, 0.17, 0.12, "LAMPE_abatjour_lin", 32)


def rug_rect(p):
    # Tapis rectangulaire 2 × 1,4 m : champ à motif, bordure unie, franges aux deux bouts. (Mis à la taille voulue par
    # city/kenney.place.)
    L, Wd = 2.0, 1.4
    p.box(-L / 2, -Wd / 2, 0.0, L / 2, Wd / 2, 0.012, "MEUBLE_tissu_canape", 0.004, 2)
    p.box(-L / 2 + 0.12, -Wd / 2 + 0.12, 0.0005, L / 2 - 0.12, Wd / 2 - 0.12, 0.0135, "MEUBLE_tissu_coussin", 0.002, 1)
    for sx in (-1, 1):
        for k in range(28):
            y = -Wd / 2 + 0.04 + k * (Wd - 0.08) / 27
            p.box(sx * L / 2 - (0.0 if sx > 0 else 0.07), y - 0.006, 0.0, sx * L / 2 + (0.07 if sx > 0 else 0.0), y + 0.006,
                  0.004, "MEUBLE_tissu_drap", 0.0)


def rug_round(p):
    # Tapis rond Ø 1,6 m : couronne unie, centre à motif.
    p.cylinder(0.0, 0.0, 0.0, 0.012, 0.8, 0.8, "MEUBLE_tissu_canape", 64)
    p.cylinder(0.0, 0.0, 0.0005, 0.0135, 0.66, 0.66, "MEUBLE_tissu_coussin", 64)


def bench_low(p):
    # Banquette basse capitonnée : piètement en bois clair, coussin long en tissu (dessus à 0,45 m).
    L, Wd = 1.4, 0.45
    for sx in (-1, 1):
        for sy in (-1, 1):
            p.cylinder(sx * (L / 2 - 0.07), sy * (Wd / 2 - 0.06), 0.0, 0.3, 0.02, 0.026, "MEUBLE_bois_clair", 14)
    p.box(-L / 2, -Wd / 2, 0.28, L / 2, Wd / 2, 0.33, "MEUBLE_bois_clair", 0.01)
    p.cushion(-L / 2 + 0.01, -Wd / 2 + 0.01, 0.33, L / 2 - 0.01, Wd / 2 - 0.01, 0.45, "MEUBLE_tissu_canape", 0.05)


def school_desk(p):
    # Table-banc d'écolier deux places (école, collège) : banc devant (-Y, côté élève), plateau au fond (+Y) à 0,7 m avec
    # rainure à crayons, casier dessous, cadre en tube d'acier peint (patins, montants, longerons). Emprise 1,2 × 0,8 m.
    W = 1.2
    p.box(-W / 2, -0.02, 0.665, W / 2, 0.4, 0.71, "MEUBLE_bois_clair", 0.008)                 # plateau
    p.box(-W / 2 + 0.05, 0.33, 0.705, W / 2 - 0.05, 0.36, 0.712, "MEUBLE_bois_noyer", 0.0)   # rainure à crayons
    p.box(-W / 2 + 0.03, 0.0, 0.5, W / 2 - 0.03, 0.36, 0.52, "MEUBLE_bois_clair", 0.004)     # fond du casier
    for sx in (-1, 1):
        p.box(sx * (W / 2 - 0.03) - 0.01, 0.0, 0.52, sx * (W / 2 - 0.03) + 0.01, 0.36, 0.665, "MEUBLE_bois_clair", 0.003)
    p.box(-W / 2 + 0.03, 0.34, 0.52, W / 2 - 0.03, 0.36, 0.665, "MEUBLE_bois_clair", 0.003)  # dos du casier
    p.box(-W / 2, -0.4, 0.4, W / 2, -0.12, 0.44, "MEUBLE_bois_clair", 0.008)                  # banc
    for sx in (-1, 1):
        x = sx * (W / 2 - 0.05)
        p.bar((x, -0.38, 0.02), (x, 0.38, 0.02), 0.016, "MEUBLE_metal_gris", 10)            # patin
        p.bar((x, 0.32, 0.02), (x, 0.3, 0.665), 0.016, "MEUBLE_metal_gris", 10)             # montant du plateau
        p.bar((x, -0.3, 0.02), (x, -0.27, 0.4), 0.016, "MEUBLE_metal_gris", 10)             # montant du banc
        p.bar((x, -0.28, 0.3), (x, 0.31, 0.45), 0.012, "MEUBLE_metal_gris", 8)              # entretoise
        for y in (-0.38, 0.38):
            p.cylinder(x, y, 0.0, 0.012, 0.022, 0.022, "MEUBLE_peint_caoutchouc", 10)        # embouts


def teacher_desk(p):
    # Bureau du maître : plateau en bois clair, caisson à trois tiroirs à droite, voile de fond vers la classe (+Y), cahiers,
    # pot à craies. Le maître s'assoit côté -Y.
    W, D, H = 1.2, 0.6, 0.75
    y0, y1 = -D / 2, D / 2
    p.box(-W / 2, y0, H - 0.03, W / 2, y1, H, "MEUBLE_bois_clair", 0.008)
    p.box(-W / 2 + 0.02, y0 + 0.02, 0.0, -W / 2 + 0.05, y1 - 0.02, H - 0.03, "MEUBLE_bois_clair", 0.006)   # pied gauche
    p.box(-W / 2 + 0.05, y1 - 0.04, 0.2, W / 2 - 0.42, y1 - 0.02, H - 0.03, "MEUBLE_bois_clair", 0.005)    # voile de fond
    p.box(W / 2 - 0.42, y0 + 0.02, 0.0, W / 2 - 0.02, y1 - 0.02, H - 0.03, "MEUBLE_bois_clair", 0.008)    # caisson
    for k in range(3):
        z0 = 0.05 + k * 0.22
        p.box(W / 2 - 0.41, y0 + 0.005, z0, W / 2 - 0.03, y0 + 0.025, z0 + 0.2, "MEUBLE_bois_noyer", 0.005)
        p.handle(W / 2 - 0.22, y0 + 0.005, z0 + 0.15, 0.12, False)
    for k, mat in enumerate(("MEUBLE_peint_bleu", "MEUBLE_peint_rouge", "MEUBLE_peint_vert")):   # pile de cahiers
        p.box(-0.42, -0.08, H + k * 0.012, -0.2, 0.08 + k * 0.005, H + 0.011 + k * 0.012, mat, 0.002, 1)
    p.cylinder(0.2, 0.1, H, H + 0.1, 0.035, 0.04, "MEUBLE_ceramique_blanc", 16)              # pot à craies
    for k in range(4):
        p.cylinder(0.19 + 0.01 * k, 0.1, H + 0.08, H + 0.14, 0.005, 0.005, "MEUBLE_peint_blanc", 6)


def chalkboard(p):
    # Tableau noir mural (vert ardoise) 3,6 × 1,2 m : cadre en aluminium, auget à craies, éponge, craies. Fixé au mur (+Y),
    # bas à 0,9 m (le modèle commence au bas de l'auget, 0,84 m : y de pose).
    W, z0, z1 = 3.6, 0.9, 2.1
    p.box(-W / 2, 0.0, z0, W / 2, 0.02, z1, "MEUBLE_peint_ardoise", 0.0)
    for (a, b_, c, d) in ((-W / 2 - 0.03, z1, W / 2 + 0.03, z1 + 0.04), (-W / 2 - 0.03, z0 - 0.04, W / 2 + 0.03, z0)):
        p.box(a, -0.01, b_, c, 0.025, d, "MEUBLE_metal_inox", 0.006)
    for sx in (-1, 1):
        p.box(sx * W / 2 - 0.03 * (sx < 0), -0.01, z0, sx * W / 2 + 0.03 * (sx > 0), 0.025, z1, "MEUBLE_metal_inox", 0.006)
    p.box(-W / 2, -0.08, z0 - 0.06, W / 2, 0.0, z0 - 0.04, "MEUBLE_metal_inox", 0.006)          # auget
    p.box(-W / 2, -0.085, z0 - 0.06, W / 2, -0.075, z0 - 0.02, "MEUBLE_metal_inox", 0.004)
    p.box(0.9, -0.07, z0 - 0.04, 1.05, -0.02, z0 + 0.0, "MEUBLE_peint_jaune", 0.008)          # éponge
    for k in range(3):
        p.bar((-0.9 + k * 0.12, -0.04, z0 - 0.033), (-0.83 + k * 0.12, -0.04, z0 - 0.033), 0.005, "MEUBLE_peint_blanc", 6)


def office_desk(p):
    # Bureau de direction 1,5 × 0,75 m : plateau en noyer, piètement en acier noir en « U », voile de fond (+Y : côté
    # visiteurs), caisson à tiroirs, goulotte, porte-documents et sous-main. On s'assoit côté -Y.
    W, D, H = 1.5, 0.75, 0.76
    y0, y1 = -D / 2, D / 2
    p.box(-W / 2, y0, H - 0.035, W / 2, y1, H, "MEUBLE_bois_noyer", 0.01)
    for sx in (-1, 1):
        x = sx * (W / 2 - 0.05)
        p.box(x - 0.025, y0 + 0.04, 0.0, x + 0.025, y0 + 0.09, H - 0.035, "MEUBLE_metal_noir", 0.006)
        p.box(x - 0.025, y1 - 0.09, 0.0, x + 0.025, y1 - 0.04, H - 0.035, "MEUBLE_metal_noir", 0.006)
        p.box(x - 0.025, y0 + 0.04, H - 0.08, x + 0.025, y1 - 0.04, H - 0.035, "MEUBLE_metal_noir", 0.006)
    p.box(-W / 2 + 0.08, y1 - 0.06, 0.25, W / 2 - 0.08, y1 - 0.04, H - 0.035, "MEUBLE_bois_noyer", 0.004)   # voile
    p.box(W / 2 - 0.5, y0 + 0.06, 0.04, W / 2 - 0.1, y1 - 0.1, 0.6, "MEUBLE_peint_blanc", 0.008)          # caisson
    for k in range(3):
        z0 = 0.06 + k * 0.18
        p.box(W / 2 - 0.49, y0 + 0.05, z0, W / 2 - 0.11, y0 + 0.065, z0 + 0.16, "MEUBLE_peint_blanc", 0.004)
        p.handle(W / 2 - 0.3, y0 + 0.05, z0 + 0.12, 0.12, False)
    p.box(-0.35, -0.2, H, 0.15, 0.1, H + 0.004, "MEUBLE_tissu_skai_noir", 0.002, 1)                      # sous-main
    p.box(-0.65, 0.05, H, -0.4, 0.3, H + 0.08, "MEUBLE_metal_noir", 0.004, 1)                             # corbeille à courrier
    for k in range(3):
        p.box(-0.63, 0.07, H + 0.01 + k * 0.022, -0.42, 0.28, H + 0.018 + k * 0.022, "MEUBLE_peint_blanc", 0.0)


def archive_shelf(p):
    # Rayonnage d'archives 0,9 × 0,5 × 2 m : montants perforés en acier, cinq tablettes, boîtes d'archives en carton
    # étiquetées, classeurs.
    W, D, H = 0.9, 0.5, 2.0
    for sx in (-1, 1):
        for sy in (-1, 1):
            p.box(sx * W / 2 - 0.02 * (sx > 0), sy * D / 2 - 0.02 * (sy > 0), 0.0,
                  sx * W / 2 + 0.02 * (sx < 0), sy * D / 2 + 0.02 * (sy < 0), H, "MEUBLE_metal_gris", 0.003, 1)
    for k in range(5):
        z = 0.08 + k * 0.47
        p.box(-W / 2, -D / 2, z, W / 2, D / 2, z + 0.025, "MEUBLE_metal_inox", 0.003, 1)
        if k == 4:
            break
        for j in range(3):
            x = -W / 2 + 0.02 + j * 0.29
            if (k + j) % 4 == 3:                                                   # classeurs debout
                for q in range(4):
                    p.box(x + q * 0.065, -0.2, z + 0.025, x + q * 0.065 + 0.06, 0.2, z + 0.34,
                          ("MEUBLE_peint_bleu", "MEUBLE_peint_rouge", "MEUBLE_peint_vert", "MEUBLE_peint_jaune")[q], 0.004, 1)
                continue
            p.box(x, -0.22, z + 0.025, x + 0.27, 0.2, z + 0.33, "MEUBLE_peint_carton", 0.006, 1)
            p.box(x + 0.08, -0.223, z + 0.2, x + 0.19, -0.219, z + 0.27, "MEUBLE_peint_blanc", 0.0)   # étiquette
            p.box(x + 0.11, -0.224, z + 0.08, x + 0.16, -0.218, z + 0.11, "MEUBLE_metal_fonte", 0.0)  # poignée


def _piano_outline():
    """Contour d'un piano à queue vu de dessus (clavier à -Y, côté des basses à gauche, queue arrondie vers +Y)."""
    pts = [(-0.75, -0.75), (0.75, -0.75), (0.75, -0.35)]
    for k in range(1, 9):                                   # courbe de l'éclisse (côté des aigus)
        t = k / 8
        pts.append((0.75 - 0.5 * math.sin(t * math.pi / 2) ** 1.5, -0.35 + 0.75 * t))
    for k in range(1, 10):                                  # queue arrondie
        a = -math.pi / 2 * 0 + k * math.pi / 10
        pts.append((-0.25 + 0.5 * math.cos(a) * 0.98, 0.4 + 0.6 * math.sin(a)))
    pts.append((-0.75, 0.55))
    return pts


def grand_piano(p):
    # Piano à queue laqué noir : caisse au contour galbé, couvercle ouvert sur sa béquille, pupitre, clavier (52 touches
    # blanches, noires en relief), trois pieds fuselés, lyre et pédales, banquette capitonnée devant. Clavier côté -Y.
    out = _piano_outline()
    p.prism(out, 0.62, 0.93, "MEUBLE_peint_piano")
    inner = [(x * 0.96, y * 0.96 + 0.01) for x, y in out]
    p.prism(inner, 0.93, 0.935, "MEUBLE_bois_noyer")                                    # table d'harmonie (bord)
    lid = p.prism(out, 0.0, 0.02, "MEUBLE_peint_piano")                                 # couvercle ouvert
    bmesh.ops.rotate(lid, cent=Vector((-0.75, 0, 0)), matrix=Matrix.Rotation(math.radians(-35), 3, "Y"), verts=lid.verts)
    bmesh.ops.translate(lid, vec=Vector((0, 0, 0.94)), verts=lid.verts)
    p.bar((0.55, 0.15, 0.93), (0.55, 0.15, 0.93 + 0.75), 0.008, "MEUBLE_peint_piano", 8)   # béquille
    # clavier
    p.box(-0.75, -0.98, 0.6, 0.75, -0.75, 0.7, "MEUBLE_peint_piano", 0.01)
    for sx in (-1, 1):                                                                   # joues
        p.box(sx * 0.75 - 0.05 * (sx > 0), -0.98, 0.7, sx * 0.75 + 0.05 * (sx < 0), -0.75, 0.8, "MEUBLE_peint_piano", 0.01)
    p.box(-0.69, -0.96, 0.7, 0.69, -0.78, 0.722, "MEUBLE_peint_blanc", 0.002, 1)
    n_w = 52
    kw = 1.38 / n_w
    for i in range(n_w):                                                                 # joints entre les blanches
        x = -0.69 + i * kw
        p.box(x - 0.0008, -0.96, 0.721, x + 0.0008, -0.78, 0.7225, "CITY_dark", 0.0)
        if i % 7 in (0, 1, 3, 4, 5) and i < n_w - 1:                                      # noires
            p.box(x + kw * 0.68, -0.88, 0.722, x + kw * 1.32, -0.78, 0.738, "CITY_dark", 0.002, 1)
    p.box(-0.72, -0.78, 0.7, 0.72, -0.74, 0.83, "MEUBLE_peint_piano", 0.006)             # barre du cylindre
    desk = p.box(-0.4, -0.01, 0.0, 0.4, 0.01, 0.25, "MEUBLE_peint_piano", 0.004)         # pupitre incliné
    bmesh.ops.rotate(desk, cent=Vector((0, 0, 0)), matrix=Matrix.Rotation(math.radians(15), 3, "X"), verts=desk.verts)
    bmesh.ops.translate(desk, vec=Vector((0.0, -0.6, 0.93)), verts=desk.verts)
    p.box(-0.3, -0.66, 1.0, 0.3, -0.64, 1.18, "MEUBLE_peint_blanc", 0.0)                 # partition
    for x, y in ((-0.62, -0.62), (0.62, -0.62), (-0.35, 0.82)):                        # pieds
        p.cylinder(x, y, 0.0, 0.62, 0.035, 0.055, "MEUBLE_peint_piano", 16)
        p.cylinder(x, y, 0.0, 0.03, 0.03, 0.03, "MEUBLE_metal_inox", 12)                 # roulette
    p.box(-0.08, -0.5, 0.08, 0.08, -0.44, 0.62, "MEUBLE_peint_piano", 0.006)             # lyre
    p.box(-0.12, -0.56, 0.06, 0.12, -0.44, 0.1, "MEUBLE_peint_piano", 0.006)
    for k in range(3):                                                                   # pédales
        p.box(-0.06 + k * 0.05 - 0.012, -0.64, 0.07, -0.06 + k * 0.05 + 0.012, -0.56, 0.085, "MEUBLE_metal_inox", 0.004)
    # banquette (dessus à 0,5 m)
    for sx in (-1, 1):
        for sy in (-1, 1):
            p.cylinder(sx * 0.33, -1.3 + sy * 0.13, 0.0, 0.42, 0.022, 0.03, "MEUBLE_peint_piano", 12)
    p.box(-0.38, -1.47, 0.4, 0.38, -1.13, 0.44, "MEUBLE_peint_piano", 0.01)
    p.cushion(-0.37, -1.46, 0.44, 0.37, -1.14, 0.5, "MEUBLE_tissu_skai_noir", 0.03)


def bar_back(p):
    # Meuble de bar arrière 3,6 m : bas à portes (plinthe, poignées), plan en marbre, fond en noyer, trois tablettes en
    # verre sur consoles en laiton, réglette lumineuse (LAMPE_) sous chaque tablette. Les bouteilles sont posées par le lieu.
    W = 3.6
    p.box(-W / 2 + 0.03, -0.17, 0.0, W / 2 - 0.03, 0.2, 0.08, "CITY_dark", 0.004)
    p.box(-W / 2, -0.2, 0.08, W / 2, 0.2, 0.86, "MEUBLE_bois_noyer", 0.01)
    for k in range(6):
        x0 = -W / 2 + 0.01 + k * (W - 0.02) / 6
        p.box(x0 + 0.004, -0.212, 0.1, x0 + (W - 0.02) / 6 - 0.004, -0.2, 0.84, "MEUBLE_bois_noyer", 0.006)
        p.handle(x0 + (W - 0.02) / 6 - 0.06, -0.2, 0.7, 0.14, True, "MEUBLE_metal_laiton")
    p.box(-W / 2 - 0.02, -0.23, 0.86, W / 2 + 0.02, 0.2, 0.9, "MEUBLE_ceramique_marbre", 0.008)
    p.box(-W / 2, 0.17, 0.9, W / 2, 0.2, 2.45, "MEUBLE_bois_noyer", 0.006)                 # fond
    for r in range(3):
        z = 1.22 + r * 0.42
        p.box(-W / 2 + 0.05, -0.12, z, W / 2 - 0.05, 0.17, z + 0.018, "VEHICULE_vitre_douche", 0.003, 1)
        p.box(-W / 2 + 0.05, 0.14, z - 0.025, W / 2 - 0.05, 0.17, z - 0.005, "LAMPE_reglette", 0.002, 1)
        for k in range(5):
            x = -W / 2 + 0.15 + k * (W - 0.3) / 4
            p.box(x - 0.012, -0.1, z - 0.04, x + 0.012, 0.17, z, "MEUBLE_metal_laiton", 0.004, 1)
    for sx in (-1, 1):                                                                    # montants
        p.box(sx * W / 2 - 0.04 * (sx > 0), -0.15, 0.9, sx * W / 2 + 0.04 * (sx < 0), 0.2, 2.45, "MEUBLE_bois_noyer", 0.008)
    p.box(-W / 2 - 0.03, -0.18, 2.45, W / 2 + 0.03, 0.2, 2.5, "MEUBLE_bois_noyer", 0.01)  # corniche


def airport_seats(p):
    # Rangée de trois sièges d'aéroport sur poutre (1,8 m) : poutre en acier, deux pieds en T, coques en tissu (teintées
    # par le lieu), accoudoirs en aluminium entre les places. Assis côté -Y.
    p.box(-0.9, -0.03, 0.3, 0.9, 0.03, 0.36, "MEUBLE_metal_inox", 0.01)                    # poutre
    for sx in (-1, 1):
        x = sx * 0.75
        p.box(x - 0.03, -0.03, 0.0, x + 0.03, 0.03, 0.3, "MEUBLE_metal_inox", 0.008)
        p.box(x - 0.04, -0.28, 0.0, x + 0.04, 0.28, 0.025, "MEUBLE_metal_inox", 0.008)
    for k in range(3):
        u = -0.6 + k * 0.6
        p.box(u - 0.02, -0.05, 0.36, u + 0.02, 0.05, 0.4, "MEUBLE_metal_gris", 0.004)        # console
        seat = p.cushion(u - 0.26, -0.24, 0.39, u + 0.26, 0.2, 0.46, "MEUBLE_tissu_canape", 0.03)
        back = p.cushion(u - 0.25, 0.14, 0.45, u + 0.25, 0.22, 0.9, "MEUBLE_tissu_canape", 0.03)
        bmesh.ops.rotate(back, cent=Vector((u, 0.18, 0.45)), matrix=Matrix.Rotation(math.radians(-12), 3, "X"), verts=back.verts)
    for x in (-0.9, -0.3, 0.3, 0.9):                                                         # accoudoirs
        p.box(x - 0.025, -0.2, 0.6, x + 0.025, 0.12, 0.63, "MEUBLE_metal_inox", 0.01)
        p.box(x - 0.015, 0.05, 0.36, x + 0.015, 0.09, 0.6, "MEUBLE_metal_inox", 0.006)


def sun_lounger(p):
    # Transat de piscine / plage (1,9 m) : cadre en tube d'aluminium, lattes blanches, dossier relevé à 40° (+Y),
    # roues au pied, matelas fin (tissu, teinté par le lieu : la serviette).
    for sx in (-1, 1):
        x = sx * 0.3
        p.bar((x, -0.95, 0.3), (x, 0.3, 0.3), 0.016, "MEUBLE_metal_inox", 10)
        p.bar((x, -0.85, 0.0), (x, -0.85, 0.3), 0.014, "MEUBLE_metal_inox", 10)
        p.bar((x, 0.2, 0.06), (x, 0.2, 0.3), 0.014, "MEUBLE_metal_inox", 10)
        w = p.cylinder(0.0, 0.0, -0.02, 0.02, 0.06, 0.06, "MEUBLE_peint_caoutchouc", 16, axis="X")
        bmesh.ops.translate(w, vec=Vector((x, 0.2, 0.08)), verts=w.verts)
    for k in range(13):                                                                    # lattes de l'assise
        y = -0.93 + k * 0.095
        p.box(-0.29, y, 0.31, 0.29, y + 0.075, 0.33, "MEUBLE_peint_blanc", 0.006, 1)
    back = []
    for sx in (-1, 1):
        back.append(p.bar((sx * 0.3, 0.3, 0.3), (sx * 0.3, 1.0, 0.3), 0.016, "MEUBLE_metal_inox", 10))
    for k in range(7):
        y = 0.32 + k * 0.095
        back.append(p.box(-0.29, y, 0.31, 0.29, y + 0.075, 0.33, "MEUBLE_peint_blanc", 0.006, 1))
    back.append(p.cushion(-0.27, 0.32, 0.33, 0.27, 0.98, 0.37, "MEUBLE_tissu_drap", 0.02))
    for bm in back:
        bmesh.ops.rotate(bm, cent=Vector((0, 0.3, 0.32)), matrix=Matrix.Rotation(math.radians(40), 3, "X"), verts=bm.verts)
    p.cushion(-0.27, -0.92, 0.33, 0.27, 0.3, 0.37, "MEUBLE_tissu_drap", 0.02)
    for sx in (-1, 1):                                                                     # béquille du dossier
        p.bar((sx * 0.27, 0.32, 0.3), (sx * 0.27, 0.62, 0.55), 0.01, "MEUBLE_metal_inox", 8)


def parasol(p):
    # Parasol (Ø 2,4 m) : pied lesté, mât en deux parties, toile à huit pans (tissu, teinté par le lieu), baleines, mât
    # coiffé d'un embout.
    p.cylinder(0.0, 0.0, 0.0, 0.08, 0.25, 0.22, "MEUBLE_metal_fonte", 28)
    p.cylinder(0.0, 0.0, 0.08, 2.4, 0.022, 0.022, "MEUBLE_metal_inox", 12)
    p.cylinder(0.0, 0.0, 1.5, 1.56, 0.03, 0.03, "MEUBLE_metal_inox", 12)                 # manchon
    p.cylinder(0.0, 0.0, 2.05, 2.38, 1.2, 0.06, "MEUBLE_tissu_canape", 8)                # toile
    p.cylinder(0.0, 0.0, 2.38, 2.48, 0.05, 0.02, "MEUBLE_metal_inox", 12)                # embout
    for k in range(8):
        a = (k + 0.5) * math.pi / 4
        rx, ry = 1.18 * math.cos(a) * math.cos(math.pi / 8), 1.18 * math.sin(a) * math.cos(math.pi / 8)
        p.bar((0, 0, 1.75), (rx * 0.55, ry * 0.55, 2.2), 0.006, "MEUBLE_metal_inox", 6)    # baleines sous la toile
        p.bar((rx, ry, 2.04), (rx * 1.02, ry * 1.02, 1.99), 0.008, "MEUBLE_metal_inox", 6) # embouts des baleines


def park_bench(p):
    # Banc de parc 1,8 m : flasques en fonte noire galbés (pied, accoudoir), assise de cinq lattes et dossier incliné de
    # trois lattes en bois (dessus de l'assise à 0,45 m), dossier côté +Y.
    for sx in (-1, 1):
        x = sx * 0.82
        p.box(x - 0.025, -0.28, 0.0, x + 0.025, -0.2, 0.42, "MEUBLE_metal_fonte", 0.008)        # pied avant
        p.box(x - 0.025, 0.12, 0.0, x + 0.025, 0.2, 0.42, "MEUBLE_metal_fonte", 0.008)          # pied arrière
        p.box(x - 0.025, -0.28, 0.0, x + 0.025, 0.2, 0.04, "MEUBLE_metal_fonte", 0.008)          # patin
        p.box(x - 0.025, -0.24, 0.38, x + 0.025, 0.22, 0.42, "MEUBLE_metal_fonte", 0.008)        # traverse d'assise
        p.bar((x, 0.18, 0.42), (x, 0.3, 0.85), 0.022, "MEUBLE_metal_fonte", 10)               # montant du dossier
        p.box(x - 0.035, -0.3, 0.62, x + 0.035, 0.12, 0.66, "MEUBLE_metal_fonte", 0.015)         # accoudoir
        p.bar((x, -0.26, 0.42), (x, -0.26, 0.64), 0.018, "MEUBLE_metal_fonte", 10)
        p.sphere(x, -0.3, 0.64, 0.03, "MEUBLE_metal_fonte", 1.0, 10)                            # volute
    for k in range(5):                                                                          # assise
        y = -0.26 + k * 0.095
        p.box(-0.9, y, 0.42, 0.9, y + 0.08, 0.455, "MEUBLE_bois_clair", 0.008)
    for k in range(3):                                                                          # dossier
        z = 0.52 + k * 0.12
        y = 0.2 + (z - 0.42) * 0.28
        p.box(-0.9, y, z, 0.9, y + 0.03, z + 0.09, "MEUBLE_bois_clair", 0.008)


def picnic_table(p):
    # Table de pique-nique en bois : plateau de cinq planches, deux bancs, piètements en A, entretoises.
    for k in range(5):
        y = -0.4 + k * 0.162
        p.box(-0.9, y, 0.72, 0.9, y + 0.15, 0.76, "MEUBLE_bois_clair", 0.008)
    for sy in (-1, 1):
        for k in range(2):
            y = sy * 0.58 + (k - 0.5) * 0.15
            p.box(-0.9, y - 0.07, 0.42, 0.9, y + 0.07, 0.46, "MEUBLE_bois_clair", 0.008)
    for sx in (-1, 1):
        x = sx * 0.68
        p.bar((x, -0.7, 0.0), (x, -0.12, 0.72), 0.04, "MEUBLE_bois_noyer", 8)
        p.bar((x, 0.7, 0.0), (x, 0.12, 0.72), 0.04, "MEUBLE_bois_noyer", 8)
        p.box(x - 0.04, -0.75, 0.36, x + 0.04, 0.75, 0.42, "MEUBLE_bois_noyer", 0.008)          # support des bancs
        p.box(x - 0.04, -0.4, 0.66, x + 0.04, 0.4, 0.72, "MEUBLE_bois_noyer", 0.008)            # support du plateau
    p.bar((-0.68, 0.0, 0.4), (0.68, 0.0, 0.4), 0.03, "MEUBLE_bois_noyer", 8)                    # entretoise


def trash_bin(p):
    # Poubelle de rue : corbeille ronde à lames verticales sur un pied, couvercle bombé à ouverture, sac.
    p.cylinder(0.0, 0.0, 0.0, 0.03, 0.18, 0.18, "MEUBLE_metal_fonte", 20)
    p.cylinder(0.0, 0.0, 0.03, 0.12, 0.04, 0.04, "MEUBLE_metal_fonte", 12)
    p.cylinder(0.0, 0.0, 0.12, 0.15, 0.27, 0.27, "MEUBLE_metal_fonte", 28)
    for k in range(20):
        a = k * math.tau / 20
        p.box(-0.015, -0.006, 0.15, 0.015, 0.006, 0.82, "MEUBLE_peint_vert", 0.003, 1)
        bm = p.parts[-1][0]
        bmesh.ops.translate(bm, vec=Vector((0.27, 0, 0)), verts=bm.verts)
        bmesh.ops.rotate(bm, cent=Vector((0, 0, 0)), matrix=Matrix.Rotation(a, 3, "Z"), verts=bm.verts)
    for z in (0.3, 0.78):
        p.cylinder(0.0, 0.0, z, z + 0.03, 0.285, 0.285, "MEUBLE_metal_fonte", 28)
    p.cylinder(0.0, 0.0, 0.15, 0.7, 0.25, 0.25, "MEUBLE_tissu_skai_noir", 20)                    # sac
    p.cylinder(0.0, 0.0, 0.82, 0.86, 0.3, 0.3, "MEUBLE_metal_fonte", 28)
    p.sphere(0.0, 0.0, 0.86, 0.29, "MEUBLE_peint_vert", 0.3, 20)                                # couvercle bombé
    p.box(-0.12, -0.31, 0.86, 0.12, -0.2, 0.92, "CITY_dark", 0.01)                              # ouverture


def stadium_seat(p):
    # Siège coque de tribune (plastique teinté par le lieu : matière « tissu » remplacée) sur pied en acier.
    p.box(-0.03, -0.12, 0.0, 0.03, 0.08, 0.06, "MEUBLE_metal_gris", 0.008, 1)
    p.box(-0.02, -0.02, 0.06, 0.02, 0.02, 0.18, "MEUBLE_metal_gris", 0.006, 1)
    p.cushion(-0.21, -0.2, 0.18, 0.21, 0.16, 0.23, "MEUBLE_tissu_skai_noir", 0.025)
    back = p.cushion(-0.2, 0.12, 0.2, 0.2, 0.17, 0.5, "MEUBLE_tissu_skai_noir", 0.025)
    bmesh.ops.rotate(back, cent=Vector((0, 0.15, 0.2)), matrix=Matrix.Rotation(math.radians(-10), 3, "X"), verts=back.verts)


def lecture_seat(p):
    # Fauteuil d'amphithéâtre (0,56 m de large) : flasques latéraux en acier, assise et dossier rembourrés en skaï noir,
    # coques arrière en bois clair, accoudoirs. Assis côté -Y.
    for sx in (-1, 1):
        x = sx * 0.28
        p.box(x - 0.015, -0.12, 0.0, x + 0.015, 0.2, 0.62, "MEUBLE_metal_gris", 0.006)
        p.box(x - 0.03, -0.25, 0.62, x + 0.03, 0.2, 0.66, "MEUBLE_bois_clair", 0.012)            # accoudoir
    p.box(-0.25, -0.24, 0.38, 0.25, 0.18, 0.42, "MEUBLE_bois_clair", 0.01)                         # coque d'assise
    p.cushion(-0.24, -0.23, 0.42, 0.24, 0.17, 0.48, "MEUBLE_tissu_skai_noir", 0.025)
    back = p.box(-0.25, 0.17, 0.45, 0.25, 0.2, 0.98, "MEUBLE_bois_clair", 0.01)
    pad = p.cushion(-0.23, 0.13, 0.5, 0.23, 0.17, 0.94, "MEUBLE_tissu_skai_noir", 0.025)
    for bm in (back, pad):
        bmesh.ops.rotate(bm, cent=Vector((0, 0.18, 0.45)), matrix=Matrix.Rotation(math.radians(-10), 3, "X"), verts=bm.verts)


# Petits objets posés par dizaines dans les lieux (îlot de l'électroménager, comptoirs) : moitié moins de segments.
LOW_DETAIL = {"microwave", "toaster", "kitchen_blender", "coffee_machine", "radio", "speaker_small", "laptop",
              "table_lamp", "monitor", "school_desk", "stadium_seat"}

# Objets de décor des lieux (pas au catalogue) : remplacent des modèles Kenney (tools/blender/city/kenney.py REAL).
DECOR = {"monitor": monitor, "round_table": round_table, "decor_chair": decor_chair, "decor_armchair": decor_armchair,
         "washer": washer, "dryer": dryer, "washer_dryer": washer_dryer, "microwave": microwave, "toaster": toaster,
         "kitchen_blender": kitchen_blender, "coffee_machine": coffee_machine, "radio": radio, "speaker": speaker,
         "speaker_small": speaker_small, "laptop": laptop, "bar_stool": bar_stool, "ceiling_fan": ceiling_fan,
         "table_lamp": table_lamp, "rug_rect": rug_rect, "rug_round": rug_round, "bench_low": bench_low,
         "school_desk": school_desk, "teacher_desk": teacher_desk, "chalkboard": chalkboard,
         "lecture_seat": lecture_seat, "office_desk": office_desk, "archive_shelf": archive_shelf,
         "grand_piano": grand_piano, "bar_back": bar_back, "airport_seats": airport_seats,
         "sun_lounger": sun_lounger, "parasol": parasol, "park_bench": park_bench, "picnic_table": picnic_table,
         "trash_bin": trash_bin, "stadium_seat": stadium_seat}

FURNITURE = {
    "fridge": fridge, "kitchen_counter": kitchen_counter, "kitchen_sink": kitchen_sink, "dining_table": dining_table,
    "sofa": sofa, "bed_double": bed_double, "bed_single": bed_single, "wardrobe": wardrobe, "bookshelf": bookshelf,
    "tv_stand": tv_stand, "desk": desk, "office_chair": office_chair, "floor_lamp": floor_lamp,
    "toilet": toilet, "bathroom_sink": bathroom_sink, "shower": shower, "bathtub": bathtub, "crib": crib,
    **DECOR,
    **GYM,
}


def export(obj, out_dir, fid):
    os.makedirs(out_dir, exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.gltf(filepath=os.path.join(out_dir, fid + ".glb"), export_format="GLB", use_selection=True,
                              export_yup=True, export_apply=True)


def preview(fid, folder):
    os.makedirs(folder, exist_ok=True)
    scene = bpy.context.scene
    try:
        scene.render.engine = "BLENDER_WORKBENCH"
    except TypeError:
        pass
    scene.display.shading.light = "STUDIO"
    scene.display.shading.color_type = "TEXTURE"
    scene.render.resolution_x = scene.render.resolution_y = 400
    if not scene.world:
        scene.world = bpy.data.worlds.new("w")
    cam = bpy.data.objects.get("cam") or bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    if cam.name not in scene.collection.objects:
        scene.collection.objects.link(cam)
    scene.camera = cam
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = 3.2
    center = Vector((0.0, 0.0, 0.7))
    cam.location = center + Vector((-0.7, -1.0, 0.65)).normalized() * 8.0
    cam.rotation_euler = (center - cam.location).to_track_quat("-Z", "Y").to_euler()
    scene.render.filepath = os.path.join(folder, fid + ".png")
    bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    out_dir = args[0] if args and args[0] != "-" else os.path.join(ROOT, "assets", "furniture")
    previews = args[1] if len(args) > 1 and args[1] != "-" else None
    BEDS = gammes.catalog()
    ids = args[2:] or list(FURNITURE) + list(BEDS)
    for fid in ids:
        if fid in BEDS:
            # Gammes : un modèle par coloris (<id>__<coloris>.glb) ; le premier coloris est aussi <id>.glb.
            bed = BEDS[fid]
            parts = []
            for k, (vid, _swatch, roles) in enumerate(bed["variants"]):
                bpy.ops.wm.read_factory_settings(use_empty=True)
                p = Piece(fid)
                extra = bed["build"](p, bed["resolve"](roles)) or {}
                obj = p.build()
                export(obj, out_dir, f"{fid}__{vid}")
                if k == 0:
                    export(obj, out_dir, fid)
                # Pièces mobiles (portes) : un modèle par coloris, <id>_<pièce>__<coloris>.glb (+ <id>_<pièce>.glb).
                for name, piece, hinge, angle in extra.get("parts", []) if isinstance(extra, dict) else []:
                    part = piece.build()
                    export(part, out_dir, f"{fid}_{name}__{vid}")
                    if k == 0:
                        export(part, out_dir, f"{fid}_{name}")
                        parts.append({"name": name, "model": f"{fid}_{name}.glb", "hinge": [hinge[0], hinge[2], -hinge[1]],
                                      "axis": [0.0, 1.0, 0.0], "open": angle})
            parts_file = os.path.join(out_dir, fid + ".parts.json")
            if parts:
                import json
                with open(parts_file, "w", encoding="utf-8") as f:
                    json.dump({"parts": parts}, f, indent=2)
            elif os.path.exists(parts_file):
                os.remove(parts_file)
            if previews:
                preview(f"{fid}__{vid}", previews)
            print("[meuble]", fid, len(bed["variants"]), "coloris")
            continue
        bpy.ops.wm.read_factory_settings(use_empty=True)
        p = Piece(fid, 0.5 if fid in LOW_DETAIL else 1.0)
        extra = FURNITURE[fid](p) or {}
        obj = p.build()
        export(obj, out_dir, fid)
        # Pièces mobiles (portes du réfrigérateur…) : un modèle chacune, dans le repère du meuble, et leur charnière
        # dans <id>.parts.json (repère du jeu : X, Y en haut, Z = -Y de Blender ; angle d'ouverture autour de Y).
        parts = []
        for name, piece, hinge, angle in extra.get("parts", []):
            part = piece.build()
            export(part, out_dir, f"{fid}_{name}")
            parts.append({"name": name, "model": f"{fid}_{name}.glb", "hinge": [hinge[0], hinge[2], -hinge[1]],
                          "axis": [0.0, 1.0, 0.0], "open": angle})
        parts_file = os.path.join(out_dir, fid + ".parts.json")
        if parts:
            import json
            with open(parts_file, "w", encoding="utf-8") as f:
                json.dump({"parts": parts}, f, indent=2)
        elif os.path.exists(parts_file):
            os.remove(parts_file)
        if previews:
            preview(fid, previews)
        print("[meuble]", fid, len(obj.data.vertices), "sommets", f"+ {len(parts)} pièces mobiles" if parts else "")
