"""Outils communs des maisons modélisées (villa blanche, duplex...) : palette, maillages, fenêtres, murs percés, cloisons
d'après le plan du jeu (data/houses/<id>.json), découpage en morceaux et export (assets/houses/<id>/ + parts.json).

Repère d'une maison : X vers la droite de la façade, Y vers le fond de la parcelle (la rue du côté -Y), Z vers le haut ;
origine au centre de la parcelle, au sol ; mètres réels. Case (x, z) du plan -> X = x - largeur / 2, Y = profondeur / 2 - z.
"""
import json
import math
import os
import random
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

_TOOLS = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if _TOOLS not in sys.path:
    sys.path.insert(0, _TOOLS)
import plantes  # noqa: E402  (végétation partagée avec la ville : tools/blender/plantes.py)

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".."))
PALETTE = {}       # couleurs de la maison en cours (chaque maison y ajoute les siennes : PALETTE.update)
PARTITION = 0.12   # épaisseur des cloisons
WATER = ("water", "water_deep")  # eau des piscines : matériaux « EAU_piscine_… », shader d'eau du moteur
# Surfaces détaillées par le moteur (shaders/surface.glsl, mesh.frag) : sable, gazon des jardins, murs (enduit, brique,
# pierre), toits de tôle. Une maison complète ou corrige la table (GROUND.update) : « tile » est un carrelage de sol chez
# les unes, des tuiles de toit chez d'autres.
GROUND = {"sand": "SOL_sable", "lawn": "SOL_gazon", "lawn_stripe": "SOL_gazon",
          "wall": "MUR_enduit", "cream_shade": "MUR_enduit", "plinth": "MUR_enduit", "cornice": "MUR_enduit",
          "brick": "MUR_brique", "stone": "MUR_pierre", "stone_dark": "MUR_pierre", "stone_light": "MUR_pierre",
          "roof": "TOIT_tole", "roof_dark": "TOIT_tole", "tin": "TOIT_tole", "tin_dark": "TOIT_tole",
          "wood": "MEUBLE_bois", "wood_dark": "MEUBLE_bois", "door": "MEUBLE_bois",
          "glass": "VEHICULE_vitre",
          "skirting": "MEUBLE_peint", "casing": "MEUBLE_peint"}  # plinthes et chambranles laqués (cloisons)
# Couleurs communes à toutes les maisons (une maison peut les remplacer par PALETTE.update).
DEFAULTS = {"skirting": "#EEEAE4", "casing": "#F2EEE8"}
SKIRTING_H = 0.09   # hauteur des plinthes
SKIRTING_D = 0.012  # saillie des plinthes sur l'enduit
CASING_W = 0.07     # largeur des chambranles (vue de face)
CASING_D = 0.015    # saillie des chambranles  # vitres : reflets du ciel, gouttes de pluie (mesh.frag)
# Verre transparent (glTF « BLEND ») : on voit l'intérieur depuis la rue et le jardin depuis l'intérieur ; le moteur ne
# garde que la teinte légère et le reflet du ciel, plus marqué en vue rasante (mesh.frag).
TRANSPARENT = {"glass": 0.18}


def hex_linear(value):
    value = value.lstrip("#")
    srgb = [int(value[i:i + 2], 16) / 255 for i in (0, 2, 4)]
    return [c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in srgb] + [1.0]


def material(name):
    if name.startswith("plante:"):
        return plantes.material(name[len("plante:"):])
    full = f"EAU_piscine_{name}" if name in WATER else f"{GROUND[name]}_{name}" if name in GROUND else "MAISON_" + name
    mat = bpy.data.materials.get(full)
    if mat is None:
        mat = bpy.data.materials.new(full)
        mat.use_nodes = True
        bsdf = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
        color = PALETTE.get(name, DEFAULTS.get(name))
        bsdf.inputs["Base Color"].default_value = hex_linear(color)
        bsdf.inputs["Roughness"].default_value = 0.85
        mat.diffuse_color = hex_linear(color)
        if name in TRANSPARENT:
            bsdf.inputs["Alpha"].default_value = TRANSPARENT[name]
            bsdf.inputs["Roughness"].default_value = 0.05
            for attr, value in (("surface_render_method", "BLENDED"), ("blend_method", "BLEND")):
                try:
                    setattr(mat, attr, value)
                except (AttributeError, TypeError):
                    pass
    return mat


