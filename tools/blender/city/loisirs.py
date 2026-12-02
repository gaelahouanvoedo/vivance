"""Lieux de loisirs modélisés d'après les photos du joueur : la boîte de nuit « L'Orbite », la piscine publique et le
musée.
Repère local de la parcelle (origine au centre, X vers l'est, Z vers le sud) ; tout est décrit dans un repère tourné vers
la rue (Frame : lz > 0 côté rue, lx le long de la rue), si bien que l'entrée donne toujours sur la route.
Les objets solides déclarent leur emprise (obstacles) : les personnages les contournent quand on visite le lieu."""
import math

from mathutils import Matrix

from .arbres import add_palm, bush_at, tropical_at
from .batiments import facing, street_side
from .common import _CUBE, EMISSIVE, PALETTE, rng_for, to_blender
from .lieux import PlaceBuilder
from .vehicules import Frame

PALETTE.update({
    # boîte de nuit
    "club_floor": "#3B3442", "club_joint": "#2E2834", "club_dark_wall": "#2A2230", "club_bar": "#1E1A22",
    "club_purple": "#6E3A8E", "club_purple_dark": "#4E2A66", "club_blue": "#2F5F8E", "club_blue_dark": "#24476A", "club_wall": "#F3EEE6", "pillar": "#F1ECE4",
    "paint_orange": "#E8893A", "paint_green": "#5FA05A", "paint_teal": "#3FA7B5", "paint_yellow": "#F2C14E",
    "paint_black": "#1E1E22", "paint_white": "#F7F4EE", "paint_red": "#C9473F", "tyre_teal": "#3FA9B8",
    "tyre_dark": "#2B6E78", "cushion_brown": "#7A5236", "chair_metal": "#2C2C30", "cushion_print": "#E9A86A",
    "table_wood": "#8A5A3A", "bar_top": "#3A2A22", "bottle_a": "#7FC4A0", "bottle_b": "#D9A441", "bottle_c": "#A65FB5",
    "dj_dark": "#26232C", "totem": "#2A221E",
    "neon_red": "#FF5A4E", "neon_green": "#5BE08A", "neon_purple": "#B36BFF", "neon_orange": "#FFA348",
    "dance_a": "#7E5BD6", "dance_b": "#E0559A", "dance_c": "#3FB6E0",
    "vip_floor": "#2A1F24", "vip_velvet": "#6E1F3A", "vip_velvet_dark": "#4E1529", "vip_curtain": "#8A1F2E",
    "vip_gold": "#D8B04C", "vip_table": "#141216", "silver": "#C9CED3", "bottle_green": "#2F5A3A",
    "speaker": "#17171A", "speaker_grille": "#2C2C31", "speaker_cone": "#4A4A52",
    # piscine publique
    "deck_tile": "#E3DACB", "deck_joint": "#CFC5B4", "pool_water": "#3DBBD0", "pool_deep": "#2A9AB5", "wading_water": "#4EC6D6",
    "pool_edge": "#E9E3D8", "lane_yellow": "#F2D24A", "lane_green": "#4DB86A", "lane_red": "#D9534F",
    "lane_white": "#F7F7F2", "block": "#F2F2EE", "inox": "#C9CED3", "stand_beige": "#E6D9B8", "stand_step": "#D8CFC0",
    "roof_blue": "#2F5FB0", "truss": "#5A6068", "glass_dark": "#5E7480", "door_grey": "#8E959B",
    "locker": "#3F7FB8", "locker_b": "#5A96C9", "pool_foam": "#E8F7FB", "parasol_cream": "#F3EADB", "pool_wood": "#B98552",
    "pool_wood_dark": "#8A5E3A", "pool_coping": "#F3EEE4", "pool_tile": "#1F6E9A",
    # musée
    "copper": "#B8683F", "relief_light": "#CF8558", "relief_dark": "#8E4A2C", "glass_museum": "#9FB9C4",
    "frame_museum": "#C9C2B6", "roof_museum": "#7A4A33", "bronze": "#4A3428", "bronze_light": "#7A5A40",
    "museum_floor": "#EBD9C2", "museum_wood": "#7A4E30", "museum_sign": "#2E2A30", "amphora": "#C46A2E",
    "marble_white": "#F2EFE8", "bone": "#E8DDC4", "bone_dark": "#B9A47E", "geode": "#7A4E9A", "leather_red": "#A8432E",
    "glass_clear": "#DDEFF5", "gravel": "#D9CFBD", "gravel_light": "#EAE2D3", "gravel_dark": "#B3A792",
    "edging_stone": "#9C968C", "slab": "#C9C2B6", "slab_light": "#D8D2C7", "slab_joint": "#857E74", "diamond": "#EAF7FF", "ruby": "#B8142C", "sapphire": "#1D4CB5", "emerald": "#169A57",
    "velvet": "#4A1630", "gold_bright": "#E7B93C", "pearl": "#F4EEE2",
    "plaza": "#A9A49C", "plaza_dark": "#8F8A82", "plaza_light": "#C2BDB4", "bollard": "#9A5B3A",
    # salle de gym
    "gym_tile": "#7A4B33", "gym_tile_dark": "#5E3926", "gym_glass": "#2E3E48", "gym_door": "#1F2A31", "alu": "#B9BEC2",
    "gym_render": "#D9CBB8", "gym_orange": "#E8893A", "poster_cream": "#EFE4D2", "poster_blue": "#3E6E9E",
    "poster_green": "#4E8A4C", "step_tile": "#CFC6B6", "paver_grey": "#A7A29A", "paver_red": "#B05A4A",
    "paver_dark": "#7E7870", "barrel_blue": "#2F6FB5", "gym_rubber": "#3A3D42", "gym_floor_zone": "#4A4E55",
    "screen_blue": "#4FA3E0", "mirror": "#CFE3EC", "gym_window": "#9FC6D6", "rack_grey": "#5E6268",
    # zoo
    "mural_blue": "#4F8FD6", "mural_white": "#F4F2EC", "mural_giraffe": "#E3A64A", "mural_spot": "#6B3A1E",
    "mural_grass": "#4E9A4A", "mural_grass_dark": "#2F6E38", "mural_antelope": "#8A4A2A", "gate_green": "#2F6E4A",
    "zoo_wall": "#E3DCCB", "zoo_sand": "#E2CFA4", "zoo_grass": "#8FBF67", "zoo_water": "#7FC4E4", "net_green": "#9CC9A8",
    "cage_metal": "#3E4A44", "cage_post": "#2F3833", "sign_board": "#2F6E4A", "mud": "#9A8462", "croc_water": "#6FA7A0", "croc_deep": "#3E6E66", "sail_cream": "#EFE3C8",
})
EMISSIVE.update({"neon_red", "neon_green", "neon_purple", "neon_orange", "dance_a", "dance_b", "dance_c", "screen_blue"})
GATES = {}  # lieu -> morceaux exportés à part : battants (le jeu les fait pivoter), toits (masqués en vue coupée)
FIXTURES = {}  # lieu -> éléments fixes qui proposent des actions (bassins : Nager) : [{id, x0, z0, x1, z1}] (m, local)
AMBIENT = {}  # lieu -> ambiances (et AMBIENT["spots"][lieu] : places nommées des habitants) animées par le jeu : [{kind: "music", x, z (m, local), y (hauteur), level}] (notes)
LEVELS = {}  # lieu -> étage praticable : {height, stairs: [...], floors: [[x0, z0, x1, z1]], obstacles: [...]} (m, local)


def fixture_mesh(name, f):
    """Maillage à part d'un élément fixe (exporté seul : le jeu l'entoure au survol) et son repère tourné vers la rue ;
    on le range dans l'entrée FIXTURES de l'élément sous la clé « mesh »."""
    from .common import MeshBuilder
    m = MeshBuilder(name)
    return m, Frame(m, 0.0, 0.0, f.rot)


def _axis(f, dlx, dlz):
    """Direction (cases du jeu, ±x ou ±z) d'un pas (dlx, dlz) dans le repère f."""
    p0, p1 = f.at(0.0, 0.0), f.at(dlx, dlz)
    dx, dz = p1[0] - p0[0], p1[1] - p0[1]
    return (1 if dx > 0.5 else -1 if dx < -0.5 else 0, 1 if dz > 0.5 else -1 if dz < -0.5 else 0)


def dining_set(f, lot, lot_id, lu, lv, level=0, sides=(-1, 1)):
    """Table à manger (2 cases, le long de lx du repère f) et ses chaises du catalogue, deux de chaque côté demandé
    (sides : -1 = côté -lz, +1 = côté +lz), tournées vers elle ; alignées sur la grille du jeu. Ajoutées aux éléments
    fixes du lieu (le jeu les dessine avec leurs modèles ; on s'y assoit pour manger). Renvoie le centre de la table."""
    W, D = lot["w"], lot["d"]
    x, z = f.at(lu, lv)
    gx, gz = x + W / 2, z + D / 2                                               # repère du jeu (cases)
    u, v = _axis(f, 1.0, 0.0), _axis(f, 0.0, 1.0)
    if u[0]:                                                                    # table 2 x 1 (le long de x)
        cx, cz, nx, nz = round(gx) - 1, math.floor(gz), 2, 1
    else:                                                                       # table 1 x 2 (le long de z)
        cx, cz, nx, nz = math.floor(gx), round(gz) - 1, 1, 2

    def rect(x0, z0, sx, sz):
        return {"x0": x0 - W / 2, "z0": z0 - D / 2, "x1": x0 + sx - W / 2, "z1": z0 + sz - D / 2}
    out = FIXTURES.setdefault(lot_id, [])
    out.append({"id": "dining_table", "level": level, "rotation": 0 if u[0] else 1, **rect(cx, cz, nx, nz)})
    face_rot = {(0, 1): 0, (-1, 0): 1, (0, -1): 2, (1, 0): 3}                   # chaise tournée vers (dx, dz)
    for s_ in sides:
        ox, oz = v[0] * s_, v[1] * s_                                           # décalage d'une case vers ce côté
        rot = face_rot[(-ox, -oz)]
        for k in range(2):                                                      # (la table : 1 case d'épaisseur)
            px = cx + (k if u[0] else 0) + ox
            pz = cz + (0 if u[0] else k) + oz
            out.append({"id": "chair", "level": level, "rotation": rot, **rect(px, pz, 1, 1)})
    return cx + nx / 2 - W / 2, cz + nz / 2 - D / 2


def order_counter(f, lot_id, lu, lv, accent, length=1.6):
    """Comptoir de commande d'un restaurant (élément fixe « Commander à manger ») : meuble en bois, plateau clair,
    caisse, présentoir de plats sous cloche, ardoise ; on le sert depuis +lz du repère f (vers la rue)."""
    from .common import MeshBuilder
    from .mobilier import col
    m = MeshBuilder("Comptoir_" + lot_id)
    cf = Frame(m, f.x, f.z, f.rot)
    from . import kenney
    cf.rbox(lu, lv, 0.0, (length, 0.6, 0.95), "wood", 0.02)                       # meuble
    cf.rbox(lu, lv + 0.31, 0.12, (length - 0.1, 0.02, 0.7), col(accent), 0.006)   # bandeau de couleur
    n_sl = int(length / 0.1)
    for q in range(n_sl):                                                         # lattes de la façade
        cf.rbox(lu - length / 2 + (q + 0.5) * length / n_sl, lv + 0.33, 0.06, (length / n_sl - 0.012, 0.02, 0.84),
                "wood", 0.005)
    cf.rbox(lu, lv, 0.95, (length + 0.1, 0.7, 0.05), "white", 0.015)              # plateau
    kenney.model(m, "monitor", *cf.at(lu - length / 2 + 0.3, lv - 0.1), 1.0, f.rot + math.pi)   # caisse (écran côté personnel)
    for k in range(2):                                                            # plats sous cloche de verre
        x_, z_ = cf.at(lu + 0.05 + k * 0.45, lv - 0.05)
        m.cylinder((x_, z_, 1.0), 0.17, 0.02, "white", 24)
        m.blob((x_, z_, 1.02), 0.15, "glass_clear", (1.0, 1.0, 0.7))
        m.cylinder((x_, z_, 1.12), 0.015, 0.03, "rack_metal", 10)
    cf.box(lu + length / 2 - 0.12, lv - 0.2, 1.0, (0.06, 0.06, 0.9), "wood_dark")   # ardoise du jour
    cf.box(lu + length / 2 - 0.12, lv - 0.17, 1.55, (0.5, 0.03, 0.4), "dark")
    cf.box(lu + length / 2 - 0.12, lv - 0.15, 1.85, (0.36, 0.01, 0.04), col(accent))
    rect = _fixture_rect(f, lu - length / 2, lv - 0.35, lu + length / 2, lv + 0.35)
    FIXTURES.setdefault(lot_id, []).append({"id": "restaurant_counter", "rotation": _use_rotation(f, 0.0, 1.0), "mesh": m, **rect})


def _stair_cells(f, lot, lu0, lu1, lv0, lv1, up):
    """Escalier d'un lieu : emprise (repère tourné vers la rue) arrondie aux cases du terrain (centre des cases dedans)
    et sens de la montée (up, repère de rue) ; renvoie les cases (jeu) et l'entrée JSON du moteur."""
    r = _fixture_rect(f, lu0, lv0, lu1, lv1)
    W, D = lot["w"], lot["d"]
    cx0, cx1 = math.ceil(r["x0"] + W / 2 - 0.5), math.floor(r["x1"] + W / 2 - 0.5) + 1
    cz0, cz1 = math.ceil(r["z0"] + D / 2 - 0.5), math.floor(r["z1"] + D / 2 - 0.5) + 1
    p0, p1 = f.at(0.0, 0.0), f.at(*up)
    dx, dz = p1[0] - p0[0], p1[1] - p0[1]
    d = (1 if dx > 0.5 else -1 if dx < -0.5 else 0, 1 if dz > 0.5 else -1 if dz < -0.5 else 0)
    return {"cells": (cx0, cz0, cx1, cz1), "dir": d, "W": W, "D": D,
            "json": {"x0": r["x0"], "z0": r["z0"], "x1": r["x1"], "z1": r["z1"], "dir": list(d)}}


def _draw_stair(b, stair, height, tread, stringer, rail):
    """Marches d'un escalier de lieu sur ses cases (repère du jeu, centré sur la parcelle), deux marches par case."""
    cx0, cz0, cx1, cz1 = stair["cells"]
    dx, dz = stair["dir"]
    W, D = stair["W"], stair["D"]
    along_x = dx != 0
    length = (cx1 - cx0) if along_x else (cz1 - cz0)
    steps = length * 2
    rise = height / steps
    for k in range(steps):
        t = (k + 0.5) / steps
        if along_x:
            u = (cx0 + t * length) if dx > 0 else (cx1 - t * length)
            x, z = u - W / 2, (cz0 + cz1) / 2 - D / 2
            b.box((x, z, k * rise), (0.5, cz1 - cz0 - 0.1, rise + 0.02), stringer)
            b.box((x, z, (k + 1) * rise - 0.04), (0.52, cz1 - cz0 - 0.05, 0.05), tread)
        else:
            v = (cz0 + t * length) if dz > 0 else (cz1 - t * length)
            x, z = (cx0 + cx1) / 2 - W / 2, v - D / 2
            b.box((x, z, k * rise), (cx1 - cx0 - 0.1, 0.5, rise + 0.02), stringer)
            b.box((x, z, (k + 1) * rise - 0.04), (cx1 - cx0 - 0.05, 0.52, 0.05), tread)
    # Main courante (côté libre) : poteaux en tête et en pied.
    for k in (0, steps - 1):
        t = (k + 0.5) / steps
        if along_x:
            u = (cx0 + t * length) if dx > 0 else (cx1 - t * length)
            x, z = u - W / 2, cz1 - D / 2 - 0.05
        else:
            v = (cz0 + t * length) if dz > 0 else (cz1 - t * length)
            x, z = cx1 - W / 2 - 0.05, v - D / 2
        b.cylinder((x, z, k * rise), 0.03, 1.0, rail, 6)


def _frame(b, lot, city):
    """Repère tourné vers la rue : (Frame, longueur le long de la rue, profondeur)."""
    front = street_side(city, lot)
    length, depth = (lot["d"], lot["w"]) if front[0] != 0.0 else (lot["w"], lot["d"])
    return Frame(b, 0.0, 0.0, facing(front)), Frame(b.flat, 0.0, 0.0, facing(front)), length, depth


def _obstacle(b, f, lx, lz, w, d):
    x, z = f.at(lx, lz)
    rot = f.rot % math.pi
    turned = abs(math.sin(rot)) > 0.5
    b.obstacle(x, z, d if turned else w, w if turned else d)


# ======================================================================== boîte de nuit
def _painted_band(f, lx0, lx1, lz, y0, y1, seed, along=True):
    """Bandeau peint à motifs géométriques : panneaux de couleur bordés de noir et blanc, losanges au centre."""
    rng = rng_for(seed)
    colors = ("paint_orange", "paint_green", "paint_teal", "paint_yellow", "paint_red")
    n = max(1, int(abs(lx1 - lx0) / 2.2))
    step = (lx1 - lx0) / n
    for k in range(n):
        a = lx0 + k * step
        mid = a + step / 2
        c = colors[(k + seed) % len(colors)]
        _flat_panel(f, mid, lz, y0, y1, abs(step) - 0.04, "paint_black", along, 0.0)
        _flat_panel(f, mid, lz, y0 + 0.08, y1 - 0.08, abs(step) - 0.2, "paint_white", along, 0.01)
        _flat_panel(f, mid, lz, y0 + 0.16, y1 - 0.16, abs(step) - 0.36, c, along, 0.02)
        # losanges alternés noir / blanc / couleur au centre du panneau
        h = (y1 - y0) - 0.5
        for j in range(3):
            off = (j - 1) * h * 0.9
            size = h * (0.55 if j == 1 else 0.35)
            color = ("paint_black", rng.choice(("paint_white", "paint_yellow")), "paint_black")[j]
            _diamond(f, mid + off, lz, (y0 + y1) / 2, size, color, along, 0.035)


def _flat_panel(f, lc, lz, y0, y1, width, color, along, out):
    if along:
        f.box(lc, lz + out, y0, (width, 0.02, y1 - y0), color)
    else:
        f.box(lz + out, lc, y0, (0.02, width, y1 - y0), color)


def _diamond(f, lc, lz, yc, size, color, along, out):
    """Losange (carré tourné de 45°) sur la face du bandeau."""
    x, z = f.at(lc, lz + out) if along else f.at(lz + out, lc)
    m = Matrix.Translation(to_blender(x, z, yc)) @ Matrix.Rotation(f.rot + (0.0 if along else math.pi / 2), 4, "Z") \
        @ Matrix.Rotation(math.pi / 4, 4, "Y") @ Matrix.Diagonal((size * 0.7, 0.025, size * 0.7, 1.0))
    f.b._template(_CUBE, m, color)


def _vip_salon(b, f, lx0, lz0, lz1, depth):
    """Salon VIP en alcôve contre le mur : estrade, banquette en U en velours, table basse noire à plateau doré, seau à
    champagne, rideaux de séparation, poteaux dorés à cordon rouge à l'entrée, liseré lumineux violet."""
    lzc, length = (lz0 + lz1) / 2, lz1 - lz0
    f.box(lx0 + depth / 2, lzc, 0.0, (depth, length, 0.18), "vip_floor")
    f.box(lx0 + 0.35, lzc, 0.18, (0.55, length - 0.3, 0.42), "vip_velvet")            # banquette du fond
    f.box(lx0 + 0.12, lzc, 0.6, (0.2, length - 0.3, 0.55), "vip_velvet_dark")        # dossier
    for s_ in (-1, 1):                                                               # retours de la banquette
        z = lzc + s_ * (length / 2 - 0.45)
        f.box(lx0 + 0.9, z, 0.18, (1.1, 0.55, 0.42), "vip_velvet")
        f.box(lx0 + 0.9, z + s_ * 0.22, 0.6, (1.1, 0.12, 0.4), "vip_velvet_dark")
        f.box(lx0 + depth / 2, lzc + s_ * (length / 2 - 0.04), 0.18, (depth, 0.08, 2.9), "vip_curtain")   # rideau
        for k in range(5):                                                            # plis du rideau
            f.box(lx0 + 0.2 + k * (depth - 0.4) / 4, lzc + s_ * (length / 2 - 0.1), 0.18, (0.08, 0.05, 2.9), "vip_velvet_dark")
    f.box(lx0 + 1.25, lzc, 0.18, (0.7, 1.1, 0.38), "vip_table")
    f.box(lx0 + 1.25, lzc, 0.56, (0.74, 1.14, 0.03), "vip_gold")
    x, z = f.at(lx0 + 1.25, lzc + 0.25)
    f.b.cylinder((x, z, 0.59), 0.11, 0.24, "silver", 12, top_radius=0.13)           # seau à champagne
    f.b.cylinder((x, z, 0.72), 0.035, 0.3, "bottle_green", 8)
    f.box(lx0 + 0.3, lzc, 0.17, (0.04, length - 0.4, 0.02), "neon_purple")         # liseré lumineux
    for s_ in (-1, 1):                                                               # poteaux et cordon
        x, z = f.at(lx0 + depth + 0.05, lzc + s_ * 0.75)
        f.b.cylinder((x, z, 0.0), 0.05, 1.0, "vip_gold", 8)
        f.b.blob((x, z, 1.02), 0.07, "vip_gold")
    f.b.segment_box(f.at(lx0 + depth + 0.05, lzc - 0.75), f.at(lx0 + depth + 0.05, lzc + 0.75), 0.04, 0.04, "vip_curtain", 0.85)


def _speaker(f, lx, lz, y, w, d, h, face):
    """Enceinte : caisson noir, grille, haut-parleurs (grave et aigu) sur la face tournée vers face (+1 : +lz)."""
    f.box(lx, lz, y, (w, d, h), "speaker")
    fz = lz + face * (d / 2 + 0.005)
    f.box(lx, fz, y + 0.05, (w - 0.08, 0.01, h - 0.1), "speaker_grille")
    n = max(1, int(h / 0.55))
    for k in range(n):
        size = min(w, 0.5) * (0.75 if k < n - 1 or n == 1 else 0.4)
        f.box(lx, fz + face * 0.008, y + 0.12 + k * (h - 0.2) / n, (size, 0.01, size), "speaker_cone")


def _club_chair(b, x, z, rot, cushion):
    f = Frame(b, x, z, rot)
    f.box(0, 0, 0.44, (0.44, 0.44, 0.04), "chair_metal")
    f.box(0, 0, 0.48, (0.4, 0.4, 0.05), cushion)
    for lx in (-0.19, 0.19):
        for lz in (-0.19, 0.19):
            f.box(lx, lz, 0.0, (0.03, 0.03, 0.44), "chair_metal")
    f.box(0, -0.2, 0.48, (0.42, 0.03, 0.5), "chair_metal")
    for lx in (-0.1, 0.0, 0.1):
        f.box(lx, -0.2, 0.55, (0.015, 0.035, 0.38), "chair_metal")


