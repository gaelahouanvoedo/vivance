"""Car scolaire : minibus d'école à capot court (7,5 m x 2,3 m x 2,7 m), modélisé comme le taxi (pas un assemblage
de pavés).

Caisse découpée dans un profil de côté (pavillon aux coins arrondis, pare-brise incliné, passage de roue arrière
arrondi), extrudée en largeur, montants légèrement rentrés vers le toit, arêtes biseautées ; avant : ailes avec
passages de roues et capot plongeant, chacun extrudé à sa largeur. Vitres encastrées dans leur cadre noir (rangée de
fenêtres à guillotine, pare-brise en deux parties, porte passagers vitrée à droite, côté trottoir : on roule à
droite), porte de secours à l'arrière. Livrée jaune d'école, bande noire et baguettes de protection, inscription
« ÉCOLE » en volume sur les flancs et à l'arrière (city/lettrage.py, jamais de marque), panneau « ARRÊT » rabattu
contre le flanc gauche, feux d'alerte, phares ronds, rétroviseurs sur bras. Repère Blender : l'avant vers +Y (le
jeu : -Z), origine au sol, au centre ; dimensions réelles.
"""
import math

import bmesh
from mathutils import Matrix, Vector

from . import common, lettrage
from .taxi import CHROME, GLASS, LAMP, TAIL, AMBER, TYRE, Car, arc, bevel, bisect, box, cylinder_x, extrude_profile, panel

YELLOW, BLACK, WHITE, RED = "bus_ecole", "bus_ecole_noir", "bus_ecole_blanc", "bus_ecole_rouge"
COLORS = {YELLOW: "#F3B33D", BLACK: "#3B3442", WHITE: "#FBF8F2", RED: "#D9534A"}

HALF = 1.15                    # demi-largeur de la caisse (2,3 m)
SILL = 0.40                    # bas de caisse
WHEEL_R, ARCH_R = 0.46, 0.55
FRONT_AXLE, REAR_AXLE = 2.80, -1.85
NOSE, TAIL_Y = 3.75, -3.75
BELT = 1.45                    # ligne de ceinture : bas des fenêtres
WIN_LOW, WIN_TOP = 1.50, 2.24  # vitres latérales
ROOF = 2.62                    # pavillon (trappes et feux jusqu'à 2,70)
TAPER = 0.96                   # resserrement des flancs au niveau du toit
REAR_R, FRONT_R = 0.14, 0.22   # rayons des coins du pavillon (arrière, au-dessus du pare-brise)
COWL = 2.46                    # bas du pare-brise (Y)
WS_LOW = 1.40                  # bas du pare-brise (Z)
DOOR_Y0, DOOR_Y1 = 1.50, 2.30  # porte passagers (côté droit, +X)


def register(palette=None):
    """Couleurs du car dans la palette, carrosserie en matériau « VEHICULE_carrosserie » (shadeVehicle)."""
    (palette if palette is not None else common.PALETTE).update(COLORS)
    for name in (YELLOW, BLACK, WHITE, RED):
        common.MINERAL.setdefault(name, "VEHICULE_carrosserie")


# ---------------------------------------------------------------- outils
def side_x(z, side):
    """Flanc de la caisse à cette hauteur (les montants rentrent légèrement au-dessus de la ceinture)."""
    k = max(0.0, (z - BELT) / (ROOF - BELT))
    return side * HALF * (1.0 - (1.0 - TAPER) * k)


def ws_y(z):
    """Pare-brise : position Y à la hauteur z (plan incliné du bas du pare-brise au coin du pavillon)."""
    top_y = 2.10 + FRONT_R * math.cos(0.25)
    top_z = ROOF - FRONT_R + FRONT_R * math.sin(0.25)
    return COWL + (z - WS_LOW) * (top_y - COWL) / (top_z - WS_LOW)


