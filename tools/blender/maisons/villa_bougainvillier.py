"""Villa Bougainvillier : villa R+1 orangée (photo du joueur, 1er décembre 2026), sur une parcelle de 16 × 20 m
(plan : tools/houses/villa_bougainvillier_plan.py -> data/houses/villa_bougainvillier.json).

À exécuter dans Blender : blender -b --factory-startup --python villa_bougainvillier.py -- <dossier des aperçus>.
Ce qui vient de la photo : étage en enduit orangé, rez-de-chaussée taupe ; balcon filant sur dalle taupe, garde-corps
en verre vert d'eau à main courante noire aux deux bouts, barreaudage noir au milieu ; fenêtres noires à persiennes ;
grande baie du séjour fermée par une grille accordéon ; porte d'entrée saumon ; climatiseurs ; rive du toit en brisis
habillé de pierres plates ; perron carrelé ; allée goudronnée, pelouse, palmier ; mur de clôture orangé.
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
from locatif import T, strips  # noqa: E402

commun.PALETTE.update({
    "wall": "#DD8C57", "taupe": "#8C7868", "frame": "#1F2123", "glass": "#8FA9B4", "railglass": "#A8D8C8",
    "door": "#D9826F", "grille": "#5C5F62", "slab": "#E9E4DC", "stone_roof": "#8F7C68", "stone_dark": "#6E5E4E",
    "ac": "#ECECE8", "asphalt": "#5E6062", "paving": "#D9D5CD", "light": "#FFF1C9", "gravel": "#B9AFA2",
})
commun.GROUND.update({"taupe": "MUR_enduit", "slab": "MUR_enduit", "stone_roof": "MUR_pierre", "stone_dark": "MUR_pierre",
                      "asphalt": "SOL_asphalte", "paving": "SOL_trottoir"})
commun.TRANSPARENT.update({"railglass": 0.35})

LOT = locatif.Lot("villa_bougainvillier")
X, Y = LOT.X, LOT.Y
HW, HD = LOT.HW, LOT.HD
LEVEL = 3.1
HOUSE = (1, 15, 4, 12)
TOP = 2 * LEVEL


class Style:
    def window_box(self, u0, u1, base, lv, name):
        if lv == 0 and name == "facade" and u1 <= X(7) + 0.01:      # grande baie du séjour, d'un seul tenant
            return u0, u1, base + 0.15, base + 2.6
        return u0 + 0.15, u1 - 0.15, base + 0.95, base + 2.25

    def window(self, b, wl, u0, u1, z0, z1, lv, name):
        if lv == 0 and name == "facade" and z0 < 0.5:
            locatif.glazing(b, wl, u0, u1, z0, z1, "frame", mullion=False)
            # Grille accordéon devant la baie : montants et croisillons en losanges.
            for k in range(8):
                u = u0 + (k + 0.5) * (u1 - u0) / 8
                wl.box(b, u - 0.012, u + 0.012, T / 2 + 0.03, T / 2 + 0.05, z0, z1, "grille")
            n = 6
            for j in range(n):
                z = z0 + (j + 0.5) * (z1 - z0) / n
                x, y = wl.point((u0 + u1) / 2, T / 2 + 0.06)
                for s in (-1, 1):   # croisillons (la baie est sur la façade, le long de X)
                    b.oriented_box(Matrix.Translation((x, y, z)) @ Matrix.Rotation(s * 0.38, 4, "Y")
                                   @ Matrix.Diagonal((u1 - u0, 0.012, 0.018, 1.0)), "grille")
            wl.box(b, u0, u1, T / 2, T / 2 + 0.08, z1, z1 + 0.12, "grille")       # coffre de la grille
            return
        locatif.glazing(b, wl, u0, u1, z0, z1, "frame", mullion=False)
        z = z0 + 0.08
        while z < z1 - 0.06:                                                     # persiennes noires
            wl.box(b, u0 + 0.05, u1 - 0.05, -0.012, 0.012, z, z + 0.035, "frame")
            z += 0.09
        wl.box(b, u0 - 0.05, u1 + 0.05, T / 2 - 0.02, T / 2 + 0.05, z0 - 0.05, z0, "slab")

    def door(self, b, wl, u0, u1, z0, z1, lv, name):
        if lv == 0:
            wl.box(b, u0 + 0.03, u1 - 0.03, -0.06, -0.03, z0, z1 - 0.03, "door")
            locatif.glazing(b, wl, u0, u1, z0, z1, "frame", mullion=False)
        else:
            locatif.glazing(b, wl, u0, u1, z0, z1, "frame", mullion=True)

    def dress(self, b, wl, u_a, u_b, base, lv, name, spans):
        if lv == 0:   # rez-de-chaussée taupe
            strips(wl, b, u_a, u_b, base, base + LEVEL, T / 2, T / 2 + 0.006, "taupe", spans, pad=0.0)


def balcony(p):
    """Balcon filant (z 12 à 13) : dalle taupe, verre aux deux bouts, barreaudage noir au milieu ; perron dessous."""
    g = p.get("balcon_1", "front", 1, {"x": 8, "z": 13, "h": True, "level": 1})
    base = LEVEL
    y0, y1 = Y(13) - 0.05, Y(12) - T / 2
    g.box(X(1) - T / 2, y0, base - 0.3, X(15) + T / 2, y1, base - 0.02, "taupe")
    ry = y0 + 0.06
    for a, c in ((X(1) - T / 2 + 0.05, X(7)), (X(11), X(15) + T / 2 - 0.05)):
        g.box(a, ry - 0.012, base + 0.05, c, ry + 0.012, base + 1.0, "railglass")
        g.box(a, ry - 0.03, base + 1.0, c, ry + 0.03, base + 1.05, "frame")
        for x in (a, c - 0.04):
            g.box(x, ry - 0.025, base, x + 0.04, ry + 0.025, base + 1.05, "frame")
    g.box(X(7), ry - 0.03, base + 1.0, X(11), ry + 0.03, base + 1.05, "frame")
    g.box(X(7), ry - 0.02, base + 0.08, X(11), ry + 0.02, base + 0.11, "frame")
    x = X(7) + 0.06
    while x < X(11) - 0.03:
        g.box(x - 0.01, ry - 0.01, base + 0.08, x + 0.01, ry + 0.01, base + 1.0, "frame")
        x += 0.11
    for a in (X(1) - T / 2 + 0.03, X(15) + T / 2 - 0.03):                  # verre sur les côtés
        g.box(a - 0.012, y0 + 0.05, base + 0.05, a + 0.012, y1, base + 1.0, "railglass")
    # Climatiseurs sur la façade de l'étage.
    for u in (X(7.5), X(12.5)):
        g.box(u - 0.4, Y(12) - T / 2 - 0.28, base + 2.2, u + 0.4, Y(12) - T / 2, base + 2.75, "ac")
    # Perron (rez-de-chaussée) : dalle carrelée basse et sa marche.
    r = p.get("perron", "decor", 0)
    r.box(X(1) - 0.3, Y(14), 0.0, X(15) + 0.3, Y(12), 0.04, "paving")
    r.box(X(1) - 0.3, Y(14) - 0.35, 0.0, X(15) + 0.3, Y(14), 0.02, "paving")
    for x in (X(3), X(8.5), X(13)):
        r.box(x - 0.1, Y(12.6) - 0.1, LEVEL - 0.32, x + 0.1, Y(12.6) + 0.1, LEVEL - 0.3, "light")


def roof(p):
    """Toit plat derrière un brisis habillé de pierres plates (rangs alternés), débord sur la façade."""
    r = p.get("toit", "roof", 1)
    o = 0.7
    xa, xb = X(1) - T / 2 - o, X(15) + T / 2 + o
    ya, yb = Y(13) - 0.1, Y(4) + T / 2 + o
    inset, h = 0.9, 1.0
    r.box(X(1) - T / 2, Y(12) - T / 2, TOP - 0.15, X(15) + T / 2, Y(4) + T / 2, TOP, "slab")        # dalle
    r.box(xa, ya, TOP - 0.3, xb, yb, TOP - 0.05, "slab")                                              # sous-face
    outer = [(xa, ya), (xb, ya), (xb, yb), (xa, yb)]
    inner = [(xa + inset, ya + inset), (xb - inset, ya + inset), (xb - inset, yb - inset), (xa + inset, yb - inset)]
    bm = bmesh.new()
    lo = [bm.verts.new((x, y, TOP - 0.05)) for x, y in outer]
    hi = [bm.verts.new((x, y, TOP - 0.05 + h)) for x, y in inner]
    for i in range(4):
        j = (i + 1) % 4
        bm.faces.new((lo[i], lo[j], hi[j], hi[i]))
    bm.faces.new(list(reversed(hi)))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    r._merge(bm, "stone_roof")
    # Rangs de pierres : lignes plus sombres sur chaque pan, décalées d'un rang à l'autre.
    rows = 6
    for i in range(4):
        j = (i + 1) % 4
        a0, a1 = Vector((*outer[i], TOP - 0.05)), Vector((*outer[j], TOP - 0.05))
        b0, b1 = Vector((*inner[i], TOP - 0.05 + h)), Vector((*inner[j], TOP - 0.05 + h))
        for k in range(1, rows):
            f = k / rows
            p0, p1 = a0.lerp(b0, f), a1.lerp(b1, f)
            mid, length = (p0 + p1) / 2, (p1 - p0).length
            yaw = math.atan2((p1 - p0).y, (p1 - p0).x)
            r.oriented_box(Matrix.Translation(mid) @ Matrix.Rotation(yaw, 4, "Z") @ Matrix.Diagonal((length, 0.06, 0.04, 1.0)), "stone_dark")
            # joints verticaux
            n = int(length / 0.45)
            for m in range(n):
                q = p0.lerp(p1, (m + (0.5 if k % 2 else 0.0)) / max(1, n))
                r.box(q.x - 0.02, q.y - 0.02, q.z, q.x + 0.02, q.y + 0.02, q.z + h / rows * 0.9, "stone_dark")


def lot(p):
    """Allée goudronnée à gauche, pelouse, palmier, clôture orangée, portail coulissant."""
    g = p.get("jardin", "decor", 0)
    front = Y(14) - 0.35
    g.box(-HW, -HD, 0.0, X(5), Y(12) - T / 2, 0.03, "asphalt")
    g.box(-HW, Y(4) + T / 2, 0.0, HW, HD, 0.02, "gravel")
    commun.lawn(g, X(5) + 0.1, -HD + 0.4, HW - 0.3, front - 0.1, seed=51)
    commun.lawn(g, -HW + 0.3, Y(4) + 0.6, HW - 0.3, HD - 0.3, seed=52)
    commun.palm(g, X(10), -HD + 3.2, 3.6)
    commun.shrub(g, X(5.5), front - 0.5, 0.0, 0.35, seed=53)
    commun.shrub(g, X(14.5), -HD + 1.0, 0.0, 0.6, seed=54)
    H = 2.2
    gate0, gate1 = -HW + 0.25, X(5)
    for a0, a1 in ((gate1 + 0.3, HW),):
        g.box(a0, -HD, 0.0, a1, -HD + 0.22, H, "wall")
        g.box(a0, -HD - 0.03, H, a1, -HD + 0.25, H + 0.06, "taupe")
    g.box(gate1, -HD - 0.05, 0.0, gate1 + 0.3, -HD + 0.27, H + 0.2, "taupe")
    for wx in (-HW, HW - 0.22):
        g.box(wx, -HD, 0.0, wx + 0.22, HD, H, "wall")
    g.box(-HW, HD - 0.22, 0.0, HW, HD, H, "wall")
    v = p.get("portail", "decor", 0)
    gy0, gy1 = -HD + 0.28, -HD + 0.35
    for k in range(13):
        z = 0.12 + k * 0.15
        v.box(gate0, gy0, z, gate1, gy1, z + 0.1, "frame")
    for x in (gate0, gate1 - 0.06):
        v.box(x, gy0 - 0.01, 0.06, x + 0.06, gy1 + 0.01, H - 0.05, "frame")
    p.gate("portail", gate1 - gate0 + 0.3, (gate0 + gate1) / 2, -HD, LOT.W, LOT.D, radius=2.6)


def main():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    coll = bpy.data.collections.get("villa_bougainvillier") or bpy.data.collections.new("villa_bougainvillier")
    if coll.name not in bpy.context.scene.collection.children:
        bpy.context.scene.collection.children.link(coll)
    parts = Parts(coll)
    locatif.facades(parts, LOT, HOUSE, 2, LEVEL, Style())
    balcony(parts)
    roof(parts)
    lot(parts)
    locatif.export(parts, "villa_bougainvillier", "villa_bougainvillier", HOUSE, LEVEL,
                   [("face", (0.0, -28.0, 5.0), (0.0, -2.0, 3.5)),
                    ("trois_quarts", (-16.0, -20.0, 12.0), (0.0, 0.0, 3.5)),
                    ("arriere", (14.0, 22.0, 12.0), (0.0, 1.0, 3.5))])


if __name__ == "__main__":
    main()
