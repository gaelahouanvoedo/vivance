"""Maison n°11 : maison moderne de plain-pied à grand portail gris (dossier de photos du joueur), sur la parcelle de
la Maison du Verger (16 m × 20 m ; plan : tools/houses/maison_portail_plan.py).

À exécuter dans Blender (ou : blender -b --python maison_portail.py -- <dossier des aperçus>).
Ce qui vient des photos : façade crème alignée sur la rue, corniche, toit plat derrière l'acrotère ; à gauche, deux grandes
persiennes métalliques gris anthracite et des bandeaux de claustras (carreaux ajourés) en hauteur ; porte d'entrée sombre
en retrait entre deux piliers habillés de pierre ; inserts décoratifs en pierre sur le mur (motifs T, L, N, Y) ; grand
portail anthracite à deux battants devant la cour des voitures ; jardinet planté à bordures, allée en béton, dallage
devant le portail, caniveau à grille le long de la rue ; appliques sur les côtés ; cour pavée, jardin derrière.
Les ouvertures (portes, fenêtres) sont lues dans le plan du jeu (data/houses/maison_portail.json).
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
    "wall": "#F2E6CC", "cornice": "#E6D7B8", "anth": "#3C4B5E", "anth_dark": "#2C3846", "stone": "#B9A68A",
    "stone_dark": "#8F7E68", "stone_light": "#D3C3A6", "glass": "#5E6E7A", "black": "#1E1F21", "wood": "#4A3A30",
    "concrete": "#C9C3B8", "paving": "#A9A69F", "border": "#BDB7AC", "plinth": "#CDBF9F", "light": "#FFF1C9",
    "plant": "#5E9A4E", "metal": "#2B2D30",
})

LEVEL = 3.0
PARAPET = 0.45
W, D = 16, 20
HW, HD = W / 2, D / 2
T = 0.25
X = lambda x: x - HW
Y = lambda z: HD - z
LOT_FRONT, LOT_BACK = -HD, HD

with open(os.path.join(commun.ROOT, "data", "houses", "maison_portail.json"), encoding="utf-8") as f:
    PLAN = json.load(f)
OPEN = {(w["x"], w["z"], w["h"], w.get("l", 0)): w["open"] for w in PLAN["walls"] if w.get("open")}

FACADES = [
    ("facade", "front", True, 16, 1, 11, +1),
    ("arriere", "back", True, 4, 1, 11, -1),
    ("gauche", "left", False, 1, 4, 16, -1),
    ("droite", "right", False, 11, 4, 16, +1),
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
    wl.box(b, u0, u1, -0.04, -0.01, z0, z1, "glass")
    for a in ((u0, u0 + 0.05), (u1 - 0.05, u1), ((u0 + u1) / 2 - 0.025, (u0 + u1) / 2 + 0.025)):
        wl.box(b, a[0], a[1], -0.01, 0.03, z0, z1, "anth")
    for zz in ((z0, z0 + 0.05), (z1 - 0.05, z1)):
        wl.box(b, u0, u1, -0.01, 0.03, zz[0], zz[1], "anth")


def louvre(b, wl, u0, u1, z0, z1):
    """Persienne métallique anthracite : cadre et lames horizontales inclinées, devant la fenêtre."""
    s = T / 2
    wl.box(b, u0 - 0.05, u1 + 0.05, s, s + 0.06, z0 - 0.05, z1 + 0.05, "anth_dark")
    n = int((z1 - z0) / 0.09)
    for k in range(n):
        z = z0 + 0.04 + k * (z1 - z0 - 0.08) / n
        wl.box(b, u0, u1, s + 0.06, s + 0.1, z, z + 0.055, "anth")
    wl.box(b, (u0 + u1) / 2 - 0.02, (u0 + u1) / 2 + 0.02, s + 0.06, s + 0.11, z0, z1, "anth_dark")


def claustra(b, wl, u0, u1, z0, z1):
    """Bandeau de claustras : cadre sombre et grille de carreaux ajourés."""
    s = T / 2
    wl.box(b, u0, u1, s - 0.02, s + 0.04, z0, z1, "anth_dark")
    cols = max(2, round((u1 - u0) / 0.22))
    for i in range(cols):
        for j in range(2):
            a = u0 + 0.04 + i * (u1 - u0 - 0.08) / cols
            c = z0 + 0.04 + j * (z1 - z0 - 0.08) / 2
            wl.box(b, a + 0.02, a + (u1 - u0 - 0.08) / cols - 0.02, s + 0.04, s + 0.045, c + 0.02,
                   c + (z1 - z0 - 0.08) / 2 - 0.02, "glass")


def stone_cladding(b, wl, u0, u1, z0, z1, seed, depth=0.06):
    """Parement de pierre : petites dalles de tons différents."""
    s = T / 2
    wl.box(b, u0, u1, s, s + depth, z0, z1, "stone")
    rng = random.Random(seed)
    z = z0
    while z < z1 - 0.02:
        h = rng.uniform(0.12, 0.25)
        u = u0
        while u < u1 - 0.02:
            w = rng.uniform(0.12, 0.3)
            wl.box(b, u + 0.01, min(u1, u + w) - 0.01, s + depth, s + depth + 0.012, z + 0.01, min(z1, z + h) - 0.01,
                   rng.choice(("stone", "stone_dark", "stone_light")))
            u += w
        z += h


def letters(b, wl, base_u, z, shape, seed):
    """Insert décoratif en pierre en forme de lettre (comme sur la façade de la photo), carreaux de 0,22 m."""
    shapes = {
        "T": [(0, 2), (1, 2), (2, 2), (1, 1), (1, 0)],
        "L": [(0, 2), (0, 1), (0, 0), (1, 0)],
        "N": [(0, 0), (0, 1), (0, 2), (1, 1), (2, 0), (2, 1), (2, 2)],
        "Y": [(0, 2), (2, 2), (1, 1), (1, 0)],
    }
    rng = random.Random(seed)
    for cx, cz in shapes[shape]:
        u = base_u + cx * 0.22
        zz = z + cz * 0.22
        wl.box(b, u, u + 0.21, T / 2, T / 2 + 0.03, zz, zz + 0.21, rng.choice(("stone", "stone_dark", "stone_light")))


def sconce(b, wl, u, z):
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
                du0, du1, dz0, dz1 = u0 + 0.08, u1 - 0.08, 0.0, 2.3
                for s_ in (-1, 1):
                    aa = du0 if s_ < 0 else du1 - 0.05
                    wl.box(b, aa, aa + 0.05, -T / 2, T / 2 + 0.02, dz0, dz1, "black")
                wl.box(b, du0, du1, -T / 2, T / 2 + 0.02, dz1 - 0.05, dz1, "black")
            elif name == "facade" and i in (2, 3):
                du0, du1, dz0, dz1 = u0 + 0.08, u1 - 0.08, 0.45, 2.05          # persiennes du salon
                window(b, wl, du0, du1, dz0, dz1)
                louvre(b, wl, du0, du1, dz0, dz1)
            elif name == "facade":
                du0, du1, dz0, dz1 = u0 + 0.08, u1 - 0.08, 1.75, 2.3           # fenêtre haute (claustra) de la cuisine
                claustra(b, wl, du0, du1, dz0, dz1)
            else:
                du0, du1, dz0, dz1 = u0 + 0.15, u1 - 0.15, 1.0, 2.2
                window(b, wl, du0, du1, dz0, dz1)
            ta, tb = sorted((wl.c - wl.o * 0.4, wl.c + wl.o * 0.4))
            holes.append((du0, ta, dz0, du1, tb, dz1) if horizontal else (ta, du0, dz0, tb, du1, dz1))
        u_a, u_b = (X(a), X(b_)) if horizontal else tuple(sorted((Y(a), Y(b_))))
        u_a, u_b = u_a - T / 2, u_b + T / 2
        ta, tb = sorted((wl.c - T / 2, wl.c + T / 2))
        box = (u_a, ta, 0.0, u_b, tb, LEVEL) if horizontal else (ta, u_a, 0.0, tb, u_b, LEVEL)
        wall_piece(b, box, holes)
        wl.box(b, u_a, u_b, T / 2, T / 2 + 0.03, 0.0, 0.3, "plinth")
        if name in ("gauche", "arriere", "droite"):
            for k in range(3):
                sconce(b, wl, u_a + (u_b - u_a) * (k + 0.5) / 3, 2.3)
    # Façade sur la rue : claustras en bandeau, piliers de pierre autour de la porte, lettres en pierre.
    f = p.items["facade"][0]
    wl = Wall(True, 16, +1)
    claustra(f, wl, X(1) + 0.4, X(4) - 0.1, 2.2, 2.65)
    claustra(f, wl, X(7) + 0.3, X(10) - 0.2, 2.2, 2.65)
    for u0, u1 in ((X(6) - 0.38, X(6) + 0.02), (X(7) - 0.02, X(7) + 0.38)):
        stone_cladding(f, wl, u0, u1, 0.0, LEVEL, seed=int(u0 * 10), depth=0.12)
    letters(f, wl, X(4) + 0.15, 1.6, "T", 1)
    letters(f, wl, X(4) + 0.3, 0.6, "L", 2)
    letters(f, wl, X(7) + 0.7, 1.4, "N", 3)
    letters(f, wl, X(9) + 0.2, 0.5, "Y", 4)
    sconce(f, wl, X(6) - 0.55, 2.2)


def roof_and_gate(p):
    """Toit plat (dalle, acrotère, corniche continue au-dessus de la façade et du portail) et grand portail des voitures."""
    r = p.get("toit", "roof", 0)
    xa, xb = X(1) - T / 2, X(11) + T / 2
    ya, yb = Y(16) - T / 2, Y(4) + T / 2
    r.box(xa, ya, LEVEL - 0.15, xb, yb, LEVEL, "cornice")
    for a in ((xa, ya, xb, ya + 0.2), (xa, yb - 0.2, xb, yb), (xa, ya, xa + 0.2, yb), (xb - 0.2, ya, xb, yb)):
        r.box(a[0], a[1], LEVEL, a[2], a[3], LEVEL + PARAPET, "wall")
    g = p.get("portail_voitures", "decor", 0)
    y0 = Y(16) - T / 2
    # Mur du portail (même plan que la façade) : pilier de pierre à gauche, linteau, corniche commune.
    g.box(X(11) + T / 2, y0, 2.75, HW, y0 + T, LEVEL + PARAPET, "wall")
    g.box(HW - 0.25, y0, 0.0, HW, y0 + T, 2.75, "wall")
    wl = Wall(True, 16, +1)
    stone_cladding(g, wl, X(11) - 0.05, X(11) + 0.4, 0.0, 2.75, seed=11, depth=0.12)
    gx0, gx1 = X(11) + 0.42, HW - 0.27
    gy0, gy1 = y0 + 0.05, y0 + 0.13
    mid = (gx0 + gx1) / 2
    for a0, a1 in ((gx0, mid - 0.01), (mid + 0.01, gx1)):                     # deux battants pleins
        g.box(a0, gy0, 0.05, a1, gy1, 2.72, "anth")
        g.box(a0 + 0.08, gy0 - 0.015, 0.15, a1 - 0.08, gy0, 2.62, "anth_dark")
    for x in (mid - 0.12, mid + 0.08):                                          # poignées verticales
        g.box(x, gy0 - 0.06, 0.9, x + 0.04, gy0 - 0.02, 1.7, "metal")
    # Corniche continue sur la façade et le portail.
    g.box(X(1) - T / 2 - 0.05, y0 - 0.18, LEVEL + PARAPET - 0.05, HW, y0 + 0.05, LEVEL + PARAPET + 0.12, "cornice")


def lot(p):
    g = p.get("jardin", "decor", 0)
    y_face = Y(16) + T / 2
    # Devant : jardinet à bordures (de part et d'autre de l'allée), allée en béton, dallage devant le portail, caniveau.
    for x0, x1 in ((-HW + 0.1, X(6) - 0.65), (X(7) + 0.65, X(11) - 0.1)):
        commun.lawn(g, x0 + 0.1, LOT_FRONT + 0.6, x1 - 0.1, Y(16) - T / 2 - 0.1, seed=int(x0 * 10) + 110, stripes=False)
        g.box(x0, LOT_FRONT + 0.5, 0.0, x1, LOT_FRONT + 0.6, 0.14, "border")
        rng = random.Random(int(x1 * 10))
        for _ in range(5):
            px = rng.uniform(x0 + 0.4, x1 - 0.4)
            g.box(px - 0.25, Y(16) - T / 2 - 0.7, 0.0, px + 0.25, Y(16) - T / 2 - 0.2, 0.16, "border")
            g.sphere(px, Y(16) - T / 2 - 0.45, 0.45, 0.22, "plant", 1.4)
    g.box(X(6) - 0.6, LOT_FRONT, 0.0, X(7) + 0.6, Y(16) - T / 2, 0.04, "concrete")
    g.box(X(11), LOT_FRONT, 0.0, HW, Y(16) - T / 2, 0.04, "paving")
    for k in range(int(W / 0.12)):                                                  # caniveau à grille
        x = -HW + 0.04 + k * 0.12
        g.box(x, LOT_FRONT - 0.35, -0.02, x + 0.05, LOT_FRONT - 0.05, 0.02, "black")
    # Cour des voitures (pavée, vide : la voiture viendra avec le joueur) ; jardin derrière ; murs latéraux et du fond.
    g.box(X(11) + T / 2, Y(16) + T / 2, 0.0, HW - 0.22, Y(1), 0.035, "paving")
    commun.lawn(g, -HW + 0.3, Y(4) + T / 2 + 0.2, X(11) + T / 2, LOT_BACK - 0.3, seed=111)
    commun.flower_bed(g, -HW + 0.3, LOT_BACK - 1.0, X(11), LOT_BACK - 0.35, seed=112)
    # Fermeture entre la façade et le mur latéral de gauche (dans l'alignement de la façade, même hauteur).
    g.box(-HW, Y(16) - T / 2, 0.0, X(1) - T / 2 + 0.01, Y(16) + T / 2, LEVEL + PARAPET, "wall")
    g.box(-HW, Y(16) - T / 2 - 0.18, LEVEL + PARAPET - 0.05, X(1) - T / 2, Y(16) + T / 2, LEVEL + PARAPET + 0.12, "cornice")
    g.box(-HW, Y(16) - T / 2 - 0.03, 0.0, X(1) - T / 2, Y(16) - T / 2, 0.3, "plinth")
    H = 2.3
    for wx in (-HW, HW - 0.22):
        g.box(wx, y_face, 0.0, wx + 0.22, LOT_BACK, H, "wall")
        g.box(wx - 0.02, y_face, H, wx + 0.24, LOT_BACK, H + 0.06, "cornice")
    g.box(-HW, LOT_BACK - 0.22, 0.0, HW, LOT_BACK, H, "wall")
    g.box(-HW, LOT_BACK - 0.24, H, HW, LOT_BACK + 0.02, H + 0.06, "cornice")


def main():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    coll = bpy.data.collections.get("maison_portail") or bpy.data.collections.new("maison_portail")
    if coll.name not in bpy.context.scene.collection.children:
        bpy.context.scene.collection.children.link(coll)
    parts = Parts(coll)
    facades(parts)
    roof_and_gate(parts)
    lot(parts)
    walls = commun.interior(parts, "maison_portail", (1, 11, 4, 16), LEVEL)
    manifest = commun.export_parts(parts, "maison_portail", LEVEL)
    print(f"[maison] maison portail : {len(manifest)} morceaux exportés ({walls} cloisons)")
    if "--" in sys.argv:
        commun.preview(sys.argv[sys.argv.index("--") + 1], "portail",
                       [("face", Vector((0.0, -26.0, 4.5)), Vector((0.0, -6.0, 1.6))),
                        ("trois_quarts", Vector((-15.0, -20.0, 10.0)), Vector((0.0, -1.0, 1.5))),
                        ("arriere", Vector((14.0, 26.0, 10.0)), Vector((0.0, 2.0, 2.0)))])


if __name__ == "__main__":
    main()
