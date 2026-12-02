"""Gamme de lampadaires de Vivance (une case), chacun en plusieurs coloris.

Format commun des gammes (tools/blender/gammes.py). Abat-jour, globes et diffuseurs en matières LAMPE_* : le moteur les
fait briller quand la lampe est allumée (SkinnedModel Material::lampShade, LotView::setLitFurniture). Meuble centré.
Repère : X largeur, -Y = devant, Z en haut, sol à 0, en mètres.
"""
import math

import lits

MATERIALS = {
    "LAMPE_papier": ((0.98, 0.95, 0.88), None, 1.0),
    "LAMPE_opaline": ((0.97, 0.96, 0.93), None, 1.0),
    "LAMPE_lin_sable": ((1.0, 1.0, 1.0), "rough_linen.jpg", 0.5, (0.86, 0.79, 0.66)),
    "LAMPE_lin_sauge": ((1.0, 1.0, 1.0), "rough_linen.jpg", 0.5, (0.7, 0.77, 0.68)),
    "LAMPE_lin_terracotta": ((1.0, 1.0, 1.0), "rough_linen.jpg", 0.5, (0.84, 0.55, 0.42)),
    "LAMPE_lin_noir": ((1.0, 1.0, 1.0), "rough_linen.jpg", 0.5, (0.18, 0.18, 0.19)),
    "LAMPE_osier": ((1.0, 1.0, 1.0), "hessian_230.jpg", 0.12, (0.8, 0.66, 0.46)),
    "LAMPE_osier_blanc": ((1.0, 1.0, 1.0), "hessian_230.jpg", 0.12, (0.92, 0.9, 0.84)),
    "LAMPE_ambre": ((0.95, 0.72, 0.42), None, 1.0),
    "LAMPE_fumee": ((0.55, 0.5, 0.46), None, 1.0),
}

FINISHES = {
    "papier_blanc": ("Papier blanc", "White paper"), "opaline_laiton": ("Opaline et laiton", "Opal glass and brass"),
    "opaline_chrome": ("Opaline et chrome", "Opal glass and chrome"), "ambre_laiton": ("Verre ambré et laiton", "Amber glass and brass"),
    "fumee_noir": ("Verre fumé et noir", "Smoked glass and black"), "lin_sable_noir": ("Lin sable et noir", "Sand linen and black"),
    "lin_sauge_laiton": ("Lin sauge et laiton", "Sage linen and brass"), "lin_terracotta_chene": ("Lin terracotta et chêne", "Terracotta linen and oak"),
    "lin_noir_laiton": ("Lin noir et laiton", "Black linen and brass"), "marbre_noir_dome": ("Marbre et dôme noir", "Marble and black dome"),
    "marbre_chrome_dome": ("Marbre et dôme chromé", "Marble and chrome dome"), "marbre_laiton_dome": ("Marbre et dôme laiton", "Marble and brass dome"),
}


def stem(p, z0, z1, mat, r=0.011):
    p.cylinder(0.0, 0.0, z0, z1, r, r, mat, 12)


def disc_base(p, mat, r=0.15, h=0.025):
    p.cylinder(0.0, 0.0, 0.0, h, r, r * 0.94, mat, 32)


def drum(p, z0, z1, r0, r1, mat, rim=None):
    """Abat-jour (tronc de cône) et ses deux joncs."""
    p.cylinder(0.0, 0.0, z0, z1, r0, r1, mat, 40)
    if rim:
        for z, r in ((z0, r0), (z1, r1)):
            p.cylinder(0.0, 0.0, z - 0.004, z + 0.004, r + 0.003, r + 0.003, rim, 40)


# ----------------------------------------------------------------------------------------------- modèles
def l_simple(p, M):
    # Simple : socle rond, tige fine, abat-jour cylindrique.
    disc_base(p, M["metal"])
    stem(p, 0.025, 1.42, M["metal"])
    drum(p, 1.28, 1.6, 0.18, 0.18, M["abat"])


def l_papier(p, M):
    # Lanterne de papier : sphère côtelée sur une tige.
    disc_base(p, M["metal"], 0.13)
    stem(p, 0.025, 1.2, M["metal"], 0.008)
    bm = p.sphere(0.0, 0.0, 1.42, 0.24, M["abat"], 1.0, 32)
    for v in bm.verts:   # côtes horizontales
        k = math.sin((v.co.z - 1.42) / 0.24 * math.pi * 7)
        f = 1.0 + 0.02 * k
        v.co.x *= f
        v.co.y *= f