def apply_plant_normals(mesh):
    """Normales imposées de la végétation (attribut « plante_n », nul ailleurs) posées par coin de face ; les autres
    faces gardent leur ombrage (plat : normale de la face, lisse : normale du sommet)."""
    attr = mesh.attributes.get("plante_n")
    if attr is None:
        return
    vectors = [Vector(d.vector) for d in attr.data]
    mesh.attributes.remove(attr)
    if not any(v.length_squared > 1e-8 for v in vectors):
        return
    mesh.update()
    smooth = [p.use_smooth for p in mesh.polygons]
    corner = []
    for poly in mesh.polygons:
        for li in poly.loop_indices:
            vi = mesh.loops[li].vertex_index
            v = vectors[vi]
            if v.length_squared > 1e-8:
                corner.append(tuple(v.normalized()))
            else:
                corner.append(tuple(mesh.vertices[vi].normal if smooth[poly.index] else poly.normal))
    mesh.polygons.foreach_set("use_smooth", [True] * len(mesh.polygons))
    mesh.normals_split_custom_set(corner)


# ---------------------------------------------------------------- végétation des jardins (plantes.py)
def palm(g, x, y, h, seed=None, lean=None):
    """Cocotier de jardin (pied en x, y ; hauteur h)."""
    rng = random.Random(seed if seed is not None else int(x * 37 + y * 11))
    plantes.palm(g, Vector((x, y, 0.0)), rng, h, lean, "cocotier")


def shrub(g, x, y, z, radius, squash=0.85, flowers=False, seed=None):
    """Arbuste arrondi (pied à la hauteur z)."""
    rng = random.Random(seed if seed is not None else int(x * 53 + y * 29))
    plantes.bush(g, Vector((x, y, z)), rng, radius, ("haie", "haie_b", "bougainvillier") if flowers else ("haie", "haie_b"),
                 squash)


def cypress(g, x, y, h, radius=0.45, seed=None):
    rng = random.Random(seed if seed is not None else int(x * 41 + y * 17))
    plantes.cypress(g, Vector((x, y, 0.0)), rng, h, radius)


def tree(g, x, y, species="manguier", h=None, seed=None):
    rng = random.Random(seed if seed is not None else int(x * 61 + y * 23))
    plantes.tree(g, Vector((x, y, 0.0)), rng, species, h)


def potted_plant(g, x, y, size=1.0, pot_color="pot"):
    """Pot de terre cuite et sa plante tropicale."""
    g.cylinder(x, y, 0.0, 0.2 * size, 0.38 * size, pot_color, segments=14, radius_top=0.26 * size)
    plantes.tropical_clump(g, Vector((x, y, 0.36 * size)), random.Random(int(x * 71 + y * 13)), 0.75 * size, 6)


