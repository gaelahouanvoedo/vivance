"""Patrons de couture paramétriques (géométrie pure, sans Blender ; mètres, x vers la droite, y vers le haut).

Une pièce = un contour fermé fait de bords nommés (polylignes qui se suivent, la fin d'un bord = le début du
suivant), sens trigonométrique, vu depuis l'endroit du tissu (côté visible). Une couture = deux suites de bords qui
se cousent point à point (même longueur, mêmes nombres de points après rééchantillonnage, voir assemblage.py).
Les tracés suivent le patronage classique : aisances ajoutées aux tours du corps, emmanchure, tête de manche dont la
longueur est ajustée à celle de l'emmanchure (+ embu).
"""
import math


# ------------------------------------------------------------------------------------------- géométrie 2D

def bezier(p0, p1, p2, p3, n=16):
    out = []
    for k in range(n + 1):
        t = k / n
        a, b, c, d = (1 - t) ** 3, 3 * t * (1 - t) ** 2, 3 * t * t * (1 - t), t ** 3
        out.append((a * p0[0] + b * p1[0] + c * p2[0] + d * p3[0], a * p0[1] + b * p1[1] + c * p2[1] + d * p3[1]))
    return out


def length(poly):
    return sum(math.dist(a, b) for a, b in zip(poly, poly[1:]))


def mirror(poly):
    """Symétrique par rapport à l'axe x = 0, parcouru en sens inverse (pour fermer un contour)."""
    return [(-x, y) for x, y in reversed(poly)]


class Piece:
    def __init__(self, name, edges, grain=(0.0, 1.0)):
        self.name = name
        self.edges = edges          # [(nom, [(x, y), ...]), ...] dans l'ordre du contour
        self.grain = grain          # droit fil (sens de la trame pour la texture)

    def edge(self, name):
        return next(p for n, p in self.edges if n == name)

    def outline(self):
        pts = []
        for _n, poly in self.edges:
            pts += poly[:-1]
        return pts

    def to_json(self):
        return {"name": self.name, "edges": [{"name": n, "points": p} for n, p in self.edges]}


# ------------------------------------------------------------------------------------------- chemise