def cylinder_y(part, center, radius, depth, color, segments=18):
    """Cylindre d'axe Y (phares, feux ronds)."""
    bm = bmesh.new()
    m = Matrix.Translation(center) @ Matrix.Rotation(math.pi / 2, 4, "X")
    bmesh.ops.create_cone(bm, cap_ends=True, segments=segments, radius1=radius, radius2=radius, depth=depth, matrix=m)
    _absorb(part, bm, color)


def _absorb(part, bm, color):
    index = part.car.slot(color)
    for f in bm.faces:
        f.material_index = index
    import bpy
    tmp = bpy.data.meshes.new("_tmp")
    bm.to_mesh(tmp)
    bm.free()
    part.bm.from_mesh(tmp)
    bpy.data.meshes.remove(tmp)


def side_panel(part, side, y0, y1, z0, z1, color, out):
    """Plaque posée sur un flanc entre y0 et y1, z0 et z1 (suit le resserrement des montants)."""
    pts = [(side_x(z0, side), y0, z0), (side_x(z0, side), y1, z0), (side_x(z1, side), y1, z1),
           (side_x(z1, side), y0, z1)]
    if side < 0:
        pts = pts[::-1]
    panel(part, pts, color, Vector((side * out, 0, 0)))


def framed_window(part, side, y0, y1, z0, z1, sash=True):
    """Fenêtre encastrée : cadre noir, vitre en retrait du cadre, traverse de la guillotine."""
    side_panel(part, side, y0, y1, z0, z1, BLACK, 0.012)
    side_panel(part, side, y0 + 0.035, y1 - 0.035, z0 + 0.035, z1 - 0.035, GLASS, 0.018)
    if sash:
        zm = z0 + (z1 - z0) * 0.55
        side_panel(part, side, y0 + 0.02, y1 - 0.02, zm - 0.018, zm + 0.018, BLACK, 0.024)


class _Face:
    """Repère de lettrage (même convention que vehicules.Frame) : lx le long de la paroi, lettres vers +lz."""

    def __init__(self, x, y, rot):
        self.ox, self.oy, self.rot = x, y, rot

    def at(self, lx, lz):
        bx = self.ox + lx * math.cos(self.rot) + lz * math.sin(self.rot)
        by = self.oy + lx * math.sin(self.rot) - lz * math.cos(self.rot)
        return bx, -by  # coordonnées du jeu (x, z)


class _Letters:
    """Adaptateur : lettrage.text écrit ses traits dans la pièce du véhicule (au lieu d'un MeshBuilder)."""

    def __init__(self, part):
        self.part = part

    def _template(self, template, matrix, color):
        verts, faces = template[0], template[1]
        bm = self.part.bm
        vs = [bm.verts.new(matrix @ v) for v in verts]
        for f in faces:
            self.part.mat(bm.faces.new([vs[i] for i in f]), color)


# ---------------------------------------------------------------- le car
def body(car):
    """Caisse : profil de côté (pavillon arrondi, pare-brise incliné, passage de roue arrière), extrudée, biseautée."""
    p = car.part()
    profile = [(TAIL_Y + 0.04, SILL + 0.03), (TAIL_Y, 0.50), (TAIL_Y, ROOF - REAR_R)]
    profile += arc(TAIL_Y + REAR_R, ROOF - REAR_R, REAR_R, math.pi, math.pi / 2, 4)[1:]
    profile += arc(2.10, ROOF - FRONT_R, FRONT_R, math.pi / 2, 0.25, 4)
    profile += [(COWL, WS_LOW), (COWL, 1.02), (2.22, 1.02), (2.22, SILL + 0.03)]
    under = [(2.20, SILL), (REAR_AXLE + ARCH_R, SILL)] + arc(REAR_AXLE, WHEEL_R, ARCH_R, 0.0, math.pi, 12)[1:-1] + \
            [(REAR_AXLE - ARCH_R, SILL)]
    extrude_profile(p, profile + under, HALF, YELLOW)
    # Resserrement au-dessus de la ceinture : coupe à la ceinture d'abord, pour que chaque pan du flanc reste plan.
    bisect(p, (0, 0, BELT), (0, 0, 1))
    for v in p.bm.verts:
        v.co.x = side_x(v.co.z, 1 if v.co.x > 0 else -1)
    bevel(p, 0.06, 3, 25.0)
    bmesh.ops.recalc_face_normals(p.bm, faces=p.bm.faces)
    for f in p.bm.faces:
        if f.normal.z < -0.6:
            p.mat(f, BLACK)                      # dessous de caisse


