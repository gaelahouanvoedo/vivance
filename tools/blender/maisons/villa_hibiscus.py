"""Villa Hibiscus : villa blanche R+1 à bandeaux bordeaux et toit-terrasse (image du joueur, 1er décembre 2026), sur
une parcelle de 16 × 20 m (plan : tools/houses/villa_hibiscus_plan.py -> data/houses/villa_hibiscus.json).

À exécuter dans Blender : blender -b --factory-startup --python villa_hibiscus.py -- <dossier des aperçus>.
Ce qui vient de l'image : volumes blancs lisses ; l'étage, en débord au-dessus de l'abri à voiture, est cerné d'un
épais bandeau bordeaux (rive de la dalle et retour vertical sur les angles) ; fenêtres étroites à cadres anthracite,
petites baies horizontales ; toit-terrasse en lames de bois, acrotère blanc, salon sous une dalle flottante blanche
portée par des poteaux obliques en V, trois lanterneaux bordeaux sur la dalle ; clôture blanche à piliers en gabions
de pierre, pelouse, massifs.
"""
import math
import os
import sys

import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import commun  # noqa: E402
import locatif  # noqa: E402
from commun import Parts  # noqa: E402
from locatif import T  # noqa: E402

commun.PALETTE.update({
    "wall": "#F4F3F0", "bordeaux": "#7C1E2B", "frame": "#34383C", "glass": "#9DB8C4", "sill": "#E2E0DA",
    "door": "#6D4C38", "slab": "#F7F6F3", "steel": "#2B2E31", "railglass": "#CFE5EB", "concrete": "#C9C6C0",
    "paving": "#D8D4CC", "stone": "#9C978E", "stone_dark": "#7E796F", "light": "#FFF1C9", "planter": "#3C3F42",
})
commun.GROUND.update({"bordeaux": "MUR_enduit", "slab": "MUR_enduit", "concrete": "SOL_trottoir", "paving": "SOL_trottoir"})
commun.TRANSPARENT.update({"railglass": 0.25})

LOT = locatif.Lot("villa_hibiscus")
X, Y = LOT.X, LOT.Y
LEVEL = 3.0
TOP = 2 * LEVEL                     # dessus de l'étage = sol du toit-terrasse
HW, HD = LOT.HW, LOT.HD

SIDES = [
    ("facade_0", "front", 0, True, 13, 1, 11, +1), ("arriere_0", "back", 0, True, 5, 1, 11, -1),
    ("gauche_0", "left", 0, False, 1, 5, 13, -1), ("droite_0", "right", 0, False, 11, 5, 13, +1),
    ("facade_1", "front", 1, True, 13, 1, 15, +1), ("arriere_1", "back", 1, True, 5, 1, 15, -1),
    ("gauche_1", "left", 1, False, 1, 5, 13, -1), ("droite_1", "right", 1, False, 15, 5, 13, +1),
]


class Style:
    def window_box(self, u0, u1, base, lv, name):
        if lv == 0 and name == "facade":                       # baies du séjour, presque du sol au plafond
            return u0 + 0.05, u1 - 0.05, base + 0.1, base + 2.5
        if name in ("gauche", "droite") or (lv == 1 and name == "arriere"):
            return u0 + 0.3, u1 - 0.3, base + 1.0, base + 2.3     # fenêtres étroites
        return u0 + 0.1, u1 - 0.1, base + 0.7, base + 2.4

    def window(self, b, wl, u0, u1, z0, z1, lv, name):
        locatif.glazing(b, wl, u0, u1, z0, z1, "frame", mullion=(u1 - u0) > 0.7)
        wl.box(b, u0 - 0.04, u1 + 0.04, T / 2 - 0.02, T / 2 + 0.05, z0 - 0.05, z0, "sill")

    def door(self, b, wl, u0, u1, z0, z1, lv, name):
        locatif.glazing(b, wl, u0, u1, z0, z1, "frame", mullion=False)
        if name == "facade" and lv == 0:   # porte d'entrée en bois sous un auvent blanc
            wl.box(b, u0 + 0.03, u1 - 0.03, -0.06, -0.03, z0, z1 - 0.03, "door")
            wl.box(b, u0 - 0.5, u1 + 0.5, T / 2, T / 2 + 0.9, 2.55, 2.7, "slab")
            wl.box(b, u0 - 0.25, u0 - 0.15, T / 2, T / 2 + 0.06, 1.9, 2.1, "light")

    def dress(self, b, wl, u_a, u_b, base, lv, name, spans):
        if lv == 0:   # soubassement clair
            wl.box(b, u_a, u_b, T / 2, T / 2 + 0.02, base, base + 0.2, "sill")


