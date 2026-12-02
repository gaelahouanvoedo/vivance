"""Bâtiments publics modélisés d'après les photos du joueur : la mairie (long bâtiment de pierre à colonnade, esplanade
plantée de palmiers royaux) et la Tour F (gratte-ciel de verre aux facettes de cristal). Repère tourné vers la rue
(voir loisirs.py) ; on entre au rez-de-chaussée ; les étages et le toit sont des morceaux à part (masqués en vue
coupée)."""
import math

import bpy
from mathutils import Matrix, Vector

import plantes

from .arbres import tropical_at
from .common import EMISSIVE, PALETTE, MeshBuilder, _sphere, rng_for, to_blender
from .lieux import PlaceBuilder
from .loisirs import AMBIENT, FIXTURES, GATES, _fixture_rect, _frame, _obstacle, _swing_toward, _use_rotation, fixture_mesh
from .vehicules import Frame
from . import kenney, lettrage

PALETTE.update({
    # mairie
    "mairie_stone": "#D9C9A8", "mairie_stone_dark": "#BFAE8C", "mairie_stone_light": "#E8DCC2", "mairie_glass": "#5C6A70",
    "mairie_roof": "#E6E0D2", "mairie_well": "#B8B2A4", "esplanade": "#E4E1DA", "esplanade_joint": "#CFCBC2",
    "royal_trunk": "#B5AFA5", "royal_shaft": "#7FA35A", "royal_leaf": "#4F8A3E", "bed_soil": "#6E5A44",
    "tropical_a": "#3F7F3A", "tropical_b": "#5E9E48", "flag_lilac": "#A77BC4", "flag_white": "#F7F7F2", "flag_star": "#6E4E8E",
    "grass_a": "#6EA857", "grass_b": "#79B562", "grass_blade": "#5C9848",
    "grass_blade2": "#86BF6A",
    "marble": "#EEEAE2", "counter_wood": "#8A5A3A", "mairie_inner": "#EFE2CF", "mairie_sign": "#2E3450",
    "mairie_glass_light": "#BFD6E0", "mairie_purple": "#7A4E9A", "box_brown": "#B08A5E",
    # bibliothèque universitaire
    "bib_render": "#EFE6CF", "bib_red": "#9E1F2C", "bib_red_dark": "#7E1622", "bib_glass": "#7F98A2", "bib_glass_dark": "#3E5058",
    "bib_frame": "#D8D2C4", "bib_iron": "#3A3E44", "bib_ground": "#8E8B86", "bib_step": "#A8A49C", "bib_concrete": "#CFCAC0",
    "bib_floor": "#D9CFBF", "bib_floor_joint": "#C2B7A5", "bib_table": "#B98552", "bib_letters": "#2E3238",
    # aéroport
    "apt_runway": "#55575C", "apt_shoulder": "#9A9C9E", "apt_apron": "#A9ABAD", "apt_yellow": "#F2C230", "apt_light": "#FFE7B8",
    "apt_floor": "#E4E2DE", "apt_floor_joint": "#CFCCC6", "apt_glass": "#3F6F8E", "apt_mullion": "#C9D1D8", "apt_concrete": "#D6D3CC",
    "apt_counter": "#5E6670", "apt_belt": "#2E3136", "apt_screen": "#4FA3E0", "apt_dark": "#1E2226", "apt_sign": "#7A2E3A",
    "apt_road": "#6E7074", "apt_soffit": "#B9BCC0", "apt_roof": "#E9EAEC", "apt_column": "#DADCDF", "apt_stairs": "#C9CDD3",
    "apt_metal": "#8E979E", "apt_seat": "#7A3E6E", "apt_sign_blue": "#22355E", "rack_grey": "#5E6268", "apt_red": "#C8453C", "apt_yellow2": "#F2C230", "apt_green": "#3E9A4E", "apt_teal": "#3FA7B5",
    # Tour F
    "tower_glass": "#4F8FB0", "tower_glass_dark": "#457FA0", "tower_glass_mid": "#5A9ABA", "tower_line": "#2A3A44", "tower_mullion": "#9FC3D6",
    "tower_core": "#BFC3C6", "lobby_floor": "#DADDE0", "curb_red": "#C0392B", "curb_white": "#F2F0EA", "steel": "#8E979E",
})


def _line3d(b, p0, p1, r, color, segments=6):
    """Barre ronde entre deux points du jeu (x, z, y)."""
    a, c = Vector(to_blender(*p0)), Vector(to_blender(*p1))
    d = c - a
    if d.length < 1e-4:
        return
    rot = Vector((0.0, 0.0, 1.0)).rotation_difference(d.normalized()).to_matrix().to_4x4()
    b.cone(Matrix.Translation((a + c) / 2) @ rot, segments, r, r, d.length, color)


def royal_palm(b, x, z, height, rng, base=0.0):
    """Palmier royal : stipe gris lisse et droit, légèrement renflé, manchon vert, couronne de palmes arquées."""
    plantes.palm(b, to_blender(x, z, base), rng, height, None, "royal")



def _tropical(b, x, z, rng, s=1.0):
    """Massif tropical : grandes feuilles arquées (philodendrons, bananiers nains)."""
    plantes.tropical_clump(b, to_blender(x, z), rng, 0.9 * s, 7)



def _flag(b, x, z, h, rot):
    """Mât et drapeau de Lilas-sur-Mer (inventé, couleurs du jeu) : trois bandes verticales lilas, blanc, lilas, étoile
    lilas foncé à cinq branches au milieu (sur les deux faces)."""
    b.cylinder((x, z, 0.0), 0.05, h, "steel", 8)
    f = Frame(b, x, z, rot)
    for k, c in enumerate(("flag_lilac", "flag_white", "flag_lilac")):
        f.box(0.15 + k * 0.4, 0.0, h - 1.25, (0.4, 0.02, 1.1), c)
    cx, cy, r0, r1 = 0.55, h - 1.25 + 0.55, 0.17, 0.068                        # étoile : centre, rayons
    for side in (-1, 1):
        lz = side * 0.0115
        pts = []
        for k in range(10):
            a = math.pi / 2 + k * math.pi / 5
            r = r0 if k % 2 == 0 else r1
            pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
        center = (*f.at(cx, lz), cy)
        for k in range(10):
            p, q = pts[k], pts[(k + 1) % 10]
            tri = [center, (*f.at(p[0], lz), p[1]), (*f.at(q[0], lz), q[1])]
            b.face3d(tri if side > 0 else list(reversed(tri)), "flag_star")
            b.face3d(list(reversed(tri)) if side > 0 else tri, "flag_star")


def _grass(b, f, ff, lx0, lz0, lx1, lz1, rng, density=1.6):
    """Vrai gazon (repère f) : bandes de tonte d'un mètre en deux verts, et touffes d'herbe dispersées (trois brins
    fins, plus ou moins hauts, tournés au hasard) ; même aspect que le gazon des jardins des maisons."""
    lx0, lx1 = sorted((lx0, lx1))
    lz0, lz1 = sorted((lz0, lz1))
    ff.box((lx0 + lx1) / 2, (lz0 + lz1) / 2, 0.05, (lx1 - lx0, lz1 - lz0, 0.003), "grass_a")
    k = 0
    while lz0 + k < lz1:                                                        # bandes de tonte
        if k % 2 == 0:
            z1 = min(lz1, lz0 + k + 1.0)
            ff.box((lx0 + lx1) / 2, (lz0 + k + z1) / 2, 0.053, (lx1 - lx0, z1 - lz0 - k, 0.002), "grass_b")
        k += 1
    for _ in range(int((lx1 - lx0) * (lz1 - lz0) * density)):                   # touffes (brins peints)
        x, z = f.at(rng.uniform(lx0 + 0.1, lx1 - 0.1), rng.uniform(lz0 + 0.1, lz1 - 0.1))
        plantes.blades(b, to_blender(x, z, 0.053), rng)


