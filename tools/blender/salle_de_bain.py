"""Gamme de salle de bain de Vivance : WC (toilet_*), lavabos (sink_*), douches (shower_*), baignoires (bath_*).

Format commun des gammes (tools/blender/gammes.py). Cotes imposées par le jeu (LiveMode) :
- WC : abattant à 0,46 m, on s'assoit face à -Y, réservoir ou mur derrière (catalogue seat / seat_z / back) ;
- lavabo : le filet d'eau du robinet part de (0 ; 0,14 ; 1,08) et tombe de 26 cm dans la vasque (stand 0,18) ;
- douche : on entre par devant (-Y) et l'on se tient au centre, plancher ≤ 9 cm ; l'eau tombe du pommeau au-dessus du
  centre, à 2 m : le pommeau est dessiné là ;
- baignoire (2 cases) : on y est allongé à 0,3 m (catalogue bed), fond intérieur à 0,2 m.
Dos contre le mur (y = 0,495). Repère : X largeur, -Y = devant, Z en haut, sol à 0, en mètres.
"""
import math

import lits

BACK = 0.495
CERAMIC = "MEUBLE_ceramique_blanc"
GLASS = "VEHICULE_vitre_douche"
MIRROR = "CITY_mirror"
TAP = (0.0, 0.14, 1.08)   # sortie du robinet du lavabo

MATERIALS = {
    "MEUBLE_ceramique_noir": ((0.08, 0.08, 0.085), None, 1.0),
    "MEUBLE_ceramique_sauge": ((0.66, 0.74, 0.66), None, 1.0),
    "MEUBLE_ceramique_rose": ((0.9, 0.76, 0.74), None, 1.0),
    "MEUBLE_ceramique_bleu": ((0.66, 0.78, 0.86), None, 1.0),
    "MEUBLE_ceramique_beton": ((0.62, 0.61, 0.58), None, 1.0),
    "MEUBLE_ceramique_zellige_vert": ((0.24, 0.45, 0.38), None, 1.0),
    "MEUBLE_ceramique_zellige_bleu": ((0.2, 0.33, 0.52), None, 1.0),
    "MEUBLE_ceramique_zellige_rose": ((0.86, 0.6, 0.56), None, 1.0),
    "MEUBLE_peint_carreau_gris": ((0.7, 0.71, 0.72), None, 1.0),
    "MEUBLE_tissu_rideau_blanc": ((1.0, 1.0, 1.0), "waffle_pique_cotton.jpg", 0.3, (0.94, 0.93, 0.9)),
    "MEUBLE_tissu_rideau_rayure": ((1.0, 1.0, 1.0), "waffle_pique_cotton.jpg", 0.3, (0.62, 0.74, 0.8)),
    "MEUBLE_tissu_rideau_sauge": ((1.0, 1.0, 1.0), "waffle_pique_cotton.jpg", 0.3, (0.62, 0.7, 0.62)),
}

FINISHES = {
    "blanc_chene": ("Blanc et chêne", "White and oak"), "blanc_noir": ("Blanc et noir", "White and black"),
    "rose": ("Rose poudré", "Powder pink"), "bleu": ("Bleu pâle", "Pale blue"), "sauge_ceramique": ("Vert sauge", "Sage green"),
    "blanc_laiton": ("Blanc et laiton", "White and brass"), "blanc_chrome": ("Blanc et chrome", "White and chrome"),
    "noir_laiton": ("Noir et laiton", "Black and brass"), "noir_chrome": ("Noir et chrome", "Black and chrome"),
    "beton": ("Béton", "Concrete"), "marbre_laiton": ("Marbre et laiton", "Marble and brass"),
    "marbre_chrome": ("Marbre et chrome", "Marble and chrome"), "marbre_noir_or": ("Marbre gris et laiton", "Grey marble and brass"),
    "chene_chrome": ("Chêne et chrome", "Oak and chrome"), "noyer_laiton": ("Noyer et laiton", "Walnut and brass"),
    "teck_noir": ("Teck et noir", "Teak and black"), "zellige_vert": ("Zellige vert", "Green zellige"),
    "zellige_bleu": ("Zellige bleu", "Blue zellige"), "zellige_rose": ("Zellige rose", "Pink zellige"),
    "rideau_blanc": ("Rideau blanc", "White curtain"), "rideau_bleu": ("Rideau bleu", "Blue curtain"),
    "rideau_sauge": ("Rideau sauge", "Sage curtain"), "cuivre_brosse": ("Cuivre", "Copper"),
    "cuivre_blanc": ("Cuivre et émail blanc", "Copper and white enamel"), "laiton_brosse": ("Laiton", "Brass"),
    "pieds_chrome": ("Pieds chromés", "Chrome feet"), "pieds_laiton": ("Pieds laiton", "Brass feet"), "pieds_noirs": ("Pieds noirs", "Black feet"),
    "blanc_brillant": ("Blanc brillant", "Gloss white"), "chrome": ("Chrome", "Chrome"),
    "chrome_noyer": ("Chrome et noyer", "Chrome and walnut"), "chene_laiton": ("Chêne et laiton", "Oak and brass"), "gris_carreau": ("Carreau gris", "Grey tile"),
}


# ----------------------------------------------------------------------------------------------- briques
def oval(p, x, y, z0, z1, rx, ry, mat, taper=1.0, seg=40):
    """Volume à section elliptique (rx, ry), dont le haut est réduit de `taper`."""
    bm = p.cylinder(0.0, 0.0, z0, z1, 1.0, taper, mat, seg)
    for v in bm.verts:
        v.co.x = x + v.co.x * rx
        v.co.y = y + v.co.y * ry
    return bm


def ring(p, x, y, z0, z1, rx, ry, w, mat, seg=40, rx_top=None, ry_top=None):
    """Paroi en anneau elliptique d'épaisseur w (cuve, vasque, abattant) ; le haut peut être plus large (évasé)."""
    rx_top = rx if rx_top is None else rx_top
    ry_top = ry if ry_top is None else ry_top
    import bmesh
    bm = bmesh.new()
    for k in range(seg):
        a0, a1 = 2 * math.pi * k / seg, 2 * math.pi * (k + 1) / seg
        vs = []
        for (z, ax, ay) in ((z0, rx, ry), (z1, rx_top, ry_top)):
            for r_off in (0.0, -w):
                vs.append([bm.verts.new((x + (ax + r_off) * math.cos(a), y + (ay + r_off) * math.sin(a), z)) for a in (a0, a1)])
        (o0, i0, o1, i1) = vs   # bas extérieur, bas intérieur, haut extérieur, haut intérieur
        bm.faces.new((o0[0], o0[1], o1[1], o1[0]))
        bm.faces.new((i0[1], i0[0], i1[0], i1[1]))
        bm.faces.new((o1[0], o1[1], i1[1], i1[0]))
        bm.faces.new((i0[0], i0[1], o0[1], o0[0]))
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-6)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return p.add(bm, mat)


def mixer(p, x, y, z, M, reach=0.14, tall=False):
    """Mitigeur posé : corps, levier, bec qui avance jusqu'à y - reach (sortie de l'eau)."""
    h = 0.24 if tall else 0.14
    p.cylinder(x, y, z, z + h, 0.022, 0.018, M["robinet"], 20)
    p.box(x - 0.006, y - 0.01, z + h, x + 0.006, y + 0.07, z + h + 0.012, M["robinet"], 0.004)
    p.bar((x, y, z + h - 0.02), (x, y - reach, z + h - 0.02), 0.011, M["robinet"], 14)
    p.cylinder(x, y - reach, z + h - 0.04, z + h - 0.02, 0.012, 0.012, M["robinet"], 14)


def wall_spout(p, M):
    """Robinet mural au-dessus du lavabo : rosace, bec jusqu'à la sortie TAP, deux croisillons."""
    x, y, z = TAP
    p.bar((x, BACK, z + 0.02), (x, BACK - 0.01, z + 0.02), 0.035, M["robinet"], 24)
    p.bar((x, BACK - 0.01, z + 0.02), (x, y, z + 0.02), 0.012, M["robinet"], 14)
    p.cylinder(x, y, z, z + 0.03, 0.013, 0.013, M["robinet"], 14)
    for sx in (-1, 1):
        p.bar((sx * 0.1, BACK, z + 0.05), (sx * 0.1, BACK - 0.05, z + 0.05), 0.01, M["robinet"], 10)
        p.box(sx * 0.1 - 0.025, BACK - 0.06, z + 0.045, sx * 0.1 + 0.025, BACK - 0.05, z + 0.055, M["robinet"], 0.003)


def mirror(p, M, shape="rect", w=0.55, h=0.75, z=1.5, frame="robinet", light=False):
    y = BACK - 0.012
    if shape == "rond":
        p.bar((0, BACK, z), (0, y - 0.004, z), w / 2 + 0.02, M[frame], 48)
        p.bar((0, y - 0.004, z), (0, y - 0.006, z), w / 2, MIRROR, 48)
        if light:
            p.bar((0, BACK, z), (0, BACK - 0.003, z), w / 2 + 0.05, "LAMPE_reglette", 48)
    elif shape == "arche":
        n = 16
        pts = [(-w / 2, z - h / 2)] + [(-w / 2 * math.cos(math.pi * k / n), z + h / 2 - w / 2 + w / 2 * math.sin(math.pi * k / n))
                                         for k in range(n + 1)] + [(w / 2, z - h / 2)]
        lits._panel(p, pts, y, 0.012, M[frame])
        inner = [(px * 0.92, z + (pz - z) * 0.95) for px, pz in pts]
        lits._panel(p, inner, y - 0.008, 0.004, MIRROR)
    else:
        p.box(-w / 2 - 0.02, y - 0.01, z - h / 2 - 0.02, w / 2 + 0.02, BACK, z + h / 2 + 0.02, M[frame], 0.004)
        p.box(-w / 2, y - 0.014, z - h / 2, w / 2, y - 0.009, z + h / 2, MIRROR, 0.0)
        if light:
            p.box(-w / 2, y - 0.03, z + h / 2 + 0.025, w / 2, y, z + h / 2 + 0.05, "LAMPE_reglette", 0.006)


