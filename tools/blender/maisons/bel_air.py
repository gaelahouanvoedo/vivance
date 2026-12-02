"""Résidence Bel-Air : immeuble locatif R+2 crème (photo du joueur, 1er décembre 2026, docs/references/immeuble_creme.png),
sur une parcelle de 21 × 18 m (plan : tools/houses/bel_air_plan.py -> data/houses/bel_air.json).

À exécuter dans Blender : blender -b --factory-startup --python bel_air.py -- <dossier des aperçus>.
Ce qui vient de la photo : façade en pierre de taille crème à joints horizontaux (bossages), bandeaux d'étage ; volets
gris à lames de part et d'autre des fenêtres ; balcons arrondis à garde-corps en fer forgé noir, jardinières fleuries ;
entrée vitrée à cadre gris foncé sous une marquise, deux hublots de part et d'autre, descentes d'eau grises ; toit plat
à corniche et garde-corps. Les ouvertures sont lues dans le plan du jeu.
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
from locatif import T, Wall, strips  # noqa: E402

commun.PALETTE.update({
    "wall": "#EEE6D4", "groove": "#D9CEB8", "band": "#F3ECDD", "cornice": "#F1EADB", "plinth": "#D8CDB8",
    "sill": "#E6DCC8", "frame": "#F4F2EE", "entry": "#4B5056", "shutter": "#8E918E", "shutter_dark": "#767976",
    "iron": "#25272A", "slab": "#EFE8DA", "porthole": "#3C4850", "pipe": "#8B8F93", "glass": "#9DB7C4",
    "planter": "#3B3D3F", "flower": "#C8323F", "leaf": "#4E7A3A", "paving": "#CFC8BC", "paving_dark": "#BDB5A8",
    "light": "#FFF1C9",
})
commun.GROUND.update({"band": "MUR_enduit", "groove": "MUR_enduit", "sill": "MUR_pierre", "slab": "MUR_enduit"})

LOT = locatif.Lot("bel_air")
X, Y = LOT.X, LOT.Y
HOUSE = (2, 19, 4, 15)
LEVELS, LEVEL = 3, 3.0
BALCONIES = ((3, 8), (13, 18))   # cases x des balcons (dalle de z 15 à 16, étages)


class Style:
    def window(self, b, wl, u0, u1, z0, z1, lv, name):
        locatif.glazing(b, wl, u0, u1, z0, z1, "frame", transom=z1 - 0.45)
        wl.box(b, u0 - 0.07, u1 + 0.07, T / 2 - 0.02, T / 2 + 0.06, z0 - 0.06, z0, "sill")
        # Volets battants gris à lames, ouverts contre la façade.
        w = (u1 - u0) / 2
        for a0, a1 in ((u0 - w - 0.02, u0 - 0.02), (u1 + 0.02, u1 + w + 0.02)):
            wl.box(b, a0, a1, T / 2 + 0.01, T / 2 + 0.035, z0 - 0.02, z1 + 0.02, "shutter")
            z = z0 + 0.06
            while z < z1 - 0.06:
                wl.box(b, a0 + 0.04, a1 - 0.04, T / 2 + 0.035, T / 2 + 0.045, z, z + 0.022, "shutter_dark")
                z += 0.1
        # Petit garde-corps de fer forgé devant la fenêtre (comme sur la photo).
        if lv > 0:
            for zz in (z0 + 0.02, z0 + 0.42):
                wl.box(b, u0, u1, T / 2 + 0.07, T / 2 + 0.09, zz, zz + 0.025, "iron")
            k = 0
            while u0 + 0.06 + k * 0.1 < u1 - 0.04:
                u = u0 + 0.06 + k * 0.1
                wl.box(b, u, u + 0.015, T / 2 + 0.072, T / 2 + 0.088, z0 + 0.02, z0 + 0.44, "iron")
                k += 1

    def door(self, b, wl, u0, u1, z0, z1, lv, name):
        entrance = name == "facade" and lv == 0
        locatif.glazing(b, wl, u0, u1, z0, z1, "entry" if entrance else "frame", mullion=not entrance, transom=z1 - 0.4)
        if entrance:
            # Encadrement gris foncé en saillie, marquise, applique et plaque des sonnettes.
            for a0, a1 in ((u0 - 0.14, u0), (u1, u1 + 0.14)):
                wl.box(b, a0, a1, T / 2, T / 2 + 0.08, 0.0, z1 + 0.14, "entry")
            wl.box(b, u0 - 0.14, u1 + 0.14, T / 2, T / 2 + 0.08, z1, z1 + 0.14, "entry")
            wl.box(b, u0 - 0.9, u1 + 0.9, T / 2, T / 2 + 1.1, 2.62, 2.74, "slab")
            wl.box(b, u0 - 0.9, u1 + 0.9, T / 2 + 1.08, T / 2 + 1.12, 2.58, 2.76, "entry")
            wl.box(b, u1 + 0.25, u1 + 0.37, T / 2, T / 2 + 0.03, 1.15, 1.45, "pipe")
            wl.box(b, u0 - 0.4, u0 - 0.28, T / 2, T / 2 + 0.08, 2.2, 2.38, "light")

    def dress(self, b, wl, u_a, u_b, base, lv, name, spans):
        holes = [(s[0] - 0.5, s[1] + 0.5, s[2] - 0.1, s[3] + 0.05) for s in spans]   # fenêtre et ses volets
        # Bossages : joints horizontaux tous les 50 cm (pierre de taille), interrompus aux ouvertures et aux volets.
        z = base + 0.5
        while z < base + LEVEL - 0.3:
            strips(wl, b, u_a, u_b, z, z + 0.025, T / 2, T / 2 + 0.006, "groove", holes, pad=0.0)
            z += 0.5
        if lv == 0:
            strips(wl, b, u_a, u_b, 0.0, 0.45, T / 2, T / 2 + 0.03, "plinth", [(s[0], s[1], s[2], s[3]) for s in spans])
        if lv < LEVELS - 1:
            wl.box(b, u_a - 0.04, u_b + 0.04, T / 2, T / 2 + 0.07, base + LEVEL - 0.2, base + LEVEL, "band")
        if name == "facade" and lv == 0:
            for c in (9.5, 11.5):                     # hublots de part et d'autre de l'entrée
                wl.disc(b, X(c), 1.45, 0.42, T / 2, T / 2 + 0.05, "frame")
                wl.disc(b, X(c), 1.45, 0.33, T / 2 + 0.03, T / 2 + 0.07, "porthole")
                wl.disc(b, X(c), 1.45, 0.05, T / 2 + 0.06, T / 2 + 0.09, "frame", segments=10)
        if name == "facade":
            for u in (X(9) + 0.12, X(12) - 0.12):     # descentes d'eau grises
                x, y = wl.point(u, T / 2 + 0.08)
                b.cylinder(x, y, base, 0.05, LEVEL, "pipe", segments=10)


def balconies(p):
    """Balcons arrondis des étages : dalle à nez arrondi, garde-corps de fer forgé noir, jardinières au 1er."""
    front = Y(15) - T / 2
    for lv in range(1, LEVELS):
        g = p.get(f"balcons_{lv}", "front", lv, {"x": 8, "z": 15, "h": True, "level": lv})
        base = lv * LEVEL
        for a, c in BALCONIES:
            x0, x1 = X(a) - 0.05, X(c) + 0.05
            y0, y1 = Y(16) - 0.15, front
            r = 0.6
            g.box(x0 + r, y0, base - 0.24, x1 - r, y1, base - 0.02, "slab")
            g.box(x0, y0 + r, base - 0.24, x1, y1, base - 0.02, "slab")
            for cx in (x0 + r, x1 - r):
                g.cylinder(cx, y0 + r, base - 0.24, r, 0.22, "slab", segments=24)
            g.box(x0 + 0.1, y0 + 0.1, base - 0.3, x1 - 0.1, y1, base - 0.24, "groove")   # sous-face moulurée
            pts = [(x0, y1)] + [(x0 + r - r * math.cos(math.pi / 2 * k / 7), y0 + r - r * math.sin(math.pi / 2 * k / 7)) for k in range(8)] \
                + [(x1 - r + r * math.sin(math.pi / 2 * k / 7), y0 + r - r * math.cos(math.pi / 2 * k / 7)) for k in range(8)] + [(x1, y1)]
            for (ax, ay), (bx, by) in zip(pts, pts[1:]):
                length = math.hypot(bx - ax, by - ay)
                if length < 1e-3:
                    continue
                yaw = math.atan2(by - ay, bx - ax)
                mx, my = (ax + bx) / 2, (ay + by) / 2
                for z, h, w in ((base + 1.0, 0.045, 0.06), (base + 0.82, 0.025, 0.03), (base + 0.12, 0.025, 0.03)):
                    g.oriented_box(Matrix.Translation((mx, my, z)) @ Matrix.Rotation(yaw, 4, "Z")
                                   @ Matrix.Diagonal((length + 0.02, w, h, 1.0)), "iron")
                k = max(1, int(length / 0.11))
                for j in range(k):
                    t = (j + 0.5) / k
                    x, y = ax + (bx - ax) * t, ay + (by - ay) * t
                    g.box(x - 0.01, y - 0.01, base + 0.12, x + 0.01, y + 0.01, base + 1.0, "iron")
                    if j % 4 == 2:     # volutes : losanges ajourés dans la frise haute
                        g.oriented_box(Matrix.Translation((x, y, base + 0.68)) @ Matrix.Rotation(yaw, 4, "Z")
                                       @ Matrix.Rotation(math.pi / 4, 4, "Y") @ Matrix.Diagonal((0.16, 0.02, 0.16, 1.0)), "iron")
            if lv == 1:                # jardinières fleuries accrochées au garde-corps
                for f in (0.2, 0.5, 0.8):
                    x = x0 + r + (x1 - x0 - 2 * r) * f
                    g.box(x - 0.3, y0 + 0.04, base + 0.8, x + 0.3, y0 + 0.24, base + 0.98, "planter")
                    for k in range(5):
                        g.sphere(x - 0.24 + k * 0.12, y0 + 0.14, base + 1.02, 0.07, "leaf" if k % 2 else "flower")


def roof(p):
    """Toit plat : dalle, corniche moulurée, acrotère crème surmonté d'un garde-corps de fer forgé."""
    r = p.get("toit", "roof", LEVELS - 1)
    top = LEVELS * LEVEL
    xa, xb = X(HOUSE[0]) - T / 2, X(HOUSE[1]) + T / 2
    ya, yb = Y(HOUSE[3]) - T / 2, Y(HOUSE[2]) + T / 2
    r.box(xa, ya, top - 0.12, xb, yb, top, "slab")
    r.box(xa - 0.18, ya - 0.18, top - 0.3, xb + 0.18, yb + 0.18, top - 0.12, "cornice")
    r.box(xa - 0.1, ya - 0.1, top - 0.12, xb + 0.1, yb + 0.1, top + 0.05, "cornice")
    for a in ((xa, ya, xb, ya + 0.22), (xa, yb - 0.22, xb, yb), (xa, ya, xa + 0.22, yb), (xb - 0.22, ya, xb, yb)):
        r.box(a[0], a[1], top, a[2], a[3], top + 0.55, "wall")
        r.box(a[0] - 0.03, a[1] - 0.03, top + 0.55, a[2] + 0.03, a[3] + 0.03, top + 0.62, "cornice")
    # Garde-corps de fer forgé sur l'acrotère de la façade.
    y = ya + 0.11
    r.box(xa, y - 0.02, top + 1.15, xb, y + 0.02, top + 1.19, "iron")
    x = xa + 0.1
    while x < xb - 0.05:
        r.box(x - 0.01, y - 0.01, top + 0.62, x + 0.01, y + 0.01, top + 1.15, "iron")
        x += 0.12
    # Édicule de la cage d'escalier et ventilations.
    r.box(X(9), Y(9), top, X(12), Y(4) + T / 2, top + 2.3, "wall")
    r.box(X(9) - 0.1, Y(9) - 0.1, top + 2.3, X(12) + 0.1, Y(4) + T / 2 + 0.1, top + 2.42, "cornice")
    for x in (X(5), X(16)):
        r.box(x - 0.3, Y(6) - 0.3, top, x + 0.3, Y(6) + 0.3, top + 0.7, "pipe")


