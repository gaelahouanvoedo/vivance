"""Gamme de tables de Vivance : tables à manger (table_*) et tables basses de salon (coffee_*), en plusieurs coloris.

Format commun des gammes (tools/blender/gammes.py). Tables à manger : dessus du plateau à 0,76 m (le jeu pose
l'assiette à 0,775 m : LiveMode::mealPlace), plateau un peu plus petit que ses cases pour que les chaises collées
(« adjacent ») glissent dessous. Meubles centrés sur leur emprise. Repère : X largeur, -Y = devant, Z en haut, sol à 0.
"""
import math

import lits

TOP = 0.76           # dessus des tables à manger
GLASS = "VEHICULE_vitre_douche"
MARBLE = "MEUBLE_ceramique_marbre"

MATERIALS = {
    "MEUBLE_ceramique_marbre_gris": ((1.0, 1.0, 1.0), "vivance_marbre.jpg", 1.2, (0.32, 0.32, 0.34)),
    "MEUBLE_ceramique_marbre_vert": ((1.0, 1.0, 1.0), "vivance_marbre.jpg", 1.2, (0.42, 0.56, 0.48)),
    "MEUBLE_ceramique_marbre_beige": ((1.0, 1.0, 1.0), "vivance_marbre.jpg", 1.2, (0.9, 0.81, 0.68)),
    "MEUBLE_peint_stratifie_blanc": ((0.94, 0.93, 0.9), None, 1.0),
}

FINISHES = {
    "marbre_fonte": ("Marbre et fonte", "Marble and cast iron"),
    "marbre_gris_fonte": ("Marbre gris et fonte", "Grey marble and cast iron"),
    "pierre_blanche": ("Marbre blanc", "White marble"), "pierre_grise": ("Marbre gris", "Grey marble"),
    "pierre_verte": ("Marbre vert", "Green marble"), "pierre_beige": ("Marbre beige", "Beige marble"),
    "blanc_chrome": ("Blanc et chrome", "White and chrome"), "sauge_chrome": ("Sauge et chrome", "Sage and chrome"),
    "chene_noir_pied": ("Chêne et métal noir", "Oak and black metal"),
    "verre_chrome": ("Verre et chrome", "Glass and chrome"), "verre_noir": ("Verre et métal noir", "Glass and black metal"),
    "verre_laiton": ("Verre et laiton", "Glass and brass"),
    "laque_noire": ("Laque noire", "Black lacquer"), "noyer_laiton": ("Noyer et laiton", "Walnut and brass"),
    "chene_blanc": ("Chêne et blanc", "Oak and white"),
}


# ----------------------------------------------------------------------------------------------- briques
def ellipse(a, b, n=48):
    return [(a * math.cos(2 * math.pi * k / n), b * math.sin(2 * math.pi * k / n)) for k in range(n)]


def stadium(L, Wd, n=16):
    """Contour en piste (côtés droits, bouts en demi-cercle) de longueur L et largeur Wd."""
    r = Wd / 2
    c = L / 2 - r
    pts = [(c + r * math.cos(-math.pi / 2 + math.pi * k / n), r * math.sin(-math.pi / 2 + math.pi * k / n)) for k in range(n + 1)]
    pts += [(-c + r * math.cos(math.pi / 2 + math.pi * k / n), r * math.sin(math.pi / 2 + math.pi * k / n)) for k in range(n + 1)]
    return pts


def slab(p, pts, z0, z1, mat, edge=0.006):
    """Plateau à contour quelconque, arête du dessus adoucie (un liseré légèrement en retrait)."""
    p.prism(pts, z0, z1 - edge, mat)
    s = 1.0 - edge * 2.0 / max(max(abs(x) for x, _ in pts), 0.1)
    p.prism([(x * s, y * s) for x, y in pts], z1 - edge, z1, mat)


def legs4(p, L, Wd, inset, z1, r0, r1, mat, seg=16):
    for sx in (-1, 1):
        for sy in (-1, 1):
            p.cylinder(sx * (L / 2 - inset), sy * (Wd / 2 - inset), 0.0, z1, r0, r1, mat, seg)


def splayed(p, L, Wd, inset, z1, spread, r0, r1, mat):
    """Quatre pieds fuselés écartés (le pied part sous le plateau et s'écarte vers le sol)."""
    for sx in (-1, 1):
        for sy in (-1, 1):
            top = (sx * (L / 2 - inset), sy * (Wd / 2 - inset), z1)
            foot = (top[0] + sx * spread, top[1] + sy * spread * 0.6, 0.0)
            p.bar(foot, top, (r0 + r1) / 2, mat, 14)


