"""Maison n°7 : villa contemporaine blanche R+1 avec piscine (dossier de photos du joueur), sur la parcelle de la
Villa Azur (16 m × 20 m ; plan : tools/houses/villa_piscine_plan.py).

À exécuter dans Blender (ou : blender -b --python villa_piscine.py -- <dossier des aperçus>).
Ce qui vient des photos : volumes blancs aux lignes épurées, bandeaux et larges débords gris clair, toit plat ; grandes
baies vitrées à cadres anthracite ; terrasse couverte sur piliers rectangulaires blancs ; grande terrasse en L à
l'étage, garde-corps en verre ; piscine rectangulaire à gauche, margelles claires ; cour en carrelage géométrique gris
et blanc, bande de gravier beige, pelouse ; petits palmiers, massifs fleuris ; clôture blanche, portail coulissant ;
climatiseur sur le côté droit.
Les ouvertures (portes, fenêtres) sont lues dans le plan du jeu (data/houses/villa_piscine.json).
"""
import json
import math
import os
import random
import sys

import bpy
from mathutils import Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import commun  # noqa: E402
from commun import Parts, wall_piece  # noqa: E402

commun.PALETTE.update({
    "wall": "#F3F2EE", "grey": "#A2A7AA", "grey_light": "#C4C8CA", "frame": "#2E3236", "glass": "#9EC3D1",
    "railglass": "#CFE5EB", "steel": "#B8BEC2", "wood": "#7A5A40", "tile": "#EEEDE9", "tile_grey": "#9FA3A6",
    "gravel": "#D8C7A4", "gravel_dark": "#C4B08A", "water": "#3BB4D8", "water_deep": "#2A94BD", "coping": "#E9E4DA",
    "ac": "#ECECE8", "metal": "#1C1C1F", "palm": "#5E9A4E", "trunk": "#8E7155", "light": "#FFF1C9",
})

LEVEL = 3.1
W, D = 16, 20
HW, HD = W / 2, D / 2
T = 0.25
X = lambda x: x - HW
Y = lambda z: HD - z
LOT_FRONT, LOT_BACK = -HD, HD

with open(os.path.join(commun.ROOT, "data", "houses", "villa_piscine.json"), encoding="utf-8") as f:
    PLAN = json.load(f)
OPEN = {(w["x"], w["z"], w["h"], w.get("l", 0)): w["open"] for w in PLAN["walls"] if w.get("open")}

# Façades : (nom, côté, niveau, horizontale ?, ligne, début, fin (cases), sens du dehors (+1 : cases croissantes))
FACADES = [
    ("facade_0", "front", 0, True, 11, 1, 14, +1),
    ("arriere_0", "back", 0, True, 2, 1, 14, -1),
    ("gauche_0", "left", 0, False, 1, 2, 11, -1),
    ("droite_0", "right", 0, False, 14, 2, 11, +1),
    ("facade_1", "front", 1, True, 8, 1, 9, +1),
    ("avancee_cote_1", "left", 1, False, 9, 8, 11, -1),
    ("avancee_1", "front", 1, True, 11, 9, 14, +1),
    ("arriere_1", "back", 1, True, 2, 1, 14, -1),
    ("gauche_1", "left", 1, False, 1, 2, 8, -1),
    ("droite_1", "right", 1, False, 14, 2, 11, +1),
]


class Wall:
    def __init__(self, horizontal, line, out):
        self.h = horizontal
        self.c = Y(line) if horizontal else X(line)
        self.o = -out if horizontal else out

    def box(self, b, u0, u1, t0, t1, z0, z1, color):
        ta, tb = sorted((self.c + self.o * t0, self.c + self.o * t1))
        ua, ub = sorted((u0, u1))
        if self.h:
            b.box(ua, ta, z0, ub, tb, z1, color)
        else:
            b.box(ta, ua, z0, tb, ub, z1, color)

    def cell(self, i):
        return (X(i), X(i + 1)) if self.h else tuple(sorted((Y(i), Y(i + 1))))