def vessel(p, M, z, rx=0.2, ry=0.17, h=0.13, y=0.12, shape="rond"):
    """Vasque posée sur le plan (dessus à z) : paroi, fond, bonde."""
    if shape == "carre":
        t = 0.015
        p.box(-rx, y - ry, z, rx, y - ry + t, z + h, M["vasque"], 0.008)
        p.box(-rx, y + ry - t, z, rx, y + ry, z + h, M["vasque"], 0.008)
        p.box(-rx, y - ry, z, -rx + t, y + ry, z + h, M["vasque"], 0.008)
        p.box(rx - t, y - ry, z, rx, y + ry, z + h, M["vasque"], 0.008)
        p.box(-rx, y - ry, z, rx, y + ry, z + 0.02, M["vasque"], 0.006)
    else:
        ring(p, 0.0, y, z, z + h, rx * 0.8, ry * 0.8, 0.014, M["vasque"], 40, rx, ry)
        oval(p, 0.0, y, z, z + 0.02, rx * 0.8, ry * 0.8, M["vasque"])
    p.cylinder(0.0, y, z + 0.02, z + 0.023, 0.025, 0.025, "MEUBLE_metal_inox", 16)


def inset_basin(p, M, z, rx=0.21, ry=0.16, y=0.12):
    """Vasque encastrée : seule la cuvette se voit sous le plan."""
    ring(p, 0.0, y, z - 0.14, z + 0.002, rx * 0.75, ry * 0.75, 0.01, M["vasque"], 40, rx, ry)
    oval(p, 0.0, y, z - 0.15, z - 0.14, rx * 0.75, ry * 0.75, M["vasque"])
    oval(p, 0.0, y, z, z + 0.004, rx + 0.015, ry + 0.015, M["vasque"])
    p.cylinder(0.0, y, z - 0.14, z - 0.137, 0.022, 0.022, "MEUBLE_metal_inox", 16)


def head(p, M, r=0.1, square=False, from_wall=True, ceiling=None):
    """Pommeau au-dessus du centre de la douche (le jeu y fait tomber l'eau), bras depuis le mur ou le plafond."""
    z = 2.05
    if square:
        p.box(-r, -r, z - 0.012, r, r, z + 0.012, M["robinet"], 0.004)
    else:
        p.cylinder(0.0, 0.0, z - 0.012, z + 0.012, r, r * 0.95, M["robinet"], 40)
    if ceiling:
        p.cylinder(0.0, 0.0, z + 0.012, ceiling, 0.01, 0.01, M["robinet"], 12)
    elif from_wall:
        p.bar((0.0, 0.0, z + 0.03), (0.0, BACK - 0.01, z + 0.03), 0.011, M["robinet"], 12)
        p.bar((0.0, BACK, z + 0.03), (0.0, BACK - 0.01, z + 0.03), 0.03, M["robinet"], 20)
        p.cylinder(0.0, 0.0, z + 0.012, z + 0.03, 0.015, 0.015, M["robinet"], 12)


def shower_mixer(p, M, x=0.25):
    p.bar((x, BACK, 1.05), (x, BACK - 0.02, 1.05), 0.04, M["robinet"], 24)
    p.box(x - 0.008, BACK - 0.08, 1.04, x + 0.008, BACK - 0.02, 1.06, M["robinet"], 0.004)


def tray(p, M, w=0.88, d=0.88, h=0.06, mat=None):
    p.box(-w / 2, BACK - d, 0.0, w / 2, BACK, h, mat or M["receveur"], 0.012)
    p.cylinder(0.0, 0.0, h, h + 0.003, 0.05, 0.05, "MEUBLE_metal_inox", 20)


def tiles(p, x0, x1, z0, z1, y, mat, joint="MEUBLE_peint_blanc", size=0.2):
    """Carrelage du mur du fond (face y) : panneau et joints."""
    p.box(x0, y - 0.02, z0, x1, y, z1, mat, 0.002)
    z = z0 + size
    while z < z1 - 0.01:
        p.box(x0, y - 0.022, z - 0.002, x1, y - 0.019, z + 0.002, joint, 0.0)
        z += size
    x = x0 + size
    while x < x1 - 0.01:
        p.box(x - 0.002, y - 0.022, z0, x + 0.002, y - 0.019, z1, joint, 0.0)
        x += size


def glass_panel(p, M, x, y0, y1, z0=0.06, z1=2.0, frame=True):
    p.box(x - 0.005, y0, z0, x + 0.005, y1, z1, GLASS, 0.0)
    if frame:
        for a, b, c, d in ((y0, y0 + 0.02, z0, z1), (y1 - 0.02, y1, z0, z1), (y0, y1, z1 - 0.02, z1), (y0, y1, z0, z0 + 0.02)):
            p.box(x - 0.01, a, c, x + 0.01, b, d, M["robinet"], 0.003)


# ----------------------------------------------------------------------------------------------- WC
def toilet_bowl(p, M, y=-0.05, round_=True, seat_mat=None, z=0.4):
    """Cuvette et abattant (dessus de l'abattant à 0,46 m)."""
    c = M["ceramique"]
    if round_:
        oval(p, 0.0, y + 0.05, 0.0, 0.16, 0.11, 0.15, c, 1.12)          # pied
        oval(p, 0.0, y + 0.03, 0.16, 0.28, 0.125, 0.17, c, 1.3)         # la cuvette s'évase
        oval(p, 0.0, y + 0.02, 0.28, z, 0.162, 0.22, c, 1.12)
    else:
        p.box(-0.18, y - 0.22, 0.0, 0.18, y + 0.25, z, c, 0.03)
    ring(p, 0.0, y, z, z + 0.035, 0.19, 0.24, 0.07, seat_mat or M["abattant"])
    ring(p, 0.0, y, z + 0.035, z + 0.06, 0.19, 0.24, 0.07, seat_mat or M["abattant"])
    oval(p, 0.0, y + 0.02, z - 0.12, z - 0.1, 0.1, 0.13, "MEUBLE_peint_bleu_bebe")   # eau au fond


def w_eco(p, M):
    # Classique au sol, réservoir attenant, bouton poussoir.
    toilet_bowl(p, M)
    p.box(-0.17, 0.12, 0.0, 0.17, 0.4, 0.4, M["ceramique"], 0.04)
    p.box(-0.19, 0.24, 0.4, 0.19, 0.44, 0.78, M["ceramique"], 0.03)
    p.box(-0.2, 0.23, 0.78, 0.2, 0.45, 0.8, M["ceramique"], 0.01)
    p.cylinder(0.0, 0.34, 0.8, 0.81, 0.03, 0.03, M["metal"], 20)


def w_compact(p, M):
    # Compact arrondi, réservoir bas et bombé.
    toilet_bowl(p, M, y=-0.03)
    oval(p, 0.0, 0.3, 0.0, 0.4, 0.15, 0.14, M["ceramique"], 1.0)
    oval(p, 0.0, 0.33, 0.4, 0.72, 0.19, 0.11, M["ceramique"], 0.95)
    oval(p, 0.0, 0.33, 0.72, 0.75, 0.185, 0.105, M["ceramique"], 0.9)
    p.cylinder(0.0, 0.33, 0.75, 0.76, 0.028, 0.028, M["metal"], 20)


def w_suspendu(p, M):
    # Suspendu : cuvette fixée au mur, bâti dans un coffrage, grande plaque de commande.
    c = M["ceramique"]
    oval(p, 0.0, -0.02, 0.22, 0.4, 0.17, 0.24, c, 1.08)
    p.box(-0.16, 0.12, 0.22, 0.16, 0.4, 0.4, c, 0.04)
    ring(p, 0.0, -0.05, 0.4, 0.46, 0.19, 0.25, 0.07, M["abattant"])
    p.box(-0.3, 0.3, 0.0, 0.3, BACK, 1.1, M["coffrage"], 0.006)
    p.box(-0.12, 0.29, 0.85, 0.12, 0.3, 1.0, M["metal"], 0.004)
    for x in (-0.05, 0.05):
        p.box(x - 0.045, 0.287, 0.88, x + 0.045, 0.291, 0.97, M["metal"], 0.006)


def w_carre(p, M):
    # Design aux lignes carrées, réservoir intégré.
    toilet_bowl(p, M, round_=False)
    p.box(-0.18, 0.2, 0.0, 0.18, 0.45, 0.75, M["ceramique"], 0.02)
    p.box(-0.04, 0.3, 0.75, 0.04, 0.36, 0.755, M["metal"], 0.003)


