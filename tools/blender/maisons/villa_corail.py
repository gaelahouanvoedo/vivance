"""Villa Corail : maison de plain-pied rouge vif et son jardin (photo du joueur, 1er décembre 2026), sur une parcelle
de 16 × 20 m (plan : tools/houses/villa_corail_plan.py -> data/houses/villa_corail.json).

À exécuter dans Blender : blender -b --factory-startup --python villa_corail.py -- <dossier des aperçus>.
Ce qui vient de la photo : enduit rouge vif, chaînes d'angle en pierre crème à harpes, fenêtres blanches à appui,
grille d'aération ronde ; auvent de bois sur consoles au-dessus de l'allée ; toit de tuiles à faible pente, rive en
bois ; allée en carreaux de terre cuite le long de la maison ; pelouse, palmier sur un rond de galets blancs, deux
ballons bleus, borne lumineuse ; pergola de bois au fond du jardin, panneaux ajourés rouille ; clôture bleu-vert à
panneaux ajourés gris clair.
"""
import math
import os
import random
import sys

import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import commun  # noqa: E402
import locatif  # noqa: E402
from commun import Parts  # noqa: E402
from locatif import T  # noqa: E402

commun.PALETTE.update({
    "wall": "#CF2420", "stone": "#EBDDB5", "frame": "#F5F4F0", "glass": "#9DB4BE", "sill": "#F1ECE0",
    "wood": "#9A5B34", "wood_dark": "#7A4426", "tile": "#B0503A", "tile_dark": "#8F3D2B", "paver": "#C99A7E",
    "pebble": "#ECEBE6", "ball": "#2F8FD6", "lamp": "#F7F5EE", "fence": "#4F8E95", "panel": "#C9CCCB",
    "panel_dark": "#8E9493", "rust": "#8A4B2A", "door": "#6E3A22", "grille": "#B8B8B4",
})
commun.GROUND.update({"stone": "MUR_pierre", "tile": "TOIT_tuiles", "tile_dark": "TOIT_tuiles", "paver": "SOL_trottoir",
                      "fence": "MUR_enduit"})

LOT = locatif.Lot("villa_corail")
X, Y = LOT.X, LOT.Y
HW, HD = LOT.HW, LOT.HD
LEVEL = 3.0
HOUSE = (9, 15, 4, 17)


class Style:
    def window(self, b, wl, u0, u1, z0, z1, lv, name):
        locatif.glazing(b, wl, u0 + 0.05, u1 - 0.05, z0, z1, "frame")
        wl.box(b, u0, u1, T / 2 - 0.02, T / 2 + 0.06, z0 - 0.06, z0, "sill")

    def door(self, b, wl, u0, u1, z0, z1, lv, name):
        wl.box(b, u0 + 0.03, u1 - 0.03, -0.06, -0.03, z0, z1 - 0.03, "door")
        locatif.glazing(b, wl, u0, u1, z0, z1, "frame", mullion=False)

    def dress(self, b, wl, u_a, u_b, base, lv, name, spans):
        # Chaînes d'angle en pierre crème, harpes alternées (comme sur la photo).
        for end, s in ((u_a, +1), (u_b, -1)):
            z, k = 0.0, 0
            while z < LEVEL - 0.05:
                w = 0.55 if k % 2 == 0 else 0.32
                h = min(0.32, LEVEL - z)
                a, c = (end, end + s * w)
                wl.box(b, min(a, c), max(a, c), T / 2, T / 2 + 0.045, z + 0.015, z + h - 0.015, "stone")
                z += 0.32
                k += 1


