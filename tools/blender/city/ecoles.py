"""École, collège et université de Lilas-sur-Mer (d'après les photos du joueur). Repère tourné vers la rue (+lz).

  - école primaire (refaite le 1er décembre 2026, ville contemporaine) : enduit blanc, bardage bois, baies vitrées,
    portes pastel, coursive, balcon vitré, toit végétalisé et solaire ; cour pavée, pelouse, jardinières, aire de jeux ;
  - collège (refait le 1er décembre 2026) : deux ailes en L à trois niveaux, enduit blanc, pierre claire, lames de bois,
    coursives vitrées, labo vitré sous une terrasse plantée, toits verts et solaires ; cour pavée, pelouses, abri à vélos ;
  - université : bâtiment de trois niveaux couleur terre cuite, ailettes verticales jaunes et violettes, bandeaux
    profonds, entrée vitrée sur perron, lettrage, oriflammes, arbre, parking devant.

On entre au rez-de-chaussée (salles de classe, amphithéâtre meublés) ; ses murs sont des morceaux « wall » (bouton des
murs) ; les étages et le toit sont un morceau « roof » (masqué en vue coupée).
"""
import math

import bpy

from . import kenney, lettrage
import plantes

from .common import MINERAL, PALETTE, MeshBuilder, rng_for, to_blender
from .lieux import PlaceBuilder, bench, ground
from .loisirs import AMBIENT, FIXTURES, GATES, _fixture_rect, _frame, _obstacle, _use_rotation, fixture_mesh
from .vehicules import Frame

PALETTE.update({
    # école
    "ecole_ochre": "#E9A93C", "ecole_ochre_dark": "#D98E2E", "ecole_passage": "#D9772E", "ecole_red": "#C9473A",
    "ecole_blue": "#3E7CC0", "ecole_blue_dark": "#2D5F99", "ecole_slat": "#8A5A34", "ecole_roof": "#8C8F93",
    "ecole_floor": "#E8DCC6", "laterite": "#A9563A", "sand_play": "#E2C99A", "chalk_green": "#2F5A45",
    "chalk": "#EEF2EA", "desk_wood": "#B5834F", "desk_metal": "#4A4F55", "poster_a": "#F28C6A", "poster_b": "#6AB7E0",
    "poster_c2": "#F2D46A", "poster_d": "#8BC86A", "concrete": "#D8D2C4", "young_leaf": "#7FB04A", "trunk_thin": "#7A5A3E",
    # collège
    "col_white": "#F2F4F2", "col_teal": "#18A7B5", "col_teal_dark": "#118C99", "col_roof": "#9AA0A4", "col_floor": "#E6E6E0",
    "conifer": "#2F6E35", "shrub_round": "#4F8E3E", "curb_teal": "#1E9FB0", "curb_white": "#F0F0EC", "pole_wood": "#6E5A46",
    # université
    "uni_terra": "#C9785A", "uni_terra_dark": "#A9604A", "uni_yellow": "#E8B93A", "uni_purple": "#7A6AA8",
    "uni_glass": "#3C4A52", "uni_floor": "#E2DCD2", "uni_seat": "#5A4E8A", "banner_white": "#F4F2EE",
    "banner_purple": "#6A5AA0", "asphalt_park": "#5E6166", "park_line": "#F2F2EE",
    # école contemporaine (1er décembre 2026)
    "eco_render": "#F4F2EE", "eco_white": "#F7F6F3", "eco_wood": "#D2A672", "eco_wood_dark": "#B88A58",
    "eco_frame": "#3E4246", "eco_metal": "#A9AEB2", "eco_rail": "#7C8186", "eco_floor": "#E9E6E0",
    "eco_paving": "#D9D6D0", "eco_concrete": "#D6D3CC", "eco_soil": "#5B4636", "eco_green_roof": "#6E9A4A",
    "eco_solar": "#1F3550", "eco_lavender": "#C7A8E0", "eco_mint": "#9ED6B8", "eco_yellow": "#F2D46A",
    "eco_rope": "#C9B38A", "eco_rubber_green": "#7FB8A4", "eco_rubber_yellow": "#EDCF6A", "eco_play_wood": "#D2B184",
    "col_stone": "#E4DCCB", "col_door": "#6FC1B6",
})
MINERAL.update({"eco_render": "MUR_enduit", "eco_wood": "MEUBLE_bois", "eco_wood_dark": "MEUBLE_bois",
                "eco_floor": "SOL_carrelage", "eco_paving": "SOL_trottoir", "eco_green_roof": "SOL_gazon",
                "eco_metal": "MEUBLE_metal", "eco_rail": "MEUBLE_metal", "eco_frame": "MEUBLE_metal", "eco_play_wood": "MEUBLE_bois", "col_stone": "MUR_pierre"})


# ---------------------------------------------------------------- outils communs
class Walls:
    """Murs d'un lieu : un soubassement toujours là (dans le décor), le reste en morceaux « wall » (un par côté) qui
    suivent le bouton des murs ; étages et toit dans un morceau « roof »."""

    def __init__(self, f, lot_id, prefix, base=0.35):
        self.f, self.lot_id, self.base = f, lot_id, base
        coll = bpy.data.collections.get("Lieu_" + lot_id + "_morceaux") or bpy.data.collections.new("Lieu_" + lot_id + "_morceaux")
        if coll.name not in bpy.context.scene.collection.children:
            bpy.context.scene.collection.children.link(coll)
        self.coll = coll
        self.parts = {}
        for key, (dlx, dlz) in (("fond", (0.0, -1.0)), ("gauche", (-1.0, 0.0)), ("droite", (1.0, 0.0)), ("facade", (0.0, 1.0))):
            mb = MeshBuilder(prefix + "_Mur_" + key)
            p0, p1 = f.at(0.0, 0.0), f.at(dlx, dlz)
            self.parts[key] = (mb, Frame(mb, 0.0, 0.0, f.rot), (round(p1[0] - p0[0], 3), round(p1[1] - p0[1], 3)))
        self.roof = MeshBuilder(prefix + "_Etages")
        self.rf = Frame(self.roof, 0.0, 0.0, f.rot)

    def box(self, key, cx, cz, w, d, h0, h1, color):
        if h0 < self.base:
            self.f.box(cx, cz, h0, (w, d, min(h1, self.base) - h0), color)
        if h1 > self.base:
            self.parts[key][1].box(cx, cz, max(h0, self.base), (w, d, h1 - max(h0, self.base)), color)

    def frame(self, key):
        return self.parts[key][1]

    def mesh(self, key):
        return self.parts[key][0]

    def finish(self):
        GATES[self.lot_id].append({"obj": self.roof.finish(self.coll), "name": "etages", "side": "roof"})
        for key, (mb, _, facing) in self.parts.items():
            if mb.verts:
                GATES[self.lot_id].append({"obj": mb.finish(self.coll), "name": "mur_" + key, "side": "wall", "facing": facing})


def window_band(W, key, along_x, c, a0, a1, y0, y1, n, wall, frame, T=0.25, pier=0.22):
    """Bande de fenêtres fermée entre a0 et a1 (le long de x si along_x, sinon de z), mur à la coordonnée c, de y0 à y1 :
    trumeaux pleins entre les fenêtres (jamais d'ouverture dans le mur), vitre transparente, cadre sur les quatre côtés
    et petit appui dehors."""
    fw = W.frame(key)
    span = (a1 - a0) / n

    def box(a, w, y, h, depth, color, off=0.0):
        if along_x:
            fw.box(a, c + off, y, (w, depth, h), color)
        else:
            fw.box(c + off, a, y, (depth, w, h), color)

    for q in range(n + 1):                                                         # trumeaux (mur plein)
        p0 = a0 if q == 0 else a1 - pier if q == n else a0 + q * span - pier / 2
        p1 = a0 + pier if q == 0 else a1 if q == n else a0 + q * span + pier / 2
        if p1 - p0 > 0.01:
            if along_x:
                W.box(key, (p0 + p1) / 2, c, p1 - p0, T, y0, y1, wall)
            else:
                W.box(key, c, (p0 + p1) / 2, T, p1 - p0, y0, y1, wall)
    for q in range(n):
        p0 = a0 + q * span + (pier / 2 if q > 0 else pier)
        p1 = a0 + (q + 1) * span - (pier / 2 if q < n - 1 else pier)
        m, w = (p0 + p1) / 2, p1 - p0
        box(m, w, y0, y1 - y0, 0.03, "glass_dark")                                  # vitre
        fr = 0.07
        box(m, w, y0, fr, T + 0.02, frame)                                         # traverse basse
        box(m, w, y1 - fr, fr, T + 0.02, frame)                                    # traverse haute
        box(p0 + fr / 2, fr, y0, y1 - y0, T + 0.02, frame)                         # montants
        box(p1 - fr / 2, fr, y0, y1 - y0, T + 0.02, frame)
        box(m, fr * 0.7, y0, y1 - y0, 0.06, frame)                                 # meneau
        box(m, w + 0.1, y0 - 0.05, 0.05, T + 0.12, frame, 0.0)                     # appui


def _desk_bench(b, f, lu, lv, color="desk_wood"):
    """Table-banc d'écolier (deux places), tournée vers -lz : modèle school_desk (build_modern_furniture.py : plateau à
    rainure, casier, banc, cadre en tube) ; plateau centré en lv, banc derrière (lv + 0,45)."""
    from . import kenney
    kenney.model(b, "school_desk", *f.at(lu, lv + 0.19), 0.0, f.rot)


