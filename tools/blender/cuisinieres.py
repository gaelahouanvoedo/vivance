"""Gamme de cuisinières à gaz de Vivance (une case), chacune en plusieurs coloris.

Format commun des gammes (tools/blender/gammes.py). Toutes au gaz (on cuisine pendant une coupure de courant, comme la
cuisinière d'origine). Cotes imposées par le jeu (LiveMode kPot / kStir) : les deux feux de devant sont à x = ±0,17 m,
y = 0,02 m (Blender), et la marmite se pose sur les grilles à 0,92 m (dessus des grilles : GRATE). Le dos touche le mur
(y = 0,495). Repère : X largeur, -Y = devant, Z en haut, sol à 0, en mètres.
"""
import lits

BACK = 0.495
HOB = 0.885          # dessus de la table de cuisson
GRATE = 0.918        # dessus des grilles : la marmite du jeu est posée à 0,92 m
FRONT_Y, BACK_Y = 0.02, 0.27   # rangées de feux (celle de devant : imposée par le jeu)
FX = 0.17            # feux de devant à ±FX
OVEN_GLASS = "MEUBLE_peint_piano"   # vitre de four : laque noire brillante
IRON = "MEUBLE_metal_fonte"

MATERIALS = {
    "MEUBLE_peint_email_blanc": ((0.95, 0.94, 0.92), None, 1.0),
    "MEUBLE_peint_email_noir": ((0.03, 0.03, 0.035), None, 1.0),
    "MEUBLE_peint_bordeaux": ((0.42, 0.08, 0.12), None, 1.0),
    "MEUBLE_peint_bakelite_creme": ((0.9, 0.85, 0.72), None, 1.0),
}

FINISHES = {
    "vert_foret": ("Vert forêt", "Forest green"), "bleu_nuit": ("Bleu nuit", "Midnight blue"),
    "bordeaux": ("Bordeaux", "Burgundy"), "creme_laiton": ("Crème et laiton", "Cream and brass"),
    "bleu_laiton": ("Bleu nuit et laiton", "Midnight blue and brass"), "vert_laiton": ("Vert forêt et laiton", "Forest green and brass"),
    "noir_laiton": ("Noir et laiton", "Black and brass"), "blanc_laque": ("Laque blanche", "White lacquer"),
}


# ----------------------------------------------------------------------------------------------- briques
def burner(p, x, y, r, M, wok=False):
    """Brûleur à gaz : cuvette émaillée, couronne en aluminium, chapeau (fonte ou laiton) ; wok = double couronne."""
    p.cylinder(x, y, HOB, HOB + 0.004, r + 0.018, r + 0.014, "MEUBLE_metal_gris", 28)
    p.cylinder(x, y, HOB + 0.004, HOB + 0.018, r, r * 0.95, "MEUBLE_metal_inox", 28)
    if wok:
        p.cylinder(x, y, HOB + 0.018, HOB + 0.024, r * 0.7, r * 0.66, M["chapeau"], 24)
        p.cylinder(x, y, HOB + 0.024, HOB + 0.032, r * 0.42, r * 0.38, "MEUBLE_metal_inox", 20)
        p.cylinder(x, y, HOB + 0.032, HOB + 0.036, r * 0.36, r * 0.3, M["chapeau"], 20)
    else:
        p.cylinder(x, y, HOB + 0.018, HOB + 0.025, r * 0.9, r * 0.8, M["chapeau"], 24)


