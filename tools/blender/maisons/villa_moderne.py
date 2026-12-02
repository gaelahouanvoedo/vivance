"""Maison n°10 : villa moderne blanche et grise de plain-pied (dossier de photos du joueur), sur la parcelle de la
Villa des Saules (16 m × 20 m ; plan : tools/houses/villa_moderne_plan.py).

À exécuter dans Blender (ou : blender -b --python villa_moderne.py -- <dossier des aperçus>).
Ce qui vient des photos : volumes blancs à toit plat derrière un acrotère ; à droite, un volume plus haut en enduit gris
texturé qui encadre l'entrée ; porche sous une dalle blanche en débord sur un pilier blanc, spots au plafond, marches ;
porte noire à deux vantaux, parement de pierre beige à côté, panneau vertical noir à lames ; grandes baies à cadres noirs
et vitrage teinté ; appliques murales ; grande cour en carrelage gris à motif diagonal, jardin engazonné derrière avec
palmiers et massifs ; hauts murs blancs à appliques, portail noir coulissant.
Les ouvertures (portes, fenêtres) sont lues dans le plan du jeu (data/houses/villa_moderne.json).
"""
import json
import math
import os
import random
import sys

import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import commun  # noqa: E402
from commun import Parts, wall_piece  # noqa: E402

commun.PALETTE.update({
    "wall": "#F5F5F3", "grey": "#9A9C9E", "grey_fleck": "#86888A", "stone": "#CFC2AE", "stone_dark": "#B8AA94",
    "black": "#1E1F21", "glass": "#46525A", "trim": "#E9E9E6", "light": "#FFF1C9", "tile": "#A7A9AB",
    "tile_line": "#C3C5C7", "plinth": "#BDBFC1", "palm": "#5E9A4E", "trunk": "#8E7155", "metal": "#2B2D30",
    "wood": "#5A4636",
})

LEVEL = 3.0
PARAPET = 0.6
HIGH = 4.4                    # volume gris de droite, plus haut
W, D = 16, 20
HW, HD = W / 2, D / 2
T = 0.25
X = lambda x: x - HW
Y = lambda z: HD - z
LOT_FRONT, LOT_BACK = -HD, HD

with open(os.path.join(commun.ROOT, "data", "houses", "villa_moderne.json"), encoding="utf-8") as f:
    PLAN = json.load(f)
OPEN = {(w["x"], w["z"], w["h"], w.get("l", 0)): w["open"] for w in PLAN["walls"] if w.get("open")}

FACADES = [
    ("arriere", "back", True, 3, 2, 14, -1),
    ("gauche", "left", False, 2, 3, 13, -1),
    ("droite", "right", False, 14, 3, 13, +1),
    ("avant_gauche", "front", True, 13, 2, 6, +1),
    ("avant_droite", "front", True, 13, 10, 14, +1),
    ("porche_gauche", "right", False, 6, 11, 13, +1),
    ("porche_droite", "left", False, 10, 11, 13, -1),
    ("porche_fond", "front", True, 11, 6, 10, +1),
]


class Wall:
    def __init__(self, horizontal, line, out):
        self.h = horizontal
        self.c = Y(line) if horizontal else X(line)
        self.o = -out if horizontal else out

    def box(self, b, u0, u1, t0, t1, z0, z1, color):
        ta, tb = sorted((self.c + self.o * t0, self.c + self.o * t1))
        ua, ub = sorted((u0, u1))
        if self.h:
            b.box(ua, ta, z0, ub, tb, z1, color)
        else:
            b.box(ta, ua, z0, tb, ub, z1, color)

    def cell(self, i):
        return (X(i), X(i + 1)) if self.h else tuple(sorted((Y(i), Y(i + 1))))


def window(b, wl, u0, u1, z0, z1):
    """Grande baie : vitrage teinté, cadre et montant noirs fins."""
    wl.box(b, u0, u1, -0.04, -0.01, z0, z1, "glass")
    mid = (u0 + u1) / 2
    for a in ((u0, u0 + 0.06), (u1 - 0.06, u1), (mid - 0.025, mid + 0.025)):
        wl.box(b, a[0], a[1], -0.01, 0.04, z0, z1, "black")
    for zz in ((z0, z0 + 0.06), (z1 - 0.06, z1)):
        wl.box(b, u0, u1, -0.01, 0.04, zz[0], zz[1], "black")


def sconce(b, wl, u, z):
    """Applique murale noire, lumière vers le haut et le bas."""
    wl.box(b, u - 0.06, u + 0.06, T / 2, T / 2 + 0.1, z - 0.15, z + 0.15, "black")
    wl.box(b, u - 0.035, u + 0.035, T / 2 + 0.1, T / 2 + 0.11, z - 0.12, z + 0.12, "light")


