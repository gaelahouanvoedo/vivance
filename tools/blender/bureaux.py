"""Gamme de bureaux informatiques de Vivance (deux cases) : un bureau et son ordinateur, en plusieurs coloris.

Format commun des gammes (tools/blender/gammes.py). On s'y assoit sur une chaise collée (serves="adjacent") : plateau
à 0,75 m, dégagé dessous au milieu pour les jambes. Dos contre le mur (y = 0,495). Aucune marque.
Repère : X largeur, -Y = devant, Z en haut, sol à 0, en mètres.
"""
import math

import lits

BACK = 0.495
H = 0.75
SCREEN = "CITY_screen"
DARK = "CITY_dark"
ALU = "MEUBLE_metal_inox_brosse"

MATERIALS = {
    "MEUBLE_peint_carbone": ((0.06, 0.06, 0.065), None, 1.0),
    "MEUBLE_tissu_cuir_vert": ((1.0, 1.0, 1.0), "leather_red_02.jpg", 0.6, (0.2, 0.32, 0.24)),
    "LAMPE_rgb_violet": ((0.62, 0.3, 0.95), None, 1.0),
    "LAMPE_rgb_cyan": ((0.2, 0.85, 0.95), None, 1.0),
    "LAMPE_rgb_rouge": ((0.95, 0.22, 0.25), None, 1.0),
}

FINISHES = {
    "rgb_violet": ("Noir et lumière violette", "Black and purple light"), "rgb_cyan": ("Noir et lumière cyan", "Black and cyan light"),
    "rgb_rouge": ("Noir et lumière rouge", "Black and red light"), "blanc_chene_pieds": ("Blanc et chêne", "White and oak"),
    "noyer_cuir_vert": ("Noyer et cuir vert", "Walnut and green leather"), "noyer_cuir_noir": ("Noyer et cuir noir", "Walnut and black leather"),
    "chene_cuir_cognac": ("Chêne et cuir cognac", "Oak and cognac leather"),
}


# ----------------------------------------------------------------------------------------------- l'ordinateur
def monitor(p, x, y, w=0.54, h=0.32, z=None, curved=False, stand="pied", mat=DARK):
    """Écran plat (face avant au plan y) sur pied, bras ou socle ; renvoie le bas de la dalle."""
    z = H + 0.12 if z is None else z
    if curved:   # dalle courbe d'une pièce : les bouts avancent vers celui qui regarde (rayon 1 m)
        n, R = 24, 1.0
        a_max = math.asin(w / 2 / R)
        arc = [(x + R * math.sin(-a_max + 2 * a_max * k / n), y - R * (1 - math.cos(-a_max + 2 * a_max * k / n))) for k in range(n + 1)]

        def band(off0, off1, z0, z1, m):
            pts = [(ax, ay + off0) for ax, ay in arc] + [(ax, ay + off1) for ax, ay in reversed(arc)]
            p.prism(pts, z0, z1, m)

        band(0.0, 0.025, z, z + h, mat)
        band(-0.002, 0.0, z + 0.01, z + h - 0.01, SCREEN)
    else:
        p.box(x - w / 2, y, z, x + w / 2, y + 0.025, z + h, mat, 0.004)
        p.box(x - w / 2 + 0.008, y - 0.002, z + 0.008, x + w / 2 - 0.008, y, z + h - 0.008, SCREEN, 0.0)
    if stand == "pied":
        p.box(x - 0.025, y + 0.03, H, x + 0.025, y + 0.05, z + h * 0.5, mat, 0.004)
        p.box(x - 0.12, y - 0.04, H, x + 0.12, y + 0.12, H + 0.012, mat, 0.004)
    elif stand == "bras":   # bras articulé fixé au bord arrière du plateau
        p.cylinder(x, BACK - 0.06, H, z + h * 0.5, 0.015, 0.015, ALU, 12)
        p.bar((x, BACK - 0.06, z + h * 0.5), (x, y + 0.03, z + h * 0.5), 0.012, ALU, 10)
        p.box(x - 0.03, BACK - 0.09, H - 0.06, x + 0.03, BACK - 0.03, H, ALU, 0.004)
    return z