def w_retro(p, M):
    # Rétro : réservoir haut au mur, tuyau de chasse et chaîne, abattant en bois.
    toilet_bowl(p, M, y=-0.06)
    p.box(-0.14, 0.12, 0.0, 0.14, 0.42, 0.4, M["ceramique"], 0.04)
    p.box(-0.22, 0.29, 1.8, 0.22, BACK, 2.05, M["ceramique"], 0.03)
    for sx in (-1, 1):
        p.bar((sx * 0.16, BACK, 1.82), (sx * 0.16, 0.32, 1.76), 0.012, M["metal"], 10)
    p.bar((0.0, 0.38, 1.8), (0.0, 0.38, 0.42), 0.02, M["metal"], 16)
    p.bar((0.15, 0.3, 1.79), (0.15, 0.3, 1.2), 0.004, M["metal"], 6)
    p.cylinder(0.15, 0.3, 1.12, 1.2, 0.015, 0.012, M["abattant"], 12)


def w_couleur(p, M):
    # Rond de couleur pastel, abattant assorti.
    w_compact(p, M)


def w_bois(p, M):
    # Habillé de bois : coffrage bas en chêne qui cache le réservoir, abattant en bois.
    toilet_bowl(p, M)
    p.box(-0.16, 0.12, 0.0, 0.16, 0.36, 0.4, M["ceramique"], 0.04)
    p.box(-0.45, 0.28, 0.0, 0.45, BACK, 0.9, M["coffrage"], 0.006)
    p.box(-0.46, 0.27, 0.9, 0.46, BACK, 0.93, M["coffrage"], 0.006)
    p.box(-0.05, 0.268, 0.75, 0.05, 0.271, 0.82, M["metal"], 0.004)


def w_lavant(p, M):
    # WC lavant : abattant chauffant épais, boîtier de commande sur le côté, réservoir bas affleurant.
    c = M["ceramique"]
    oval(p, 0.0, 0.0, 0.0, 0.16, 0.115, 0.15, c, 1.12)
    oval(p, 0.0, -0.02, 0.16, 0.28, 0.13, 0.17, c, 1.3)
    oval(p, 0.0, -0.03, 0.28, 0.38, 0.168, 0.22, c, 1.1)
    p.box(-0.19, 0.12, 0.0, 0.19, 0.45, 0.42, c, 0.05)
    ring(p, 0.0, -0.05, 0.38, 0.46, 0.2, 0.25, 0.08, M["abattant"])
    p.box(-0.21, 0.18, 0.42, 0.21, 0.45, 0.56, c, 0.04)
    p.box(0.21, -0.1, 0.44, 0.27, 0.2, 0.5, c, 0.02)   # boîtier
    p.box(0.215, -0.08, 0.5, 0.265, 0.1, 0.502, "CITY_screen", 0.002)
    for k in range(3):
        p.cylinder(0.24, 0.13 - k * 0.05, 0.5, 0.505, 0.008, 0.008, M["metal"], 12)


def w_luxe(p, M):
    # Suspendu dans un coffrage de marbre, plaque de commande laiton.
    oval(p, 0.0, -0.02, 0.22, 0.4, 0.17, 0.24, M["ceramique"], 1.08)
    p.box(-0.16, 0.12, 0.22, 0.16, 0.4, 0.4, M["ceramique"], 0.04)
    ring(p, 0.0, -0.05, 0.4, 0.46, 0.19, 0.25, 0.07, M["abattant"])
    p.box(-0.48, 0.3, 0.0, 0.48, BACK, 1.15, M["coffrage"], 0.006)
    p.box(-0.49, 0.29, 1.15, 0.49, BACK, 1.18, M["coffrage"], 0.006)
    p.box(-0.1, 0.288, 0.9, 0.1, 0.292, 1.03, M["metal"], 0.006)


def w_noir(p, M):
    # Noir mat suspendu, plaque noire.
    w_suspendu(p, M)


# ----------------------------------------------------------------------------------------------- lavabos
def s_colonne(p, M):
    # Lavabo sur colonne : vasque large à rebord, colonne galbée, mitigeur, miroir simple.
    prof = [(0.09, 0.0), (0.07, 0.3), (0.08, 0.6), (0.12, 0.72)]
    for (r0, z0), (r1, z1) in zip(prof, prof[1:]):
        oval(p, 0.0, 0.25, z0, z1, r0, r0 * 0.9, M["vasque"], r1 / r0)
    oval(p, 0.0, 0.15, 0.72, 0.84, 0.25, 0.3, M["vasque"], 1.05)
    p.box(-0.26, 0.3, 0.72, 0.26, BACK, 0.86, M["vasque"], 0.02)
    ring(p, 0.0, 0.12, 0.84, 0.86, 0.26, 0.31, 0.07, M["vasque"])
    oval(p, 0.0, 0.12, 0.83, 0.84, 0.19, 0.24, "MEUBLE_peint_interieur_frigo")
    mixer(p, 0.0, 0.33, 0.86, M, reach=0.19, tall=True)
    mirror(p, M, "rect", 0.5, 0.7, 1.55)


def s_mural(p, M):
    # Lave-mains suspendu : petite vasque murale, robinet au mur, miroir rond.
    y = 0.14
    p.box(-0.22, 0.3, 0.72, 0.22, BACK, 0.85, M["vasque"], 0.02)
    ring(p, 0.0, y, 0.74, 0.85, 0.16, 0.14, 0.015, M["vasque"], 40, 0.22, 0.2)
    oval(p, 0.0, y, 0.74, 0.76, 0.16, 0.14, M["vasque"])
    wall_spout(p, M)
    mirror(p, M, "rond", 0.5, z=1.55)


def s_bois(p, M):
    # Meuble en bois à deux tiroirs, plan, vasque posée ronde, mitigeur haut, miroir rond.
    W, y0 = 0.8, 0.02
    p.box(-W / 2, y0, 0.12, W / 2, BACK, 0.8, M["meuble"], 0.008)
    for z0, z1 in ((0.14, 0.46), (0.48, 0.78)):
        p.box(-W / 2 + 0.01, y0 - 0.015, z0, W / 2 - 0.01, y0, z1, M["meuble"], 0.006)
        p.handle(0.0, y0 - 0.015, (z0 + z1) / 2 + 0.08, 0.2, False, M["robinet"])
    for sx in (-1, 1):
        for y in (y0 + 0.04, BACK - 0.04):
            p.cylinder(sx * (W / 2 - 0.04), y, 0.0, 0.12, 0.018, 0.022, M["meuble"], 12)
    p.box(-W / 2 - 0.01, y0 - 0.02, 0.8, W / 2 + 0.01, BACK, 0.83, M["plan"], 0.006)
    vessel(p, M, 0.83, 0.2, 0.17, 0.13, 0.12)
    mixer(p, 0.0, 0.35, 0.83, M, reach=0.21, tall=True)
    mirror(p, M, "rond", 0.6, z=1.55)


def s_suspendu(p, M):
    # Meuble suspendu laqué à tiroirs sans poignée, vasque encastrée, miroir à éclairage.
    W, y0 = 0.8, 0.0
    p.box(-W / 2, y0, 0.4, W / 2, BACK, 0.82, M["meuble"], 0.006)
    p.box(-W / 2 + 0.01, y0 - 0.012, 0.42, W / 2 - 0.01, y0, 0.61, M["meuble"], 0.004)
    p.box(-W / 2 + 0.01, y0 - 0.012, 0.62, W / 2 - 0.01, y0, 0.8, M["meuble"], 0.004)
    for z in (0.6, 0.79):
        p.box(-W / 2 + 0.03, y0 - 0.014, z - 0.012, W / 2 - 0.03, y0 - 0.008, z, "CITY_dark", 0.002)
    p.box(-W / 2, y0 - 0.01, 0.82, W / 2, BACK, 0.84, M["plan"], 0.004)
    inset_basin(p, M, 0.84)
    mixer(p, 0.0, 0.34, 0.84, M, reach=0.2, tall=True)
    mirror(p, M, "rect", 0.75, 0.7, 1.55, light=True)


def s_retro(p, M):
    # Console rétro : plan en céramique sur quatre pieds chromés et barre porte-serviettes, robinet mural, miroir arche.
    W, y0 = 0.75, 0.0
    for sx in (-1, 1):
        p.cylinder(sx * (W / 2 - 0.05), y0 + 0.05, 0.0, 0.8, 0.016, 0.016, M["robinet"], 16)
        p.cylinder(sx * (W / 2 - 0.05), y0 + 0.05, 0.0, 0.03, 0.022, 0.016, M["robinet"], 16)
    p.bar((-W / 2 + 0.05, y0 + 0.05, 0.6), (W / 2 - 0.05, y0 + 0.05, 0.6), 0.01, M["robinet"], 12)
    p.box(-W / 2, y0, 0.8, W / 2, BACK, 0.86, M["vasque"], 0.02)
    p.box(-W / 2 + 0.06, y0 + 0.04, 0.4, W / 2 - 0.06, y0 + 0.07, 0.6, "MEUBLE_tissu_rideau_blanc", 0.01)   # serviette
    inset_basin(p, M, 0.86)
    wall_spout(p, M)
    mirror(p, M, "arche", 0.55, 0.8, 1.6)