class Builder:
    """Un objet (un maillage) par grande partie de la maison : il se coupe (ouvertures) et s'exporte proprement."""

    def __init__(self, name, collection):
        self.name = name
        self.collection = collection
        self.bm = bmesh.new()
        self.materials = []

    def slot(self, color):
        if color not in self.materials:
            self.materials.append(color)
        return self.materials.index(color)

    def box(self, x0, y0, z0, x1, y1, z1, color):
        if color in WATER:  # eau d'une piscine : coordonnées 0..1 sur le dessus (bassin dessiné par le moteur)
            xa, xb = sorted((x0, x1))
            ya, yb = sorted((y0, y1))
            za, zb = sorted((z0, z1))
            verts = [Vector(v) for v in ((xa, ya, za), (xb, ya, za), (xb, yb, za), (xa, yb, za),
                                         (xa, ya, zb), (xb, ya, zb), (xb, yb, zb), (xa, yb, zb))]
            faces = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
            self.surface(verts, faces, color, [[(0.0, 0.0)] * 4, [(0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0)]] + [[(0.0, 0.0)] * 4] * 4, None, False)
            return
        bm = bmesh.new()
        c = Vector(((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2))
        bmesh.ops.create_cube(bm, size=1.0, matrix=Matrix.Translation(c) @ Matrix.Diagonal((abs(x1 - x0), abs(y1 - y0), abs(z1 - z0), 1.0)))
        self._merge(bm, color)

    def cylinder(self, x, y, z0, radius, height, color, segments=24, radius_top=None, axis="Z"):
        bm = bmesh.new()
        if axis == "Z":
            m = Matrix.Translation((x, y, z0 + height / 2))
        else:  # axe Y (vers le fond)
            m = Matrix.Translation((x, y, z0)) @ Matrix.Rotation(math.pi / 2, 4, "X")
        segments = max(segments, 12 if radius < 0.08 else 24)   # jamais de faux cercle à facettes
        bmesh.ops.create_cone(bm, cap_ends=True, segments=segments, radius1=radius,
                              radius2=radius if radius_top is None else radius_top, depth=height, matrix=m)
        for f in bm.faces:   # flancs lisses, couvercles plats (arête vive entre eux)
            f.smooth = len(f.verts) == 4
        self._merge(bm, color)

    def oriented_box(self, matrix, color):
        """Pavé unité (1 × 1 × 1, centré) transformé par « matrix » (palmes, pièces inclinées)."""
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=1.0, matrix=matrix)
        self._merge(bm, color)

    def sphere(self, x, y, z, radius, color, squash=1.0):
        bm = bmesh.new()
        bmesh.ops.create_icosphere(bm, subdivisions=3 if radius < 0.6 else 4, radius=radius,
                                   matrix=Matrix.Translation((x, y, z)) @ Matrix.Diagonal((1.0, 1.0, squash, 1.0)))
        for f in bm.faces:   # boule lisse, pas de facettes
            f.smooth = True
        self._merge(bm, color)

    def surface(self, verts, faces, color, uvs=None, normals=None, smooth=False):
        """Géométrie de la végétation (plantes.py) : coordonnées de texture et normales imposées ; les normales passent
        par l'attribut de sommet « plante_n » jusqu'à finish() (bmesh ne garde pas de normales imposées)."""
        tmp = bpy.data.meshes.new("_tmp")
        tmp.from_pydata([Vector(v) for v in verts], [], faces)
        index = self.slot(color)
        tmp.polygons.foreach_set("material_index", [index] * len(faces))
        tmp.polygons.foreach_set("use_smooth", [smooth or normals is not None] * len(faces))
        layer = tmp.uv_layers.new(name="UVMap")
        if uvs is not None:
            layer.data.foreach_set("uv", [c for face in uvs for uv in face for c in uv])
        attr = tmp.attributes.new("plante_n", "FLOAT_VECTOR", "POINT")
        if normals is not None:
            attr.data.foreach_set("vector", [c for n in normals for c in n])
        self.bm.from_mesh(tmp)
        bpy.data.meshes.remove(tmp)

    def _merge(self, bm, color):
        index = self.slot(color)
        for f in bm.faces:
            f.material_index = index
        tmp = bpy.data.meshes.new("_tmp")
        bm.to_mesh(tmp)
        bm.free()
        self.bm.from_mesh(tmp)
        bpy.data.meshes.remove(tmp)

    def finish(self):
        mesh = bpy.data.meshes.new(self.name)
        self.bm.to_mesh(mesh)
        self.bm.free()
        for c in self.materials:
            mesh.materials.append(material(c))
        apply_plant_normals(mesh)
        obj = bpy.data.objects.new(self.name, mesh)
        self.collection.objects.link(obj)
        return obj


def window_front(b, x0, x1, z0, z1, y, panes=3, depth=0.14):
    """Fenêtre de façade (mur côté -Y à y) : cadre noir, meneaux, vitrage en retrait de « depth »."""
    gy = y + depth
    b.box(x0, gy, z0, x1, gy + 0.03, z1, "glass")
    t = 0.06
    b.box(x0, gy - 0.04, z0, x1, gy, z0 + t, "frame")
    b.box(x0, gy - 0.04, z1 - t, x1, gy, z1, "frame")
    b.box(x0, gy - 0.04, z0, x0 + t, gy, z1, "frame")
    b.box(x1 - t, gy - 0.04, z0, x1, gy, z1, "frame")
    for k in range(1, panes):
        x = x0 + (x1 - x0) * k / panes
        b.box(x - 0.025, gy - 0.04, z0, x + 0.025, gy, z1, "frame")
    b.box(x0, gy - 0.04, z0 + (z1 - z0) * 0.62, x1, gy, z0 + (z1 - z0) * 0.62 + 0.04, "frame")  # imposte
    b.box(x0 - 0.04, y - 0.06, z0 - 0.05, x1 + 0.04, y + depth, z0, "cap")                  # appui