def front(car):
    """Avant : ailes (passages de roues avant) puis capot plongeant, plus étroit que la caisse."""
    p = car.part()
    wing_half = 1.07
    outline = [(2.18, SILL + 0.02), (2.18, 0.98), (3.52, 0.98), (3.70, 0.92), (NOSE, 0.80), (NOSE, 0.50),
               (NOSE - 0.04, SILL + 0.02)]
    under = [(FRONT_AXLE + ARCH_R, SILL)] + arc(FRONT_AXLE, WHEEL_R, ARCH_R, 0.0, math.pi, 12)[1:-1] + \
            [(FRONT_AXLE - ARCH_R, SILL)]
    extrude_profile(p, outline + under, wing_half, YELLOW)
    bevel(p, 0.05, 3, 25.0)
    bmesh.ops.recalc_face_normals(p.bm, faces=p.bm.faces)
    for f in p.bm.faces:
        if f.normal.z < -0.6:
            p.mat(f, BLACK)
    hood = car.part()
    outline = [(2.36, 0.95), (2.36, 1.42), (3.40, 1.37), (3.62, 1.30), (3.70, 1.18), (3.71, 0.95)]
    extrude_profile(hood, outline, 0.92, YELLOW)
    bevel(hood, 0.07, 3, 20.0)


def glazing(car):
    """Pare-brise, fenêtres latérales, vitre du conducteur, porte passagers, vitres arrière."""
    p = car.part()
    # Pare-brise en deux parties (montant central noir), encastré dans son cadre.
    n = Vector((0.0, 1.0, -(ws_y(2.0) - ws_y(1.0)))).normalized()
    def ws(z0, z1, x0, x1, color, off):
        pts = [(x0, ws_y(z0), z0), (x1, ws_y(z0), z0), (x1, ws_y(z1), z1), (x0, ws_y(z1), z1)]
        panel(p, pts, color, n * off)
    z0, z1 = WS_LOW + 0.05, ws_y_top() - 0.06
    w0, w1 = side_x(z0, 1) - 0.09, side_x(z1, 1) - 0.10
    ws(z0, z1, -max(w0, w1), max(w0, w1), BLACK, 0.012)
    for s in (-1, 1):
        a, b = sorted((s * 0.035, s * (min(w0, w1) - 0.03)))
        ws(z0 + 0.035, z1 - 0.035, a, b, GLASS, 0.02)
    # Rangée de fenêtres à guillotine (passagers), des deux côtés.
    bays = 6
    y_rear, y_front = TAIL_Y + 0.32, 1.38
    step = (y_front - y_rear) / bays
    for s in (-1, 1):
        for i in range(bays):
            y0 = y_rear + i * step + 0.05
            framed_window(p, s, y0, y0 + step - 0.10, WIN_LOW, WIN_TOP)
    # Vitre du conducteur (gauche) : plus basse, sans guillotine.
    framed_window(p, -1, 1.52, 2.30, 1.30, WIN_TOP, sash=False)
    # Porte passagers (droite) : deux vantaux vitrés presque jusqu'à la marche.
    side_panel(p, 1, DOOR_Y0, DOOR_Y1, 0.50, WIN_TOP + 0.04, BLACK, 0.012)
    mid = (DOOR_Y0 + DOOR_Y1) / 2
    for y0, y1 in ((DOOR_Y0 + 0.04, mid - 0.02), (mid + 0.02, DOOR_Y1 - 0.04)):
        side_panel(p, 1, y0, y1, 1.30, WIN_TOP, GLASS, 0.018)       # vitre haute
        side_panel(p, 1, y0, y1, 0.62, 1.22, GLASS, 0.018)          # vitre basse
    side_panel(p, 1, DOOR_Y0 + 0.08, DOOR_Y1 - 0.08, 0.42, 0.50, BLACK, 0.03)   # marche
    side_panel(p, 1, DOOR_Y1 + 0.03, DOOR_Y1 + 0.06, 0.95, 1.95, CHROME, 0.035)  # main courante
    # Arrière : porte de secours vitrée au centre, deux vitres de part et d'autre.
    out = Vector((0, -1, 0))
    def rear(x0, x1, z0, z1, color, off):
        panel(p, [(x1, TAIL_Y, z0), (x0, TAIL_Y, z0), (x0, TAIL_Y, z1), (x1, TAIL_Y, z1)], color, out * off)
    rear(-0.52, 0.52, 0.52, 2.16, BLACK, 0.008)         # joint de la porte de secours
    rear(-0.48, 0.48, 0.56, 2.12, YELLOW, 0.012)        # vantail
    rear(-0.42, 0.42, 1.50, 2.08, BLACK, 0.016)
    for a, b in ((-0.39, -0.02), (0.02, 0.39)):
        rear(a, b, 1.53, 2.05, GLASS, 0.022)
    rear(-0.16, 0.16, 1.05, 1.11, CHROME, 0.024)        # poignée
    for s in (-1, 1):
        a, b = sorted((s * 0.62, s * 0.98))
        rear(a, b, 1.50, 2.08, BLACK, 0.012)
        rear(a + 0.035, b - 0.035, 1.535, 2.045, GLASS, 0.018)


