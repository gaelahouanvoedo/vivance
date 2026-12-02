"""Gamme de lits de Vivance : lits simples, doubles et lits de bébé, chacun en plusieurs coloris.

Source unique de la gamme (forme, prix, hauteur du couchage, coloris) :
  - tools/blender/build_modern_furniture.py en tire les modèles : assets/furniture/<id>.glb (premier coloris) et
    <id>__<coloris>.glb pour chaque coloris ;
  - tools/catalog/lits_catalog.py en tire les entrées de data/tuning/build_catalog.xml et les textes (fr, en).

Pas de bpy ici : les fonctions ne font que poser des briques sur la pièce `p` (classe Piece de build_modern_furniture).
Repère : X largeur, -Y = pied du lit (devant), tête contre +Y (le mur), Z en haut, sol à 0, en mètres.
Chaque lit reçoit `M` : rôle -> matériau (bois, tete, couette, metal, peint, osier…) selon le coloris choisi.
"""
import math

# ----------------------------------------------------------------------------------------------- matières
# Même forme que MATERIALS de build_modern_furniture : (couleur, texture Poly Haven ou None, carreau en m[, teinte]).
MATERIALS = {
    # bois (placages scannés, CC0)
    "MEUBLE_bois_chene": ((1.0, 1.0, 1.0), "oak_veneer_01.jpg", 1.0),
    "MEUBLE_bois_chene_blanchi": ((1.0, 1.0, 1.0), "white_oak_veneer.jpg", 1.0),
    "MEUBLE_bois_noyer_fume": ((1.0, 1.0, 1.0), "smoked_walnut_veneer.jpg", 1.0),
    "MEUBLE_bois_chene_noir": ((1.0, 1.0, 1.0), "black_oak_veneer.jpg", 1.0),
    "MEUBLE_bois_teck": ((1.0, 1.0, 1.0), "teak_veneer.jpg", 1.0),
    "MEUBLE_bois_merisier": ((1.0, 1.0, 1.0), "cherry_veneer.jpg", 1.0),
    # peintures et laques
    "MEUBLE_peint_gris_perle": ((0.76, 0.76, 0.75), None, 1.0),
    "MEUBLE_peint_rose_poudre": ((0.87, 0.72, 0.70), None, 1.0),
    "MEUBLE_peint_bleu_nuit": ((0.13, 0.18, 0.29), None, 1.0),
    "MEUBLE_peint_noir_mat": ((0.07, 0.07, 0.075), None, 1.0),
    "MEUBLE_metal_blanc": ((0.90, 0.90, 0.88), None, 1.0),
    # tissus teints (grain du tissu scanné gardé, couleur de la maison : fetch_polyhaven.TINTS)
    "MEUBLE_tissu_velours_vert": ((1.0, 1.0, 1.0), "velour_velvet.jpg", 0.4, (0.30, 0.42, 0.33)),
    "MEUBLE_tissu_velours_bleu": ((1.0, 1.0, 1.0), "velour_velvet.jpg", 0.4, (0.18, 0.24, 0.38)),
    "MEUBLE_tissu_velours_rose": ((1.0, 1.0, 1.0), "velour_velvet.jpg", 0.4, (0.85, 0.62, 0.60)),
    "MEUBLE_tissu_velours_ocre": ((1.0, 1.0, 1.0), "velour_velvet.jpg", 0.4, (0.78, 0.55, 0.25)),
    "MEUBLE_tissu_bouclette_ecru": ((1.0, 1.0, 1.0), "curly_teddy_natural.jpg", 0.2, (0.93, 0.90, 0.83)),
    "MEUBLE_tissu_bouclette_gris": ((1.0, 1.0, 1.0), "curly_teddy_natural.jpg", 0.2, (0.66, 0.65, 0.62)),
    "MEUBLE_tissu_lin_sable": ((1.0, 1.0, 1.0), "rough_linen.jpg", 0.5, (0.83, 0.76, 0.64)),
    "MEUBLE_tissu_lin_gris": ((1.0, 1.0, 1.0), "rough_linen.jpg", 0.5, (0.70, 0.70, 0.69)),
    "MEUBLE_tissu_lin_terracotta": ((1.0, 1.0, 1.0), "rough_linen.jpg", 0.5, (0.76, 0.45, 0.33)),
    "MEUBLE_tissu_lin_sauge": ((1.0, 1.0, 1.0), "rough_linen.jpg", 0.5, (0.62, 0.68, 0.58)),
    "MEUBLE_tissu_lin_bleu": ((1.0, 1.0, 1.0), "rough_linen.jpg", 0.5, (0.55, 0.64, 0.74)),
    "MEUBLE_tissu_lin_blanc": ((1.0, 1.0, 1.0), "rough_linen.jpg", 0.5, (0.95, 0.94, 0.91)),
    "MEUBLE_tissu_lin_rose": ((1.0, 1.0, 1.0), "rough_linen.jpg", 0.5, (0.88, 0.72, 0.70)),
    "MEUBLE_tissu_gaufre_blanc": ((1.0, 1.0, 1.0), "waffle_pique_cotton.jpg", 0.4, (0.96, 0.95, 0.92)),
    "MEUBLE_tissu_cuir_cognac": ((1.0, 1.0, 1.0), "leather_red_02.jpg", 0.5, (0.62, 0.36, 0.20)),
    "MEUBLE_tissu_cuir_noir": ((1.0, 1.0, 1.0), "leather_red_02.jpg", 0.5, (0.17, 0.16, 0.16)),
    "MEUBLE_tissu_tricot_creme": ((1.0, 1.0, 1.0), "knitted_fleece.jpg", 0.3, (0.88, 0.82, 0.72)),
    "MEUBLE_tissu_osier_naturel": ((1.0, 1.0, 1.0), "hessian_230.jpg", 0.12, (0.78, 0.64, 0.44)),
    "MEUBLE_tissu_osier_blanc": ((1.0, 1.0, 1.0), "hessian_230.jpg", 0.12, (0.92, 0.90, 0.85)),
    "MEUBLE_tissu_osier_gris": ((1.0, 1.0, 1.0), "hessian_230.jpg", 0.12, (0.60, 0.59, 0.56)),
    "MEUBLE_tissu_cannage": ((1.0, 1.0, 1.0), "hessian_380.jpg", 0.08, (0.82, 0.70, 0.50)),
}

# Textures Poly Haven à télécharger (fetch_polyhaven.TEXTURES) et teintes à préparer (fetch_polyhaven.TINTS).
TEXTURES = sorted({m[1].rsplit(".", 1)[0] for m in MATERIALS.values() if m[1]})


def tints():
    out = {}
    for m in MATERIALS.values():
        if m[1] and len(m) > 3:
            out.setdefault(m[1].rsplit(".", 1)[0], []).append(m[3])
    return out


SHEET = "MEUBLE_tissu_lin_blanc"   # drap et oreillers en lin blanc : les mêmes partout

# ----------------------------------------------------------------------------------------------- briques communes
L = 1.98                   # longueur des lits d'adulte (2 cases)
Y0, Y1 = -0.99, 0.99       # pied, tête


def bedding(p, W, top, M, y0=Y0 + 0.04, y1=Y1 - 0.08, pillows=None, thick=0.20, duvet=True):
    """Matelas habillé (dessus à `top`), couette sur les deux tiers côté pieds, oreillers contre la tête."""
    p.cushion(-W / 2 + 0.02, y0, top - thick, W / 2 - 0.02, y1, top - 0.01, SHEET, 0.05)
    if duvet:
        p.cushion(-W / 2, y0 - 0.01, top - 0.1, W / 2, y0 + (y1 - y0) * 0.64, top + 0.035, M["couette"], 0.05)
        # Retour de drap sur la couette (bande claire), comme un lit fait.
        p.cushion(-W / 2 + 0.005, y0 + (y1 - y0) * 0.6, top - 0.06, W / 2 - 0.005, y0 + (y1 - y0) * 0.66, top + 0.045, SHEET, 0.025)
    n = pillows or (2 if W > 1.2 else 1)
    pw = (W - 0.16) / n
    for k in range(n):
        x0 = -W / 2 + 0.08 + k * pw
        p.cushion(x0 + 0.02, y1 - 0.46, top - 0.02, x0 + pw - 0.02, y1 - 0.08, top + 0.13, SHEET, 0.07)
    if W > 1.2 and "coussin" in M:  # coussins décoratifs devant les oreillers (lits doubles)
        for k in range(n):
            cx = -W / 2 + 0.08 + (k + 0.5) * pw
            p.cushion(cx - 0.2, y1 - 0.56, top + 0.0, cx + 0.2, y1 - 0.42, top + 0.32, M["coussin"], 0.06)


