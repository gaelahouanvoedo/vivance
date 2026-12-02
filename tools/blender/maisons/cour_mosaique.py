"""Maison n°4 : concession à cour (dossier de photos du joueur), sur la parcelle de la Maison Abricot (16 m × 20 m ;
plan : tools/houses/cour_mosaique_plan.py).

À exécuter dans Blender (ou : blender -b --python cour_mosaique.py -- <dossier des aperçus>).
Ce qui vient des photos : deux ailes de plain-pied face à face, murs enduits beige à soubassement, chaque pièce ouvrant
sur la cour par sa porte ; deux toits à deux pans en tôle ondulée (rives, gouttières, descentes) ; cour carrelée de
mosaïque ; mur de clôture sur la rue avec un portail noir coulissant ; corde à linge dans la cour ; passages étroits le
long des ailes.
Les ouvertures (portes, fenêtres) sont lues dans le plan du jeu (data/houses/cour_mosaique.json) : modèle et plan
restent d'accord.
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
from commun import Parts, wall_piece, window_side  # noqa: E402

commun.PALETTE.update({
    "wall": "#E6D3B0", "plinth": "#A8906F", "cap": "#D9C49E", "tin": "#9EA6A8", "tin_dark": "#838B8E", "fascia": "#6B5644",
    "gutter": "#8D9598", "glass": "#A9C6D8", "frame": "#2D2930", "metal": "#1E1E22", "wood": "#8A5A3A", "rope": "#E8E2D6",
    "ground": "#C9BBA4", "m1": "#C98F6B", "m2": "#EDE3CF", "m3": "#7FA7A0", "m4": "#D9B36C", "m5": "#B65F4F", "m6": "#5E7FA3",
    "cloth1": "#E7A9A0", "cloth2": "#9CC3E0", "cloth3": "#F1E3A6", "cloth4": "#B9D7A8", "plant": "#6A9E52", "pot": "#B5693F",
    "light": "#FFF1C9",
})

LEVEL = 3.0
W, D = 16, 20
HW, HD = W / 2, D / 2
T = 0.2                       # épaisseur des murs extérieurs (centrés sur la ligne du plan)
WINGS = ((1, 5, 5, 1), (11, 15, 11, -1))   # (x0, x1, x de la façade sur cour, sens de la cour en X)
Z0, Z1 = 2, 18                # fond et bout côté rue des ailes (cases)
LOT_FRONT = -HD               # mur sur la rue (Y Blender)
GATE0, GATE1 = -2.1, 2.1      # portail coulissant, au centre, face à la cour commune

X = lambda x: x - HW
Y = lambda z: HD - z

with open(os.path.join(commun.ROOT, "data", "houses", "cour_mosaique.json"), encoding="utf-8") as f:
    PLAN = json.load(f)
OPEN = {(w["x"], w["z"], w["h"]): w["open"] for w in PLAN["walls"] if w.get("open")}


def prism(b, points, y0, y1, color):
    """Pignon : polygone (x, z) extrudé de y0 à y1."""
    bm = bmesh.new()
    a = [bm.verts.new((x, y0, z)) for x, z in points]
    c = [bm.verts.new((x, y1, z)) for x, z in points]
    bm.faces.new(a)
    bm.faces.new(list(reversed(c)))
    n = len(points)
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new((a[i], a[j], c[j], c[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    b._merge(bm, color)


def grille_side(b, y0, y1, z0, z1, x, outward):
    gx0, gx1 = sorted((x + outward * 0.02, x + outward * 0.05))
    k = 0
    while True:
        y = y0 + 0.06 + k * 0.13
        if y > y1 - 0.04:
            break
        b.box(gx0, y, z0, gx1, y + 0.022, z1, "metal")
        k += 1
    for z in (z0 + 0.03, (z0 + z1) / 2, z1 - 0.05):
        b.box(gx0, y0, z, gx1, y1, z + 0.03, "metal")


def door_frame_v(b, x, hy0, hy1):
    for fa in ((x - T / 2 - 0.02, hy0 - 0.05, 0.0, x + T / 2 + 0.02, hy0, 2.15),
               (x - T / 2 - 0.02, hy1, 0.0, x + T / 2 + 0.02, hy1 + 0.05, 2.15),
               (x - T / 2 - 0.02, hy0 - 0.05, 2.1, x + T / 2 + 0.02, hy1 + 0.05, 2.17)):
        b.box(*fa, "wood")


def wing(p, x0, x1, inner, court):
    """Les quatre murs d'une aile, percés d'après le plan (portes sur la cour, fenêtres), soubassement, appliques."""
    outer = x0 if inner == x1 else x1
    xc = (x0 + x1) / 2
    tag = "g" if x0 == 1 else "d"
    # Un pan par logement (fond : z 2 à 10 ; rue : z 10 à 18) : le jeu découpe le mur de notre studio, jamais celui
    # d'un voisin.
    walls = {"inner": (inner, court), "outer": (outer, -court)}
    for name, (line, out) in walls.items():
        side = "left" if (line == x0) else "right"
        x = X(line)
        for za, zb in ((Z0, 10), (10, Z1)):
            b = p.get(f"aile_{tag}_{name}_{za}", side, 0, {"x": line, "z": (za + zb) // 2, "h": False, "level": 0})
            holes = []
            for z in range(za, zb):
                kind = OPEN.get((line, z, False))
                hy0, hy1 = Y(z + 1), Y(z)
                if kind == "door":
                    holes.append((x - 0.3, hy0 + 0.08, 0.0, x + 0.3, hy1 - 0.08, 2.1))
                    door_frame_v(b, x, hy0 + 0.08, hy1 - 0.08)
                    b.box(*sorted((x + out * T / 2, x + out * (T / 2 + 0.25)))[:1], hy0 - 0.05, 2.25,
                          *sorted((x + out * T / 2, x + out * (T / 2 + 0.25)))[1:], hy1 + 0.05, 2.3, "cap")  # petit auvent
                    lx0, lx1 = sorted((x + out * T / 2 - out * 0.01, x + out * (T / 2 + 0.07)))
                    b.box(lx0, (hy0 + hy1) / 2 + 0.55, 2.3, lx1, (hy0 + hy1) / 2 + 0.67, 2.48, "light")
                elif kind == "window":
                    wy0, wy1 = hy0 + 0.15, hy1 - 0.15
                    holes.append((x - 0.3, wy0, 1.0, x + 0.3, wy1, 2.1))
                    window_side(b, wy0, wy1, 1.0, 2.1, x + out * T / 2, out, panes=2, depth=0.1)
                    grille_side(b, wy0, wy1, 1.0, 2.1, x + out * T / 2, out)
                    sx0, sx1 = sorted((x + out * T / 2, x + out * (T / 2 + 0.06)))
                    b.box(sx0, wy0 - 0.05, 0.94, sx1, wy1 + 0.05, 1.0, "cap")  # appui
            y_lo = Y(zb) - (T / 2 if zb == Z1 else 0.0)
            y_hi = Y(za) + (T / 2 if za == Z0 else 0.0)
            wall_piece(b, (x - T / 2, y_lo, 0.0, x + T / 2, y_hi, LEVEL), holes)
            px0, px1 = sorted((x + out * T / 2, x + out * (T / 2 + 0.03)))
            b.box(px0, y_lo, 0.0, px1, y_hi, 0.4, "plinth")
    for name, z, out in (("fond", Z0, 1), ("rue", Z1, -1)):
        side = "back" if name == "fond" else "front"
        b = p.get(f"aile_{tag}_{name}", side, 0, {"x": int(xc), "z": z, "h": True, "level": 0})
        y = Y(z)
        wall_piece(b, (X(x0) + T / 2, y - T / 2, 0.0, X(x1) - T / 2, y + T / 2, LEVEL), [])
        py0, py1 = sorted((y + out * T / 2, y + out * (T / 2 + 0.03)))
        b.box(X(x0) - T / 2, py0, 0.0, X(x1) + T / 2, py1, 0.4, "plinth")


def roof(p, x0, x1):
    """Toit à deux pans en tôle ondulée : faîtage le long de l'aile, pignons enduits, rives, gouttières et descentes."""
    tag = "g" if x0 == 1 else "d"
    r = p.get(f"toit_{tag}", "roof", 0)
    xc = (X(x0) + X(x1)) / 2
    half_wall = (x1 - x0) / 2 + T / 2
    over, over_y = 0.45, 0.35
    half = half_wall + over
    ridge = LEVEL + 1.15
    rise_rate = 1.0 / 2.4
    eave = ridge - half * rise_rate
    at_wall = ridge - half_wall * rise_rate
    y0, y1 = Y(Z1) - T / 2 - over_y, Y(Z0) + T / 2 + over_y
    length = y1 - y0
    yc = (y0 + y1) / 2
    angle = math.atan2(ridge - eave, half)
    slope = math.hypot(half, ridge - eave)
    for s in (-1, 1):
        rot = Matrix.Rotation(s * angle, 4, "Y")
        normal = rot @ Vector((0.0, 0.0, 1.0))
        center = Vector((xc + s * half / 2, yc, (eave + ridge) / 2))
        r.oriented_box(Matrix.Translation(center) @ rot @ Matrix.Diagonal((slope, length, 0.035, 1.0)), "tin")
        n = int(length / 0.16)
        for k in range(n + 1):                                         # ondes de la tôle
            yk = y0 + 0.04 + k * (length - 0.08) / n
            r.oriented_box(Matrix.Translation(Vector((center.x, yk, center.z)) + normal * 0.03) @ rot
                           @ Matrix.Diagonal((slope, 0.045, 0.03, 1.0)), "tin_dark")
        # Rive sous l'égout, gouttière, descentes aux deux bouts.
        ex = xc + s * half
        fx0, fx1 = sorted((ex, ex - s * 0.05))
        r.box(fx0, y0, eave - 0.22, fx1, y1, eave, "fascia")
        r.cylinder(ex + s * 0.06, yc, eave - 0.12, 0.07, length, "gutter", segments=10, axis="Y")
        for yy in (y0 + 0.25, y1 - 0.25):
            r.cylinder(ex + s * 0.06, yy, 0.0, 0.045, eave - 0.12, "gutter", segments=8)
    r.box(xc - 0.16, y0, ridge - 0.02, xc + 0.16, y1, ridge + 0.07, "tin_dark")       # faîtière
    for yy in (Y(Z1) - T / 2, Y(Z0) + T / 2):                                         # pignons enduits
        a, b_ = sorted((yy, yy + (T if yy > 0 else -T)))
        prism(r, [(xc - half_wall, LEVEL), (xc + half_wall, LEVEL), (xc + half_wall, at_wall), (xc, ridge - 0.04),
                  (xc - half_wall, at_wall)], a, b_, "wall")
    for yy in (y0, y1):                                                               # planches de rive des pignons
        for s in (-1, 1):
            rot = Matrix.Rotation(s * angle, 4, "Y")
            center = Vector((xc + s * half / 2, yy, (eave + ridge) / 2 - 0.08))
            r.oriented_box(Matrix.Translation(center) @ rot @ Matrix.Diagonal((slope, 0.05, 0.2, 1.0)), "fascia")


