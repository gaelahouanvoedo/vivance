"""Maison n°5 : villa jaune R+1 à arcades (dossier de photos du joueur), sur la parcelle de la Villa Citron
(16 m × 20 m ; plan : tools/houses/villa_jaune_plan.py).

À exécuter dans Blender (ou : blender -b --python villa_jaune.py -- <dossier des aperçus>).
Ce qui vient des photos : murs jaune ocre, moulures et encadrements blancs (bandeau à l'étage, corniche sous le toit,
encadrements des fenêtres), fenêtres à vitrage bleuté ; à droite de la façade, une loggia : porche sur colonnes blanches
au rez-de-chaussée, balcon à deux arcades blanches et balustrade noire à l'étage ; toit à deux pans en tôle vert-gris,
débords et rives blanches, grand pignon sur la façade ; clôture : piliers jaunes à chapeaux blancs et lanternes,
soubassement maçonné, panneaux métalliques noirs cintrés à médaillon doré, portail et portillon noirs ; palmiers.
Les ouvertures (portes, fenêtres) sont lues dans le plan du jeu (data/houses/villa_jaune.json).
"""
import json
import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import commun  # noqa: E402
from commun import Parts, wall_piece  # noqa: E402

commun.PALETTE.update({
    "wall": "#E7B84A", "trim": "#F7F3EA", "glass": "#9FC9D6", "frame": "#F2EFE8", "metal": "#1C1C1F", "gold": "#C89B3C",
    "roof": "#56706B", "roof_dark": "#46605B", "plinth": "#B8923A", "cap": "#F3EEE4", "paving": "#CFC3AE", "concrete": "#C9C1B4",
    "wood": "#6B4A35", "light": "#FFF1C9", "palm": "#5E9A4E", "trunk": "#8E7155", "bush": "#6A9E52",
})

LEVEL = 3.1
W, D = 16, 20
HW, HD = W / 2, D / 2
T = 0.25                      # épaisseur des murs extérieurs (centrés sur la ligne du plan)
X = lambda x: x - HW
Y = lambda z: HD - z
LOT_FRONT, LOT_BACK = -HD, HD
SPRING = 1.95                 # naissance des arcades du balcon (au-dessus du plancher de l'étage)

with open(os.path.join(commun.ROOT, "data", "houses", "villa_jaune.json"), encoding="utf-8") as f:
    PLAN = json.load(f)
OPEN = {(w["x"], w["z"], w["h"], w.get("l", 0)): w["open"] for w in PLAN["walls"] if w.get("open")}

# Façades : (nom, côté, horizontale ?, ligne, début, fin (cases), sens du dehors (+1 : vers les cases croissantes))
FACADES = [
    ("facade", "front", True, 13, 1, 10, +1),
    ("loggia_fond", "front", True, 11, 10, 14, +1),
    ("loggia_cote", "right", False, 10, 11, 13, +1),
    ("droite", "right", False, 14, 4, 11, +1),
    ("gauche", "left", False, 1, 4, 13, -1),
    ("arriere", "back", True, 4, 1, 14, -1),
]


class Wall:
    """Repère d'un pan de mur : u le long du mur (m, Blender), t à travers (le dehors du côté de « out »), z vertical."""

    def __init__(self, horizontal, line, out):
        self.h = horizontal
        self.c = Y(line) if horizontal else X(line)
        # Dehors vers les cases croissantes : en Y Blender, z croissant = Y décroissant.
        self.o = -out if horizontal else out

    def box(self, b, u0, u1, t0, t1, z0, z1, color):
        """t mesuré depuis l'axe du mur, positif vers le dehors."""
        ta, tb = sorted((self.c + self.o * t0, self.c + self.o * t1))
        ua, ub = sorted((u0, u1))
        if self.h:
            b.box(ua, ta, z0, ub, tb, z1, color)
        else:
            b.box(ta, ua, z0, tb, ub, z1, color)

    def cell(self, i):
        """Étendue (u0, u1) de la case i le long du mur."""
        return (X(i), X(i + 1)) if self.h else tuple(sorted((Y(i), Y(i + 1))))


