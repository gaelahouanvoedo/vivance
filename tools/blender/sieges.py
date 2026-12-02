"""Gamme de sièges de Vivance : fauteuils (une case), chacun en plusieurs coloris.

Format commun des gammes (tools/blender/gammes.py). Pas de bpy en tête de fichier : les fonctions posent des briques sur
la pièce `p` (classe Piece de build_modern_furniture) ; bmesh n'est importé que dans Blender, à l'intérieur des fonctions.
Repère : X largeur, -Y = devant (où l'on s'assoit), dossier vers +Y (le mur), Z en haut, sol à 0, en mètres.
Cotes d'usage données au catalogue pour chaque modèle : `seat` = dessus du coussin d'assise, `back` = face avant du
dossier depuis le centre (négatif : vers l'arrière ; dans Blender, y = -back).
"""
import math

import lits

MATERIALS = {
    "MEUBLE_tissu_lin_moutarde": ((1.0, 1.0, 1.0), "rough_linen.jpg", 0.5, (0.80, 0.62, 0.25)),
    "MEUBLE_tissu_lin_petrole": ((1.0, 1.0, 1.0), "rough_linen.jpg", 0.5, (0.17, 0.36, 0.40)),
    "MEUBLE_tissu_velours_terracotta": ((1.0, 1.0, 1.0), "velour_velvet.jpg", 0.4, (0.72, 0.38, 0.26)),
    "MEUBLE_tissu_velours_gris": ((1.0, 1.0, 1.0), "velour_velvet.jpg", 0.4, (0.55, 0.55, 0.56)),
    "MEUBLE_metal_chrome": ((0.86, 0.87, 0.89), None, 1.0),
    "MEUBLE_peint_dore": ((0.80, 0.64, 0.34), None, 1.0),
}

FINISHES = {
    "lin_moutarde": ("Lin moutarde", "Mustard linen"), "lin_petrole": ("Lin bleu pétrole", "Teal linen"),
    "velours_terracotta": ("Velours terracotta", "Terracotta velvet"), "velours_gris": ("Velours gris", "Grey velvet"),
    "lin_terracotta": ("Lin terracotta", "Terracotta linen"), "chene_cognac": ("Chêne et cuir cognac", "Oak and cognac leather"),
    "noyer_noir": ("Noyer et cuir noir", "Walnut and black leather"), "frene_blanc": ("Frêne et cuir blanc", "Ash and white leather"),
    "chrome_cognac": ("Chrome et cuir cognac", "Chrome and cognac leather"), "chrome_noir": ("Chrome et cuir noir", "Chrome and black leather"),
    "noir_cognac": ("Noir et cuir cognac", "Black and cognac leather"), "dore_velours": ("Doré et velours vert", "Gold and green velvet"),
    "blanc_lin": ("Blanc et lin", "White and linen"), "noyer_velours": ("Noyer et velours bleu", "Walnut and blue velvet"),
}

SEAT_FRAME = 0.96   # emprise d'une case : on reste dedans (0,48 m de part et d'autre du centre)


def _rot_x(bm, angle, at):
    """Bascule un morceau autour d'un axe X passant par `at` (dossier incliné vers l'arrière : angle positif)."""
    import bmesh
    from mathutils import Matrix, Vector
    bmesh.ops.rotate(bm, cent=Vector(at), matrix=Matrix.Rotation(angle, 3, "X"), verts=bm.verts)
    return bm


def _legs(p, xs, ys, z1, r0, r1, mat, z0=0.0):
    for x in xs:
        for y in ys:
            p.cylinder(x, y, z0, z1, r0, r1, mat, 16)


# ----------------------------------------------------------------------------------------------- fauteuils
def f_club(p, M):
    # Club : gros accoudoirs roulés, dossier bas et enveloppant, cuir, petits pieds en bois.
    c = M["tissu"]
    W, D = 0.9, 0.86
    p.cushion(-W / 2, -D / 2, 0.1, W / 2, D / 2, 0.4, c, 0.06)                       # caisse
    for sx in (-1, 1):
        x0, x1 = sorted((sx * W / 2, sx * (W / 2 - 0.2)))
        p.cushion(x0, -D / 2, 0.1, x1, D / 2, 0.64, c, 0.09)                          # accoudoirs roulés
    p.cushion(-W / 2 + 0.05, D / 2 - 0.24, 0.3, W / 2 - 0.05, D / 2, 0.82, c, 0.09)   # dossier
    p.cushion(-W / 2 + 0.2, -D / 2 + 0.02, 0.36, W / 2 - 0.2, D / 2 - 0.2, 0.47, c, 0.05)   # coussin d'assise
    _legs(p, (-W / 2 + 0.08, W / 2 - 0.08), (-D / 2 + 0.08, D / 2 - 0.08), 0.1, 0.022, 0.028, M["bois"])