def _club_table(b, x, z, rng):
    b.obstacle(x, z, 1.8, 1.8)
    b.cylinder((x, z, 0.0), 0.05, 0.72, "chair_metal", 6)
    b.cylinder((x, z, 0.0), 0.28, 0.03, "chair_metal", 10)
    b.cylinder((x, z, 0.72), 0.42, 0.05, "table_wood", 16)
    for k in range(rng.choice((2, 3, 4))):
        a = k * math.tau / 4 + rng.uniform(-0.2, 0.2)
        _club_chair(b, x + 0.75 * math.sin(a), z + 0.75 * math.cos(a), a + math.pi,
                    rng.choice(("cushion_print", "paint_teal", "paint_yellow", "paint_orange")))


def _tyre_stool(b, x, z, height=2):
    for k in range(height):
        b.cylinder((x, z, k * 0.2), 0.34, 0.2, "tyre_teal", 16)
        b.cylinder((x, z, k * 0.2 + 0.08), 0.35, 0.04, "tyre_dark", 16)
    b.cylinder((x, z, height * 0.2), 0.3, 0.06, "cushion_brown", 16)


def _tyre_group(b, x, z):
    """Coin de tabourets en pneus turquoise autour d'une table basse en pneus (comme sur la photo)."""
    b.obstacle(x, z, 2.3, 2.3)
    _tyre_stool(b, x, z, 2)
    for k in range(4):
        a = k * math.tau / 4 + math.pi / 4
        _tyre_stool(b, x + 0.85 * math.cos(a), z + 0.85 * math.sin(a), 2)


def _pendant(b, x, z, y_top, drop, color):
    """Suspension conique colorée (abat-jour qui brille la nuit)."""
    b.cylinder((x, z, y_top - drop), 0.008, drop, "chair_metal", 4)
    b.cylinder((x, z, y_top - drop - 0.32), 0.3, 0.32, color, 12, top_radius=0.06)
    b.blob((x, z, y_top - drop - 0.32), 0.07, "lamp")


def _potted_palm(b, x, z, rng, size=1.0):
    """Palmier en grand pot noir (les palmiers de la ville, réduits)."""
    b.obstacle(x, z, 0.9 * size, 0.9 * size)
    b.cylinder((x, z, 0.0), 0.38 * size, 0.6 * size, "paint_black", 12, top_radius=0.42 * size)
    add_palm(b, x, z, 0.35 * size, rng)