def l_trepied(p, M):
    # Trépied en bois, abat-jour tambour.
    for k in range(3):
        a = 2 * math.pi * k / 3 + math.pi / 2
        p.bar((0.32 * math.cos(a), 0.32 * math.sin(a), 0.0), (0.03 * math.cos(a), 0.03 * math.sin(a), 1.22), 0.016, M["bois"], 12)
    p.cylinder(0.0, 0.0, 1.18, 1.26, 0.035, 0.03, M["metal"], 16)
    drum(p, 1.22, 1.55, 0.26, 0.24, M["abat"], M["metal"])


def l_liseuse(p, M):
    # Liseuse : tige, bras orientable, petite tête en métal tournée vers le fauteuil.
    disc_base(p, M["metal"], 0.13, 0.03)
    stem(p, 0.03, 1.3, M["metal"], 0.01)
    p.sphere(0.0, 0.0, 1.3, 0.018, M["metal"], 1.0, 12)
    p.bar((0.0, 0.0, 1.3), (0.0, -0.3, 1.42), 0.009, M["metal"], 10)
    p.cylinder(0.0, -0.36, 1.32, 1.44, 0.07, 0.035, M["metal"], 24)
    p.cylinder(0.0, -0.36, 1.318, 1.322, 0.066, 0.066, M["abat"], 24)


def l_rotin(p, M):
    # Rotin : abat-jour conique tressé sur trépied fin en bois.
    for k in range(3):
        a = 2 * math.pi * k / 3
        p.bar((0.26 * math.cos(a), 0.26 * math.sin(a), 0.0), (0.02 * math.cos(a), 0.02 * math.sin(a), 1.3), 0.012, M["bois"], 10)
    p.cylinder(0.0, 0.0, 1.18, 1.52, 0.3, 0.06, M["abat"], 40)


def l_colonne(p, M):
    # Colonne : grand cylindre de tissu lumineux sur un socle carré.
    p.box(-0.17, -0.17, 0.0, 0.17, 0.17, 0.04, M["metal"], 0.006)
    p.cylinder(0.0, 0.0, 0.04, 1.4, 0.13, 0.13, M["abat"], 40)
    p.cylinder(0.0, 0.0, 1.4, 1.42, 0.135, 0.135, M["metal"], 40)
    for k in range(4):
        a = math.pi / 2 * k + math.pi / 4
        p.cylinder(0.13 * math.cos(a), 0.13 * math.sin(a), 0.04, 1.4, 0.006, 0.006, M["metal"], 8)


def l_globe(p, M):
    # Globe d'opaline sur tige de laiton, rosace et socle épais.
    disc_base(p, M["metal"], 0.16, 0.035)
    stem(p, 0.035, 1.38, M["metal"], 0.012)
    p.cylinder(0.0, 0.0, 1.36, 1.42, 0.06, 0.05, M["metal"], 24)
    p.sphere(0.0, 0.0, 1.56, 0.17, M["abat"], 1.0, 32)


def l_projecteur(p, M):
    # Projecteur de cinéma sur trépied métal : corps cylindrique, volets, poignée.
    for k in range(3):
        a = 2 * math.pi * k / 3 + math.pi / 2
        p.bar((0.36 * math.cos(a), 0.36 * math.sin(a), 0.0), (0.0, 0.0, 0.9), 0.014, M["metal"], 10)
        p.sphere(0.36 * math.cos(a), 0.36 * math.sin(a), 0.01, 0.02, "CITY_dark", 1.0, 10)
    stem(p, 0.9, 1.35, M["metal"], 0.016)
    for sx in (-1, 1):   # étrier
        p.bar((sx * 0.17, 0.0, 1.35), (sx * 0.17, 0.0, 1.5), 0.01, M["metal"], 8)
    p.bar((-0.17, 0.0, 1.35), (0.17, 0.0, 1.35), 0.01, M["metal"], 8)
    p.bar((0.0, 0.18, 1.5), (0.0, -0.12, 1.5), 0.15, M["corps"], 28)
    p.bar((0.0, -0.12, 1.5), (0.0, -0.13, 1.5), 0.13, M["abat"], 28)
    for sx in (-1, 1):   # volets
        p.box(sx * 0.15, -0.2, 1.38, sx * 0.152, -0.12, 1.62, M["corps"], 0.002)


