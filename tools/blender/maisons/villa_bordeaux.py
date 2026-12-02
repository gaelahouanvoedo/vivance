"""Maison n°3 : villa moderne R+1 crème, gris anthracite et rouge bordeaux (dossier de photos du joueur), sur la
parcelle de la Villa Glycine (16 m × 20 m ; plan : tools/houses/villa_bordeaux_plan.py).

À exécuter dans Blender (ou : blender -b --python villa_bordeaux.py -- <dossier des aperçus>).
Ce qui vient des photos : murs crème ; à l'étage, deux grands encadrements gris anthracite en saillie autour de fenêtres
à grilles décoratives, balcon central à garde-corps noir sous un auvent bordeaux, panneaux imitation brique rouge ;
au rez-de-chaussée, ouvertures à grilles, porte d'entrée, panneaux de brique, éclairages sous les avancées ; toit plat
derrière un acrotère, réservoir d'eau noir ; côtés et arrière crème à bandes d'angle anthracite, fenêtres à grilles,
appliques ; clôture : murets crème à panneaux bordeaux et cadres bleu nuit, garde-corps noirs décoratifs, grand portail
bleu nuit à cadre doré et portillon ; cour pavée.
"""
import os
import sys

import bpy
from mathutils import Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import commun  # noqa: E402
from commun import Parts, wall_piece, window_back, window_front, window_side  # noqa: E402

commun.PALETTE.update({
    "wall": "#EFE3C4", "anthracite": "#3E4858", "bordeaux": "#8B1E2B", "brick": "#B5473B", "mortar": "#E7D6BE",
    "navy": "#1F3A70", "gold": "#C89B3C", "metal": "#1E1E22", "glass": "#A9C6D8", "frame": "#2D2930", "door": "#3B2A26",
    "cap": "#E6D8B8", "concrete": "#C9C1B4", "paving": "#BEB2A0", "light": "#FFF1C9", "tank": "#26262B", "bush": "#6A9E52",
    "plinth": "#8E877E", "wood": "#9C6B45", "ac": "#E9E9E6",
})

LEVEL = 3.3
X0, X1 = -7.0, 7.0           # cases 1 à 15 du plan
FRONT_Y, BACK_Y = -5.0, 7.0  # cases z 15 (façade) et 3 (arrière)
LOT_FRONT, LOT_BACK, LOT_SIDE = -10.0, 10.0, 8.0
WALL = 0.25
PARAPET = 0.5
FRAME = 0.5                  # saillie des encadrements anthracite

# Ouvertures (X0, X1, Z0, Z1), coordonnées Blender ; chacune dans une seule pièce du plan.
FRONT = [(-5.6, -3.8, 1.0, 2.4, 0), (3.2, 5.6, 1.0, 2.4, 0),            # salon (gauche, droite)
         (-6.2, -3.4, 4.0, 5.7, 1), (3.4, 6.2, 4.0, 5.7, 1)]            # chambres 2 et 1 (dans les encadrements)
DOOR = (0.08, 0.92, 0.0, 2.25)                                           # porte d'entrée (case x 8)
BALCONY_DOOR = (-0.95, -0.05, LEVEL, LEVEL + 2.3)                        # porte-fenêtre du balcon (case x 7)
BALCONY_WINDOW = (0.2, 1.2, LEVEL + 0.4, LEVEL + 2.3)
SIDE = [(-3.4, -2.2, 1.0, 2.4), (-0.9, 0.3, 4.0, 5.5), (3.0, 4.2, 4.0, 5.5)]   # (Y0, Y1, Z0, Z1)
BACK = [(-6.0, -4.2, 1.0, 2.3, 0), (-6.0, -4.6, 4.0, 5.5, 1), (4.2, 5.8, 4.0, 5.5, 1), (-2.4, -1.2, 1.3, 2.3, 0)]
BACK_DOOR = (3.95, 5.05, 0.0, 2.3)                                       # porte du jardin (case x 12)