def roof(p):
    """Toit de tuiles à quatre pans, faible pente ; rive et sous-face en bois ; faîtage."""
    r = p.get("toit", "roof", 0)
    o = 0.6
    xa, xb = X(9) - T / 2 - o, X(15) + T / 2 + o
    ya, yb = Y(17) - T / 2 - o, Y(4) + T / 2 + o
    eave = LEVEL + 0.05
    r.box(xa, ya, eave - 0.2, xb, yb, eave, "wood")
    half = (xb - xa) / 2
    rate = 0.36
    ridge = eave + half * rate
    xc = (xa + xb) / 2
    import bmesh
    c = [(xa, ya, eave), (xb, ya, eave), (xb, yb, eave), (xa, yb, eave)]
    r1, r2 = (xc, ya + half, ridge), (xc, yb - half, ridge)
    bm = bmesh.new()
    v = [bm.verts.new(q) for q in c] + [bm.verts.new(r1), bm.verts.new(r2)]
    for face in ((v[1], v[2], v[5], v[4]), (v[3], v[0], v[4], v[5]), (v[0], v[1], v[4]), (v[2], v[3], v[5]), (v[3], v[2], v[1], v[0])):
        bm.faces.new(face)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    r._merge(bm, "tile")
    # Rangs de tuiles (parallèles à l'égout) sur les quatre pans.
    quads = ((c[1], c[2], r2, r1), (c[3], c[0], r1, r2), (c[0], c[1], r1, r1), (c[2], c[3], r2, r2))
    for a, b_, cc, d in ((Vector(q[0]), Vector(q[1]), Vector(q[2]), Vector(q[3])) for q in quads):
        for k in range(1, 9):
            f = k / 9
            p0, p1 = a.lerp(d, f), b_.lerp(cc, f)
            mid, length = (p0 + p1) / 2, (p1 - p0).length
            if length < 0.05:
                continue
            yaw = math.atan2((p1 - p0).y, (p1 - p0).x)
            r.oriented_box(Matrix.Translation(mid + Vector((0, 0, 0.03))) @ Matrix.Rotation(yaw, 4, "Z")
                           @ Matrix.Diagonal((length, 0.06, 0.04, 1.0)), "tile_dark")
    r.box(xc - 0.1, r1[1], ridge - 0.02, xc + 0.1, r2[1], ridge + 0.1, "tile_dark")
    # Auvent de bois au-dessus de l'allée (façade gauche), sur consoles.
    a = p.get("auvent", "decor", 0)
    x0 = X(9) - T / 2
    for y in (Y(17) + 0.4, Y(14), Y(11), Y(8), Y(5)):
        a.oriented_box(Matrix.Translation((x0 - 0.45, y, 2.55)) @ Matrix.Rotation(-0.6, 4, "Y") @ Matrix.Diagonal((1.05, 0.08, 0.1, 1.0)), "wood_dark")
        a.box(x0 - 0.95, y - 0.05, 2.65, x0, y + 0.05, 2.78, "wood_dark")
    a.oriented_box(Matrix.Translation((x0 - 0.5, (Y(17) + Y(5)) / 2, 2.85)) @ Matrix.Rotation(0.18, 4, "Y")
                   @ Matrix.Diagonal((1.15, Y(5) - Y(17) + 0.8, 0.05, 1.0)), "wood")
    # Applique au-dessus de la porte.
    a.box(x0 - 0.05, Y(15.6) - 0.08, 2.15, x0, Y(15.6) + 0.08, 2.35, "lamp")


def pergola(g):
    """Pergola de bois (x 1 à 6, z 2 à 6), toiture de lames, panneaux ajourés rouille sur les côtés."""
    x0, x1, y0, y1 = X(1), X(6), Y(6), Y(2)
    h = 2.6
    for x in (x0, x1 - 0.12):
        for y in (y0, y1 - 0.12):
            g.box(x, y, 0.0, x + 0.12, y + 0.12, h, "wood")
    for y in (y0, y1 - 0.1):
        g.box(x0 - 0.2, y, h, x1 + 0.2, y + 0.1, h + 0.18, "wood_dark")
    k = x0
    while k < x1:
        g.box(k, y0 - 0.2, h + 0.18, k + 0.06, y1 + 0.2, h + 0.26, "wood")
        k += 0.22
    rng = random.Random(5)
    for x in (x0 + 0.12, x1 - 0.12):          # panneaux ajourés (motif de branches)
        panel_y0, panel_y1 = y0 + 0.2, y1 - 0.2
        g.box(x - 0.02, panel_y0, 0.1, x + 0.02, panel_y1, h - 0.15, "rust")
        for _ in range(26):
            y = rng.uniform(panel_y0 + 0.1, panel_y1 - 0.1)
            z = rng.uniform(0.3, h - 0.4)
            g.box(x - 0.03, y - 0.05, z - 0.05, x + 0.03, y + 0.05, z + 0.05, "wood_dark")
    for x in (x0 + 0.4, x1 - 0.4):
        g.sphere(x, y0 - 0.25, 0.5, 0.18, "pebble")


