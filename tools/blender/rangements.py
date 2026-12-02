"""Gamme de rangements de Vivance : armoires (wardrobe_*), commodes (dresser_*), bibliothèques (bookshelf_*).

Format commun des gammes (tools/blender/gammes.py). Armoires et commodes : on s'y change (change_outfit) ; les portes
des armoires sont des pièces à part qui s'ouvrent pendant qu'on se change (<id>.parts.json, une porte par coloris) et
découvrent une penderie garnie. Bibliothèques : on y prend un livre (read). Dos contre le mur (y = 0,495).
Repère : X largeur, -Y = devant, Z en haut, sol à 0, en mètres.
"""
import math

import lits

BACK = 0.495
BOOKS = ["MEUBLE_peint_livre_a", "MEUBLE_peint_livre_b", "MEUBLE_peint_livre_c", "MEUBLE_peint_livre_d"]
CLOTHES = ("MEUBLE_tissu_coussin", "MEUBLE_peint_bleu", "MEUBLE_tissu_drap", "MEUBLE_tissu_plaid", "MEUBLE_peint_vert",
           "MEUBLE_tissu_canape", "MEUBLE_peint_rouge", "MEUBLE_tissu_lin_moutarde", "MEUBLE_peint_jaune", "MEUBLE_tissu_lin_petrole")
GLASS = "VEHICULE_vitre_douche"

MATERIALS = {
    "MEUBLE_peint_rose_pale": ((0.93, 0.8, 0.78), None, 1.0),
    "MEUBLE_peint_vert_amande": ((0.72, 0.82, 0.68), None, 1.0),
    "MEUBLE_peint_bleu_layette": ((0.74, 0.83, 0.92), None, 1.0),
}

FINISHES = {
    "rose_pale": ("Rose pâle", "Pale pink"), "vert_amande": ("Vert amande", "Almond green"), "bleu_layette": ("Bleu layette", "Baby blue"),
    "blanc_laiton": ("Blanc et laiton", "White and brass"), "noyer_laiton": ("Noyer et laiton", "Walnut and brass"),
    "chene_noir_pied": ("Chêne et métal noir", "Oak and black metal"), "noir_chene": ("Métal noir et chêne", "Black metal and oak"),
    "noir_noyer": ("Métal noir et noyer", "Black metal and walnut"),
}


# ----------------------------------------------------------------------------------------------- briques
def carcass(p, M, W, D, H, base=0.08, legs=None, t=0.022, cornice=False, inner=None):
    """Caisse : côtés, dessus, socle (ou pieds), fond ; renvoie le devant (y)."""
    y0 = BACK - D
    c = M["caisse"]
    z0 = base if legs is None else legs
    p.box(-W / 2, y0, z0, -W / 2 + t, BACK, H, c, 0.006)
    p.box(W / 2 - t, y0, z0, W / 2, BACK, H, c, 0.006)
    p.box(-W / 2, y0, H - t, W / 2, BACK, H, c, 0.006)
    p.box(-W / 2, y0, z0, W / 2, BACK, z0 + t, c, 0.006)
    p.box(-W / 2, BACK - 0.012, z0, W / 2, BACK, H, inner or c, 0.003)
    if legs is None and base > 0:
        p.box(-W / 2 + 0.02, y0 + 0.03, 0.0, W / 2 - 0.02, BACK - 0.02, base, c, 0.004)
    if cornice:
        p.box(-W / 2 - 0.03, y0 - 0.03, H, W / 2 + 0.03, BACK, H + 0.04, c, 0.01)
        p.box(-W / 2 - 0.045, y0 - 0.045, H + 0.04, W / 2 + 0.045, BACK, H + 0.07, c, 0.012)
    return y0


def tapered_legs(p, W, D, h, mat, inset=0.05, splay=0.02):
    for sx in (-1, 1):
        for y in (BACK - D + inset, BACK - inset):
            x = sx * (W / 2 - inset)
            p.bar((x + sx * splay, y, 0.0), (x, y, h), 0.017, mat, 12)


def hanging(p, x0, x1, y0, y1, z_rail, z_floor, shelf=True):
    """Penderie : étagère de linge plié, tringle, cintres et vêtements, chaussures en bas."""
    depth = (y0 + y1) / 2
    if shelf:
        p.box(x0, y0 + 0.02, z_rail + 0.1, x1, y1 - 0.012, z_rail + 0.12, "MEUBLE_bois_chene_blanchi", 0.004)
        k, x = 0, x0 + 0.04
        while x + 0.24 < x1:
            for j in range(3):
                p.cushion(x, depth - 0.13, z_rail + 0.12 + j * 0.045, x + 0.22, depth + 0.13, z_rail + 0.12 + (j + 1) * 0.045 - 0.004,
                          CLOTHES[(k * 3 + j) % len(CLOTHES)], 0.015)
            x += 0.26
            k += 1
    p.bar((x0, depth, z_rail), (x1, depth, z_rail), 0.012, "MEUBLE_metal_inox", 12)
    n = max(3, int((x1 - x0) / 0.075))
    for k in range(n):
        x = x0 + 0.05 + k * (x1 - x0 - 0.1) / max(1, n - 1)
        long_ = 0.55 if k % 3 else 0.9
        p.bar((x, depth - 0.18, z_rail - 0.08), (x, depth, z_rail - 0.04), 0.006, "MEUBLE_bois_clair", 6)   # cintre (dans la profondeur)
        p.bar((x, depth + 0.18, z_rail - 0.08), (x, depth, z_rail - 0.04), 0.006, "MEUBLE_bois_clair", 6)
        p.cushion(x - 0.02, depth - 0.2, z_rail - 0.08 - long_, x + 0.02, depth + 0.2, z_rail - 0.07, CLOTHES[k % len(CLOTHES)], 0.02)
    for k in range(int((x1 - x0) / 0.3)):
        x = x0 + 0.15 + k * 0.3
        for side in (-1, 1):
            p.cushion(x + side * 0.05 - 0.04, depth - 0.12, z_floor, x + side * 0.05 + 0.04, depth + 0.12, z_floor + 0.1,
                      ("CITY_dark", "MEUBLE_tissu_cuir_blanc", "MEUBLE_peint_rouge")[k % 3], 0.03)