def bands(p):
    """Bandeau bordeaux qui cerne l'étage : rive de la dalle du toit (épaisse), rive de la dalle de l'étage au-dessus de
    l'abri à voiture et de la façade, retours verticaux sur les angles de la façade et du pignon droit."""
    g = p.get("bandeaux_1", "front", 1, {"x": 8, "z": 13, "h": True, "level": 1})
    xa, xb = X(1) - T / 2 - 0.12, X(15) + T / 2 + 0.12
    ya, yb = Y(13) - T / 2 - 0.12, Y(5) + T / 2 + 0.12
    d = 0.18
    # Rive haute (dalle du toit), sur les quatre côtés.
    for a in ((xa, ya, xb, ya + d), (xa, yb - d, xb, yb), (xa, ya, xa + d, yb), (xb - d, ya, xb, yb)):
        g.box(a[0], a[1], TOP - 0.45, a[2], a[3], TOP + 0.05, "bordeaux")
    # Rive basse de l'étage, sur la façade et le côté de l'abri.
    g.box(xa, ya, LEVEL - 0.3, xb, ya + d, LEVEL + 0.05, "bordeaux")
    g.box(xb - d, ya, LEVEL - 0.3, xb, yb, LEVEL + 0.05, "bordeaux")
    # Retours verticaux (cadre en C de la façade).
    for x in (xa, xb - d):
        g.box(x, ya, LEVEL - 0.3, x + d, ya + 0.45, TOP, "bordeaux")
    # Sous-face de l'étage au-dessus de l'abri, et poteau d'angle.
    s = p.get("abri", "decor", 0)
    s.box(X(11) + T / 2, Y(13) - T / 2, LEVEL - 0.3, X(15) + T / 2, Y(5) + T / 2, LEVEL - 0.02, "slab")
    s.box(X(15) - 0.1, Y(13) - 0.1, 0.0, X(15) + 0.12, Y(13) + 0.12, LEVEL - 0.3, "wall")
    for x, y in ((X(13), Y(7)), (X(13), Y(11))):
        s.box(x - 0.1, y - 0.1, LEVEL - 0.32, x + 0.1, y + 0.1, LEVEL - 0.3, "light")
    s.box(X(11) + T / 2, Y(13), 0.0, X(15) + 0.1, Y(5), 0.04, "concrete")


def roof_terrace(p):
    """Toit-terrasse : acrotère blanc (verre côté rue), dalle flottante sur poteaux en V, lanterneaux bordeaux, garde-corps
    vitré autour de la trémie de l'escalier."""
    r = p.get("terrasse_2", "roof", 2)
    xa, xb = X(1) - T / 2, X(15) + T / 2
    ya, yb = Y(13) - T / 2, Y(5) + T / 2
    h = 0.95
    for a in ((xa, yb - 0.2, xb, yb), (xa, ya, xa + 0.2, yb), (xb - 0.2, ya, xb, yb)):
        r.box(a[0], a[1], TOP, a[2], a[3], TOP + h, "wall")
    r.box(xa, ya, TOP, xb, ya + 0.2, TOP + 0.35, "wall")                     # façade : muret bas...
    r.box(xa + 0.2, ya + 0.08, TOP + 0.35, xb - 0.2, ya + 0.11, TOP + h, "railglass")   # ...et verre
    r.box(xa, ya + 0.06, TOP + h, xb, ya + 0.13, TOP + h + 0.04, "steel")
    # Dalle flottante au-dessus du salon (moitié gauche), poteaux obliques en V.
    za = TOP + 2.75
    sx0, sx1, sy0, sy1 = X(1) - 0.5, X(9) + 0.3, Y(13) - 0.5, Y(5) + 0.4
    r.box(sx0, sy0, za, sx1, sy1, za + 0.3, "slab")
    for k, x in enumerate((X(2.5), X(4.5), X(6.5))):
        r.box(x - 0.45, (sy0 + sy1) / 2 - 0.9, za + 0.3, x + 0.45, (sy0 + sy1) / 2 + 0.9, za + 0.36, "bordeaux")
    for x in (X(3), X(7)):
        for s in (-1, 1):
            foot = Vector((x, Y(9), TOP))
            head = Vector((x + s * 0.7, Y(9), za))
            mid, length = (foot + head) / 2, (head - foot).length
            angle = math.atan2(head.x - foot.x, head.z - foot.z)
            r.oriented_box(Matrix.Translation(mid) @ Matrix.Rotation(angle, 4, "Y") @ Matrix.Diagonal((0.07, 0.07, length, 1.0)), "steel")
    # Trémie de l'escalier du toit (colonne x 9, z 6 à 10) : garde-corps vitré sur trois côtés.
    x0, x1, y0, y1 = X(9), X(10), Y(10), Y(6)
    for a in ((x0 - 0.03, y0, x0, y1), (x1, y0, x1 + 0.03, y1), (x0, y1, x1, y1 + 0.03)):
        r.box(a[0], a[1], TOP + 0.05, a[2], a[3], TOP + 1.0, "railglass")
    for a in ((x0 - 0.05, y0, x0 + 0.01, y1), (x1 - 0.01, y0, x1 + 0.05, y1)):
        r.box(a[0], a[1], TOP + 1.0, a[2], a[3], TOP + 1.05, "steel")
    for x, y in ((X(1.4), Y(12.6)), (X(14.6), Y(5.4))):
        r.box(x - 0.3, y - 0.3, TOP, x + 0.3, y + 0.3, TOP + 0.5, "planter")


