"""Villa Frangipanier : villa contemporaine blanche à porte-à-faux et piscine (image du joueur, 1er décembre 2026),
sur une parcelle de 16 × 20 m (plan : tools/houses/villa_frangipanier_plan.py -> data/houses/villa_frangipanier.json).

À exécuter dans Blender : blender -b --factory-startup --python villa_frangipanier.py -- <dossier des aperçus>.
Ce qui vient de l'image : volumes blancs épais aux arêtes nettes ; étage en porte-à-faux au-dessus d'une terrasse
couverte ; loggia de l'étage fermée de persiennes verticales en bois, garde-corps vitré ; toit-terrasse de l'aile
basse à garde-corps vitré ; rez-de-chaussée vitré du sol au plafond sur le jardin, menuiseries bronze ; bloc habillé
de lames de bois ; piscine à margelles claires, plage carrelée, quatre transats ; pelouse et palmiers.
"""
import os
import sys

import bpy

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import commun  # noqa: E402
import locatif  # noqa: E402
from commun import Parts  # noqa: E402
from locatif import T  # noqa: E402

commun.PALETTE.update({
    "wall": "#F6F5F2", "frame": "#6B5E50", "glass": "#A5BEC6", "railglass": "#CFE5EB", "steel": "#B8BEC2",
    "wood": "#9A6A44", "wood_dark": "#7C5233", "slab": "#F8F8F6", "tile": "#ECEAE4", "coping": "#E7E2D8",
    "water": "#3CB8D6", "water_deep": "#2A97BA", "cushion": "#F2EFE8", "concrete": "#CFCBC4", "light": "#FFF1C9",
})
commun.GROUND.update({"slab": "MUR_enduit", "tile": "SOL_trottoir", "concrete": "SOL_trottoir"})
commun.TRANSPARENT.update({"railglass": 0.25})

LOT = locatif.Lot("villa_frangipanier")
X, Y = LOT.X, LOT.Y
HW, HD = LOT.HW, LOT.HD
LEVEL = 3.2
TOP = 2 * LEVEL

SIDES = [
    ("facade_0", "front", 0, True, 14, 3, 15, +1), ("arriere_0", "back", 0, True, 7, 3, 15, -1),
    ("gauche_0", "left", 0, False, 3, 7, 14, -1), ("droite_0", "right", 0, False, 15, 7, 14, +1),
    ("facade_1", "front", 1, True, 14, 1, 11, +1), ("arriere_1", "back", 1, True, 7, 1, 11, -1),
    ("gauche_1", "left", 1, False, 1, 7, 14, -1), ("droite_1", "right", 1, False, 11, 7, 14, +1),
]


class Style:
    def window_box(self, u0, u1, base, lv, name):
        if lv == 0 and name == "arriere":           # vitrage du sol au plafond
            return u0 + 0.02, u1 - 0.02, base + 0.05, base + 2.85
        if lv == 1 and name == "arriere":
            return u0 + 0.02, u1 - 0.02, base + 0.1, base + 2.6
        return u0 + 0.15, u1 - 0.15, base + 0.9, base + 2.4

    def window(self, b, wl, u0, u1, z0, z1, lv, name):
        locatif.glazing(b, wl, u0, u1, z0, z1, "frame", mullion=False)
        if lv == 1 and name == "arriere":           # persiennes verticales en bois devant la loggia
            k = 0
            while u0 + 0.06 + k * 0.16 < u1:
                u = u0 + 0.06 + k * 0.16
                wl.box(b, u - 0.03, u + 0.03, T / 2 + 0.25, T / 2 + 0.33, z0, z1, "wood")
                k += 1

    def door(self, b, wl, u0, u1, z0, z1, lv, name):
        if name == "arriere" and lv == 0:
            locatif.glazing(b, wl, u0 - 0.04, u1 + 0.04, z0 + 0.05, base_top(z0), "frame", mullion=False)
            return
        locatif.glazing(b, wl, u0, u1, z0, z1, "frame", mullion=False)
        if name == "facade":
            wl.box(b, u0 + 0.03, u1 - 0.03, -0.06, -0.03, z0, z1 - 0.03, "wood_dark")
            wl.box(b, u0 - 0.6, u1 + 0.6, T / 2, T / 2 + 1.0, 2.7, 2.85, "slab")       # auvent

    def dress(self, b, wl, u_a, u_b, base, lv, name, spans):
        pass


def base_top(z0):
    return z0 + 2.4


