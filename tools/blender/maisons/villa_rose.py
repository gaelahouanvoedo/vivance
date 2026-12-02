"""Maison n°8 : villa rose saumon de plain-pied, terrasse à arcades et piscine (dossier de photos du joueur), sur la
parcelle de la Villa Pivoine (16 m × 20 m ; plan : tools/houses/villa_rose_plan.py).

À exécuter dans Blender (ou : blender -b --python villa_rose.py -- <dossier des aperçus>).
Ce qui vient des photos : enduit rose saumon, soubassement plus foncé, acrotère à chaperon clair ; fenêtres à grilles
noires ; toit plat avec chauffe-eau solaire (panneau et réservoir) ; terrasse couverte à trois grandes arcades sur
piliers, cuisine d'été et table ; piscine turquoise, plage beige, muret carrelé arrondi blanc et bleu ; cour en dalles de
pierre, plantes en pots le long des murs ; petit local rose à toit de tuiles rouges au fond ; mur plein et portail noir.
Les ouvertures (portes, fenêtres) sont lues dans le plan du jeu (data/houses/villa_rose.json).
"""
import json
import math
import os
import random
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import commun  # noqa: E402
from commun import Parts, wall_piece  # noqa: E402

commun.PALETTE.update({
    "wall": "#E59A7E", "plinth": "#C77C62", "trim": "#F1D9C8", "glass": "#9FC2CE", "frame": "#3A2F2C", "metal": "#1C1C1F",
    "wood": "#7A4E35", "stone": "#D9C6A8", "stone_dark": "#BFA884", "beach": "#E6D5B8", "water": "#38BCD6",
    "water_deep": "#2898BC", "tile_white": "#F2F2EE", "tile_blue": "#2F6FB5", "tile": "#B9473A", "tile_dark": "#9C3A2F",
    "panel": "#1F2E4A", "tank": "#EDEDEA", "pot": "#B5693F", "plant": "#5E9A4E", "light": "#FFF1C9",
})

LEVEL = 3.0
W, D = 16, 20
HW, HD = W / 2, D / 2
T = 0.25
PARAPET = 0.55
X = lambda x: x - HW
Y = lambda z: HD - z
LOT_FRONT, LOT_BACK = -HD, HD

with open(os.path.join(commun.ROOT, "data", "houses", "villa_rose.json"), encoding="utf-8") as f:
    PLAN = json.load(f)
OPEN = {(w["x"], w["z"], w["h"], w.get("l", 0)): w["open"] for w in PLAN["walls"] if w.get("open")}