def all_in_one(p, x, y, mat=ALU):
    """Ordinateur tout-en-un : grand écran à menton, pied incliné en aluminium."""
    z, w, h = H + 0.14, 0.62, 0.4
    p.box(x - w / 2, y, z, x + w / 2, y + 0.012, z + h, mat, 0.006)
    p.box(x - w / 2 + 0.012, y - 0.002, z + 0.06, x + w / 2 - 0.012, y, z + h - 0.012, SCREEN, 0.0)
    p.box(x - 0.08, y + 0.03, H + 0.005, x + 0.08, y + 0.04, z + 0.2, mat, 0.004)
    p.box(x - 0.09, y - 0.04, H, x + 0.09, y + 0.12, H + 0.006, mat, 0.003)
    keyboard(p, x, y - 0.25, "MEUBLE_peint_blanc")
    mouse(p, x + 0.3, y - 0.24, "MEUBLE_peint_blanc")


def laptop(p, x, y, mat=ALU, stand=False):
    """Portable ouvert (écran incliné de 15°), éventuellement sur un support."""
    import bmesh
    from mathutils import Matrix, Vector
    z = H
    if stand:
        p.box(x - 0.13, y - 0.1, H, x + 0.13, y + 0.1, H + 0.01, ALU, 0.003)
        p.box(x - 0.13, y + 0.06, H, x + 0.13, y + 0.1, H + 0.12, ALU, 0.003)
        z = H + 0.06
    p.box(x - 0.16, y - 0.11, z, x + 0.16, y + 0.11, z + 0.014, mat, 0.004)
    p.box(x - 0.14, y - 0.08, z + 0.014, x + 0.14, y + 0.04, z + 0.0155, DARK, 0.0)
    lid = p.box(x - 0.16, -0.006, 0.0, x + 0.16, 0.006, 0.22, mat, 0.004)
    scr = p.box(x - 0.15, -0.0075, 0.012, x + 0.15, -0.0065, 0.21, SCREEN, 0.0)
    for bm in (lid, scr):
        bmesh.ops.rotate(bm, cent=Vector((0, 0, 0)), matrix=Matrix.Rotation(math.radians(-15), 3, "X"), verts=bm.verts)
        bmesh.ops.translate(bm, vec=Vector((0.0, y + 0.11, z + 0.014)), verts=bm.verts)


def tower(p, x, y, mat=DARK, glass=False, light=None, under=False):
    """Unité centrale : boîtier, façade, (vitre latérale et ventilateurs éclairés)."""
    z = 0.0 if under else H
    w, d, h = 0.2, 0.44, 0.46
    p.box(x - w / 2, y - d / 2, z + 0.02, x + w / 2, y + d / 2, z + h, mat, 0.006)
    for sx in (-1, 1):
        for sy in (-1, 1):
            p.cylinder(x + sx * 0.07, y + sy * 0.18, z, z + 0.02, 0.012, 0.012, DARK, 8)
    p.cylinder(x + 0.06, y - d / 2 - 0.001, z + h - 0.05, z + h - 0.05, 0.01, 0.01, DARK, 8)
    p.box(x + 0.04, y - d / 2 - 0.004, z + h - 0.06, x + 0.08, y - d / 2, z + h - 0.04, light or "MEUBLE_metal_inox", 0.002)
    if glass:
        p.box(x - w / 2 - 0.004, y - d / 2 + 0.02, z + 0.04, x - w / 2, y + d / 2 - 0.02, z + h - 0.02, "VEHICULE_vitre_douche", 0.0)
        for zz in (z + 0.12, z + 0.25, z + 0.38):
            p.bar((x - w / 2 + 0.01, y - d / 2 + 0.06, zz), (x - w / 2 + 0.03, y - d / 2 + 0.06, zz), 0.055, light or DARK, 24)
            p.bar((x - w / 2 + 0.03, y - d / 2 + 0.06, zz), (x - w / 2 + 0.035, y - d / 2 + 0.06, zz), 0.045, DARK, 24)


