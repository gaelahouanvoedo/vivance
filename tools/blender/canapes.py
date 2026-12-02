"""Gamme de canapés de Vivance (deux et trois places), chacun en plusieurs coloris.

Format commun des gammes (tools/blender/gammes.py). Repère : X largeur, -Y = devant (où l'on s'assoit), dossier vers +Y,
Z en haut, sol à 0, en mètres ; meuble centré sur son emprise (2 ou 3 cases de large, 1 de profondeur).
Cotes d'usage données au catalogue : `seat` = dessus des coussins d'assise, `back` = face avant du dossier depuis le
centre (négatif ; dans Blender, y = -back), `places` = milieu de chaque place le long de X.
"""
import math

import lits
import sieges

MATERIALS = {
    "MEUBLE_tissu_lin_ecru": ((1.0, 1.0, 1.0), "rough_linen.jpg", 0.5, (0.9, 0.87, 0.8)),
    "MEUBLE_tissu_lin_bleu_gris": ((1.0, 1.0, 1.0), "rough_linen.jpg", 0.5, (0.52, 0.6, 0.66)),
    "MEUBLE_tissu_velours_bordeaux": ((1.0, 1.0, 1.0), "velour_velvet.jpg", 0.4, (0.45, 0.12, 0.16)),
    "MEUBLE_tissu_velours_moutarde": ((1.0, 1.0, 1.0), "velour_velvet.jpg", 0.4, (0.8, 0.6, 0.22)),
}

FINISHES = {
    "lin_ecru": ("Lin écru", "Ecru linen"), "lin_bleu_gris": ("Lin bleu-gris", "Blue-grey linen"),
    "velours_bordeaux": ("Velours bordeaux", "Burgundy velvet"), "velours_moutarde": ("Velours moutarde", "Mustard velvet"),
    "chene_lin": ("Chêne et lin gris", "Oak and grey linen"), "noyer_lin": ("Noyer et lin bleu pétrole", "Walnut and teal linen"),
    "blanchi_lin": ("Chêne blanchi et lin moutarde", "Whitewashed oak and mustard linen"),
    "teck_lin": ("Teck et lin écru", "Teak and ecru linen"),
}

Y0, Y1 = -0.44, 0.46     # devant, dos (Blender)
_rot_x = sieges._rot_x
_legs = sieges._legs


def seats(p, x0, x1, n, y0, y1, z0, z1, mat, r=0.05):
    w = (x1 - x0) / n
    for k in range(n):
        p.cushion(x0 + k * w + 0.004, y0, z0, x0 + (k + 1) * w - 0.004, y1, z1, mat, r)


def backs(p, x0, x1, n, y0, y1, z0, z1, mat, r=0.07, tilt=-0.14):
    w = (x1 - x0) / n
    for k in range(n):
        bm = p.cushion(x0 + k * w + 0.008, y0, z0, x0 + (k + 1) * w - 0.008, y1, z1, mat, r)
        _rot_x(bm, tilt, (0.0, y1, z0))


def throw_pillows(p, xs, y, z, mat, size=0.4):
    for x in xs:
        bm = p.cushion(x - size / 2, y - 0.07, z, x + size / 2, y + 0.07, z + size * 0.9, mat, 0.06)
        _rot_x(bm, -0.25, (x, y, z))


# ----------------------------------------------------------------------------------------------- modèles
def s_clicclac(p, M):
    # Banquette clic-clac 2 places : matelas épais sur structure métal, dossier matelassé, sans accoudoirs.
    W = 1.9
    c = M["tissu"]
    _legs(p, (-W / 2 + 0.08, W / 2 - 0.08), (Y0 + 0.1, Y1 - 0.12), 0.12, 0.012, 0.012, M["metal"])
    p.box(-W / 2 + 0.02, Y0 + 0.04, 0.12, W / 2 - 0.02, Y1 - 0.06, 0.16, M["metal"], 0.006)
    p.cushion(-W / 2, Y0, 0.16, W / 2, 0.22, 0.44, c, 0.06)
    bm = p.cushion(-W / 2, 0.12, 0.42, W / 2, 0.34, 0.86, c, 0.06)
    _rot_x(bm, -0.25, (0.0, 0.34, 0.42))
    for k in range(1, 4):
        x = -W / 2 + k * W / 4
        p.box(x - 0.004, Y0 - 0.002, 0.2, x + 0.004, 0.22, 0.441, c, 0.003)   # piqûres
    throw_pillows(p, (-0.6, 0.6), 0.12, 0.44, M["coussin"])


