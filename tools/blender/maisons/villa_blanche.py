"""Maison n°1 : villa moderne blanche R+1 (d'après la photo du joueur), sur une parcelle de 16 m × 20 m.

À exécuter dans Blender (ou : blender -b --python villa_blanche.py -- <dossier des aperçus>).
Ce qui vient de la photo : façade blanche à toit plat et acrotère, panneau bois vertical à gauche, grand panneau bois
à lames au centre, cadre blanc en saillie autour de la fenêtre de droite de l'étage, bandeau au-dessus de la fenêtre
de gauche, porche couvert sur deux poteaux, porte rouge sombre, fenêtres à cadres noirs (trois carreaux), soubassement
brun, réservoir d'eau noir et antennes sur le toit, parabole sur le côté droit ; mur de clôture gris à piliers et
chaperon blancs, portail noir à lames (un grand battant coulissant et une porte piétonne), allée en béton, pelouse,
garde-corps noir, palmier, cyprès, allée pavée à droite.
Ce qui est supposé (non visible) : côtés et arrière (même langage : fenêtres à cadres noirs), profondeur 10 m.

Repère : X vers la droite de la façade, Y vers le fond de la parcelle (la rue est du côté -Y), Z vers le haut ;
origine au centre de la parcelle, au sol. Mètres réels.
"""
import json
import os
import sys

import bpy
from mathutils import Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import commun  # noqa: E402  (outils communs des maisons)
from commun import Builder, Parts, wall_piece, window_back, window_front, window_side  # noqa: E402,F401

COLORS = {
    "wall": "#F3F1EC", "wood": "#9C5C3B", "wood_dark": "#74412B", "frame": "#2D2930", "glass": "#A9C6D8",
    "door": "#7A2B22", "plinth": "#9E6A50", "concrete": "#A9A49D", "cap": "#F3F1EC", "metal": "#2A272D",
    "lawn": "#6EA453", "paving": "#C8B49A", "walkway": "#D9D3C9", "tank": "#2B2B30", "dish": "#E9E7E3",
    "soil": "#8B6B4E", "palm_trunk": "#8E7356", "palm": "#5E9A4C", "cypress": "#4E7F45", "bush": "#6A9E52",
    "step": "#E4DED4", "slab": "#ECE9E3", "mailbox": "#C9C5BE",
}
commun.PALETTE.update(COLORS)

LOT_W, LOT_D = 16.0, 20.0
HOUSE_X0, HOUSE_X1 = -7.0, 5.0          # la maison est un peu à gauche ; allée pavée à droite
FRONT_Y, BACK_Y = -4.0, 6.0             # façade à 6 m de la rue (jardin de devant), 10 m de profondeur
PARAPET = 0.45


# ---------------------------------------------------------------- la maison
# Toute la structure vient d'ici (le joueur ne la modifie jamais) : façades d'après la photo, murs intérieurs d'après le
# plan des pièces (data/houses/villa_blanche.json, même grille : case (x, z) du plan -> X = x - 8, Y = 10 - z).
# Elle est exportée en morceaux que le jeu montre ou cache (étage affiché, murs découpés face à la caméra) :
# une façade par côté et par niveau, chaque mur intérieur, le toit, le décor (porche, jardin, clôture).
LEVEL = 3.3                                   # hauteur d'un niveau (sol à sol), comme le plan
# Chaque fenêtre tombe dans UNE pièce du plan (jamais à cheval sur une cloison) ; cloisons du plan en X Blender :
# rez-de-chaussée -2 (WC), 0 (bureau), 2 (salle à manger) ; étage -2 (palier), 3 (chambre 2).
FRONT_WINDOWS = [(-4.15, -2.8, 1.0, 2.4),     # rez-de-chaussée, salon (à gauche de l'entrée)
                 (2.25, 4.3, 1.0, 2.4),       # rez-de-chaussée, salle à manger (à droite du porche)
                 (-4.2, -2.1, 4.15, 5.55),    # étage, chambre 1 (sous le bandeau)
                 (1.1, 2.6, 4.15, 5.55)]      # étage, palier, dans le cadre en saillie