def court(p):
    """Cour en mosaïque (petits carreaux de couleur sur fond crème), passages et bande devant les ailes en béton."""
    g = p.get("cour", "decor", 0)
    g.box(-HW, -HD, 0.0, HW, HD, 0.02, "ground")
    x0, x1, y0, y1 = X(5) + T / 2, X(11) - T / 2, Y(Z1), Y(Z0) - T / 2
    g.box(x0, y0, 0.02, x1, y1, 0.035, "m2")
    rng = random.Random(4)
    tile = 0.3
    nx, ny = int((x1 - x0) / tile), int((y1 - y0) / tile)
    colors = ("m1", "m3", "m4", "m5", "m6", "m1", "m4")
    for i in range(nx):
        for j in range(ny):
            cx, cy = x0 + (i + 0.5) * (x1 - x0) / nx, y0 + (j + 0.5) * (y1 - y0) / ny
            ring = max(abs(i - nx / 2) / nx, abs(j - ny / 2) / ny)
            if (i + j) % 2 and rng.random() < 0.85:
                c = colors[int(ring * 9 + rng.random() * 1.5) % len(colors)]
                s = 0.12 + rng.random() * 0.03
                g.box(cx - s, cy - s, 0.035, cx + s, cy + s, 0.04, c)
    # Rosace au centre de la cour.
    cx, cy = 0.0, (y0 + y1) / 2
    for k in range(16):
        a = k * math.pi / 8
        g.oriented_box(Matrix.Translation((cx + math.cos(a) * 0.9, cy + math.sin(a) * 0.9, 0.042)) @ Matrix.Rotation(a, 4, "Z")
                       @ Matrix.Diagonal((0.5, 0.16, 0.01, 1.0)), "m5" if k % 2 else "m6")
    g.cylinder(cx, cy, 0.035, 0.45, 0.012, "m4", segments=24)
    # Seuils devant les portes, pots de fleurs.
    for (x0_, x1_, inner, out) in WINGS:
        for (xx, zz, h), kind in OPEN.items():
            if kind == "door" and xx == inner and not h:
                ex = X(inner) + out * T / 2
                a, b_ = sorted((ex, ex + out * 0.5))
                g.box(a, Y(zz + 1) + 0.05, 0.02, b_, Y(zz) - 0.05, 0.1, "cap")
    for x, y in ((X(5) + 0.6, Y(Z0) - 0.6), (X(11) - 0.6, Y(Z0) - 0.6), (X(5) + 0.5, Y(16)), (X(11) - 0.5, Y(13))):
        commun.potted_plant(g, x, y, 1.05)


