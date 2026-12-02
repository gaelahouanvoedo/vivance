"""Aire de jeux (d'après la photo du joueur) : enclos arrondi à palissade de bois naturel, sol de gravillons clairs ;
paillage d'écorce tout autour, bacs plantés en bois et jeunes arbres ; dedans, une tour en bois avec toboggan, deux
maisonnettes aux toits bleus, un bateau en bois, des balançoires, un bac à sable, des poutres d'équilibre, des tables
de pique-nique et des bancs pour les parents. Les jeux sont des éléments fixes réservés aux enfants (build_catalog.xml
ages="child") ; les bancs sont pour tout le monde."""
import math

import plantes

from .common import PALETTE, rng_for, to_blender
from .lieux import PlaceBuilder
from .loisirs import FIXTURES, _fixture_rect, _frame, _obstacle, _use_rotation, fixture_mesh
from .vehicules import Frame

PALETTE.update({
    "mulch": "#5A3E2B", "mulch_light": "#6E4E36", "play_gravel": "#D9CDB8", "play_wood": "#C8A374",
    "play_wood_dark": "#9C7A52", "play_blue": "#4F8FC9", "play_red": "#D9584A", "play_sand": "#EBD9A6",
    "play_rope": "#E8DCC0", "play_leaf": "#6FA34E", "play_leaf_light": "#8BBE5E", "play_trunk": "#7A5A3E",
    "track_red": "#B5523E", "field_green": "#6DAE4F", "field_green_dark": "#61A046", "pavers": "#E4DCCD",
    "pavers_dark": "#CFC5B2", "roof_green": "#3E7D4A", "roof_green_dark": "#336B3E", "lamp_post": "#4A4A55",
})


def _picket_fence(b, f, pts, h=1.0, gap=0.14):
    """Palissade de lattes de bois le long de la ligne pts (repère f) : lattes, deux lisses, poteaux."""
    for (u0, v0), (u1, v1) in zip(pts, pts[1:]):
        seg = math.hypot(u1 - u0, v1 - v0)
        n = max(1, int(seg / gap))
        g0, g1 = f.at(u0, v0), f.at(u1, v1)
        rot = math.atan2(-(g1[1] - g0[1]), g1[0] - g0[0])                     # latte dans l'axe de la palissade
        for k in range(n):
            t = (k + 0.5) / n
            x, z = g0[0] + (g1[0] - g0[0]) * t, g0[1] + (g1[1] - g0[1]) * t
            b.box((x, z, 0.0), (0.07, 0.025, h - 0.04 * (k % 2)), "play_wood", rot)
        for y in (0.25, h - 0.25):
            b.segment_box(f.at(u0, v0), f.at(u1, v1), 0.04, 0.07, "play_wood_dark", y)
        x, z = f.at(u0, v0)
        b.box((x, z, 0.0), (0.1, 0.1, h + 0.08), "play_wood_dark")


def _gable(m, f, u, v, w, d, y0, rise, color):
    """Toit à deux pans (faces libres) : largeur w (le long de lu), profondeur d ; faîtage le long de lv, à y0 + rise."""
    def P(a_, b_, y):
        x, z = f.at(a_, b_)
        return (x, z, y)
    for s_ in (-1, 1):
        e0, e1 = P(u + s_ * w / 2, v - d / 2, y0), P(u + s_ * w / 2, v + d / 2, y0)
        r0, r1 = P(u, v - d / 2, y0 + rise), P(u, v + d / 2, y0 + rise)
        quad = [e0, e1, r1, r0] if s_ > 0 else [e1, e0, r0, r1]
        m.face3d(quad, color)
        m.face3d(list(reversed(quad)), color)


def _young_tree(b, x, z, rng, h=3.2):
    plantes.tree(b, to_blender(x, z), rng, "jeune", h)