def boite_de_nuit(collection, lot, city):
    """« L'Orbite » (salle d'après l'image du joueur) : salle sombre aux bandeaux peints à losanges en haut des murs,
    colonnes lumineuses ; bar aux bouteilles violettes et anneaux dorés ; scène du DJ (estrade, enceintes, portique de
    projecteurs, triangle au néon) ; grande piste de danse lumineuse (on y danse) ; banquette en arc derrière un
    garde-corps doré ; salon violet ; bac planté et poufs ; tables aux chaises jaunes ; carré VIP ; tapis rouge et cordons
    à l'entrée ; porte à deux battants sur la rue (le jeu l'ouvre quand quelqu'un arrive)."""
    b = PlaceBuilder("Boite_Orbite")
    rng = rng_for(71)
    FIXTURES["boite-de-nuit"] = []
    f, ff, L, Dp = _frame(b, lot, city)
    hl, hd = L / 2 - 0.3, Dp / 2 - 0.3
    # Sol carrelé (grands carreaux beige, joints).
    ff.box(0.0, 0.0, 0.03, (L - 0.2, Dp - 0.2, 0.03), "club_floor")
    k = -hl
    while k < hl:
        ff.box(k, 0.0, 0.061, (0.02, Dp - 0.3, 0.003), "club_joint")
        k += 0.6
    k = -hd
    while k < hd:
        ff.box(0.0, k, 0.061, (L - 0.3, 0.02, 0.003), "club_joint")
        k += 0.6
    # Murs d'enceinte (blancs), entrée au milieu du mur côté rue. Comme dans une maison, ils suivent le bouton des
    # murs : un soubassement toujours là, et chaque mur (avec ce qui y est accroché) exporté à part, côté « wall »
    # (murs hauts : tous ; vue coupée : ceux tournés vers la caméra s'effacent ; murs bas : aucun).
    from .common import MeshBuilder
    H = 3.0
    H2 = 3.8
    gate = 1.8
    BASE = 0.35
    walls = {}
    for key, (dlx, dlz) in (("fond", (0.0, -1.0)), ("gauche", (-1.0, 0.0)), ("droite", (1.0, 0.0)), ("facade", (0.0, 1.0))):
        mb = MeshBuilder("Orbite_Mur_" + key)
        p0, p1 = f.at(0.0, 0.0), f.at(dlx, dlz)
        walls[key] = (mb, Frame(mb, 0.0, 0.0, f.rot), (round(p1[0] - p0[0], 3), round(p1[1] - p0[1], 3)))
    wfond, wgauche, wdroite, wfacade = (walls[k][1] for k in ("fond", "gauche", "droite", "facade"))
    f.box(0.0, -hd, 0.0, (2 * hl, 0.25, BASE), "club_wall")                    # soubassement
    wfond.box(0.0, -hd, BASE, (2 * hl, 0.25, H2 - BASE), "club_wall")           # fond
    for s, wf in ((-1, wgauche), (1, wdroite)):
        f.box(s * hl, 0.0, 0.0, (0.25, 2 * hd, BASE), "club_wall")
        wf.box(s * hl, 0.0, BASE, (0.25, 2 * hd, H2 - BASE), "club_wall")        # côtés
        lx_ = s * (gate / 2 + (hl - gate / 2) / 2)
        f.box(lx_, hd, 0.0, ((hl - gate / 2), 0.25, BASE), "club_wall")
        wfacade.box(lx_, hd, BASE, ((hl - gate / 2), 0.25, H2 - BASE), "club_wall")  # façade
    wfacade.box(0.0, hd, 2.55, (gate, 0.25, H2 - 2.55), "club_wall")            # linteau de la porte
    _obstacle(b, f, 0.0, -hd, 2 * hl, 0.4)
    for s in (-1, 1):
        _obstacle(b, f, s * hl, 0.0, 0.4, 2 * hd)
        _obstacle(b, f, s * (gate / 2 + (hl - gate / 2) / 2), hd, hl - gate / 2, 0.4)
    # Enseigne de l'entrée (sur la façade) : panneau sombre et anneau lumineux (l'orbite).
    wfacade.box(0.0, hd + 0.15, H - 0.1, (gate + 1.2, 0.1, 0.9), "paint_black")
    for k in range(20):
        a = k * math.tau / 20
        x, z = f.at(0.0 + 0.32 * math.cos(a), hd + 0.22)
        walls["facade"][0].blob((x, z, H + 0.35 + 0.22 * math.sin(a)), 0.04, "neon_purple")
    # ------------------------------------------------ salle (d'après l'image du joueur) : boîte de nuit fermée
    from . import kenney, lettrage
    # Doublage sombre des murs (bas : toujours ; haut : avec son mur).
    f.box(0.0, -hd + 0.14, 0.0, (2 * hl - 0.3, 0.03, BASE), "club_dark_wall")
    wfond.box(0.0, -hd + 0.14, BASE, (2 * hl - 0.3, 0.03, H2 - BASE), "club_dark_wall")
    for s_, wf in ((-1, wgauche), (1, wdroite)):
        f.box(s_ * (hl - 0.14), 0.0, 0.0, (0.03, 2 * hd - 0.3, BASE), "club_dark_wall")
        wf.box(s_ * (hl - 0.14), 0.0, BASE, (0.03, 2 * hd - 0.3, H2 - BASE), "club_dark_wall")
    # Bandeaux peints (panneaux de couleur à losanges) en haut des murs, comme sur l'image : avec leur mur.
    _painted_band(wfond, -hl + 0.2, hl - 0.2, -hd + 0.17, H2 - 1.25, H2 - 0.05, seed=1, along=True)
    _painted_band(wgauche, -hd + 0.2, hd - 0.4, -hl + 0.17, H2 - 1.25, H2 - 0.05, seed=3, along=False)
    _painted_band(wdroite, -hd + 0.2, hd - 0.4, hl - 0.17, H2 - 1.25, H2 - 0.05, seed=4, along=False)
    for k in range(int(2 * hl / 3.0) + 1):                                       # colonnes lumineuses contre les murs
        lx = -hl + 0.4 + k * (2 * hl - 0.8) / int(2 * hl / 3.0)
        f.box(lx, -hd + 0.3, 0.0, (0.35, 0.3, H2 - 1.25), "pillar")
        f.box(lx, -hd + 0.46, 0.2, (0.06, 0.02, H2 - 1.6), "neon_purple")
    # Bar (fond, à gauche) : comptoir sombre à liseré doré, étagères de bouteilles violettes, anneaux lumineux dorés,
    # tabourets violets, néon « verre à cocktail ».
    bx0, bx1 = -hl + 1.2, -hl + 1.2 + min(6.0, hl)
    bz = -hd + 2.0
    m, fm = fixture_mesh("Orbite_Bar", f)
    fm.rbox((bx0 + bx1) / 2, bz - 0.02, 0.0, (bx1 - bx0 - 0.06, 0.62, 0.1), "dj_dark", 0.01)      # socle en retrait
    fm.rbox((bx0 + bx1) / 2, bz, 0.1, (bx1 - bx0, 0.7, 0.98), "club_bar", 0.03)
    for q in range(int((bx1 - bx0) / 0.5)):                                         # façade capitonnée en panneaux
        fm.rbox(bx0 + 0.25 + q * 0.5, bz + 0.36, 0.2, (0.46, 0.03, 0.78), "club_bar", 0.02)
    fm.rbox((bx0 + bx1) / 2, bz, 1.08, (bx1 - bx0 + 0.1, 0.8, 0.05), "bar_top", 0.018)
    fm.rbox((bx0 + bx1) / 2, bz + 0.38, 0.1, (bx1 - bx0, 0.02, 0.05), "vip_gold", 0.006)
    fm.rbox((bx0 + bx1) / 2, bz + 0.46, 0.25, (bx1 - bx0 - 0.2, 0.03, 0.03), "vip_gold", 0.01)   # repose-pieds
    from . import bouteilles
    for i in range(int((bx1 - bx0) / 0.6)):                                       # bouteilles modelées sur le comptoir
        if i % 2:
            x, z = f.at(bx0 + 0.3 + i * 0.6, bz)
            bouteilles.bottle(m, x, z, 1.13, ("champagne", "gin", "whisky", "liqueur")[(i // 2) % 4], 1.1, f.rot)
    f.rbox((bx0 + bx1) / 2, -hd + 0.4, 0.0, (bx1 - bx0, 0.4, 0.9), "club_bar", 0.02)
    f.rbox((bx0 + bx1) / 2, -hd + 0.38, 0.9, (bx1 - bx0 + 0.04, 0.46, 0.04), "bar_top", 0.012)
    for j in range(3):
        f.rbox((bx0 + bx1) / 2, -hd + 0.4, 1.0 + j * 0.5, (bx1 - bx0, 0.35, 0.03), "bar_top", 0.008)
        f.box((bx0 + bx1) / 2, -hd + 0.25, 1.03 + j * 0.5, (bx1 - bx0 - 0.1, 0.02, 0.45), "neon_purple")
        for i in range(int((bx1 - bx0) / 0.18)):                                  # étagères : vraies bouteilles
            x, z = f.at(bx0 + 0.1 + i * 0.18, -hd + 0.42)
            bouteilles.bottle(b, x, z, 1.03 + j * 0.5, bouteilles.BAR_SHELF[(i + j * 3) % len(bouteilles.BAR_SHELF)], 1.0, f.rot)
    _obstacle(b, f, (bx0 + bx1) / 2, bz - 0.7, bx1 - bx0 + 0.2, 2.2)
    FIXTURES["boite-de-nuit"].append({"id": "cocktail_bar", "rotation": _use_rotation(f, 0.0, 1.0), "mesh": m,
                                      **_fixture_rect(f, bx0, bz - 0.4, bx1, bz + 0.4)})
    for k in range(3):                                                           # anneaux lumineux dorés
        x, z = f.at(bx0 + (k + 0.5) * (bx1 - bx0) / 3, bz)
        b.cylinder((x, z, 2.6), 0.01, H2 - 2.6, "chair_metal", 4)
        for q in range(16):
            a = q * math.tau / 16
            b.blob((x + 0.45 * math.cos(a), z + 0.45 * math.sin(a), 2.6), 0.05, "vip_gold")
        b.blob((x, z, 2.58), 0.1, "lamp")
    for i in range(int((bx1 - bx0) / 0.8)):                                       # tabourets violets
        x, z = f.at(bx0 + 0.4 + i * 0.8, bz + 0.75)
        from . import kenney
        kenney.place(b, "furniture-kit", "stoolBar", x, z, 0.0, f.rot, scale=1.9, recolor="club_purple")
    nx = bx1 + 1.0                                                               # néon « verre à cocktail »
    for (u0, v0, u1, v1) in ((-0.3, 2.6, 0.3, 2.6), (-0.3, 2.6, 0.0, 2.25), (0.3, 2.6, 0.0, 2.25), (0.0, 2.25, 0.0, 1.95),
                             (-0.2, 1.95, 0.2, 1.95)):
        lettrage.stroke(walls["fond"][0], wfond, nx + u0, v0, nx + u1, v1, -hd + 0.17, 0.04, 0.02, "neon_purple")
    # Scène du DJ (fond, à droite) : estrade, cabine à façade lumineuse, enceintes, portique de projecteurs, triangle
    # au néon, barres lumineuses.
    sx0, sx1 = hl - 7.0, hl - 0.6
    sxc = (sx0 + sx1) / 2
    f.box(sxc, -hd + 1.3, 0.0, (sx1 - sx0, 2.0, 0.35), "dj_dark")
    f.box(sxc, -hd + 2.31, 0.05, (sx1 - sx0, 0.02, 0.25), "neon_purple")
    f.box(sxc, -hd + 1.6, 0.35, (2.4, 0.7, 1.0), "dj_dark")
    f.box(sxc, -hd + 1.96, 0.45, (2.2, 0.02, 0.8), "dance_c")
    x, z = f.at(sxc, -hd + 1.6)                                                     # la musique joue : notes animées
    AMBIENT["boite-de-nuit"] = [{"kind": "music", "x": round(x, 3), "z": round(z, 3), "y": 1.9, "level": 0}]
    for s_ in (-0.5, 0.5):
        x, z = f.at(sxc + s_, -hd + 1.6)
        b.cylinder((x, z, 1.35), 0.17, 0.03, "chair_metal", 16)
    for s_ in (-1, 1):                                                            # enceintes : on y danse (clic)
        sm, sfm = fixture_mesh("Orbite_Enceinte_%d" % (s_ + 1), f)
        _speaker(sfm, sxc + s_ * 2.4, -hd + 1.2, 0.35, 0.6, 0.6, 2.0, 1)
        FIXTURES["boite-de-nuit"].append({"id": "club_speaker", "rotation": _use_rotation(f, 0.0, 1.0), "mesh": sm,
                                          **_fixture_rect(f, sxc + s_ * 2.4 - 0.3, -hd + 0.9, sxc + s_ * 2.4 + 0.3, -hd + 2.6)})
    x, z = f.at(sxc, -hd + 0.95)                                                    # le DJ, derrière sa cabine
    p0, p1 = f.at(0.0, 0.0), f.at(0.0, 1.0)
    AMBIENT.setdefault("spots", {}).setdefault("boite-de-nuit", {})["dj"] = {
        "x": round(x, 3), "z": round(z, 3), "floor": 0.35, "yaw": round(math.atan2(p1[0] - p0[0], p1[1] - p0[1]), 4)}
    lettrage.stroke(b, f, sxc - 0.8, 1.4, sxc, 2.8, -hd + 0.18, 0.06, 0.02, "dance_c")
    lettrage.stroke(b, f, sxc, 2.8, sxc + 0.8, 1.4, -hd + 0.18, 0.06, 0.02, "dance_c")
    lettrage.stroke(b, f, sxc + 0.8, 1.4, sxc - 0.8, 1.4, -hd + 0.18, 0.06, 0.02, "dance_c")
    for k in range(6):
        f.box(sxc - 1.4 + k * 0.56, -hd + 0.2, 0.4, (0.08, 0.02, 0.8 + 0.25 * (k % 3)), "neon_purple")
    f.box(sxc, -hd + 1.6, H2 - 0.5, (sx1 - sx0 - 0.4, 0.12, 0.12), "chair_metal")   # portique de projecteurs
    for k in range(9):
        x, z = f.at(sx0 + 0.6 + k * (sx1 - sx0 - 1.2) / 8, -hd + 1.6)
        b.cylinder((x, z, H2 - 0.85), 0.11, 0.3, "chair_metal", 8)
        b.blob((x, z, H2 - 0.86), 0.09, ("dance_a", "dance_b", "dance_c")[k % 3])
    _obstacle(b, f, sxc, -hd + 1.3, sx1 - sx0, 2.1)
    # Piste de danse lumineuse (dalles de couleur), bornes lumineuses aux coins.
    m, fm = fixture_mesh("Orbite_Piste", f)
    # (une allée d'un mètre devant l'estrade : on vient danser devant les enceintes)
    px0, px1, pz0, pz1 = sx0 - 0.4, sx1, -hd + 3.6, min(hd - 4.6, -hd + 3.6 + 5.2)
    nx_, nz_ = int((px1 - px0) / 0.6), int((pz1 - pz0) / 0.6)
    for i in range(nx_):
        for j in range(nz_):
            fm.box(px0 + 0.3 + i * 0.6, pz0 + 0.3 + j * 0.6, 0.066, (0.56, 0.56, 0.02),
                   ("dance_a", "dance_b", "dance_c", "neon_purple")[(i * 3 + j * 5) % 4])
    for (u, v) in ((px0, pz0), (px1, pz0), (px0, pz1), (px1, pz1)):
        x, z = f.at(u, v)
        b.cylinder((x, z, 0.0), 0.08, 0.6, "chair_metal", 8)
        b.blob((x, z, 0.65), 0.07, "lamp")
    FIXTURES["boite-de-nuit"].append({"id": "dance_floor", "rotation": _use_rotation(f, 0.0, 1.0), "mesh": m,
                                      **_fixture_rect(f, px0, pz0, px0 + nx_ * 0.6, pz0 + nz_ * 0.6)})
    # Banquette en arc (velours bleu) derrière un garde-corps à lattes, côté gauche ; table basse et bougie.
    cxb, czb = -hl + 2.2, -0.2
    for q in range(9):
        a = math.pi * (0.5 + q / 8)
        x, z = f.at(cxb + 1.2 * math.cos(a) + 0.2, czb + 1.2 * math.sin(a))
        b.box((x, z, 0.0), (0.6, 0.6, 0.42), "club_blue", f.rot + a)
        x2, z2 = f.at(cxb + 1.45 * math.cos(a) + 0.2, czb + 1.45 * math.sin(a))
        b.box((x2, z2, 0.42), (0.6, 0.18, 0.5), "club_blue_dark", f.rot - a + math.pi / 2)
    x, z = f.at(cxb + 0.4, czb)
    b.cylinder((x, z, 0.0), 0.35, 0.45, "vip_table", 14)
    b.blob((x, z, 0.52), 0.05, "lamp")
    for k in range(8):                                                           # garde-corps à lattes dorées
        f.box(cxb + 1.7, czb - 1.4 + k * 0.4, 0.0, (0.06, 0.06, 1.0), "vip_gold")
    f.box(cxb + 1.7, czb, 1.0, (0.08, 3.0, 0.06), "vip_gold")
    _obstacle(b, f, cxb + 0.4, czb, 2.6, 3.0)
    # Salon de devant à gauche : canapés violets en L, deux tables basses, lampes globes, plantes.
    lx0_, lz_ = -hl + 0.6, hd - 2.0
    f.box(lx0_ + 2.2, hd - 0.8, 0.0, (4.0, 0.7, 0.42), "club_purple")
    f.box(lx0_ + 2.2, hd - 0.5, 0.42, (4.0, 0.2, 0.5), "club_purple_dark")
    f.box(lx0_ + 0.35, lz_ - 0.3, 0.0, (0.7, 2.2, 0.42), "club_purple")
    f.box(lx0_ + 0.1, lz_ - 0.3, 0.42, (0.2, 2.2, 0.5), "club_purple_dark")
    for k in range(2):
        x, z = f.at(lx0_ + 1.6 + k * 1.6, lz_ - 0.2)
        b.cylinder((x, z, 0.0), 0.4, 0.42, "vip_table", 14)
        b.blob((x, z, 0.5), 0.05, "lamp")
    x, z = f.at(lx0_ + 0.3, hd - 0.6)
    b.cylinder((x, z, 0.0), 0.05, 0.5, "chair_metal", 6)
    b.blob((x, z, 0.65), 0.16, "lamp")
    _obstacle(b, f, lx0_ + 2.2, lz_ - 0.1, 4.4, 2.6)
    # Au centre : grand bac planté lumineux et poufs ronds.
    x, z = f.at(-1.6, 0.4)
    b.cylinder((x, z, 0.0), 0.7, 0.55, "club_bar", 16)
    b.cylinder((x, z, 0.05), 0.72, 0.04, "vip_gold", 16)
    add_palm(b, x, z, 0.3, rng, base=0.5)
    for k in range(4):
        a = k * math.tau / 4 + 0.4
        x2, z2 = f.at(-1.6 + 1.25 * math.cos(a), 0.4 + 1.25 * math.sin(a))
        b.cylinder((x2, z2, 0.0), 0.34, 0.42, ("tyre_teal", "cushion_brown")[k % 2], 14)
        b.cylinder((x2, z2, 0.1), 0.35, 0.04, "vip_gold", 14)
    _obstacle(b, f, -1.6, 0.4, 3.2, 3.2)
    # Tables et chaises jaunes, bougies.
    for (tx, tz) in ((-4.2, -2.6), (0.4, -2.4), (-4.4, 2.8), (2.0, 2.2)):   # (rien entre la piste et le carré VIP)
        if tz > hd - 3.2 and tx > hl - 7.5:
            continue
        x, z = f.at(tx, tz)
        b.obstacle(x, z, 1.7, 1.7)
        b.cylinder((x, z, 0.0), 0.05, 0.72, "chair_metal", 6)
        b.cylinder((x, z, 0.72), 0.4, 0.05, "vip_table", 16)
        b.blob((x, z, 0.82), 0.05, "lamp")
        for kk in range(4):
            a = kk * math.tau / 4 + 0.6
            _club_chair(b, x + 0.72 * math.sin(a), z + 0.72 * math.cos(a), a + math.pi, "paint_yellow")
    # Carré VIP (devant, à droite) : garde-corps à lattes dorées éclairées, canapés, table basse, champagne, globes,
    # enseigne « VIP ».
    vx0, vx1, vz0, vz1 = hl - 6.8, hl - 0.5, hd - 3.0, hd - 0.4
    ge0, ge1 = vx0 + 0.5, vx0 + 1.7                                               # entrée du carré (côté gauche)
    for u0, u1 in ((vx0, ge0), (ge1, vx1)):
        for k in range(int((u1 - u0) / 0.3)):
            f.box(u0 + 0.15 + k * 0.3, vz0, 0.0, (0.06, 0.06, 0.95), "vip_gold")
        f.box((u0 + u1) / 2, vz0, 0.95, (u1 - u0, 0.08, 0.06), "vip_gold")
        f.box((u0 + u1) / 2, vz0, 0.02, (u1 - u0, 0.1, 0.04), "neon_orange")
        _obstacle(b, f, (u0 + u1) / 2, vz0, u1 - u0, 0.3)
    for u in (ge0, ge1):                                                          # poteaux dorés de l'entrée
        x, z = f.at(u, vz0)
        b.cylinder((x, z, 0.0), 0.06, 1.15, "vip_gold", 10)
        b.blob((x, z, 1.2), 0.08, "vip_gold")
    _obstacle(b, f, vx0, (vz0 + vz1) / 2, 0.3, vz1 - vz0)
    f.box(vx0, (vz0 + vz1) / 2, 0.0, (0.1, vz1 - vz0, 0.95), "club_bar")
    # Banquette (entre deux lampes globes, sans les toucher), table basse devant, à distance (on voit les pieds).
    vc = (vx0 + vx1 + 0.5) / 2                                                    # milieu du carré (après l'entrée)
    sl = vx1 - vx0 - 3.2                                                          # longueur de la banquette
    f.box(vc, vz1 - 0.35, 0.0, (sl, 0.7, 0.42), "vip_velvet")
    f.box(vc, vz1 - 0.1, 0.42, (sl, 0.2, 0.5), "vip_velvet_dark")
    tz_ = vz1 - 1.75
    f.box(vc, tz_, 0.0, (1.6, 0.7, 0.4), "vip_table")
    f.box(vc, tz_, 0.4, (1.64, 0.74, 0.03), "vip_gold")
    _obstacle(b, f, vc, vz1 - 0.35, sl, 0.8)                                      # banquette
    _obstacle(b, f, vc, tz_, 1.7, 0.8)                                            # table basse
    # Places assises de la banquette (habitants de la ville : townies.xml spot) : centre de l'assise, regard vers la salle.
    p0, p1 = f.at(0.0, 0.0), f.at(0.0, -1.0)
    yaw = round(math.atan2(p1[0] - p0[0], p1[1] - p0[1]), 4)
    spots = AMBIENT.setdefault("spots", {}).setdefault("boite-de-nuit", {})
    for name, du in (("vip_1", -0.35), ("vip_2", 0.35)):
        x, z = f.at(vc + du, vz1 - 0.45)
        spots[name] = {"x": round(x, 3), "z": round(z, 3), "seat": 0.42, "yaw": yaw}
    x, z = f.at(vc, tz_)
    b.cylinder((x, z, 0.43), 0.11, 0.24, "silver", 12, top_radius=0.13)
    b.cylinder((x, z, 0.55), 0.035, 0.3, "bottle_green", 8)
    for u in (vc - sl / 2 - 0.45, vc + sl / 2 + 0.45):                           # lampes globes, de part et d'autre
        x, z = f.at(u, vz1 - 0.4)
        b.cylinder((x, z, 0.0), 0.15, 0.6, "vip_table", 10)
        b.blob((x, z, 0.8), 0.2, "lamp")
        b.obstacle(x, z, 0.4, 0.4)
    f.box(vc, vz1 - 0.05, 1.3, (1.6, 0.06, 0.55), "paint_black")
    # Enseigne lisible depuis la salle : écrite dans un repère tourné vers elle (sinon les lettres sont à l'envers).
    rf = Frame(b, *f.at(vc, vz1 - 0.1), f.rot + math.pi)
    lettrage.text(b, rf, 0.0, 0.0, 1.38, "VIP", 0.3, "vip_gold", 0.02)
    _obstacle(b, f, (vx0 + vx1) / 2, (vz0 + vz1) / 2, vx1 - vx0, vz1 - vz0)
    # Entrée : tapis rouge, poteaux dorés à cordon de velours, pupitre d'accueil.
    ff.box(0.0, hd - 1.6, 0.068, (1.4, 3.0, 0.006), "vip_curtain")
    for s_ in (-1, 1):
        for k in range(3):
            x, z = f.at(s_ * 0.95, hd - 0.6 - k * 1.0)
            b.cylinder((x, z, 0.0), 0.05, 1.0, "vip_gold", 8)
            b.blob((x, z, 1.02), 0.07, "vip_gold")
        b.segment_box(f.at(s_ * 0.95, hd - 0.6), f.at(s_ * 0.95, hd - 2.6), 0.04, 0.04, "vip_curtain", 0.85)
    f.box(1.6, hd - 2.6, 0.0, (0.6, 0.5, 1.1), "paint_black")
    f.box(1.6, hd - 2.36, 0.5, (0.4, 0.02, 0.3), "neon_purple")
    _obstacle(b, f, 1.6, hd - 2.6, 0.7, 0.6)
    # Plantes en pots à éclairage montant.
    for (u, v) in ((-hl + 0.7, -hd + 3.2), (-hl + 0.7, hd - 3.2), (hl - 7.4, hd - 0.7),
                   (bx1 + 0.4, -hd + 0.7)):
        x, z = f.at(u, v)
        kenney.place(b, "furniture-kit", "pottedPlant", x, z, 0.04, f.rot, height=1.5)
        b.blob((x, z, 0.1), 0.12, "neon_orange", (1.0, 1.0, 0.4))
        b.obstacle(x, z, 0.6, 0.6)
    # Porte d'entrée : deux battants noirs à liseré lumineux, exportés à part (le jeu les ouvre vers l'intérieur).
    import bpy
    from .common import MeshBuilder
    coll = bpy.data.collections.new("Lieu_boite_porte")
    bpy.context.scene.collection.children.link(coll)
    GATES["boite-de-nuit"] = []
    gx, gz = f.at(0.0, hd)
    leaf_w = gate / 2 - 0.03
    for s_, name in ((-1, "porte_gauche"), (1, "porte_droite")):
        leaf = MeshBuilder("Orbite_" + name)
        lf = Frame(leaf, 0.0, 0.0, f.rot)
        hinge_l = s_ * (gate / 2 - 0.02)
        mid = hinge_l - s_ * leaf_w / 2
        lf.box(mid, hd, 0.02, (leaf_w, 0.08, 2.5), "paint_black")
        lf.box(mid, hd + 0.045, 0.2, (leaf_w - 0.12, 0.01, 2.1), "vip_velvet_dark")      # capitonnage
        lf.box(hinge_l - s_ * (leaf_w - 0.12), hd + 0.06, 1.0, (0.04, 0.05, 0.5), "vip_gold")   # poignée
        lf.box(mid, hd + 0.05, 2.45, (leaf_w, 0.01, 0.03), "neon_purple")                    # liseré lumineux
        obj = leaf.finish(coll)
        hx, hz = f.at(hinge_l, hd)
        inward = (f.at(0.0, hd - 1.0)[0] - gx, f.at(0.0, hd - 1.0)[1] - gz)
        u = (f.at(hinge_l - s_, hd)[0] - hx, f.at(hinge_l - s_, hd)[1] - hz)
        best = None
        for theta in (1.5, -1.5):
            c, sn = math.cos(theta), math.sin(theta)
            rx, rz = u[0] * c + u[1] * sn, -u[0] * sn + u[1] * c
            score = rx * inward[0] + rz * inward[1]
            if best is None or score > best[0]:
                best = (score, theta)
        GATES["boite-de-nuit"].append({"obj": obj, "name": name, "hinge": (hx, hz), "swing": best[1],
                                       "near": (gx + lot["w"] / 2, gz + lot["d"] / 2), "radius": 2.4})
    for key, (mb, _, facing) in walls.items():                                   # murs : suivent le bouton des murs
        GATES["boite-de-nuit"].append({"obj": mb.finish(coll), "name": "mur_" + key, "side": "wall", "facing": facing})
    # Toit plat (morceau « toit » : murs hauts seulement ; vue coupée, murs bas : masqué pour voir dans la salle) :
    # dalle, acrotère, plafond sombre et rangées de spots encastrés, centrale de climatisation sur le toit.
    rm = MeshBuilder("Orbite_Toit")
    rf = Frame(rm, 0.0, 0.0, f.rot)
    rf.box(0.0, 0.0, H2, (2 * hl + 0.25, 2 * hd + 0.25, 0.25), "club_wall")          # dalle
    rf.box(0.0, 0.0, H2 - 0.02, (2 * hl - 0.3, 2 * hd - 0.3, 0.02), "paint_black")    # plafond sombre
    for s_ in (-1, 1):                                                              # acrotère
        rf.box(0.0, s_ * (hd + 0.05), H2 + 0.25, (2 * hl + 0.35, 0.15, 0.35), "club_wall")
        rf.box(s_ * (hl + 0.05), 0.0, H2 + 0.25, (0.15, 2 * hd + 0.35, 0.35), "club_wall")
    for i in range(int(2 * hl / 2.0)):                                              # spots encastrés
        for j in range(int(2 * hd / 2.0)):
            x, z = f.at(-hl + 1.0 + i * 2.0, -hd + 1.0 + j * 2.0)
            rm.blob((x, z, H2 - 0.04), 0.07, ("neon_purple", "lamp")[(i + j) % 2], (1.0, 1.0, 0.35))
    rf.box(hl - 2.0, -hd + 2.0, H2 + 0.25, (1.6, 1.2, 0.9), "chair_metal")         # climatisation
    rf.box(hl - 2.0, -hd + 2.0, H2 + 1.16, (1.2, 0.9, 0.04), "paint_black")
    GATES["boite-de-nuit"].append({"obj": rm.finish(coll), "name": "toit", "side": "roof"})
    b.finish(collection)


# ======================================================================== piscine publique
def _lane_rope(ff, b, f, lx0, lx1, lz, y):
    """Ligne d'eau : flotteurs alternés (jaune, vert, blanc ; rouges près des bords)."""
    n = int((lx1 - lx0) / 0.16)
    for k in range(n):
        lx = lx0 + 0.08 + k * 0.16
        near = lx - lx0 < 1.2 or lx1 - lx < 1.2
        color = "lane_red" if near else ("lane_yellow", "lane_green", "lane_white")[(k // 4) % 3]
        x, z = f.at(lx, lz)
        b.blob((x, z, y), 0.06, color, (1.0, 0.7, 0.7))


def _fixture_rect(f, lx0, lz0, lx1, lz1):
    """Emprise (repère local de la parcelle, axes du jeu) d'un rectangle décrit dans le repère tourné vers la rue."""
    pts = [f.at(lx0, lz0), f.at(lx1, lz0), f.at(lx0, lz1), f.at(lx1, lz1)]
    xs, zs = [p[0] for p in pts], [p[1] for p in pts]
    return {"x0": round(min(xs), 3), "z0": round(min(zs), 3), "x1": round(max(xs), 3), "z1": round(max(zs), 3)}


def _water_rect(f, lot, lx0, lz0, lx1, lz1):
    """Emprise d'un bassin arrondie vers l'extérieur aux cases du jeu (le jeu arrondit les emprises vers l'intérieur) :
    toute l'eau est dans l'élément, et la case du bord où l'on se tient pour plonger est entièrement sur la margelle."""
    r = _fixture_rect(f, lx0, lz0, lx1, lz1)
    hw, hd = lot["w"] / 2, lot["d"] / 2
    out = dict(r)
    # Seulement si le milieu de la case du bord est dans l'eau : sinon la case reste un passage (margelle).
    for key, half, low in (("x0", hw, True), ("z0", hd, True), ("x1", hw, False), ("z1", hd, False)):
        v = r[key] + half
        if low and v - math.floor(v + 1e-3) < 0.5:
            out[key] = round(math.floor(v + 1e-3) - half + 0.05, 3)
        elif not low and math.ceil(v - 1e-3) - v < 0.5:
            out[key] = round(math.ceil(v - 1e-3) - half - 0.05, 3)
    return out


def _coping(f, ff, x0, z0, x1, z1, w=0.4, h=0.16):
    """Margelle d'un bassin : rebord de pierre claire tout autour (légèrement surélevé), frise de carreaux bleus sous
    la ligne d'eau, goulotte sombre."""
    cx, cz, bw, bd = (x0 + x1) / 2, (z0 + z1) / 2, x1 - x0, z1 - z0
    for lz in (z0 - w / 2, z1 + w / 2):
        f.box(cx, lz, 0.0, (bw + 2 * w, w, h), "pool_coping")
        ff.box(cx, lz, h + 0.001, (bw + 2 * w, 0.04, 0.002), "deck_joint")
    for lx in (x0 - w / 2, x1 + w / 2):
        f.box(lx, cz, 0.0, (w, bd, h), "pool_coping")
        ff.box(lx, cz, h + 0.001, (0.04, bd, 0.002), "deck_joint")
    for lz in (z0 + 0.04, z1 - 0.04):                                              # frise de carreaux
        f.box(cx, lz, 0.02, (bw, 0.06, 0.07), "pool_tile")
    for lx in (x0 + 0.04, x1 - 0.04):
        f.box(lx, cz, 0.02, (0.06, bd, 0.07), "pool_tile")


def _swing_toward(f, hinge_l, edge_l, s_, inward_dir):
    """Angle d'ouverture (±) d'un battant pour qu'il pivote vers inward_dir (vecteur du jeu)."""
    hx, hz = f.at(hinge_l, edge_l)
    u = (f.at(hinge_l - s_, edge_l)[0] - hx, f.at(hinge_l - s_, edge_l)[1] - hz)
    best = None
    for theta in (1.45, -1.45):
        c, sn = math.cos(theta), math.sin(theta)
        rx, rz = u[0] * c + u[1] * sn, -u[0] * sn + u[1] * c
        score = rx * inward_dir[0] + rz * inward_dir[1]
        if best is None or score > best[0]:
            best = (score, theta)
    return (hx, hz), best[1]


def piscine_publique(collection, lot, city):
    """Piscine publique : grand bassin à couloirs (lignes d'eau, plots de départ, échelles) et pataugeoire, où l'on peut
    nager ; plage carrelée ; tribune à gradins sous un toit bleu sur charpente métallique, avec ses escaliers ; dessous,
    les vestiaires (hommes, femmes : casiers, bancs, douches) ; murs beige à appliques ; portail à deux battants sur la
    rue (le jeu l'ouvre quand quelqu'un arrive). La tribune et son toit sont un morceau à part (masqué en vue coupée,
    pour voir les vestiaires)."""
    import bpy

    from .common import MeshBuilder
    b = PlaceBuilder("Piscine_Publique")
    f, ff, L, Dp = _frame(b, lot, city)
    hl, hd = L / 2 - 0.3, Dp / 2 - 0.3
    coll = bpy.data.collections.new("Lieu_piscine_morceaux")
    bpy.context.scene.collection.children.link(coll)
    GATES["piscine"] = []
    FIXTURES["piscine"] = []
    # Plage carrelée.
    ff.box(0.0, 0.0, 0.03, (L - 0.2, Dp - 0.2, 0.03), "deck_tile")
    k = -hl
    while k < hl:
        ff.box(k, 0.0, 0.061, (0.02, Dp - 0.3, 0.003), "deck_joint")
        k += 0.5
    k = -hd
    while k < hd:
        ff.box(0.0, k, 0.061, (L - 0.3, 0.02, 0.003), "deck_joint")
        k += 0.5
    # ------------------------------------------------ vestiaires (sous la tribune, au fond)
    td, vh, wt = 3.0, 2.6, 0.15
    tz0, tz1 = -hd, -hd + td
    f.box(0.0, tz0 + wt / 2, 0.0, (2 * hl, wt, vh), "stand_beige")                # mur du fond
    f.box(0.0, tz0 + td / 2, 0.0, (wt, td, vh), "stand_beige")                    # cloison hommes | femmes
    _obstacle(b, f, 0.0, tz0 + wt / 2, 2 * hl, 0.3)
    _obstacle(b, f, 0.0, tz0 + td / 2, 0.3, td)
    door_w = 1.1
    for s_ in (-1, 1):
        dx = s_ * 1.0                                                              # porte côté axe : les escaliers des gradins sont aux bouts
        # Façade : deux pans de mur et la porte (ouverture), vitrages hauts, enseigne bleue / rose.
        a0, a1 = s_ * 0.075, dx - s_ * door_w / 2
        a2, a3 = dx + s_ * door_w / 2, s_ * (hl - 0.1)
        for u0, u1 in ((a0, a1), (a2, a3)):
            c, w = (u0 + u1) / 2, abs(u1 - u0)
            f.box(c, tz1 - wt / 2, 0.0, (w, wt, vh), "stand_beige")
            _obstacle(b, f, c, tz1 - wt / 2, w, 0.3)
            for k in range(int(w / 1.6)):
                f.box(min(u0, u1) + 0.8 + k * 1.6, tz1 + 0.005, 1.6, (1.1, 0.02, 0.6), "glass_dark")
        f.box(dx, tz1 - wt / 2, 2.2, (door_w, wt, vh - 2.2), "stand_beige")      # imposte au-dessus de la porte
        f.box(dx, tz1 + 0.02, 2.25, (0.8, 0.02, 0.3), "poster_blue" if s_ < 0 else "lane_red")
        # Intérieur : sol carrelé, casiers contre le mur du fond, banc central, douches au bout, plafonniers.
        x_in0, x_in1 = s_ * 0.2, s_ * (hl - 0.25)
        ff.box((x_in0 + x_in1) / 2, (tz0 + tz1) / 2, 0.065, (abs(x_in1 - x_in0), td - 0.3, 0.005), "pool_edge")
        lockers_end = s_ * (hl - 2.4)
        n_lock = int(abs(lockers_end - x_in0) / 0.45)
        for k in range(n_lock):
            lx = x_in0 + s_ * (0.25 + k * 0.45)
            col_ = "locker" if k % 2 else "locker_b"
            f.rbox(lx, tz0 + 0.42, 0.0, (0.43, 0.48, 0.1), "inox", 0.008)           # socle
            f.rbox(lx, tz0 + 0.4, 0.1, (0.43, 0.5, 1.8), col_, 0.01)                # caisson
            for y_ in (0.13, 1.0):                                                 # deux portes : aérations, poignée,
                f.rbox(lx, tz0 + 0.66, y_, (0.4, 0.02, 0.84), col_, 0.008)          # numéro
                for q in range(4):
                    f.rbox(lx, tz0 + 0.672, y_ + 0.6 + q * 0.045, (0.22, 0.006, 0.018), "inox", 0.003)
                f.rbox(lx + 0.13, tz0 + 0.68, y_ + 0.35, (0.03, 0.025, 0.12), "inox", 0.008)
                f.rbox(lx - 0.1, tz0 + 0.672, y_ + 0.48, (0.08, 0.006, 0.05), "lane_white", 0.003)
        _obstacle(b, f, (x_in0 + lockers_end) / 2, tz0 + 0.42, abs(lockers_end - x_in0), 0.6)
        bc = (x_in0 + lockers_end) / 2
        bl_ = abs(lockers_end - x_in0) * 0.6                                     # banc : lattes sur pieds inox
        for q in range(4):
            f.rbox(bc, tz0 + 1.4 + q * 0.1, 0.4, (bl_, 0.08, 0.04), "wood", 0.01)
        for q in range(max(2, int(bl_ / 1.2) + 1)):
            u_ = bc - bl_ / 2 + 0.15 + q * (bl_ - 0.3) / max(1, int(bl_ / 1.2))
            f.rbox(u_, tz0 + 1.55, 0.0, (0.05, 0.36, 0.4), "inox", 0.01)
        _obstacle(b, f, bc, tz0 + 1.55, abs(lockers_end - x_in0) * 0.6, 0.5)
        sx = s_ * (hl - 1.2)                                                       # douches (trois, avec séparations)
        ff.box(sx, (tz0 + tz1) / 2, 0.07, (2.0, td - 0.4, 0.005), "deck_joint")
        ms, fs = fixture_mesh("Piscine_Douches_%d" % (s_ + 1), f)               # douches à part : contour au survol
        for k in range(3):
            lz = tz0 + 0.55 + k * 0.85
            fs.rbox(s_ * (hl - 0.3), lz, 0.0, (0.1, 0.8, 2.2), "lane_white", 0.01)
            x, z = f.at(s_ * (hl - 0.45), lz)
            ms.cylinder((x, z, 2.0), 0.08, 0.05, "inox", 10)
            fs.box(s_ * (hl - 0.36), lz, 2.0, (0.2, 0.03, 0.03), "inox")
            if k < 2:
                fs.box(s_ * (hl - 0.9), lz + 0.42, 0.0, (1.1, 0.05, 1.9), "glass_dark")
        _obstacle(b, f, s_ * (hl - 0.9), tz0 + 1.3, 1.2, 0.2)
        # Les douches se prennent vraiment (action Se doucher) : un élément fixe couvre les trois cabines ; chacun se
        # tient au milieu d'une cabine libre (« stands » : repère du terrain, cap tourné vers le pommeau).
        p0, p1 = f.at(0.0, 0.0), f.at(s_, 0.0)
        yaw = round(math.atan2(p1[0] - p0[0], p1[1] - p0[1]), 4)
        stands = []
        for k in range(3):
            x, z = f.at(s_ * (hl - 0.85), tz0 + 0.55 + k * 0.85)
            stands.append({"x": round(x, 3), "z": round(z, 3), "yaw": yaw})
        FIXTURES["piscine"].append({"id": "public_shower", "mesh": ms, "stands": stands,
                                    **_fixture_rect(f, s_ * (hl - 1.6), tz0 - 0.1, s_ * (hl - 0.05), tz0 + 2.7)})
        for k in range(2):
            x, z = f.at(s_ * (1.5 + k * 3.5), (tz0 + tz1) / 2)
            b.blob((x, z, vh - 0.08), 0.12, "lamp", (1.0, 1.0, 0.3))
    # ------------------------------------------------ tribune : gradins, toit, charpente (morceau « toit » à part)
    roof = MeshBuilder("Piscine_Tribune")
    rf = Frame(roof, 0.0, 0.0, f.rot)
    rf.box(0.0, (tz0 + tz1) / 2, vh - 0.1, (2 * hl, td, 0.12), "stand_beige")         # plafond des vestiaires
    for r_ in range(5):
        rf.box(0.0, tz1 - 0.3 - r_ * 0.55, vh + r_ * 0.38, (2 * hl, 0.6, 0.38), "stand_step" if r_ % 2 else "stand_beige")
    rf.box(0.0, tz1 - 0.05, vh + 0.95, (2 * hl, 0.04, 0.04), "inox")
    roof_y = 7.0
    for i in range(int(2 * hl / 3.0) + 1):
        x = -hl + 0.3 + i * (2 * hl - 0.6) / max(1, int(2 * hl / 3.0))
        rf.box(x, tz0 + 0.3, vh, (0.3, 0.3, roof_y - vh), "stand_beige")
        rf.box(x, (tz0 + tz1) / 2 + 0.5, roof_y - 0.5, (0.12, td + 1.6, 0.12), "truss")
        rf.box(x, (tz0 + tz1) / 2 + 0.5, roof_y - 0.05, (0.1, td + 1.6, 0.08), "truss")
        for j in range(5):
            rf.box(x, tz0 - 0.3 + j * (td + 1.6) / 4, roof_y - 0.5, (0.06, 0.06, 0.5), "truss")
    rf.box(0.0, (tz0 + tz1) / 2 + 0.5, roof_y, (2 * hl + 0.4, td + 1.8, 0.12), "truss")
    rf.box(0.0, (tz0 + tz1) / 2 + 0.5, roof_y + 0.12, (2 * hl + 0.4, td + 1.8, 0.06), "roof_blue")
    rf.box(0.0, tz1 + 1.4, roof_y - 0.9, (2 * hl + 0.4, 0.06, 1.0), "roof_blue")
    GATES["piscine"].append({"obj": roof.finish(coll), "name": "tribune", "side": "roof"})
    # Escaliers des gradins, aux deux bouts, devant les vestiaires (marches, limons, garde-corps inox).
    steps, rise, run = 13, vh / 13, 0.25
    for s_ in (-1, 1):
        top_x = s_ * (hl - 0.5)
        for k in range(steps):
            lx = top_x - s_ * (steps - 1 - k) * run
            f.box(lx, tz1 + 0.6, 0.0, (run + 0.01, 1.0, (k + 1) * rise), "stand_step")
        x0s = top_x - s_ * (steps - 1) * run
        for side in (tz1 + 0.08, tz1 + 1.12):
            p0, p1 = f.at(x0s, side), f.at(top_x, side)
            b.segment_box(p0, p1, 0.04, 0.04, "inox", 0.9)
        _obstacle(b, f, (x0s + top_x) / 2, tz1 + 0.6, abs(top_x - x0s) + 0.3, 1.1)
    # ------------------------------------------------ grand bassin (4 couloirs) et pataugeoire
    surface = 0.08                                    # même hauteur d'eau que les piscines des villas (nage)
    pz0, pz1 = tz1 + 1.3, hd - 2.4
    px0, px1 = -hl + 1.0, hl - 5.6
    pw, pd = px1 - px0, pz1 - pz0
    f.box((px0 + px1) / 2, (pz0 + pz1) / 2, 0.0, (pw + 0.6, pd + 0.6, 0.075), "pool_edge")
    mp, fp = fixture_mesh("Piscine_Bassin", f)                                  # eau du bassin à part : contour au survol
    fp.box((px0 + px1) / 2, (pz0 + pz1) / 2, 0.07, (pw, pd, 0.008), "pool_deep")
    fp.box((px0 + px1) / 2, (pz0 + pz1) / 2, 0.072, (pw - 0.2, pd - 0.2, 0.008), "pool_water")
    lanes = 4
    for i in range(1, lanes):
        lz = pz0 + i * pd / lanes
        _lane_rope(ff, b, f, px0, px1, lz, surface + 0.02)
    for i in range(lanes):
        lz = pz0 + (i + 0.5) * pd / lanes
        f.box(px0 - 0.35, lz, 0.075, (0.5, 0.5, 0.6), "block")
        f.box(px0 - 0.3, lz, 0.67, (0.55, 0.5, 0.05), "lane_white")
    for x in (px0 + 1.2, px1 - 1.2):
        for s_ in (-0.25, 0.25):
            xx, zz = f.at(x + s_, pz1 + 0.35)
            b.cylinder((xx, zz, 0.075), 0.025, 0.9, "inox", 8)
    _obstacle(b, f, px0 - 0.35, (pz0 + pz1) / 2, 0.6, pd)                       # plots de départ
    _coping(fp, fp, px0, pz0, px1, pz1)                                          # margelle avec l eau : contour au survol
    # On y entre par le grand côté qui longe l'allée (le petit bout donne sur le mur).
    FIXTURES["piscine"].append({"id": "pool", "mesh": mp, "rotation": _use_rotation(f, 0.0, 1.0),
                                **_water_rect(f, lot, px0, pz0, px1, pz1)})
    qx0, qx1, qz0, qz1 = hl - 4.6, hl - 0.8, pz0, pz0 + 3.0
    f.box((qx0 + qx1) / 2, (qz0 + qz1) / 2, 0.0, (qx1 - qx0 + 0.5, qz1 - qz0 + 0.5, 0.075), "pool_edge")
    mq, fq = fixture_mesh("Piscine_Pataugeoire", f)
    fq.box((qx0 + qx1) / 2, (qz0 + qz1) / 2, 0.072, (qx1 - qx0, qz1 - qz0, 0.008), "wading_water")
    _coping(fq, fq, qx0, qz0, qx1, qz1, 0.3, 0.12)
    FIXTURES["piscine"].append({"id": "wading_pool", "mesh": mq, **_water_rect(f, lot, qx0, qz0, qx1, qz1)})   # enfants
    f.box(hl - 2.7, hd - 1.6, 0.0, (3.4, 0.4, 0.6), "pool_edge")                  # muret (comme sur la photo)
    _obstacle(b, f, hl - 2.7, hd - 1.6, 3.4, 0.5)
    # ------------------------------------------------ enceinte, portail, lampadaires
    H = 2.6
    gate = 2.0
    for s_ in (-1, 1):
        f.box(s_ * hl, 0.0, 0.0, (0.25, 2 * hd, H), "stand_beige")
        f.box(s_ * (gate / 2 + (hl - gate / 2) / 2), hd, 0.0, (hl - gate / 2, 0.25, H), "stand_beige")
        _obstacle(b, f, s_ * hl, 0.0, 0.4, 2 * hd)
        _obstacle(b, f, s_ * (gate / 2 + (hl - gate / 2) / 2), hd, hl - gate / 2, 0.4)
        for j in range(3):
            x, z = f.at(s_ * (hl - 0.2), tz1 + 1.5 + j * 2.5)
            b.blob((x, z, 2.2), 0.07, "lamp")
        f.box(s_ * (gate / 2 + 0.15), hd, 0.0, (0.3, 0.4, H + 0.3), "stand_step")    # piliers du portail
    for x in (-hl + 0.6, hl - 0.6):
        xx, zz = f.at(x, hd - 0.8)
        b.cylinder((xx, zz, 0.0), 0.05, 4.5, "truss", 6)
        b.blob((xx, zz, 4.5), 0.15, "lamp")
    gx, gz = f.at(0.0, hd)
    inward = (f.at(0.0, hd - 1.0)[0] - gx, f.at(0.0, hd - 1.0)[1] - gz)
    leaf_w = gate / 2 - 0.03
    for s_, name in ((-1, "portail_gauche"), (1, "portail_droit")):
        leaf = MeshBuilder("Piscine_" + name)
        lf = Frame(leaf, 0.0, 0.0, f.rot)
        hinge_l = s_ * (gate / 2 - 0.02)
        mid = hinge_l - s_ * leaf_w / 2
        for y in (0.08, 1.0, 1.9):
            lf.box(mid, hd, y, (leaf_w, 0.05, 0.06), "truss")
        for k in range(int(leaf_w / 0.12) + 1):
            lf.box(hinge_l - s_ * (0.04 + k * 0.12), hd, 0.08, (0.025, 0.035, 1.88), "truss")
        hinge, swing = _swing_toward(f, hinge_l, hd, s_, inward)
        GATES["piscine"].append({"obj": leaf.finish(coll), "name": name, "hinge": hinge, "swing": swing,
                                 "near": (gx + lot["w"] / 2, gz + lot["d"] / 2), "radius": 2.4})
    # ------------------------------------------------ aménagement de la plage (d'après l'image du joueur)
    from . import kenney, lettrage
    from .common import _cone
    # Jeux de la pataugeoire : champignon fontaine, bouée canard, ballon, frite.
    kx, kz = (qx0 + qx1) / 2 + 0.4, (qz0 + qz1) / 2 - 0.3
    x, z = f.at(kx, kz)
    b.cylinder((x, z, 0.07), 0.08, 0.8, "lane_white", 10)
    b.cylinder((x, z, 0.85), 0.55, 0.25, "lane_red", 16, top_radius=0.1)
    for k in range(6):
        a = k * math.tau / 6
        b.blob((x + 0.3 * math.cos(a), z + 0.3 * math.sin(a), 1.0), 0.06, "lane_white", (1.0, 1.0, 0.4))
    # L'eau qui coule du chapeau (morceaux à part, animés par le jeu : « pulse ») : rideau de filets tout autour du
    # bord, qui ondule ; gerbes qui éclaboussent au pied ; rides qui s'élargissent sur l'eau.
    from .common import MeshBuilder
    curtain = MeshBuilder("Pataugeoire_Rideau")
    for k in range(24):                                                          # filets : du bord du chapeau, en arc
        a = k * math.tau / 24
        steps = 6
        for t in range(steps):                                                   # chute : de plus en plus vers l'extérieur
            u0, u1 = t / steps, (t + 1) / steps
            r0, r1 = 0.55 + 0.14 * u0 * u0, 0.55 + 0.14 * u1 * u1
            h0, h1 = 0.86 - 0.78 * u0, 0.86 - 0.78 * u1
            rm, hm = (r0 + r1) / 2, (h0 + h1) / 2
            curtain.blob((x + rm * math.cos(a), z + rm * math.sin(a), hm), 0.014 + 0.006 * u0, "pool_foam",
                         (1.0, 1.0, (h0 - h1) / (0.028 + 0.012 * u0)))
    GATES["piscine"].append({"obj": curtain.finish(coll), "name": "rideau_eau", "side": "decor",
                             "pulse": (x, 0.85, z), "amp": (0.05, 0.04, 0.05), "period": 0.45, "phase": 0.0})
    splash = MeshBuilder("Pataugeoire_Gerbes")
    for k in range(10):
        a = k * math.tau / 10 + 0.3
        splash.blob((x + 0.68 * math.cos(a), z + 0.68 * math.sin(a), 0.1), 0.05, "pool_foam", (1.0, 1.0, 0.8))
    GATES["piscine"].append({"obj": splash.finish(coll), "name": "gerbes", "side": "decor",
                             "pulse": (x, 0.07, z), "amp": (0.08, 0.5, 0.08), "period": 0.6, "phase": 1.0})
    for r_, (radius, ph) in enumerate(((0.7, 0.0), (0.9, 1.6))):
        ring = MeshBuilder("Pataugeoire_Rides_%d" % r_)
        for k in range(24):
            a = k * math.tau / 24
            ring.blob((x + radius * math.cos(a), z + radius * math.sin(a), 0.072), 0.035, "pool_foam", (1.4, 1.4, 0.12))
        GATES["piscine"].append({"obj": ring.finish(coll), "name": "rides_%d" % r_, "side": "decor",
                                 "pulse": (x, 0.07, z), "amp": (0.18, 0.0, 0.18), "period": 1.4, "phase": ph})
    x, z = f.at(qx0 + 0.9, qz1 - 0.8)                                             # bouée canard
    for k in range(12):
        a = k * math.tau / 12
        b.blob((x + 0.28 * math.cos(a), z + 0.28 * math.sin(a), 0.12), 0.1, "lane_yellow")
    b.blob((x, z + 0.32, 0.3), 0.11, "lane_yellow")
    b.blob((x, z + 0.43, 0.29), 0.05, "paint_orange", (1.0, 1.0, 0.6))
    x, z = f.at(qx1 - 0.7, qz1 - 0.6)                                             # ballon
    b.blob((x, z, 0.22), 0.17, "lane_white")
    b.blob((x, z, 0.24), 0.172, "lane_red", (0.35, 1.0, 1.0))
    b.segment_box(f.at(qx0 + 1.6, qz1 - 0.4), f.at(qx0 + 2.6, qz1 - 0.9), 0.08, 0.08, "paint_teal", 0.08)   # frite
    # Coin transats (à côté de la pataugeoire) : transats blancs à serviettes, parasols, guéridons, jardinières.
    lz0, lz1 = qz1 + 1.0, hd - 2.4
    lounge_x0 = px1 + 1.8

    def lounger(lx, lz, towel):
        from . import kenney                                                      # transat (dossier vers -lz), serviette
        kenney.model(b, "sun_lounger", *f.at(lx, lz), 0.0, f.rot, recolor=towel)
        _obstacle(b, f, lx, lz, 0.7, 2.0)
    if lz1 - lz0 > 2.0:
        n = max(1, int((hl - 0.6 - lounge_x0) / 0.9))
        for k in range(n):
            lx = lounge_x0 + 0.45 + k * 0.9
            if k % 3 == 2:                                                        # parasol et guéridon
                x_, z_ = f.at(lx, (lz0 + lz1) / 2)
                from . import kenney
                b.cylinder((x_, z_, 0.0), 0.3, 0.04, "inox", 24)                  # guéridon (mât du parasol au centre)
                b.cylinder((x_, z_, 0.42), 0.32, 0.03, "lane_white", 28)
                kenney.model(b, "parasol", x_, z_, 0.0, f.rot, 0.92, recolor="parasol_cream")
                for j in range(2):
                    b.cylinder((x_ + 0.08 * j, z_, 0.45), 0.03, 0.2, "pool_water", 6)
                _obstacle(b, f, lx, (lz0 + lz1) / 2, 0.5, 0.5)
            else:
                lounger(lx, (lz0 + lz1) / 2, ("poster_blue", "lane_yellow", "paint_orange")[k % 3])
    # Chaise de maître-nageur au bord du grand bassin (parasol rouge, trousse de secours).
    lgx, lgz = (qx0 + qx1) / 2, qz1 + 1.6                                    # sur la plage, sous la pataugeoire (hors des allées)
    for s1 in (-0.3, 0.3):
        for s2 in (-0.3, 0.3):
            x_, z_ = f.at(lgx + s1, lgz + s2)
            b.cylinder((x_, z_, 0.0), 0.04, 1.6, "lane_white", 6)
    f.box(lgx, lgz, 1.6, (0.7, 0.7, 0.08), "lane_white")
    f.box(lgx, lgz + 0.33, 1.68, (0.7, 0.06, 0.6), "lane_white")
    for k in range(4):
        f.box(lgx, lgz - 0.32, 0.3 + k * 0.35, (0.6, 0.06, 0.05), "lane_white")
    x_, z_ = f.at(lgx, lgz)
    b.cylinder((x_, z_, 1.6), 0.025, 1.5, "inox", 6)
    b.cylinder((x_, z_, 2.95), 0.9, 0.3, "lane_red", 12, top_radius=0.05)
    f.box(lgx + 0.6, lgz + 0.5, 0.0, (0.4, 0.3, 0.35), "lane_red")
    f.box(lgx + 0.6, lgz + 0.66, 0.12, (0.06, 0.01, 0.2), "lane_white")
    f.box(lgx + 0.6, lgz + 0.66, 0.19, (0.2, 0.01, 0.06), "lane_white")
    _obstacle(b, f, lgx + 0.2, lgz + 0.1, 1.2, 1.0)
    # Lève-personne (accès handicapé) au bout du bassin et échelles.
    hx, hz = px0 + 0.6, pz1 + 0.55
    x_, z_ = f.at(hx, hz)
    b.cylinder((x_, z_, 0.0), 0.08, 1.4, "inox", 8)
    b.segment_box(f.at(hx, hz), f.at(hx, hz - 0.9), 0.08, 0.08, "inox", 1.35)
    f.box(hx, hz - 0.9, 0.5, (0.5, 0.45, 0.06), "lane_white")
    f.box(hx + 0.6, hz + 0.3, 0.0, (0.5, 0.02, 0.5), "poster_blue")
    _obstacle(b, f, hx, hz, 0.6, 0.6)
    # Mur côté rue (intérieur) : lambris de bois, bouées, horloge, présentoir de planches et frites, étagère de
    # serviettes roulées, appliques, plantes.
    wz = hd - 0.16
    for a0, a1 in ((-hl + 0.3, -gate / 2 - 0.3), (gate / 2 + 0.3, hl - 0.3)):
        for k in range(int((a1 - a0) / 0.2)):
            f.box(a0 + 0.1 + k * 0.2, wz, 0.3, (0.16, 0.03, 1.9), "pool_wood")

    def buoy(lx, y):
        for k in range(16):
            a = k * math.tau / 16
            x_, z_ = f.at(lx + 0.22 * math.cos(a), wz - 0.05)
            b.blob((x_, z_, y + 0.22 * math.sin(a)), 0.07, "lane_red" if (k // 2) % 2 else "lane_white")
    buoy(-hl + 1.0, 1.9)
    buoy(hl - 1.0, 1.9)
    x_, z_ = f.at(-gate / 2 - 1.0, wz - 0.05)                                       # horloge
    m = Matrix.Translation(to_blender(x_, z_, 2.05)) @ Matrix.Rotation(f.rot, 4, "Z") @ Matrix.Rotation(math.pi / 2, 4, "X")
    b._template(_cone(20, 0.3, 0.3, 0.05), m, "lane_white")
    lettrage.stroke(b, f, -gate / 2 - 1.0, 2.05, -gate / 2 - 1.0, 2.25, wz - 0.09, 0.03, 0.01, "paint_black")
    lettrage.stroke(b, f, -gate / 2 - 1.0, 2.05, -gate / 2 - 0.88, 2.05, wz - 0.09, 0.03, 0.01, "paint_black")
    rx_ = -hl + 2.4                                                                 # présentoir de planches
    f.box(rx_, wz - 0.25, 0.0, (1.3, 0.4, 0.9), "pool_wood_dark")
    for k in range(5):
        x_, z_ = f.at(rx_ - 0.5 + k * 0.25, wz - 0.25)
        m = Matrix.Translation(to_blender(x_, z_, 1.15)) @ Matrix.Rotation(f.rot, 4, "Z") @ Matrix.Rotation(0.15, 4, "X") \
            @ Matrix.Diagonal((0.2, 0.05, 0.5, 1.0))
        b._template(_CUBE, m, ("lane_yellow", "lane_red", "poster_blue", "lane_green", "lane_yellow")[k])
    _obstacle(b, f, rx_, wz - 0.25, 1.4, 0.5)
    tx_ = gate / 2 + 1.6                                                            # étagère de serviettes
    f.box(tx_, wz - 0.25, 0.0, (1.2, 0.4, 1.2), "pool_wood_dark")
    for r_ in range(2):
        for k in range(4):
            x_, z_ = f.at(tx_ - 0.42 + k * 0.28, wz - 0.25)
            b.cylinder((x_, z_, 0.5 + r_ * 0.4), 0.12, 0.32, "poster_blue", 10)
    _obstacle(b, f, tx_, wz - 0.25, 1.3, 0.5)
    for lx in (-hl + 0.6, gate / 2 + 0.7, hl - 0.6):
        x_, z_ = f.at(lx, hd - 0.7)
        kenney.place(b, "furniture-kit", "pottedPlant", x_, z_, 0.04, f.rot, height=1.2)
        b.obstacle(x_, z_, 0.6, 0.6)
    b.finish(collection)


# ======================================================================== musée
def _arc_point(f, cx, cz, r, a):
    return f.at(cx + r * math.cos(a), cz + r * math.sin(a))


def _relief(b, f, cx, cz, r, a, y0, y1, kind):
    """Motif sculpté en relief sur le tambour (une colonne de motif par segment)."""
    x, z = _arc_point(f, cx, cz, r + 0.05, a)
    h = y1 - y0
    if kind == 0:                                    # rainures verticales
        for k in (-0.18, 0.0, 0.18):
            px, pz = _arc_point(f, cx, cz, r + 0.05, a + k / r)
            b.box((px, pz, y0 + 0.1), (0.06, 0.06, h - 0.2), "relief_dark")
    elif kind == 1:                                  # chevrons
        for j in range(int(h / 0.35)):
            off = (0.12 if j % 2 else -0.12) / r
            px, pz = _arc_point(f, cx, cz, r + 0.05, a + off)
            b.box((px, pz, y0 + 0.1 + j * 0.35), (0.22, 0.07, 0.16), "relief_light")
    elif kind == 2:                                  # pastilles
        for j in range(int(h / 0.45)):
            b.blob((x, z, y0 + 0.25 + j * 0.45), 0.1, "relief_light")
    else:                                            # échelle (barreaux)
        for j in range(int(h / 0.3)):
            p0 = _arc_point(f, cx, cz, r + 0.05, a - 0.2 / r)
            p1 = _arc_point(f, cx, cz, r + 0.05, a + 0.2 / r)
            b.segment_box(p0, p1, 0.06, 0.05, "relief_dark", y0 + 0.12 + j * 0.3)


def _ring(b, f, cx, cz, r, y0, y1, a0, a1, n, color, thick=0.3):
    """Mur courbe (tambour) en n segments, de l'angle a0 à a1."""
    for k in range(n):
        t0, t1 = a0 + (a1 - a0) * k / n, a0 + (a1 - a0) * (k + 1) / n
        b.segment_box(_arc_point(f, cx, cz, r, t0), _arc_point(f, cx, cz, r, t1), thick, y1 - y0, color, y0)


def _fan_palm(b, x, z, rng=None):
    """Arbre du voyageur : grandes feuilles en éventail dans un seul plan sur un court stipe."""
    import random

    import plantes
    rng = rng or random.Random(int(x * 97 + z * 53) & 0xFFFFFF)
    plantes.fan_palm(b, to_blender(x, z), rng, 3.4, rng.uniform(0, math.pi))


def _plinth(f, lx, lz, w, d, h, color, trim=None):
    """Socle de musée mouluré (repère f) : plinthe en retrait, fût aux arêtes adoucies, corniche débordante (dessus à h)."""
    trim = trim or color
    f.rbox(lx, lz, 0.0, (w - 0.04, d - 0.04, 0.08), "relief_dark", 0.01)              # plinthe sombre en retrait
    f.rbox(lx, lz, 0.08, (w, d, 0.05), trim, 0.012)                                   # base moulurée
    f.rbox(lx, lz, 0.13, (w - 0.06, d - 0.06, h - 0.21), color, 0.015)               # fût
    f.rbox(lx, lz, h - 0.08, (w + 0.02, d + 0.02, 0.04), trim, 0.012)                # gorge
    f.rbox(lx, lz, h - 0.04, (w + 0.06, d + 0.06, 0.04), trim, 0.014)                # corniche


def _stanchions(b, f, corners, sag=0.12, post="vip_gold", rope="velvet", closed=True):
    """Poteaux (pied rond, boule) reliés par un cordon qui pend entre eux (boucle fermée, ou ligne si closed=False)."""
    from .publics import _line3d
    pts = [f.at(u, v) for u, v in corners]
    for x, z in pts:
        b.cylinder((x, z, 0.0), 0.14, 0.03, post, 20)
        b.cylinder((x, z, 0.03), 0.022, 0.86, post, 12)
        b.blob((x, z, 0.92), 0.04, post)
    for (xa, za), (xb, zb) in zip(pts, pts[1:] + (pts[:1] if closed else [])):
        n = 6
        prev = None
        for k in range(n + 1):
            t = k / n
            p = (xa + (xb - xa) * t, za + (zb - za) * t, 0.86 - sag * 4 * t * (1 - t))
            if prev:
                _line3d(b, prev, p, 0.018, rope, 6)
            prev = p


# ---- Objets précieux des vitrines du musée (or, diamants, pierres) ; y : dessus du velours.
def _gem(m, x, z, y, r, color):
    """Pierre taillée : couronne et culasse en pointe, huit facettes."""
    m.cylinder((x, z, y), r, r * 0.55, color, 8, top_radius=r * 0.55)
    m.cylinder((x, z, y - r * 0.9), 0.001, r * 0.9, color, 8, top_radius=r)


def _jewel_crown(m, x, z, y, small=False):
    """Couronne royale : bandeau d'or, fleurons, rubis, saphirs, émeraudes et diamants, perles, arceaux, sur un coussin."""
    k = 0.75 if small else 1.0
    m.cylinder((x, z, y), 0.2 * k, 0.07, "velvet", 16, top_radius=0.18 * k)                # coussin
    m.cylinder((x, z, y + 0.07), 0.13 * k, 0.09 * k, "gold_bright", 20, top_radius=0.135 * k)
    for i in range(8):
        a = i * math.tau / 8
        px, pz = x + 0.13 * k * math.cos(a), z + 0.13 * k * math.sin(a)
        m.cylinder((px, pz, y + 0.07 + 0.09 * k), 0.025 * k, 0.09 * k, "gold_bright", 6, top_radius=0.003)   # fleuron
        m.blob((px, pz, y + 0.07 + 0.19 * k), 0.012 * k, "pearl")
        _gem(m, x + 0.137 * k * math.cos(a + 0.39), z + 0.137 * k * math.sin(a + 0.39), y + 0.07 + 0.045 * k, 0.018 * k,
             ("ruby", "sapphire", "emerald", "diamond")[i % 4])
    for i in range(4):                                                                   # arceaux
        a = i * math.pi / 4
        for t in range(7):
            u = -1 + t / 3
            px, pz = x + 0.12 * k * u * math.cos(a), z + 0.12 * k * u * math.sin(a)
            m.blob((px, pz, y + 0.16 * k + 0.1 * k * math.sqrt(max(0.0, 1 - u * u))), 0.012 * k, "gold_bright")
    m.blob((x, z, y + 0.29 * k), 0.025 * k, "gold_bright")
    _gem(m, x, z, y + 0.35 * k, 0.025 * k, "diamond")


def _jewel_necklace(m, x, z, y):
    """Collier de diamants sur un buste de velours : rivière de pierres serties d'or, pendentif émeraude."""
    m.cylinder((x, z, y), 0.09, 0.25, "velvet", 12, top_radius=0.06)                       # cou
    m.blob((x, z + 0.02, y + 0.1), 0.17, "velvet", (1.0, 0.55, 0.8))                       # épaules
    for i in range(15):
        a = math.pi * (0.1 + 0.8 * i / 14)
        px, pz = x + 0.11 * math.cos(a), z + 0.04 + 0.08 * math.sin(a)
        _gem(m, px, pz, y + 0.2 - 0.06 * math.sin(a), 0.014, "diamond")
        m.blob((px, pz, y + 0.205 - 0.06 * math.sin(a)), 0.007, "gold_bright")
    _gem(m, x, z + 0.13, y + 0.1, 0.03, "emerald")


def _jewel_scepter(m, x, z, y):
    """Sceptre d'or couché sur deux supports : hampe ciselée, globe serti, gros diamant au sommet."""
    for s_ in (-0.2, 0.2):
        m.cylinder((x + s_, z, y), 0.03, 0.06, "gold_bright", 8)
    for t in range(14):
        m.blob((x - 0.3 + t * 0.045, z, y + 0.09), 0.018 if t % 3 else 0.024, "gold_bright", (1.3, 1.0, 1.0))
    m.blob((x + 0.34, z, y + 0.09), 0.05, "gold_bright")
    for i in range(6):
        a = i * math.tau / 6
        _gem(m, x + 0.34 + 0.015 * math.cos(a), z + 0.05 * math.sin(a), y + 0.09 + 0.05 * math.cos(a), 0.012,
             ("ruby", "sapphire")[i % 2])
    _gem(m, x + 0.42, z, y + 0.11, 0.035, "diamond")


def _jewel_diamond(m, x, z, y):
    """Le grand diamant : pierre taillée sur un pied d'or, entourée de petits brillants."""
    m.cylinder((x, z, y), 0.08, 0.04, "gold_bright", 16, top_radius=0.06)
    m.cylinder((x, z, y + 0.04), 0.02, 0.2, "gold_bright", 8)
    m.cylinder((x, z, y + 0.24), 0.05, 0.03, "gold_bright", 12, top_radius=0.07)
    _gem(m, x, z, y + 0.37, 0.09, "diamond")
    for i in range(8):
        a = i * math.tau / 8
        _gem(m, x + 0.2 * math.cos(a), z + 0.2 * math.sin(a), y + 0.03, 0.015, "diamond")


def _jewel_coins(m, x, z, y):
    """Trésor : coffret d'or ouvert, pièces d'or en piles, quelques pierres."""
    m.box((x - 0.12, z, y), (0.24, 0.16, 0.12), "gold_bright")
    m.box((x - 0.12, z - 0.09, y + 0.12), (0.24, 0.02, 0.14), "gold_bright")
    for q in range(6):
        m.cylinder((x - 0.17 + (q % 3) * 0.05, z - 0.03 + (q // 3) * 0.06, y + 0.12), 0.022, 0.01, "vip_gold", 10)
    for p in range(4):
        for h in range(2 + p):
            m.cylinder((x + 0.12 + (p % 2) * 0.07, z - 0.08 + (p // 2) * 0.12, y + h * 0.012), 0.03, 0.011, "gold_bright", 12)
    for i, col in enumerate(("ruby", "emerald", "diamond", "sapphire")):
        _gem(m, x - 0.2 + i * 0.12, z + 0.17, y + 0.02, 0.016, col)


def _jewel_egg(m, x, z, y):
    """Œuf précieux : coquille d'émail bleu sur pied d'or, résille d'or, diamants."""
    m.cylinder((x, z, y), 0.07, 0.03, "gold_bright", 12)
    m.cylinder((x, z, y + 0.03), 0.02, 0.06, "gold_bright", 8)
    m.blob((x, z, y + 0.2), 0.1, "sapphire", (1.0, 1.0, 1.35))
    for i in range(8):
        a = i * math.tau / 8
        for t in range(5):
            h = -0.9 + t * 0.45
            rr = 0.101 * math.sqrt(max(0.0, 1 - h * h))
            m.blob((x + rr * math.cos(a), z + rr * math.sin(a), y + 0.2 + 0.135 * h), 0.008, "gold_bright")
        _gem(m, x + 0.1 * math.cos(a + 0.4), z + 0.1 * math.sin(a + 0.4), y + 0.2, 0.012, "diamond")
    _gem(m, x, z, y + 0.35, 0.02, "diamond")


def _jewel_bracelets(m, x, z, y):
    """Parure : trois bracelets d'or sertis et une bague au gros diamant, sur des présentoirs de velours."""
    for i in range(3):
        bx = x - 0.18 + i * 0.18
        m.cylinder((bx, z, y), 0.05, 0.1, "velvet", 12)
        for q in range(14):
            a = q * math.tau / 14
            m.blob((bx + 0.055 * math.cos(a), z + 0.055 * math.sin(a), y + 0.07), 0.012, "gold_bright")
        _gem(m, bx, z - 0.058, y + 0.07, 0.015, ("ruby", "diamond", "emerald")[i])
    m.cylinder((x, z + 0.2, y), 0.03, 0.06, "velvet", 10)
    for q in range(10):
        a = q * math.tau / 10
        m.blob((x + 0.025 * math.cos(a), z + 0.2, y + 0.09 + 0.025 * math.sin(a)), 0.006, "gold_bright")
    _gem(m, x, z + 0.2, y + 0.14, 0.022, "diamond")


def _gravel_grounds(b, f, ff, rng, cx, cz, r, hl, hd):
    """Abords du musée : gravier clair ratissé, bordures de pierre, allée dallée (repère f, tambour de centre cx, cz)."""
    ring = r + 2.0                                                                 # anneau de gravier autour

    def tangent(rad, a):
        """Orientation (Blender) de la tangente au cercle de rayon rad, à l'angle a."""
        p1 = f.at(cx + rad * math.cos(a - 0.01), cz + rad * math.sin(a - 0.01))
        p2 = f.at(cx + rad * math.cos(a + 0.01), cz + rad * math.sin(a + 0.01))
        return math.atan2(-(p2[1] - p1[1]), p2[0] - p1[0])
    x0, z0 = f.at(cx, cz)
    b.flat.cylinder((x0, z0, 0.0), ring, 0.064, "gravel", 72)
    for k in range(1, 6):                                                          # cercles ratissés
        rad = r + 0.1 + k * 0.33
        n = int(math.tau * rad / 0.4)
        for i in range(n):
            a = i * math.tau / n
            x, z = f.at(cx + rad * math.cos(a), cz + rad * math.sin(a))
            b.flat.box((x, z, 0.064), (0.42, 0.025, 0.003), "gravel_light", tangent(rad, a))
    n = int(math.tau * ring / 0.5)                                                 # bordure de pierre
    for i in range(n):
        a = (i + 0.5) * math.tau / n
        x, z = f.at(cx + (ring + 0.1) * math.cos(a), cz + (ring + 0.1) * math.sin(a))
        b.box((x, z, 0.0), (0.48, 0.2, 0.1), "edging_stone", tangent(ring + 0.1, a))
    # Parvis devant : du tambour à la rue, encadré de granit.
    fz0, fz1 = cz + r - 0.5, hd - 0.35
    fx0, fx1 = -hl + 0.4, hl - 0.4
    ff.box((fx0 + fx1) / 2, (fz0 + fz1) / 2, 0.035, (fx1 - fx0, fz1 - fz0, 0.03), "gravel")
    for k in range(int((fz1 - fz0) / 0.35)):                                       # lignes ratissées (le long de la rue)
        lz = fz0 + 0.2 + k * 0.35
        for s_ in (-1, 1):
            a0, a1 = (fx0 + 0.2, -1.6) if s_ < 0 else (1.6, fx1 - 0.2)
            ff.box((a0 + a1) / 2, lz, 0.066, (a1 - a0, 0.025, 0.003), "gravel_light")
    for (a, b_, along) in (((fx0 + fx1) / 2, fz1, True), ((fx0 + fx1) / 2, fz0, True), (fx0, (fz0 + fz1) / 2, False),
                           (fx1, (fz0 + fz1) / 2, False)):                         # bandes de granit
        if along:
            f.box(a, b_, 0.0, (fx1 - fx0 + 0.3, 0.3, 0.09), "edging_stone")
        else:
            f.box(a, b_, 0.0, (0.3, fz1 - fz0, 0.09), "edging_stone")
    # Allée dallée : des portes (côté 95°) jusqu'à la rue ; dalles en quinconce, joints sombres, bordures.
    pz0 = cz + r * math.sin(math.radians(95)) - 0.2
    pz = pz0
    row = 0
    while pz < fz1 - 0.1:
        dz = min(0.6, fz1 - 0.1 - pz)
        xs = [-1.5, -0.5, 0.5] if row % 2 == 0 else [-1.5, -0.9, 0.1, 1.1]
        edges = xs + [1.5]
        for e0, e1 in zip(edges, edges[1:]):
            ff.box((e0 + e1) / 2, pz + dz / 2, 0.067, (e1 - e0 - 0.04, dz - 0.04, 0.012),
                   rng.choice(("slab", "slab", "slab_light")))
        pz += 0.6
        row += 1
    ff.box(0.0, (pz0 + fz1) / 2, 0.066, (3.0, fz1 - pz0, 0.004), "slab_joint")
    for s_ in (-1, 1):
        f.box(s_ * 1.6, (pz0 + fz1) / 2, 0.0, (0.15, fz1 - pz0, 0.1), "edging_stone")
    # Gravillons : quelques grains plus sombres et plus clairs, semés régulièrement (texture du gravier).
    for _ in range(1400):
        a, rad = rng.uniform(0, math.tau), rng.uniform(r + 0.05, ring - 0.05)
        x, z = f.at(cx + rad * math.cos(a), cz + rad * math.sin(a))
        b.flat.box((x, z, 0.065), (0.05, 0.04, 0.003), rng.choice(("gravel_dark", "gravel_light")), rng.uniform(0, 3))
    for _ in range(900):
        lx, lz = rng.uniform(fx0 + 0.2, fx1 - 0.2), rng.uniform(fz0 + 0.1, fz1 - 0.2)
        if abs(lx) < 1.7:
            continue
        x, z = f.at(lx, lz)
        b.flat.box((x, z, 0.066), (0.05, 0.04, 0.003), rng.choice(("gravel_dark", "gravel_light")), rng.uniform(0, 3))
    # Bornes lumineuses basses le long de l'allée.
    for k in range(4):
        lz = pz0 + 0.8 + k * (fz1 - pz0 - 1.2) / 3
        for s_ in (-1, 1):
            x, z = f.at(s_ * 1.9, lz)
            b.cylinder((x, z, 0.0), 0.08, 0.55, "edging_stone", 8)
            b.cylinder((x, z, 0.55), 0.07, 0.08, "lamp", 8)


def musee(collection, lot, city):
    """Musée : grand tambour circulaire habillé de reliefs sculptés couleur cuivre (bande vitrée au rez-de-chaussée
    devant, le reste plein et sculpté jusqu'au sol avec des fentes), quatre grandes portes en panneaux sculptés, café
    vitré en porte-à-faux à gauche, parvis en pierre, palmiers, arbres du voyageur, bornes en bois, pelouse."""
    b = PlaceBuilder("Musee")
    rng = rng_for(73)
    f, ff, L, Dp = _frame(b, lot, city)
    hl, hd = L / 2 - 0.3, Dp / 2 - 0.3
    cx, cz, r = 0.6, -1.6, 7.0
    center = f.at(cx, cz)
    # Pelouse ; tout autour du tambour, un anneau de gravier ratissé (cercles concentriques) bordé de pierre ; devant,
    # un parvis de gravier rectangulaire encadré de bandes de granit, traversé par une allée de dalles jusqu'aux portes.
    ff.box(0.0, 0.0, 0.03, (L - 0.2, Dp - 0.2, 0.03), "lawn")
    _gravel_grounds(b, f, ff, rng, cx, cz, r, hl, hd)
    # Tambour : socle, bande vitrée devant au rez-de-chaussée, ailleurs mur plein sculpté (fentes verticales).
    top = 8.4
    glass0, glass1 = math.radians(25), math.radians(150)
    door_a0, door_a1 = math.radians(80), math.radians(110)                # baie d'entrée (les deux portes du milieu)
    _ring(b, f, cx, cz, r - 0.1, 0.0, 0.2, door_a1, door_a0 + math.tau, 44, "relief_dark", 0.6)   # socle (pas devant la baie)
    _ring(b, f, cx, cz, r - 0.4, 0.2, 3.5, glass0, door_a0, 12, "glass_museum", 0.06)
    _ring(b, f, cx, cz, r - 0.4, 0.2, 3.5, door_a1, glass1, 9, "glass_museum", 0.06)
    _ring(b, f, cx, cz, r - 0.4, 3.2, 3.5, door_a0, door_a1, 4, "frame_museum", 0.1)   # linteau
    for k in range(23):                                                   # montants de la bande vitrée
        a = glass0 + (glass1 - glass0) * k / 22
        if door_a0 < a < door_a1:
            continue
        x, z = _arc_point(f, cx, cz, r - 0.36, a)
        b.box((x, z, 0.2), (0.08, 0.08, 3.3), "frame_museum")
    _ring(b, f, cx, cz, r, 0.2, 3.6, glass1, glass0 + math.tau, 34, "copper")
    for k in range(34):
        a = glass1 + (glass0 + math.tau - glass1) * (k + 0.5) / 34
        if k % 6 == 3:
            x, z = _arc_point(f, cx, cz, r + 0.02, a)
            b.box((x, z, 0.6), (0.18, 0.08, 2.8), "relief_dark")
        else:
            _relief(b, f, cx, cz, r, a, 0.4, 3.5, k % 4)
    # Le pourtour bloque le passage, sauf la baie d'entrée.
    n_obs = 56
    for k in range(n_obs):
        a = math.tau * (k + 0.5) / n_obs
        if door_a0 - 0.02 < a < door_a1 + 0.02:
            continue
        x, z = _arc_point(f, cx, cz, r - 0.25, a)
        b.obstacle(x, z, 0.9, 0.9)
    # Tambour haut (en surplomb), sous-face et toiture : morceau à part, masqué en vue coupée pour voir dedans.
    import bpy
    from .common import MeshBuilder
    coll = bpy.data.collections.new("Lieu_musee_morceaux")
    bpy.context.scene.collection.children.link(coll)
    GATES["musee"] = []
    FIXTURES["musee"] = []
    rb = MeshBuilder("Musee_Toit")
    _ring(rb, f, cx, cz, r + 0.2, 3.6, top, 0.0, math.tau, 60, "copper", 0.4)
    for k in range(60):
        _relief(rb, f, cx, cz, r + 0.4, math.tau * (k + 0.5) / 60, 3.9, top - 0.25, (k * 7) % 4)
    rb.cylinder((center[0], center[1], 3.45), r + 0.15, 0.18, "relief_dark", 48)
    rb.cylinder((center[0], center[1], top - 0.3), r, 0.3, "roof_museum", 48)
    GATES["musee"].append({"obj": rb.finish(coll), "name": "toit", "side": "roof"})
    # Salle d'exposition (d'après l'image du joueur) : trois galeries murales (antiquité, sciences naturelles, arts),
    # squelette de dinosaure, statue de marbre, sculpture de bronze, vitrines (pièces d'or, couronne, géode, fossiles),
    # banquettes de cuir, plantes, spots au sol.
    from . import lettrage
    b.cylinder((center[0], center[1], 0.062), r - 0.4, 0.02, "museum_floor", 48)                 # au-dessus de la pelouse

    def toward_center(a, rad):
        """Repère posé sur le cercle (rayon rad, angle a), +lz tourné vers le centre de la salle."""
        x, z = _arc_point(f, cx, cz, rad, a)
        p0, p1 = f.at(cx, cz), f.at(cx - math.cos(a), cz - math.sin(a))
        return Frame(b, x, z, math.atan2(p1[0] - p0[0], p1[1] - p0[1]))

    def exhibit(name, lx, lz, mesh):
        FIXTURES["musee"].append({"id": "museum_exhibit", "mesh": mesh, **_fixture_rect(f, lx - 0.8, lz - 0.8, lx + 0.8, lz + 0.8)})

    def case(k, a, rad, contents):
        """Vitrine sur socle de bois (élément fixe à part) : cloche de verre transparent, fond de velours, arêtes dorées ;
        contents(m, x, z) dessine l'objet précieux exposé (on le voit au travers du verre)."""
        lx, lz = cx + rad * math.cos(a), cz + rad * math.sin(a)
        m, fm = fixture_mesh("Musee_Vitrine_%d" % k, f)
        _plinth(fm, lx, lz, 0.86, 0.86, 0.9, "museum_wood")
        fm.rbox(lx, lz, 0.9, (0.8, 0.8, 0.03), "velvet", 0.008)                       # velours
        for s1 in (-0.4, 0.4):                                                        # montants de laiton fins
            for s2 in (-0.4, 0.4):
                fm.rbox(lx + s1, lz + s2, 0.9, (0.018, 0.018, 0.8), "vip_gold", 0.006)
        for y_ in (0.915, 1.69):                                                      # cadres du bas et du haut
            for s_ in (-0.4, 0.4):
                fm.rbox(lx + s_, lz, y_, (0.02, 0.82, 0.02), "vip_gold", 0.006)
                fm.rbox(lx, lz + s_, y_, (0.82, 0.02, 0.02), "vip_gold", 0.006)
        fm.box(lx, lz, 0.93, (0.79, 0.79, 0.76), "glass_clear")                      # cloche de verre (dessus compris)
        x, z = f.at(lx, lz)
        contents(m, x, z)
        fm.rbox(lx, lz + 0.47, 0.72, (0.3, 0.015, 0.15), "poster_c", 0.004)           # cartel
        exhibit("vitrine", lx, lz, m)

    for name, a, w in (("ANTIQUITÉ", math.radians(195), 2.6), ("SCIENCES NATURELLES", math.radians(270), 4.0),
                       ("ARTS", math.radians(345), 1.8)):
        g = toward_center(a, r - 0.38)
        g.box(0.0, 0.0, 2.55, (w, 0.05, 0.42), "museum_sign")
        lettrage.text(b, g, 0.0, 0.03, 2.65, name, 0.18, "sign_white", 0.015)
        for s_ in (-1, 1):
            x, z = g.at(s_ * (w / 2 + 0.3), 0.05)
            b.blob((x, z, 3.0), 0.08, "lamp", (1.0, 1.0, 0.6))
    # Antiquité : amphores et buste sous vitrines.
    case(0, math.radians(180), r - 1.4, lambda m, x, z: _jewel_crown(m, x, z, 0.93))
    case(1, math.radians(197), r - 1.3, lambda m, x, z: _jewel_necklace(m, x, z, 0.93))
    case(2, math.radians(214), r - 1.4, lambda m, x, z: _jewel_scepter(m, x, z, 0.93))
    # Sciences naturelles : squelette de dinosaure sur estrade, cordon ; ammonite sous vitrine.
    dl, dz_ = cx + (r - 2.6) * math.cos(math.radians(268)), cz + (r - 2.6) * math.sin(math.radians(268))
    m, fm = fixture_mesh("Musee_Dinosaure", f)
    fm.rbox(dl, dz_, 0.0, (3.6, 2.0, 0.24), "museum_wood", 0.02)
    fm.rbox(dl, dz_, 0.24, (3.66, 2.06, 0.06), "relief_dark", 0.015)
    bone = "bone"
    spine = [(-1.6, 1.0), (-1.0, 1.4), (-0.3, 1.6), (0.4, 1.7), (1.0, 1.9), (1.4, 2.3)]
    for (u0, h0), (u1, h1) in zip(spine, spine[1:]):
        p0, p1 = f.at(dl + u0, dz_), f.at(dl + u1, dz_)
        from .publics import _line3d
        _line3d(m, (p0[0], p0[1], h0), (p1[0], p1[1], h1), 0.06, bone, 6)
    x, z = f.at(dl + 1.7, dz_)
    m.blob((x, z, 2.35), 0.25, bone, (1.5, 0.8, 0.9))                              # crâne
    for k in range(6):                                                             # côtes
        u = -0.4 + k * 0.2
        p0 = f.at(dl + u, dz_)
        for s_ in (-0.25, 0.25):
            p1 = f.at(dl + u, dz_ + s_)
            _line3d(m, (p0[0], p0[1], 1.6), (p1[0], p1[1], 1.1), 0.025, bone, 4)
    for s_ in (-0.2, 0.2):                                                         # pattes
        p0, p1, p2 = f.at(dl - 0.4, dz_ + s_), f.at(dl - 0.2, dz_ + s_), f.at(dl - 0.4, dz_ + s_)
        _line3d(m, (p0[0], p0[1], 1.5), (p1[0], p1[1], 0.8), 0.05, bone, 5)
        _line3d(m, (p1[0], p1[1], 0.8), (p2[0], p2[1], 0.3), 0.04, bone, 5)
        p3 = f.at(dl + 0.9, dz_ + s_)
        _line3d(m, (p3[0], p3[1], 1.8), (p3[0], p3[1], 1.4), 0.02, bone, 4)
    _stanchions(b, f, [(dl - 1.9, dz_ - 1.1), (dl + 1.9, dz_ - 1.1), (dl + 1.9, dz_ + 1.1), (dl - 1.9, dz_ + 1.1)])
    _obstacle(b, f, dl, dz_, 4.0, 2.4)
    FIXTURES["musee"].append({"id": "museum_exhibit", "mesh": m, **_fixture_rect(f, dl - 1.9, dz_ - 1.1, dl + 1.9, dz_ + 1.1)})
    case(3, math.radians(300), r - 1.3, lambda m, x, z: _jewel_diamond(m, x, z, 0.93))
    # Arts : quatre tableaux originaux peints à l'huile (tools/art/paint_artworks.py -> assets/art), cadres dorés
    # moulurés, cartels : la ville au crépuscule, un portrait, une nature morte, une toile abstraite.
    from .common import poster
    from . import lettrage as _let
    works = (("ville_crepuscule", 320, 1.5, 1.0), ("portrait_femme", 336, 0.8, 1.04),
             ("corbeille_mangues", 352, 1.2, 0.95), ("rythmes", 8, 0.8, 1.0))
    for k, (image, deg, w, h) in enumerate(works):
        a = math.radians(deg)
        g = toward_center(a, r - 0.36)
        mm, _ = fixture_mesh("Musee_Tableau_%d" % k, f)
        gm2 = Frame(mm, g.x, g.z, g.rot)
        y0 = 1.55 - h / 2                                                             # milieu à hauteur des yeux
        gm2.box(0.0, 0.0, y0 - 0.1, (w + 0.2, 0.05, h + 0.2), "vip_gold")            # cadre
        for s_ in (-1, 1):                                                            # moulures
            gm2.box(s_ * (w / 2 + 0.07), 0.03, y0 - 0.07, (0.05, 0.04, h + 0.14), "gold_bright")
            gm2.box(0.0, 0.03, y0 + (h + 0.03 if s_ > 0 else -0.07), (w + 0.14, 0.04, 0.05), "gold_bright")
        poster(collection, g, 0.0, 0.032, y0, w, h, image, ("art",))                  # la toile
        gm2.box(w / 2 - 0.1, 0.03, y0 - 0.45, (0.22, 0.01, 0.14), "poster_c")         # cartel
        lx, lz = cx + (r - 1.0) * math.cos(a), cz + (r - 1.0) * math.sin(a)
        exhibit("tableau", lx, lz, mm)
    # Centre : sculpture de bronze en volute, statue de marbre (cordons), vitrines (or, couronne, géode, fossiles),
    # banquettes de cuir, plantes sur socles.
    # Sculptures faites avec nos personnages (city/statue_figure) : tournées vers l'entrée.
    from .statue_figure import sculpture_into
    door_x, door_z = _arc_point(f, cx, cz, r, math.radians(95))

    def toward_door(lx, lz):
        x_, z_ = f.at(lx, lz)
        return math.atan2(-(door_x - x_), -(door_z - z_))
    m, fm = fixture_mesh("Musee_Bronze", f)
    _plinth(fm, cx, cz, 0.8, 0.8, 0.9, "marble_white")                           # socle
    fm.rbox(cx, cz, 0.9, (0.9, 0.9, 0.06), "museum_wood", 0.015)
    fm.rbox(cx, cz + 0.39, 0.45, (0.3, 0.015, 0.12), "vip_gold", 0.004)           # plaque
    x, z = f.at(cx, cz)
    # « La Danseuse » (bronze) : une jeune femme en robe à volants, les deux bras levés, la tête vers le ciel.
    sculpture_into(m, x, z, 0.96, 1.75, toward_door(cx, cz), "f_young_adult",
                   ("body.glb", "outfit_toigo_dress_with_tiered_skirt.glb", "hair_elvs_braid_bun.glb"),
                   (("upperarm_r", (-0.45, -0.15, 1.0)), ("lowerarm_r", (-0.15, -0.05, 1.0)), ("hand_r", (0.05, 0.0, 1.0)),
                    ("upperarm_l", (0.45, -0.15, 1.0)), ("lowerarm_l", (0.15, -0.05, 1.0)), ("hand_l", (-0.05, 0.0, 1.0)),
                    ("head", (0.0, 0.25, 1.0)), ("thigh_r", (-0.12, -0.35, -1.0)), ("calf_r", (-0.05, 0.25, -1.0))),
                   "bronze_light")
    exhibit("bronze", cx, cz, m)
    _obstacle(b, f, cx, cz, 0.9, 0.9)
    sl, sz = cx - 3.0, cz - 1.8
    m, fm = fixture_mesh("Musee_Statue", f)
    _plinth(fm, sl, sz, 0.9, 0.9, 0.6, "marble_white")
    fm.rbox(sl, sz + 0.45, 0.28, (0.3, 0.015, 0.12), "vip_gold", 0.004)           # plaque
    x, z = f.at(sl, sz)
    # « Le Conteur » (marbre) : un homme qui raconte, une main ouverte tendue vers son public, l'autre sur le cœur.
    sculpture_into(m, x, z, 0.6, 1.85, toward_door(sl, sz), "m_adult",
                   ("body.glb", "outfit_male_casualsuit03.glb", "hair_short02.glb"),
                   (("upperarm_r", (-0.45, -0.85, -0.1)), ("lowerarm_r", (-0.25, -0.8, 0.45)), ("hand_r", (-0.2, -0.7, 0.5)),
                    ("upperarm_l", (0.2, -0.25, -1.0)), ("lowerarm_l", (-0.6, -0.75, 0.35)), ("hand_l", (-0.8, -0.3, 0.2)),
                    ("head", (-0.1, -0.35, 1.0))),
                   "marble_white")
    _stanchions(b, f, [(sl - 0.7, sz - 0.7), (sl + 0.7, sz - 0.7), (sl + 0.7, sz + 0.7), (sl - 0.7, sz + 0.7)], 0.06)
    exhibit("statue", sl, sz, m)
    _obstacle(b, f, sl, sz, 1.6, 1.6)
    centers = ((math.radians(120) + 0.3, 3.1), (math.radians(160), 3.4), (math.radians(40), 3.0), (math.radians(-20), 3.3))
    contents = (lambda m, x, z: _jewel_coins(m, x, z, 0.93),
                lambda m, x, z: _jewel_crown(m, x, z, 0.93, small=True),
                lambda m, x, z: _jewel_egg(m, x, z, 0.93),
                lambda m, x, z: _jewel_bracelets(m, x, z, 0.93))
    for k, ((a, rad), fn) in enumerate(zip(centers, contents)):
        case(4 + k, a, rad, fn)
    for (dx, dz) in ((-1.8, -0.6), (2.6, 3.2)):                                    # plantes sur socles
        _plinth(f, cx + dx, cz + dz, 0.5, 0.5, 0.5, "marble_white")
        x, z = f.at(cx + dx, cz + dz)
        tropical_at(b, x, z, 0.5, 0.75, rng)
        _obstacle(b, f, cx + dx, cz + dz, 0.6, 0.6)
    # Quatre grandes portes en panneaux sculptés (bas-reliefs) ; celles du milieu s'ouvrent vers l'intérieur.
    for i, lx in enumerate((-2.4, -0.8, 0.8, 2.4)):
        pz = cz + math.sqrt(max(0.0, (r - 0.2) ** 2 - (lx - cx) ** 2))
        moving = i in (1, 2)
        db = MeshBuilder("Musee_porte_%d" % i) if moving else b
        df = Frame(db, 0.0, 0.0, f.rot)
        df.box(lx, pz, 0.2, (1.35, 0.14, 3.2), "bronze")
        for j in range(4):
            yy = 0.5 + j * 0.72
            df.box(lx - 0.25 + 0.5 * ((i + j) % 2), pz + 0.09, yy, (0.42, 0.05, 0.42), "bronze_light")
            fx, fz = f.at(lx + (0.25 if (i + j) % 2 else -0.25), pz + 0.12)
            db.blob((fx, fz, yy + 0.2), 0.12, "bronze_light", (1.0, 0.5, 1.2))
        if moving:
            s_ = -1 if i == 1 else 1
            hinge_l = lx + s_ * 0.67
            hx, hz = f.at(hinge_l, pz)
            gx, gz = f.at(0.0, pz)
            inward = (f.at(0.0, pz - 1.0)[0] - gx, f.at(0.0, pz - 1.0)[1] - gz)
            GATES["musee"].append({"obj": db.finish(coll), "name": "porte_%d" % i, "hinge": (hx, hz),
                                   "swing": _swing_toward(f, hinge_l, pz, s_, inward)[1],
                                   "near": (gx + lot["w"] / 2, gz + lot["d"] / 2), "radius": 2.4})
    # Café vitré en porte-à-faux, à gauche : socle en retrait, cadre cuivre, vitrages, tables blanches.
    kx0, kx1, kz0, kz1 = -hl + 0.6, cx - r + 2.2, cz + 2.6, cz + 6.6
    kw, kd = kx1 - kx0, kz1 - kz0
    kxc, kzc = (kx0 + kx1) / 2, (kz0 + kz1) / 2
    f.box(kxc + 1.0, kzc, 0.0, (kw - 2.0, kd - 1.0, 0.6), "relief_dark")
    f.box(kxc, kzc, 0.6, (kw, kd, 0.2), "copper")
    f.box(kxc, kzc, 3.2, (kw, kd, 0.35), "copper")
    f.box(kx1 - 0.6, kzc, 0.8, (1.2, kd, 2.4), "copper")
    for lz in (kz0 + 0.05, kz1 - 0.05):
        f.box(kxc - 0.6, lz, 0.8, (kw - 1.2, 0.05, 2.4), "glass_museum")
    f.box(kx0 + 0.05, kzc, 0.8, (0.05, kd, 2.4), "glass_museum")
    for k in range(4):
        tx, tz = f.at(kx0 + 1.0 + k * 1.3, kzc)
        b.cylinder((tx, tz, 0.8), 0.04, 0.72, "white", 6)
        b.cylinder((tx, tz, 1.52), 0.32, 0.04, "white", 12)
    _obstacle(b, f, kxc, kzc, kw, kd)
    # Palmiers, arbres du voyageur, bornes en bois.
    for lx, lz, sc in ((-hl + 1.2, hd - 1.0, 1.15), (hl - 1.4, -hd + 1.4, 1.2), (hl - 1.2, hd - 6.5, 1.0), (-hl + 1.3, -hd + 1.6, 1.1)):
        x, z = f.at(lx, lz)
        add_palm(b, x, z, sc, rng)
        b.obstacle(x, z, 0.8, 0.8)
    for lx, lz in ((cx + r + 1.6, cz + 4.6), (cx + r + 2.8, cz + 2.0), (cx + r + 1.2, cz + 1.0)):
        x, z = f.at(lx, lz)
        _fan_palm(b, x, z)
        b.obstacle(x, z, 1.2, 0.6)
    for k in range(7):
        x, z = f.at(hl - 3.6 + k * 0.5, hd - 5.4 - (k % 2) * 0.2)
        b.box((x, z, 0.0), (0.18, 0.18, 0.6 + 0.15 * (k % 3)), "bollard")
    b.finish(collection)


# ======================================================================== salle de gym
def _use_rotation(f, dlx, dlz):
    """Rotation (0..3) d'un élément fixe qu'on aborde depuis la direction (dlx, dlz) du repère tourné vers la rue."""
    p0, p1 = f.at(0.0, 0.0), f.at(dlx, dlz)
    dx, dz = p1[0] - p0[0], p1[1] - p0[1]
    if abs(dz) >= abs(dx):
        return 0 if dz > 0 else 2
    return 3 if dx > 0 else 1


def _treadmill(b, f, lx, lz):
    """Tapis de course tourné vers la façade (+lz) : modèle détaillé gym_treadmill (build_modern_furniture.py)."""
    from . import kenney
    kenney.model(b, "gym_treadmill", *f.at(lx, lz), 0.0, f.rot)


def _mat(f, lx, lz, color):
    f.box(lx, lz, 0.06, (0.9, 1.9, 0.03), color)
    f.box(lx, lz + 0.9, 0.06, (0.9, 0.12, 0.09), color)                    # bout roulé


def _squat_rack(b, f, lx, lz):
    """Cage à squat : modèle détaillé gym_squat_rack (plateforme en bois, montants, crochets, barre chargée devant)."""
    from . import kenney
    kenney.model(b, "gym_squat_rack", *f.at(lx, lz), 0.0, f.rot)


def gym(collection, lot, city):
    """Salle de gym : bâtiment à étage à parement de carreaux bruns (piliers, bandeau d'étage, acrotère), grand vitrage
    sombre à l'étage, entrée vitrée à deux portes sous une enseigne noire (coureur, « FITNESS CLUB »), deux grandes
    affiches (spa, fitness) de part et d'autre, marches carrelées, palmiers en bacs sur le toit, bidon bleu et bac en
    bois, parvis en pavés rouges et gris. On y entre : accueil, tapis de course face à la vitrine, tapis de sol, cage à
    squat, râtelier d'haltères devant les miroirs. L'étage et le toit sont un morceau à part (masqué en vue coupée)."""
    import bpy

    from .common import MeshBuilder
    from . import lettrage
    b = PlaceBuilder("Salle_Gym")
    rng = rng_for(74)
    f, ff, L, Dp = _frame(b, lot, city)
    hl, hd = L / 2 - 0.3, Dp / 2 - 0.3
    x0, x1, zb, zf = -9.0, 9.0, -6.5, 3.5          # bâtiment : façade côté rue en zf
    H1, H = 3.6, 7.2
    wt = 0.25
    coll = bpy.data.collections.new("Lieu_gym_morceaux")
    bpy.context.scene.collection.children.link(coll)
    GATES["gym"] = []
    FIXTURES["gym"] = []
    # Pelouse ; parvis en pavés rouges et gris posés en quinconce.
    ff.box(0.0, 0.0, 0.03, (L - 0.2, Dp - 0.2, 0.02), "lawn")
    ff.box(0.0, (zf + hd) / 2 + 0.2, 0.033, (L - 0.4, hd - zf + 0.4, 0.03), "paver_grey")
    z = zf + 1.6
    row = 0
    while z < hd - 0.1:
        x = -hl + (0.15 if row % 2 else 0.0)
        while x < hl - 0.3:
            if rng.random() < 0.55:
                ff.box(x + 0.15, z, 0.064, (0.27, 0.13, 0.004), rng.choice(("paver_red", "paver_red", "paver_dark")))
            x += 0.3
        z += 0.15
        row += 1
    # ------------------------------------------------ rez-de-chaussée : murs enduits (côtés, fond), sol caoutchouc
    f.box(0.0, zb + wt / 2, 0.0, (x1 - x0, wt, H1), "gym_render")
    _obstacle(b, f, 0.0, zb + wt / 2, x1 - x0, 0.4)
    for xx in (x0 + wt / 2, x1 - wt / 2):
        f.box(xx, (zb + zf) / 2, 0.0, (wt, zf - zb, H1), "gym_render")
        _obstacle(b, f, xx, (zb + zf) / 2, 0.4, zf - zb)
    ff.box(0.0, (zb + zf) / 2, 0.035, (x1 - x0 - 2 * wt, zf - zb - wt, 0.02), "gym_rubber")
    for k in range(1, int(x1 - x0)):                                          # joints des dalles
        ff.box(x0 + k, (zb + zf) / 2, 0.056, (0.015, zf - zb - wt, 0.002), "paint_black")
    ff.box(4.6, -3.4, 0.058, (7.2, 5.4, 0.002), "gym_floor_zone")             # zone libre (tapis, cage)
    # ------------------------------------------------ façade du rez-de-chaussée
    for xx in (x0, -3.0, 3.0, x1):                                            # piliers en carreaux bruns
        f.box(xx, zf, 0.0, (0.6, 0.5, H1), "gym_tile")
        for j in range(int(H1 / 0.3)):
            f.box(xx, zf + 0.26, j * 0.3 + 0.29, (0.6, 0.012, 0.012), "gym_tile_dark")
        _obstacle(b, f, xx, zf, 0.7, 0.6)
    door_w = 2.4                                                              # entrée vitrée : deux portes au centre
    for u0, u1 in ((-2.7, -door_w / 2), (door_w / 2, 2.7)):
        f.box((u0 + u1) / 2, zf - 0.1, 0.0, (u1 - u0, 0.08, H1 - 0.6), "gym_glass")
        _obstacle(b, f, (u0 + u1) / 2, zf - 0.1, u1 - u0, 0.3)
    f.box(0.0, zf - 0.1, 2.6, (door_w, 0.1, H1 - 0.6 - 2.6), "gym_glass")     # imposte
    for xx in (-2.7, -door_w / 2, door_w / 2, 2.7):
        f.box(xx, zf - 0.07, 0.0, (0.07, 0.12, H1 - 0.6), "alu")
    f.box(0.0, zf - 0.07, 2.56, (5.4, 0.12, 0.06), "alu")
    for s_, name in ((-1, "porte_gauche"), (1, "porte_droite")):              # portes (s'ouvrent vers l'intérieur)
        leaf = MeshBuilder("Gym_" + name)
        lf = Frame(leaf, 0.0, 0.0, f.rot)
        hinge_l = s_ * door_w / 2
        mid = hinge_l - s_ * door_w / 4
        lf.box(mid, zf - 0.1, 0.0, (door_w / 2 - 0.04, 0.05, 2.55), "gym_door")
        for y in (0.0, 2.48):
            lf.box(mid, zf - 0.1, y, (door_w / 2 - 0.04, 0.07, 0.07), "alu")
        lf.box(hinge_l - s_ * (door_w / 2 - 0.15), zf - 0.02, 0.8, (0.04, 0.06, 1.0), "alu")   # poignée
        gx, gz = f.at(0.0, zf)
        inward = (f.at(0.0, zf - 1.0)[0] - gx, f.at(0.0, zf - 1.0)[1] - gz)
        hinge, swing = _swing_toward(f, hinge_l, zf - 0.1, s_, inward)
        GATES["gym"].append({"obj": leaf.finish(coll), "name": name, "hinge": hinge, "swing": swing,
                             "near": (gx + lot["w"] / 2, gz + lot["d"] / 2), "radius": 2.2})
    # Affiches sur les pans de mur de part et d'autre : spa à gauche, fitness à droite.
    for side in (-1, 1):
        a0, a1 = (x0 + 0.3, -3.3) if side < 0 else (3.3, x1 - 0.3)
        c, w = (a0 + a1) / 2, a1 - a0
        f.box(c, zf - 0.12, 0.0, (w, 0.15, H1 - 0.1), "gym_render")
        _obstacle(b, f, c, zf - 0.12, w, 0.4)
        bg, ink, accent = ("poster_cream", "poster_blue", "poster_blue") if side < 0 else ("gym_orange", "paint_white", "paint_yellow")
        f.box(c, zf - 0.04, 0.35, (w - 0.3, 0.02, H1 - 0.75), bg)
        f.box(c, zf - 0.025, 0.35, (w - 0.3, 0.01, 0.12), accent)
        if side < 0:                                                          # spa : galets empilés, feuille, texte
            for k, r in enumerate((0.42, 0.34, 0.26)):
                x, z = f.at(c - 1.3, zf - 0.02)
                b.blob((x, z, 0.95 + k * 0.52), r, ("plaza_dark", "plaza", "plaza_light")[k], (1.0, 0.25, 0.42))
            lettrage.stroke(b, f, c - 1.25, 2.6, c - 0.75, 2.95, zf - 0.03, 0.12, 0.03, "poster_green")
            lettrage.text(b, f, c + 0.75, zf - 0.03, 2.0, "SPA", 0.55, ink, 0.03)
            lettrage.text(b, f, c + 0.75, zf - 0.03, 1.45, "MASSAGE", 0.22, ink, 0.03)
            lettrage.text(b, f, c + 0.75, zf - 0.03, 1.1, "SAUNA", 0.22, ink, 0.03)
        else:                                                                 # fitness : coureur, texte
            lettrage.runner(b, f, c - 1.3, zf - 0.03, 0.75, 1.9, ink, 0.03)
            lettrage.text(b, f, c + 0.7, zf - 0.03, 2.1, "FITNESS", 0.36, ink, 0.03)
            lettrage.text(b, f, c + 0.7, zf - 0.03, 1.6, "CARDIO", 0.24, "paint_black", 0.03)
            lettrage.text(b, f, c + 0.7, zf - 0.03, 1.2, "COACHING", 0.24, "paint_black", 0.03)
    # Enseigne au-dessus de l'entrée : panneau noir, coureur, « FITNESS CLUB », liseré orange.
    f.box(0.0, zf + 0.1, H1 - 0.95, (5.4, 0.12, 0.8), "paint_black")
    f.box(0.0, zf + 0.165, H1 - 0.92, (5.2, 0.01, 0.05), "gym_orange")
    lettrage.runner(b, f, -2.1, zf + 0.16, H1 - 0.86, 0.6, "paint_white", 0.025)
    lettrage.text(b, f, 0.35, zf + 0.16, H1 - 0.72, "FITNESS CLUB", 0.36, "paint_white", 0.025)
    # Marches carrelées sur toute la largeur.
    for j in range(3):
        f.box(0.0, zf + 0.45 + j * 0.4, 0.0, (x1 - x0 + 1.2, 0.4, 0.15 * (3 - j)), "step_tile")
    # ------------------------------------------------ intérieur
    from . import kenney
    # Appareils : modèles détaillés (tools/blender/build_modern_furniture.py, GYM), même place que les anciens volumes.
    kenney.model(b, "gym_reception", *f.at(5.2, 1.9), 0.0, f.rot)                # accueil (écran côté personnel)
    _obstacle(b, f, 5.2, 1.9, 2.8, 0.9)
    f.box(x1 - 0.6, -0.5, 0.0, (0.4, 0.4, 1.1), "paint_white")                # fontaine à eau
    b.cylinder((*f.at(x1 - 0.6, -0.5), 1.1), 0.15, 0.4, "glass_museum", 12)
    _obstacle(b, f, x1 - 0.6, -0.5, 0.5, 0.5)
    f.box(-1.0, zb + wt + 0.02, 1.3, (15.0, 0.03, 1.6), "gym_window")         # bandeau de fenêtres du mur du fond
    for k in range(9):
        f.box(-8.5 + k * 1.875, zb + wt + 0.04, 1.3, (0.06, 0.03, 1.6), "paint_black")
    for k in range(16):                                                       # haie et massifs vus par les fenêtres
        x_, z_ = f.at(-8.3 + k * 1.0, zb - 0.6)
        bush_at(b, x_, z_, 0.4, 0.65, rng, squash=1.5)
    for k in range(4):                                                        # tapis de course face à la vitrine
        lx = -7.6 + k * 1.3
        m, fm = fixture_mesh("Gym_Tapis_%d" % k, f)
        _treadmill(m, f, lx, -0.2)
        FIXTURES["gym"].append({"id": "gym_treadmill", "rotation": _use_rotation(f, 0.0, 1.0),   # face à la console
                                "mesh": m, **_fixture_rect(f, lx - 0.6, -1.25, lx + 0.6, 0.85)})
    for lx in (-5.25, -2.75):                                                 # haltères devant les miroirs
        kenney.model(b, "gym_dumbbell_rack", *f.at(lx, zb + 0.75), 0.0, f.rot)
    _obstacle(b, f, -4.0, zb + 0.75, 5.2, 0.8)
    kenney.model(b, "gym_bench", *f.at(1.2, -3.4), 0.0, f.rot)                   # banc de musculation
    _obstacle(b, f, 1.2, -3.4, 0.6, 1.4)
    # Vélos elliptiques et vélos d'appartement (derrière les tapis de course).
    for k, lx in enumerate((-7.6, -6.4)):
        kenney.model(b, "gym_elliptical", *f.at(lx, -3.4), 0.0, f.rot)          # console vers la vitrine
        _obstacle(b, f, lx, -3.4, 0.7, 1.8)
    for k, lx in enumerate((-5.2, -4.3)):
        kenney.model(b, "gym_bike", *f.at(lx, -3.4), 0.0, f.rot + math.pi)      # guidon vers le fond
        _obstacle(b, f, lx, -3.4, 0.6, 1.3)
    # Grand banc de bois au centre (serviette, gourde).
    f.box(-1.6, -1.6, 0.0, (0.6, 2.2, 0.45), "wood")
    f.box(-1.6, -1.2, 0.45, (0.4, 0.3, 0.05), "sign_white")
    x_, z_ = f.at(-1.6, -2.2)
    b.cylinder((x_, z_, 0.45), 0.04, 0.22, "poster_blue", 8)
    _obstacle(b, f, -1.6, -1.6, 0.7, 2.3)
    # Poulie (station de câbles), arbre à disques, banc de développé couché.
    kenney.model(b, "gym_cable_station", *f.at(0.0, zb + wt + 0.95), 0.0, f.rot)
    _obstacle(b, f, 0.0, zb + wt + 0.9, 1.5, 1.2)
    x_, z_ = f.at(1.9, zb + wt + 0.6)
    kenney.model(b, "gym_plate_tree", x_, z_, 0.0, f.rot)
    b.obstacle(x_, z_, 0.6, 0.6)
    kenney.model(b, "gym_bench_press", *f.at(3.4, zb + wt + 1.35), 0.0, f.rot)   # montants contre le fond
    _obstacle(b, f, 3.4, zb + wt + 1.3, 1.8, 1.5)
    # Râtelier de kettlebells, ballons de gym, step, étagère de rouleaux et tapis.
    kenney.model(b, "gym_kettlebell_rack", *f.at(2.8, -0.6), 0.0, f.rot)
    _obstacle(b, f, 2.8, -0.6, 1.4, 0.6)
    for (bxk, bzk, col) in ((6.0, -1.9, "rack_metal"), (6.8, -2.1, "poster_blue")):
        x_, z_ = f.at(bxk, bzk)
        b.blob((x_, z_, 0.36), 0.33, col)
        b.obstacle(x_, z_, 0.7, 0.7)
    f.box(6.4, -0.7, 0.0, (0.9, 0.4, 0.2), "paint_black")
    f.box(6.4, -0.7, 0.2, (0.9, 0.4, 0.03), "lane_red")
    _obstacle(b, f, 6.4, -0.7, 1.0, 0.5)
    f.box(x1 - 0.45, -2.6, 0.0, (0.45, 1.2, 1.4), "wood")
    for k in range(4):
        x_, z_ = f.at(x1 - 0.45, -3.0 + k * 0.27)
        b.cylinder((x_, z_, 0.9), 0.08, 0.45, ("poster_blue", "fruit_purple", "poster_blue", "paint_black")[k], 10)
    _obstacle(b, f, x1 - 0.45, -2.6, 0.6, 1.3)
    for k, c in enumerate(("poster_blue", "poster_blue", "poster_blue")):     # tapis de sol (bleus)
        lx = 2.2 + k * 1.3
        m, fm = fixture_mesh("Gym_Tapis_Sol_%d" % k, f)
        _mat(fm, lx, -2.2, c)
        FIXTURES["gym"].append({"id": "gym_mat", "rotation": _use_rotation(f, 0.0, 1.0),
                                "mesh": m, **_fixture_rect(f, lx - 0.6, -3.25, lx + 0.6, -1.15)})
    m, fm = fixture_mesh("Gym_Cage_Squat", f)                                   # cage à squat
    _squat_rack(m, fm, 6.6, -4.7)
    FIXTURES["gym"].append({"id": "gym_squat_rack", "rotation": _use_rotation(f, 0.0, 1.0),
                            "mesh": m, **_fixture_rect(f, 5.55, -5.75, 7.65, -3.65)})
    bx, bz = f.at(x1 - 1.2, zf + 1.6)                                         # bidon bleu, bac planté
    b.cylinder((bx, bz, 0.0), 0.32, 0.95, "barrel_blue", 14)
    b.obstacle(bx, bz, 0.8, 0.8)
    wx, wz = f.at(x1 - 2.6, zf + 1.7)
    b.box((wx, wz, 0.0), (1.4, 0.8, 0.6), "wood", f.rot)
    for k in range(3):
        px, pz = f.at(x1 - 2.6 + (k - 1) * 0.4, zf + 1.7)
        bush_at(b, px, pz, 0.58, 0.36, rng)
    b.obstacle(wx, wz, 1.5, 1.0)
    # ------------------------------------------------ étage et toit : morceau à part (masqué en vue coupée)
    up = MeshBuilder("Gym_Etage")
    uf = Frame(up, 0.0, 0.0, f.rot)
    for k in range(4):                                                        # plafonniers du rez-de-chaussée
        for j in range(2):
            uf.box(-6.0 + k * 4.0, -4.0 + j * 4.5, H1 - 0.12, (1.2, 0.3, 0.06), "lamp")
    uf.box(0.0, (zb + zf) / 2, H1 - 0.06, (x1 - x0, zf - zb, 0.2), "gym_render")   # plancher de l'étage
    uf.box(0.0, zb + wt / 2, H1, (x1 - x0, wt, H - H1), "gym_render")
    for xx in (x0 + wt / 2, x1 - wt / 2):
        uf.box(xx, (zb + zf) / 2, H1, (wt, zf - zb, H - H1), "gym_render")
    uf.box(0.0, zf - 0.15, H1 + 0.35, (x1 - x0, 0.06, H - H1 - 0.9), "gym_glass")  # vitrage de l'étage
    for k in range(int((x1 - x0) / 1.2) + 1):
        uf.box(x0 + k * 1.2, zf - 0.1, H1 + 0.35, (0.05, 0.06, H - H1 - 0.9), "alu")
    for yy in (H1 + 0.35, H1 + 1.6, H - 0.55):
        uf.box(0.0, zf - 0.1, yy, (x1 - x0, 0.06, 0.05), "alu")
    for xx in (x0, -3.0, 3.0, x1):                                            # piliers (suite)
        uf.box(xx, zf, H1, (0.6, 0.5, H - H1 + 0.3), "gym_tile")
        for j in range(int((H - H1 + 0.3) / 0.3)):
            uf.box(xx, zf + 0.26, H1 + j * 0.3 + 0.29, (0.6, 0.012, 0.012), "gym_tile_dark")
    uf.box(0.0, zf, H1 - 0.1, (x1 - x0 + 0.6, 0.55, 0.55), "gym_tile")       # bandeau d'étage
    uf.box(0.0, zf, H - 0.5, (x1 - x0 + 0.6, 0.55, 0.8), "gym_tile")         # acrotère
    for yy in (H1 + 0.17, H - 0.1):
        uf.box(0.0, zf + 0.28, yy, (x1 - x0 + 0.6, 0.012, 0.012), "gym_tile_dark")
    uf.box(0.0, (zb + zf) / 2, H, (x1 - x0 + 0.2, zf - zb + 0.2, 0.15), "gym_tile_dark")   # toit plat
    for k in range(5):                                                        # palmiers en bacs sur le toit
        lx = x0 + 1.5 + k * (x1 - x0 - 3.0) / 4
        x, z = f.at(lx, zf - 0.9)
        up.box((x, z, H + 0.15), (0.8, 0.8, 0.5), "gym_tile_dark", f.rot)
        add_palm(up, x, z, 0.45, rng, base=H + 0.6, lean=rng.uniform(-0.15, 0.15))
    GATES["gym"].append({"obj": up.finish(coll), "name": "etage", "side": "roof"})
    b.finish(collection)


# ======================================================================== zoo
def _spots(b, f, lx, lz, y0, y1, w, rng, n, color="mural_spot"):
    """Taches (pelage de girafe, de léopard) sur une fresque : petites pastilles sombres."""
    for _ in range(n):
        x, z = f.at(lx + rng.uniform(-w / 2, w / 2), lz)
        b.blob((x, z, rng.uniform(y0, y1)), rng.uniform(0.05, 0.1), color, (1.0, 0.25, 1.0))


def _giraffe_mural(b, f, lx, lz, y, side, rng):
    """Tête et cou de girafe peints sur l'arche (de profil, tournés vers le centre)."""
    s = side
    for j in range(5):                                                        # cou incliné
        f.box(lx - s * j * 0.18, lz, y - 0.9 + j * 0.25, (0.38, 0.02, 0.32), "mural_giraffe")
    f.box(lx - s * 0.95, lz, y + 0.25, (0.75, 0.02, 0.38), "mural_giraffe")    # tête
    f.box(lx - s * 1.35, lz, y + 0.22, (0.25, 0.02, 0.26), "mural_giraffe")    # museau
    for k in (-0.12, 0.08):                                                    # cornes
        f.box(lx - s * 0.75 + k, lz, y + 0.63, (0.05, 0.02, 0.2), "mural_spot")
    _spots(b, f, lx - s * 0.4, lz + 0.015, y - 0.85, y + 0.4, 1.0, rng, 18)
    x, z = f.at(lx - s * 1.05, lz + 0.02)
    b.blob((x, z, y + 0.33), 0.045, "paint_black", (1.0, 0.3, 1.0))           # œil




def _cage(b, f, ff, cx, cz, w, d, height, front_sign, roof=False, ground="zoo_grass", label=""):
    """Cage d'une espèce : sol, barreaux métalliques sur les quatre côtés (montants tous les 2 m, lisses), toit grillagé
    (volière, singes) ; panneau de l'espèce côté allée (front_sign : +1 si l'allée est du côté +lz)."""
    ff.box(cx, cz, 0.04, (w, d, 0.02), ground)
    x0, x1, z0, z1 = cx - w / 2, cx + w / 2, cz - d / 2, cz + d / 2
    for (ax, az), (bx, bz) in (((x0, z0), (x1, z0)), ((x1, z0), (x1, z1)), ((x1, z1), (x0, z1)), ((x0, z1), (x0, z0))):
        length = math.hypot(bx - ax, bz - az)
        n_bar = int(length / 0.16)
        for k in range(n_bar + 1):
            t = k / n_bar
            x, z = f.at(ax + (bx - ax) * t, az + (bz - az) * t)
            b.box((x, z, 0.0), (0.035, 0.035, height), "cage_metal", f.rot)
        for k in range(int(length / 2.0) + 1):
            t = k / max(1, int(length / 2.0))
            x, z = f.at(ax + (bx - ax) * t, az + (bz - az) * t)
            b.box((x, z, 0.0), (0.12, 0.12, height + 0.1), "cage_post", f.rot)
        for y in (0.08, height * 0.5, height - 0.05):
            p0, p1 = f.at(ax, az), f.at(bx, bz)
            b.segment_box(p0, p1, 0.06, 0.06, "cage_post", y)
    if roof:
        for k in range(int(w / 0.5) + 1):
            p0, p1 = f.at(x0 + k * w / int(w / 0.5), z0), f.at(x0 + k * w / int(w / 0.5), z1)
            b.segment_box(p0, p1, 0.03, 0.03, "cage_metal", height)
        for k in range(int(d / 0.5) + 1):
            p0, p1 = f.at(x0, z0 + k * d / int(d / 0.5)), f.at(x1, z0 + k * d / int(d / 0.5))
            b.segment_box(p0, p1, 0.03, 0.03, "cage_metal", height)
    # Panneau de l'espèce, côté allée.
    sz = z1 + 0.5 if front_sign > 0 else z0 - 0.5
    x, z = f.at(cx - w / 2 + 1.0, sz)
    b.cylinder((x, z, 0.0), 0.05, 1.3, "wood_dark", 6)
    b.box((x, z, 1.3), (1.5, 0.08, 0.5), "sign_board", f.rot)
    if label:
        from . import lettrage
        side = 1 if front_sign > 0 else -1
        lettrage.text(b, f, cx - w / 2 + 1.0, sz + side * 0.05, 1.45, label, 0.17, "mural_white", 0.015)
    # Emprise : l'élément fixe « enclos » (Observer les animaux) posé par zoo() bloque le passage.


def zoo(collection, lot, city):
    """Parc zoologique : grande arche d'entrée bleue à corniche blanche (bandeau du nom, fresques de girafes, léopard,
    antilope et herbes, bas-reliefs blancs) ; grand portail vert à deux battants, fermé (le jeu l'ouvre quand quelqu'un
    entre) ; douze enclos rangés par espèce le long des allées (singes, lions, guépards, oiseaux, crocodiles dans leur
    bassin, autruches devant ; éléphants, girafes, rhinocéros, zèbres, hippopotames, gazelles au fond), chacun avec son
    habitat ; les animaux debout se promènent (morceaux à part animés par le jeu) ; on les observe depuis l'allée
    (élément fixe « enclos ») ; guérite, bancs, arbres."""
    import bpy

    from .arbres import add_tree
    from .common import MeshBuilder
    from .lieux import bench
    from .verdure import add_bush
    from . import zoo_animaux as zz
    b = PlaceBuilder("Zoo")
    rng = rng_for(75)
    f, ff, L, Dp = _frame(b, lot, city)
    hl, hd = L / 2 - 0.3, Dp / 2 - 0.3
    ff.box(0.0, 0.0, 0.03, (L - 0.2, Dp - 0.2, 0.03), "lawn")
    # Allées de sable : axe depuis l'entrée, allée de l'entrée (les allées entre les rangées d'enclos : plus bas).
    ff.box(0.0, 0.0, 0.035, (3.2, 2 * hd, 0.02), "zoo_sand")
    ff.box(0.0, hd - 1.8, 0.035, (2 * hl - 1.0, 2.6, 0.02), "zoo_sand")
    # Mur d'enceinte et arche d'entrée (comme sur la photo).
    H = 2.4
    aw, ah = 6.0, 6.6
    for s in (-1, 1):
        f.box(s * (aw / 2 + 1.6 + (hl - aw / 2 - 1.6) / 2), hd, 0.0, (hl - aw / 2 - 1.6, 0.3, H), "mural_blue")
        _obstacle(b, f, s * (aw / 2 + 1.6 + (hl - aw / 2 - 1.6) / 2), hd, hl - aw / 2 - 1.6, 0.5)
        f.box(s * hl, 0.0, 0.0, (0.3, 2 * hd, H), "zoo_wall")
        _obstacle(b, f, s * hl, 0.0, 0.5, 2 * hd)
    f.box(0.0, -hd, 0.0, (2 * hl, 0.3, H), "zoo_wall")
    _obstacle(b, f, 0.0, -hd, 2 * hl, 0.5)
    for s in (-1, 1):
        f.box(s * (aw / 2 + 0.8), hd, 0.0, (1.6, 0.8, ah - 0.9), "mural_blue")
        f.box(s * (aw / 2 + 1.75), hd, ah - 2.0, (0.6, 0.95, 0.25), "mural_white")
        _obstacle(b, f, s * (aw / 2 + 0.8), hd, 1.8, 1.0)
    rad = aw / 2
    spring = ah - 1.0 - rad
    n = 30
    for k in range(n):
        a0, a1 = -rad + 2 * rad * k / n, -rad + 2 * rad * (k + 1) / n
        m = (a0 + a1) / 2
        hgt = math.sqrt(max(0.0, rad * rad - m * m))
        f.box(m, hd, spring + hgt, (a1 - a0 + 0.01, 0.8, ah - 0.9 - (spring + hgt)), "mural_blue")
        f.box(m, hd + 0.4, spring + hgt - 0.08, (a1 - a0 + 0.01, 0.02, 0.1), "mural_white")
    f.box(0.0, hd, ah - 0.9, (aw + 3.4, 0.95, 0.35), "mural_white")
    f.box(0.0, hd + 0.42, ah - 1.85, (5.2, 0.04, 0.7), "mural_white")
    for k in range(15):
        if k == 4:
            continue
        f.box(-2.25 + k * 0.32, hd + 0.45, ah - 1.75, (0.2, 0.01, 0.48), "paint_black")
    for s in (-1, 1):
        _giraffe_mural(b, f, s * (aw / 2 + 0.9), hd + 0.42, ah - 2.6, s, rng)
        f.box(s * (aw / 2 + 0.9), hd + 0.42, 2.6, (1.0, 0.02, 0.9), "mural_white")
        for k in range(6):
            f.box(s * (aw / 2 + 0.9) + (k - 2.5) * 0.15, hd + 0.43, 2.65 + (k % 3) * 0.2, (0.1, 0.01, 0.1), "zoo_wall")
        f.box(s * (aw / 2 + 0.8), hd + 0.42, 0.0, (1.6, 0.02, 1.2), "mural_grass")
        for k in range(8):
            f.box(s * (aw / 2 + 0.8) + (k - 3.5) * 0.2, hd + 0.43, 1.1, (0.04, 0.01, 0.4 + 0.2 * (k % 3)), "mural_grass_dark")
    f.box(-(aw / 2 + 0.95), hd + 0.43, 0.5, (1.0, 0.01, 0.55), "mural_giraffe")
    _spots(b, f, -(aw / 2 + 0.95), hd + 0.445, 0.55, 1.0, 0.9, rng, 12, "paint_black")
    f.box(aw / 2 + 0.85, hd + 0.43, 0.6, (0.9, 0.01, 0.5), "mural_antelope")
    for k in (-0.15, 0.15):
        x, z = f.at(aw / 2 + 0.5 + k, hd + 0.44)
        b.box((x, z, 1.1), (0.05, 0.01, 0.8), "mural_antelope", f.rot)
    # Grand portail vert à deux battants : exportés à part, fermés ; le jeu les fait pivoter vers l'intérieur.
    coll = bpy.data.collections.new("Lieu_zoo_portail")
    bpy.context.scene.collection.children.link(coll)
    GATES["zoo"] = []
    FIXTURES["zoo"] = []
    leaf_w = aw / 2 - 0.05
    gx, gz = f.at(0.0, hd)
    for s, name in ((-1, "portail_gauche"), (1, "portail_droit")):
        leaf = MeshBuilder("Zoo_" + name)
        hinge_l = s * (aw / 2 - 0.02)
        lf = Frame(leaf, 0.0, 0.0, f.rot)
        mid = hinge_l - s * leaf_w / 2
        for y in (0.05, 1.15, 2.3):
            lf.box(mid, hd, y, (leaf_w, 0.07, 0.08), "gate_green")
        for k in range(int(leaf_w / 0.18) + 1):
            lf.box(hinge_l - s * (0.06 + k * 0.18), hd, 0.05, (0.035, 0.05, 2.33), "gate_green")
        lf.box(hinge_l - s * 0.05, hd, 0.0, (0.09, 0.09, 2.45), "gate_green")
        obj = leaf.finish(coll)
        hx, hz = f.at(hinge_l, hd)
        inward = (f.at(0.0, hd - 1.0)[0] - gx, f.at(0.0, hd - 1.0)[1] - gz)
        u = (f.at(hinge_l - s, hd)[0] - hx, f.at(hinge_l - s, hd)[1] - hz)
        best = None
        for theta in (1.45, -1.45):                        # sens d'ouverture : vers l'intérieur du zoo
            c, sn = math.cos(theta), math.sin(theta)
            rx, rz = u[0] * c + u[1] * sn, -u[0] * sn + u[1] * c
            score = rx * inward[0] + rz * inward[1]
            if best is None or score > best[0]:
                best = (score, theta)
        GATES["zoo"].append({"obj": obj, "name": name, "hinge": (hx, hz), "swing": best[1],
                             "near": (gx + lot["w"] / 2, gz + lot["d"] / 2), "radius": 3.2})
    # Guérite à billets.
    gx2, gz2 = f.at(aw / 2 + 3.2, hd - 2.4)
    b.box((gx2, gz2, 0.0), (2.0, 1.6, 2.4), "mural_blue", f.rot)
    b.box((gx2, gz2, 2.4), (2.4, 2.0, 0.15), "mural_white", f.rot)
    for k in range(8):                                                           # store rayé blanc et bleu
        f.box(aw / 2 + 3.2 - 1.05 + k * 0.3, hd - 2.4 - 1.1, 2.0, (0.3, 0.6, 0.06), "mural_white" if k % 2 else "mural_blue")
    f.box(aw / 2 + 3.2, hd - 2.4 - 0.85, 0.9, (1.8, 0.2, 0.08), "wood")
    b.obstacle(gx2, gz2, 2.2, 1.8)
    # Douze enclos, un par espèce : trois rangées de quatre (deux de chaque côté de l'allée centrale), séparées par des
    # allées transversales. Les animaux debout sont des morceaux à part : le jeu les fait se promener dans leur enclos.
    rows, alley = 3, 3.0
    z_lo, z_hi = -hd + 0.8, hd - 3.4
    ch = (z_hi - z_lo - (rows - 1) * alley) / rows                      # profondeur d'un enclos
    cw = (hl - 1.9 - 0.8 - 0.8) / 2                                     # largeur d'un enclos
    col = [-(1.9 + cw * 1.5 + 0.8), -(1.9 + cw / 2), 1.9 + cw / 2, 1.9 + cw * 1.5 + 0.8]
    row_z = [z_hi - ch / 2 - r * (ch + alley) for r in range(rows)]     # rangée 0 : côté entrée
    for r in range(rows - 1):                                           # allées transversales (sable)
        ff.box(0.0, row_z[r] - ch / 2 - alley / 2, 0.035, (2 * hl - 1.0, alley, 0.02), "zoo_sand")

    def P(lx, lz):
        return f.at(lx, lz)

    yaw0 = -f.rot  # cap « vers +lx » dans le repère du jeu

    def enclosure(cx, cz, height, **kw):
        """Enclos (barreaux, panneau côté +lz) + élément fixe « Observer les animaux », abordé depuis l'allée centrale."""
        m, _ = fixture_mesh("Zoo_Enclos_%d" % len(FIXTURES["zoo"]), f)        # barreaux à part : contour au survol
        labels = ("PRIMATES", "LIONS", "VOLIÈRE", "CROCODILES", "GUÉPARDS", "AUTRUCHES", "ZÈBRES", "GAZELLES",
                  "ÉLÉPHANTS", "GIRAFES", "RHINOCÉROS", "HIPPOPOTAMES")
        _cage(m, f, ff, cx, cz, cw, ch, height, 1, label=labels[len(FIXTURES["zoo"]) % len(labels)], **kw)
        FIXTURES["zoo"].append({"id": "zoo_enclosure", "rotation": _use_rotation(f, -1.0 if cx > 0 else 1.0, 0.0), "mesh": m,
                                **_fixture_rect(f, cx - cw / 2 - 0.6, cz - ch / 2 - 0.6, cx + cw / 2 + 0.6, cz + ch / 2 + 0.6)})

    def roamer(name, fn, lx, lz, rel_yaw, zone, speed, *args, **kw):
        """Animal mobile (morceau à part) : il se promène dans zone = (x0, z0, x1, z1) du repère tourné vers la rue."""
        mb = MeshBuilder("Zoo_" + name)
        x, z = P(lx, lz)
        yaw = yaw0 + rel_yaw
        fn(mb, x, z, yaw, *args, **kw)
        r = _fixture_rect(f, *zone)
        GATES["zoo"].append({"obj": mb.finish(coll), "name": name, "side": "decor",
                             "roam": [r["x0"], r["z0"], r["x1"], r["z1"]], "home": [round(x, 3), round(z, 3)],
                             "yaw": round(yaw, 4), "speed": speed})

    def inner(cx, cz, m, mz=None, decor=0.0):
        """Zone de promenade : marge m (côtés) et mz (bouts), sans le coin du décor (decor m au bout -lz : rochers,
        abri, arbre, abreuvoir, animaux couchés) ; les animaux ne traversent jamais le décor."""
        mz = m if mz is None else mz
        return (cx - cw / 2 + m, cz - ch / 2 + decor + mz, cx + cw / 2 - m, cz + ch / 2 - mz)

    hw, hh = cw / 2, ch / 2
    # =============================================================== rangée 0 (près de l'entrée)
    # Singes : enclos couvert, portique d'escalade en rondins, arbre ; singes perchés et assis.
    cx, cz = col[1], row_z[0]
    enclosure(cx, cz, 3.4, roof=True)
    for k in range(3):
        x, z = P(cx, cz - hh + 1.4 + k * (ch - 2.8) / 2)
        b.cylinder((x, z, 0.0), 0.12, 3.0, "wood_dark", 8)
    p0, p1 = P(cx, cz - hh + 1.4), P(cx, cz + hh - 1.4)
    b.segment_box(p0, p1, 0.14, 0.14, "wood_dark", 2.2)
    b.segment_box(p0, p1, 0.12, 0.12, "wood_dark", 1.2)
    x, z = P(cx - hw + 1.7, cz - hh + 1.7)
    add_tree(b, x, z, 0.65, rng, kind=0.3)
    for k, (dz, h, pose, dx) in enumerate(((-2.0, 2.36, 0, 0.0), (1.5, 1.36, 1, 0.0), (-3.5, 0.0, 0, 1.6), (2.8, 0.0, 1, -1.5),
                                           (0.3, 0.0, 0, 1.7))):
        x, z = P(cx + dx, cz + dz)
        zz.monkey(b, x, z, yaw0 + math.pi * (1 if dx > 0 else 0) + k * 0.4, 1.0, h=h, pose=pose)
    # Lions : sable, rochers, abri en bois ; le lion se promène, deux lionnes couchées.
    cx, cz = col[0], row_z[0]
    enclosure(cx, cz, 2.6, ground="zoo_sand")
    for dx, dz in ((-hw + 0.9, -hh + 0.9), (-hw + 0.8, -hh + 2.1), (-0.2, -hh + 0.8)):
        b.rock((*P(cx + dx, cz + dz), 0.0), 0.75, "rock", rng)
    b.box((*P(cx + hw - 1.2, cz - hh + 1.3), 0.0), (2.0, 1.6, 1.6), "wood_dark", f.rot)
    x, z = P(cx - 0.6, cz - hh + 3.0)                                          # lionnes couchées près des rochers
    zz.lioness(b, x, z, yaw0 + 0.2, 1.0)
    x, z = P(cx + 1.2, cz - hh + 3.4)
    zz.lioness(b, x, z, yaw0 + 2.9, 0.95)
    roamer("lion", zz.lion, cx, cz + 1.5, math.pi / 2, inner(cx, cz, 1.6, 1.8, decor=4.4), 0.55)
    # Oiseaux : volière haute, mare aux flamants, perchoirs et perroquets.
    cx, cz = col[2], row_z[0]
    enclosure(cx, cz, 4.2, roof=True)
    x, z = P(cx, cz + 1.0)
    b.cylinder((x, z, 0.0), 1.9, 0.07, "zoo_water", 24)
    pond = (cx - 1.4, cz - 0.6, cx + 1.4, cz + 2.6)
    roamer("flamant_1", zz.flamingo, cx - 0.4, cz + 0.6, 0.0, pond, 0.25)
    roamer("flamant_2", zz.flamingo, cx + 0.6, cz + 1.6, 2.0, pond, 0.2)
    for k, (dx, dz) in enumerate(((-1.4, 3.6), (1.2, 4.0))):                    # deux autres au repos, hors de la mare
        x, z = P(cx + dx, cz + dz)
        zz.flamingo(b, x, z, yaw0 + k * 1.9, 1.0, one_leg=True)
    for k in range(2):
        lz = cz - hh + 1.2 + k * 1.8
        x, z = P(cx + hw - 1.0, lz)
        b.cylinder((x, z, 0.0), 0.06, 2.2, "wood_dark", 6)
        p0, p1 = P(cx + hw - 1.0, lz - 0.6), P(cx + hw - 1.0, lz + 0.6)
        b.segment_box(p0, p1, 0.06, 0.06, "wood_dark", 2.0)
        for j, colors in enumerate((("parrot_red", "parrot_blue", "parrot_yellow"), ("parrot_blue", "parrot_yellow", "parrot_green"))):
            x, z = P(cx + hw - 1.0, lz - 0.35 + j * 0.7)
            zz.parrot(b, x, z, 2.06, yaw0 + math.pi, colors)
    x, z = P(cx - hw + 1.7, cz - hh + 1.7)
    add_tree(b, x, z, 0.65, rng, kind=0.3)
    # Crocodiles : grand bassin à margelle de pierre au fond, berge de boue côté allée ; deux crocodiles se chauffent
    # sur la berge, un troisième nage lentement dans le bassin.
    cx, cz = col[3], row_z[0]
    enclosure(cx, cz, 1.6, ground="mud")
    qx0, qx1, qz0, qz1 = cx - hw + 0.5, cx + hw - 0.5, cz - hh + 0.5, cz + hh - 3.0
    qcx, qcz = (qx0 + qx1) / 2, (qz0 + qz1) / 2
    f.box(qcx, qcz, 0.0, (qx1 - qx0, qz1 - qz0, 0.2), "croc_deep")
    ff.box(qcx, qcz, 0.2, (qx1 - qx0 - 0.1, qz1 - qz0 - 0.1, 0.02), "croc_water")
    for k in range(9):                                                             # nénuphars
        x, z = P(rng.uniform(qx0 + 0.4, qx1 - 0.4), rng.uniform(qz0 + 0.4, qz1 - 0.4))
        b.cylinder((x, z, 0.215), rng.uniform(0.12, 0.22), 0.015, "mural_grass", 10)
    for lz in (qz0 - 0.15, qz1 + 0.15):                                            # margelle de pierre
        f.box(qcx, lz, 0.0, (qx1 - qx0 + 0.5, 0.3, 0.32), "stone")
    for lx in (qx0 - 0.1, qx1 + 0.1):
        f.box(lx, qcz, 0.0, (0.3, qz1 - qz0, 0.32), "stone")
    for k in range(5):                                                             # pierres de la berge
        b.rock((*P(qx0 + 0.3 + k * (qx1 - qx0 - 0.6) / 4, qz1 + 0.5), 0.0), 0.26, "rock", rng)
    roamer("crocodile_nage", zz.crocodile, qcx + 0.6, qcz, math.pi / 2, (qcx + 0.4, qz0 + 1.6, qx1 - 1.2, qz1 - 1.6), 0.25,
           1.0, 0.15)
    x, z = P(qx0 + 1.3, qz0 + 1.7)                                             # au repos dans l'eau, l'autre moitié
    zz.crocodile(b, x, z, yaw0 + math.pi / 2 + 0.2, 0.85, curl=0.2)
    x, z = P(cx + 0.3, cz + hh - 1.45)                                         # sur la berge, dans son sens
    zz.crocodile(b, x, z, yaw0 + 0.08, 0.85, curl=-0.15)
    # =============================================================== rangée 1
    # Guépards : herbe haute, tronc couché ; deux guépards qui rôdent.
    cx, cz = col[0], row_z[1]
    enclosure(cx, cz, 2.6)
    b.segment_box(P(cx - hw + 0.8, cz - hh + 1.0), P(cx - hw + 1.4, cz - hh + 3.4), 0.45, 0.45, "wood_dark", 0.0)
    for k in range(16):
        x, z = P(cx + rng.uniform(-hw + 0.3, -hw + 1.2), cz + rng.uniform(-hh + 0.4, hh - 0.4))
        b.cylinder((x, z, 0.0), 0.12, rng.uniform(0.5, 0.9), "mural_grass", 5, top_radius=0.0)
    roamer("guepard_1", zz.cheetah, cx + 0.4, cz - 0.5, math.pi / 2, inner(cx, cz, 1.5, 1.2, decor=3.6), 0.9)
    roamer("guepard_2", zz.cheetah, cx + 0.2, cz + 2.5, -math.pi / 2, inner(cx, cz, 1.5, 1.2, decor=3.6), 0.8)
    # Autruches : sable, buissons secs ; trois autruches qui arpentent l'enclos.
    cx, cz = col[1], row_z[1]
    enclosure(cx, cz, 2.4, ground="zoo_sand")
    for k in range(4):
        x, z = P(cx - hw + 0.7, cz - hh + 1.0 + k * (ch - 2.0) / 3)
        add_bush(b, x, z, rng)
    roamer("autruche_1", zz.ostrich, cx + 0.3, cz - 2.0, 0.5, inner(cx, cz, 1.6, 1.0), 0.8)
    roamer("autruche_2", zz.ostrich, cx + 0.6, cz + 0.5, 2.5, inner(cx, cz, 1.6, 1.0), 0.7, female=True)
    roamer("autruche_3", zz.ostrich, cx + 0.1, cz + 2.8, -1.2, inner(cx, cz, 1.6, 1.0), 0.75, female=True)
    # Zèbres : abreuvoir ; deux zèbres qui marchent, un qui broute.
    cx, cz = col[2], row_z[1]
    enclosure(cx, cz, 2.0)
    b.box((*P(cx + hw - 0.6, cz - hh + 1.2), 0.0), (1.6, 0.6, 0.5), "stone", f.rot + math.pi / 2)
    x, z = P(cx - 0.9, cz - hh + 2.0)
    zz.zebra(b, x, z, yaw0 + 0.1, 1.0, grazing=True)
    roamer("zebre_1", zz.zebra, cx, cz, math.pi / 2, inner(cx, cz, 1.3, 1.2, decor=3.4), 0.6)
    roamer("zebre_2", zz.zebra, cx - 0.5, cz + 3.0, -math.pi / 2, inner(cx, cz, 1.3, 1.2, decor=3.4), 0.55)
    # Gazelles : herbe, arbre ; trois gazelles qui bondissent d'un bout à l'autre, une qui broute.
    cx, cz = col[3], row_z[1]
    enclosure(cx, cz, 2.2)
    x, z = P(cx + hw - 1.6, cz - hh + 1.6)
    add_tree(b, x, z, 0.7, rng, kind=0.3)
    x, z = P(cx - 1.2, cz - hh + 1.6)
    zz.gazelle(b, x, z, yaw0 + 0.3, 1.0, grazing=True)
    for k in range(3):
        roamer("gazelle_%d" % (k + 1), zz.gazelle, cx - 0.8 + k * 0.8, cz - 0.5 + k * 1.8, math.pi / 2 + 0.6 * k,
               inner(cx, cz, 1.0, 1.0, decor=3.2), 1.0)
    # =============================================================== rangée 2 (fond)
    # Éléphants : boue, mare ; deux éléphants qui se déplacent lentement.
    cx, cz = col[0], row_z[2]
    enclosure(cx, cz, 2.8, ground="mud")
    x, z = P(cx - hw + 1.8, cz - hh + 1.8)
    b.cylinder((x, z, 0.0), 1.5, 0.06, "croc_water", 20)
    roamer("elephant_1", zz.elephant, cx + 0.3, cz + 2.0, math.pi / 2, inner(cx, cz, 2.0, 2.3, decor=3.4), 0.4, trunk_up=True)
    roamer("elephant_2", zz.elephant, cx - 0.3, cz - 0.6, -math.pi / 2, inner(cx, cz, 2.0, 2.3, decor=3.4), 0.35, 0.7)
    # Girafes : grand arbre, mangeoire haute ; deux girafes.
    cx, cz = col[1], row_z[2]
    enclosure(cx, cz, 4.4)
    x, z = P(cx + hw - 2.0, cz - hh + 2.0)
    add_tree(b, x, z, 0.65, rng, kind=0.3)
    x, z = P(cx - hw + 1.2, cz - hh + 1.2)
    b.cylinder((x, z, 0.0), 0.08, 3.0, "wood_dark", 6)
    b.box((x, z, 3.0), (0.8, 0.8, 0.6), "wood", f.rot)
    roamer("girafe_1", zz.giraffe, cx, cz + 2.0, -math.pi / 2, inner(cx, cz, 1.6, 1.8, decor=3.4), 0.5)
    roamer("girafe_2", zz.giraffe, cx - 0.3, cz - 0.6, math.pi / 2, inner(cx, cz, 1.6, 1.8, decor=3.4), 0.45, 0.85,
           neck_bend=0.2)
    # Rhinocéros : boue, rochers ; l'un se promène, l'autre se repose.
    cx, cz = col[2], row_z[2]
    enclosure(cx, cz, 2.0, ground="mud")
    for k in range(3):
        b.rock((*P(cx + hw - 0.9, cz - hh + 1.0 + k * 1.1), 0.0), 0.7, "rock", rng)
    roamer("rhinoceros_1", zz.rhino, cx - 0.3, cz + 1.8, math.pi / 2, inner(cx, cz, 2.0, 2.0, decor=3.8), 0.4)
    x, z = P(cx - 0.8, cz - hh + 2.2)
    zz.rhino(b, x, z, yaw0 + 1.9, 0.9)
    # Hippopotames : grand bassin ; l'un nage lentement à demi immergé, l'autre se repose sur la berge.
    cx, cz = col[3], row_z[2]
    enclosure(cx, cz, 1.8, ground="mud")
    pr = min(cw, ch) * 0.42
    pcx, pcz = cx, cz - hh + pr + 0.6
    x, z = P(pcx, pcz)
    b.cylinder((x, z, 0.0), pr + 0.2, 0.12, "stone", 28)
    b.cylinder((x, z, 0.12), pr, 0.02, "croc_water", 28)
    h = pr * 0.4
    roamer("hippo_nage", zz.hippo, pcx, pcz, 0.6, (pcx - h, pcz - h, pcx + h, pcz + h), 0.2, 1.0, submerged=0.5)
    x, z = P(cx + 0.6, cz + hh - 2.0)
    zz.hippo(b, x, z, yaw0 - 2.2, 0.9)
    # Arbres aux angles, bancs le long des allées transversales, buissons devant.
    for lx, lz in ((-hl + 2.2, z_hi + 1.6), (hl - 2.2, z_hi + 1.6)):
        x, z = P(lx, lz)
        add_tree(b, x, z, 0.7, rng, kind=0.3)
        b.obstacle(x, z, 1.2, 1.2)
    for r in range(rows - 1):
        az = row_z[r] - ch / 2 - alley / 2
        for lx in (col[0], col[3]):
            x, z = P(lx, az)
            bench(b, x, z, f.rot)
            _obstacle(b, f, lx, az, 1.9, 0.6)
    for lx in (-3.0, 3.0):
        x, z = P(lx, hd - 2.4)
        add_bush(b, x, z, rng)
    # Aménagement (d'après l'image du joueur) : végétation le long des barreaux, cascade des éléphants, plate-forme des
    # primates, voile d'ombrage des hippopotames, abris de bois, lampadaires à oriflammes, statue de girafe, massifs.
    planted = (("lions", col[0], row_z[0]), ("guepards", col[0], row_z[1]), ("zebres", col[2], row_z[1]),
               ("gazelles", col[3], row_z[1]), ("elephants", col[0], row_z[2]), ("girafes", col[1], row_z[2]),
               ("rhinos", col[2], row_z[2]))
    for _name, cx, cz in planted:
        for s_ in (-1, 1):
            for k in range(4):
                x, z = P(cx + s_ * (hw - 0.45), cz - hh + 4.5 + k * (ch - 6.0) / 3)
                if rng.random() < 0.5:
                    bush_at(b, x, z, 0.0, rng.uniform(0.3, 0.4), rng)
                else:
                    tropical_at(b, x, z, 0.0, rng.uniform(0.6, 0.85), rng)
    cx, cz = col[0], row_z[2]                                                    # cascade des éléphants
    for k, (dx, dz, r) in enumerate(((-hw + 0.7, -hh + 0.7, 0.8), (-hw + 1.5, -hh + 0.6, 0.6), (-hw + 0.6, -hh + 1.5, 0.6))):
        b.rock((*P(cx + dx, cz + dz), 0.0), r, "rock", rng)
    f.box(cx - hw + 1.1, cz - hh + 1.1, 0.06, (0.35, 0.12, 1.1), "zoo_water")
    for k in range(5):
        x, z = P(cx - hw + 1.3 + k * 0.12, cz - hh + 1.35 + k * 0.1)
        b.blob((x, z, 0.1), 0.08, "pool_foam", (1.0, 1.0, 0.5))
    cx, cz = col[1], row_z[0]                                                    # plate-forme des primates
    f.box(cx, cz, 1.95, (1.8, 1.8, 0.12), "wood_dark")
    for s1 in (-0.8, 0.8):
        for s2 in (-0.8, 0.8):
            f.box(cx + s1, cz + s2, 0.0, (0.12, 0.12, 3.0), "wood_dark")
    f.box(cx, cz, 2.95, (2.0, 2.0, 0.1), "wood")
    for k in range(6):                                                           # échelle de corde
        f.box(cx + 0.95, cz - 0.4, 0.3 + k * 0.3, (0.05, 0.6, 0.04), "wood")
    cx, cz = col[3], row_z[2]                                                    # voile d'ombrage des hippopotames
    pr_ = min(cw, ch) * 0.42
    pcz_ = cz - hh + pr_ + 0.6
    pts = [(cx - pr_ - 0.1, pcz_ - pr_ * 0.6), (cx + pr_ + 0.1, pcz_ - pr_ * 0.9), (cx + 0.2, pcz_ + pr_ + 0.2)]
    sail = []
    for k, (u, v) in enumerate(pts):
        x, z = P(u, v)
        b.cylinder((x, z, 0.0), 0.06, 2.9 - 0.3 * k, "wood_dark", 6)
        sail.append((x, z, 2.85 - 0.3 * k))
    b.face3d(sail, "sail_cream")
    b.face3d(sail[::-1], "sail_cream")
    for cx, cz, ox, oz in ((col[2], row_z[1], hw - 0.9, -hh + 1.2), (col[3], row_z[1], -hw + 0.9, -hh + 2.9)):   # abris
        for s1 in (-0.6, 0.6):
            for s2 in (-0.5, 0.5):
                f.box(cx + ox + s1, cz + oz + s2, 0.0, (0.1, 0.1, 1.9), "wood_dark")
        x, z = P(cx + ox, cz + oz)
        mm = Matrix.Translation(to_blender(x, z, 2.05)) @ Matrix.Rotation(f.rot, 4, "Z")
        for s_ in (-1, 1):
            m2 = mm @ Matrix.Translation((0.0, s_ * 0.33, 0.0)) @ Matrix.Rotation(s_ * 0.55, 4, "X") @ Matrix.Diagonal((1.5, 0.75, 0.05, 1.0))
            b._template(_CUBE, m2, "wood")
    for k in range(int((z_hi - (-hd + 0.8)) / 6.0) + 1):                          # lampadaires à oriflammes, bancs
        lz = -hd + 2.0 + k * 6.0
        for s_ in (-1, 1):
            x, z = P(s_ * 1.75, lz)
            b.cylinder((x, z, 0.0), 0.05, 3.2, "paint_black", 8)
            b.blob((x, z, 3.25), 0.15, "lamp")
            f.box(s_ * 1.75, lz + 0.03, 2.0, (0.4, 0.02, 0.8), "mural_blue")
            f.box(s_ * 1.75, lz + 0.05, 2.25, (0.2, 0.01, 0.25), "mural_white")
            b.obstacle(x, z, 0.3, 0.3)
    x, z = P(3.8, z_hi + 1.7)                                                    # statue de girafe sur un massif fleuri
    b.cylinder((x, z, 0.0), 1.0, 0.35, "stone", 18)
    for q in range(10):
        a = q * math.tau / 10
        b.blob((x + 0.8 * math.cos(a), z + 0.8 * math.sin(a), 0.42), 0.16, "mural_grass")
        b.blob((x + 0.8 * math.cos(a), z + 0.8 * math.sin(a), 0.55), 0.08, ("lane_red", "lane_yellow", "mural_white")[q % 3])
    zz.giraffe(b, x, z, yaw0 + 2.2, 0.45)
    b.obstacle(x, z, 2.0, 2.0)
    b.finish(collection)


PLACES = {"boite-de-nuit": boite_de_nuit, "piscine": piscine_publique, "musee": musee, "gym": gym}  # (zoo : terrain nu à vendre)
