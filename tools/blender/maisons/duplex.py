"""Maison n°2 : duplex crème R+1 (photos du joueur) : deux logements mitoyens à louer, en miroir, chacun sur sa parcelle
de 8 m × 20 m (data/houses/duplex_gauche.json, duplex_droite.json ; tools/houses/duplex_plan.py).

À exécuter dans Blender (ou : blender -b --python duplex.py -- <dossier des aperçus>).
Ce qui vient des photos : murs crème, soubassement gris ; devant, un mur de clôture crème avec un grand portail
anthracite par logement, un pilier entre les deux, des appliques murales, une cour en béton ; à l'étage, un volume avancé
avec deux balcons en retrait par logement, garde-corps anthracite perforés ; au centre, un panneau perforé sombre et une
lame blanche qui dépasse du toit ; toit plat derrière un acrotère. Côtés : petites fenêtres verticales, descentes
d'eau. Arrière : grande baie vitrée au rez-de-chaussée, balcon à l'étage, climatiseurs, jardin clos de murs crème.

Repère (commun.py) : le logement de gauche est modélisé, celui de droite est son miroir exact (X -> -X).
"""
import os
import sys

import bmesh
import bpy
from mathutils import Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import commun  # noqa: E402
from commun import Parts, wall_piece, window_back, window_front, window_side  # noqa: E402

commun.PALETTE.update({
    "wall": "#E8D7BA", "cream_shade": "#D8C4A2", "blade": "#F2ECE0", "anthracite": "#3B373C", "perforated": "#4B4349",
    "perforated_hole": "#2E2A2F", "plinth": "#8F8B86", "glass": "#A9C6D8", "frame": "#2D2930", "door": "#5B4A3E",
    "wood": "#9C6B45", "concrete": "#BDB7AE", "cap": "#EFE3CB", "metal": "#3A363B", "lamp": "#2D2A2E", "ac": "#E9E9E6",
    "pipe": "#CFCBC4", "lawn": "#6EA453", "bush": "#6A9E52", "trunk": "#7A5A3E", "step": "#D9D2C6",
})

LEVEL = 3.3
X0, X1 = -3.0, 4.0           # maison du logement de gauche (cases 1 à 8 du plan) ; X1 : mur mitoyen
FRONT_Y, BACK_Y = -5.0, 6.0  # façade (case z 15) et arrière (case z 4)
LOT_FRONT, LOT_BACK = -10.0, 10.0
WALL = 0.25
OVERHANG = 1.0               # l'étage avance au-dessus de la cour
PARAPET = 0.5


class Mirror:
    """Builder vu en miroir (X -> -X) : le logement de droite réutilise exactement les gestes du logement de gauche."""

    def __init__(self, builder, sign):
        self.b, self.s = builder, sign

    def box(self, x0, y0, z0, x1, y1, z1, color):
        self.b.box(self.s * x0, y0, z0, self.s * x1, y1, z1, color)

    def cylinder(self, x, y, z0, radius, height, color, segments=24, radius_top=None, axis="Z"):
        self.b.cylinder(self.s * x, y, z0, radius, height, color, segments, radius_top, axis)

    def sphere(self, x, y, z, radius, color, squash=1.0):
        self.b.sphere(self.s * x, y, z, radius, color, squash)

    def _merge(self, bm, color):
        """Maillage déjà construit (mur percé d'un seul tenant) : retourné en X, normales recalculées."""
        if self.s < 0:
            for v in bm.verts:
                v.co.x = -v.co.x
            bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        self.b._merge(bm, color)


class MirrorParts:
    """Morceaux du logement : côtés gauche / droite échangés et arêtes du plan en miroir pour le logement de droite."""

    def __init__(self, parts, sign, width=8):
        self.parts, self.s, self.w = parts, sign, width

    def get(self, name, side, level, edge=None):
        if self.s < 0:
            side = {"left": "right", "right": "left"}.get(side, side)
            if edge:
                edge = {**edge, "x": (self.w - 1 - edge["x"]) if edge["h"] else (self.w - edge["x"])}
        return Mirror(self.parts.get(name, side, level, edge), self.s)

    def gate(self, name, dx, bx, by, radius=2.2):
        """Portail coulissant (coordonnées du logement de gauche) : glissement et point d'ouverture en miroir à droite."""
        x = self.s * bx + self.w / 2
        self.parts.meta[name] = {"slide": [self.s * dx, 0.0, 0.0], "near": [round(x, 3), round(-by + 10.0, 3)], "radius": radius}

    def slide(self, name, dx):
        """Panneau coulissant : glisse de dx le long de la façade (X Blender = x du monde), en miroir à droite."""
        self.parts.meta[name] = {"slide": [self.s * dx, 0.0, 0.0]}