SIDE_WINDOWS = [(1.6, 2.9, 1.0, 2.4),         # rez-de-chaussée : cuisine (gauche), coin lecture (droite)
                (2.6, 4.2, 4.15, 5.55),       # étage : salle de bain (gauche), chambre 3 (droite)
                (-2.8, -1.2, 4.15, 5.55)]     # étage : chambre 1 (gauche), chambre 2 (droite)
BACK_WINDOWS = [(-5.0, -3.6, 1.0, 2.4),       # cuisine
                (-1.45, -0.55, 1.7, 2.35),    # WC (petit jour haut)
                (0.35, 1.65, 1.0, 2.4),       # bureau
                (2.4, 3.8, 1.0, 2.4),         # coin lecture
                (-5.6, -3.6, 4.15, 5.55),     # salle de bain
                (-1.4, 0.6, 4.15, 5.55), (2.2, 3.8, 4.15, 5.55)]  # chambre 3
SMALL_WINDOW = (-2.2, -1.95, 2.05, 2.3)       # petit jour carré à gauche du porche
DOOR = (-0.95, -0.05, 0.0, 2.2)               # porte d'entrée (case 7 du plan), sous le porche
SERVICE_DOOR = (-6.7, -6.05, 0.0, 2.2)        # porte de service de la cuisine (case 1 du plan, mur du fond)
RIGHT_SETBACK = 0.3                           # le volume de droite (X 2,9 à 5) est en retrait
WALL = 0.25                                   # murs extérieurs


