"""Briques communes des immeubles locatifs (Résidence Bel-Air, Résidence des Tamarins) : repère de la parcelle, murs de
façade percés d'après le plan du jeu (data/houses/<plan>.json), menuiseries de base. Chaque immeuble fournit son
« style » (fenêtre, porte, habillage de la façade) ; les cloisons viennent de commun.interior, les sols et l'escalier
sont dessinés par le moteur d'après le plan.
"""
import json
import math
import os

import bmesh
from mathutils import Matrix, Vector

import commun
from commun import wall_piece

T = 0.25          # épaisseur des murs de façade
WINDOW_SILL = 0.9  # allège des fenêtres (m au-dessus du plancher)
OPENING_TOP = 2.25  # haut des portes et des fenêtres


class Lot:
    """Repère Blender d'une parcelle : X vers +x du plan, Y vers -z (la rue, côté +z du plan, est vers -Y)."""

    def __init__(self, plan_name):
        with open(os.path.join(commun.ROOT, "data", "houses", plan_name + ".json"), encoding="utf-8") as f:
            self.plan = json.load(f)
        self.W, self.D = self.plan["width"], self.plan["depth"]
        self.HW, self.HD = self.W / 2, self.D / 2
        self.open = {(w["x"], w["z"], w["h"], w.get("l", 0)): w["open"] for w in self.plan["walls"] if w.get("open")}

    def X(self, x):
        return x - self.HW

    def Y(self, z):
        return self.HD - z


class Wall:
    """Une façade : u le long du mur, t vers l'extérieur depuis l'axe du mur (face extérieure en t = T / 2)."""

    def __init__(self, lot, horizontal, line, out):
        self.lot = lot
        self.h = horizontal
        self.c = lot.Y(line) if horizontal else lot.X(line)
        self.o = -out if horizontal else out

    def box(self, b, u0, u1, t0, t1, z0, z1, color):
        ta, tb = sorted((self.c + self.o * t0, self.c + self.o * t1))
        ua, ub = sorted((u0, u1))
        if self.h:
            b.box(ua, ta, z0, ub, tb, z1, color)
        else:
            b.box(ta, ua, z0, tb, ub, z1, color)

    def point(self, u, t):
        """Position (x, y) Blender d'un point de la façade."""
        tt = self.c + self.o * t
        return (u, tt) if self.h else (tt, u)

    def disc(self, b, u, z, radius, t0, t1, color, segments=28):
        """Disque posé à plat sur la façade (hublot, rosace), épaisseur t0 -> t1."""
        x, y = self.point(u, (t0 + t1) / 2)
        depth = abs(t1 - t0)
        if self.h:
            b.cylinder(x, y, z, radius, depth, color, segments=segments, axis="Y")
        else:
            m = Matrix.Translation((x, y, z)) @ Matrix.Rotation(math.pi / 2, 4, "Y") @ Matrix.Diagonal((radius * 2, radius * 2, depth, 1.0))
            import bmesh
            bm = bmesh.new()
            bmesh.ops.create_cone(bm, cap_ends=True, segments=segments, radius1=0.5, radius2=0.5, depth=1.0, matrix=m)
            b._merge(bm, color)

    def cell(self, i):
        lot = self.lot
        return (lot.X(i), lot.X(i + 1)) if self.h else tuple(sorted((lot.Y(i), lot.Y(i + 1))))

    def span(self, a, b_):
        lot = self.lot
        u_a, u_b = (lot.X(a), lot.X(b_)) if self.h else tuple(sorted((lot.Y(a), lot.Y(b_))))
        return u_a - T / 2, u_b + T / 2


def strips(wl, b, u_a, u_b, z0, z1, t0, t1, color, holes, pad=0.06):
    """Bande horizontale (rainure, bandeau) le long de la façade, interrompue par les ouvertures qu'elle traverse."""
    cuts = sorted((h0 - pad, h1 + pad) for h0, h1, hz0, hz1 in holes if hz0 - pad < z1 and z0 < hz1 + pad)
    cursor = u_a
    for c0, c1 in cuts:
        if c0 > cursor:
            wl.box(b, cursor, c0, t0, t1, z0, z1, color)
        cursor = max(cursor, c1)
    if cursor < u_b:
        wl.box(b, cursor, u_b, t0, t1, z0, z1, color)


