"""Villa Jasmin : villa blanche R+1 à arcades (photo du joueur, 1er décembre 2026), sur une parcelle de 16 × 20 m
(plan : tools/houses/villa_jasmin_plan.py -> data/houses/villa_jasmin.json).

À exécuter dans Blender : blender -b --factory-startup --python villa_jasmin.py -- <dossier des aperçus>.
Ce qui vient de la photo : enduit blanc ; véranda du rez-de-chaussée et loggia de l'étage sous des arcades en anse de
panier portées par des piliers carrés, balustrades blanches à balustres ; corniches blanches ; toit à quatre pans en
ardoise gris bleu, petit fronton triangulaire au milieu de la façade percé de deux oculi ; fenêtres à cadres
sombres ; grande pelouse, massifs ronds, allée d'entrée.
"""
import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import commun  # noqa: E402
import locatif  # noqa: E402
from commun import Parts  # noqa: E402
from locatif import T  # noqa: E402

commun.PALETTE.update({
    "wall": "#F3F2EE", "cornice": "#FAFAF7", "plinth": "#DCDAD3", "frame": "#3A3C3E", "glass": "#98B2BE",
    "door": "#4B3A2E", "baluster": "#FBFBF8", "slate": "#55606C", "slate_dark": "#46505B", "oculus": "#2E3338",
    "paving": "#D6D1C6", "light": "#FFF1C9", "trim": "#F6F5F1",
})
commun.GROUND.update({"baluster": "MUR_enduit", "slate": "TOIT_tuiles", "slate_dark": "TOIT_tuiles", "paving": "SOL_trottoir",
                      "trim": "MUR_enduit"})

LOT = locatif.Lot("villa_jasmin")
X, Y = LOT.X, LOT.Y
HW, HD = LOT.HW, LOT.HD
LEVEL = 3.2
HOUSE = (1, 15, 4, 11)
FRONT = 13                                 # ligne des arcades (véranda, loggia : z 11 à 13)
PILLARS = (1.0, 3.8, 6.6, 9.4, 12.2, 15.0)  # axes des piliers (cases x) ; la travée du milieu (6,6 à 9,4) est l'entrée
P = 0.36                                    # côté des piliers


class Style:
    def window(self, b, wl, u0, u1, z0, z1, lv, name):
        locatif.glazing(b, wl, u0, u1, z0, z1, "frame")
        wl.box(b, u0 - 0.1, u1 + 0.1, T / 2, T / 2 + 0.05, z0 - 0.08, z0, "cornice")       # appui
        wl.box(b, u0 - 0.1, u1 + 0.1, T / 2, T / 2 + 0.04, z1, z1 + 0.1, "cornice")       # linteau mouluré

    def door(self, b, wl, u0, u1, z0, z1, lv, name):
        locatif.glazing(b, wl, u0, u1, z0, z1, "frame", mullion=lv > 0)
        if lv == 0 and name == "facade":
            wl.box(b, u0 + 0.03, u1 - 0.03, -0.06, -0.03, z0, z1 - 0.03, "door")
        wl.box(b, u0 - 0.1, u1 + 0.1, T / 2, T / 2 + 0.04, z1, z1 + 0.1, "cornice")

    def dress(self, b, wl, u_a, u_b, base, lv, name, spans):
        if lv == 0:
            wl.box(b, u_a, u_b, T / 2, T / 2 + 0.03, 0.0, 0.35, "plinth")
        wl.box(b, u_a - 0.05, u_b + 0.05, T / 2, T / 2 + 0.1, base + LEVEL - 0.22, base + LEVEL, "cornice")   # corniche d'étage