def classroom(b, f, x0, z0, x1, z1, board_side="fond", seed=1, title=None, aisle="left"):
    """Salle de classe meublée (repère f) : tableau vert à craie sur le mur du fond (-lz), bureau du maître, rangées
    de tables-bancs tournées vers le tableau, affiches colorées, ventilateur au plafond, sol clair. Une allée libre
    (aisle : côté de la porte) et le devant de la classe restent praticables."""
    import random
    rng = random.Random(seed)
    cx = (x0 + x1) / 2
    bw_ = min(3.6, x1 - x0 - 1.0)                                                  # tableau (modèle chalkboard)
    kenney.model(b, "chalkboard", *f.at(cx, z0 + 0.11), 0.84 + 0.06 * (1 - bw_ / 3.6), f.rot, bw_ / 3.6)
    for q in range(5):                                                             # écriture à la craie
        f.box(cx - 1.2 * bw_ / 3.6 + rng.uniform(0, 0.6), z0 + 0.081, 1.85 - q * 0.18,
              (rng.uniform(0.6, 1.4) * bw_ / 3.6, 0.002, 0.025), "chalk")
    if title:
        lettrage.text(b, f, cx, z0 + 0.081, 1.95, title, 0.12, "chalk", 0.004)
    tx = x1 - 0.9 if aisle == "left" else x0 + 0.9                                 # bureau du maître, contre le mur
    kenney.model(b, "teacher_desk", *f.at(tx, z0 + 1.0), 0.0, f.rot + math.pi)     # (le devant de la classe reste libre)
    x_, z_ = f.at(tx, z0 + 0.55)
    kenney.place(b, "furniture-kit", "chair", x_, z_, 0.0, f.rot, scale=1.8)
    _obstacle(b, f, tx, z0 + 0.85, 1.3, 1.1)
    dx0, dx1 = (x0 + 1.6, x1 - 0.3) if aisle == "left" else (x0 + 0.3, x1 - 1.6)   # tables hors de l'allée
    cols = max(1, int((dx1 - dx0) / 1.45))
    rows = max(1, int((z1 - z0 - 2.4) / 1.15))
    for r in range(rows):
        lv = z0 + 2.2 + r * 1.15
        for c in range(cols):
            lu = dx0 + (c + 0.5) * (dx1 - dx0) / cols
            _desk_bench(b, f, lu, lv)
    _obstacle(b, f, (dx0 + dx1) / 2, z0 + 2.2 + (rows - 1) * 1.15 / 2 + 0.2, dx1 - dx0, (rows - 1) * 1.15 + 0.8)
    for k in range(4):                                                             # affiches (alphabet, cartes)
        lz = z0 + 1.5 + k * (z1 - z0 - 2.2) / 4
        f.box(x0 + 0.03, lz, 1.4, (0.02, 0.7, 0.5), ("poster_a", "poster_b", "poster_c2", "poster_d")[k % 4])
    x_, z_ = f.at(cx, (z0 + z1) / 2)
    kenney.place(b, "furniture-kit", "ceilingFan", x_, z_, 2.75, f.rot, height=0.4)


def enclosure(b, f, lot, lot_id, hl, hd, gate_u, gate_w, wall, cap, rail="desk_metal", H0=0.9, H=2.4):
    """Grande clôture tout autour du terrain : muret (couleur du bâtiment) et grille métallique entre des piliers à
    chapeau ; devant (+lz), un grand portail coulissant à deux battants (morceaux à part, s'ouvrent à l'approche),
    centré en gate_u, large de gate_w."""
    inset = 0.25
    coll = bpy.data.collections.get("Lieu_" + lot_id + "_morceaux")
    sides = (((-hl + inset, -hd + inset), (hl - inset, -hd + inset)), ((-hl + inset, -hd + inset), (-hl + inset, hd - inset)),
             ((hl - inset, -hd + inset), (hl - inset, hd - inset)),
             ((-hl + inset, hd - inset), (gate_u - gate_w / 2, hd - inset)), ((gate_u + gate_w / 2, hd - inset), (hl - inset, hd - inset)))
    for (u0, v0), (u1, v1) in sides:
        along_u = abs(u1 - u0) > abs(v1 - v0)
        length = abs(u1 - u0) if along_u else abs(v1 - v0)
        if length < 0.2:
            continue
        cu, cv = (u0 + u1) / 2, (v0 + v1) / 2
        size = (length, 0.22, H0) if along_u else (0.22, length, H0)
        f.box(cu, cv, 0.0, size, wall)                                                # muret
        f.box(cu, cv, H0, (size[0] + 0.04, size[1] + 0.04, 0.06), cap)              # couvertine
        _obstacle(b, f, cu, cv, size[0] if along_u else 0.4, 0.4 if along_u else size[1])
        n = max(1, int(length / 2.5))
        for k in range(n + 1):                                                        # piliers à chapeau
            t = k / n
            pu, pv = u0 + (u1 - u0) * t, v0 + (v1 - v0) * t
            f.box(pu, pv, 0.0, (0.4, 0.4, H + 0.1), wall)
            f.box(pu, pv, H + 0.1, (0.48, 0.48, 0.08), cap)
        for k in range(int(length / 0.14)):                                           # barreaux de la grille
            t = (k + 0.5) / int(length / 0.14)
            pu, pv = u0 + (u1 - u0) * t, v0 + (v1 - v0) * t
            f.box(pu, pv, H0 + 0.06, (0.025, 0.025, H - H0 - 0.06), rail)
        for y in (H0 + 0.25, H - 0.08):                                               # lisses
            f.box(cu, cv, y, (size[0], 0.04, 0.05) if along_u else (0.04, size[1], 0.05), rail)
    for s_ in (-1, 1):                                                                # portail coulissant
        leaf = MeshBuilder(lot_id + "_portail_" + ("g" if s_ < 0 else "d"))
        lf = Frame(leaf, 0.0, 0.0, f.rot)
        c0, c1 = (gate_u - gate_w / 2, gate_u) if s_ < 0 else (gate_u, gate_u + gate_w / 2)
        cm = (c0 + c1) / 2
        lf.box(cm, hd - inset, 0.08, (c1 - c0 - 0.04, 0.06, 0.08), rail)
        lf.box(cm, hd - inset, H - 0.2, (c1 - c0 - 0.04, 0.06, 0.08), rail)
        for k in range(int((c1 - c0) / 0.13)):
            lf.box(c0 + 0.08 + k * 0.13, hd - inset, 0.16, (0.03, 0.03, H - 0.36), rail)
        for u in (c0 + 0.3, c1 - 0.3):
            x_, z_ = f.at(u, hd - inset)
            leaf.cylinder((x_, z_, 0.0), 0.06, 0.08, "desk_metal", 8)
        d0, d1 = f.at(0.0, 0.0), f.at(s_ * (gate_w / 2 + 0.1), 0.0)
        gx, gz = f.at(gate_u, hd - inset)
        GATES[lot_id].append({"obj": leaf.finish(coll), "name": "portail_" + ("g" if s_ < 0 else "d"),
                              "slide": [round(d1[0] - d0[0], 3), 0.0, round(d1[1] - d0[1], 3)],
                              "near": (gx + lot["w"] / 2, gz + lot["d"] / 2), "radius": 3.5})


def _young_tree(b, x, z, rng, h=3.4):
    """Jeune arbre élancé : tronc fin, quelques branches, feuillage léger."""
    plantes.tree(b, to_blender(x, z), rng, "jeune", h)



def _conifer(b, x, z, rng, h=1.8):
    """Conifère taillé en fuseau (thuya)."""
    plantes.cypress(b, to_blender(x, z), rng, h, 0.45 * h / 1.8)


# ======================================================================== école primaire
def _put(fr, along_x, a, c, y, w, depth, h, color):
    """Pavé le long de x (along_x) ou de z, centré en a sur l'axe, à la coordonnée c en travers."""
    if along_x:
        fr.box(a, c, y, (w, depth, h), color)
    else:
        fr.box(c, a, y, (depth, w, h), color)


def _clad(fr, u0, u1, zf, y0, y1, out=1.0, along_x=True):
    """Bardage de lames de bois verticales sur une façade (zf : nu du mur, out : côté dehors)."""
    _put(fr, along_x, (u0 + u1) / 2, zf + out * 0.03, y0, u1 - u0, 0.04, y1 - y0, "eco_wood")
    for k in range(int((u1 - u0) / 0.12)):
        _put(fr, along_x, u0 + 0.06 + k * 0.12, zf + out * 0.055, y0, 0.014, 0.01, y1 - y0, "eco_wood_dark")


def _fins(fr, u0, u1, zf, y0, y1, out=1.0, along_x=True):
    """Brise-soleil : lames de bois verticales espacées devant la façade (on voit au travers)."""
    for k in range(int((u1 - u0) / 0.16) + 1):
        _put(fr, along_x, u0 + 0.03 + k * 0.16, zf + out * 0.12, y0, 0.06, 0.12, y1 - y0, "eco_wood")


def _glazing(fr, u0, u1, zf, y0, y1, step=1.1, along_x=True):
    """Baie vitrée toute hauteur (verre transparent, cadres fins gris anthracite) posée dans un repère libre."""
    _put(fr, along_x, (u0 + u1) / 2, zf, y0, u1 - u0, 0.03, y1 - y0, "glass_dark")
    for y in (y0, y1 - 0.06):
        _put(fr, along_x, (u0 + u1) / 2, zf, y, u1 - u0, 0.09, 0.06, "eco_frame")
    n = max(1, round((u1 - u0) / step))
    for k in range(n + 1):
        _put(fr, along_x, u0 + k * (u1 - u0) / n, zf, y0, 0.05, 0.09, y1 - y0, "eco_frame")


def _outer_windows(fr, along_x, c, a0, a1, y0, h, out, step=2.4, w=0.9):
    """Fenêtres hautes d'une façade extérieure (dos, pignon) : vitre sombre en léger retrait dans un cadre anthracite,
    appui clair ; une tous les step mètres entre a0 et a1."""
    n = max(1, int((a1 - a0) / step))
    for k in range(n):
        a = a0 + (k + 0.5) * (a1 - a0) / n
        _put(fr, along_x, a, c + out * 0.13, y0, w, 0.02, h, "uni_glass")
        for s_ in (-1, 1):
            _put(fr, along_x, a + s_ * (w / 2 + 0.03), c + out * 0.15, y0, 0.06, 0.06, h, "eco_frame")
        _put(fr, along_x, a, c + out * 0.15, y0 + h - 0.06, w + 0.12, 0.06, 0.06, "eco_frame")
        _put(fr, along_x, a, c + out * 0.16, y0 - 0.05, w + 0.2, 0.1, 0.05, "eco_white")