def window(b, wl, u0, u1, z0, z1):
    """Fenêtre : vitrage bleuté en retrait, châssis clair à meneau et imposte, encadrement blanc mouluré, appui."""
    wl.box(b, u0, u1, -0.03, 0.0, z0, z1, "glass")
    t = 0.05
    for a in ((u0, u0 + t), (u1 - t, u1), ((u0 + u1) / 2 - 0.025, (u0 + u1) / 2 + 0.025)):
        wl.box(b, a[0], a[1], 0.0, 0.04, z0, z1, "frame")
    for zz in ((z0, z0 + t), (z1 - t, z1), (z0 + (z1 - z0) * 0.68, z0 + (z1 - z0) * 0.68 + 0.04)):
        wl.box(b, u0, u1, 0.0, 0.04, zz[0], zz[1], "frame")
    s = T / 2
    wl.box(b, u0 - 0.12, u0, s - 0.02, s + 0.05, z0 - 0.02, z1 + 0.12, "trim")      # encadrement
    wl.box(b, u1, u1 + 0.12, s - 0.02, s + 0.05, z0 - 0.02, z1 + 0.12, "trim")
    wl.box(b, u0 - 0.12, u1 + 0.12, s - 0.02, s + 0.07, z1, z1 + 0.14, "trim")     # linteau
    wl.box(b, u0 - 0.16, u1 + 0.16, s - 0.02, s + 0.1, z0 - 0.08, z0, "trim")      # appui


def door_frame(b, wl, u0, u1, z0, z1):
    s = T / 2
    wl.box(b, u0 - 0.12, u0, s - 0.02, s + 0.05, z0, z1 + 0.12, "trim")
    wl.box(b, u1, u1 + 0.12, s - 0.02, s + 0.05, z0, z1 + 0.12, "trim")
    wl.box(b, u0 - 0.12, u1 + 0.12, s - 0.02, s + 0.08, z1, z1 + 0.16, "trim")
    for side in (-1, 1):  # chambranle en bois dans l'épaisseur
        a = u0 if side < 0 else u1 - 0.05
        wl.box(b, a, a + 0.05, -s, s, z0, z1, "wood")


def facades(p):
    for name, side, horizontal, line, a, b_, out in FACADES:
        wl = Wall(horizontal, line, out)
        mid = (a + b_) // 2
        for lv in (0, 1):
            edge = {"x": mid, "z": line, "h": True} if horizontal else {"x": line, "z": mid, "h": False}
            b = p.get(f"{name}_{lv}", side, lv, {**edge, "level": lv})
            base = lv * LEVEL
            holes = []
            for i in range(a, b_):
                kind = OPEN.get((i, line, True, lv) if horizontal else (line, i, False, lv))
                if not kind:
                    continue
                u0, u1 = wl.cell(i)
                if kind == "door":
                    du0, du1, dz0, dz1 = u0 + 0.08, u1 - 0.08, base, base + 2.2
                    door_frame(b, wl, du0, du1, dz0, dz1)
                else:
                    du0, du1, dz0, dz1 = u0 + 0.12, u1 - 0.12, base + 0.95, base + 2.25
                    window(b, wl, du0, du1, dz0, dz1)
                hb = []
                for t in (-0.4, 0.4):
                    hb.append(wl.c + wl.o * t)
                ta, tb = sorted(hb)
                holes.append((du0, ta, dz0, du1, tb, dz1) if horizontal else (ta, du0, dz0, tb, du1, dz1))
            # Le pan : prolongé d'une demi-épaisseur aux bouts (angles pleins).
            u_a, u_b = (X(a), X(b_)) if horizontal else tuple(sorted((Y(a), Y(b_))))
            u_a, u_b = u_a - T / 2, u_b + T / 2
            ta, tb = sorted((wl.c - T / 2, wl.c + T / 2))
            box = (u_a, ta, base, u_b, tb, base + LEVEL) if horizontal else (ta, u_a, base, tb, u_b, base + LEVEL)
            wall_piece(b, box, holes)
            # Moulures blanches : bandeau au plancher de l'étage, corniche en haut ; soubassement en bas.
            if lv == 0:
                wl.box(b, u_a, u_b, T / 2, T / 2 + 0.03, 0.0, 0.45, "plinth")
                wl.box(b, u_a, u_b, T / 2, T / 2 + 0.07, LEVEL - 0.12, LEVEL, "trim")
            else:
                wl.box(b, u_a, u_b, T / 2, T / 2 + 0.07, base, base + 0.1, "trim")
                wl.box(b, u_a, u_b, T / 2, T / 2 + 0.1, 2 * LEVEL - 0.2, 2 * LEVEL, "trim")
    # Appliques de part et d'autre de la porte d'entrée (sous le porche) et lanternes sur la façade.
    f0 = p.items["facade_0"][0]
    for x in (-5.6, -1.4):
        f0.box(x - 0.07, Y(13) - T / 2 - 0.12, 2.3, x + 0.07, Y(13) - T / 2, 2.55, "metal")
        f0.box(x - 0.05, Y(13) - T / 2 - 0.1, 2.33, x + 0.05, Y(13) - T / 2 - 0.02, 2.5, "light")


