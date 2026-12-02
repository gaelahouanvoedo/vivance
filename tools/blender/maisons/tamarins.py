"""Résidence des Tamarins : petit immeuble locatif R+1 en crépi ocre (photo du joueur, 1er décembre 2026,
docs/references/immeuble_ocre.png), sur une parcelle de 21 × 18 m (plan : tools/houses/tamarins_plan.py ->
data/houses/tamarins.json).

À exécuter dans Blender : blender -b --factory-startup --python tamarins.py -- <dossier des aperçus>.
Ce qui vient de la photo : crépi ocre, panneaux rouges sous et au-dessus des fenêtres de l'étage (jusqu'à l'avant-toit),
fenêtres blanches (volets roulants à moitié baissés sur certaines), grilles blanches devant les fenêtres du
rez-de-chaussée, entrée centrale vitrée dans un encadrement de pierre claire, perron et ses murets, soubassement plus
sombre, toit à deux pans en tuiles canal rouges à génoise blanche. Les ouvertures sont lues dans le plan du jeu.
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
    "wall": "#D6A46A", "red_band": "#B3463A", "plinth": "#C2915A", "stone": "#E4D3B4", "frame": "#F3F1EC",
    "grille": "#F5F5F2", "roller": "#ECEBE6", "sill": "#E9DDC7", "tile": "#B4553D", "tile_dark": "#97432F",
    "trim": "#F0E9DC", "glass": "#97B1BE", "metal": "#8A8F93", "asphalt": "#77787A", "paving": "#C9BEAE",
    "light": "#FFF1C9", "mailbox": "#5D6E63",
})
commun.GROUND.update({"red_band": "MUR_enduit", "stone": "MUR_pierre", "sill": "MUR_pierre",
                      "tile": "TOIT_tuiles", "tile_dark": "TOIT_tuiles", "asphalt": "SOL_asphalte"})

LOT = locatif.Lot("tamarins")
X, Y = LOT.X, LOT.Y
HOUSE = (2, 19, 4, 15)
LEVELS, LEVEL = 2, 3.0


class Style:
    def window(self, b, wl, u0, u1, z0, z1, lv, name):
        locatif.glazing(b, wl, u0, u1, z0, z1, "frame")
        wl.box(b, u0 - 0.06, u1 + 0.06, T / 2 - 0.02, T / 2 + 0.05, z0 - 0.05, z0, "sill")
        if int(round((u0 + 20) * 3)) % 3 == 0:          # volet roulant à moitié baissé (comme à l'étage de la photo)
            wl.box(b, u0 + 0.05, u1 - 0.05, -0.005, 0.0, z1 - 0.55, z1 - 0.05, "roller")
            z = z1 - 0.53
            while z < z1 - 0.06:
                wl.box(b, u0 + 0.05, u1 - 0.05, 0.0, 0.006, z, z + 0.01, "sill")
                z += 0.06
        if lv == 0:   # grille blanche à barreaux, posée devant la baie
            g0, g1 = u0 - 0.06, u1 + 0.06
            k = 0
            while g0 + 0.05 + k * 0.11 < g1 - 0.03:
                u = g0 + 0.05 + k * 0.11
                wl.box(b, u, u + 0.018, T / 2 + 0.03, T / 2 + 0.048, z0 - 0.04, z1 + 0.04, "grille")
                k += 1
            for zz in (z0 - 0.04, z0 + 0.12, (z0 + z1) / 2, z1 + 0.02):
                wl.box(b, g0, g1, T / 2 + 0.02, T / 2 + 0.05, zz, zz + 0.025, "grille")
            for zz in (z0 + 0.12, (z0 + z1) / 2):       # petites ondes entre les traverses du bas
                for j in range(int((g1 - g0) / 0.22)):
                    u = g0 + 0.11 + j * 0.22
                    wl.box(b, u - 0.05, u + 0.05, T / 2 + 0.035, T / 2 + 0.05, zz + 0.08, zz + 0.1, "grille")

    def door(self, b, wl, u0, u1, z0, z1, lv, name):
        locatif.glazing(b, wl, u0, u1, z0, z1, "frame", mullion=False, transom=z1 - 0.45)
        if name == "facade" and lv == 0:
            # Encadrement de pierre claire (pilastres, linteau), perron, murets, applique, boîtes aux lettres.
            for a0, a1 in ((u0 - 0.42, u0), (u1, u1 + 0.42)):
                wl.box(b, a0, a1, T / 2, T / 2 + 0.14, 0.0, 2.75, "stone")
            wl.box(b, u0 - 0.5, u1 + 0.5, T / 2, T / 2 + 0.2, 2.75, 2.92, "stone")
            wl.box(b, u0 - 0.5, u1 + 0.5, T / 2, T / 2 + 1.5, 0.0, 0.04, "stone")             # palier du perron
            for a0, a1 in ((u0 - 0.62, u0 - 0.46), (u1 + 0.46, u1 + 0.62)):                  # murets
                wl.box(b, a0, a1, T / 2, T / 2 + 1.5, 0.0, 0.55, "wall")
                wl.box(b, a0 - 0.02, a1 + 0.02, T / 2, T / 2 + 1.52, 0.55, 0.6, "stone")
            wl.box(b, u1 + 0.1, u1 + 0.25, T / 2 + 0.14, T / 2 + 0.17, 1.35, 1.5, "metal")    # interphone
            wl.box(b, u0 - 0.36, u0 - 0.22, T / 2 + 0.14, T / 2 + 0.22, 2.3, 2.46, "light")

    def dress(self, b, wl, u_a, u_b, base, lv, name, spans):
        if lv == 0:
            strips(wl, b, u_a, u_b, 0.0, 0.5, T / 2, T / 2 + 0.025, "plinth", spans, pad=0.02)
        if lv == 1 and name in ("facade", "arriere"):
            # Panneaux rouges : sous l'allège jusqu'au plancher, et du linteau jusqu'à l'avant-toit.
            for u0, u1, z0, z1 in spans:
                a0, a1 = u0 - 0.32, u1 + 0.32
                wl.box(b, a0, a1, T / 2, T / 2 + 0.012, base + 0.05, z0 - 0.05, "red_band")
                wl.box(b, a0, a1, T / 2, T / 2 + 0.012, z1, base + LEVEL, "red_band")


def roof(p):
    """Toit à deux pans (faîtage le long de la façade) en tuiles canal, génoise blanche, pignons en crépi."""
    r = p.get("toit", "roof", LEVELS - 1)
    top = LEVELS * LEVEL
    over, rate = 0.45, 0.42
    xa, xb = X(HOUSE[0]) - T / 2 - 0.3, X(HOUSE[1]) + T / 2 + 0.3
    ya, yb = Y(HOUSE[3]) - T / 2 - over, Y(HOUSE[2]) + T / 2 + over
    yc = (ya + yb) / 2
    half = (yb - ya) / 2
    eave = top - over * rate + 0.05
    ridge = eave + half * rate
    # Pans (dalle de 8 cm) : quadrilatères avant / arrière.
    for y_edge in (ya, yb):
        bm = bmesh.new()
        pts = [(xa, y_edge, eave), (xb, y_edge, eave), (xb, yc, ridge), (xa, yc, ridge)]
        lo = [bm.verts.new(v) for v in pts]
        hi = [bm.verts.new((v[0], v[1], v[2] + 0.08)) for v in pts]
        for f in ((lo[0], lo[1], lo[2], lo[3]), (hi[3], hi[2], hi[1], hi[0]), (lo[0], hi[0], hi[1], lo[1]),
                  (lo[1], hi[1], hi[2], lo[2]), (lo[2], hi[2], hi[3], lo[3]), (lo[3], hi[3], hi[0], lo[0])):
            bm.faces.new(f)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        r._merge(bm, "tile")
        # Tuiles canal : rangs bombés dans le sens de la pente, tous les 22 cm.
        slope = math.hypot(half, ridge - eave)
        pitch = math.atan2(ridge - eave, half)
        s = 1 if y_edge < yc else -1
        x = xa + 0.11
        while x < xb - 0.05:
            mid = Vector((x, (y_edge + yc) / 2, (eave + ridge) / 2 + 0.1))
            rot = Matrix.Rotation(math.pi / 2 if s > 0 else -math.pi / 2, 4, "Z") @ Matrix.Rotation(-pitch, 4, "Y")
            r.oriented_box(Matrix.Translation(mid) @ rot @ Matrix.Diagonal((slope, 0.11, 0.05, 1.0)), "tile_dark")
            x += 0.22
        r.box(xa, y_edge - 0.03 * s, eave - 0.22, xb, y_edge + 0.35 * s, eave + 0.02, "trim")          # génoise
        r.box(xa, y_edge - 0.03 * s - 0.04 * s, eave - 0.06, xb, y_edge, eave + 0.06, "metal")        # gouttière
    r.box(xa, yc - 0.14, ridge + 0.02, xb, yc + 0.14, ridge + 0.2, "tile_dark")                   # faîtage
    # Pignons : triangles de crépi au-dessus des murs latéraux.
    for x in (X(HOUSE[0]), X(HOUSE[1])):
        bm = bmesh.new()
        y0, y1 = Y(HOUSE[3]) - T / 2, Y(HOUSE[2]) + T / 2
        hz = eave + (y0 - ya) * rate
        tri = [(y0, top), (y1, top), (y1, hz), (yc, ridge), (y0, hz)]
        a = [bm.verts.new((x - T / 2, y, z)) for y, z in tri]
        c = [bm.verts.new((x + T / 2, y, z)) for y, z in tri]
        bm.faces.new(a)
        bm.faces.new(list(reversed(c)))
        for i in range(len(tri)):
            j = (i + 1) % len(tri)
            bm.faces.new((a[i], a[j], c[j], c[i]))
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        r._merge(bm, "wall")
    # Plafond du comble (dessus de l'étage).
    r.box(X(HOUSE[0]) - T / 2, Y(HOUSE[3]) - T / 2, top - 0.1, X(HOUSE[1]) + T / 2, Y(HOUSE[2]) + T / 2, top, "trim")


def lot(p):
    """Abords : enrobé devant (comme sur la photo), allée dallée, bande de gazon le long de la façade, cour derrière."""
    g = p.get("jardin", "decor", 0)
    hw, hd = LOT.HW, LOT.HD
    front = Y(15) - T / 2
    g.box(-hw, -hd, 0.0, hw, hd, 0.02, "paving")
    g.box(-hw, -hd, 0.02, hw, front - 1.8, 0.03, "asphalt")
    for x0, x1 in ((-hw + 0.4, X(8.8)), (X(12.2), hw - 0.4)):
        commun.lawn(g, x0, front - 1.4, x1, front - 0.2, seed=int(abs(x0) * 5), stripes=False)
        for k in range(3):
            commun.shrub(g, x0 + 0.8 + k * (x1 - x0 - 1.6) / 2, front - 0.8, 0.0, 0.4, flowers=k == 1, seed=k + 3)
    back = Y(4) + T / 2
    commun.lawn(g, -hw + 0.3, back + 0.5, hw - 0.3, hd - 0.3, seed=7)
    commun.tree(g, X(4), hd - 1.6, "jeune", seed=4)
    commun.tree(g, X(17), hd - 1.6, "jeune", seed=9)
    # Boîtes aux lettres sur pied, près de l'allée.
    for k in range(4):
        x = X(12.4) + k * 0.36
        g.box(x, front - 1.9, 0.9, x + 0.32, front - 1.6, 1.3, "mailbox")
    g.box(X(12.4) + 0.6, front - 1.78, 0.0, X(12.4) + 0.7, front - 1.72, 0.9, "metal")


def main():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    coll = bpy.data.collections.get("tamarins") or bpy.data.collections.new("tamarins")
    if coll.name not in bpy.context.scene.collection.children:
        bpy.context.scene.collection.children.link(coll)
    parts = Parts(coll)
    locatif.facades(parts, LOT, HOUSE, LEVELS, LEVEL, Style())
    roof(parts)
    lot(parts)
    locatif.export(parts, "tamarins", "tamarins", HOUSE, LEVEL,
                   [("face", (0.0, -28.0, 4.5), (0.0, -4.0, 3.5)),
                    ("trois_quarts", (-17.0, -21.0, 11.0), (0.0, 0.0, 3.0)),
                    ("arriere", (14.0, 22.0, 11.0), (0.0, 1.0, 3.0))])


if __name__ == "__main__":
    main()
