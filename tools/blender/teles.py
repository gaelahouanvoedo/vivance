"""Gamme de télévisions de Vivance : meuble télé et écran vendus ensemble (deux cases), chacun en plusieurs coloris.

Format commun des gammes (tools/blender/gammes.py). L'écran de chaque modèle est déclaré au catalogue (attribut screen :
bas et haut de la dalle, demi-largeur, recul du plan de la dalle derrière le centre) : le jeu y dessine l'émission
(LiveMode, action watch_tv). Repère : X largeur, -Y = devant, mur vers +Y, Z en haut, sol à 0, en mètres ; emprise
2 × 1 m (x de -1 à 1, y de -0,5 à 0,5).
"""
import math

import lits

MATERIALS = {
    "MEUBLE_peint_terracotta": ((0.72, 0.42, 0.32), None, 1.0),
    "MEUBLE_peint_vert_foret": ((0.16, 0.27, 0.22), None, 1.0),
}

FINISHES = {
    "marbre_blanc": ("Marbre et laque blanche", "Marble and white lacquer"),
    "marbre_noir": ("Marbre et laque noire", "Marble and black lacquer"),
    "marbre_vert": ("Marbre et laque verte", "Marble and green lacquer"),
    "terracotta": ("Terracotta", "Terracotta"), "bleu_nuit": ("Bleu nuit", "Midnight blue"),
    "noir_chene": ("Métal noir et chêne", "Black metal and oak"), "noir_noyer": ("Métal noir et noyer", "Black metal and walnut"),
    "blanc_frene": ("Métal blanc et frêne", "White metal and ash"),
}

# Tailles d'écran (16/9) : diagonale -> (demi-largeur, hauteur de la dalle) en m.
SIZES = {43: (0.476, 0.536), 50: (0.553, 0.623), 55: (0.609, 0.685), 65: (0.719, 0.809), 75: (0.830, 0.934), 77: (0.852, 0.959)}


def tv(p, bottom, inches, plane, mount="pied", base=None, thin=False):
    """Écran plat noir : dalle (CITY_screen) dont la face avant est dans le plan y = plane, cadre fin, dos ; posé sur un
    pied central (mount="pied", base = hauteur du dessus du meuble), sur deux pieds (« pieds ») ou accroché au mur."""
    hw, h = SIZES[inches]
    top = bottom + h
    e = 0.008 if thin else 0.014
    depth = 0.012 if thin else 0.035
    p.box(-hw - e, plane + 0.003, bottom - e, hw + e, plane + 0.003 + depth, top + e, "CITY_dark", 0.004)
    p.box(-hw, plane + 0.001, bottom, hw, plane + 0.006, top, "CITY_screen", 0.0)
    if not thin:   # boîtier électronique au dos, plus épais en bas
        p.box(-hw * 0.6, plane + depth, bottom + 0.05, hw * 0.6, plane + depth + 0.03, bottom + h * 0.55, "CITY_dark", 0.01)
    if mount == "pied":
        p.box(-0.035, plane + 0.02, base, 0.035, plane + 0.05, bottom, "MEUBLE_metal_noir", 0.006)
        p.box(-0.22, plane - 0.1, base, 0.22, plane + 0.12, base + 0.012, "MEUBLE_metal_noir", 0.004)
    elif mount == "pieds":
        for sx in (-1, 1):
            x = sx * hw * 0.78
            p.bar((x, plane + 0.02, bottom + 0.01), (x, plane - 0.1, base), 0.008, "MEUBLE_metal_noir")
            p.bar((x, plane + 0.02, bottom + 0.01), (x, plane + 0.12, base), 0.008, "MEUBLE_metal_noir")
    else:          # support mural
        p.box(-0.2, plane + depth, bottom + h * 0.3, 0.2, 0.49, bottom + h * 0.6, "MEUBLE_metal_noir", 0.006)
    return (bottom, top, hw, plane)