def window_side(b, y0, y1, z0, z1, x, outward, panes=2, depth=0.14):
    """Fenêtre d'un mur latéral (normale ±X)."""
    gx = x - outward * depth
    b.box(gx - 0.015, y0, z0, gx + 0.015, y1, z1, "glass")
    fx0, fx1 = sorted((gx, gx + outward * 0.04))
    t = 0.06
    for zz0, zz1 in ((z0, z0 + t), (z1 - t, z1)):
        b.box(fx0, y0, zz0, fx1, y1, zz1, "frame")
    for yy0, yy1 in ((y0, y0 + t), (y1 - t, y1)):
        b.box(fx0, yy0, z0, fx1, yy1, z1, "frame")
    for k in range(1, panes):
        yk = y0 + (y1 - y0) * k / panes
        b.box(fx0, yk - 0.025, z0, fx1, yk + 0.025, z1, "frame")


def window_back(b, x0, x1, z0, z1, y, panes=2, depth=0.14):
    gy = y - depth
    b.box(x0, gy - 0.03, z0, x1, gy, z1, "glass")
    t = 0.06
    for zz0, zz1 in ((z0, z0 + t), (z1 - t, z1)):
        b.box(x0, gy, zz0, x1, gy + 0.04, zz1, "frame")
    for xx0, xx1 in ((x0, x0 + t), (x1 - t, x1)):
        b.box(xx0, gy, z0, xx1, gy + 0.04, z1, "frame")
    for k in range(1, panes):
        x = x0 + (x1 - x0) * k / panes
        b.box(x - 0.025, gy, z0, x + 0.025, gy + 0.04, z1, "frame")


def wall_piece(b, box, holes, color="wall"):
    """Pan de mur percé de ses ouvertures, d'un seul tenant : le pan est découpé en grille par les bords des ouvertures ;
    on ne garde que la surface extérieure du volume plein (faces avant et arrière des cases pleines, tranches au bord des
    ouvertures et du pan), soudée : pas de faces cachées entre deux pavés, donc pas de lignes parasites sur le mur."""
    x0, y0, z0, x1, y1, z1 = box
    along_x = (x1 - x0) >= (y1 - y0)
    u0, u1 = (x0, x1) if along_x else (y0, y1)
    t0, t1 = (y0, y1) if along_x else (x0, x1)
    mine = []
    for h in holes:
        if h[0] < x1 and h[3] > x0 and h[1] < y1 and h[4] > y0 and h[2] < z1 and h[5] > z0:
            hu0, hu1 = (h[0], h[3]) if along_x else (h[1], h[4])
            mine.append((max(hu0, u0), min(hu1, u1), max(h[2], z0), min(h[5], z1)))
    us = sorted({u0, u1, *[m[0] for m in mine], *[m[1] for m in mine]})
    vs = sorted({z0, z1, *[m[2] for m in mine], *[m[3] for m in mine]})
    nu, nv = len(us) - 1, len(vs) - 1
    full = [[not any(m[0] <= (us[i] + us[i + 1]) / 2 <= m[1] and m[2] <= (vs[j] + vs[j + 1]) / 2 <= m[3] for m in mine)
             for j in range(nv)] for i in range(nu)]
    point = (lambda u, t, v: (u, t, v)) if along_x else (lambda u, t, v: (t, u, v))
    bm = bmesh.new()
    verts = {}

    def vert(u, t, v):
        key = (round(u, 5), round(t, 5), round(v, 5))
        if key not in verts:
            verts[key] = bm.verts.new(point(u, t, v))
        return verts[key]

    def quad(a, b_, c, d):
        bm.faces.new((vert(*a), vert(*b_), vert(*c), vert(*d)))

    solid = lambda i, j: 0 <= i < nu and 0 <= j < nv and full[i][j]
    for i in range(nu):
        for j in range(nv):
            if not full[i][j]:
                continue
            ua, ub, va, vb = us[i], us[i + 1], vs[j], vs[j + 1]
            quad((ua, t0, va), (ub, t0, va), (ub, t0, vb), (ua, t0, vb))      # face d'un côté
            quad((ua, t1, va), (ua, t1, vb), (ub, t1, vb), (ub, t1, va))      # face de l'autre
            if not solid(i - 1, j):
                quad((ua, t0, va), (ua, t0, vb), (ua, t1, vb), (ua, t1, va))
            if not solid(i + 1, j):
                quad((ub, t0, va), (ub, t1, va), (ub, t1, vb), (ub, t0, vb))
            if not solid(i, j - 1):
                quad((ua, t0, va), (ua, t1, va), (ub, t1, va), (ub, t0, va))
            if not solid(i, j + 1):
                quad((ua, t0, vb), (ub, t0, vb), (ub, t1, vb), (ua, t1, vb))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    b._merge(bm, color)