def apron(p, L, Wd, inset, z0, z1, mat, t=0.022):
    x, y = L / 2 - inset, Wd / 2 - inset
    p.box(-x, -y, z0, x, -y + t, z1, mat, 0.004)
    p.box(-x, y - t, z0, x, y, z1, mat, 0.004)
    p.box(-x, -y, z0, -x + t, y, z1, mat, 0.004)
    p.box(x - t, -y, z0, x, y, z1, mat, 0.004)


# ----------------------------------------------------------------------------------------------- tables à manger
def d_bistrot(p, M):
    # Bistrot : plateau rond Ø 70 cm, pied central en fonte, piètement à volutes simplifié.
    p.cylinder(0, 0, TOP - 0.025, TOP, 0.35, 0.35, M["plateau"], 48)
    p.cylinder(0, 0, TOP - 0.045, TOP - 0.025, 0.12, 0.14, M["pieds"], 32)
    p.cylinder(0, 0, 0.08, TOP - 0.045, 0.028, 0.028, M["pieds"], 20)
    for z, r in ((0.3, 0.045), (0.55, 0.04)):
        p.sphere(0, 0, z, r, M["pieds"], 0.7, 20)
    for k in range(3):
        a = 2 * math.pi * k / 3 + math.pi / 2
        p.bar((0, 0, 0.09), (0.26 * math.cos(a), 0.26 * math.sin(a), 0.015), 0.018, M["pieds"])
        p.sphere(0.26 * math.cos(a), 0.26 * math.sin(a), 0.015, 0.024, M["pieds"], 0.6, 14)
    p.cylinder(0, 0, 0.06, 0.12, 0.05, 0.04, M["pieds"], 20)


def d_cuisine(p, M):
    # Table de cuisine carrée 80 cm : plateau stratifié à chant arrondi, quatre pieds tubes.
    s = 0.8
    p.box(-s / 2, -s / 2, TOP - 0.03, s / 2, s / 2, TOP, M["plateau"], 0.012)
    apron(p, s, s, 0.05, TOP - 0.09, TOP - 0.03, M["pieds"], 0.018)
    legs4(p, s, s, 0.06, TOP - 0.03, 0.016, 0.016, M["pieds"])
    for sx in (-1, 1):
        for sy in (-1, 1):
            p.cylinder(sx * 0.34, sy * 0.34, 0.0, 0.012, 0.018, 0.018, "MEUBLE_peint_caoutchouc", 12)


def d_pin(p, M):
    # Table simple 140 × 80 : plateau, ceinture, pieds carrés.
    L, Wd = 1.4, 0.8
    p.box(-L / 2, -Wd / 2, TOP - 0.03, L / 2, Wd / 2, TOP, M["plateau"], 0.006)
    apron(p, L, Wd, 0.06, TOP - 0.12, TOP - 0.03, M["pieds"])
    for sx in (-1, 1):
        for sy in (-1, 1):
            x, y = sx * (L / 2 - 0.08), sy * (Wd / 2 - 0.08)
            p.box(x - 0.025, y - 0.025, 0.0, x + 0.025, y + 0.025, TOP - 0.03, M["pieds"], 0.004)


def d_scandinave(p, M):
    # Scandinave ovale 160 × 90, pieds fuselés écartés.
    L, Wd = 1.6, 0.9
    slab(p, ellipse(L / 2, Wd / 2), TOP - 0.028, TOP, M["plateau"])
    p.prism(ellipse(L / 2 - 0.18, Wd / 2 - 0.12, 32), TOP - 0.09, TOP - 0.028, M["pieds"])
    splayed(p, L, Wd, 0.27, TOP - 0.03, 0.07, 0.016, 0.026, M["pieds"])


