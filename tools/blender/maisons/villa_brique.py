"""Maison n°6 : grande villa néoclassique R+1 en brique (dossier de photos du joueur), sur la parcelle du Manoir des
Lilas (16 m × 20 m ; plan : tools/houses/villa_brique_plan.py).

À exécuter dans Blender (ou : blender -b --python villa_brique.py -- <dossier des aperçus>).
Ce qui vient des photos : parement de brique rouge-brun (joints clairs), pilastres, bandeaux, corniches et
encadrements blanc crème ; grandes fenêtres à petits carreaux ; portique en avant à droite sur grandes colonnes rondes
blanches (deux niveaux), balcon couvert à garde-corps noir, plafonds en lames de bois, fronton triangulaire ; toit à
quatre pans en tuiles rouges ; climatiseurs sur le côté gauche ; grande cour en pavés autobloquants, massif fleuri
devant le portique, jardin engazonné derrière ; clôture en brique à chaperons blancs, grilles noires, portail et
portillon coulissants.
Les ouvertures (portes, fenêtres) sont lues dans le plan du jeu (data/houses/villa_brique.json).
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
    "wall": "#A4553F", "mortar": "#C9A58E", "trim": "#F4EEE2", "glass": "#A7C8D6", "frame": "#F7F3EA", "metal": "#1C1C1F",
    "wood": "#9A6A3F", "door": "#3A2A22", "tile": "#B9473A", "tile_dark": "#9C3A2F", "paving": "#C7B9A5", "paving_dark": "#B3A48F",
    "concrete": "#C9C1B4", "light": "#FFF1C9", "ac": "#ECECE8", "plinth": "#8F8579",
})
# Murs en brique (le mortier est modélisé), toit en tuiles de terre cuite : matière détaillée par le moteur.
commun.GROUND.update({"wall": "MUR_brique", "tile": "TOIT_tuiles", "tile_dark": "TOIT_tuiles"})

LEVEL = 3.3
W, D = 16, 20
HW, HD = W / 2, D / 2
T = 0.28                      # épaisseur des murs extérieurs (centrés sur la ligne du plan)
X = lambda x: x - HW
Y = lambda z: HD - z
LOT_FRONT, LOT_BACK = -HD, HD

with open(os.path.join(commun.ROOT, "data", "houses", "villa_brique.json"), encoding="utf-8") as f:
    PLAN = json.load(f)
OPEN = {(w["x"], w["z"], w["h"], w.get("l", 0)): w["open"] for w in PLAN["walls"] if w.get("open")}

# Façades : (nom, côté, horizontale ?, ligne, début, fin (cases), sens du dehors (+1 : vers les cases croissantes))
FACADES = [
    ("facade", "front", True, 13, 1, 15, +1),
    ("arriere", "back", True, 3, 1, 15, -1),
    ("gauche", "left", False, 1, 3, 13, -1),
    ("droite", "right", False, 15, 3, 13, +1),
]


class Wall:
    """Repère d'un pan de mur : u le long du mur (m, Blender), t à travers (positif vers le dehors), z vertical."""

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


def window(b, wl, u0, u1, z0, z1):
    """Grande fenêtre à petits carreaux (3 × 3), châssis blanc, encadrement mouluré, linteau et appui blancs."""
    wl.box(b, u0, u1, -0.04, -0.01, z0, z1, "glass")
    t = 0.05
    for k in range(4):
        u = u0 + (u1 - u0) * k / 3
        wl.box(b, max(u0, u - t / 2), min(u1, u + t / 2), -0.01, 0.03, z0, z1, "frame")
    for k in range(4):
        z = z0 + (z1 - z0) * k / 3
        wl.box(b, u0, u1, -0.01, 0.03, max(z0, z - t / 2), min(z1, z + t / 2), "frame")
    s = T / 2
    wl.box(b, u0 - 0.14, u0, s - 0.02, s + 0.06, z0 - 0.02, z1 + 0.14, "trim")
    wl.box(b, u1, u1 + 0.14, s - 0.02, s + 0.06, z0 - 0.02, z1 + 0.14, "trim")
    wl.box(b, u0 - 0.2, u1 + 0.2, s - 0.02, s + 0.1, z1 + 0.14, z1 + 0.3, "trim")    # linteau
    wl.box(b, u0 - 0.2, u1 + 0.2, s - 0.02, s + 0.12, z0 - 0.1, z0, "trim")          # appui