def keyboard(p, x, y, mat=DARK, light=None):
    p.box(x - 0.22, y - 0.07, H, x + 0.22, y + 0.07, H + 0.02, mat, 0.004)
    p.box(x - 0.21, y - 0.06, H + 0.02, x + 0.21, y + 0.06, H + 0.024, light or "MEUBLE_peint_gris_perle", 0.002)


def mouse(p, x, y, mat=DARK):
    bm = p.sphere(x, y, H, 0.035, mat, 0.45, 16)
    for v in bm.verts:
        v.co.y = y + (v.co.y - y) * 1.6
        if v.co.z < H:
            v.co.z = H


def speakers(p, xs, y, mat=DARK):
    for x in xs:
        p.box(x - 0.06, y - 0.07, H, x + 0.06, y + 0.07, H + 0.2, mat, 0.01)
        p.bar((x, y - 0.07, H + 0.13), (x, y - 0.075, H + 0.13), 0.04, "MEUBLE_metal_gris", 20)
        p.bar((x, y - 0.07, H + 0.05), (x, y - 0.075, H + 0.05), 0.022, "MEUBLE_metal_gris", 16)


def desk_lamp(p, x, y, mat=DARK):
    p.cylinder(x, y, H, H + 0.015, 0.07, 0.07, mat, 24)
    p.bar((x, y, H + 0.015), (x, y + 0.05, H + 0.32), 0.008, mat, 8)
    p.bar((x, y + 0.05, H + 0.32), (x, y - 0.15, H + 0.38), 0.008, mat, 8)
    p.cylinder(x, y - 0.17, H + 0.3, H + 0.38, 0.06, 0.03, mat, 20)
    p.cylinder(x, y - 0.17, H + 0.297, H + 0.3, 0.055, 0.055, "LAMPE_abatjour_lin", 20)


def plant(p, x, y):
    p.cylinder(x, y, H, H + 0.11, 0.045, 0.055, "MEUBLE_ceramique_blanc", 20)
    for k in range(7):
        a = 2 * math.pi * k / 7
        p.bar((x, y, H + 0.1), (x + 0.08 * math.cos(a), y + 0.08 * math.sin(a), H + 0.22 + 0.04 * (k % 2)), 0.018,
              "MEUBLE_peint_vert", 6)


# ----------------------------------------------------------------------------------------------- les bureaux
def top(p, M, W, D, t=0.03, round_=0.006, mat=None):
    p.box(-W / 2, BACK - D, H - t, W / 2, BACK, H, mat or M["plateau"], round_)


def frame_legs(p, M, W, D, kind="carre"):
    y0, y1 = BACK - D, BACK
    if kind == "carre":
        for sx in (-1, 1):
            for y in (y0 + 0.04, y1 - 0.04):
                x = sx * (W / 2 - 0.04)
                p.box(x - 0.02, y - 0.02, 0.0, x + 0.02, y + 0.02, H - 0.03, M["pieds"], 0.004)
    elif kind == "U":
        for sx in (-1, 1):
            x = sx * (W / 2 - 0.06)
            p.box(x - 0.025, y0 + 0.05, 0.0, x + 0.025, y0 + 0.1, H - 0.03, M["pieds"], 0.003)
            p.box(x - 0.025, y1 - 0.1, 0.0, x + 0.025, y1 - 0.05, H - 0.03, M["pieds"], 0.003)
            p.box(x - 0.025, y0 + 0.05, H - 0.08, x + 0.025, y1 - 0.05, H - 0.03, M["pieds"], 0.003)
            p.box(x - 0.03, y0 + 0.03, 0.0, x + 0.03, y1 - 0.03, 0.03, M["pieds"], 0.003)
    elif kind == "fuseau":
        for sx in (-1, 1):
            for y in (y0 + 0.06, y1 - 0.06):
                p.bar((sx * (W / 2 - 0.02), y, 0.0), (sx * (W / 2 - 0.07), y, H - 0.03), 0.018, M["pieds"], 14)