def l_arc(p, M):
    # Arc : socle de marbre, grande tige en arc, dôme métallique.
    p.box(-0.17, -0.12, 0.0, 0.17, 0.2, 0.2, M["socle"], 0.01)
    ctrl = ((0.0, 0.04, 0.2), (0.0, 0.04, 1.7), (0.0, -0.05, 2.25), (0.0, -0.75, 1.98))   # courbe de Bézier
    n = 20
    pts = []
    for k in range(n + 1):
        t = k / n
        w = ((1 - t) ** 3, 3 * t * (1 - t) ** 2, 3 * t * t * (1 - t), t ** 3)
        pts.append(tuple(sum(w[i] * ctrl[i][c] for i in range(4)) for c in range(3)))
    for a, b in zip(pts, pts[1:]):
        p.bar(a, b, 0.012, M["metal"], 10)
    x, y, z = pts[-1]
    p.cylinder(x, y, z - 0.2, z, 0.2, 0.04, M["dome"], 40)
    p.cylinder(x, y, z - 0.202, z - 0.198, 0.19, 0.19, M["abat"], 40)


def l_luxe(p, M):
    # Laiton et marbre : socle de marbre, tige à bagues, abat-jour plissé, deux tirettes.
    p.cylinder(0.0, 0.0, 0.0, 0.06, 0.17, 0.17, M["socle"], 40)
    stem(p, 0.06, 1.45, M["metal"], 0.013)
    for z in (0.35, 0.7, 1.05):
        p.cylinder(0.0, 0.0, z - 0.015, z + 0.015, 0.022, 0.022, M["metal"], 16)
    n = 24
    for k in range(n):   # plis de l'abat-jour : nervures le long du cône
        a = 2 * math.pi * k / n
        p.bar((0.272 * math.cos(a), 0.272 * math.sin(a), 1.3), (0.172 * math.cos(a), 0.172 * math.sin(a), 1.62), 0.006, M["abat"], 6)
    drum(p, 1.3, 1.62, 0.27, 0.17, M["abat"], M["metal"])
    for x in (-0.05, 0.05):
        p.bar((x, 0.0, 1.32), (x, 0.0, 1.1), 0.003, M["metal"], 6)
        p.sphere(x, 0.0, 1.09, 0.012, M["metal"], 1.0, 10)


# ----------------------------------------------------------------------------------------------- la gamme
V = lits.V
NOIR, CHROME, LAITON, BLANC = "MEUBLE_metal_noir", "MEUBLE_metal_chrome", "MEUBLE_metal_laiton", "MEUBLE_metal_blanc"
B = "MEUBLE_bois_"
MARBLE = "MEUBLE_ceramique_marbre"


def L(vid, swatch, abat, metal=NOIR, **extra):
    return V(vid, swatch, abat=abat, metal=metal, **extra)