def clothesline(p):
    """Corde à linge tendue dans la cour (deux poteaux métalliques, linge qui sèche)."""
    g = p.get("linge", "decor", 0)
    ya, yb = Y(Z0) - 1.2, Y(9)
    for y in (ya, yb):
        g.box(-0.04, y - 0.04, 0.0, 0.04, y + 0.04, 2.0, "metal")
        g.box(-0.35, y - 0.03, 1.92, 0.35, y + 0.03, 1.97, "metal")
    for dx in (-0.3, 0.3):
        g.box(dx - 0.006, yb, 1.93, dx + 0.006, ya, 1.945, "rope")
    rng = random.Random(9)
    y = yb + 0.4
    while y < ya - 0.6:
        w = 0.4 + rng.random() * 0.4
        h = 0.5 + rng.random() * 0.4
        dx = rng.choice((-0.3, 0.3))
        g.box(dx - 0.01, y, 1.93 - h, dx + 0.01, y + w, 1.93, rng.choice(("cloth1", "cloth2", "cloth3", "cloth4")))
        y += w + 0.15 + rng.random() * 0.3


def enclosure(p):
    """Murs de la parcelle : mur sur la rue (chaperon, soubassement), portail noir coulissant, murs latéraux et du fond."""
    g = p.get("cloture", "decor", 0)
    H = 2.4
    y0, y1 = LOT_FRONT, LOT_FRONT + 0.22
    for a0, a1 in ((-HW, GATE0), (GATE1, HW)):
        g.box(a0, y0, 0.0, a1, y1, H, "wall")
        g.box(a0, y0 - 0.03, 0.0, a1, y0, 0.45, "plinth")
        g.box(a0 - 0.03, y0 - 0.05, H, a1 + 0.03, y1 + 0.05, H + 0.08, "cap")
    for px in (GATE0 - 0.4, GATE1):                                            # piliers du portail
        g.box(px, y0 - 0.08, 0.0, px + 0.4, y1 + 0.08, H + 0.25, "wall")
        g.box(px - 0.03, y0 - 0.11, H + 0.25, px + 0.43, y1 + 0.11, H + 0.33, "cap")
        g.box(px + 0.14, y0 - 0.12, 1.9, px + 0.26, y0 - 0.08, 2.1, "light")
    g.box(GATE1 + 0.4, y1, 0.0, GATE1 + 0.4 + (GATE1 - GATE0) + 0.1, y1 + 0.3, 0.04, "metal")   # rail derrière le mur
    for wx in (-HW, HW - 0.2):
        g.box(wx, LOT_FRONT, 0.0, wx + 0.2, HD, H, "wall")
        g.box(wx - 0.02, LOT_FRONT, H, wx + 0.22, HD, H + 0.06, "cap")
    g.box(-HW, HD - 0.2, 0.0, HW, HD, H, "wall")
    g.box(-HW, HD - 0.22, H, HW, HD + 0.02, H + 0.06, "cap")
    # Portail : tôle noire à cadre, barreaux en haut, roulettes ; il glisse vers la droite derrière le mur.
    gate = p.get("portail", "decor", 0)
    gy0, gy1 = y1 + 0.02, y1 + 0.1
    a, b_ = GATE0, GATE1
    gate.box(a, gy0, 0.08, b_, gy1, 1.7, "metal")
    for k in range(int((b_ - a) / 0.12) + 1):
        x = a + 0.03 + k * 0.12
        if x > b_ - 0.03:
            break
        gate.box(x, gy0 + 0.02, 1.7, x + 0.025, gy1 - 0.02, 2.2, "metal")
    gate.box(a, gy0, 2.18, b_, gy1, 2.24, "metal")
    for z in (0.08, 0.85, 1.66):
        gate.box(a, gy0 - 0.02, z, b_, gy0, z + 0.05, "frame")
    for x in (a + 0.3, b_ - 0.3):
        gate.cylinder(x, (gy0 + gy1) / 2, 0.0, 0.05, 0.08, "frame", segments=10)
    p.gate("portail", (b_ - a) + 0.1, (a + b_) / 2, LOT_FRONT, W, D, radius=2.6)