def f_scandinave(p, M):
    # Scandinave : cadre en bois massif, pieds fuselés, accoudoirs plats, coussins d'assise et de dossier séparés.
    b, c = M["bois"], M["tissu"]
    W, D = 0.74, 0.8
    for sx in (-1, 1):
        x = sx * (W / 2 - 0.03)
        p.cylinder(x, -D / 2 + 0.06, 0.0, 0.6, 0.018, 0.026, b, 16)                   # pieds avant -> support d'accoudoir
        p.box(x - 0.025, D / 2 - 0.1, 0.0, x + 0.025, D / 2 - 0.05, 0.36, b, 0.01)
        p.box(x - 0.035, -D / 2 + 0.02, 0.6, x + 0.035, D / 2 - 0.06, 0.635, b, 0.012)   # accoudoir
        p.box(x - 0.02, -D / 2 + 0.06, 0.3, x + 0.02, D / 2 - 0.08, 0.34, b, 0.008)   # traverse latérale
    for y in (-D / 2 + 0.06, D / 2 - 0.08):
        p.box(-W / 2 + 0.03, y - 0.02, 0.3, W / 2 - 0.03, y + 0.02, 0.36, b, 0.008)
    # Dossier : montants inclinés vers l'arrière, coussin.
    for sx in (-1, 1):
        bm = p.box(sx * (W / 2 - 0.05) - 0.02, D / 2 - 0.1, 0.34, sx * (W / 2 - 0.05) + 0.02, D / 2 - 0.06, 0.92, b, 0.008)
        _rot_x(bm, -0.18, (0.0, D / 2 - 0.08, 0.34))
    p.box(-W / 2 + 0.06, -D / 2 + 0.06, 0.34, W / 2 - 0.06, D / 2 - 0.1, 0.37, b, 0.006)   # sangles / fond
    p.cushion(-W / 2 + 0.07, -D / 2 + 0.04, 0.36, W / 2 - 0.07, D / 2 - 0.16, 0.46, c, 0.04)
    bm = p.cushion(-W / 2 + 0.08, D / 2 - 0.2, 0.46, W / 2 - 0.08, D / 2 - 0.1, 0.88, c, 0.045)
    _rot_x(bm, -0.18, (0.0, D / 2 - 0.1, 0.4))


def f_bergere(p, M):
    # Bergère : cadre mouluré apparent (peint ou doré), dossier cintré capitonné, manchettes, pieds tournés.
    b, c = M["bois"], M["tissu"]
    W, D = 0.72, 0.74
    _legs(p, (-W / 2 + 0.05, W / 2 - 0.05), (-D / 2 + 0.05, D / 2 - 0.05), 0.3, 0.016, 0.026, b)
    p.box(-W / 2, -D / 2, 0.3, W / 2, D / 2, 0.38, b, 0.015)                          # ceinture
    p.cushion(-W / 2 + 0.03, -D / 2 + 0.02, 0.37, W / 2 - 0.03, D / 2 - 0.1, 0.48, c, 0.04)
    # Dossier : panneau tapissé à sommet cintré, encadré de bois.
    n = 18
    top = [(-(W / 2 - 0.04) * math.cos(math.pi * k / n), 0.95 + 0.1 * math.sin(math.pi * k / n)) for k in range(n + 1)]
    lits._panel(p, [(-(W / 2 - 0.04), 0.4)] + top + [(W / 2 - 0.04, 0.4)], D / 2 - 0.06, 0.06, c)
    for (xa, za), (xb, zb) in zip(top, top[1:]):
        p.bar((xa, D / 2 - 0.06, za + 0.01), (xb, D / 2 - 0.06, zb + 0.01), 0.02, b)
    for sx in (-1, 1):
        p.box(sx * (W / 2 - 0.04) - 0.02, D / 2 - 0.09, 0.38, sx * (W / 2 - 0.04) + 0.02, D / 2 - 0.03, 0.96, b, 0.008)
        for row in range(3):
            for k in range(3):
                x = -W / 2 + 0.16 + (k + (0.5 if row % 2 else 0)) * (W - 0.32) / 3
                if abs(x) < W / 2 - 0.1:
                    p.sphere(x, D / 2 - 0.095, 0.6 + row * 0.12, 0.009, c, 0.6)
        # Accoudoir : manchette tapissée sur une console en bois.
        x = sx * (W / 2 - 0.03)
        p.box(x - 0.025, -D / 2 + 0.04, 0.38, x + 0.025, -D / 2 + 0.09, 0.64, b, 0.01)
        p.cushion(x - 0.035, -D / 2 + 0.02, 0.62, x + 0.035, D / 2 - 0.08, 0.68, c, 0.02)
        p.box(x - 0.03, -D / 2 + 0.02, 0.6, x + 0.03, D / 2 - 0.08, 0.625, b, 0.008)