def facades(parts):
    fr = FRONT_Y + RIGHT_SETBACK
    holes = []
    for x0, x1, z0, z1 in FRONT_WINDOWS:
        y = FRONT_Y + (RIGHT_SETBACK if x0 > 2.9 and z0 > LEVEL else 0.0)
        holes.append((x0, y - 0.1, z0, x1, y + 0.4, z1))
    holes.append((SMALL_WINDOW[0], FRONT_Y - 0.1, SMALL_WINDOW[2], SMALL_WINDOW[1], FRONT_Y + 0.4, SMALL_WINDOW[3]))
    holes.append((DOOR[0], FRONT_Y - 0.1, DOOR[2], DOOR[1], FRONT_Y + 0.4, DOOR[3]))
    for y0, y1, z0, z1 in SIDE_WINDOWS:
        holes.append((HOUSE_X1 - 0.4, y0, z0, HOUSE_X1 + 0.1, y1, z1))
        holes.append((HOUSE_X0 - 0.1, y0, z0, HOUSE_X0 + 0.4, y1, z1))
    for x0, x1, z0, z1 in BACK_WINDOWS:
        holes.append((x0, BACK_Y - 0.4, z0, x1, BACK_Y + 0.1, z1))
    holes.append((SERVICE_DOOR[0], BACK_Y - 0.4, SERVICE_DOOR[2], SERVICE_DOOR[1], BACK_Y + 0.1, SERVICE_DOOR[3]))
    # Arêtes du plan qui représentent chaque façade (le jeu la cache quand la caméra regarde à travers).
    edges = {"front": {"x": 7, "z": 14, "h": True}, "back": {"x": 7, "z": 4, "h": True},
             "left": {"x": 1, "z": 9, "h": False}, "right": {"x": 13, "z": 9, "h": False}}
    for level in (0, 1):
        z0, z1 = level * LEVEL, (level + 1) * LEVEL
        fr = FRONT_Y + (RIGHT_SETBACK if level == 1 else 0.0)  # retrait du volume de droite : à l'étage
        boxes = {
            "front": [(HOUSE_X0, FRONT_Y, z0, 2.9, FRONT_Y + WALL, z1), (2.9, fr, z0, HOUSE_X1, fr + WALL, z1)]
                     + ([(2.9 - WALL, FRONT_Y + WALL, z0, 2.9, fr + WALL, z1)] if level == 1 else []),
            "back": [(HOUSE_X0, BACK_Y - WALL, z0, HOUSE_X1, BACK_Y, z1)],
            "left": [(HOUSE_X0, FRONT_Y + WALL, z0, HOUSE_X0 + WALL, BACK_Y - WALL, z1)],
            "right": [(HOUSE_X1 - WALL, fr + WALL, z0, HOUSE_X1, BACK_Y - WALL, z1)],
        }
        for side, list_ in boxes.items():
            b = parts.get(f"facade_{side}_{level}", side, level, {**edges[side], "level": level})
            for box in list_:
                wall_piece(b, box, holes)
    f0, f1 = parts.get("facade_front_0", "front", 0), parts.get("facade_front_1", "front", 1)
    # Fenêtres (à leur façade et à leur niveau).
    for x0, x1, z0, z1 in FRONT_WINDOWS:
        y = FRONT_Y + (RIGHT_SETBACK if x0 > 2.9 and z0 > LEVEL else 0.0)
        window_front(f0 if z1 < LEVEL else f1, x0, x1, z0, z1, y)
    window_front(f0, *SMALL_WINDOW[:2], *SMALL_WINDOW[2:], FRONT_Y, panes=1, depth=0.1)
    for y0, y1, z0, z1 in SIDE_WINDOWS:
        lv = 0 if z1 < LEVEL else 1
        window_side(parts.get(f"facade_right_{lv}", "right", lv), y0, y1, z0, z1, HOUSE_X1, 1)
        window_side(parts.get(f"facade_left_{lv}", "left", lv), y0, y1, z0, z1, HOUSE_X0, -1)
    for x0, x1, z0, z1 in BACK_WINDOWS:
        lv = 0 if z1 < LEVEL else 1
        window_back(parts.get(f"facade_back_{lv}", "back", lv), x0, x1, z0, z1, BACK_Y)
    # Encadrements des portes (bois sombre) ; les battants sont animés par le jeu.
    x0, x1, z0, z1 = DOOR
    for a in ((x0 - 0.08, FRONT_Y - 0.03, z0, x0, FRONT_Y + WALL + 0.03, z1 + 0.08),
              (x1, FRONT_Y - 0.03, z0, x1 + 0.08, FRONT_Y + WALL + 0.03, z1 + 0.08),
              (x0 - 0.08, FRONT_Y - 0.03, z1, x1 + 0.08, FRONT_Y + WALL + 0.03, z1 + 0.08)):
        f0.box(*a, "door")
    b0 = parts.get("facade_back_0", "back", 0)
    x0, x1, z0, z1 = SERVICE_DOOR
    for a in ((x0 - 0.06, BACK_Y - WALL - 0.02, z0, x0, BACK_Y + 0.02, z1 + 0.06),
              (x1, BACK_Y - WALL - 0.02, z0, x1 + 0.06, BACK_Y + 0.02, z1 + 0.06),
              (x0 - 0.06, BACK_Y - WALL - 0.02, z1, x1 + 0.06, BACK_Y + 0.02, z1 + 0.06)):
        b0.box(*a, "door")
    # Soubassement brun (20 cm) au pied des façades.
    f0.box(HOUSE_X0 - 0.03, FRONT_Y - 0.03, 0.0, 2.9, FRONT_Y + 0.01, 0.2, "plinth")
    f0.box(2.9, FRONT_Y - 0.03, 0.0, HOUSE_X1 + 0.03, FRONT_Y + 0.01, 0.2, "plinth")
    parts.get("facade_right_0", "right", 0).box(HOUSE_X1 - 0.01, FRONT_Y, 0.0, HOUSE_X1 + 0.03, BACK_Y + 0.03, 0.2, "plinth")
    parts.get("facade_left_0", "left", 0).box(HOUSE_X0 - 0.03, FRONT_Y, 0.0, HOUSE_X0 + 0.01, BACK_Y + 0.03, 0.2, "plinth")
    b0.box(HOUSE_X0, BACK_Y - 0.01, 0.0, HOUSE_X1, BACK_Y + 0.03, 0.2, "plinth")
    # Étage de la façade : panneaux bois (bande à gauche ; grand panneau du centre, lames sur sa moitié droite),
    # bandeau au-dessus de la fenêtre de gauche, nez de dalle, cadre en saillie autour de la fenêtre de droite.
    f1.box(-5.9, FRONT_Y - 0.06, LEVEL - 0.1, -5.2, FRONT_Y, 2 * LEVEL, "wood")
    f1.box(-1.5, FRONT_Y - 0.06, LEVEL, 0.6, FRONT_Y, 2 * LEVEL + 0.15, "wood")
    for k in range(11):
        x = -0.45 + k * 0.1
        f1.box(x, FRONT_Y - 0.12, LEVEL, x + 0.05, FRONT_Y - 0.06, 2 * LEVEL + 0.15, "wood_dark")
    f1.box(-5.2, FRONT_Y - 0.35, 5.85, -1.5, FRONT_Y, 6.0, "wall")
    f1.box(-5.2, FRONT_Y - 0.35, LEVEL - 0.05, -1.5, FRONT_Y, LEVEL + 0.1, "wall")
    fx0, fx1, fz0, fz1, fy = 0.6, 3.1, 3.6, 6.05, FRONT_Y - 0.4
    for a in ((fx0, fy, fz0, fx1, FRONT_Y, fz0 + 0.18), (fx0, fy, fz1 - 0.18, fx1, FRONT_Y, fz1),
              (fx0, fy, fz0, fx0 + 0.18, FRONT_Y, fz1), (fx1 - 0.18, fy, fz0, fx1, FRONT_Y, fz1)):
        f1.box(*a, "wall")
    # Parabole sur le côté droit, à l'étage.
    r1 = parts.get("facade_right_1", "right", 1)
    r1.cylinder(HOUSE_X1 + 0.25, -2.6, 4.2, 0.32, 0.08, "dish", 20, axis="Y")
    r1.box(HOUSE_X1, -2.65, 4.0, HOUSE_X1 + 0.25, -2.55, 4.1, "metal")