def s_compact(p, M):
    # Compact 2 places : lignes droites, accoudoirs fins, pieds de métal fins.
    W, arm = 1.7, 0.12
    c = M["tissu"]
    _legs(p, (-W / 2 + 0.06, W / 2 - 0.06), (Y0 + 0.06, Y1 - 0.06), 0.16, 0.01, 0.014, M["metal"])
    p.box(-W / 2, Y0 + 0.02, 0.16, W / 2, Y1, 0.32, c, 0.03)
    for sx in (-1, 1):
        x0, x1 = sorted((sx * W / 2, sx * (W / 2 - arm)))
        p.cushion(x0, Y0 + 0.02, 0.16, x1, Y1, 0.6, c, 0.04)
    p.cushion(-W / 2 + arm, 0.24, 0.3, W / 2 - arm, Y1, 0.8, c, 0.04)
    seats(p, -W / 2 + arm, W / 2 - arm, 2, Y0, 0.24, 0.32, 0.45, c, 0.04)
    backs(p, -W / 2 + arm, W / 2 - arm, 2, 0.08, 0.24, 0.45, 0.78, c, 0.05, -0.1)


def s_scandinave(p, M):
    # Scandinave 3 places : cadre en bois massif apparent, pieds fuselés, accoudoirs plats, coussins séparés.
    W = 2.2
    b, c = M["bois"], M["tissu"]
    for sx in (-1, 1):
        x = sx * (W / 2 - 0.03)
        p.cylinder(x, Y0 + 0.08, 0.0, 0.6, 0.02, 0.028, b, 16)
        p.box(x - 0.025, Y1 - 0.12, 0.0, x + 0.025, Y1 - 0.07, 0.36, b, 0.01)
        p.box(x - 0.04, Y0 + 0.03, 0.6, x + 0.04, Y1 - 0.08, 0.64, b, 0.012)
        p.box(x - 0.02, Y0 + 0.08, 0.3, x + 0.02, Y1 - 0.1, 0.34, b, 0.008)
    for x in (-0.36, 0.36):
        p.cylinder(x, Y0 + 0.08, 0.0, 0.3, 0.018, 0.024, b, 14)
    for y in (Y0 + 0.08, Y1 - 0.1):
        p.box(-W / 2 + 0.03, y - 0.02, 0.3, W / 2 - 0.03, y + 0.02, 0.36, b, 0.008)
    for x in (-W / 2 + 0.06, -0.36, 0.36, W / 2 - 0.06):
        bm = p.box(x - 0.02, Y1 - 0.12, 0.34, x + 0.02, Y1 - 0.08, 0.86, b, 0.008)
        _rot_x(bm, -0.18, (0.0, Y1 - 0.1, 0.34))
    p.box(-W / 2 + 0.06, Y0 + 0.08, 0.34, W / 2 - 0.06, Y1 - 0.12, 0.37, b, 0.006)
    seats(p, -W / 2 + 0.07, W / 2 - 0.07, 3, Y0 + 0.05, Y1 - 0.18, 0.36, 0.46, c, 0.04)
    for k in range(3):
        w = (W - 0.14) / 3
        x0 = -W / 2 + 0.07 + k * w
        bm = p.cushion(x0 + 0.01, Y1 - 0.24, 0.46, x0 + w - 0.01, Y1 - 0.12, 0.84, c, 0.045)
        _rot_x(bm, -0.18, (0.0, Y1 - 0.12, 0.4))


def s_rotin(p, M):
    # Rotin 2 places : caisse tressée arrondie, accoudoirs pleins, coussins de lin.
    W = 1.6
    o, c = M["osier"], M["tissu"]
    _legs(p, (-W / 2 + 0.1, W / 2 - 0.1), (Y0 + 0.1, Y1 - 0.1), 0.14, 0.018, 0.022, M["bois"])
    p.cushion(-W / 2, Y0, 0.14, W / 2, Y1, 0.34, o, 0.06)
    for sx in (-1, 1):
        x0, x1 = sorted((sx * W / 2, sx * (W / 2 - 0.1)))
        p.cushion(x0, Y0, 0.3, x1, Y1, 0.64, o, 0.05)
    p.cushion(-W / 2, Y1 - 0.1, 0.3, W / 2, Y1, 0.84, o, 0.05)
    seats(p, -W / 2 + 0.1, W / 2 - 0.1, 2, Y0 + 0.03, Y1 - 0.1, 0.33, 0.45, c, 0.05)
    backs(p, -W / 2 + 0.12, W / 2 - 0.12, 2, Y1 - 0.24, Y1 - 0.1, 0.45, 0.8, c, 0.06, -0.12)
    throw_pillows(p, (-0.5, 0.5), Y1 - 0.28, 0.45, M["coussin"], 0.34)