def arch_spandrel(b, u0, u1, y0, y1, z_spring, z_top, color):
    """Mur au-dessus d'une arcade : rempli au-dessus d'un demi-cercle (tranches verticales)."""
    r = (u1 - u0) / 2
    c = (u0 + u1) / 2
    n = 14
    for k in range(n):
        a, bb = u0 + (u1 - u0) * k / n, u0 + (u1 - u0) * (k + 1) / n
        m = (a + bb) / 2
        h = math.sqrt(max(0.0, r * r - (m - c) ** 2))
        b.box(a, y0, z_spring + h, bb, y1, z_top, color)


def archivolt(b, u0, u1, y0, y1, z_spring, color, thick=0.1):
    """Moulure blanche qui suit l'arc (petits segments inclinés)."""
    r = (u1 - u0) / 2
    c = (u0 + u1) / 2
    n = 16
    for k in range(n):
        a0, a1 = math.pi * k / n, math.pi * (k + 1) / n
        am = (a0 + a1) / 2
        x, z = c + math.cos(am) * (r + thick / 2), z_spring + math.sin(am) * (r + thick / 2)
        length = 2 * (r + thick / 2) * math.sin((a1 - a0) / 2) + 0.01
        m = Matrix.Translation((x, (y0 + y1) / 2, z)) @ Matrix.Rotation(am + math.pi / 2, 4, "Y") \
            @ Matrix.Diagonal((length, abs(y1 - y0), thick, 1.0))
        b.oriented_box(m, color)


def loggia(p):
    """Porche sur colonnes (rez-de-chaussée), balcon à deux arcades et balustrade noire (étage)."""
    x0, x1 = X(10), X(14)
    yf, yb = Y(13), Y(11)          # devant (rue), fond (mur de la loggia)
    cols = [x0 + 0.2, (x0 + x1) / 2, x1 - 0.2]
    yc = yf + 0.2
    for lv in (0, 1):
        g = p.get(f"loggia_{lv}", "front", lv, {"x": 12, "z": 13, "h": True, "level": lv})
        base = lv * LEVEL
        top = base + (LEVEL - 0.3 if lv == 0 else SPRING)
        for cx in cols:                                                # colonnes blanches, base et chapiteau
            g.box(cx - 0.2, yc - 0.2, base, cx + 0.2, yc + 0.2, base + 0.18, "trim")
            g.cylinder(cx, yc, base + 0.18, 0.13, top - base - 0.36, "trim", segments=16)
            g.box(cx - 0.2, yc - 0.2, top - 0.18, cx + 0.2, yc + 0.2, top, "trim")
        if lv == 0:
            # Dalle du balcon (plafond du porche), rive blanche ; spots ; marche du porche.
            g.box(x0 - T / 2, yf - 0.05, LEVEL - 0.3, x1 + T / 2, yb, LEVEL, "wall")
            g.box(x0 - T / 2, yf - 0.1, LEVEL - 0.34, x1 + T / 2, yf + 0.05, LEVEL - 0.1, "trim")
            for lx in (x0 + 1.0, x1 - 1.0):
                g.box(lx - 0.1, yf + 0.9, LEVEL - 0.33, lx + 0.1, yf + 1.1, LEVEL - 0.3, "light")
            g.box(x0, yf - 0.5, 0.0, x1, yb, 0.12, "cap")
        else:
            # Arcades : deux arcs entre les colonnes, mur jaune au-dessus jusqu'à la corniche.
            spring = base + SPRING
            ys0, ys1 = yf, yf + 0.3
            g.box(x0 - T / 2, ys0, spring, cols[0] - 0.2, ys1, 2 * LEVEL, "wall")
            g.box(cols[-1] + 0.2, ys0, spring, x1 + T / 2, ys1, 2 * LEVEL, "wall")
            for ca, cb in zip(cols, cols[1:]):
                a, bb = ca + 0.13, cb - 0.13
                arch_spandrel(g, a, bb, ys0, ys1, spring, 2 * LEVEL, "wall")
                archivolt(g, a, bb, ys0 - 0.04, ys0 + 0.02, spring, "trim")
            g.box(x0 - T / 2, ys0 - 0.08, 2 * LEVEL - 0.2, x1 + T / 2, ys1, 2 * LEVEL, "trim")      # corniche
            # Balustrade noire en fer forgé entre les colonnes.
            for ca, cb in zip(cols, cols[1:]):
                a, bb = ca + 0.15, cb - 0.15
                by = yf + 0.12
                g.box(a, by - 0.03, base + 0.08, bb, by + 0.03, base + 0.12, "metal")
                g.box(a, by - 0.03, base + 0.98, bb, by + 0.03, base + 1.04, "metal")
                k = 0
                while a + 0.06 + k * 0.11 < bb - 0.03:
                    x = a + 0.06 + k * 0.11
                    g.box(x, by - 0.012, base + 0.12, x + 0.022, by + 0.012, base + 0.98, "metal")
                    k += 1
                for k in range(int((bb - a) / 0.33)):                 # volutes (petits anneaux)
                    x = a + 0.17 + k * 0.33
                    g.cylinder(x, by, base + 0.82, 0.07, 0.024, "metal", segments=12, axis="Y")
            # Plafond de la loggia, sous le toit.
            g.box(x0 - T / 2, yf, 2 * LEVEL - 0.25, x1 + T / 2, yb, 2 * LEVEL - 0.1, "trim")