def door_frame(b, wl, u0, u1, z0, z1):
    s = T / 2
    wl.box(b, u0 - 0.14, u0, s - 0.02, s + 0.06, z0, z1 + 0.14, "trim")
    wl.box(b, u1, u1 + 0.14, s - 0.02, s + 0.06, z0, z1 + 0.14, "trim")
    wl.box(b, u0 - 0.2, u1 + 0.2, s - 0.02, s + 0.1, z1 + 0.14, z1 + 0.32, "trim")
    for side in (-1, 1):
        a = u0 if side < 0 else u1 - 0.05
        wl.box(b, a, a + 0.05, -s, s, z0, z1, "wood")


def brick_joints(b, wl, u_a, u_b, z0, z1):
    """Joints clairs du parement de brique (rangs de 0,2 m), en très léger relief."""
    s = T / 2
    z = z0 + 0.2
    while z < z1 - 0.05:
        wl.box(b, u_a, u_b, s, s + 0.006, z, z + 0.014, "mortar")
        z += 0.2


def facades(p):
    for name, side, horizontal, line, a, b_, out in FACADES:
        wl = Wall(horizontal, line, out)
        mid = (a + b_) // 2
        for lv in (0, 1):
            edge = {"x": mid, "z": line, "h": True} if horizontal else {"x": line, "z": mid, "h": False}
            b = p.get(f"{name}_{lv}", side, lv, {**edge, "level": lv})
            base = lv * LEVEL
            holes = []
            spans = []
            for i in range(a, b_):
                kind = OPEN.get((i, line, True, lv) if horizontal else (line, i, False, lv))
                if not kind:
                    continue
                u0, u1 = wl.cell(i)
                if kind == "door":
                    du0, du1, dz0, dz1 = u0 + 0.06, u1 - 0.06, base, base + 2.4
                    door_frame(b, wl, du0, du1, dz0, dz1)
                else:
                    du0, du1, dz0, dz1 = u0 + 0.14, u1 - 0.14, base + 0.8, base + 2.5
                    window(b, wl, du0, du1, dz0, dz1)
                spans.append((du0 - 0.2, du1 + 0.2))
                ta, tb = sorted((wl.c - wl.o * 0.45, wl.c + wl.o * 0.45))
                holes.append((du0, ta, dz0, du1, tb, dz1) if horizontal else (ta, du0, dz0, tb, du1, dz1))
            u_a, u_b = (X(a), X(b_)) if horizontal else tuple(sorted((Y(a), Y(b_))))
            u_a, u_b = u_a - T / 2, u_b + T / 2
            ta, tb = sorted((wl.c - T / 2, wl.c + T / 2))
            box = (u_a, ta, base, u_b, tb, base + LEVEL) if horizontal else (ta, u_a, base, tb, u_b, base + LEVEL)
            wall_piece(b, box, holes)
            brick_joints(b, wl, u_a, u_b, base + (0.5 if lv == 0 else 0.2), base + LEVEL - (0.25 if lv == 0 else 0.45))
            # Pilastres blancs aux angles et entre les fenêtres (là où le mur est plein).
            for k in range(5):
                u = u_a + 0.1 + (u_b - u_a - 0.6) * k / 4
                if any(s0 - 0.1 < u + 0.4 and u < s1 + 0.1 for s0, s1 in spans):
                    continue
                wl.box(b, u, u + 0.4, T / 2, T / 2 + 0.09, base, base + LEVEL, "trim")
            if lv == 0:
                wl.box(b, u_a, u_b, T / 2, T / 2 + 0.05, 0.0, 0.5, "trim")               # soubassement
                wl.box(b, u_a, u_b, T / 2, T / 2 + 0.12, LEVEL - 0.22, LEVEL, "trim")    # bandeau d'étage
            else:
                wl.box(b, u_a, u_b, T / 2, T / 2 + 0.2, 2 * LEVEL - 0.42, 2 * LEVEL, "trim")  # corniche
    # Climatiseurs (côté gauche) : deux unités au sol.
    g = p.items["gauche_0"][0]
    for y in (Y(5), Y(9)):
        g.box(X(1) - T / 2 - 0.4, y - 0.42, 0.1, X(1) - T / 2 - 0.05, y + 0.42, 0.7, "ac")
        g.box(X(1) - T / 2 - 0.42, y - 0.1, 0.22, X(1) - T / 2 - 0.4, y + 0.32, 0.6, "metal")  # grille du ventilateur