def arch_bay_side(b, x0, x1, ya, yb, spring, rise, top, color):
    """Même travée, sur une face latérale (l'arc court le long de Y)."""
    n = 10
    pts = [(ya, top), (yb, top), (yb, spring)]
    for k in range(1, n):
        a = math.pi * k / n
        pts.append(((ya + yb) / 2 + (yb - ya) / 2 * math.cos(a), spring + rise * math.sin(a)))
    pts.append((ya, spring))
    bm = bmesh.new()
    fa = [bm.verts.new((x0, y, z)) for y, z in pts]
    fb = [bm.verts.new((x1, y, z)) for y, z in pts]
    bm.faces.new(fa)
    bm.faces.new(list(reversed(fb)))
    for i in range(len(pts)):
        j = (i + 1) % len(pts)
        bm.faces.new((fa[i], fa[j], fb[j], fb[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    b._merge(bm, color)


def balustrade(b, xa, xb, y, base, horizontal=True):
    """Balustrade : socle, balustres galbés tous les 15 cm, main courante (le long de X, ou de Y si horizontal=False)."""
    lo, hi = sorted((xa, xb))
    w = 0.1
    if horizontal:
        b.box(lo, y - w, base, hi, y + w, base + 0.14, "baluster")
        b.box(lo, y - w - 0.02, base + 0.86, hi, y + w + 0.02, base + 0.96, "baluster")
    else:
        b.box(y - w, lo, base, y + w, hi, base + 0.14, "baluster")
        b.box(y - w - 0.02, lo, base + 0.86, y + w + 0.02, hi, base + 0.96, "baluster")
    k = int((hi - lo) / 0.15)
    for i in range(k):
        u = lo + (i + 0.5) * (hi - lo) / k
        x, yy = (u, y) if horizontal else (y, u)
        b.cylinder(x, yy, base + 0.14, 0.045, 0.3, "baluster", segments=8, radius_top=0.065)
        b.cylinder(x, yy, base + 0.44, 0.065, 0.42, "baluster", segments=8, radius_top=0.035)


def arcades(p):
    """Véranda et loggia : piliers, arcs, dalle de la loggia, balustrades (entrée libre au rez-de-chaussée)."""
    yf = Y(FRONT)
    ya, yb = yf - 0.05, yf + P - 0.05
    for lv in (0, 1):
        g = p.get(f"arcades_{lv}", "front", lv, {"x": 8, "z": FRONT, "h": True, "level": lv})
        base = lv * LEVEL
        spring, top = base + 2.35, base + LEVEL
        for c in PILLARS:
            x = X(c) + (P / 2 if c == PILLARS[0] else -P / 2 if c == PILLARS[-1] else 0.0)
            g.box(x - P / 2, ya, base, x + P / 2, yb, spring, "wall")
            g.box(x - P / 2 - 0.05, ya - 0.05, spring - 0.12, x + P / 2 + 0.05, yb + 0.05, spring, "cornice")   # chapiteau
            g.box(x - P / 2 - 0.04, ya - 0.04, base, x + P / 2 + 0.04, yb + 0.04, base + 0.25, "plinth")
        for a, c in zip(PILLARS, PILLARS[1:]):
            xa = X(a) + (P if a == PILLARS[0] else P / 2)
            xb = X(c) - (P if c == PILLARS[-1] else P / 2)
            locatif.arch_bay(g, xa, xb, ya, yb, spring, 0.45, top, "wall")
            if lv == 1 or not (a == 6.6):
                balustrade(g, xa, xb, (ya + yb) / 2, base)
        # Retours latéraux (z 11 à 13) : une arcade de chaque côté.
        for x, s in ((X(1), +1), (X(15), -1)):
            x0, x1 = (x, x + P) if s > 0 else (x - P, x)
            arch_bay_side(g, x0, x1, yb, Y(11) - T / 2, spring, 0.35, top, "wall")
            balustrade(g, yb, Y(11) - T / 2, (x0 + x1) / 2, base, horizontal=False)
        # Dalle entre la véranda et la loggia (rive moulurée), et dalle du toit de la loggia.
        g.box(X(1), ya - 0.08, top - 0.25, X(15), Y(11), top, "trim")
        g.box(X(1) - 0.05, ya - 0.12, top - 0.22, X(15) + 0.05, ya - 0.04, top - 0.05, "cornice")
        for x in (X(4), X(8), X(12)):        # plafonniers de la véranda
            g.box(x - 0.1, (ya + Y(11)) / 2 - 0.1, top - 0.27, x + 0.1, (ya + Y(11)) / 2 + 0.1, top - 0.25, "light")


def roof(p):
    r = p.get("toit", "roof", 1)
    top = 2 * LEVEL
    o = 0.55
    xa, xb = X(1) - T / 2 - o, X(15) + T / 2 + o
    ya, yb = Y(FRONT) - 0.1 - o, Y(4) + T / 2 + o
    eave = top + 0.1
    r.box(xa + 0.1, ya + 0.1, top - 0.05, xb - 0.1, yb - 0.1, eave, "trim")             # sous-face et corniche
    r.box(xa, ya, eave - 0.08, xb, yb, eave + 0.04, "cornice")
    locatif.hip_roof(r, xa, xb, ya, yb, eave + 0.04, 0.5, "slate", "slate_dark", rows=12)
    # Fronton au milieu de la façade, deux oculi.
    fx0, fx1 = X(5.6), X(10.4)
    fy = ya + 0.25
    peak = eave + 1.5
    bm = bmesh.new()
    pts = [(fx0, eave), (fx1, eave), ((fx0 + fx1) / 2, peak)]
    a = [bm.verts.new((x, fy, z)) for x, z in pts]
    c = [bm.verts.new((x, fy + 1.4, z)) for x, z in pts]
    bm.faces.new(a)
    bm.faces.new(list(reversed(c)))
    for i in range(3):
        j = (i + 1) % 3
        bm.faces.new((a[i], a[j], c[j], c[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    r._merge(bm, "wall")
    for s in (-1, 1):                                        # rampants du fronton, en ardoise
        half = (fx1 - fx0) / 2
        angle = math.atan2(peak - eave, half)
        length = math.hypot(half, peak - eave) + 0.3
        mid = Vector(((fx0 + fx1) / 2 + s * half / 2, fy + 0.6, (eave + peak) / 2 + 0.08))
        r.oriented_box(Matrix.Translation(mid) @ Matrix.Rotation(s * angle, 4, "Y") @ Matrix.Diagonal((length, 1.6, 0.08, 1.0)), "slate")
    for x in (X(7.3), X(8.7)):
        r.cylinder(x, fy - 0.02, eave + 0.55, 0.26, 0.06, "cornice", segments=24, axis="Y")
        r.cylinder(x, fy - 0.05, eave + 0.55, 0.19, 0.06, "oculus", segments=24, axis="Y")


def lot(p):
    """Grande pelouse, massifs ronds, allée vers l'entrée, muret blanc et pilastres du portillon."""
    g = p.get("jardin", "decor", 0)
    yf = Y(FRONT)
    g.box(X(7), -HD, 0.0, X(10), yf, 0.04, "paving")
    commun.lawn(g, -HW + 0.3, -HD + 0.4, X(6.9), yf - 0.4, seed=41)
    commun.lawn(g, X(10.1), -HD + 0.4, HW - 0.3, yf - 0.4, seed=42)
    commun.lawn(g, -HW + 0.3, Y(4) + 0.5, HW - 0.3, HD - 0.3, seed=43)
    for x, y, rad in ((X(2), yf - 1.2, 0.55), (X(5.5), yf - 1.0, 0.45), (X(11.5), yf - 1.1, 0.5), (X(14), yf - 1.3, 0.6),
                      (X(6.6), -HD + 1.5, 0.35), (X(10.4), -HD + 1.5, 0.35)):
        commun.shrub(g, x, y, 0.0, rad, seed=int(abs(x) * 10 + rad * 10))
    commun.palm(g, X(1.5), -HD + 2.0, 4.5)
    commun.tree(g, X(13.5), -HD + 2.5, "jeune", seed=44)
    H = 1.2
    for a0, a1 in ((-HW, X(7) - 0.3), (X(10) + 0.3, HW)):
        g.box(a0, -HD, 0.0, a1, -HD + 0.2, H, "wall")
        g.box(a0, -HD - 0.02, H, a1, -HD + 0.22, H + 0.06, "cornice")
    for px in (X(7) - 0.3, X(10)):
        g.box(px, -HD - 0.04, 0.0, px + 0.3, -HD + 0.24, H + 0.4, "wall")
        g.box(px - 0.03, -HD - 0.07, H + 0.4, px + 0.33, -HD + 0.27, H + 0.48, "cornice")
    for wx in (-HW, HW - 0.2):
        g.box(wx, -HD, 0.0, wx + 0.2, HD, H + 0.6, "wall")
    g.box(-HW, HD - 0.2, 0.0, HW, HD, H + 0.6, "wall")


def main():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    coll = bpy.data.collections.get("villa_jasmin") or bpy.data.collections.new("villa_jasmin")
    if coll.name not in bpy.context.scene.collection.children:
        bpy.context.scene.collection.children.link(coll)
    parts = Parts(coll)
    locatif.facades(parts, LOT, HOUSE, 2, LEVEL, Style())
    arcades(parts)
    roof(parts)
    lot(parts)
    locatif.export(parts, "villa_jasmin", "villa_jasmin", HOUSE, LEVEL,
                   [("face", (0.0, -28.0, 5.0), (0.0, -2.0, 3.5)),
                    ("trois_quarts", (-16.0, -20.0, 12.0), (0.0, 0.0, 3.5)),
                    ("arriere", (14.0, 22.0, 12.0), (0.0, 1.0, 3.5))])


if __name__ == "__main__":
    main()
