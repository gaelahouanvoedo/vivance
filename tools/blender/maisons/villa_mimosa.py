"""Villa Mimosa : villa blanche R+1 à toits de tuiles orange et véranda à arcades (photo du joueur, 1er décembre 2026),
sur une parcelle de 16 × 20 m (plan : tools/houses/villa_mimosa_plan.py -> data/houses/villa_mimosa.json).

À exécuter dans Blender : blender -b --factory-startup --python villa_mimosa.py -- <dossier des aperçus>.
Ce qui vient de la photo : enduit blanc ; toit à quatre pans en tuiles orange vif à large débord, sous-face blanche ;
véranda sous un appentis de tuiles, arcs en plein cintre sur colonnes rondes blanches ; fenêtres à cadres sombres ;
piscine rectangulaire dans la pelouse, margelles claires ; haut mur de clôture blanc ; laurier rose en pot.
"""
import os
import sys

import bmesh
import bpy

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import commun  # noqa: E402
import locatif  # noqa: E402
from commun import Parts  # noqa: E402
from locatif import T  # noqa: E402

commun.PALETTE.update({
    "wall": "#F5F4F0", "trim": "#FBFBF9", "frame": "#3B3E41", "glass": "#9DB6C1", "tile": "#D9633C", "tile_dark": "#B94E2D",
    "coping": "#E9E5DC", "water": "#40BBD8", "water_deep": "#2C98BD", "paving": "#E2DED6", "door": "#5A4636",
    "pot": "#B7764F", "light": "#FFF1C9",
})
commun.GROUND.update({"trim": "MUR_enduit", "tile": "TOIT_tuiles", "tile_dark": "TOIT_tuiles", "paving": "SOL_trottoir"})

LOT = locatif.Lot("villa_mimosa")
X, Y = LOT.X, LOT.Y
HW, HD = LOT.HW, LOT.HD
LEVEL = 3.1
TOP = 2 * LEVEL
HOUSE = (1, 14, 4, 10)
COLUMNS = (5.2, 7.6, 10.0, 12.0, 13.8)      # axes des colonnes de la véranda (cases x), sur la ligne z = 12


class Style:
    def window(self, b, wl, u0, u1, z0, z1, lv, name):
        locatif.glazing(b, wl, u0, u1, z0, z1, "frame")
        wl.box(b, u0 - 0.05, u1 + 0.05, T / 2 - 0.02, T / 2 + 0.05, z0 - 0.05, z0, "trim")

    def door(self, b, wl, u0, u1, z0, z1, lv, name):
        locatif.glazing(b, wl, u0, u1, z0, z1, "frame", mullion=False)
        if name == "facade" and u1 < X(8.5):          # porte d'entrée pleine
            wl.box(b, u0 + 0.03, u1 - 0.03, -0.06, -0.03, z0, z1 - 0.03, "door")

    def dress(self, b, wl, u_a, u_b, base, lv, name, spans):
        if lv == 0:
            wl.box(b, u_a, u_b, T / 2, T / 2 + 0.025, 0.0, 0.3, "trim")


def roofs(p):
    """Grand toit à quatre pans et appentis de la véranda, tuiles orange, sous-faces blanches."""
    r = p.get("toit", "roof", 1)
    o = 0.7
    xa, xb = X(1) - T / 2 - o, X(14) + T / 2 + o
    ya, yb = Y(10) - T / 2 - o, Y(4) + T / 2 + o
    eave = TOP + 0.05
    r.box(xa, ya, eave - 0.16, xb, yb, eave, "trim")
    locatif.hip_roof(r, xa, xb, ya, yb, eave, 0.48, "tile", "tile_dark", rows=10)
    # Véranda (x 5 à 14, z 10 à 12) : colonnes, arcs en plein cintre, appentis de tuiles.
    g = p.get("veranda_0", "front", 0, {"x": 9, "z": 12, "h": True, "level": 0})
    yf = Y(12)
    rad = 0.18
    for c in COLUMNS:
        x = X(c)
        g.cylinder(x, yf + rad, 0.0, 0.26, 0.2, "trim", segments=16)
        g.cylinder(x, yf + rad, 0.2, rad, 2.1, "wall", segments=16)
        g.cylinder(x, yf + rad, 2.3, 0.24, 0.12, "trim", segments=16)
    for a, c in zip(COLUMNS, COLUMNS[1:]):
        xa_, xb_ = X(a) + rad, X(c) - rad
        locatif.arch_bay(g, xa_, xb_, yf, yf + 2 * rad, 2.42, (xb_ - xa_) / 2 * 0.8, LEVEL - 0.1, "wall")
    g.box(X(COLUMNS[0]) - 0.3, yf - 0.05, LEVEL - 0.25, X(14) + T / 2, Y(10), LEVEL - 0.1, "trim")      # entablement
    # Appentis : un pan de tuiles du mur (z 10) jusqu'au-delà des colonnes.
    za, zb = LEVEL + 0.55, LEVEL - 0.1
    y0, y1 = Y(10) - T / 2, yf - 0.55
    x0, x1 = X(COLUMNS[0]) - 0.55, X(14) + T / 2 + 0.55
    bm = bmesh.new()
    v = [bm.verts.new(q) for q in ((x0, y1, zb), (x1, y1, zb), (x1, y0, za), (x0, y0, za))]
    w = [bm.verts.new((q.co.x, q.co.y, q.co.z + 0.07)) for q in v]
    for f in ((v[0], v[1], v[2], v[3]), (w[3], w[2], w[1], w[0]), (v[0], w[0], w[1], v[1]), (v[1], w[1], w[2], v[2]),
              (v[2], w[2], w[3], v[3]), (v[3], w[3], w[0], v[0])):
        bm.faces.new(f)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    g._merge(bm, "tile")
    n = 6
    for k in range(1, n):
        f = k / n
        y = y1 + (y0 - y1) * f
        z = zb + (za - zb) * f + 0.08
        g.box(x0, y - 0.03, z, x1, y + 0.03, z + 0.04, "tile_dark")
    for x, y in ((X(9), (Y(10) + yf) / 2), (X(12.5), (Y(10) + yf) / 2)):
        g.box(x - 0.1, y - 0.1, LEVEL - 0.27, x + 0.1, y + 0.1, LEVEL - 0.25, "light")