def door(p, name, x0, x1, y0, z0, z1, M, hinge_left, handle="barre", panel=None, glass=False, mirror=False, cane=False,
         inset=False, knob=False):
    """Porte (pièce à part) ; renvoie (nom, pièce, charnière, angle)."""
    d = type(p)(p.name + "_" + name)
    mat = panel or M["facade"]
    t = 0.022
    if glass or cane:
        f = 0.06
        d.box(x0 + 0.003, y0 - t, z0, x1 - 0.003, y0, z0 + f, mat, 0.005)
        d.box(x0 + 0.003, y0 - t, z1 - f, x1 - 0.003, y0, z1, mat, 0.005)
        d.box(x0 + 0.003, y0 - t, z0, x0 + f, y0, z1, mat, 0.005)
        d.box(x1 - f, y0 - t, z0, x1 - 0.003, y0, z1, mat, 0.005)
        d.box(x0 + f, y0 - 0.014, z0 + f, x1 - f, y0 - 0.008, z1 - f, GLASS if glass else "MEUBLE_tissu_cannage", 0.0)
    else:
        d.box(x0 + 0.003, y0 - t, z0, x1 - 0.003, y0, z1, mat, 0.006)
        if inset:   # panneau mouluré
            d.box(x0 + 0.06, y0 - t - 0.006, z0 + 0.08, x1 - 0.06, y0 - t, z1 - 0.08, mat, 0.012)
        if mirror:
            d.box(x0 + 0.05, y0 - t - 0.004, z0 + 0.1, x1 - 0.05, y0 - t, z1 - 0.1, "CITY_mirror", 0.0)
    hx = x1 - 0.05 if hinge_left else x0 + 0.05
    zc = (z0 + z1) / 2 + 0.05
    if knob:
        d.sphere(hx, y0 - t - 0.015, zc, 0.022, M["poignee"], 1.0, 14)
    elif handle == "barre":
        d.handle(hx, y0 - t, zc, min(0.35, (z1 - z0) * 0.25), True, M["poignee"])
    elif handle == "gorge":
        d.box(hx - 0.012, y0 - t - 0.001, z1 - 0.3, hx + 0.012, y0 - t + 0.008, z1 - 0.05, "CITY_dark", 0.003)
    elif handle == "bouton":
        d.bar((hx, y0 - t, zc), (hx, y0 - t - 0.025, zc), 0.012, M["poignee"], 12)
        d.sphere(hx, y0 - t - 0.03, zc, 0.018, M["poignee"], 0.8, 12)
    hinge = (x0, y0 - t, 0.0) if hinge_left else (x1, y0 - t, 0.0)
    return (name, d, hinge, -100.0 if hinge_left else 100.0)


def drawer_fronts(p, M, x0, x1, y0, z0, z1, n, handle="barre", cols=1, gap=0.006, cane=False):
    w = (x1 - x0) / cols
    h = (z1 - z0) / n
    for c in range(cols):
        for k in range(n):
            a, b = x0 + c * w, z0 + k * h
            p.box(a + gap, y0 - 0.02, b + gap, a + w - gap, y0, b + h - gap, M["facade"], 0.005)
            if cane:
                p.box(a + 0.04, y0 - 0.023, b + 0.03, a + w - 0.04, y0 - 0.019, b + h - 0.03, "MEUBLE_tissu_cannage", 0.002)
            xc, zc = a + w / 2, b + h * 0.55
            if handle == "barre":
                p.handle(xc, y0 - 0.02, zc, min(0.18, w * 0.4), False, M["poignee"])
            elif handle == "bouton":
                for dx in ((-w * 0.25, w * 0.25) if w > 0.6 else (0.0,)):
                    p.bar((xc + dx, y0 - 0.02, zc), (xc + dx, y0 - 0.04, zc), 0.012, M["poignee"], 12)
                    p.sphere(xc + dx, y0 - 0.045, zc, 0.016, M["poignee"], 0.8, 12)
            elif handle == "gorge":
                p.box(a + gap, y0 - 0.021, b + h - gap - 0.018, a + w - gap, y0 - 0.014, b + h - gap, "CITY_dark", 0.002)
            elif handle == "coquille":
                p.box(xc - 0.05, y0 - 0.03, zc - 0.015, xc + 0.05, y0 - 0.02, zc + 0.015, M["poignee"], 0.012)


def books(p, x0, x1, y0, y1, z, max_h, seed=7, gap_at=None):
    """Rangée de livres (hauteurs, épaisseurs, couleurs variées), un trou ou une pile couchée par endroits."""
    x = x0
    while x < x1 - 0.03:
        seed = (seed * 1103515245 + 12345) % 2147483648
        if gap_at is not None and abs(x - gap_at) < 0.08:
            for j in range(3):   # pile couchée
                p.box(x, y0 + 0.02, z + j * 0.035, x + 0.2, y1 - 0.02, z + (j + 1) * 0.035 - 0.003, BOOKS[(seed + j) % 4], 0.0)
            x += 0.24
            continue
        t = 0.02 + (seed % 25) / 1000.0
        h = min(max_h, 0.18 + (seed % 120) / 1000.0)
        p.box(x, y0 + 0.02, z, x + t, y1 - 0.01, z + h, BOOKS[seed % 4], 0.0)
        x += t + 0.002


def vase(p, x, y, z, mat="MEUBLE_ceramique_blanc"):
    p.cylinder(x, y, z, z + 0.04, 0.04, 0.06, mat, 20)
    p.cylinder(x, y, z + 0.04, z + 0.16, 0.06, 0.03, mat, 20)
    p.cylinder(x, y, z + 0.16, z + 0.2, 0.03, 0.035, mat, 20)


def shelves_with_books(p, x0, x1, y0, levels, seed=11, deco=True):
    for k, (z, top) in enumerate(zip(levels, levels[1:])):
        gap = None
        if deco and k % 2 == 1:
            vase(p, x1 - 0.12, (y0 + BACK) / 2, z)
            right = x1 - 0.24
        else:
            right = x1
        if k % 3 == 2:
            gap = (x0 + right) / 2
        books(p, x0 + 0.02, right, y0, BACK, z, top - z - 0.04, seed + k * 13, gap)


# ----------------------------------------------------------------------------------------------- armoires
def a_penderie(p, M):
    # Penderie ouverte : portant en tube, tablette haute, chaussures, rideau qu'on ne ferme jamais.
    W, D = 1.3, 0.5
    m = M["caisse"]
    for sx in (-1, 1):
        x = sx * (W / 2 - 0.03)
        p.bar((x, BACK - D / 2, 0.04), (x, BACK - D / 2, 1.85), 0.014, m, 12)
        p.box(x - 0.02, BACK - D + 0.02, 0.0, x + 0.02, BACK - 0.02, 0.04, m, 0.004)
    p.box(-W / 2, BACK - D, 1.85, W / 2, BACK, 1.87, M["facade"], 0.004)
    p.box(-W / 2 + 0.04, BACK - D + 0.02, 0.14, W / 2 - 0.04, BACK - 0.02, 0.16, M["facade"], 0.004)
    hanging(p, -W / 2 + 0.05, W / 2 - 0.05, BACK - D, BACK, 1.65, 0.16, shelf=False)
    for k in range(4):
        p.cushion(-0.5 + k * 0.26, BACK - D / 2 - 0.12, 1.87, -0.3 + k * 0.26, BACK - D / 2 + 0.12, 1.95, CLOTHES[k], 0.02)


def a_basique(p, M):
    # Armoire deux portes blanche : penderie, étagère.
    W, D, H = 0.9, 0.56, 1.9
    y0 = carcass(p, M, W, D, H)
    hanging(p, -W / 2 + 0.03, W / 2 - 0.03, y0, BACK, 1.6, 0.1)
    z0, z1 = 0.1, H - 0.02
    return {"parts": [door(p, "door_left", -W / 2, 0.0, y0, z0, z1, M, True),
                      door(p, "door_right", 0.0, W / 2, y0, z0, z1, M, False)]}


def a_enfant(p, M):
    # Armoire d'enfant pastel : petite, boutons ronds, fronton arrondi.
    W, D, H = 0.85, 0.5, 1.6
    y0 = carcass(p, M, W, D, H)
    n = 12
    pts = [(-W / 2 * math.cos(math.pi * k / n), H + 0.12 * math.sin(math.pi * k / n)) for k in range(n + 1)]
    lits._panel(p, pts, BACK - D / 2, D - 0.02, M["caisse"])
    hanging(p, -W / 2 + 0.03, W / 2 - 0.03, y0, BACK, 1.35, 0.1)
    return {"parts": [door(p, "door_left", -W / 2, 0.0, y0, 0.1, H - 0.02, M, True, knob=True),
                      door(p, "door_right", 0.0, W / 2, y0, 0.1, H - 0.02, M, False, knob=True)]}