# ======================================================================== mairie
def mairie(collection, lot, city):
    """Mairie : long bâtiment de pierre beige à deux niveaux ; colonnade de hautes piles carrées à chapiteaux devant
    la façade, grandes baies sombres entre elles sur deux niveaux, corniche et attique ; toit plat au long puits de
    lumière ; esplanade dallée, long massif planté de palmiers royaux et de plantes tropicales, grande pelouse côté rue,
    allées vers l'entrée, mâts et drapeaux. On entre : hall en marbre, guichets d'état civil, bancs d'attente, salle
    des mariages. L'étage et le toit sont un morceau à part."""
    b = PlaceBuilder("Mairie")
    rng = rng_for(86)
    f, ff, L, Dp = _frame(b, lot, city)
    hl, hd = L / 2 - 0.3, Dp / 2 - 0.3
    coll = bpy.data.collections.new("Lieu_mairie_morceaux")
    bpy.context.scene.collection.children.link(coll)
    GATES["mairie"] = []
    FIXTURES["mairie"] = []
    bw = L - 3.0
    zb = -hd + 0.8
    bd = min(10.0, Dp * 0.36)
    zf = zb + bd
    H1, H = 4.2, 8.6
    wt = 0.3
    x0, x1 = -bw / 2, bw / 2
    # Sol : pelouse (côté rue), esplanade dallée devant le bâtiment, massif planté entre les deux, allées.
    ff.box(0.0, 0.0, 0.03, (L - 0.2, Dp - 0.2, 0.02), "lawn")
    ez0, ez1 = zf, zf + 4.2
    ff.box(0.0, (ez0 + ez1) / 2, 0.036, (L - 0.4, ez1 - ez0, 0.02), "esplanade")
    k = -hl
    while k < hl:
        ff.box(k, (ez0 + ez1) / 2, 0.057, (0.015, ez1 - ez0, 0.002), "esplanade_joint")
        k += 0.8
    gz0, gz1 = ez1, ez1 + 2.6                                                 # massif planté (bordure de pierre)
    for side in (-1, 1):
        a0, a1 = side * 1.6, side * hl
        c, w = (a0 + a1) / 2, abs(a1 - a0)
        f.box(c, (gz0 + gz1) / 2, 0.0, (w, gz1 - gz0, 0.25), "mairie_stone_light")
        ff.box(c, (gz0 + gz1) / 2, 0.25, (w - 0.3, gz1 - gz0 - 0.3, 0.02), "bed_soil")
        _obstacle(b, f, c, (gz0 + gz1) / 2, w, gz1 - gz0)
        for j in range(int(w / 1.1)):
            x_, z_ = f.at(min(a0, a1) + 0.55 + j * 1.1, (gz0 + gz1) / 2 + rng.uniform(-0.6, 0.6))
            _tropical(b, x_, z_, rng, rng.uniform(0.8, 1.2))
        for j in range(int(w / 5.0)):                                          # palmiers royaux
            x_, z_ = f.at(min(a0, a1) + 2.5 + j * 5.0, (gz0 + gz1) / 2)
            royal_palm(b, x_, z_, rng.uniform(11.0, 14.0), rng, base=0.25)
    for side in (-1, 1):                                                       # gazon de part et d'autre de l'allée
        _grass(b, f, ff, side * 1.6, gz1, side * (hl - 0.1), hd - 0.1, rng)
    ff.box(0.0, (gz1 + hd) / 2, 0.037, (3.2, hd - gz1, 0.02), "esplanade")    # allée centrale vers la rue
    ff.box(0.0, (gz0 + gz1) / 2, 0.037, (3.2, gz1 - gz0, 0.02), "esplanade")
    for s_ in (-1, 1):                                                         # mâts et drapeaux
        x_, z_ = f.at(s_ * 2.6, gz1 + 1.0)
        _flag(b, x_, z_, 7.0, f.rot)
        b.obstacle(x_, z_, 0.4, 0.4)
    # ------------------------------------------------ rez-de-chaussée : murs, hall
    # Murs (et ce qui y tient : baies, colonnade de la façade) en morceaux « wall » qui suivent le bouton des murs
    # (hauts ; vue coupée : ceux tournés vers la caméra s'effacent ; bas) ; un soubassement reste toujours.
    BASE = 0.35
    walls = {}
    for key, (dlx, dlz) in (("fond", (0.0, -1.0)), ("gauche", (-1.0, 0.0)), ("droite", (1.0, 0.0)), ("facade", (0.0, 1.0))):
        mb = MeshBuilder("Mairie_Mur_" + key)
        p0_, p1_ = f.at(0.0, 0.0), f.at(dlx, dlz)
        walls[key] = (mb, Frame(mb, 0.0, 0.0, f.rot), (round(p1_[0] - p0_[0], 3), round(p1_[1] - p0_[1], 3)))

    def wall(key, cx_, cz_, size, y0=0.0, color="mairie_stone"):
        """Pavé de mur : la part sous le soubassement reste dans le décor, le reste va au morceau du mur."""
        w_, d_, h_ = size
        if y0 < BASE:
            f.box(cx_, cz_, y0, (w_, d_, min(y0 + h_, BASE) - y0), color)
        if y0 + h_ > BASE:
            walls[key][1].box(cx_, cz_, max(y0, BASE), (w_, d_, y0 + h_ - max(y0, BASE)), color)
    wall("fond", 0.0, zb + wt / 2, (bw, wt, H1))
    _obstacle(b, f, 0.0, zb + wt / 2, bw, 0.4)
    for key, xx in (("gauche", x0 + wt / 2), ("droite", x1 - wt / 2)):
        wall(key, xx, (zb + zf) / 2, (wt, bd, H1))
        _obstacle(b, f, xx, (zb + zf) / 2, 0.4, bd)
    ff.box(0.0, (zb + zf) / 2, 0.037, (bw - 2 * wt, bd - wt, 0.02), "marble")
    for k in range(1, int(bw / 1.0)):
        ff.box(x0 + k, (zb + zf) / 2, 0.058, (0.012, bd - wt, 0.002), "mairie_stone_light")
    # Façade : mur en retrait avec baies (deux niveaux), colonnade de piles à chapiteaux devant.
    bay = 2.4
    n_bays = int(bw / bay)
    bay = bw / n_bays
    door_bay = n_bays // 2
    for i in range(n_bays):
        cx = x0 + (i + 0.5) * bay
        if i == door_bay:                                                      # entrée : portes (à part), imposte
            wall("facade", cx, zf - wt / 2, (bay - 0.5, wt, H1 - 3.0), 3.0)
            for s_ in (-1, 1):
                wall("facade", cx + s_ * (bay / 2 - 0.12), zf - wt / 2, (0.24, wt, 3.0))
            continue
        wall("facade", cx, zf - wt / 2, (bay, wt, 0.6))
        wall("facade", cx, zf - wt / 2, (bay, wt, 0.6), H1 - 0.6)
        for s_ in (-1, 1):
            wall("facade", cx + s_ * (bay / 2 - 0.25), zf - wt / 2, (0.5, wt, H1 - 1.2), 0.6)
        wall("facade", cx, zf - wt / 2, (bay - 1.0, 0.08, H1 - 1.2), 0.6, "mairie_glass")
        wall("facade", cx, zf - wt / 2 + 0.05, (bay - 1.0, 0.06, 0.06), 0.6 + (H1 - 1.2) / 2, "mairie_stone_light")
        _obstacle(b, f, cx, zf - wt / 2, bay, 0.4)
    door_w = bay - 0.5
    cx = x0 + (door_bay + 0.5) * bay
    for s_, name in ((-1, "porte_gauche"), (1, "porte_droite")):
        leaf = MeshBuilder("Mairie_" + name)
        lf = Frame(leaf, 0.0, 0.0, f.rot)
        hinge_l = cx + s_ * door_w / 2
        mid = hinge_l - s_ * door_w / 4
        lf.box(mid, zf - wt / 2, 0.0, (door_w / 2 - 0.03, 0.08, 3.0), "counter_wood")
        for y in (0.4, 1.4, 2.4):
            lf.box(mid, zf - wt / 2 + 0.05, y, (door_w / 2 - 0.25, 0.02, 0.7), "royal_trunk")
        gx, gz = f.at(cx, zf)
        inward = (f.at(cx, zf - 1.0)[0] - gx, f.at(cx, zf - 1.0)[1] - gz)
        hinge, swing = _swing_toward(f, hinge_l, zf - wt / 2, s_, inward)
        GATES["mairie"].append({"obj": leaf.finish(coll), "name": name, "hinge": hinge, "swing": swing,
                                "near": (gx + lot["w"] / 2, gz + lot["d"] / 2), "radius": 2.2})
    col_z = zf + 1.1                                                           # colonnade (piles et chapiteaux)
    for i in range(n_bays + 1):
        cxp = x0 + i * bay
        f.box(cxp, col_z, 0.0, (0.75, 0.75, 0.35), "mairie_stone_dark")
        fw_ = walls["facade"][1]                                                # piles : avec le mur de façade
        fw_.box(cxp, col_z, 0.35, (0.6, 0.6, H - 1.2), "mairie_stone")
        for j in range(int((H - 1.2) / 0.5)):                                 # joints de pierre
            fw_.box(cxp, col_z, 0.35 + j * 0.5, (0.62, 0.62, 0.02), "mairie_stone_dark")
        fw_.box(cxp, col_z, H - 0.85, (0.85, 0.85, 0.25), "mairie_stone_light")  # chapiteau
        _obstacle(b, f, cxp, col_z, 0.8, 0.8)
    f.box(0.0, (zf + col_z) / 2 + 0.2, 0.0, (bw + 0.8, col_z - zf + 0.9, 0.12), "mairie_stone_light")   # emmarchement
    # Intérieur (d'après l'image du joueur) : salle des mariages (aile gauche), bureaux vitrés au fond (direction,
    # urbanisme, services techniques, finances, archives), toilettes, guichets de l'état civil, accueil, attente.
    wall_b = zb + wt / 2 + 0.02
    wall_l, wall_r = x0 + wt / 2 + 0.02, x1 - wt / 2 - 0.02
    wall("fond", 0.0, wall_b + 0.01, (bw - wt, 0.02, H1), 0.0, "mairie_inner")
    for k in range(int(bw / 3.0)):                                             # appliques
        x_, z_ = f.at(x0 + 1.5 + k * 3.0, wall_b + 0.06)
        walls["fond"][0].blob((x_, z_, 2.6), 0.07, "lamp", (1.0, 0.6, 1.3))
    # Salle des mariages et cérémonies : cloison, allée au tapis violet, chaises de part et d'autre, table de
    # l'officier, bouquet, deux drapeaux de la ville, enseigne au mur.
    wx0, wx1 = wall_l, wall_l + min(8.0, bw * 0.3)
    wc = (wx0 + wx1) / 2
    f.box(wx1, (zb + zf) / 2 - 0.9, 0.0, (0.2, bd - 2.2, H1), "mairie_stone_light")
    _obstacle(b, f, wx1, (zb + zf) / 2 - 0.9, 0.3, bd - 2.2)
    ff.box(wc, (zb + zf) / 2 + 0.4, 0.06, (1.3, bd - 2.2, 0.005), "flag_lilac")
    f.rbox(wc, wall_b + 1.3, 0.06, (2.3, 0.8, 0.74), "counter_wood", 0.02)          # table de l'officier
    f.rbox(wc, wall_b + 1.3, 0.0, (2.2, 0.7, 0.06), "mairie_stone_dark", 0.01)
    f.rbox(wc, wall_b + 1.3, 0.8, (2.4, 0.9, 0.05), "counter_wood", 0.015)
    f.rbox(wc, wall_b + 1.74, 0.3, (2.32, 0.02, 0.5), "flag_lilac", 0.006)           # tenture (vers la salle)
    x_, z_ = f.at(wc, wall_b + 1.3)
    b.cylinder((x_, z_, 0.85), 0.08, 0.15, "sign_white", 10)
    for q in range(6):
        b.blob((x_ + 0.09 * math.cos(q), z_ + 0.09 * math.sin(q), 1.1), 0.07, ("prod_e", "sign_white", "lane_yellow")[q % 3])
    _obstacle(b, f, wc, wall_b + 1.3, 2.6, 1.0)
    for s_ in (-1, 1):
        x_, z_ = f.at(wc + s_ * 1.7, wall_b + 0.8)
        _flag(b, x_, z_, 2.2, f.rot)
    lettrage.text(b, f, wc, wall_b + 0.04, 3.4, "SALLE DES MARIAGES", 0.2, "mairie_sign", 0.02)
    lettrage.text(b, f, wc, wall_b + 0.04, 3.05, "ET CÉRÉMONIES", 0.2, "mairie_sign", 0.02)
    for row in range(5):
        for s_ in (-1, 1):
            for c in range(2):
                lx = wc + s_ * (1.0 + c * 0.6)
                lz = wall_b + 2.8 + row * 1.0
                x_, z_ = f.at(lx, lz)
                kenney.place(b, "furniture-kit", "chairCushion", x_, z_, 0.04, f.rot + math.pi, scale=1.9)
        _obstacle(b, f, wc - 1.3, wall_b + 2.8 + row * 1.0, 1.4, 0.6)
        _obstacle(b, f, wc + 1.3, wall_b + 2.8 + row * 1.0, 1.4, 0.6)
    for lz in (wall_b + 0.5, zf - 1.0):
        x_, z_ = f.at(wx1 - 0.5, lz)
        kenney.place(b, "furniture-kit", "pottedPlant", x_, z_, 0.04, f.rot, height=1.3)
        b.obstacle(x_, z_, 0.6, 0.6)
    # Bureaux vitrés au fond : cloisons de verre, bureau, fauteuil, écran, rayonnages ; enseignes.
    ox0, ox1 = wx1 + 0.3, wall_r
    od = 3.0
    offices = ("DIRECTION", "URBANISME", "SERVICES|TECHNIQUES", "FINANCES", "ARCHIVES")
    ow = (ox1 - ox0) / len(offices)
    f.box((ox0 + ox1) / 2, wall_b + od, 0.0, (ox1 - ox0, 0.06, H1 - 0.6), "mairie_glass_light")
    for k, name in enumerate(offices):
        cx = ox0 + (k + 0.5) * ow
        f.box(ox0 + k * ow, wall_b + od / 2, 0.0, (0.1, od, H1 - 0.6), "mairie_stone_light")
        f.box(cx + ow / 2 - 0.6, wall_b + od, 0.0, (0.9, 0.08, 2.2), "mairie_inner")   # porte (ouverte)
        f.box(cx, wall_b + od + 0.05, 2.5, (ow - 0.6, 0.05, 0.55), "mairie_sign")
        for j, part in enumerate(name.split("|")):
            lettrage.text(b, f, cx, wall_b + od + 0.08, 2.83 - j * 0.24 if "|" in name else 2.68, part, 0.16, "sign_white", 0.015)
        if name != "ARCHIVES":
            kenney.model(b, "office_desk", *f.at(cx - 0.3, wall_b + 1.4), 0.0, f.rot + math.pi)   # on s'assoit côté mur
            x_, z_ = f.at(cx - 0.3, wall_b + 1.4)
            kenney.place(b, "furniture-kit", "computerScreen", *f.at(cx - 0.4, wall_b + 1.6), 0.76, f.rot + math.pi, scale=1.7)   # vers le fauteuil
            x_, z_ = f.at(cx - 0.3, wall_b + 0.7)
            kenney.place(b, "furniture-kit", "chairDesk", x_, z_, 0.04, f.rot, scale=2.0)
            x_, z_ = f.at(cx + ow / 2 - 0.45, wall_b + 0.35)
            kenney.place(b, "furniture-kit", "bookcaseClosedWide" if k % 2 else "bookcaseOpen", x_, z_, 0.04, f.rot, scale=2.0)
            if name == "URBANISME":                                              # plan de la ville au mur
                f.box(cx - 0.3, wall_b + 0.04, 1.3, (1.2, 0.02, 0.8), "poster_c")
                for q in range(5):
                    f.box(cx - 0.7 + q * 0.2, wall_b + 0.05, 1.35 + (q % 3) * 0.2, (0.15, 0.01, 0.1), "lawn")
        else:
            for q in range(2):                                                   # rayonnages d'archives (cartons)
                kenney.model(b, "archive_shelf", *f.at(cx - 0.5 + q * 1.0, wall_b + 0.4), 0.0, f.rot)
        _obstacle(b, f, cx, wall_b + 1.0, ow - 0.4, 2.0)
    _obstacle(b, f, (ox0 + ox1) / 2 - 0.5, wall_b + od, ox1 - ox0 - 1.0, 0.3)
    # État civil : quatre guichets vitrés en ligne devant les bureaux, enseignes, files à cordons.
    cz_ = wall_b + od + 2.0
    gx0, gx1 = ox0 + (ox1 - ox0) * 0.35, ox1 - 0.4
    gw = (gx1 - gx0) / 4
    m, fm = fixture_mesh("Mairie_Guichets", f)
    for k, name in enumerate(("ÉTAT CIVIL", "CARTES D'IDENTITÉ", "PASSEPORTS", "DÉMARCHES")):
        cx = gx0 + (k + 0.5) * gw
        fm.rbox(cx, cz_ + 0.02, 0.0, (gw - 0.26, 0.62, 0.1), "mairie_stone_dark", 0.01)   # socle en retrait
        fm.rbox(cx, cz_, 0.1, (gw - 0.2, 0.7, 0.95), "counter_wood", 0.02)
        for q in range(int((gw - 0.3) / 0.12)):                                   # façade à lattes (côté public)
            fm.rbox(cx - (gw - 0.3) / 2 + 0.06 + q * 0.12, cz_ + 0.36, 0.14, (0.08, 0.02, 0.86), "counter_wood", 0.006)
        fm.rbox(cx, cz_, 1.05, (gw - 0.1, 0.8, 0.05), "marble", 0.015)
        fm.rbox(cx + gw / 2 - 0.05, cz_, 1.1, (0.03, 0.8, 0.6), "mairie_glass_light", 0.008)
        fm.rbox(cx, cz_ + 0.05, 1.1, (gw - 0.4, 0.015, 0.55), "glass_clear", 0.004)      # hygiaphone
        fm.rbox(cx, cz_ + 0.05, 1.1, (0.3, 0.03, 0.03), "steel", 0.006)
        x_, z_ = f.at(cx - 0.3, cz_)
        kenney.place(m, "furniture-kit", "computerScreen", x_, z_, 1.1, f.rot + math.pi, scale=1.5)   # vers l'agent
        x_, z_ = f.at(cx, cz_ - 0.75)
        kenney.place(b, "furniture-kit", "chairDesk", x_, z_, 0.04, f.rot, scale=1.9)
        x_, z_ = f.at(cx, cz_ + 0.85)
        kenney.place(b, "furniture-kit", "chair", x_, z_, 0.04, f.rot + math.pi, scale=1.9)
        f.box(cx, cz_ - 0.1, 2.1, (gw - 0.3, 0.05, 0.45), "mairie_sign")
        lettrage.text(b, f, cx, cz_ - 0.06, 2.25, name, 0.13 if len(name) > 10 else 0.16, "sign_white", 0.015)
        from .loisirs import _stanchions                                         # poteaux à cordon
        _stanchions(b, f, [(cx - 0.5, cz_ + 2.0), (cx + 0.5, cz_ + 2.0)], 0.1, "steel", "flag_lilac", False)
    lettrage.text(b, f, (gx0 + gx1) / 2, wall_b + od + 0.08, 3.45, "— ÉTAT CIVIL —", 0.3, "mairie_sign", 0.02)
    _obstacle(b, f, (gx0 + gx1) / 2, cz_, gx1 - gx0, 2.6)
    FIXTURES["mairie"].append({"id": "town_counter", "rotation": _use_rotation(f, 0.0, 1.0), "mesh": m,
                               **_fixture_rect(f, gx0, cz_ - 0.4, gx1, cz_ + 0.4)})
    # Accueil (comptoir courbe et logo), présentoir, borne de tickets, salle d'attente (fauteuils et bancs violets).
    # Le comptoir bombe vers l'entrée ; l'agent d'accueil se tient derrière, face aux visiteurs, devant le totem « I ».
    ax_, az_ = -1.6, zf - 2.6
    for q in range(7):
        a = math.pi * (q / 6)
        x_, z_ = f.at(ax_ + 1.1 * math.cos(a), az_ + 0.6 * math.sin(a))
        b.rbox((x_, z_, 0.0), (0.58, 0.45, 1.0), "counter_wood", f.rot + a + math.pi / 2, 0.015)
        b.rbox((x_, z_, 1.0), (0.62, 0.52, 0.05), "marble", f.rot + a + math.pi / 2, 0.012)
    x_, z_ = f.at(ax_, az_ + 0.35)
    kenney.place(b, "furniture-kit", "computerScreen", x_, z_, 1.0, f.rot + math.pi, scale=1.6)   # vers l'agent
    x_, z_ = f.at(ax_, az_ - 0.55)                                                 # fauteuil de l'agent d'accueil
    kenney.place(b, "furniture-kit", "chairDesk", x_, z_, 0.04, f.rot, scale=1.9)
    f.rbox(ax_, az_ - 1.0, 0.0, (0.6, 0.08, 2.2), "flag_lilac", 0.02)              # totem d'accueil
    lettrage.text(b, f, ax_, az_ - 0.95, 1.6, "I", 0.32, "sign_white", 0.02)
    _obstacle(b, f, ax_, az_ + 0.3, 2.6, 0.9)
    f.rbox(ax_ + 2.4, zf - 1.2, 0.0, (0.5, 0.35, 1.5), "steel", 0.02)             # présentoir
    for r_ in range(3):
        f.rbox(ax_ + 2.4, zf - 1.0, 0.5 + r_ * 0.35, (0.42, 0.05, 0.04), "steel", 0.008)      # rebord
        f.rbox(ax_ + 2.4, zf - 1.01, 0.52 + r_ * 0.35, (0.36, 0.02, 0.27), ("poster_c", "flag_lilac", "poster_blue")[r_], 0.004)
    _obstacle(b, f, ax_ + 2.4, zf - 1.2, 0.6, 0.5)
    f.rbox(x1 - 1.2, zf - 1.4, 0.0, (0.5, 0.4, 1.6), "mairie_sign", 0.04)         # borne de tickets
    f.rbox(x1 - 1.2, zf - 1.195, 0.9, (0.4, 0.015, 0.5), "apt_screen", 0.006)
    f.rbox(x1 - 1.2, zf - 1.2, 0.6, (0.2, 0.03, 0.03), "steel", 0.008)              # fente du ticket
    _obstacle(b, f, x1 - 1.2, zf - 1.4, 0.6, 0.5)
    for k in range(2):                                                         # bancs violets
        bx_ = gx0 + 1.5 + k * 3.2
        for s_ in (-0.9, 0.9):                                                  # piètement en acier
            for t_ in (-0.22, 0.22):
                x_, z_ = f.at(bx_ + s_, zf - 2.2 + t_)
                b.cylinder((x_, z_, 0.0), 0.02, 0.36, "steel", 10)
        f.rbox(bx_, zf - 2.2, 0.34, (2.0, 0.58, 0.04), "steel", 0.01)
        f.rbox(bx_, zf - 2.22, 0.38, (1.98, 0.56, 0.09), "mairie_purple", 0.04)     # assise rembourrée
        f.rbox(bx_, zf - 1.95, 0.45, (1.98, 0.1, 0.5), "mairie_purple", 0.04)        # dossier
        _obstacle(b, f, bx_, zf - 2.2, 2.1, 0.7)
    # Coin d'attente (fauteuils, jardinière) : entre la salle des mariages et l'accueil, devant les bureaux (à l'écart
    # du comptoir d'accueil et du passage vers les portes des bureaux).
    sx_, sz_ = ox0 + 1.5, wall_b + od + 1.45
    _obstacle(b, f, sx_, sz_, 3.2, 2.0)
    f.rbox(sx_, sz_, 0.0, (1.3, 0.6, 0.6), "counter_wood", 0.03)
    for q in range(3):
        x_, z_ = f.at(sx_ - 0.4 + q * 0.4, sz_)
        tropical_at(b, x_, z_, 0.6, 0.55, rng, 5)
    for s_ in (-1, 1):
        for t_ in (-1, 1):
            x_, z_ = f.at(sx_ + s_ * 1.2, sz_ + t_ * 0.7)
            kenney.place(b, "furniture-kit", "loungeChair", x_, z_, 0.04, f.rot + (-math.pi / 2 if s_ > 0 else math.pi / 2), scale=1.6)   # face à la jardinière
    _obstacle(b, f, sx_, sz_, 3.4, 2.2)
    for lx in (x1 - 0.8, -4.0, wx1 + 0.8):
        x_, z_ = f.at(lx, zf - 1.0)
        kenney.place(b, "furniture-kit", "pottedPlant", x_, z_, 0.04, f.rot, height=1.3)
        b.obstacle(x_, z_, 0.6, 0.6)
    # ------------------------------------------------ étage, attique et toit (morceau à part)
    up = MeshBuilder("Mairie_Etage")
    uf = Frame(up, 0.0, 0.0, f.rot)
    for i in range(6):
        uf.box(x0 + bw * (i + 0.5) / 6, (zb + zf) / 2, H1 - 0.12, (1.0, 1.0, 0.06), "lamp")
    uf.box(0.0, (zb + zf) / 2, H1, (bw, bd, 0.25), "mairie_stone")
    uf.box(0.0, zb + wt / 2, H1, (bw, wt, H - H1), "mairie_stone")
    for xx in (x0 + wt / 2, x1 - wt / 2):
        uf.box(xx, (zb + zf) / 2, H1, (wt, bd, H - H1), "mairie_stone")
    for i in range(n_bays):                                                    # baies de l'étage
        cx = x0 + (i + 0.5) * bay
        uf.box(cx, zf - wt / 2, H1, (bay, wt, 0.7), "mairie_stone")
        uf.box(cx, zf - wt / 2, H - 1.4, (bay, wt, 1.4), "mairie_stone")
        for s_ in (-1, 1):
            uf.box(cx + s_ * (bay / 2 - 0.25), zf - wt / 2, H1 + 0.7, (0.5, wt, H - H1 - 2.1), "mairie_stone")
        uf.box(cx, zf - wt / 2, H1 + 0.7, (bay - 1.0, 0.08, H - H1 - 2.1), "mairie_glass")
    uf.box(0.0, col_z - 0.2, H - 0.6, (bw + 1.2, col_z - zf + 1.6, 0.5), "mairie_stone_light")   # entablement
    uf.box(0.0, col_z + 0.5, H - 0.1, (bw + 1.2, 0.2, 0.25), "mairie_stone_dark")
    uf.box(0.0, (zb + zf) / 2, H - 0.1, (bw + 0.6, bd + 0.6, 0.6), "mairie_stone_light")       # attique
    uf.box(0.0, (zb + zf) / 2, H + 0.5, (bw, bd, 0.06), "mairie_roof")
    uf.box(0.0, (zb + zf) / 2, H + 0.56, (bw * 0.75, 1.6, 0.4), "mairie_well")     # puits de lumière
    uf.box(0.0, (zb + zf) / 2, H + 0.96, (bw * 0.75 + 0.3, 1.9, 0.08), "mairie_stone_light")
    lettrage.text(up, uf, 0.0, col_z + 0.62, H - 0.5, "HÔTEL DE VILLE", 0.4, "mairie_stone_dark", 0.04, 0.14)
    GATES["mairie"].append({"obj": up.finish(coll), "name": "etage", "side": "roof"})
    # Habitants (townies.xml) : sièges des employés (guichets, accueil), tournés vers leur comptoir ;
    # zone « interieur » (le hall et les bureaux) où le maire se promène.
    spots = AMBIENT.setdefault("spots", {}).setdefault("mairie", {})
    p0_, p1_ = f.at(0.0, 0.0), f.at(0.0, 1.0)
    to_desk = round(math.atan2(p1_[0] - p0_[0], p1_[1] - p0_[1]), 4)
    seats = [("guichet_%d" % (k + 1), gx0 + (k + 0.5) * gw, cz_ - 0.75) for k in range(4)]
    seats.append(("accueil", ax_, az_ - 0.55))
    for name, sx, sz in seats:
        x_, z_ = f.at(sx, sz)
        spots[name] = {"x": round(x_, 3), "z": round(z_, 3), "seat": 0.5, "yaw": to_desk}
    corners = [f.at(wall_l + 0.3, wall_b + 0.3), f.at(wall_r - 0.3, zf - 0.4)]
    AMBIENT.setdefault("zones", {}).setdefault("mairie", {})["interieur"] = [
        round(min(c[0] for c in corners), 3), round(min(c[1] for c in corners), 3),
        round(max(c[0] for c in corners), 3), round(max(c[1] for c in corners), 3)]
    for key, (mb, _wf, facing_) in walls.items():
        GATES["mairie"].append({"obj": mb.finish(coll), "name": "mur_" + key, "side": "wall", "facing": facing_})
    b.finish(collection)