def d_industrielle(p, M):
    # Industrielle 170 × 85 : trois planches épaisses, piètement en U d'acier noir, entretoise.
    L, Wd = 1.7, 0.85
    w = Wd / 3
    for k in range(3):
        y0 = -Wd / 2 + k * w
        p.box(-L / 2, y0 + 0.002, TOP - 0.045, L / 2, y0 + w - 0.002, TOP, M["plateau"], 0.008)
    for sx in (-1, 1):
        x = sx * (L / 2 - 0.12)
        t = 0.04
        p.box(x - t / 2, -Wd / 2 + 0.05, 0.0, x + t / 2, -Wd / 2 + 0.05 + t, TOP - 0.045, M["pieds"], 0.003)
        p.box(x - t / 2, Wd / 2 - 0.05 - t, 0.0, x + t / 2, Wd / 2 - 0.05, TOP - 0.045, M["pieds"], 0.003)
        p.box(x - t / 2, -Wd / 2 + 0.05, TOP - 0.045 - t, x + t / 2, Wd / 2 - 0.05, TOP - 0.045, M["pieds"], 0.003)
        p.box(x - t / 2, -Wd / 2 + 0.05, 0.0, x + t / 2, Wd / 2 - 0.05, t, M["pieds"], 0.003)
    p.box(-L / 2 + 0.12, -0.015, 0.2, L / 2 - 0.12, 0.015, 0.23, M["pieds"], 0.003)


def d_verre(p, M):
    # Plateau de verre 160 × 90 sur deux piètements luge chromés.
    L, Wd = 1.6, 0.9
    p.box(-L / 2, -Wd / 2, TOP - 0.012, L / 2, Wd / 2, TOP, GLASS, 0.004)
    for sx in (-1, 1):
        x = sx * (L / 2 - 0.2)
        a, b = (x, -Wd / 2 + 0.08, 0.01), (x, Wd / 2 - 0.08, 0.01)
        c, d = (x + sx * 0.04, -Wd / 2 + 0.08, TOP - 0.03), (x + sx * 0.04, Wd / 2 - 0.08, TOP - 0.03)
        for u, v in ((a, b), (c, d), (a, c), (b, d)):
            p.bar(u, v, 0.013, M["pieds"], 16)
        for y in (-Wd / 2 + 0.15, Wd / 2 - 0.15):
            p.cylinder(c[0], y, TOP - 0.03, TOP - 0.012, 0.02, 0.02, "MEUBLE_peint_caoutchouc", 12)


def turned_leg(p, x, y, z1, mat):
    """Pied tourné : dé carré en haut, fût à bagues et renflement, pied effilé."""
    p.box(x - 0.045, y - 0.045, z1 - 0.13, x + 0.045, y + 0.045, z1, mat, 0.005)
    p.cylinder(x, y, 0.0, 0.08, 0.03, 0.038, mat, 18)
    p.cylinder(x, y, 0.08, 0.12, 0.045, 0.045, mat, 18)
    p.sphere(x, y, 0.3, 0.055, mat, 1.8, 18)
    p.cylinder(x, y, 0.12, z1 - 0.13, 0.034, 0.04, mat, 18)
    for z in (0.47, 0.52):
        p.cylinder(x, y, z, z + 0.025, 0.048, 0.048, mat, 18)


def d_ferme(p, M):
    # Table de ferme 190 × 90 : plateau épais de 6 cm, pieds tournés, entretoises en H.
    L, Wd = 1.9, 0.9
    p.box(-L / 2, -Wd / 2, TOP - 0.06, L / 2, Wd / 2, TOP, M["plateau"], 0.01)
    for k in range(1, 4):
        y = -Wd / 2 + k * Wd / 4
        p.box(-L / 2 - 0.001, y - 0.002, TOP - 0.059, L / 2 + 0.001, y + 0.002, TOP + 0.0005, "CITY_dark", 0.0)
    apron(p, L, Wd, 0.08, TOP - 0.16, TOP - 0.06, M["pieds"], 0.03)
    for sx in (-1, 1):
        for sy in (-1, 1):
            turned_leg(p, sx * (L / 2 - 0.12), sy * (Wd / 2 - 0.12), TOP - 0.06, M["pieds"])
    for sx in (-1, 1):
        p.box(sx * (L / 2 - 0.12) - 0.02, -Wd / 2 + 0.12, 0.12, sx * (L / 2 - 0.12) + 0.02, Wd / 2 - 0.12, 0.17, M["pieds"], 0.004)
    p.box(-L / 2 + 0.12, -0.02, 0.12, L / 2 - 0.12, 0.02, 0.17, M["pieds"], 0.004)


def d_ronde(p, M):
    # Ronde Ø 130 sur pied tulipe laqué (quatre à six couverts).
    p.cylinder(0, 0, TOP - 0.022, TOP, 0.65, 0.65, M["plateau"], 64)
    p.cylinder(0, 0, TOP - 0.03, TOP - 0.022, 0.6, 0.6, M["plateau"], 64)
    prof = [(0.32, 0.0), (0.3, 0.02), (0.18, 0.07), (0.1, 0.16), (0.075, 0.3), (0.07, 0.5), (0.1, 0.66), (0.2, TOP - 0.03)]
    for (r0, z0), (r1, z1) in zip(prof, prof[1:]):
        p.cylinder(0, 0, z0, z1, r0, r1, M["pieds"], 40)