def ws_y_top():
    return ROOF - FRONT_R + FRONT_R * math.sin(0.25)


def livery(car):
    """Bande noire sous les fenêtres, baguettes de protection, « ÉCOLE » en volume sur les flancs et à l'arrière."""
    p = car.part()
    arch_half = math.sqrt(ARCH_R ** 2 - (0.76 - WHEEL_R) ** 2) + 0.03
    for s in (-1, 1):
        x = s * (HALF + 0.006)
        box(p, (x, (TAIL_Y + 0.08 + COWL - 0.06) / 2, 1.40), (0.016, COWL - TAIL_Y - 0.14, 0.08), BLACK)   # bande
        for y0, y1 in ((TAIL_Y + 0.08, REAR_AXLE - arch_half), (REAR_AXLE + arch_half, 2.16)):
            if s > 0 and y1 > DOOR_Y0:
                y1 = DOOR_Y0 - 0.04                                   # la baguette s'arrête avant la porte
            box(p, (x, (y0 + y1) / 2, 0.76), (0.024, y1 - y0, 0.05), BLACK, 0.008)
            box(p, (x, (y0 + y1) / 2, 0.52), (0.02, y1 - y0, 0.035), BLACK, 0.006)
        rot = math.pi / 2 if s > 0 else -math.pi / 2
        face = _Face(s * HALF, 0.0, rot)
        lettrage.text(_Letters(p), face, -0.55 * s, 0.0, 0.93, "ÉCOLE", 0.32, BLACK, depth=0.022, weight=0.15)
    lettrage.text(_Letters(p), _Face(0.0, TAIL_Y, 0.0), 0.0, 0.0, 2.22, "ÉCOLE", 0.17, BLACK, depth=0.02,
                  weight=0.15)
    box(p, (0, TAIL_Y - 0.004, 1.40), (2 * HALF - 0.14, 0.012, 0.08), BLACK)   # la bande fait le tour de l'arrière


