"""Gamme de chaises de Vivance (une case), chacune en plusieurs coloris.

Format commun des gammes (tools/blender/gammes.py). Chaises de table : elles se collent à une table (serves="adjacent")
et l'on y mange. Repère : X largeur, -Y = devant (vers la table), dossier vers +Y, Z en haut, sol à 0 ; centrées.
Cotes d'usage au catalogue : `seat` = dessus de l'assise, `back` = face avant du dossier (négatif ; Blender y = -back).
"""
import math

import lits
import sieges

_rot_x = sieges._rot_x

MATERIALS = {
    "MEUBLE_peint_polypro_blanc": ((0.93, 0.92, 0.9), None, 1.0),
    "MEUBLE_peint_polypro_noir": ((0.1, 0.1, 0.105), None, 1.0),
    "MEUBLE_peint_polypro_sauge": ((0.6, 0.68, 0.6), None, 1.0),
    "MEUBLE_peint_rouge_atelier": ((0.62, 0.14, 0.12), None, 1.0),
    "MEUBLE_peint_vert_atelier": ((0.2, 0.33, 0.26), None, 1.0),
    "MEUBLE_peint_jaune_ecole": ((0.9, 0.7, 0.2), None, 1.0),
}

FINISHES = {
    "metal_hetre": ("Métal et hêtre", "Metal and beech"), "rouge_atelier": ("Rouge atelier", "Workshop red"),
    "vert_atelier": ("Vert atelier", "Workshop green"), "jaune_ecole": ("Jaune et métal", "Yellow and metal"),
    "bleu_ecole": ("Bleu et métal", "Blue and metal"), "chene_paille": ("Chêne et paille", "Oak and rush"),
    "noyer_paille": ("Noyer et paille", "Walnut and rush"), "blanc_paille": ("Blanc et paille", "White and rush"),
    "coque_blanche": ("Coque blanche", "White shell"), "coque_noire": ("Coque noire", "Black shell"),
    "coque_sauge": ("Coque sauge", "Sage shell"), "noyer_cannage": ("Noyer et cannage", "Walnut and cane"),
    "chene_cannage": ("Chêne et cannage", "Oak and cane"), "noir_cannage": ("Noir et cannage", "Black and cane"),
}

W2, Y0, Y1 = 0.22, -0.23, 0.22   # demi-largeur, devant, dos de l'assise


def legs(p, z1, r0, r1, mat, inset=0.03, splay=0.0, seg=14):
    for sx in (-1, 1):
        for sy in (-1, 1):
            x, y = sx * (W2 - inset), (Y0 + inset if sy < 0 else Y1 - inset)
            p.bar((x + sx * splay, y + sy * splay, 0.0), (x, y, z1), (r0 + r1) / 2, mat, seg)


def stretchers(p, z, r, mat, inset=0.035):
    xs, ys = W2 - inset, (Y0 + inset, Y1 - inset)
    for sx in (-1, 1):
        p.bar((sx * xs, ys[0], z), (sx * xs, ys[1], z), r, mat, 10)
    p.bar((-xs, ys[0], z + 0.04), (xs, ys[0], z + 0.04), r, mat, 10)


# ----------------------------------------------------------------------------------------------- modèles
def c_pliante(p, M):
    # Pliante : cadre en tube, assise et dossier à lattes de bois.
    m, b = M["metal"], M["bois"]
    for sx in (-1, 1):
        x = sx * 0.2
        p.bar((x, Y0 + 0.02, 0.0), (x, Y1 - 0.02, 0.88), 0.011, m)          # montant arrière (dossier)
        p.bar((x, Y1 - 0.02, 0.0), (x, Y0 + 0.06, 0.45), 0.011, m)          # jambe avant
        p.bar((x, Y0 + 0.02, 0.44), (x, Y1 - 0.06, 0.44), 0.01, m)
    for k in range(5):
        y = Y0 + 0.03 + k * 0.08
        p.box(-0.2, y, 0.44, 0.2, y + 0.065, 0.46, b, 0.004)
    for k in range(3):
        z = 0.64 + k * 0.08
        bm = p.box(-0.19, Y1 - 0.06, z, 0.19, Y1 - 0.04, z + 0.06, b, 0.004)
    p.bar((-0.2, Y0 + 0.04, 0.12), (0.2, Y0 + 0.04, 0.12), 0.009, m)