def grate(p, x, y, sx, sy, r, legs=True):
    """Grille en fonte d'un feu (cadre sx × sy centré en x, y) : cadre, doigts vers le feu, pieds aux coins."""
    t, z1 = 0.011, GRATE
    z0 = z1 - 0.012
    x0, x1, y0, y1 = x - sx / 2, x + sx / 2, y - sy / 2, y + sy / 2
    p.box(x0, y0, z0, x1, y0 + t, z1, IRON, 0.003)
    p.box(x0, y1 - t, z0, x1, y1, z1, IRON, 0.003)
    p.box(x0, y0, z0, x0 + t, y1, z1, IRON, 0.003)
    p.box(x1 - t, y0, z0, x1, y1, z1, IRON, 0.003)
    a = r * 0.45
    p.box(x0 + t, y - 0.005, z0 + 0.002, x - a, y + 0.005, z1, IRON, 0.003)
    p.box(x + a, y - 0.005, z0 + 0.002, x1 - t, y + 0.005, z1, IRON, 0.003)
    p.box(x - 0.005, y0 + t, z0 + 0.002, x + 0.005, y - a, z1, IRON, 0.003)
    p.box(x - 0.005, y + a, z0 + 0.002, x + 0.005, y1 - t, z1, IRON, 0.003)
    if legs:
        for cx in (x0 + t / 2, x1 - t / 2):
            for cy in (y0 + t / 2, y1 - t / 2):
                p.cylinder(cx, cy, HOB, z0 + 0.002, 0.007, 0.007, IRON, 8)


def hob(p, M, xs, r=0.042, cell=(0.3, 0.25), wok=None, extra=None):
    """Feux aux colonnes xs (rangées FRONT_Y et BACK_Y), grilles jointives ; wok = x d'un feu wok seul au milieu."""
    for x in xs:
        for y in (FRONT_Y, BACK_Y):
            burner(p, x, y, r, M)
            grate(p, x, y, cell[0], cell[1], r)
    if wok is not None:
        yc = (FRONT_Y + BACK_Y) / 2
        burner(p, wok, yc, r * 1.35, M, wok=True)
        grate(p, wok, yc, 0.18, 0.5, r * 1.35)


def knob(p, x, y, z, r, M, top=False):
    """Bouton de commande en façade (axe -Y) ou sur le dessus (top) : collerette, bouton, repère."""
    if top:
        p.cylinder(x, y, HOB, HOB + 0.003, r * 1.3, r * 1.3, M["poignee"], 20)
        p.cylinder(x, y, HOB + 0.003, HOB + 0.024, r, r * 0.92, M["bouton"], 20)
        p.box(x - 0.002, y - r * 0.85, HOB + 0.024, x + 0.002, y - r * 0.2, HOB + 0.026, "MEUBLE_peint_blanc", 0.0)
        return
    p.bar((x, y + 0.002, z), (x, y - 0.004, z), r * 1.3, M["poignee"], 20)
    p.bar((x, y - 0.004, z), (x, y - 0.026, z), r, M["bouton"], 20)
    p.box(x - 0.002, y - 0.028, z + r * 0.2, x + 0.002, y - 0.025, z + r * 0.85, "MEUBLE_peint_blanc", 0.0)


def carcass(p, M, W, D=0.6, plinth=0.08, round_=0.006, top=True, panel=0.12):
    """Caisse : corps, socle en retrait, table de cuisson (dessus) et bandeau de commande ; renvoie le devant (y)."""
    y0 = BACK - D
    p.box(-W / 2, y0, plinth, W / 2, BACK, HOB - 0.015, M["caisse"], round_)
    if plinth > 0.0:
        p.box(-W / 2 + 0.02, y0 + 0.04, 0.0, W / 2 - 0.02, BACK - 0.02, plinth, "CITY_dark", 0.004)
    if top:
        p.box(-W / 2, y0, HOB - 0.015, W / 2, BACK, HOB, M["dessus"], 0.005)
    if panel:
        p.box(-W / 2 + 0.004, y0 - 0.006, HOB - 0.015 - panel, W / 2 - 0.004, y0 + 0.01, HOB - 0.017, M["bandeau"], 0.004)
    return y0