def lot(p):
    """Pelouse et massifs devant, allée et rampe de l'abri, clôture blanche à piliers en gabions, portail coulissant."""
    g = p.get("jardin", "decor", 0)
    front = Y(13) + T / 2
    g.box(X(9), -HD, 0.0, X(15) + 0.5, front, 0.04, "concrete")              # allée et rampe
    g.box(X(8.6), -HD, 0.0, X(9), front, 0.045, "paving")
    commun.lawn(g, -HW + 0.3, -HD + 0.4, X(8.5), front - 0.6, seed=31)
    commun.lawn(g, -HW + 0.3, Y(5) + 0.5, HW - 0.3, HD - 0.3, seed=32)
    commun.lawn(g, X(15) + 0.6, -HD + 0.4, HW - 0.3, Y(5) + 0.4, seed=33, stripes=False)
    commun.flower_bed(g, -HW + 0.3, front - 0.55, X(8.4), front - 0.05, seed=34)
    commun.shrub(g, X(3), -HD + 1.4, 0.0, 0.7, seed=35)
    commun.tree(g, X(14.5), HD - 2.0, "jeune", seed=36)
    H = 1.9
    gate0, gate1 = X(9), X(15)
    y0, y1 = -HD, -HD + 0.22
    for a0, a1 in ((-HW, gate0 - 0.45), (gate1 + 0.45, HW)):
        g.box(a0, y0, 0.0, a1, y1, H, "wall")
    pillars = [gate0 - 0.45, gate1, -HW, HW - 0.45] + [-HW + k * 2.6 for k in range(1, 3)]
    for px in pillars:                                                    # piliers en gabions de pierre
        g.box(px, y0 - 0.05, 0.0, px + 0.45, y1 + 0.05, H + 0.1, "stone")
        for k in range(6):
            z = 0.15 + k * 0.3
            g.box(px - 0.01, y0 - 0.06, z, px + 0.46, y1 + 0.06, z + 0.04, "stone_dark")
    for wx in (-HW, HW - 0.2):
        g.box(wx, -HD, 0.0, wx + 0.2, HD, H, "wall")
    g.box(-HW, HD - 0.2, 0.0, HW, HD, H, "wall")
    v = p.get("portail", "decor", 0)
    gy0, gy1 = y1 + 0.26, y1 + 0.33
    for k in range(12):
        z = 0.12 + k * 0.145
        v.box(gate0, gy0, z, gate1, gy1, z + 0.11, "frame")
    for x in (gate0, gate1 - 0.06):
        v.box(x, gy0 - 0.01, 0.06, x + 0.06, gy1 + 0.01, H - 0.05, "frame")
    p.gate("portail", -(gate1 - gate0 + 0.3), (gate0 + gate1) / 2, -HD, LOT.W, LOT.D, radius=2.8)


def main():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    coll = bpy.data.collections.get("villa_hibiscus") or bpy.data.collections.new("villa_hibiscus")
    if coll.name not in bpy.context.scene.collection.children:
        bpy.context.scene.collection.children.link(coll)
    parts = Parts(coll)
    locatif.facades(parts, LOT, None, 2, LEVEL, Style(), sides=SIDES)
    bands(parts)
    roof_terrace(parts)
    lot(parts)
    skip = lambda w: w.get("l", 0) == 0 and not w["h"] and w["x"] == 11      # mur de l'abri : façade ci-dessus
    locatif.export(parts, "villa_hibiscus", "villa_hibiscus", (1, 15, 5, 13), LEVEL,
                   [("face", (0.0, -28.0, 6.0), (0.0, -2.0, 3.5)),
                    ("trois_quarts", (-16.0, -20.0, 13.0), (0.0, 0.0, 3.5)),
                    ("arriere", (14.0, 22.0, 12.0), (0.0, 1.0, 3.5))], skip=skip)


if __name__ == "__main__":
    main()