def f_coquille(p, M):
    # Coquille : assise ronde et dossier en éventail à côtes verticales, velours, piètement fin en métal.
    c = M["tissu"]
    R = 0.4
    _legs(p, (-0.28, 0.28), (-0.24, 0.26), 0.3, 0.011, 0.014, M["metal"])
    bm = p.cylinder(0.0, -0.02, 0.3, 0.45, 1.0, 1.0, c, 40)
    for v in bm.verts:
        v.co.x *= R
        v.co.y = -0.02 + (v.co.y + 0.02) * 0.36
    n = 9
    for k in range(n):
        a = math.pi * (k + 0.5) / n
        x, y = -math.cos(a) * (R - 0.04), 0.06 + math.sin(a) * 0.26
        bm = p.cushion(x - 0.055, y - 0.05, 0.38, x + 0.055, y + 0.05, 0.84 + 0.08 * math.sin(a), c, 0.045)
        _rot_x(bm, -0.1 * math.sin(a), (x, y, 0.4))


def f_rotin(p, M):
    # Rotin : coque tressée arrondie (accoudoirs pleins), pieds en bois, coussin d'assise et coussin de dos.
    o, c = M["osier"], M["tissu"]
    W, D = 0.8, 0.78
    _legs(p, (-W / 2 + 0.1, W / 2 - 0.1), (-D / 2 + 0.1, D / 2 - 0.1), 0.16, 0.018, 0.022, M["bois"])
    p.cushion(-W / 2, -D / 2, 0.16, W / 2, D / 2, 0.36, o, 0.06)
    for sx in (-1, 1):
        x0, x1 = sorted((sx * W / 2, sx * (W / 2 - 0.1)))
        p.cushion(x0, -D / 2, 0.3, x1, D / 2, 0.64, o, 0.05)
    p.cushion(-W / 2, D / 2 - 0.1, 0.3, W / 2, D / 2, 0.86, o, 0.05)
    p.cushion(-W / 2 + 0.1, -D / 2 + 0.03, 0.35, W / 2 - 0.1, D / 2 - 0.1, 0.45, c, 0.05)
    bm = p.cushion(-W / 2 + 0.12, D / 2 - 0.22, 0.45, W / 2 - 0.12, D / 2 - 0.1, 0.8, c, 0.06)
    _rot_x(bm, -0.12, (0.0, D / 2 - 0.1, 0.45))


def f_cocon(p, M):
    # Cocon : tout en rondeur, bas et profond ; un gros boudin en U (dossier et accoudoirs) autour de l'assise.
    c = M["tissu"]
    R, D = 0.46, 0.86
    p.cushion(-R, -D / 2, 0.0, R, D / 2, 0.3, c, 0.12)
    n = 9
    for k in range(n):   # boudin : segments arrondis qui se chevauchent sur un demi-cercle (côté mur)
        a = math.pi * k / (n - 1)
        x, y = -math.cos(a) * (R - 0.12), 0.02 + math.sin(a) * (D / 2 - 0.14)
        h = 0.62 + 0.14 * math.sin(a)
        p.cushion(x - 0.12, y - 0.12, 0.2, x + 0.12, y + 0.12, h, c, 0.11)
    for sx in (-1, 1):   # bras jusqu'à l'avant
        x0, x1 = sorted((sx * R, sx * (R - 0.22)))
        p.cushion(x0, -D / 2 + 0.02, 0.2, x1, 0.05, 0.6, c, 0.11)
    p.cushion(-R + 0.2, -D / 2 + 0.03, 0.28, R - 0.2, D / 2 - 0.3, 0.42, c, 0.08)