def oven(p, M, y0, x0, x1, z0, z1, handle="barre", window=True, frame=0.055):
    """Porte de four (fixe) : panneau, hublot, poignée barre (ou tube, ou gorge)."""
    p.box(x0, y0 - 0.025, z0, x1, y0, z1, M["porte"], 0.008)
    if window:
        p.box(x0 + frame, y0 - 0.028, z0 + frame, x1 - frame, y0 - 0.02, z1 - frame - 0.04, OVEN_GLASS, 0.006)
    zh = z1 - 0.035
    if handle == "barre":
        p.handle((x0 + x1) / 2, y0 - 0.025, zh, (x1 - x0) - 0.12, False, M["poignee"])
    elif handle == "tube":
        a, b = x0 + 0.05, x1 - 0.05
        p.bar((a, y0 - 0.07, zh), (b, y0 - 0.07, zh), 0.013, M["poignee"])
        for x in (a + 0.015, b - 0.015):
            p.bar((x, y0 - 0.07, zh), (x, y0 - 0.02, zh), 0.009, M["poignee"])
    elif handle == "gorge":
        p.box(x0 + 0.03, y0 - 0.028, z1 - 0.03, x1 - 0.03, y0 - 0.02, z1 - 0.012, "CITY_dark", 0.003)


def drawer(p, M, y0, x0, x1, z0, z1):
    p.box(x0, y0 - 0.02, z0, x1, y0, z1, M["porte"], 0.006)
    p.handle((x0 + x1) / 2, y0 - 0.02, (z0 + z1) / 2 + 0.01, min(0.3, (x1 - x0) * 0.5), False, M["poignee"])


def knob_row(p, M, y0, xs, z, r=0.019):
    for x in xs:
        knob(p, x, y0, z, r, M)


def splash(p, M, W, h, mat=None, t=0.03):
    p.box(-W / 2, BACK - t, HOB - 0.002, W / 2, BACK, HOB + h, mat or M["caisse"], 0.006)


# ----------------------------------------------------------------------------------------------- modèles
def c_compacte(p, M):
    # Compacte 56 cm émaillée : quatre feux, couvercle de verre relevé, petit four et tiroir.
    W = 0.56
    y0 = carcass(p, M, W, panel=0.1)
    hob(p, M, (-0.135, 0.135), r=0.038, cell=(0.26, 0.25))
    p.box(-W / 2 + 0.01, BACK - 0.03, HOB, W / 2 - 0.01, BACK - 0.012, HOB + 0.5, "VEHICULE_vitre_douche", 0.01)  # couvercle relevé
    p.box(-W / 2 + 0.01, BACK - 0.04, HOB, W / 2 - 0.01, BACK - 0.012, HOB + 0.02, M["poignee"], 0.004)
    knob_row(p, M, y0, (-0.2, -0.12, -0.04, 0.04, 0.12), HOB - 0.065)
    oven(p, M, y0, -W / 2 + 0.01, W / 2 - 0.01, 0.24, HOB - 0.13)
    drawer(p, M, y0, -W / 2 + 0.01, W / 2 - 0.01, 0.09, 0.22)


def c_classique(p, M):
    # Classique 60 cm : quatre feux sur grilles en fonte, grand four vitré, tiroir de rangement.
    W = 0.6
    y0 = carcass(p, M, W)
    hob(p, M, (-FX, FX))
    knob_row(p, M, y0, (-0.24, -0.16, -0.08, 0.0, 0.08), HOB - 0.075)
    p.box(0.14, y0 - 0.008, HOB - 0.1, 0.26, y0 - 0.002, HOB - 0.05, "CITY_screen", 0.004)   # minuteur
    oven(p, M, y0, -W / 2 + 0.008, W / 2 - 0.008, 0.25, HOB - 0.14)
    drawer(p, M, y0, -W / 2 + 0.008, W / 2 - 0.008, 0.09, 0.23)


def c_inox(p, M):
    # Inox 60 cm : façade brossée, porte de four tout en verre noir, petit dosseret à horloge.
    W = 0.6
    y0 = carcass(p, M, W)
    hob(p, M, (-FX, FX))
    splash(p, M, W, 0.09)
    p.box(-0.06, BACK - 0.033, HOB + 0.025, 0.06, BACK - 0.029, HOB + 0.065, "CITY_screen", 0.003)
    knob_row(p, M, y0, (-0.24, -0.17, -0.1, 0.1, 0.17, 0.24), HOB - 0.075)
    p.box(-0.06, y0 - 0.008, HOB - 0.1, 0.06, y0 - 0.002, HOB - 0.05, "CITY_screen", 0.004)
    p.box(-W / 2 + 0.008, y0 - 0.025, 0.25, W / 2 - 0.008, y0, HOB - 0.14, OVEN_GLASS, 0.008)   # porte en verre
    p.handle(0.0, y0 - 0.025, HOB - 0.175, 0.48, False, M["poignee"])
    drawer(p, M, y0, -W / 2 + 0.008, W / 2 - 0.008, 0.09, 0.23)