def _legs(p, xs, ys, z1, r0, r1, mat, splay=0.0):
    for x in xs:
        for y in ys:
            if splay:
                p.bar((x, y, z1), (x + math.copysign(splay, x), y + math.copysign(splay * 0.6, y), 0.0), (r0 + r1) / 2, mat)
            else:
                p.cylinder(x, y, 0.0, z1, r0, r1, mat, 16)


def _doors(p, x0, x1, y, z0, z1, n, mat, gap=0.004, handle=None):
    w = (x1 - x0) / n
    for k in range(n):
        a = x0 + k * w
        p.box(a + gap, y - 0.018, z0 + gap, a + w - gap, y, z1 - gap, mat, 0.004)
        if handle:
            hx = a + w - 0.05 if k % 2 == 0 else a + 0.05
            p.box(hx - 0.006, y - 0.03, (z0 + z1) / 2 - 0.06, hx + 0.006, y - 0.018, (z0 + z1) / 2 + 0.06, handle, 0.003)


# ----------------------------------------------------------------------------------------------- modèles
def t_basique(p, M):
    # Petit meuble bas à deux niches ouvertes, écran 43 pouces sur ses deux pieds.
    c = M["peint"]
    W, y0, y1, H = 1.2, -0.18, 0.22, 0.42
    p.box(-W / 2, y0, 0.0, W / 2, y1, H, c, 0.01)
    for x0, x1 in ((-W / 2 + 0.03, -0.015), (0.015, W / 2 - 0.03)):   # deux niches (fond sombre)
        p.box(x0, y0 - 0.001, 0.06, x1, y1 - 0.03, H - 0.04, "CITY_dark", 0.004)
    p.box(-W / 2 + 0.02, y0 - 0.012, 0.055, -0.01, y0 + 0.002, H - 0.035, c, 0.004)   # porte de la niche gauche
    p.box(-0.06, y0 - 0.02, 0.2, -0.045, y0 - 0.012, 0.3, M["metal"], 0.003)
    return tv(p, H + 0.09, 43, 0.06, "pieds", base=H)


def t_scandinave(p, M):
    # Scandinave : caisson en bois sur pieds compas, portes coulissantes, niche ouverte ; écran 50 pouces.
    b, c = M["bois"], M["peint"]
    W, y0, y1, H0, H = 1.6, -0.2, 0.22, 0.2, 0.56
    _legs(p, (-W / 2 + 0.1, W / 2 - 0.1), (y0 + 0.08, y1 - 0.08), H0, 0.014, 0.022, b, splay=0.04)
    p.box(-W / 2, y0, H0, W / 2, y1, H, b, 0.012)
    _doors(p, -W / 2 + 0.02, W * 0.2, y0, H0 + 0.02, H - 0.02, 2, c)
    p.box(W * 0.2 + 0.02, y0 - 0.001, H0 + 0.03, W / 2 - 0.02, y1 - 0.03, H - 0.03, "CITY_dark", 0.004)
    return tv(p, H + 0.12, 50, 0.08, "pied", base=H)


def t_industriel(p, M):
    # Industriel : cadre en acier noir, trois plateaux de bois, rangement ouvert ; écran 55 pouces.
    m, b = M["metal"], M["bois"]
    W, y0, y1, H = 1.6, -0.2, 0.2, 0.52
    for sx in (-1, 1):
        for y in (y0 + 0.015, y1 - 0.015):
            p.box(sx * (W / 2 - 0.015) - 0.015, y - 0.015, 0.0, sx * (W / 2 - 0.015) + 0.015, y + 0.015, H, m, 0.003)
    for z in (0.08, 0.3, H - 0.035):
        p.box(-W / 2, y0, z, W / 2, y1, z + 0.035, b, 0.006)
        p.box(-W / 2, y0, z - 0.02, W / 2, y0 + 0.02, z, m, 0.002)
    p.box(-0.02, y0, 0.08, 0.02, y1, H - 0.035, m, 0.003)
    return tv(p, H + 0.11, 55, 0.07, "pied", base=H)