def f_lounge(p, M):
    # Lounge des années 60 : coque en bois courbé (assise et dossier), coussins de cuir, base pivotante en étoile.
    b, c = M["bois"], M["tissu"]
    for k in range(5):
        a = 2 * math.pi * k / 5 + 0.3
        p.bar((0.0, 0.0, 0.12), (math.cos(a) * 0.34, math.sin(a) * 0.34, 0.03), 0.018, M["metal"])
    p.cylinder(0.0, 0.0, 0.1, 0.3, 0.03, 0.03, M["metal"], 16)
    p.box(-0.38, -0.4, 0.3, 0.38, 0.22, 0.34, b, 0.02)
    p.cushion(-0.36, -0.4, 0.34, 0.36, 0.2, 0.43, c, 0.04)
    bm = p.box(-0.38, 0.2, 0.32, 0.38, 0.25, 0.92, b, 0.02)
    _rot_x(bm, -0.25, (0.0, 0.22, 0.34))
    bm = p.cushion(-0.36, 0.13, 0.4, 0.36, 0.21, 0.9, c, 0.04)
    _rot_x(bm, -0.25, (0.0, 0.22, 0.34))
    for sx in (-1, 1):
        p.box(sx * 0.4 - 0.03, -0.3, 0.52, sx * 0.4 + 0.03, 0.12, 0.56, b, 0.012)
        p.box(sx * 0.4 - 0.015, -0.12, 0.34, sx * 0.4 + 0.015, -0.06, 0.53, b, 0.006)


def f_cantilever(p, M):
    # Porte-à-faux : tube chromé continu (un seul piètement en luge), assise et dossier en cuir tendu.
    m, c = M["metal"], M["tissu"]
    W = 0.6
    r = 0.014
    for sx in (-1, 1):
        x = sx * (W / 2)
        p.bar((x, -0.36, 0.0), (x, 0.3, 0.0), r, m)
        p.bar((x, -0.36, 0.0), (x, -0.4, 0.44), r, m)
        p.bar((x, -0.4, 0.44), (x, 0.18, 0.44), r, m)
        p.bar((x, 0.18, 0.44), (x, 0.24, 0.92), r, m)
        p.bar((x, -0.34, 0.66), (x, 0.2, 0.66), r, m)          # accoudoir
        p.bar((x, -0.34, 0.66), (x, -0.38, 0.45), r, m)
    p.bar((-W / 2, 0.24, 0.92), (W / 2, 0.24, 0.92), r, m)
    p.bar((-W / 2, 0.3, 0.0), (W / 2, 0.3, 0.0), r, m)
    p.cushion(-W / 2 + 0.01, -0.4, 0.42, W / 2 - 0.01, 0.17, 0.47, c, 0.02)
    bm = p.cushion(-W / 2 + 0.01, 0.16, 0.5, W / 2 - 0.01, 0.2, 0.9, c, 0.015)
    _rot_x(bm, -0.12, (0.0, 0.18, 0.46))


def f_oreilles(p, M):
    # À oreilles : haut dossier à joues, accoudoirs roulés, pieds en bois foncé, velours.
    c, b = M["tissu"], M["bois"]
    W, D = 0.82, 0.82
    _legs(p, (-W / 2 + 0.07, W / 2 - 0.07), (-D / 2 + 0.07, D / 2 - 0.07), 0.14, 0.018, 0.024, b)
    p.cushion(-W / 2, -D / 2, 0.14, W / 2, D / 2, 0.38, c, 0.04)
    p.cushion(-W / 2 + 0.03, D / 2 - 0.16, 0.36, W / 2 - 0.03, D / 2, 1.12, c, 0.06)
    for sx in (-1, 1):
        x0, x1 = sorted((sx * W / 2, sx * (W / 2 - 0.13)))
        p.cushion(x0, -D / 2, 0.36, x1, D / 2 - 0.1, 0.62, c, 0.06)                 # accoudoir
        x0, x1 = sorted((sx * W / 2, sx * (W / 2 - 0.08)))
        p.cushion(x0, D / 2 - 0.38, 0.6, x1, D / 2 - 0.1, 1.06, c, 0.04)            # oreille
    p.cushion(-W / 2 + 0.13, -D / 2 + 0.02, 0.36, W / 2 - 0.13, D / 2 - 0.16, 0.47, c, 0.05)