def trestle(p, x, Wd, z1, mat):
    """Tréteau : deux jambes en A et une traverse haute."""
    for sy in (-1, 1):
        a = (x, sy * (Wd / 2 - 0.1), 0.0)
        b = (x, sy * 0.05, z1 - 0.05)
        p.bar(a, b, 0.035, mat, 4)
    p.box(x - 0.04, -Wd / 2 + 0.08, z1 - 0.07, x + 0.04, Wd / 2 - 0.08, z1, mat, 0.006)
    p.box(x - 0.04, -Wd / 2 + 0.1, 0.0, x + 0.04, Wd / 2 - 0.1, 0.05, mat, 0.006)


def d_banquet(p, M):
    # Grande table de 260 × 100 en noyer massif sur tréteaux, poutre de liaison : huit à dix couverts.
    L, Wd = 2.6, 1.0
    p.box(-L / 2, -Wd / 2, TOP - 0.05, L / 2, Wd / 2, TOP, M["plateau"], 0.012)
    for sx in (-1, 1):
        trestle(p, sx * (L / 2 - 0.3), Wd, TOP - 0.05, M["pieds"])
    p.box(-L / 2 + 0.3, -0.04, 0.32, L / 2 - 0.3, 0.04, 0.42, M["pieds"], 0.008)


def d_marbre(p, M):
    # Plateau de marbre en piste 180 × 95, deux pieds tonneaux cannelés en laque.
    L, Wd = 1.8, 0.95
    slab(p, stadium(L, Wd), TOP - 0.03, TOP, M["plateau"], 0.008)
    for sx in (-1, 1):
        x = sx * 0.45
        p.cylinder(x, 0, 0.0, TOP - 0.03, 0.17, 0.15, M["pieds"], 40)
        for k in range(16):   # cannelures
            a = 2 * math.pi * k / 16
            p.box(x + 0.165 * math.cos(a) - 0.008, 0.165 * math.sin(a) - 0.008, 0.02,
                  x + 0.165 * math.cos(a) + 0.008, 0.165 * math.sin(a) + 0.008, TOP - 0.05, M["pieds"], 0.006)


# ----------------------------------------------------------------------------------------------- tables basses
def c_pin(p, M):
    # Table basse simple 100 × 55, tablette dessous.
    L, Wd, H = 1.0, 0.55, 0.42
    p.box(-L / 2, -Wd / 2, H - 0.025, L / 2, Wd / 2, H, M["plateau"], 0.006)
    p.box(-L / 2 + 0.06, -Wd / 2 + 0.06, 0.1, L / 2 - 0.06, Wd / 2 - 0.06, 0.12, M["plateau"], 0.004)
    for sx in (-1, 1):
        for sy in (-1, 1):
            x, y = sx * (L / 2 - 0.05), sy * (Wd / 2 - 0.05)
            p.box(x - 0.02, y - 0.02, 0.0, x + 0.02, y + 0.02, H - 0.025, M["pieds"], 0.004)


def c_gigogne(p, M):
    # Deux tables rondes gigognes : plateaux à rebord, fins pieds de métal.
    for x, y, r, h in ((-0.12, 0.05, 0.3, 0.42), (0.2, -0.12, 0.22, 0.34)):
        p.cylinder(x, y, h - 0.018, h, r, r, M["plateau"], 48)
        p.cylinder(x, y, h, h + 0.02, r, r, M["pieds"], 48)
        p.cylinder(x, y, h, h + 0.021, r - 0.012, r - 0.012, M["plateau"], 48)
        for k in range(3):
            a = 2 * math.pi * k / 3 + (0.4 if r < 0.25 else 0.0)
            p.bar((x + (r - 0.05) * math.cos(a), y + (r - 0.05) * math.sin(a), h - 0.018),
                  (x + (r - 0.02) * math.cos(a), y + (r - 0.02) * math.sin(a), 0.0), 0.01, M["pieds"], 10)


