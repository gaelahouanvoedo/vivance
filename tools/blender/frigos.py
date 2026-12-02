"""Gamme de réfrigérateurs de Vivance (une case), chacun en plusieurs coloris.

Format commun des gammes (tools/blender/gammes.py). Chaque frigo est une caisse creuse avec son intérieur (parois claires,
clayettes de verre, bac à légumes, lumière LAMPE_frigo, quelques courses) ; ses portes sont des pièces à part montées
sur charnière (le jeu les ouvre quand on se sert : <id>.parts.json, une porte par coloris <id>_<porte>__<coloris>.glb).
Le dos touche le mur (y = 0,495). Repère : X largeur, -Y = devant, Z en haut, sol à 0, en mètres.
"""
import math

import lits

BACK = 0.495
LINER = "MEUBLE_peint_interieur_frigo"
GLASS = "VEHICULE_vitre_douche"

MATERIALS = {
    "MEUBLE_peint_menthe": ((0.66, 0.84, 0.76), None, 1.0),
    "MEUBLE_peint_creme_retro": ((0.94, 0.89, 0.76), None, 1.0),
    "MEUBLE_peint_rouge_retro": ((0.74, 0.16, 0.16), None, 1.0),
    "MEUBLE_peint_bleu_ciel": ((0.62, 0.78, 0.88), None, 1.0),
    "MEUBLE_peint_anthracite": ((0.2, 0.21, 0.22), None, 1.0),
    "MEUBLE_metal_inox_brosse": ((0.68, 0.69, 0.71), None, 1.0),
    "MEUBLE_metal_cuivre": ((0.72, 0.45, 0.3), None, 1.0),
}

FINISHES = {
    "inox": ("Inox", "Stainless steel"), "anthracite": ("Anthracite", "Anthracite"), "menthe": ("Vert menthe", "Mint green"),
    "creme": ("Crème", "Cream"), "rouge": ("Rouge", "Red"), "bleu_ciel": ("Bleu ciel", "Sky blue"),
    "cuivre": ("Cuivre", "Copper"), "noir_mat_inox": ("Noir mat", "Matte black"),
    "chene_blanc": ("Chêne et blanc", "Oak and white"), "noyer_anthracite": ("Noyer et anthracite", "Walnut and anthracite"),
    "sauge_laiton": ("Sauge et laiton", "Sage and brass"),
}


def _groceries(p, x0, x1, y, z, kind):
    """Quelques courses posées sur une clayette (couleurs franches, pas de marque)."""
    w = x1 - x0
    if kind == 0:
        p.cylinder(x0 + w * 0.18, y + 0.08, z, z + 0.24, 0.035, 0.035, "MEUBLE_peint_vert", 14)
        p.box(x0 + w * 0.38, y + 0.02, z, x0 + w * 0.6, y + 0.16, z + 0.09, "MEUBLE_peint_rouge", 0.01)
        p.cylinder(x0 + w * 0.8, y + 0.06, z, z + 0.11, 0.05, 0.05, "MEUBLE_peint_jaune", 14)
    else:
        p.box(x0 + w * 0.1, y, z, x0 + w * 0.45, y + 0.2, z + 0.07, "MEUBLE_peint_bleu", 0.01)
        p.cylinder(x0 + w * 0.72, y + 0.06, z, z + 0.15, 0.045, 0.045, "MEUBLE_peint_orange", 14)