FACADES = [
    ("facade", "front", True, 12, 1, 15, +1),
    ("arriere", "back", True, 3, 1, 15, -1),
    ("gauche", "left", False, 1, 3, 12, -1),
    ("droite", "right", False, 15, 3, 12, +1),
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


def window(b, wl, u0, u1, z0, z1):
    """Fenêtre : vitrage, cadre sombre, grille noire à carreaux devant (comme sur les photos), appui clair."""
    wl.box(b, u0, u1, -0.03, 0.0, z0, z1, "glass")
    for a in ((u0, u0 + 0.05), (u1 - 0.05, u1)):
        wl.box(b, a[0], a[1], 0.0, 0.04, z0, z1, "frame")
    for zz in ((z0, z0 + 0.05), (z1 - 0.05, z1)):
        wl.box(b, u0, u1, 0.0, 0.04, zz[0], zz[1], "frame")
    s = T / 2
    n = max(2, round((u1 - u0) / 0.16))
    for k in range(n + 1):
        u = u0 + (u1 - u0) * k / n
        wl.box(b, u - 0.012, u + 0.012, s + 0.02, s + 0.045, z0, z1, "metal")
    m = max(2, round((z1 - z0) / 0.16))
    for k in range(m + 1):
        z = z0 + (z1 - z0) * k / m
        wl.box(b, u0, u1, s + 0.02, s + 0.045, z - 0.012, z + 0.012, "metal")
    wl.box(b, u0 - 0.06, u1 + 0.06, s - 0.02, s + 0.08, z0 - 0.07, z0, "trim")


def facades(p):
    for name, side, horizontal, line, a, b_, out in FACADES:
        wl = Wall(horizontal, line, out)
        mid = (a + b_) // 2
        edge = {"x": mid, "z": line, "h": True} if horizontal else {"x": line, "z": mid, "h": False}
        b = p.get(name, side, 0, {**edge, "level": 0})
        holes = []
        for i in range(a, b_):
            kind = OPEN.get((i, line, True, 0) if horizontal else (line, i, False, 0))
            if not kind:
                continue
            u0, u1 = wl.cell(i)
            if kind == "door":
                du0, du1, dz0, dz1 = u0 + 0.08, u1 - 0.08, 0.0, 2.2
                for s_ in (-1, 1):
                    aa = du0 if s_ < 0 else du1 - 0.05
                    wl.box(b, aa, aa + 0.05, -T / 2, T / 2 + 0.03, dz0, dz1, "wood")
                wl.box(b, du0 - 0.05, du1 + 0.05, -T / 2, T / 2 + 0.03, dz1 - 0.05, dz1 + 0.05, "wood")
            else:
                du0, du1, dz0, dz1 = u0 + 0.14, u1 - 0.14, 0.9, 2.2
                window(b, wl, du0, du1, dz0, dz1)
            ta, tb = sorted((wl.c - wl.o * 0.4, wl.c + wl.o * 0.4))
            holes.append((du0, ta, dz0, du1, tb, dz1) if horizontal else (ta, du0, dz0, tb, du1, dz1))
        u_a, u_b = (X(a), X(b_)) if horizontal else tuple(sorted((Y(a), Y(b_))))
        u_a, u_b = u_a - T / 2, u_b + T / 2
        ta, tb = sorted((wl.c - T / 2, wl.c + T / 2))
        box = (u_a, ta, 0.0, u_b, tb, LEVEL) if horizontal else (ta, u_a, 0.0, tb, u_b, LEVEL)
        wall_piece(b, box, holes)
        wl.box(b, u_a, u_b, T / 2, T / 2 + 0.03, 0.0, 0.4, "plinth")
    # Applique ronde (hublot lumineux) à côté de la porte d'entrée, sous la terrasse.
    f0 = p.items["facade"][0]
    f0.cylinder(X(8) + 0.4, Y(12) - T / 2 - 0.03, 2.3, 0.16, 0.05, "light", segments=20, axis="Y")


def arch_spandrel(b, u0, u1, y0, y1, z_spring, z_top, color, along_x=True):
    r = (u1 - u0) / 2
    c = (u0 + u1) / 2
    n = 44
    for k in range(n):
        a, bb = u0 + (u1 - u0) * k / n, u0 + (u1 - u0) * (k + 1) / n
        m = (a + bb) / 2
        h = math.sqrt(max(0.0, r * r - (m - c) ** 2))
        if along_x:
            b.box(a, y0, z_spring + h, bb, y1, z_top, color)
        else:
            b.box(y0, a, z_spring + h, y1, bb, z_top, color)


def terrace(p):
    """Terrasse couverte : trois grandes arcades sur la façade, une sur chaque côté ; dalle, acrotère, spots."""
    g = p.get("terrasse", "front", 0, {"x": 5, "z": 15, "h": True, "level": 0})
    x0, x1 = X(1), X(10)
    yh, yf = Y(12), Y(15)
    top = LEVEL
    pil = 0.45
    spring = 1.5
    # Piliers aux quatre coins et entre les arcades de façade.
    cols = [x0, x0 + (x1 - x0) / 3, x0 + 2 * (x1 - x0) / 3, x1]
    for c in cols:
        g.box(c - pil / 2, yf, 0.0, c + pil / 2, yf + pil, top, "wall")
        g.box(c - pil / 2 - 0.03, yf - 0.03, 0.0, c + pil / 2 + 0.03, yf + pil + 0.03, 0.35, "plinth")
    for c in (x0, x1):
        g.box(c - pil / 2, yh - pil, 0.0, c + pil / 2, yh, top, "wall")
    # Arcades de façade (mur au-dessus des arcs jusqu'au toit).
    for ca, cb in zip(cols, cols[1:]):
        arch_spandrel(g, ca + pil / 2, cb - pil / 2, yf, yf + pil, spring, top, "wall")
    # Arcades des côtés.
    for c in (x0, x1):
        arch_spandrel(g, yf + pil, yh - pil, c - pil / 2, c + pil / 2, spring + 0.1, top, "wall", along_x=False)
    # Dalle de la terrasse au niveau du toit, plafond clair, acrotère et chaperon.
    g.box(x0 - pil / 2, yf, top - 0.25, x1 + pil / 2, yh, top, "trim")
    g.box(x0 - pil / 2, yf, top, x1 + pil / 2, yf + 0.2, top + PARAPET, "wall")
    g.box(x0 - pil / 2, yf, top, x0 - pil / 2 + 0.2, yh, top + PARAPET, "wall")
    g.box(x1 + pil / 2 - 0.2, yf, top, x1 + pil / 2, yh, top + PARAPET, "wall")
    g.box(x0 - pil / 2 - 0.03, yf - 0.03, top + PARAPET, x1 + pil / 2 + 0.03, yf + 0.23, top + PARAPET + 0.05, "trim")
    for x in (X(3), X(6), X(9)):
        g.box(x - 0.08, (yf + yh) / 2 - 0.08, top - 0.27, x + 0.08, (yf + yh) / 2 + 0.08, top - 0.25, "light")


def roof(p):
    """Toit-terrasse : dalle, acrotère à chaperon clair, chauffe-eau solaire (panneau incliné et réservoir), antenne."""
    r = p.get("toit", "roof", 0)
    top = LEVEL
    xa, xb = X(1) - T / 2, X(15) + T / 2
    ya, yb = Y(12) - T / 2, Y(3) + T / 2
    r.box(xa, ya, top - 0.15, xb, yb, top, "trim")
    for a in ((xa, ya, xb, ya + 0.2), (xa, yb - 0.2, xb, yb), (xa, ya, xa + 0.2, yb), (xb - 0.2, ya, xb, yb)):
        r.box(a[0], a[1], top, a[2], a[3], top + PARAPET, "wall")
        r.box(a[0] - 0.03, a[1] - 0.03, top + PARAPET, a[2] + 0.03, a[3] + 0.03, top + PARAPET + 0.05, "trim")
    # Chauffe-eau solaire (côté droit du toit) : châssis, panneau incliné vers la rue, réservoir horizontal.
    cx, cy = X(13), Y(6)
    for dx in (-0.9, 0.9):
        r.box(cx + dx - 0.03, cy - 0.7, top, cx + dx + 0.03, cy - 0.64, top + 0.35, "metal")
        r.box(cx + dx - 0.03, cy + 0.64, top, cx + dx + 0.03, cy + 0.7, top + 1.1, "metal")
    r.oriented_box(Matrix.Translation((cx, cy, top + 0.75)) @ Matrix.Rotation(-0.55, 4, "X") @ Matrix.Diagonal((1.9, 1.6, 0.06, 1.0)), "panel")
    r.oriented_box(Matrix.Translation((cx, cy + 0.85, top + 1.25)) @ Matrix.Diagonal((1.95, 0.5, 0.5, 1.0)), "tank")  # réservoir
    r.cylinder(X(3), Y(9), top, 0.04, 0.9, "metal", segments=8)                          # antenne
    r.cylinder(X(3), Y(9) - 0.05, top + 0.9, 0.35, 0.05, "tank", segments=20, axis="Y")


def prism_roof(b, x0, x1, y0, y1, z, rise):
    """Petit toit à quatre pans en tuiles rouges (local technique)."""
    bm = bmesh.new()
    over = 0.25
    c = [(x0 - over, y0 - over, z), (x1 + over, y0 - over, z), (x1 + over, y1 + over, z), (x0 - over, y1 + over, z)]
    half = min(x1 - x0, y1 - y0) / 2 + over
    if (x1 - x0) >= (y1 - y0):
        r1, r2 = ((x0 - over + half, (y0 + y1) / 2, z + rise), (x1 + over - half, (y0 + y1) / 2, z + rise))
    else:
        r1, r2 = (((x0 + x1) / 2, y0 - over + half, z + rise), ((x0 + x1) / 2, y1 + over - half, z + rise))
    v = [bm.verts.new(p) for p in c] + [bm.verts.new(r1), bm.verts.new(r2)]
    for face in ((v[0], v[1], v[5], v[4]), (v[2], v[3], v[4], v[5]), (v[3], v[0], v[4]), (v[1], v[2], v[5]), (v[3], v[2], v[1], v[0])):
        try:
            bm.faces.new(face)
        except ValueError:
            pass
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    b._merge(bm, "tile")


def pool(g):
    """Piscine (cases x 10 à 15, z 13 à 18) : plage beige, eau turquoise, muret carrelé arrondi blanc et bleu dans le coin
    de la terrasse, échelle."""
    x0, x1, y0, y1 = X(10), X(15), Y(18), Y(13)
    c = 0.4
    for a in ((x0 - c, y0 - c, x1 + c, y0), (x0 - c, y1, x1 + c, y1 + c), (x0 - c, y0, x0, y1), (x1, y0, x1 + c, y1)):
        g.box(a[0], a[1], 0.0, a[2], a[3], 0.12, "beach")
    g.box(x0, y0, 0.0, x1, y1, 0.07, "water_deep")
    g.box(x0 + 0.12, y0 + 0.12, 0.07, x1 - 0.12, y1 - 0.12, 0.075, "water")
    g.box(x0, y1 - 0.12, 0.07, x1, y1, 0.1, "tile_blue")                                  # frise de mosaïque
    # Muret arrondi (quart de cercle) carrelé blanc, frise bleue, dans le coin côté terrasse.
    cx, cy, rad = x0 + 0.05, y1 - 0.05, 1.6
    n = 14
    for k in range(n):
        a0, a1 = -math.pi / 2 * k / n, -math.pi / 2 * (k + 1) / n
        am = (a0 + a1) / 2
        px, py = cx + math.cos(am) * rad, cy + math.sin(am) * rad
        length = 2 * rad * math.sin(abs(a1 - a0) / 2) + 0.03
        m = Matrix.Translation((px, py, 0.5)) @ Matrix.Rotation(am + math.pi / 2, 4, "Z") @ Matrix.Diagonal((length, 0.2, 1.0, 1.0))
        g.oriented_box(m, "tile_white")
        m = Matrix.Translation((px, py, 1.03)) @ Matrix.Rotation(am + math.pi / 2, 4, "Z") @ Matrix.Diagonal((length, 0.24, 0.08, 1.0))
        g.oriented_box(m, "tile_blue")
    for dx in (-0.25, 0.25):
        g.cylinder(x1 - 1.0 + dx, y0 - 0.08, 0.12, 0.025, 0.7, "tank", segments=8)


def stone_court(g, x0, y0, x1, y1, holes, seed):
    """Cour en dalles de pierre irrégulières (joints clairs)."""
    g.box(x0, y0, 0.0, x1, y1, 0.035, "stone")
    rng = random.Random(seed)
    y = y0 + 0.05
    while y < y1 - 0.2:
        h = rng.uniform(0.35, 0.6)
        x = x0 + 0.05
        while x < x1 - 0.2:
            w = rng.uniform(0.4, 0.8)
            cx, cy = x + w / 2, y + h / 2
            if not any(a - 0.2 < cx < c + 0.2 and b - 0.2 < cy < d + 0.2 for a, b, c, d in holes):
                g.oriented_box(Matrix.Translation((cx, cy, 0.037)) @ Matrix.Rotation(rng.uniform(-0.12, 0.12), 4, "Z")
                               @ Matrix.Diagonal((w - 0.05, h - 0.05, 0.006, 1.0)), rng.choice(("stone", "stone_dark", "stone")))
            x += w
        y += h


def pot(g, x, y, size=1.0):
    commun.potted_plant(g, x, y, size)



def lot(p):
    g = p.get("jardin", "decor", 0)
    pool_box = (X(10) - 0.4, Y(18) - 0.4, X(15) + 0.4, Y(13) + 0.4)
    stone_court(g, -HW + 0.25, LOT_FRONT + 0.25, HW - 0.25, Y(12) - T / 2, [pool_box, (X(1) - 0.5, Y(15), X(10) + 0.5, Y(12))], seed=81)
    pool(g)
    for k in range(6):                                                    # pots le long du mur de gauche
        pot(g, -HW + 0.55, LOT_FRONT + 1.3 + k * 0.95, 1.0 if k % 2 else 0.8)
    for k in range(3):
        pot(g, X(9) - 0.3 - k * 1.1, LOT_FRONT + 0.6, 0.8)
    # Derrière la maison : local du gardien, rose à toit de tuiles (porte sur l'arrière-cour, côté gauche),
    # jardinières le long du mur du fond.
    lx0, lx1, ly0, ly1 = X(12), HW - 0.3, Y(3) + T / 2 + 0.15, LOT_BACK - 0.3
    g.box(lx0, ly0, 0.0, lx1, ly1, 2.4, "wall")
    g.box(lx0 - 0.02, ly0 - 0.02, 0.0, lx1 + 0.02, ly1 + 0.02, 0.35, "plinth")
    # Porte du gardien, sur la face qui donne sur l'arrière-cour : tôle noire, encadrement clair, imposte vitrée, marche.
    dy0, dy1 = (ly0 + ly1) / 2 - 0.45, (ly0 + ly1) / 2 + 0.45
    g.box(lx0 - 0.06, dy0 - 0.08, 0.0, lx0, dy1 + 0.08, 2.18, "trim")
    g.box(lx0 - 0.08, dy0, 0.0, lx0 - 0.02, dy1, 1.95, "metal")
    g.box(lx0 - 0.08, dy0, 1.97, lx0 - 0.02, dy1, 2.12, "glass")
    for z in (0.5, 1.0, 1.5):
        g.box(lx0 - 0.1, dy0 + 0.05, z, lx0 - 0.08, dy1 - 0.05, z + 0.03, "frame")
    g.box(lx0 - 0.1, dy1 - 0.15, 1.0, lx0 - 0.08, dy1 - 0.1, 1.1, "trim")          # poignée
    g.box(lx0 - 0.4, dy0 - 0.1, 0.0, lx0, dy1 + 0.1, 0.12, "trim")                  # marche
    g.box(lx0 - 0.1, (dy0 + dy1) / 2 - 0.08, 2.25, lx0 - 0.04, (dy0 + dy1) / 2 + 0.08, 2.38, "light")  # applique
    prism_roof(g, lx0, lx1, ly0, ly1, 2.4, 0.7)
    for k in range(6):
        g.box(-HW + 0.3 + k * 1.75, LOT_BACK - 0.8, 0.0, -HW + 1.75 + k * 1.75, LOT_BACK - 0.3, 0.4, "plinth")
        commun.shrub(g, -HW + 1.0 + k * 1.75, LOT_BACK - 0.55, 0.4, 0.4, 0.8, flowers=k % 2 == 1)
    # Clôture : mur plein rose, chaperon clair ; portail noir coulissant (barreaux en haut, tôle en bas).
    H = 2.4
    gate0, gate1 = X(2), X(6)
    y0, y1 = LOT_FRONT, LOT_FRONT + 0.22
    for a0, a1 in ((-HW, gate0 - 0.35), (gate1 + 0.35, HW)):
        g.box(a0, y0, 0.0, a1, y1, H, "wall")
        g.box(a0 - 0.02, y0 - 0.04, H, a1 + 0.02, y1 + 0.04, H + 0.06, "trim")
    for px in (gate0 - 0.35, gate1):
        g.box(px, y0 - 0.05, 0.0, px + 0.35, y1 + 0.05, H + 0.2, "wall")
        g.box(px + 0.1, y0 - 0.08, 1.9, px + 0.25, y0 - 0.05, 2.1, "light")
    for wx in (-HW, HW - 0.22):
        g.box(wx, LOT_FRONT, 0.0, wx + 0.22, LOT_BACK, H, "wall")
        g.box(wx - 0.02, LOT_FRONT, H, wx + 0.24, LOT_BACK, H + 0.06, "trim")
    g.box(-HW, LOT_BACK - 0.22, 0.0, HW, LOT_BACK, H, "wall")
    g.box(-HW, LOT_BACK - 0.24, H, HW, LOT_BACK + 0.02, H + 0.06, "trim")
    g.box(gate0, y1 + 0.24, 0.0, gate1 + 4.6, y1 + 0.5, 0.04, "metal")
    v = p.get("portail", "decor", 0)
    gy0, gy1 = y1 + 0.26, y1 + 0.34
    v.box(gate0, gy0, 0.06, gate1, gy1, 1.2, "metal")
    k = 0
    while gate0 + 0.05 + k * 0.12 < gate1 - 0.03:
        x = gate0 + 0.05 + k * 0.12
        v.box(x, gy0 + 0.01, 1.2, x + 0.025, gy1 - 0.01, H - 0.05, "metal")
        k += 1
    v.box(gate0, gy0, H - 0.08, gate1, gy1, H, "metal")
    for x in (gate0 + 0.3, gate1 - 0.3):
        v.cylinder(x, (gy0 + gy1) / 2, 0.0, 0.05, 0.07, "metal", segments=10)
    p.gate("portail", (gate1 - gate0) + 0.3, (gate0 + gate1) / 2, LOT_FRONT, W, D, radius=2.4)


def main():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    coll = bpy.data.collections.get("villa_rose") or bpy.data.collections.new("villa_rose")
    if coll.name not in bpy.context.scene.collection.children:
        bpy.context.scene.collection.children.link(coll)
    parts = Parts(coll)
    facades(parts)
    terrace(parts)
    roof(parts)
    lot(parts)
    walls = commun.interior(parts, "villa_rose", (1, 15, 3, 12), LEVEL)
    manifest = commun.export_parts(parts, "villa_rose", LEVEL)
    print(f"[maison] villa rose : {len(manifest)} morceaux exportés ({walls} cloisons)")
    if "--" in sys.argv:
        commun.preview(sys.argv[sys.argv.index("--") + 1], "rose",
                       [("face", Vector((0.0, -30.0, 7.0)), Vector((0.0, -3.0, 1.5))),
                        ("trois_quarts", Vector((17.0, -22.0, 11.0)), Vector((0.0, 0.0, 1.5))),
                        ("arriere", Vector((-14.0, 26.0, 10.0)), Vector((0.0, 2.0, 2.0)))])


if __name__ == "__main__":
    main()