def f_relax(p, M):
    # Relax : grand fauteuil rembourré à coussins superposés, repose-pieds replié devant, cuir ou tissu.
    c = M["tissu"]
    W, D = 0.92, 0.92
    p.cushion(-W / 2, -D / 2 + 0.04, 0.06, W / 2, D / 2, 0.4, c, 0.05)
    p.box(-W / 2 + 0.05, -D / 2 + 0.05, 0.0, W / 2 - 0.05, D / 2 - 0.05, 0.06, "MEUBLE_peint_noir_mat", 0.004)
    for sx in (-1, 1):
        x0, x1 = sorted((sx * W / 2, sx * (W / 2 - 0.17)))
        p.cushion(x0, -D / 2 + 0.04, 0.3, x1, D / 2, 0.66, c, 0.07)
    p.cushion(-W / 2 + 0.17, -D / 2, 0.08, W / 2 - 0.17, -D / 2 + 0.08, 0.38, c, 0.03)   # repose-pieds replié
    p.cushion(-W / 2 + 0.17, -D / 2 + 0.04, 0.36, W / 2 - 0.17, D / 2 - 0.24, 0.49, c, 0.05)
    for k, (z0, z1) in enumerate(((0.45, 0.72), (0.7, 1.05))):
        bm = p.cushion(-W / 2 + 0.17, D / 2 - 0.26 + 0.02 * k, z0, W / 2 - 0.17, D / 2 - 0.02, z1, c, 0.08)
        _rot_x(bm, -0.1, (0.0, D / 2, 0.45))


# ----------------------------------------------------------------------------------------------- la gamme
V = lits.V
T = "MEUBLE_tissu_"