def s_marbre(p, M):
    # Plan de marbre épais sur console de laiton, vasque en pierre posée, robinet mural, miroir arche.
    W, y0 = 0.9, 0.0
    p.box(-W / 2, y0, 0.78, W / 2, BACK, 0.84, M["plan"], 0.008)
    for sx in (-1, 1):
        x = sx * (W / 2 - 0.05)
        p.bar((x, y0 + 0.05, 0.0), (x, y0 + 0.05, 0.78), 0.012, M["robinet"], 12)
        p.bar((x, y0 + 0.05, 0.25), (x, BACK, 0.25), 0.01, M["robinet"], 12)
    p.box(-W / 2 + 0.05, y0 + 0.03, 0.24, W / 2 - 0.05, BACK, 0.26, M["robinet"], 0.003)
    vessel(p, M, 0.84, 0.21, 0.17, 0.11, 0.13)
    wall_spout(p, M)
    mirror(p, M, "arche", 0.6, 0.85, 1.62)


def s_beton(p, M):
    # Bloc monolithe façon béton : vasque creusée carrée, robinet mural, miroir sans cadre.
    W = 0.7
    p.box(-W / 2, 0.0, 0.0, W / 2, BACK, 0.84, M["meuble"], 0.006)
    p.box(-0.2, 0.02, 0.7, 0.2, 0.26, 0.841, "CITY_dark", 0.004)
    vessel(p, M, 0.7, 0.2, 0.12, 0.14, 0.14, "carre")
    wall_spout(p, M)
    mirror(p, M, "rect", 0.6, 0.8, 1.55, frame="meuble")


def s_rotin(p, M):
    # Meuble à portes cannées, plan de bois, vasque posée ovale, miroir rond en rotin.
    W, y0 = 0.8, 0.02
    p.box(-W / 2, y0, 0.08, W / 2, BACK, 0.8, M["meuble"], 0.008)
    for x0, x1 in ((-W / 2 + 0.01, -0.005), (0.005, W / 2 - 0.01)):
        p.box(x0, y0 - 0.015, 0.1, x1, y0, 0.78, M["meuble"], 0.004)
        p.box(x0 + 0.03, y0 - 0.018, 0.13, x1 - 0.03, y0 - 0.014, 0.75, "MEUBLE_tissu_cannage", 0.002)
        hx = x1 - 0.03 if x0 < 0 else x0 + 0.03
        p.cylinder(hx, y0 - 0.03, 0.6, 0.62, 0.012, 0.012, M["robinet"], 12)
    p.box(-W / 2 - 0.01, y0 - 0.02, 0.8, W / 2 + 0.01, BACK, 0.83, M["plan"], 0.006)
    vessel(p, M, 0.83, 0.24, 0.16, 0.12, 0.13)
    mixer(p, 0.0, 0.35, 0.83, M, reach=0.21, tall=True)
    p.bar((0, BACK, 1.55), (0, BACK - 0.03, 1.55), 0.36, "MEUBLE_tissu_osier_naturel", 48)
    p.bar((0, BACK - 0.03, 1.55), (0, BACK - 0.035, 1.55), 0.27, MIRROR, 48)


def s_noir(p, M):
    # Meuble noir à portes, vasque rectangulaire blanche posée, robinetterie noire, miroir à cadre noir fin.
    W, y0 = 0.8, 0.02
    p.box(-W / 2, y0, 0.12, W / 2, BACK, 0.82, M["meuble"], 0.006)
    for x0, x1 in ((-W / 2 + 0.01, -0.005), (0.005, W / 2 - 0.01)):
        p.box(x0, y0 - 0.015, 0.14, x1, y0, 0.8, M["meuble"], 0.004)
        hx = x1 - 0.04 if x0 < 0 else x0 + 0.04
        p.handle(hx, y0 - 0.015, 0.62, 0.16, True, M["robinet"])
    for sx in (-1, 1):
        p.box(sx * (W / 2 - 0.03) - 0.015, y0 + 0.02, 0.0, sx * (W / 2 - 0.03) + 0.015, y0 + 0.05, 0.12, M["robinet"], 0.003)
    p.box(-W / 2, y0 - 0.01, 0.82, W / 2, BACK, 0.84, M["plan"], 0.004)
    vessel(p, M, 0.84, 0.25, 0.17, 0.12, 0.13, "carre")
    mixer(p, 0.0, 0.35, 0.84, M, reach=0.21, tall=True)
    mirror(p, M, "rect", 0.7, 0.8, 1.6)


def s_luxe(p, M):
    # Noyer et laiton : meuble à cannelures, plan de marbre, vasque encastrée, miroir rond rétroéclairé.
    W, y0 = 0.9, 0.0
    p.box(-W / 2, y0, 0.1, W / 2, BACK, 0.8, M["meuble"], 0.008)
    n = 22
    for k in range(n):
        x = -W / 2 + 0.02 + (k + 0.5) * (W - 0.04) / n
        p.cylinder(x, y0, 0.12, 0.78, 0.012, 0.012, M["meuble"], 10)
    for sx in (-1, 1):
        p.cylinder(sx * (W / 2 - 0.05), y0 + 0.05, 0.0, 0.1, 0.016, 0.012, M["robinet"], 12)
    p.box(-W / 2 - 0.01, y0 - 0.02, 0.8, W / 2 + 0.01, BACK, 0.84, M["plan"], 0.006)
    inset_basin(p, M, 0.84, 0.23, 0.16)
    mixer(p, 0.0, 0.34, 0.84, M, reach=0.2, tall=True)
    mirror(p, M, "rond", 0.7, z=1.6, light=True)


# ----------------------------------------------------------------------------------------------- douches
def d_rideau(p, M):
    # Receveur, tringle et rideau tiré sur le côté, carrelage du fond.
    tray(p, M)
    tiles(p, -0.44, 0.44, 0.06, 2.1, BACK, M["carreau"])
    for sx in (-1, 1):
        p.bar((sx * 0.44, -0.43, 2.02), (sx * 0.44, BACK, 2.02), 0.008, M["robinet"], 10)
    p.bar((-0.44, -0.43, 2.02), (0.44, -0.43, 2.02), 0.008, M["robinet"], 10)
    n = 8
    for k in range(n):   # rideau plissé, tiré à gauche
        x = -0.43 + k * 0.035
        p.box(x, -0.44 + (0.012 if k % 2 else 0.0), 0.2, x + 0.03, -0.43 + (0.012 if k % 2 else 0.0), 2.0, M["rideau"], 0.004)
    head(p, M, 0.08)
    shower_mixer(p, M)


def d_basique(p, M):
    # Receveur, porte pivotante vitrée ouverte de côté, paroi fixe, carrelage blanc.
    tray(p, M)
    tiles(p, -0.44, 0.44, 0.06, 2.1, BACK, M["carreau"], size=0.25)
    glass_panel(p, M, -0.44, -0.44, BACK)
    glass_panel(p, M, 0.44, 0.05, BACK)
    head(p, M, 0.08)
    shower_mixer(p, M)


def d_cabine(p, M):
    # Cabine d'angle : parois vitrées à profils, receveur surélevé, barre de douche et douchette, tablette.
    tray(p, M, h=0.09)
    tiles(p, -0.44, 0.44, 0.09, 2.1, BACK, M["carreau"], size=0.3)
    glass_panel(p, M, -0.44, -0.44, BACK, 0.09)
    glass_panel(p, M, 0.44, -0.44, BACK, 0.09)
    p.box(-0.44, -0.45, 1.98, 0.44, -0.43, 2.0, M["robinet"], 0.003)
    head(p, M, 0.09)
    p.bar((0.3, BACK - 0.02, 0.9), (0.3, BACK - 0.02, 1.8), 0.01, M["robinet"], 10)
    p.cylinder(0.3, BACK - 0.06, 1.62, 1.75, 0.025, 0.03, M["robinet"], 16)
    p.box(-0.4, BACK - 0.14, 1.2, -0.2, BACK - 0.02, 1.215, GLASS, 0.003)
    shower_mixer(p, M, 0.3)


def d_italienne(p, M):
    # À l'italienne : sol carrelé de plain-pied à caniveau, une seule paroi de verre et sa barre de maintien.
    p.box(-0.48, BACK - 0.96, 0.0, 0.48, BACK, 0.02, M["carreau"], 0.002)
    p.box(-0.35, BACK - 0.9, 0.02, 0.35, BACK - 0.86, 0.022, "MEUBLE_metal_inox", 0.0)
    tiles(p, -0.48, 0.48, 0.02, 2.2, BACK, M["carreau"], size=0.3)
    glass_panel(p, M, 0.47, -0.2, BACK, 0.02, 2.0, frame=False)
    p.bar((0.47, -0.2, 2.0), (0.47, BACK, 2.25), 0.008, M["robinet"], 10)
    head(p, M, 0.13, square=True, from_wall=False, ceiling=2.4)
    shower_mixer(p, M, -0.25)


def d_verriere(p, M):
    # Verrière noire : parois vitrées à petits carreaux et profils noirs, carreaux métro.
    tray(p, M, mat=M["receveur"])
    tiles(p, -0.44, 0.44, 0.06, 2.1, BACK, M["carreau"], size=0.15)
    for x in (-0.44, 0.44):
        glass_panel(p, M, x, -0.44, BACK, 0.06, 2.0)
        for z in (0.6, 1.2):
            p.box(x - 0.01, -0.44, z - 0.01, x + 0.01, BACK, z + 0.01, M["robinet"], 0.002)
        p.box(x - 0.01, 0.02, 0.06, x + 0.01, 0.04, 2.0, M["robinet"], 0.002)
    head(p, M, 0.12)
    shower_mixer(p, M)