def aire_de_jeux(collection, lot, city):
    b = PlaceBuilder("Aire_Jeux")
    rng = rng_for(91)
    FIXTURES["aire-de-jeux"] = []
    out = FIXTURES["aire-de-jeux"]
    f, ff, L, Dp = _frame(b, lot, city)
    hl, hd = L / 2, Dp / 2
    ff.box(0.0, 0.0, 0.03, (L, Dp, 0.02), "mulch")                                 # paillage d'écorce
    for k in range(60):                                                          # copeaux plus clairs
        u, v = rng.uniform(-hl + 0.3, hl - 0.3), rng.uniform(-hd + 0.3, hd - 0.3)
        ff.box(u, v, 0.051, (0.25, 0.08, 0.004), "mulch_light", rng.uniform(0, math.pi))
    # Enclos arrondi (ovale), entrée face à la rue ; sol de gravillons clairs.
    a, c, cz = hl - 1.3, hd - 1.5, -0.4
    gate = 0.9 / a                                                               # entrée de 1,8 m (angle sur l ovale)
    n = 64
    ring = [(a * math.cos(t), cz + c * math.sin(t)) for t in [k * math.tau / n for k in range(n + 1)]]
    floor = [(a * math.cos(t), cz + c * math.sin(t)) for t in [k * math.tau / n for k in range(n)]]
    b.flat.polygon([f.at(u, v) for u, v in floor], 0.06, "play_gravel")
    entry = math.pi / 2                                                          # +lz : côté rue
    arc = []
    for k in range(n + 1):
        t = entry + gate + k * (math.tau - 2 * gate) / n
        arc.append((a * math.cos(t), cz + c * math.sin(t)))
    _picket_fence(b, f, arc)
    for (u0, v0), (u1, v1) in zip(arc, arc[1:]):                                 # la palissade bloque le passage
        _obstacle(b, f, (u0 + u1) / 2, (v0 + v1) / 2, 0.4, 0.4)
    for s_ in (-1, 1):                                                           # poteaux de l'entrée, arche
        t = entry + s_ * gate
        x, z = f.at(a * math.cos(t), cz + c * math.sin(t))
        b.box((x, z, 0.0), (0.16, 0.16, 2.2), "play_wood_dark")
    p0, p1 = (a * math.cos(entry + gate), cz + c * math.sin(entry + gate)), (a * math.cos(entry - gate), cz + c * math.sin(entry - gate))
    b.segment_box(f.at(*p0), f.at(*p1), 0.12, 0.18, "play_wood_dark", 2.05)

    # ---------------------------------------------------- tour et toboggan (fond, au milieu)
    m, fm = fixture_mesh("Jeux_Tour", f)
    tu, tv, th = -0.8, cz - c + 2.6, 1.25
    for du in (-0.65, 0.65):
        for dv in (-0.65, 0.65):
            fm.box(tu + du, tv + dv, 0.0, (0.12, 0.12, th + 1.3), "play_wood")
    fm.box(tu, tv, th, (1.5, 1.5, 0.08), "play_wood_dark")                        # plateforme
    for s_ in (-1, 1):                                                           # garde-corps
        fm.box(tu + s_ * 0.7, tv, th + 0.08, (0.05, 1.4, 0.6), "play_wood")
    fm.box(tu, tv - 0.7, th + 0.08, (1.4, 0.05, 0.6), "play_wood")
    _gable(m, f, tu, tv, 1.9, 1.9, th + 1.25, 0.6, "play_blue")                 # toit bleu à deux pans
    for k in range(5):                                                           # échelle (devant)
        fm.box(tu, tv + 0.75, 0.2 + k * 0.25, (0.6, 0.05, 0.05), "play_wood_dark")
    for s_ in (-1, 1):
        fm.box(tu + s_ * 0.3, tv + 0.78, 0.0, (0.06, 0.06, th + 0.1), "play_wood")
    sl0, sl1 = tu + 0.75, tu + 3.0                                               # toboggan (vers +lx)

    def P3(u, v, y):
        x, z = f.at(u, v)
        return (x, z, y)
    lip = 0.35                                                                    # replat de sortie

    def slide_y(u):
        if u >= sl1 - lip:
            return 0.28
        t = (u - sl0) / (sl1 - lip - sl0)
        return th + (0.28 - th) * (3 * t * t - 2 * t * t * t)                     # pente douce en S
    us = [sl0 + (sl1 - sl0) * k / 12 for k in range(13)]
    for u0, u1 in zip(us, us[1:]):
        y0, y1 = slide_y(u0), slide_y(u1)
        quad = [P3(u0, tv - 0.25, y0), P3(u1, tv - 0.25, y1), P3(u1, tv + 0.25, y1), P3(u0, tv + 0.25, y0)]
        m.face3d(quad, "play_red")
        m.face3d(list(reversed(quad)), "play_red")
        for s_ in (-1, 1):                                                        # rebords
            side = [P3(u0, tv + s_ * 0.27, y0 - 0.02), P3(u1, tv + s_ * 0.27, y1 - 0.02),
                    P3(u1, tv + s_ * 0.27, y1 + 0.16), P3(u0, tv + s_ * 0.27, y0 + 0.16)]
            m.face3d(side, "play_red")
            m.face3d(list(reversed(side)), "play_red")
    for du in (1.4, 2.2):                                                         # pieds
        fm.box(tu + du, tv, 0.0, (0.08, 0.08, slide_y(tu + du) - 0.02), "play_wood")
    out.append({"id": "slide_tower", "rotation": _use_rotation(f, 0.0, 1.0), "mesh": m,
                **_fixture_rect(f, tu - 0.8, tv - 0.8, sl1, tv + 0.8)})

    # ---------------------------------------------------- deux maisonnettes aux toits bleus (fond, à gauche)
    for k, (hu, hv) in enumerate(((-4.6, 1.0), (-4.6, 3.0))):
        m, fm = fixture_mesh("Jeux_Maison_%d" % k, f)
        fm.box(hu, hv, 0.0, (1.2, 1.1, 1.15), "play_wood")
        fm.box(hu + 0.61, hv, 0.25, (0.02, 0.5, 0.75), "play_wood_dark")           # porte
        fm.box(hu, hv + 0.56, 0.55, (0.45, 0.02, 0.35), "glass_light")             # fenêtre
        _gable(m, f, hu, hv, 1.5, 1.4, 1.15, 0.55, "play_blue")
        out.append({"id": "playhouse", "rotation": _use_rotation(f, 1.0, 0.0), "mesh": m,
                    **_fixture_rect(f, hu - 0.6, hv - 0.55, hu + 0.6, hv + 0.55)})

    # ---------------------------------------------------- bateau en bois (à droite)
    m, fm = fixture_mesh("Jeux_Bateau", f)
    bu, bv = a - 2.4, -0.8
    half_len, beam = 1.7, 0.75

    def hull(v, y):
        """Demi-largeur de la coque à la position v (le long du bateau) : proue pointue vers -lv, poupe carrée."""
        t = (v - (bv - half_len)) / (2 * half_len)
        w = beam * min(1.0, t / 0.35) ** 0.6 if t < 0.35 else beam
        return w * (0.75 + 0.25 * y / 0.75)                                      # plus large en haut

    def P4(u, v, y):
        x, z = f.at(u, v)
        return (x, z, y)
    vs = [bv - half_len + 2 * half_len * k / 10 for k in range(11)]
    for k, (v0, v1) in enumerate(zip(vs, vs[1:])):
        for s_ in (-1, 1):                                                        # flancs en deux bordages
            for (ya, yb, col) in ((0.05, 0.4, "play_wood_dark"), (0.4, 0.75, "play_wood")):
                q = [P4(bu + s_ * hull(v0, ya), v0, ya), P4(bu + s_ * hull(v1, ya), v1, ya),
                     P4(bu + s_ * hull(v1, yb), v1, yb), P4(bu + s_ * hull(v0, yb), v0, yb)]
                m.face3d(q, col)
                m.face3d(list(reversed(q)), col)
        deck = [P4(bu - hull(v0, 0.6), v0, 0.6), P4(bu + hull(v0, 0.6), v0, 0.6),
                P4(bu + hull(v1, 0.6), v1, 0.6), P4(bu - hull(v1, 0.6), v1, 0.6)]
        m.face3d(deck, "play_wood")
        m.face3d(list(reversed(deck)), "play_wood")
    stern = [P4(bu - hull(vs[-1], 0.05), vs[-1], 0.05), P4(bu + hull(vs[-1], 0.05), vs[-1], 0.05),
             P4(bu + hull(vs[-1], 0.75), vs[-1], 0.75), P4(bu - hull(vs[-1], 0.75), vs[-1], 0.75)]
    m.face3d(stern, "play_wood_dark")
    m.face3d(list(reversed(stern)), "play_wood_dark")
    fm.box(bu, bv - 0.2, 0.6, (0.09, 0.09, 1.9), "play_wood_dark")                # mât
    sail = [P4(bu, bv - 0.15, 1.0), P4(bu, bv + 0.9, 1.0), P4(bu, bv - 0.15, 2.35)]
    m.face3d(sail, "play_rope")
    m.face3d(list(reversed(sail)), "play_rope")
    fm.box(bu, bv + 0.95, 0.6, (0.9, 0.6, 0.55), "play_wood")                     # cabine
    fm.box(bu, bv + 0.95, 1.15, (1.0, 0.7, 0.05), "play_blue")
    fm.box(bu, bv - half_len - 0.25, 0.55, (0.06, 0.5, 0.06), "play_wood_dark")   # beaupré
    out.append({"id": "play_boat", "rotation": _use_rotation(f, -1.0, 0.0), "mesh": m,
                **_fixture_rect(f, bu - 0.8, bv - half_len, bu + 0.8, bv + half_len)})

    # ---------------------------------------------------- balançoires (à gauche, devant)
    m, fm = fixture_mesh("Jeux_Balancoires", f)
    su, sv = -a + 3.2, cz - 2.2
    for s_ in (-1, 1):                                                           # portiques en A
        for dv in (-0.45, 0.45):
            fm.box(su + s_ * 1.1, sv + dv * 0.5, 0.0, (0.1, 0.1, 2.2), "play_wood_dark")
    fm.box(su, sv, 2.2, (2.4, 0.14, 0.14), "play_wood_dark")                     # traverse
    # Sièges et cordes : dessinés par le jeu (ils se balancent avec l'enfant, LiveMode::props).
    out.append({"id": "swing_set", "rotation": _use_rotation(f, 0.0, 1.0), "mesh": m,
                **_fixture_rect(f, su - 1.0, sv - 0.5, su + 1.0, sv + 0.5)})

    # ---------------------------------------------------- bac à sable (au milieu, devant)
    m, fm = fixture_mesh("Jeux_Bac", f)
    bu2, bv2 = 1.0, cz + 1.6
    fm.box(bu2, bv2, 0.0, (1.9, 1.9, 0.25), "play_wood")
    fm.box(bu2, bv2, 0.25, (1.7, 1.7, 0.01), "play_sand")
    x, z = f.at(bu2 + 0.4, bv2 - 0.3)
    m.cylinder((x, z, 0.26), 0.08, 0.12, "play_red", 10, top_radius=0.1)           # seau
    x, z = f.at(bu2 - 0.3, bv2 + 0.2)
    m.blob((x, z, 0.27), 0.18, "play_sand", (1.0, 1.0, 0.45))                     # pâté
    out.append({"id": "sandbox", "rotation": _use_rotation(f, 0.0, 1.0), "mesh": m,
                **_fixture_rect(f, bu2 - 1.0, bv2 - 1.0, bu2 + 1.0, bv2 + 1.0)})

    # ---------------------------------------------------- poutres d'équilibre, tables de pique-nique, bancs
    for k in range(3):
        x0_, z0_ = f.at(-0.6 + k * 0.9, cz + c - 2.0 + (k % 2) * 0.35)
        b.box((x0_, z0_, 0.0), (0.9, 0.14, 0.2), "play_wood", f.rot + 0.3 * (k - 1))
    for (pu, pv) in ((3.8, 2.4), (4.4, -3.4)):                                  # dans l enclos, loin de la palissade
        b.box((*f.at(pu, pv), 0.72), (1.6, 0.75, 0.05), "play_wood", f.rot)
        for s_ in (-1, 1):
            b.box((*f.at(pu, pv + s_ * 0.6), 0.42), (1.6, 0.28, 0.04), "play_wood", f.rot)
            for du in (-0.6, 0.6):
                b.box((*f.at(pu + du, pv + s_ * 0.3), 0.0), (0.07, 0.07, 0.72), "play_wood_dark", f.rot)
        _obstacle(b, f, pu, pv, 1.7, 1.6)
    for k, (bu3, bv3) in enumerate(((-1.6, cz + c - 0.9), (1.6, cz + c - 0.9))):  # bancs des parents (on s'y assoit)
        m, fm = fixture_mesh("Jeux_Banc_%d" % k, f)
        fm.box(bu3, bv3, 0.42, (1.5, 0.4, 0.05), "play_wood")
        fm.box(bu3, bv3 + 0.2, 0.47, (1.5, 0.05, 0.45), "play_wood")
        for du in (-0.65, 0.65):
            fm.box(bu3 + du, bv3, 0.0, (0.07, 0.35, 0.42), "play_wood_dark")
        out.append({"id": "park_bench", "rotation": _use_rotation(f, 0.0, -1.0), "mesh": m,
                    **_fixture_rect(f, bu3 - 1.0, bv3 - 0.3, bu3 + 1.0, bv3 + 0.3)})

    # ---------------------------------------------------- dehors : bacs plantés en bois et jeunes arbres
    for (u, v) in ((-hl + 1.0, -hd + 1.2), (hl - 1.0, -hd + 1.2), (-hl + 0.9, hd - 1.0), (hl - 0.9, hd - 1.0)):
        b.box((*f.at(u, v), 0.0), (1.4, 1.0, 0.3), "play_wood", f.rot)
        b.box((*f.at(u, v), 0.3), (1.25, 0.85, 0.01), "mulch_light", f.rot)
        _young_tree(b, *f.at(u, v), rng)
        _obstacle(b, f, u, v, 1.4, 1.0)
    for (u, v) in ((-hl + 0.5, 0.0), (hl - 0.5, -hd + 4.0), (hl - 0.5, 2.5)):
        _young_tree(b, *f.at(u, v), rng, 3.8)
        _obstacle(b, f, u, v, 0.4, 0.4)
    b.finish(collection)