def c_ecole(p, M):
    # Chaise d'école : piètement en tube d'acier, assise et dossier en contreplaqué moulé.
    m, s = M["metal"], M["coque"]
    for sx in (-1, 1):
        x = sx * 0.19
        p.bar((x, Y0 + 0.03, 0.0), (x, Y0 + 0.03, 0.44), 0.012, m)
        p.bar((x, Y1 - 0.03, 0.0), (x, Y1 - 0.02, 0.84), 0.012, m)
        p.bar((x, Y0 + 0.03, 0.43), (x, Y1 - 0.03, 0.43), 0.011, m)
    p.box(-0.2, Y0, 0.44, 0.2, Y1 - 0.04, 0.46, s, 0.012)
    bm = p.box(-0.2, Y1 - 0.05, 0.62, 0.2, Y1 - 0.035, 0.82, s, 0.01)
    _rot_x(bm, -0.08, (0, Y1, 0.6))


def c_bistrot(p, M):
    # Bistrot en bois courbé : assise ronde cannée, dossier en double boucle, cercle d'entretoise.
    b, s = M["bois"], M["assise"]
    p.cylinder(0, -0.01, 0.43, 0.46, 0.21, 0.21, b, 40)
    p.cylinder(0, -0.01, 0.46, 0.462, 0.19, 0.19, s, 40)
    for sx in (-1, 1):
        p.bar((sx * 0.15, -0.16, 0.0), (sx * 0.14, -0.14, 0.43), 0.015, b)
    for sx in (-1, 1):   # pieds arrière prolongés en dossier
        pts = [(sx * 0.15, 0.13, 0.0), (sx * 0.14, 0.15, 0.43), (sx * 0.15, 0.2, 0.7), (sx * 0.12, 0.22, 0.88)]
        for a, c in zip(pts, pts[1:]):
            p.bar(a, c, 0.014, b)
    n = 12
    for k in range(n):   # arceau du dossier
        a0, a1 = math.pi * k / n, math.pi * (k + 1) / n
        p.bar((-0.12 * math.cos(a0), 0.22, 0.88 + 0.04 * math.sin(a0)), (-0.12 * math.cos(a1), 0.22, 0.88 + 0.04 * math.sin(a1)), 0.013, b)
        p.bar((-0.09 * math.cos(a0), 0.2, 0.62 + 0.18 * math.sin(a0)), (-0.09 * math.cos(a1), 0.2, 0.62 + 0.18 * math.sin(a1)), 0.009, b)
    for sx in (-1, 1):   # la boucle intérieure descend jusqu'à l'assise
        p.bar((sx * 0.09, 0.2, 0.62), (sx * 0.09, 0.17, 0.46), 0.009, b)
    n = 24
    for k in range(n):   # cercle d'entretoise
        a0, a1 = 2 * math.pi * k / n, 2 * math.pi * (k + 1) / n
        p.bar((0.15 * math.cos(a0), -0.01 + 0.15 * math.sin(a0), 0.2), (0.15 * math.cos(a1), -0.01 + 0.15 * math.sin(a1), 0.2), 0.008, b)


def c_scandinave(p, M):
    # Scandinave à barreaux : pieds fuselés écartés, assise sculptée, dossier à fuseaux et traverse cintrée.
    b = M["bois"]
    legs(p, 0.43, 0.014, 0.02, b, 0.05, 0.025)
    p.cushion(-W2, Y0, 0.42, W2, Y1, 0.46, b, 0.015)
    for x in (-0.15, -0.075, 0.0, 0.075, 0.15):
        p.bar((x, Y1 - 0.04, 0.46), (x * 1.1, Y1 + 0.01, 0.82), 0.008, b)
    n = 10
    for k in range(n):
        a0, a1 = -0.6 + 1.2 * k / n, -0.6 + 1.2 * (k + 1) / n
        p.bar((0.3 * math.sin(a0), Y1 + 0.02 - 0.05 * math.cos(a0), 0.84), (0.3 * math.sin(a1), Y1 + 0.02 - 0.05 * math.cos(a1), 0.84),
              0.02, b, 12)
    stretchers(p, 0.18, 0.009, b, 0.05)