def tapered_leg(p, x, y, z0, z1, r0, r1, mat):
    p.cylinder(x, y, z0, z1, r0, r1, mat, 16)


def rails(p, W, z0, z1, mat, inset=0.0, y0=Y0, y1=Y1, bevel=0.012):
    """Ceinture du lit : quatre traverses (côtés et pied)."""
    t = 0.035
    for sx in (-1, 1):
        p.box(sx * (W / 2 - inset) - t / 2 - sx * t / 2, y0, z0, sx * (W / 2 - inset) + t / 2 - sx * t / 2, y1, z1, mat, bevel)
    p.box(-W / 2 + inset, y0, z0, W / 2 - inset, y0 + t, z1, mat, bevel)


def slats_panel(p, x0, x1, y, z0, z1, mat, n, t=0.022, depth=0.03):
    """Barreaux verticaux plats entre deux traverses (tête de lit scandinave)."""
    step = (x1 - x0) / n
    for k in range(n):
        cx = x0 + (k + 0.5) * step
        p.box(cx - step * 0.32, y - depth / 2, z0, cx + step * 0.32, y + depth / 2, z1, mat, 0.006)


# ----------------------------------------------------------------------------------------------- lits d'adulte
def lit_futon(p, W, M):
    # Futon bas : sommier à lattes en bois sur socle en retrait, matelas épais posé dessus, plaid plié au pied.
    p.box(-W / 2 + 0.08, Y0 + 0.08, 0.0, W / 2 - 0.08, Y1 - 0.08, 0.06, "MEUBLE_peint_noir_mat", 0.004)
    p.box(-W / 2 - 0.02, Y0 - 0.0, 0.06, W / 2 + 0.02, Y1, 0.15, M["bois"], 0.012)
    bedding(p, W, 0.36, M, thick=0.21, duvet=False)
    p.cushion(-W / 2 + 0.02, Y0 + 0.05, 0.35, W / 2 - 0.02, Y0 + 0.55, 0.4, M["couette"], 0.03)


def lit_metal(p, W, M):
    # Lit en métal : tubes ronds, tête haute et pied bas à barreaux, boules aux montants, sommier à 0,36 m.
    met = M["metal"]
    r = 0.017
    for sy, h in ((Y1 - 0.03, 1.05), (Y0 + 0.03, 0.78)):
        for sx in (-1, 1):
            p.cylinder(sx * (W / 2 - 0.02), sy, 0.0, h, r, r, met, 14)
            p.sphere(sx * (W / 2 - 0.02), sy, h + 0.01, 0.028, met)
        for z in (0.36, h - 0.05):
            p.bar((-W / 2 + 0.02, sy, z), (W / 2 - 0.02, sy, z), 0.011, met)
        n = max(3, int(W / 0.12))
        for k in range(1, n):
            x = -W / 2 + 0.02 + k * (W - 0.04) / n
            p.bar((x, sy, 0.37), (x, sy, h - 0.06), 0.007, met)
    for sx in (-1, 1):
        p.bar((sx * (W / 2 - 0.02), Y0 + 0.03, 0.33), (sx * (W / 2 - 0.02), Y1 - 0.03, 0.33), 0.013, met)
    bedding(p, W, 0.58, M, y0=Y0 + 0.06, y1=Y1 - 0.06)


def lit_scandinave(p, W, M):
    # Scandinave : ceinture en bois clair, pieds fuselés évasés, tête de lit à lattes verticales.
    b = M["bois"]
    rails(p, W, 0.22, 0.38, b)
    for sx in (-1, 1):
        for y in (Y0 + 0.06, Y1 - 0.06):
            tapered_leg(p, sx * (W / 2 - 0.06), y, 0.0, 0.23, 0.018, 0.028, b)
    p.box(-W / 2, Y1 - 0.04, 0.22, W / 2, Y1, 0.36, b, 0.01)
    p.box(-W / 2, Y1 - 0.045, 0.92, W / 2, Y1, 0.99, b, 0.012)
    for sx in (-1, 1):
        x = sx * (W / 2 - 0.025)
        p.box(x - 0.025, Y1 - 0.045, 0.0, x + 0.025, Y1, 0.99, b, 0.01)
    slats_panel(p, -W / 2 + 0.03, W / 2 - 0.03, Y1 - 0.025, 0.36, 0.92, b, max(5, int(W / 0.11)))
    bedding(p, W, 0.58, M)


def lit_capitonne(p, W, M):
    # Tête de lit capitonnée (boutons en quinconce), socle tapissé du même tissu, petits pieds en laiton.
    t = M["tete"]
    p.cushion(-W / 2, Y0, 0.1, W / 2, Y1 - 0.1, 0.38, t, 0.04)
    for sx in (-1, 1):
        for y in (Y0 + 0.08, Y1 - 0.18):
            p.cylinder(sx * (W / 2 - 0.08), y, 0.0, 0.1, 0.018, 0.014, M["metal"], 12)
    p.cushion(-W / 2 - 0.03, Y1 - 0.12, 0.08, W / 2 + 0.03, Y1, 1.3, t, 0.06)
    cols = max(3, int((W - 0.1) / 0.2))
    for row in range(4):
        z = 0.72 + row * 0.15
        off = 0.5 if row % 2 else 0.0
        for k in range(cols + (0 if row % 2 else 1)):
            x = -W / 2 + 0.05 + (k + off) * (W - 0.1) / cols
            if abs(x) > W / 2 - 0.04:
                continue
            p.sphere(x, Y1 - 0.125, z, 0.012, t, 0.6)
    bedding(p, W, 0.58, M, y1=Y1 - 0.13)


def lit_plateforme(p, W, M):
    # Plateforme en bois foncé : socle en retrait (le lit semble flotter), large cadre, tête basse avec tablette.
    b = M["bois"]
    p.box(-W / 2 + 0.15, Y0 + 0.15, 0.0, W / 2 - 0.15, Y1 - 0.15, 0.14, "MEUBLE_peint_noir_mat", 0.004)
    p.box(-W / 2, Y0, 0.14, W / 2, Y1, 0.3, b, 0.008)
    p.box(-W / 2, Y1 - 0.14, 0.3, W / 2, Y1, 0.78, b, 0.01)
    p.box(-W / 2, Y1 - 0.2, 0.78, W / 2, Y1, 0.81, b, 0.006)
    bedding(p, W, 0.48, M, y0=Y0 + 0.07, y1=Y1 - 0.16, thick=0.18)


def lit_rotin(p, W, M):
    # Bohème : cadre en bois, tête de lit cintrée garnie de cannage, pieds tournés.
    b = M["bois"]
    rails(p, W, 0.2, 0.36, b)
    for sx in (-1, 1):
        for y in (Y0 + 0.05, Y1 - 0.04):
            p.cylinder(sx * (W / 2 - 0.04), y, 0.0, 0.21, 0.024, 0.03, b, 16)
    # Cadre de la tête : montants et arc en segments, panneau de cannage dedans.
    h0, h1 = 0.36, 1.12
    for sx in (-1, 1):
        p.box(sx * W / 2 - 0.035 * (sx > 0) - 0.0, Y1 - 0.05, 0.0, sx * W / 2 + 0.035 * (sx < 0), Y1, h1 - 0.12, b, 0.01)
    n = 14
    pts = []
    for k in range(n + 1):
        a = math.pi * k / n
        pts.append((-math.cos(a) * (W / 2 - 0.02), h1 - 0.14 + math.sin(a) * 0.14))
    for (xa, za), (xb, zb) in zip(pts, pts[1:]):
        p.bar((xa, Y1 - 0.025, za), (xb, Y1 - 0.025, zb), 0.022, b)
    p.box(-W / 2 + 0.03, Y1 - 0.03, h0, W / 2 - 0.03, Y1 - 0.02, h1 - 0.13, M["osier"], 0.002)
    p.box(-W / 2, Y1 - 0.05, h0 - 0.03, W / 2, Y1, h0, b, 0.008)
    bedding(p, W, 0.56, M, y1=Y1 - 0.07)