def drawers(p, M, x0, x1, z0=0.05, z1=None, n=3, y0=None):
    z1 = H - 0.03 if z1 is None else z1
    y0 = BACK - 0.6 if y0 is None else y0
    p.box(x0, y0 + 0.01, z0, x1, BACK - 0.02, z1, M["caisson"], 0.006)
    hgt = (z1 - z0) / n
    for k in range(n):
        a = z0 + k * hgt
        p.box(x0 + 0.008, y0, a + 0.006, x1 - 0.008, y0 + 0.012, a + hgt - 0.006, M["caisson"], 0.004)
        p.handle((x0 + x1) / 2, y0, a + hgt * 0.65, min(0.16, (x1 - x0) * 0.5), False, M["poignee"])


def b_etudiant(p, M):
    # Bureau d'étudiant : petit plateau blanc, pieds fins, portable, lampe d'architecte.
    W, D = 1.1, 0.55
    top(p, M, W, D, 0.025)
    frame_legs(p, M, W, D)
    p.box(-W / 2 + 0.04, BACK - 0.06, 0.08, W / 2 - 0.04, BACK - 0.04, 0.2, M["pieds"], 0.003)
    laptop(p, -0.05, BACK - 0.33)
    desk_lamp(p, 0.4, BACK - 0.12, M["pieds"])
    mouse(p, 0.2, BACK - 0.38)


def b_scandinave(p, M):
    # Bureau scandinave : plateau en bois, pieds fuselés, tiroir plat, portable sur support, plante.
    W, D = 1.3, 0.6
    top(p, M, W, D)
    frame_legs(p, M, W, D, "fuseau")
    p.box(-0.3, BACK - D + 0.04, H - 0.11, 0.3, BACK - 0.04, H - 0.03, M["plateau"], 0.004)
    p.box(-0.06, BACK - D + 0.034, H - 0.075, 0.06, BACK - D + 0.04, H - 0.06, M["poignee"], 0.002)
    laptop(p, -0.1, BACK - 0.3, stand=True)
    keyboard(p, -0.1, BACK - 0.48, "MEUBLE_peint_blanc")
    plant(p, 0.5, BACK - 0.15)


def b_fixe(p, M):
    # Bureau et ordinateur fixe : unité centrale sous le plateau, écran 24 pouces, clavier, souris, caisson.
    W, D = 1.4, 0.7
    top(p, M, W, D)
    frame_legs(p, M, W, D)
    drawers(p, M, W / 2 - 0.45, W / 2 - 0.06, y0=BACK - D + 0.03)
    tower(p, -W / 2 + 0.2, BACK - 0.3, under=True)
    monitor(p, -0.1, BACK - 0.22)
    keyboard(p, -0.1, BACK - 0.48)
    mouse(p, 0.2, BACK - 0.48)


def b_tout_en_un(p, M):
    # Bureau à caisson et ordinateur tout-en-un en aluminium, clavier et souris blancs.
    W, D = 1.4, 0.7
    top(p, M, W, D)
    frame_legs(p, M, W, D, "U")
    drawers(p, M, -W / 2 + 0.1, -W / 2 + 0.5, y0=BACK - D + 0.04, z1=H - 0.1, n=2)
    all_in_one(p, 0.05, BACK - 0.2)
    plant(p, 0.55, BACK - 0.12)