def c_paille(p, M):
    # Rustique : pieds ronds, assise en paille tressée, dossier à barrettes.
    b, s = M["bois"], M["assise"]
    for sx in (-1, 1):
        p.cylinder(sx * 0.2, Y0 + 0.03, 0.0, 0.46, 0.017, 0.017, b, 14)
        p.cylinder(sx * 0.19, Y1 - 0.03, 0.0, 0.95, 0.018, 0.016, b, 14)
        p.sphere(sx * 0.19, Y1 - 0.03, 0.955, 0.02, b, 1.0, 12)
    p.box(-0.21, Y0 + 0.01, 0.42, 0.21, Y1 - 0.01, 0.46, s, 0.012)
    for z in (0.6, 0.72, 0.84):
        p.box(-0.18, Y1 - 0.045, z, 0.18, Y1 - 0.02, z + 0.05, b, 0.008)
    stretchers(p, 0.15, 0.009, b, 0.03)
    stretchers(p, 0.28, 0.008, b, 0.03)


def c_coque(p, M):
    # Coque moulée : assise et dossier d'une pièce, piètement en bois à entretoises de métal.
    s, b, m = M["coque"], M["bois"], M["metal"]
    for sx in (-1, 1):
        for sy in (-1, 1):
            p.bar((sx * 0.21, sy * 0.21 - 0.01, 0.0), (sx * 0.1, sy * 0.1 - 0.01, 0.41), 0.014, b)
    for sx in (-1, 1):
        p.bar((sx * 0.17, -0.2, 0.12), (sx * 0.17, 0.18, 0.12), 0.005, m)
        p.bar((sx * 0.17, -0.18, 0.12), (sx * 0.1, -0.11, 0.41), 0.005, m)
    p.box(-0.12, -0.12, 0.4, 0.12, 0.1, 0.42, m, 0.004)
    p.cushion(-0.23, -0.24, 0.41, 0.23, 0.2, 0.46, s, 0.03)
    for sx in (-1, 1):   # bords relevés
        bm = p.cushion(sx * 0.23 - 0.02, -0.2, 0.44, sx * 0.23 + 0.02, 0.2, 0.52, s, 0.02)
    bm = p.cushion(-0.23, 0.16, 0.44, 0.23, 0.22, 0.82, s, 0.03)
    _rot_x(bm, -0.18, (0, 0.2, 0.44))


def c_atelier(p, M):
    # Chaise d'atelier en tôle d'acier peinte : assise emboutie, dossier en bandeau percé, pieds en cornière.
    m = M["coque"]
    for sx in (-1, 1):
        for sy in (-1, 1):
            x, y = sx * 0.2, (Y0 + 0.03 if sy < 0 else Y1 - 0.03)
            p.bar((x + sx * 0.02, y + sy * 0.02, 0.0), (x, y, 0.45), 0.013, m, 8)
    p.box(-0.21, Y0, 0.43, 0.21, Y1, 0.45, m, 0.008)
    p.box(-0.215, Y0 - 0.005, 0.4, 0.215, Y1 + 0.005, 0.45, m, 0.006)
    for sx in (-1, 1):
        p.bar((sx * 0.2, Y1 - 0.03, 0.45), (sx * 0.19, Y1 + 0.02, 0.85), 0.012, m, 8)
    bm = p.box(-0.2, Y1 + 0.005, 0.66, 0.2, Y1 + 0.02, 0.84, m, 0.008)
    for k in range(3):
        p.bar((-0.06 + k * 0.06, Y1 + 0.003, 0.77), (-0.06 + k * 0.06, Y1 + 0.022, 0.77), 0.013, "CITY_dark", 12)


def c_cannage(p, M):
    # Bois et cannage : cadre en bois tourné, assise rembourrée, dossier à panneau de cannage.
    b, s, c = M["bois"], M["assise"], M["canne"]
    legs(p, 0.42, 0.014, 0.019, b, 0.03)
    p.box(-W2, Y0, 0.38, W2, Y1, 0.42, b, 0.008)
    p.cushion(-W2 + 0.01, Y0 + 0.01, 0.42, W2 - 0.01, Y1 - 0.01, 0.47, s, 0.025)
    for sx in (-1, 1):
        bm = p.box(sx * 0.19 - 0.015, Y1 - 0.04, 0.42, sx * 0.19 + 0.015, Y1 - 0.01, 0.9, b, 0.006)
        _rot_x(bm, -0.1, (0, Y1, 0.42))
    for z0, z1 in ((0.58, 0.6), (0.86, 0.9)):
        bm = p.box(-0.19, Y1 - 0.04, z0, 0.19, Y1 - 0.01, z1, b, 0.006)
        _rot_x(bm, -0.1, (0, Y1, 0.42))
    bm = p.box(-0.175, Y1 - 0.03, 0.6, 0.175, Y1 - 0.02, 0.86, c, 0.002)
    _rot_x(bm, -0.1, (0, Y1, 0.42))
    stretchers(p, 0.16, 0.008, b)


