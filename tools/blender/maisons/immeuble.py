"""Maison n°12 : immeuble urbain R+3 à balcons arrondis (dossier de photos du joueur), sur la parcelle de la Résidence
du Belvédère (16 m × 20 m ; plan : tools/houses/immeuble_plan.py).

À exécuter dans Blender (ou : blender -b --python immeuble.py -- <dossier des aperçus>).
Ce qui vient des photos : façade avant et arrière en petits carreaux blancs à motif de losanges sombres ; murs latéraux
en enduit gris ; balcons superposés aux angles arrondis, garde-corps métalliques gris clair ; fenêtres à grilles
ouvragées ; climatiseurs sur la façade ; au rez-de-chaussée, porte métallique grise, grande ouverture sombre à droite,
marches ; toit-terrasse avec garde-corps, édicule d'escalier et réservoirs d'eau ; rue de sable devant.
Les ouvertures (portes, fenêtres) sont lues dans le plan du jeu (data/houses/immeuble.json).
"""
import json
import math
import os
import sys

import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import commun  # noqa: E402
from commun import Parts, wall_piece  # noqa: E402

commun.PALETTE.update({
    "wall": "#F1EEE8", "dot": "#8C9298", "joint": "#D9D4CB", "grey": "#A3A39E", "rail": "#B7BCC0", "frame": "#8E959B", "glass": "#8FB2C2",
    "metal": "#7D858C", "dark": "#26292C", "ac": "#ECECE8", "fan": "#5A5F64", "sand": "#D9C3A0", "step": "#D8D2C6",
    "tank": "#2E5C8A", "tank_black": "#2A2B2E", "wood": "#6B4A35", "light": "#FFF1C9",
})

LEVEL = 3.0
LEVELS = 4
W, D = 16, 20
HW, HD = W / 2, D / 2
T = 0.25
X = lambda x: x - HW
Y = lambda z: HD - z
LOT_FRONT, LOT_BACK = -HD, HD

with open(os.path.join(commun.ROOT, "data", "houses", "immeuble.json"), encoding="utf-8") as f:
    PLAN = json.load(f)
OPEN = {(w["x"], w["z"], w["h"], w.get("l", 0)): w["open"] for w in PLAN["walls"] if w.get("open")}