def tile_rows(r, quad, rows, color):
    """Rangs de tuiles sur un pan (quatre coins : égout gauche, égout droit, faîte droit, faîte gauche)."""
    a, b_, c, d = (Vector(v) for v in quad)
    for k in range(1, rows):
        f = k / rows
        p0, p1 = a.lerp(d, f), b_.lerp(c, f)
        mid, length = (p0 + p1) / 2, (p1 - p0).length
        if length < 0.05:
            continue
        direction = (p1 - p0).normalized()
        yaw = math.atan2(direction.y, direction.x)
        r.oriented_box(Matrix.Translation(mid + Vector((0, 0, 0.035))) @ Matrix.Rotation(yaw, 4, "Z")
                       @ Matrix.Diagonal((length, 0.06, 0.04, 1.0)), color)


def roof(p):
    """Toit à quatre pans en tuiles rouges, faîtage le long de la façade ; corniche et sous-face blanches ; petit toit
    à deux pans sur le portique, terminé par le fronton."""
    r = p.get("toit", "roof", 1)
    top = 2 * LEVEL
    over = 0.6
    xa, xb = X(1) - T / 2 - over, X(15) + T / 2 + over
    ya, yb = Y(13) - T / 2 - over, Y(3) + T / 2 + over
    half = (yb - ya) / 2
    rate = 0.5
    eave = top - over * rate
    ridge = eave + half * rate
    yc = (ya + yb) / 2
    corners = [(xa, ya, eave), (xb, ya, eave), (xb, yb, eave), (xa, yb, eave)]
    r1, r2 = (xa + half, yc, ridge), (xb - half, yc, ridge)
    bm = bmesh.new()
    v = [bm.verts.new(c) for c in corners] + [bm.verts.new(r1), bm.verts.new(r2)]
    for face in ((v[0], v[1], v[5], v[4]), (v[2], v[3], v[4], v[5]), (v[3], v[0], v[4]), (v[1], v[2], v[5]), (v[3], v[2], v[1], v[0])):
        bm.faces.new(face)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    r._merge(bm, "tile")
    tile_rows(r, (corners[0], corners[1], r2, r1), 9, "tile_dark")           # pan avant
    tile_rows(r, (corners[2], corners[3], r1, r2), 9, "tile_dark")           # pan arrière
    tile_rows(r, (corners[3], corners[0], r1, r1), 9, "tile_dark")           # croupe gauche
    tile_rows(r, (corners[1], corners[2], r2, r2), 9, "tile_dark")           # croupe droite
    r.box(r1[0], yc - 0.1, ridge - 0.02, r2[0], yc + 0.1, ridge + 0.1, "tile_dark")   # faîtage
    # Sous-face et rive blanches.
    r.box(xa, ya, eave - 0.18, xb, yb, eave, "trim")
    # Portique : petit toit à deux pans (faîtage vers la rue), fronton blanc sur la façade du portique.
    px0, px1 = X(9) - 0.15, X(15) + 0.15
    py0, py1 = Y(16) - 0.25, Y(13)
    pc = (px0 + px1) / 2
    ph = (px1 - px0) / 2
    pz = top + 0.35
    pr = pz + ph * 0.45
    for s in (-1, 1):
        angle = math.atan(0.45)
        rot = Matrix.Rotation(s * angle, 4, "Y")
        slope = math.hypot(ph, pr - pz)
        center = Vector((pc + s * ph / 2, (py0 + py1) / 2, (pz + pr) / 2))
        r.oriented_box(Matrix.Translation(center) @ rot @ Matrix.Diagonal((slope + 0.1, py1 - py0, 0.06, 1.0)), "tile")
    fy = py0 + 0.25
    bm = bmesh.new()
    pts = [(px0, pz), (px1, pz), (pc, pr - 0.04)]
    a = [bm.verts.new((x, fy - 0.3, z)) for x, z in pts]
    c = [bm.verts.new((x, fy, z)) for x, z in pts]
    bm.faces.new(a)
    bm.faces.new(list(reversed(c)))
    for i in range(3):
        j = (i + 1) % 3
        bm.faces.new((a[i], a[j], c[j], c[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    r._merge(bm, "trim")
    for s in (-1, 1):                                                       # corniches rampantes du fronton
        angle = math.atan2(pr - pz, ph)
        rot = Matrix.Rotation(s * angle, 4, "Y")
        center = Vector((pc + s * ph / 2, fy - 0.38, (pz + pr) / 2 + 0.06))
        r.oriented_box(Matrix.Translation(center) @ rot @ Matrix.Diagonal((math.hypot(ph, pr - pz) + 0.2, 0.2, 0.16, 1.0)), "trim")
    r.box(px0 - 0.1, fy - 0.45, pz - 0.05, px1 + 0.1, fy - 0.2, pz + 0.1, "trim")
    r.box(px0, py0, top - 0.05, px1, py1, pz, "trim")                       # entablement du portique


def portico(p):
    """Portique : grandes colonnes rondes blanches sur deux niveaux, balcon couvert (dalle, plafond en lames de bois,
    garde-corps noir), marches du porche."""
    x0, x1 = X(9), X(15)
    yh, yf = Y(13), Y(16)              # contre la maison, devant (rue)
    cols = [x0 + 0.35, x0 + 2.1, x1 - 2.1, x1 - 0.35]
    ycol = yf + 0.35
    side_cols = [(x0 + 0.35, (yh + yf) / 2), (x1 - 0.35, (yh + yf) / 2)]
    for lv in (0, 1):
        g = p.get(f"portique_{lv}", "front", lv, {"x": 12, "z": 16, "h": True, "level": lv})
        base = lv * LEVEL
        top = base + (LEVEL - 0.35 if lv == 0 else LEVEL)
        for cx, cy in [(c, ycol) for c in cols] + side_cols:
            g.box(cx - 0.28, cy - 0.28, base, cx + 0.28, cy + 0.28, base + 0.22, "trim")             # base
            g.cylinder(cx, cy, base + 0.22, 0.21, top - base - 0.5, "trim", segments=20, radius_top=0.18)
            g.box(cx - 0.27, cy - 0.27, top - 0.28, cx + 0.27, cy + 0.27, top, "trim")             # chapiteau
        if lv == 0:
            g.box(x0, yf, LEVEL - 0.35, x1, yh, LEVEL, "trim")                                        # dalle
            g.box(x0 + 0.1, yf + 0.1, LEVEL - 0.37, x1 - 0.1, yh, LEVEL - 0.35, "wood")             # plafond bois
            for k in range(int((x1 - x0) / 0.15)):
                x = x0 + 0.12 + k * 0.15
                g.box(x, yf + 0.1, LEVEL - 0.385, x + 0.012, yh, LEVEL - 0.37, "door")
            for lx in (x0 + 1.5, x1 - 1.5):
                g.box(lx - 0.08, (yh + yf) / 2 - 0.08, LEVEL - 0.4, lx + 0.08, (yh + yf) / 2 + 0.08, LEVEL - 0.37, "light")
            g.box(x0 - 0.2, yf - 0.6, 0.0, x1 + 0.2, yh, 0.12, "trim")                               # marches
            g.box(x0 - 0.1, yf - 0.3, 0.12, x1 + 0.1, yh, 0.24, "trim")
        else:
            g.box(x0 + 0.1, yf + 0.1, 2 * LEVEL - 0.05, x1 - 0.1, yh, 2 * LEVEL, "wood")              # plafond bois
            for k in range(int((x1 - x0) / 0.15)):
                x = x0 + 0.12 + k * 0.15
                g.box(x, yf + 0.1, 2 * LEVEL - 0.065, x + 0.012, yh, 2 * LEVEL - 0.05, "door")
            # Garde-corps noir : devant et sur les côtés, entre les colonnes.
            runs = [((cols[i] + 0.22, ycol), (cols[i + 1] - 0.22, ycol)) for i in range(3)]
            runs += [((x0 + 0.35, ycol + 0.22), (x0 + 0.35, yh - 0.05)), ((x1 - 0.35, ycol + 0.22), (x1 - 0.35, yh - 0.05))]
            for (ax, ay), (bx, by) in runs:
                horizontal = abs(by - ay) < 1e-6
                length = abs(bx - ax) if horizontal else abs(by - ay)
                n = int(length / 0.12)
                for k in range(n + 1):
                    t = k / max(1, n)
                    x, y = ax + (bx - ax) * t, ay + (by - ay) * t
                    g.box(x - 0.012, y - 0.012, base + 0.1, x + 0.012, y + 0.012, base + 1.0, "metal")
                for z in (base + 0.08, base + 0.98):
                    g.box(min(ax, bx) - 0.02, min(ay, by) - 0.02, z, max(ax, bx) + 0.02, max(ay, by) + 0.02, z + 0.05, "metal")
                for k in range(int(length / 0.5)):                                                 # volutes
                    t = (k + 0.5) / max(1, int(length / 0.5))
                    x, y = ax + (bx - ax) * t, ay + (by - ay) * t
                    g.cylinder(x, y, base + 0.75, 0.09, 0.024, "metal", segments=12, axis="Y" if horizontal else "Z")


def lot(p):
    """Cour en pavés autobloquants, massif fleuri devant le portique, jardin engazonné derrière, clôture en brique à
    chaperons blancs et grilles noires, portail et portillon coulissants."""
    g = p.get("jardin", "decor", 0)
    # Pavés autobloquants : fond, puis motif en chevrons (petits pavés plus foncés).
    g.box(-HW, LOT_FRONT, 0.0, HW, Y(13) - T / 2, 0.03, "paving")
    g.box(-HW, Y(13) - T / 2, 0.0, X(1) - T / 2, Y(3) + T / 2, 0.03, "paving")
    g.box(X(15) + T / 2, Y(13) - T / 2, 0.0, HW, Y(3) + T / 2, 0.03, "paving")
    y = LOT_FRONT + 0.15
    row = 0
    while y < Y(13) - 0.4:
        x = -HW + 0.1 + (0.2 if row % 2 else 0.0)
        while x < HW - 0.3:
            if not (X(9) - 0.3 < x < X(15) + 0.3 and y > Y(16) - 0.7):
                g.box(x, y, 0.03, x + 0.2, y + 0.1, 0.034, "paving_dark")
            x += 0.4
        y += 0.2
        row += 1
    # Massif fleuri devant le portique, gazon du jardin de derrière.
    commun.flower_bed(g, X(9) - 0.1, Y(16) - 1.6, X(12) - 0.6, Y(16) - 0.75, seed=61)
    commun.flower_bed(g, X(12) + 0.6, Y(16) - 1.6, X(15) + 0.1, Y(16) - 0.75, seed=62)
    commun.lawn(g, -HW + 0.3, Y(3) + T / 2 + 0.3, HW - 0.3, LOT_BACK - 0.3, seed=63)
    # Clôture : murets de brique, chaperons blancs, grilles noires ; piliers ; murs latéraux et du fond.
    H, base = 2.2, 0.9
    gate0, gate1 = -7.6, -3.6          # portail (voitures)
    ped0, ped1 = 2.1, 3.9              # portillon (vers le portique)
    pillars = [-HW, gate1, ped0 - 0.4, ped1, HW - 0.4]
    spans = [(gate1 + 0.4, ped0 - 0.4), (ped1 + 0.4, HW - 0.4)]
    y0, y1 = LOT_FRONT, LOT_FRONT + 0.25
    for a0, a1 in spans:
        g.box(a0, y0, 0.0, a1, y1, base, "wall")
        g.box(a0 - 0.02, y0 - 0.04, base, a1 + 0.02, y1 + 0.04, base + 0.08, "trim")
        k = 0
        while a0 + 0.08 + k * 0.13 < a1 - 0.04:
            x = a0 + 0.08 + k * 0.13
            g.box(x, y0 + 0.1, base + 0.08, x + 0.025, y0 + 0.14, H - 0.05, "metal")
            k += 1
        g.box(a0, y0 + 0.09, H - 0.08, a1, y0 + 0.15, H - 0.02, "metal")
        g.box(a0, y0 + 0.09, base + 0.5, a1, y0 + 0.15, base + 0.54, "metal")
    for px in pillars:
        g.box(px, y0 - 0.06, 0.0, px + 0.4, y1 + 0.06, H + 0.25, "wall")
        g.box(px - 0.04, y0 - 0.1, H + 0.25, px + 0.44, y1 + 0.1, H + 0.36, "trim")
        g.box(px + 0.12, y0 - 0.12, 1.7, px + 0.28, y0 - 0.06, 1.95, "light")
    g.box(gate0, y1 + 0.24, 0.0, ped0 - 0.4, y1 + 0.5, 0.04, "metal")
    g.box(ped0, y1 + 0.24, 0.0, HW - 0.5, y1 + 0.5, 0.04, "metal")
    for wx in (-HW, HW - 0.25):
        g.box(wx, LOT_FRONT, 0.0, wx + 0.25, LOT_BACK, 2.2, "wall")
        g.box(wx - 0.02, LOT_FRONT, 2.2, wx + 0.27, LOT_BACK, 2.28, "trim")
    g.box(-HW, LOT_BACK - 0.25, 0.0, HW, LOT_BACK, 2.2, "wall")
    g.box(-HW, LOT_BACK - 0.27, 2.2, HW, LOT_BACK + 0.02, 2.28, "trim")
    # Portail et portillon : grilles noires à barreaux et volutes ; ils glissent derrière la clôture.
    for name, a, bb, dx, radius in (("portail", gate0, gate1, (gate1 - gate0) + 0.3, 2.4), ("portillon", ped0, ped1, (ped1 - ped0) + 0.3, 2.0)):
        v = p.get(name, "decor", 0)
        gy0, gy1 = y1 + 0.27, y1 + 0.33
        for z in (0.1, 1.0, H - 0.1):
            v.box(a, gy0, z, bb, gy1, z + 0.06, "metal")
        k = 0
        while a + 0.05 + k * 0.11 < bb - 0.03:
            x = a + 0.05 + k * 0.11
            v.box(x, gy0 + 0.01, 0.1, x + 0.025, gy1 - 0.01, H, "metal")
            k += 1
        for k in range(int((bb - a) / 0.5)):
            v.cylinder(a + 0.25 + k * 0.5, (gy0 + gy1) / 2, 1.5, 0.12, 0.03, "metal", segments=14, axis="Y")
        for x in (a + 0.25, bb - 0.25):
            v.cylinder(x, (gy0 + gy1) / 2, 0.0, 0.05, 0.08, "metal", segments=10)
        p.gate(name, dx, (a + bb) / 2, LOT_FRONT, W, D, radius=radius)


def railing(p):
    """Garde-corps de la trémie de l'escalier, à l'étage (noir à main courante en bois, comme sur la photo)."""
    g = p.get("garde_corps", "interior", 1, {"x": 8, "z": 6, "h": False, "level": 1})
    base = LEVEL
    for x in (X(7) - 0.04, X(8) + 0.04):
        g.box(x - 0.03, Y(8), base + 0.95, x + 0.03, Y(4), base + 1.0, "wood")
        for k in range(18):
            y = Y(8) + 0.1 + k * 0.22
            g.box(x - 0.012, y, base, x + 0.012, y + 0.025, base + 0.95, "metal")
    g.box(X(7), Y(8) - 0.03, base + 0.95, X(8), Y(8) + 0.03, base + 1.0, "wood")


def main():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    coll = bpy.data.collections.get("villa_brique") or bpy.data.collections.new("villa_brique")
    if coll.name not in bpy.context.scene.collection.children:
        bpy.context.scene.collection.children.link(coll)
    parts = Parts(coll)
    facades(parts)
    portico(parts)
    roof(parts)
    lot(parts)
    railing(parts)
    walls = commun.interior(parts, "villa_brique", (1, 15, 3, 13), LEVEL)
    manifest = commun.export_parts(parts, "villa_brique", LEVEL)
    print(f"[maison] villa brique : {len(manifest)} morceaux exportés ({walls} cloisons)")
    if "--" in sys.argv:
        commun.preview(sys.argv[sys.argv.index("--") + 1], "brique",
                       [("face", Vector((0.0, -32.0, 6.5)), Vector((0.0, -3.0, 4.0))),
                        ("trois_quarts", Vector((-17.0, -23.0, 11.0)), Vector((0.0, 0.0, 3.5))),
                        ("arriere", Vector((14.0, 26.0, 10.0)), Vector((0.0, 2.0, 3.5)))])


if __name__ == "__main__":
    main()