def a_scandinave(p, M):
    # Scandinave sur pieds fuselés, deux portes à gorge, bois.
    W, D, H = 0.95, 0.56, 1.95
    y0 = carcass(p, M, W, D, H, legs=0.18)
    tapered_legs(p, W, D, 0.2, M["caisse"])
    hanging(p, -W / 2 + 0.03, W / 2 - 0.03, y0, BACK, 1.68, 0.21)
    return {"parts": [door(p, "door_left", -W / 2, 0.0, y0, 0.18, H - 0.02, M, True, handle="gorge"),
                      door(p, "door_right", 0.0, W / 2, y0, 0.18, H - 0.02, M, False, handle="gorge")]}


def a_rotin(p, M):
    # Portes cannées dans un cadre de bois, petits pieds.
    W, D, H = 0.95, 0.56, 1.9
    y0 = carcass(p, M, W, D, H, legs=0.1)
    tapered_legs(p, W, D, 0.12, M["caisse"], splay=0.0)
    hanging(p, -W / 2 + 0.03, W / 2 - 0.03, y0, BACK, 1.62, 0.13)
    return {"parts": [door(p, "door_left", -W / 2, 0.0, y0, 0.1, H - 0.02, M, True, cane=True, knob=True),
                      door(p, "door_right", 0.0, W / 2, y0, 0.1, H - 0.02, M, False, cane=True, knob=True)]}


def a_miroir(p, M):
    # Trois portes, celle du milieu en miroir ; tiroirs dessous ; penderie sur toute la largeur.
    W, D, H = 1.5, 0.58, 2.05
    y0 = carcass(p, M, W, D, H)
    drawer_fronts(p, M, -W / 2 + 0.022, W / 2 - 0.022, y0, 0.1, 0.32, 1, cols=2)
    p.box(-W / 2 + 0.022, y0, 0.32, W / 2 - 0.022, BACK, 0.34, M["caisse"], 0.003)
    hanging(p, -W / 2 + 0.03, W / 2 - 0.03, y0, BACK, 1.75, 0.34)
    w = (W - 0.044) / 3
    xs = [-W / 2 + 0.022 + k * w for k in range(4)]
    return {"parts": [door(p, "door_left", xs[0], xs[1], y0, 0.34, H - 0.02, M, True),
                      door(p, "door_middle", xs[1], xs[2], y0, 0.34, H - 0.02, M, True, mirror=True),
                      door(p, "door_right", xs[2], xs[3], y0, 0.34, H - 0.02, M, False)]}


def a_laque(p, M):
    # Laque sans poignée, trois portes à gorge, socle en retrait.
    W, D, H = 1.5, 0.6, 2.1
    y0 = carcass(p, M, W, D, H, base=0.1)
    hanging(p, -W / 2 + 0.03, W / 2 - 0.03, y0, BACK, 1.8, 0.13)
    w = (W - 0.044) / 3
    xs = [-W / 2 + 0.022 + k * w for k in range(4)]
    return {"parts": [door(p, "door_left", xs[0], xs[1], y0, 0.1, H - 0.02, M, True, handle="gorge"),
                      door(p, "door_middle", xs[1], xs[2], y0, 0.1, H - 0.02, M, True, handle="gorge"),
                      door(p, "door_right", xs[2], xs[3], y0, 0.1, H - 0.02, M, False, handle="gorge")]}


def a_ancienne(p, M):
    # Armoire ancienne : corniche moulurée, portes à panneaux, pieds tournés, boutons de laiton.
    W, D, H = 1.35, 0.6, 2.05
    y0 = carcass(p, M, W, D, H, legs=0.14, cornice=True)
    for sx in (-1, 1):
        for y in (y0 + 0.05, BACK - 0.05):
            p.cylinder(sx * (W / 2 - 0.05), y, 0.0, 0.14, 0.022, 0.03, M["caisse"], 14)
            p.sphere(sx * (W / 2 - 0.05), y, 0.07, 0.035, M["caisse"], 0.8, 14)
    p.box(-W / 2, y0 - 0.02, 0.14, W / 2, y0, 0.24, M["caisse"], 0.01)
    hanging(p, -W / 2 + 0.03, W / 2 - 0.03, y0, BACK, 1.75, 0.17)
    return {"parts": [door(p, "door_left", -W / 2 + 0.02, 0.0, y0, 0.24, H - 0.02, M, True, handle="bouton", inset=True),
                      door(p, "door_right", 0.0, W / 2 - 0.02, y0, 0.24, H - 0.02, M, False, handle="bouton", inset=True)]}


def a_vitree(p, M):
    # Vitrine-penderie : cadre de métal noir, portes vitrées, intérieur bois éclairé.
    W, D, H = 1.4, 0.58, 2.1
    y0 = carcass(p, M, W, D, H, base=0.06, inner=M["interieur"])
    p.box(-W / 2 + 0.05, y0 + 0.1, H - 0.05, W / 2 - 0.05, y0 + 0.13, H - 0.025, "LAMPE_reglette", 0.004)
    hanging(p, -W / 2 + 0.03, W / 2 - 0.03, y0, BACK, 1.8, 0.09)
    return {"parts": [door(p, "door_left", -W / 2, 0.0, y0, 0.06, H - 0.02, M, True, glass=True),
                      door(p, "door_right", 0.0, W / 2, y0, 0.06, H - 0.02, M, False, glass=True)]}


def a_luxe(p, M):
    # Grand dressing en noyer : quatre portes à panneaux, poignées longues en laiton, éclairage intérieur, tiroirs.
    W, D, H = 2.3, 0.62, 2.2
    y0 = carcass(p, M, W, D, H, base=0.08)
    p.box(-0.02, y0, 0.08, 0.02, BACK, H, M["caisse"], 0.003)
    drawer_fronts(p, M, 0.02, W / 2 - 0.022, y0, 0.1, 0.7, 3)
    p.box(0.02, y0, 0.7, W / 2 - 0.022, BACK, 0.72, M["caisse"], 0.003)
    hanging(p, -W / 2 + 0.03, -0.03, y0, BACK, 1.9, 0.1)
    hanging(p, 0.03, W / 2 - 0.03, y0, BACK, 1.9, 0.72, shelf=False)
    for x in (-W / 2 + 0.1, 0.1):
        p.box(x, y0 + 0.1, H - 0.05, x + W / 2 - 0.2, y0 + 0.13, H - 0.025, "LAMPE_reglette", 0.004)
    w = (W - 0.044) / 4
    xs = [-W / 2 + 0.022 + k * w for k in range(5)]
    parts = []
    for k in range(4):
        parts.append(door(p, "door_%d" % k, xs[k], xs[k + 1], y0, 0.08, H - 0.02, M, k % 2 == 0, inset=True))
    return {"parts": parts}


# ----------------------------------------------------------------------------------------------- commodes
def c_basique(p, M):
    # Commode trois tiroirs, poignées barres.
    W, D, H = 0.8, 0.45, 0.8
    y0 = carcass(p, M, W, D, H, base=0.05)
    drawer_fronts(p, M, -W / 2 + 0.022, W / 2 - 0.022, y0, 0.07, H - 0.02, 3)