def b_secretaire(p, M):
    # Secrétaire : bureau en bois à gradin (casiers et tiroirs au fond), pieds tournés fins, portable.
    W, D = 1.2, 0.6
    top(p, M, W, D)
    for sx in (-1, 1):
        for y in (BACK - D + 0.04, BACK - 0.04):
            p.cylinder(sx * (W / 2 - 0.04), y, 0.0, H - 0.03, 0.016, 0.024, M["pieds"], 14)
    p.box(-W / 2, BACK - D + 0.02, H - 0.12, W / 2, BACK - 0.02, H - 0.03, M["plateau"], 0.004)
    p.box(-W / 2, BACK - 0.2, H, W / 2, BACK, H + 0.42, M["plateau"], 0.006)   # gradin
    for k in range(4):
        x0 = -W / 2 + 0.02 + k * (W - 0.04) / 4
        p.box(x0 + 0.01, BACK - 0.205, H + 0.2, x0 + (W - 0.04) / 4 - 0.01, BACK - 0.03, H + 0.4, DARK, 0.002)
        p.box(x0 + 0.01, BACK - 0.21, H + 0.02, x0 + (W - 0.04) / 4 - 0.01, BACK - 0.2, H + 0.18, M["plateau"], 0.004)
        p.cylinder(x0 + (W - 0.04) / 8, BACK - 0.22, H + 0.1, H + 0.1, 0.01, 0.01, M["poignee"], 10)
        p.bar((x0 + (W - 0.04) / 8, BACK - 0.21, H + 0.1), (x0 + (W - 0.04) / 8, BACK - 0.23, H + 0.1), 0.011, M["poignee"], 10)
    laptop(p, 0.0, BACK - 0.4)


def b_double(p, M):
    # Bureau industriel et deux écrans : grand plateau, piètement en U d'acier, unité centrale posée, enceintes.
    W, D = 1.7, 0.75
    top(p, M, W, D, 0.04)
    frame_legs(p, M, W, D, "U")
    tower(p, W / 2 - 0.2, BACK - 0.3)
    for x in (-0.42, 0.14):
        monitor(p, x, BACK - 0.22, 0.54, 0.32, stand="pied")
    keyboard(p, -0.14, BACK - 0.52)
    mouse(p, 0.16, BACK - 0.52)
    speakers(p, (-0.78,), BACK - 0.15)


def b_assis_debout(p, M):
    # Assis-debout : piètement motorisé en T, plateau à bord arrondi, écran sur bras, boîtier de commande.
    W, D = 1.6, 0.75
    top(p, M, W, D, 0.03, 0.015)
    for sx in (-1, 1):
        x = sx * (W / 2 - 0.2)
        p.box(x - 0.04, BACK - D / 2 - 0.035, 0.05, x + 0.04, BACK - D / 2 + 0.035, H - 0.03, M["pieds"], 0.006)
        p.box(x - 0.03, BACK - D / 2 - 0.025, 0.3, x + 0.03, BACK - D / 2 + 0.025, H - 0.03, M["pieds"], 0.006)
        p.box(x - 0.035, BACK - D + 0.03, 0.0, x + 0.035, BACK - 0.03, 0.05, M["pieds"], 0.01)
    p.box(-W / 2 + 0.2, BACK - D / 2 - 0.02, H - 0.08, W / 2 - 0.2, BACK - D / 2 + 0.02, H - 0.03, M["pieds"], 0.004)
    p.box(W / 2 - 0.3, BACK - D - 0.01, H - 0.05, W / 2 - 0.18, BACK - D + 0.04, H - 0.03, DARK, 0.004)   # commande
    monitor(p, -0.1, BACK - 0.25, 0.62, 0.36, H + 0.16, stand="bras")
    laptop(p, 0.45, BACK - 0.3, stand=True)
    keyboard(p, -0.1, BACK - 0.55)
    mouse(p, 0.2, BACK - 0.55)


def b_creatif(p, M):
    # Atelier créatif : grand plateau blanc, très grand écran, tablette graphique, enceintes, tiroirs à rouleaux.
    W, D = 1.8, 0.8
    top(p, M, W, D)
    frame_legs(p, M, W, D)
    drawers(p, M, -W / 2 + 0.06, -W / 2 + 0.46, y0=BACK - D + 0.04, n=4)
    for sx in (-1, 1):
        for y in (BACK - D + 0.1, BACK - 0.1):
            p.sphere(-W / 2 + 0.26 + sx * 0.14, y, 0.03, 0.025, DARK, 1.0, 10)
    monitor(p, 0.15, BACK - 0.25, 0.72, 0.42, H + 0.13)
    tower(p, W / 2 - 0.2, BACK - 0.3, mat="MEUBLE_peint_blanc", under=True)
    p.box(0.25, BACK - 0.62, H, 0.6, BACK - 0.4, H + 0.01, DARK, 0.004)   # tablette graphique
    p.box(0.27, BACK - 0.6, H + 0.01, 0.58, BACK - 0.42, H + 0.011, SCREEN, 0.0)
    p.bar((0.5, BACK - 0.5, H + 0.012), (0.42, BACK - 0.55, H + 0.02), 0.006, "MEUBLE_peint_blanc", 8)
    keyboard(p, -0.15, BACK - 0.55, "MEUBLE_peint_blanc")
    speakers(p, (-0.38, 0.68), BACK - 0.16, "MEUBLE_peint_blanc")