# id -> (nom, description, prix (centièmes d'ance), hauteur d'assise, face du dossier (Blender y), fonction, coloris,
# nom et description anglais)
ARMCHAIRS = {
    "armchair_scandinave": ("Fauteuil scandinave", "Cadre en bois massif, coussins d'assise et de dossier.", 65000, 0.46, 0.2,
                            f_scandinave, [
        V("chene", "#C69C6D", bois="MEUBLE_bois_chene", tissu=T + "lin_gris"),
        V("lin_moutarde", "#C99E42", bois="MEUBLE_bois_chene_blanchi", tissu=T + "lin_moutarde"),
        V("lin_petrole", "#2D5C66", bois="MEUBLE_bois_noyer_fume", tissu=T + "lin_petrole")],
                            ("Scandinavian armchair", "Solid wood frame, seat and back cushions.")),
    "armchair_rotin": ("Fauteuil en rotin", "Coque tressée arrondie et coussins moelleux.", 70000, 0.45, 0.17, f_rotin, [
        V("osier_naturel", "#C7A370", osier=T + "osier_naturel", bois="MEUBLE_bois_teck", tissu=T + "lin_blanc"),
        V("osier_blanc", "#EAE6DA", osier=T + "osier_blanc", bois="MEUBLE_bois_chene_blanchi", tissu=T + "lin_sauge"),
        V("osier_gris", "#99968F", osier=T + "osier_gris", bois="MEUBLE_bois_noyer_fume", tissu=T + "lin_terracotta")],
                       ("Rattan armchair", "Rounded woven shell and soft cushions.")),
    "armchair_coquille": ("Fauteuil coquille", "Dossier en éventail à côtes, velours, pieds fins.", 85000, 0.45, 0.24, f_coquille, [
        V("velours_vert", "#4D6B55", tissu=T + "velours_vert", metal="MEUBLE_metal_laiton"),
        V("velours_rose", "#D9A09B", tissu=T + "velours_rose", metal="MEUBLE_metal_laiton"),
        V("velours_terracotta", "#B8613F", tissu=T + "velours_terracotta", metal="MEUBLE_metal_noir")],
                          ("Shell armchair", "Fan-shaped channelled back, velvet, slim legs.")),
    "armchair_cantilever": ("Fauteuil tube et cuir", "Tube chromé en porte-à-faux, cuir tendu.", 90000, 0.47, 0.16,
                            f_cantilever, [
        V("chrome_cognac", "#8A5532", metal="MEUBLE_metal_chrome", tissu=T + "cuir_cognac"),
        V("chrome_noir", "#26221F", metal="MEUBLE_metal_chrome", tissu=T + "cuir_noir"),
        V("noir_cognac", "#1E1E20", metal="MEUBLE_metal_noir", tissu=T + "cuir_cognac")],
                            ("Tubular leather armchair", "Cantilevered chrome tube, stretched leather.")),
    "armchair_bergere": ("Bergère", "Cadre mouluré, dossier cintré capitonné, pieds tournés.", 110000, 0.48, 0.27, f_bergere, [
        V("blanc_lin", "#F1EFEA", bois="MEUBLE_peint_blanc", tissu=T + "lin_sable"),
        V("dore_velours", "#C9A35C", bois="MEUBLE_peint_dore", tissu=T + "velours_vert"),
        V("noyer_velours", "#5B4232", bois="MEUBLE_bois_noyer_fume", tissu=T + "velours_bleu")],
                         ("Bergère", "Carved frame, arched tufted back, turned legs.")),
    "armchair_cocon": ("Fauteuil cocon", "Tout en rondeur, bas et profond.", 120000, 0.42, 0.16, f_cocon, [
        V("bouclette_ecru", "#EDE6D4", tissu=T + "bouclette_ecru"),
        V("bouclette_gris", "#A8A6A0", tissu=T + "bouclette_gris"),
        V("velours_ocre", "#C78C40", tissu=T + "velours_ocre")],
                       ("Cocoon armchair", "All curves, low and deep.")),
    "armchair_oreilles": ("Fauteuil à oreilles", "Haut dossier à joues et accoudoirs roulés.", 130000, 0.47, 0.25, f_oreilles, [
        V("velours_vert", "#4D6B55", tissu=T + "velours_vert", bois="MEUBLE_bois_noyer_fume"),
        V("velours_bleu", "#2E3C5E", tissu=T + "velours_bleu", bois="MEUBLE_bois_chene_noir"),
        V("lin_gris", "#B3B3B1", tissu=T + "lin_gris", bois="MEUBLE_bois_chene")],
                          ("Wingback armchair", "High winged back and rolled arms.")),
    "armchair_club": ("Fauteuil club", "Gros accoudoirs roulés et cuir patiné.", 160000, 0.47, 0.18, f_club, [
        V("cuir_cognac", "#8A5532", tissu=T + "cuir_cognac", bois="MEUBLE_bois_noyer_fume"),
        V("cuir_noir", "#26221F", tissu=T + "cuir_noir", bois="MEUBLE_bois_chene_noir"),
        V("velours_vert", "#4D6B55", tissu=T + "velours_vert", bois="MEUBLE_bois_noyer_fume")],
                      ("Club armchair", "Big rolled arms and patinated leather.")),
    "armchair_relax": ("Fauteuil relax", "Grand fauteuil rembourré, repose-pieds intégré.", 180000, 0.49, 0.2, f_relax, [
        V("cuir_cognac", "#8A5532", tissu=T + "cuir_cognac"),
        V("velours_gris", "#8C8C8E", tissu=T + "velours_gris"),
        V("lin_sable", "#D4C2A3", tissu=T + "lin_sable")],
                       ("Recliner", "Large padded armchair with a built-in footrest.")),
    "armchair_lounge": ("Fauteuil lounge", "Bois courbé et cuir, sur un pied pivotant.", 250000, 0.43, 0.13, f_lounge, [
        V("noyer_noir", "#26221F", bois="MEUBLE_bois_noyer_fume", tissu=T + "cuir_noir", metal="MEUBLE_metal_noir"),
        V("chene_cognac", "#8A5532", bois="MEUBLE_bois_chene", tissu=T + "cuir_cognac", metal="MEUBLE_metal_chrome"),
        V("frene_blanc", "#F0EEE9", bois="MEUBLE_bois_clair", tissu=T + "cuir_blanc", metal="MEUBLE_metal_chrome")],
                        ("Lounge chair", "Bent wood and leather on a swivel base.")),
}

def resolve(roles):
    m = {"metal": "MEUBLE_metal_noir", "bois": "MEUBLE_bois_chene", "osier": "MEUBLE_tissu_osier_naturel"}
    m.update(roles)
    return m


def catalog():
    out = {}
    for fid, (name, desc, price, seat, back, fn, variants, en) in ARMCHAIRS.items():
        out[fid] = {"name": name, "description": desc, "price": price, "w": 1, "d": 1, "category": "living",
                    "attrs": [("seat", "%g" % seat), ("back", "%g" % -back), ("actions", "sit"), ("serves", "facing")],
                    "color": "#E7C9A9", "variants": variants, "build": fn, "resolve": resolve, "en": en, "style": fid,
                    "size": "armchair"}
    return out
