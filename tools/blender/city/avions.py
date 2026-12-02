"""Avion de ligne modelé (biréacteur régional) : fuselage profilé par sections (nez arrondi, cylindre, queue relevée et
effilée), ailes basses en flèche avec dièdre et winglets, réacteurs sous les ailes, dérive et empennage horizontal en
flèche, hublots, vitres du cockpit, portes, train d'atterrissage ; livrée blanche à bandeau et dérive lilas (couleurs
de la compagnie de la ville, sans marque). Repère de l'avion : avant = +f, gauche = +s, haut = h (mètres)."""
import math

from mathutils import Matrix, Vector

from .common import PALETTE, to_blender

PALETTE.update({
    "plane_white": "#F4F5F7", "plane_belly": "#D9DCE1", "plane_lilac": "#8E63B8", "plane_lilac_light": "#B595D6",
    "plane_window": "#2A3440", "plane_metal": "#A9AFB6", "plane_dark": "#3A3F46", "plane_tyre": "#26272B",
    "plane_door": "#C9CDD3",
})


class Plane:
    def __init__(self, b, x, z, yaw, scale=1.0):
        self.b, self.x, self.z, self.yaw, self.s = b, x, z, yaw, scale

    def pt(self, f, sd, h):
        """Point du jeu (x, z, y) depuis le repère de l'avion (cap yaw : 0 = vers +X du jeu, positif vers +Z)."""
        c, n = math.cos(self.yaw), math.sin(self.yaw)
        return (self.x + self.s * (f * c - sd * n), self.z + self.s * (f * n + sd * c), h * self.s)

    def face(self, pts, color):
        """Face des deux côtés (l'avion se voit de partout)."""
        p = [self.pt(*q) for q in pts]
        self.b.face3d(p, color)
        self.b.face3d(p[::-1], color)

    def loft(self, sections, color, n=16, colors=None):
        """Volume de révolution le long de l'avant : sections = [(f, h_centre, rayon_côté, rayon_haut)] ; colors :
        fonction (indice de section, angle) -> couleur (livrée), sinon une seule couleur."""
        rings = []
        for f, hc, rs, rh in sections:
            rings.append([(f, rs * math.cos(a), hc + rh * math.sin(a)) for a in (k / n * math.tau for k in range(n))])
        for i in range(len(rings) - 1):
            for k in range(n):
                a = (k + 0.5) / n * math.tau
                col = colors(i, a) if colors else color
                self.face([rings[i][k], rings[i][(k + 1) % n], rings[i + 1][(k + 1) % n], rings[i + 1][k]], col)
        for ring in (rings[0], rings[-1]):                                    # bouts fermés
            self.face(ring, color)

    def slab(self, outline, h0, thick, color, color_bottom=None):
        """Plaque épaisse (aile, empennage) : contour [(f, s)] à la hauteur h0, épaisseur thick, côtés fermés."""
        top = [(f, sd, h0 + thick) for f, sd in outline]
        bot = [(f, sd, h0) for f, sd in outline]
        self.face(top, color)
        self.face(bot, color_bottom or color)
        for i in range(len(outline)):
            j = (i + 1) % len(outline)
            self.face([bot[i], bot[j], top[j], top[i]], color)

    def wing(self, side, root_f, root_h, span, root_chord, tip_chord, sweep, dihedral, thick, color):
        """Aile en flèche avec dièdre (plaque inclinée)."""
        tip_s = side * span
        lead_root, trail_root = root_f + root_chord * 0.5, root_f - root_chord * 0.5
        lead_tip = lead_root - span * math.tan(sweep)
        trail_tip = lead_tip - tip_chord
        rise = span * math.tan(dihedral)
        pts = [(lead_root, side * 1.0, root_h), (lead_tip, tip_s, root_h + rise),
               (trail_tip, tip_s, root_h + rise), (trail_root, side * 1.0, root_h)]
        top = [(f, sd, h + thick * (1.0 if abs(sd) < 1.5 else 0.4)) for f, sd, h in pts]
        self.face(top, color)
        self.face(pts, "plane_belly")
        for i in range(4):
            j = (i + 1) % 4
            self.face([pts[i], pts[j], top[j], top[i]], color)
        # Winglet relevé au bout de l'aile.
        wl = [(lead_tip, tip_s, root_h + rise), (trail_tip + 0.2, tip_s, root_h + rise),
              (trail_tip - 0.3, tip_s + side * 0.1, root_h + rise + 1.4), (lead_tip - 0.6, tip_s + side * 0.1, root_h + rise + 1.4)]
        self.face(wl, "plane_lilac")
        return lead_tip, tip_s, root_h + rise

    def cylinder(self, f0, f1, sd, h, r, color, n=14):
        """Cylindre le long de l'avant (réacteur, roue couchée...)."""
        a, c = Vector(to_blender(*self.pt(f0, sd, h))), Vector(to_blender(*self.pt(f1, sd, h)))
        d = c - a
        rot = Vector((0.0, 0.0, 1.0)).rotation_difference(d.normalized()).to_matrix().to_4x4()
        self.b.cone(Matrix.Translation((a + c) / 2) @ rot, n, r * self.s, r * self.s, d.length, color)

    def strut(self, p0, p1, r, color):
        a, c = Vector(to_blender(*self.pt(*p0))), Vector(to_blender(*self.pt(*p1)))
        d = c - a
        rot = Vector((0.0, 0.0, 1.0)).rotation_difference(d.normalized()).to_matrix().to_4x4()
        self.b.cone(Matrix.Translation((a + c) / 2) @ rot, 8, r * self.s, r * self.s, d.length, color)