def d_laiton(p, M):
    # Rétro à colonne apparente en laiton : tuyau, pommeau arrosoir, croisillons ; carreaux colorés.
    tray(p, M)
    tiles(p, -0.44, 0.44, 0.06, 2.1, BACK, M["carreau"], size=0.15)
    glass_panel(p, M, -0.44, -0.2, BACK, 0.06, 2.0)
    p.bar((0.0, BACK - 0.04, 1.0), (0.0, BACK - 0.04, 2.18), 0.014, M["robinet"], 12)
    p.bar((0.0, BACK - 0.04, 2.18), (0.0, 0.0, 2.18), 0.014, M["robinet"], 12)
    p.cylinder(0.0, 0.0, 2.05, 2.18, 0.12, 0.02, M["robinet"], 32)
    p.box(-0.12, BACK - 0.06, 1.0, 0.12, BACK - 0.02, 1.04, M["robinet"], 0.01)
    for sx in (-1, 1):
        p.box(sx * 0.12 - 0.04, BACK - 0.08, 1.04, sx * 0.12 + 0.04, BACK - 0.06, 1.06, M["robinet"], 0.003)


def d_bois(p, M):
    # Bois : caillebotis en teck, lames de bois au mur, parois de verre, pommeau carré.
    p.box(-0.44, BACK - 0.9, 0.0, 0.44, BACK, 0.04, M["receveur"], 0.008)
    for k in range(10):
        y = BACK - 0.88 + k * 0.088
        p.box(-0.42, y, 0.04, 0.42, y + 0.07, 0.07, M["bois"], 0.004)
    p.box(-0.44, BACK - 0.02, 0.07, 0.44, BACK, 2.1, M["carreau"], 0.002)
    for k in range(12):
        x = -0.43 + k * 0.073
        p.box(x, BACK - 0.04, 0.07, x + 0.06, BACK - 0.02, 2.1, M["bois"], 0.003)
    glass_panel(p, M, -0.44, -0.44, BACK, 0.07, 2.0, frame=False)
    glass_panel(p, M, 0.44, -0.44, BACK, 0.07, 2.0, frame=False)
    head(p, M, 0.11, square=True)
    shower_mixer(p, M, 0.25)


def d_pluie(p, M):
    # Ciel de pluie : grand pommeau au plafond, mur de pierre, niche, deux parois sans profil.
    p.box(-0.48, BACK - 0.96, 0.0, 0.48, BACK, 0.03, M["receveur"], 0.004)
    p.box(-0.48, BACK - 0.03, 0.03, 0.48, BACK, 2.3, M["carreau"], 0.004)
    p.box(-0.3, BACK - 0.035, 1.1, 0.0, BACK - 0.03, 1.4, "CITY_dark", 0.002)   # niche
    p.box(-0.29, BACK - 0.13, 1.1, -0.01, BACK - 0.035, 1.11, M["carreau"], 0.002)
    glass_panel(p, M, -0.47, -0.45, BACK, 0.03, 2.05, frame=False)
    glass_panel(p, M, 0.47, -0.45, BACK, 0.03, 2.05, frame=False)
    head(p, M, 0.2, square=True, from_wall=False, ceiling=2.45)
    shower_mixer(p, M, 0.25)


def d_hammam(p, M):
    # Hammam : cabine carrelée à banquette, coupole de verre au plafond, pommeau et bouche de vapeur.
    tray(p, M, 0.94, 0.94, 0.05, M["carreau"])
    tiles(p, -0.47, 0.47, 0.05, 2.25, BACK, M["carreau"], size=0.15)
    for sx in (-1, 1):
        p.box(sx * 0.47 - 0.015, BACK - 0.94, 0.05, sx * 0.47 + 0.015, BACK, 2.25, M["carreau"], 0.004)
    p.box(-0.46, BACK - 0.34, 0.05, -0.18, BACK - 0.02, 0.46, M["carreau"], 0.01)   # banquette
    p.box(-0.47, BACK - 0.94, 2.25, 0.47, BACK, 2.3, M["carreau"], 0.006)
    p.box(-0.1, BACK - 0.04, 0.25, 0.1, BACK - 0.02, 0.32, M["robinet"], 0.006)    # vapeur
    head(p, M, 0.11)
    shower_mixer(p, M, 0.3)


def d_zellige(p, M):
    # Zellige : carreaux émaillés colorés du sol au plafond, receveur assorti, paroi vitrée.
    tray(p, M, mat=M["carreau"])
    tiles(p, -0.44, 0.44, 0.06, 2.2, BACK, M["carreau"], joint="MEUBLE_peint_creme", size=0.1)
    glass_panel(p, M, 0.44, -0.3, BACK, 0.06, 2.0)
    head(p, M, 0.1)
    shower_mixer(p, M, -0.25)


# ----------------------------------------------------------------------------------------------- baignoires
def built_in(p, M, L, D, H, rim=0.1, floor=0.2):
    """Baignoire encastrée : socle, tablier sur les quatre côtés, rebord plat autour d'une cuve ovale creuse (parois en
    pente, fond à `floor`). Renvoie le centre de la cuve (y)."""
    y = BACK - D / 2
    t = 0.05
    p.box(-L / 2, BACK - D, 0.0, L / 2, BACK, floor - 0.02, M["tablier"], 0.006)
    p.box(-L / 2, BACK - D, 0.0, L / 2, BACK - D + t, H - 0.03, M["tablier"], 0.008)
    p.box(-L / 2, BACK - t, 0.0, L / 2, BACK, H - 0.03, M["tablier"], 0.008)
    for sx in (-1, 1):
        x0, x1 = sorted((sx * L / 2, sx * (L / 2 - t)))
        p.box(x0, BACK - D, 0.0, x1, BACK, H - 0.03, M["tablier"], 0.008)
    rx, ry = L / 2 - rim, D / 2 - rim
    n = 12
    for sx in (-1, 1):   # rebord : le rectangle moins l'ovale, en quatre quarts
        for sy in (-1, 1):
            arc = [(sx * rx * math.cos(math.pi / 2 * k / n), y + sy * ry * math.sin(math.pi / 2 * k / n)) for k in range(n + 1)]
            pts = [(sx * L / 2, y), (sx * L / 2, y + sy * D / 2), (0.0, y + sy * D / 2)] + list(reversed(arc))
            if sx * sy < 0:
                pts.reverse()
            p.prism(pts, H - 0.03, H, M["rebord"] or M["tablier"])
    ring(p, 0.0, y, floor, H, rx - 0.1, ry - 0.06, 0.02, M["cuve"], 56, rx, ry)
    oval(p, 0.0, y, floor - 0.02, floor, rx - 0.1, ry - 0.06, M["cuve"])
    p.cylinder(rx - 0.25, y, floor, floor + 0.003, 0.025, 0.025, "MEUBLE_metal_inox", 16)
    return y


def b_encastree(p, M):
    # Encastrée à tablier, robinetterie au mur.
    L, D, H = 1.7, 0.75, 0.56
    built_in(p, M, L, D, H, 0.08)
    p.bar((0.6, BACK, H + 0.15), (0.6, BACK - 0.14, H + 0.15), 0.014, M["robinet"], 12)
    p.box(0.45, BACK - 0.03, H + 0.1, 0.52, BACK, H + 0.2, M["robinet"], 0.01)


def b_ilot(p, M, legs=None, rim=0.03, H=0.6):
    """Baignoire îlot ovale (et ses pieds de lion stylisés si `legs`)."""
    L, D = 1.7, 0.78
    y = BACK - D / 2 - 0.02
    z0 = 0.12 if legs else 0.0
    ring(p, 0.0, y, z0, H, L / 2 - 0.05, D / 2 - 0.04, 0.05, M["cuve"], 56, L / 2, D / 2)
    oval(p, 0.0, y, z0, 0.2, L / 2 - 0.05, D / 2 - 0.04, M["cuve"])
    if not legs:
        oval(p, 0.0, y, 0.0, 0.04, L / 2 - 0.12, D / 2 - 0.1, "CITY_dark")
    if M.get("dehors"):
        ring(p, 0.0, y, z0 + 0.01, H - 0.02, L / 2 - 0.045, D / 2 - 0.035, 0.005, M["dehors"], 56, L / 2 + 0.005, D / 2 + 0.005)
    ring(p, 0.0, y, H, H + rim, L / 2 - 0.04, D / 2 - 0.035, 0.05, M["cuve"], 56)
    p.cylinder(0.55, y, 0.2, 0.203, 0.025, 0.025, "MEUBLE_metal_inox", 16)
    if legs:
        for sx in (-1, 1):
            for sy in (-1, 1):
                x, yy = sx * (L / 2 - 0.22), y + sy * (D / 2 - 0.14)
                p.bar((x, yy, 0.18), (x + sx * 0.04, yy + sy * 0.03, 0.04), 0.03, M[legs], 12)
                p.sphere(x + sx * 0.05, yy + sy * 0.035, 0.03, 0.04, M[legs], 0.7, 14)
    # Robinet sur colonne au pied de la baignoire.
    x = L / 2 + 0.02
    p.bar((x - 0.06, y, 0.0), (x - 0.06, y, H + 0.25), 0.018, M["robinet"], 14)
    p.bar((x - 0.06, y, H + 0.25), (x - 0.22, y, H + 0.18), 0.014, M["robinet"], 14)