def c_vitro(p, M):
    # Gaz sous verre : table en verre noir affleurante, boutons sur le dessus, four et tiroirs dans un meuble de cuisine.
    W = 0.6
    y0 = carcass(p, M, W, plinth=0.1, top=False, panel=0)
    p.box(-W / 2, y0, HOB - 0.015, W / 2, BACK, HOB - 0.008, M["caisse"], 0.003)
    p.box(-W / 2 + 0.01, y0 + 0.005, HOB - 0.008, W / 2 - 0.01, BACK - 0.01, HOB, OVEN_GLASS, 0.004)   # verre
    for x in (-FX, FX):
        for y in (FRONT_Y, BACK_Y):
            burner(p, x, y, 0.04, M)
            grate(p, x, y, 0.2, 0.2, 0.04, legs=True)
    for x in (-0.04, -0.013, 0.013, 0.04):
        knob(p, x, y0 + 0.06, 0.0, 0.014, M, top=True)
    p.box(-W / 2 + 0.006, y0 - 0.02, HOB - 0.16, W / 2 - 0.006, y0, HOB - 0.02, M["porte"], 0.004)   # bandeau du four
    p.box(-0.08, y0 - 0.023, HOB - 0.11, 0.08, y0 - 0.019, HOB - 0.07, "CITY_screen", 0.003)
    p.box(-W / 2 + 0.006, y0 - 0.022, 0.4, W / 2 - 0.006, y0, HOB - 0.165, OVEN_GLASS, 0.006)   # four encastré
    p.box(-0.22, y0 - 0.03, HOB - 0.2, 0.22, y0 - 0.022, HOB - 0.185, M["poignee"], 0.004)
    drawer(p, M, y0, -W / 2 + 0.006, W / 2 - 0.006, 0.105, 0.39)


def c_double(p, M):
    # Double four 60 cm : un petit four-gril en haut, le grand four dessous, émail coloré.
    W = 0.6
    y0 = carcass(p, M, W, panel=0.08)
    hob(p, M, (-FX, FX))
    splash(p, M, W, 0.06)
    knob_row(p, M, y0, (-0.24, -0.17, -0.1, 0.1, 0.17, 0.24), HOB - 0.055, 0.017)
    oven(p, M, y0, -W / 2 + 0.008, W / 2 - 0.008, HOB - 0.32, HOB - 0.1, frame=0.05)
    oven(p, M, y0, -W / 2 + 0.008, W / 2 - 0.008, 0.1, HOB - 0.335)


def c_retro(p, M):
    # Rétro années 50 (70 cm) : angles arrondis, pieds chromés, dosseret à horloge, joncs et poignée chromés.
    W = 0.7
    y0 = carcass(p, M, W, plinth=0.1, round_=0.03, panel=0.11)
    for x in (-W / 2 + 0.05, W / 2 - 0.05):
        for y in (y0 + 0.05, BACK - 0.05):
            p.cylinder(x, y, 0.0, 0.1, 0.022, 0.016, M["poignee"], 16)
    hob(p, M, (-FX, FX), cell=(0.3, 0.25))
    p.box(-W / 2, BACK - 0.06, HOB - 0.005, W / 2, BACK, HOB + 0.28, M["caisse"], 0.03)   # dosseret
    p.bar((0.0, BACK - 0.058, HOB + 0.16), (0.0, BACK - 0.068, HOB + 0.16), 0.065, M["poignee"], 32)   # horloge
    p.bar((0.0, BACK - 0.068, HOB + 0.16), (0.0, BACK - 0.07, HOB + 0.16), 0.056, "MEUBLE_peint_blanc", 32)
    p.box(-0.002, BACK - 0.073, HOB + 0.16, 0.002, BACK - 0.07, HOB + 0.2, "CITY_dark", 0.0)
    p.box(-0.002, BACK - 0.073, HOB + 0.158, 0.03, BACK - 0.07, HOB + 0.162, "CITY_dark", 0.0)
    p.box(-W / 2, BACK - 0.07, HOB + 0.27, W / 2, BACK - 0.05, HOB + 0.285, M["poignee"], 0.006)   # jonc
    knob_row(p, M, y0, (-0.27, -0.19, -0.11, 0.11, 0.19, 0.27), HOB - 0.07, 0.022)
    oven(p, M, y0, -W / 2 + 0.02, W / 2 - 0.02, 0.27, HOB - 0.14, handle="tube", frame=0.08)
    drawer(p, M, y0, -W / 2 + 0.02, W / 2 - 0.02, 0.11, 0.25)
    p.box(-W / 2, y0 - 0.008, HOB - 0.13, W / 2, y0 + 0.002, HOB - 0.122, M["poignee"], 0.003)   # jonc chromé


