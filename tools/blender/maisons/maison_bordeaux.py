"""Maison n°9 : maison blanche de plain-pied à toits bordeaux (dossier de photos du joueur), sur la parcelle de la
Maison Menthe (16 m × 20 m ; plan : tools/houses/maison_bordeaux_plan.py).

À exécuter dans Blender (ou : blender -b --python maison_bordeaux.py -- <dossier des aperçus>).
Ce qui vient des photos : murs blancs, soubassement gris clair ; toit à quatre pans en tôle bordeaux à nervures, rives
bordeaux, débords ; terrasse couverte en retrait au milieu de la façade, sous un auvent à quatre pans, avec son poteau
bordeaux ; portes en bois, fenêtres coulissantes en aluminium, appliques au-dessus des portes ; climatiseurs sur les
côtés ; grande pelouse, palmiers et arbustes le long du mur blanc ; portail coulissant au centre.
Les ouvertures (portes, fenêtres) sont lues dans le plan du jeu (data/houses/maison_bordeaux.json).
"""
import json
import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import commun  # noqa: E402
from commun import Parts, wall_piece  # noqa: E402

commun.PALETTE.update({
    "wall": "#F4F4F2", "plinth": "#C9CCCE", "roof": "#8E2A3A", "roof_dark": "#74202F", "fascia": "#7E2333",
    "alu": "#B5B9BC", "glass": "#9FC3D0", "wood": "#6B3E2A", "ceiling": "#F7F6F3", "light": "#FFF1C9",
    "concrete": "#D3CEC5", "metal": "#2B2D30", "ac": "#ECECE8", "palm": "#5E9A4E", "trunk": "#8E7155",
    "bush": "#5F9B55", "cap": "#B8BCBF",
})

LEVEL = 3.0
W, D = 16, 20
HW, HD = W / 2, D / 2
T = 0.25
X = lambda x: x - HW
Y = lambda z: HD - z
LOT_FRONT, LOT_BACK = -HD, HD

with open(os.path.join(commun.ROOT, "data", "houses", "maison_bordeaux.json"), encoding="utf-8") as f:
    PLAN = json.load(f)
OPEN = {(w["x"], w["z"], w["h"], w.get("l", 0)): w["open"] for w in PLAN["walls"] if w.get("open")}