def b_moderne(p, M):
    b_ilot(p, M)


def b_pattes(p, M):
    b_ilot(p, M, legs="robinet", rim=0.04, H=0.62)


def b_balneo(p, M):
    # Balnéo : encastrée dans un coffrage, buses chromées dans les parois, appuie-tête, commande.
    b_encastree(p, M)
    y = BACK - 0.375
    for x, yy in ((-0.45, y - 0.25), (0.0, y - 0.26), (0.45, y - 0.25), (-0.45, y + 0.25), (0.45, y + 0.25)):
        p.sphere(x, yy, 0.38, 0.022, "MEUBLE_metal_chrome", 0.6, 14)
    p.cushion(-0.84, y - 0.15, 0.48, -0.74, y + 0.15, 0.58, "MEUBLE_peint_noir_mat", 0.03)
    for k in range(3):
        p.cylinder(0.25 + k * 0.06, BACK - 0.05, 0.56, 0.57, 0.015, 0.015, "MEUBLE_metal_chrome", 12)


def b_carrelee(p, M):
    # Carrelée : coffrage en zellige à joints crème, large rebord carrelé, robinetterie murale.
    L, D, H = 1.75, 0.8, 0.55
    built_in(p, M, L, D, H, 0.12)
    z = 0.1
    while z < H - 0.04:
        p.box(-L / 2 - 0.002, BACK - D - 0.002, z - 0.002, L / 2 + 0.002, BACK - D + 0.002, z + 0.002, "MEUBLE_peint_creme", 0.0)
        z += 0.1
    x = -L / 2 + 0.1
    while x < L / 2 - 0.05:
        p.box(x - 0.002, BACK - D - 0.002, 0.0, x + 0.002, BACK - D + 0.002, H - 0.03, "MEUBLE_peint_creme", 0.0)
        x += 0.1
    p.bar((0.6, BACK, H + 0.15), (0.6, BACK - 0.14, H + 0.15), 0.014, M["robinet"], 12)


def b_bois(p, M):
    # Bois : cuve en lames de bois cerclée de métal, intérieur huilé, marchepied.
    L, D, H = 1.65, 0.78, 0.6
    y = BACK - D / 2 - 0.02
    ring(p, 0.0, y, 0.0, H, L / 2 - 0.06, D / 2 - 0.06, 0.05, M["cuve"], 56, L / 2, D / 2)
    n = 48
    for k in range(n):
        a = 2 * math.pi * k / n
        p.box(L / 2 * math.cos(a) - 0.003, y + D / 2 * math.sin(a) - 0.003, 0.0,
              L / 2 * math.cos(a) + 0.003, y + D / 2 * math.sin(a) + 0.003, H, "CITY_dark", 0.0)
    for z in (0.12, H - 0.1):
        ring(p, 0.0, y, z, z + 0.03, L / 2 + 0.008, D / 2 + 0.008, 0.01, M["robinet"], 56)
    oval(p, 0.0, y, 0.0, 0.2, L / 2 - 0.06, D / 2 - 0.06, M["cuve"])
    p.box(-0.3, y - D / 2 - 0.25, 0.0, 0.3, y - D / 2 - 0.02, 0.18, M["cuve"], 0.01)   # marchepied
    p.bar((L / 2 - 0.02, BACK, H + 0.2), (L / 2 - 0.02, BACK - 0.2, H + 0.2), 0.014, M["robinet"], 12)


def b_marbre(p, M):
    # Marbre : grande cuve dans un bloc de marbre à rebords larges, robinetterie laiton sur le rebord.
    L, D, H = 1.85, 0.88, 0.58
    built_in(p, M, L, D, H, 0.13)
    p.cylinder(0.75, BACK - 0.1, H, H + 0.22, 0.018, 0.016, M["robinet"], 16)
    p.bar((0.75, BACK - 0.1, H + 0.2), (0.75, BACK - 0.25, H + 0.2), 0.013, M["robinet"], 12)
    for x in (0.64, 0.86):
        p.cylinder(x, BACK - 0.1, H, H + 0.06, 0.02, 0.02, M["robinet"], 12)


def b_cuivre(p, M):
    # Cuivre martelé : îlot à bords hauts relevés aux extrémités, intérieur émaillé ou cuivré.
    L, D, H = 1.7, 0.8, 0.62
    y = BACK - D / 2 - 0.02
    ring(p, 0.0, y, 0.0, H, L / 2 - 0.06, D / 2 - 0.05, 0.05, M["dehors"], 56, L / 2, D / 2)
    ring(p, 0.0, y, 0.2, H - 0.002, L / 2 - 0.1, D / 2 - 0.09, 0.004, M["cuve"], 56, L / 2 - 0.05, D / 2 - 0.045)
    oval(p, 0.0, y, 0.18, 0.2, L / 2 - 0.1, D / 2 - 0.09, M["cuve"])
    ring(p, 0.0, y, H, H + 0.03, L / 2 - 0.03, D / 2 - 0.03, 0.045, M["dehors"], 56)   # rebord roulé
    x = L / 2 + 0.02
    p.bar((x - 0.06, y, 0.0), (x - 0.06, y, H + 0.3), 0.018, M["robinet"], 14)
    p.bar((x - 0.06, y, H + 0.3), (x - 0.22, y, H + 0.22), 0.014, M["robinet"], 14)


# ----------------------------------------------------------------------------------------------- la gamme
V = lits.V
P = "MEUBLE_peint_"
B = "MEUBLE_bois_"
Cr = "MEUBLE_ceramique_"
CHROME, NOIR, LAITON, INOX = "MEUBLE_metal_chrome", "MEUBLE_metal_noir", "MEUBLE_metal_laiton", "MEUBLE_metal_inox"
MARBLE = "MEUBLE_ceramique_marbre"


def R(vid, swatch, **roles):
    return V(vid, swatch, **roles)


# Toilettes : (nom, description, prix, fonction, coloris, anglais)
TOILETS = {
    "toilet_eco": ("WC classique", "Au sol, réservoir attenant.", 25000, w_eco, [
        R("blanc", "#F1EFEA"), R("blanc_chene", "#C69C6D", abattant=B + "chene"), R("blanc_noir", "#1C1C1D", abattant=P + "noir_mat")],
                   ("Classic toilet", "Floor-standing, close-coupled cistern.")),
    "toilet_compact": ("WC compact", "Arrondi, réservoir bas et bombé.", 40000, w_compact, [
        R("blanc", "#F1EFEA"), R("blanc_chene", "#C69C6D", abattant=B + "chene_blanchi"), R("blanc_chrome", "#D5D7DA", metal=CHROME)],
                       ("Compact toilet", "Rounded, low domed cistern.")),
    "toilet_couleur": ("WC pastel", "Céramique de couleur, abattant assorti.", 70000, w_couleur, [
        R("rose", "#E5C2BD", ceramique=Cr + "rose", abattant=Cr + "rose"), R("bleu", "#A8C7DB", ceramique=Cr + "bleu", abattant=Cr + "bleu"),
        R("sauge_ceramique", "#A8BDA8", ceramique=Cr + "sauge", abattant=Cr + "sauge")], ("Pastel toilet", "Coloured ceramic, matching seat.")),
    "toilet_suspendu": ("WC suspendu", "Fixé au mur, bâti caché, grande plaque de commande.", 80000, w_suspendu, [
        R("blanc_chrome", "#F1EFEA", metal=CHROME), R("blanc_noir", "#1C1C1D", metal=NOIR), R("blanc_laiton", "#D4B278", metal=LAITON)],
                        ("Wall-hung toilet", "Wall-mounted, concealed frame, large flush plate.")),
    "toilet_carre": ("WC design carré", "Lignes droites, réservoir intégré.", 90000, w_carre, [
        R("blanc", "#F1EFEA"), R("blanc_noir", "#1C1C1D", abattant=P + "noir_mat", metal=NOIR), R("beton", "#9C9B95", ceramique=Cr + "beton", abattant=Cr + "beton")],
                     ("Square designer toilet", "Straight lines, built-in cistern.")),
    "toilet_bois": ("WC habillé de bois", "Coffrage en bois qui cache le réservoir, tablette.", 110000, w_bois, [
        R("blanc_chene", "#C69C6D", coffrage=B + "chene", abattant=B + "chene"),
        R("noyer_laiton", "#5B4232", coffrage=B + "noyer_fume", abattant=P + "blanc", metal=LAITON),
        R("teck_noir", "#8E6038", coffrage=B + "teck", abattant=P + "noir_mat", metal=NOIR)],
                    ("Wood-clad toilet", "Wooden boxing hides the cistern, with a shelf.")),
    "toilet_retro": ("WC rétro à chaîne", "Réservoir haut, tuyau et chaîne, abattant en bois.", 120000, w_retro, [
        R("chrome_noyer", "#C9A57A", abattant=B + "noyer_fume", metal=CHROME), R("chene_laiton", "#D4B278", abattant=B + "chene", metal=LAITON),
        R("noir_mat", "#1C1C1D", abattant=P + "noir_mat", metal=NOIR)], ("Retro high-cistern toilet", "High cistern, pipe and chain, wooden seat.")),
    "toilet_noir": ("WC noir mat", "Suspendu, céramique noire, plaque assortie.", 150000, w_noir, [
        R("noir_mat", "#1C1C1D", ceramique=Cr + "noir", abattant=Cr + "noir", metal=NOIR),
        R("noir_laiton", "#D4B278", ceramique=Cr + "noir", abattant=Cr + "noir", metal=LAITON),
        R("noir_chrome", "#C9CBCF", ceramique=Cr + "noir", abattant=Cr + "noir", metal=CHROME)], ("Matte black toilet", "Wall-hung, black ceramic, matching plate.")),
    "toilet_lavant": ("WC lavant", "Abattant chauffant, douchette et séchage, commande latérale.", 250000, w_lavant, [
        R("blanc", "#F1EFEA", metal=CHROME), R("noir_mat", "#1C1C1D", ceramique=Cr + "noir", abattant=Cr + "noir"),
        R("blanc_brillant", "#FFFFFF", abattant=CERAMIC, metal=LAITON)], ("Washlet toilet", "Heated seat, bidet and dryer, side controls.")),
    "toilet_luxe": ("WC marbre et laiton", "Suspendu dans un coffrage de marbre.", 300000, w_luxe, [
        R("marbre_laiton", "#E7E4DE", coffrage=MARBLE, metal=LAITON), R("marbre_chrome", "#D5D7DA", coffrage=MARBLE, metal=CHROME),
        R("marbre_noir_or", "#55565A", coffrage="MEUBLE_ceramique_marbre_gris", metal=LAITON)], ("Marble and brass toilet", "Wall-hung in a marble surround.")),
}