def c_scandinave(p, M):
    # Ovale 120 × 60, pieds fuselés écartés.
    L, Wd, H = 1.2, 0.6, 0.4
    slab(p, ellipse(L / 2, Wd / 2), H - 0.025, H, M["plateau"])
    splayed(p, L, Wd, 0.2, H - 0.025, 0.05, 0.014, 0.022, M["pieds"])


def c_industrielle(p, M):
    # Bois et acier 120 × 60 : cadre en cornières, plateau et tablette en planches.
    L, Wd, H = 1.2, 0.6, 0.42
    for z0, z1 in ((H - 0.035, H), (0.08, 0.11)):
        for k in range(3):
            y0 = -Wd / 2 + 0.02 + k * (Wd - 0.04) / 3
            p.box(-L / 2 + 0.02, y0 + 0.002, z0, L / 2 - 0.02, y0 + (Wd - 0.04) / 3 - 0.002, z1, M["plateau"], 0.005)
    t = 0.03
    for sx in (-1, 1):
        for sy in (-1, 1):
            x, y = sx * (L / 2 - t / 2), sy * (Wd / 2 - t / 2)
            p.box(x - t / 2, y - t / 2, 0.0, x + t / 2, y + t / 2, H, M["pieds"], 0.002)
    for z in (H - 0.035 - t, 0.08 - t):
        apron(p, L, Wd, 0.0, z, z + t, M["pieds"], t)


def c_verre(p, M):
    # Verre et métal 110 × 60 : plateau et tablette de verre sur cadre fin.
    L, Wd, H = 1.1, 0.6, 0.4
    p.box(-L / 2, -Wd / 2, H - 0.01, L / 2, Wd / 2, H, GLASS, 0.003)
    p.box(-L / 2 + 0.03, -Wd / 2 + 0.03, 0.12, L / 2 - 0.03, Wd / 2 - 0.03, 0.13, GLASS, 0.003)
    for sx in (-1, 1):
        for sy in (-1, 1):
            x, y = sx * (L / 2 - 0.03), sy * (Wd / 2 - 0.03)
            p.cylinder(x, y, 0.0, H - 0.01, 0.012, 0.012, M["pieds"], 14)
    for z in (H - 0.03, 0.105):
        for sy in (-1, 1):
            p.bar((-L / 2 + 0.03, sy * (Wd / 2 - 0.03), z), (L / 2 - 0.03, sy * (Wd / 2 - 0.03), z), 0.01, M["pieds"], 12)
        for sx in (-1, 1):
            p.bar((sx * (L / 2 - 0.03), -Wd / 2 + 0.03, z), (sx * (L / 2 - 0.03), Wd / 2 - 0.03, z), 0.01, M["pieds"], 12)


def c_rotin(p, M):
    # Coffre bas en rotin tressé 100 × 55 aux angles arrondis, plateau de bois.
    L, Wd, H = 1.0, 0.55, 0.4
    p.cushion(-L / 2, -Wd / 2, 0.04, L / 2, Wd / 2, H - 0.03, M["pieds"], 0.06)
    p.box(-L / 2 - 0.01, -Wd / 2 - 0.01, H - 0.03, L / 2 + 0.01, Wd / 2 + 0.01, H, M["plateau"], 0.012)
    for sx in (-1, 1):
        for sy in (-1, 1):
            p.cylinder(sx * (L / 2 - 0.06), sy * (Wd / 2 - 0.06), 0.0, 0.045, 0.02, 0.024, M["plateau"], 12)


def c_malle(p, M):
    # Malle de voyage en bois : coins et sangles de métal, poignées latérales, serrure.
    L, Wd, H = 1.0, 0.55, 0.43
    p.box(-L / 2, -Wd / 2, 0.0, L / 2, Wd / 2, H - 0.11, M["plateau"], 0.01)
    p.box(-L / 2, -Wd / 2, H - 0.105, L / 2, Wd / 2, H, M["plateau"], 0.012)
    p.box(-L / 2 - 0.002, -Wd / 2 - 0.002, H - 0.112, L / 2 + 0.002, Wd / 2 + 0.002, H - 0.103, M["pieds"], 0.002)
    for x in (-L / 2 + 0.2, L / 2 - 0.2):   # sangles
        p.box(x - 0.025, -Wd / 2 - 0.004, 0.0, x + 0.025, Wd / 2 + 0.004, H + 0.003, M["pieds"], 0.002)
    for sx in (-1, 1):
        for sy in (-1, 1):
            for z0, z1 in ((0.0, 0.06), (H - 0.06, H)):
                x, y = sx * (L / 2 - 0.03), sy * (Wd / 2 - 0.03)
                p.box(x - 0.032, y - 0.032, z0 - 0.002, x + 0.032, y + 0.032, z1 + 0.002, M["pieds"], 0.006)
        p.box(sx * (L / 2 + 0.002), -0.08, H - 0.2, sx * (L / 2 + 0.018), 0.08, H - 0.17, M["pieds"], 0.005)   # poignée
    p.box(-0.04, -Wd / 2 - 0.012, H - 0.15, 0.04, -Wd / 2, H - 0.08, M["pieds"], 0.004)   # serrure