# ---------------------------------------------------------------- ouvertures (logement de gauche, coordonnées Blender)
DOOR = (1.08, 1.92, 0.0, 2.2)                      # porte d'entrée (case x 5 du plan), sous l'étage avancé
KITCHEN_WINDOW = (-1.8, -0.2, 1.0, 2.0)            # cuisine (cases 2 et 3)
BALCONIES = [(-2.7, -0.7), (-0.4, 1.7)]            # deux balcons en retrait (étage avancé)
UPPER_FRONT = [(-2.4, -1.0, 3.6, 5.6, "door"), (-0.2, 1.2, 3.6, 5.6, "door")]  # portes-fenêtres derrière les balcons
SIDE = [(2.6, 3.6, 1.0, 2.2), (-3.6, -2.6, 1.0, 2.2), (0.2, 1.0, 4.2, 5.4), (-3.4, -2.6, 4.2, 5.4)]  # (Y0, Y1, Z0, Z1)
BACK_BAY = (-2.6, 0.4, 0.0, 2.4)                   # baie vitrée sur le jardin (case x 3)
BACK_SMALL = [(1.2, 1.8, 1.4, 2.0)]
BACK_UPPER = (-2.6, -0.2, 3.6, 5.6)                # porte-fenêtre du balcon arrière (salle de bain)