def lit_coffre(p, W, M):
    # Lit coffre : socle plein peint, deux tiroirs de chaque côté (poignées en creux), tête à rainures horizontales.
    c = M["peint"]
    p.box(-W / 2, Y0, 0.02, W / 2, Y1, 0.38, c, 0.012)
    p.box(-W / 2 + 0.03, Y0 + 0.03, 0.0, W / 2 - 0.03, Y1 - 0.03, 0.02, "MEUBLE_peint_noir_mat", 0.003)
    for sx in (-1, 1):
        for k in range(2):
            ya, yb = Y0 + 0.08 + k * 0.85, Y0 + 0.08 + k * 0.85 + 0.8
            x = sx * (W / 2 + 0.004)
            p.box(x - 0.006, ya, 0.07, x + 0.006, yb, 0.33, c, 0.004)
            p.box(x - 0.012 * (sx < 0) + 0.0, (ya + yb) / 2 - 0.08, 0.27, x + 0.012 * (sx > 0), (ya + yb) / 2 + 0.08, 0.29,
                  M["metal"], 0.004)
    p.box(-W / 2, Y1 - 0.08, 0.38, W / 2, Y1, 1.0, c, 0.015)
    for z in (0.52, 0.66, 0.8):
        p.box(-W / 2 + 0.04, Y1 - 0.085, z, W / 2 - 0.04, Y1 - 0.075, z + 0.012, "MEUBLE_peint_noir_mat", 0.002)
    bedding(p, W, 0.58, M, y1=Y1 - 0.09)


def lit_baldaquin(p, W, M):
    # Baldaquin : quatre colonnes carrées de 2,05 m, cadre haut, voilages noués aux colonnes, tête en panneau.
    b = M["bois"]
    H = 2.05
    for sx in (-1, 1):
        for sy in (Y0 + 0.04, Y1 - 0.04):
            p.box(sx * (W / 2 - 0.04) - 0.04, sy - 0.04, 0.0, sx * (W / 2 - 0.04) + 0.04, sy + 0.04, H, b, 0.012)
            p.sphere(sx * (W / 2 - 0.04), sy, H + 0.03, 0.035, b)
    for sy in (Y0 + 0.04, Y1 - 0.04):
        p.box(-W / 2, sy - 0.03, H - 0.09, W / 2, sy + 0.03, H - 0.02, b, 0.008)
    for sx in (-1, 1):
        p.box(sx * (W / 2 - 0.04) - 0.03, Y0, H - 0.09, sx * (W / 2 - 0.04) + 0.03, Y1, H - 0.02, b, 0.008)
    rails(p, W, 0.22, 0.38, b, inset=0.0)
    p.box(-W / 2 + 0.06, Y1 - 0.06, 0.38, W / 2 - 0.06, Y1 - 0.02, 1.15, b, 0.01)
    # Voilages : un pan noué à chaque colonne (rideau tombant, resserré à mi-hauteur), cantonnière en haut.
    v = M["voile"]
    for sx in (-1, 1):
        for sy in (Y0 + 0.04, Y1 - 0.04):
            x = sx * (W / 2 - 0.04) - sx * 0.09
            p.cushion(x - 0.07, sy - 0.03 * (1 if sy > 0 else -1) - 0.025, 1.05, x + 0.07, sy - 0.03 * (1 if sy > 0 else -1) + 0.025,
                      H - 0.1, v, 0.02)
            p.cushion(x - 0.045, sy - 0.03 * (1 if sy > 0 else -1) - 0.02, 0.3, x + 0.045, sy - 0.03 * (1 if sy > 0 else -1) + 0.02,
                      1.06, v, 0.018)
    p.box(-W / 2, Y0 + 0.0, H - 0.22, W / 2, Y0 + 0.02, H - 0.05, v, 0.006)
    bedding(p, W, 0.6, M, y1=Y1 - 0.08)


def lit_bouclette(p, W, M):
    # Tout en rondeur : socle et tête de lit très arrondis en bouclette (ou velours), bas sur le sol.
    t = M["tete"]
    p.cushion(-W / 2, Y0, 0.0, W / 2, Y1 - 0.18, 0.32, t, 0.13)
    p.cushion(-W / 2 - 0.02, Y1 - 0.24, 0.0, W / 2 + 0.02, Y1, 1.02, t, 0.12)
    bedding(p, W, 0.5, M, y0=Y0 + 0.08, y1=Y1 - 0.25, thick=0.2)


def lit_cuir(p, W, M):
    # Hôtel de luxe : haute tête de lit en cuir à capitons horizontaux, socle gainé, pieds chromés.
    t = M["tete"]
    p.box(-W / 2, Y0, 0.1, W / 2, Y1 - 0.12, 0.38, t, 0.025)
    for sx in (-1, 1):
        for y in (Y0 + 0.06, Y1 - 0.2):
            p.box(sx * (W / 2 - 0.08) - 0.02, y - 0.02, 0.0, sx * (W / 2 - 0.08) + 0.02, y + 0.02, 0.1, "MEUBLE_metal_inox", 0.004)
    p.box(-W / 2 - 0.04, Y1 - 0.06, 0.05, W / 2 + 0.04, Y1, 1.32, t, 0.015)
    for k in range(5):
        z0 = 0.5 + k * 0.165
        p.cushion(-W / 2 - 0.02, Y1 - 0.13, z0, W / 2 + 0.02, Y1 - 0.05, z0 + 0.16, t, 0.04)
    p.box(-W / 2 - 0.04, Y1 - 0.08, 1.32, W / 2 + 0.04, Y1, 1.35, "MEUBLE_metal_inox", 0.004)
    bedding(p, W, 0.6, M, y1=Y1 - 0.14)


def lit_cabane(p, W, M):
    # Lit cabane : cadre en forme de maison (poteaux, faîtage, toit en deux pentes), sommier bas.
    b = M["bois"]
    H, roof = 1.45, 0.42
    for sx in (-1, 1):
        for sy in (Y0 + 0.03, Y1 - 0.03):
            p.box(sx * (W / 2 - 0.03) - 0.025, sy - 0.025, 0.0, sx * (W / 2 - 0.03) + 0.025, sy + 0.025, H, b, 0.008)
            p.bar((sx * (W / 2 - 0.03), sy, H), (0.0, sy, H + roof), 0.022, b)
        p.bar((sx * (W / 2 - 0.03), Y0 + 0.03, H), (sx * (W / 2 - 0.03), Y1 - 0.03, H), 0.02, b)
    p.bar((0.0, Y0 + 0.03, H + roof), (0.0, Y1 - 0.03, H + roof), 0.024, b)
    rails(p, W, 0.12, 0.26, b)
    p.box(-W / 2 + 0.03, Y1 - 0.05, 0.26, W / 2 - 0.03, Y1 - 0.02, 0.55, b, 0.008)
    bedding(p, W, 0.45, M, y1=Y1 - 0.06)
    # Guirlande lumineuse le long du faîtage (lampes LAMPE_ : allumées le soir).
    for k in range(7):
        y = Y0 + 0.2 + k * (L - 0.4) / 6
        p.sphere(0.0, y, H + roof - 0.06 - 0.03 * math.sin(k * 0.9), 0.022, "LAMPE_abatjour_lin")


# ----------------------------------------------------------------------------------------------- lits de bébé
CW, CD = 0.66, 0.98   # lit de bébé : 60 × 120 ramené à une case (1 × 1 m), comme celui de base


def baby_bedding(p, w, d, top, M, round_=False):
    p.cushion(-w / 2 + 0.02, -d / 2 + 0.02, top - 0.12, w / 2 - 0.02, d / 2 - 0.02, top, SHEET, 0.03)
    p.cushion(-w / 2 + 0.04, -d / 2 + 0.05, top - 0.02, w / 2 - 0.04, d * 0.1, top + 0.035, M["couette"], 0.02)