def chemise(m, ease_chest=0.12, ease_waist=0.14, ease_hips=0.10, sleeve_ease=0.08):
    """Chemise à manches longues, devant d'une pièce (le boutonnage est une finition), sans col (pied de col en
    finition). m : mensurations (mesures.measure). Retourne (pièces, coutures)."""
    s = m["scale"]
    C, W, H = m["chest"] + ease_chest * s, m["waist"] + ease_waist * s, m["hips"] + ease_hips * s
    N = m["neck"]
    length_ = m["back_length"] + (m["waist_z"] - m["hips_z"]) + 0.10 * s     # cou -> 10 cm sous la ligne des hanches
    arm_depth = 0.25 * m["chest"] + 0.015 * s                               # profondeur d'emmanchure
    y_top = length_
    y_arm = y_top - arm_depth
    y_waist = y_top - m["back_length"]
    half_chest, half_waist, half_hem = C / 4, max(W / 4, C / 4 - 0.03 * s), max(H / 4, C / 4 - 0.01 * s)
    neck_w = N / 6 + 0.006 * s                                              # demi-largeur d'encolure
    shoulder_x = m["shoulder_width"] / 2 + 0.01 * s                        # épaule de chemise un peu tombante
    pieces = []
    armholes = {}
    for name, neck_depth, slope, across in (("dos", 0.02 * s, 0.035 * s, 0.010 * s),
                                             ("devant", N / 6 + 0.012 * s, 0.050 * s, 0.020 * s)):
        shoulder_pt = (shoulder_x, y_top - slope)
        side_top = (half_chest, y_arm)
        # Emmanchure : de la couture de côté jusqu'à l'épaule, creusée au milieu (largeur de dos / de devant).
        mid_x = shoulder_x - across
        armhole = bezier(side_top, (half_chest - 0.035 * s, y_arm), (mid_x, y_arm + arm_depth * 0.35), shoulder_pt)
        side = bezier((half_hem, 0.0), (half_hem, y_waist * 0.5), (half_waist, y_waist), (half_waist, y_waist), 8) + \
            bezier((half_waist, y_waist), (half_waist, y_waist + 0.05 * s), (half_chest, y_arm - 0.05 * s), side_top, 8)[1:]
        shoulder = [shoulder_pt, (neck_w, y_top)]
        neck = bezier((neck_w, y_top), (neck_w, y_top - neck_depth * 0.6), (neck_w * 0.5, y_top - neck_depth),
                      (0.0, y_top - neck_depth), 10)
        hem = [(-half_hem, 0.0), (0.0, 0.0), (half_hem, 0.0)]
        right = [("ourlet", hem), ("cote_d", side), ("emmanchure_d", armhole), ("epaule_d", shoulder),
                 ("encolure_d", neck)]
        left = [("encolure_g", mirror(neck)), ("epaule_g", mirror(shoulder)), ("emmanchure_g", mirror(armhole)),
                ("cote_g", mirror(side))]
        pieces.append(Piece(name, right + left))
        armholes[name] = length(armhole)
    # Manche : tête de manche ajustée à l'emmanchure (dos + devant) + 1,5 cm d'embu.
    bicep = m["bicep"] + sleeve_ease * s
    wrist = m["wrist"] + 0.10 * s
    sleeve_len = m["arm_length"] - 0.06 * s   # s'arrête au poignet (le poignet boutonné s'ajoute en finition)
    target = armholes["dos"] + armholes["devant"] + 0.015 * s

    def cap(h):
        top = (0.0, sleeve_len)
        under_f, under_b = (bicep / 2, sleeve_len - h), (-bicep / 2, sleeve_len - h)
        front = bezier(under_f, (bicep * 0.32, sleeve_len - h * 0.85), (bicep * 0.22, sleeve_len), top, 12)
        back = bezier(top, (-bicep * 0.22, sleeve_len), (-bicep * 0.36, sleeve_len - h * 0.8), under_b, 12)
        return front, back

    lo, hi = 0.02 * s, 0.30 * s
    for _ in range(40):
        h = (lo + hi) / 2
        f, b = cap(h)
        if length(f) + length(b) < target:
            lo = h
        else:
            hi = h
    cap_front, cap_back = cap((lo + hi) / 2)
    under_front = [(wrist / 2, 0.0), cap_front[0]]
    under_back = [cap_back[-1], (-wrist / 2, 0.0)]
    hem = [(-wrist / 2, 0.0), (0.0, 0.0), (wrist / 2, 0.0)]
    sleeve = [("poignet", hem), ("dessous_av", under_front), ("tete_av", cap_front), ("tete_ar", cap_back),
              ("dessous_ar", under_back)]
    pieces.append(Piece("manche_d", sleeve))
    # Manche gauche : coupée dans le patron retourné (« 2 fois, en miroir ») : endroit du tissu à l'extérieur des deux
    # côtés. Chaque bord est retourné et parcouru en sens inverse.
    pieces.append(Piece("manche_g", [(n, mirror(poly)) for n, poly in reversed(sleeve)]))
    # Coutures : deux suites de (pièce, bord, inversé), parcourues dans le même sens physique : côtés de l'ourlet vers
    # l'aisselle, épaules de l'épaule vers le cou, emmanchure du dessous de bras avant au dessous de bras arrière,
    # dessous de manche du poignet vers l'aisselle. Côtés désignés comme le monde les voit : « d » = +x (gauche du
    # porteur) sur le devant ; le dos, vu de derrière, a sa gauche de patron (« g ») de ce côté-là.
    seams = []
    for front, back, sleeve in (("d", "g", "manche_d"), ("g", "d", "manche_g")):
        rf, rb = front == "g", back == "g"   # bords parcourus à l'envers sur la moitié gauche d'un patron
        seams.append(([("devant", f"cote_{front}", rf)], [("dos", f"cote_{back}", rb)]))
        seams.append(([("devant", f"epaule_{front}", rf)], [("dos", f"epaule_{back}", rb)]))
        flip = sleeve.endswith("_g")   # manche retournée : ses bords vont en sens inverse
        seams.append(([(sleeve, "tete_av", flip), (sleeve, "tete_ar", flip)],
                      [("devant", f"emmanchure_{front}", rf), ("dos", f"emmanchure_{back}", not rb)]))
        seams.append(([(sleeve, "dessous_av", flip)], [(sleeve, "dessous_ar", not flip)]))
    return pieces, seams


GARMENTS = {"chemise": chemise}