FACADES = [
    ("facade", "front", True, 18, 3, 12, +1, True),
    ("arriere", "back", True, 4, 3, 12, -1, True),
    ("gauche", "left", False, 3, 4, 18, -1, False),
    ("droite", "right", False, 12, 4, 18, +1, False),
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

    def oriented(self, b, u, z, size, angle, color, t=None):
        """Petit carreau en losange posé sur la face du mur (motif de la façade)."""
        tt = self.c + self.o * (T / 2 + 0.006 if t is None else t)
        pos = (u, tt, z) if self.h else (tt, u, z)
        axis = "Y" if self.h else "X"
        m = Matrix.Translation(pos) @ Matrix.Rotation(angle, 4, axis) @ Matrix.Diagonal(
            (size, 0.01, size, 1.0) if self.h else (0.01, size, size, 1.0))
        b.oriented_box(m, color)

    def cell(self, i):
        return (X(i), X(i + 1)) if self.h else tuple(sorted((Y(i), Y(i + 1))))


def grille(b, wl, u0, u1, z0, z1, ornate=False):
    """Grille métallique devant une fenêtre (barreaux, traverses ; volutes au rez-de-chaussée)."""
    s = T / 2
    k = 0
    while u0 + 0.05 + k * 0.12 < u1 - 0.03:
        u = u0 + 0.05 + k * 0.12
        wl.box(b, u, u + 0.02, s + 0.02, s + 0.04, z0, z1, "metal")
        k += 1
    for z in (z0 + 0.03, (z0 + z1) / 2, z1 - 0.05):
        wl.box(b, u0, u1, s + 0.02, s + 0.045, z, z + 0.03, "metal")
    if ornate:
        for j in range(int((u1 - u0) / 0.3)):
            u = u0 + 0.15 + j * 0.3
            wl.oriented(b, u, (z0 + z1) / 2 + 0.25, 0.12, math.pi / 4, "metal", t=s + 0.05)
            wl.oriented(b, u, (z0 + z1) / 2 - 0.25, 0.12, math.pi / 4, "metal", t=s + 0.05)


def window(b, wl, u0, u1, z0, z1, ornate=False):
    wl.box(b, u0, u1, -0.04, -0.01, z0, z1, "glass")
    for a in ((u0, u0 + 0.05), (u1 - 0.05, u1), ((u0 + u1) / 2 - 0.025, (u0 + u1) / 2 + 0.025)):
        wl.box(b, a[0], a[1], -0.01, 0.03, z0, z1, "frame")
    for zz in ((z0, z0 + 0.05), (z1 - 0.05, z1)):
        wl.box(b, u0, u1, -0.01, 0.03, zz[0], zz[1], "frame")
    grille(b, wl, u0, u1, z0, z1, ornate)


def tiles(b, wl, u_a, u_b, z0, z1, holes=()):
    """Façade carrelée : carreaux blancs de 25 cm sur joints clairs ; quelques carreaux gris, posés en diagonale,
    dessinent un treillis de losanges (comme sur la photo). Rien dans les ouvertures (portes, fenêtres, local)."""
    size = 0.25
    s = T / 2
    wl.box(b, u_a, u_b, s, s + 0.004, z0, z1, "joint")
    nu, nz = int((u_b - u_a) / size), int((z1 - z0) / size)
    for i in range(nu):
        for j in range(nz):
            u, z = u_a + i * size, z0 + j * size
            if any(h0 - 0.02 < u + size and u < h1 + 0.02 and hz0 - 0.02 < z + size and z < hz1 + 0.02 for h0, h1, hz0, hz1 in holes):
                continue
            dark = (i + j) % 6 == 0 or (i - j) % 6 == 0
            wl.box(b, u + 0.01, u + size - 0.01, s + 0.004, s + 0.009, z + 0.01, z + size - 0.01, "dot" if dark else "wall")


def ac_unit(b, wl, u, z):
    """Climatiseur mural : caisson blanc, grille du ventilateur."""
    s = T / 2
    wl.box(b, u - 0.4, u + 0.4, s, s + 0.28, z, z + 0.55, "ac")
    wl.box(b, u - 0.1, u + 0.3, s + 0.28, s + 0.29, z + 0.08, z + 0.47, "fan")


def facades(p):
    for name, side, horizontal, line, a, b_, out, tiled in FACADES:
        wl = Wall(horizontal, line, out)
        mid = (a + b_) // 2
        for lv in range(LEVELS):
            edge = {"x": mid, "z": line, "h": True} if horizontal else {"x": line, "z": mid, "h": False}
            b = p.get(f"{name}_{lv}", side, lv, {**edge, "level": lv})
            base = lv * LEVEL
            holes = []
            spans = []
            for i in range(a, b_):
                kind = OPEN.get((i, line, True, lv) if horizontal else (line, i, False, lv))
                if not kind:
                    continue
                u0, u1 = wl.cell(i)
                if kind == "door":
                    du0, du1, dz0, dz1 = u0 + 0.06, u1 - 0.06, base, base + 2.2
                    for s_ in (-1, 1):
                        aa = du0 if s_ < 0 else du1 - 0.05
                        wl.box(b, aa, aa + 0.05, -T / 2, T / 2 + 0.03, dz0, dz1, "frame")
                    wl.box(b, du0, du1, -T / 2, T / 2 + 0.03, dz1 - 0.05, dz1, "frame")
                else:
                    du0, du1, dz0, dz1 = u0 + 0.12, u1 - 0.12, base + 0.95, base + 2.2
                    window(b, wl, du0, du1, dz0, dz1, ornate=lv == 0)
                spans.append((du0 - 0.05, du1 + 0.05, dz0, dz1))
                ta, tb = sorted((wl.c - wl.o * 0.4, wl.c + wl.o * 0.4))
                holes.append((du0, ta, dz0, du1, tb, dz1) if horizontal else (ta, du0, dz0, tb, du1, dz1))
            u_a, u_b = (X(a), X(b_)) if horizontal else tuple(sorted((Y(a), Y(b_))))
            u_a, u_b = u_a - T / 2, u_b + T / 2
            ta, tb = sorted((wl.c - T / 2, wl.c + T / 2))
            box = (u_a, ta, base, u_b, tb, base + LEVEL) if horizontal else (ta, u_a, base, tb, u_b, base + LEVEL)
            wall_piece(b, box, holes)
            if tiled:
                around = list(spans)
                if name == "facade" and lv == 0:
                    around.append((X(10) + 0.1, X(12) - 0.1, 0.0, 2.7))      # grande ouverture du local
                tiles(b, wl, u_a, u_b, base + 0.05, base + LEVEL - 0.15, around)
                wl.box(b, u_a, u_b, T / 2, T / 2 + 0.06, base + LEVEL - 0.12, base + LEVEL, "wall")   # bandeau d'étage
            else:
                wl.box(b, u_a, u_b, T / 2, T / 2 + 0.005, base, base + LEVEL, "grey")
            if name == "facade" and lv > 0:                           # climatiseurs entre les fenêtres
                ac_unit(b, wl, X(7) + 0.5, base + 2.35)
    # Rez-de-chaussée : grande ouverture sombre (local) à droite, marches devant la porte, applique.
    f = p.items["facade_0"][0]
    wl = Wall(True, 18, +1)
    wl.box(f, X(10) + 0.15, X(12) - 0.15, T / 2, T / 2 + 0.02, 0.0, 2.6, "dark")
    wl.box(f, X(10) + 0.1, X(12) - 0.1, T / 2 + 0.02, T / 2 + 0.05, 2.6, 2.68, "frame")   # linteau
    wl.box(f, X(7) - 0.1, X(10) + 0.1, T / 2, T / 2 + 0.45, 0.0, 0.15, "step")
    wl.box(f, X(7) - 0.1, X(10) + 0.1, T / 2 + 0.45, T / 2 + 0.85, 0.0, 0.08, "step")
    wl.box(f, X(9) + 0.3, X(9) + 0.45, T / 2, T / 2 + 0.1, 2.35, 2.55, "light")


def balconies(p):
    """Balcons arrondis des étages (dalle, nez arrondi, garde-corps gris clair à barreaux)."""
    for lv in range(1, LEVELS):
        g = p.get(f"balcons_{lv}", "front", lv, {"x": 7, "z": 19, "h": True, "level": lv})
        base = lv * LEVEL
        for x0, x1 in ((X(3) - 0.1, X(7) + 0.1), (X(9) - 0.1, X(12) + 0.1)):
            y0, y1 = Y(19) - 0.2, Y(18)
            r = 0.55
            g.box(x0 + r, y0, base - 0.3, x1 - r, y1, base, "wall")
            g.box(x0, y0 + r, base - 0.3, x1, y1, base, "wall")
            for cx in (x0 + r, x1 - r):
                g.cylinder(cx, y0 + r, base - 0.3, r, 0.3, "wall", segments=20)
            # Garde-corps : il suit le contour du balcon (côté gauche, nez arrondi, côté droit).
            pts = [(x0, y1)] + [(x0 + r - r * math.cos(math.pi / 2 * k / 7), y0 + r - r * math.sin(math.pi / 2 * k / 7)) for k in range(8)] \
                + [(x1 - r + r * math.sin(math.pi / 2 * k / 7), y0 + r - r * math.cos(math.pi / 2 * k / 7)) for k in range(8)] + [(x1, y1)]
            for (ax, ay), (bx, by) in zip(pts, pts[1:]):
                length = math.hypot(bx - ax, by - ay)
                if length < 1e-3:
                    continue
                yaw = math.atan2(by - ay, bx - ax)
                mid = Vector(((ax + bx) / 2, (ay + by) / 2, 0))
                for z, h, w in ((base + 0.95, 0.05, 0.06), (base + 0.5, 0.03, 0.04), (base + 0.12, 0.03, 0.04)):
                    g.oriented_box(Matrix.Translation((mid.x, mid.y, z)) @ Matrix.Rotation(yaw, 4, "Z")
                                   @ Matrix.Diagonal((length + 0.02, w, h, 1.0)), "rail")
                k = max(1, int(length / 0.12))
                for j in range(k):
                    t = (j + 0.5) / k
                    x, y = ax + (bx - ax) * t, ay + (by - ay) * t
                    g.box(x - 0.012, y - 0.012, base + 0.12, x + 0.012, y + 0.012, base + 0.95, "rail")


def roof(p):
    """Toit-terrasse : dalle, acrotère carrelé à garde-corps, édicule d'escalier, réservoirs d'eau."""
    r = p.get("toit", "roof", LEVELS - 1)
    top = LEVELS * LEVEL
    xa, xb = X(3) - T / 2, X(12) + T / 2
    ya, yb = Y(18) - T / 2, Y(4) + T / 2
    r.box(xa, ya, top - 0.15, xb, yb, top, "step")
    for a in ((xa, ya, xb, ya + 0.2), (xa, yb - 0.2, xb, yb), (xa, ya, xa + 0.2, yb), (xb - 0.2, ya, xb, yb)):
        r.box(a[0], a[1], top, a[2], a[3], top + 0.5, "wall")
    for (ax, ay, bx, by) in ((xa, ya + 0.1, xb, ya + 0.1), (xa, yb - 0.1, xb, yb - 0.1), (xa + 0.1, ya, xa + 0.1, yb), (xb - 0.1, ya, xb - 0.1, yb)):
        r.box(min(ax, bx) - 0.02, min(ay, by) - 0.02, top + 1.05, max(ax, bx) + 0.02, max(ay, by) + 0.02, top + 1.1, "rail")
        length = math.hypot(bx - ax, by - ay)
        for j in range(int(length / 0.9) + 1):
            t = j / max(1, int(length / 0.9))
            x, y = ax + (bx - ax) * t, ay + (by - ay) * t
            r.box(x - 0.02, y - 0.02, top + 0.5, x + 0.02, y + 0.02, top + 1.05, "rail")
    # Édicule de l'escalier (au-dessus de la cage) et réservoirs.
    r.box(X(7), Y(10), top, X(10), Y(4) + T / 2, top + 2.4, "wall")
    r.box(X(7) - 0.1, Y(10) - 0.1, top + 2.4, X(10) + 0.1, Y(4) + T / 2 + 0.1, top + 2.55, "step")
    r.box(X(8), Y(10) - 0.02, top, X(9), Y(10), top + 2.0, "frame")
    for x, y, rad, h, c in ((X(4), Y(6), 0.45, 1.3, "tank"), (X(5.3), Y(6), 0.45, 1.3, "tank"), (X(11), Y(15), 0.5, 1.1, "tank_black")):
        r.cylinder(x, y, top, rad, h, c, segments=20)


def lot(p):
    g = p.get("jardin", "decor", 0)
    # Rue de sable et terrain sablonneux autour de l'immeuble.
    g.box(-HW, LOT_FRONT, 0.0, HW, LOT_BACK, 0.03, "sand")


def main():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    coll = bpy.data.collections.get("immeuble") or bpy.data.collections.new("immeuble")
    if coll.name not in bpy.context.scene.collection.children:
        bpy.context.scene.collection.children.link(coll)
    parts = Parts(coll)
    facades(parts)
    balconies(parts)
    roof(parts)
    lot(parts)
    walls = commun.interior(parts, "immeuble", (3, 12, 4, 18), LEVEL)
    manifest = commun.export_parts(parts, "immeuble", LEVEL)
    print(f"[maison] immeuble : {len(manifest)} morceaux exportés ({walls} cloisons)")
    if "--" in sys.argv:
        commun.preview(sys.argv[sys.argv.index("--") + 1], "immeuble",
                       [("face", Vector((0.0, -32.0, 8.0)), Vector((0.0, -6.0, 6.0))),
                        ("trois_quarts", Vector((-18.0, -24.0, 15.0)), Vector((0.0, 0.0, 6.0))),
                        ("arriere", Vector((14.0, 28.0, 14.0)), Vector((0.0, 2.0, 6.0)))])


if __name__ == "__main__":
    main()