def s_lin(p, M):
    # Housse en lin 3 places : formes généreuses et souples, accoudoirs ronds, jupe jusqu'au sol.
    W, arm = 2.4, 0.2
    c = M["tissu"]
    p.cushion(-W / 2, Y0 + 0.02, 0.0, W / 2, Y1, 0.34, c, 0.04)
    for sx in (-1, 1):
        x0, x1 = sorted((sx * W / 2, sx * (W / 2 - arm)))
        p.cushion(x0, Y0 + 0.02, 0.0, x1, Y1, 0.62, c, 0.1)
    p.cushion(-W / 2 + arm - 0.02, 0.24, 0.3, W / 2 - arm + 0.02, Y1, 0.66, c, 0.06)
    seats(p, -W / 2 + arm, W / 2 - arm, 3, Y0, 0.26, 0.32, 0.46, c, 0.06)
    backs(p, -W / 2 + arm, W / 2 - arm, 3, 0.06, 0.26, 0.46, 0.9, c, 0.09, -0.16)
    throw_pillows(p, (-0.8, 0.8), 0.04, 0.46, M["coussin"])


def s_velours(p, M):
    # Velours rétro 2 places : dossier arrondi d'une pièce à côtes verticales, accoudoirs ronds, pieds fuselés laiton.
    W = 1.8
    c = M["tissu"]
    _legs(p, (-W / 2 + 0.1, W / 2 - 0.1), (Y0 + 0.1, Y1 - 0.1), 0.16, 0.01, 0.018, M["metal"])
    p.cushion(-W / 2 + 0.05, Y0 + 0.02, 0.16, W / 2 - 0.05, Y1, 0.34, c, 0.08)
    for sx in (-1, 1):   # accoudoirs en rouleau
        x = sx * (W / 2 - 0.11)
        p.cylinder(x, Y0 + 0.02, 0.16, 0.6, 0.11, 0.11, c, 32)
        p.cushion(x - 0.11, Y0 + 0.02, 0.16, x + 0.11, Y1, 0.6, c, 0.1)
    n = 10
    for k in range(n):   # côtes du dossier, plus hautes au milieu
        x0 = -W / 2 + 0.1 + k * (W - 0.2) / n
        h = 0.76 + 0.1 * math.sin(math.pi * (k + 0.5) / n)
        bm = p.cushion(x0 + 0.004, 0.24, 0.32, x0 + (W - 0.2) / n - 0.004, Y1, h, c, 0.06)
        _rot_x(bm, -0.08, (0.0, Y1, 0.32))
    p.cushion(-W / 2 + 0.22, Y0, 0.32, W / 2 - 0.22, 0.26, 0.46, c, 0.06)   # assise d'une pièce


def s_cuir(p, M):
    # Cuir moderne 3 places : assise fine sur piètement chromé en luge, coussins de cuir piqués, accoudoirs bas.
    W, arm = 2.3, 0.1
    c, m = M["tissu"], M["metal"]
    for sx in (-1, 1):
        x = sx * (W / 2 - 0.12)
        a, b = (x, Y0 + 0.08, 0.012), (x, Y1 - 0.08, 0.012)
        for u, v in ((a, b), (a, (x, Y0 + 0.1, 0.2)), (b, (x, Y1 - 0.1, 0.2))):
            p.bar(u, v, 0.014, m, 14)
    p.box(-W / 2, Y0 + 0.04, 0.2, W / 2, Y1, 0.3, m, 0.006)
    for sx in (-1, 1):
        x0, x1 = sorted((sx * W / 2, sx * (W / 2 - arm)))
        p.cushion(x0, Y0 + 0.04, 0.2, x1, Y1, 0.55, c, 0.03)
    p.cushion(-W / 2 + arm, 0.3, 0.28, W / 2 - arm, Y1, 0.78, c, 0.03)
    seats(p, -W / 2 + arm, W / 2 - arm, 3, Y0 + 0.02, 0.3, 0.3, 0.44, c, 0.03)
    backs(p, -W / 2 + arm, W / 2 - arm, 3, 0.14, 0.3, 0.44, 0.76, c, 0.04, -0.08)