def window(b, wl, u0, u1, z0, z1, panes=2):
    """Baie ou fenêtre moderne : grand vitrage, cadre et montants anthracite fins, appui gris."""
    wl.box(b, u0, u1, -0.03, 0.0, z0, z1, "glass")
    t = 0.05
    for k in range(panes + 1):
        u = u0 + (u1 - u0) * k / panes
        wl.box(b, max(u0, u - t / 2), min(u1, u + t / 2), 0.0, 0.04, z0, z1, "frame")
    for zz in ((z0, z0 + t), (z1 - t, z1)):
        wl.box(b, u0, u1, 0.0, 0.04, zz[0], zz[1], "frame")
    wl.box(b, u0 - 0.05, u1 + 0.05, T / 2 - 0.02, T / 2 + 0.06, z0 - 0.06, z0, "grey")


def facades(p):
    for name, side, lv, horizontal, line, a, b_, out in FACADES:
        wl = Wall(horizontal, line, out)
        mid = (a + b_) // 2
        edge = {"x": mid, "z": line, "h": True} if horizontal else {"x": line, "z": mid, "h": False}
        b = p.get(name, side, lv, {**edge, "level": lv})
        base = lv * LEVEL
        holes = []
        for i in range(a, b_):
            kind = OPEN.get((i, line, True, lv) if horizontal else (line, i, False, lv))
            if not kind:
                continue
            u0, u1 = wl.cell(i)
            if kind == "door":
                du0, du1, dz0, dz1 = u0 + 0.06, u1 - 0.06, base, base + 2.4
                for s_ in (-1, 1):  # chambranle anthracite
                    aa = du0 if s_ < 0 else du1 - 0.05
                    wl.box(b, aa, aa + 0.05, -T / 2, T / 2 + 0.02, dz0, dz1, "frame")
                wl.box(b, du0, du1, -T / 2, T / 2 + 0.02, dz1 - 0.05, dz1, "frame")
            elif lv == 0 and horizontal and line == 11:   # baies vitrées sur la terrasse, du sol au plafond
                du0, du1, dz0, dz1 = u0 + 0.04, u1 - 0.04, base + 0.05, base + 2.55
                window(b, wl, du0, du1, dz0, dz1, panes=2)
            else:
                du0, du1, dz0, dz1 = u0 + 0.15, u1 - 0.15, base + 0.9, base + 2.3
                window(b, wl, du0, du1, dz0, dz1, panes=1)
            ta, tb = sorted((wl.c - wl.o * 0.4, wl.c + wl.o * 0.4))
            holes.append((du0, ta, dz0, du1, tb, dz1) if horizontal else (ta, du0, dz0, tb, du1, dz1))
        u_a, u_b = (X(a), X(b_)) if horizontal else tuple(sorted((Y(a), Y(b_))))
        u_a, u_b = u_a - T / 2, u_b + T / 2
        ta, tb = sorted((wl.c - T / 2, wl.c + T / 2))
        box = (u_a, ta, base, u_b, tb, base + LEVEL) if horizontal else (ta, u_a, base, tb, u_b, base + LEVEL)
        wall_piece(b, box, holes)
        if lv == 0:
            wl.box(b, u_a, u_b, T / 2, T / 2 + 0.03, 0.0, 0.25, "grey_light")          # plinthe
            wl.box(b, u_a, u_b, T / 2, T / 2 + 0.1, LEVEL - 0.32, LEVEL, "grey")       # bandeau gris (dalle)
    # Climatiseur sur le côté droit.
    g = p.items["droite_0"][0]
    g.box(X(14) + T / 2 + 0.05, Y(6) - 0.45, 0.15, X(14) + T / 2 + 0.42, Y(6) + 0.45, 0.8, "ac")
    g.box(X(14) + T / 2 + 0.42, Y(6) - 0.1, 0.25, X(14) + T / 2 + 0.44, Y(6) + 0.35, 0.7, "metal")