def c_scandinave(p, M):
    # Scandinave sur pieds fuselés, trois tiroirs à gorge.
    W, D, H = 0.85, 0.45, 0.82
    y0 = carcass(p, M, W, D, H, legs=0.16)
    tapered_legs(p, W, D, 0.17, M["caisse"])
    drawer_fronts(p, M, -W / 2 + 0.022, W / 2 - 0.022, y0, 0.18, H - 0.02, 3, "gorge")


def c_chiffonnier(p, M):
    # Chiffonnier haut et étroit : six petits tiroirs, boutons.
    W, D, H = 0.55, 0.42, 1.25
    y0 = carcass(p, M, W, D, H, base=0.06)
    drawer_fronts(p, M, -W / 2 + 0.022, W / 2 - 0.022, y0, 0.08, H - 0.02, 6, "bouton")


def c_enfant(p, M):
    # Commode d'enfant pastel, trois tiroirs à boutons, plan à langer (rebords et matelas).
    W, D, H = 0.85, 0.5, 0.9
    y0 = carcass(p, M, W, D, H, base=0.06)
    drawer_fronts(p, M, -W / 2 + 0.022, W / 2 - 0.022, y0, 0.08, H - 0.02, 3, "bouton")
    for x0, x1 in ((-W / 2, -W / 2 + 0.02), (W / 2 - 0.02, W / 2)):
        p.box(x0, y0, H, x1, BACK, H + 0.1, M["caisse"], 0.006)
    p.box(-W / 2, BACK - 0.02, H, W / 2, BACK, H + 0.1, M["caisse"], 0.006)
    p.cushion(-W / 2 + 0.03, y0 + 0.02, H, W / 2 - 0.03, BACK - 0.03, H + 0.06, "MEUBLE_tissu_gaufre_blanc", 0.02)


def c_industrielle(p, M):
    # Casiers d'atelier en métal : neuf tiroirs à porte-étiquette, pieds courts.
    W, D, H = 0.9, 0.45, 0.85
    y0 = carcass(p, M, W, D, H, legs=0.06)
    for sx in (-1, 1):
        for y in (y0 + 0.03, BACK - 0.03):
            p.box(sx * (W / 2 - 0.03) - 0.015, y - 0.015, 0.0, sx * (W / 2 - 0.03) + 0.015, y + 0.015, 0.06, M["poignee"], 0.003)
    drawer_fronts(p, M, -W / 2 + 0.022, W / 2 - 0.022, y0, 0.08, H - 0.02, 3, "coquille", cols=3)
    for c in range(3):
        for k in range(3):
            xc = -W / 2 + 0.022 + (c + 0.5) * (W - 0.044) / 3
            zc = 0.08 + (k + 0.8) * (H - 0.1) / 3
            p.box(xc - 0.035, y0 - 0.024, zc - 0.012, xc + 0.035, y0 - 0.02, zc + 0.012, "MEUBLE_peint_creme", 0.002)


def c_rotin(p, M):
    # Commode à façades cannées, trois tiroirs, boutons de laiton, pieds de bois.
    W, D, H = 0.9, 0.46, 0.82
    y0 = carcass(p, M, W, D, H, legs=0.12)
    tapered_legs(p, W, D, 0.13, M["caisse"], splay=0.0)
    drawer_fronts(p, M, -W / 2 + 0.022, W / 2 - 0.022, y0, 0.14, H - 0.02, 3, "bouton", cane=True)


def c_large(p, M):
    # Grande commode six tiroirs sur deux colonnes, poignées barres, socle.
    W, D, H = 1.5, 0.48, 0.82
    y0 = carcass(p, M, W, D, H, base=0.07)
    drawer_fronts(p, M, -W / 2 + 0.022, W / 2 - 0.022, y0, 0.09, H - 0.02, 3, "barre", cols=2)


def c_laque(p, M):
    # Commode basse laquée à façade cannelée, pieds de laiton, filet de laiton sur le dessus.
    W, D, H = 1.5, 0.48, 0.78
    y0 = carcass(p, M, W, D, H, legs=0.16)
    tapered_legs(p, W, D, 0.17, M["poignee"], splay=0.0)
    drawer_fronts(p, M, -W / 2 + 0.022, W / 2 - 0.022, y0, 0.18, H - 0.02, 2, "gorge", cols=3)
    n = 40
    for k in range(n):
        x = -W / 2 + 0.03 + (k + 0.5) * (W - 0.06) / n
        p.cylinder(x, y0 - 0.02, 0.2, H - 0.05, 0.009, 0.009, M["facade"], 8)
    p.box(-W / 2, y0 - 0.006, H - 0.012, W / 2, y0 + 0.004, H, M["poignee"], 0.002)   # filet de laiton au bord


def c_galbee(p, M):
    # Commode galbée de style : façade bombée (tiroirs en arc), pieds cambrés, poignées coquilles, dessus de marbre.
    W, D, H = 1.2, 0.5, 0.85
    y0 = carcass(p, M, W, D, H, legs=0.16)
    for sx in (-1, 1):
        for y in (y0 + 0.05, BACK - 0.05):
            x = sx * (W / 2 - 0.05)
            p.bar((x + sx * 0.04, y - 0.02, 0.0), (x, y, 0.1), 0.02, M["caisse"], 10)
            p.bar((x, y, 0.1), (x - sx * 0.01, y, 0.17), 0.025, M["caisse"], 10)
    n = 16
    for k in range(3):   # tiroirs en arc : façade bombée découpée en bandes
        z0 = 0.18 + k * (H - 0.2) / 3
        z1 = z0 + (H - 0.2) / 3 - 0.008
        for j in range(n):
            a0, a1 = -1 + 2 * j / n, -1 + 2 * (j + 1) / n
            bulge = 0.04 * (1 - ((a0 + a1) / 2) ** 2)
            p.box(a0 * (W / 2 - 0.03), y0 - 0.02 - bulge, z0, a1 * (W / 2 - 0.03) + 0.001, y0, z1, M["facade"], 0.0)
        p.box(-0.06, y0 - 0.07, (z0 + z1) / 2 - 0.02, 0.06, y0 - 0.055, (z0 + z1) / 2 + 0.02, M["poignee"], 0.015)
    p.box(-W / 2 - 0.02, y0 - 0.06, H, W / 2 + 0.02, BACK, H + 0.03, M["plateau"], 0.008)


def c_marbre(p, M):
    # Commode contemporaine à dessus de marbre épais, quatre tiroirs sur deux colonnes, socle de métal.
    W, D, H = 1.4, 0.5, 0.8
    y0 = carcass(p, M, W, D, H - 0.04, legs=0.08)
    p.box(-W / 2 + 0.05, y0 + 0.05, 0.0, W / 2 - 0.05, BACK - 0.05, 0.08, M["poignee"], 0.004)
    drawer_fronts(p, M, -W / 2 + 0.022, W / 2 - 0.022, y0, 0.1, H - 0.06, 2, "gorge", cols=2)
    p.box(-W / 2 - 0.01, y0 - 0.01, H - 0.04, W / 2 + 0.01, BACK, H, M["plateau"], 0.006)