def facades(p):
    for name, side, horizontal, line, a, b_, out in FACADES:
        wl = Wall(horizontal, line, out)
        mid = (a + b_) // 2
        edge = {"x": mid, "z": line, "h": True} if horizontal else {"x": line, "z": mid, "h": False}
        b = p.get(name, side, 0, {**edge, "level": 0})
        holes = []
        for i in range(a, b_):
            kind = OPEN.get((i, line, True, 0) if horizontal else (line, i, False, 0))
            if not kind:
                continue
            u0, u1 = wl.cell(i)
            if kind == "door":
                du0, du1, dz0, dz1 = u0 + 0.06, u1 - 0.06, 0.0, 2.35
                for s_ in (-1, 1):
                    aa = du0 if s_ < 0 else du1 - 0.06
                    wl.box(b, aa, aa + 0.06, -T / 2, T / 2 + 0.03, dz0, dz1, "black")
                wl.box(b, du0, du1, -T / 2, T / 2 + 0.03, dz1 - 0.06, dz1, "black")
            else:
                big = horizontal and line in (11, 13)            # baies de la façade : plus hautes
                du0, du1 = (u0 + 0.06, u1 - 0.06) if big else (u0 + 0.15, u1 - 0.15)
                dz0, dz1 = (0.35, 2.45) if big else (1.0, 2.25)
                window(b, wl, du0, du1, dz0, dz1)
            ta, tb = sorted((wl.c - wl.o * 0.4, wl.c + wl.o * 0.4))
            holes.append((du0, ta, dz0, du1, tb, dz1) if horizontal else (ta, du0, dz0, tb, du1, dz1))
        u_a, u_b = (X(a), X(b_)) if horizontal else tuple(sorted((Y(a), Y(b_))))
        u_a, u_b = u_a - T / 2, u_b + T / 2
        ta, tb = sorted((wl.c - T / 2, wl.c + T / 2))
        box = (u_a, ta, 0.0, u_b, tb, LEVEL) if horizontal else (ta, u_a, 0.0, tb, u_b, LEVEL)
        wall_piece(b, box, holes)
        wl.box(b, u_a, u_b, T / 2, T / 2 + 0.02, 0.0, 0.2, "plinth")
        if name in ("gauche", "droite", "arriere"):
            for k in range(3):
                sconce(b, wl, u_a + (u_b - u_a) * (k + 0.5) / 3, 2.4)
    # Côté de l'entrée : parement de pierre beige (rangs de dalles), panneau vertical noir à lames.
    s = p.items["porche_droite"][0]
    wl = Wall(False, 10, -1)
    u0, u1 = sorted((Y(11), Y(13)))
    wl.box(s, u0, u1, T / 2, T / 2 + 0.04, 0.0, LEVEL, "stone")
    rng = random.Random(10)
    z = 0.0
    while z < LEVEL - 0.05:
        h = rng.choice((0.25, 0.3, 0.35))
        wl.box(s, u0, u1, T / 2 + 0.04, T / 2 + 0.045, z, z + 0.012, "stone_dark")
        u = u0 + rng.uniform(0.1, 0.6)
        while u < u1 - 0.1:
            wl.box(s, u, u + 0.012, T / 2 + 0.04, T / 2 + 0.045, z, min(LEVEL, z + h), "stone_dark")
            u += rng.uniform(0.5, 0.9)
        z += h
    f = p.items["avant_droite"][0]
    wl = Wall(True, 13, +1)
    for k in range(18):                                                   # lames noires horizontales
        zz = 0.3 + k * 0.15
        wl.box(f, X(10) + 0.1, X(11) - 0.05, T / 2, T / 2 + 0.06, zz, zz + 0.09, "black")
    sconce(f, wl, X(11) + 0.3, 2.2)