def lot(p):
    """Abords : dallage clair, allée de l'entrée, pelouses devant et derrière, buissons taillés."""
    g = p.get("jardin", "decor", 0)
    hw, hd = LOT.HW, LOT.HD
    g.box(-hw, -hd, 0.0, hw, hd, 0.02, "paving")
    front = Y(15) - T / 2
    g.box(X(9.6), -hd, 0.02, X(11.4), front, 0.03, "paving_dark")            # allée de l'entrée
    for x0, x1 in ((-hw + 0.3, X(9.4)), (X(11.6), hw - 0.3)):
        commun.lawn(g, x0, -hd + 0.3, x1, front - 0.5, seed=int(abs(x0) * 7))
        for k in range(4):
            commun.shrub(g, x0 + 0.6 + k * (x1 - x0 - 1.2) / 3, front - 0.35, 0.0, 0.35, seed=k + int(abs(x0)))
    back = Y(4) + T / 2
    commun.lawn(g, -hw + 0.3, back + 0.5, hw - 0.3, hd - 0.3, seed=11)


def main():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    coll = bpy.data.collections.get("bel_air") or bpy.data.collections.new("bel_air")
    if coll.name not in bpy.context.scene.collection.children:
        bpy.context.scene.collection.children.link(coll)
    parts = Parts(coll)
    locatif.facades(parts, LOT, HOUSE, LEVELS, LEVEL, Style())
    balconies(parts)
    roof(parts)
    lot(parts)
    locatif.export(parts, "bel_air", "bel_air", HOUSE, LEVEL,
                   [("face", (0.0, -30.0, 6.0), (0.0, -4.0, 4.5)),
                    ("trois_quarts", (-17.0, -22.0, 13.0), (0.0, 0.0, 4.5)),
                    ("arriere", (14.0, 24.0, 13.0), (0.0, 1.0, 4.5))])


if __name__ == "__main__":
    main()