# ======================================================================== Tour F
def _tower_rings(cx, cz, w, d, height, rng):
    """Anneaux de la tour : section octogonale allongée, renflée au milieu, affinée en haut ; chaque sommet est
    légèrement décalé d'un anneau à l'autre pour dessiner des facettes de cristal."""
    base = []
    for k in range(10):                                                         # décagone étiré, arêtes cassées
        a = k / 10 * math.tau
        base.append((math.cos(a) * w / 2, math.sin(a) * d / 2))
    levels = [0.0, 0.14, 0.34, 0.56, 0.76, 0.91, 1.0]
    profile = [0.86, 0.98, 1.05, 1.02, 0.92, 0.8, 0.7]
    rings = []
    for li, (t, s) in enumerate(zip(levels, profile)):
        ring = []
        for k, (px, pz) in enumerate(base):
            j = 1.0 + (0.06 if (k + li) % 3 == 0 else -0.03 if (k + li) % 3 == 1 else 0.0) * (0 < li < len(levels) - 1)
            ring.append((cx + px * s * j, cz + pz * s * j, t * height))
        rings.append(ring)
    return rings


def tour(collection, lot, city):
    """Tour F : gratte-ciel de verre bleu (façade tournée vers la rue), section allongée renflée au milieu et affinée
    vers le haut, grandes facettes de cristal soulignées d'arêtes sombres, montants verticaux serrés, lignes d'étages ;
    couronne technique au sommet. Au pied, derrière le verre : hall (accueil, ascenseurs, salon d'attente), parvis
    dallé, bordure rouge et blanche, mâts et drapeaux, lampadaires, abribus. La tour au-dessus du hall est un morceau à
    part (masqué en vue coupée pour voir le hall)."""
    b = PlaceBuilder("Tour_F")
    rng = rng_for(87)
    f, ff, L, Dp = _frame(b, lot, city)
    hl, hd = L / 2 - 0.3, Dp / 2 - 0.3
    coll = bpy.data.collections.new("Lieu_tour_morceaux")
    bpy.context.scene.collection.children.link(coll)
    GATES["tour"] = []
    FIXTURES["tour"] = []
    # Emprise : massive comme la vraie tour (largeur ≈ un cinquième de la hauteur), toute la parcelle sauf le parvis.
    tw, td = min((L - 0.8) / 1.06, 26.0), min((Dp - 5.0) / 1.06, 24.0)
    tcz = -hd + td / 2 + 1.0
    H = 92.0
    lobby_h = 6.0
    # Parvis dallé, bordure rouge et blanche le long de la rue, lampadaires, abribus, drapeaux.
    ff.box(0.0, 0.0, 0.034, (L - 0.2, Dp - 0.2, 0.02), "esplanade")
    k = -hd
    while k < hd:
        ff.box(0.0, k, 0.055, (L - 0.3, 0.015, 0.002), "esplanade_joint")
        k += 1.0
    for j in range(int(2 * hl / 0.6)):
        f.box(-hl + 0.3 + j * 0.6, hd - 0.2, 0.0, (0.58, 0.3, 0.18), "curb_red" if j % 2 else "curb_white")
    for lx in (-hl + 1.0, hl - 1.0):
        x_, z_ = f.at(lx, hd - 1.2)
        b.cylinder((x_, z_, 0.0), 0.09, 9.0, "steel", 8)
        for s_ in (-1, 1):
            p1 = f.at(lx + s_ * 1.0, hd - 1.2)
            b.segment_box((x_, z_), p1, 0.06, 0.06, "steel", 9.0)
            b.blob((p1[0], p1[1], 8.9), 0.14, "lamp", (1.5, 1.0, 0.35))
        b.obstacle(x_, z_, 0.4, 0.4)
    for k, lx in enumerate((-3.0, 3.0)):
        x_, z_ = f.at(lx, hd - 2.6)
        _flag(b, x_, z_, 8.0, f.rot)
        b.obstacle(x_, z_, 0.4, 0.4)
    sx = hl - 3.5                                                              # abribus (verre, banc, toit)
    f.box(sx, hd - 2.0, 0.0, (2.6, 0.05, 2.3), "tower_mullion")
    f.box(sx, hd - 1.6, 2.3, (2.8, 1.2, 0.08), "steel")
    f.box(sx, hd - 1.85, 0.45, (2.2, 0.35, 0.06), "steel")
    _obstacle(b, f, sx, hd - 1.8, 2.8, 0.6)
    # La peau de verre descend jusqu'au sol ; le hall occupe le pied de la tour, on entre par la facette côté rue.
    local = _tower_rings(0.0, tcz, tw, td, H, rng)                            # anneaux, repère tourné vers la rue
    lo, hi = local[0], local[1]
    t = lobby_h / hi[0][2]
    mid = [(a[0] + (c[0] - a[0]) * t, a[1] + (c[1] - a[1]) * t, lobby_h) for a, c in zip(lo, hi)]

    def W(p):
        return (*f.at(p[0], p[1]), p[2])

    def at_y(a, c, y):                                                         # point de l'arête a→c à la hauteur y
        u = (y - a[2]) / (c[2] - a[2])
        return (a[0] + (c[0] - a[0]) * u, a[1] + (c[1] - a[1]) * u, y)

    n = len(lo)
    front = 2                                                                  # arête des sommets 2 → 3 : face à la rue
    door_y = 3.0

    def skin(bld, a, c, p, q, k, li):
        # Une facette = un quadrilatère d'une seule teinte (ses deux triangles, pas tout à fait coplanaires, cassent
        # la lumière comme un cristal) ; quelques plis en diagonale, arêtes verticales et ceintures fines et sombres.
        color = ("tower_glass", "tower_glass_dark", "tower_glass_mid")[(k * 7 + li * 3) % 3]
        for tri in ([a, c, q], [a, q, p]):
            bld.face3d(tri, color)
            bld.face3d(tri[::-1], color)
        if (k + li) % 3 == 0:
            _line3d(bld, a, q, 0.06, "tower_line", 4)
        _line3d(bld, a, p, 0.05, "tower_line", 4)
        _line3d(bld, p, q, 0.05, "tower_line", 4)
        for j in range(1, 6):
            u = j / 6
            bot = (a[0] + (c[0] - a[0]) * u, a[1] + (c[1] - a[1]) * u, a[2])
            top = (p[0] + (q[0] - p[0]) * u, p[1] + (q[1] - p[1]) * u, p[2])
            _line3d(bld, bot, top, 0.03, "tower_mullion", 3)
    for k in range(n):                                                         # pied de la tour (dessiné avec le lieu)
        a, c = W(lo[k]), W(lo[(k + 1) % n])
        p, q = W(mid[k]), W(mid[(k + 1) % n])
        if k == front:                                                         # au-dessus de l'entrée seulement
            a2, c2 = W(at_y(lo[k], mid[k], door_y)), W(at_y(lo[(k + 1) % n], mid[(k + 1) % n], door_y))
            skin(b, a2, c2, p, q, k, 0)
            _line3d(b, a2, c2, 0.1, "tower_line", 4)                           # linteau de l'entrée
        else:
            skin(b, a, c, p, q, k, 0)
            ax, az = lo[k][0], lo[k][1]                                        # emprise : le long de l'arête
            cx2, cz2 = lo[(k + 1) % n][0], lo[(k + 1) % n][1]
            steps = max(1, int(math.hypot(cx2 - ax, cz2 - az) / 0.7))
            for s in range(steps + 1):
                u = s / steps
                _obstacle(b, f, ax + (cx2 - ax) * u, az + (cz2 - az) * u, 0.6, 0.6)
    b.flat.polygon([W(p)[:2] for p in lo], 0.045, "lobby_floor")             # sol du hall
    # Portes vitrées dans la facette d'entrée (deux battants à part, vers l'intérieur).
    A, B = lo[front], lo[(front + 1) % n]                                      # A à droite (+lx), B à gauche
    door_z = (A[1] + B[1]) / 2
    half = (A[0] - B[0]) / 2
    for s_, name, hx in ((1, "porte_droite", A[0]), (-1, "porte_gauche", B[0])):
        leaf = MeshBuilder("Tour_" + name)
        lf = Frame(leaf, 0.0, 0.0, f.rot)
        lf.box(hx - s_ * half / 2, door_z, 0.0, (half - 0.04, 0.05, door_y - 0.05), "tower_glass_dark")
        lf.box(hx - s_ * 0.03, door_z, 0.0, (0.06, 0.07, door_y - 0.05), "tower_line")
        lf.box(hx - s_ * (half - 0.15), door_z + 0.05, 0.9, (0.04, 0.05, 1.2), "steel")
        gx, gz = f.at(0.0, door_z)
        inward = (f.at(0.0, door_z - 1.0)[0] - gx, f.at(0.0, door_z - 1.0)[1] - gz)
        hinge, swing = _swing_toward(f, hx, door_z, s_, inward)
        GATES["tour"].append({"obj": leaf.finish(coll), "name": name, "hinge": hinge, "swing": swing,
                              "near": (gx + lot["w"] / 2, gz + lot["d"] / 2), "radius": 2.2})
    f.box(0.0, door_z + 1.2, door_y + 0.3, (half * 2 + 1.6, 2.4, 0.15), "steel")   # marquise
    # Noyau : ascenseurs (portes d'acier), accueil, salon d'attente, plantes.
    cw_, cd_ = tw * 0.3, td * 0.3
    ccz = tcz - td * 0.12
    f.box(0.0, ccz, 0.0, (cw_, cd_, lobby_h), "tower_core")
    _obstacle(b, f, 0.0, ccz, cw_ + 0.2, cd_ + 0.2)
    for k in range(3):
        ex = -cw_ / 2 + (k + 0.5) * cw_ / 3
        f.box(ex, ccz + cd_ / 2 + 0.01, 0.0, (min(1.0, cw_ / 3 - 0.3), 0.04, 2.3), "steel")
        f.box(ex, ccz + cd_ / 2 + 0.03, 0.0, (0.02, 0.02, 2.3), "tower_line")
    lettrage.text(b, f, 0.0, ccz + cd_ / 2 + 0.02, 2.9, "TOUR F", 0.45, "tower_line", 0.03)
    rx_, rz_ = tw * 0.24, tcz + td * 0.22
    f.box(rx_, rz_, 0.0, (2.4, 0.8, 1.05), "tower_line")
    f.box(rx_, rz_, 1.05, (2.5, 0.9, 0.05), "marble")
    x_, z_ = f.at(rx_, rz_ - 0.8)
    kenney.place(b, "furniture-kit", "chairDesk", x_, z_, 0.04, f.rot, scale=2.0)
    _obstacle(b, f, rx_, rz_, 2.6, 1.0)
    sx_, sz_ = -tw * 0.25, tcz + td * 0.15
    x_, z_ = f.at(sx_, sz_)
    kenney.place(b, "furniture-kit", "rugRectangle", x_, z_, 0.04, f.rot, scale=2.4)
    x_, z_ = f.at(sx_, sz_ - 0.7)
    kenney.place(b, "furniture-kit", "loungeDesignSofa", x_, z_, 0.04, f.rot, scale=2.0)
    x_, z_ = f.at(sx_, sz_ + 0.4)
    kenney.place(b, "furniture-kit", "tableCoffeeGlass", x_, z_, 0.04, f.rot, scale=2.0)
    _obstacle(b, f, sx_, sz_, 2.4, 2.2)
    for lx in (-tw * 0.3, tw * 0.3):
        x_, z_ = f.at(lx, tcz - td * 0.3)
        kenney.place(b, "furniture-kit", "pottedPlant", x_, z_, 0.04, f.rot, height=1.6)
        b.obstacle(x_, z_, 0.6, 0.6)
    # ------------------------------------------------ la tour (au-dessus du hall) : morceau à part
    tb = MeshBuilder("Tour_Fut")
    rings = [[W(p) for p in ring] for ring in [mid] + local[1:]]
    for li in range(len(rings) - 1):
        lo_, hi_ = rings[li], rings[li + 1]
        for k in range(n):
            skin(tb, lo_[k], lo_[(k + 1) % n], hi_[k], hi_[(k + 1) % n], k, li + 1)
        for y in [lo_[0][2] + 3.6 * s for s in range(1, int((hi_[0][2] - lo_[0][2]) / 3.6) + 1)]:   # lignes d'étages
            ring = [at_y(a, c, y) for a, c in zip(lo_, hi_)]
            for k in range(n):
                _line3d(tb, ring[k], ring[(k + 1) % n], 0.025, "tower_mullion", 3)
    top = rings[-1]
    tb.face3d([(p[0], p[1], H) for p in reversed(top)], "tower_core")         # toit
    tb.face3d([(p[0], p[1], H) for p in top], "tower_core")
    tb.face3d([(p[0], p[1], lobby_h) for p in rings[0]], "tower_core")        # plafond du hall (deux faces)
    tb.face3d([(p[0], p[1], lobby_h) for p in reversed(rings[0])], "tower_core")
    for k in range(4):                                                         # plafonniers du hall
        x_, z_ = f.at(-tw * 0.25 + (k % 2) * tw * 0.5, tcz - td * 0.2 + (k // 2) * td * 0.4)
        tb.box((x_, z_, lobby_h - 0.1), (1.2, 1.2, 0.05), "lamp", f.rot)
    cx_, cz_ = sum(p[0] for p in top) / n, sum(p[1] for p in top) / n          # couronne technique et antenne
    tb.cylinder((cx_, cz_, H), tw * 0.22, 4.0, "tower_core", 10)
    tb.cylinder((cx_, cz_, H + 4.0), 0.25, 9.0, "steel", 6)
    tb.blob((cx_, cz_, H + 13.0), 0.35, "lamp")
    GATES["tour"].append({"obj": tb.finish(coll), "name": "fut", "side": "roof"})
    b.finish(collection)


# ======================================================================== bibliothèque universitaire
def bibliotheque(collection, lot, city):
    """Bibliothèque universitaire : bâtiment enduit crème à deux niveaux rythmé de grandes lames verticales bordeaux
    (pleine hauteur), fenêtres sombres en haut, grilles de fer forgé à losanges en bas ; avant-corps d'entrée habillé de
    lattes bordeaux verticales, panneau blanc « BIBLIOTHÈQUE UNIVERSITAIRE » ; entrée vitrée avec grilles de sécurité
    repliées, perron de quatre marches et rampe, bacs de béton plantés, mât et drapeau. Intérieur : salle de lecture
    (longues tables et chaises), rayonnages, banque de prêt, postes informatiques. Étage et toit à part."""
    from .commerces import _bookshelf, BOOKS  # noqa: F401  (rayonnages pleins de livres, mêmes couleurs)
    b = PlaceBuilder("Bibliotheque")
    rng = rng_for(88)
    f, ff, L, Dp = _frame(b, lot, city)
    hl, hd = L / 2 - 0.3, Dp / 2 - 0.3
    coll = bpy.data.collections.new("Lieu_bibliotheque_morceaux")
    bpy.context.scene.collection.children.link(coll)
    GATES["bibliotheque"] = []
    FIXTURES["bibliotheque"] = []
    bw = L - 2.0
    zf = hd - 4.5
    bd = min(zf + hd - 0.8, 13.0)
    zb = zf - bd
    x0, x1 = -bw / 2, bw / 2
    H1, H = 4.0, 8.0
    wt = 0.3
    ew = 5.6                                   # largeur de l'avant-corps d'entrée
    # Sol : cour en béton et bitume devant, pelouse sur les côtés.
    ff.box(0.0, 0.0, 0.03, (L - 0.2, Dp - 0.2, 0.02), "lawn")
    ff.box(0.0, (zf + hd) / 2, 0.034, (L - 0.2, hd - zf, 0.02), "bib_ground")
    # ------------------------------------------------ rez-de-chaussée : murs, sol
    f.box(0.0, zb + wt / 2, 0.0, (bw, wt, H1), "bib_render")
    _obstacle(b, f, 0.0, zb + wt / 2, bw, 0.4)
    for xx in (x0 + wt / 2, x1 - wt / 2):
        f.box(xx, (zb + zf) / 2, 0.0, (wt, bd, H1), "bib_render")
        _obstacle(b, f, xx, (zb + zf) / 2, 0.4, bd)
    ff.box(0.0, (zb + zf) / 2, 0.037, (bw - 2 * wt, bd - wt, 0.02), "bib_floor")
    for k in range(1, int(bw / 0.6)):
        ff.box(x0 + k * 0.6, (zb + zf) / 2, 0.058, (0.01, bd - wt, 0.002), "bib_floor_joint")
    # Façade : travées entre les lames bordeaux ; grilles à losanges au rez-de-chaussée.
    n_bays = max(4, int((bw - ew) / 2 / 2.4)) * 2
    side_w = (bw - ew) / 2
    bay = side_w / (n_bays // 2)
    for s_ in (-1, 1):
        for i in range(n_bays // 2):
            cx = s_ * (ew / 2 + (i + 0.5) * bay)
            f.box(cx, zf - wt / 2, 0.0, (bay, wt, 0.5), "bib_render")
            f.box(cx, zf - wt / 2, H1 - 0.5, (bay, wt, 0.5), "bib_render")
            f.box(cx, zf - wt / 2 + 0.05, 0.5, (bay - 0.9, 0.06, H1 - 1.0), "bib_glass")
            for gx in range(int((bay - 0.9) / 0.4) + 1):                           # grille : barreaux et losanges
                f.box(cx - (bay - 0.9) / 2 + gx * 0.4, zf - wt / 2 + 0.12, 0.5, (0.03, 0.03, H1 - 1.0), "bib_iron")
            for gy in (0.6, 1.6, 2.6):
                lettrage.stroke(b, f, cx - 0.25, gy + 0.3, cx, gy + 0.55, zf - wt / 2 + 0.12, 0.03, 0.02, "bib_iron")
                lettrage.stroke(b, f, cx, gy + 0.55, cx + 0.25, gy + 0.3, zf - wt / 2 + 0.12, 0.03, 0.02, "bib_iron")
                lettrage.stroke(b, f, cx + 0.25, gy + 0.3, cx, gy + 0.05, zf - wt / 2 + 0.12, 0.03, 0.02, "bib_iron")
                lettrage.stroke(b, f, cx, gy + 0.05, cx - 0.25, gy + 0.3, zf - wt / 2 + 0.12, 0.03, 0.02, "bib_iron")
            _obstacle(b, f, cx, zf - wt / 2, bay, 0.4)
    # Lames bordeaux pleine hauteur (rez-de-chaussée ici, étage dans le morceau du haut).
    blades = [s_ * (ew / 2 + i * bay) for s_ in (-1, 1) for i in range(1, n_bays // 2 + 1)]
    for bx in blades:
        f.box(bx, zf + 0.35, 0.0, (0.9, 0.7, H1), "bib_red")
        f.box(bx, zf + 0.35, H1 * 0.5, (0.92, 0.72, 0.03), "bib_red_dark")
        _obstacle(b, f, bx, zf + 0.35, 1.0, 0.8)
    # Avant-corps d'entrée : piles bordeaux, vitrage et portes, grilles de sécurité repliées.
    for s_ in (-1, 1):
        f.box(s_ * (ew / 2 - 0.3), zf + 0.6, 0.0, (0.6, 1.2, H1), "bib_red")
        _obstacle(b, f, s_ * (ew / 2 - 0.3), zf + 0.6, 0.7, 1.3)
    door_w = 2.0
    for s_ in (-1, 1):
        w = ew / 2 - 0.6 - door_w / 2
        cx = s_ * (door_w / 2 + w / 2)
        f.box(cx, zf + 0.6, 0.45, (w, 0.06, 2.9), "bib_glass")
        for k in range(int(w / 0.12)):                                             # grille repliée en accordéon
            f.box(cx - w / 2 + 0.06 + k * 0.12, zf + 0.68, 0.45, (0.025, 0.03 + 0.03 * (k % 2), 2.9), "bib_iron")
            if k % 4 == 1:
                f.box(cx - w / 2 + 0.06 + k * 0.12, zf + 0.7, 1.6, (0.04, 0.06, 0.08), "bib_red")
        _obstacle(b, f, cx, zf + 0.6, w, 0.3)
    f.box(0.0, zf + 0.6, 3.35, (ew - 1.2, 0.3, H1 - 3.35), "bib_render")
    f.box(0.0, zf + 0.6, 0.45, (door_w + 0.2, 0.08, 0.06), "sign_white")
    for s_, name in ((-1, "porte_gauche"), (1, "porte_droite")):                   # portes vitrées (à part)
        leaf = MeshBuilder("Bibliotheque_" + name)
        lf = Frame(leaf, 0.0, 0.0, f.rot)
        hinge_l = s_ * door_w / 2
        mid = hinge_l - s_ * door_w / 4
        lf.box(mid, zf + 0.6, 0.45, (door_w / 2 - 0.04, 0.05, 2.4), "bib_glass")
        lf.box(mid, zf + 0.6, 0.45, (door_w / 2 - 0.04, 0.07, 0.08), "sign_white")
        lf.box(hinge_l - s_ * 0.04, zf + 0.6, 0.45, (0.07, 0.07, 2.4), "sign_white")
        lf.box(hinge_l - s_ * (door_w / 2 - 0.12), zf + 0.66, 1.4, (0.04, 0.05, 0.3), "bib_iron")
        lf.box(mid, zf + 0.64, 1.5, (0.3, 0.01, 0.4), "sign_white")                 # affichette
        gx, gz = f.at(0.0, zf + 0.6)
        inward = (f.at(0.0, zf - 0.4)[0] - gx, f.at(0.0, zf - 0.4)[1] - gz)
        hinge, swing = _swing_toward(f, hinge_l, zf + 0.6, s_, inward)
        GATES["bibliotheque"].append({"obj": leaf.finish(coll), "name": name, "hinge": hinge, "swing": swing,
                                      "near": (gx + lot["w"] / 2, gz + lot["d"] / 2), "radius": 2.6})
    # Perron de quatre marches basses (on marche de plain-pied dans le jeu) et rampe d'accès.
    for j in range(4):
        f.box(0.0, zf + 1.1 + j * 0.32, 0.0, (door_w + 1.6, 0.32, 0.13 - j * 0.03), "bib_step")
    f.box(ew / 2 + 1.6, zf + 1.6, 0.0, (2.6, 1.4, 0.1), "bib_step")
    _obstacle(b, f, ew / 2 + 1.6, zf + 1.6, 2.6, 1.4)
    for lx in (-(ew / 2 + 1.4), ew / 2 + 4.2):                                     # bacs de béton plantés
        f.box(lx, zf + 1.4, 0.0, (1.8, 1.1, 0.75), "bib_concrete")
        for k in range(5):
            x_, z_ = f.at(lx - 0.6 + k * 0.3, zf + 1.4 + rng.uniform(-0.25, 0.25))
            tropical_at(b, x_, z_, 0.75, rng.uniform(0.55, 0.8), rng, 5)
        _obstacle(b, f, lx, zf + 1.4, 1.9, 1.2)
    # ------------------------------------------------ intérieur : rayonnages, salle de lecture, banque de prêt
    m, fm = fixture_mesh("Bibliotheque_Rayonnages", f)
    n_sh = int((bw - 1.4) / 1.2)
    for k in range(n_sh):
        _bookshelf(m, fm, x0 + 0.7 + 0.6 + k * 1.2, zb + 0.5, 1.15, 2.4, rng)
    _obstacle(b, f, 0.0, zb + 0.5, bw - 0.8, 0.6)
    FIXTURES["bibliotheque"].append({"id": "book_shelf", "rotation": _use_rotation(f, 0.0, 1.0), "mesh": m,
                                     **_fixture_rect(f, x0 + 0.6, zb + 0.2, x1 - 0.6, zb + 1.1)})
    for row in range(2):                                                           # rayonnages doubles (épis)
        for s_ in (-1, 1):
            ex = s_ * (bw / 2 - 2.0)
            ez = zb + 2.8 + row * 2.6
            m, _ = fixture_mesh("Bibliotheque_Epi_%d_%d" % (row, s_ + 1), f)
            for face in (1, -1):
                fr = Frame(m, *f.at(ex, ez + face * 0.25), f.rot + (0.0 if face > 0 else math.pi))
                _bookshelf(m, fr, 0.0, 0.0, 2.3, 1.8, rng, depth=0.45)
            _obstacle(b, f, ex, ez, 2.5, 1.1)
            FIXTURES["bibliotheque"].append({"id": "book_shelf", "rotation": _use_rotation(f, 0.0, 1.0), "mesh": m,
                                             **_fixture_rect(f, ex - 1.25, ez - 0.55, ex + 1.25, ez + 0.55)})
    for k in range(2):                                                             # salle de lecture : longues tables
        tz = zb + 3.2 + k * 2.6
        f.rbox(0.0, tz, 0.72, (4.4, 1.1, 0.04), "bib_table", 0.012)               # plateau
        f.rbox(0.0, tz, 0.62, (4.2, 0.9, 0.1), "bib_table", 0.01)                    # ceinture
        f.rbox(0.0, tz, 0.745, (4.0, 0.08, 0.04), "bib_iron", 0.01)                  # goulotte de prises
        for s1 in (-2.05, 2.05):
            for s2 in (-0.4, 0.4):
                x_, z_ = f.at(s1, tz + s2)
                b.cylinder((x_, z_, 0.0), 0.035, 0.62, "bib_table", 14)
        for j in range(4):
            for s_ in (-1, 1):
                x_, z_ = f.at(-1.65 + j * 1.1, tz + s_ * 0.8)
                kenney.place(b, "furniture-kit", "chair", x_, z_, 0.04, f.rot + (math.pi if s_ > 0 else 0.0), scale=2.0)
            x_, z_ = f.at(-1.65 + j * 1.1, tz)
            kenney.place(b, "furniture-kit", "lampSquareTable", x_, z_, 0.8, f.rot, scale=1.6)
            if rng.random() < 0.6:
                f.box(-1.65 + j * 1.1 + 0.3, tz + 0.2, 0.76, (0.3, 0.22, 0.04), rng.choice(BOOKS))
        _obstacle(b, f, 0.0, tz, 4.6, 2.4)
        FIXTURES["bibliotheque"].append({"id": "book_table", "rotation": _use_rotation(f, 0.0, 1.0),
                                         **_fixture_rect(f, -2.3, tz - 0.6, 2.3, tz + 0.6)})
    bx_, bz_ = -bw / 2 + 2.4, zf - 1.8                                             # banque de prêt et ordinateurs
    f.rbox(bx_, bz_, 0.0, (2.9, 0.7, 0.1), "bib_iron", 0.01)                      # socle en retrait
    f.rbox(bx_, bz_, 0.1, (3.0, 0.8, 0.95), "bib_red", 0.025)
    for q in range(int(2.9 / 0.1)):                                                 # lattes (côté public)
        f.rbox(bx_ - 1.45 + 0.05 + q * 0.1, bz_ + 0.41, 0.14, (0.06, 0.02, 0.86), "bib_red_dark", 0.005)
    f.rbox(bx_, bz_, 1.05, (3.1, 0.9, 0.05), "bib_table", 0.015)
    for j in range(2):
        x_, z_ = f.at(bx_ - 0.7 + j * 1.4, bz_ - 0.1)
        kenney.place(b, "furniture-kit", "computerScreen", x_, z_, 1.1, f.rot + math.pi, scale=1.8)
        x_, z_ = f.at(bx_ - 0.7 + j * 1.4, bz_ - 0.85)
        kenney.place(b, "furniture-kit", "chairDesk", x_, z_, 0.04, f.rot, scale=2.0)
    _obstacle(b, f, bx_, bz_, 3.2, 1.0)
    lettrage.text(b, f, bx_, bz_ + 0.46, 0.4, "PRÊT", 0.25, "sign_white", 0.02)
    x_, z_ = f.at(bx_ - 0.7, bz_ - 0.85)                                             # place du bibliothécaire (townies.xml)
    p0_, p1_ = f.at(0.0, 0.0), f.at(0.0, 1.0)
    AMBIENT.setdefault("spots", {}).setdefault("bibliotheque", {})["bibliothecaire"] = {
        "x": round(x_, 3), "z": round(z_, 3), "seat": 0.5, "yaw": round(math.atan2(p1_[0] - p0_[0], p1_[1] - p0_[1]), 4)}
    for k in range(3):                                                             # postes informatiques
        px = bw / 2 - 1.2
        pz = zf - 1.6 - k * 1.4
        f.rbox(px, pz, 0.72, (0.8, 1.2, 0.035), "bib_table", 0.01)
        for s1 in (-0.35, 0.35):
            f.rbox(px + s1, pz, 0.0, (0.04, 1.1, 0.72), "bib_iron", 0.008)          # piètement en luge
        x_, z_ = f.at(px + 0.1, pz)
        kenney.place(b, "furniture-kit", "computerScreen", x_, z_, 0.79, f.rot - math.pi / 2, scale=1.8)
        x_, z_ = f.at(px - 0.75, pz)
        kenney.place(b, "furniture-kit", "chairDesk", x_, z_, 0.04, f.rot + math.pi / 2, scale=2.0)
        _obstacle(b, f, px, pz, 0.9, 1.3)
    # ------------------------------------------------ étage, lames hautes, enseigne et toit : morceau à part
    up = MeshBuilder("Bibliotheque_Etage")
    uf = Frame(up, 0.0, 0.0, f.rot)
    for i in range(4):
        uf.box(x0 + bw * (i + 0.5) / 4, (zb + zf) / 2, H1 - 0.1, (2.0, 0.4, 0.05), "lamp")
    uf.box(0.0, (zb + zf) / 2, H1, (bw, bd, 0.25), "bib_render")
    uf.box(0.0, zb + wt / 2, H1, (bw, wt, H - H1), "bib_render")
    for xx in (x0 + wt / 2, x1 - wt / 2):
        uf.box(xx, (zb + zf) / 2, H1, (wt, bd, H - H1), "bib_render")
    for s_ in (-1, 1):
        for i in range(n_bays // 2):
            cx = s_ * (ew / 2 + (i + 0.5) * bay)
            uf.box(cx, zf - wt / 2, H1, (bay, wt, 0.4), "bib_render")
            uf.box(cx, zf - wt / 2, H - 0.9, (bay, wt, 0.9), "bib_render")
            uf.box(cx, zf - wt / 2 + 0.05, H1 + 0.4, (bay - 0.9, 0.06, H - H1 - 1.3), "bib_glass_dark")
            uf.box(cx, zf - wt / 2 + 0.08, H1 + 0.4, (0.04, 0.04, H - H1 - 1.3), "bib_frame")
    for bx in blades:
        uf.box(bx, zf + 0.35, H1, (0.9, 0.7, H - H1 + 0.4), "bib_red")
        uf.box(bx, zf + 0.35, H1 + (H - H1) * 0.5, (0.92, 0.72, 0.03), "bib_red_dark")
    uf.box(0.0, zf + 0.6, H1, (ew, 1.2, H - H1 + 0.6), "bib_red")                  # avant-corps : lattes bordeaux
    for k in range(int(ew / 0.5) + 1):
        uf.box(-ew / 2 + k * ew / int(ew / 0.5), zf + 1.22, H1 - 0.4, (0.04, 0.05, H - H1 + 1.0), "bib_red_dark")
    uf.box(0.0, zf + 1.24, H1 - 0.45, (ew, 0.06, 0.12), "bib_red_dark")
    uf.box(0.0, zf + 1.28, H1 + 1.3, (ew - 1.0, 0.06, 1.6), "sign_white")         # panneau de l'enseigne
    uf.box(0.0, zf + 1.26, H1 + 1.25, (ew - 0.9, 0.05, 1.7), "bib_red_dark")
    lettrage.text(up, uf, 0.0, zf + 1.31, H1 + 2.2, "BIBLIOTHÈQUE", 0.42, "bib_letters", 0.03, 0.18)
    lettrage.text(up, uf, 0.0, zf + 1.31, H1 + 1.55, "UNIVERSITAIRE", 0.42, "bib_letters", 0.03, 0.18)
    uf.box(0.0, (zb + zf) / 2, H, (bw + 0.2, bd + 0.2, 0.25), "bib_render")       # toit plat, acrotère
    uf.box(-bw / 2 + 2.0, zf - 1.0, H + 0.25, (1.2, 1.2, 1.6), "bib_render")       # édicule (photo)
    GATES["bibliotheque"].append({"obj": up.finish(coll), "name": "etage", "side": "roof"})
    b.finish(collection)


# ======================================================================== aéroport
def aeroport(collection, lot, city):
    """Aéroport international : aérogare vitrée tout en longueur sous un immense toit plat en porte-à-faux, porté par
    de fines colonnes inclinées ; enseigne « AÉROPORT INTERNATIONAL » sur le toit ; route des départs surélevée devant
    la façade (piles de couleur, garde-corps, oriflammes lilas), dépose-minute dessous, îlots de pelouse ; piste
    (axe, seuils, bords), aire de stationnement, tour de contrôle ; un avion de ligne prêt au décollage en bout de piste
    et un autre stationné, escalier et chariots à bagages. On entre au rez-de-chaussée : enregistrement, écran des
    départs, sièges, café. L'étage, la route surélevée et le toit sont un morceau à part (masqué en vue coupée)."""
    from .avions import airliner
    b = PlaceBuilder("Aeroport")
    rng = rng_for(89)
    f, ff, L, Dp = _frame(b, lot, city)
    hl, hd = L / 2 - 0.3, Dp / 2 - 0.3
    coll = bpy.data.collections.new("Lieu_aeroport_morceaux")
    bpy.context.scene.collection.children.link(coll)
    GATES["aeroport"] = []
    FIXTURES["aeroport"] = []
    if L < Dp:
        raise ValueError("aéroport : la parcelle doit longer la rue par son grand côté")
    # ------------------------------------------------ sol : pelouse, piste, voies, aire de stationnement
    ff.box(0.0, 0.0, 0.03, (L - 0.2, Dp - 0.2, 0.02), "lawn")
    rz0, rz1 = -hd + 0.4, -hd + 0.4 + 13.0                                        # piste (au fond, côté opposé à la rue)
    rc = (rz0 + rz1) / 2
    ff.box(0.0, rc, 0.034, (L - 2.0, rz1 - rz0 + 1.0, 0.02), "apt_shoulder")
    ff.box(0.0, rc, 0.04, (L - 4.0, rz1 - rz0, 0.02), "apt_runway")
    for s_ in (-1, 1):                                                            # lignes de bord
        ff.box(0.0, rc + s_ * ((rz1 - rz0) / 2 - 0.4), 0.062, (L - 6.0, 0.2, 0.003), "line")
    x = -hl + 12.0
    while x < hl - 12.0:                                                          # axe en pointillés
        ff.box(x, rc, 0.062, (4.5, 0.3, 0.003), "line")
        x += 9.0
    for s_ in (-1, 1):                                                            # seuils (touches de piano)
        for k in range(8):
            ff.box(s_ * (hl - 6.0), rc - 4.2 + k * 1.2, 0.062, (4.0, 0.6, 0.003), "line")
        ff.box(s_ * (hl - 10.5), rc, 0.062, (0.4, rz1 - rz0 - 1.4, 0.003), "line")
        lx_ = s_ * (hl - 14.5)
        for k in range(6):                                                        # zone de toucher des roues
            ff.box(lx_, rc + (k - 2.5) * 0.9, 0.062, (3.0, 0.35, 0.003), "line")
    for k in range(int((L - 6.0) / 6.0)):                                         # feux de bord de piste
        for s_ in (-1, 1):
            x_, z_ = f.at(-hl + 3.0 + k * 6.0, rc + s_ * ((rz1 - rz0) / 2 + 0.3))
            b.cylinder((x_, z_, 0.0), 0.08, 0.25, "steel", 6)
            b.blob((x_, z_, 0.3), 0.07, "apt_light")
    az0, az1 = rz1 + 0.5, hd - 0.4                                                # aire de stationnement
    ax0, ax1 = 34.0, hl - 2.0
    ff.box((ax0 + ax1) / 2, (az0 + az1) / 2, 0.036, (ax1 - ax0, az1 - az0, 0.02), "apt_apron")
    ff.box((ax0 + ax1) / 2, (az0 + az1) / 2 - 1.0, 0.063, (ax1 - ax0 - 4.0, 0.25, 0.003), "apt_yellow")
    ff.box(-hl + 20.0, (rz1 + hd) / 2, 0.036, (14.0, hd - rz1, 0.02), "apt_apron")  # bretelle côté tour
    # ------------------------------------------------ aérogare : rez-de-chaussée (hall d'enregistrement)
    tx0, tx1 = -28.0, 28.0
    tz0, tz1 = rz1 + 1.2, hd - 6.2                                                # façade côté ville en tz1
    H1, H2, Hr = 5.0, 12.0, 13.0
    wt = 0.3
    ff.box(0.0, (tz0 + tz1) / 2, 0.038, (tx1 - tx0, tz1 - tz0, 0.02), "apt_floor")
    for k in range(1, int((tx1 - tx0) / 1.2)):
        ff.box(tx0 + k * 1.2, (tz0 + tz1) / 2, 0.059, (0.01, tz1 - tz0, 0.002), "apt_floor_joint")
    f.box(0.0, tz0, 0.0, (tx1 - tx0, wt, H1), "apt_glass")                        # côté pistes (vitré)
    _obstacle(b, f, 0.0, tz0, tx1 - tx0, 0.4)
    for xx in (tx0, tx1):
        f.box(xx, (tz0 + tz1) / 2, 0.0, (wt, tz1 - tz0, H1), "apt_concrete")
        _obstacle(b, f, xx, (tz0 + tz1) / 2, 0.4, tz1 - tz0)
    door_w = 3.0
    for u0, u1 in ((tx0, -door_w / 2), (door_w / 2, tx1)):                         # façade côté ville : vitrée
        f.box((u0 + u1) / 2, tz1, 0.0, (u1 - u0, 0.12, H1), "apt_glass")
        _obstacle(b, f, (u0 + u1) / 2, tz1, u1 - u0, 0.4)
    f.box(0.0, tz1, 2.8, (door_w, 0.12, H1 - 2.8), "apt_glass")
    for k in range(int((tx1 - tx0) / 2.0) + 1):                                   # montants des deux façades
        for zz_ in (tz0, tz1):
            f.box(tx0 + k * 2.0, zz_ + 0.08, 0.0, (0.08, 0.1, H1), "apt_mullion")
    for s_, name in ((-1, "porte_gauche"), (1, "porte_droite")):                   # portes coulissantes vitrées
        leaf = MeshBuilder("Aeroport_" + name)
        lf = Frame(leaf, 0.0, 0.0, f.rot)
        hinge_l = s_ * door_w / 2
        mid = hinge_l - s_ * door_w / 4
        lf.box(mid, tz1, 0.0, (door_w / 2 - 0.04, 0.06, 2.75), "apt_glass")
        lf.box(mid, tz1, 0.0, (door_w / 2 - 0.04, 0.08, 0.08), "apt_mullion")
        lf.box(mid, tz1, 2.67, (door_w / 2 - 0.04, 0.08, 0.08), "apt_mullion")
        gx, gz = f.at(0.0, tz1)
        inward = (f.at(0.0, tz1 - 1.0)[0] - gx, f.at(0.0, tz1 - 1.0)[1] - gz)
        hinge, swing = _swing_toward(f, hinge_l, tz1, s_, inward)
        GATES["aeroport"].append({"obj": leaf.finish(coll), "name": name, "hinge": hinge, "swing": swing,
                                  "near": (gx + lot["w"] / 2, gz + lot["d"] / 2), "radius": 2.6})
    # Intérieur (d'après l'image du joueur), d'ouest en est : café et boutique hors taxes, sièges d'attente, accueil
    # (au centre, face à l'entrée), enregistrement et écran des départs, contrôle de sécurité, portes d'embarquement.
    def seats(lx, lz, n=3, face=1):
        """Rangée de sièges violets sur poutre (face : +1 vers +lz) : modèle airport_seats (trois places)."""
        kenney.model(b, "airport_seats", *f.at(lx, lz), 0.0, f.rot + (0.0 if face > 0 else math.pi), recolor="apt_seat")
        _obstacle(b, f, lx, lz, n * 0.6 + 0.1, 0.7)

    def planter(lx, lz):
        f.rbox(lx, lz, 0.0, (0.66, 0.66, 0.06), "steel", 0.01)                    # socle en retrait
        f.rbox(lx, lz, 0.06, (0.7, 0.7, 0.49), "sign_white", 0.03)
        f.rbox(lx, lz, 0.52, (0.74, 0.74, 0.04), "sign_white", 0.015)             # rebord
        x_, z_ = f.at(lx, lz)
        tropical_at(b, x_, z_, 0.55, 1.0, None, 7)
        _obstacle(b, f, lx, lz, 0.8, 0.8)

    def hang(lx, lz, text, w=None):
        w = w or max(2.2, len(text) * 0.22 + 0.8)
        f.rbox(lx, lz, 3.6, (w, 0.08, 0.5), "apt_sign_blue", 0.02)
        lettrage.text(b, f, lx + 0.2, lz + 0.05, 3.72, text, 0.24, "sign_white", 0.02)
        for s_ in (-1, 1):
            x_, z_ = f.at(lx + s_ * (w / 2 - 0.2), lz)
            b.cylinder((x_, z_, 4.1), 0.01, H1 - 4.1, "steel", 4)
    mid = (tz0 + tz1) / 2
    # Café (devant, à l'ouest) : comptoir, vitrine à pâtisseries, machine à café, tables rondes et chaises.
    cx_, cz_ = tx0 + 4.0, tz1 - 4.2
    f.rbox(cx_, cz_ - 0.02, 0.0, (3.1, 0.82, 0.1), "apt_dark", 0.01)              # socle en retrait
    f.rbox(cx_, cz_, 0.1, (3.2, 0.9, 0.95), "counter_wood", 0.025)
    for q in range(int(3.1 / 0.1)):                                               # façade à lattes (côté salle, +lz)
        f.rbox(cx_ - 1.55 + 0.05 + q * 0.1, cz_ + 0.46, 0.14, (0.065, 0.02, 0.86), "counter_wood", 0.005)
    f.rbox(cx_, cz_, 1.05, (3.3, 1.0, 0.05), "apt_floor", 0.015)
    f.rbox(cx_ + 0.8, cz_, 1.1, (1.0, 0.6, 0.02), "apt_floor", 0.006)             # vitrine à pâtisseries
    f.rbox(cx_ + 0.8, cz_, 1.12, (1.0, 0.6, 0.43), "glass_clear", 0.02)
    for q in range(6):                                                            # pâtisseries
        x_, z_ = f.at(cx_ + 0.45 + (q % 3) * 0.35, cz_ - 0.12 + (q // 3) * 0.24)
        b.cylinder((x_, z_, 1.12), 0.09, 0.015, "sign_white", 16)
        b.blob((x_, z_, 1.16), 0.07, ("lane_yellow", "bar_coral" if "bar_coral" in PALETTE else "lane_red", "counter_wood")[q % 3], (1.0, 1.0, 0.55))
    x_, z_ = f.at(cx_ - 0.9, cz_)
    kenney.place(b, "furniture-kit", "kitchenCoffeeMachine", x_, z_, 1.1, f.rot, scale=2.0)
    f.rbox(cx_, tz1 - 5.4, 0.0, (3.6, 0.3, 2.4), "counter_wood", 0.02)
    for r_ in range(3):                                                           # étagères de tasses et de paquets
        f.rbox(cx_, tz1 - 5.22, 1.2 + r_ * 0.38, (3.3, 0.22, 0.03), "apt_floor", 0.008)
        for q in range(10):
            x_, z_ = f.at(cx_ - 1.5 + q * 0.33, tz1 - 5.2)
            if (q + r_) % 3 == 0:
                b.cylinder((x_, z_, 1.23 + r_ * 0.38), 0.04, 0.09, "sign_white", 12)
            else:
                b.rbox((x_, z_, 1.23 + r_ * 0.38), (0.12, 0.08, 0.2), ("counter_wood", "apt_sign_blue", "lane_yellow")[(q + r_) % 3], f.rot, 0.01)
    hang(cx_, cz_ - 0.6, "CAFÉ", 2.0)
    _obstacle(b, f, cx_, cz_ - 0.5, 3.4, 2.0)
    for k in range(4):
        tx_, tzz = tx0 + 2.4 + (k % 2) * 3.0, tz1 - 2.6 + (k // 2) * 1.6
        x_, z_ = f.at(tx_, tzz)
        kenney.place(b, "furniture-kit", "tableRound", x_, z_, 0.04, f.rot, scale=1.6)
        tr = kenney.size("furniture-kit", "tableRound").x * 1.6 / 2
        kenney.around(b, f, "chair", tx_, tzz, tr, 2, 0.0, scale=1.8, gap=0.08)
        _obstacle(b, f, tx_, tzz, 1.8, 0.9)
    # Boutique hors taxes (derrière, à l'ouest) : étagères de produits, comptoir.
    dx0 = tx0 + 1.0
    for k in range(3):
        sx = dx0 + 0.6 + k * 2.0
        f.rbox(sx, tz0 + 0.98, 0.0, (1.56, 0.46, 0.1), "apt_dark", 0.01)          # plinthe
        f.rbox(sx, tz0 + 0.8, 0.1, (1.6, 0.1, 1.7), "shelf_white", 0.015)          # fond
        for e in (-0.78, 0.78):
            f.rbox(sx + e, tz0 + 1.0, 0.0, (0.04, 0.5, 1.8), "shelf_white", 0.01)  # joues
        for r_ in range(4):
            f.rbox(sx, tz0 + 1.02, 0.1 + r_ * 0.5, (1.52, 0.46, 0.03), "shelf_white", 0.008)
        f.rbox(sx, tz0 + 1.0, 1.8, (1.64, 0.52, 0.06), "apt_sign_blue", 0.015)      # chapeau
        for r_ in range(3):
            from .commerces import _products
            _products(f, sx - 0.75, sx + 0.75, tz0 + 1.15, 0.3 + r_ * 0.5, rng, 0.25)
        _obstacle(b, f, sx, tz0 + 1.0, 1.7, 0.6)
    f.rbox(dx0 + 3.0, tz0 + 3.0, 0.0, (1.8, 0.6, 1.0), "counter_wood", 0.02)
    f.rbox(dx0 + 3.0, tz0 + 3.0, 1.0, (1.9, 0.7, 0.04), "apt_floor", 0.012)
    _obstacle(b, f, dx0 + 3.0, tz0 + 3.0, 1.9, 0.7)
    hang(dx0 + 2.6, tz0 + 1.8, "BOUTIQUE HORS TAXES", 4.6)
    # Sièges d'attente et jardinières (ouest du centre).
    for i in range(2):
        for j in range(3):
            seats(-15.0 + i * 4.5, mid - 2.6 + j * 2.0, 3, 1 if j % 2 == 0 else -1)
    planter(-12.8, mid - 1.6)
    planter(-12.8, mid + 1.4)
    # Accueil (comptoir rond au centre, face à l'entrée) et bouquet.
    ix, iz = 0.0, tz1 - 3.2
    for q in range(10):
        a = q * math.tau / 10
        x_, z_ = f.at(ix + 1.1 * math.cos(a), iz + 1.1 * math.sin(a))
        b.rbox((x_, z_, 0.0), (0.72, 0.35, 1.05), "counter_wood", f.rot - a + math.pi / 2, 0.015)
    x_, z_ = f.at(ix, iz)
    b.cylinder((x_, z_, 1.05), 1.3, 0.05, "apt_floor", 20)
    kenney.place(b, "furniture-kit", "computerScreen", *f.at(ix - 0.3, iz - 0.2), 1.1, f.rot + math.pi, scale=1.6)
    f.box(ix, iz + 1.15, 0.5, (0.4, 0.02, 0.4), "apt_sign_blue")
    lettrage.text(b, f, ix, iz + 1.18, 0.6, "I", 0.25, "sign_white", 0.02)
    _obstacle(b, f, ix, iz, 2.6, 2.6)
    # Enregistrement (fond, à l'est du centre) : huit comptoirs à écrans, tapis à bagages, files à cordons.
    k0 = 3.0
    for k in range(8):
        kx = k0 + k * 1.6
        f.rbox(kx, tz0 + 1.38, 0.0, (1.14, 0.62, 0.08), "apt_dark", 0.01)          # socle en retrait
        f.rbox(kx, tz0 + 1.4, 0.08, (1.2, 0.7, 0.97), "apt_counter", 0.025)
        f.rbox(kx, tz0 + 1.76, 0.6, (1.0, 0.02, 0.25), "apt_sign_blue", 0.006)      # bandeau (côté passagers)
        f.rbox(kx, tz0 + 1.4, 1.05, (1.3, 0.8, 0.05), "apt_floor", 0.015)
        f.rbox(kx, tz0 + 0.5, 0.0, (1.2, 0.35, 0.38), "apt_counter", 0.02)          # tapis à bagages : caisson
        f.rbox(kx, tz0 + 0.5, 0.38, (1.16, 0.33, 0.04), "apt_belt", 0.01)           # bande
        for e in (-0.58, 0.58):
            f.rbox(kx + e, tz0 + 0.5, 0.38, (0.03, 0.37, 0.09), "steel", 0.008)      # rebords
        f.rbox(kx - 0.45, tz0 + 0.9, 0.0, (0.3, 0.4, 0.12), "steel", 0.02)          # balance à bagages
        x_, z_ = f.at(kx, tz0 + 1.5)
        kenney.place(b, "furniture-kit", "computerScreen", x_, z_, 1.1, f.rot, scale=1.5)
    _obstacle(b, f, k0 + 3.5 * 1.6, tz0 + 1.1, 8 * 1.6, 1.6)
    hang(k0 + 3.5 * 1.6, tz0 + 1.9, "ENREGISTREMENT", 5.0)
    for k in range(4):                                                           # cordons des files
        from .loisirs import _stanchions
        _stanchions(b, f, [(k0 + 0.2 + k * 3.2, tz0 + 3.2), (k0 + 1.4 + k * 3.2, tz0 + 3.2)], 0.1, "steel", "apt_seat", False)
    for i in range(2):
        seats(k0 + 2.5 + i * 5.0, mid + 2.2, 3, -1)
    planter(k0 + 5.0, mid + 2.2)
    # Écran des départs (sur la cloison de la sécurité), contrôle de sûreté (portique, tapis à rayons X, agent).
    sx = tx1 - 9.0
    f.box(sx, mid, 0.0, (0.2, tz1 - tz0 - 5.0, H1 - 0.5), "apt_concrete")         # cloison (passage côté fond)
    _obstacle(b, f, sx, mid + 1.2, 0.3, tz1 - tz0 - 5.0)
    f.box(sx - 0.15, mid + 1.5, 1.4, (0.06, 3.2, 2.2), "apt_dark")
    for r_ in range(7):
        f.box(sx - 0.19, mid + 0.2 + r_ * 0.4, 1.6, (0.01, 0.5, 0.15), "apt_yellow" if r_ % 2 else "apt_screen")
        f.box(sx - 0.19, mid + 1.9, 1.6 + r_ * 0.27, (0.01, 2.0, 0.12), "apt_screen" if r_ % 2 else "apt_yellow")
    f.box(sx - 0.17, mid + 1.5, 3.7, (0.04, 3.2, 0.4), "apt_sign_blue")
    g_ = Frame(b, *f.at(sx - 0.2, mid + 1.5), f.rot - math.pi / 2)
    lettrage.text(b, g_, 0.0, 0.0, 3.78, "DÉPARTS", 0.24, "sign_white", 0.02)
    gz_ = tz0 + 2.0                                                               # passage de sûreté (côté fond)
    f.rbox(sx + 1.2, gz_ - 0.5, 0.0, (0.8, 2.4, 0.72), "apt_counter", 0.02)      # tapis à rayons X : convoyeur
    f.rbox(sx + 1.2, gz_ - 0.5, 0.72, (0.7, 2.4, 0.03), "apt_belt", 0.008)
    f.rbox(sx + 1.2, gz_ - 0.5, 0.75, (0.86, 1.0, 0.75), "rack_grey", 0.05)        # tunnel
    f.rbox(sx + 1.2, gz_ - 0.5, 0.75, (0.6, 1.02, 0.45), "apt_dark", 0.01)          # ouverture (rideau)
    for q in range(6):                                                            # lanières du rideau
        f.rbox(sx + 0.95 + q * 0.1, gz_ - 1.01, 0.8, (0.07, 0.01, 0.38), "apt_belt", 0.003)

    for s_ in (-0.45, 0.45):                                                      # portique détecteur
        f.rbox(sx + 2.4 + s_, gz_, 0.0, (0.12, 0.5, 2.2), "rack_grey", 0.04)
        for q in range(6):                                                        # voyants
            f.rbox(sx + 2.4 + s_ * 0.86, gz_ + 0.26, 0.5 + q * 0.25, (0.03, 0.01, 0.06), "lane_yellow" if q % 2 else "poster_green", 0.004)
    f.rbox(sx + 2.4, gz_, 2.2, (1.04, 0.5, 0.16), "rack_grey", 0.04)
    hang(sx + 1.8, gz_ + 0.9, "CONTRÔLE DE SÉCURITÉ", 4.8)
    _obstacle(b, f, sx + 1.2, gz_ - 0.5, 0.9, 2.5)
    # Portes d'embarquement A1 à A3 (mur côté pistes, à l'est) : portes, écrans, enseignes ; sièges ; toilettes.
    for k in range(3):
        gx_ = sx + 2.0 + k * 2.4
        f.box(gx_, tz0 + 0.2, 0.0, (1.6, 0.1, 2.4), "apt_dark")
        f.box(gx_ - 0.2, tz0 + 0.27, 0.0, (0.02, 0.03, 2.4), "rack_grey")
        f.box(gx_ + 0.95, tz0 + 0.3, 1.4, (0.4, 0.05, 0.3), "apt_screen")
        f.box(gx_, tz0 + 0.3, 2.65, (1.6, 0.06, 0.4), "apt_sign_blue")
        lettrage.text(b, f, gx_ + 0.15, tz0 + 0.34, 2.73, "PORTE A%d" % (k + 1), 0.18, "sign_white", 0.015)
    for i in range(2):
        seats(sx + 3.6 + i * 3.0, mid + 0.8, 3, 1)
        seats(sx + 3.6 + i * 3.0, mid + 2.8, 3, -1)
    f.box(tx1 - 1.2, tz1 - 1.6, 0.0, (1.8, 0.15, 2.4), "apt_concrete")            # toilettes
    for s_, col in ((-0.45, "poster_blue"), (0.45, "flag_lilac")):
        f.box(tx1 - 1.2 + s_, tz1 - 1.67, 0.0, (0.7, 0.03, 2.1), col)
    _obstacle(b, f, tx1 - 1.2, tz1 - 1.2, 1.9, 1.0)
    for lx, lz in ((tx0 + 0.6, mid), (-7.0, tz1 - 0.8), (7.0, tz1 - 0.8), (tx1 - 0.6, tz0 + 0.8)):
        x_, z_ = f.at(lx, lz)
        kenney.place(b, "furniture-kit", "pottedPlant", x_, z_, 0.04, f.rot, height=1.6)
        b.obstacle(x_, z_, 0.6, 0.6)
    # Habitants (townies.xml) : postes du personnel (accueil, enregistrement, café, sûreté), sièges de voyageurs ; zone
    # de l'aérogare où pilotes et hôtesses se promènent.
    spots = AMBIENT.setdefault("spots", {}).setdefault("aeroport", {})
    p0_, p1_ = f.at(0.0, 0.0), f.at(0.0, 1.0)
    yaw_z = math.atan2(p1_[0] - p0_[0], p1_[1] - p0_[1])                          # tourné vers +lz (la ville)
    q0_, q1_ = f.at(0.0, 0.0), f.at(-1.0, 0.0)
    yaw_mx = math.atan2(q1_[0] - q0_[0], q1_[1] - q0_[1])                         # tourné vers -lx

    def spot(name, lx, lz, yaw, seat=None):
        x_, z_ = f.at(lx, lz)
        spots[name] = {"x": round(x_, 3), "z": round(z_, 3), "yaw": round(yaw, 4)}
        if seat:
            spots[name]["seat"] = seat
    spot("accueil", ix, iz, yaw_z)
    spot("enregistrement_1", k0 + 1.6, tz0 + 0.95, yaw_z)
    spot("enregistrement_2", k0 + 5 * 1.6, tz0 + 0.95, yaw_z)
    spot("cafe", cx_, tz1 - 4.85, yaw_z)
    spot("surete", sx + 3.3, gz_ + 0.2, yaw_mx)
    spot("voyageur_1", -15.0 - 0.6, mid - 2.6, yaw_z, 0.5)
    spot("voyageur_2", -15.0 + 4.5 + 0.6, mid - 0.6, yaw_z + math.pi, 0.5)
    spot("voyageur_3", sx + 3.6, mid + 0.8, yaw_z, 0.5)
    spot("voyageur_4", sx + 3.6 + 3.0 - 0.6, mid + 2.8, yaw_z + math.pi, 0.5)
    corners = [f.at(tx0 + 0.6, tz0 + 2.4), f.at(tx1 - 0.6, tz1 - 0.6)]
    AMBIENT.setdefault("zones", {}).setdefault("aeroport", {})["aerogare"] = [
        round(min(c[0] for c in corners), 3), round(min(c[1] for c in corners), 3),
        round(max(c[0] for c in corners), 3), round(max(c[1] for c in corners), 3)]
    # ------------------------------------------------ dépose-minute, îlots de pelouse, abords
    ff.box(0.0, (tz1 + hd) / 2, 0.036, (L - 2.0, hd - tz1, 0.02), "apt_road")
    for k in range(int((L - 4.0) / 6.0)):
        ff.box(-hl + 3.0 + k * 6.0, tz1 + 3.2, 0.06, (3.0, 0.15, 0.003), "line")
    ff.box(0.0, tz1 + 0.8, 0.045, (tx1 - tx0 + 6.0, 1.6, 0.02), "apt_floor")      # trottoir devant les portes
    for lx in (tx0 - 10.0, tx1 + 3.0):
        f.box(lx, tz1 + 2.2, 0.0, (5.0, 2.0, 0.15), "curb_white")
        ff.box(lx, tz1 + 2.2, 0.15, (4.7, 1.7, 0.02), "lawn")
        _obstacle(b, f, lx, tz1 + 2.2, 5.0, 2.0)
    # Tour de contrôle (près de la bretelle), avions, escalier, chariots.
    tcx, tcz = -hl + 20.0, (tz1 + az0) / 2
    x_, z_ = f.at(tcx, tcz)
    b.cylinder((x_, z_, 0.0), 2.2, 1.0, "apt_concrete", 16)
    b.cylinder((x_, z_, 1.0), 1.2, 16.0, "apt_concrete", 16, top_radius=1.0)
    b.cylinder((x_, z_, 17.0), 2.4, 0.4, "apt_concrete", 16)
    b.cylinder((x_, z_, 17.4), 2.5, 2.4, "apt_glass", 12, top_radius=2.8)
    b.cylinder((x_, z_, 19.8), 3.0, 0.5, "apt_concrete", 12)
    b.cylinder((x_, z_, 20.3), 0.1, 3.0, "steel", 6)
    b.obstacle(x_, z_, 4.6, 4.6)
    # En bout de piste, prêt au départ : décalé vers l'intérieur du terrain pour que le bout des ailes ne dépasse pas
    # sur la route du fond (l'envergure est mesurée sur un avion d'essai).
    probe = airliner(MeshBuilder("Avion_Essai"), 0.0, 0.0, _plane_yaw(f, 1.0, 0.0), 24.0)
    ax_ = f.at(1.0, 0.0)[0] - f.at(0.0, 0.0)[0]
    half_span = ((probe[3] - probe[1]) if abs(ax_) > 0.5 else (probe[2] - probe[0])) / 2
    plane_z = max(rc, -hd + half_span + 0.8)
    x_, z_ = f.at(-hl + 30.0, plane_z)
    airliner(b, x_, z_, _plane_yaw(f, 1.0, 0.0), 24.0)
    px, pz = (ax0 + ax1) / 2 + 2.0, (az0 + az1) / 2 + 0.5                          # stationné sur l'aire
    pz = min(max(pz, -hd + half_span + 0.8), hd - half_span - 0.8)                 # ailes dans le terrain
    x_, z_ = f.at(px, pz)
    fp = airliner(b, x_, z_, _plane_yaw(f, -1.0, 0.0), 24.0)
    b.obstacle((fp[0] + fp[2]) / 2, (fp[1] + fp[3]) / 2, fp[2] - fp[0], fp[3] - fp[1])
    sx_, sz_ = px + 5.6, pz + 2.6                                                 # escalier mobile à la porte avant
    for k in range(10):
        f.box(sx_, sz_ + 0.8 + k * 0.3, k * 0.26, (1.1, 0.32, 0.26), "apt_stairs")
    f.box(sx_, sz_ + 2.4, 0.0, (1.6, 3.6, 0.8), "apt_yellow")
    _obstacle(b, f, sx_, sz_ + 2.3, 1.8, 3.8)
    for k in range(3):                                                            # chariots à bagages
        cxk = px - 6.0 - k * 2.4
        f.box(cxk, pz + 4.6, 0.3, (2.0, 1.2, 0.12), "apt_metal")
        for j in range(3):
            f.box(cxk - 0.6 + j * 0.6, pz + 4.6, 0.42, (0.5, 0.8, 0.45), rng.choice(("book_red", "book_blue", "book_black", "book_green")))
        _obstacle(b, f, cxk, pz + 4.6, 2.2, 1.4)
    # ------------------------------------------------ étage vitré, route surélevée, toit en porte-à-faux : à part
    up = MeshBuilder("Aeroport_Haut")
    uf = Frame(up, 0.0, 0.0, f.rot)
    for i in range(6):
        uf.box(tx0 + (tx1 - tx0) * (i + 0.5) / 6, (tz0 + tz1) / 2, H1 - 0.12, (3.0, 0.5, 0.06), "lamp")
    uf.box(0.0, (tz0 + tz1) / 2, H1, (tx1 - tx0, tz1 - tz0, 0.3), "apt_concrete")
    for zz_ in (tz0, tz1):                                                         # hall des départs : vitrage
        uf.box(0.0, zz_, H1 + 0.3, (tx1 - tx0, 0.12, H2 - H1 - 0.3), "apt_glass")
        for k in range(int((tx1 - tx0) / 2.0) + 1):
            uf.box(tx0 + k * 2.0, zz_ + 0.08, H1 + 0.3, (0.1, 0.1, H2 - H1 - 0.3), "apt_mullion")
        uf.box(0.0, zz_ + 0.08, H1 + 3.6, (tx1 - tx0, 0.1, 0.1), "apt_mullion")
    for xx in (tx0, tx1):
        uf.box(xx, (tz0 + tz1) / 2, H1, (wt, tz1 - tz0, H2 - H1), "apt_glass")
    # Route des départs surélevée : tablier, garde-corps, oriflammes ; piles de couleur.
    dz0, dz1 = tz1 + 0.4, tz1 + 5.0
    uf.box(0.0, (dz0 + dz1) / 2, H1 - 0.6, (L - 8.0, dz1 - dz0, 0.6), "apt_concrete")
    uf.box(0.0, (dz0 + dz1) / 2, H1, (L - 8.0, dz1 - dz0 - 0.4, 0.03), "apt_road")
    uf.box(0.0, dz1, H1, (L - 8.0, 0.2, 1.0), "apt_concrete")
    uf.box(0.0, dz1 + 0.02, H1 + 0.95, (L - 8.0, 0.25, 0.08), "steel")
    pillars = ("apt_red", "apt_yellow", "apt_green", "apt_teal")
    for k in range(int((L - 10.0) / 7.0) + 1):
        lx = -hl + 5.0 + k * 7.0
        x_, z_ = f.at(lx, (dz0 + dz1) / 2)
        up.cylinder((x_, z_, 0.0), 0.5, H1 - 0.6, pillars[k % 4], 14)
        b.obstacle(x_, z_, 1.1, 1.1)
        if abs(lx) < tx1 + 4.0:                                                    # oriflammes le long du garde-corps
            for j in range(3):
                fx_ = lx + j * 2.3
                x2, z2 = f.at(fx_, dz1)
                up.cylinder((x2, z2, H1 + 1.0), 0.03, 1.6, "steel", 5)
                uf.box(fx_ + 0.3, dz1, H1 + 1.9, (0.55, 0.02, 0.7), "flag_lilac" if (k + j) % 2 else "flag_white")
    # Toit plat immense en porte-à-faux (sous-face grise), colonnes fines inclinées, enseigne sur le toit.
    rx0, rx1, rzz0, rzz1 = tx0 - 4.0, tx1 + 4.0, tz0 - 2.0, dz1 + 1.2
    uf.box(0.0, (rzz0 + rzz1) / 2, Hr, (rx1 - rx0, rzz1 - rzz0, 0.25), "apt_soffit")
    uf.box(0.0, (rzz0 + rzz1) / 2, Hr + 0.25, (rx1 - rx0 - 1.0, rzz1 - rzz0 - 1.0, 0.6), "apt_roof")
    uf.box(0.0, rzz1, Hr - 0.1, (rx1 - rx0, 0.3, 0.9), "apt_roof")                  # rive de toit épaisse
    for k in range(11):                                                            # colonnes inclinées
        lx = tx0 + 1.0 + k * (tx1 - tx0 - 2.0) / 10
        p0, p1 = f.at(lx - 0.6, dz1 + 0.8), f.at(lx + 0.4, rzz1 - 0.5)
        _line3d(up, (p0[0], p0[1], H1 + 0.1), (p1[0], p1[1], Hr), 0.22, "apt_column", 10)
    lettrage.text(up, uf, -6.0, rzz1 - 0.6, Hr + 0.85, "AÉROPORT INTERNATIONAL", 0.9, "apt_sign", 0.08, 0.14)
    GATES["aeroport"].append({"obj": up.finish(coll), "name": "haut", "side": "roof"})
    b.finish(collection)


def _plane_yaw(f, dlx, dlz):
    """Cap (repère de l'avion : 0 = vers +X du jeu, positif vers +Z) pour pointer vers (dlx, dlz) du repère de rue."""
    p0, p1 = f.at(0.0, 0.0), f.at(dlx, dlz)
    return math.atan2(p1[1] - p0[1], p1[0] - p0[0])


PLACES = {"bibliotheque": bibliotheque}  # (mairie, Tour F et aéroport retirés le 1er décembre 2026)