def _door(W, f, lot, lot_id, name, along_x, c, d0, d1, color, inward):
    """Porte à battant d'une façade (morceau à part) : panneau de couleur, hublot vertical, poignées ; gond en d0, s'ouvre
    vers inward (pas local (dlx, dlz) vers l'intérieur) quand on approche. Huisserie gris anthracite."""
    fw = W.frame("facade")
    for a in (d0, d1):
        _put(fw, along_x, a, c, W.base, 0.06, 0.29, 2.3 - W.base, "eco_frame")
    _put(fw, along_x, (d0 + d1) / 2, c, 2.27, d1 - d0 + 0.06, 0.29, 0.06, "eco_frame")
    leaf = MeshBuilder(lot_id.capitalize() + "_" + name)
    lf = Frame(leaf, 0.0, 0.0, f.rot)
    _put(lf, along_x, (d0 + d1) / 2, c, 0.02, d1 - d0 - 0.04, 0.05, 2.22, color)
    _put(lf, along_x, d1 - 0.3 if d1 > d0 else d1 + 0.3, c, 1.05, 0.14, 0.06, 0.8, "glass_dark")
    for s_ in (-1, 1):
        _put(lf, along_x, d1 - 0.14 if d1 > d0 else d1 + 0.14, c + s_ * 0.05, 1.0, 0.03, 0.03, 0.25, "eco_metal")
    P = (lambda a: f.at(a, c)) if along_x else (lambda a: f.at(c, a))
    hx, hz = P(d0)
    ux, uz = P(d1)[0] - hx, P(d1)[1] - hz
    i0, i1 = f.at(0.0, 0.0), f.at(*inward)
    ix, iz = i1[0] - i0[0], i1[1] - i0[1]
    best = max((1.45, -1.45), key=lambda t: (ux * math.cos(t) + uz * math.sin(t)) * ix +
               (-ux * math.sin(t) + uz * math.cos(t)) * iz)
    cx_, cz_ = P((d0 + d1) / 2)
    GATES[lot_id].append({"obj": leaf.finish(W.coll), "name": name, "hinge": (round(hx, 3), round(hz, 3)),
                          "swing": round(best, 4), "near": (cx_ + lot["w"] / 2, cz_ + lot["d"] / 2), "radius": 1.8})


def _solar_row(W, f, u0, v0, count, base_y, tilt_deg=22, along_x=True):
    """Rangée de panneaux solaires inclinés sur pieds inox (toit)."""
    tilt = math.radians(tilt_deg)
    rf = W.rf

    def P(u, v, y):
        x, z = f.at(u, v) if along_x else f.at(v, u)
        return (x, z, y)
    for k in range(count):
        a0, a1 = u0 + k * 1.15, u0 + k * 1.15 + 1.08
        va, vb = v0, v0 + 1.6 * math.cos(tilt)
        ya, yb = base_y + 0.16 + 1.6 * math.sin(tilt), base_y + 0.16
        quad = [P(a0, va, ya), P(a1, va, ya), P(a1, vb, yb), P(a0, vb, yb)]
        W.roof.face3d(quad, "eco_solar")
        W.roof.face3d(list(reversed(quad)), "eco_solar")
        for a in (a0 + 0.05, a1 - 0.05):
            _put(rf, along_x, a, va + 0.05, base_y, 0.05, 0.05, ya - base_y, "eco_metal")
            _put(rf, along_x, a, vb - 0.05, base_y, 0.05, 0.05, yb - base_y, "eco_metal")


def _green_roof(W, f, rng, u0, u1, v0, v1, y, skip=None):
    """Toit végétalisé : couche de terre verte, graminées et massifs fleuris (skip : rectangle laissé aux panneaux)."""
    W.rf.box((u0 + u1) / 2, (v0 + v1) / 2, y, (u1 - u0, v1 - v0, 0.04), "eco_green_roof")
    for _ in range(int((u1 - u0) * (v1 - v0) * 0.35)):
        u, v = rng.uniform(u0 + 0.3, u1 - 0.3), rng.uniform(v0 + 0.3, v1 - 0.3)
        if skip and skip[0] < u < skip[1] and skip[2] < v < skip[3]:
            continue
        x_, z_ = f.at(u, v)
        if rng.random() < 0.3:
            plantes.flower_bed(W.roof, to_blender(x_, z_, y + 0.04), rng, 0.45)
        else:
            plantes.tuft(W.roof, to_blender(x_, z_, y + 0.04), rng, rng.uniform(0.25, 0.4),
                         "herbe" if rng.random() < 0.6 else "fleurs", 3)


def _play_tower(b, f, out, tu, tv):
    """Tour de jeux en bois clair, toit vert d'eau à deux pans, filet d'escalade et toboggan inox (élément fixe)."""
    from .jeux import _gable
    m, fm = fixture_mesh("Ecole_Tour", f)
    th = 1.2
    for du in (-0.65, 0.65):
        for dv in (-0.65, 0.65):
            fm.box(tu + du, tv + dv, 0.0, (0.12, 0.12, th + 1.3), "eco_play_wood")
    fm.box(tu, tv, th, (1.5, 1.5, 0.08), "eco_play_wood")
    for s_ in (-1, 1):
        fm.box(tu + s_ * 0.7, tv, th + 0.08, (0.05, 1.4, 0.6), "eco_play_wood")
    _gable(m, f, tu, tv, 1.9, 1.9, th + 1.25, 0.55, "eco_mint")
    for k in range(6):                                                              # filet d'escalade (devant)
        fm.box(tu, tv + 0.9, 0.15 + k * 0.2, (1.2, 0.025, 0.025), "eco_rope")
    for k in range(5):
        fm.box(tu - 0.5 + k * 0.25, tv + 0.9, 0.0, (0.025, 0.025, th + 0.1), "eco_rope")
    sl0, sl1, w = tu + 0.75, tu + 3.0, 0.25                                         # toboggan inox vers +lu

    def y_of(u):
        t = min(1.0, max(0.0, (u - sl0) / (sl1 - 0.35 - sl0)))
        return th + (0.3 - th) * (3 * t * t - 2 * t * t * t)

    def P(u, v, y):
        x, z = f.at(u, v)
        return (x, z, y)
    us = [sl0 + (sl1 - sl0) * k / 12 for k in range(13)]
    for u0, u1 in zip(us, us[1:]):
        quad = [P(u0, tv - w, y_of(u0)), P(u1, tv - w, y_of(u1)), P(u1, tv + w, y_of(u1)), P(u0, tv + w, y_of(u0))]
        m.face3d(quad, "chrome")
        m.face3d(list(reversed(quad)), "chrome")
        for s_ in (-1, 1):
            e = tv + s_ * (w + 0.02)
            side = [P(u0, e, y_of(u0)), P(u1, e, y_of(u1)), P(u1, e, y_of(u1) + 0.15), P(u0, e, y_of(u0) + 0.15)]
            m.face3d(side, "chrome")
            m.face3d(list(reversed(side)), "chrome")
    for du in (1.4, 2.2):
        fm.box(tu + du, tv, 0.0, (0.07, 0.07, y_of(tu + du) - 0.02), "eco_play_wood")
    out.append({"id": "slide_tower", "rotation": _use_rotation(f, 0.0, 1.0), "mesh": m,
                **_fixture_rect(f, tu - 0.8, tv - 0.8, sl1, tv + 0.9)})


def _planter(b, f, u, v, rng, r=0.95):
    """Jardinière ronde en béton clair : jeune arbre et fleurs."""
    f.cylinder(u, v, 0.0, r, 0.45, "eco_concrete", 28)
    f.cylinder(u, v, 0.45, r - 0.08, 0.02, "eco_soil", 28)
    x, z = f.at(u, v)
    plantes.tree(b, to_blender(x, z, 0.46), rng, "jeune", 3.6)
    for k in range(6):
        a = k * math.tau / 6 + rng.uniform(-0.3, 0.3)
        px, pz = f.at(u + math.cos(a) * r * 0.6, v + math.sin(a) * r * 0.6)
        plantes.tuft(b, to_blender(px, pz, 0.46), rng, rng.uniform(0.3, 0.42), "fleurs", 2)
    _obstacle(b, f, u, v, 2 * r, 2 * r)


def _bike_rack(b, f, u, v0, count):
    """Arceaux à vélos en inox, alignés le long de lv."""
    for k in range(count):
        v = v0 + k * 0.7
        for du in (-0.35, 0.35):
            f.cylinder(u + du, v, 0.0, 0.025, 0.75, "eco_metal", 6)
        f.box(u, v, 0.75, (0.75, 0.05, 0.05), "eco_metal")
    _obstacle(b, f, u, v0 + (count - 1) * 0.35, 0.9, count * 0.7)