def lot(p):
    g = p.get("jardin", "decor", 0)
    commun.lawn(g, -HW + 0.3, -HD + 0.4, HW - 0.3, Y(12) - 0.4, seed=91)
    commun.lawn(g, -HW + 0.3, Y(4) + 0.5, HW - 0.3, HD - 0.3, seed=92)
    x0, x1, y0, y1 = X(1), X(6), Y(17), Y(14)
    c = 0.4
    g.box(x0 - c - 0.4, y0 - c - 0.4, 0.0, x1 + c + 0.4, y1 + c + 0.4, 0.04, "paving")
    for a in ((x0 - c, y0 - c, x1 + c, y0), (x0 - c, y1, x1 + c, y1 + c), (x0 - c, y0, x0, y1), (x1, y0, x1 + c, y1)):
        g.box(a[0], a[1], 0.0, a[2], a[3], 0.12, "coping")
    g.box(x0, y0, 0.0, x1, y1, 0.06, "water_deep")
    g.box(x0 + 0.15, y0 + 0.15, 0.06, x1 - 0.15, y1 - 0.15, 0.065, "water")
    g.box(X(8), -HD, 0.0, X(12), Y(12), 0.035, "paving")                     # allée
    for x, y in ((X(7.2), Y(11.6)), (X(14.6), Y(13))):
        g.cylinder(x, y, 0.0, 0.28, 0.5, "pot", segments=14)
        commun.shrub(g, x, y, 0.5, 0.4, flowers=True, seed=int(abs(x) * 13))
    commun.palm(g, X(0.8), Y(19), 4.2)
    commun.flower_bed(g, -HW + 0.25, Y(12) - 0.5, X(0.6), Y(13.5), seed=93)
    H = 2.5
    gate0, gate1 = X(8), X(12)
    for a0, a1 in ((-HW, gate0 - 0.3), (gate1 + 0.3, HW)):
        g.box(a0, -HD, 0.0, a1, -HD + 0.22, H, "wall")
        g.box(a0, -HD - 0.03, H, a1, -HD + 0.25, H + 0.06, "trim")
    for px in (gate0 - 0.3, gate1):                     # piliers du portail : la clôture est fermée jusqu'au battant
        g.box(px, -HD - 0.04, 0.0, px + 0.3, -HD + 0.26, H + 0.1, "wall")
    for wx in (-HW, HW - 0.22):
        g.box(wx, -HD, 0.0, wx + 0.22, HD, H, "wall")
    g.box(-HW, HD - 0.22, 0.0, HW, HD, H, "wall")
    v = p.get("portail", "decor", 0)
    gy0, gy1 = -HD + 0.28, -HD + 0.35
    v.box(gate0, gy0, 0.05, gate1, gy1, H - 0.1, "frame")
    p.gate("portail", -(gate1 - gate0 + 0.3), (gate0 + gate1) / 2, -HD, LOT.W, LOT.D, radius=2.6)


def main():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    coll = bpy.data.collections.get("villa_mimosa") or bpy.data.collections.new("villa_mimosa")
    if coll.name not in bpy.context.scene.collection.children:
        bpy.context.scene.collection.children.link(coll)
    parts = Parts(coll)
    locatif.facades(parts, LOT, HOUSE, 2, LEVEL, Style())
    roofs(parts)
    lot(parts)
    locatif.export(parts, "villa_mimosa", "villa_mimosa", HOUSE, LEVEL,
                   [("face", (0.0, -26.0, 5.0), (0.0, -1.0, 3.0)),
                    ("trois_quarts", (-16.0, -20.0, 12.0), (0.0, 0.0, 3.0)),
                    ("arriere", (14.0, 22.0, 12.0), (0.0, 1.0, 3.0))])


if __name__ == "__main__":
    main()