LAMPS = {
    "floor_lamp_simple": ("Lampadaire simple", "Tige fine et abat-jour cylindrique.", 8000, l_simple, [
        L("lin_sable_noir", "#D9C8A8", "LAMPE_lin_sable"), L("blanc", "#F1EFEA", "LAMPE_papier", BLANC),
        L("lin_terracotta_chene", "#D68C6B", "LAMPE_lin_terracotta", LAITON)], ("Simple floor lamp", "Slim stem and a cylinder shade.")),
    "floor_lamp_papier": ("Lanterne de papier", "Une sphère de papier côtelé sur une tige.", 15000, l_papier, [
        L("papier_blanc", "#FAF3E1", "LAMPE_papier"), L("blanc", "#F1EFEA", "LAMPE_papier", BLANC),
        L("ambre_laiton", "#F2B86B", "LAMPE_ambre", LAITON)], ("Paper lantern", "A ribbed paper sphere on a stem.")),
    "floor_lamp_trepied": ("Lampadaire trépied", "Trois pieds de bois, abat-jour tambour.", 25000, l_trepied, [
        L("chene", "#C69C6D", "LAMPE_lin_sable", LAITON, bois=B + "chene"), L("noyer_fume", "#5B4232", "LAMPE_lin_sable", NOIR, bois=B + "noyer_fume"),
        L("lin_sauge_laiton", "#B3C4AD", "LAMPE_lin_sauge", LAITON, bois=B + "chene_blanchi")], ("Tripod floor lamp", "Three wooden legs, drum shade.")),
    "floor_lamp_liseuse": ("Liseuse", "Bras orientable et petite tête de métal pour lire.", 35000, l_liseuse, [
        L("noir_mat", "#1C1C1D", "LAMPE_opaline", NOIR), L("laiton", "#D4B278", "LAMPE_opaline", LAITON),
        L("blanc", "#F1EFEA", "LAMPE_opaline", BLANC)], ("Reading lamp", "Adjustable arm and a small metal head for reading.")),
    "floor_lamp_rotin": ("Lampadaire en rotin", "Abat-jour conique tressé sur trépied fin.", 40000, l_rotin, [
        L("osier_naturel", "#C7A370", "LAMPE_osier", bois=B + "teck"), L("osier_blanc", "#EAE6DA", "LAMPE_osier_blanc", bois=B + "chene_blanchi"),
        L("noir_chene", "#3B3330", "LAMPE_osier", bois=B + "chene_noir")], ("Rattan floor lamp", "Woven cone shade on a slim tripod.")),
    "floor_lamp_colonne": ("Lampe colonne", "Grand cylindre de tissu lumineux.", 50000, l_colonne, [
        L("lin_sable_noir", "#D9C8A8", "LAMPE_lin_sable"), L("papier_blanc", "#FAF3E1", "LAMPE_papier", BLANC),
        L("lin_noir_laiton", "#2E2E30", "LAMPE_lin_noir", LAITON)], ("Column lamp", "Tall glowing fabric cylinder.")),
    "floor_lamp_projecteur": ("Projecteur de cinéma", "Projecteur à volets sur trépied métal.", 60000, l_projecteur, [
        L("noir_mat", "#1C1C1D", "LAMPE_opaline", NOIR, corps="MEUBLE_peint_noir_mat"),
        L("chrome", "#C9CBCF", "LAMPE_opaline", CHROME, corps="MEUBLE_metal_chrome"),
        L("laiton", "#D4B278", "LAMPE_opaline", LAITON, corps="MEUBLE_metal_laiton")], ("Film spotlight", "Barn-door spotlight on a metal tripod.")),
    "floor_lamp_globe": ("Lampadaire globe", "Globe d'opaline sur une tige à rosace.", 70000, l_globe, [
        L("opaline_laiton", "#F4F1EA", "LAMPE_opaline", LAITON), L("opaline_chrome", "#F4F1EA", "LAMPE_opaline", CHROME),
        L("fumee_noir", "#8C8075", "LAMPE_fumee", NOIR)], ("Globe floor lamp", "Opal glass globe on a stem with a rose.")),
    "floor_lamp_arc": ("Lampadaire arc", "Socle de marbre, grand arc, dôme au-dessus du canapé.", 90000, l_arc, [
        L("marbre_chrome_dome", "#C9CBCF", "LAMPE_opaline", CHROME, socle=MARBLE, dome="MEUBLE_metal_chrome"),
        L("marbre_noir_dome", "#1C1C1D", "LAMPE_opaline", NOIR, socle=MARBLE, dome="MEUBLE_peint_noir_mat"),
        L("marbre_laiton_dome", "#D4B278", "LAMPE_opaline", LAITON, socle="MEUBLE_ceramique_marbre_gris", dome="MEUBLE_metal_laiton")],
                       ("Arc floor lamp", "Marble base, big arc, dome over the sofa.")),
    "floor_lamp_luxe": ("Lampadaire laiton et marbre", "Tige à bagues, abat-jour de lin, tirettes.", 150000, l_luxe, [
        L("lin_sable_noir", "#D9C8A8", "LAMPE_lin_sable", LAITON, socle=MARBLE),
        L("lin_noir_laiton", "#2E2E30", "LAMPE_lin_noir", LAITON, socle="MEUBLE_ceramique_marbre_gris"),
        L("lin_sauge_laiton", "#B3C4AD", "LAMPE_lin_sauge", LAITON, socle="MEUBLE_ceramique_marbre_vert")],
                        ("Brass and marble floor lamp", "Ringed stem, linen shade, pull chains.")),
}


def resolve(roles):
    m = {"abat": "LAMPE_abatjour_lin", "metal": NOIR, "bois": B + "chene", "socle": MARBLE, "dome": NOIR,
         "corps": "MEUBLE_peint_noir_mat"}
    m.update(roles)
    return m


def catalog():
    out = {}
    for fid, (name, desc, price, fn, variants, en) in LAMPS.items():
        out[fid] = {"name": name, "description": desc, "price": price, "w": 1, "d": 1, "category": "living",
                    "attrs": [("actions", "")], "color": "#F6D776", "variants": variants, "build": fn,
                    "resolve": resolve, "en": en, "style": fid, "size": "lamp"}
    return out