def body(p, M, W, D, H, zones, base=0.06, round_=0.012, light=True):
    """Caisse creuse : côtés, dessus, dessous, fond, séparations ; intérieur de chaque zone (z0, z1, sorte) :
    « frais » = clayettes, bac à légumes, courses ; « congel » = tiroirs ; « bouteilles » = casier à bouteilles."""
    shell = M["caisse"]
    y1, y0 = BACK, BACK - D
    front = y0 + 0.05
    t = 0.04
    p.box(-W / 2, front, base, -W / 2 + t, y1, H, shell, round_)
    p.box(W / 2 - t, front, base, W / 2, y1, H, shell, round_)
    p.box(-W / 2, front, H - t, W / 2, y1, H, shell, round_)
    p.box(-W / 2, front, base, W / 2, y1, base + t, shell, round_)
    p.box(-W / 2, y1 - t, base, W / 2, y1, H, shell, 0.006)
    p.box(-W / 2 + 0.02, y0 + 0.07, 0.0, W / 2 - 0.02, y0 + 0.12, base, "CITY_dark", 0.004)   # socle en retrait
    xi0, xi1, yi1 = -W / 2 + t + 0.004, W / 2 - t - 0.004, y1 - t - 0.004
    for z0, z1, kind in zones:
        if z0 > base + t + 0.01:   # séparation
            p.box(-W / 2 + t, front, z0 - 0.03, W / 2 - t, y1 - t, z0, shell, 0.006)
        p.box(xi0, front + 0.01, z0, xi0 + 0.003, yi1, z1, LINER, 0.0)
        p.box(xi1 - 0.003, front + 0.01, z0, xi1, yi1, z1, LINER, 0.0)
        p.box(xi0, yi1 - 0.003, z0, xi1, yi1, z1, LINER, 0.0)
        if kind == "frais":
            if light:
                p.box(-0.1, front + 0.15, z1 - 0.025, 0.1, front + 0.3, z1, "LAMPE_frigo", 0.008)
            h = z1 - z0
            levels = [z0 + h * f for f in (0.28, 0.55, 0.8)] if h > 0.7 else [z0 + h * 0.5]
            for k, z in enumerate(levels):
                p.box(xi0, front + 0.02, z, xi1, yi1, z + 0.006, GLASS, 0.0)
                if z + 0.3 < z1:
                    _groceries(p, xi0, xi1, front + 0.1, z + 0.006, k % 2)
            if h > 0.5:
                p.box(xi0 + 0.01, front + 0.03, z0 + 0.01, xi1 - 0.01, yi1 - 0.01, z0 + min(0.2, h * 0.22), GLASS, 0.01)
                for i in range(3):
                    p.sphere(xi0 + 0.08 + i * (xi1 - xi0 - 0.16) / 2, front + 0.2, z0 + 0.08, 0.05,
                             ("MEUBLE_peint_vert", "MEUBLE_peint_rouge", "MEUBLE_peint_orange")[i], 0.9, 12)
        elif kind == "congel":
            n = max(1, int((z1 - z0) / 0.22))
            for k in range(n):
                a = z0 + 0.01 + k * (z1 - z0) / n
                p.box(xi0 + 0.01, front + 0.02, a, xi1 - 0.01, yi1 - 0.02, a + (z1 - z0) / n - 0.02, LINER, 0.01)
        elif kind == "bouteilles":
            p.box(-0.1, front + 0.15, z1 - 0.025, 0.1, front + 0.3, z1, "LAMPE_frigo", 0.008)
            h = z1 - z0
            n = max(2, int(h / 0.32))
            for k in range(n):
                z = z0 + 0.02 + k * h / n
                p.box(xi0, front + 0.02, z, xi1, yi1, z + 0.01, "MEUBLE_bois_chene", 0.002)
                m = int((xi1 - xi0) / 0.09)
                for i in range(m):
                    x = xi0 + 0.045 + i * (xi1 - xi0 - 0.09) / max(1, m - 1)
                    col = ("MEUBLE_peint_vert", "MEUBLE_peint_rouge", "MEUBLE_peint_orange", "MEUBLE_peint_jaune")[(i + k) % 4]
                    p.cylinder(x, front + 0.15, z + 0.01, z + 0.24, 0.032, 0.032, col, 12)
                    p.cylinder(x, front + 0.15, z + 0.24, z + 0.29, 0.012, 0.012, col, 8)