def facades(p):
    edges = {"front": {"x": 5, "z": 15, "h": True}, "back": {"x": 5, "z": 4, "h": True},
             "left": {"x": 1, "z": 9, "h": False}, "right": {"x": 8, "z": 9, "h": False}}
    holes = [(DOOR[0], FRONT_Y - 0.1, DOOR[2], DOOR[1], FRONT_Y + 0.4, DOOR[3]),
             (KITCHEN_WINDOW[0], FRONT_Y - 0.1, KITCHEN_WINDOW[2], KITCHEN_WINDOW[1], FRONT_Y + 0.4, KITCHEN_WINDOW[3])]
    for x0, x1, z0, z1, _ in UPPER_FRONT:
        holes.append((x0, FRONT_Y - 0.1, z0, x1, FRONT_Y + 0.4, z1))
    for y0, y1, z0, z1 in SIDE:
        holes.append((X0 - 0.1, y0, z0, X0 + 0.4, y1, z1))
    for x0, x1, z0, z1 in [BACK_BAY, BACK_UPPER, *BACK_SMALL]:
        holes.append((x0, BACK_Y - 0.4, z0, x1, BACK_Y + 0.1, z1))
    for level in (0, 1):
        z0, z1 = level * LEVEL, (level + 1) * LEVEL
        boxes = {"front": [(X0, FRONT_Y, z0, X1, FRONT_Y + WALL, z1)],
                 "back": [(X0, BACK_Y - WALL, z0, X1, BACK_Y, z1)],
                 "left": [(X0, FRONT_Y + WALL, z0, X0 + WALL, BACK_Y - WALL, z1)],
                 "right": [(X1 - WALL / 2, FRONT_Y + WALL, z0, X1, BACK_Y - WALL, z1)]}  # mur mitoyen : sa moitié
        for side, list_ in boxes.items():
            b = p.get(f"facade_{side}_{level}", side, level, {**edges[side], "level": level})
            for box in list_:
                wall_piece(b, box, holes)
    f0, f1 = p.get("facade_front_0", "front", 0), p.get("facade_front_1", "front", 1)
    b0, b1 = p.get("facade_back_0", "back", 0), p.get("facade_back_1", "back", 1)
    l0, l1 = p.get("facade_left_0", "left", 0), p.get("facade_left_1", "left", 1)
    # Soubassement gris au pied des murs.
    f0.box(X0 - 0.03, FRONT_Y - 0.03, 0.0, X1, FRONT_Y + 0.01, 0.25, "plinth")
    b0.box(X0 - 0.03, BACK_Y - 0.01, 0.0, X1, BACK_Y + 0.03, 0.25, "plinth")
    l0.box(X0 - 0.03, FRONT_Y, 0.0, X0 + 0.01, BACK_Y, 0.25, "plinth")
    # Rez-de-chaussée, façade (sous l'étage avancé) : porte d'entrée, fenêtre de la cuisine.
    f0.box(DOOR[0], FRONT_Y + 0.1, 0.0, DOOR[1], FRONT_Y + 0.14, DOOR[3], "door")
    for a in ((DOOR[0] - 0.07, FRONT_Y - 0.02, 0.0, DOOR[0], FRONT_Y + WALL, DOOR[3] + 0.07),
              (DOOR[1], FRONT_Y - 0.02, 0.0, DOOR[1] + 0.07, FRONT_Y + WALL, DOOR[3] + 0.07),
              (DOOR[0] - 0.07, FRONT_Y - 0.02, DOOR[3], DOOR[1] + 0.07, FRONT_Y + WALL, DOOR[3] + 0.07)):
        f0.box(*a, "frame")
    window_front(f0, *KITCHEN_WINDOW, FRONT_Y, panes=2)
    # Étage avancé (1 m au-dessus de la cour) : dalle, cadre crème percé de deux balcons en retrait, garde-corps perforés.
    fy = FRONT_Y - OVERHANG
    f1.box(X0, fy, LEVEL - 0.3, X1 - 0.6, FRONT_Y, LEVEL, "wall")                       # dalle des balcons (nez)
    f1.box(X0, fy, 2 * LEVEL - 0.6, X1 - 0.6, FRONT_Y, 2 * LEVEL, "wall")               # bandeau haut
    edges_x = [X0] + [x for bal in BALCONIES for x in bal] + [X1 - 0.6]
    for k in range(0, len(edges_x), 2):                                               # trumeaux entre les balcons
        f1.box(edges_x[k], fy, LEVEL, edges_x[k + 1], FRONT_Y, 2 * LEVEL - 0.6, "wall")
    for bx0, bx1 in BALCONIES:
        f1.box(bx0, fy + 0.02, LEVEL, bx1, FRONT_Y, LEVEL + 0.02, "concrete")          # sol du balcon
        f1.box(bx0, fy, LEVEL, bx1, fy + 0.06, LEVEL + 1.0, "anthracite")             # garde-corps plein
        for k in range(int((bx1 - bx0) / 0.12)):                                       # motif perforé
            x = bx0 + 0.06 + k * 0.12
            for zz in (LEVEL + 0.2, LEVEL + 0.45, LEVEL + 0.7):
                f1.box(x, fy - 0.005, zz, x + 0.05, fy + 0.005, zz + 0.12, "perforated_hole")
        f1.box(bx0, fy - 0.02, LEVEL + 1.0, bx1, fy + 0.08, LEVEL + 1.05, "metal")    # main courante
    for x0, x1, z0, z1, _ in UPPER_FRONT:                                             # portes-fenêtres
        window_front(f1, x0, x1, z0, z1, FRONT_Y, panes=2)
    # Côté (ouest) : petites fenêtres verticales, descente d'eau.
    for y0, y1, z0, z1 in SIDE:
        window_side(l0 if z1 < LEVEL else l1, y0, y1, z0, z1, X0, -1, panes=1)
    for lv, lb in ((0, l0), (1, l1)):
        lb.cylinder(X0 - 0.12, FRONT_Y + 0.6, lv * LEVEL, 0.05, LEVEL, "pipe", 8)
    # Arrière : baie vitrée (un vantail fixe, un vantail qui coulisse devant lui quand on passe), petite fenêtre,
    # porte-fenêtre de l'étage sur un balcon, climatiseurs.
    x0, x1, z0, z1 = BACK_BAY
    mid = (x0 + x1) / 2
    b0.box(x0, BACK_Y - 0.16, z0, mid, BACK_Y - 0.12, z1, "glass")                     # vantail fixe
    for xx in (x0, mid - 0.06):
        b0.box(xx, BACK_Y - 0.17, z0, xx + 0.06, BACK_Y - 0.11, z1, "frame")
    b0.box(x0, BACK_Y - 0.17, z1 - 0.06, x1, BACK_Y - 0.08, z1, "frame")             # rail haut
    b0.box(x0, BACK_Y - 0.25, 0.0, x1, BACK_Y - 0.08, 0.03, "frame")                 # rail bas
    s = p.get("baie_coulissante", "back", 0, {"x": 3, "z": 4, "h": True, "level": 0})  # vantail mobile
    s.box(mid, BACK_Y - 0.23, z0 + 0.03, x1, BACK_Y - 0.19, z1 - 0.06, "glass")
    for xx in (mid, x1 - 0.06):
        s.box(xx, BACK_Y - 0.24, z0 + 0.03, xx + 0.06, BACK_Y - 0.18, z1 - 0.06, "frame")
    s.box(mid, BACK_Y - 0.24, z0 + 0.03, x1, BACK_Y - 0.18, z0 + 0.09, "frame")
    s.box(mid + 0.08, BACK_Y - 0.3, 1.0, mid + 0.12, BACK_Y - 0.24, 1.3, "metal")   # poignée
    p.slide("baie_coulissante", -(x1 - mid) + 0.1)
    for w in BACK_SMALL:
        window_back(b0, *w, BACK_Y, panes=1)
    window_back(b1, *BACK_UPPER, BACK_Y, panes=2)
    bx0, bx1 = BACK_UPPER[0] - 0.3, BACK_UPPER[1] + 0.3
    b1.box(bx0, BACK_Y, LEVEL - 0.2, bx1, BACK_Y + 0.9, LEVEL, "wall")                # dalle du balcon arrière
    b1.box(bx0, BACK_Y + 0.84, LEVEL, bx1, BACK_Y + 0.9, LEVEL + 1.0, "anthracite")
    for k in range(int((bx1 - bx0) / 0.12)):
        x = bx0 + 0.06 + k * 0.12
        b1.box(x, BACK_Y + 0.895, LEVEL + 0.3, x + 0.05, BACK_Y + 0.905, LEVEL + 0.6, "perforated_hole")
    b0.box(-3.0 + 0.3, BACK_Y, 0.4, -2.2, BACK_Y + 0.35, 1.0, "ac")                   # climatiseur
    b1.box(1.6, BACK_Y, 3.9, 2.4, BACK_Y + 0.3, 4.5, "ac")
    b0.cylinder(3.6, BACK_Y + 0.12, 0.0, 0.05, 2 * LEVEL, "pipe", 8)