def b_gamer(p, M):
    # Bureau de jeu : plateau carbone, piètement en Z, bandeau de lumière, écran incurvé large, unité centrale vitrée
    # aux ventilateurs éclairés, clavier lumineux, casque sur son support.
    W, D = 1.6, 0.75
    top(p, M, W, D, 0.03, 0.01)
    light = M["lumiere"]
    p.box(-W / 2 + 0.02, BACK - D - 0.004, H - 0.03, W / 2 - 0.02, BACK - D, H - 0.01, light, 0.0)   # bandeau
    for sx in (-1, 1):
        x = sx * (W / 2 - 0.12)
        p.bar((x, BACK - D + 0.06, 0.02), (x, BACK - 0.12, 0.36), 0.03, M["pieds"], 4)
        p.bar((x, BACK - 0.12, 0.36), (x, BACK - D + 0.12, H - 0.04), 0.03, M["pieds"], 4)
        p.box(x - 0.04, BACK - D + 0.02, 0.0, x + 0.04, BACK - 0.06, 0.03, M["pieds"], 0.006)
    monitor(p, -0.05, BACK - 0.25, 0.86, 0.36, H + 0.14, curved=True)
    p.box(-0.06, BACK - 0.12, H, 0.04, BACK - 0.08, H + 0.2, DARK, 0.004)
    p.box(-0.18, BACK - 0.2, H, 0.08, BACK - 0.02, H + 0.012, DARK, 0.004)
    tower(p, W / 2 - 0.18, BACK - 0.27, glass=True, light=light)
    keyboard(p, -0.08, BACK - 0.54, light=light)
    mouse(p, 0.26, BACK - 0.54)
    p.box(0.3, BACK - 0.64, H, 0.6, BACK - 0.44, H + 0.003, DARK, 0.002)   # tapis de souris
    p.cylinder(-0.6, BACK - 0.2, H, H + 0.3, 0.012, 0.012, DARK, 10)       # support du casque
    p.cylinder(-0.6, BACK - 0.2, H, H + 0.01, 0.06, 0.06, DARK, 20)
    for sx in (-1, 1):
        p.bar((-0.6 + sx * 0.08, BACK - 0.2, H + 0.18), (-0.6 + sx * 0.08, BACK - 0.2, H + 0.27), 0.035, DARK, 16)
    n = 8
    for k in range(n):
        a0, a1 = math.pi * k / n, math.pi * (k + 1) / n
        p.bar((-0.6 - 0.08 * math.cos(a0), BACK - 0.2, H + 0.27 + 0.05 * math.sin(a0)),
              (-0.6 - 0.08 * math.cos(a1), BACK - 0.2, H + 0.27 + 0.05 * math.sin(a1)), 0.012, DARK, 8)