def volumes(p):
    """Épaisseurs blanches : dalles en débord, cadre du porte-à-faux, sous-face de la terrasse couverte, bloc de bois,
    garde-corps vitrés de la loggia et du toit-terrasse."""
    g = p.get("volumes_1", "front", 1, {"x": 6, "z": 14, "h": True, "level": 1})
    o = 0.3
    # Dalle haute de l'étage (épaisse), et rive basse en porte-à-faux.
    r = p.get("toit", "roof", 1)
    r.box(X(1) - T / 2 - o, Y(14) - T / 2 - o, TOP - 0.1, X(11) + T / 2 + o, Y(7) + T / 2 + o, TOP + 0.45, "slab")
    g.box(X(1) - T / 2 - o, Y(14) - T / 2 - o, LEVEL - 0.45, X(1) - T / 2, Y(7) + T / 2 + o, LEVEL + 0.05, "slab")
    g.box(X(1) - T / 2 - o, Y(7) + T / 2, LEVEL - 0.45, X(11) + T / 2 + o, Y(7) + T / 2 + o, LEVEL + 0.05, "slab")
    for x in (X(1) - T / 2 - o, X(11) + T / 2):                  # joues du cadre de la loggia (côté jardin)
        g.box(x, Y(7) + T / 2, LEVEL, x + o, Y(7) + T / 2 + 0.45, TOP, "slab")
    # Garde-corps vitré de la loggia (devant les persiennes).
    yy = Y(7) + T / 2 + 0.4
    g.box(X(1), yy - 0.012, LEVEL + 0.05, X(11), yy + 0.012, LEVEL + 1.0, "railglass")
    g.box(X(1), yy - 0.025, LEVEL + 1.0, X(11), yy + 0.025, LEVEL + 1.04, "steel")
    # Toit-terrasse de l'aile basse (x 11 à 15) : rive blanche, garde-corps vitré.
    t = p.get("terrasse_1", "front", 1, {"x": 13, "z": 14, "h": True, "level": 1})
    xa, xb, ya, yb = X(11), X(15) + T / 2, Y(14) - T / 2, Y(7) + T / 2
    t.box(xa, ya - 0.15, LEVEL - 0.4, xb + 0.15, yb + 0.15, LEVEL - 0.02, "slab")
    for a in ((xa, ya - 0.1, xb, ya - 0.07), (xa, yb + 0.07, xb, yb + 0.1), (xb + 0.07, ya - 0.1, xb + 0.1, yb + 0.1)):
        t.box(a[0], a[1], LEVEL + 0.03, a[2], a[3], LEVEL + 1.0, "railglass")
    for a in ((xa, ya - 0.11, xb + 0.11, ya - 0.06), (xa, yb + 0.06, xb + 0.11, yb + 0.11), (xb + 0.06, ya - 0.11, xb + 0.11, yb + 0.11)):
        t.box(a[0], a[1], LEVEL + 1.0, a[2], a[3], LEVEL + 1.04, "steel")
    # Terrasse couverte (x 1 à 3) : sous-face à spots ; bloc habillé de lames de bois sur le mur x = 3.
    s = p.get("terrasse_0", "decor", 0)
    s.box(X(1) - T / 2 - o, Y(14) - T / 2, LEVEL - 0.47, X(3) - T / 2, Y(7) + T / 2, LEVEL - 0.45, "slab")
    for y in (Y(9), Y(12)):
        s.box(X(2) - 0.08, y - 0.08, LEVEL - 0.49, X(2) + 0.08, y + 0.08, LEVEL - 0.47, "light")
    xw = X(3) - T / 2
    s.box(xw - 0.06, Y(10), 0.0, xw, Y(7) + T / 2 + 0.05, LEVEL - 0.47, "wood")
    z = 0.12
    while z < LEVEL - 0.5:
        s.box(xw - 0.07, Y(10), z, xw - 0.06, Y(7) + T / 2 + 0.05, z + 0.012, "wood_dark")
        z += 0.14
    s.box(X(1) - T / 2 - 0.05, Y(7) + T / 2 - 0.4, 0.0, X(1) - T / 2 + 0.3, Y(7) + T / 2 + 0.3, LEVEL - 0.45, "slab")  # poteau