def grille(b, x0, x1, z0, z1, y, out):
    """Grille décorative noire devant une fenêtre de façade (out : -1 devant, +1 derrière)."""
    gy0, gy1 = sorted((y + out * 0.02, y + out * 0.05))
    for k in range(int((x1 - x0) / 0.14) + 1):
        x = x0 + 0.05 + k * 0.14
        if x > x1 - 0.03:
            break
        b.box(x, gy0, z0, x + 0.025, gy1, z1, "metal")
    for z in (z0 + 0.03, (z0 + z1) / 2, z1 - 0.05):
        b.box(x0, gy0, z, x1, gy1, z + 0.03, "metal")
    for k in range(int((x1 - x0) / 0.28)):                   # petits losanges entre les barreaux
        x = x0 + 0.14 + k * 0.28
        b.box(x - 0.05, gy0, (z0 + z1) / 2 - 0.05, x + 0.05, gy1, (z0 + z1) / 2 + 0.05, "metal")


def grille_side(b, y0, y1, z0, z1, x, outward):
    gx0, gx1 = sorted((x + outward * 0.02, x + outward * 0.05))
    for k in range(int((y1 - y0) / 0.14) + 1):
        y = y0 + 0.05 + k * 0.14
        if y > y1 - 0.03:
            break
        b.box(gx0, y, z0, gx1, y + 0.025, z1, "metal")
    for z in (z0 + 0.03, z1 - 0.05):
        b.box(gx0, y0, z, gx1, y1, z + 0.03, "metal")


def bricks(b, x0, x1, z0, z1, y):
    """Panneau imitation brique rouge (rangs de 7,5 cm, joints crème) posé sur la façade (côté -Y)."""
    b.box(x0, y - 0.03, z0, x1, y, z1, "brick")
    z = z0 + 0.075
    row = 0
    while z < z1 - 0.02:
        b.box(x0, y - 0.035, z, x1, y - 0.028, z + 0.012, "mortar")
        x = x0 + (0.12 if row % 2 else 0.0)
        while x + 0.24 < x1:
            x += 0.24
            b.box(x, y - 0.035, z - 0.075, x + 0.012, y - 0.028, z, "mortar")
        z += 0.075
        row += 1


def frame_block(b, x0, x1, z0, z1):
    """Grand encadrement anthracite en saillie (étage) : poteaux, bandeaux haut et bas, retours."""
    y0, y1 = FRONT_Y - FRAME, FRONT_Y
    t = 0.38
    for a in ((x0, y0, z0, x1, y1, z0 + t), (x0, y0, z1 - t, x1, y1, z1), (x0, y0, z0, x0 + t, y1, z1), (x1 - t, y0, z0, x1, y1, z1)):
        b.box(*a, "anthracite")
    b.box(x0 + 0.05, y0 + 0.02, z0 - 0.04, x1 - 0.05, y0 + 0.3, z0, "light")  # bande lumineuse sous l'encadrement