def c_design(p, M):
    # Design mat : façade sans poignée, boutons sur le dessus, four tout verre, haut dosseret de verre noir.
    W = 0.6
    y0 = carcass(p, M, W, plinth=0.1, panel=0)
    hob(p, M, (-FX, FX), cell=(0.3, 0.25))
    for x in (-0.24, -0.08, 0.08, 0.24):
        knob(p, x, y0 + 0.045, 0.0, 0.016, M, top=True)
    p.box(-W / 2 + 0.006, y0 - 0.022, 0.12, W / 2 - 0.006, y0, HOB - 0.02, OVEN_GLASS, 0.006)
    p.box(-0.1, y0 - 0.024, HOB - 0.1, 0.1, y0 - 0.021, HOB - 0.06, "CITY_screen", 0.003)
    p.box(-W / 2 + 0.036, y0 - 0.025, HOB - 0.05, W / 2 - 0.036, y0 - 0.018, HOB - 0.032, "CITY_dark", 0.003)   # gorge
    splash(p, M, W, 0.5, OVEN_GLASS, 0.012)   # dosseret de verre noir
    p.box(-W / 2, BACK - 0.014, HOB + 0.5, W / 2, BACK, HOB + 0.512, M["caisse"], 0.003)


def c_pro(p, M):
    # Professionnelle 90 cm inox : plancha, quatre feux et un wok sur grilles continues, deux fours, poignées tubes.
    W = 0.9
    y0 = carcass(p, M, W, plinth=0.12, panel=0.13)
    hob(p, M, (-FX, FX), cell=(0.34, 0.25), wok=0.355)
    p.box(-0.44, -0.08, HOB, -0.27, 0.4, HOB + 0.015, "MEUBLE_metal_inox_brosse", 0.004)   # plancha
    p.box(-0.43, -0.07, HOB + 0.015, -0.28, 0.39, HOB + 0.022, IRON, 0.003)
    splash(p, M, W, 0.12)
    p.box(-W / 2, BACK - 0.14, HOB + 0.12, W / 2, BACK, HOB + 0.135, M["caisse"], 0.004)   # étagère chauffe-plats
    knob_row(p, M, y0, (-0.39, -0.3, -0.12, -0.04, 0.04, 0.12, 0.3, 0.39), HOB - 0.08, 0.021)
    oven(p, M, y0, -W / 2 + 0.008, 0.15, 0.14, HOB - 0.15, handle="tube")
    oven(p, M, y0, 0.16, W / 2 - 0.008, 0.14, HOB - 0.15, handle="tube")