def c_laque(p, M):
    # Laque basse 120 × 60, deux tiroirs à gorge, socle en retrait.
    L, Wd, H = 1.2, 0.6, 0.35
    p.box(-L / 2 + 0.04, -Wd / 2 + 0.04, 0.0, L / 2 - 0.04, Wd / 2 - 0.04, 0.05, "CITY_dark", 0.004)
    p.box(-L / 2, -Wd / 2, 0.05, L / 2, Wd / 2, H, M["plateau"], 0.01)
    for x0, x1 in ((-L / 2 + 0.02, -0.005), (0.005, L / 2 - 0.02)):
        p.box(x0, -Wd / 2 - 0.004, 0.07, x1, -Wd / 2 + 0.002, H - 0.04, M["plateau"], 0.004)
        p.box(x0 + 0.02, -Wd / 2 - 0.006, H - 0.06, x1 - 0.02, -Wd / 2 - 0.002, H - 0.045, M["pieds"], 0.002)
    p.box(-L / 2 + 0.01, -Wd / 2 + 0.01, H, L / 2 - 0.01, Wd / 2 - 0.01, H + 0.008, M["pieds"], 0.004)


def c_marbre(p, M):
    # Tambour de marbre Ø 80 cm, plateau légèrement débordant.
    p.cylinder(0, 0, 0.0, 0.34, 0.33, 0.33, M["pieds"], 56)
    p.cylinder(0, 0, 0.34, 0.38, 0.4, 0.4, M["plateau"], 64)


def c_travertin(p, M):
    # Bloc de pierre : plateau épais 120 × 65 sur deux pieds pleins.
    L, Wd, H = 1.2, 0.65, 0.36
    p.box(-L / 2, -Wd / 2, H - 0.06, L / 2, Wd / 2, H, M["plateau"], 0.01)
    for sx in (-1, 1):
        p.box(sx * (L / 2 - 0.2) - 0.09, -Wd / 2 + 0.05, 0.0, sx * (L / 2 - 0.2) + 0.09, Wd / 2 - 0.05, H - 0.06, M["pieds"], 0.008)


# ----------------------------------------------------------------------------------------------- la gamme
V = lits.V
P = "MEUBLE_peint_"
B = "MEUBLE_bois_"
NOIR = "MEUBLE_metal_noir"
CHROME = "MEUBLE_metal_chrome"
LAITON = "MEUBLE_metal_laiton"
FONTE = "MEUBLE_metal_fonte"


def W(vid, swatch, plateau, pieds=None):
    return V(vid, swatch, plateau=plateau, pieds=pieds or plateau)