def roof(p):
    """Toit plat derrière l'acrotère blanc ; volume de droite plus haut, en enduit gris moucheté, qui encadre l'entrée."""
    r = p.get("toit", "roof", 0)
    xa, xb = X(2) - T / 2, X(14) + T / 2
    ya, yb = Y(13) - T / 2, Y(3) + T / 2
    r.box(xa, ya, LEVEL - 0.15, xb, yb, LEVEL, "trim")
    xg = X(10) - T / 2                                                     # début du volume gris
    for a in ((xa, ya, xg, ya + 0.22), (xa, yb - 0.22, xg, yb), (xa, ya, xa + 0.22, yb)):
        r.box(a[0], a[1], LEVEL, a[2], a[3], LEVEL + PARAPET, "wall")
    # Volume gris : acrotère haut sur trois côtés, cadre épais en avancée sur la façade (au-dessus de l'entrée).
    gh = HIGH
    for a in ((xg, ya - 0.35, xb + 0.1, ya + 0.25), (xg, yb - 0.25, xb + 0.1, yb + 0.05), (xb - 0.25, ya - 0.35, xb + 0.1, yb + 0.05),
              (xg - 0.05, ya - 0.35, xg + 0.25, yb)):
        r.box(a[0], a[1], LEVEL, a[2], a[3], gh, "grey")
    r.box(xb - 0.05, ya - 0.35, 0.0, xb + 0.1, ya + 0.25, LEVEL, "grey")      # montant gris jusqu'au sol (angle)
    rng = random.Random(7)
    for _ in range(260):                                                   # enduit moucheté
        x, z = rng.uniform(xg, xb), rng.uniform(LEVEL + 0.05, gh - 0.05)
        r.box(x, ya - 0.36, z, x + 0.05, ya - 0.35, z + 0.05, "grey_fleck")
    r.box(xg - 0.06, ya - 0.4, gh, xb + 0.14, yb + 0.08, gh + 0.06, "grey_fleck")


def porch(p):
    """Dalle blanche en débord au-dessus du porche et du salon, pilier blanc, spots, marches carrelées."""
    g = p.get("porche", "front", 0, {"x": 8, "z": 14, "h": True, "level": 0})
    x0, x1 = X(2) - 0.3, X(10)
    y_front = Y(14) - 0.2
    g.box(x0, y_front, LEVEL - 0.3, x1, Y(13), LEVEL + 0.15, "wall")
    g.box(X(6), Y(13), LEVEL - 0.3, x1, Y(11), LEVEL - 0.15, "trim")
    g.box(X(2) + 0.05, y_front + 0.15, 0.0, X(2) + 0.45, y_front + 0.55, LEVEL - 0.3, "wall")     # pilier
    for x in (X(3), X(5), X(7), X(9)):
        g.box(x - 0.07, Y(13.6) - 0.07, LEVEL - 0.32, x + 0.07, Y(13.6) + 0.07, LEVEL - 0.3, "light")
    g.box(X(6), y_front - 0.45, 0.0, X(10), Y(13), 0.12, "tile")
    g.box(X(6) + 0.2, y_front - 0.85, 0.0, X(10) - 0.2, y_front - 0.45, 0.06, "tile")


def palm(g, x, y, h):
    """Cocotier du jardin (végétation partagée : tools/blender/plantes.py)."""
    commun.palm(g, x, y, h)