def c_piano(p, M):
    # Piano de cuisson 90 cm : émail profond et laiton, coup de feu, quatre feux, wok, deux fours, barre de laiton.
    W = 0.9
    y0 = carcass(p, M, W, plinth=0.12, panel=0.14)
    hob(p, M, (-FX, FX), cell=(0.34, 0.25), wok=0.355)
    yc = (FRONT_Y + BACK_Y) / 2
    p.cylinder(-0.355, yc, HOB, HOB + 0.02, 0.085, 0.085, IRON, 40)   # coup de feu
    for r in (0.06, 0.035):
        p.cylinder(-0.355, yc, HOB + 0.02, HOB + 0.024, r, r, "MEUBLE_metal_gris", 32)
    p.box(-W / 2, y0 - 0.004, HOB - 0.016, W / 2, y0 + 0.004, HOB - 0.008, M["poignee"], 0.003)   # jonc de laiton
    knob_row(p, M, y0, (-0.39, -0.3, -0.12, -0.04, 0.04, 0.12, 0.3, 0.39), HOB - 0.08, 0.022)
    p.bar((-W / 2 + 0.02, y0 - 0.08, HOB - 0.175), (W / 2 - 0.02, y0 - 0.08, HOB - 0.175), 0.012, M["poignee"])   # barre
    for x in (-W / 2 + 0.03, 0.0, W / 2 - 0.03):
        p.bar((x, y0 - 0.08, HOB - 0.175), (x, y0, HOB - 0.175), 0.009, M["poignee"])
    oven(p, M, y0, -W / 2 + 0.008, 0.15, 0.14, HOB - 0.2, handle="tube", frame=0.07)
    oven(p, M, y0, 0.16, W / 2 - 0.008, 0.14, HOB - 0.2, handle="tube", frame=0.07)
    splash(p, M, W, 0.05, M["poignee"], 0.01)


def c_fonte(p, M):
    # Fourneau en fonte émaillée (98 cm) : deux feux devant, deux couvercles bombés chromés derrière, quatre portes de
    # four à charnières, barre de laiton chromée.
    W = 0.98
    y0 = carcass(p, M, W, plinth=0.06, round_=0.02, panel=0)
    for x in (-FX, FX):
        burner(p, x, FRONT_Y, 0.045, M)
        grate(p, x, FRONT_Y, 0.3, 0.22, 0.045)
        p.cylinder(x, BACK_Y + 0.02, HOB, HOB + 0.012, 0.16, 0.16, M["poignee"], 40)   # couvercle bombé
        p.sphere(x, BACK_Y + 0.02, HOB + 0.012, 0.155, M["poignee"], 0.28, 32)
        p.box(x - 0.06, BACK_Y - 0.15, HOB + 0.02, x + 0.06, BACK_Y - 0.13, HOB + 0.04, "MEUBLE_peint_noir_mat", 0.008)
    p.box(-W / 2, BACK - 0.05, HOB - 0.005, W / 2, BACK, HOB + 0.14, M["caisse"], 0.02)   # dosseret
    for i, (x0, x1) in enumerate(((-W / 2 + 0.03, -0.01), (0.01, W / 2 - 0.03))):
        for z0, z1 in ((0.1, 0.4), (0.44, HOB - 0.05)):
            p.box(x0, y0 - 0.03, z0, x1, y0, z1, M["porte"], 0.02)
            p.box(x0 + 0.03, y0 - 0.034, z0 + 0.03, x1 - 0.03, y0 - 0.029, z1 - 0.03, M["porte"], 0.012)
            hx = x1 - 0.06 if i == 0 else x0 + 0.06
            p.box(hx - 0.012, y0 - 0.06, (z0 + z1) / 2 - 0.05, hx + 0.012, y0 - 0.03, (z0 + z1) / 2 + 0.05, M["poignee"], 0.008)
            for z in (z0 + 0.05, z1 - 0.05):   # charnières
                hz = x0 + 0.01 if i == 0 else x1 - 0.01
                p.cylinder(hz, y0 - 0.03, z - 0.03, z + 0.03, 0.01, 0.01, M["poignee"], 12)
    p.bar((-W / 2 + 0.02, y0 - 0.08, HOB - 0.03), (W / 2 - 0.02, y0 - 0.08, HOB - 0.03), 0.013, M["poignee"])   # barre
    for x in (-W / 2 + 0.03, W / 2 - 0.03):
        p.bar((x, y0 - 0.08, HOB - 0.03), (x, y0, HOB - 0.03), 0.01, M["poignee"])


# ----------------------------------------------------------------------------------------------- la gamme
V = lits.V
P = "MEUBLE_peint_"
INOX = "MEUBLE_metal_inox_brosse"
CHROME = "MEUBLE_metal_chrome"
LAITON = "MEUBLE_metal_laiton"