FACADES = [
    ("arriere", "back", True, 3, 2, 14, -1),
    ("gauche", "left", False, 2, 3, 13, -1),
    ("droite", "right", False, 14, 3, 13, +1),
    ("avant_gauche", "front", True, 13, 2, 6, +1),
    ("avant_droite", "front", True, 13, 10, 14, +1),
    ("terrasse_gauche", "right", False, 6, 11, 13, +1),
    ("terrasse_droite", "left", False, 10, 11, 13, -1),
    ("terrasse_fond", "front", True, 11, 6, 10, +1),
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
    """Fenêtre coulissante en aluminium : deux vantaux décalés, cadre gris, appui."""
    mid = (u0 + u1) / 2
    wl.box(b, u0, u1, -0.04, -0.01, z0, z1, "glass")
    for a in ((u0, u0 + 0.05), (u1 - 0.05, u1), (mid - 0.03, mid + 0.03)):
        wl.box(b, a[0], a[1], -0.01, 0.03, z0, z1, "alu")
    for zz in ((z0, z0 + 0.05), (z1 - 0.05, z1)):
        wl.box(b, u0, u1, -0.01, 0.03, zz[0], zz[1], "alu")
    wl.box(b, mid - 0.03, mid + 0.03, -0.03, 0.0, z0, z1, "alu")
    wl.box(b, u0 - 0.04, u1 + 0.04, T / 2 - 0.02, T / 2 + 0.06, z0 - 0.06, z0, "plinth")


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
                du0, du1, dz0, dz1 = u0 + 0.08, u1 - 0.08, 0.0, 2.2
                for s_ in (-1, 1):
                    aa = du0 if s_ < 0 else du1 - 0.05
                    wl.box(b, aa, aa + 0.05, -T / 2, T / 2 + 0.03, dz0, dz1, "wood")
                wl.box(b, du0 - 0.05, du1 + 0.05, -T / 2, T / 2 + 0.03, dz1 - 0.05, dz1 + 0.05, "wood")
                c = (du0 + du1) / 2                                                     # applique au-dessus
                wl.box(b, c - 0.06, c + 0.06, T / 2, T / 2 + 0.08, 2.45, 2.62, "metal")
                wl.box(b, c - 0.04, c + 0.04, T / 2 + 0.02, T / 2 + 0.07, 2.47, 2.58, "light")
            else:
                du0, du1, dz0, dz1 = u0 + 0.1, u1 - 0.1, 0.95, 2.15
                window(b, wl, du0, du1, dz0, dz1)
            ta, tb = sorted((wl.c - wl.o * 0.4, wl.c + wl.o * 0.4))
            holes.append((du0, ta, dz0, du1, tb, dz1) if horizontal else (ta, du0, dz0, tb, du1, dz1))
        u_a, u_b = (X(a), X(b_)) if horizontal else tuple(sorted((Y(a), Y(b_))))
        u_a, u_b = u_a - T / 2, u_b + T / 2
        ta, tb = sorted((wl.c - T / 2, wl.c + T / 2))
        box = (u_a, ta, 0.0, u_b, tb, LEVEL) if horizontal else (ta, u_a, 0.0, tb, u_b, LEVEL)
        wall_piece(b, box, holes)
        wl.box(b, u_a, u_b, T / 2, T / 2 + 0.03, 0.0, 0.35, "plinth")
    # Climatiseurs sur les deux côtés.
    for name, x, out in (("gauche", X(2), -1), ("droite", X(14), 1)):
        g = p.items[name][0]
        for y in (Y(5), Y(9)):
            xa, xb = sorted((x + out * T / 2, x + out * (T / 2 + 0.36)))
            g.box(xa, y - 0.42, 1.6, xb, y + 0.42, 2.2, "ac")
            ga, gb = sorted((x + out * (T / 2 + 0.36), x + out * (T / 2 + 0.38)))
            g.box(ga, y - 0.1, 1.68, gb, y + 0.32, 2.1, "metal")


def hip_roof(r, xa, xb, ya, yb, eave, rate, ribs=True):
    """Toit à quatre pans en tôle bordeaux (faîtage dans le sens le plus long), nervures, rives bordeaux."""
    w, d = xb - xa, yb - ya
    half = min(w, d) / 2
    ridge = eave + half * rate
    xc, yc = (xa + xb) / 2, (ya + yb) / 2
    c = [(xa, ya, eave), (xb, ya, eave), (xb, yb, eave), (xa, yb, eave)]
    if w >= d:
        r1, r2 = (xa + half, yc, ridge), (xb - half, yc, ridge)
    else:
        r1, r2 = (xc, ya + half, ridge), (xc, yb - half, ridge)
    bm = bmesh.new()
    v = [bm.verts.new(p) for p in c] + [bm.verts.new(r1)]
    same = abs(r1[0] - r2[0]) < 1e-4 and abs(r1[1] - r2[1]) < 1e-4
    if same:
        faces = ((v[0], v[1], v[4]), (v[1], v[2], v[4]), (v[2], v[3], v[4]), (v[3], v[0], v[4]), (v[3], v[2], v[1], v[0]))
    else:
        v.append(bm.verts.new(r2))
        if w >= d:
            faces = ((v[0], v[1], v[5], v[4]), (v[2], v[3], v[4], v[5]), (v[3], v[0], v[4]), (v[1], v[2], v[5]), (v[3], v[2], v[1], v[0]))
        else:
            faces = ((v[1], v[2], v[5], v[4]), (v[3], v[0], v[4], v[5]), (v[0], v[1], v[4]), (v[2], v[3], v[5]), (v[3], v[2], v[1], v[0]))
    for face in faces:
        bm.faces.new(face)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    r._merge(bm, "roof")
    if ribs:  # nervures de la tôle, du faîtage vers l'égout (lignes un peu plus foncées)
        for side in range(4):
            a, b_ = Vector(c[side]), Vector(c[(side + 1) % 4])
            n = int((b_ - a).length / 0.45)
            for k in range(1, n):
                t = k / n
                foot = a.lerp(b_, t)
                ridge_pt = Vector((foot.x, foot.y, ridge))  # point du faîtage en face (ou son extrémité, sur une croupe)
                ridge_pt.x = min(max(foot.x, min(r1[0], r2[0])), max(r1[0], r2[0]))
                ridge_pt.y = min(max(foot.y, min(r1[1], r2[1])), max(r1[1], r2[1]))
                head = foot.lerp(ridge_pt, 0.97)
                mid, length = (foot + head) / 2, (head - foot).length
                direction = (head - foot).normalized()
                yaw = math.atan2(direction.y, direction.x)
                pitch = math.asin(max(-1.0, min(1.0, direction.z)))
                m = Matrix.Translation(mid + Vector((0, 0, 0.03))) @ Matrix.Rotation(yaw, 4, "Z") @ Matrix.Rotation(-pitch, 4, "Y") \
                    @ Matrix.Diagonal((length, 0.035, 0.03, 1.0))
                r.oriented_box(m, "roof_dark")
    for side in range(4):  # rives bordeaux
        a, b_ = Vector(c[side]), Vector(c[(side + 1) % 4])
        mid, length = (a + b_) / 2, (b_ - a).length
        yaw = math.atan2(b_.y - a.y, b_.x - a.x)
        r.oriented_box(Matrix.Translation(mid - Vector((0, 0, 0.1))) @ Matrix.Rotation(yaw, 4, "Z") @ Matrix.Diagonal((length + 0.05, 0.06, 0.22, 1.0)), "fascia")
    r.box(xa + 0.05, ya + 0.05, eave - 0.2, xb - 0.05, yb - 0.05, eave - 0.18, "ceiling")    # sous-face


def roof(p):
    r = p.get("toit", "roof", 0)
    over = 0.55
    hip_roof(r, X(2) - T / 2 - over, X(14) + T / 2 + over, Y(13) - T / 2 - over, Y(3) + T / 2 + over, LEVEL + 0.05, 0.42)


def terrace(p):
    """Auvent de la terrasse (petit toit à quatre pans en avancée), plafond blanc, poteau bordeaux, marche."""
    g = p.get("terrasse", "front", 0, {"x": 8, "z": 14, "h": True, "level": 0})
    x0, x1, yb, yf = X(6) - 0.15, X(10) + 0.15, Y(11), Y(14)
    g.box(x0, yf, LEVEL - 0.2, x1, Y(13), LEVEL - 0.05, "ceiling")
    g.box(x0, yf, LEVEL - 0.05, x1, Y(13), LEVEL + 0.02, "fascia")
    hip_roof(g, x0 - 0.3, x1 + 0.3, yf - 0.45, Y(12.4), LEVEL - 0.1, 0.42)
    g.box(X(10) - 0.12, yf + 0.05, 0.0, X(10) + 0.12, yf + 0.29, LEVEL - 0.15, "fascia")           # poteau bordeaux
    g.box(x0, yf - 0.4, 0.0, x1, Y(13), 0.14, "concrete")                                          # marche
    for x in (X(7), X(9)):
        g.box(x - 0.08, (Y(11) + Y(13)) / 2 - 0.08, LEVEL - 0.22, x + 0.08, (Y(11) + Y(13)) / 2 + 0.08, LEVEL - 0.2, "light")


def palm(g, x, y, h):
    """Cocotier du jardin (végétation partagée : tools/blender/plantes.py)."""
    commun.palm(g, x, y, h)



def lot(p):
    g = p.get("jardin", "decor", 0)
    # Allée du portail à la terrasse ; pelouses devant, sur les côtés et derrière.
    g.box(-1.0, LOT_FRONT, 0.0, 1.0, Y(14) - 0.4, 0.035, "concrete")
    front = Y(13) - T / 2 - 0.3
    commun.lawn(g, -HW + 0.3, LOT_FRONT + 0.35, -1.15, front, seed=91)
    commun.lawn(g, 1.15, LOT_FRONT + 0.35, HW - 0.3, front, seed=92)
    commun.lawn(g, -HW + 0.3, Y(13) - T / 2 - 0.2, X(2) - T / 2 - 0.15, Y(3) + T / 2, seed=93, stripes=False)
    commun.lawn(g, X(14) + T / 2 + 0.15, Y(13) - T / 2 - 0.2, HW - 0.3, Y(3) + T / 2, seed=94, stripes=False)
    commun.lawn(g, -HW + 0.3, Y(3) + T / 2 + 0.2, HW - 0.3, LOT_BACK - 0.3, seed=95)
    # Arbustes le long des murs, palmiers dans les angles.
    for k in range(9):
        y = LOT_FRONT + 1.0 + k * 1.9
        commun.shrub(g, -HW + 0.6, y, 0.04, 0.46, 0.9)
        commun.shrub(g, HW - 0.6, y, 0.04, 0.46, 0.9)
    for x, y, h in ((-HW + 1.3, LOT_FRONT + 1.3, 3.4), (HW - 1.3, LOT_FRONT + 1.3, 3.0), (-HW + 1.3, LOT_BACK - 1.2, 3.6)):
        palm(g, x, y, h)
    # Mur blanc, chaperon gris ; portail coulissant gris (lames) au centre.
    H = 2.2
    gate0, gate1 = X(6), X(10)
    y0, y1 = LOT_FRONT, LOT_FRONT + 0.22
    for a0, a1 in ((-HW, gate0 - 0.35), (gate1 + 0.35, HW)):
        g.box(a0, y0, 0.0, a1, y1, H, "wall")
        g.box(a0 - 0.02, y0 - 0.04, H, a1 + 0.02, y1 + 0.04, H + 0.07, "cap")
    for px in (gate0 - 0.35, gate1):
        g.box(px, y0 - 0.05, 0.0, px + 0.35, y1 + 0.05, H + 0.15, "wall")
        g.box(px + 0.1, y0 - 0.08, 1.8, px + 0.25, y0 - 0.05, 2.0, "light")
    for wx in (-HW, HW - 0.22):
        g.box(wx, LOT_FRONT, 0.0, wx + 0.22, LOT_BACK, H, "wall")
        g.box(wx - 0.02, LOT_FRONT, H, wx + 0.24, LOT_BACK, H + 0.07, "cap")
    g.box(-HW, LOT_BACK - 0.22, 0.0, HW, LOT_BACK, H, "wall")
    g.box(-HW, LOT_BACK - 0.24, H, HW, LOT_BACK + 0.02, H + 0.07, "cap")
    g.box(gate0 - 4.6, y1 + 0.24, 0.0, gate1, y1 + 0.5, 0.04, "metal")
    v = p.get("portail", "decor", 0)
    gy0, gy1 = y1 + 0.26, y1 + 0.34
    for k in range(14):
        z = 0.12 + k * 0.145
        v.box(gate0, gy0, z, gate1, gy1, z + 0.11, "alu")
    for x in (gate0, gate1 - 0.06):
        v.box(x, gy0 - 0.01, 0.06, x + 0.06, gy1 + 0.01, H - 0.05, "metal")
    for x in (gate0 + 0.3, gate1 - 0.3):
        v.cylinder(x, (gy0 + gy1) / 2, 0.0, 0.05, 0.07, "metal", segments=10)
    p.gate("portail", -((gate1 - gate0) + 0.3), (gate0 + gate1) / 2, LOT_FRONT, W, D, radius=2.6)


def main():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    coll = bpy.data.collections.get("maison_bordeaux") or bpy.data.collections.new("maison_bordeaux")
    if coll.name not in bpy.context.scene.collection.children:
        bpy.context.scene.collection.children.link(coll)
    parts = Parts(coll)
    facades(parts)
    terrace(parts)
    roof(parts)
    lot(parts)
    # Cloisons d'après le plan, sans les murs de la terrasse en retrait (modélisés en façade ci-dessus).
    skip = lambda w: (w["h"] and w["z"] == 11 and 6 <= w["x"] < 10) or (not w["h"] and w["x"] in (6, 10) and w["z"] >= 11)
    walls = commun.interior(parts, "maison_bordeaux", (2, 14, 3, 13), LEVEL, skip=skip)
    manifest = commun.export_parts(parts, "maison_bordeaux", LEVEL)
    print(f"[maison] maison bordeaux : {len(manifest)} morceaux exportés ({walls} cloisons)")
    if "--" in sys.argv:
        commun.preview(sys.argv[sys.argv.index("--") + 1], "menthe",
                       [("face", Vector((0.0, -30.0, 6.0)), Vector((0.0, -2.0, 1.8))),
                        ("trois_quarts", Vector((17.0, -22.0, 11.0)), Vector((0.0, 0.0, 1.8))),
                        ("arriere", Vector((-14.0, 26.0, 10.0)), Vector((0.0, 2.0, 2.0)))])


if __name__ == "__main__":
    main()