def glass_rail(g, ax, ay, bx, by, z):
    """Garde-corps en verre (panneaux d'un mètre, main courante en inox)."""
    length = math.hypot(bx - ax, by - ay)
    n = max(1, round(length / 1.0))
    horizontal = abs(by - ay) < 1e-6
    for k in range(n):
        t0, t1 = k / n, (k + 1) / n
        x0, y0 = ax + (bx - ax) * t0, ay + (by - ay) * t0
        x1, y1 = ax + (bx - ax) * t1, ay + (by - ay) * t1
        if horizontal:
            g.box(min(x0, x1) + 0.02, y0 - 0.015, z + 0.08, max(x0, x1) - 0.02, y0 + 0.015, z + 1.0, "railglass")
        else:
            g.box(x0 - 0.015, min(y0, y1) + 0.02, z + 0.08, x0 + 0.015, max(y0, y1) - 0.02, z + 1.0, "railglass")
    if horizontal:
        g.box(min(ax, bx), ay - 0.03, z + 1.0, max(ax, bx), ay + 0.03, z + 1.05, "steel")
    else:
        g.box(ax - 0.03, min(ay, by), z + 1.0, ax + 0.03, max(ay, by), z + 1.05, "steel")


def terraces(p):
    """Terrasse couverte (piliers blancs, dalle à bandeau gris, plafond à spots) et terrasse de l'étage à garde-corps vitré."""
    for lv in (0, 1):
        g = p.get(f"terrasse_{lv}", "front", lv, {"x": 7, "z": 13, "h": True, "level": lv})
        if lv == 0:
            y_front = Y(13)
            for x in (X(1) + 0.2, X(5), X(9) + 0.3, X(14) - 0.2):
                g.box(x - 0.18, y_front + 0.05, 0.0, x + 0.18, y_front + 0.41, LEVEL - 0.3, "wall")
            g.box(X(1) - 0.3, y_front - 0.25, LEVEL - 0.35, X(14) + 0.3, Y(11), LEVEL, "grey")     # dalle en débord
            g.box(X(1) - 0.2, y_front - 0.15, LEVEL - 0.37, X(14) + 0.2, Y(11), LEVEL - 0.35, "wall")
            for x in (X(3), X(7), X(11)):
                g.box(x - 0.08, (Y(13) + Y(11)) / 2 - 0.08, LEVEL - 0.39, x + 0.08, (Y(13) + Y(11)) / 2 + 0.08, LEVEL - 0.37, "light")
            g.box(X(1) - 0.3, y_front - 0.6, 0.0, X(14) + 0.3, y_front, 0.15, "tile")             # marche
        else:
            base = LEVEL
            # Bord de la dalle de la terrasse de l'étage (en L) : bandeau gris, garde-corps vitré.
            g.box(X(1) - 0.3, Y(13) - 0.25, base - 0.35, X(1), Y(8), base, "grey")
            glass_rail(g, X(1) + 0.05, Y(13) + 0.1, X(14) - 0.05, Y(13) + 0.1, base)
            glass_rail(g, X(1) + 0.08, Y(13) + 0.1, X(1) + 0.08, Y(8) - 0.15, base)
            glass_rail(g, X(14) - 0.08, Y(13) + 0.1, X(14) - 0.08, Y(11) - 0.15, base)


def roof(p):
    """Toit plat : dalles à large débord et bandeau gris épais (deux volumes, celui de droite un peu plus haut)."""
    r = p.get("toit", "roof", 1)
    top = 2 * LEVEL
    o = 0.6
    r.box(X(1) - o, Y(8) - o, top - 0.05, X(9), Y(2) + o, top + 0.35, "grey")          # volume de gauche
    r.box(X(1) - o + 0.05, Y(8) - o + 0.05, top + 0.35, X(9), Y(2) + o - 0.05, top + 0.38, "grey_light")
    r.box(X(9) - 0.1, Y(11) - o, top - 0.05, X(14) + o, Y(2) + o, top + 0.6, "grey")    # volume de droite
    r.box(X(9) - 0.05, Y(11) - o + 0.05, top + 0.6, X(14) + o - 0.05, Y(2) + o - 0.05, top + 0.63, "grey_light")
    r.box(X(9) - 0.1, Y(8), top - 0.05, X(9) + T / 2, Y(2), top + 0.6, "wall")           # raccord des volumes