def lights(car):
    """Phares ronds, clignotants, calandre ; feux arrière ronds ; feux d'alerte rouges et orange en haut."""
    p = car.part()
    # Calandre du capot (noire, lames chromées) et grille basse entre les phares.
    box(p, (0, 3.71, 1.10), (1.10, 0.03, 0.26), BLACK, 0.01)
    for z in (1.02, 1.08, 1.14, 1.20):
        box(p, (0, 3.725, z), (1.02, 0.02, 0.018), CHROME, 0.004)
    box(p, (0, NOSE + 0.005, 0.70), (0.86, 0.02, 0.26), BLACK, 0.01)
    for s in (-1, 1):
        cylinder_y(p, (s * 0.78, NOSE + 0.01, 0.74), 0.13, 0.04, CHROME, 22)       # cerclage
        cylinder_y(p, (s * 0.78, NOSE + 0.025, 0.74), 0.105, 0.03, LAMP, 22)       # phare
        box(p, (s * 0.99, NOSE - 0.03, 0.74), (0.08, 0.06, 0.12), AMBER, 0.01)     # clignotant au coin de l'aile
        # Feux d'alerte en haut du pare-brise (rouge à l'extérieur, orange à l'intérieur), sous leur visière.
        zt = ws_y_top() - 0.005
        for x, color in ((s * 0.86, RED), (s * 0.62, AMBER)):
            cylinder_y(p, (x, ws_y(zt) + 0.03, zt + 0.07), 0.065, 0.05, color, 16)
        # Arrière : feux ronds (stop rouge, clignotant orange, recul blanc), feux d'alerte en haut.
        for z, color in ((0.92, TAIL), (0.74, AMBER)):
            cylinder_y(p, (s * 0.86, TAIL_Y - 0.02, z), 0.085, 0.04, BLACK, 18)
            cylinder_y(p, (s * 0.86, TAIL_Y - 0.035, z), 0.07, 0.03, color, 18)
        cylinder_y(p, (s * 0.66, TAIL_Y - 0.03, 0.74), 0.05, 0.03, WHITE, 14)
        for x, color in ((s * 0.86, RED), (s * 0.64, AMBER)):
            cylinder_y(p, (x, TAIL_Y - 0.03, 2.31), 0.068, 0.04, BLACK, 16)
            cylinder_y(p, (x, TAIL_Y - 0.045, 2.31), 0.056, 0.03, color, 16)
    # Visière des feux d'alerte avant (prolonge le pavillon au-dessus du pare-brise).
    zt = ws_y_top()
    box(p, (0, ws_y(zt) + 0.06, zt + 0.15), (2 * side_x(zt, 1) - 0.06, 0.10, 0.03), YELLOW, 0.01)