def t_flottant(p, M):
    # Suspendu : long caisson laqué fixé au mur, sans pied ; écran 55 pouces accroché au-dessus.
    c, b = M["peint"], M["bois"]
    W, y0, y1, z0, z1 = 1.8, 0.04, 0.46, 0.22, 0.52
    p.box(-W / 2, y0, z0, W / 2, y1, z1, c, 0.008)
    _doors(p, -W / 2 + 0.02, W / 2 - 0.02, y0, z0 + 0.02, z1 - 0.06, 3, c)
    p.box(-W / 2 + 0.02, y0 - 0.002, z1 - 0.05, W / 2 - 0.02, y0 + 0.01, z1 - 0.02, b, 0.003)   # bandeau en bois (prise de main)
    return tv(p, 0.86, 55, 0.4, "mur")


def t_rotin(p, M):
    # Bohème : caisson aux côtés arrondis, portes en cannage, pieds fuselés ; écran 50 pouces.
    b = M["bois"]
    W, y0, y1, H0, H = 1.6, -0.2, 0.22, 0.14, 0.56
    _legs(p, (-W / 2 + 0.12, W / 2 - 0.12), (y0 + 0.08, y1 - 0.08), H0, 0.016, 0.022, b)
    p.cushion(-W / 2, y0, H0, W / 2, y1, H, b, 0.06)
    for k in range(4):
        a = -W / 2 + 0.06 + k * (W - 0.12) / 4
        p.box(a + 0.015, y0 - 0.01, H0 + 0.05, a + (W - 0.12) / 4 - 0.015, y0 + 0.005, H - 0.05, b, 0.004)
        p.box(a + 0.04, y0 - 0.013, H0 + 0.08, a + (W - 0.12) / 4 - 0.04, y0 - 0.008, H - 0.08, M["osier"], 0.002)
    return tv(p, H + 0.12, 50, 0.08, "pied", base=H)


def t_cannele(p, M):
    # Cannelé : façade à cannelures verticales arrondies, plateau débordant ; écran 65 pouces.
    b = M["bois"]
    W, y0, y1, H = 1.8, -0.22, 0.24, 0.5
    p.box(-W / 2 + 0.02, y0 + 0.02, 0.06, W / 2 - 0.02, y1, H - 0.03, b, 0.006)
    p.box(-W / 2, y0, H - 0.035, W / 2, y1 + 0.01, H, b, 0.008)
    p.box(-W / 2 + 0.05, y0 + 0.06, 0.0, W / 2 - 0.05, y1 - 0.04, 0.06, "MEUBLE_peint_noir_mat", 0.004)
    n = int((W - 0.06) / 0.04)
    for k in range(n):
        x = -W / 2 + 0.03 + (k + 0.5) * (W - 0.06) / n
        p.cylinder(x, y0 + 0.025, 0.07, H - 0.04, 0.019, 0.019, b, 10)
    return tv(p, H + 0.12, 65, 0.1, "pied", base=H)


def t_marbre(p, M):
    # Laque et marbre : caisson laqué à portes sans poignée, plateau de marbre, pieds en laiton ; écran 65 pouces.
    c = M["peint"]
    W, y0, y1, H0, H = 1.8, -0.22, 0.24, 0.12, 0.54
    _legs(p, (-W / 2 + 0.08, W / 2 - 0.08), (y0 + 0.08, y1 - 0.08), H0, 0.014, 0.014, "MEUBLE_metal_laiton")
    p.box(-W / 2 + 0.01, y0 + 0.01, H0, W / 2 - 0.01, y1, H - 0.03, c, 0.01)
    _doors(p, -W / 2 + 0.03, W / 2 - 0.03, y0 + 0.01, H0 + 0.02, H - 0.05, 4, c)
    p.box(-W / 2, y0, H - 0.03, W / 2, y1 + 0.01, H, M["marbre"], 0.006)
    return tv(p, H + 0.1, 65, 0.1, "pied", base=H)