def b_direction(p, M):
    # Bureau de direction : grand plateau en noyer à sous-main de cuir, caissons pleins des deux côtés, voile de fond,
    # écran, portable, lampe de banquier.
    W, D = 1.9, 0.85
    p.box(-W / 2, BACK - D, H - 0.045, W / 2, BACK, H, M["plateau"], 0.01)
    p.box(-0.45, BACK - D + 0.08, H, 0.45, BACK - 0.2, H + 0.004, M["cuir"], 0.003)
    for sx in (-1, 1):
        x0, x1 = sorted((sx * W / 2, sx * (W / 2 - 0.5)))
        drawers(p, dict(M, caisson=M["plateau"]), x0 + 0.01, x1 - 0.01, 0.04, H - 0.045, 3, BACK - D + 0.03)
        p.box(x0, BACK - D + 0.03, 0.0, x1, BACK - 0.01, 0.04, DARK, 0.004)
    p.box(-W / 2 + 0.5, BACK - 0.06, 0.25, W / 2 - 0.5, BACK - 0.03, H - 0.045, M["plateau"], 0.004)   # voile de fond
    monitor(p, 0.25, BACK - 0.2, 0.6, 0.34)
    laptop(p, -0.3, BACK - 0.42)
    p.cylinder(-0.75, BACK - 0.2, H, H + 0.015, 0.08, 0.08, M["poignee"], 24)   # lampe de banquier
    p.cylinder(-0.75, BACK - 0.2, H + 0.015, H + 0.3, 0.008, 0.008, M["poignee"], 10)
    bm = p.cylinder(-0.75, BACK - 0.24, H + 0.3, H + 0.38, 0.12, 0.1, "LAMPE_abatjour_lin", 24)
    for v in bm.verts:
        v.co.y = BACK - 0.24 + (v.co.y - (BACK - 0.24)) * 0.45
    keyboard(p, 0.25, BACK - 0.5)


# ----------------------------------------------------------------------------------------------- la gamme
V = lits.V
P = "MEUBLE_peint_"
B = "MEUBLE_bois_"
NOIR, CHROME, LAITON = "MEUBLE_metal_noir", "MEUBLE_metal_chrome", "MEUBLE_metal_laiton"


def K(vid, swatch, plateau, pieds=NOIR, caisson=None, poignee=NOIR, **extra):
    return V(vid, swatch, plateau=plateau, pieds=pieds, caisson=caisson or plateau, poignee=poignee, **extra)


