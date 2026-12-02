"""Villa Orchidée : étage enveloppé de lames de bois sur un rez-de-chaussée vitré (image du joueur, 1er décembre
2026), sur une parcelle de 16 × 20 m (plan : tools/houses/villa_orchidee_plan.py -> data/houses/villa_orchidee.json).

À exécuter dans Blender : blender -b --factory-startup --python villa_orchidee.py -- <dossier des aperçus>.
Ce qui vient de l'image : rez-de-chaussée vitré du sol au plafond, fins poteaux d'acier gris ; dalle blanche mince en
débord ; étage habillé d'un brise-soleil continu de lames de bois blond horizontales, détaché de la façade, percé d'une
grande ouverture sur la loggia ; pergola de lames au-dessus de l'entrée ; longue piscine bleue, plage en bois,
tables et chaises pliantes en teck ; palmier, herbes hautes.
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
    "wall": "#EDEAE3", "wood": "#D2A86E", "wood_dark": "#A77C47", "frame": "#7E858A", "glass": "#A9C2CB",
    "slab": "#F4F3EF", "steel": "#8E959A", "deck": "#B98E5C", "coping": "#E5DFD3", "water": "#46B5E0",
    "water_deep": "#2E93C4", "concrete": "#CFCBC2", "light": "#FFF1C9",
})
commun.GROUND.update({"slab": "MUR_enduit", "deck": "MEUBLE_bois", "concrete": "SOL_trottoir"})

LOT = locatif.Lot("villa_orchidee")
X, Y = LOT.X, LOT.Y
HW, HD = LOT.HW, LOT.HD
LEVEL = 3.2
TOP = 2 * LEVEL
HOUSE = (1, 15, 8, 14)
SLAT_OFF = 0.4                 # écart entre la façade de l'étage et le brise-soleil


class Style:
    def window_box(self, u0, u1, base, lv, name):
        if lv == 0 and name in ("arriere", "facade"):
            return u0 + 0.02, u1 - 0.02, base + 0.05, base + 2.9
        return u0 + 0.1, u1 - 0.1, base + 0.6, base + 2.6

    def window(self, b, wl, u0, u1, z0, z1, lv, name):
        locatif.glazing(b, wl, u0, u1, z0, z1, "frame", mullion=False)

    def door(self, b, wl, u0, u1, z0, z1, lv, name):
        locatif.glazing(b, wl, u0 - 0.04, u1 + 0.04, z0 + 0.02, z0 + 2.9 if lv == 0 else z1, "frame", mullion=False)

    def dress(self, b, wl, u_a, u_b, base, lv, name, spans):
        if lv == 1:   # l'étage : enduit couleur bois derrière le brise-soleil
            locatif.strips(wl, b, u_a, u_b, base, base + LEVEL, T / 2, T / 2 + 0.004, "wood_dark", spans, pad=0.0)


def screen(p):
    """Brise-soleil de lames horizontales autour de l'étage (ouverture de la loggia côté piscine), dalle mince en
    débord entre les niveaux, toit plat."""
    g = p.get("brise_soleil_1", "front", 1, {"x": 8, "z": 14, "h": True, "level": 1})
    xa, xb = X(1) - T / 2 - SLAT_OFF, X(15) + T / 2 + SLAT_OFF
    ya, yb = Y(14) - T / 2 - SLAT_OFF, Y(8) + T / 2 + SLAT_OFF
    opening = (X(3), X(7), LEVEL + 0.5, LEVEL + 2.7)          # loggia côté piscine (y = yb)
    z = LEVEL + 0.08
    while z < TOP - 0.05:
        h = 0.06
        g.box(xa, ya, z, xb, ya + 0.04, z + h, "wood")                       # rue
        g.box(xa, ya, z, xa + 0.04, yb, z + h, "wood")                       # côtés
        g.box(xb - 0.04, ya, z, xb, yb, z + h, "wood")
        if opening[2] < z < opening[3]:                                       # piscine, autour de la loggia
            g.box(xa, yb - 0.04, z, opening[0], yb, z + h, "wood")
            g.box(opening[1], yb - 0.04, z, xb, yb, z + h, "wood")
        else:
            g.box(xa, yb - 0.04, z, xb, yb, z + h, "wood")
        z += 0.13
    for x in (xa, xb - 0.06):                                                  # montants d'angle
        for y in (ya, yb - 0.06):
            g.box(x, y, LEVEL, x + 0.06, y + 0.06, TOP, "wood_dark")
    for x0, x1, y0, y1 in ((xa, xb, ya, ya + SLAT_OFF + T / 2), (xa, xb, yb - SLAT_OFF - T / 2, yb),
                           (xa, xa + SLAT_OFF + T / 2, ya, yb), (xb - SLAT_OFF - T / 2, xb, ya, yb)):
        g.box(x0, y0, LEVEL - 0.02, x1, y1, LEVEL + 0.06, "wood_dark")        # passerelle entre façade et lames
    s = p.get("dalle_0", "front", 0, {"x": 8, "z": 14, "h": True, "level": 0})
    s.box(xa - 0.5, ya - 0.5, LEVEL - 0.22, xb + 0.5, yb + 0.5, LEVEL - 0.02, "slab")
    for x in (X(3), X(7), X(11)):
        for y in (ya - 0.25, yb + 0.25):
            s.box(x - 0.08, y - 0.08, LEVEL - 0.24, x + 0.08, y + 0.08, LEVEL - 0.22, "light")
    for k in range(8):                                                       # poteaux d'acier en avant des baies
        x = xa + 0.4 + k * (xb - xa - 0.8) / 7
        for y in (ya - 0.3, yb + 0.3):
            s.cylinder(x, y, 0.0, 0.05, LEVEL - 0.22, "steel", segments=10)
    r = p.get("toit", "roof", 1)
    r.box(xa - 0.1, ya - 0.1, TOP - 0.05, xb + 0.1, yb + 0.1, TOP + 0.25, "slab")
    # Pergola de lames au-dessus de l'entrée, côté rue (x 1 à 9, z 14 à 17).
    q = p.get("pergola", "roof", 1)
    py0, py1 = Y(17), ya - 0.1
    for k in range(30):
        x = X(1) + k * 0.27
        q.box(x, py0, TOP - 0.05, x + 0.07, py1, TOP + 0.12, "wood")
    q.box(X(1), py0, TOP - 0.2, X(9.1), py0 + 0.15, TOP - 0.05, "wood_dark")
    for x in (X(1) + 0.1, X(9)):
        q.cylinder(x, py0 + 0.08, 0.0, 0.06, TOP - 0.2, "steel", segments=10)


def pool(g):
    """Longue piscine (x 2 à 14, z 2 à 5), plage en bois, tables et chaises pliantes."""
    x0, x1, y0, y1 = X(2), X(14), Y(5), Y(2)
    g.box(-HW + 0.2, Y(8) + T / 2, 0.0, HW - 0.2, Y(1), 0.04, "deck")
    k = Y(1) + 0.15
    while k < Y(8) + T / 2:
        g.box(-HW + 0.2, k, 0.04, HW - 0.2, k + 0.01, 0.045, "wood_dark")
        k += 0.14
    c = 0.3
    for a in ((x0 - c, y0 - c, x1 + c, y0), (x0 - c, y1, x1 + c, y1 + c), (x0 - c, y0, x0, y1), (x1, y0, x1 + c, y1)):
        g.box(a[0], a[1], 0.0, a[2], a[3], 0.09, "coping")
    g.box(x0, y0, 0.0, x1, y1, 0.05, "water_deep")
    g.box(x0 + 0.15, y0 + 0.15, 0.05, x1 - 0.15, y1 - 0.15, 0.055, "water")
    for cx in (X(3), X(12.5)):                                   # tables et chaises pliantes en teck
        cy = Y(6.6)
        g.cylinder(cx, cy, 0.0, 0.04, 0.72, "wood_dark", segments=8)
        g.box(cx - 0.45, cy - 0.45, 0.72, cx + 0.45, cy + 0.45, 0.76, "wood")
        for dx, dy in ((-0.75, 0), (0.75, 0), (0, 0.75)):
            x, y = cx + dx, cy + dy
            g.box(x - 0.22, y - 0.22, 0.42, x + 0.22, y + 0.22, 0.46, "wood")
            for sx in (-0.18, 0.18):
                g.box(x + sx - 0.02, y - 0.2, 0.0, x + sx + 0.02, y + 0.2, 0.42, "wood_dark")
            g.box(x - 0.22, y + 0.18 if dy >= 0 else y - 0.22, 0.46, x + 0.22, y + 0.22 if dy >= 0 else y - 0.18, 0.9, "wood")


def lot(p):
    g = p.get("jardin", "decor", 0)
    pool(g)
    commun.lawn(g, -HW + 0.3, Y(1) + 0.05, HW - 0.3, HD - 0.3, seed=71)
    g.box(X(8), -HD, 0.0, X(12), Y(14) - T / 2, 0.035, "concrete")
    commun.lawn(g, X(12.1), -HD + 0.4, HW - 0.3, Y(14) - 0.6, seed=72)
    commun.lawn(g, -HW + 0.3, -HD + 0.4, X(7.9), Y(17) - 0.2, seed=73)
    commun.palm(g, X(15), Y(5.5), 5.2)
    commun.palm(g, X(14.5), -HD + 2.0, 4.0)
    for x in (X(1.5), X(4), X(6.5)):
        commun.shrub(g, x, -HD + 1.0, 0.0, 0.45, seed=int(abs(x) * 7))
    H = 2.0
    gate0, gate1 = X(8), X(12)
    for a0, a1 in ((-HW, gate0 - 0.3), (gate1 + 0.3, HW)):
        g.box(a0, -HD, 0.0, a1, -HD + 0.22, H, "wall")
    for px in (gate0 - 0.3, gate1):                     # piliers du portail : la clôture est fermée jusqu'au battant
        g.box(px, -HD - 0.04, 0.0, px + 0.3, -HD + 0.26, H + 0.1, "wall")
    for wx in (-HW, HW - 0.22):
        g.box(wx, -HD, 0.0, wx + 0.22, Y(8), H, "wall")
        g.box(wx, Y(8), 0.0, wx + 0.22, HD, 1.2, "wall")
    g.box(-HW, HD - 0.22, 0.0, HW, HD, 1.2, "wall")
    v = p.get("portail", "decor", 0)
    gy0, gy1 = -HD + 0.28, -HD + 0.35
    for k in range(14):
        z = 0.1 + k * 0.13
        v.box(gate0, gy0, z, gate1, gy1, z + 0.07, "wood")
    for x in (gate0, gate1 - 0.06):
        v.box(x, gy0 - 0.01, 0.0, x + 0.06, gy1 + 0.01, H, "steel")
    p.gate("portail", -(gate1 - gate0 + 0.3), (gate0 + gate1) / 2, -HD, LOT.W, LOT.D, radius=2.6)


def main():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    coll = bpy.data.collections.get("villa_orchidee") or bpy.data.collections.new("villa_orchidee")
    if coll.name not in bpy.context.scene.collection.children:
        bpy.context.scene.collection.children.link(coll)
    parts = Parts(coll)
    locatif.facades(parts, LOT, HOUSE, 2, LEVEL, Style())
    screen(parts)
    lot(parts)
    locatif.export(parts, "villa_orchidee", "villa_orchidee", HOUSE, LEVEL,
                   [("jardin", (-10.0, 26.0, 6.0), (0.0, 0.0, 3.0)),
                    ("trois_quarts", (-16.0, -20.0, 12.0), (0.0, 0.0, 3.5)),
                    ("rue", (0.0, -28.0, 5.0), (0.0, -2.0, 3.0))])


if __name__ == "__main__":
    main()