def t_vintage(p, M):
    # Années 60 : bois sur haut piètement compas, portes à lattes et niche à platine ; écran 50 pouces.
    b, c = M["bois"], M["peint"]
    W, y0, y1, H0, H = 1.5, -0.2, 0.22, 0.26, 0.62
    _legs(p, (-W / 2 + 0.1, W / 2 - 0.1), (y0 + 0.07, y1 - 0.07), H0, 0.012, 0.022, b, splay=0.05)
    p.box(-W / 2, y0, H0, W / 2, y1, H, b, 0.01)
    for x0, x1 in ((-W / 2 + 0.03, -0.25), (0.25, W / 2 - 0.03)):
        n = 10
        for k in range(n):
            a = x0 + (x1 - x0) * k / n
            p.box(a + 0.003, y0 - 0.012, H0 + 0.04, a + (x1 - x0) / n - 0.003, y0 + 0.002, H - 0.04, c, 0.002)
    p.box(-0.23, y0 - 0.001, H0 + 0.04, 0.23, y1 - 0.03, H - 0.04, "CITY_dark", 0.004)
    return tv(p, H + 0.1, 50, 0.08, "pied", base=H)


def t_mur(p, M):
    # Mur télé : panneau de lames de bois du sol à 2,2 m contre le mur, long meuble bas suspendu ; écran 75 pouces
    # accroché au panneau.
    b, c = M["bois"], M["peint"]
    W = 1.96
    for k in range(28):
        x = -W / 2 + (k + 0.5) * W / 28
        p.box(x - W / 28 * 0.36, 0.44, 0.0, x + W / 28 * 0.36, 0.48, 2.2, b, 0.004)
    p.box(-W / 2, 0.47, 0.0, W / 2, 0.5, 2.2, "MEUBLE_peint_noir_mat", 0.002)
    p.box(-W / 2 + 0.02, 0.02, 0.2, W / 2 - 0.02, 0.44, 0.48, c, 0.008)
    _doors(p, -W / 2 + 0.04, W / 2 - 0.04, 0.02, 0.22, 0.46, 4, c)
    return tv(p, 0.82, 75, 0.38, "mur", thin=True)


def t_cinema(p, M):
    # Home cinéma : long meuble laqué à bande lumineuse dessous, barre de son, enceintes, écran OLED 77 pouces sur pied.
    c = M["peint"]
    W, y0, y1, z0, H = 1.96, -0.24, 0.26, 0.1, 0.46
    p.box(-W / 2, y0, z0, W / 2, y1, H, c, 0.008)
    p.box(-W / 2 + 0.1, y0 + 0.08, 0.0, W / 2 - 0.1, y1 - 0.08, z0, "MEUBLE_peint_noir_mat", 0.003)
    p.box(-W / 2 + 0.1, y0 + 0.06, z0 - 0.012, W / 2 - 0.1, y0 + 0.08, z0, "LAMPE_reglette", 0.0)
    _doors(p, -W / 2 + 0.02, W / 2 - 0.02, y0, z0 + 0.02, H - 0.02, 4, c)
    p.box(-0.5, y0 + 0.02, H, 0.5, y0 + 0.12, H + 0.07, "CITY_dark", 0.02)            # barre de son
    for sx in (-1, 1):                                                                   # enceintes colonnes
        p.box(sx * 0.92 - 0.05, y0 + 0.02, H, sx * 0.92 + 0.05, y0 + 0.14, H + 0.32, "CITY_dark", 0.01)
    return tv(p, H + 0.14, 77, 0.12, "pied", base=H, thin=True)


# ----------------------------------------------------------------------------------------------- la gamme
V = lits.V
P = "MEUBLE_peint_"