def c_velours(p, M):
    # Velours : assise et dossier cintré rembourrés d'une pièce, fins pieds métal.
    s, m = M["assise"], M["metal"]
    legs(p, 0.4, 0.01, 0.013, m, 0.04, 0.015)
    p.cushion(-0.235, Y0, 0.38, 0.235, Y1, 0.48, s, 0.04)
    n = 9
    for k in range(n):
        a0 = -0.9 + 1.8 * k / n
        a1 = -0.9 + 1.8 * (k + 1) / n
        x0, x1 = 0.26 * math.sin(a0), 0.26 * math.sin(a1)
        y = Y1 - 0.07 * math.cos((a0 + a1) / 2) + 0.03
        bm = p.cushion(min(x0, x1) - 0.004, y - 0.035, 0.44, max(x0, x1) + 0.004, y + 0.035, 0.84 - 0.06 * abs(math.sin(a0)), s, 0.03)
        _rot_x(bm, -0.12, (0, y, 0.44))


def c_cuir(p, M):
    # Porte-à-faux : un seul tube chromé plié, assise et dossier en cuir tendu.
    m, s = M["metal"], M["assise"]
    for sx in (-1, 1):
        x = sx * 0.2
        pts = [(x, Y1 - 0.02, 0.01), (x, Y0 + 0.02, 0.01), (x, Y0 + 0.03, 0.03), (x, Y0 + 0.06, 0.43), (x, Y1 - 0.04, 0.44),
               (x, Y1 + 0.0, 0.86)]
        for a, c in zip(pts, pts[1:]):
            p.bar(a, c, 0.012, m, 14)
    p.cushion(-0.21, Y0 + 0.03, 0.43, 0.21, Y1 - 0.02, 0.47, s, 0.015)
    bm = p.cushion(-0.205, Y1 - 0.04, 0.58, 0.205, Y1 - 0.015, 0.84, s, 0.012)
    _rot_x(bm, -0.1, (0, Y1, 0.45))


# ----------------------------------------------------------------------------------------------- la gamme
V = lits.V
P = "MEUBLE_peint_"
B = "MEUBLE_bois_"
T = "MEUBLE_tissu_"
NOIR, CHROME, LAITON = "MEUBLE_metal_noir", "MEUBLE_metal_chrome", "MEUBLE_metal_laiton"


def C(vid, swatch, **roles):
    return V(vid, swatch, **roles)