def door(p, name, W, D, x0, x1, z0, z1, M, hinge_left=True, handle="barre", bins=(), glass=False, panel=None, round_=None):
    """Porte (pièce à part) : panneau, joint, contre-porte et balconnets ; renvoie (nom, pièce, charnière, angle)."""
    y0 = BACK - D
    d = type(p)(p.name + "_" + name)
    shell = panel or M["porte"]
    if glass:   # porte vitrée : cadre et vitre
        f = 0.045
        d.box(x0, y0, z0, x1, y0 + 0.035, z0 + f, shell, 0.008)
        d.box(x0, y0, z1 - f, x1, y0 + 0.035, z1, shell, 0.008)
        d.box(x0, y0, z0, x0 + f, y0 + 0.035, z1, shell, 0.008)
        d.box(x1 - f, y0, z0, x1, y0 + 0.035, z1, shell, 0.008)
        d.box(x0 + f, y0 + 0.012, z0 + f, x1 - f, y0 + 0.02, z1 - f, GLASS, 0.0)
    else:
        d.box(x0, y0, z0, x1, y0 + 0.035, z1, shell, round_ if round_ is not None else (0.02 if panel is None else 0.006))
    g0, g1 = y0 + 0.035, y0 + 0.05
    for a, b, c, e in ((x0 + 0.015, x0 + 0.03, z0 + 0.015, z1 - 0.015), (x1 - 0.03, x1 - 0.015, z0 + 0.015, z1 - 0.015)):
        d.box(a, g0, c, b, g1, e, "CITY_dark", 0.003)
    d.box(x0 + 0.015, g0, z0 + 0.015, x1 - 0.015, g1, z0 + 0.03, "CITY_dark", 0.003)
    d.box(x0 + 0.015, g0, z1 - 0.03, x1 - 0.015, g1, z1 - 0.015, "CITY_dark", 0.003)
    if not glass:
        d.box(x0 + 0.035, g0, z0 + 0.035, x1 - 0.035, y0 + 0.048, z1 - 0.035, LINER, 0.004)
    hx = x1 - 0.06 if hinge_left else x0 + 0.06
    zc, length = (z0 + z1) / 2, min(0.42, (z1 - z0) * 0.6)
    if handle == "barre":
        d.handle(hx, y0, zc, length, True, M["poignee"])
    elif handle == "tube":   # poignée tubulaire professionnelle, à entretoises
        d.bar((hx, y0 - 0.05, zc - length / 2), (hx, y0 - 0.05, zc + length / 2), 0.014, M["poignee"])
        for dz in (-length / 2 + 0.02, length / 2 - 0.02):
            d.bar((hx, y0 - 0.05, zc + dz), (hx, y0, zc + dz), 0.01, M["poignee"])
    elif handle == "levier":   # poignée rétro chromée à levier
        d.box(hx - 0.02, y0 - 0.02, zc - 0.06, hx + 0.02, y0, zc + 0.06, M["poignee"], 0.012)
        d.box(hx - 0.012, y0 - 0.05, zc - 0.02, hx + 0.012, y0 - 0.02, zc + 0.1, M["poignee"], 0.01)
    elif handle == "creux":    # gorge verticale sur le chant (porte affleurante)
        d.box(hx - 0.01, y0 - 0.002, zc - length / 2, hx + 0.01, y0 + 0.012, zc + length / 2, "CITY_dark", 0.004)
    for bz in bins:
        d.box(x0 + 0.05, y0 + 0.048, bz, x1 - 0.05, y0 + 0.14, bz + 0.008, GLASS, 0.003)
        d.box(x0 + 0.05, y0 + 0.13, bz, x1 - 0.05, y0 + 0.14, bz + 0.06, GLASS, 0.003)
        d.cylinder(x0 + 0.1, y0 + 0.095, bz + 0.008, bz + 0.2, 0.032, 0.032, "MEUBLE_peint_blanc", 14)
        d.cylinder(x1 - 0.1, y0 + 0.095, bz + 0.008, bz + 0.16, 0.03, 0.03, "MEUBLE_peint_rouge", 14)
    hinge = (x0, y0, 0.0) if hinge_left else (x1, y0, 0.0)
    return (name, d, hinge, -105.0 if hinge_left else 105.0)


# ----------------------------------------------------------------------------------------------- modèles
def r_mini(p, M):
    # Mini-frigo sous plan : une porte, une clayette, un petit freezer en haut.
    W, D, H = 0.5, 0.55, 0.85
    body(p, M, W, D, H, [(0.1, H - 0.05, "frais")], base=0.04)
    return {"parts": [door(p, "door", W, D, -W / 2, W / 2, 0.05, H - 0.01, M, bins=(0.3,))]}


def r_top(p, M):
    # Compact, congélateur en haut : petit frigo de studio.
    W, D, H, split = 0.55, 0.6, 1.45, 1.05
    body(p, M, W, D, H, [(0.1, split - 0.03, "frais"), (split + 0.03, H - 0.04, "congel")])
    return {"parts": [door(p, "door_top", W, D, -W / 2, W / 2, split + 0.006, H - 0.01, M),
                      door(p, "door_bottom", W, D, -W / 2, W / 2, 0.07, split - 0.006, M, bins=(0.35, 0.65))]}