# id -> (nom, description, prix (centièmes d'ance, écran compris), fonction, coloris, (nom, description) en anglais)
TVS = {
    "tv_basique": ("Télé compacte 43 pouces", "Un petit meuble bas à niches et son écran.", 90000, t_basique, [
        V("blanc", "#F1EFEA", peint=P + "blanc"), V("gris_perle", "#C2C2C0", peint=P + "gris_perle"),
        V("sauge", "#9DB29D", peint=P + "sauge")], ("Compact 43-inch TV", "A small low unit with open niches and its screen.")),
    "tv_scandinave": ("Télé scandinave 50 pouces", "Bois clair sur pieds compas, portes coulissantes.", 150000, t_scandinave, [
        V("chene", "#C69C6D", bois="MEUBLE_bois_chene", peint=P + "blanc"),
        V("chene_blanchi", "#E2D3BC", bois="MEUBLE_bois_chene_blanchi", peint=P + "sauge"),
        V("noyer_fume", "#5B4232", bois="MEUBLE_bois_noyer_fume", peint=P + "terracotta")],
                      ("Scandinavian 50-inch TV", "Light wood on splayed legs, sliding doors.")),
    "tv_industriel": ("Télé industrielle 55 pouces", "Acier noir et plateaux de bois, tout ouvert.", 170000, t_industriel, [
        V("noir_chene", "#C69C6D", metal="MEUBLE_metal_noir", bois="MEUBLE_bois_chene"),
        V("noir_noyer", "#5B4232", metal="MEUBLE_metal_noir", bois="MEUBLE_bois_noyer_fume"),
        V("blanc_frene", "#ECEBE6", metal="MEUBLE_metal_blanc", bois="MEUBLE_bois_clair")],
                      ("Industrial 55-inch TV", "Black steel and wooden shelves, all open.")),
    "tv_rotin": ("Télé bohème 50 pouces", "Portes en cannage, angles arrondis.", 180000, t_rotin, [
        V("teck", "#9B6B43", bois="MEUBLE_bois_teck", osier="MEUBLE_tissu_cannage"),
        V("chene_blanchi", "#E2D3BC", bois="MEUBLE_bois_chene_blanchi", osier="MEUBLE_tissu_cannage"),
        V("noir_mat", "#1C1C1D", bois=P + "noir_mat", osier="MEUBLE_tissu_cannage")],
                 ("Boho 50-inch TV", "Cane doors, rounded corners.")),
    "tv_flottant": ("Télé murale 55 pouces", "Caisson suspendu et écran accroché au mur.", 190000, t_flottant, [
        V("blanc", "#F1EFEA", peint=P + "blanc", bois="MEUBLE_bois_chene"),
        V("bleu_nuit", "#22304A", peint=P + "bleu_nuit", bois="MEUBLE_bois_noyer_fume"),
        V("terracotta", "#B86B52", peint=P + "terracotta", bois="MEUBLE_bois_chene_blanchi")],
                    ("Wall-mounted 55-inch TV", "A floating unit and a wall-mounted screen.")),
    "tv_vintage": ("Télé années 60, 50 pouces", "Bois sur haut piètement, portes à lattes.", 200000, t_vintage, [
        V("noyer_fume", "#5B4232", bois="MEUBLE_bois_noyer_fume", peint="MEUBLE_bois_chene"),
        V("teck", "#9B6B43", bois="MEUBLE_bois_teck", peint="MEUBLE_bois_teck"),
        V("merisier", "#9A5B3C", bois="MEUBLE_bois_merisier", peint="MEUBLE_bois_merisier")],
                   ("1960s 50-inch TV", "Wood on tall splayed legs, slatted doors.")),
    "tv_cannele": ("Télé cannelée 65 pouces", "Façade à cannelures, plateau débordant.", 260000, t_cannele, [
        V("chene", "#C69C6D", bois="MEUBLE_bois_chene"), V("noyer_fume", "#5B4232", bois="MEUBLE_bois_noyer_fume"),
        V("noir_mat", "#1C1C1D", bois=P + "noir_mat")], ("Fluted 65-inch TV", "Fluted front, overhanging top.")),
    "tv_marbre": ("Télé laque et marbre 65 pouces", "Laque sans poignées, plateau de marbre, pieds en laiton.", 300000, t_marbre, [
        V("marbre_blanc", "#F1EFEA", peint=P + "blanc"), V("marbre_noir", "#1C1C1D", peint=P + "noir_mat"),
        V("marbre_vert", "#2A4538", peint=P + "vert_foret")],
                  ("Lacquer and marble 65-inch TV", "Handle-free lacquer, marble top, brass legs.")),
    "tv_mur": ("Mur télé 75 pouces", "Panneau de lames de bois et grand écran accroché.", 450000, t_mur, [
        V("chene", "#C69C6D", bois="MEUBLE_bois_chene", peint=P + "blanc"),
        V("noyer_fume", "#5B4232", bois="MEUBLE_bois_noyer_fume", peint=P + "noir_mat"),
        V("chene_noir", "#2B2622", bois="MEUBLE_bois_chene_noir", peint=P + "gris_perle")],
               ("75-inch TV wall", "A wooden slat panel and a large wall-mounted screen.")),
    "tv_cinema": ("Home cinéma 77 pouces", "Écran OLED, barre de son, enceintes et bande lumineuse.", 600000, t_cinema, [
        V("noir_mat", "#1C1C1D", peint=P + "noir_mat"), V("blanc", "#F1EFEA", peint=P + "blanc"),
        V("bleu_nuit", "#22304A", peint=P + "bleu_nuit")],
                  ("77-inch home cinema", "OLED screen, soundbar, speakers and light strip.")),
}