SINKS = {
    "sink_mural": ("Lave-mains mural", "Petite vasque suspendue, robinet au mur.", 15000, s_mural, [
        R("blanc_chrome", "#F1EFEA", robinet=CHROME), R("blanc_noir", "#1C1C1D", robinet=NOIR), R("blanc_laiton", "#D4B278", robinet=LAITON)],
                   ("Wall-mounted basin", "Small wall-hung basin, wall tap.")),
    "sink_colonne": ("Lavabo sur colonne", "Vasque large sur colonne galbée.", 20000, s_colonne, [
        R("blanc_chrome", "#F1EFEA", robinet=CHROME), R("rose", "#E5C2BD", vasque=Cr + "rose", robinet=CHROME),
        R("bleu", "#A8C7DB", vasque=Cr + "bleu", robinet=CHROME)], ("Pedestal basin", "Wide basin on a curved pedestal.")),
    "sink_bois": ("Meuble vasque en bois", "Deux tiroirs, vasque posée ronde.", 60000, s_bois, [
        R("chene_chrome", "#C69C6D", meuble=B + "chene", plan=B + "chene", robinet=CHROME),
        R("noyer_laiton", "#5B4232", meuble=B + "noyer_fume", plan=B + "noyer_fume", robinet=LAITON),
        R("teck_noir", "#8E6038", meuble=B + "teck", plan=B + "teck", robinet=NOIR)], ("Wooden vanity", "Two drawers, round vessel basin.")),
    "sink_suspendu": ("Meuble suspendu laqué", "Tiroirs sans poignée, vasque encastrée, miroir éclairé.", 80000, s_suspendu, [
        R("blanc_brillant", "#FFFFFF", meuble=P + "blanc", plan=CERAMIC, robinet=CHROME),
        R("sauge_ceramique", "#9DB29D", meuble=P + "sauge", plan=CERAMIC, robinet=LAITON),
        R("noir_mat", "#1C1C1D", meuble=P + "noir_mat", plan=CERAMIC, robinet=NOIR)], ("Floating lacquered vanity", "Handleless drawers, inset basin, lit mirror.")),
    "sink_beton": ("Lavabo monolithe", "Un bloc façon béton, vasque creusée.", 90000, s_beton, [
        R("beton", "#9C9B95", meuble=Cr + "beton", vasque=Cr + "beton", robinet=NOIR),
        R("blanc_chrome", "#F1EFEA", meuble=CERAMIC, vasque=CERAMIC, robinet=CHROME),
        R("noir_laiton", "#1C1C1D", meuble=Cr + "noir", vasque=Cr + "noir", robinet=LAITON)], ("Monolith basin", "A concrete-look block with a carved basin.")),
    "sink_retro": ("Console rétro", "Plan en céramique sur pieds chromés, miroir arche.", 100000, s_retro, [
        R("blanc_chrome", "#F1EFEA", robinet=CHROME), R("blanc_laiton", "#D4B278", robinet=LAITON),
        R("noir_chrome", "#1C1C1D", robinet=NOIR)], ("Retro washstand", "Ceramic top on chrome legs, arched mirror.")),
    "sink_rotin": ("Meuble vasque canné", "Portes en cannage, vasque ovale, miroir en rotin.", 110000, s_rotin, [
        R("chene_chrome", "#C69C6D", meuble=B + "chene", plan=B + "chene", robinet=LAITON),
        R("blanc_chene", "#F1EFEA", meuble=P + "blanc", plan=B + "chene", robinet=LAITON),
        R("noyer_laiton", "#5B4232", meuble=B + "noyer_fume", plan=B + "noyer_fume", robinet=NOIR)], ("Cane vanity", "Cane doors, oval basin, rattan mirror.")),
    "sink_noir": ("Meuble vasque noir", "Portes à poignées, vasque rectangulaire posée.", 130000, s_noir, [
        R("noir_mat", "#1C1C1D", meuble=P + "noir_mat", plan=P + "noir_mat", robinet=NOIR),
        R("noir_laiton", "#D4B278", meuble=P + "noir_mat", plan=P + "noir_mat", robinet=LAITON),
        R("noir_chrome", "#C9CBCF", meuble=P + "anthracite", plan=P + "anthracite", robinet=CHROME)], ("Black vanity", "Doors with handles, rectangular vessel basin.")),
    "sink_marbre": ("Console en marbre", "Plan de marbre sur console de laiton, vasque posée.", 220000, s_marbre, [
        R("marbre_laiton", "#E7E4DE", plan=MARBLE, robinet=LAITON), R("marbre_chrome", "#D5D7DA", plan=MARBLE, robinet=CHROME),
        R("marbre_noir_or", "#55565A", plan="MEUBLE_ceramique_marbre_gris", robinet=LAITON)], ("Marble washstand", "Marble top on a brass console, vessel basin.")),
    "sink_luxe": ("Meuble noyer cannelé", "Façade cannelée, plan de marbre, miroir rond rétroéclairé.", 280000, s_luxe, [
        R("noyer_laiton", "#5B4232", meuble=B + "noyer_fume", plan=MARBLE, robinet=LAITON),
        R("chene_chrome", "#C69C6D", meuble=B + "chene", plan=MARBLE, robinet=CHROME),
        R("noir_laiton", "#1C1C1D", meuble=P + "noir_mat", plan="MEUBLE_ceramique_marbre_gris", robinet=LAITON)],
                  ("Fluted walnut vanity", "Fluted front, marble top, backlit round mirror.")),
}