def ecole(collection, lot, city):
    """École primaire (d'après l'image du joueur, 1er décembre 2026) : bâtiment contemporain à étage, enduit blanc,
    bardage de lames de bois, baies vitrées toute hauteur à cadres fins, portes pastel (lavande, menthe, jaune),
    coursive à colonnes blanches, balcon à garde-corps de verre et jardinières, toit végétalisé et panneaux solaires ;
    cour pavée claire, pelouse au bord arrondi, jardinières rondes plantées, bancs, arceaux à vélos, aire de jeux au sol
    souple ; muret blanc, grille grise et portail coulissant."""
    b = PlaceBuilder("Ecole")
    rng = rng_for(91)
    f, ff, L, Dp = _frame(b, lot, city)
    hl, hd = L / 2, Dp / 2
    GATES["ecole"] = []
    FIXTURES["ecole"] = []
    ground(b, lot["w"], lot["d"], "lawn")
    W = Walls(f, "ecole", "Ecole")
    rf, fw = W.rf, W.frame("facade")
    BL = min(L - 2.0, 21.0)
    x0, x1 = -BL / 2, BL / 2
    z0 = -hd + 1.0
    room_d, gal = 6.4, 2.3
    zr1 = z0 + room_d                                                              # façade des classes
    zg = zr1 + gal                                                                 # bord de la coursive
    H1, H2, T = 3.4, 6.8, 0.25
    slab = 0.4
    rw = BL / 3
    rooms = [(x0 + k * rw, x0 + (k + 1) * rw) for k in range(3)]
    ff.box(0.0, (z0 + zg) / 2, 0.05, (BL, zg - z0, 0.03), "eco_floor")              # sol des classes et de la coursive
    # ------------------------------------------------ rez-de-chaussée
    W.box("fond", 0.0, z0, BL, T, 0.0, H1, "eco_render")
    _obstacle(b, f, 0.0, z0, BL, 0.4)
    for key, sx in (("gauche", x0), ("droite", x1)):
        W.box(key, sx, (z0 + zr1) / 2, T, room_d, 0.0, H1, "eco_render")
        _obstacle(b, f, sx, (z0 + zr1) / 2, 0.4, room_d)
    for k in (1, 2):                                                               # murs entre les classes
        W.box("facade", rooms[k][0], (z0 + zr1) / 2, T, room_d, 0.0, H1, "eco_render")
        _obstacle(b, f, rooms[k][0], (z0 + zr1) / 2, 0.4, room_d)
    inward = (f.at(0.0, -1.0)[0] - f.at(0.0, 0.0)[0], f.at(0.0, -1.0)[1] - f.at(0.0, 0.0)[1])
    for k, (ra, rb) in enumerate(rooms):
        c0, d0, d1 = ra + 1.1, ra + 1.15, ra + 2.15                                # bardage, porte, baie
        W.box("facade", (ra + c0) / 2, zr1, c0 - ra, T, 0.0, H1, "eco_render")
        _clad(fw, ra + 0.02, c0, zr1 + T / 2, W.base, H1 - 0.05)
        W.box("facade", (c0 + d0) / 2, zr1, d0 - c0, T, 0.0, H1, "eco_render")
        W.box("facade", (d0 + d1) / 2, zr1, d1 - d0, T, 2.3, H1, "eco_render")       # dessus de porte
        for u in (d0, d1):                                                          # huisserie
            fw.box(u, zr1, W.base, (0.06, T + 0.04, 2.3 - W.base), "eco_frame")
        fw.box((d0 + d1) / 2, zr1, 2.27, (d1 - d0 + 0.06, T + 0.04, 0.06), "eco_frame")
        W.box("facade", (d1 + rb) / 2, zr1, rb - d1, T, 0.0, 0.12, "eco_render")
        W.box("facade", (d1 + rb) / 2, zr1, rb - d1, T, 2.85, H1, "eco_render")
        n = max(1, round((rb - d1) / 1.15))
        window_band(W, "facade", True, zr1, d1, rb, 0.12, 2.85, n, "eco_render", "eco_frame", T, pier=0.1)
        _obstacle(b, f, (ra + d0) / 2, zr1, d0 - ra, 0.4)
        _obstacle(b, f, (d1 + rb) / 2, zr1, rb - d1, 0.4)
        # Porte pastel à hublot vertical (battant qui s'ouvre vers la classe quand on approche).
        color = ("eco_lavender", "eco_mint", "eco_yellow")[k]
        leaf = MeshBuilder("Ecole_porte_%d" % k)
        lf = Frame(leaf, 0.0, 0.0, f.rot)
        lf.box((d0 + d1) / 2, zr1, 0.02, (d1 - d0 - 0.04, 0.05, 2.22), color)
        lf.box(d1 - 0.3, zr1, 1.05, (0.14, 0.06, 0.8), "glass_dark")
        for s_ in (-1, 1):
            lf.box(d1 - 0.14, zr1 + s_ * 0.05, 1.0, (0.03, 0.03, 0.25), "eco_metal")
        hx, hz = f.at(d0, zr1)
        ux, uz = f.at(d1, zr1)[0] - hx, f.at(d1, zr1)[1] - hz
        best = max((1.45, -1.45), key=lambda t: (ux * math.cos(t) + uz * math.sin(t)) * inward[0] +
                   (-ux * math.sin(t) + uz * math.cos(t)) * inward[1])
        cx_, cz_ = f.at((d0 + d1) / 2, zr1)
        GATES["ecole"].append({"obj": leaf.finish(W.coll), "name": "porte_classe_%d" % k,
                               "hinge": (round(hx, 3), round(hz, 3)), "swing": round(best, 4),
                               "near": (cx_ + lot["w"] / 2, cz_ + lot["d"] / 2), "radius": 1.8})
        classroom(b, f, ra + 0.2, z0 + 0.15, rb - 0.2, zr1 - 0.15, seed=k, title=("CP", "CE1", "CM2")[k])
    for k in range(5):                                                             # colonnes blanches de la coursive
        u = x0 + 0.3 + k * (BL - 0.6) / 4
        f.cylinder(u, zg - 0.3, 0.0, 0.13, W.base, "eco_render", 16)
        fw.cylinder(u, zg - 0.3, W.base, 0.13, H1 - W.base, "eco_render", 16)
        x_, z_ = f.at(u, zg - 0.3)
        b.obstacle(x_, z_, 0.35, 0.35)
    _outer_windows(W.frame("fond"), True, z0, x0, x1, 1.0, 1.6, -1.0)                  # fenêtres extérieures
    for key, sx, out in (("gauche", x0, -1.0), ("droite", x1, 1.0)):
        _outer_windows(W.frame(key), False, sx, z0, zr1, 1.0, 1.6, out)
    # ------------------------------------------------ étage (morceau « roof » : caché en vue coupée)
    rf.box(0.0, (z0 + zg) / 2, H1, (BL + 0.3, zg - z0 + 0.15, slab), "eco_render")   # dalle et balcon
    hy = H1 + slab
    _outer_windows(rf, True, z0, x0, x1, hy + 0.7, 1.7, -1.0)
    for sx, out in ((x0, -1.0), (x1, 1.0)):
        _outer_windows(rf, False, sx, z0, zr1, hy + 0.7, 1.7, out)
    rf.box(0.0, z0, hy, (BL, T, H2 - hy), "eco_render")
    for sx in (x0, x1):
        rf.box(sx, (z0 + zr1) / 2, hy, (T, room_d, H2 - hy), "eco_render")
    for k in (1, 2):
        rf.box(rooms[k][0], (z0 + zr1) / 2, hy, (T, room_d, H2 - hy), "eco_render")
    for k, (ra, rb) in enumerate(rooms):
        c1 = ra + 1.5
        rf.box((ra + c1) / 2, zr1, hy, (c1 - ra, T, H2 - hy), "eco_render")
        _clad(rf, ra + 0.02, c1, zr1 + T / 2, hy, H2 - 0.05)
        rf.box((c1 + rb) / 2, zr1, H2 - 0.45, (rb - c1, T, 0.45), "eco_render")
        _glazing(rf, c1, rb, zr1, hy, H2 - 0.45)
        # Dedans (vu au travers des baies) : étagères basses, tables et tabourets clairs, plafonnier.
        for q in range(2):
            rf.box(ra + 1.5 + q * 2.2, z0 + 0.35, hy, (1.8, 0.35, 0.9), "eco_wood")
        for q in range(2):
            tu, tv = ra + 2.6 + q * 2.4, (z0 + zr1) / 2 + 0.6
            rf.box(tu, tv, hy + 0.68, (1.4, 0.8, 0.04), "eco_white")
            for du in (-0.62, 0.62):
                for dv in (-0.32, 0.32):
                    rf.box(tu + du, tv + dv, hy, (0.04, 0.04, 0.68), "eco_wood")
            for dv in (-0.62, 0.62):
                rf.box(tu, tv + dv, hy, (0.4, 0.35, 0.44), "eco_wood")
        rf.box((ra + rb) / 2, (z0 + zr1) / 2, H2 - 0.05, (0.9, 0.9, 0.03), "lamp")
    # Garde-corps de verre du balcon (devant et côtés), main courante inox, jardinières garnies.
    rf.box(0.0, zg - 0.04, hy, (BL + 0.2, 0.03, 1.0), "glass")
    rf.box(0.0, zg - 0.04, hy + 1.0, (BL + 0.25, 0.06, 0.04), "eco_metal")
    for sx in (x0 - 0.1, x1 + 0.1):
        rf.box(sx, (zr1 + zg) / 2, hy, (0.03, gal, 1.0), "glass")
        rf.box(sx, (zr1 + zg) / 2, hy + 1.0, (0.06, gal, 0.04), "eco_metal")
    for k in range(7):
        u = x0 + 1.0 + k * (BL - 2.0) / 6
        rf.box(u, zg - 0.4, hy, (1.0, 0.45, 0.45), "eco_white")
        x_, z_ = f.at(u, zg - 0.4)
        plantes.flower_bed(W.roof, to_blender(x_, z_, hy + 0.45), rng, 0.4)
    # ------------------------------------------------ toit-terrasse végétalisé, panneaux solaires
    rz0, rz1 = z0 - 0.15, zr1 + 0.15
    rf.box(0.0, (rz0 + rz1) / 2, H2, (BL + 0.3, rz1 - rz0, 0.55), "eco_render")
    rf.box(0.0, (rz0 + rz1) / 2, H2 + 0.55, (BL - 0.1, rz1 - rz0 - 0.4, 0.04), "eco_green_roof")
    for sx in (x0 - 0.05, x1 + 0.05):                                                # acrotère
        rf.box(sx, (rz0 + rz1) / 2, H2 + 0.55, (0.2, rz1 - rz0, 0.3), "eco_render")
    for sz in (rz0 + 0.1, rz1 - 0.1):
        rf.box(0.0, sz, H2 + 0.55, (BL + 0.3, 0.2, 0.3), "eco_render")
    for _ in range(int(BL * 2.2)):                                                  # graminées et fleurs du toit
        u, v = rng.uniform(x0 + 0.4, x1 - 0.4), rng.uniform(rz0 + 0.4, rz1 - 0.4)
        if -5.0 < u < 4.6 and v < z0 + 2.7:
            continue                                                               # sous les panneaux
        x_, z_ = f.at(u, v)
        if rng.random() < 0.3:
            plantes.flower_bed(W.roof, to_blender(x_, z_, H2 + 0.59), rng, 0.45)
        else:
            plantes.tuft(W.roof, to_blender(x_, z_, H2 + 0.59), rng, rng.uniform(0.25, 0.4),
                         "herbe" if rng.random() < 0.6 else "fleurs", 3)
    tilt = math.radians(22)

    def P(u, v, y):
        x, z = f.at(u, v)
        return (x, z, y)
    for k in range(8):                                                             # rangée de panneaux inclinés
        u0, u1 = -4.8 + k * 1.15, -4.8 + k * 1.15 + 1.08
        va, vb = z0 + 0.9, z0 + 0.9 + 1.6 * math.cos(tilt)
        ya, yb = H2 + 0.75 + 1.6 * math.sin(tilt), H2 + 0.75
        quad = [P(u0, va, ya), P(u1, va, ya), P(u1, vb, yb), P(u0, vb, yb)]
        W.roof.face3d(quad, "eco_solar")
        W.roof.face3d(list(reversed(quad)), "eco_solar")
        for u in (u0 + 0.05, u1 - 0.05):
            rf.box(u, va + 0.05, H2 + 0.59, (0.05, 0.05, ya - H2 - 0.6), "eco_metal")
            rf.box(u, vb - 0.05, H2 + 0.59, (0.05, 0.05, yb - H2 - 0.6), "eco_metal")
    lettrage.text(W.roof, rf, x1 - 4.2, rz1 + 0.01, H2 + 0.12, "ÉCOLE PRIMAIRE", 0.26, "eco_frame", 0.02)
    W.finish()
    # ------------------------------------------------ cour
    gate_u, gate_w = -5.5, 4.0
    ff.box(0.0, (zg + hd) / 2, 0.055, (L - 0.5, hd - zg + 0.1, 0.02), "eco_paving")   # dallage clair
    Yd = hd - zg                                                                   # profondeur de la cour
    pu, pv = hl - 4.8, zg + 0.42 * Yd                                              # aire de jeux (à droite)
    pr = min(3.4, 0.3 * Yd)
    # Pelouse au bord arrondi (devant, entre l'allée du portail et l'aire de jeux).
    ua, ub, va, vb = -2.5, pu - pr - 1.0, zg + 0.45 * Yd, hd - 1.0
    rx, ry = min(3.5, (ub - ua) / 2), min(2.3, (vb - va) / 2)
    lawn = [(ub, va), (ub, vb), (ua, vb), (ua, va + ry)]
    lawn += [(ua + rx - rx * math.cos(t), va + ry - ry * math.sin(t))
             for t in [k * (math.pi / 2) / 10 for k in range(1, 11)]]
    b.flat.polygon([f.at(u, v) for u, v in lawn], 0.09, "lawn")
    for k in range(len(lawn)):                                                      # bordure béton
        p, q = lawn[k], lawn[(k + 1) % len(lawn)]
        b.segment_box(f.at(*p), f.at(*q), 0.08, 0.13, "eco_concrete", 0.0)
    for _ in range(int((ub - ua) * (vb - va) * 3)):                                 # brins de gazon
        u, v = rng.uniform(ua + rx * 0.6, ub - 0.2), rng.uniform(va + 0.2, vb - 0.2)
        x_, z_ = f.at(u, v)
        plantes.blades(b, to_blender(x_, z_, 0.09), rng)
    # Aire de jeux au sol souple (vert d'eau, ronds jaunes) et tour à toboggan.
    for (cu, cv, ru, rv, col, y) in ((pu, pv, pr * 1.1, pr, "eco_rubber_green", 0.085),
                                     (pu - 0.45 * pr, pv + 0.45 * pr, 0.45 * pr, 0.42 * pr, "eco_rubber_yellow", 0.092),
                                     (pu + 0.6 * pr, pv - 0.5 * pr, 0.36 * pr, 0.33 * pr, "eco_rubber_yellow", 0.092)):
        b.flat.polygon([f.at(cu + ru * math.cos(t), cv + rv * math.sin(t)) for t in [k * math.tau / 40 for k in range(40)]],
                       y, col)
    _play_tower(b, f, FIXTURES["ecole"], pu - 1.4, pv - 0.6)
    for k in range(4):                                                             # rondins à sauter
        f.cylinder(pu - 1.2 + k * 0.45, pv + 1.6 - (k % 2) * 0.3, 0.085, 0.15, 0.2 + 0.08 * (k % 3), "eco_play_wood", 10)
    # Jardinières rondes, bancs, vélos, massifs fleuris.
    for (u, v) in ((-6.8, zg + 0.55 * Yd), (-1.0, zg + 0.25 * Yd), ((ua + ub) / 2 + 1.0, (va + vb) / 2)):
        _planter(b, f, u, v, rng)
    for (u, v) in ((-3.5, zg + 2.2), (-7.5, zg + 2.2)):
        x_, z_ = f.at(u, v)
        bench(b, x_, z_, f.rot)
        _obstacle(b, f, u, v, 1.7, 0.7)
    _bike_rack(b, f, -hl + 1.4, zg + 2.0, max(3, min(6, int((Yd - 5.0) / 0.7))))
    for k in range(int((L - 2.0) / 1.3) + 1):                                      # massifs le long de la clôture
        u = -hl + 1.0 + k * 1.3
        if abs(u - gate_u) < gate_w / 2 + 0.6 or u > hl - 1.0:
            continue
        x_, z_ = f.at(u, hd - 0.9)
        plantes.flower_bed(b, to_blender(x_, z_, 0.06), rng, 0.55)
    v = zg + 7.0
    while v < hd - 2.0:
        x_, z_ = f.at(-hl + 0.9, v)
        plantes.flower_bed(b, to_blender(x_, z_, 0.06), rng, 0.55)
        v += 2.5
    for (u, v) in ((-hl + 0.6, z0 + 0.5), (hl - 0.6, z0 + 0.5)):                   # arbres derrière les pignons
        x_, z_ = f.at(u, v)
        _young_tree(b, x_, z_, rng, 4.2)
    enclosure(b, f, lot, "ecole", hl, hd, gate_u, gate_w, "eco_render", "eco_white", "eco_rail", H0=0.6, H=1.4)
    b.finish(collection)