def r_inox(p, M):
    # Combiné, congélateur en bas, longues poignées barres.
    W, D, H, split = 0.6, 0.66, 1.9, 0.72
    body(p, M, W, D, H, [(0.1, split - 0.03, "congel"), (split + 0.03, H - 0.04, "frais")])
    return {"parts": [door(p, "door_top", W, D, -W / 2, W / 2, split + 0.006, H - 0.01, M, bins=(split + 0.06, split + 0.36, split + 0.64)),
                      door(p, "door_bottom", W, D, -W / 2, W / 2, 0.07, split - 0.006, M)]}


def r_retro(p, M):
    # Rétro années 50 : angles très arrondis, poignée chromée à levier, plinthe chromée.
    W, D, H, split = 0.62, 0.66, 1.55, 1.18
    body(p, M, W, D, H, [(0.12, split - 0.03, "frais"), (split + 0.03, H - 0.05, "congel")], base=0.08, round_=0.05)
    p.cushion(-W / 2, BACK - D + 0.05, H - 0.06, W / 2, BACK, H + 0.02, M["caisse"], 0.05)   # dessus bombé
    p.box(-W / 2 + 0.02, BACK - D + 0.04, 0.0, W / 2 - 0.02, BACK - D + 0.08, 0.08, M["poignee"], 0.01)
    top = door(p, "door_top", W, D, -W / 2, W / 2, split + 0.006, H - 0.01, M, handle="levier", round_=0.034)
    bot = door(p, "door_bottom", W, D, -W / 2, W / 2, 0.09, split - 0.006, M, handle="levier", bins=(0.4, 0.75), round_=0.034)
    return {"parts": [top, bot]}


def r_vitre(p, M):
    # Vitrine à boissons : grande porte vitrée, casiers à bouteilles éclairés.
    W, D, H = 0.6, 0.62, 1.8
    body(p, M, W, D, H, [(0.1, H - 0.05, "bouteilles")])
    return {"parts": [door(p, "door", W, D, -W / 2, W / 2, 0.07, H - 0.01, M, glass=True, panel=M["porte"])]}


def r_noir(p, M):
    # Premium : portes affleurantes à gorge, écran tactile intégré à la porte du haut.
    W, D, H, split = 0.7, 0.68, 1.9, 0.7
    body(p, M, W, D, H, [(0.1, split - 0.03, "congel"), (split + 0.03, H - 0.04, "frais")])
    top = door(p, "door_top", W, D, -W / 2, W / 2, split + 0.006, H - 0.01, M, handle="creux",
               bins=(split + 0.06, split + 0.36, split + 0.64))
    top[1].box(-0.12, BACK - D - 0.002, 1.35, 0.12, BACK - D + 0.002, 1.5, "CITY_screen", 0.003)   # écran tactile
    return {"parts": [top, door(p, "door_bottom", W, D, -W / 2, W / 2, 0.07, split - 0.006, M, handle="creux")]}


def r_encastre(p, M):
    # Colonne intégrée : frigo dans un meuble haut jusqu'au plafond, porte habillée comme la cuisine, caisson au-dessus.
    W, D, H = 0.62, 0.64, 2.2
    body(p, M, W, D, 1.78, [(0.1, 1.74, "frais")])
    p.box(-W / 2 - 0.01, BACK - D, 1.78, W / 2 + 0.01, BACK, H, M["porte"], 0.006)     # caisson haut
    p.box(-W / 2 + 0.03, BACK - D - 0.003, 1.82, W / 2 - 0.03, BACK - D + 0.002, H - 0.04, M["porte"], 0.004)
    p.box(-0.1, BACK - D - 0.02, 1.84, 0.1, BACK - D - 0.003, 1.86, M["poignee"], 0.004)
    return {"parts": [door(p, "door", W, D, -W / 2, W / 2, 0.07, 1.77, M, panel=M["porte"],
                           bins=(0.4, 0.75, 1.1, 1.4))]}