def s_modulable(p, M):
    # Modulable 3 places : très profond et bas, gros coussins, socle en retrait, accoudoirs larges.
    W, arm = 2.6, 0.26
    c = M["tissu"]
    p.box(-W / 2 + 0.05, Y0 + 0.06, 0.0, W / 2 - 0.05, Y1 - 0.04, 0.06, "CITY_dark", 0.004)
    p.cushion(-W / 2, Y0, 0.06, W / 2, Y1, 0.3, c, 0.03)
    for sx in (-1, 1):
        x0, x1 = sorted((sx * W / 2, sx * (W / 2 - arm)))
        p.cushion(x0, Y0, 0.06, x1, Y1, 0.56, c, 0.05)
    p.cushion(-W / 2 + arm, 0.26, 0.28, W / 2 - arm, Y1, 0.62, c, 0.05)
    seats(p, -W / 2 + arm, W / 2 - arm, 3, Y0, 0.26, 0.28, 0.43, c, 0.06)
    backs(p, -W / 2 + arm, W / 2 - arm, 3, 0.04, 0.26, 0.43, 0.82, c, 0.1, -0.18)
    throw_pillows(p, (-0.86, -0.5, 0.86), 0.02, 0.43, M["coussin"], 0.42)


def s_chesterfield(p, M):
    # Chesterfield 3 places : accoudoirs roulés à la hauteur du dossier, capitons, cuir patiné, petits pieds tournés.
    W = 2.3
    c = M["tissu"]
    for x in (-W / 2 + 0.1, -0.35, 0.35, W / 2 - 0.1):
        for y in (Y0 + 0.1, Y1 - 0.1):
            p.cylinder(x, y, 0.0, 0.1, 0.022, 0.03, M["bois"], 14)
            p.sphere(x, y, 0.035, 0.032, M["bois"], 0.8, 14)
    p.box(-W / 2 + 0.04, Y0 + 0.03, 0.1, W / 2 - 0.04, Y1 - 0.02, 0.32, c, 0.03)
    for sx in (-1, 1):   # accoudoirs roulés
        x = sx * (W / 2 - 0.12)
        p.box(x - 0.1, Y0 + 0.03, 0.1, x + 0.1, Y1 - 0.02, 0.64, c, 0.03)
        p.bar((sx * (W / 2 - 0.1), Y0 + 0.0, 0.66), (sx * (W / 2 - 0.1), Y1 - 0.02, 0.66), 0.1, c, 28)
    p.box(-W / 2 + 0.14, 0.24, 0.32, W / 2 - 0.14, Y1 - 0.02, 0.66, c, 0.02)   # dossier droit
    p.bar((-W / 2 + 0.1, 0.36, 0.68), (W / 2 - 0.1, 0.36, 0.68), 0.1, c, 28)   # rouleau du dossier
    for z, n in ((0.42, 9), (0.55, 10)):   # capitons
        for k in range(n):
            x = -W / 2 + 0.24 + (k + (0.5 if n == 9 else 0.0)) * (W - 0.48) / 9
            if abs(x) < W / 2 - 0.2:
                p.sphere(x, 0.239, z + 0.03, 0.012, c, 0.6, 10)
    for sx in (-1, 1):
        for row in range(3):
            for k in range(3):
                p.sphere(sx * (W / 2 - 0.22) - sx * 0.0, Y0 + 0.12 + k * 0.22, 0.4 + row * 0.08, 0.012, c, 0.6, 10)
    seats(p, -W / 2 + 0.22, W / 2 - 0.22, 3, Y0, 0.24, 0.32, 0.46, c, 0.03)


