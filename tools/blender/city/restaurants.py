"""Restaurants de Lilas-sur-Mer : le Restaurant de la Plage, « Le Jardin », « La Terrasse » (et le bar « Le Corail »).
Bâtiment d'après le plan (batiments.building) + terrasse et décor propres à chacun. Repère local de la parcelle."""
import math

from .batiments import bistro_table, building, facing, menu_board, planter, street_side, string_lights, zone
from .common import PALETTE, rng_for
from .lieux import PlaceBuilder, ground
from .loisirs import dining_set, order_counter
from .mobilier import col
from .vehicules import Frame

PALETTE.update({"resto_brick": "#8E3E2E", "resto_white": "#F4F1EA", "resto_post": "#B9834F", "resto_ceiling": "#C99A68",
                "resto_floor": "#E8DFD0", "roof_tile": "#B65E46", "roof_tile_dark": "#A3503C", "rattan": "#D8B27A",
                "rattan_dark": "#B98E58", "cushion_white": "#F6F3EC", "resto_gable": "#5A3A28"})
PALETTE.update({"deck": "#D9B48A", "deck_dark": "#C9A27A", "terracotta": "#E0A88A", "pergola": "#F3EEE6",
                "vine": "#7DB862", "carpet_lavender": "#B9A0D6", "rail": "#F8F6F2", "cushion_coral": "#F4A58C"})


def parasol(b, x, z, color):
    """Parasol planté au milieu d'une table de terrasse."""
    b.cylinder((x, z, 0.76), 0.03, 1.7, "white", 6)
    b.cylinder((x, z, 2.3), 1.35, 0.4, color, 10, top_radius=0.1)


def terrace_dining(b, lot, lot_id, center, half, front, accent, parasols):
    """Manger au restaurant : tables à manger et chaises du catalogue dans les bandes libres autour du bâtiment
    (quatre chaises si la bande le permet, sinon deux côté extérieur, une allée le long du bord), et le comptoir de
    commande au bout de la plus large, tourné vers les tables. Devant la porte, on laisse passer."""
    sides = [(0.0, 1.0), (0.0, -1.0), (1.0, 0.0), (-1.0, 0.0)]
    zones = [(sd, *zone(sd, center, half, lot, margin=0.0)) for sd in sides]
    usable = [z for z in zones if z[3] >= 3.0]
    if not usable:
        return
    best = max(usable, key=lambda z: (z[3], z[2]))
    k = 0
    for sd, zc, length, depth in usable:
        zf = Frame(b, zc[0], zc[1], facing(sd))
        two = depth >= 4.0
        lv = 0.0 if two else -depth / 2 + 1.0                                    # une rangée : la table près du mur
        # Seulement le long de la façade : les coins restent libres (les allées des bandes s'y rejoignent).
        along = half[0] if sd[0] == 0.0 else half[1]
        end = along - (3.6 if sd == best[0] else 1.3)                             # place du comptoir au bout
        for lu in _row(-along + 1.3, end, 3.2):
            if sd == front and abs(lu) < 2.2:
                continue                                                           # devant la porte
            x, z = dining_set(zf, lot, lot_id, lu, lv, sides=(-1, 1) if two else (1,))
            if parasols:
                parasol(b, x, z, parasols[k % len(parasols)])
            k += 1
        if sd == best[0]:                                                          # comptoir, face aux tables
            ex, ez = zf.at(along - 1.0, 0.0)
            back = zf.at(along - 2.0, 0.0)
            cf = Frame(b, ex, ez, math.atan2(back[0] - ex, back[1] - ez))
            order_counter(cf, lot_id, 0.0, 0.0, accent)


def back_bar(b, f, lu, wall_z, mix):
    """Meuble de bar arrière (modèle bar_back, 3,6 m, dos contre le mur en wall_z) et bouteilles sur ses trois tablettes
    de verre."""
    from . import bouteilles, kenney
    kenney.model(b, "bar_back", *f.at(lu, wall_z + 0.215), 0.0, f.rot)
    for r in range(3):
        for q in range(13):
            x_, z_ = f.at(lu - 1.6 + q * 0.265, wall_z + 0.2)
            bouteilles.bottle(b, x_, z_, 1.24 + r * 0.42, mix[(q + r) % len(mix)], 0.85, f.rot)