_SCREENS = {}

# Fond de chaque modèle tel qu'il est dessiné (y le plus grand, côté mur). Le meuble est ensuite reculé pour que ce fond
# soit contre le mur (WALL : bord de la case, moins 5 mm) ; l'écran recule d'autant (catalogue : screen).
BACKS = {"tv_basique": 0.22, "tv_scandinave": 0.22, "tv_industriel": 0.2, "tv_rotin": 0.22, "tv_flottant": 0.49,
         "tv_vintage": 0.22, "tv_cannele": 0.25, "tv_marbre": 0.25, "tv_mur": 0.5, "tv_cinema": 0.26}
WALL = 0.495


def _shift(fid):
    return WALL - BACKS[fid]


def _against_wall(fid, fn):
    """Modèle plaqué contre le mur : tout le meuble (et son écran) reculé jusqu'au bord de la case."""
    def build(p, M):
        fn(p, M)
        import bmesh
        from mathutils import Vector
        dy = _shift(fid)
        for bm, _mat in p.parts:
            bmesh.ops.translate(bm, vec=Vector((0.0, dy, 0.0)), verts=bm.verts)
    return build


def resolve(roles):
    m = {"metal": "MEUBLE_metal_noir", "bois": "MEUBLE_bois_chene", "peint": "MEUBLE_peint_blanc",
         "marbre": "MEUBLE_ceramique_marbre", "osier": "MEUBLE_tissu_cannage"}
    m.update(roles)
    return m


class _Probe:
    """Pièce factice : rejoue une fonction de modèle pour lire la position de l'écran (catalogue) sans Blender."""

    def __getattr__(self, name):
        return lambda *a, **k: None


def screen_of(fid):
    if fid not in _SCREENS:
        bottom, top, hw, plane = TVS[fid][3](_Probe(), resolve({}))
        _SCREENS[fid] = "%.3f %.3f %.3f %.3f" % (bottom, top, hw, plane + _shift(fid))
    return _SCREENS[fid]


def catalog():
    out = {}
    for fid, (name, desc, price, fn, variants, en) in TVS.items():
        out[fid] = {"name": name, "description": desc, "price": price, "w": 2, "d": 1, "category": "living",
                    "attrs": [("screen", screen_of(fid)), ("actions", "watch_tv")], "color": "#F8F6F2",
                    "variants": variants, "build": _against_wall(fid, fn), "resolve": resolve, "en": en, "style": fid,
                    "size": "tv"}
    return out