def s_courbe(p, M):
    # Courbe 3 places : socle, assise et dossier d'une seule pièce le long d'un arc (les bouts reculent), boudins arrondis
    # au bord de l'assise et sur le dossier, bouclette, sans pieds visibles.
    W, c = 2.5, M["tissu"]
    R = 3.66                     # rayon de l'arc : les bouts reculent de 22 cm
    n = 40
    xs = [-W / 2 + W * k / n for k in range(n + 1)]
    f = [R - math.sqrt(R * R - x * x) for x in xs]

    def band(a, b, z0, z1, mat):   # volume entre deux courbes décalées (a devant, b derrière), de z0 à z1
        pts = [(x, Y0 + a + fx) for x, fx in zip(xs, f)] + [(x, Y0 + b + fx) for x, fx in reversed(list(zip(xs, f)))]
        p.prism(pts, z0, z1, mat)

    def roll(off, z, r, x0=0, x1=None):   # boudin le long de l'arc
        x1 = n if x1 is None else x1
        for k in range(x0, x1):
            p.bar((xs[k], Y0 + off + f[k], z), (xs[k + 1], Y0 + off + f[k + 1], z), r, c, 20)
            p.sphere(xs[k], Y0 + off + f[k], z, r, c, 1.0, 16)
        p.sphere(xs[x1], Y0 + off + f[x1], z, r, c, 1.0, 16)

    band(0.06, 0.62, 0.0, 0.05, "CITY_dark")
    band(0.0, 0.66, 0.05, 0.3, c)
    band(0.02, 0.5, 0.3, 0.4, c)                     # assise
    roll(0.06, 0.38, 0.06, 1, n - 1)                 # bord de l'assise
    band(0.47, 0.66, 0.3, 0.72, c)                   # dossier
    roll(0.565, 0.72, 0.095)                         # boudin du dossier
    for k in (n // 3, 2 * n // 3):                   # coutures entre les places
        p.box(xs[k] - 0.004, Y0 + f[k] - 0.002, 0.3, xs[k] + 0.004, Y0 + 0.47 + f[k], 0.401, "CITY_dark", 0.0)


def _rot_z(bm, angle, at):
    import bmesh
    from mathutils import Matrix, Vector
    bmesh.ops.rotate(bm, cent=Vector(at), matrix=Matrix.Rotation(angle, 3, "Z"), verts=bm.verts)
    return bm


# ----------------------------------------------------------------------------------------------- la gamme
V = lits.V
T = "MEUBLE_tissu_"
B = "MEUBLE_bois_"
PLACES2 = "-0.42 0.42"


def S(vid, swatch, tissu, coussin=None, bois=B + "chene", metal="MEUBLE_metal_noir", osier=None):
    roles = dict(tissu=T + tissu, coussin=T + (coussin or tissu), bois=bois, metal=metal)
    if osier:
        roles["osier"] = T + osier
    return V(vid, swatch, **roles)


# id -> (nom, description, prix, cases de large, hauteur d'assise, face du dossier (Blender y), places, fonction,
# coloris, nom et description anglais)
SOFAS = {
    "sofa_clicclac": ("Banquette clic-clac", "Deux places sur un matelas épais, structure métal.", 30000, 2, 0.44, 0.14,
                      "-0.45 0.45", s_clicclac, [
        S("lin_gris", "#B3B3B1", "lin_gris", "lin_moutarde"), S("lin_bleu_gris", "#8899A6", "lin_bleu_gris", "lin_ecru"),
        S("lin_terracotta", "#B86B52", "lin_terracotta", "lin_sable")], ("Click-clack sofa bed", "Two seats on a thick mattress, metal frame.")),
    "sofa_compact": ("Canapé compact", "Deux places aux lignes droites, pieds de métal fins.", 60000, 2, 0.45, 0.1,
                     "-0.37 0.37", s_compact, [
        S("lin_gris", "#B3B3B1", "lin_gris"), S("lin_petrole", "#2D5C66", "lin_petrole"), S("lin_moutarde", "#C99E42", "lin_moutarde")],
                     ("Compact sofa", "Two seats with straight lines, slim metal legs.")),
    "sofa_rotin": ("Canapé en rotin", "Deux places, caisse tressée et coussins de lin.", 110000, 2, 0.45, 0.23, "-0.34 0.34", s_rotin, [
        S("osier_naturel", "#C7A370", "lin_blanc", "lin_terracotta", B + "teck", osier="osier_naturel"),
        S("osier_blanc", "#EAE6DA", "lin_sauge", "lin_blanc", B + "chene_blanchi", osier="osier_blanc"),
        S("osier_gris", "#99968F", "lin_ecru", "lin_petrole", B + "noyer_fume", osier="osier_gris")],
                   ("Rattan sofa", "Two seats, woven body and linen cushions.")),
    "sofa_scandinave": ("Canapé scandinave", "Trois places, cadre en bois massif et pieds fuselés.", 120000, 3, 0.46, 0.23,
                        "-0.7 0 0.7", s_scandinave, [
        S("chene_lin", "#C69C6D", "lin_gris"), S("noyer_lin", "#5B4232", "lin_petrole", bois=B + "noyer_fume"),
        S("blanchi_lin", "#DCCDB5", "lin_moutarde", bois=B + "chene_blanchi")],
                        ("Scandinavian sofa", "Three seats, solid wood frame and tapered legs.")),
    "sofa_velours": ("Canapé velours rétro", "Deux places, dossier arrondi à côtes, pieds de laiton.", 160000, 2, 0.46, 0.24,
                     "-0.38 0.38", s_velours, [
        S("velours_vert", "#4D6B55", "velours_vert", metal="MEUBLE_metal_laiton"),
        S("velours_rose", "#D9A09B", "velours_rose", metal="MEUBLE_metal_laiton"),
        S("velours_moutarde", "#C99A3A", "velours_moutarde", metal="MEUBLE_metal_laiton")],
                     ("Retro velvet sofa", "Two seats, rounded channelled back, brass legs.")),
    "sofa_lin": ("Canapé housse en lin", "Trois places généreuses, accoudoirs ronds, housse jusqu'au sol.", 180000, 3, 0.46, 0.08,
                 "-0.67 0 0.67", s_lin, [
        S("lin_ecru", "#E8E1D2", "lin_ecru", "lin_sauge"), S("lin_sable", "#D4C2A3", "lin_sable", "lin_terracotta"),
        S("lin_sauge", "#9DB29D", "lin_sauge", "lin_ecru")], ("Linen slipcover sofa", "Three generous seats, round arms, floor-length cover.")),
    "sofa_modulable": ("Canapé modulable", "Trois places très profondes et basses, gros coussins.", 220000, 3, 0.43, 0.06,
                       "-0.7 0 0.7", s_modulable, [
        S("bouclette_ecru", "#EDE6D4", "bouclette_ecru", "lin_terracotta"), S("bouclette_gris", "#A8A6A0", "bouclette_gris", "lin_moutarde"),
        S("velours_terracotta", "#B8613F", "velours_terracotta", "lin_ecru")],
                       ("Modular sofa", "Three very deep, low seats, big cushions.")),
    "sofa_cuir": ("Canapé cuir moderne", "Trois places sur piètement chromé, cuir piqué.", 260000, 3, 0.44, 0.15,
                  "-0.7 0 0.7", s_cuir, [
        S("cuir_cognac", "#8A5532", "cuir_cognac", metal="MEUBLE_metal_chrome"),
        S("cuir_noir", "#26221F", "cuir_noir", metal="MEUBLE_metal_chrome"),
        S("cuir_blanc", "#EDEBE6", "cuir_blanc", metal="MEUBLE_metal_noir")], ("Modern leather sofa", "Three seats on a chrome frame, stitched leather.")),
    "sofa_chesterfield": ("Chesterfield", "Trois places capitonnées, accoudoirs roulés, cuir patiné.", 320000, 3, 0.46, 0.24,
                          "-0.62 0 0.62", s_chesterfield, [
        S("cuir_cognac", "#8A5532", "cuir_cognac", bois=B + "noyer_fume"), S("cuir_noir", "#26221F", "cuir_noir", bois=B + "chene_noir"),
        S("velours_vert", "#4D6B55", "velours_vert", bois=B + "noyer_fume")],
                          ("Chesterfield", "Three tufted seats, rolled arms, patinated leather.")),
    "sofa_courbe": ("Canapé courbe", "Trois places en arc de cercle, bouclette, sans pieds visibles.", 380000, 3, 0.42, 0.03,
                    "-0.7 0 0.7", s_courbe, [
        S("bouclette_ecru", "#EDE6D4", "bouclette_ecru"), S("velours_bordeaux", "#6B1F28", "velours_bordeaux"),
        S("velours_bleu", "#2E3C5E", "velours_bleu")], ("Curved sofa", "Three seats in an arc, bouclé, no visible legs.")),
}


def resolve(roles):
    m = {"tissu": T + "lin_gris", "coussin": T + "lin_gris", "bois": B + "chene", "metal": "MEUBLE_metal_noir",
         "osier": T + "osier_naturel"}
    m.update(roles)
    return m


def catalog():
    out = {}
    for fid, (name, desc, price, w, seat, back, places, fn, variants, en) in SOFAS.items():
        out[fid] = {"name": name, "description": desc, "price": price, "w": w, "d": 1, "category": "living",
                    "attrs": [("seat", "%g" % seat), ("back", "%g" % -back), ("places", places), ("actions", "sit"),
                              ("serves", "facing")],
                    "color": "#C9B3E6", "variants": variants, "build": fn, "resolve": resolve, "en": en, "style": fid,
                    "size": "sofa"}
    return out