def lot(p):
    g = p.get("jardin", "decor", 0)
    # Grande cour carrelée gris (joints clairs en diagonale) devant et sur les côtés.
    x0, x1, y0, y1 = -HW + 0.22, HW - 0.22, LOT_FRONT + 0.22, Y(3) + T / 2
    g.box(x0, y0, 0.0, x1, Y(13) - T / 2, 0.035, "tile")
    g.box(x0, Y(13) - T / 2, 0.0, X(2) - T / 2, y1, 0.035, "tile")
    g.box(X(14) + T / 2, Y(13) - T / 2, 0.0, x1, y1, 0.035, "tile")
    k = -30.0
    while k < 30.0:
        for sgn in (1, -1):
            # Lignes à 45°, bornées au rectangle de la cour de devant.
            ya_, yb_ = y0, Y(14) - 0.6
            xa_, xb_ = k + sgn * (ya_ - y0), k + sgn * (yb_ - y0)
            if max(xa_, xb_) < x0 or min(xa_, xb_) > x1:
                continue
            ta = max(0.0, min(1.0, (x0 - xa_) / (xb_ - xa_))) if xb_ != xa_ else 0.0
            tb = max(0.0, min(1.0, (x1 - xa_) / (xb_ - xa_))) if xb_ != xa_ else 1.0
            ta, tb = min(ta, tb), max(ta, tb)
            pa = Vector((xa_ + (xb_ - xa_) * ta, ya_ + (yb_ - ya_) * ta, 0.037))
            pb = Vector((xa_ + (xb_ - xa_) * tb, ya_ + (yb_ - ya_) * tb, 0.037))
            if (pb - pa).length < 0.1:
                continue
            mid = (pa + pb) / 2
            yaw = math.atan2(pb.y - pa.y, pb.x - pa.x)
            g.oriented_box(Matrix.Translation(mid) @ Matrix.Rotation(yaw, 4, "Z") @ Matrix.Diagonal(((pb - pa).length, 0.025, 0.004, 1.0)), "tile_line")
        k += 1.1
    # Jardin de derrière, massifs et palmiers le long des murs (comme sur la planche).
    commun.lawn(g, -HW + 0.3, Y(3) + T / 2 + 0.25, HW - 0.3, LOT_BACK - 0.3, seed=101)
    commun.flower_bed(g, -HW + 0.3, LOT_BACK - 1.1, HW - 0.3, LOT_BACK - 0.35, seed=102)
    commun.flower_bed(g, -HW + 0.3, LOT_FRONT + 0.35, -HW + 1.1, Y(14), seed=103)
    commun.flower_bed(g, HW - 1.1, LOT_FRONT + 0.35, HW - 0.3, Y(14), seed=104)
    commun.flower_bed(g, X(10) + 0.2, Y(14) - 1.0, X(11) + 0.4, Y(14) - 0.25, seed=105)          # bac devant l'entrée
    for x, y, h in ((-HW + 0.8, LOT_FRONT + 3.0, 2.6), (HW - 0.8, LOT_FRONT + 3.0, 2.4), (X(10) + 0.8, Y(14) - 0.6, 1.8),
                    (-HW + 1.2, LOT_BACK - 0.8, 3.0), (HW - 1.2, LOT_BACK - 0.8, 2.8)):
        palm(g, x, y, h)
    # Hauts murs blancs à appliques, portail noir coulissant au centre.
    H = 2.6
    gate0, gate1 = X(6), X(10)
    y0w, y1w = LOT_FRONT, LOT_FRONT + 0.22
    for a0, a1 in ((-HW, gate0 - 0.35), (gate1 + 0.35, HW)):
        g.box(a0, y0w, 0.0, a1, y1w, H, "wall")
    for px in (gate0 - 0.35, gate1):
        g.box(px, y0w - 0.05, 0.0, px + 0.35, y1w + 0.05, H + 0.1, "wall")
    for wx in (-HW, HW - 0.22):
        g.box(wx, LOT_FRONT, 0.0, wx + 0.22, LOT_BACK, H, "wall")
        for k in range(6):
            y = LOT_FRONT + 2.0 + k * 3.2
            sx = wx + 0.22 if wx < 0 else wx
            g.box(sx - 0.05, y - 0.06, 1.9, sx + 0.05, y + 0.06, 2.2, "black")
            g.box(sx - 0.06, y - 0.03, 1.95, sx + 0.06, y + 0.03, 2.15, "light")
    g.box(-HW, LOT_BACK - 0.22, 0.0, HW, LOT_BACK, H, "wall")
    g.box(gate0 - 4.6, y1w + 0.24, 0.0, gate1, y1w + 0.5, 0.04, "metal")
    v = p.get("portail", "decor", 0)
    gy0, gy1 = y1w + 0.26, y1w + 0.34
    v.box(gate0, gy0, 0.05, gate1, gy1, H - 0.1, "black")
    for k in range(1, 4):
        v.box(gate0 + (gate1 - gate0) * k / 4 - 0.01, gy0 - 0.02, 0.05, gate0 + (gate1 - gate0) * k / 4 + 0.01, gy0, H - 0.1, "metal")
    for x in (gate0 + 0.3, gate1 - 0.3):
        v.cylinder(x, (gy0 + gy1) / 2, 0.0, 0.05, 0.07, "metal", segments=10)
    p.gate("portail", -((gate1 - gate0) + 0.3), (gate0 + gate1) / 2, LOT_FRONT, W, D, radius=2.6)


def main():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    coll = bpy.data.collections.get("villa_moderne") or bpy.data.collections.new("villa_moderne")
    if coll.name not in bpy.context.scene.collection.children:
        bpy.context.scene.collection.children.link(coll)
    parts = Parts(coll)
    facades(parts)
    porch(parts)
    roof(parts)
    lot(parts)
    skip = lambda w: (w["h"] and w["z"] == 11 and 6 <= w["x"] < 10) or (not w["h"] and w["x"] in (6, 10) and w["z"] >= 11)
    walls = commun.interior(parts, "villa_moderne", (2, 14, 3, 13), LEVEL, skip=skip)
    manifest = commun.export_parts(parts, "villa_moderne", LEVEL)
    print(f"[maison] villa moderne : {len(manifest)} morceaux exportés ({walls} cloisons)")
    if "--" in sys.argv:
        commun.preview(sys.argv[sys.argv.index("--") + 1], "moderne",
                       [("face", Vector((0.0, -30.0, 6.0)), Vector((0.0, -2.0, 1.8))),
                        ("trois_quarts", Vector((17.0, -22.0, 11.0)), Vector((0.0, 0.0, 1.8))),
                        ("arriere", Vector((-14.0, 26.0, 10.0)), Vector((0.0, 2.0, 2.0)))])


if __name__ == "__main__":
    main()