def main():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    coll = bpy.data.collections.get("cour_mosaique") or bpy.data.collections.new("cour_mosaique")
    if coll.name not in bpy.context.scene.collection.children:
        bpy.context.scene.collection.children.link(coll)
    parts = Parts(coll)
    for x0, x1, inner, out in WINGS:
        wing(parts, x0, x1, inner, out)
        roof(parts, x0, x1)
    court(parts)
    clothesline(parts)
    enclosure(parts)
    # Cloisons entre les pièces seulement : les façades des ailes (y compris côté cour) sont modélisées ci-dessus.
    walls = commun.interior(parts, "cour_mosaique", (1, 15, 2, 18), LEVEL, skip=lambda w: not w["h"] and w["x"] in (5, 11))
    manifest = commun.export_parts(parts, "cour_mosaique", LEVEL)
    print(f"[maison] cour mosaique : {len(manifest)} morceaux exportés ({walls} cloisons)")
    if "--" in sys.argv:
        commun.preview(sys.argv[sys.argv.index("--") + 1], "cour",
                       [("face", Vector((0.0, -30.0, 7.0)), Vector((0.0, -4.0, 1.5))),
                        ("trois_quarts", Vector((18.0, -22.0, 12.0)), Vector((0.0, 0.0, 1.5))),
                        ("cour", Vector((0.0, -16.0, 14.0)), Vector((0.0, 2.0, 0.0)))])


if __name__ == "__main__":
    main()