# id -> (nom, description, prix, hauteur d'assise, face du dossier (Blender y), fonction, coloris, anglais)
CHAIRS = {
    "chair_pliante": ("Chaise pliante", "Tube et lattes de bois : on la range en un geste.", 6000, 0.46, 0.18, c_pliante, [
        C("metal_hetre", "#C9A57A", metal=CHROME, bois=B + "chene_blanchi"), C("noir_chene", "#C69C6D", metal=NOIR, bois=B + "chene"),
        C("blanc", "#F1EFEA", metal="MEUBLE_metal_blanc", bois=P + "blanc")], ("Folding chair", "Tube and wooden slats: folds away in one move.")),
    "chair_ecole": ("Chaise d'écolier", "Tube d'acier et contreplaqué moulé.", 9000, 0.46, 0.17, c_ecole, [
        C("metal_hetre", "#C9A57A", metal="MEUBLE_metal_gris", coque=B + "chene_blanchi"),
        C("jaune_ecole", "#E6B333", metal="MEUBLE_metal_gris", coque=P + "jaune_ecole"),
        C("bleu_ecole", "#9EC7E0", metal=NOIR, coque=P + "bleu_ciel")], ("School chair", "Steel tube and moulded plywood.")),
    "chair_atelier": ("Chaise d'atelier", "Tôle d'acier peinte, dossier percé.", 14000, 0.45, 0.24, c_atelier, [
        C("rouge_atelier", "#9E2420", coque=P + "rouge_atelier"), C("vert_atelier", "#33543F", coque=P + "vert_atelier"),
        C("noir_mat", "#1C1C1D", coque=P + "noir_mat")], ("Workshop chair", "Painted sheet steel, perforated back.")),
    "chair_scandinave": ("Chaise scandinave", "Barreaux tournés, assise sculptée, pieds écartés.", 15000, 0.46, 0.2, c_scandinave, [
        C("chene", "#C69C6D", bois=B + "chene"), C("noir_mat", "#1C1C1D", bois=P + "noir_mat"), C("blanc", "#F1EFEA", bois=P + "blanc")],
                         ("Spindle chair", "Turned spindles, sculpted seat, splayed legs.")),
    "chair_coque": ("Chaise coque", "Coque moulée d'une pièce, pieds en bois.", 16000, 0.45, 0.17, c_coque, [
        C("coque_blanche", "#F1EFEA", coque=P + "polypro_blanc", bois=B + "chene", metal=NOIR),
        C("coque_noire", "#1C1C1D", coque=P + "polypro_noir", bois=B + "noyer_fume", metal=NOIR),
        C("coque_sauge", "#9DB29D", coque=P + "polypro_sauge", bois=B + "chene_blanchi", metal=NOIR)],
                    ("Shell chair", "One-piece moulded shell, wooden legs.")),
    "chair_paille": ("Chaise paillée", "Pieds ronds, assise en paille, dossier à barrettes.", 20000, 0.46, 0.17, c_paille, [
        C("chene_paille", "#C69C6D", bois=B + "chene", assise=T + "osier_naturel"),
        C("noyer_paille", "#5B4232", bois=B + "noyer_fume", assise=T + "osier_naturel"),
        C("blanc_paille", "#F1EFEA", bois=P + "blanc", assise=T + "osier_naturel")], ("Rush chair", "Round legs, rush seat, slatted back.")),
    "chair_bistrot": ("Chaise bistrot", "Bois courbé, assise ronde cannée, dossier en boucle.", 24000, 0.46, 0.2, c_bistrot, [
        C("noyer_cannage", "#5B4232", bois=B + "noyer_fume", assise=T + "cannage"),
        C("noir_cannage", "#1C1C1D", bois=P + "noir_mat", assise=T + "cannage"),
        C("chene_cannage", "#C69C6D", bois=B + "chene", assise=T + "cannage")], ("Bentwood chair", "Bentwood, round cane seat, looped back.")),
    "chair_cannage": ("Chaise cannée", "Cadre en bois, assise rembourrée, dossier en cannage.", 28000, 0.47, 0.19, c_cannage, [
        C("chene_cannage", "#C69C6D", bois=B + "chene", assise=T + "lin_ecru", canne=T + "cannage"),
        C("noyer_cannage", "#5B4232", bois=B + "noyer_fume", assise=T + "lin_gris", canne=T + "cannage"),
        C("noir_cannage", "#1C1C1D", bois=P + "noir_mat", assise=T + "velours_vert", canne=T + "cannage")],
                      ("Cane chair", "Wooden frame, padded seat, cane back.")),
    "chair_velours": ("Chaise velours", "Assise et dossier cintré rembourrés, pieds fins.", 32000, 0.48, 0.18, c_velours, [
        C("velours_vert", "#4D6B55", assise=T + "velours_vert", metal=LAITON),
        C("velours_rose", "#D9A09B", assise=T + "velours_rose", metal=LAITON),
        C("velours_bleu", "#2E3C5E", assise=T + "velours_bleu", metal=NOIR)], ("Velvet chair", "Padded seat and curved back, slim legs.")),
    "chair_cuir": ("Chaise porte-à-faux", "Un tube chromé plié, cuir tendu.", 38000, 0.47, 0.19, c_cuir, [
        C("chrome_cognac", "#8A5532", metal=CHROME, assise=T + "cuir_cognac"),
        C("chrome_noir", "#26221F", metal=CHROME, assise=T + "cuir_noir"),
        C("noir_cognac", "#1E1E20", metal=NOIR, assise=T + "cuir_cognac")], ("Cantilever chair", "One bent chrome tube, stretched leather.")),
}


def resolve(roles):
    m = {"metal": NOIR, "bois": B + "chene", "coque": P + "blanc", "assise": T + "lin_gris", "canne": T + "cannage"}
    m.update(roles)
    return m


def catalog():
    out = {}
    for fid, (name, desc, price, seat, back, fn, variants, en) in CHAIRS.items():
        out[fid] = {"name": name, "description": desc, "price": price, "w": 1, "d": 1, "category": "kitchen",
                    "attrs": [("seat", "%g" % seat), ("seat_z", "0.1"), ("back", "%g" % -back), ("serves", "adjacent"),
                              ("actions", "sit")],
                    "color": "#F6D776", "variants": variants, "build": fn, "resolve": resolve, "en": en, "style": fid,
                    "size": "chair"}
    return out