def facades(p):
    edges = {"front": {"x": 8, "z": 15, "h": True}, "back": {"x": 8, "z": 3, "h": True},
             "left": {"x": 1, "z": 9, "h": False}, "right": {"x": 15, "z": 9, "h": False}}
    holes = [(x0, FRONT_Y - 0.1, z0, x1, FRONT_Y + 0.4, z1) for x0, x1, z0, z1, _ in FRONT]
    for o in (DOOR, BALCONY_DOOR, BALCONY_WINDOW):
        holes.append((o[0], FRONT_Y - 0.1, o[2], o[1], FRONT_Y + 0.4, o[3]))
    for y0, y1, z0, z1 in SIDE:
        holes.append((X0 - 0.1, y0, z0, X0 + 0.4, y1, z1))
        holes.append((X1 - 0.4, y0, z0, X1 + 0.1, y1, z1))
    for x0, x1, z0, z1, _ in BACK:
        holes.append((x0, BACK_Y - 0.4, z0, x1, BACK_Y + 0.1, z1))
    holes.append((BACK_DOOR[0], BACK_Y - 0.4, BACK_DOOR[2], BACK_DOOR[1], BACK_Y + 0.1, BACK_DOOR[3]))
    parts = {}
    for level in (0, 1):
        z0, z1 = level * LEVEL, (level + 1) * LEVEL
        boxes = {"front": (X0, FRONT_Y, z0, X1, FRONT_Y + WALL, z1), "back": (X0, BACK_Y - WALL, z0, X1, BACK_Y, z1),
                 "left": (X0, FRONT_Y + WALL, z0, X0 + WALL, BACK_Y - WALL, z1),
                 "right": (X1 - WALL, FRONT_Y + WALL, z0, X1, BACK_Y - WALL, z1)}
        for side, box in boxes.items():
            b = p.get(f"facade_{side}_{level}", side, level, {**edges[side], "level": level})
            wall_piece(b, box, holes)
            parts[(side, level)] = b
    f0, f1 = parts[("front", 0)], parts[("front", 1)]
    # Soubassement et bandes d'angle anthracite (toute hauteur) aux quatre coins.
    for side, lv in parts:
        b = parts[(side, lv)]
        z0, z1 = lv * LEVEL, (lv + 1) * LEVEL
        if side == "front":
            b.box(X0 - 0.04, FRONT_Y - 0.06, z0, X0 + 0.45, FRONT_Y + 0.1, z1, "anthracite")
            b.box(X1 - 0.45, FRONT_Y - 0.06, z0, X1 + 0.04, FRONT_Y + 0.1, z1, "anthracite")
        if side == "back":
            b.box(X0 - 0.04, BACK_Y - 0.1, z0, X0 + 0.45, BACK_Y + 0.06, z1, "anthracite")
            b.box(X1 - 0.45, BACK_Y - 0.1, z0, X1 + 0.04, BACK_Y + 0.06, z1, "anthracite")
        if lv == 0:
            if side == "front":
                b.box(X0, FRONT_Y - 0.03, 0.0, X1, FRONT_Y, 0.25, "plinth")
            elif side == "back":
                b.box(X0, BACK_Y, 0.0, X1, BACK_Y + 0.03, 0.25, "plinth")
            elif side == "left":
                b.box(X0 - 0.03, FRONT_Y, 0.0, X0, BACK_Y, 0.25, "plinth")
            else:
                b.box(X1, FRONT_Y, 0.0, X1 + 0.03, BACK_Y, 0.25, "plinth")
    # Façade, rez-de-chaussée : fenêtres à grilles, porte d'entrée, panneaux de brique, lumières sous les avancées.
    for x0, x1, z0, z1, lv in FRONT:
        b = f0 if lv == 0 else f1
        window_front(b, x0, x1, z0, z1, FRONT_Y, panes=3)
        grille(b, x0 + 0.05, x1 - 0.05, z0 + 0.05, z1 - 0.05, FRONT_Y, -1)
    x0, x1, z0, z1 = DOOR
    f0.box(x0, FRONT_Y + 0.1, z0, x1, FRONT_Y + 0.14, z1, "navy")
    for a in ((x0 - 0.08, FRONT_Y - 0.03, 0.0, x0, FRONT_Y + WALL, z1 + 0.08), (x1, FRONT_Y - 0.03, 0.0, x1 + 0.08, FRONT_Y + WALL, z1 + 0.08),
              (x0 - 0.08, FRONT_Y - 0.03, z1, x1 + 0.08, FRONT_Y + WALL, z1 + 0.08)):
        f0.box(*a, "gold")
    for bx0, bx1 in ((-6.8, -5.8), (-3.6, -2.6), (1.6, 2.9), (5.8, 6.6)):
        bricks(f0, bx0, bx1, 0.4, 2.9, FRONT_Y)
    for lx in (-4.7, -1.5, 2.4, 4.4):
        f0.box(lx - 0.12, FRONT_Y - 0.9, LEVEL - 0.03, lx + 0.12, FRONT_Y - 0.66, LEVEL, "light")  # spots au plafond
    # Étage : encadrements anthracite (chambres), balcon central sous l'auvent bordeaux, panneaux de brique.
    frame_block(f1, X0, -2.6, LEVEL, 2 * LEVEL + 0.2)
    frame_block(f1, 2.6, X1, LEVEL, 2 * LEVEL + 0.2)
    bricks(f1, -2.5, -1.15, LEVEL + 0.3, 2 * LEVEL - 0.45, FRONT_Y)
    bricks(f1, 1.4, 2.5, LEVEL + 0.3, 2 * LEVEL - 0.45, FRONT_Y)
    window_front(f1, *BALCONY_DOOR[:2], BALCONY_DOOR[2], BALCONY_DOOR[3], FRONT_Y, panes=2)
    window_front(f1, *BALCONY_WINDOW[:2], BALCONY_WINDOW[2], BALCONY_WINDOW[3], FRONT_Y, panes=2)
    grille(f1, BALCONY_WINDOW[0] + 0.05, BALCONY_WINDOW[1] - 0.05, BALCONY_WINDOW[2] + 0.05, BALCONY_WINDOW[3] - 0.05, FRONT_Y, -1)
    by = FRONT_Y - 1.0
    f1.box(-2.6, by, LEVEL - 0.3, 2.6, FRONT_Y, LEVEL, "wall")                       # dalle du balcon
    f1.box(-2.6, by, LEVEL - 0.34, 2.6, by + 0.08, LEVEL - 0.3, "bordeaux")
    for k in range(int(5.2 / 0.12) + 1):                                              # garde-corps noir à barreaux
        x = -2.6 + k * 0.12
        f1.box(x, by + 0.02, LEVEL, x + 0.025, by + 0.05, LEVEL + 1.0, "metal")
    f1.box(-2.6, by, LEVEL + 0.98, 2.6, by + 0.08, LEVEL + 1.04, "metal")
    f1.box(-2.6, by + 0.02, LEVEL + 0.1, 2.6, by + 0.05, LEVEL + 0.14, "metal")
    f1.box(-3.0, FRONT_Y - 1.4, 2 * LEVEL - 0.4, 3.0, FRONT_Y, 2 * LEVEL + 0.3, "bordeaux")  # auvent bordeaux
    f1.box(-2.4, FRONT_Y - 1.2, 2 * LEVEL - 0.43, 2.4, FRONT_Y - 1.0, 2 * LEVEL - 0.4, "light")
    # Côtés : fenêtres à grilles, appliques.
    for y0, y1, z0, z1 in SIDE:
        lv = 0 if z1 < LEVEL else 1
        window_side(parts[("left", lv)], y0, y1, z0, z1, X0, -1)
        grille_side(parts[("left", lv)], y0, y1, z0, z1, X0, -1)
        window_side(parts[("right", lv)], y0, y1, z0, z1, X1, 1)
        grille_side(parts[("right", lv)], y0, y1, z0, z1, X1, 1)
    for side, x, out in (("left", X0, -1), ("right", X1, 1)):
        for lv, y in ((0, -0.5), (0, 4.5), (1, 1.8)):
            gx0, gx1 = sorted((x, x + out * 0.08))
            parts[(side, lv)].box(gx0, y - 0.06, lv * LEVEL + 2.4, gx1, y + 0.06, lv * LEVEL + 2.6, "light")
    parts[("right", 0)].box(X1, 2.0, 2.0, X1 + 0.3, 2.8, 2.5, "ac")
    # Arrière : fenêtres à grilles, porte double du jardin, appliques.
    for x0, x1, z0, z1, lv in BACK:
        lvl = 0 if z1 < LEVEL else 1
        window_back(parts[("back", lvl)], x0, x1, z0, z1, BACK_Y)
        grille(parts[("back", lvl)], x0 + 0.05, x1 - 0.05, z0 + 0.05, z1 - 0.05, BACK_Y, 1)
    b0 = parts[("back", 0)]
    x0, x1, z0, z1 = BACK_DOOR
    b0.box(x0, BACK_Y - 0.14, z0, x1, BACK_Y - 0.1, z1, "door")
    b0.box((x0 + x1) / 2 - 0.01, BACK_Y - 0.16, z0, (x0 + x1) / 2 + 0.01, BACK_Y - 0.14, z1, "gold")
    for lx in (3.4, 5.6):
        b0.box(lx - 0.06, BACK_Y, 2.3, lx + 0.06, BACK_Y + 0.08, 2.5, "light")