DINING = {
    "table_bistrot": ("Table bistrot", "Ronde, 70 cm, sur pied de fonte : deux couverts.", 25000, 1, 1, d_bistrot, [
        W("marbre_fonte", "#E7E4DE", MARBLE, FONTE), W("marbre_gris_fonte", "#55565A", "MEUBLE_ceramique_marbre_gris", FONTE),
        W("chene_noir_pied", "#C69C6D", B + "chene", FONTE)], ("Bistro table", "Round, 70 cm, cast-iron base: seats two.")),
    "table_cuisine": ("Table de cuisine", "Carrée 80 cm, plateau stratifié, pieds tubes.", 18000, 1, 1, d_cuisine, [
        W("blanc_chrome", "#F1EFEA", P + "stratifie_blanc", CHROME), W("chene_noir_pied", "#C69C6D", B + "chene", NOIR),
        W("sauge_chrome", "#9DB29D", P + "sauge", CHROME)], ("Kitchen table", "80 cm square, laminate top, tube legs.")),
    "table_pin": ("Table simple", "140 × 80 cm, bois massif : quatre couverts.", 30000, 2, 1, d_pin, [
        W("chene", "#C69C6D", B + "chene"), W("chene_blanchi", "#DCCDB5", B + "chene_blanchi"), W("merisier", "#9A5B3B", B + "merisier")],
                  ("Simple table", "140 × 80 cm, solid wood: seats four.")),
    "table_scandinave": ("Table scandinave", "Ovale 160 × 90 cm, pieds fuselés écartés.", 65000, 2, 1, d_scandinave, [
        W("chene", "#C69C6D", B + "chene"), W("chene_blanc", "#EEEDE9", P + "blanc", B + "chene"),
        W("noyer_fume", "#5B4232", B + "noyer_fume")], ("Scandinavian table", "Oval 160 × 90 cm, splayed tapered legs.")),
    "table_industrielle": ("Table industrielle", "Planches épaisses sur piètement d'acier, 170 × 85 cm.", 90000, 2, 1, d_industrielle, [
        W("noir_chene", "#C69C6D", B + "chene", NOIR), W("noir_noyer", "#5B4232", B + "noyer_fume", NOIR),
        W("chene_noir", "#2A2522", B + "chene_noir", NOIR)], ("Industrial table", "Thick planks on a steel frame, 170 × 85 cm.")),
    "table_verre": ("Table en verre", "Plateau de verre 160 × 90 cm sur piètements luge.", 110000, 2, 1, d_verre, [
        W("verre_chrome", "#D5E3E8", GLASS, CHROME), W("verre_noir", "#2B2B2E", GLASS, NOIR), W("verre_laiton", "#D4B278", GLASS, LAITON)],
                    ("Glass table", "160 × 90 cm glass top on sled legs.")),
    "table_ferme": ("Table de ferme", "190 × 90 cm, plateau de 6 cm, pieds tournés : six à huit couverts.", 120000, 2, 1, d_ferme, [
        W("chene", "#C69C6D", B + "chene"), W("merisier", "#9A5B3B", B + "merisier"),
        W("chene_blanc", "#EEEDE9", B + "chene_blanchi", P + "blanc")],
                    ("Farmhouse table", "190 × 90 cm, 6 cm top, turned legs: seats six to eight.")),
    "table_ronde": ("Table ronde tulipe", "Ronde Ø 130 cm sur pied tulipe laqué.", 140000, 2, 2, d_ronde, [
        W("blanc", "#F1EFEA", P + "blanc"), W("pierre_blanche", "#E7E4DE", MARBLE, P + "blanc"),
        W("noir_mat", "#1C1C1D", P + "noir_mat")], ("Tulip round table", "Ø 130 cm round top on a lacquered tulip base.")),
    "table_banquet": ("Table de banquet", "260 × 100 cm en noyer massif sur tréteaux : dix couverts.", 280000, 3, 1, d_banquet, [
        W("noyer_fume", "#5B4232", B + "noyer_fume"), W("chene", "#C69C6D", B + "chene"), W("teck", "#8E6038", B + "teck")],
                      ("Banquet table", "260 × 100 cm solid walnut on trestles: seats ten.")),
    "table_marbre": ("Table en marbre", "Plateau de marbre en piste 180 × 95 cm, pieds cannelés.", 320000, 2, 1, d_marbre, [
        W("pierre_blanche", "#E7E4DE", MARBLE, P + "blanc"), W("pierre_verte", "#5E7A69", "MEUBLE_ceramique_marbre_vert", P + "noir_mat"),
        W("pierre_grise", "#55565A", "MEUBLE_ceramique_marbre_gris", P + "noir_mat")],
                     ("Marble table", "180 × 95 cm racetrack marble top, fluted legs.")),
}