class Parts:
    """Morceaux exportés : nom -> (Builder, côté, niveau, arête du plan qui décide s'il est découpé)."""

    def __init__(self, collection):
        self.collection = collection
        self.items = {}
        self.meta = {}  # nom -> données en plus pour le jeu (slide : déplacement d'un panneau coulissant, monde)

    def gate(self, name, dx, bx, by, lot_w, lot_d, radius=2.2):
        """Portail coulissant : le morceau « name » glisse de dx (X, m) quand quelqu'un passe près du point (bx, by)
        (coordonnées Blender) ; le jeu reçoit ce point en cases du terrain (x, z)."""
        self.meta[name] = {"slide": [dx, 0.0, 0.0], "near": [round(bx + lot_w / 2, 3), round(lot_d / 2 - by, 3)], "radius": radius}

    def get(self, name, side, level, edge=None):
        if name not in self.items:
            self.items[name] = (Builder(name, self.collection), side, level, edge)
        return self.items[name][0]


def interior(parts, plan_name, house, level_height, skip=None):
    """Cloisons d'après le plan du jeu : chaque mur droit du plan (hors contour de la maison, décrit par house =
    (x0, x1, z0, z1) en cases) devient un morceau, percé de ses portes (encadrement en bois ; les battants sont animés
    par le jeu). skip(w) : murs à ne pas modéliser ici (mur mitoyen d'un duplex...)."""
    with open(os.path.join(ROOT, "data", "houses", plan_name + ".json"), encoding="utf-8") as f:
        plan = json.load(f)
    hw, hd = plan["width"] / 2, plan["depth"] / 2
    X0, X1, Z0, Z1 = house
    outline = lambda w: (w["h"] and w["z"] in (Z0, Z1) and X0 <= w["x"] < X1) or (not w["h"] and w["x"] in (X0, X1) and Z0 <= w["z"] < Z1)
    lines = {}
    for w in plan["walls"]:
        if outline(w) or (skip and skip(w)):
            continue
        key = (w.get("l", 0), w["h"], w["z"] if w["h"] else w["x"])
        lines.setdefault(key, []).append((w["x"] if w["h"] else w["z"], w.get("open", "")))
    count = 0
    for (level, horizontal, line), cells in sorted(lines.items()):
        cells.sort()
        runs, current = [], [cells[0]]
        for c in cells[1:]:
            if c[0] == current[-1][0] + 1:
                current.append(c)
            else:
                runs.append(current)
                current = [c]
        runs.append(current)
        z0 = level * level_height
        z1 = z0 + level_height
        for run in runs:
            a, b_ = run[0][0], run[-1][0] + 1
            mid = run[len(run) // 2][0]
            edge = {"x": mid, "z": line, "h": horizontal, "level": level} if horizontal else {"x": line, "z": mid, "h": False, "level": level}
            name = f"cloison_{level}_{'h' if horizontal else 'v'}{line}_{a}-{b_}"
            p = parts.get(name, "interior", level, edge)
            half = PARTITION / 2
            if horizontal:
                y = hd - line
                box = (a - hw - half, y - half, z0, b_ - hw + half, y + half, z1)
            else:
                x = line - hw
                box = (x - half, hd - b_ - half, z0, x + half, hd - a + half, z1)
            holes = []
            spans = []  # portes le long du pan (u0, u1) : pas de plinthe en travers d'un passage
            out = half + CASING_D  # face des chambranles, de chaque côté du mur
            top = z0 + 2.1
            for cell, kind in run:
                if kind != "door":
                    continue
                # Chambranle : ébrasement (doublage du tableau) + moulure plate en saillie sur les deux faces, autour de
                # l'ouverture, comme une vraie huisserie (et non trois baguettes posées à plat).
                if horizontal:
                    hx0, hx1 = cell - hw + 0.08, cell + 1 - hw - 0.08
                    holes.append((hx0, y - 0.2, z0, hx1, y + 0.2, top))
                    spans.append((hx0 - CASING_W, hx1 + CASING_W))
                    for fa in ((hx0 - CASING_W, y - out, z0, hx0, y + out, top + CASING_W),
                               (hx1, y - out, z0, hx1 + CASING_W, y + out, top + CASING_W),
                               (hx0, y - out, top, hx1, y + out, top + CASING_W),
                               (hx0, y - half, top - 0.02, hx1, y + half, top)):
                        p.box(*fa, "casing")
                else:
                    hy0, hy1 = hd - (cell + 1) + 0.08, hd - cell - 0.08
                    holes.append((x - 0.2, hy0, z0, x + 0.2, hy1, top))
                    spans.append((hy0 - CASING_W, hy1 + CASING_W))
                    for fa in ((x - out, hy0 - CASING_W, z0, x + out, hy0, top + CASING_W),
                               (x - out, hy1, z0, x + out, hy1 + CASING_W, top + CASING_W),
                               (x - out, hy0, top, x + out, hy1, top + CASING_W),
                               (x - half, hy0, top - 0.02, x + half, hy1, top)):
                        p.box(*fa, "casing")
            wall_piece(p, box, holes)
            # Plinthes sur les deux faces, interrompues aux portes (les chambranles descendent jusqu'au sol).
            lo, hi = (box[0], box[3]) if horizontal else (box[1], box[4])
            cuts = sorted(spans)
            pieces, cursor = [], lo
            for c0, c1 in cuts:
                if c0 > cursor:
                    pieces.append((cursor, c0))
                cursor = max(cursor, c1)
            if cursor < hi:
                pieces.append((cursor, hi))
            for u0, u1 in pieces:
                if u1 - u0 < 0.02:
                    continue
                for s0, s1 in ((-half - SKIRTING_D, -half), (half, half + SKIRTING_D)):
                    if horizontal:
                        p.box(u0, y + s0, z0, u1, y + s1, z0 + SKIRTING_H, "skirting")
                    else:
                        p.box(x + s0, u0, z0, x + s1, u1, z0 + SKIRTING_H, "skirting")
            count += 1
    return count


def export_parts(parts, house_name, level_height):
    """Un fichier .glb par morceau (repère : centre de la parcelle, Y vers le haut) + parts.json pour le jeu, dans
    assets/houses/<house_name>/."""
    OUT = os.path.join(ROOT, "assets", "houses", house_name)
    os.makedirs(OUT, exist_ok=True)
    for f in os.listdir(OUT):
        if f.endswith(".glb"):
            os.remove(os.path.join(OUT, f))
    manifest = []
    for name, (builder, side, level, edge) in parts.items.items():
        obj = builder.finish()
        bpy.ops.object.select_all(action="DESELECT")
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, name + ".glb"), export_format="GLB", use_selection=True,
                                  export_yup=True, export_apply=True, export_animations=False, export_skins=False,
                                  export_morph=False, export_lights=False)
        entry = {"file": name + ".glb", "side": side, "level": level}
        if edge:
            entry["edge"] = edge
        entry.update(parts.meta.get(name, {}))
        manifest.append(entry)
    with open(os.path.join(OUT, "parts.json"), "w", encoding="utf-8") as f:
        json.dump({"house": house_name, "level_height": level_height, "parts": manifest}, f, ensure_ascii=False, indent=1)
    return manifest