def prism(b, points, y0, y1, color):
    bm = bmesh.new()
    a = [bm.verts.new((x, y0, z)) for x, z in points]
    c = [bm.verts.new((x, y1, z)) for x, z in points]
    bm.faces.new(a)
    bm.faces.new(list(reversed(c)))
    for i in range(len(points)):
        j = (i + 1) % len(points)
        bm.faces.new((a[i], a[j], c[j], c[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    b._merge(bm, color)


def roof(p):
    """Toit à deux pans (faîtage de l'avant à l'arrière), tôle vert-gris à nervures, débords, rives et sous-faces blanches,
    pignons jaunes sur la façade et l'arrière."""
    r = p.get("toit", "roof", 1)
    top = 2 * LEVEL
    xa, xb = X(1) - T / 2, X(14) + T / 2
    xc = (xa + xb) / 2
    half_wall = (xb - xa) / 2
    over, over_y = 0.55, 0.5
    half = half_wall + over
    rate = 0.38
    ridge = top + half_wall * rate
    eave = ridge - half * rate
    ya, yb = Y(13) - T / 2 - over_y, Y(4) + T / 2 + over_y
    length, yc = yb - ya, (ya + yb) / 2
    angle = math.atan(rate)
    slope = math.hypot(half, ridge - eave)
    for s in (-1, 1):
        rot = Matrix.Rotation(s * angle, 4, "Y")
        normal = rot @ Vector((0.0, 0.0, 1.0))
        center = Vector((xc + s * half / 2, yc, (eave + ridge) / 2))
        r.oriented_box(Matrix.Translation(center) @ rot @ Matrix.Diagonal((slope, length, 0.05, 1.0)), "roof")
        r.oriented_box(Matrix.Translation(center - normal * 0.06) @ rot @ Matrix.Diagonal((slope, length, 0.03, 1.0)), "trim")
        n = int(length / 0.45)
        for k in range(n + 1):                                         # nervures de la tôle
            yk = ya + 0.08 + k * (length - 0.16) / n
            r.oriented_box(Matrix.Translation(Vector((center.x, yk, center.z)) + normal * 0.045) @ rot
                           @ Matrix.Diagonal((slope, 0.05, 0.04, 1.0)), "roof_dark")
        ex = xc + s * half
        fx0, fx1 = sorted((ex, ex - s * 0.06))
        r.box(fx0, ya, eave - 0.22, fx1, yb, eave + 0.02, "trim")      # rive d'égout blanche
    r.box(xc - 0.18, ya, ridge - 0.02, xc + 0.18, yb, ridge + 0.09, "roof_dark")      # faîtière
    for yy, sign in ((Y(13) - T / 2, -1), (Y(4) + T / 2, 1)):          # pignons jaunes, rives blanches
        a, b_ = sorted((yy, yy - sign * T))
        prism(r, [(xa, top), (xb, top), (xc, ridge - 0.05)], a, b_, "wall")
        for s in (-1, 1):
            rot = Matrix.Rotation(s * angle, 4, "Y")
            center = Vector((xc + s * half / 2, yy + sign * (over_y - 0.03), (eave + ridge) / 2 - 0.1))
            r.oriented_box(Matrix.Translation(center) @ rot @ Matrix.Diagonal((slope, 0.06, 0.26, 1.0)), "trim")
    # Petite fenêtre ronde (oculus) dans le pignon de la façade.
    r.cylinder(xc, Y(13) - T / 2 - 0.02, top + 1.0, 0.42, 0.06, "trim", segments=24, axis="Y")
    r.cylinder(xc, Y(13) - T / 2 - 0.05, top + 1.0, 0.32, 0.06, "glass", segments=24, axis="Y")


def palm(g, x, y, h):
    """Cocotier du jardin (végétation partagée : tools/blender/plantes.py)."""
    commun.palm(g, x, y, h)



def lot(p):
    """Cour, allée, clôture (piliers jaunes, soubassement, panneaux noirs cintrés à médaillon doré), portail et
    portillon coulissants, murs latéraux et du fond, palmiers."""
    g = p.get("jardin", "decor", 0)
    g.box(X(9) - 0.2, LOT_FRONT, 0.0, X(14), Y(13), 0.03, "paving")         # allée du portillon au porche
    g.box(-HW, LOT_FRONT, 0.0, -3.4, Y(13), 0.035, "concrete")               # cour des voitures
    # Gazon : devant (entre la cour et l'allée), le long du côté droit, jardin de derrière ; massif sous les fenêtres.
    commun.lawn(g, -3.25, LOT_FRONT + 0.4, 0.65, Y(13) - 0.75, seed=51)
    commun.lawn(g, X(14) + 0.25, LOT_FRONT + 0.4, HW - 0.3, Y(4) - 0.2, seed=52)
    commun.lawn(g, -HW + 0.3, Y(4) + 0.3, HW - 0.3, LOT_BACK - 0.3, seed=53)
    commun.flower_bed(g, -3.25, Y(13) - 0.65, 0.65, Y(13) - 0.2, seed=54)
    H, base = 2.1, 0.9
    gate0, gate1 = -7.6, -3.6          # portail (voitures)
    ped0, ped1 = 3.4, 4.6              # portillon (vers le porche)
    pillars = [-HW, gate1, -0.2, ped0 - 0.4, ped1, HW - 0.4]
    spans = [(gate1 + 0.4, -0.2), (0.2, ped0 - 0.4), (ped1 + 0.4, HW - 0.4)]
    y0, y1 = LOT_FRONT, LOT_FRONT + 0.22
    for a0, a1 in spans:
        g.box(a0, y0, 0.0, a1, y1, base, "wall")                                     # soubassement
        g.box(a0 - 0.02, y0 - 0.04, base, a1 + 0.02, y1 + 0.04, base + 0.07, "cap")
        k, n = 0, max(1, round((a1 - a0) / 3.0))
        for j in range(n):                                                           # panneaux noirs cintrés
            pa, pb = a0 + (a1 - a0) * j / n + 0.05, a0 + (a1 - a0) * (j + 1) / n - 0.05
            steps = 10
            for s in range(steps):
                sa, sb = pa + (pb - pa) * s / steps, pa + (pb - pa) * (s + 1) / steps
                rise = 0.18 * math.sin(math.pi * ((sa + sb) / 2 - pa) / (pb - pa))
                g.box(sa, y0 + 0.07, base + 0.07, sb, y0 + 0.13, H - 0.18 + rise, "metal")
            g.cylinder((pa + pb) / 2, y0 + 0.05, base + 0.62, 0.15, 0.04, "gold", segments=18, axis="Y")
            g.cylinder((pa + pb) / 2, y0 + 0.03, base + 0.62, 0.09, 0.04, "metal", segments=14, axis="Y")
    for px in pillars:                                                               # piliers et lanternes
        g.box(px, y0 - 0.06, 0.0, px + 0.4, y1 + 0.06, H + 0.2, "wall")
        g.box(px - 0.04, y0 - 0.1, H + 0.2, px + 0.44, y1 + 0.1, H + 0.3, "cap")
        g.box(px + 0.1, y0 + 0.0, H + 0.3, px + 0.3, y0 + 0.2, H + 0.62, "metal")
        g.box(px + 0.13, y0 + 0.03, H + 0.34, px + 0.27, y0 + 0.17, H + 0.56, "light")
    g.box(gate0, y1 + 0.24, 0.0, 0.4, y1 + 0.5, 0.04, "metal")                     # rails derrière le mur
    g.box(ped0, y1 + 0.24, 0.0, HW - 0.5, y1 + 0.5, 0.04, "metal")
    for wx in (-HW, HW - 0.2):                                                       # murs latéraux et du fond
        g.box(wx, LOT_FRONT, 0.0, wx + 0.2, LOT_BACK, 2.0, "wall")
        g.box(wx - 0.02, LOT_FRONT, 2.0, wx + 0.22, LOT_BACK, 2.06, "cap")
    g.box(-HW, LOT_BACK - 0.2, 0.0, HW, LOT_BACK, 2.0, "wall")
    g.box(-HW, LOT_BACK - 0.22, 2.0, HW, LOT_BACK + 0.02, 2.06, "cap")
    for x in (-2.6, -1.0, 1.4, 6.2):                                                 # massifs le long de la clôture
        commun.shrub(g, x, LOT_FRONT - 0.35, 0.0, 0.34, 0.75, flowers=True)
    palm(g, 7.0, -8.9, 5.5)
    palm(g, -6.6, 8.2, 6.0)
    # Portail et portillon : noirs, cintrés, médaillon doré ; ils glissent derrière le mur quand quelqu'un passe.
    for name, a, bb, dx, radius in (("portail", gate0, gate1, (gate1 - gate0) + 0.3, 2.4), ("portillon", ped0, ped1, (ped1 - ped0) + 0.3, 2.0)):
        v = p.get(name, "decor", 0)
        gy0, gy1 = y1 + 0.26, y1 + 0.34
        steps = 12
        for s in range(steps):
            sa, sb = a + (bb - a) * s / steps, a + (bb - a) * (s + 1) / steps
            rise = 0.22 * math.sin(math.pi * ((sa + sb) / 2 - a) / (bb - a))
            v.box(sa, gy0, 0.06, sb, gy1, H + rise, "metal")
        v.cylinder((a + bb) / 2, gy0 - 0.02, 1.2, 0.15, 0.04, "gold", segments=18, axis="Y")
        for x in (a + 0.25, bb - 0.25):
            v.cylinder(x, (gy0 + gy1) / 2, 0.0, 0.05, 0.07, "metal", segments=10)
        p.gate(name, dx, (a + bb) / 2, LOT_FRONT, W, D, radius=radius)


def railing(p):
    """Garde-corps de la trémie de l'escalier, à l'étage (le long du palier et du salon familial)."""
    g = p.get("garde_corps", "interior", 1, {"x": 9, "z": 6, "h": False, "level": 1})
    base = LEVEL
    x = X(9) + 0.05
    g.box(x - 0.03, Y(9), base + 0.95, x + 0.03, Y(5), base + 1.0, "wood")
    for k in range(17):
        y = Y(9) + 0.1 + k * 0.23
        g.box(x - 0.015, y, base, x + 0.015, y + 0.03, base + 0.95, "metal")
    g.box(X(9), Y(9) - 0.03, base + 0.95, X(10), Y(9) + 0.03, base + 1.0, "wood")
    for k in range(4):
        xx = X(9) + 0.12 + k * 0.24
        g.box(xx, Y(9) - 0.015, base, xx + 0.03, Y(9) + 0.015, base + 0.95, "metal")


def main():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    coll = bpy.data.collections.get("villa_jaune") or bpy.data.collections.new("villa_jaune")
    if coll.name not in bpy.context.scene.collection.children:
        bpy.context.scene.collection.children.link(coll)
    parts = Parts(coll)
    facades(parts)
    loggia(parts)
    roof(parts)
    lot(parts)
    railing(parts)
    # Cloisons d'après le plan, sans les murs de la loggia (modélisés en façade ci-dessus).
    skip = lambda w: (w["h"] and w["z"] == 11 and w["x"] >= 10) or (not w["h"] and w["x"] == 10 and w["z"] >= 11)
    walls = commun.interior(parts, "villa_jaune", (1, 14, 4, 13), LEVEL, skip=skip)
    manifest = commun.export_parts(parts, "villa_jaune", LEVEL)
    print(f"[maison] villa jaune : {len(manifest)} morceaux exportés ({walls} cloisons)")
    if "--" in sys.argv:
        commun.preview(sys.argv[sys.argv.index("--") + 1], "jaune",
                       [("face", Vector((0.0, -30.0, 6.0)), Vector((0.0, -3.0, 4.0))),
                        ("trois_quarts", Vector((18.0, -22.0, 10.0)), Vector((0.0, 0.0, 3.5))),
                        ("arriere", Vector((-14.0, 26.0, 9.0)), Vector((0.0, 2.0, 3.5)))])


if __name__ == "__main__":
    main()