def _globe_lamp(b, x, z):
    """Lampadaire à trois globes blancs (comme sur la photo)."""
    b.cylinder((x, z, 0.0), 0.12, 0.3, "lamp_post", 8)
    b.cylinder((x, z, 0.3), 0.05, 3.0, "lamp_post", 8)
    for k in range(3):
        a = k * math.tau / 3
        b.segment_box((x, z), (x + 0.35 * math.cos(a), z + 0.35 * math.sin(a)), 0.04, 0.04, "lamp_post", 2.9)
        b.blob((x + 0.38 * math.cos(a), z + 0.38 * math.sin(a), 3.05), 0.17, "lamp")
    b.blob((x, z, 3.4), 0.19, "lamp")


def centre_aere(collection, lot, city):
    """Centre aéré (d'après la photo du joueur) : campus de verdure ; au milieu une piscine à couloirs devant un long
    bâtiment blanc à auvent en arc (vestiaires) ; un kiosque octogonal au toit vert sur une place pavée, bancs dedans,
    lampadaires à globes ; un petit terrain de foot entouré d'une piste rouge (on y joue au ballon) ; haies, palmiers,
    allées. Entrée côté rue."""
    from .arbres import add_palm
    from .loisirs import _coping, _lane_rope
    b = PlaceBuilder("Centre_Aere")
    rng = rng_for(92)
    FIXTURES["centre-aere"] = []
    out = FIXTURES["centre-aere"]
    f, ff, L, Dp = _frame(b, lot, city)
    hl, hd = L / 2, Dp / 2
    ff.box(0.0, 0.0, 0.03, (L, Dp, 0.02), "lawn")
    # Allée principale le long de la rue, place pavée.
    ff.box(0.0, hd - 1.4, 0.05, (L - 1.0, 1.6, 0.01), "path")
    # ---------------------------------------------------- terrain de foot et piste rouge (à gauche)
    fx0, fx1 = -hl + 0.8, -hl + 10.0
    fz0, fz1 = -hd + 0.8, hd - 2.6
    ff.box((fx0 + fx1) / 2, (fz0 + fz1) / 2, 0.055, (fx1 - fx0, fz1 - fz0, 0.01), "track_red")
    gx0, gx1, gz0, gz1 = fx0 + 1.2, fx1 - 1.2, fz0 + 1.1, fz1 - 1.1
    ff.box((gx0 + gx1) / 2, (gz0 + gz1) / 2, 0.062, (gx1 - gx0, gz1 - gz0, 0.01), "field_green")
    for k in range(int((gx1 - gx0) / 1.0)):                                     # bandes de tonte
        if k % 2:
            ff.box(gx0 + 0.5 + k * 1.0, (gz0 + gz1) / 2, 0.068, (1.0, gz1 - gz0, 0.004), "field_green_dark")
    for (u0, v0, u1, v1) in ((gx0, gz0, gx1, gz0), (gx0, gz1, gx1, gz1), (gx0, gz0, gx0, gz1), (gx1, gz0, gx1, gz1),
                             ((gx0 + gx1) / 2, gz0, (gx0 + gx1) / 2, gz1)):
        b.flat.segment_box(f.at(u0, v0), f.at(u1, v1), 0.06, 0.006, "lane_white", 0.072)
    for q in range(3):                                                           # couloirs de la piste
        k = 0.35 + q * 0.35
        for (u0, v0, u1, v1) in ((fx0 + k, fz0 + k, fx1 - k, fz0 + k), (fx0 + k, fz1 - k, fx1 - k, fz1 - k),
                                 (fx0 + k, fz0 + k, fx0 + k, fz1 - k), (fx1 - k, fz0 + k, fx1 - k, fz1 - k)):
            b.flat.segment_box(f.at(u0, v0), f.at(u1, v1), 0.04, 0.006, "lane_white", 0.066)
    for u in (gx0, gx1):                                                         # buts d'enfants
        for dv in (-0.9, 0.9):
            x, z = f.at(u, (gz0 + gz1) / 2 + dv)
            b.cylinder((x, z, 0.0), 0.04, 1.2, "lane_white", 8)
        b.segment_box(f.at(u, (gz0 + gz1) / 2 - 0.9), f.at(u, (gz0 + gz1) / 2 + 0.9), 0.06, 0.06, "lane_white", 1.18)
    m, fm = fixture_mesh("Centre_Terrain", f)                                   # le terrain : on y joue au ballon
    vc = (gz0 + gz1) / 2
    x, z = f.at(gx1 - 3.0, vc)
    fm.box(gx1 - 3.0, vc, 0.07, (0.22, 0.22, 0.005), "lane_white")             # point de penalty
    # Penalty (le moteur le mène) : le ballon sur le point, la marque du tireur (élan de 2,3 m), le gardien sur sa ligne.
    from .loisirs import AMBIENT
    p0, pf = f.at(0.0, 0.0), f.at(1.0, 0.0)
    to_goal = math.atan2(pf[0] - p0[0], pf[1] - p0[1])
    spots = AMBIENT.setdefault("spots", {}).setdefault("centre-aere", {})
    spots["penalty_ball"] = {"x": round(x, 3), "z": round(z, 3)}
    xs, zs = f.at(gx1 - 5.3, vc)
    spots["penalty_shooter"] = {"x": round(xs, 3), "z": round(zs, 3), "yaw": round(to_goal, 4)}
    xk, zk = f.at(gx1 - 0.35, vc)
    spots["keeper"] = {"x": round(xk, 3), "z": round(zk, 3), "yaw": round(to_goal + math.pi, 4)}
    out.append({"id": "sport_field", "rotation": _use_rotation(f, 0.0, 1.0), "mesh": m,
                **_fixture_rect(f, gx0, gz0, gx1, gz1)})
    # ---------------------------------------------------- piscine et bâtiment blanc à auvent en arc (au milieu)
    px0, px1, pz0, pz1 = -hl + 11.6, -hl + 19.6, -hd + 4.0, -hd + 8.2
    ff.box((px0 + px1) / 2, (pz0 + pz1) / 2, 0.05, (px1 - px0 + 3.0, pz1 - pz0 + 3.6, 0.01), "pool_edge")  # plage
    mp, fp = fixture_mesh("Centre_Bassin", f)
    fp.box((px0 + px1) / 2, (pz0 + pz1) / 2, 0.07, (px1 - px0, pz1 - pz0, 0.008), "pool_deep")
    fp.box((px0 + px1) / 2, (pz0 + pz1) / 2, 0.072, (px1 - px0 - 0.2, pz1 - pz0 - 0.2, 0.008), "pool_water")
    for k in range(1, 4):
        _lane_rope(ff, b, f, px0, px1, pz0 + k * (pz1 - pz0) / 4, 0.1)
    _coping(fp, fp, px0, pz0, px1, pz1)
    out.append({"id": "pool", "mesh": mp, **_fixture_rect(f, px0, pz0, px1, pz1)})
    bz = -hd + 1.0                                                               # le long bâtiment (fond)
    f.box((px0 + px1) / 2, bz, 0.0, (px1 - px0 + 2.0, 1.4, 2.6), "white")
    for k in range(5):                                                           # portes des vestiaires
        f.box(px0 + 0.2 + k * (px1 - px0 + 1.6) / 5, bz + 0.71, 0.0, (0.8, 0.03, 2.1), "glass_dark")
    f.box((px0 + px1) / 2, bz, 2.6, (px1 - px0 + 2.3, 1.7, 0.18), "white")
    for k in range(9):                                                           # auvent en arc (demi-voûte)
        a0, a1 = k * math.pi / 9, (k + 1) * math.pi / 9
        r = 1.3
        y0, y1 = 2.6 + r * math.sin(a0) * 0.5, 2.6 + r * math.sin(a1) * 0.5
        v0, v1 = bz + 0.7 + r * (1 - math.cos(a0)) * 0.5, bz + 0.7 + r * (1 - math.cos(a1)) * 0.5
        quad = []
        for (u_, v_, y_) in ((px0 - 1.0, v0, y0), (px1 + 1.0, v0, y0), (px1 + 1.0, v1, y1), (px0 - 1.0, v1, y1)):
            x_, z_ = f.at(u_, v_)
            quad.append((x_, z_, y_))
        b.face3d(quad, "white")
        b.face3d(list(reversed(quad)), "white")
    for k in range(6):                                                           # poteaux de l'auvent
        x, z = f.at(px0 - 0.8 + k * (px1 - px0 + 1.6) / 5, bz + 2.0)
        b.cylinder((x, z, 0.0), 0.07, 2.6, "white", 10)
    _obstacle(b, f, (px0 + px1) / 2, bz, px1 - px0 + 2.0, 1.4)
    for k in range(4):                                                           # transats
        u = px0 + 0.8 + k * 2.0
        x, z = f.at(u, pz1 + 1.3)
        from . import kenney
        kenney.model(b, "sun_lounger", x, z, 0.0, f.rot, recolor=("lane_yellow", "play_blue", "lane_red", "lane_green")[k])
        _obstacle(b, f, u, pz1 + 1.3, 0.6, 1.7)
    # ---------------------------------------------------- kiosque octogonal au toit vert (à droite, devant)
    kx, kz, kr = hl - 4.2, -0.6, 2.4
    ff.box(kx, kz, 0.055, (2 * kr + 2.4, 2 * kr + 2.4, 0.01), "pavers")
    for k in range(8):
        a = k * math.tau / 8 + math.pi / 8
        x, z = f.at(kx + kr * math.cos(a), kz + kr * math.sin(a))
        b.cylinder((x, z, 0.0), 0.1, 2.5, "white", 10)
    b.cylinder((*f.at(kx, kz), 0.0), kr + 0.2, 0.2, "pavers_dark", 8)          # socle
    for k in range(8):                                                           # toit vert à huit pans
        a0, a1 = k * math.tau / 8 + math.pi / 8, (k + 1) * math.tau / 8 + math.pi / 8
        p0 = (*f.at(kx + (kr + 0.4) * math.cos(a0), kz + (kr + 0.4) * math.sin(a0)), 2.5)
        p1 = (*f.at(kx + (kr + 0.4) * math.cos(a1), kz + (kr + 0.4) * math.sin(a1)), 2.5)
        top = (*f.at(kx, kz), 4.3)
        up = [(p[0], p[1], p[2] + 0.05) for p in (top, p1, p0)]
        b.face3d(up, "roof_green" if k % 2 else "roof_green_dark")                 # dessus vert (au-dessus)
        b.face3d(list(reversed(up)), "roof_green_dark")
        b.face3d([p0, p1, top], "white")                                          # dessous blanc
        b.face3d([top, p1, p0], "white")
        b.cylinder((*p0[:2], 2.42), 0.09, 0.12, "white", 8)                       # nervures : rive blanche
    b.blob((*f.at(kx, kz), 4.35), 0.14, "white")
    for k, a in enumerate((0.0, math.pi)):                                       # bancs dans le kiosque
        bu3, bv3 = kx + 1.2 * math.cos(a), kz
        m, fm = fixture_mesh("Centre_Banc_%d" % k, f)
        fm.box(bu3, bv3, 0.42, (0.4, 1.4, 0.05), "play_wood")
        for dv in (-0.55, 0.55):
            fm.box(bu3, bv3 + dv, 0.0, (0.35, 0.07, 0.42), "play_wood_dark")
        out.append({"id": "park_bench", "rotation": _use_rotation(f, -math.cos(a), 0.0), "mesh": m,
                    **_fixture_rect(f, bu3 - 0.3, bv3 - 1.0, bu3 + 0.3, bv3 + 1.0)})
    for k in range(4):                                                           # haies autour de la place
        a = k * math.tau / 4 + math.pi / 4
        x, z = f.at(kx + (kr + 1.6) * math.cos(a), kz + (kr + 1.6) * math.sin(a))
        b.box((x, z, 0.0), (1.6, 0.6, 0.7), "hedge", f.rot + a)
        b.obstacle(x, z, 0.8, 0.8)
    # ---------------------------------------------------- lampadaires, palmiers, haies du bord
    for (u, v) in ((px0 - 1.4, hd - 2.6), (px1 + 1.2, hd - 2.6), (kx - 3.4, kz + 3.0), (kx + 3.0, hd - 2.6)):
        _globe_lamp(b, *f.at(u, v))
        _obstacle(b, f, u, v, 0.4, 0.4)
    for (u, v) in ((-hl + 10.8, -hd + 0.9), (hl - 0.9, -hd + 0.9), (hl - 0.9, hd - 3.0), (px1 + 2.4, -hd + 3.6)):
        add_palm(b, *f.at(u, v), 0.5, rng)
        _obstacle(b, f, u, v, 0.6, 0.6)
    for (u0, u1) in ((-hl + 0.3, -1.0), (1.0, hl - 0.3)):                        # haie basse côté rue, entrée au milieu
        f.box((u0 + u1) / 2, hd - 0.3, 0.0, (u1 - u0, 0.5, 0.8), "hedge")
        _obstacle(b, f, (u0 + u1) / 2, hd - 0.3, u1 - u0, 0.5)
    b.finish(collection)


PLACES = {}  # aire de jeux retirée de la ville (1er décembre 2026) ; centre aéré : terrain nu à vendre