# ======================================================================== collège
def college(collection, lot, city):
    """Collège (d'après l'image du joueur, 1er décembre 2026) : deux ailes en L à trois niveaux, enduit blanc et
    soubassement de pierre claire, baies vitrées à cadres fins, lames de bois en brise-soleil, coursives à garde-corps
    de verre ; au rez-de-chaussée de l'aile droite, le labo de sciences tout vitré, une terrasse plantée au-dessus et les
    étages en retrait ; toits végétalisés et solaires. Cour pavée, pelouses rectangulaires, jardinières plantées à banc,
    abri à vélos au toit vert ; muret blanc, grille grise, portail coulissant."""
    b = PlaceBuilder("College")
    rng = rng_for(92)
    f, ff, L, Dp = _frame(b, lot, city)
    hl, hd = L / 2, Dp / 2
    GATES["college"] = []
    FIXTURES["college"] = []
    ground(b, lot["w"], lot["d"], "lawn")
    W = Walls(f, "college", "College")
    rf, fw = W.rf, W.frame("facade")
    FH, T, gal, slab = 3.2, 0.25, 1.9, 0.3
    levels = 3
    top = FH * levels
    # Aile A (au fond, le long du terrain) et aile B (à droite, vers la rue).
    ax0, ax1 = -hl + 1.0, hl - 1.0
    az0 = -hd + 1.0
    rd = 5.6
    az1, azg = az0 + rd, az0 + rd + gal
    bx0, bx1 = hl - 1.0 - rd - gal, hl - 1.0
    bz1 = min(hd - 4.0, azg + 12.0)
    bxr = bx0 + gal                                                               # vitrage du labo (aile B)
    bxs = bxr + 1.2                                                               # façade des étages de l'aile B
    ff.box((ax0 + ax1) / 2, (az0 + azg) / 2, 0.05, (ax1 - ax0, azg - az0, 0.03), "eco_floor")
    ff.box((bx0 + bx1) / 2, (azg + bz1) / 2, 0.05, (bx1 - bx0, bz1 - azg, 0.03), "eco_floor")
    # ------------------------------------------------ rez-de-chaussée, aile A : deux classes
    W.box("fond", (ax0 + ax1) / 2, az0, ax1 - ax0, T, 0.0, FH, "col_stone")
    _obstacle(b, f, (ax0 + ax1) / 2, az0, ax1 - ax0, 0.4)
    W.box("gauche", ax0, (az0 + az1) / 2, T, rd, 0.0, FH, "col_stone")
    _obstacle(b, f, ax0, (az0 + az1) / 2, 0.4, rd)
    rooms = [(ax0, ax0 + (bx0 - ax0) / 2), (ax0 + (bx0 - ax0) / 2, bx0)]
    for k, (ra, rb) in enumerate(rooms):
        c0, d0, d1 = ra + 0.9, rb - 1.5, rb - 0.5                                   # bardage, baie, porte
        W.box("facade", (ra + c0) / 2, az1, c0 - ra, T, 0.0, FH, "eco_render")
        _clad(fw, ra + 0.02, c0, az1 + T / 2, W.base, FH - 0.05)
        W.box("facade", (c0 + d0) / 2, az1, d0 - c0, T, 0.0, 0.12, "eco_render")
        W.box("facade", (c0 + d0) / 2, az1, d0 - c0, T, 2.85, FH, "eco_render")
        window_band(W, "facade", True, az1, c0, d0, 0.12, 2.85, max(1, round((d0 - c0) / 1.15)), "eco_render", "eco_frame",
                    T, pier=0.1)
        W.box("facade", (d0 + d1) / 2, az1, d1 - d0, T, 2.3, FH, "eco_render")
        W.box("facade", (d1 + rb) / 2, az1, rb - d1, T, 0.0, FH, "eco_render")
        _door(W, f, lot, "college", "porte_classe_%d" % k, True, az1, d0, d1, "col_door", (0.0, -1.0))
        _obstacle(b, f, (ra + d0) / 2, az1, d0 - ra, 0.4)
        _obstacle(b, f, (d1 + rb) / 2, az1, rb - d1, 0.4)
        if k == 0:
            W.box("facade", rb, (az0 + az1) / 2, T, rd, 0.0, FH, "eco_render")
            _obstacle(b, f, rb, (az0 + az1) / 2, 0.4, rd)
        classroom(b, f, ra + 0.2, az0 + 0.15, rb - 0.2, az1 - 0.15, seed=10 + k, title=("6E A", "5E B")[k], aisle="right")
    # ------------------------------------------------ rez-de-chaussée, aile B : laboratoire de sciences vitré
    W.box("droite", bx1, (az0 + bz1) / 2, T, bz1 - az0, 0.0, FH, "col_stone")
    _obstacle(b, f, bx1, (az0 + bz1) / 2, 0.4, bz1 - az0)
    W.box("facade", (bxr + bx1) / 2, bz1, bx1 - bxr, T, 0.0, FH, "col_stone")
    _obstacle(b, f, (bxr + bx1) / 2, bz1, bx1 - bxr, 0.4)
    W.box("fond", (bxr + bx1) / 2, az1, bx1 - bxr, T, 0.0, FH, "eco_render")
    _outer_windows(W.frame("fond"), True, az0, ax0, ax1, 1.0, 1.6, -1.0)               # fenêtres extérieures
    _outer_windows(W.frame("gauche"), False, ax0, az0, az1, 1.0, 1.6, -1.0)
    _outer_windows(W.frame("droite"), False, bx1, az0, bz1, 1.0, 1.6, 1.0)
    _outer_windows(W.frame("facade"), True, bz1, bxr, bx1, 1.0, 1.6, 1.0, step=2.0)
    l0, l1 = az1 + 1.6, az1 + 2.6                                                   # porte du labo
    W.box("facade", bxr, (az1 + l0) / 2, T, l0 - az1, 0.0, FH, "eco_render")
    W.box("facade", bxr, (l0 + l1) / 2, T, l1 - l0, 2.3, FH, "eco_render")
    _door(W, f, lot, "college", "porte_labo", False, bxr, l0, l1, "col_door", (1.0, 0.0))
    W.box("facade", bxr, (l1 + bz1) / 2, T, bz1 - l1, 0.0, 0.12, "eco_render")
    W.box("facade", bxr, (l1 + bz1) / 2, T, bz1 - l1, 2.85, FH, "eco_render")
    window_band(W, "facade", False, bxr, l1, bz1, 0.12, 2.85, max(1, round((bz1 - l1) / 1.2)), "eco_render", "eco_frame",
                T, pier=0.1)
    _obstacle(b, f, bxr, (az1 + l0) / 2, 0.4, l0 - az1)
    _obstacle(b, f, bxr, (l1 + bz1) / 2, 0.4, bz1 - l1)
    lab_c = (bxr + bx1) / 2
    for q in range(3):                                                             # paillasses blanches, plan inox
        lz = az1 + 2.6 + q * 2.4
        if lz > bz1 - 1.0:
            break
        f.rbox(lab_c + 0.4, lz, 0.0, (2.4, 0.8, 0.9), "eco_white", 0.02)
        f.rbox(lab_c + 0.4, lz, 0.9, (2.5, 0.85, 0.04), "eco_metal", 0.01)
        for s_ in (-0.7, 0.7):
            x_, z_ = f.at(lab_c + 0.4 + s_, lz + 0.05)
            b.cylinder((x_, z_, 0.94), 0.02, 0.3, "eco_frame", 6)                    # robinets
            x_, z_ = f.at(lab_c + 0.4 + s_, lz - 0.5)
            b.cylinder((x_, z_, 0.0), 0.17, 0.62, "col_door", 12)                   # tabourets
        _obstacle(b, f, lab_c + 0.4, lz, 2.5, 0.9)
    f.box(bx1 - 0.15, (az1 + bz1) / 2, 0.9, (0.04, 3.0, 1.2), "eco_white")          # tableau blanc
    f.box(bx1 - 0.18, (az1 + bz1) / 2, 0.88, (0.06, 3.0, 0.04), "eco_metal")
    # Colonnes blanches des coursives (aile A) et du préau de l'aile B (sous la terrasse).
    for k in range(int((bx0 - ax0) / 3.2) + 1):
        u = ax0 + 0.3 + k * (bx0 - ax0 - 0.6) / int((bx0 - ax0) / 3.2)
        f.cylinder(u, azg - 0.3, 0.0, 0.13, W.base, "eco_render", 16)
        fw.cylinder(u, azg - 0.3, W.base, 0.13, FH - W.base, "eco_render", 16)
        x_, z_ = f.at(u, azg - 0.3)
        b.obstacle(x_, z_, 0.35, 0.35)
    for k in range(int((bz1 - azg) / 3.2) + 1):
        v = azg + 0.3 + k * (bz1 - azg - 0.6) / max(1, int((bz1 - azg) / 3.2))
        f.cylinder(bx0 + 0.3, v, 0.0, 0.13, W.base, "eco_render", 16)
        fw.cylinder(bx0 + 0.3, v, W.base, 0.13, FH - W.base, "eco_render", 16)
        x_, z_ = f.at(bx0 + 0.3, v)
        b.obstacle(x_, z_, 0.35, 0.35)
    # ------------------------------------------------ étages (morceau « roof »)
    for lvl in range(1, levels):
        y = FH * lvl
        hy = y + slab
        # Dalles : corps de l'aile A, coursive, corps de l'aile B ; au 1er, la terrasse de l'aile B (dessus du labo).
        rf.box((ax0 + ax1) / 2, (az0 + azg) / 2, y, (ax1 - ax0 + 0.2, azg - az0 + 0.1, slab), "eco_render")
        if lvl == 1:
            rf.box((bx0 + bx1) / 2, (azg + bz1) / 2, y, (bx1 - bx0 + 0.1, bz1 - azg + 0.1, slab), "eco_render")
        else:
            rf.box((bxs + bx1) / 2, (azg + bz1) / 2, y, (bx1 - bxs, bz1 - azg, slab), "eco_render")
        # Murs extérieurs (pignons et dos) et cloisons.
        rf.box((ax0 + ax1) / 2, az0, hy, (ax1 - ax0, T, FH - slab), "eco_render")
        rf.box(ax0, (az0 + az1) / 2, hy, (T, rd, FH - slab), "eco_render")
        rf.box(bx1, (az0 + bz1) / 2, hy, (T, bz1 - az0, FH - slab), "eco_render")
        rf.box((bxs + bx1) / 2, bz1, hy, (bx1 - bxs, T, FH - slab), "eco_render")
        _clad(rf, az0 + 0.4, az0 + 1.6, ax0 - T / 2, hy, y + FH - 0.05, -1.0, False)     # bois sur le pignon
        _outer_windows(rf, False, ax0, az0 + 2.0, az1, hy + 0.7, 1.7, -1.0)               # fenêtres extérieures
        _outer_windows(rf, True, az0, ax0, ax1, hy + 0.7, 1.7, -1.0)
        _outer_windows(rf, False, bx1, az0, bz1, hy + 0.7, 1.7, 1.0)
        _outer_windows(rf, True, bz1, bxs, bx1, hy + 0.7, 1.7, 1.0, step=2.0)
        # Façade de l'aile A sur la coursive : modules baie vitrée + porte turquoise, lames de bois devant les trumeaux.
        n = max(1, int((bxs - ax0) / 3.4))
        step = (bxs - ax0) / n
        for k in range(n):
            s0, s1 = ax0 + k * step, ax0 + (k + 1) * step
            rf.box((s0 + s0 + 0.9) / 2, az1, hy, (0.9, T, FH - slab), "eco_render")
            _fins(rf, s0 + 0.05, s0 + 0.85, az1 + T / 2, hy, y + FH)
            rf.box(s1 - 0.6, az1 + 0.02, hy, (0.95, 0.06, 2.2), "col_door")             # porte de classe
            rf.box(s1 - 0.6, az1, hy + 2.2, (1.2, T, FH - slab - 2.2), "eco_render")
            _glazing(rf, s0 + 0.9, s1 - 1.2, az1, hy, y + FH - 0.35)
            rf.box((s0 + 0.9 + s1 - 1.2) / 2, az1, y + FH - 0.35, (s1 - s0 - 2.1, T, 0.35), "eco_render")
            for q in range(2):                                                     # tables vues au travers
                tu = s0 + 1.4 + q * 1.1
                rf.box(tu, (az0 + az1) / 2, hy + 0.7, (0.9, 0.6, 0.04), "eco_white")
                rf.box(tu, (az0 + az1) / 2, hy, (0.06, 0.06, 0.7), "eco_wood")
            rf.box((s0 + s1) / 2, (az0 + az1) / 2, y + FH - 0.05, (0.8, 0.8, 0.03), "lamp")
        # Façade de l'aile B (en retrait) sur la terrasse ou le vide.
        n = max(1, int((bz1 - azg) / 3.4))
        step = (bz1 - azg) / n
        for k in range(n):
            s0, s1 = azg + k * step, azg + (k + 1) * step
            rf.box(bxs, (s0 + s0 + 1.0) / 2, hy, (T, 1.0, FH - slab), "eco_render")
            _fins(rf, s0 + 0.05, s0 + 0.95, bxs - T / 2, hy, y + FH, -1.0, False)
            _glazing(rf, s0 + 1.0, s1, bxs, hy, y + FH - 0.35, along_x=False)
            rf.box(bxs, (s0 + 1.0 + s1) / 2, y + FH - 0.35, (T, s1 - s0 - 1.0, 0.35), "eco_render")
            rf.box((bxs + bx1) / 2 + 0.3, (s0 + s1) / 2, hy + 0.7, (1.2, 0.8, 0.04), "eco_white")
            rf.box((bxs + bx1) / 2, (s0 + s1) / 2, y + FH - 0.05, (0.8, 0.8, 0.03), "lamp")
        rf.box(bxs, (az1 + azg) / 2, hy, (T, azg - az1, FH - slab), "eco_render")
        # Garde-corps de verre et main courante : coursive de l'aile A, terrasse (au 1er) de l'aile B.
        rf.box((ax0 + bx0) / 2, azg - 0.04, hy, (bx0 - ax0, 0.03, 1.0), "glass")
        rf.box((ax0 + bx0) / 2, azg - 0.04, hy + 1.0, (bx0 - ax0, 0.06, 0.04), "eco_metal")
        rf.box(ax0 - 0.05, (az1 + azg) / 2, hy, (0.03, gal, 1.0), "glass")
        if lvl == 1:
            rf.box(bx0 + 0.04, (azg + bz1) / 2, hy, (0.03, bz1 - azg, 1.0), "glass")
            rf.box(bx0 + 0.04, (azg + bz1) / 2, hy + 1.0, (0.06, bz1 - azg, 0.04), "eco_metal")
            rf.box((bx0 + bxs) / 2, bz1 - 0.04, hy, (bxs - bx0, 0.03, 1.0), "glass")
            # Terrasse plantée : grande jardinière le long du garde-corps, graminées et fleurs.
            rf.box(bx0 + 0.45, (azg + bz1) / 2, hy, (0.6, bz1 - azg - 0.4, 0.45), "eco_white")
            rf.box(bx0 + 0.45, (azg + bz1) / 2, hy + 0.45, (0.52, bz1 - azg - 0.5, 0.02), "eco_soil")
            for q in range(int((bz1 - azg) / 0.8)):
                x_, z_ = f.at(bx0 + 0.45, azg + 0.5 + q * 0.8)
                if q % 2:
                    plantes.flower_bed(W.roof, to_blender(x_, z_, hy + 0.47), rng, 0.32)
                else:
                    plantes.tuft(W.roof, to_blender(x_, z_, hy + 0.47), rng, 0.4, "fleurs", 3)
        else:
            rf.box(bx0 + 0.04, (az1 + azg) / 2, hy, (0.03, gal, 1.0), "glass")
        for k in range(4):                                                         # pots sur la coursive
            u = ax0 + 1.2 + k * (bx0 - ax0 - 2.4) / 3
            rf.cylinder(u, azg - 0.45, hy, 0.25, 0.5, "eco_white", 14)
            x_, z_ = f.at(u, azg - 0.45)
            plantes.bush(W.roof, to_blender(x_, z_, hy + 0.5), rng, 0.3, ("haie", "haie_b"), 1.0)
        for k in range(int((bx0 - ax0) / 3.2) + 1):                                 # colonnes de l'étage
            u = ax0 + 0.3 + k * (bx0 - ax0 - 0.6) / int((bx0 - ax0) / 3.2)
            rf.cylinder(u, azg - 0.3, hy, 0.13, FH - slab, "eco_render", 16)
    # ------------------------------------------------ toits-terrasses végétalisés et solaires
    for (u0, u1, v0, v1) in ((ax0, ax1, az0, az1), (bxs, bx1, az1, bz1)):
        rf.box((u0 + u1) / 2, (v0 + v1) / 2, top, (u1 - u0 + 0.3, v1 - v0 + 0.3, 0.5), "eco_render")
        for (cu, cv, w, d) in (((u0 + u1) / 2, v0 - 0.05, u1 - u0 + 0.3, 0.2), ((u0 + u1) / 2, v1 + 0.05, u1 - u0 + 0.3, 0.2),
                               (u0 - 0.05, (v0 + v1) / 2, 0.2, v1 - v0 + 0.3), (u1 + 0.05, (v0 + v1) / 2, 0.2, v1 - v0 + 0.3)):
            rf.box(cu, cv, top + 0.5, (w, d, 0.3), "eco_render")                    # acrotère
    solar_u0 = (ax0 + ax1) / 2 - 4.5
    _green_roof(W, f, rng, ax0 + 0.2, ax1 - 0.2, az0 + 0.2, az1 - 0.2, top + 0.5,
                (solar_u0 - 0.3, solar_u0 + 9.5, az0, az0 + 2.4))
    _solar_row(W, f, solar_u0, az0 + 0.6, 8, top + 0.54)
    _green_roof(W, f, rng, bxs + 0.2, bx1 - 0.2, az1 + 0.2, bz1 - 0.2, top + 0.5,
                (bxs, bx1, az1 + 1.0, az1 + 1.0 + 4 * 1.15 + 0.3))
    _solar_row(W, f, az1 + 1.2, bxs + 0.8, 4, top + 0.54, along_x=False)
    lettrage.text(W.roof, rf, (ax0 + bx0) / 2, az1 + 0.16, top + 0.12, "COLLÈGE DE LILAS", 0.3, "eco_frame", 0.02)
    W.finish()
    # ------------------------------------------------ cour
    Yd = hd - azg
    gate_u, gate_w = (ax0 + bx0) / 2 + 2.0, 4.0
    ff.box((-hl + bx0) / 2, (azg + hd) / 2, 0.055, (bx0 + hl - 0.3, hd - azg + 0.1, 0.02), "eco_paving")
    ff.box((bx0 + hl) / 2, (bz1 + hd) / 2, 0.055, (hl - bx0 - 0.3, hd - bz1, 0.02), "eco_paving")
    uc = (-hl + bx0) / 2

    def lawn_rect(u0, u1, v0, v1):
        f.box((u0 + u1) / 2, (v0 + v1) / 2, 0.0, (u1 - u0, v1 - v0, 0.13), "eco_concrete")
        ff.box((u0 + u1) / 2, (v0 + v1) / 2, 0.075, (u1 - u0 - 0.16, v1 - v0 - 0.16, 0.06), "lawn")
        for _ in range(int((u1 - u0) * (v1 - v0) * 3)):
            x_, z_ = f.at(rng.uniform(u0 + 0.2, u1 - 0.2), rng.uniform(v0 + 0.2, v1 - 0.2))
            plantes.blades(b, to_blender(x_, z_, 0.135), rng)
    lawn_rect(uc - 1.5, uc + 3.0, azg + 0.3 * Yd, azg + 0.55 * Yd)
    lawn_rect(uc - 3.5, uc - 0.5, azg + 0.7 * Yd, hd - 1.4)
    if hl - 1.2 - (bx0 + 1.0) > 2.0 and hd - 1.4 - (bz1 + 1.5) > 1.5:
        lawn_rect(bx0 + 1.0, hl - 1.2, bz1 + 1.5, hd - 1.4)
    # Jardinières plantées avec leur banc de bois.
    for (u, v) in ((uc - 3.8, azg + 0.35 * Yd), (uc + 1.8, azg + 0.72 * Yd), (uc + 0.8, azg + 0.15 * Yd)):
        f.box(u, v, 0.0, (2.0, 1.1, 0.5), "eco_concrete")
        f.box(u, v, 0.5, (1.85, 0.95, 0.02), "eco_soil")
        x_, z_ = f.at(u, v)
        plantes.tree(b, to_blender(x_, z_, 0.51), rng, "jeune", 3.6)
        for q in range(4):
            px, pz = f.at(u - 0.7 + q * 0.47, v + (0.25 if q % 2 else -0.25))
            plantes.tuft(b, to_blender(px, pz, 0.51), rng, 0.38, "fleurs", 2)
        f.rbox(u, v + 0.85, 0.0, (1.8, 0.5, 0.42), "eco_concrete", 0.02)            # banc béton + assise bois
        f.rbox(u, v + 0.85, 0.42, (1.8, 0.48, 0.05), "eco_wood", 0.01)
        _obstacle(b, f, u, v + 0.3, 2.1, 1.9)
    # Abri à vélos au toit vert (près du portail, à gauche).
    su, sv0, sv1 = -hl + 1.4, hd - 1.2 - min(6.0, Yd - 4.0), hd - 1.2
    for (pu, pv) in ((su - 0.9, sv0), (su - 0.9, sv1), (su + 0.9, sv0), (su + 0.9, sv1)):
        f.box(pu, pv, 0.0, (0.1, 0.1, 2.3), "eco_rail")
    f.box(su, (sv0 + sv1) / 2, 2.3, (2.0, sv1 - sv0 + 0.3, 0.12), "eco_rail")
    f.box(su, (sv0 + sv1) / 2, 2.42, (1.9, sv1 - sv0 + 0.2, 0.05), "eco_green_roof")
    for q in range(int((sv1 - sv0) / 0.6)):
        x_, z_ = f.at(su + (0.4 if q % 2 else -0.4), sv0 + 0.3 + q * 0.6)
        plantes.tuft(b, to_blender(x_, z_, 2.47), rng, 0.3, "fleurs" if q % 3 == 0 else "herbe", 3)
    _bike_rack(b, f, su, sv0 + 0.5, max(2, int((sv1 - sv0 - 0.6) / 0.7)))
    # Massifs le long de la clôture, arbres.
    for k in range(int((L - 2.0) / 1.3) + 1):
        u = -hl + 1.0 + k * 1.3
        if abs(u - gate_u) < gate_w / 2 + 0.6 or u > hl - 1.0 or abs(u - su) < 1.4:
            continue
        x_, z_ = f.at(u, hd - 0.9)
        plantes.flower_bed(b, to_blender(x_, z_, 0.06), rng, 0.55)
    for (u, v) in ((-hl + 0.6, az0 + 0.5), (hl - 0.6, hd - 2.0)):
        x_, z_ = f.at(u, v)
        _young_tree(b, x_, z_, rng, 4.2)
    enclosure(b, f, lot, "college", hl, hd, gate_u, gate_w, "eco_render", "eco_white", "eco_rail", H0=0.6, H=1.4)
    b.finish(collection)