def center(p):
    """Au centre du duplex : panneau perforé sombre et lame blanche sur le mur mitoyen (sa moitié de chaque côté)."""
    c = p.get("facade_front_1", "front", 1)
    c.box(X1 - 1.1, FRONT_Y - 0.5, LEVEL - 0.6, X1 - 0.12, FRONT_Y, 2 * LEVEL + 0.1, "perforated")
    for k in range(7):
        for j in range(18):
            x = X1 - 1.0 + k * 0.13
            z = LEVEL - 0.45 + j * 0.2
            c.box(x, FRONT_Y - 0.505, z, x + 0.06, FRONT_Y - 0.49, z + 0.1, "perforated_hole")
    c.box(X1 - 0.12, FRONT_Y - 0.8, 0.0, X1, FRONT_Y + 0.2, 2 * LEVEL + 1.3, "blade")  # lame (moitié)


def roof(p):
    top = 2 * LEVEL
    r = p.get("toit", "roof", 1)
    r.box(X0, FRONT_Y - OVERHANG, top - 0.2, X1, BACK_Y, top, "cap")
    for a in ((X0, FRONT_Y - OVERHANG, top, X1, FRONT_Y - OVERHANG + 0.2, top + PARAPET),
              (X0, BACK_Y - 0.2, top, X1, BACK_Y, top + PARAPET),
              (X0, FRONT_Y - OVERHANG, top, X0 + 0.2, BACK_Y, top + PARAPET)):
        r.box(*a, "wall")
    r.box(X0 - 0.04, FRONT_Y - OVERHANG - 0.04, top + PARAPET, X1, BACK_Y + 0.04, top + PARAPET + 0.05, "cap")