def pool(g):
    """Piscine (cases x 5 à 12, z 2 à 5) : margelles claires, eau turquoise, marches ; plage carrelée et transats."""
    x0, x1, y0, y1 = X(5), X(12), Y(5), Y(2)
    c = 0.35
    for a in ((x0 - c, y0 - c, x1 + c, y0), (x0 - c, y1, x1 + c, y1 + c), (x0 - c, y0, x0, y1), (x1, y0, x1 + c, y1)):
        g.box(a[0], a[1], 0.0, a[2], a[3], 0.1, "coping")
    g.box(x0, y0, 0.0, x1, y1, 0.05, "water_deep")
    g.box(x0 + 0.15, y0 + 0.15, 0.05, x1 - 0.15, y1 - 0.15, 0.055, "water")
    for k in range(4):                                    # transats sur la plage, côté maison
        x = X(4) + k * 2.2
        y = Y(6.2)
        g.box(x, y - 0.95, 0.0, x + 0.7, y + 0.95, 0.28, "wood")
        g.box(x + 0.05, y - 0.9, 0.28, x + 0.65, y + 0.5, 0.36, "cushion")
        g.box(x + 0.05, y + 0.5, 0.3, x + 0.65, y + 0.9, 0.7, "cushion")


def lot(p):
    g = p.get("jardin", "decor", 0)
    g.box(-HW + 0.2, Y(7) + T / 2, 0.0, HW - 0.2, Y(1), 0.03, "tile")             # plage autour de la piscine
    commun.lawn(g, -HW + 0.3, Y(1) + 0.1, HW - 0.3, HD - 0.3, seed=61)
    pool(g)
    g.box(X(8), -HD, 0.0, X(12), Y(14) - T / 2, 0.035, "concrete")                # allée côté rue
    commun.lawn(g, -HW + 0.3, -HD + 0.4, X(7.9), Y(14) - 0.4, seed=62)
    commun.lawn(g, X(12.1), -HD + 0.4, HW - 0.3, Y(14) - 0.4, seed=63)
    for x, y, h in ((X(1), HD - 1.2, 5.0), (X(15), HD - 1.5, 4.4), (X(2), -HD + 2.0, 4.0), (X(14.5), -HD + 2.5, 3.6),
                    (X(0.6), Y(4), 3.2)):
        commun.palm(g, x, y, h)
    for x, y in ((X(3.5), -HD + 1.2), (X(14), Y(1.2)), (X(1), Y(5.5))):
        commun.shrub(g, x, y, 0.0, 0.55, seed=int(abs(x) * 9))
    H = 2.2
    gate0, gate1 = X(8), X(12)
    for a0, a1 in ((-HW, gate0 - 0.3), (gate1 + 0.3, HW)):
        g.box(a0, -HD, 0.0, a1, -HD + 0.22, H, "wall")
    for px in (gate0 - 0.3, gate1):
        g.box(px, -HD - 0.04, 0.0, px + 0.3, -HD + 0.26, H + 0.1, "slab")
    for wx in (-HW, HW - 0.22):                    # côtés : mur plein devant, muret bas côté jardin
        g.box(wx, -HD, 0.0, wx + 0.22, Y(7), H, "wall")
        g.box(wx, Y(7), 0.0, wx + 0.22, HD, 1.2, "wall")
    g.box(-HW, HD - 0.22, 0.0, HW, HD, 1.2, "wall")
    v = p.get("portail", "decor", 0)
    gy0, gy1 = -HD + 0.28, -HD + 0.35
    for k in range(14):
        z = 0.1 + k * 0.145
        v.box(gate0, gy0, z, gate1, gy1, z + 0.1, "wood_dark")
    p.gate("portail", -(gate1 - gate0 + 0.3), (gate0 + gate1) / 2, -HD, LOT.W, LOT.D, radius=2.6)


def main():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    coll = bpy.data.collections.get("villa_frangipanier") or bpy.data.collections.new("villa_frangipanier")
    if coll.name not in bpy.context.scene.collection.children:
        bpy.context.scene.collection.children.link(coll)
    parts = Parts(coll)
    locatif.facades(parts, LOT, None, 2, LEVEL, Style(), sides=SIDES)
    volumes(parts)
    lot(parts)
    skip = lambda w: (w.get("l", 0) == 0 and not w["h"] and w["x"] == 3) or (w.get("l", 0) == 1 and not w["h"] and w["x"] == 11)
    locatif.export(parts, "villa_frangipanier", "villa_frangipanier", (1, 15, 7, 14), LEVEL,
                   [("jardin", (-10.0, 26.0, 7.0), (0.0, 0.0, 3.0)),
                    ("trois_quarts", (-16.0, -20.0, 12.0), (0.0, 0.0, 3.5)),
                    ("rue", (0.0, -28.0, 5.0), (0.0, -2.0, 3.0))], skip=skip)


if __name__ == "__main__":
    main()