SHOWERS = {
    "shower_rideau": ("Douche à rideau", "Receveur, tringle et rideau.", 30000, d_rideau, [
        R("rideau_blanc", "#F1EFEA", rideau="MEUBLE_tissu_rideau_blanc"), R("rideau_bleu", "#9EBCCC", rideau="MEUBLE_tissu_rideau_rayure"),
        R("rideau_sauge", "#9DB29D", rideau="MEUBLE_tissu_rideau_sauge")], ("Curtain shower", "Tray, rail and curtain.")),
    "shower_basique": ("Douche vitrée", "Receveur, paroi fixe et porte pivotante.", 60000, d_basique, [
        R("blanc_chrome", "#F1EFEA", robinet=CHROME), R("gris_carreau", "#B5B6B8", carreau=P + "carreau_gris", robinet=CHROME),
        R("blanc_noir", "#1C1C1D", robinet=NOIR)], ("Glass shower", "Tray, fixed panel and pivot door.")),
    "shower_cabine": ("Cabine de douche", "Parois à profils, barre et douchette, tablette.", 90000, d_cabine, [
        R("blanc_chrome", "#F1EFEA", robinet=CHROME), R("gris_carreau", "#B5B6B8", carreau=P + "carreau_gris", robinet=CHROME),
        R("blanc_laiton", "#D4B278", robinet=LAITON)], ("Shower cabin", "Framed panels, rail and hand shower, shelf.")),
    "shower_zellige": ("Douche zellige", "Carreaux émaillés colorés du sol au plafond.", 120000, d_zellige, [
        R("zellige_vert", "#3D735F", carreau=Cr + "zellige_vert", robinet=LAITON),
        R("zellige_bleu", "#335585", carreau=Cr + "zellige_bleu", robinet=CHROME),
        R("zellige_rose", "#DB998F", carreau=Cr + "zellige_rose", robinet=LAITON)], ("Zellige shower", "Coloured glazed tiles floor to ceiling.")),
    "shower_italienne": ("Douche à l'italienne", "De plain-pied, caniveau, une seule paroi de verre.", 150000, d_italienne, [
        R("gris_carreau", "#B5B6B8", carreau=P + "carreau_gris", robinet=CHROME), R("beton", "#9C9B95", carreau=Cr + "beton", robinet=NOIR),
        R("blanc_laiton", "#F1EFEA", robinet=LAITON)], ("Walk-in shower", "Level floor, linear drain, a single glass panel.")),
    "shower_bois": ("Douche en bois", "Caillebotis de teck, lames de bois au mur.", 160000, d_bois, [
        R("teck_noir", "#8E6038", bois=B + "teck", robinet=NOIR), R("chene_chrome", "#C69C6D", bois=B + "chene", robinet=CHROME),
        R("noyer_laiton", "#5B4232", bois=B + "noyer_fume", robinet=LAITON)], ("Wooden shower", "Teak duckboard, wooden wall slats.")),
    "shower_verriere": ("Douche verrière", "Parois à petits carreaux et profils noirs.", 180000, d_verriere, [
        R("noir_mat", "#1C1C1D", robinet=NOIR), R("noir_laiton", "#D4B278", robinet=LAITON),
        R("gris_carreau", "#B5B6B8", carreau=P + "carreau_gris", robinet=NOIR)], ("Crittall-style shower", "Small-paned panels with black frames.")),
    "shower_laiton": ("Douche rétro laiton", "Colonne apparente, pommeau arrosoir, croisillons.", 200000, d_laiton, [
        R("laiton_brosse", "#D4B278", robinet=LAITON, carreau=Cr + "zellige_vert"), R("chrome", "#C9CBCF", robinet=CHROME),
        R("cuivre_brosse", "#B8734C", robinet="MEUBLE_metal_cuivre", carreau=Cr + "zellige_rose")], ("Retro brass shower", "Exposed riser, watering-can head, cross handles.")),
    "shower_pluie": ("Douche ciel de pluie", "Grand pommeau au plafond, mur de pierre, niche.", 250000, d_pluie, [
        R("marbre_chrome", "#E7E4DE", carreau=MARBLE, receveur=MARBLE, robinet=CHROME),
        R("marbre_noir_or", "#55565A", carreau="MEUBLE_ceramique_marbre_gris", receveur="MEUBLE_ceramique_marbre_gris", robinet=LAITON),
        R("marbre_laiton", "#D8C7AE", carreau="MEUBLE_ceramique_marbre_beige", receveur="MEUBLE_ceramique_marbre_beige", robinet=LAITON)],
                     ("Rain shower", "Large ceiling head, stone wall, niche.")),
    "shower_hammam": ("Douche hammam", "Cabine carrelée à banquette et bouche de vapeur.", 350000, d_hammam, [
        R("zellige_bleu", "#335585", carreau=Cr + "zellige_bleu", robinet=LAITON),
        R("marbre_laiton", "#E7E4DE", carreau=MARBLE, robinet=LAITON),
        R("zellige_vert", "#3D735F", carreau=Cr + "zellige_vert", robinet=LAITON)], ("Steam shower", "Tiled cabin with a bench and steam outlet.")),
}

BATHS = {
    "bath_encastree": ("Baignoire encastrée", "À tablier, robinetterie au mur.", 40000, b_encastree, [
        R("blanc_chrome", "#F1EFEA", robinet=CHROME), R("blanc_chene", "#C69C6D", tablier=B + "chene", rebord=CERAMIC, robinet=CHROME),
        R("blanc_noir", "#1C1C1D", tablier=P + "noir_mat", rebord=CERAMIC, robinet=NOIR)], ("Built-in bath", "Panelled, wall taps.")),
    "bath_carrelee": ("Baignoire carrelée", "Coffrage en zellige et large rebord.", 120000, b_carrelee, [
        R("zellige_vert", "#3D735F", tablier=Cr + "zellige_vert", robinet=LAITON), R("zellige_bleu", "#335585", tablier=Cr + "zellige_bleu", robinet=CHROME),
        R("zellige_rose", "#DB998F", tablier=Cr + "zellige_rose", robinet=LAITON)], ("Tiled bath", "Zellige surround and a wide ledge.")),
    "bath_moderne": ("Baignoire îlot", "Ovale, posée au milieu de la pièce, robinet sur colonne.", 200000, b_moderne, [
        R("blanc_chrome", "#F1EFEA", robinet=CHROME), R("blanc_noir", "#1C1C1D", robinet=NOIR, dehors=Cr + "noir"),
        R("sauge_ceramique", "#9DB29D", robinet=LAITON, dehors=Cr + "sauge")], ("Freestanding bath", "Oval, stands free, floor-mounted tap.")),
    "bath_pattes": ("Baignoire à pattes", "Rebord roulé et pieds de lion, robinet sur colonne.", 240000, b_pattes, [
        R("pieds_chrome", "#F1EFEA", robinet=CHROME), R("pieds_laiton", "#D4B278", robinet=LAITON, dehors=P + "vert_foret"),
        R("pieds_noirs", "#1C1C1D", robinet=NOIR, dehors=P + "noir_mat")], ("Clawfoot bath", "Rolled rim and claw feet, floor-mounted tap.")),
    "bath_balneo": ("Baignoire balnéo", "Buses de massage, appuie-tête, commande.", 300000, b_balneo, [
        R("blanc_chrome", "#F1EFEA", robinet=CHROME), R("gris_carreau", "#B5B6B8", tablier=P + "anthracite", rebord=CERAMIC, robinet=CHROME),
        R("blanc_chene", "#C69C6D", tablier=B + "chene", rebord=CERAMIC, robinet=CHROME)], ("Whirlpool bath", "Massage jets, headrest, controls.")),
    "bath_bois": ("Baignoire en bois", "Lames de bois cerclées de métal, marchepied.", 350000, b_bois, [
        R("teck_noir", "#8E6038", cuve=B + "teck", robinet=NOIR), R("chene_chrome", "#C69C6D", cuve=B + "chene", robinet=CHROME),
        R("noyer_laiton", "#5B4232", cuve=B + "noyer_fume", robinet=LAITON)], ("Wooden bath", "Metal-hooped wooden staves, step.")),
    "bath_marbre": ("Baignoire en marbre", "Grande cuve dans un bloc de marbre, robinetterie laiton.", 400000, b_marbre, [
        R("marbre_laiton", "#E7E4DE", tablier=MARBLE, robinet=LAITON), R("marbre_chrome", "#D5D7DA", tablier=MARBLE, robinet=CHROME),
        R("marbre_noir_or", "#55565A", tablier="MEUBLE_ceramique_marbre_gris", robinet=LAITON)], ("Marble bath", "Large tub in a marble block, brass taps.")),
    "bath_cuivre": ("Baignoire en cuivre", "Îlot en cuivre aux bouts relevés.", 450000, b_cuivre, [
        R("cuivre_brosse", "#B8734C", dehors="MEUBLE_metal_cuivre", cuve="MEUBLE_metal_cuivre", robinet="MEUBLE_metal_cuivre"),
        R("cuivre_blanc", "#E9D6C5", dehors="MEUBLE_metal_cuivre", cuve=CERAMIC, robinet="MEUBLE_metal_cuivre"),
        R("laiton_brosse", "#D4B278", dehors=LAITON, cuve=CERAMIC, robinet=LAITON)], ("Copper bath", "Copper freestanding tub with raised ends.")),
}

# Deux baignoires de plus pour arriver à dix : la noire et la rose (même îlot, autres matières).
BATHS["bath_noire"] = ("Baignoire noire mate", "Îlot ovale noir, robinet sur colonne.", 260000, b_moderne, [
    R("noir_mat", "#1C1C1D", cuve=Cr + "noir", robinet=NOIR), R("noir_laiton", "#D4B278", cuve=Cr + "noir", robinet=LAITON),
    R("noir_chrome", "#C9CBCF", cuve=Cr + "noir", robinet=CHROME)], ("Matte black bath", "Black oval freestanding tub, floor-mounted tap."))
BATHS["bath_pastel"] = ("Baignoire pastel à pattes", "Pieds de lion, émail de couleur.", 220000, b_pattes, [
    R("rose", "#E5C2BD", dehors=Cr + "rose", robinet=LAITON), R("bleu", "#A8C7DB", dehors=Cr + "bleu", robinet=CHROME),
    R("sauge_ceramique", "#A8BDA8", dehors=Cr + "sauge", robinet=LAITON)], ("Pastel clawfoot bath", "Claw feet, coloured enamel."))


def resolve(roles):
    m = {"ceramique": CERAMIC, "abattant": CERAMIC, "metal": CHROME, "coffrage": P + "blanc", "vasque": CERAMIC,
         "meuble": P + "blanc", "plan": CERAMIC, "robinet": CHROME, "receveur": CERAMIC, "carreau": P + "carreau",
         "rideau": "MEUBLE_tissu_rideau_blanc", "bois": B + "teck", "cuve": CERAMIC, "tablier": CERAMIC, "dehors": None, "rebord": None}
    m.update(roles)
    return m


def catalog():
    out = {}
    families = ((TOILETS, 1, [("seat", "0.46"), ("seat_z", "0.16"), ("back", "-0.12"), ("actions", "use_toilet")], "toilet"),
                (SINKS, 1, [("stand", "0.18"), ("actions", "wash_hands brush_teeth")], "sink"),
                (SHOWERS, 1, [("actions", "shower")], "shower"),
                (BATHS, 2, [("bed", "0.3"), ("actions", "bath")], "bath"))
    for table, w, attrs, size in families:
        for fid, (name, desc, price, fn, variants, en) in table.items():
            out[fid] = {"name": name, "description": desc, "price": price, "w": w, "d": 1, "category": "bathroom",
                        "attrs": list(attrs), "color": "#F8F6F2", "variants": variants, "build": fn, "resolve": resolve,
                        "en": en, "style": fid, "size": size}
    return out