def details(car):
    """Pare-chocs, rétroviseurs, panneau « ARRÊT », trappes de toit, plaques sans inscription."""
    p = car.part()
    for y in (NOSE + 0.07, TAIL_Y - 0.07):
        box(p, (0, y, 0.50), (2 * HALF - 0.02, 0.12, 0.20), BLACK, 0.03)
    box(p, (0, NOSE + 0.135, 0.50), (0.46, 0.02, 0.11), WHITE, 0.005)      # plaque avant (vierge)
    box(p, (0, TAIL_Y - 0.135, 0.50), (0.46, 0.02, 0.11), WHITE, 0.005)    # plaque arrière (vierge)
    for s in (-1, 1):
        # Rétroviseur : bras qui part du coin du pare-brise, grand miroir vertical, petit miroir bombé dessous.
        box(p, (s * (HALF + 0.12), 2.30, 2.05), (0.26, 0.03, 0.03), BLACK, 0.008)
        box(p, (s * (HALF + 0.12), 2.30, 1.62), (0.26, 0.03, 0.03), BLACK, 0.008)
        box(p, (s * (HALF + 0.25), 2.32, 1.84), (0.05, 0.16, 0.40), BLACK, 0.02)
        box(p, (s * (HALF + 0.25) + s * 0.004, 2.336, 1.84), (0.05, 0.12, 0.34), CHROME, 0.01)
        cylinder_x(p, Vector((s * (HALF + 0.27), 2.40, 1.52)), 0.07, 0.06, BLACK, 14)
        # Marchepied de la porte arrière et pare-boue.
        for y in (FRONT_AXLE - ARCH_R - 0.03, REAR_AXLE - ARCH_R - 0.03):
            box(p, (s * (HALF - 0.12), y, SILL + 0.02), (0.18, 0.02, 0.24), BLACK)
    box(p, (0, TAIL_Y - 0.06, SILL + 0.06), (0.9, 0.06, 0.05), BLACK)         # marchepied de la porte de secours
    # Panneau « ARRÊT » rabattu contre le flanc gauche (côté conducteur), sur sa charnière.
    cx, cy, cz, r = -(HALF + 0.05), 1.72, 1.06, 0.22
    oct_w = [(cy + r * math.cos(math.pi / 8 + i * math.pi / 4), cz + r * math.sin(math.pi / 8 + i * math.pi / 4))
             for i in range(8)]
    for rad, color, x0, x1 in ((1.0, WHITE, cx - 0.004, cx + 0.03), (0.88, RED, cx - 0.012, cx - 0.004)):
        bm = p.bm
        outer = [bm.verts.new((x0, cy + (y - cy) * rad, cz + (z - cz) * rad)) for y, z in oct_w]
        inner = [bm.verts.new((x1, cy + (y - cy) * rad, cz + (z - cz) * rad)) for y, z in oct_w]
        faces = [bm.faces.new(outer), bm.faces.new(inner[::-1])]
        for i in range(8):
            j = (i + 1) % 8
            faces.append(bm.faces.new((outer[i], outer[j], inner[j], inner[i])))
        for f in faces:
            p.mat(f, color)
    box(p, (-(HALF + 0.03), cy + r + 0.04, cz), (0.06, 0.09, 0.30), BLACK, 0.01)   # charnière
    lettrage.text(_Letters(p), _Face(cx - 0.012, 0.0, -math.pi / 2), -cy, 0.0, cz - 0.04, "ARRÊT", 0.075, WHITE,
                  depth=0.01, weight=0.17)
    # Trappes d'aération sur le pavillon.
    for y in (0.9, -1.7):
        box(p, (0, y, ROOF + 0.025), (0.62, 0.62, 0.05), WHITE, 0.015)
        box(p, (0, y, ROOF + 0.055), (0.50, 0.50, 0.02), BLACK, 0.006)


def wheels(car):
    p = car.part()
    for y, half in ((FRONT_AXLE, 1.07), (REAR_AXLE, HALF)):
        for s in (-1, 1):
            c = Vector((s * (half - 0.19), y, WHEEL_R))
            cylinder_x(p, c, WHEEL_R, 0.28, TYRE, 26, 0.05)
            cylinder_x(p, c + Vector((s * 0.10, 0, 0)), 0.29, 0.10, CHROME, 22, 0.02)    # enjoliveur
            cylinder_x(p, c + Vector((s * 0.15, 0, 0)), 0.15, 0.03, BLACK, 16, 0.008)    # creux du moyeu
            cylinder_x(p, c + Vector((s * 0.16, 0, 0)), 0.08, 0.03, CHROME, 12)          # chapeau de moyeu
            for k in range(8):                                                            # écrous
                a = k * math.tau / 8
                cylinder_x(p, c + Vector((s * 0.163, 0.115 * math.cos(a), 0.115 * math.sin(a))), 0.018, 0.02,
                           CHROME, 6)
            # Fond du passage de roue (sombre) : on ne voit pas à travers la caisse.
            arch_lining(p, Vector((s * (half - 0.40), y, WHEEL_R)), ARCH_R - 0.01, 0.6)


def arch_lining(part, center, radius, width):
    """Fond du passage de roue : disque sombre d'axe X, aplati au ras du sol (rien ne passe sous la chaussée)."""
    bm = bmesh.new()
    m = Matrix.Translation(center) @ Matrix.Rotation(math.pi / 2, 4, "Y")
    bmesh.ops.create_cone(bm, cap_ends=True, segments=18, radius1=radius, radius2=radius, depth=width, matrix=m)
    for v in bm.verts:
        v.co.z = max(v.co.z, 0.04)
    _absorb(part, bm, TYRE)


def build(collection, name="car_scolaire"):
    register()
    car = Car()
    body(car)
    front(car)
    glazing(car)
    livery(car)
    lights(car)
    details(car)
    wheels(car)
    return [car.finish(collection, name)]