COFFEE = {
    "coffee_pin": ("Table basse simple", "100 × 55 cm en bois, tablette dessous.", 12000, 2, 1, c_pin, [
        W("chene", "#C69C6D", B + "chene"), W("chene_blanchi", "#DCCDB5", B + "chene_blanchi"), W("blanc", "#F1EFEA", P + "blanc")],
                   ("Simple coffee table", "100 × 55 cm wood, shelf below.")),
    "coffee_gigogne": ("Tables gigognes", "Deux plateaux ronds à rebord, fins pieds de métal.", 35000, 1, 1, c_gigogne, [
        W("noir_chene", "#C69C6D", B + "chene", NOIR), W("laiton", "#D4B278", P + "noir_mat", LAITON),
        W("blanc", "#F1EFEA", P + "blanc", "MEUBLE_metal_blanc")], ("Nesting tables", "Two round rimmed tops, slim metal legs.")),
    "coffee_scandinave": ("Table basse scandinave", "Ovale 120 × 60 cm, pieds fuselés.", 30000, 2, 1, c_scandinave, [
        W("chene", "#C69C6D", B + "chene"), W("chene_blanc", "#EEEDE9", P + "blanc", B + "chene"), W("noyer_fume", "#5B4232", B + "noyer_fume")],
                          ("Scandinavian coffee table", "Oval 120 × 60 cm, tapered legs.")),
    "coffee_industrielle": ("Table basse industrielle", "Planches et cornières d'acier, deux niveaux.", 40000, 2, 1, c_industrielle, [
        W("noir_chene", "#C69C6D", B + "chene", NOIR), W("noir_noyer", "#5B4232", B + "noyer_fume", NOIR),
        W("chene_noir", "#2A2522", B + "chene_noir", NOIR)], ("Industrial coffee table", "Planks and steel angles, two levels.")),
    "coffee_verre": ("Table basse en verre", "Plateau et tablette de verre sur cadre fin.", 45000, 2, 1, c_verre, [
        W("verre_chrome", "#D5E3E8", GLASS, CHROME), W("verre_noir", "#2B2B2E", GLASS, NOIR), W("verre_laiton", "#D4B278", GLASS, LAITON)],
                     ("Glass coffee table", "Glass top and shelf on a slim frame.")),
    "coffee_rotin": ("Table basse en rotin", "Coffre tressé aux angles arrondis, plateau de bois.", 50000, 2, 1, c_rotin, [
        W("osier_naturel", "#C7A370", B + "teck", "MEUBLE_tissu_osier_naturel"),
        W("osier_blanc", "#EAE6DA", B + "chene_blanchi", "MEUBLE_tissu_osier_blanc"),
        W("osier_gris", "#9C9A94", B + "chene_noir", "MEUBLE_tissu_osier_gris")], ("Rattan coffee table", "Rounded woven chest, wooden top.")),
    "coffee_malle": ("Malle table basse", "Malle de voyage en bois, coins et sangles de métal.", 60000, 2, 1, c_malle, [
        W("noyer_laiton", "#5B4232", B + "noyer_fume", LAITON), W("chene_noir_pied", "#C69C6D", B + "chene", NOIR),
        W("merisier", "#9A5B3B", B + "merisier", LAITON)], ("Trunk coffee table", "Wooden travel trunk, metal corners and straps.")),
    "coffee_laque": ("Table basse laquée", "Basse, deux tiroirs à gorge, filet de laiton.", 80000, 2, 1, c_laque, [
        W("laque_noire", "#1C1C1D", P + "noir_mat", LAITON), W("blanc_laque", "#EEEDE9", P + "blanc", LAITON),
        W("terracotta", "#B86B52", P + "terracotta", LAITON)], ("Lacquered coffee table", "Low, two handleless drawers, brass inlay.")),
    "coffee_marbre": ("Table basse en marbre", "Tambour de marbre Ø 80 cm.", 140000, 1, 1, c_marbre, [
        W("pierre_blanche", "#E7E4DE", MARBLE), W("pierre_verte", "#5E7A69", "MEUBLE_ceramique_marbre_vert"),
        W("pierre_grise", "#55565A", "MEUBLE_ceramique_marbre_gris")], ("Marble coffee table", "Ø 80 cm marble drum.")),
    "coffee_travertin": ("Table basse en pierre", "Plateau épais de 6 cm sur deux pieds pleins.", 180000, 2, 1, c_travertin, [
        W("pierre_beige", "#D8C7AE", "MEUBLE_ceramique_marbre_beige"), W("pierre_blanche", "#E7E4DE", MARBLE),
        W("pierre_grise", "#55565A", "MEUBLE_ceramique_marbre_gris")], ("Stone coffee table", "6 cm thick top on two solid legs.")),
}


def resolve(roles):
    m = {"plateau": B + "chene", "pieds": B + "chene"}
    m.update(roles)
    return m


def catalog():
    out = {}
    for table, category, actions, color in ((DINING, "kitchen", "eat do_homework", "#B9835A"), (COFFEE, "living", "", "#B9835A")):
        for fid, (name, desc, price, w, d, fn, variants, en) in table.items():
            out[fid] = {"name": name, "description": desc, "price": price, "w": w, "d": d, "category": category,
                        "attrs": [("actions", actions)], "color": color, "variants": variants, "build": fn,
                        "resolve": resolve, "en": en, "style": fid, "size": "table" if table is DINING else "coffee"}
    return out