def r_americain(p, M):
    # Américain côte à côte : congélateur à gauche (distributeur d'eau et de glaçons), réfrigérateur à droite.
    W, D, H = 0.92, 0.7, 1.8
    xm = -0.07
    body(p, M, W, D, H, [(0.1, H - 0.04, "frais")])
    p.box(xm - 0.015, BACK - D + 0.05, 0.1, xm + 0.015, BACK - 0.04, H - 0.04, M["caisse"], 0.004)   # cloison
    left = door(p, "door_left", W, D, -W / 2, xm - 0.003, 0.07, H - 0.01, M, hinge_left=True)
    left[1].box(-0.3, BACK - D - 0.004, 1.0, -0.15, BACK - D + 0.002, 1.28, "CITY_dark", 0.01)   # distributeur
    left[1].box(-0.29, BACK - D - 0.006, 1.22, -0.16, BACK - D - 0.003, 1.26, "CITY_screen", 0.002)
    right = door(p, "door_right", W, D, xm + 0.003, W / 2, 0.07, H - 0.01, M, hinge_left=False,
                 bins=(0.4, 0.8, 1.2))
    return {"parts": [left, right]}


def r_french(p, M):
    # Portes françaises : deux portes en haut qui s'ouvrent au milieu, grand tiroir congélateur dessous.
    W, D, H, split = 0.9, 0.7, 1.85, 0.62
    body(p, M, W, D, H, [(0.1, split - 0.03, "congel"), (split + 0.03, H - 0.04, "frais")])
    y0 = BACK - D
    p.box(-W / 2, y0, 0.07, W / 2, y0 + 0.05, split - 0.006, M["porte"], 0.02)          # façade du tiroir
    p.handle(0.0, y0, split - 0.1, 0.5, False, M["poignee"])
    return {"parts": [door(p, "door_left", W, D, -W / 2, -0.003, split + 0.006, H - 0.01, M, hinge_left=True,
                           bins=(split + 0.1, split + 0.5)),
                      door(p, "door_right", W, D, 0.003, W / 2, split + 0.006, H - 0.01, M, hinge_left=False,
                           bins=(split + 0.1, split + 0.5))]}


def r_pro(p, M):
    # Professionnel : grande colonne inox, poignée tubulaire, deux tiroirs de congélation en bas.
    W, D, H, split = 0.76, 0.7, 2.0, 0.62
    body(p, M, W, D, H, [(0.1, split - 0.03, "congel"), (split + 0.03, H - 0.04, "frais")])
    y0 = BACK - D
    for z0, z1 in ((0.07, 0.33), (0.35, split - 0.006)):
        p.box(-W / 2, y0, z0, W / 2, y0 + 0.05, z1, M["porte"], 0.012)
        p.bar((-0.2, y0 - 0.04, z1 - 0.06), (0.2, y0 - 0.04, z1 - 0.06), 0.012, M["poignee"])
        for x in (-0.18, 0.18):
            p.bar((x, y0 - 0.04, z1 - 0.06), (x, y0, z1 - 0.06), 0.009, M["poignee"])
    return {"parts": [door(p, "door", W, D, -W / 2, W / 2, split + 0.006, H - 0.01, M, handle="tube",
                           bins=(split + 0.1, split + 0.45, split + 0.8))]}


# ----------------------------------------------------------------------------------------------- la gamme
V = lits.V
P = "MEUBLE_peint_"


def C(vid, swatch, caisse, porte=None, poignee="MEUBLE_metal_inox"):
    return V(vid, swatch, caisse=caisse, porte=porte or caisse, poignee=poignee)