def glazing(b, wl, u0, u1, z0, z1, frame, mullion=True, transom=None):
    """Menuiserie vitrée dans l'épaisseur du mur : vitre transparente, dormant, meneau, imposte éventuelle."""
    wl.box(b, u0, u1, -0.03, -0.015, z0, z1, "glass")
    f = 0.055
    for a in ((u0, u0 + f), (u1 - f, u1)):
        wl.box(b, a[0], a[1], -0.05, 0.02, z0, z1, frame)
    for zz in ((z0, z0 + f), (z1 - f, z1)):
        wl.box(b, u0, u1, -0.05, 0.02, zz[0], zz[1], frame)
    if mullion:
        m = (u0 + u1) / 2
        wl.box(b, m - 0.03, m + 0.03, -0.045, 0.015, z0, z1, frame)
    if transom:
        wl.box(b, u0, u1, -0.045, 0.015, transom - 0.025, transom + 0.025, frame)
    # Tableau : retour d'enduit clair dans l'épaisseur (le mur est coupé net par wall_piece).


def box_sides(house, levels):
    """Les quatre façades d'un volume rectangulaire (x0, x1, z0, z1), à chaque niveau."""
    x0, x1, z0, z1 = house
    return [(f"{name}_{lv}", side, lv, h, line, a, b_, out) for lv in range(levels)
            for name, side, h, line, a, b_, out in (("facade", "front", True, z1, x0, x1, +1), ("arriere", "back", True, z0, x0, x1, -1),
                                                    ("gauche", "left", False, x0, z0, z1, -1), ("droite", "right", False, x1, z0, z1, +1))]


def facades(parts, lot, house, levels, level_h, style, sides=None):
    """Façades percées des portes et fenêtres du plan ; style.window / style.door habillent chaque ouverture, style.dress
    la façade entière (bandeaux, rainures, soubassement). sides : liste (nom, côté, niveau, horizontale ?, ligne,
    début, fin, sens du dehors) pour les volumes qui changent d'un niveau à l'autre ; sinon le rectangle house."""
    for name, side, lv, horizontal, line, a, b_, out in (sides or box_sides(house, levels)):
        wl = Wall(lot, horizontal, line, out)
        mid = (a + b_) // 2
        kind_name = name.rsplit("_", 1)[0]
        edge = {"x": mid, "z": line, "h": True} if horizontal else {"x": line, "z": mid, "h": False}
        b = parts.get(name, side, lv, {**edge, "level": lv})
        base = lv * level_h
        holes, spans = [], []
        for i in range(a, b_):
            kind = lot.open.get((i, line, True, lv) if horizontal else (line, i, False, lv))
            if not kind:
                continue
            u0, u1 = wl.cell(i)
            if kind == "door":
                du0, du1, dz0, dz1 = u0 + 0.06, u1 - 0.06, base, base + OPENING_TOP
                style.door(b, wl, du0, du1, dz0, dz1, lv, kind_name)
            else:
                du0, du1, dz0, dz1 = style.window_box(u0, u1, base, lv, kind_name) if hasattr(style, "window_box")                     else (u0 + 0.1, u1 - 0.1, base + WINDOW_SILL, base + OPENING_TOP)
                style.window(b, wl, du0, du1, dz0, dz1, lv, kind_name)
            spans.append((du0, du1, dz0, dz1))
            ta, tb = sorted((wl.c - wl.o * 0.4, wl.c + wl.o * 0.4))
            holes.append((du0, ta, dz0, du1, tb, dz1) if horizontal else (ta, du0, dz0, tb, du1, dz1))
        u_a, u_b = wl.span(a, b_)
        ta, tb = sorted((wl.c - T / 2, wl.c + T / 2))
        box = (u_a, ta, base, u_b, tb, base + level_h) if horizontal else (ta, u_a, base, tb, u_b, base + level_h)
        wall_piece(b, box, holes)
        style.dress(b, wl, u_a, u_b, base, lv, kind_name, spans)