def bars(p, x0, y0, x1, y1, z0, z1, mat, gap=0.075, r=0.011, flat=False):
    n = max(2, int(math.hypot(x1 - x0, y1 - y0) / gap))
    for k in range(1, n):
        x = x0 + (x1 - x0) * k / n
        y = y0 + (y1 - y0) * k / n
        if flat:
            p.box(x - 0.012, y - 0.012, z0, x + 0.012, y + 0.012, z1, mat, 0.004)
        else:
            p.cylinder(x, y, z0, z1, r, r, mat, 10)


def crib_box(p, M, mat, top=0.5, H=0.95, flat=False, posts=0.025, gap=0.075):
    """Lit à barreaux : quatre montants, deux traverses par côté, barreaux, sommier."""
    w, d = CW, CD
    for sx in (-1, 1):
        for sy in (-1, 1):
            p.box(sx * w / 2 - posts, sy * d / 2 - posts, 0.0, sx * w / 2 + posts, sy * d / 2 + posts, H, mat, 0.008)
    for z in (top - 0.2, H - 0.04):
        for sy in (-1, 1):
            p.box(-w / 2, sy * d / 2 - 0.018, z, w / 2, sy * d / 2 + 0.018, z + 0.04, mat, 0.006)
        for sx in (-1, 1):
            p.box(sx * w / 2 - 0.018, -d / 2, z, sx * w / 2 + 0.018, d / 2, z + 0.04, mat, 0.006)
    for sy in (-1, 1):
        bars(p, -w / 2, sy * d / 2, w / 2, sy * d / 2, top - 0.16, H - 0.04, mat, gap, flat=flat)
    for sx in (-1, 1):
        bars(p, sx * w / 2, -d / 2, sx * w / 2, d / 2, top - 0.16, H - 0.04, mat, gap, flat=flat)
    p.box(-w / 2 + 0.02, -d / 2 + 0.02, top - 0.16, w / 2 - 0.02, d / 2 - 0.02, top - 0.12, mat, 0.004)
    baby_bedding(p, w, d, top, M)


def crib_blanc(p, M):
    # Classique peint : barreaux plats, panneaux pleins cintrés à la tête et au pied.
    c = M["peint"]
    crib_box(p, M, c, flat=True)
    for sy in (-1, 1):
        pts = []
        for k in range(17):
            a = math.pi * k / 16
            pts.append((-math.cos(a) * (CW / 2), 0.95 + math.sin(a) * 0.1))
        prof = [(-CW / 2, 0.62)] + pts + [(CW / 2, 0.62)]
        _panel(p, prof, sy * CD / 2, 0.022, c)


def _panel(p, profile, y, t, mat):
    """Panneau plein vertical de contour `profile` ((x, z), sens trigonométrique vu de face) dans le plan y."""
    # prism() extrude un contour (x, y) entre deux hauteurs : contour (x, z) extrudé sur l'épaisseur, puis basculé d'un
    # quart de tour autour de X ((x, a, s) -> (x, -s, a)) et posé dans le plan y.
    import bmesh
    from mathutils import Matrix, Vector
    bm = p.prism(list(profile), -t / 2, t / 2, mat)
    bmesh.ops.rotate(bm, cent=Vector((0, 0, 0)), matrix=Matrix.Rotation(math.pi / 2, 3, "X"), verts=bm.verts)
    bmesh.ops.translate(bm, vec=Vector((0, y, 0)), verts=bm.verts)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return bm


def crib_rond(p, M):
    # Ovale : barreaux sur une ellipse, couronne en haut, sommier ovale, quatre pieds.
    b = M["bois"]
    a, c, top, H = CW / 2, CD / 2, 0.5, 0.92
    n = 34
    ring = [(a * math.cos(2 * math.pi * k / n), c * math.sin(2 * math.pi * k / n)) for k in range(n)]
    for (xa, ya), (xb, yb) in zip(ring, ring[1:] + ring[:1]):
        p.bar((xa, ya, H), (xb, yb, H), 0.016, b)
        p.bar((xa, ya, top - 0.18), (xb, yb, top - 0.18), 0.014, b)
        p.cylinder(xa, ya, top - 0.18, H, 0.009, 0.009, b, 10)
    for ang in (0.6, math.pi - 0.6, math.pi + 0.6, -0.6):
        x, y = a * 0.92 * math.cos(ang), c * 0.92 * math.sin(ang)
        p.cylinder(x, y, 0.0, top - 0.17, 0.016, 0.022, b, 14)
    bm = p.cylinder(0.0, 0.0, top - 0.17, top - 0.13, 1.0, 1.0, b, 40)
    for v in bm.verts:
        v.co.x *= a - 0.02
        v.co.y *= c - 0.02
    bm = p.cylinder(0.0, 0.0, top - 0.13, top, 1.0, 1.0, SHEET, 40)
    for v in bm.verts:
        v.co.x *= a - 0.04
        v.co.y *= c - 0.04
    p.cushion(-a + 0.12, -c + 0.15, top - 0.01, a - 0.12, 0.05, top + 0.035, M["couette"], 0.02)


def crib_cododo(p, M):
    # Cododo : berceau à poser contre le lit des parents, côtés en tissu tendu, un côté abaissé.
    b, t = M["bois"], M["tissu"]
    w, d, top = CW, CD - 0.08, 0.6
    for sx in (-1, 1):
        for sy in (-1, 1):
            p.cylinder(sx * (w / 2 - 0.03), sy * (d / 2 - 0.03), 0.0, top - 0.12, 0.017, 0.02, b, 14)
    p.box(-w / 2, -d / 2, top - 0.16, w / 2, d / 2, top - 0.1, b, 0.012)
    p.box(-w / 2, d / 2 - 0.02, top - 0.1, w / 2, d / 2, top + 0.22, t, 0.01)
    for sx in (-1, 1):
        p.box(sx * w / 2 - 0.01 * (sx > 0), -d / 2, top - 0.1, sx * w / 2 + 0.01 * (sx < 0), d / 2, top + 0.22, t, 0.01)
    p.box(-w / 2, -d / 2, top - 0.1, w / 2, -d / 2 + 0.02, top + 0.04, t, 0.008)   # côté ouvert, abaissé
    for sx in (-1, 1):
        for sy in (-1, 1):
            p.box(sx * w / 2 - 0.015, sy * d / 2 - 0.015, top - 0.1, sx * w / 2 + 0.015, sy * d / 2 + 0.015,
                  top + (0.04 if sy < 0 else 0.23), b, 0.006)
    p.box(-w / 2, d / 2 - 0.02, top + 0.21, w / 2, d / 2 + 0.005, top + 0.24, b, 0.006)
    for sx in (-1, 1):
        p.box(sx * w / 2 - 0.015, -d / 2, top + 0.21, sx * w / 2 + 0.015, d / 2, top + 0.24, b, 0.006)
    baby_bedding(p, w - 0.03, d - 0.03, top, M)


def crib_berceau(p, M):
    # Berceau à bascule : caisse à barreaux sur deux patins cintrés.
    b = M["bois"]
    w, d, z0, H = CW - 0.06, CD - 0.1, 0.18, 0.78
    for sy in (-1, 1):
        pts = []
        for k in range(13):
            u = -1 + 2 * k / 12
            pts.append((u * (w / 2 + 0.08), 0.06 * u * u))
        for (xa, za), (xb, zb) in zip(pts, pts[1:]):
            p.bar((xa, sy * (d / 2 - 0.1), za + 0.02), (xb, sy * (d / 2 - 0.1), zb + 0.02), 0.022, b)
        p.box(-0.03, sy * (d / 2 - 0.1) - 0.02, 0.02, 0.03, sy * (d / 2 - 0.1) + 0.02, z0, b, 0.006)
    p.box(-w / 2, -d / 2, z0, w / 2, d / 2, z0 + 0.05, b, 0.01)
    for sx in (-1, 1):
        for sy in (-1, 1):
            p.box(sx * w / 2 - 0.022, sy * d / 2 - 0.022, z0, sx * w / 2 + 0.022, sy * d / 2 + 0.022, H, b, 0.008)
    for sy in (-1, 1):
        p.box(-w / 2, sy * d / 2 - 0.016, H - 0.04, w / 2, sy * d / 2 + 0.016, H, b, 0.006)
        bars(p, -w / 2, sy * d / 2, w / 2, sy * d / 2, z0 + 0.05, H - 0.04, b, 0.07)
    for sx in (-1, 1):
        p.box(sx * w / 2 - 0.016, -d / 2, H - 0.04, sx * w / 2 + 0.016, d / 2, H, b, 0.006)
        bars(p, sx * w / 2, -d / 2, sx * w / 2, d / 2, z0 + 0.05, H - 0.04, b, 0.07)
    baby_bedding(p, w, d, z0 + 0.17, M)