def tiled_court(g, x0, y0, x1, y1, holes):
    """Carrelage géométrique gris et blanc (rosaces rondes) : fond clair, motifs gris sur une grille de 0,8 m."""
    g.box(x0, y0, 0.0, x1, y1, 0.035, "tile")
    k = 0.8
    x = x0 + k / 2
    while x < x1:
        y = y0 + k / 2
        while y < y1:
            if not any(hx0 - 0.4 < x < hx1 + 0.4 and hy0 - 0.4 < y < hy1 + 0.4 for hx0, hy0, hx1, hy1 in holes):
                g.cylinder(x, y, 0.035, 0.3, 0.004, "tile_grey", segments=16)
                g.cylinder(x, y, 0.039, 0.22, 0.003, "tile", segments=16)
                g.box(x - 0.4, y - 0.01, 0.035, x + 0.4, y + 0.01, 0.039, "tile_grey")
            y += k
        x += k


def gravel(g, x0, y0, x1, y1, seed):
    g.box(x0, y0, 0.0, x1, y1, 0.045, "gravel")
    rng = random.Random(seed)
    for _ in range(int((x1 - x0) * (y1 - y0) * 14)):
        x, y = rng.uniform(x0 + 0.03, x1 - 0.03), rng.uniform(y0 + 0.03, y1 - 0.03)
        s = rng.uniform(0.015, 0.035)
        g.box(x - s, y - s, 0.045, x + s, y + s, 0.05, "gravel_dark")


def pool(g):
    """Piscine (cases x 1 à 8, z 14 à 17) : margelles claires, eau turquoise, bord intérieur foncé, marches, échelle."""
    x0, x1, y0, y1 = X(1), X(8), Y(17), Y(14)
    c = 0.35
    for a in ((x0 - c, y0 - c, x1 + c, y0), (x0 - c, y1, x1 + c, y1 + c), (x0 - c, y0, x0, y1), (x1, y0, x1 + c, y1)):
        g.box(a[0], a[1], 0.0, a[2], a[3], 0.14, "coping")
    g.box(x0, y0, 0.0, x1, y1, 0.07, "water_deep")
    g.box(x0 + 0.15, y0 + 0.15, 0.07, x1 - 0.15, y1 - 0.15, 0.075, "water")
    for k in range(3):                                                      # marches dans le coin
        g.box(x1 - 0.9 + k * 0.0, y1 - 0.15 - (k + 1) * 0.3, 0.075, x1 - 0.15, y1 - 0.15 - k * 0.3, 0.08 + 0.004 * k, "coping")
    for dx in (-0.25, 0.25):                                                # échelle en inox
        g.cylinder(x0 + 1.2 + dx, y1 + 0.1, 0.14, 0.025, 0.7, "steel", segments=8)
    g.box(x0 + 0.95, y1 + 0.08, 0.84, x0 + 1.45, y1 + 0.12, 0.87, "steel")


def palm(g, x, y, h):
    """Cocotier du jardin (végétation partagée : tools/blender/plantes.py)."""
    commun.palm(g, x, y, h)