# ======================================================================== université
def universite(collection, lot, city):
    """Université (d'après la photo) : trois niveaux couleur terre cuite, ailettes verticales colorées."""
    b = PlaceBuilder("Universite")
    rng = rng_for(93)
    f, ff, L, Dp = _frame(b, lot, city)
    hl, hd = L / 2, Dp / 2
    GATES["universite"] = []
    FIXTURES["universite"] = []
    ground(b, lot["w"], lot["d"], "lawn")
    W = Walls(f, "universite", "Universite")
    FH, T, levels = 3.6, 0.3, 3
    x0, x1 = -hl + 1.0, hl - 1.0
    z0, z1 = -hd + 1.0, -hd + 1.0 + min(13.0, Dp * 0.45)
    ff.box(0.0, (z0 + z1) / 2, 0.05, (x1 - x0, z1 - z0, 0.03), "uni_floor")
    W.box("fond", 0.0, z0, x1 - x0, T, 0.0, FH, "uni_terra")
    _obstacle(b, f, 0.0, z0, x1 - x0, 0.4)
    for key, sx in (("gauche", x0), ("droite", x1)):
        W.box(key, sx, (z0 + z1) / 2, T, z1 - z0, 0.0, FH, "uni_terra")
        _obstacle(b, f, sx, (z0 + z1) / 2, 0.4, z1 - z0)
    # Façade du rez-de-chaussée : vitrée entre les piles, entrée au milieu (perron).
    d0, d1 = -1.4, 1.4
    fw = W.frame("facade")
    for u0, u1 in ((x0, d0), (d1, x1)):
        W.box("facade", (u0 + u1) / 2, z1, u1 - u0, T, 0.0, 0.6, "uni_terra_dark")
        W.box("facade", (u0 + u1) / 2, z1, u1 - u0, T, 2.8, FH, "uni_terra")
        n = max(1, int((u1 - u0) / 1.8))
        window_band(W, "facade", True, z1, u0, u1, 0.6, 2.8, n, "uni_terra", "uni_terra_dark", T, pier=0.3)
        _obstacle(b, f, (u0 + u1) / 2, z1, u1 - u0, 0.4)
    W.box("facade", 0.0, z1, d1 - d0, T, 2.8, FH, "uni_terra")
    # Porte d'entrée vitrée à deux battants coulissants (morceaux à part) : ils s'écartent quand on approche et se
    # referment derrière.
    dw = d1 - d0
    for s_, name in ((-1, "porte_gauche"), (1, "porte_droite")):
        leaf = MeshBuilder("Universite_" + name)
        lf = Frame(leaf, 0.0, 0.0, f.rot)
        cu = s_ * dw / 4
        lf.box(cu, z1 + 0.02, 0.02, (dw / 2 - 0.03, 0.05, 2.74), "uni_glass")
        for y in (0.02, 2.7):
            lf.box(cu, z1 + 0.02, y, (dw / 2, 0.08, 0.06), "uni_terra_dark")
        for e in (-1, 1):
            lf.box(cu + e * (dw / 4 - 0.03), z1 + 0.02, 0.02, (0.06, 0.08, 2.74), "uni_terra_dark")
        lf.box(cu - s_ * (dw / 4 - 0.12), z1 + 0.08, 0.9, (0.03, 0.03, 0.6), "desk_metal")   # poignée
        p0_, p1_ = f.at(0.0, 0.0), f.at(s_ * (dw / 2 - 0.05), 0.0)
        gx, gz = f.at(0.0, z1)
        GATES["universite"].append({"obj": leaf.finish(W.coll), "name": name,
                                    "slide": [round(p1_[0] - p0_[0], 3), 0.0, round(p1_[1] - p0_[1], 3)],
                                    "near": (gx + lot["w"] / 2, gz + lot["d"] / 2), "radius": 2.2})
    f.box(0.0, z1 + 0.9, 0.0, (5.0, 1.6, 0.15), "uni_terra_dark")                  # perron
    f.box(0.0, z1 + 1.8, 0.0, (5.4, 0.4, 0.08), "uni_terra_dark")
    # Dedans : hall d'accueil (banque), amphithéâtre à gradins (à gauche), salle de cours (à droite).
    hx0, hx1 = -3.5, 3.5
    # Cloisons du hall, chacune avec une porte (battant qui pivote vers la salle quand on approche, puis se referme).
    dz0, dz1 = z1 - 3.4, z1 - 1.2                                                  # ouverture : double porte (2,2 m)
    for side, sx in ((-1, hx0), (1, hx1)):
        W.box("facade", sx, (z0 + dz0) / 2, 0.2, dz0 - z0, 0.0, FH, "uni_floor")
        _obstacle(b, f, sx, (z0 + dz0) / 2, 0.3, dz0 - z0)
        W.box("facade", sx, (dz1 + z1) / 2, 0.2, z1 - dz1, 0.0, FH, "uni_floor")
        _obstacle(b, f, sx, (dz1 + z1) / 2, 0.3, z1 - dz1)
        W.box("facade", sx, (dz0 + dz1) / 2, 0.2, dz1 - dz0, 2.3, FH, "uni_floor")    # imposte
        ix, iz = f.at(sx + side, 0.0)[0] - f.at(sx, 0.0)[0], f.at(sx + side, 0.0)[1] - f.at(sx, 0.0)[1]   # vers la salle
        cx_, cz_ = f.at(sx, (dz0 + dz1) / 2)
        for e, (ha, hb) in enumerate(((dz0, (dz0 + dz1) / 2), (dz1, (dz0 + dz1) / 2))):  # deux battants, gonds aux bords
            leaf = MeshBuilder("Universite_porte_salle_%d_%d" % (side + 1, e))
            lf = Frame(leaf, 0.0, 0.0, f.rot)
            lf.box(sx, (ha + hb) / 2, 0.02, (0.05, abs(hb - ha) - 0.03, 2.26), "uni_purple")
            lf.box(sx + 0.03 * side, (ha + hb) / 2, 0.4, (0.01, abs(hb - ha) - 0.25, 1.5), "uni_terra_dark")
            lf.box(sx - 0.05 * side, hb + (0.12 if hb < ha else -0.12), 1.0, (0.04, 0.04, 0.22), "desk_metal")
            hx, hz = f.at(sx, ha)
            ux, uz = f.at(sx, hb)[0] - hx, f.at(sx, hb)[1] - hz
            best = max((1.45, -1.45), key=lambda t: (ux * math.cos(t) + uz * math.sin(t)) * ix +
                       (-ux * math.sin(t) + uz * math.cos(t)) * iz)
            GATES["universite"].append({"obj": leaf.finish(W.coll), "name": "porte_salle_%d_%d" % (side + 1, e),
                                        "hinge": (round(hx, 3), round(hz, 3)), "swing": round(best, 4),
                                        "near": (cx_ + lot["w"] / 2, cz_ + lot["d"] / 2), "radius": 1.8})
    f.box(0.0, z0 + 2.2, 0.0, (3.0, 0.8, 1.05), "uni_purple")                     # banque d'accueil
    f.box(0.0, z0 + 2.2, 1.05, (3.1, 0.85, 0.05), "uni_floor")
    x_, z_ = f.at(0.0, z0 + 2.0)
    kenney.place(b, "furniture-kit", "computerScreen", x_, z_, 1.1, f.rot + math.pi, scale=1.6)
    _obstacle(b, f, 0.0, z0 + 2.2, 3.2, 1.0)
    lettrage.text(b, f, 0.0, z0 + 0.2, 2.4, "ACCUEIL", 0.25, "uni_purple", 0.03)
    for s_ in (-1, 1):
        x_, z_ = f.at(s_ * 2.6, z1 - 1.0)
        kenney.place(b, "furniture-kit", "pottedPlant", x_, z_, 0.06, f.rot, height=1.4)
        b.obstacle(x_, z_, 0.6, 0.6)
    ax0, ax1 = x0 + 0.3, hx0 - 0.2                                                 # amphithéâtre
    k_ = min(1.33, (ax1 - ax0 - 1.0) / 3.66)                                       # grand tableau (modèle chalkboard)
    kenney.model(b, "chalkboard", *f.at((ax0 + ax1) / 2, z0 + 0.13), 0.9 - 0.06 * k_, f.rot, k_)
    f.rbox((ax0 + ax1) / 2, z0 + 1.0, 0.0, (2.0, 0.7, 0.95), "desk_wood", 0.02)       # pupitre du professeur
    f.rbox((ax0 + ax1) / 2, z0 + 1.0, 0.95, (2.1, 0.8, 0.04), "uni_floor", 0.012)
    kenney.model(b, "laptop", *f.at((ax0 + ax1) / 2 + 0.5, z0 + 1.0), 0.99, f.rot + math.pi)
    _obstacle(b, f, (ax0 + ax1) / 2, z0 + 1.0, 2.1, 0.8)
    gx0, gx1 = ax0 + 0.2, ax1 - 1.6                                               # gradins (allée côté hall)
    rows_z = []
    for r in range(5):                                                             # gradins et pupitres
        lv = z0 + 2.6 + r * 1.3
        if lv > z1 - 3.4:                                                          # le devant reste un passage
            break
        rows_z.append(lv)
        y = 0.15 + r * 0.25
        f.box((gx0 + gx1) / 2, lv + 0.3, 0.0, (gx1 - gx0, 1.3, y), "uni_floor")
        f.rbox((gx0 + gx1) / 2, lv, y + 0.7, (gx1 - gx0 - 0.2, 0.4, 0.04), "desk_wood", 0.012)   # tablette continue
        f.rbox((gx0 + gx1) / 2, lv - 0.17, y, (gx1 - gx0 - 0.2, 0.03, 0.7), "desk_wood", 0.008)  # voile (devant)
        n_ = int((gx1 - gx0 - 0.3) / 0.6)
        for q in range(n_):                                                        # fauteuils (vers le tableau)
            u = gx0 + 0.15 + (q + 0.5) * (gx1 - gx0 - 0.3) / n_
            kenney.model(b, "lecture_seat", *f.at(u, lv + 0.52), y, f.rot + math.pi)
    if rows_z:
        _obstacle(b, f, (gx0 + gx1) / 2, (rows_z[0] + rows_z[-1]) / 2 + 0.3, gx1 - gx0, rows_z[-1] - rows_z[0] + 1.3)
    classroom(b, f, hx1 + 0.3, z0 + 0.2, x1 - 0.3, z1 - 0.3, seed=21, title="DROIT")
    # ------------------------------------------------ étages : bandeaux profonds, ailettes colorées, toit (« roof »)
    rf = W.rf
    top = FH * levels
    rf.box(0.0, (z0 + z1) / 2, FH, (x1 - x0, z1 - z0, 0.3), "uni_terra")
    for lvl in range(1, levels):
        y = FH * lvl
        rf.box(0.0, z0, y, (x1 - x0, T, FH), "uni_terra")
        for sx in (x0, x1):
            rf.box(sx, (z0 + z1) / 2, y, (T, z1 - z0, FH), "uni_terra")
        rf.box(0.0, z1, y, (x1 - x0, T, 0.9), "uni_terra")                          # allège
        rf.box(0.0, z1, y + FH - 0.6, (x1 - x0, T, 0.6), "uni_terra")
        rf.box(0.0, z1 - 0.1, y + 0.9, (x1 - x0, 0.06, FH - 1.5), "uni_glass")      # vitrage en retrait
        rf.box(0.0, z1 + 0.45, y - 0.15, (x1 - x0 + 0.6, 0.9, 0.3), "uni_terra_dark")    # bandeau profond
    rf.box(0.0, z1 + 0.45, top - 0.15, (x1 - x0 + 0.6, 0.9, 0.3), "uni_terra_dark")
    n = int((x1 - x0) / 0.9)
    for k in range(n + 1):                                                         # ailettes verticales
        u = x0 + k * (x1 - x0) / n
        col = ("uni_yellow", "uni_terra", "uni_purple", "uni_terra")[k % 4]
        rf.box(u, z1 + 0.35, FH, (0.16, 0.7, top - FH), col)
    rf.box(0.0, (z0 + z1) / 2, top, (x1 - x0 + 0.6, z1 - z0 + 1.0, 0.4), "uni_terra_dark")
    lettrage.text(W.roof, rf, x1 - 5.0, z1 + 0.82, top + 0.45, "UNIVERSITÉ DE LILAS", 0.55, "banner_white", 0.06, 0.12)
    rf.box(x1 - 10.6, z1 + 0.8, top + 0.4, (0.7, 0.05, 0.7), "uni_purple")       # logo
    rf.box(x1 - 10.6, z1 + 0.83, top + 0.55, (0.4, 0.02, 0.4), "uni_yellow")
    W.finish()
    # ------------------------------------------------ devant : oriflammes, arbre, parking, lampadaire
    for k, lx in enumerate((x0 + 3.0, x0 + 9.0, x1 - 9.0, x1 - 3.0)):
        x_, z_ = f.at(lx, z1 + 1.4)
        b.cylinder((x_, z_, 0.0), 0.05, 7.5, "desk_metal", 6)
        b.box((x_, z_, 4.0), (0.05, 0.8, 3.2), "banner_purple" if k in (1, 2) else "banner_white", f.rot + math.pi / 2)   # blanc, bleu, bleu, blanc
        b.obstacle(x_, z_, 0.3, 0.3)
    from .arbres import add_tree
    x_, z_ = f.at(x0 + 6.0, z1 + 3.0)
    add_tree(b, x_, z_, 1.1, rng)
    b.obstacle(x_, z_, 1.0, 1.0)
    pz0, pz1 = z1 + 4.6, hd - 0.4                                                  # parking
    ff.box(0.0, (pz0 + pz1) / 2, 0.06, (L - 1.0, pz1 - pz0, 0.02), "asphalt_park")
    for k in range(int((L - 2.0) / 2.6) + 1):
        ff.box(-hl + 1.0 + k * 2.6, (pz0 + pz1) / 2, 0.083, (0.08, pz1 - pz0 - 0.4, 0.003), "park_line")
    ff.box(0.0, (z1 + 2.0 + pz0) / 2, 0.06, (L - 1.0, pz0 - z1 - 2.0, 0.02), "concrete")   # trottoir devant
    x_, z_ = f.at(x0 + 1.0, z1 + 3.5)
    b.cylinder((x_, z_, 0.0), 0.07, 5.5, "desk_metal", 6)
    b.box((x_, z_, 5.4), (1.0, 0.25, 0.12), "desk_metal", f.rot)
    b.obstacle(x_, z_, 0.3, 0.3)
    enclosure(b, f, lot, "universite", hl, hd, 0.0, 6.0, "uni_terra", "uni_terra_dark", "desk_metal")
    b.finish(collection)


PLACES = {}  # écoles retirées de la carte (1er décembre 2026) : la classe se passe hors écran