def crib_nacelle(p, M):
    # Nacelle en osier sur pied croisé : corbeille ovale tressée, poignées, petit matelas.
    o, b = M["osier"], M["bois"]
    a, c, z0, top = 0.3, 0.42, 0.42, 0.62
    for sy in (-1, 1):
        p.bar((-0.24, sy * 0.3, 0.0), (0.2, sy * 0.3, z0), 0.016, b)
        p.bar((0.24, sy * 0.3, 0.0), (-0.2, sy * 0.3, z0), 0.016, b)
    p.bar((-0.22, -0.32, z0 - 0.01), (-0.22, 0.32, z0 - 0.01), 0.014, b)
    p.bar((0.22, -0.32, z0 - 0.01), (0.22, 0.32, z0 - 0.01), 0.014, b)
    import bmesh
    bm = p.cylinder(0.0, 0.0, z0, top + 0.12, 1.0, 1.08, o, 40)
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.normal.z > 0.9], context="FACES")   # corbeille ouverte
    for v in bm.verts:
        v.co.x *= a
        v.co.y *= c
    # Intérieur tressé (paroi vue d'en haut) et bord roulé : un jonc tout autour.
    bm = p.cylinder(0.0, 0.0, z0 + 0.02, top + 0.12, 0.96, 1.04, o, 40)
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if abs(f.normal.z) > 0.9], context="FACES")
    bmesh.ops.reverse_faces(bm, faces=bm.faces)
    for v in bm.verts:
        v.co.x *= a
        v.co.y *= c
    n = 40
    ring = [(a * 1.08 * math.cos(2 * math.pi * k / n), c * 1.08 * math.sin(2 * math.pi * k / n)) for k in range(n)]
    for (xa, ya), (xb, yb) in zip(ring, ring[1:] + ring[:1]):
        p.bar((xa, ya, top + 0.125), (xb, yb, top + 0.125), 0.016, o)
    bm = p.cylinder(0.0, 0.0, top - 0.1, top, 1.0, 1.0, SHEET, 40)
    for v in bm.verts:
        v.co.x *= a - 0.03
        v.co.y *= c - 0.03
    p.cushion(-a + 0.06, -c + 0.08, top - 0.01, a - 0.06, 0.05, top + 0.03, M["couette"], 0.02)


def crib_metal(p, M):
    # Métal : tubes fins, boules aux montants, barreaux ronds.
    m = M["metal"]
    w, d, top, H = CW, CD, 0.5, 0.95
    for sx in (-1, 1):
        for sy in (-1, 1):
            p.cylinder(sx * w / 2, sy * d / 2, 0.0, H, 0.016, 0.016, m, 14)
            p.sphere(sx * w / 2, sy * d / 2, H + 0.025, 0.026, m)
    for z in (top - 0.18, H - 0.02):
        for sy in (-1, 1):
            p.bar((-w / 2, sy * d / 2, z), (w / 2, sy * d / 2, z), 0.01, m)
        for sx in (-1, 1):
            p.bar((sx * w / 2, -d / 2, z), (sx * w / 2, d / 2, z), 0.01, m)
    for sy in (-1, 1):
        bars(p, -w / 2, sy * d / 2, w / 2, sy * d / 2, top - 0.18, H - 0.02, m, 0.075, r=0.006)
    for sx in (-1, 1):
        bars(p, sx * w / 2, -d / 2, sx * w / 2, d / 2, top - 0.18, H - 0.02, m, 0.075, r=0.006)
    p.box(-w / 2 + 0.02, -d / 2 + 0.02, top - 0.16, w / 2 - 0.02, d / 2 - 0.02, top - 0.12, m, 0.004)
    baby_bedding(p, w, d, top, M)


def crib_evolutif(p, M):
    # Évolutif : tiroir de rangement sous le couchage, panneaux pleins en bas, barreaux au-dessus, dessus en bois.
    c, b = M["peint"], M["bois"]
    w, d, top, H = CW, CD, 0.55, 0.95
    p.box(-w / 2, -d / 2, 0.02, w / 2, d / 2, 0.3, c, 0.01)
    p.box(-w / 2 - 0.006, -d / 2 + 0.06, 0.06, -w / 2 + 0.004, d / 2 - 0.06, 0.26, c, 0.004)
    p.box(-w / 2 - 0.016, -0.08, 0.2, -w / 2, 0.08, 0.22, b, 0.004)
    for sx in (-1, 1):
        for sy in (-1, 1):
            p.box(sx * w / 2 - 0.026, sy * d / 2 - 0.026, 0.0, sx * w / 2 + 0.026, sy * d / 2 + 0.026, H, c, 0.008)
    for sy in (-1, 1):
        p.box(-w / 2, sy * d / 2 - 0.015, 0.3, w / 2, sy * d / 2 + 0.015, 0.62, c, 0.006)
        p.box(-w / 2 - 0.01, sy * d / 2 - 0.022, H - 0.03, w / 2 + 0.01, sy * d / 2 + 0.022, H + 0.005, b, 0.006)
    for sx in (-1, 1):
        p.box(sx * w / 2 - 0.015, -d / 2, 0.3, sx * w / 2 + 0.015, d / 2, 0.45, c, 0.006)
        p.box(sx * w / 2 - 0.022, -d / 2 - 0.01, H - 0.03, sx * w / 2 + 0.022, d / 2 + 0.01, H + 0.005, b, 0.006)
        bars(p, sx * w / 2, -d / 2, sx * w / 2, d / 2, 0.45, H - 0.03, c, 0.075, flat=True)
    p.box(-w / 2 + 0.02, -d / 2 + 0.02, top - 0.16, w / 2 - 0.02, d / 2 - 0.02, top - 0.12, c, 0.004)
    baby_bedding(p, w, d, top, M)


def crib_montessori(p, M):
    # Montessori : matelas au ras du sol dans un cadre en forme de maison (le petit se lève seul).
    b = M["bois"]
    w, d, H, roof = CW + 0.06, CD - 0.02, 1.1, 0.3
    for sx in (-1, 1):
        for sy in (-1, 1):
            p.box(sx * w / 2 - 0.022, sy * d / 2 - 0.022, 0.0, sx * w / 2 + 0.022, sy * d / 2 + 0.022, H, b, 0.006)
            p.bar((sx * w / 2, sy * d / 2, H), (0.0, sy * d / 2, H + roof), 0.018, b)
        p.bar((sx * w / 2, -d / 2, H), (sx * w / 2, d / 2, H), 0.016, b)
        p.box(sx * w / 2 - 0.018, -d / 2, 0.04, sx * w / 2 + 0.018, d / 2, 0.16, b, 0.006)
    p.bar((0.0, -d / 2, H + roof), (0.0, d / 2, H + roof), 0.02, b)
    p.box(-w / 2, d / 2 - 0.018, 0.04, w / 2, d / 2 + 0.018, 0.16, b, 0.006)
    p.box(-w / 2 + 0.02, -d / 2 + 0.02, 0.0, w / 2 - 0.02, d / 2 - 0.02, 0.03, b, 0.004)
    baby_bedding(p, w - 0.06, d - 0.04, 0.15, M)