# ----------------------------------------------------------------------------------------------- bibliothèques
def l_echelle(p, M):
    # Étagère échelle : deux montants inclinés contre le mur, tablettes de plus en plus étroites.
    W, H = 0.7, 1.8
    for sx in (-1, 1):
        p.bar((sx * W / 2, BACK - 0.42, 0.0), (sx * W / 2, BACK - 0.02, H), 0.02, M["caisse"], 8)
    levels = [0.05, 0.45, 0.85, 1.25, 1.6]
    for z in levels:
        d = 0.42 * (1 - z / H) + 0.04
        p.box(-W / 2 + 0.02, BACK - d, z, W / 2 - 0.02, BACK - 0.02, z + 0.02, M["caisse"], 0.004)
    for k, z in enumerate(levels[:-1]):
        d = 0.42 * (1 - (z + 0.02) / H) + 0.02
        books(p, -W / 2 + 0.05, W / 2 - 0.2 if k % 2 else W / 2 - 0.05, BACK - min(d, 0.25), BACK - 0.02, z + 0.02, 0.32, 3 + k * 7)
        if k % 2:
            vase(p, W / 2 - 0.12, BACK - 0.15, z + 0.02)


def l_metal(p, M):
    # Étagère métallique ajourée : montants en cornière, tablettes en tôle, livres et boîtes.
    W, D, H = 0.9, 0.35, 1.85
    for sx in (-1, 1):
        for y in (BACK - D, BACK - 0.01):
            p.box(sx * W / 2 - 0.015, y, 0.0, sx * W / 2 + 0.015, y + 0.03, H, M["caisse"], 0.002)
    levels = [0.08, 0.5, 0.92, 1.34, 1.76]
    for z in levels:
        p.box(-W / 2, BACK - D, z, W / 2, BACK, z + 0.025, M["caisse"], 0.003)
    for k, (z, t) in enumerate(zip(levels, levels[1:])):
        if k == 1:
            for j in range(3):
                p.box(-W / 2 + 0.05 + j * 0.27, BACK - D + 0.03, z + 0.025, -W / 2 + 0.29 + j * 0.27, BACK - 0.03, z + 0.24,
                      ("MEUBLE_peint_carton", "MEUBLE_tissu_lin_gris", "MEUBLE_peint_carton")[j], 0.01)
        else:
            books(p, -W / 2 + 0.03, W / 2 - 0.03, BACK - D, BACK, z + 0.025, t - z - 0.06, 5 + k * 9, 0.2 if k == 2 else None)


def l_cubes(p, M):
    # Étagère à cases 4 × 4 : livres, paniers, objets.
    W, D, H = 0.8, 0.39, 1.5
    y0 = carcass(p, M, W, D, H, base=0.0, t=0.02)
    c = (W - 0.04) / 4
    for k in range(1, 4):
        p.box(-W / 2 + 0.02 + k * c - 0.008, y0, 0.0, -W / 2 + 0.02 + k * c + 0.008, BACK, H, M["caisse"], 0.002)
        p.box(-W / 2, y0, k * H / 4 - 0.008, W / 2, BACK, k * H / 4 + 0.008, M["caisse"], 0.002)
    for i in range(4):
        for j in range(4):
            x0, z0 = -W / 2 + 0.03 + i * c, 0.02 + j * H / 4
            kind = (i * 3 + j * 5) % 4
            if kind == 0:
                p.cushion(x0 + 0.01, y0 + 0.03, z0 + 0.01, x0 + c - 0.03, BACK - 0.02, z0 + H / 4 - 0.04, "MEUBLE_tissu_osier_naturel", 0.02)
            elif kind == 3:
                vase(p, x0 + c / 2 - 0.01, (y0 + BACK) / 2, z0)
            else:
                books(p, x0, x0 + c - 0.02, y0, BACK, z0, H / 4 - 0.06, 17 + i * 5 + j * 3)


def l_basse(p, M):
    # Bibliothèque basse et longue (deux cases) : trois niveaux, plateau qui sert de console.
    W, D, H = 1.8, 0.38, 0.95
    y0 = carcass(p, M, W, D, H, base=0.06)
    for x in (-0.3, 0.3):
        p.box(x - 0.01, y0, 0.06, x + 0.01, BACK, H, M["caisse"], 0.002)
    levels = [0.08, 0.5, H - 0.03]
    p.box(-W / 2, y0, 0.5, W / 2, BACK, 0.52, M["caisse"], 0.003)
    for x0, x1 in ((-W / 2 + 0.02, -0.31), (-0.29, 0.29), (0.31, W / 2 - 0.02)):
        shelves_with_books(p, x0, x1, y0, [0.082, 0.52, H - 0.03], seed=int((x0 + 1) * 100))
    vase(p, -0.6, BACK - 0.18, H)
    for k in range(3):
        p.box(0.3, BACK - 0.3, H + k * 0.04, 0.55, BACK - 0.08, H + (k + 1) * 0.04 - 0.003, BOOKS[k], 0.0)


def l_scandinave(p, M):
    # Scandinave : montants de bois, tablettes, deux tiroirs en bas, pieds fuselés.
    W, D, H = 0.85, 0.36, 1.85
    y0 = carcass(p, M, W, D, H, legs=0.15)
    tapered_legs(p, W, D, 0.16, M["caisse"])
    drawer_fronts(p, M, -W / 2 + 0.022, W / 2 - 0.022, y0, 0.17, 0.42, 1, "gorge", cols=2)
    levels = [0.42, 0.78, 1.14, 1.5, H - 0.022]
    for z in levels[:-1]:
        p.box(-W / 2 + 0.02, y0, z, W / 2 - 0.02, BACK, z + 0.02, M["caisse"], 0.003)
    shelves_with_books(p, -W / 2 + 0.03, W / 2 - 0.03, y0, [z + 0.02 for z in levels[:-1]] + [H - 0.022], seed=29)


def l_industrielle(p, M):
    # Tubes noirs et planches : montants en tube, raccords, quatre planches épaisses.
    W, D, H = 1.0, 0.32, 1.85
    for sx in (-1, 1):
        for y in (BACK - D + 0.04, BACK - 0.04):
            p.cylinder(sx * (W / 2 - 0.06), y, 0.0, H, 0.016, 0.016, M["poignee"], 12)
            p.cylinder(sx * (W / 2 - 0.06), y, 0.0, 0.015, 0.04, 0.04, M["poignee"], 16)
    levels = [0.15, 0.58, 1.01, 1.44, 1.83]
    for z in levels:
        p.box(-W / 2, BACK - D, z - 0.04, W / 2, BACK, z, M["caisse"], 0.006)
        for sx in (-1, 1):
            for y in (BACK - D + 0.04, BACK - 0.04):
                p.cylinder(sx * (W / 2 - 0.06), y, z - 0.06, z - 0.04, 0.024, 0.024, M["poignee"], 12)
    for k, (z, t) in enumerate(zip(levels, levels[1:])):
        books(p, -W / 2 + 0.1, W / 2 - 0.1 - (0.2 if k % 2 else 0.0), BACK - D, BACK, z, t - z - 0.08, 41 + k * 7, -0.1 if k == 2 else None)
        if k % 2:
            vase(p, W / 2 - 0.2, BACK - D / 2, z, "MEUBLE_peint_terracotta")