def roof(parts):
    """Toit plat : dalle, acrotère, corniche, réservoir d'eau noir sur son socle, antennes."""
    top = 2 * LEVEL
    r = parts.get("toit", "roof", 1)
    r.box(HOUSE_X0, FRONT_Y, top - 0.2, HOUSE_X1, BACK_Y, top, "cap")
    r.box(HOUSE_X0 - 0.08, FRONT_Y - 0.08, top, HOUSE_X1 + 0.08, BACK_Y + 0.08, top + 0.06, "cap")
    for a in ((HOUSE_X0, FRONT_Y, top, HOUSE_X1, FRONT_Y + 0.2, top + PARAPET),
              (HOUSE_X0, BACK_Y - 0.2, top, HOUSE_X1, BACK_Y, top + PARAPET),
              (HOUSE_X0, FRONT_Y, top, HOUSE_X0 + 0.2, BACK_Y, top + PARAPET),
              (HOUSE_X1 - 0.2, FRONT_Y, top, HOUSE_X1, BACK_Y, top + PARAPET)):
        r.box(*a, "wall")
    r.box(HOUSE_X0 - 0.05, FRONT_Y - 0.05, top + PARAPET, HOUSE_X1 + 0.05, FRONT_Y + 0.25, top + PARAPET + 0.05, "cap")
    r.box(-4.6, 0.0, top, -3.4, 1.2, top + 0.35, "concrete")
    r.cylinder(-4.0, 0.6, top + 0.35, 0.55, 1.1, "tank", 24)
    r.cylinder(-4.0, 0.6, top + 1.45, 0.2, 0.12, "tank", 16)
    for x, y, h in ((-6.4, 1.5, 2.6), (4.4, 2.0, 1.6)):
        r.cylinder(x, y, top, 0.03, h, "metal", 8)
        r.box(x - 0.15, y - 0.02, top + h - 0.5, x + 0.15, y + 0.02, top + h - 0.1, "metal")