def crib_scandinave(p, M):
    # Scandinave : montants arrondis, pieds fuselés, barreaux espacés, chêne.
    b = M["bois"]
    w, d, top, H = CW, CD, 0.52, 0.9
    for sx in (-1, 1):
        for sy in (-1, 1):
            p.cylinder(sx * w / 2, sy * d / 2, 0.0, 0.2, 0.016, 0.026, b, 16)
            p.cylinder(sx * w / 2, sy * d / 2, 0.2, H, 0.026, 0.026, b, 16)
            p.sphere(sx * w / 2, sy * d / 2, H, 0.026, b)
    for z in (top - 0.2, H - 0.035):
        for sy in (-1, 1):
            p.bar((-w / 2, sy * d / 2, z), (w / 2, sy * d / 2, z), 0.018, b, 14)
        for sx in (-1, 1):
            p.bar((sx * w / 2, -d / 2, z), (sx * w / 2, d / 2, z), 0.018, b, 14)
    for sy in (-1, 1):
        bars(p, -w / 2, sy * d / 2, w / 2, sy * d / 2, top - 0.2, H - 0.035, b, 0.085, r=0.012)
    for sx in (-1, 1):
        bars(p, sx * w / 2, -d / 2, sx * w / 2, d / 2, top - 0.2, H - 0.035, b, 0.085, r=0.012)
    p.box(-w / 2 + 0.02, -d / 2 + 0.02, top - 0.16, w / 2 - 0.02, d / 2 - 0.02, top - 0.12, b, 0.004)
    baby_bedding(p, w, d, top, M)


def crib_luxe(p, M):
    # Luxe : nacelle capitonnée aux bords roulés (boudins arrondis), capitons sur les faces, hauts pieds dorés fuselés,
    # ciel de lit (flèche, couronne et voile) à la tête.
    t = M["tete"]
    w, d, top, z0 = CW, CD, 0.6, 0.26
    for sx in (-1, 1):
        for sy in (-1, 1):
            p.cylinder(sx * (w / 2 - 0.07), sy * (d / 2 - 0.07), 0.0, z0, 0.012, 0.02, "MEUBLE_metal_laiton", 14)
    # Caisse aux angles très arrondis, puis boudins roulés sur le dessus des bords (plus hauts à la tête).
    p.cushion(-w / 2, -d / 2, z0, w / 2, d / 2, top - 0.08, t, 0.09)
    for y0, y1, h in ((d / 2 - 0.09, d / 2, 0.92), (-d / 2, -d / 2 + 0.09, 0.8)):
        p.cushion(-w / 2, y0, top - 0.14, w / 2, y1, h, t, 0.045)
    for sx in (-1, 1):
        x0, x1 = sorted((sx * w / 2, sx * (w / 2 - 0.09)))
        p.cushion(x0, -d / 2 + 0.04, top - 0.14, x1, d / 2 - 0.04, 0.8, t, 0.045)
    # Capitons : boutons en quinconce sur les côtés et au pied.
    for sx in (-1, 1):
        for row, z in enumerate((0.38, 0.52, 0.66)):
            for k in range(5):
                y = -d / 2 + 0.16 + (k + (0.5 if row % 2 else 0.0)) * (d - 0.32) / 5
                if abs(y) < d / 2 - 0.12:
                    p.sphere(sx * (w / 2 + 0.003), y, z, 0.011, t, 0.6)
    for row, z in enumerate((0.38, 0.52, 0.66)):
        for k in range(3):
            x = -w / 2 + 0.16 + (k + (0.5 if row % 2 else 0.0)) * (w - 0.32) / 3
            if abs(x) < w / 2 - 0.12:
                p.sphere(x, -d / 2 - 0.003, z, 0.011, t, 0.6)
    # Ciel de lit : flèche en laiton derrière la tête, couronne et voile tombant.
    p.cylinder(0.0, d / 2 + 0.0, 0.9, 1.85, 0.012, 0.012, "MEUBLE_metal_laiton", 10)
    p.bar((0.0, d / 2, 1.85), (0.0, d / 2 - 0.2, 1.88), 0.012, "MEUBLE_metal_laiton")
    p.cylinder(0.0, d / 2 - 0.2, 1.86, 1.9, 0.1, 0.1, "MEUBLE_metal_laiton", 20)
    # Voile : deux pans qui tombent de la couronne en s'évasant de part et d'autre de la tête du lit.
    for sx in (-1, 1):
        xa, xb = sx * 0.03, sx * 0.09
        xc, xd = sx * (w / 2 + 0.06), sx * 0.12
        prof = [(xa, 1.86), (xb, 1.86), (xc, 0.95), (xd, 0.95)]
        if sx < 0:
            prof.reverse()
        _panel(p, prof, d / 2 - 0.2, 0.012, M["voile"])
        _panel(p, prof, d / 2 - 0.19, 0.012, M["voile"])
    baby_bedding(p, w - 0.18, d - 0.18, top, M)


# ----------------------------------------------------------------------------------------------- la gamme
def V(vid, swatch, **roles):
    """Un coloris : identifiant (texte finish.<id>), pastille, matériau de chaque rôle."""
    return (vid, swatch, roles)


C_BLANC = "MEUBLE_tissu_gaufre_blanc"
C_SABLE = "MEUBLE_tissu_lin_sable"
C_GRIS = "MEUBLE_tissu_lin_gris"
C_TERRA = "MEUBLE_tissu_lin_terracotta"
C_SAUGE = "MEUBLE_tissu_lin_sauge"
C_BLEU = "MEUBLE_tissu_lin_bleu"
C_ROSE = "MEUBLE_tissu_lin_rose"