def arch_bay(b, xa, xb, y0, y1, spring, rise, top, color):
    """Travée d'arcade : bandeau plein au-dessus d'un arc surbaissé (anse de panier), de y0 à y1 (épaisseur)."""
    n = 14
    pts = [(xa, top), (xb, top), (xb, spring)]
    for k in range(1, n):
        a = math.pi * k / n
        pts.append(((xa + xb) / 2 + (xb - xa) / 2 * math.cos(a), spring + rise * math.sin(a)))
    pts.append((xa, spring))
    bm = bmesh.new()
    fa = [bm.verts.new((x, y0, z)) for x, z in pts]
    fb = [bm.verts.new((x, y1, z)) for x, z in pts]
    bm.faces.new(fa)
    bm.faces.new(list(reversed(fb)))
    for i in range(len(pts)):
        j = (i + 1) % len(pts)
        bm.faces.new((fa[i], fa[j], fb[j], fb[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    b._merge(bm, color)


def hip_roof(r, xa, xb, ya, yb, eave, rate, color, row_color, rows=10):
    """Toit à quatre pans (faîtage dans le sens le plus long, ici le long de X), rangs de tuiles ou d'ardoises
    parallèles à l'égout ; renvoie la hauteur du faîtage."""
    half = min(xb - xa, yb - ya) / 2
    ridge = eave + half * rate
    yc = (ya + yb) / 2
    c = [(xa, ya, eave), (xb, ya, eave), (xb, yb, eave), (xa, yb, eave)]
    r1, r2 = (xa + half, yc, ridge), (xb - half, yc, ridge)
    bm = bmesh.new()
    v = [bm.verts.new(q) for q in c] + [bm.verts.new(r1), bm.verts.new(r2)]
    for face in ((v[0], v[1], v[5], v[4]), (v[2], v[3], v[4], v[5]), (v[3], v[0], v[4]), (v[1], v[2], v[5]), (v[3], v[2], v[1], v[0])):
        bm.faces.new(face)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    r._merge(bm, color)
    quads = ((c[0], c[1], r2, r1), (c[2], c[3], r1, r2), (c[3], c[0], r1, r1), (c[1], c[2], r2, r2))
    for a, b_, cc, d in ((Vector(q[0]), Vector(q[1]), Vector(q[2]), Vector(q[3])) for q in quads):
        for k in range(1, rows):
            f = k / rows
            p0, p1 = a.lerp(d, f), b_.lerp(cc, f)
            mid, length = (p0 + p1) / 2, (p1 - p0).length
            if length < 0.05:
                continue
            yaw = math.atan2((p1 - p0).y, (p1 - p0).x)
            r.oriented_box(Matrix.Translation(mid + Vector((0, 0, 0.03))) @ Matrix.Rotation(yaw, 4, "Z")
                           @ Matrix.Diagonal((length, 0.05, 0.035, 1.0)), row_color)
    r.box(r1[0], yc - 0.08, ridge - 0.02, r2[0], yc + 0.08, ridge + 0.08, row_color)
    return ridge


def export(parts, house_name, plan_name, house, level_h, views, skip=None):
    import sys
    from mathutils import Vector
    walls = commun.interior(parts, plan_name, house, level_h, skip=skip)
    manifest = commun.export_parts(parts, house_name, level_h)
    print(f"[maison] {house_name} : {len(manifest)} morceaux exportés ({walls} cloisons)")
    if "--" in sys.argv and len(sys.argv) > sys.argv.index("--") + 1:
        commun.preview(sys.argv[sys.argv.index("--") + 1], house_name,
                       [(n, Vector(e), Vector(t)) for n, e, t in views])