def l_arche(p, M):
    # Laquée à sommet en arche, fond de couleur, tablettes fines.
    W, D, H = 0.85, 0.34, 2.0
    y0 = BACK - D
    n = 18
    outer = [(-W / 2, 0.0)] + [(-W / 2 * math.cos(math.pi * k / n), H - W / 2 + W / 2 * math.sin(math.pi * k / n)) for k in range(n + 1)] + [(W / 2, 0.0)]
    lits._panel(p, outer, BACK - 0.006, 0.012, M["interieur"])
    for (xa, za), (xb, zb) in zip(outer[1:-1], outer[2:-1]):
        p.bar((xa, (y0 + BACK) / 2, za), (xb, (y0 + BACK) / 2, zb), 0.02, M["caisse"], 6)
    for sx in (-1, 1):
        p.box(sx * W / 2 - 0.02, y0, 0.0, sx * W / 2 + 0.02, BACK, H - W / 2, M["caisse"], 0.004)
    p.box(-W / 2, y0, 0.0, W / 2, BACK, 0.06, M["caisse"], 0.004)
    levels = [0.06, 0.45, 0.84, 1.23, 1.55]
    for z in levels[1:]:
        p.box(-W / 2 + 0.02, y0, z, W / 2 - 0.02, BACK, z + 0.02, M["caisse"], 0.003)
    shelves_with_books(p, -W / 2 + 0.03, W / 2 - 0.03, y0, [levels[0]] + [z + 0.02 for z in levels[1:]], seed=53)
    vase(p, 0.0, (y0 + BACK) / 2, 1.57)


def l_vitree(p, M):
    # Bibliothèque vitrée : partie haute à portes de verre (pièces à part), partie basse à portes pleines.
    W, D, H = 0.95, 0.4, 2.0
    y0 = carcass(p, M, W, D, H, base=0.08, cornice=True)
    p.box(-W / 2 + 0.02, y0 - 0.04, 0.8, W / 2 - 0.02, BACK, 0.83, M["caisse"], 0.004)   # ressaut
    levels = [0.83, 1.2, 1.58, H - 0.022]
    for z in levels[1:-1]:
        p.box(-W / 2 + 0.02, y0, z, W / 2 - 0.02, BACK, z + 0.02, M["caisse"], 0.003)
    shelves_with_books(p, -W / 2 + 0.03, W / 2 - 0.03, y0, [0.83, 1.22, 1.6, H - 0.022], seed=61, deco=False)
    for x0, x1, left in ((-W / 2 + 0.02, 0.0, True), (0.0, W / 2 - 0.02, False)):
        p.box(x0 + 0.003, y0 - 0.02, 0.1, x1 - 0.003, y0, 0.78, M["facade"], 0.006)
        p.box(x0 + 0.05, y0 - 0.026, 0.16, x1 - 0.05, y0 - 0.02, 0.72, M["facade"], 0.01)
        hx = x1 - 0.05 if left else x0 + 0.05
        p.sphere(hx, y0 - 0.04, 0.6, 0.016, M["poignee"], 1.0, 12)
    return {"parts": [door(p, "door_left", -W / 2 + 0.02, 0.0, y0, 0.84, H - 0.03, M, True, glass=True, knob=True),
                      door(p, "door_right", 0.0, W / 2 - 0.02, y0, 0.84, H - 0.03, M, False, glass=True, knob=True)]}


def l_anglaise(p, M):
    # Grande bibliothèque à l'anglaise (deux cases) : corniche, pilastres, échelle de laiton sur sa barre.
    W, D, H = 1.8, 0.4, 2.2
    y0 = carcass(p, M, W, D, H, base=0.1, cornice=True)
    for x in (-0.3, 0.3):
        p.box(x - 0.02, y0, 0.1, x + 0.02, BACK, H, M["caisse"], 0.003)
    for x in (-W / 2 + 0.01, -0.3, 0.3, W / 2 - 0.01):
        p.box(x - 0.03, y0 - 0.02, 0.1, x + 0.03, y0, H, M["caisse"], 0.006)
    levels = [0.12, 0.5, 0.88, 1.26, 1.64, H - 0.022]
    for z in levels[1:-1]:
        p.box(-W / 2 + 0.02, y0, z, W / 2 - 0.02, BACK, z + 0.022, M["caisse"], 0.003)
    for x0, x1 in ((-W / 2 + 0.04, -0.32), (-0.28, 0.28), (0.32, W / 2 - 0.04)):
        shelves_with_books(p, x0, x1, y0, [levels[0]] + [z + 0.022 for z in levels[1:-1]] + [H - 0.022], seed=int((x0 + 2) * 37))
    p.bar((-W / 2, y0 - 0.06, H - 0.12), (W / 2, y0 - 0.06, H - 0.12), 0.012, M["poignee"], 12)   # barre de l'échelle
    for sx in (-1, 1):
        p.bar((0.45 + sx * 0.18, y0 - 0.06, H - 0.12), (0.45 + sx * 0.2, y0 - 0.45, 0.0), 0.014, M["poignee"], 10)
    for k in range(7):
        z = 0.25 + k * 0.27
        f = 1 - z / (H - 0.12)
        p.bar((0.27, y0 - 0.06 - 0.39 * f, z), (0.63, y0 - 0.06 - 0.39 * f, z), 0.01, M["poignee"], 8)


def l_mural(p, M):
    # Bibliothèque murale : deux cases de large, colonnes de tablettes, portes basses (fixes) à gorge.
    W, D, H = 1.9, 0.38, 2.1
    y0 = carcass(p, M, W, D, H, base=0.08)
    cols = [-W / 2 + 0.022 + k * (W - 0.044) / 4 for k in range(5)]
    for x in cols[1:-1]:
        p.box(x - 0.01, y0, 0.08, x + 0.01, BACK, H, M["caisse"], 0.002)
    p.box(-W / 2 + 0.02, y0, 0.7, W / 2 - 0.02, BACK, 0.72, M["caisse"], 0.003)
    for k in range(4):
        p.box(cols[k] + 0.004, y0 - 0.02, 0.09, cols[k + 1] - 0.004, y0, 0.69, M["facade"], 0.005)
        p.box(cols[k] + 0.02, y0 - 0.021, 0.66, cols[k + 1] - 0.02, y0 - 0.014, 0.69, "CITY_dark", 0.002)
        levels = [0.72, 1.06, 1.4, 1.74, H - 0.022]
        for z in levels[1:-1]:
            p.box(cols[k] + 0.01, y0, z, cols[k + 1] - 0.01, BACK, z + 0.02, M["caisse"], 0.003)
        shelves_with_books(p, cols[k] + 0.02, cols[k + 1] - 0.02, y0, [0.72] + [z + 0.02 for z in levels[1:-1]] + [H - 0.022],
                           seed=71 + k * 11)


# ----------------------------------------------------------------------------------------------- la gamme
V = lits.V
P = "MEUBLE_peint_"
B = "MEUBLE_bois_"
NOIR, CHROME, LAITON = "MEUBLE_metal_noir", "MEUBLE_metal_chrome", "MEUBLE_metal_laiton"


def S(vid, swatch, caisse, facade=None, poignee=NOIR, **extra):
    return V(vid, swatch, caisse=caisse, facade=facade or caisse, poignee=poignee, **extra)