def roof(p):
    top = 2 * LEVEL
    r = p.get("toit", "roof", 1)
    r.box(X0, FRONT_Y, top - 0.2, X1, BACK_Y, top, "cap")
    for a in ((X0, FRONT_Y, top, X1, FRONT_Y + 0.2, top + PARAPET), (X0, BACK_Y - 0.2, top, X1, BACK_Y, top + PARAPET),
              (X0, FRONT_Y, top, X0 + 0.2, BACK_Y, top + PARAPET), (X1 - 0.2, FRONT_Y, top, X1, BACK_Y, top + PARAPET)):
        r.box(*a, "wall")
    cap = top + PARAPET  # chaperon anthracite, seulement sur l'acrotère
    for a in ((X0 - 0.05, FRONT_Y - 0.05, cap, X1 + 0.05, FRONT_Y + 0.25, cap + 0.06), (X0 - 0.05, BACK_Y - 0.25, cap, X1 + 0.05, BACK_Y + 0.05, cap + 0.06),
              (X0 - 0.05, FRONT_Y, cap, X0 + 0.25, BACK_Y, cap + 0.06), (X1 - 0.25, FRONT_Y, cap, X1 + 0.05, BACK_Y, cap + 0.06)):
        r.box(*a, "anthracite")
    r.box(-6.0, 4.4, top, -4.6, 5.8, top + 0.3, "concrete")
    r.cylinder(-5.3, 5.1, top + 0.3, 0.6, 1.2, "tank", 24)
    r.cylinder(-5.3, 5.1, top + 1.5, 0.22, 0.12, "tank", 16)