DESKS = {
    "pc_etudiant": ("Bureau d'étudiant et portable", "Petit plateau, lampe d'architecte et ordinateur portable.", 20000, b_etudiant, [
        K("blanc", "#F1EFEA", P + "blanc", "MEUBLE_metal_blanc"), K("noir_chene", "#C69C6D", B + "chene", NOIR),
        K("bleu_ciel", "#9EC7E0", P + "bleu_ciel", "MEUBLE_metal_blanc")], ("Student desk and laptop", "Small top, architect lamp and a laptop.")),
    "pc_scandinave": ("Bureau scandinave et portable", "Bois et pieds fuselés, portable sur support, clavier.", 45000, b_scandinave, [
        K("chene", "#C69C6D", B + "chene", B + "chene"), K("blanc_chene_pieds", "#F1EFEA", P + "blanc", B + "chene"),
        K("noyer_fume", "#5B4232", B + "noyer_fume", B + "noyer_fume")], ("Scandinavian desk and laptop", "Wood and tapered legs, laptop on a stand, keyboard.")),
    "pc_fixe": ("Bureau et ordinateur fixe", "Unité centrale, écran 24 pouces, caisson à tiroirs.", 90000, b_fixe, [
        K("blanc", "#F1EFEA", P + "blanc", "MEUBLE_metal_blanc"), K("noir_chene", "#C69C6D", B + "chene", NOIR),
        K("anthracite", "#333537", P + "anthracite", NOIR)], ("Desk and desktop PC", "Tower, 24-inch screen, drawer unit.")),
    "pc_secretaire": ("Secrétaire et portable", "Bureau en bois à gradin, casiers et petits tiroirs.", 110000, b_secretaire, [
        K("merisier", "#9A5B3B", B + "merisier", B + "merisier", poignee=LAITON), K("noyer_fume", "#5B4232", B + "noyer_fume", B + "noyer_fume", poignee=LAITON),
        K("blanc", "#F1EFEA", P + "blanc", P + "blanc", poignee=LAITON)], ("Secretary desk and laptop", "Wooden desk with a hutch, pigeonholes and small drawers.")),
    "pc_tout_en_un": ("Bureau et tout-en-un", "Ordinateur tout-en-un en aluminium, caisson à tiroirs.", 130000, b_tout_en_un, [
        K("blanc", "#F1EFEA", P + "blanc", "MEUBLE_metal_blanc"), K("noir_chene", "#C69C6D", B + "chene", NOIR, caisson=P + "noir_mat"),
        K("sauge", "#9DB29D", P + "sauge", "MEUBLE_metal_blanc")], ("Desk and all-in-one", "Aluminium all-in-one computer, drawer unit.")),
    "pc_double": ("Poste à deux écrans", "Grand bureau industriel, deux écrans, unité centrale, enceinte.", 160000, b_double, [
        K("noir_chene", "#C69C6D", B + "chene", NOIR), K("noir_noyer", "#5B4232", B + "noyer_fume", NOIR),
        K("blanc_frene", "#F1EFEA", P + "blanc", "MEUBLE_metal_blanc")], ("Dual-screen workstation", "Large industrial desk, two screens, tower, speaker.")),
    "pc_assis_debout": ("Bureau assis-debout", "Piètement motorisé, écran sur bras, portable sur support.", 180000, b_assis_debout, [
        K("chene", "#C69C6D", B + "chene", "MEUBLE_metal_blanc"), K("noir_mat", "#1C1C1D", P + "noir_mat", NOIR),
        K("noyer_fume", "#5B4232", B + "noyer_fume", NOIR)], ("Sit-stand desk", "Motorised frame, screen on an arm, laptop on a stand.")),
    "pc_creatif": ("Atelier créatif", "Très grand écran, tablette graphique, enceintes, tiroirs.", 220000, b_creatif, [
        K("blanc", "#F1EFEA", P + "blanc", "MEUBLE_metal_blanc"), K("chene", "#C69C6D", B + "chene_blanchi", "MEUBLE_metal_blanc", caisson=P + "blanc"),
        K("gris_perle", "#C2C2C0", P + "gris_perle", "MEUBLE_metal_blanc")], ("Creative studio", "Very large screen, drawing tablet, speakers, drawers.")),
    "pc_gamer": ("Poste de jeu", "Écran incurvé, unité centrale vitrée éclairée, bandeau lumineux.", 250000, b_gamer, [
        K("rgb_violet", "#9C4DF2", P + "carbone", NOIR, lumiere="LAMPE_rgb_violet"),
        K("rgb_cyan", "#33D9F2", P + "carbone", NOIR, lumiere="LAMPE_rgb_cyan"),
        K("rgb_rouge", "#F23840", P + "carbone", NOIR, lumiere="LAMPE_rgb_rouge")], ("Gaming station", "Curved screen, lit glass tower, light strip.")),
    "pc_direction": ("Bureau de direction", "Noyer massif, sous-main de cuir, caissons, lampe de banquier.", 350000, b_direction, [
        K("noyer_cuir_vert", "#5B4232", B + "noyer_fume", poignee=LAITON, cuir="MEUBLE_tissu_cuir_vert"),
        K("noyer_cuir_noir", "#3A2A20", B + "noyer_fume", poignee=CHROME, cuir="MEUBLE_tissu_cuir_noir"),
        K("chene_cuir_cognac", "#C69C6D", B + "chene", poignee=LAITON, cuir="MEUBLE_tissu_cuir_cognac")],
                     ("Executive desk", "Solid walnut, leather desk pad, pedestals, banker's lamp.")),
}


def resolve(roles):
    m = {"plateau": B + "chene", "pieds": NOIR, "caisson": B + "chene", "poignee": NOIR, "lumiere": "LAMPE_rgb_violet",
         "cuir": "MEUBLE_tissu_cuir_noir"}
    m.update(roles)
    return m


def catalog():
    out = {}
    for fid, (name, desc, price, fn, variants, en) in DESKS.items():
        out[fid] = {"name": name, "description": desc, "price": price, "w": 2, "d": 1, "category": "office",
                    "attrs": [("actions", "study")], "color": "#B9835A", "variants": variants, "build": fn,
                    "resolve": resolve, "en": en, "style": fid, "size": "desk"}
    return out