WARDROBES = {
    "wardrobe_penderie": ("Penderie ouverte", "Portant en tube, tablette haute, chaussures.", 15000, 2, a_penderie, [
        S("noir_mat", "#1C1C1D", NOIR, B + "chene"), S("blanc", "#F1EFEA", "MEUBLE_metal_blanc", P + "blanc"),
        S("laiton", "#D4B278", LAITON, B + "noyer_fume")], ("Open clothes rail", "Tube rail, top shelf, shoes.")),
    "wardrobe_basique": ("Armoire deux portes", "Penderie et étagère, poignées barres.", 30000, 1, a_basique, [
        S("blanc", "#F1EFEA", P + "blanc"), S("chene", "#C69C6D", B + "chene"), S("gris_perle", "#C2C2C0", P + "gris_perle")],
                         ("Two-door wardrobe", "Hanging rail and shelf, bar handles.")),
    "wardrobe_enfant": ("Armoire d'enfant", "Petite, pastel, fronton arrondi et boutons ronds.", 50000, 1, a_enfant, [
        S("rose_pale", "#EDCCC7", P + "rose_pale", poignee=P + "blanc"), S("vert_amande", "#B8D1AD", P + "vert_amande", poignee=P + "blanc"),
        S("bleu_layette", "#BDD4EB", P + "bleu_layette", poignee=P + "blanc")], ("Child's wardrobe", "Small, pastel, arched top and round knobs.")),
    "wardrobe_scandinave": ("Armoire scandinave", "Deux portes à gorge sur pieds fuselés.", 70000, 1, a_scandinave, [
        S("chene", "#C69C6D", B + "chene"), S("blanc_chene", "#F1EFEA", B + "chene", P + "blanc"), S("noyer_fume", "#5B4232", B + "noyer_fume")],
                            ("Scandinavian wardrobe", "Two handleless doors on tapered legs.")),
    "wardrobe_rotin": ("Armoire cannée", "Portes en cannage, cadre en bois, boutons de laiton.", 110000, 1, a_rotin, [
        S("chene", "#C69C6D", B + "chene", poignee=LAITON), S("noir_mat", "#1C1C1D", P + "noir_mat", poignee=LAITON),
        S("blanc", "#F1EFEA", P + "blanc", poignee=LAITON)], ("Cane wardrobe", "Cane doors, wooden frame, brass knobs.")),
    "wardrobe_miroir": ("Armoire à miroir", "Trois portes dont un miroir, deux tiroirs.", 120000, 2, a_miroir, [
        S("blanc", "#F1EFEA", P + "blanc", poignee=CHROME), S("chene", "#C69C6D", B + "chene"), S("anthracite", "#333537", P + "anthracite", poignee=CHROME)],
                        ("Mirrored wardrobe", "Three doors including a mirror, two drawers.")),
    "wardrobe_laque": ("Armoire laquée", "Trois portes sans poignée, socle en retrait.", 150000, 2, a_laque, [
        S("blanc", "#F1EFEA", P + "blanc"), S("sauge", "#9DB29D", P + "sauge"), S("noir_mat", "#1C1C1D", P + "noir_mat")],
                       ("Lacquered wardrobe", "Three handleless doors, recessed plinth.")),
    "wardrobe_ancienne": ("Armoire ancienne", "Corniche moulurée, portes à panneaux, pieds tournés.", 180000, 2, a_ancienne, [
        S("merisier", "#9A5B3B", B + "merisier", poignee=LAITON), S("chene", "#C69C6D", B + "chene", poignee=LAITON),
        S("blanc_laiton", "#EDE8DC", P + "creme", poignee=LAITON)], ("Antique wardrobe", "Moulded cornice, panelled doors, turned feet.")),
    "wardrobe_vitree": ("Armoire vitrée", "Cadre noir, portes de verre, intérieur bois éclairé.", 220000, 2, a_vitree, [
        S("noir_chene", "#1C1C1D", NOIR, interieur=B + "chene"), S("noir_noyer", "#1C1C1D", NOIR, interieur=B + "noyer_fume"),
        S("laiton", "#D4B278", LAITON, interieur=B + "chene_blanchi")], ("Glass wardrobe", "Black frame, glass doors, lit wooden interior.")),
    "wardrobe_luxe": ("Grand dressing", "Noyer, quatre portes à panneaux, tiroirs, éclairage intérieur.", 350000, 3, a_luxe, [
        S("noyer_laiton", "#5B4232", B + "noyer_fume", poignee=LAITON), S("chene", "#C69C6D", B + "chene", poignee=LAITON),
        S("blanc_laiton", "#F1EFEA", P + "blanc", poignee=LAITON)], ("Walk-in wardrobe", "Walnut, four panelled doors, drawers, interior lighting.")),
}

DRESSERS = {
    "dresser_basique": ("Commode simple", "Trois tiroirs, poignées barres.", 15000, 1, c_basique, [
        S("blanc", "#F1EFEA", P + "blanc"), S("chene", "#C69C6D", B + "chene"), S("gris_perle", "#C2C2C0", P + "gris_perle")],
                        ("Simple chest of drawers", "Three drawers, bar handles.")),
    "dresser_scandinave": ("Commode scandinave", "Pieds fuselés, tiroirs à gorge.", 35000, 1, c_scandinave, [
        S("chene", "#C69C6D", B + "chene"), S("blanc_chene", "#F1EFEA", B + "chene", P + "blanc"), S("noyer_fume", "#5B4232", B + "noyer_fume")],
                           ("Scandinavian chest", "Tapered legs, handleless drawers.")),
    "dresser_chiffonnier": ("Chiffonnier", "Haut et étroit, six petits tiroirs.", 45000, 1, c_chiffonnier, [
        S("blanc", "#F1EFEA", P + "blanc", poignee=LAITON), S("merisier", "#9A5B3B", B + "merisier", poignee=LAITON),
        S("sauge", "#9DB29D", P + "sauge", poignee=LAITON)], ("Tall chest", "Tall and narrow, six small drawers.")),
    "dresser_enfant": ("Commode à langer", "Pastel, trois tiroirs, plan à langer.", 50000, 1, c_enfant, [
        S("rose_pale", "#EDCCC7", P + "rose_pale", poignee=P + "blanc"), S("vert_amande", "#B8D1AD", P + "vert_amande", poignee=P + "blanc"),
        S("bleu_layette", "#BDD4EB", P + "bleu_layette", poignee=P + "blanc")], ("Changing chest", "Pastel, three drawers, changing top.")),
    "dresser_rotin": ("Commode cannée", "Façades en cannage, boutons de laiton.", 60000, 1, c_rotin, [
        S("chene", "#C69C6D", B + "chene", poignee=LAITON), S("noir_mat", "#1C1C1D", P + "noir_mat", poignee=LAITON),
        S("blanc", "#F1EFEA", P + "blanc", poignee=LAITON)], ("Cane chest", "Cane fronts, brass knobs.")),
    "dresser_industrielle": ("Casiers d'atelier", "Neuf tiroirs en métal à porte-étiquette.", 80000, 1, c_industrielle, [
        S("vert_atelier", "#33543F", P + "vert_foret", poignee="MEUBLE_metal_inox"), S("gris_perle", "#8C8D8F", "MEUBLE_metal_gris", poignee="MEUBLE_metal_inox"),
        S("noir_mat", "#1C1C1D", P + "noir_mat", poignee=LAITON)], ("Workshop drawers", "Nine metal drawers with label holders.")),
    "dresser_large": ("Grande commode", "Six tiroirs sur deux colonnes.", 90000, 2, c_large, [
        S("blanc", "#F1EFEA", P + "blanc"), S("chene", "#C69C6D", B + "chene"), S("noyer_fume", "#5B4232", B + "noyer_fume", poignee=LAITON)],
                      ("Wide chest of drawers", "Six drawers in two columns.")),
    "dresser_laque": ("Commode cannelée", "Laque à façade cannelée, pieds et filet de laiton.", 120000, 2, c_laque, [
        S("blanc_laiton", "#F1EFEA", P + "blanc", poignee=LAITON), S("terracotta", "#B86B52", P + "terracotta", poignee=LAITON),
        S("noir_mat", "#1C1C1D", P + "noir_mat", poignee=LAITON)], ("Fluted chest", "Fluted lacquer front, brass legs and inlay.")),
    "dresser_galbee": ("Commode galbée", "Façade bombée, pieds cambrés, dessus de marbre.", 140000, 2, c_galbee, [
        S("merisier", "#9A5B3B", B + "merisier", poignee=LAITON, plateau="MEUBLE_ceramique_marbre"),
        S("noyer_laiton", "#5B4232", B + "noyer_fume", poignee=LAITON, plateau="MEUBLE_ceramique_marbre_gris"),
        S("blanc_laiton", "#EDE8DC", P + "creme", poignee=LAITON, plateau="MEUBLE_ceramique_marbre")], ("Bombé chest", "Curved front, cabriole legs, marble top.")),
    "dresser_marbre": ("Commode à dessus de marbre", "Quatre tiroirs à gorge, marbre épais, socle de métal.", 200000, 2, c_marbre, [
        S("chene", "#C69C6D", B + "chene", plateau="MEUBLE_ceramique_marbre"),
        S("noir_mat", "#1C1C1D", P + "noir_mat", poignee=LAITON, plateau="MEUBLE_ceramique_marbre_vert"),
        S("noyer_fume", "#5B4232", B + "noyer_fume", plateau="MEUBLE_ceramique_marbre_gris")], ("Marble-top chest", "Four handleless drawers, thick marble, metal base.")),
}