def porch(parts):
    """Porche : dalle en saillie de 1,6 m sur deux poteaux, marches devant la porte (toujours visible)."""
    # La dalle du porche fait partie de la façade avant : cachée avec elle quand on regarde dedans.
    parts.get("facade_front_0", "front", 0).box(-2.2, FRONT_Y - 1.6, 2.7, 1.5, FRONT_Y, LEVEL, "wall")
    d = parts.get("porche", "decor", 0)
    for xp in (-1.8, 1.05):
        d.box(xp, FRONT_Y - 1.5, 0.0, xp + 0.25, FRONT_Y - 1.25, 2.7, "wall")
    d.box(-2.2, FRONT_Y - 1.6, 0.0, 1.5, FRONT_Y, 0.08, "step")


# ---------------------------------------------------------------- la parcelle
def lot(parts):
    """Jardin, clôture et portail, végétation : toujours visibles (le sol est l'herbe du jeu)."""
    g = parts.get("jardin", "decor", 0)
    x0, x1, y0, y1 = -LOT_W / 2, LOT_W / 2, -LOT_D / 2, LOT_D / 2
    # Allée en béton du portail à la porte ; cour pavée à droite (voiture) ; trottoir pavé devant la clôture.
    g.box(-1.5, y0, 0.0, 0.4, FRONT_Y - 2.0, 0.03, "walkway")
    g.box(HOUSE_X1, y0, 0.0, x1, BACK_Y, 0.03, "paving")
    g.box(x0, y0 - 1.6, -0.05, x1, y0, 0.06, "paving")
    g.box(x0, y0 - 1.75, -0.05, x1, y0 - 1.6, 0.14, "concrete")  # bordure
    # Gazon : pelouse de devant (de part et d'autre de l'allée) et jardin de derrière ; massifs le long de la façade.
    commun.lawn(g, x0 + 0.3, y0 + 0.4, -1.6, FRONT_Y - 0.9, seed=11)
    commun.lawn(g, 0.5, y0 + 0.4, HOUSE_X1 - 0.1, FRONT_Y - 0.9, seed=12)
    commun.lawn(g, x0 + 0.3, BACK_Y + 0.3, HOUSE_X1 - 0.1, y1 - 0.3, seed=13)
    commun.flower_bed(g, x0 + 0.3, FRONT_Y - 0.8, -1.6, FRONT_Y - 0.25, seed=14)
    commun.flower_bed(g, 0.5, FRONT_Y - 0.8, HOUSE_X1 - 0.1, FRONT_Y - 0.25, seed=15)
    # Mur de clôture : gris, piliers et chaperon blancs ; murs latéraux et arrière blancs, plus hauts.
    gate0, gate1 = -2.3, 1.2
    for a0, a1 in ((x0, gate0), (gate1, x1)):
        g.box(a0, y0, 0.0, a1, y0 + 0.2, 1.6, "concrete")
        g.box(a0, y0 - 0.03, 1.6, a1, y0 + 0.23, 1.68, "cap")
    for px in (x0, -5.2, gate0 - 0.35, gate1, 5.0, x1 - 0.35):
        g.box(px, y0 - 0.05, 0.0, px + 0.35, y0 + 0.25, 1.75, "cap")
    for mx in (-4.0, 6.3):  # boîtes aux lettres / compteurs encastrés
        g.box(mx, y0 - 0.02, 1.15, mx + 0.45, y0, 1.27, "mailbox")
    for wx in (x0, x1 - 0.2):
        g.box(wx, y0, 0.0, wx + 0.2, y1, 2.2, "wall")
    g.box(x0, y1 - 0.2, 0.0, x1, y1, 2.2, "wall")
    # Portail noir : grand battant coulissant à lames et porte piétonne, cadre en partie haute.
    g.box(gate0 - 3.0, y0 + 0.28, 0.0, gate1 + 1.0, y0 + 0.46, 0.04, "metal")   # rail, derrière le mur
    # Les deux vantaux glissent derrière le mur quand quelqu'un passe (le grand à gauche, la porte piétonne à droite).
    for name, gx0, gx1, dx in (("portail", gate0, 0.4, -(0.4 - gate0) - 0.1), ("portillon", 0.45, gate1, (gate1 - 0.45) + 0.4)):
        v = parts.get(name, "decor", 0)
        gy = y0 + 0.3
        v.box(gx0, gy, 0.1, gx0 + 0.06, gy + 0.12, 1.9, "metal")
        v.box(gx1 - 0.06, gy, 0.1, gx1, gy + 0.12, 1.9, "metal")
        v.box(gx0, gy, 1.84, gx1, gy + 0.12, 1.9, "metal")
        v.box(gx0, gy, 0.05, gx1, gy + 0.12, 0.12, "metal")
        for k in range(14):
            z = 0.2 + k * 0.1
            v.box(gx0, gy + 0.02, z, gx1, gy + 0.1, z + 0.06, "metal")
        parts.gate(name, dx, (gx0 + gx1) / 2, y0, LOT_W, LOT_D, radius=2.2)
    g.box(gate0, y0 + 0.02, 2.35, gate1, y0 + 0.1, 2.4, "metal")         # traverse haute
    for gx in (gate0, gate1 - 0.05):
        g.box(gx, y0 + 0.02, 1.9, gx + 0.05, y0 + 0.1, 2.4, "metal")
    g.cylinder((gate0 + gate1) / 2 + 0.6, y0 + 0.06, 2.12, 0.13, 0.03, "metal", 16, axis="Y")  # motif rond
    # Garde-corps noir le long de la pelouse (poteaux et fils), derrière la clôture.
    for a0, a1 in ((x0 + 0.3, gate0 - 0.1), (gate1 + 0.1, HOUSE_X1)):
        y = y0 + 2.2
        n = max(2, int((a1 - a0) / 2.0) + 1)
        for k in range(n):
            px = a0 + (a1 - a0) * k / (n - 1)
            g.box(px - 0.03, y - 0.03, 0.0, px + 0.03, y + 0.03, 1.2, "metal")
        for z in (0.45, 0.8, 1.15):
            g.box(a0, y - 0.01, z, a1, y + 0.01, z + 0.02, "metal")
    v = g
    # Palmier (à gauche, devant), cyprès, arbre au feuillage dense au milieu de la pelouse, arbustes ronds.
    commun.palm(v, -6.8, -7.0, 4.9, seed=31, lean=Vector((0.05, 0.0, 0.0)))
    for x, y, h in ((-5.0, -9.4, 1.9), (4.6, -6.0, 3.5), (6.6, -3.0, 2.7)):
        commun.cypress(v, x, y, h, 0.48)
    commun.tree(v, -3.4, -6.0, "manguier", 3.6, seed=32)
    for x, y in ((-6.5, -4.6), (-2.6, -4.6), (4.1, -4.8), (-4.6, -4.6)):
        commun.shrub(v, x, y, 0.0, 0.5, 0.75)
    v.box(-7.6, -11.4, 0.0, -5.6, -10.4, 0.15, "soil")  # massif devant la clôture


def main():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    coll = bpy.data.collections.get("Villa_Blanche") or bpy.data.collections.new("Villa_Blanche")
    if coll.name not in bpy.context.scene.collection.children:
        bpy.context.scene.collection.children.link(coll)
    parts = Parts(coll)
    facades(parts)
    roof(parts)
    porch(parts)
    walls = commun.interior(parts, "villa_blanche", (1, 13, 4, 14), LEVEL)
    lot(parts)
    manifest = commun.export_parts(parts, "villa_blanche", LEVEL)
    print(f"[maison] villa blanche : {len(manifest)} morceaux exportés ({walls} cloisons)")
    if "--" in sys.argv:
        commun.preview(sys.argv[sys.argv.index("--") + 1], "villa",
                       [("face", Vector((-0.6, -27.0, 6.5)), Vector((-0.6, -2.0, 3.0))),
                        ("trois_quarts", Vector((-17.0, -20.0, 10.0)), Vector((-0.6, 0.0, 2.5))),
                        ("arriere", Vector((14.0, 22.0, 9.0)), Vector((-0.6, 0.0, 2.5)))])


if __name__ == "__main__":
    main()