FRIDGES = {
    "fridge_mini": ("Mini-frigo", "Un petit frigo sous le plan de travail.", 30000, r_mini, [
        C("blanc", "#F1EFEA", P + "blanc"), C("noir_mat", "#1C1C1D", P + "noir_mat"), C("rouge", "#BC2929", P + "rouge_retro")],
                    ("Mini fridge", "A small under-counter fridge.")),
    "fridge_top": ("Frigo compact", "Congélateur en haut, parfait pour un studio.", 45000, r_top, [
        C("blanc", "#F1EFEA", P + "blanc"), C("gris_perle", "#C2C2C0", P + "gris_perle"), C("bleu_ciel", "#9EC7E0", P + "bleu_ciel")],
                   ("Compact fridge", "Freezer on top, ideal for a studio.")),
    "fridge_inox": ("Combiné inox", "Congélateur en bas, longues poignées.", 190000, r_inox, [
        C("inox", "#ADB0B5", "MEUBLE_metal_inox_brosse"), C("blanc", "#F1EFEA", P + "blanc"),
        C("anthracite", "#333537", P + "anthracite")], ("Stainless fridge-freezer", "Bottom freezer, long handles.")),
    "fridge_retro": ("Frigo rétro", "Angles arrondis et poignées chromées des années 50.", 220000, r_retro, [
        C("creme", "#F0E3C2", P + "creme_retro", poignee="MEUBLE_metal_chrome"),
        C("menthe", "#A8D6C2", P + "menthe", poignee="MEUBLE_metal_chrome"),
        C("rouge", "#BC2929", P + "rouge_retro", poignee="MEUBLE_metal_chrome")], ("Retro fridge", "1950s rounded corners and chrome handles.")),
    "fridge_vitre": ("Vitrine à boissons", "Porte vitrée et casiers à bouteilles éclairés.", 240000, r_vitre, [
        C("noir_mat", "#1C1C1D", P + "noir_mat"), C("inox", "#ADB0B5", "MEUBLE_metal_inox_brosse"),
        C("blanc", "#F1EFEA", P + "blanc")], ("Drinks cooler", "Glass door and lit bottle racks.")),
    "fridge_noir": ("Frigo connecté", "Portes affleurantes et écran tactile.", 320000, r_noir, [
        C("noir_mat_inox", "#1C1C1D", P + "noir_mat"), C("inox", "#ADB0B5", "MEUBLE_metal_inox_brosse"),
        C("blanc", "#F1EFEA", P + "blanc")], ("Smart fridge", "Flush doors and a touch screen.")),
    "fridge_encastre": ("Frigo intégré", "Une colonne habillée comme la cuisine, jusqu'au plafond.", 350000, r_encastre, [
        V("chene_blanc", "#C69C6D", caisse="MEUBLE_bois_chene", porte="MEUBLE_bois_chene", poignee="MEUBLE_metal_noir"),
        V("noyer_anthracite", "#5B4232", caisse="MEUBLE_bois_noyer_fume", porte="MEUBLE_bois_noyer_fume", poignee="MEUBLE_metal_laiton"),
        V("sauge_laiton", "#9DB29D", caisse=P + "sauge", porte=P + "sauge", poignee="MEUBLE_metal_laiton")],
                        ("Integrated fridge", "A floor-to-ceiling column dressed like the kitchen.")),
    "fridge_americain": ("Frigo américain", "Deux portes côte à côte, distributeur d'eau et de glaçons.", 400000, r_americain, [
        C("inox", "#ADB0B5", "MEUBLE_metal_inox_brosse"), C("noir_mat", "#1C1C1D", P + "noir_mat"),
        C("blanc", "#F1EFEA", P + "blanc")], ("American fridge", "Two side-by-side doors, water and ice dispenser.")),
    "fridge_french": ("Frigo portes françaises", "Deux portes en haut et un grand tiroir congélateur.", 450000, r_french, [
        C("inox", "#ADB0B5", "MEUBLE_metal_inox_brosse"), C("anthracite", "#333537", P + "anthracite"),
        C("cuivre", "#B8734C", "MEUBLE_metal_cuivre")], ("French-door fridge", "Two upper doors and a large freezer drawer.")),
    "fridge_pro": ("Frigo professionnel", "Grande colonne inox, poignée tubulaire, tiroirs de congélation.", 550000, r_pro, [
        C("inox", "#ADB0B5", "MEUBLE_metal_inox_brosse"), C("noir_mat", "#1C1C1D", P + "noir_mat"),
        C("blanc", "#F1EFEA", P + "blanc")], ("Professional fridge", "Tall stainless column, tube handle, freezer drawers.")),
}


def resolve(roles):
    m = {"caisse": P + "blanc", "porte": P + "blanc", "poignee": "MEUBLE_metal_inox"}
    m.update(roles)
    return m


def catalog():
    out = {}
    for fid, (name, desc, price, fn, variants, en) in FRIDGES.items():
        out[fid] = {"name": name, "description": desc, "price": price, "w": 1, "d": 1, "category": "kitchen",
                    "attrs": [("actions", "take_meal eat_snack drink store_parcel")], "color": "#BFD7F5",
                    "variants": variants, "build": fn, "resolve": resolve, "en": en, "style": fid, "size": "fridge"}
    return out