def preview(out, prefix, views):
    """Aperçus rendus (Workbench) : views = [(nom, oeil, cible)], fichiers <out>/<prefix>_<nom>.png."""
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_WORKBENCH"
    shading = scene.display.shading
    shading.light = "STUDIO"
    shading.color_type = "MATERIAL"
    shading.show_shadows = True
    shading.show_cavity = True
    scene.render.resolution_x, scene.render.resolution_y = 1200, 900
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    cam.data.lens = 32
    scene.collection.objects.link(cam)
    scene.camera = cam
    for name, eye, target in views:
        cam.location = eye
        cam.rotation_euler = (target - eye).to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = os.path.join(out, prefix + "_" + name + ".png")
        bpy.ops.render.render(write_still=True)


LAWN_COLORS = {"lawn": "#6EA857", "lawn_stripe": "#79B562", "lawn_blade": "#5C9848", "lawn_blade2": "#86BF6A",
               "edging": "#CFC6B8", "soil": "#6B4E3A", "flower_red": "#D9534F", "flower_yellow": "#F2C94C",
               "flower_white": "#F6F1E7", "flower_pink": "#E8829A", "shrub": "#4F8A42"}


def lawn(b, x0, y0, x1, y1, seed=1, stripes=True, density=1.4, border=True):
    """Gazon d'un jardin (rectangle Blender x0..x1, y0..y1) : pelouse un peu surélevée, bandes de tonte, touffes d'herbe
    dispersées (brins inclinés), bordure en béton. Couleurs : LAWN_COLORS (ajoutées à la palette)."""
    PALETTE.update({k: v for k, v in LAWN_COLORS.items() if k not in PALETTE})
    x0, x1 = sorted((x0, x1))
    y0, y1 = sorted((y0, y1))
    b.box(x0, y0, 0.0, x1, y1, 0.04, "lawn")
    if stripes:  # bandes de tonte (1 m), dans le sens le plus long
        along_x = (x1 - x0) >= (y1 - y0)
        n = int((y1 - y0) if along_x else (x1 - x0))
        for k in range(0, n, 2):
            if along_x:
                b.box(x0, y0 + k, 0.04, x1, min(y1, y0 + k + 1), 0.043, "lawn_stripe")
            else:
                b.box(x0 + k, y0, 0.04, min(x1, x0 + k + 1), y1, 0.043, "lawn_stripe")
    if border:
        e = 0.07
        for a in ((x0 - e, y0 - e, x1 + e, y0), (x0 - e, y1, x1 + e, y1 + e), (x0 - e, y0, x0, y1), (x1, y0, x1 + e, y1)):
            b.box(a[0], a[1], 0.0, a[2], a[3], 0.08, "edging")
    plantes.lawn_grass(b, x0, y0, x1, y1, 0.043, random.Random(seed), density * 1.6)