def lot(p):
    """Cour en béton, mur de clôture et portail, passage latéral, jardin clos de murs crème (toujours visibles)."""
    g = p.get("jardin", "decor", 0)
    g.box(-4.0, LOT_FRONT, 0.0, X1, FRONT_Y, 0.04, "concrete")                          # cour
    g.box(-4.0, FRONT_Y, 0.0, X0, BACK_Y, 0.03, "concrete")                             # passage le long du côté
    g.box(-4.0, LOT_FRONT - 1.4, -0.05, X1, LOT_FRONT, 0.05, "concrete")                # entrée des voitures (rampe)
    # Mur de clôture de la rue : crème, appliques, pilier haut côté extérieur et pilier entre les deux portails.
    gate0, gate1 = -0.6, 3.0
    g.box(-4.0, LOT_FRONT, 0.0, gate0, LOT_FRONT + 0.2, 2.0, "wall")
    g.box(-4.0, LOT_FRONT - 0.05, 0.0, -3.3, LOT_FRONT + 0.25, 2.7, "wall")             # pilier extérieur
    g.box(gate1, LOT_FRONT - 0.05, 0.0, X1, LOT_FRONT + 0.25, 2.5, "wall")              # pilier central (moitié)
    g.box(-4.0, LOT_FRONT - 0.03, 0.0, gate0, LOT_FRONT + 0.23, 0.25, "plinth")
    for lx in (-2.0, gate1 + 0.45):
        g.box(lx - 0.07, LOT_FRONT - 0.08, 1.5, lx + 0.07, LOT_FRONT, 1.72, "lamp")    # appliques
    # Portail anthracite : grand battant plein (deux vantaux), cadre.
    # Il glisse vers l'extérieur, derrière le mur de la rue, quand quelqu'un passe.
    v = p.get("portail", "decor", 0)
    gy = LOT_FRONT + 0.3
    v.box(gate0, gy, 0.05, gate1, gy + 0.12, 2.3, "anthracite")
    v.box((gate0 + gate1) / 2 - 0.02, gy - 0.03, 0.05, (gate0 + gate1) / 2 + 0.02, gy, 2.3, "frame")
    for z in (0.6, 1.2, 1.8):
        v.box(gate0, gy - 0.015, z, gate1, gy, z + 0.02, "frame")
    g.box(-3.8, gy - 0.02, 0.0, gate1, gy + 0.14, 0.04, "frame")                          # rail
    p.gate("portail", -(gate1 - gate0) + 0.4, (gate0 + gate1) / 2, LOT_FRONT, radius=2.4)
    # Mur latéral extérieur et mur du fond du jardin (crème, 2 m), mur mitoyen du jardin (sa moitié).
    g.box(-4.0, LOT_FRONT, 0.0, -3.8, LOT_BACK, 2.0, "wall")
    g.box(-4.0, LOT_BACK - 0.2, 0.0, X1, LOT_BACK, 2.0, "wall")
    g.box(X1 - 0.1, BACK_Y, 0.0, X1, LOT_BACK, 2.0, "wall")
    for y in (-2.0, 8.0):
        g.box(-3.8, y - 0.07, 1.5, -3.72, y + 0.07, 1.72, "lamp")
    # Gazon du jardin de derrière (posé sur le maillage réel, en miroir pour le logement de droite).
    commun.lawn(g.b, g.s * -3.6, BACK_Y + 0.3, g.s * (X1 - 0.3), LOT_BACK - 0.4, seed=21 if g.s > 0 else 22)
    commun.flower_bed(g.b, g.s * -3.6, BACK_Y + 0.3, g.s * -2.4, BACK_Y + 2.2, seed=23 if g.s > 0 else 24)
    # Quelques arbustes au fond du jardin.
    for x, y in ((-2.8, 9.0), (2.6, 9.1)):
        commun.shrub(g.b, g.s * x, y, 0.0, 0.6, 0.85)


def build(collection, sign, name, plan):
    parts = Parts(collection)
    p = MirrorParts(parts, sign)
    facades(p)
    center(p)
    roof(p)
    lot(p)
    walls = commun.interior(parts, plan, (1, 8, 4, 15) if sign > 0 else (0, 7, 4, 15), LEVEL)
    manifest = commun.export_parts(parts, name, LEVEL)
    print(f"[maison] {name} : {len(manifest)} morceaux exportés ({walls} cloisons)")


def main():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    for sign, name in ((1, "duplex_gauche"), (-1, "duplex_droite")):
        coll = bpy.data.collections.get(name) or bpy.data.collections.new(name)
        if coll.name not in bpy.context.scene.collection.children:
            bpy.context.scene.collection.children.link(coll)
        build(coll, sign, name, name)
    if "--" in sys.argv:
        # Aperçu des deux logements côte à côte : celui de droite est décalé de 8 m (sa parcelle).
        right = bpy.data.collections.get("duplex_droite")
        for o in right.objects:
            o.location.x += 4.0
        for o in bpy.data.collections.get("duplex_gauche").objects:
            o.location.x -= 4.0
        commun.preview(sys.argv[sys.argv.index("--") + 1], "duplex",
                       [("face", Vector((0.0, -26.0, 5.0)), Vector((0.0, -4.0, 3.2))),
                        ("trois_quarts", Vector((-16.0, -20.0, 9.0)), Vector((0.0, 0.0, 2.8))),
                        ("arriere", Vector((10.0, 26.0, 8.0)), Vector((0.0, 2.0, 2.8)))])


if __name__ == "__main__":
    main()