# Lits d'adulte : style -> (nom, description, (prix simple, prix double) en centièmes d'ance, hauteur du couchage,
# fonction, coloris). Chaque style donne bed_single_<style> (0,92 m) et bed_double_<style> (1,72 m).
ADULT = {
    "futon": ("Futon bas", "Un matelas épais sur un sommier à lattes, au ras du sol.", (45000, 75000), 0.36, lit_futon, [
        V("chene", "#C69C6D", bois="MEUBLE_bois_chene", couette=C_SABLE),
        V("chene_blanchi", "#E2D3BC", bois="MEUBLE_bois_chene_blanchi", couette=C_GRIS),
        V("noyer_fume", "#5B4232", bois="MEUBLE_bois_noyer_fume", couette=C_TERRA)]),
    "metal": ("Lit en métal", "Tubes ronds et barreaux, l'esprit d'atelier.", (60000, 100000), 0.58, lit_metal, [
        V("metal_noir", "#1E1E20", metal="MEUBLE_metal_noir", couette=C_GRIS),
        V("metal_blanc", "#ECEBE6", metal="MEUBLE_metal_blanc", couette=C_ROSE),
        V("laiton", "#C79A4C", metal="MEUBLE_metal_laiton", couette=C_SAUGE)]),
    "scandinave": ("Lit scandinave", "Bois clair, pieds fuselés, tête de lit à lattes.", (110000, 180000), 0.58, lit_scandinave, [
        V("chene", "#C69C6D", bois="MEUBLE_bois_chene", couette=C_BLANC, coussin=C_SAUGE),
        V("chene_blanchi", "#E2D3BC", bois="MEUBLE_bois_chene_blanchi", couette=C_GRIS, coussin=C_SABLE),
        V("frene", "#D8C4A4", bois="MEUBLE_bois_clair", couette=C_BLEU, coussin=C_BLANC),
        V("merisier", "#9A5B3C", bois="MEUBLE_bois_merisier", couette=C_SABLE, coussin=C_TERRA)]),
    "coffre": ("Lit coffre", "Quatre grands tiroirs sous le couchage.", (130000, 210000), 0.58, lit_coffre, [
        V("blanc", "#F1EFEA", peint="MEUBLE_peint_blanc", metal="MEUBLE_metal_inox", couette=C_BLEU, coussin=C_SABLE),
        V("sauge", "#9DB29D", peint="MEUBLE_peint_sauge", metal="MEUBLE_metal_laiton", couette=C_BLANC, coussin=C_TERRA),
        V("gris_perle", "#C2C2C0", peint="MEUBLE_peint_gris_perle", metal="MEUBLE_metal_noir", couette=C_ROSE, coussin=C_GRIS)]),
    "rotin": ("Lit bohème cannage", "Tête de lit cintrée en cannage, pieds tournés.", (120000, 200000), 0.56, lit_rotin, [
        V("teck", "#9B6B43", bois="MEUBLE_bois_teck", osier="MEUBLE_tissu_cannage", couette=C_TERRA, coussin=C_SABLE),
        V("chene_blanchi", "#E2D3BC", bois="MEUBLE_bois_chene_blanchi", osier="MEUBLE_tissu_cannage", couette=C_SAUGE,
          coussin=C_BLANC),
        V("noir_mat", "#1C1C1D", bois="MEUBLE_peint_noir_mat", osier="MEUBLE_tissu_cannage", couette=C_BLANC, coussin=C_TERRA)]),
    "plateforme": ("Lit plateforme", "Un socle en retrait : le lit semble flotter.", (140000, 230000), 0.48, lit_plateforme, [
        V("noyer_fume", "#5B4232", bois="MEUBLE_bois_noyer_fume", couette=C_GRIS, coussin=C_TERRA),
        V("chene_noir", "#2B2622", bois="MEUBLE_bois_chene_noir", couette=C_SABLE, coussin=C_BLANC),
        V("teck", "#9B6B43", bois="MEUBLE_bois_teck", couette=C_BLANC, coussin=C_SAUGE)]),
    "capitonne": ("Lit capitonné", "Haute tête de lit capitonnée, tout en tissu.", (160000, 260000), 0.58, lit_capitonne, [
        V("velours_vert", "#4D6B55", tete="MEUBLE_tissu_velours_vert", metal="MEUBLE_metal_laiton", couette=C_BLANC, coussin=C_SABLE),
        V("velours_bleu", "#2E3C5E", tete="MEUBLE_tissu_velours_bleu", metal="MEUBLE_metal_laiton", couette=C_GRIS, coussin=C_BLANC),
        V("velours_rose", "#D9A09B", tete="MEUBLE_tissu_velours_rose", metal="MEUBLE_metal_laiton", couette=C_BLANC, coussin=C_SAUGE),
        V("lin_gris", "#B3B3B1", tete="MEUBLE_tissu_lin_gris", metal="MEUBLE_metal_noir", couette=C_SABLE, coussin=C_BLEU)]),
    "bouclette": ("Lit bouclette", "Tout en rondeur, habillé de laine bouclée.", (220000, 340000), 0.5, lit_bouclette, [
        V("bouclette_ecru", "#EDE6D4", tete="MEUBLE_tissu_bouclette_ecru", couette=C_SABLE, coussin=C_TERRA),
        V("bouclette_gris", "#A8A6A0", tete="MEUBLE_tissu_bouclette_gris", couette=C_BLANC, coussin=C_BLEU),
        V("velours_ocre", "#C78C40", tete="MEUBLE_tissu_velours_ocre", couette=C_BLANC, coussin=C_SAUGE)]),
    "cuir": ("Lit de grand hôtel", "Haute tête de lit en cuir à capitons, pieds chromés.", (280000, 450000), 0.6, lit_cuir, [
        V("cuir_cognac", "#8A5532", tete="MEUBLE_tissu_cuir_cognac", couette=C_BLANC, coussin=C_SABLE),
        V("cuir_noir", "#26221F", tete="MEUBLE_tissu_cuir_noir", couette=C_GRIS, coussin=C_BLANC),
        V("cuir_blanc", "#F0EEE9", tete="MEUBLE_tissu_cuir_blanc", couette=C_SABLE, coussin=C_GRIS)]),
    "baldaquin": ("Lit à baldaquin", "Quatre colonnes et des voilages : la chambre d'un palace.", (350000, 550000), 0.6,
                  lit_baldaquin, [
        V("chene", "#C69C6D", bois="MEUBLE_bois_chene", voile="MEUBLE_tissu_lin_blanc", couette=C_BLANC, coussin=C_SABLE),
        V("noyer_fume", "#5B4232", bois="MEUBLE_bois_noyer_fume", voile="MEUBLE_tissu_lin_sable", couette=C_SABLE, coussin=C_TERRA),
        V("blanc", "#F1EFEA", bois="MEUBLE_peint_blanc", voile="MEUBLE_tissu_lin_blanc", couette=C_GRIS, coussin=C_ROSE)]),
    "cabane": ("Lit cabane", "Un cadre en forme de maison et sa guirlande lumineuse.", (90000, 150000), 0.45, lit_cabane, [
        V("chene_blanchi", "#E2D3BC", bois="MEUBLE_bois_chene_blanchi", couette=C_SAUGE),
        V("blanc", "#F1EFEA", bois="MEUBLE_peint_blanc", couette=C_ROSE),
        V("sauge", "#9DB29D", bois="MEUBLE_peint_sauge", couette=C_SABLE)]),
}

# Lits de bébé : id -> (nom, description, prix, hauteur du couchage, fonction, coloris).
BABY = {
    "crib_blanc": ("Lit de bébé classique", "Barreaux plats et panneaux cintrés, peint.", 45000, 0.5, crib_blanc, [
        V("blanc", "#F1EFEA", peint="MEUBLE_peint_blanc", couette=C_BLEU),
        V("gris_perle", "#C2C2C0", peint="MEUBLE_peint_gris_perle", couette=C_ROSE),
        V("sauge", "#9DB29D", peint="MEUBLE_peint_sauge", couette=C_SABLE)]),
    "crib_metal": ("Lit de bébé en métal", "Tubes fins et boules aux montants.", 55000, 0.5, crib_metal, [
        V("metal_blanc", "#ECEBE6", metal="MEUBLE_metal_blanc", couette=C_ROSE),
        V("metal_noir", "#1E1E20", metal="MEUBLE_metal_noir", couette=C_GRIS),
        V("laiton", "#C79A4C", metal="MEUBLE_metal_laiton", couette=C_SAUGE)]),
    "crib_scandinave": ("Lit de bébé scandinave", "Montants arrondis, pieds fuselés, barreaux espacés.", 70000, 0.52,
                        crib_scandinave, [
        V("chene", "#C69C6D", bois="MEUBLE_bois_chene", couette=C_SAUGE),
        V("frene", "#D8C4A4", bois="MEUBLE_bois_clair", couette=C_BLEU),
        V("noyer_fume", "#5B4232", bois="MEUBLE_bois_noyer_fume", couette=C_SABLE)]),
    "crib_montessori": ("Lit Montessori", "Au ras du sol, dans un cadre en forme de maison.", 60000, 0.15, crib_montessori, [
        V("chene_blanchi", "#E2D3BC", bois="MEUBLE_bois_chene_blanchi", couette=C_SAUGE),
        V("blanc", "#F1EFEA", bois="MEUBLE_peint_blanc", couette=C_ROSE),
        V("rose_poudre", "#DDB8B3", bois="MEUBLE_peint_rose_poudre", couette=C_BLANC)]),
    "crib_cododo": ("Berceau cododo", "Contre le lit des parents, un côté abaissé.", 80000, 0.6, crib_cododo, [
        V("lin_gris", "#B3B3B1", bois="MEUBLE_bois_chene", tissu="MEUBLE_tissu_lin_gris", couette=C_BLANC),
        V("lin_sable", "#D4C2A3", bois="MEUBLE_bois_chene_blanchi", tissu="MEUBLE_tissu_lin_sable", couette=C_SAUGE),
        V("lin_sauge", "#9EAD94", bois="MEUBLE_peint_blanc", tissu="MEUBLE_tissu_lin_sauge", couette=C_SABLE)]),
    "crib_berceau": ("Berceau à bascule", "Une caisse à barreaux qui se balance doucement.", 90000, 0.35, crib_berceau, [
        V("chene", "#C69C6D", bois="MEUBLE_bois_chene", couette=C_BLANC),
        V("merisier", "#9A5B3C", bois="MEUBLE_bois_merisier", couette=C_SABLE),
        V("blanc", "#F1EFEA", bois="MEUBLE_peint_blanc", couette=C_BLEU)]),
    "crib_nacelle": ("Nacelle en osier", "Une corbeille tressée sur un pied croisé.", 65000, 0.62, crib_nacelle, [
        V("osier_naturel", "#C7A370", osier="MEUBLE_tissu_osier_naturel", bois="MEUBLE_bois_chene", couette=C_BLANC),
        V("osier_blanc", "#EAE6DA", osier="MEUBLE_tissu_osier_blanc", bois="MEUBLE_peint_blanc", couette=C_ROSE),
        V("osier_gris", "#99968F", osier="MEUBLE_tissu_osier_gris", bois="MEUBLE_bois_noyer_fume", couette=C_SABLE)]),
    "crib_evolutif": ("Lit de bébé évolutif", "Un grand tiroir dessous, des panneaux pleins en bas.", 110000, 0.55, crib_evolutif, [
        V("sauge", "#9DB29D", peint="MEUBLE_peint_sauge", bois="MEUBLE_bois_chene", couette=C_BLANC),
        V("blanc", "#F1EFEA", peint="MEUBLE_peint_blanc", bois="MEUBLE_bois_chene_blanchi", couette=C_BLEU),
        V("gris_perle", "#C2C2C0", peint="MEUBLE_peint_gris_perle", bois="MEUBLE_bois_noyer_fume", couette=C_ROSE)]),
    "crib_rond": ("Lit de bébé ovale", "Barreaux en ellipse autour d'un matelas ovale.", 150000, 0.5, crib_rond, [
        V("blanc", "#F1EFEA", bois="MEUBLE_peint_blanc", couette=C_ROSE),
        V("chene_blanchi", "#E2D3BC", bois="MEUBLE_bois_chene_blanchi", couette=C_SAUGE),
        V("noyer_fume", "#5B4232", bois="MEUBLE_bois_noyer_fume", couette=C_SABLE)]),
    "crib_luxe": ("Lit de bébé capitonné", "Tout capitonné, pieds dorés et ciel de lit.", 250000, 0.55, crib_luxe, [
        V("velours_rose", "#D9A09B", tete="MEUBLE_tissu_velours_rose", voile="MEUBLE_tissu_lin_blanc", couette=C_BLANC),
        V("velours_bleu", "#2E3C5E", tete="MEUBLE_tissu_velours_bleu", voile="MEUBLE_tissu_lin_blanc", couette=C_GRIS),
        V("bouclette_ecru", "#EDE6D4", tete="MEUBLE_tissu_bouclette_ecru", voile="MEUBLE_tissu_lin_sable", couette=C_SABLE)]),
}