def lot(p):
    """Cour (carrelage géométrique, gravier, pelouse), piscine, palmiers, massifs, clôture blanche et portail coulissant."""
    g = p.get("jardin", "decor", 0)
    pool_box = (X(1) - 0.35, Y(17) - 0.35, X(8) + 0.35, Y(14) + 0.35)
    tiled_court(g, -HW + 0.25, Y(17.6), X(14), Y(13) - 0.6, [pool_box])           # autour de la piscine
    tiled_court(g, X(10), LOT_FRONT + 0.25, X(14), Y(17.6), [])                   # allée jusqu'au portail
    gravel(g, -HW + 0.25, LOT_FRONT + 0.25, X(10) - 0.05, Y(17.6) - 0.05, seed=71)
    commun.lawn(g, X(14) + 0.1, LOT_FRONT + 0.4, HW - 0.35, Y(13) - 0.7, seed=72, stripes=False)
    commun.lawn(g, -HW + 0.3, Y(2) + 0.35, HW - 0.3, LOT_BACK - 0.3, seed=73)
    pool(g)
    for x, y, h in ((X(9) + 0.2, Y(15.5), 2.6), (X(15) - 0.3, Y(14), 3.2), (X(2), Y(1), 3.0)):
        palm(g, x, y, h)
    commun.flower_bed(g, -HW + 0.25, Y(13) - 0.55, X(1) - 0.45, Y(18), seed=74)
    commun.flower_bed(g, X(12) + 0.1, Y(13) - 0.55, X(15) - 0.4, Y(13) - 1.25, seed=75)
    # Clôture blanche, chaperon gris ; portail coulissant (lames anthracite) derrière le mur.
    H = 2.3
    gate0, gate1 = X(10), X(14)
    y0, y1 = LOT_FRONT, LOT_FRONT + 0.22
    for a0, a1 in ((-HW, gate0 - 0.35), (gate1 + 0.35, HW)):
        g.box(a0, y0, 0.0, a1, y1, H, "wall")
        g.box(a0 - 0.02, y0 - 0.04, H, a1 + 0.02, y1 + 0.04, H + 0.07, "grey")
    for px in (gate0 - 0.35, gate1):
        g.box(px, y0 - 0.05, 0.0, px + 0.35, y1 + 0.05, H + 0.15, "wall")
        g.box(px + 0.1, y0 - 0.08, 1.8, px + 0.25, y0 - 0.05, 2.0, "light")
    for wx in (-HW, HW - 0.22):
        g.box(wx, LOT_FRONT, 0.0, wx + 0.22, LOT_BACK, H, "wall")
        g.box(wx - 0.02, LOT_FRONT, H, wx + 0.24, LOT_BACK, H + 0.07, "grey")
    g.box(-HW, LOT_BACK - 0.22, 0.0, HW, LOT_BACK, H, "wall")
    g.box(-HW, LOT_BACK - 0.24, H, HW, LOT_BACK + 0.02, H + 0.07, "grey")
    g.box(gate0 - 4.6, y1 + 0.24, 0.0, gate1, y1 + 0.5, 0.04, "metal")             # rail derrière le mur
    v = p.get("portail", "decor", 0)
    gy0, gy1 = y1 + 0.26, y1 + 0.34
    v.box(gate0, gy0, 0.06, gate1, gy1, 0.14, "frame")
    for k in range(15):
        z = 0.2 + k * 0.135
        v.box(gate0, gy0, z, gate1, gy1, z + 0.1, "frame")
    for x in (gate0, gate1 - 0.06):
        v.box(x, gy0 - 0.01, 0.06, x + 0.06, gy1 + 0.01, H - 0.05, "frame")
    for x in (gate0 + 0.3, gate1 - 0.3):
        v.cylinder(x, (gy0 + gy1) / 2, 0.0, 0.05, 0.07, "metal", segments=10)
    p.gate("portail", -((gate1 - gate0) + 0.3), (gate0 + gate1) / 2, LOT_FRONT, W, D, radius=2.6)


def railing(p):
    """Garde-corps vitré de la trémie de l'escalier, à l'étage."""
    g = p.get("garde_corps", "interior", 1, {"x": 8, "z": 4, "h": False, "level": 1})
    for x in (X(7) - 0.03, X(8) + 0.03):
        glass_rail(g, x, Y(7), x, Y(3), LEVEL)


def main():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    coll = bpy.data.collections.get("villa_piscine") or bpy.data.collections.new("villa_piscine")
    if coll.name not in bpy.context.scene.collection.children:
        bpy.context.scene.collection.children.link(coll)
    parts = Parts(coll)
    facades(parts)
    terraces(parts)
    roof(parts)
    lot(parts)
    railing(parts)
    # Cloisons d'après le plan, sans les façades de l'étage en retrait (modélisées ci-dessus).
    skip = lambda w: w.get("l", 0) == 1 and ((w["h"] and w["z"] == 8 and w["x"] < 9) or (not w["h"] and w["x"] == 9 and w["z"] >= 8))
    walls = commun.interior(parts, "villa_piscine", (1, 14, 2, 11), LEVEL, skip=skip)
    manifest = commun.export_parts(parts, "villa_piscine", LEVEL)
    print(f"[maison] villa piscine : {len(manifest)} morceaux exportés ({walls} cloisons)")
    if "--" in sys.argv:
        commun.preview(sys.argv[sys.argv.index("--") + 1], "piscine",
                       [("face", Vector((0.0, -30.0, 7.0)), Vector((0.0, -2.0, 2.5))),
                        ("trois_quarts", Vector((-17.0, -22.0, 11.0)), Vector((0.0, 0.0, 2.5))),
                        ("arriere", Vector((14.0, 26.0, 10.0)), Vector((0.0, 2.0, 3.0)))])


if __name__ == "__main__":
    main()