def _row(start, end, step):
    """Positions régulières entre start et end (inclus si possible)."""
    n = max(1, int((end - start) // step) + 1)
    return [start + i * step for i in range(n)] if end > start else [start]


def resto_plage(collection, lot, city):
    """Restaurant de la Plage (d'après la photo du joueur) : un grand pavillon sous un toit à quatre pans de tuiles
    rouges, porté par des poteaux de bois ; terrasse en lames de bois tout autour de la salle ; salle centrale aux murs
    de brique et bandeau blanc, grandes baies vitrées sombres, porte vitrée ; tables et chaises de bois sur la terrasse
    (on s'y assoit pour manger) ; salon de rotin aux coussins blancs sur le sable devant ; garde-corps de lattes
    arrondi au coin ; comptoir de commande dans la salle. Murs de la salle et toit : morceaux à part (bouton des murs)."""
    import bpy
    from .common import MeshBuilder
    from .lieux import flat
    from .loisirs import AMBIENT, GATES, _frame, _obstacle, dining_set, order_counter
    from . import bouteilles, lettrage
    b = PlaceBuilder("Resto_Plage")
    rng = rng_for(31)
    f, ff, L, Dp = _frame(b, lot, city)
    if L < Dp:
        # Rue sur le petit côté : le pavillon garde sa grande façade le long du terrain (tourné d'un quart de tour),
        # la terrasse ouverte tout autour reste accessible depuis la rue.
        f, ff = Frame(b, 0.0, 0.0, f.rot + math.pi / 2), Frame(b.flat, 0.0, 0.0, f.rot + math.pi / 2)
        L, Dp = Dp, L
    hl, hd = L / 2, Dp / 2
    coll = bpy.data.collections.get("Lieu_resto-plage_morceaux") or bpy.data.collections.new("Lieu_resto-plage_morceaux")
    if coll.name not in bpy.context.scene.collection.children:
        bpy.context.scene.collection.children.link(coll)
    GATES["resto-plage"] = []
    ground(b, lot["w"], lot["d"], "sand")
    # Terrasse en lames de bois (deux teintes), de la salle jusqu'au sable de devant.
    dx0, dx1, dz0, dz1 = -hl + 0.4, hl - 0.4, -hd + 0.4, hd - 3.4                 # le sable devant : 3,4 m
    k = 0
    lz = dz0
    while lz < dz1:
        ff.box(0.0, lz + 0.11, 0.04, (dx1 - dx0, 0.2, 0.03), "deck" if k % 2 else "deck_dark")
        lz += 0.22
        k += 1
    for lx in (dx0, dx1):                                                         # rive de la terrasse
        f.box(lx, (dz0 + dz1) / 2, 0.0, (0.12, dz1 - dz0, 0.1), "deck_dark")
    f.box(0.0, dz1, 0.0, (dx1 - dx0, 0.12, 0.1), "deck_dark")
    # ------------------------------------------------ salle (brique, bandeau blanc, baies vitrées) : murs à part
    sx0, sx1, sz0, sz1 = -min(6.0, hl - 4.5), min(6.0, hl - 4.5), -hd + 0.6, -hd + 5.2   # salle au fond
    H, BASE = 3.0, 0.35
    walls = {}
    for key, (dlx, dlz) in (("fond", (0.0, -1.0)), ("gauche", (-1.0, 0.0)), ("droite", (1.0, 0.0)), ("facade", (0.0, 1.0))):
        mb = MeshBuilder("Plage_Mur_" + key)
        p0, p1 = f.at(0.0, 0.0), f.at(dlx, dlz)
        walls[key] = (mb, Frame(mb, 0.0, 0.0, f.rot), (round(p1[0] - p0[0], 3), round(p1[1] - p0[1], 3)))
    wf = {k_: v[1] for k_, v in walls.items()}
    door0, door1 = -0.8, 0.8                                                      # porte vitrée (au milieu)
    side_door = (sz0 + sz1) / 2 + 0.6                                             # porte de bois (côté gauche)

    def wall(key, cx, cz, w, d, h0=0.0, h1=H, color="resto_brick"):
        """Pan de mur : le bas (sous BASE) reste toujours, le reste suit le bouton des murs."""
        if h0 < BASE:
            f.box(cx, cz, h0, (w, d, min(h1, BASE) - h0), color)
        if h1 > BASE:
            wf[key].box(cx, cz, max(h0, BASE), (w, d, h1 - max(h0, BASE)), color)
    wall("fond", 0.0, sz0, sx1 - sx0, 0.25)
    wall("fond", 0.0, sz0 + 0.14, sx1 - sx0 - 0.3, 0.02, 2.2, H, "resto_white")      # bandeau blanc (dedans)
    for s_, key in ((-1, "gauche"), (1, "droite")):
        sx = sx0 if s_ < 0 else sx1
        if s_ < 0:                                                                # brique, porte de bois, fenêtre à lames
            wall(key, sx, (sz0 + side_door - 0.55) / 2, 0.25, side_door - 0.55 - sz0)
            wall(key, sx, (side_door + 0.55 + sz1) / 2, 0.25, sz1 - side_door - 0.55)
            wall(key, sx, side_door, 0.25, 1.1, 2.2, H)
            wf[key].box(sx - 0.14, side_door, BASE, (0.04, 1.0, 2.15 - BASE), "deck_dark")      # porte
            f.box(sx - 0.14, side_door, 0.0, (0.04, 1.0, BASE), "deck_dark")
            wx = sz0 + 1.2                                                        # fenêtre à lames blanches
            wf[key].box(sx - 0.14, wx, 1.1, (0.05, 1.3, 1.1), "resto_white")
            for q in range(7):
                wf[key].box(sx - 0.17, wx, 1.17 + q * 0.14, (0.03, 1.15, 0.05), "glass_dark")
        else:                                                                     # côté droit : baies vitrées
            wall(key, sx, (sz0 + sz1) / 2, 0.25, sz1 - sz0, 0.0, 0.6)
            wall(key, sx, (sz0 + sz1) / 2, 0.25, sz1 - sz0, 2.3, H, "resto_white")
            for q in range(4):
                lz_ = sz0 + 0.2 + (q + 0.5) * (sz1 - sz0 - 0.4) / 4
                wf[key].box(sx, lz_, 0.6, (0.06, (sz1 - sz0 - 0.4) / 4 - 0.08, 1.7), "glass_dark")
                wf[key].box(sx, lz_ + (sz1 - sz0 - 0.4) / 8, 0.6, (0.1, 0.07, 1.7), "deck_dark")
        _obstacle(b, f, sx, (sz0 + sz1) / 2, 0.4, sz1 - sz0)
    # Façade : allège basse, grandes baies sombres à montants, bandeau blanc, porte vitrée au milieu.
    for u0, u1 in ((sx0, door0), (door1, sx1)):
        wall("facade", (u0 + u1) / 2, sz1, u1 - u0, 0.25, 0.0, 0.45)
        wall("facade", (u0 + u1) / 2, sz1, u1 - u0, 0.25, 2.3, H, "resto_white")
        n = max(1, int((u1 - u0) / 1.2))
        for q in range(n):
            lx = u0 + (q + 0.5) * (u1 - u0) / n
            wf["facade"].box(lx, sz1, 0.45, ((u1 - u0) / n - 0.08, 0.05, 1.85), "glass_dark")
            wf["facade"].box(u0 + q * (u1 - u0) / n, sz1, 0.45, (0.08, 0.1, 1.85), "deck_dark")
        _obstacle(b, f, (u0 + u1) / 2, sz1, u1 - u0, 0.4)
    wall("facade", 0.0, sz1, door1 - door0, 0.25, 2.3, H, "resto_white")             # au-dessus de la porte
    wf["facade"].box(0.0, sz1, 2.2, (door1 - door0, 0.12, 0.1), "deck_dark")
    _obstacle(b, f, 0.0, sz0, sx1 - sx0, 0.4)
    # Dedans : sol de carreaux clairs, comptoir de commande, étagère à bouteilles, appliques, plantes.
    ff.box(0.0, (sz0 + sz1) / 2, 0.075, (sx1 - sx0 - 0.3, sz1 - sz0 - 0.3, 0.004), "resto_floor")
    cf = Frame(b, *f.at(0.0, sz0 + 2.1), f.rot)                                     # (le serveur passe derrière)
    order_counter(cf, "resto-plage", 0.0, 0.0, "#E0876A", 2.4)
    back_bar(b, f, 0.0, sz0 + 0.15, ("water", "can_orange", "wine", "can_green", "can_red"))   # meuble du fond
    for s_ in (-1, 1):                                                            # plantes dans les coins
        x_, z_ = f.at(s_ * (sx1 - 0.6), sz1 - 0.6)
        planter(b, x_, z_, 0.6, "#F2A7A1")
    # Tables dans la salle (meubles du catalogue : on s'y assoit pour manger).
    for lu in (sx0 + 2.0, sx1 - 2.0):
        dining_set(f, lot, "resto-plage", lu, (sz0 + sz1) / 2 + 0.3)
    # ------------------------------------------------ poteaux, poutres, toit à quatre pans (morceau « toit »)
    px = (-hl + 0.6, sx0 - 0.1, -2.0, 2.0, sx1 + 0.1, hl - 0.6)
    posts = [(x_, dz1 - 0.3) for x_ in px] + [(s_ * (hl - 0.6), z_) for s_ in (-1, 1) for z_ in (sz1, sz0 + 0.3)]
    for (u, v) in posts:
        f.box(u, v, 0.0, (0.24, 0.24, 2.85), "resto_post")
        f.box(u, v, 0.0, (0.34, 0.34, 0.12), "deck_dark")                        # sabot
        _obstacle(b, f, u, v, 0.3, 0.3)
    f.box(0.0, dz1 - 0.3, 2.7, (2 * hl - 1.0, 0.24, 0.2), "resto_post")            # poutres de rive
    for s_ in (-1, 1):
        f.box(s_ * (hl - 0.6), (sz0 + dz1) / 2, 2.7, (0.24, dz1 - sz0, 0.2), "resto_post")
    rf_m = MeshBuilder("Plage_Toit")
    rfr = Frame(rf_m, 0.0, 0.0, f.rot)
    ex0, ex1, ez0, ez1 = -hl - 0.1, hl + 0.1, sz0 - 0.6, dz1 + 0.9                # débord du toit
    eave, ridge = 2.9, 5.4
    half_d = (ez1 - ez0) / 2
    zm = (ez0 + ez1) / 2

    def P(u, v, y):
        x_, z_ = f.at(u, v)
        return (x_, z_, y)
    corners = [P(ex0, ez0, eave), P(ex1, ez0, eave), P(ex1, ez1, eave), P(ex0, ez1, eave)]
    top0, top1 = P(ex0 + half_d, zm, ridge), P(ex1 - half_d, zm, ridge)            # faîtage le long de la rue

    def lerp(a, c, t):
        return tuple(a[i] + (c[i] - a[i]) * t for i in range(3))
    c0, c1, c2, c3 = corners
    # Pans : (bord d'égout a0 -> a1, et au-dessus de chacun son point du faîtage b0, b1) ; croupes : b0 = b1.
    faces = [(c3, c2, top0, top1), (c2, c1, top1, top1), (c1, c0, top1, top0), (c0, c3, top0, top0)]
    bands = 9
    for (a0, a1, b0, b1) in faces:                                                # rangs de tuiles (deux teintes)
        for q in range(bands):
            u0, u1 = q / bands, (q + 1) / bands
            quad = [lerp(a0, b0, u0), lerp(a1, b1, u0), lerp(a1, b1, u1), lerp(a0, b0, u1)]
            rf_m.face3d([(p[0], p[1], p[2] + 0.06) for p in quad], "roof_tile" if q % 2 else "roof_tile_dark")
            rf_m.face3d(list(reversed(quad)), "resto_ceiling")                 # sous-face de bois
    # Grand pignon central (comme sur la photo) : toit à deux pans plus haut, tourné vers la rue, charpente apparente.
    gw, gy0, gy1 = 3.4, 3.7, 6.6
    gz0, gz1 = zm - 0.5, ez1 + 0.35
    for sgn in (-1, 1):
        for q in range(7):
            v0, v1 = q / 7, (q + 1) / 7
            pa = [P(sgn * gw * (1 - v0), gz1, gy0 + (gy1 - gy0) * v0), P(sgn * gw * (1 - v0), gz0, gy0 + (gy1 - gy0) * v0),
                  P(sgn * gw * (1 - v1), gz0, gy0 + (gy1 - gy0) * v1), P(sgn * gw * (1 - v1), gz1, gy0 + (gy1 - gy0) * v1)]
            if sgn > 0:
                pa = [pa[1], pa[0], pa[3], pa[2]]
            rf_m.face3d([(p[0], p[1], p[2] + 0.06) for p in pa], "roof_tile" if q % 2 else "roof_tile_dark")
            rf_m.face3d(list(reversed(pa)), "resto_ceiling")
    tri = [P(-gw, gz1 - 0.3, gy0), P(gw, gz1 - 0.3, gy0), P(0.0, gz1 - 0.3, gy1)]  # fond du pignon (ombre)
    rf_m.face3d(tri, "resto_gable")
    rf_m.face3d(list(reversed(tri)), "resto_gable")
    for (u0, y0, u1, y1) in ((-gw, gy0, 0.0, gy1), (gw, gy0, 0.0, gy1), (-gw, gy0, gw, gy0),     # ferme apparente
                             (0.0, gy0, 0.0, gy1), (-gw / 2, gy0, 0.0, gy1 - 0.9), (gw / 2, gy0, 0.0, gy1 - 0.9)):
        du, dy = u1 - u0, y1 - y0                                                # pièce inclinée (dans le plan)
        n = math.hypot(du, dy) or 1.0
        ou, oy = -dy / n * 0.08, du / n * 0.08
        for zz in (gz1 - 0.04, gz1 - 0.16):                                       # deux faces : une pièce épaisse
            quad = [P(u0 + ou, zz, y0 + oy), P(u1 + ou, zz, y1 + oy), P(u1 - ou, zz, y1 - oy), P(u0 - ou, zz, y0 - oy)]
            rf_m.face3d(quad, "resto_post")
            rf_m.face3d(list(reversed(quad)), "resto_post")
    for sgn in (-1, 1):                                                           # rives du pignon
        rf_m.segment_box(f.at(sgn * gw, gz1), f.at(sgn * gw, gz0), 0.1, 0.18, "resto_post", gy0 - 0.1)
    for t in range(1, 8):                                                         # entraits au-dessus de la terrasse
        u = ex0 + t * (ex1 - ex0) / 8
        rf_m.segment_box(f.at(u, ez1 - 0.2), f.at(u, sz1 + 0.3), 0.08, 0.12, "resto_post", eave - 0.15)
    rfr.box(0.0, ez1, eave - 0.2, (ex1 - ex0, 0.06, 0.25), "resto_post")         # bandeau de rive (enseigne)
    lettrage.text(rf_m, rfr, 0.0, ez1 + 0.04, eave - 0.17, "RESTAURANT DE LA PLAGE", 0.18, "sign_white", 0.02)
    GATES["resto-plage"].append({"obj": rf_m.finish(coll), "name": "toit", "side": "roof"})
    for key, (mb, _, facing_) in walls.items():
        GATES["resto-plage"].append({"obj": mb.finish(coll), "name": "mur_" + key, "side": "wall", "facing": facing_})
    # ------------------------------------------------ terrasse : tables (catalogue), salon de rotin sur le sable
    for lu in (-hl + 3.0, sx0 + 2.2, sx1 - 2.2, hl - 3.0):                       # terrasse de devant
        dining_set(f, lot, "resto-plage", lu, (sz1 + dz1) / 2)
    for s_ in (-1, 1):                                                            # terrasses des côtés
        dining_set(f, lot, "resto-plage", s_ * (sx1 + (hl - sx1) / 2), (sz0 + sz1) / 2)

    def rattan_seat(u, v, rot, w):
        """Fauteuil / canapé de rotin (accoudoirs ajourés), coussins blancs ; rot : angle (repère f)."""
        sf = Frame(b, *f.at(u, v), f.rot + rot)
        sf.rbox(0.0, 0.0, 0.0, (w, 0.75, 0.38), "rattan")
        sf.rbox(0.0, 0.0, 0.38, (w - 0.1, 0.65, 0.12), "cushion_white", 0.05)
        sf.rbox(0.0, -0.33, 0.38, (w, 0.1, 0.45), "rattan")
        sf.rbox(0.0, -0.25, 0.5, (w - 0.16, 0.12, 0.35), "cushion_white", 0.05)
        for e in (-1, 1):
            sf.rbox(e * (w / 2 - 0.05), 0.0, 0.38, (0.1, 0.75, 0.25), "rattan")
            for q in range(4):
                sf.rbox(e * (w / 2 - 0.05), -0.3 + q * 0.2, 0.0, (0.11, 0.03, 0.62), "rattan_dark")
    lvz = dz1 + 1.9
    rattan_seat(0.0, lvz - 1.0, 0.0, 2.0)
    rattan_seat(-1.9, lvz + 0.1, math.pi / 2, 0.9)                              # fauteuils tournés vers la table
    rattan_seat(1.9, lvz + 0.1, -math.pi / 2, 0.9)
    f.rbox(0.0, lvz + 0.1, 0.0, (1.3, 0.7, 0.35), "rattan", 0.03)                # table basse
    f.rbox(0.0, lvz + 0.1, 0.35, (1.35, 0.75, 0.03), "glass_light", 0.01)
    _obstacle(b, f, 0.0, lvz - 0.2, 4.4, 2.2)
    # Garde-corps de lattes arrondi au coin droit de la terrasse.
    cx_, cz_, rr = hl - 1.4, dz1 - 1.1, 1.0
    pts = [(cx_ + rr * math.cos(a), cz_ + rr * math.sin(a)) for a in [k_ * (math.pi / 2) / 8 for k_ in range(9)]]
    for (u0, v0), (u1, v1) in zip(pts, pts[1:]):
        b.segment_box(f.at(u0, v0), f.at(u1, v1), 0.06, 0.06, "resto_post", 1.0)
        for t in (0.0, 0.5):
            x_, z_ = f.at(u0 + (u1 - u0) * t, v0 + (v1 - v0) * t)
            b.box((x_, z_, 0.0), (0.05, 0.05, 1.0), "resto_post")
    # Palmiers en bacs aux coins du sable, guirlande entre les poteaux de devant.
    from .arbres import add_palm
    for s_ in (-1, 1):
        x_, z_ = f.at(s_ * (hl - 0.9), hd - 0.9)
        b.box((x_, z_, 0.0), (0.9, 0.9, 0.45), "terracotta")
        add_palm(b, x_, z_, 0.55, rng)
        b.obstacle(x_, z_, 0.9, 0.9)
    door = f.at(3.4, dz1 + 0.8)                                                   # ardoise, à l'écart du salon
    menu_board(b, door[0], door[1], f.rot + 0.3, "#E0876A")
    b.finish(collection)


def resto_jardin(collection, lot, city):
    """Restaurant « Le Jardin » (d'après la photo du joueur) : bâtiment moderne blanc à toit plat, grandes baies sombres
    sur deux rangs à montants blancs, bandeau gris clair en couronnement, grand pan blanc au lettrage « LE JARDIN » et
    « RESTAURANT & LOUNGE BAR » ; devant, un jardin soigné : gazon tondu, longue haie taillée au carré et arbustes ronds
    derrière, grande statue dorée assise sur un socle de pierre sombre, bordure de feuillage doré en arc dans un lit de
    terre, palmier élancé, palmier nain, cyprès ; allée de dalles jusqu'à l'entrée ; tables du jardin sous parasols.
    On entre : salle lounge (bar, tables, banquettes). Murs et toit : morceaux à part (bouton des murs)."""
    import bpy
    from .arbres import add_palm
    from .common import MeshBuilder
    from .loisirs import AMBIENT, GATES, _fan_palm, _frame, _obstacle, dining_set, order_counter
    from .publics import _grass
    from .statue_figure import sculpture_into
    from . import bouteilles, lettrage
    PALETTE.update({"jardin_white": "#F4F3EF", "jardin_grey": "#D9D8D3", "jardin_glass": "#2F3A40",
                    "jardin_letters": "#3A3D40", "hedge": "#3E7A35", "hedge_dark": "#2F6229", "hedge_top": "#4E8E40",
                    "duranta": "#B9C93A", "duranta_dark": "#98AE2E", "bed_earth": "#7A5A3E", "plinth": "#4A4B4D",
                    "statue_gold": "#D9A24A", "cypress": "#2E5A2E", "lounge_seat": "#E9E1D3", "lounge_wood": "#6B4A32",
                    "jardin_floor": "#D8D2C6", "paver": "#E2DDD2"})
    b = PlaceBuilder("Resto_Jardin")
    rng = rng_for(32)
    f, ff, L, Dp = _frame(b, lot, city)
    hl, hd = L / 2, Dp / 2
    coll = bpy.data.collections.get("Lieu_resto-jardin_morceaux") or bpy.data.collections.new("Lieu_resto-jardin_morceaux")
    if coll.name not in bpy.context.scene.collection.children:
        bpy.context.scene.collection.children.link(coll)
    GATES["resto-jardin"] = []
    ground(b, lot["w"], lot["d"], "lawn")
    # ------------------------------------------------ bâtiment (au fond) : murs à part, toit plat à part
    bx0, bx1 = -min(8.0, hl - 1.5), min(8.0, hl - 1.5)
    bz0, bz1 = -hd + 0.6, -hd + 0.6 + min(7.5, Dp * 0.42)
    H, BASE, T = 4.4, 0.35, 0.3
    walls = {}
    for key, (dlx, dlz) in (("fond", (0.0, -1.0)), ("gauche", (-1.0, 0.0)), ("droite", (1.0, 0.0)), ("facade", (0.0, 1.0))):
        mb = MeshBuilder("Jardin_Mur_" + key)
        p0, p1 = f.at(0.0, 0.0), f.at(dlx, dlz)
        walls[key] = (mb, Frame(mb, 0.0, 0.0, f.rot), (round(p1[0] - p0[0], 3), round(p1[1] - p0[1], 3)))
    wf = {k_: v[1] for k_, v in walls.items()}
    wm = {k_: v[0] for k_, v in walls.items()}

    def wall(key, cx, cz, w, d, h0=0.0, h1=H, color="jardin_white"):
        if h0 < BASE:
            f.box(cx, cz, h0, (w, d, min(h1, BASE) - h0), color)
        if h1 > BASE:
            wf[key].box(cx, cz, max(h0, BASE), (w, d, h1 - max(h0, BASE)), color)
    wall("fond", 0.0, bz0, bx1 - bx0, T)
    _obstacle(b, f, 0.0, bz0, bx1 - bx0, 0.4)
    for key, sx in (("gauche", bx0), ("droite", bx1)):
        wall(key, sx, (bz0 + bz1) / 2, T, bz1 - bz0)
        _obstacle(b, f, sx, (bz0 + bz1) / 2, 0.4, bz1 - bz0)
    # Façade : à gauche les baies (deux rangs, montants blancs), à droite le grand pan blanc lettré ; porte vitrée entre.
    split = bx0 + (bx1 - bx0) * 0.58
    door0, door1 = split - 1.8, split - 0.2
    n = max(3, int((door0 - bx0) / 1.6))
    bay = (door0 - bx0) / n
    for q in range(n):
        u = bx0 + (q + 0.5) * bay
        wall("facade", u, bz1, bay, T, 0.0, 0.5)                                     # allège
        wf["facade"].box(u, bz1, 0.5, (bay - 0.24, 0.06, 2.1), "jardin_glass")       # grande baie
        wf["facade"].box(u, bz1, 2.75, (bay - 0.24, 0.06, 0.9), "jardin_glass")      # baie haute
        wall("facade", u, bz1, bay, T, 2.6, 2.75)                                    # traverse
        wall("facade", u, bz1, bay, T, 3.65, H)                                      # linteau
        for s_ in (-1, 1):                                                           # montants
            wall("facade", u + s_ * (bay / 2 - 0.06), bz1, 0.12, T, 0.5, 3.65)
    _obstacle(b, f, (bx0 + door0) / 2, bz1, door0 - bx0, 0.4)
    dmid, dw = (door0 + door1) / 2, door1 - door0 - 0.12
    for s_, name in ((-1, "porte_gauche"), (1, "porte_droite")):                     # porte vitrée coulissante
        leaf = MeshBuilder("Jardin_" + name)
        lf = Frame(leaf, 0.0, 0.0, f.rot)
        cu = dmid + s_ * dw / 4
        lf.box(cu, bz1 + 0.02, 0.02, (dw / 2 - 0.02, 0.05, 2.36), "jardin_glass")
        lf.box(cu, bz1 + 0.02, 0.02, (dw / 2, 0.07, 0.06), "jardin_grey")            # cadre bas et haut
        lf.box(cu, bz1 + 0.02, 2.32, (dw / 2, 0.07, 0.06), "jardin_grey")
        lf.box(cu - s_ * (dw / 4 - 0.06), bz1 + 0.06, 0.9, (0.03, 0.03, 0.5), "jardin_grey")   # poignée
        d0, d1 = f.at(0.0, 0.0), f.at(s_ * (dw / 2 - 0.05), 0.0)
        gx, gz = f.at(dmid, bz1)
        GATES["resto-jardin"].append({"obj": leaf.finish(coll), "name": name,
                                      "slide": [round(d1[0] - d0[0], 3), 0.0, round(d1[1] - d0[1], 3)],
                                      "near": (gx + lot["w"] / 2, gz + lot["d"] / 2), "radius": 2.0})
    wall("facade", (door0 + door1) / 2, bz1, door1 - door0, T, 2.4, H)
    for s_ in (door0, door1):
        wall("facade", s_, bz1, 0.12, T, 0.0, 2.4)
    wall("facade", (door1 + bx1) / 2, bz1, bx1 - door1, T)                          # pan blanc
    _obstacle(b, f, (door1 + bx1) / 2, bz1, bx1 - door1, 0.4)
    lx_ = (door1 + bx1) / 2
    lettrage.text(wm["facade"], wf["facade"], lx_, bz1 + T / 2 + 0.01, 2.55, "LE JARDIN", 0.62, "jardin_letters", 0.04, 0.09)
    lettrage.text(wm["facade"], wf["facade"], lx_, bz1 + T / 2 + 0.01, 2.05, "RESTAURANT & LOUNGE BAR", 0.17,
                  "jardin_letters", 0.025, 0.12)
    # Couronnement : bandeau gris clair en saillie tout autour, acrotère.
    roof = MeshBuilder("Jardin_Toit")
    rf = Frame(roof, 0.0, 0.0, f.rot)
    rf.box(0.0, (bz0 + bz1) / 2, H, (bx1 - bx0 + 0.4, bz1 - bz0 + 0.4, 0.5), "jardin_grey")
    rf.box(0.0, (bz0 + bz1) / 2, H + 0.5, (bx1 - bx0 - 0.4, bz1 - bz0 - 0.4, 0.02), "jardin_white")
    rf.box(0.0, (bz0 + bz1) / 2, H - 0.02, (bx1 - bx0 - 0.3, bz1 - bz0 - 0.3, 0.02), "jardin_white")    # plafond
    for k in range(4):                                                               # plafonniers
        x_, z_ = f.at(bx0 + (k + 0.5) * (bx1 - bx0) / 4, (bz0 + bz1) / 2)
        roof.blob((x_, z_, H - 0.06), 0.18, "lamp", (1.0, 1.0, 0.3))
    GATES["resto-jardin"].append({"obj": roof.finish(coll), "name": "toit", "side": "roof"})
    # ------------------------------------------------ salle lounge : sol, bar à bouteilles, tables, banquettes
    ff.box(0.0, (bz0 + bz1) / 2, 0.075, (bx1 - bx0 - T, bz1 - bz0 - T, 0.004), "jardin_floor")
    for k in range(int((bx1 - bx0) / 0.6)):                                          # joints du carrelage
        ff.box(bx0 + 0.3 + k * 0.6, (bz0 + bz1) / 2, 0.08, (0.01, bz1 - bz0 - T, 0.001), "jardin_grey")
    cf = Frame(b, *f.at(bx1 - 2.6, bz0 + 2.1), f.rot)                               # bar (le serveur passe derrière)
    order_counter(cf, "resto-jardin", 0.0, 0.0, "#7E9A5E", 2.6)
    back_bar(b, f, bx1 - 2.6, bz0 + 0.15, ("wine", "water", "can_green", "wine", "can_orange"))   # meuble du fond
    for lu in (bx0 + 1.8, bx0 + 5.0):                                                # tables de la salle (catalogue) :
        dining_set(f, lot, "resto-jardin", lu, (bz0 + bz1) / 2 + 0.4)                # deux à gauche de la porte,
    for lu in (door1 + 2.4, bx1 - 1.3):                                              # deux à droite, devant le bar
        dining_set(f, lot, "resto-jardin", lu, bz1 - 1.7)
    f.rbox(bx0 + 0.47, (bz0 + bz1) / 2, 0.0, (0.56, bz1 - bz0 - 1.7, 0.1), "jardin_grey", 0.01)   # socle en retrait
    f.rbox(bx0 + 0.45, (bz0 + bz1) / 2, 0.1, (0.6, bz1 - bz0 - 1.6, 0.35), "lounge_seat", 0.05)   # banquette le long du mur
    n_c = max(1, int((bz1 - bz0 - 1.6) / 0.7))
    for q in range(n_c):                                                             # coussins de dossier capitonnés
        lz_ = (bz0 + bz1) / 2 - (bz1 - bz0 - 1.6) / 2 + (q + 0.5) * (bz1 - bz0 - 1.6) / n_c
        f.rbox(bx0 + 0.22, lz_, 0.45, (0.16, (bz1 - bz0 - 1.6) / n_c - 0.03, 0.5), "lounge_seat", 0.06)
    _obstacle(b, f, bx0 + 0.45, (bz0 + bz1) / 2, 0.7, bz1 - bz0 - 1.6)
    for s_ in (bx0 + 0.7, bx1 - 0.7):                                                # plantes dans les coins
        x_, z_ = f.at(s_, bz1 - 0.7)
        planter(b, x_, z_, 0.6, "#7E9A5E")
    for key, (mb, _, facing_) in walls.items():
        GATES["resto-jardin"].append({"obj": mb.finish(coll), "name": "mur_" + key, "side": "wall", "facing": facing_})
    # ------------------------------------------------ jardin de devant (la photo)
    gz0, gz1 = bz1 + 0.4, hd - 0.4
    pu = (door0 + door1) / 2                                                         # allée vers la porte
    for side in ((-hl + 0.3, pu - 0.8), (pu + 0.8, hl - 0.3)):
        _grass(b, f, ff, side[0], gz0, side[1], gz1, rng, 1.2)
    k = 0
    z_ = bz1 + 0.2
    while z_ < hd - 0.3:                                                             # dalles de l'allée
        ff.box(pu, z_ + 0.3, 0.06, (1.5, 0.56, 0.02), "paver")
        z_ += 0.62
        k += 1
    # Longue haie taillée au carré devant les baies, arbustes ronds derrière.
    hx0, hx1, hz = bx0 + 0.6, door0 - 0.6, bz1 + 1.4
    from .arbres import hedge_at
    hedge_at(b, f.at(hx0, hz), f.at(hx1, hz), 1.2, 1.0, rng)                          # haie taillée
    _obstacle(b, f, (hx0 + hx1) / 2, hz, hx1 - hx0, 1.1)
    for q in range(int((hx1 - hx0) / 1.1)):
        x_, z2 = f.at(hx0 + 0.5 + q * 1.1, hz - 0.85)
        b.blob((x_, z2, 0.9), rng.uniform(0.55, 0.7), "hedge", (1.0, 1.0, 0.85))
    # Statue dorée assise (jambes croisées, mains sur les genoux) sur un long socle de pierre sombre, et bordure dorée.
    sx_, sz_ = bx0 + 2.6, gz1 - 3.4
    f.box(sx_, sz_, 0.0, (3.4, 1.5, 0.8), "plinth")
    f.box(sx_, sz_, 0.8, (3.5, 1.6, 0.04), "jardin_grey")
    _obstacle(b, f, sx_, sz_, 3.5, 1.6)
    m = MeshBuilder("Jardin_Statue")
    x_, z2 = f.at(sx_, sz_)                                                          # au milieu du socle
    p0, p1 = f.at(0.0, 0.0), f.at(0.0, 1.0)
    sculpture_into(m, x_, z2, 0.84, 1.9, math.atan2(-(p1[0] - p0[0]), -(p1[1] - p0[1])), "m_adult",
                   ("body.glb", "outfit_male_casualsuit01.glb", "hair_short02.glb"),
                   (("thigh_l", (0.55, -0.83, -0.05)), ("calf_l", (-0.8, -0.25, -0.02)), ("foot_l", (-0.6, 0.2, 0.3)),
                    ("thigh_r", (-0.55, -0.83, -0.05)), ("calf_r", (0.8, -0.3, 0.05)), ("foot_r", (0.6, 0.2, 0.3)),
                    ("upperarm_l", (0.2, -0.25, -1.0)), ("lowerarm_l", (-0.35, -0.9, -0.15)), ("hand_l", (-0.3, -0.8, -0.2)),
                    ("upperarm_r", (-0.2, -0.25, -1.0)), ("lowerarm_r", (0.35, -0.9, -0.15)), ("hand_r", (0.3, -0.8, -0.2)),
                    ("head", (0.0, -0.08, 1.0))),
                   "statue_gold")
    m.finish(collection)
    for q in range(26):                                                              # bordure dorée en arc, lit de terre
        a = math.pi * (0.05 + 0.9 * q / 25)
        lx2, lz2 = sx_ + 2.3 * math.cos(a), sz_ + 0.9 + 1.3 * math.sin(a)
        x_, z2 = f.at(lx2, lz2)
        b.flat.box((x_, z2, 0.05), (0.55, 0.7, 0.03), "bed_earth", f.rot - a)
        b.blob((x_, z2, 0.22), 0.26, rng.choice(("duranta", "duranta_dark")), (1.1, 1.1, 0.75))
    # Palmier élancé à gauche, palmiers nains à droite, cyprès aux coins du bâtiment.
    x_, z2 = f.at(bx0 + 0.6, bz1 + 2.6)
    add_palm(b, x_, z2, 1.3, rng)
    b.obstacle(x_, z2, 0.8, 0.8)
    for lu, lv in ((hl - 0.9, bz1 + 1.0), (-hl + 0.9, gz1 - 0.9)):                    # aux coins, loin du lettrage
        x_, z2 = f.at(lu, lv)
        _fan_palm(b, x_, z2)
        b.obstacle(x_, z2, 1.2, 0.8)
    for lu in (bx0 - 0.7, bx1 + 0.7):
        x_, z2 = f.at(lu, bz1 - 0.6)
        b.cylinder((x_, z2, 0.0), 0.08, 0.4, "lounge_wood", 6)
        b.cylinder((x_, z2, 0.3), 0.45, 3.4, "cypress", 10, top_radius=0.05)
        b.obstacle(x_, z2, 0.8, 0.8)
    # Quatre tables au jardin, à droite de l'allée (deux rangs), sous parasols écrus.
    cols = [u for u in (pu + 2.8, pu + 6.0) if u < hl - 1.6] or [pu + 2.8]
    rows = (gz1 - 2.2, gz1 - 5.4)
    spots = [(u, v) for v in rows for u in cols]
    while len(spots) < 4:                                                            # jardin étroit : un rang de plus
        spots.append((cols[0], gz1 - 8.6 + 3.2 * (len(spots) - 2)))
    for lu, lv in spots[:4]:
        x_, z2 = dining_set(f, lot, "resto-jardin", lu, lv)
        parasol(b, x_, z2, "cushion_white")
    mx, mz = f.at(pu + 1.3, gz1 - 0.6)
    menu_board(b, mx, mz, f.rot, "#7E9A5E")
    b.finish(collection)


def resto_terrasse(collection, lot, city):
    """« La Terrasse », le restaurant chic de la ville : bâtiment blanc à étage, hautes portes-fenêtres cintrées à cadres
    noirs, marquise prune au lettrage « LA TERRASSE », lanternes de laiton, tapis lavande et buis en boule ; terrasse en
    bois devant (tables nappées sous parasols lavande, haies basses, guirlandes) ; on entre : salle aux lustres, bar et
    cave à vins, piano à queue, tableaux, plantes, tables ; sur le toit, la terrasse (garde-corps à balustres, tables
    nappées, pergola lumineuse, jardinières). Murs : morceaux « wall » ; étage et toit-terrasse : morceau « roof »."""
    import bpy
    from .common import MeshBuilder, poster
    from .ecoles import Walls
    from .loisirs import AMBIENT, GATES, FIXTURES, _frame, _obstacle, dining_set, order_counter
    from . import bouteilles, kenney, lettrage
    PALETTE.update({"ter_white": "#F7F4EF", "ter_cream": "#EDE6DA", "ter_plum": "#6E3B5E", "ter_plum_dark": "#552C48",
                    "ter_black": "#25262A", "ter_brass": "#C9A24A", "ter_floor": "#D8CDBE", "ter_floor_dark": "#C7B9A6",
                    "ter_linen": "#FBF8F2", "ter_piano": "#121316", "ter_wood": "#8A5A3A", "boxwood": "#3F7A3A"})
    b = PlaceBuilder("Resto_Terrasse")
    rng = rng_for(33)
    f, ff, L, Dp = _frame(b, lot, city)
    hl, hd = L / 2, Dp / 2
    GATES["resto-terrasse"] = []
    FIXTURES.setdefault("resto-terrasse", [])
    ground(b, lot["w"], lot["d"], "lawn")
    W = Walls(f, "resto-terrasse", "Terrasse")
    bw = min(L - 4.0, 18.0)
    x0, x1 = -bw / 2, bw / 2
    z0, zf = -hd + 0.6, -hd + 0.6 + min(8.5, Dp * 0.5)
    H1, H2, T = 3.6, 7.0, 0.3
    # Sols : parquet clair à lames dans la salle, terrasse de bois devant, allée de pierre claire.
    ff.box(0.0, (z0 + zf) / 2, 0.05, (bw, zf - z0, 0.02), "ter_floor")
    for k in range(int(bw / 0.25)):
        ff.box(x0 + 0.125 + k * 0.25, (z0 + zf) / 2, 0.072, (0.01, zf - z0, 0.001), "ter_floor_dark")
    dz0, dz1 = zf + 0.3, hd - 1.2
    ff.box(0.0, (dz0 + dz1) / 2, 0.05, (bw + 1.0, dz1 - dz0, 0.03), "deck")
    for k in range(int((dz1 - dz0) / 0.2)):
        ff.box(0.0, dz0 + 0.1 + k * 0.2, 0.082, (bw + 1.0, 0.01, 0.001), "deck_dark")
    ff.box(0.0, (dz1 + hd) / 2, 0.05, (2.2, hd - dz1, 0.03), "stone_light")
    ff.box(0.0, (zf + hd) / 2, 0.085, (1.3, hd - zf, 0.01), "carpet_lavender")    # tapis lavande jusqu'à la rue
    # ------------------------------------------------ murs du rez-de-chaussée (bouton des murs)
    W.box("fond", 0.0, z0, bw, T, 0.0, H1, "ter_white")
    _obstacle(b, f, 0.0, z0, bw, 0.4)
    for key, sx in (("gauche", x0), ("droite", x1)):
        W.box(key, sx, (z0 + zf) / 2, T, zf - z0, 0.0, H1, "ter_white")
        _obstacle(b, f, sx, (z0 + zf) / 2, 0.4, zf - z0)
    door = 1.6
    fw = W.frame("facade")
    fm = W.mesh("facade")
    n = 4
    for side in (-1, 1):                                                           # portes-fenêtres cintrées
        u0, u1 = (x0, -door / 2) if side < 0 else (door / 2, x1)
        bay = (u1 - u0) / n
        for q in range(n):
            u = u0 + (q + 0.5) * bay
            W.box("facade", u0 + q * bay + 0.25, zf, 0.5, T, 0.0, H1, "ter_white")    # trumeau
            W.box("facade", u, zf, bay - 0.5, T, 2.75, H1, "ter_white")               # dessus de la baie
            fw.box(u, zf, 0.0, (bay - 0.55, 0.05, 2.75), "uni_glass")
            for y in (0.0, 1.35, 2.68):
                fw.box(u, zf + 0.04, y, (bay - 0.5, 0.05, 0.07), "ter_black")
            fw.box(u, zf + 0.04, 0.0, (0.06, 0.05, 2.75), "ter_black")
            for a in range(7):                                                     # cintre de la baie
                t0 = math.pi * a / 7
                cx_, cy_ = u - (bay - 0.55) / 2 * math.cos(t0 + math.pi / 14), 2.45 + 0.28 * math.sin(t0 + math.pi / 14)
                fw.box(cx_, zf + 0.05, cy_, (0.2, 0.04, 0.06), "ter_black")
        W.box("facade", u1 - 0.25 if side < 0 else u1 - 0.25, zf, 0.5, T, 0.0, H1, "ter_white")
        _obstacle(b, f, (u0 + u1) / 2, zf, u1 - u0, 0.4)
    W.box("facade", 0.0, zf, door, T, 2.7, H1, "ter_white")
    for s_, name in ((-1, "porte_gauche"), (1, "porte_droite")):                   # portes vitrées à battants
        leaf = MeshBuilder("Terrasse_" + name)
        lf = Frame(leaf, 0.0, 0.0, f.rot)
        cu = s_ * door / 4
        lf.box(cu, zf, 0.02, (door / 2 - 0.04, 0.05, 2.62), "uni_glass")
        lf.box(cu, zf + 0.03, 0.02, (door / 2 - 0.02, 0.05, 0.1), "ter_black")
        lf.box(cu, zf + 0.03, 2.56, (door / 2 - 0.02, 0.05, 0.08), "ter_black")
        lf.box(cu - s_ * (door / 4 - 0.12), zf + 0.07, 1.0, (0.03, 0.03, 0.5), "ter_brass")
        hx, hz = f.at(s_ * door / 2, zf)
        ux, uz = f.at(0.0, zf)[0] - hx, f.at(0.0, zf)[1] - hz
        ix, iz = f.at(0.0, zf - 1.0)[0] - f.at(0.0, zf)[0], f.at(0.0, zf - 1.0)[1] - f.at(0.0, zf)[1]
        best = max((1.45, -1.45), key=lambda t: (ux * math.cos(t) + uz * math.sin(t)) * ix +
                   (-ux * math.sin(t) + uz * math.cos(t)) * iz)
        gx, gz = f.at(0.0, zf)
        GATES["resto-terrasse"].append({"obj": leaf.finish(W.coll), "name": name, "hinge": (round(hx, 3), round(hz, 3)),
                                        "swing": round(best, 4), "near": (gx + lot["w"] / 2, gz + lot["d"] / 2),
                                        "radius": 2.0})
    # Marquise prune au lettrage, lanternes de laiton.
    fw.box(0.0, zf + 0.9, 2.95, (door + 1.6, 1.8, 0.12), "ter_plum")
    fw.box(0.0, zf + 1.8, 2.75, (door + 1.6, 0.06, 0.32), "ter_plum_dark")
    lettrage.text(fm, fw, 0.0, zf + 1.84, 2.8, "LA TERRASSE", 0.22, "ter_brass", 0.02)
    for s_ in (-1, 1):
        fw.box(s_ * (door / 2 + 0.45), zf + 0.2, 1.7, (0.22, 0.22, 0.4), "ter_brass")
        x_, z_ = f.at(s_ * (door / 2 + 0.45), zf + 0.2)
        fm.blob((x_, z_, 1.9), 0.09, "lamp")
    # ------------------------------------------------ salle : bar et cave à vins, tables, lustres, piano, tableaux
    cf = Frame(b, *f.at(x1 - 3.0, z0 + 2.1), f.rot)
    order_counter(cf, "resto-terrasse", 0.0, 0.0, "#6E3B5E", 2.6)
    # Cave à vins : panneau de fond, montants, tablettes en saillie ; les bouteilles sont posées dessus (visibles).
    f.box(x1 - 3.0, z0 + 0.2, 0.0, (3.8, 0.1, 2.4), "ter_wood")
    for s_ in (-1, 1):
        f.rbox(x1 - 3.0 + s_ * 1.85, z0 + 0.4, 0.0, (0.1, 0.45, 2.4), "ter_wood", 0.012)
    f.rbox(x1 - 3.0, z0 + 0.42, 2.4, (3.86, 0.5, 0.06), "ter_wood", 0.015)            # corniche
    f.rbox(x1 - 3.0, z0 + 0.4, 0.0, (3.6, 0.4, 0.1), "ter_wood", 0.01)                # plinthe
    for r in range(5):
        y = 0.3 + r * 0.42
        f.rbox(x1 - 3.0, z0 + 0.42, y, (3.6, 0.4, 0.03), "ter_wood", 0.008)
        f.rbox(x1 - 3.0, z0 + 0.63, y, (3.6, 0.02, 0.04), "ter_brass", 0.006)
        for q in range(13):
            x_, z_ = f.at(x1 - 4.65 + q * 0.27, z0 + 0.45)
            bouteilles.bottle(b, x_, z_, y + 0.03, ("wine", "wine", "water", "wine")[(q + r) % 4], 0.85, f.rot)
    for lu in (x0 + 2.6, x0 + 6.0):                                                # tables (catalogue)
        dining_set(f, lot, "resto-terrasse", lu, (z0 + zf) / 2 + 0.6)
    for lu in (door / 2 + 2.2, x1 - 1.9):
        dining_set(f, lot, "resto-terrasse", lu, zf - 1.6, sides=(-1,))
    gx_, gz_ = x0 + 1.6, z0 + 1.6                                                  # piano à queue
    kenney.model(b, "grand_piano", *f.at(gx_, gz_ - 0.35), 0.0, f.rot + math.pi)   # clavier et banquette vers -lz
    _obstacle(b, f, gx_, gz_, 1.7, 2.6)
    cave_left = x1 - 3.0 - 1.9                                                     # tableaux : entre le piano et la cave
    spots_ = [x0 + 3.4, x0 + 3.4 + 2.6]
    spots_ = [u for u in spots_ if u + 0.8 < cave_left - 0.4]
    canvases = []
    for k, (image, lu) in enumerate(zip(("ville_crepuscule", "corbeille_mangues"), spots_)):
        fw_ = W.frame("fond")
        fw_.box(lu, z0 + 0.17, 1.3, (1.5, 0.04, 1.05), "ter_brass")
        canvases.append(poster(collection, f, lu, z0 + 0.2, 1.35, 1.36, 0.92, image, ("art",)))
    for k in range(3):                                                             # lustres (morceau de l'étage)
        x_, z_ = f.at(x0 + 3.0 + k * 6.0, (z0 + zf) / 2)
        W.roof.cylinder((x_, z_, H1 - 0.6), 0.02, 0.6, "ter_brass", 6)
        W.roof.cylinder((x_, z_, H1 - 0.85), 0.45, 0.25, "ter_brass", 12, top_radius=0.2)
        for a in range(6):
            W.roof.blob((x_ + 0.4 * math.cos(a), z_ + 0.4 * math.sin(a), H1 - 0.8), 0.06, "lamp")
    for lu in (x0 + 0.5, x1 - 0.5):
        x_, z_ = f.at(lu, zf - 0.6)
        kenney.place(b, "furniture-kit", "pottedPlant", x_, z_, 0.06, f.rot, height=1.5)
        b.obstacle(x_, z_, 0.6, 0.6)
    # ------------------------------------------------ étage et toit-terrasse (morceau « roof »)
    rf = W.rf
    rf.box(0.0, (z0 + zf) / 2, H1, (bw + 0.2, zf - z0 + 0.2, 0.3), "ter_cream")
    rf.box(0.0, zf + 0.12, H1, (bw + 0.3, 0.2, 0.3), "ter_plum")                      # bandeau d'étage prune
    rf.box(0.0, z0, H1 + 0.3, (bw, T, H2 - H1 - 0.3), "ter_white")
    for sx in (x0, x1):
        rf.box(sx, (z0 + zf) / 2, H1 + 0.3, (T, zf - z0, H2 - H1 - 0.3), "ter_white")
    rf.box(0.0, zf, H1 + 0.3, (bw, T, H2 - H1 - 0.3), "ter_white")
    for k in range(8):                                                             # fenêtres de l'étage, volets prune
        u = x0 + (k + 0.5) * bw / 8
        rf.box(u, zf + 0.16, H1 + 0.9, (0.9, 0.04, 1.6), "uni_glass")
        rf.box(u, zf + 0.18, H1 + 0.9, (0.06, 0.03, 1.6), "ter_black")
        for s_ in (-1, 1):
            rf.box(u + s_ * 0.62, zf + 0.18, H1 + 0.9, (0.3, 0.04, 1.6), "ter_plum")
    rf.box(0.0, (z0 + zf) / 2, H2, (bw + 0.3, zf - z0 + 0.3, 0.2), "ter_cream")       # toit-terrasse
    rf.box(0.0, (z0 + zf) / 2, H2 + 0.2, (bw - 0.2, zf - z0 - 0.2, 0.03), "deck")
    for (u0, v0), (u1, v1) in (((x0, z0), (x1, z0)), ((x0, zf), (x1, zf)), ((x0, z0), (x0, zf)), ((x1, z0), (x1, zf))):
        along = abs(u1 - u0) > 0.1
        length = abs(u1 - u0) if along else abs(v1 - v0)
        cu, cv = (u0 + u1) / 2, (v0 + v1) / 2
        rf.box(cu, cv, H2 + 1.05, (length, 0.12, 0.08) if along else (0.12, length, 0.08), "ter_white")    # main courante
        for q in range(int(length / 0.25)):                                        # balustres
            t = (q + 0.5) / int(length / 0.25)
            rf.box(u0 + (u1 - u0) * t, v0 + (v1 - v0) * t, H2 + 0.2, (0.07, 0.07, 0.85), "ter_white")
    for k in range(5):                                                             # tables nappées du toit
        u = x0 + 2.0 + k * (bw - 4.0) / 4
        x_, z_ = f.at(u, (z0 + zf) / 2 + 0.8)
        W.roof.cylinder((x_, z_, H2 + 0.23), 0.06, 0.72, "ter_black", 6)
        W.roof.cylinder((x_, z_, H2 + 0.95), 0.5, 0.04, "ter_linen", 14)
        W.roof.cylinder((x_, z_, H2 + 0.6), 0.52, 0.36, "ter_linen", 14, top_radius=0.5)
        for a in range(4):
            cx_, cz_ = f.at(u + 0.75 * math.cos(a * math.pi / 2), (z0 + zf) / 2 + 0.8 + 0.75 * math.sin(a * math.pi / 2))
            W.roof.box((cx_, cz_, H2 + 0.23), (0.4, 0.4, 0.45), "ter_plum", f.rot)
            W.roof.box((cx_, cz_, H2 + 0.68), (0.4, 0.06, 0.45), "ter_plum", f.rot + a * math.pi / 2)
    for k in range(4):                                                             # pergola lumineuse
        u = x0 + 1.0 + k * (bw - 2.0) / 3
        for v in (z0 + 0.8, z0 + 3.6):
            rf.box(u, v, H2 + 0.23, (0.12, 0.12, 2.5), "ter_black")
    for v in (z0 + 0.8, z0 + 3.6):
        rf.box(0.0, v, H2 + 2.7, (bw - 1.8, 0.12, 0.12), "ter_black")
    for q in range(int((bw - 2.0) / 0.6)):
        u = x0 + 1.0 + q * 0.6
        rf.box(u, z0 + 2.2, H2 + 2.82, (0.06, 3.0, 0.06), "ter_black")
        x_, z_ = f.at(u + 0.3, z0 + 2.2)
        W.roof.blob((x_, z_, H2 + 2.6), 0.06, "lamp")
    for lu in (x0 + 0.6, x1 - 0.6):                                                # jardinières
        for lv in (z0 + 0.6, zf - 0.6):
            rf.box(lu, lv, H2 + 0.23, (0.8, 0.8, 0.5), "ter_white")
            x_, z_ = f.at(lu, lv)
            W.roof.blob((x_, z_, H2 + 0.95), 0.42, "boxwood")
    lettrage.text(W.roof, rf, 0.0, zf + 0.2, H2 - 0.75, "LA TERRASSE", 0.45, "ter_plum", 0.04)
    W.finish()
    if canvases:                                                                   # les toiles suivent le mur du fond
        wall_obj = next(g["obj"] for g in GATES["resto-terrasse"] if g["name"] == "mur_fond")
        for c_ in canvases:
            for col_ in list(c_.users_collection):
                col_.objects.unlink(c_)
            W.coll.objects.link(c_)
        with bpy.context.temp_override(active_object=wall_obj, selected_editable_objects=[wall_obj, *canvases],
                                       selected_objects=[wall_obj, *canvases]):
            bpy.ops.object.join()
    # ------------------------------------------------ terrasse devant : tables sous parasols, haies basses, guirlandes
    for lu in (-bw / 2 + 2.4, -bw / 2 + 6.0, bw / 2 - 6.0, bw / 2 - 2.4):
        x_, z_ = dining_set(f, lot, "resto-terrasse", lu, (dz0 + dz1) / 2)
        parasol(b, x_, z_, "flower_lavender")
    for s_ in (-1, 1):                                                             # haies basses de buis le long de la rue
        a0, a1 = s_ * 1.4, s_ * (bw / 2 + 0.5)
        c, w = (a0 + a1) / 2, abs(a1 - a0)
        f.box(c, dz1 + 0.35, 0.0, (w, 0.5, 0.25), "ter_white")
        f.box(c, dz1 + 0.35, 0.25, (w - 0.05, 0.45, 0.5), "boxwood")
        _obstacle(b, f, c, dz1 + 0.35, w, 0.6)
        for q in range(2):                                                         # buis en boule près du tapis
            x_, z_ = f.at(s_ * 1.0, zf + 0.8 + q * 2.2)
            b.box((x_, z_, 0.0), (0.55, 0.55, 0.5), "ter_white", f.rot)
            b.blob((x_, z_, 0.92), 0.38, "boxwood")
            b.obstacle(x_, z_, 0.65, 0.65)
    string_lights(b, f.at(-bw / 2, dz1 - 0.2), f.at(-1.6, dz1 - 0.2), 2.6, 10)
    string_lights(b, f.at(1.6, dz1 - 0.2), f.at(bw / 2, dz1 - 0.2), 2.6, 10)
    mx, mz = f.at(2.0, hd - 0.7)
    menu_board(b, mx, mz, f.rot, "#6E3B5E")
    b.finish(collection)


def bar_cocktails(collection, lot, city):
    """« Le Corail » : bar lumineux face à la mer, terrasse avec mange-debout, comptoir extérieur, guirlandes."""
    b = PlaceBuilder("Bar_Corail")
    rng = rng_for(34)
    front = street_side(city, lot)
    ground(b, lot["w"], lot["d"], "sand")
    center, half, h = building(b, lot["buildings"][0], front, "restaurant", sign="#E0876A", awning="#F4A58C")
    for side in ((-front[0], -front[1]), front):
        zc, length, depth = zone(side, center, half, lot)
        if depth < 1.5:
            continue
        f = Frame(b.flat, zc[0], zc[1], facing(side))
        f.box(0.0, 0.0, 0.03, (length, depth, 0.04), "deck")
        ft = Frame(b, zc[0], zc[1], facing(side))
        for lx in _row(-length / 2 + 1.2, length / 2 - 1.2, 2.2):
            x, z = ft.at(lx, 0.0)
            b.obstacle(x, z, 1.6, 1.0)
            b.cylinder((x, z, 0.0), 0.05, 1.05, "dark", 6)                      # mange-debout
            b.cylinder((x, z, 1.05), 0.32, 0.04, "linen", 12)
            for k in range(2):
                sx, sz = ft.at(lx + (-0.5 if k else 0.5), 0.3)
                b.cylinder((sx, sz, 0.0), 0.04, 0.75, "dark", 6)
                b.cylinder((sx, sz, 0.75), 0.18, 0.06, "cushion_coral", 10)
        string_lights(b, ft.at(-length / 2 + 0.3, depth / 2 - 0.3), ft.at(length / 2 - 0.3, depth / 2 - 0.3), 2.6, 9)
    b.finish(collection)


PLACES = {"resto-plage": resto_plage, "resto-jardin": resto_jardin, "resto-terrasse": resto_terrasse}  # (bar Le Corail retiré)