def C(vid, swatch, caisse, dessus=None, poignee="MEUBLE_metal_inox", bouton=None, chapeau=IRON, porte=None, bandeau=None):
    return V(vid, swatch, caisse=caisse, dessus=dessus or caisse, poignee=poignee, bouton=bouton or "MEUBLE_peint_noir_mat",
             chapeau=chapeau, porte=porte or caisse, bandeau=bandeau or caisse)


STOVES = {
    "stove_compacte": ("Cuisinière compacte", "56 cm émaillés : quatre feux, couvercle en verre et petit four.", 35000, c_compacte, [
        C("blanc", "#F1EFEA", P + "email_blanc"), C("creme", "#F0E3C2", P + "creme_retro"),
        C("anthracite", "#333537", P + "anthracite", bouton=P + "email_blanc")],
                       ("Compact cooker", "56 cm of enamel: four burners, glass lid and a small oven.")),
    "stove_classique": ("Cuisinière classique", "Quatre feux sur grilles en fonte, grand four vitré, tiroir.", 60000, c_classique, [
        C("blanc", "#F1EFEA", P + "email_blanc", dessus=P + "email_noir"), C("inox", "#ADB0B5", INOX, dessus=P + "email_noir"),
        C("noir_mat", "#1C1C1D", P + "noir_mat", dessus=P + "email_noir", bouton=INOX)],
                        ("Classic cooker", "Four burners on cast-iron grates, large glazed oven, drawer.")),
    "stove_inox": ("Cuisinière inox", "Façade brossée, porte de four en verre noir, dosseret à horloge.", 95000, c_inox, [
        C("inox", "#ADB0B5", INOX, bouton=INOX), C("noir_mat_inox", "#1C1C1D", P + "noir_mat", dessus=INOX, bouton=INOX),
        C("blanc", "#F1EFEA", P + "email_blanc", dessus=INOX, bouton=INOX)],
                   ("Stainless cooker", "Brushed front, black glass oven door, clock splashback.")),
    "stove_vitro": ("Cuisinière gaz sous verre", "Table de verre noir, boutons sur le dessus, four encastré dans le meuble.", 140000,
                    c_vitro, [
        V("blanc_laque", "#EEEDE9", caisse=P + "blanc", porte=P + "blanc", poignee=INOX, bouton=INOX, chapeau=IRON, dessus=P + "blanc",
          bandeau=P + "blanc"),
        V("chene", "#C69C6D", caisse="MEUBLE_bois_chene", porte="MEUBLE_bois_chene", poignee="MEUBLE_metal_noir", bouton=INOX,
          chapeau=IRON, dessus="MEUBLE_bois_chene", bandeau="MEUBLE_bois_chene"),
        V("anthracite", "#333537", caisse=P + "anthracite", porte=P + "anthracite", poignee=INOX, bouton=INOX, chapeau=IRON,
          dessus=P + "anthracite", bandeau=P + "anthracite")],
                    ("Gas-on-glass cooker", "Black glass top, knobs on top, oven built into the cabinet.")),
    "stove_double": ("Cuisinière double four", "Un four-gril en haut, le grand four dessous, émail coloré.", 150000, c_double, [
        C("anthracite", "#333537", P + "anthracite", dessus=P + "email_noir", bouton=INOX),
        C("creme", "#F0E3C2", P + "creme_retro", dessus=P + "email_noir", poignee=CHROME, bouton=P + "bakelite_creme"),
        C("bleu_nuit", "#24324F", P + "bleu_nuit", dessus=P + "email_noir", poignee=CHROME, bouton=INOX)],
                     ("Double-oven cooker", "A grill oven on top, the main oven below, coloured enamel.")),
    "stove_retro": ("Cuisinière rétro", "Angles arrondis, pieds chromés et horloge des années 50.", 180000, c_retro, [
        C("creme", "#F0E3C2", P + "creme_retro", dessus=P + "email_noir", poignee=CHROME, bouton=P + "bakelite_creme"),
        C("menthe", "#A8D6C2", P + "menthe", dessus=P + "email_noir", poignee=CHROME, bouton=P + "bakelite_creme"),
        C("rouge", "#BC2929", P + "rouge_retro", dessus=P + "email_noir", poignee=CHROME, bouton=P + "bakelite_creme")],
                    ("Retro cooker", "Rounded corners, chrome feet and a 1950s clock.")),
    "stove_design": ("Cuisinière design", "Façade sans poignée, four tout verre, dosseret de verre noir.", 260000, c_design, [
        C("noir_mat", "#1C1C1D", P + "noir_mat", dessus=P + "email_noir", poignee=P + "noir_mat", bouton=INOX),
        C("blanc", "#F1EFEA", P + "email_blanc", dessus=P + "email_noir", poignee=P + "email_blanc", bouton=INOX),
        C("inox", "#ADB0B5", INOX, dessus=P + "email_noir", poignee=INOX, bouton=P + "noir_mat")],
                     ("Designer cooker", "Handleless front, all-glass oven, black glass splashback.")),
    "stove_pro": ("Cuisinière professionnelle", "90 cm inox : plancha, quatre feux, wok, deux fours.", 380000, c_pro, [
        C("inox", "#ADB0B5", INOX, bouton=P + "noir_mat"),
        C("noir_mat_inox", "#1C1C1D", P + "noir_mat", dessus=INOX, poignee=INOX, bouton=INOX),
        C("blanc", "#F1EFEA", P + "email_blanc", dessus=INOX, poignee=INOX, bouton=INOX)],
                  ("Professional range", "90 cm stainless: griddle, four burners, wok, two ovens.")),
    "stove_piano": ("Piano de cuisson", "Émail profond et laiton : coup de feu, quatre feux, wok, deux fours.", 450000, c_piano, [
        C("bleu_laiton", "#24324F", P + "bleu_nuit", dessus=P + "email_noir", poignee=LAITON, bouton=LAITON, chapeau=LAITON),
        C("vert_laiton", "#2F4A39", P + "vert_foret", dessus=P + "email_noir", poignee=LAITON, bouton=LAITON, chapeau=LAITON),
        C("creme_laiton", "#F0E3C2", P + "creme_retro", dessus=P + "email_noir", poignee=LAITON, bouton=LAITON, chapeau=LAITON),
        C("noir_laiton", "#1C1C1D", P + "email_noir", poignee=LAITON, bouton=LAITON, chapeau=LAITON)],
                    ("Range cooker", "Deep enamel and brass: solid plate, four burners, wok, two ovens.")),
    "stove_fonte": ("Fourneau en fonte émaillée", "Quatre portes de four, couvercles bombés chromés, une pièce pour la vie.",
                    550000, c_fonte, [
        C("creme", "#F0E3C2", P + "creme_retro", dessus=P + "email_noir", poignee=CHROME),
        C("bordeaux", "#6B1420", P + "bordeaux", dessus=P + "email_noir", poignee=CHROME),
        C("vert_foret", "#2F4A39", P + "vert_foret", dessus=P + "email_noir", poignee=CHROME),
        C("bleu_nuit", "#24324F", P + "bleu_nuit", dessus=P + "email_noir", poignee=CHROME)],
                    ("Cast-iron range", "Four oven doors, chrome domed lids, built to last a lifetime.")),
}


def resolve(roles):
    m = {"caisse": P + "email_blanc", "dessus": P + "email_noir", "poignee": "MEUBLE_metal_inox", "bouton": P + "noir_mat",
         "chapeau": IRON, "porte": P + "email_blanc", "bandeau": P + "email_blanc"}
    m.update(roles)
    return m


def catalog():
    out = {}
    for fid, (name, desc, price, fn, variants, en) in STOVES.items():
        out[fid] = {"name": name, "description": desc + " Au gaz : on cuisine même pendant une coupure.", "price": price,
                    "w": 1, "d": 1, "category": "kitchen", "attrs": [("stand", "0.24"), ("actions", "cook")], "color": "#F8F6F2",
                    "variants": variants, "build": fn, "resolve": resolve,
                    "en": (en[0], en[1] + " Gas: you can cook even during a power cut."), "style": fid, "size": "stove"}
    return out