def flower_bed(b, x0, y0, x1, y1, seed=2):
    """Massif fleuri : terre, petits arbustes et fleurs de couleur, bordure."""
    PALETTE.update({k: v for k, v in LAWN_COLORS.items() if k not in PALETTE})
    x0, x1 = sorted((x0, x1))
    y0, y1 = sorted((y0, y1))
    b.box(x0, y0, 0.0, x1, y1, 0.07, "soil")
    e = 0.06
    for a in ((x0 - e, y0 - e, x1 + e, y0), (x0 - e, y1, x1 + e, y1 + e), (x0 - e, y0, x0, y1), (x1, y0, x1 + e, y1)):
        b.box(a[0], a[1], 0.0, a[2], a[3], 0.12, "edging")
    rng = random.Random(seed)
    area = (x1 - x0) * (y1 - y0)
    for _ in range(max(1, int(area * 1.2))):
        px, py = rng.uniform(x0 + 0.2, x1 - 0.2), rng.uniform(y0 + 0.2, y1 - 0.2)
        plantes.bush(b, Vector((px, py, 0.06)), rng, rng.uniform(0.2, 0.3), ("haie", "bougainvillier"), 0.8)
    for _ in range(max(1, int(area * 2.5))):
        px, py = rng.uniform(x0 + 0.1, x1 - 0.1), rng.uniform(y0 + 0.1, y1 - 0.1)
        plantes.tuft(b, Vector((px, py, 0.06)), rng, rng.uniform(0.22, 0.34), "fleurs", 2)