def airliner(b, x, z, yaw, length=24.0):
    """Biréacteur régional d'environ `length` m (proportions d'un avion de 30 m réduit à l'échelle du jeu)."""
    p = Plane(b, x, z, yaw, length / 30.0)
    hc = 3.2                                                  # axe du fuselage (train sorti)
    R = 1.85
    secs = [(15.0, hc - 0.35, 0.05, 0.05), (14.7, hc - 0.3, 0.75, 0.7), (14.1, hc - 0.2, 1.3, 1.25), (13.2, hc - 0.08, 1.65, 1.6),
            (12.0, hc, 1.82, 1.82), (10.0, hc, R, R)]
    secs += [(f, hc, R, R) for f in (6.0, 2.0, -2.0, -6.0)]
    secs += [(-8.5, hc + 0.15, 1.75, 1.7), (-10.5, hc + 0.45, 1.4, 1.35), (-12.5, hc + 0.9, 0.95, 0.85),
             (-14.2, hc + 1.3, 0.4, 0.35), (-15.0, hc + 1.45, 0.08, 0.08)]

    def livery(i, a):
        h = math.sin(a)
        if h < -0.55:
            return "plane_belly"
        if 3 <= i <= 10 and -0.05 < h < 0.12:
            return "plane_lilac"                               # bandeau sous les hublots
        return "plane_white"
    p.loft(secs, "plane_white", 20, livery)
    # Hublots (deux côtés), vitres du cockpit, portes.
    for side in (1, -1):
        for k in range(22):
            f = 10.2 - k * 0.78
            p.face([(f, side * (R + 0.01), hc + 0.42), (f - 0.32, side * (R + 0.01), hc + 0.42),
                    (f - 0.32, side * (R + 0.01), hc + 0.85), (f, side * (R + 0.01), hc + 0.85)], "plane_window")
        p.face([(13.75, side * 1.42, hc + 0.55), (13.0, side * 1.68, hc + 0.62), (13.0, side * 1.6, hc + 1.12),
                (13.6, side * 1.28, hc + 1.05)], "plane_window")
        for f in (11.4, -10.0):                                 # portes avant et arrière
            p.face([(f, side * (R + 0.012), hc - 0.9), (f - 0.85, side * (R + 0.012), hc - 0.9),
                    (f - 0.85, side * (R + 0.012), hc + 1.0), (f, side * (R + 0.012), hc + 1.0)], "plane_door")
    p.face([(14.25, 0.55, hc + 0.95), (14.25, -0.55, hc + 0.95), (13.7, -0.75, hc + 1.3), (13.7, 0.75, hc + 1.3)], "plane_window")
    # Ailes basses en flèche, réacteurs sous les ailes, mâts.
    for side in (1, -1):
        p.wing(side, 1.0, hc - 1.25, 14.0, 5.6, 1.6, math.radians(24), math.radians(5), 0.5, "plane_white")
        ef, es, eh = 3.4, side * 5.0, hc - 2.15
        p.cylinder(ef + 1.6, ef - 1.8, es, eh, 0.95, "plane_white")
        p.cylinder(ef + 1.62, ef + 1.3, es, eh, 0.88, "plane_dark")          # entrée d'air
        p.cylinder(ef + 1.0, ef - 0.6, es, eh, 0.97, "plane_lilac")          # capot aux couleurs de la compagnie
        p.cylinder(ef - 1.8, ef - 2.5, es, eh, 0.55, "plane_metal")          # tuyère
        p.slab([(ef + 0.5, es + 0.08), (ef - 1.2, es + 0.08), (ef - 1.6, es - 0.08), (ef + 0.2, es - 0.08)], eh + 0.6, 0.55, "plane_white")
    # Dérive et empennage horizontal en flèche (lilas, bord blanc).
    fin = [(-9.6, 0.0, hc + 1.5), (-14.6, 0.0, hc + 1.5), (-15.6, 0.0, hc + 6.9), (-13.4, 0.0, hc + 6.9)]
    for side in (0.12, -0.12):
        p.face([(f, side, h) for f, _, h in fin], "plane_lilac")
    p.face([(f, 0.12, h) for f, _, h in fin[2:]] + [(f, -0.12, h) for f, _, h in fin[2:][::-1]], "plane_lilac")
    p.face([(-9.6, 0.12, hc + 1.5), (-13.4, 0.12, hc + 6.9), (-13.4, -0.12, hc + 6.9), (-9.6, -0.12, hc + 1.5)], "plane_lilac_light")
    for side in (1, -1):
        p.slab([(-12.4, side * 0.6), (-14.3, side * 5.2), (-15.4, side * 5.2), (-14.9, side * 0.6)], hc + 1.25, 0.22, "plane_white")
    # Train d'atterrissage : avant, principal (deux jambes), roues.
    p.strut((12.4, 0.0, hc - 1.6), (12.4, 0.0, 0.45), 0.09, "plane_metal")
    p.cylinder(12.4 + 0.02, 12.4 - 0.02, 0.25, 0.4, 0.38, "plane_tyre", 10)
    for side in (1, -1):
        p.strut((0.6, side * 2.6, hc - 1.3), (0.6, side * 2.6, 0.55), 0.13, "plane_metal")
        a, c = Vector(to_blender(*p.pt(0.6, side * 2.35, 0.55))), Vector(to_blender(*p.pt(0.6, side * 2.95, 0.55)))
        d = c - a
        rot = Vector((0.0, 0.0, 1.0)).rotation_difference(d.normalized()).to_matrix().to_4x4()
        b.cone(Matrix.Translation((a + c) / 2) @ rot, 14, 0.55 * p.s, 0.55 * p.s, d.length, "plane_tyre")
    # Emprise au sol (x0, z0, x1, z1) du jeu, pour bloquer le passage sous l'avion.
    pts = [p.pt(f, sd, 0) for f, sd in ((15, 0), (-15.5, 0), (1, 15), (1, -15), (-14, 5.2), (-14, -5.2))]
    return (min(q[0] for q in pts), min(q[1] for q in pts), max(q[0] for q in pts), max(q[1] for q in pts))