def lot(p):
    g = p.get("jardin", "decor", 0)
    path_x0, path_x1 = X(7.6), X(9) - T / 2
    g.box(path_x0, -HD + 0.2, 0.0, path_x1, HD - 0.2, 0.035, "paver")
    y = -HD + 0.2
    while y < HD - 0.4:                                           # joints des carreaux
        g.box(path_x0, y, 0.035, path_x1, y + 0.012, 0.04, "tile_dark")
        y += 0.4
    commun.lawn(g, -HW + 0.3, -HD + 0.4, path_x0 - 0.05, Y(6.3), seed=81)
    g.box(-HW + 0.3, Y(6), 0.0, X(6.4), Y(1.6), 0.03, "paver")       # sol de la pergola
    pergola(g)
    cx, cy = X(4.3), Y(11)
    g.cylinder(cx, cy, 0.0, 0.75, 0.05, "pebble", segments=24)
    commun.palm(g, cx, cy, 4.6)
    for bx, by in ((X(1.8), Y(13.5)), (X(6.2), Y(9))):
        g.sphere(bx, by, 0.42, 0.42, "ball")
    g.cylinder(X(1.2), Y(16), 0.0, 0.04, 0.9, "panel_dark", segments=8)
    g.sphere(X(1.2), Y(16), 1.0, 0.16, "lamp")
    for x in (X(0.8), X(3), X(5.5)):
        commun.shrub(g, x, Y(18.8), 0.0, 0.4, seed=int(abs(x) * 11))
    H = 2.1
    rng = random.Random(8)
    for wx, s in ((-HW, 1), (HW - 0.22, -1)):                       # côtés : bleu-vert, panneaux ajourés
        g.box(wx, -HD, 0.0, wx + 0.22, HD, H, "fence")
        face = wx + 0.22 if s > 0 else wx
        for k in range(6):
            y0 = -HD + 1.0 + k * 3.0
            g.box(face - 0.01, y0, 1.0, face + 0.02, y0 + 2.4, H - 0.1, "panel")
            for _ in range(9):
                yy, zz = rng.uniform(y0 + 0.2, y0 + 2.2), rng.uniform(1.15, H - 0.25)
                g.box(face + 0.02, yy - 0.15, zz - 0.02, face + 0.025, yy + 0.15, zz + 0.02, "panel_dark")
    g.box(-HW, HD - 0.22, 0.0, HW, HD, H, "fence")
    gate0, gate1 = X(5), X(9)
    for a0, a1 in ((-HW, gate0 - 0.3), (gate1 + 0.3, HW)):
        g.box(a0, -HD, 0.0, a1, -HD + 0.22, H, "fence")
    for px in (gate0 - 0.3, gate1):                     # piliers du portail : la clôture est fermée jusqu'au battant
        g.box(px, -HD - 0.04, 0.0, px + 0.3, -HD + 0.26, H + 0.1, "fence")
    v = p.get("portail", "decor", 0)
    gy0, gy1 = -HD + 0.28, -HD + 0.35
    v.box(gate0, gy0, 0.05, gate1, gy1, H - 0.05, "panel")
    for k in range(10):
        z = 0.25 + k * 0.17
        v.box(gate0 + 0.2, gy0 - 0.005, z, gate1 - 0.2, gy0, z + 0.05, "panel_dark")
    p.gate("portail", -(gate1 - gate0 + 0.3), (gate0 + gate1) / 2, -HD, LOT.W, LOT.D, radius=2.6)


def main():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    coll = bpy.data.collections.get("villa_corail") or bpy.data.collections.new("villa_corail")
    if coll.name not in bpy.context.scene.collection.children:
        bpy.context.scene.collection.children.link(coll)
    parts = Parts(coll)
    locatif.facades(parts, LOT, HOUSE, 1, LEVEL, Style())
    roof(parts)
    lot(parts)
    locatif.export(parts, "villa_corail", "villa_corail", HOUSE, LEVEL,
                   [("face", (0.0, -26.0, 5.0), (0.0, -1.0, 2.0)),
                    ("trois_quarts", (-16.0, -18.0, 10.0), (0.0, 0.0, 2.0)),
                    ("jardin", (-14.0, 8.0, 6.0), (2.0, 0.0, 1.5))])


if __name__ == "__main__":
    main()