# Noms des coloris (finish.<id>) : français, anglais.
FINISHES = {
    "chene": ("Chêne", "Oak"), "chene_blanchi": ("Chêne blanchi", "Whitewashed oak"), "noyer_fume": ("Noyer fumé", "Smoked walnut"),
    "chene_noir": ("Chêne noir", "Black oak"), "teck": ("Teck", "Teak"), "merisier": ("Merisier", "Cherry"), "frene": ("Frêne", "Ash"),
    "metal_noir": ("Métal noir", "Black metal"), "metal_blanc": ("Métal blanc", "White metal"), "laiton": ("Laiton", "Brass"),
    "blanc": ("Blanc", "White"), "sauge": ("Vert sauge", "Sage green"), "gris_perle": ("Gris perle", "Pearl grey"),
    "noir_mat": ("Noir mat", "Matte black"), "rose_poudre": ("Rose poudré", "Powder pink"),
    "velours_vert": ("Velours vert", "Green velvet"), "velours_bleu": ("Velours bleu nuit", "Midnight blue velvet"),
    "velours_rose": ("Velours rose", "Pink velvet"), "velours_ocre": ("Velours ocre", "Ochre velvet"),
    "lin_gris": ("Lin gris", "Grey linen"), "lin_sable": ("Lin sable", "Sand linen"), "lin_sauge": ("Lin sauge", "Sage linen"),
    "bouclette_ecru": ("Bouclette écrue", "Ecru bouclé"), "bouclette_gris": ("Bouclette grise", "Grey bouclé"),
    "cuir_cognac": ("Cuir cognac", "Cognac leather"), "cuir_noir": ("Cuir noir", "Black leather"), "cuir_blanc": ("Cuir blanc", "White leather"),
    "osier_naturel": ("Osier naturel", "Natural wicker"), "osier_blanc": ("Osier blanc", "White wicker"), "osier_gris": ("Osier gris", "Grey wicker"),
}

# Noms anglais des lits (le français est dans ADULT / BABY).
ENGLISH = {
    "futon": ("Low futon", "A thick mattress on a slatted base, close to the floor."),
    "metal": ("Metal bed", "Round tubes and bars, workshop style."),
    "scandinave": ("Scandinavian bed", "Light wood, tapered legs, slatted headboard."),
    "coffre": ("Storage bed", "Four large drawers under the mattress."),
    "rotin": ("Boho cane bed", "Arched cane headboard, turned legs."),
    "plateforme": ("Platform bed", "A recessed base: the bed seems to float."),
    "capitonne": ("Tufted bed", "Tall tufted headboard, fully upholstered."),
    "bouclette": ("Bouclé bed", "All curves, upholstered in bouclé wool."),
    "cuir": ("Grand hotel bed", "Tall channel-tufted leather headboard, chrome legs."),
    "baldaquin": ("Four-poster bed", "Four posts and sheer drapes: a palace bedroom."),
    "cabane": ("House bed", "A house-shaped frame with string lights."),
    "crib_blanc": ("Classic crib", "Flat bars and arched panels, painted."),
    "crib_metal": ("Metal crib", "Thin tubes and ball finials."),
    "crib_scandinave": ("Scandinavian crib", "Rounded posts, tapered legs, wide bars."),
    "crib_montessori": ("Montessori floor bed", "At floor level, in a house-shaped frame."),
    "crib_cododo": ("Bedside crib", "Against the parents' bed, one side lowered."),
    "crib_berceau": ("Rocking cradle", "A barred cradle that gently rocks."),
    "crib_nacelle": ("Wicker bassinet", "A woven basket on a crossed stand."),
    "crib_evolutif": ("Convertible crib", "A large drawer below, solid lower panels."),
    "crib_rond": ("Oval crib", "Bars in an ellipse around an oval mattress."),
    "crib_luxe": ("Upholstered crib", "Fully tufted, gold legs and a canopy."),
}

SIZES = (("single", 0.92, "Lit simple", "Single bed"), ("double", 1.72, "Lit double", "Double bed"))


COLORS = {"single": "#B7A0D9", "double": "#F2A7A1", "baby": "#BFD7F5"}


def catalog():
    """Tous les lits de la gamme, au format commun des gammes (tools/blender/gammes.py) : id -> dict (name, description,
    price, w, d, category, attrs : attributs du catalogue dans l'ordre, color, variants, build, en, style, size)."""
    out = {}
    for style, (name, desc, prices, top, fn, variants) in ADULT.items():
        for k, (size, width, label, _en) in enumerate(SIZES):
            fid = "bed_%s_%s" % (size, style)
            en_name, en_desc = ENGLISH[style]
            out[fid] = {"name": "%s (%s)" % (name, "simple" if size == "single" else "double"), "description": desc,
                        "price": prices[k], "w": 1 if size == "single" else 2, "d": 2, "category": "bedroom",
                        "attrs": [("bed", "%g" % top), ("actions", "sleep nap relax")], "color": COLORS[size],
                        "variants": variants, "build": (lambda p, M, fn=fn, w=width: fn(p, w, M)), "resolve": resolve,
                        "en": ("%s (%s)" % (en_name, size), en_desc), "style": style, "size": size}
    for fid, (name, desc, price, top, fn, variants) in BABY.items():
        out[fid] = {"name": name, "description": desc, "price": price, "w": 1, "d": 1, "category": "bedroom",
                    "attrs": [("bed", "%g" % top), ("ages", "baby"), ("actions", "sleep put_to_bed")], "color": COLORS["baby"],
                    "variants": variants, "build": fn, "resolve": resolve, "en": ENGLISH[fid], "style": fid, "size": "baby"}
    return out


def resolve(roles):
    """Rôles d'un coloris complétés : métal par défaut, voile blanc, couette blanche."""
    m = {"metal": "MEUBLE_metal_noir", "voile": "MEUBLE_tissu_lin_blanc", "couette": C_BLANC}
    m.update(roles)
    return m