BOOKSHELVES = {
    "bookshelf_echelle": ("Étagère échelle", "Appuyée au mur, tablettes de plus en plus étroites.", 12000, 1, l_echelle, [
        S("chene", "#C69C6D", B + "chene"), S("blanc", "#F1EFEA", P + "blanc"), S("noir_mat", "#1C1C1D", P + "noir_mat")],
                          ("Ladder shelf", "Leaning on the wall, narrowing shelves.")),
    "bookshelf_metal": ("Étagère métallique", "Cornières et tôle, livres et boîtes.", 20000, 1, l_metal, [
        S("noir_mat", "#1C1C1D", NOIR), S("blanc", "#F1EFEA", "MEUBLE_metal_blanc"), S("vert_atelier", "#33543F", P + "vert_foret")],
                        ("Metal shelving", "Angles and sheet steel, books and boxes.")),
    "bookshelf_cubes": ("Étagère à cases", "Seize cases : livres, paniers, objets.", 35000, 1, l_cubes, [
        S("blanc", "#F1EFEA", P + "blanc"), S("chene", "#C69C6D", B + "chene"), S("noir_mat", "#1C1C1D", P + "noir_mat")],
                        ("Cube shelf", "Sixteen cubes: books, baskets, objects.")),
    "bookshelf_basse": ("Bibliothèque basse", "Longue et basse, le dessus sert de console.", 45000, 2, l_basse, [
        S("chene", "#C69C6D", B + "chene"), S("blanc", "#F1EFEA", P + "blanc"), S("noyer_fume", "#5B4232", B + "noyer_fume")],
                        ("Low bookcase", "Long and low, the top doubles as a console.")),
    "bookshelf_scandinave": ("Bibliothèque scandinave", "Pieds fuselés, deux tiroirs, quatre tablettes.", 60000, 1, l_scandinave, [
        S("chene", "#C69C6D", B + "chene"), S("blanc_chene", "#F1EFEA", B + "chene", P + "blanc"), S("noyer_fume", "#5B4232", B + "noyer_fume")],
                             ("Scandinavian bookcase", "Tapered legs, two drawers, four shelves.")),
    "bookshelf_industrielle": ("Bibliothèque tubes et planches", "Tubes noirs et planches épaisses.", 90000, 1, l_industrielle, [
        S("noir_chene", "#C69C6D", B + "chene", poignee=NOIR), S("noir_noyer", "#5B4232", B + "noyer_fume", poignee=NOIR),
        S("laiton", "#D4B278", B + "chene_blanchi", poignee=LAITON)], ("Pipe and plank bookcase", "Black pipes and thick planks.")),
    "bookshelf_arche": ("Bibliothèque arche", "Laque, sommet en arche, fond de couleur.", 110000, 1, l_arche, [
        S("blanc", "#F1EFEA", P + "blanc", interieur=P + "terracotta"), S("sauge", "#9DB29D", P + "sauge", interieur=P + "blanc"),
        S("bleu_nuit", "#24324F", P + "bleu_nuit", interieur=P + "creme")], ("Arched bookcase", "Lacquer, arched top, coloured back.")),
    "bookshelf_vitree": ("Bibliothèque vitrée", "Haut vitré, portes pleines en bas, corniche.", 130000, 1, l_vitree, [
        S("merisier", "#9A5B3B", B + "merisier", poignee=LAITON), S("noyer_fume", "#5B4232", B + "noyer_fume", poignee=LAITON),
        S("blanc_laiton", "#EDE8DC", P + "creme", poignee=LAITON)], ("Glazed bookcase", "Glazed top, solid doors below, cornice.")),
    "bookshelf_anglaise": ("Bibliothèque à l'anglaise", "Deux cases, pilastres, corniche et échelle de laiton.", 240000, 2, l_anglaise, [
        S("noyer_laiton", "#5B4232", B + "noyer_fume", poignee=LAITON), S("vert_foret", "#2F4A39", P + "vert_foret", poignee=LAITON),
        S("blanc_laiton", "#EDE8DC", P + "creme", poignee=LAITON)], ("Library bookcase", "Two cells, pilasters, cornice and brass ladder.")),
}

BOOKSHELVES["bookshelf_mural"] = ("Bibliothèque murale", "Toute en largeur sur deux cases, cases ouvertes et portes basses.", 160000, 2,
                                  l_mural, [S("blanc", "#F1EFEA", P + "blanc"), S("chene", "#C69C6D", B + "chene"),
                                         S("anthracite", "#333537", P + "anthracite")],
                                  ("Wall bookcase", "Two cells wide, open shelves and low doors."))


def resolve(roles):
    m = {"caisse": B + "chene", "facade": B + "chene", "poignee": NOIR, "interieur": B + "chene",
         "plateau": "MEUBLE_ceramique_marbre"}
    m.update(roles)
    return m


def catalog():
    out = {}
    families = ((WARDROBES, "bedroom", "change_outfit", "#E4D6F2", "wardrobe"),
                (DRESSERS, "bedroom", "change_outfit", "#A9DCC4", "dresser"),
                (BOOKSHELVES, "living", "read", "#B9835A", "bookshelf"))
    for table, category, actions, color, size in families:
        for fid, (name, desc, price, w, fn, variants, en) in table.items():
            out[fid] = {"name": name, "description": desc, "price": price, "w": w, "d": 1, "category": category,
                        "attrs": [("actions", actions)], "color": color, "variants": variants, "build": fn,
                        "resolve": resolve, "en": en, "style": fid, "size": size}
    return out