def lot(p):
    """Cour pavée, clôture (murets crème à panneaux bordeaux, garde-corps noirs), portail et portillon, murs du fond."""
    g = p.get("jardin", "decor", 0)
    g.box(-LOT_SIDE, LOT_FRONT, 0.0, LOT_SIDE, FRONT_Y, 0.04, "paving")
    g.box(-LOT_SIDE, BACK_Y, 0.0, LOT_SIDE, LOT_BACK, 0.03, "paving")
    gate0, gate1 = -7.6, -3.6        # grand portail (voitures)
    ped0, ped1 = -0.2, 1.1           # portillon (vers la porte d'entrée)
    pillars = [-LOT_SIDE, gate1, ped0 - 0.4, ped1, 4.6, LOT_SIDE - 0.4]
    for a0, a1 in ((gate1 + 0.4, ped0 - 0.4), (ped1 + 0.4, 4.6), (5.0, LOT_SIDE - 0.4)):
        g.box(a0, LOT_FRONT, 0.0, a1, LOT_FRONT + 0.22, 1.2, "wall")
        g.box(a0 + 0.15, LOT_FRONT - 0.02, 0.2, a1 - 0.15, LOT_FRONT, 1.0, "bordeaux")
        g.box(a0 + 0.5, LOT_FRONT - 0.035, 0.4, min(a1 - 0.5, a0 + 1.6), LOT_FRONT - 0.02, 0.8, "navy")
        for k in range(int((a1 - a0) / 0.15)):                                          # garde-corps décoratif
            x = a0 + 0.07 + k * 0.15
            g.box(x, LOT_FRONT + 0.08, 1.2, x + 0.025, LOT_FRONT + 0.12, 2.1, "metal")
        g.box(a0, LOT_FRONT + 0.07, 2.08, a1, LOT_FRONT + 0.13, 2.12, "metal")
        g.box(a0, LOT_FRONT + 0.07, 1.6, a1, LOT_FRONT + 0.13, 1.63, "metal")
    for px in pillars:
        g.box(px, LOT_FRONT - 0.05, 0.0, px + 0.4, LOT_FRONT + 0.27, 2.4, "wall")
        g.box(px + 0.14, LOT_FRONT - 0.09, 1.9, px + 0.26, LOT_FRONT - 0.05, 2.1, "light")
    # Portail et portillon glissent vers la droite, derrière le mur, quand quelqu'un passe.
    g.box(gate0 + 0.4, LOT_FRONT + 0.3, 0.0, 4.6, LOT_FRONT + 0.62, 0.04, "metal")             # rails
    for name, gx0, gx1, h, gy in (("portail", gate0 + 0.4, gate1, 2.3, LOT_FRONT + 0.32), ("portillon", ped0, ped1, 2.1, LOT_FRONT + 0.48)):
        v = p.get(name, "decor", 0)
        v.box(gx0, gy, 0.05, gx1, gy + 0.1, h, "navy")
        for a in ((gx0, gy - 0.03, 0.05, gx0 + 0.07, gy, h), (gx1 - 0.07, gy - 0.03, 0.05, gx1, gy, h),
                  (gx0, gy - 0.03, h - 0.07, gx1, gy, h), (gx0, gy - 0.03, 0.05, gx1, gy, 0.12)):
            v.box(*a, "gold")
        if name == "portail":
            v.box((gx0 + gx1) / 2 - 0.03, gy - 0.03, 0.05, (gx0 + gx1) / 2 + 0.03, gy, h, "gold")
        p.gate(name, (gx1 - gx0) + 0.3, (gx0 + gx1) / 2, LOT_FRONT, 16, 20, radius=2.4 if name == "portail" else 2.0)
    # Murs latéraux et du fond (crème, 2 m), arbustes le long de la façade.
    for wx in (-LOT_SIDE, LOT_SIDE - 0.2):
        g.box(wx, LOT_FRONT, 0.0, wx + 0.2, LOT_BACK, 2.0, "wall")
    g.box(-LOT_SIDE, LOT_BACK - 0.2, 0.0, LOT_SIDE, LOT_BACK, 2.0, "wall")
    for x in (-6.4, -2.2, 2.2, 6.4):
        commun.shrub(g, x, FRONT_Y - 0.5, 0.0, 0.42, 0.85, flowers=x > 0)


def main():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    coll = bpy.data.collections.get("villa_bordeaux") or bpy.data.collections.new("villa_bordeaux")
    if coll.name not in bpy.context.scene.collection.children:
        bpy.context.scene.collection.children.link(coll)
    parts = Parts(coll)
    facades(parts)
    roof(parts)
    lot(parts)
    walls = commun.interior(parts, "villa_bordeaux", (1, 15, 3, 15), LEVEL)
    manifest = commun.export_parts(parts, "villa_bordeaux", LEVEL)
    print(f"[maison] villa bordeaux : {len(manifest)} morceaux exportés ({walls} cloisons)")
    if "--" in sys.argv:
        commun.preview(sys.argv[sys.argv.index("--") + 1], "bordeaux",
                       [("face", Vector((0.0, -28.0, 5.5)), Vector((0.0, -3.0, 3.2))),
                        ("trois_quarts", Vector((17.0, -21.0, 9.0)), Vector((0.0, 0.0, 2.8))),
                        ("arriere", Vector((-12.0, 26.0, 8.0)), Vector((0.0, 2.0, 2.8)))])


if __name__ == "__main__":
    main()
