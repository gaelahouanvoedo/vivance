"""Commerces modélisés d'après les photos du joueur : le supermarché, le marché, la boutique de vêtements, la librairie (sans aucune
marque). Repère local de la parcelle, décrit dans un repère tourné vers la rue (voir loisirs.py). Les magasins
s'ouvrent : on y entre (rayons, caisses, portants) ; leur toit est un morceau à part, masqué en vue coupée."""
import math

import bpy

from .arbres import add_palm, bush_at, tropical_at
from mathutils import Matrix, Vector

from .common import _CUBE, EMISSIVE, MINERAL, PALETTE, MeshBuilder, poster, rng_for, to_blender
from .lieux import PlaceBuilder
from .loisirs import (AMBIENT, FIXTURES, GATES, LEVELS, dining_set, _draw_stair, _fixture_rect, _frame, _obstacle, _stair_cells, _swing_toward,
                      _use_rotation, fixture_mesh)
from .vehicules import Frame
from . import bouteilles, lettrage

PALETTE.update({
    "hall_steel": "#6E7378", "hall_stone": "#DDD5C4", "hall_wood": "#C69561", "hall_wood_light": "#D9B98E",
    "hall_zinc": "#9AA1A8", "eco_green_roof": "#6E9A4A", "eco_solar": "#1F3550",
    # supermarché
    "orange_wall": "#D9692E", "orange_dark": "#A8491C", "sign_blue": "#2F6FC0", "sign_white": "#F7F7F2",
    "asphalt_lot": "#7E7E80", "parking_line": "#F2F2EE", "curb_red": "#D24A3C", "curb_white": "#F4F1EA",
    "kiosk_blue": "#2F7FD0", "flag_blue": "#8FC2E6", "lamp_pole": "#4A4F55", "shelf_white": "#E8E8E4",
    "prod_a": "#E2574C", "prod_b": "#F2C14E", "prod_c": "#4DA86A", "prod_d": "#3F7FC0", "prod_e": "#E98AB0",
    "prod_f": "#F08A3C", "fridge_glow": "#D8F0FF", "counter_grey": "#5E6268", "cart_metal": "#B9BEC2",
    "floor_shop": "#E6E2DA", "super_floor": "#EFE2CF", "super_joint": "#DCCDB8", "super_green": "#3E8A4A",
    "bread": "#D9A05B", "bread_dark": "#B07A3E", "fruit_purple": "#7A3FB0", "fruit_brown": "#8A5A3A", "fence_black": "#1E1E22", "poster_a": "#2E7D5A", "poster_b": "#C93B3B", "poster_c": "#EFE6D2",
    # marché
    "tin_old": "#A9A08E", "tin_rust": "#8C6A4E", "stall_wood": "#8A6A4A", "market_ground": "#D8CBB5",
    "fabric_a": "#F2C230", "fabric_b": "#7A3FB0", "fabric_c": "#E86A2C", "fabric_d": "#2E9A5A", "fabric_e": "#D8356A",
    "fabric_f": "#3A7FC8", "mannequin": "#E9DCC8", "umbrella_a": "#F2D24A", "umbrella_b": "#3FA7B5", "sack": "#EFEAE0",
    # boutique de vêtements
    "shop_black": "#1C1C1F", "led_warm": "#FFB060", "sign_glow": "#FFFFFF", "suit_navy": "#26324A",
    "shirt_light": "#C9D7E6", "rack_metal": "#B5B9BE", "shoe_a": "#6E4A32", "shoe_b": "#2C2C30", "stone_step": "#5A5A5E",
    "wall_shop": "#F4F2EE", "fitting_curtain": "#B8A07A", "boutique_wall": "#F3E6D6", "boutique_floor": "#EBDCC8",
    "boutique_joint": "#D9C7B0", "boutique_rug": "#DCCBB4", "boutique_wood": "#A9744A", "boutique_wood_dark": "#6E4A30",
    # bar à cocktails « Le Corail »
    "bar_render": "#EFE3C8", "bar_pavement": "#C9C2B4", "bar_joint": "#B3AC9E", "bar_floor": "#6E5444", "bar_floor_joint": "#5C4538",
    "bar_glass": "#3E4C55", "bar_frame": "#2E3236", "bar_awning": "#8C7E6E", "bar_awning_dark": "#6E6254", "bar_sign": "#2C2F33",
    "bar_sign_edge": "#D9D4C8", "bar_counter": "#2E2622", "bar_top": "#B98552", "bar_led": "#FFB060", "bar_mirror": "#9FB3BC",
    "bar_glass_rail": "#BFD9E4", "bar_wood": "#B98B5A", "bar_canvas": "#3A3633", "bar_wall_dark": "#3A2A26",
    "bar_panel": "#2C201C", "bar_neon": "#FF6E5A", "bar_backlight": "#FFC98A", "bar_amber": "#C98A3A", "bar_coral": "#E0634E",
    "bar_rug": "#5E4A44", "bar_armchair": "#EFE6DA", "bar_velvet": "#7A3A52", "bar_neon_purple": "#B36BFF",
    "mural_night": "#1A1830", "neon_cyan": "#3FE0E8", "neon_blue": "#4F8BFF", "neon_pink": "#FF5FB0", "neon_coral": "#FF7A5A",
    "neon_yellow": "#FFE15A", "fridge_inside": "#DDEFF7", "fridge_glass": "#BFDCE8",
    # meubles et déco
    "deco_grey": "#3E4249", "deco_white": "#F4F3EF", "deco_red": "#D2232A", "deco_glass": "#33424C", "deco_roof": "#9A9890",
    "deco_paving": "#D9D6CF", "deco_paving_joint": "#BDB9B0", "deco_floor": "#ECE8E1", "deco_floor_joint": "#D6D1C8",
    # marché (étals à stores rayés)
    "awn_blue": "#3F7FD0", "awn_purple": "#8E5BC8", "awn_yellow": "#F2C230", "awn_red": "#E0534C", "awn_green": "#4DAA5A",
    "awn_teal": "#3FB5B0", "stall_wood_light": "#C99A68", "market_paving": "#E6CDB2", "market_joint": "#D2B898",
    "meat_red": "#B8433C", "meat_pink": "#D98A84", "ice_white": "#E8F2F6", "fish_silver": "#9FB0BC", "cheese": "#F2D27A",
    "cheese_dark": "#E0B54E", "honey": "#D9952E", "pottery": "#B86E4A", "pottery_light": "#D9A07A", "stone_light": "#CFC9BE",
    # librairie
    "lib_blue": "#1F4FA8", "lib_yellow": "#F2C230", "lib_glass": "#9FBFD0", "lib_poster": "#F4EFE6", "lib_wall": "#F1E9DC",
    "lib_upper": "#E8DCC4", "lib_floor": "#C79A6A", "lib_floor_joint": "#A87D52", "lib_wood": "#B98552", "lib_tile": "#E4CBB8",
    "lib_tile_joint": "#CDB29E", "book_red": "#C8453C", "book_blue": "#3F6FB5", "book_green": "#4E8F56", "book_yellow": "#E8B83A",
    "book_cream": "#EFE4CC", "book_navy": "#2A3A5E", "book_orange": "#E07B39", "book_teal": "#3B9A9A", "book_purple": "#7A4E9A",
    "book_black": "#2A2A2E", "screen_blue": "#4FA3E0", "mirror": "#CFE3EC",
})
MINERAL.update({"hall_stone": "MUR_pierre", "hall_wood": "MEUBLE_bois", "hall_wood_light": "MEUBLE_bois",
                "hall_zinc": "TOIT_tole", "hall_steel": "MEUBLE_metal", "eco_green_roof": "SOL_gazon"})
EMISSIVE.update({"fridge_glow", "led_warm", "sign_glow", "bar_led", "bar_neon", "bar_backlight", "bar_neon_purple",
                 "neon_cyan", "neon_blue", "neon_pink", "neon_coral", "neon_yellow", "fridge_inside"})


def _roof_part(lot_id, name, build):
    """Toit d'un magasin exporté à part (masqué en vue coupée pour voir dedans) : build(MeshBuilder) le dessine."""
    coll = bpy.data.collections.get("Lieu_" + lot_id + "_morceaux")
    if coll is None:
        coll = bpy.data.collections.new("Lieu_" + lot_id + "_morceaux")
        bpy.context.scene.collection.children.link(coll)
    m = MeshBuilder(name)
    build(m)
    GATES.setdefault(lot_id, []).append({"obj": m.finish(coll), "name": "toit", "side": "roof"})


PALETTE.update({
    "pk_red": "#D63A32", "pk_yellow": "#F2C230", "pk_green": "#3E9A4E", "pk_blue": "#2F6FC0", "pk_orange": "#F08A24",
    "pk_white": "#F4F2EC", "pk_purple": "#7A3FB0", "pk_brown": "#7A4E2E", "pk_pink": "#E87BB0", "pk_teal": "#2EA3A0",
    "pk_silver": "#C9CED3", "pk_water": "#BFE3F2", "pk_oil": "#E8C24A", "pk_rice": "#EFE6D0", "pk_cream": "#F3E6C8",
})
_PK = ("pk_red", "pk_yellow", "pk_green", "pk_blue", "pk_orange", "pk_purple", "pk_pink", "pk_teal")


def _item(f, kind, x, lz, y, face, rng):
    """Un produit posé en (x le long de l'étagère, lz), face tournée vers l'allée (face = ±1 en lz) ; renvoie sa largeur.
    Formes reconnaissables : conserve, bouteille, pack d'eau, bidon, boîte de céréales, paquet de chips, bocal, rouleaux
    de papier toilette, tube de dentifrice, pot de yaourt, brique de lait, fromage, barquette, canette."""
    b = f.b
    c = rng.choice(_PK)
    fz = lz + face * 0.0
    at = f.at
    if kind == "can":                                                             # conserve : étiquette, couvercle
        X, Z = at(x, fz)
        b.cylinder((X, Z, y), 0.04, 0.11, c, 10)
        b.cylinder((X, Z, y + 0.03), 0.041, 0.05, "pk_white", 10)
        b.cylinder((X, Z, y + 0.11), 0.038, 0.006, "pk_silver", 10)
        return 0.09
    if kind == "soda":                                                            # canette
        X, Z = at(x, fz)
        b.cylinder((X, Z, y), 0.033, 0.12, c, 10)
        b.cylinder((X, Z, y + 0.12), 0.028, 0.01, "pk_silver", 10)
        return 0.075
    if kind in ("bottle", "water", "oil", "shampoo"):                             # bouteilles en plastique
        X, Z = at(x, fz)
        r, h, col, cap = {"bottle": (0.042, 0.26, c, "pk_red"), "water": (0.046, 0.3, "pk_water", "pk_blue"),
                          "oil": (0.045, 0.27, "pk_oil", "pk_green"), "shampoo": (0.035, 0.2, c, "pk_white")}[kind]
        b.cylinder((X, Z, y), r, h * 0.72, col, 10)
        b.cylinder((X, Z, y + h * 0.72), r, h * 0.18, col, 10, top_radius=r * 0.4)
        b.cylinder((X, Z, y + h * 0.9), r * 0.42, h * 0.1, cap, 8)
        b.cylinder((X, Z, y + h * 0.3), r + 0.002, h * 0.22, "pk_white" if kind != "water" else "pk_blue", 10)
        return r * 2 + 0.02
    if kind == "pack":                                                            # pack de six bouteilles d'eau
        for i_ in range(3):
            for j_ in range(2):
                X, Z = at(x + i_ * 0.09, fz - face * j_ * 0.09)
                b.cylinder((X, Z, y), 0.043, 0.24, "pk_water", 8)
                b.cylinder((X, Z, y + 0.24), 0.018, 0.04, "pk_blue", 6)
        f.box(x + 0.09, fz - face * 0.045, y + 0.08, (0.28, 0.2, 0.08), "pk_blue")
        return 0.3
    if kind in ("box", "biscuit", "toothpaste", "freezer"):                       # boîtes : façade et bandeau
        w, d, h = {"box": (0.18, 0.07, 0.27), "biscuit": (0.2, 0.05, 0.1), "toothpaste": (0.16, 0.04, 0.05),
                   "freezer": (0.2, 0.15, 0.06)}[kind]
        f.box(x + w / 2, fz, y, (w, d, h), c)
        f.box(x + w / 2, fz + face * (d / 2 + 0.002), y + h * 0.35, (w * 0.7, 0.004, h * 0.4), "pk_white")
        f.box(x + w / 2, fz + face * (d / 2 + 0.003), y + h * 0.8, (w, 0.004, h * 0.12), rng.choice(_PK))
        return w + 0.02
    if kind in ("chips", "rice"):                                                 # sachets (pliure en haut)
        w, h, col = (0.16, 0.24, c) if kind == "chips" else (0.2, 0.3, "pk_rice")
        f.box(x + w / 2, fz, y, (w, 0.08, h), col)
        f.box(x + w / 2, fz, y + h, (w, 0.03, 0.03), col)
        f.box(x + w / 2, fz + face * 0.042, y + h * 0.4, (w * 0.6, 0.004, h * 0.35), "pk_white" if kind == "chips" else c)
        return w + 0.02
    if kind == "jar":                                                             # bocal, couvercle rouge
        X, Z = at(x, fz)
        b.cylinder((X, Z, y), 0.04, 0.1, rng.choice(("pk_orange", "pk_red", "pk_brown", "pk_yellow")), 10)
        b.cylinder((X, Z, y + 0.1), 0.042, 0.025, "pk_red", 10)
        return 0.09
    if kind == "detergent":                                                       # bidon de lessive à poignée
        f.box(x + 0.08, fz, y, (0.15, 0.1, 0.24), c)
        f.box(x + 0.12, fz, y + 0.2, (0.05, 0.1, 0.08), c)
        X, Z = at(x + 0.04, fz)
        b.cylinder((X, Z, y + 0.24), 0.02, 0.04, "pk_white", 8)
        f.box(x + 0.08, fz + face * 0.052, y + 0.06, (0.11, 0.004, 0.1), "pk_white")
        return 0.17
    if kind == "paper":                                                           # papier toilette : six rouleaux emballés
        for i_ in range(3):
            for j_ in range(2):
                X, Z = at(x + 0.05 + i_ * 0.1, fz - face * j_ * 0.1)
                b.cylinder((X, Z, y), 0.05, 0.11, "pk_white", 10)
        f.box(x + 0.15, fz + face * 0.002, y + 0.11, (0.3, 0.2, 0.01), "pk_blue")
        return 0.32
    if kind == "yogurt":                                                          # pots de yaourt
        for i_ in range(2):
            X, Z = at(x + i_ * 0.07, fz)
            b.cylinder((X, Z, y), 0.03, 0.08, "pk_white", 8, top_radius=0.035)
            b.cylinder((X, Z, y + 0.08), 0.036, 0.004, c, 8)
        return 0.15
    if kind == "milk":                                                            # brique de lait
        f.box(x + 0.04, fz, y, (0.07, 0.07, 0.2), "pk_white")
        f.box(x + 0.04, fz, y + 0.2, (0.07, 0.02, 0.03), "pk_white")
        f.box(x + 0.04, fz + face * 0.037, y + 0.06, (0.06, 0.003, 0.07), "pk_blue")
        return 0.09
    if kind == "cheese":                                                          # fromage, barquette de viande
        X, Z = at(x + 0.08, fz)
        b.cylinder((X, Z, y), 0.08, 0.05, "pk_yellow" if rng.random() < 0.5 else "pk_cream", 12)
        return 0.18
    if kind == "meat":
        f.box(x + 0.11, fz, y, (0.2, 0.14, 0.03), "pk_white")
        X, Z = at(x + 0.11, fz)
        b.blob((X, Z, y + 0.04), 0.06, rng.choice(("meat_pink", "pk_red")), (1.5, 1.0, 0.35))
        return 0.22
    if kind == "candy":                                                           # barres et bonbons (caisses)
        f.box(x + 0.04, fz, y, (0.07, 0.03, 0.12), c)
        return 0.08
    f.box(x + 0.1, fz, y, (0.18, 0.2, 0.25), c)
    return 0.2


RAYONS = {                                                                        # produits de chaque rayon (mélange)
    "epicerie": ("can", "can", "rice", "oil", "jar", "box"),
    "snacks": ("chips", "chips", "biscuit", "soda", "bottle", "box"),
    "hygiene": ("shampoo", "shampoo", "toothpaste", "paper", "box"),
    "boissons": ("pack", "bottle", "bottle", "soda", "water"),
    "menagers": ("detergent", "detergent", "paper", "bottle", "box"),
    "frais": ("yogurt", "milk", "cheese", "meat"),
    "surgeles": ("freezer",),
    "caisse": ("candy",),
}


def _products(f, lx0, lx1, lz, y, rng, depth=0.35, kind="epicerie", face=1):
    """Rangée de vrais produits du rayon (RAYONS) sur une étagère, faces tournées vers l'allée, et une seconde rangée
    derrière (l'étagère paraît pleine)."""
    kinds = RAYONS.get(kind, RAYONS["epicerie"])
    x = lx0 + 0.02
    run = rng.choice(kinds)
    left = rng.randint(3, 6)
    while x < lx1 - 0.12:
        if left == 0:                                                             # même produit par lots, comme en rayon
            run, left = rng.choice(kinds), rng.randint(3, 6)
        w = _item(f, run, x, lz, y, face, rng)
        if depth > 0.25 and run not in ("pack", "paper", "freezer"):
            _item(f, run, x, lz - face * min(depth * 0.5, 0.15), y, face, rng)
        x += w
        left -= 1


def _gondola(b, f, lx0, lx1, lz, rng, obstacle=True, kind="epicerie"):
    """Gondole de supermarché à deux faces : socle, montant central, quatre étagères de vrais produits par face."""
    lc, length = (lx0 + lx1) / 2, lx1 - lx0
    f.rbox(lc, lz, 0.0, (length, 1.0, 0.15), "shelf_white", 0.02)                  # socle
    f.rbox(lc, lz, 0.15, (length - 0.1, 0.06, 1.75), "shelf_white", 0.01)          # dos perforé
    for ex in (lx0 + 0.03, lx1 - 0.03):                                            # montants d'extrémité
        f.rbox(ex, lz, 0.0, (0.06, 1.0, 1.95), "rack_metal", 0.012)
    f.rbox(lc, lz, 1.9, (length, 0.12, 0.05), "rack_metal", 0.01)                  # chapeau
    for k in range(4):
        y = 0.15 + k * 0.42
        f.rbox(lc, lz, y, (length - 0.1, 0.95, 0.025), "shelf_white", 0.008)
        for side in (-1, 1):
            f.box(lc, lz + side * 0.48, y - 0.035, (length - 0.12, 0.012, 0.045), "pk_white")  # bandeau de prix
            for t in range(int((length - 0.2) / 0.45)):
                f.box(lx0 + 0.25 + t * 0.45, lz + side * 0.487, y - 0.03, (0.09, 0.004, 0.035), "pk_yellow")
            _products(f, lx0 + 0.05, lx1 - 0.05, lz + side * 0.24, y + 0.025, rng, 0.4, kind, side)
    if obstacle:                       # (maillage à part d'un élément fixe : l'emprise est posée par l'appelant)
        _obstacle(b, f, lc, lz, length + 0.1, 1.1)


def shopping_cart(b, f, lu, lv, rot=0.0, color="cart_metal", handle="kiosk_blue"):
    """Chariot de supermarché (repère f, tourné de rot) : panier évasé en grillage (barreaux), poignée de couleur,
    châssis bas et quatre roulettes."""
    cf = Frame(b, *f.at(lu, lv), f.rot + rot)
    y0, y1 = 0.42, 0.95                                                          # bas et haut du panier
    for (lz0, lz1, w0, w1) in ((-0.42, 0.42, 0.44, 0.52),):
        for k in range(7):                                                       # barreaux des flancs
            t = k / 6
            lz = lz0 + (lz1 - lz0) * t
            for sx in (-1, 1):
                cf.box(sx * (w0 + (w1 - w0) * t) / 2, lz, y0, (0.012, 0.012, y1 - y0), color)
        for k in range(5):                                                       # barreaux de l'avant et du fond
            u = -w0 / 2 + k * w0 / 4
            cf.box(u, lz0, y0, (0.012, 0.012, y1 - y0 - 0.05), color)
            cf.box(u * w1 / w0, lz1, y0, (0.012, 0.012, y1 - y0), color)
        for y in (y0, (y0 + y1) / 2, y1):                                        # ceintures
            for sx in (-1, 1):
                cf.box(sx * (w0 + w1) / 4, 0.0, y, (0.015, lz1 - lz0, 0.015), color)
            cf.box(0.0, lz0, y, (w0, 0.015, 0.015), color)
            cf.box(0.0, lz1, y, (w1, 0.015, 0.015), color)
        cf.box(0.0, 0.0, y0, (w0, lz1 - lz0, 0.015), color)                      # fond du panier
    cf.box(0.0, 0.58, 1.0, (0.55, 0.05, 0.05), handle)                           # poignée
    for sx in (-1, 1):
        cf.box(sx * 0.25, 0.5, 0.92, (0.02, 0.18, 0.02), color)
        cf.box(sx * 0.2, 0.0, 0.12, (0.025, 0.95, 0.025), color)                  # châssis
        cf.box(sx * 0.2, 0.4, 0.12, (0.025, 0.025, 0.32), color)
        cf.box(sx * 0.2, -0.38, 0.12, (0.025, 0.025, 0.32), color)
    cf.box(0.0, 0.0, 0.18, (0.38, 0.6, 0.012), color)                            # plateau du bas
    for sx in (-1, 1):                                                           # roulettes
        for lz in (-0.4, 0.42):
            x, z = cf.at(sx * 0.2, lz)
            b.cylinder((x, z, 0.0), 0.05, 0.06, "fence_black", 10)
            b.cylinder((x, z, 0.06), 0.012, 0.06, color, 6)


def supermarche(collection, lot, city):
    """Supermarché : grand bâtiment orange à pilastres sombres, grandes lettres bleues et affiches ; entrée vitrée sous
    auvent ; intérieur (d'après l'image du joueur) : vitrines réfrigérées du fond par rayon (produits laitiers,
    boucherie, traiteur, poissonnerie, surgelés), gondoles sous panneaux suspendus (épicerie, snacks, hygiène, boissons,
    produits ménagers), bacs de surgelés, coin boulangerie, cagettes de fruits et légumes, quatre caisses numérotées,
    réfrigérateur à boissons, chariots ; abri à chariots sur le parking. Devant : parking (marquage,
    lampadaires doubles), oriflammes, guérite « Bienvenue » avec flèche, îlot planté à bordure rouge et blanche,
    palmiers, mur orange à grilles noires."""
    from . import kenney
    b = PlaceBuilder("Supermarche")
    rng = rng_for(81)
    FIXTURES["supermarche"] = []
    GATES["supermarche"] = []
    AMBIENT.setdefault("spots", {})["supermarche"] = {}
    coll = bpy.data.collections.get("Lieu_supermarche_morceaux") or bpy.data.collections.new("Lieu_supermarche_morceaux")
    if coll.name not in bpy.context.scene.collection.children:
        bpy.context.scene.collection.children.link(coll)
    f, ff, L, Dp = _frame(b, lot, city)
    hl, hd = L / 2 - 0.3, Dp / 2 - 0.3
    bw, bd, H = L - 3.0, Dp * 0.5, 6.0
    bz0, bz1 = -hd + 0.3, -hd + 0.3 + bd
    # Parking (asphalte, places marquées), îlot planté, guérite, oriflammes, lampadaires.
    ff.box(0.0, (bz1 + hd) / 2 + 0.2, 0.03, (L - 0.4, hd - bz1 + 0.4, 0.02), "asphalt_lot")
    for k in range(int((L - 3) / 2.5)):
        x = -hl + 1.5 + k * 2.5
        ff.box(x, bz1 + 3.0, 0.051, (0.08, 4.5, 0.003), "parking_line")
    ix0, ix1, iz = -hl + 1.0, -1.0, hd - 2.0
    f.box((ix0 + ix1) / 2, iz, 0.0, (ix1 - ix0, 1.6, 0.18), "lawn")
    for k in range(int((ix1 - ix0) / 0.6)):
        f.box(ix0 + 0.3 + k * 0.6, iz + 0.82, 0.0, (0.58, 0.14, 0.2), "curb_red" if k % 2 else "curb_white")
        f.box(ix0 + 0.3 + k * 0.6, iz - 0.82, 0.0, (0.58, 0.14, 0.2), "curb_white" if k % 2 else "curb_red")
    for k in range(9):
        x, z = f.at(ix0 + 0.5 + k * (ix1 - ix0 - 1.0) / 8, iz + rng.uniform(-0.4, 0.4))
        bush_at(b, x, z, 0.18, 0.38, rng, squash=1.1)
    _obstacle(b, f, (ix0 + ix1) / 2, iz, ix1 - ix0, 1.8)
    kx, kz = 1.6, iz - 0.6                                                      # guérite « Bienvenue »
    f.box(kx, kz, 0.0, (2.0, 1.4, 2.4), "sign_white")
    f.box(kx, kz + 0.71, 0.3, (2.0, 0.02, 0.9), "kiosk_blue")
    lettrage.text(b, f, kx - 0.25, kz + 0.72, 0.62, "ENTRÉE", 0.2, "sign_white", 0.02)        # « Entrée » et flèche
    lettrage.stroke(b, f, kx + 0.45, 0.72, kx + 0.85, 0.72, kz + 0.72, 0.05, 0.02, "sign_white")
    lettrage.stroke(b, f, kx + 0.7, 0.82, kx + 0.85, 0.72, kz + 0.72, 0.05, 0.02, "sign_white")
    lettrage.stroke(b, f, kx + 0.7, 0.62, kx + 0.85, 0.72, kz + 0.72, 0.05, 0.02, "sign_white")
    f.box(kx, kz, 2.4, (2.6, 1.8, 0.12), "fence_black")
    f.box(kx, kz + 0.55, 2.55, (2.4, 0.15, 0.55), "sign_white")
    lettrage.text(b, f, kx, kz + 0.63, 2.68, "BIENVENUE", 0.26, "sign_blue", 0.02)
    _obstacle(b, f, kx, kz, 2.2, 1.6)
    for lx in (-hl + 1.0, hl - 1.0):                                             # oriflammes
        x, z = f.at(lx, hd - 1.0)
        b.cylinder((x, z, 0.0), 0.04, 6.0, "sign_white", 6)
        f.box(lx + 0.35, hd - 1.0, 2.6, (0.6, 0.03, 3.2), "flag_blue")
        f.box(lx + 0.35, hd - 0.98, 4.6, (0.4, 0.02, 0.4), "sign_white")
    for lx, double in ((-hl + 3.0, False), (0.0, True), (hl - 3.0, False)):    # lampadaires
        x, z = f.at(lx, hd - 3.5)
        b.cylinder((x, z, 0.0), 0.08, 7.0, "lamp_pole", 8)
        for s in ((-1, 1) if double else (1,)):
            p0, p1 = f.at(lx, hd - 3.5), f.at(lx + s * 1.2, hd - 3.5)
            b.segment_box(p0, p1, 0.06, 0.06, "lamp_pole", 7.0)
            xx, zz = f.at(lx + s * 1.25, hd - 3.5)
            b.box((xx, zz, 6.85), (0.5, 0.25, 0.12), "lamp_pole", f.rot)
            b.blob((xx, zz, 6.82), 0.12, "lamp", (1.6, 1.0, 0.3))
        b.obstacle(x, z, 0.4, 0.4)
    for lx in (-hl + 0.8, hl - 0.8):
        x, z = f.at(lx, bz1 + 1.0)
        add_palm(b, x, z, 0.9, rng)
        b.obstacle(x, z, 0.8, 0.8)
    # Clôture : murets orange et grilles noires sur la rue, entrée et sortie ouvertes.
    gate_half = 4.0                                                               # portail : 8 m d'ouverture
    for a0, a1 in ((-hl, -gate_half), (gate_half, hl)):
        f.box((a0 + a1) / 2, hd, 0.0, (a1 - a0, 0.3, 1.0), "orange_wall")
        for k in range(int((a1 - a0) / 0.15)):
            f.box(a0 + 0.07 + k * 0.15, hd, 1.0, (0.03, 0.03, 1.4), "fence_black")
        f.box((a0 + a1) / 2, hd, 2.35, (a1 - a0, 0.06, 0.06), "fence_black")
        _obstacle(b, f, (a0 + a1) / 2, hd, a1 - a0, 0.5)
    for s in (-1, 1):
        f.box(s * hl, (bz1 + hd) / 2, 0.0, (0.3, hd - bz1, 2.4), "orange_wall")
        _obstacle(b, f, s * hl, (bz1 + hd) / 2, 0.5, hd - bz1)
    # Bâtiment : murs orange (pilastres sombres), façade avec entrée vitrée, auvent, lettres et affiches.
    x0, x1 = -bw / 2, bw / 2
    t = 0.3
    # Murs : un soubassement toujours là ; le reste (et ce qui y est accroché : lettres, affiches, auvent) en morceaux
    # « wall » qui suivent le bouton des murs (hauts ; vue coupée : ceux tournés vers la caméra s'effacent ; bas).
    BASE = 0.35
    walls = {}
    for key, (dlx, dlz) in (("fond", (0.0, -1.0)), ("gauche", (-1.0, 0.0)), ("droite", (1.0, 0.0)), ("facade", (0.0, 1.0))):
        mb = MeshBuilder("Super_Mur_" + key)
        p0_, p1_ = f.at(0.0, 0.0), f.at(dlx, dlz)
        walls[key] = (mb, Frame(mb, 0.0, 0.0, f.rot), (round(p1_[0] - p0_[0], 3), round(p1_[1] - p0_[1], 3)))
    wf = {k_: v[1] for k_, v in walls.items()}
    wm = {k_: v[0] for k_, v in walls.items()}

    def wall(key, cx, cz, w, d, h0=0.0, h1=H, color="orange_wall"):
        if h0 < BASE:
            f.box(cx, cz, h0, (w, d, min(h1, BASE) - h0), color)
        if h1 > BASE:
            wf[key].box(cx, cz, max(h0, BASE), (w, d, h1 - max(h0, BASE)), color)
    wall("fond", 0.0, bz0, bw, t)
    wall("gauche", x0, (bz0 + bz1) / 2, t, bd)
    wall("droite", x1, (bz0 + bz1) / 2, t, bd)
    door0, door1 = 2.0, 6.0
    for u0, u1 in ((x0, door0), (door1, x1)):
        wall("facade", (u0 + u1) / 2, bz1, u1 - u0, t)
        _obstacle(b, f, (u0 + u1) / 2, bz1, u1 - u0, 0.5)
    wall("facade", (door0 + door1) / 2, bz1, door1 - door0, t, 3.0, H)
    _obstacle(b, f, 0.0, bz0, bw, 0.5)
    for xx in (x0, x1):
        _obstacle(b, f, xx, (bz0 + bz1) / 2, 0.5, bd)
    fw, fm_ = wf["facade"], wm["facade"]
    for k in range(int(bw / 3.0) + 1):                                          # pilastres sombres
        fw.box(x0 + k * bw / int(bw / 3.0), bz1 + 0.16, BASE, (0.25, 0.08, H - BASE), "orange_dark")
    for k in range(5):                                                            # vitrage de l'entrée
        fw.box(door0 + 0.4 + k * (door1 - door0 - 0.8) / 4, bz1, BASE, (0.06, 0.12, 3.0 - BASE), "fence_black")
    fw.box((door0 + door1) / 2, bz1 + 1.0, 3.0, (door1 - door0 + 1.0, 2.0, 0.15), "sign_white")   # auvent
    lettrage.text(fm_, fw, x1 - 8.0, bz1 + 0.15, H - 2.2, "SUPERMARCHÉ", 1.1, "sign_blue", 0.12, 0.17)   # grandes lettres
    x, z = f.at(x1 - 1.6, bz1 + 0.2)
    fm_.cylinder((x, z, H - 1.95), 0.75, 0.04, "sign_white", 24)
    # Affiches publicitaires (images rendues avec nos personnages : tools/blender/build_posters.py), sur la façade.
    poster_ids = ("ouvert", "promos", "region", "livraison")
    posters = []
    for k, pid in enumerate(poster_ids):
        px = x0 + 1.6 + k * 2.4
        fw.box(px, bz1 + 0.17, 1.15, (2.0, 0.03, 2.5), "fence_black")              # cadre
        posters.append(poster(coll, f, px, bz1 + 0.2, 1.2, 1.9, 2.4, "supermarche_" + pid))
    # Abri à chariots sur le parking.
    sx_, sz_ = 4.5, (bz1 + hd) / 2 + 1.0
    f.box(sx_, sz_, 2.2, (2.8, 1.8, 0.1), "fence_black")
    for s1 in (-1.3, 1.3):
        for s2 in (-0.8, 0.8):
            f.box(sx_ + s1, sz_ + s2, 0.0, (0.06, 0.06, 2.2), "rack_metal")
    f.box(sx_, sz_ + 0.92, 0.2, (2.6, 0.04, 0.6), "kiosk_blue")
    lettrage.text(b, f, sx_ + 0.15, sz_ + 0.95, 0.3, "CHARIOTS", 0.25, "sign_white", 0.02)
    for k in range(5):                                                           # chariots emboîtés
        shopping_cart(b, f, sx_ - 1.0 + k * 0.5, sz_ - 0.1, math.pi / 2)
    _obstacle(b, f, sx_, sz_, 2.9, 1.9)
    # ------------------------------------------------ intérieur (d'après l'image du joueur)
    ff.box(0.0, (bz0 + bz1) / 2, 0.035, (bw - 0.6, bd - 0.6, 0.02), "super_floor")
    for k in range(1, int(bw / 0.8)):
        ff.box(x0 + k * 0.8, (bz0 + bz1) / 2, 0.056, (0.01, bd - 0.6, 0.002), "super_joint")
    for k in range(1, int(bd / 0.8)):
        ff.box(0.0, bz0 + k * 0.8, 0.056, (bw - 0.6, 0.01, 0.002), "super_joint")
    wall_b = bz0 + t / 2 + 0.02
    wall_l, wall_r = x0 + t / 2 + 0.02, x1 - t / 2 - 0.02

    def hang_sign(lx, lz, text, color="sign_blue", y=3.1, width=None, icon=None):
        """Panneau suspendu (rayon) : fond de couleur, texte blanc, deux suspentes."""
        lines = text.split("|")
        w = width or max(2.2, max(len(s_) for s_ in lines) * 0.2 + 0.6)
        h = 0.32 + 0.26 * len(lines)
        f.box(lx, lz, y, (w, 0.06, h), color)
        for j, s_ in enumerate(lines):
            lettrage.text(b, f, lx + (0.15 if icon else 0.0), lz + 0.04, y + h - 0.32 - j * 0.26, s_, 0.18, "sign_white", 0.02)
        for s_ in (-1, 1):
            x_, z_ = f.at(lx + s_ * (w / 2 - 0.15), lz)
            b.cylinder((x_, z_, y + h), 0.01, H - 0.3 - y - h, "rack_metal", 4)

    def gondola(name, gx0, gx1, gz, sign, kind):
        """Gondole à deux faces (élément fixe : Faire ses courses), panneau suspendu du rayon."""
        m, fm = fixture_mesh("Supermarche_Rayon_" + name, f)
        _gondola(m, fm, gx0, gx1, gz, rng, obstacle=False, kind=kind)
        _obstacle(b, f, (gx0 + gx1) / 2, gz, gx1 - gx0 + 0.1, 1.1)
        FIXTURES["supermarche"].append({"id": "grocery_shelf", "rotation": _use_rotation(f, 0.0, 1.0), "mesh": m,
                                        **_fixture_rect(f, gx0, gz - 0.55, gx1, gz + 0.55)})
        hang_sign((gx0 + gx1) / 2, gz + 0.1, sign)
    # Vitrines réfrigérées du fond, par rayon, avec leur panneau bleu.
    sections = ("PRODUITS|LAITIERS", "BOUCHERIE|CHARCUTERIE", "TRAITEUR|PLATS PRÊTS", "POISSONNERIE", "SURGELÉS")
    fx0, fx1 = wall_l + 0.4, wall_r - 2.2
    sw = (fx1 - fx0) / len(sections)
    m, fm = fixture_mesh("Supermarche_Vitrines", f)
    for k, sec in enumerate(sections):
        cx = fx0 + (k + 0.5) * sw
        fm.rbox(cx, wall_b + 0.45, 0.0, (sw - 0.05, 0.9, 2.1), "shelf_white", 0.02)
        fm.box(cx, wall_b + 0.12, 0.25, (sw - 0.25, 0.02, 1.6), "fridge_glow")    # fond éclairé
        for r_ in range(4):
            fm.box(cx, wall_b + 0.5, 0.27 + r_ * 0.4, (sw - 0.25, 0.7, 0.02), "rack_metal")
            _products(fm, cx - sw / 2 + 0.2, cx + sw / 2 - 0.2, wall_b + 0.62, 0.3 + r_ * 0.4, rng, 0.3,
                      "surgeles" if k == 4 else "frais", 1)
        doors = 3
        dw = (sw - 0.15) / doors
        for d_ in range(doors):                                                     # portes vitrées
            dx_ = cx - (sw - 0.15) / 2 + (d_ + 0.5) * dw
            for (ox, oy, w_, h_) in ((-dw / 2 + 0.02, 1.05, 0.04, 1.9), (dw / 2 - 0.02, 1.05, 0.04, 1.9),
                                     (0.0, 0.12, dw, 0.04), (0.0, 1.98, dw, 0.04)):
                fm.box(dx_ + ox, wall_b + 0.92, oy - h_ / 2 if h_ > 0.1 else oy, (w_, 0.04, h_), "rack_metal")
            fm.box(dx_, wall_b + 0.92, 0.14, (dw - 0.06, 0.01, 1.82), "glass_clear")
            fm.rbox(dx_ + dw / 2 - 0.08, wall_b + 0.96, 0.7, (0.025, 0.03, 0.6), "rack_metal", 0.01)
        fm.rbox(cx, wall_b + 0.55, 2.1, (sw - 0.05, 0.8, 0.12), "shelf_white", 0.02)  # auvent
        fm.box(cx, wall_b + 0.95, 2.05, (sw - 0.15, 0.02, 0.03), "led_warm")
        fm.box(cx, wall_b + 0.95, 0.0, (sw - 0.05, 0.04, 0.25), "sign_blue")
        f.box(cx, wall_b + 0.05, 2.3, (sw - 0.15, 0.06, 0.8), "sign_blue")       # panneau du rayon (au mur)
        for j, s_ in enumerate(sec.split("|")):
            lettrage.text(b, f, cx + 0.2, wall_b + 0.09, 2.75 - j * 0.28 if "|" in sec else 2.55, s_, 0.2, "sign_white", 0.02)
    _obstacle(b, f, (fx0 + fx1) / 2, wall_b + 0.45, fx1 - fx0, 1.0)
    FIXTURES["supermarche"].append({"id": "grocery_shelf", "rotation": _use_rotation(f, 0.0, 1.0), "mesh": m,
                                    **_fixture_rect(f, fx0, wall_b, fx1, wall_b + 1.0)})
    f.box(wall_r - 1.1, wall_b + 0.03, 0.0, (1.0, 0.06, 2.2), "counter_grey")    # porte du personnel
    f.box(wall_r - 1.4, wall_b + 0.07, 1.0, (0.05, 0.03, 0.2), "rack_metal")
    # Gondoles : bloc de gauche (épicerie, snacks, hygiène) et bloc de droite (boissons, produits ménagers).
    gz = [wall_b + 3.0, wall_b + 4.9, wall_b + 6.8]
    left = (wall_l + 1.6, -1.2)
    right = (0.4, wall_r - 4.6)
    for k, (sign, kind) in enumerate((("ÉPICERIE|CONSERVES", "epicerie"), ("SNACKS|& APÉRITIFS", "snacks"), ("HYGIÈNE|& BEAUTÉ", "hygiene"))):
        gondola("G%d" % k, left[0], left[1], gz[k], sign, kind)
    for k, (sign, kind) in enumerate((("BOISSONS", "boissons"), ("PRODUITS|MÉNAGERS", "menagers"))):
        gondola("D%d" % k, right[0], right[1], gz[k], sign, kind)
    # Bacs de surgelés (à droite) et coin boulangerie (mur de droite) : pains, viennoiseries, vitrine à gâteaux.
    m, fm = fixture_mesh("Supermarche_Surgeles", f)
    for k in range(2):
        cx = right[0] + 1.2 + k * 2.0
        fm.rbox(cx, gz[2], 0.0, (1.8, 0.9, 0.85), "shelf_white", 0.04)
        fm.rbox(cx, gz[2], 0.15, (1.82, 0.92, 0.08), "rack_metal", 0.02)               # pare-chocs
        for s_ in (-1, 1):                                                          # deux couvercles coulissants
            fm.box(cx + s_ * 0.43, gz[2], 0.86, (0.84, 0.78, 0.012), "glass_clear")
            fm.rbox(cx + s_ * 0.43, gz[2], 0.85, (0.86, 0.04, 0.03), "rack_metal", 0.008)
        fm.rbox(cx, gz[2] - 0.43, 0.84, (1.78, 0.04, 0.04), "rack_metal", 0.01)
        fm.rbox(cx, gz[2] + 0.43, 0.84, (1.78, 0.04, 0.04), "rack_metal", 0.01)
        for dz in (-0.2, 0.15):
            _products(fm, cx - 0.8, cx + 0.8, gz[2] + dz, 0.6, rng, 0.1, "surgeles", 1)
    _obstacle(b, f, right[0] + 2.2, gz[2], 4.0, 1.0)
    FIXTURES["supermarche"].append({"id": "grocery_shelf", "rotation": _use_rotation(f, 0.0, 1.0), "mesh": m,
                                    **_fixture_rect(f, right[0] + 0.2, gz[2] - 0.5, right[0] + 4.2, gz[2] + 0.5)})
    hang_sign(right[0] + 2.2, gz[2] + 0.1, "SURGELÉS")
    m, fm = fixture_mesh("Supermarche_Boulangerie", f)
    bx = wall_r - 0.4
    for k in range(3):
        bz = wall_b + 2.6 + k * 1.3
        for s_ in (-1, 1):
            fm.rbox(bx, bz + s_ * 0.58, 0.0, (0.6, 0.04, 2.0), "boutique_wood", 0.01)
        fm.rbox(bx + 0.28, bz, 0.0, (0.04, 1.2, 2.0), "boutique_wood", 0.01)
        fm.rbox(bx, bz, 0.0, (0.6, 1.2, 0.12), "boutique_wood_dark", 0.015)
        for r_ in range(4):
            fm.rbox(bx, bz, 0.3 + r_ * 0.45, (0.6, 1.15, 0.03), "boutique_wood_dark", 0.008)
            for j in range(4):
                x_, z_ = f.at(bx, bz - 0.42 + j * 0.28)
                m.blob((x_, z_, 0.42 + r_ * 0.45), 0.1, rng.choice(("bread", "bread_dark")), (2.2, 0.8, 0.7))
    cz_ = wall_b + 2.6 + 3 * 1.3 + 0.3
    fm.box(bx - 0.4, cz_, 0.0, (1.0, 1.4, 0.9), "boutique_wood")
    fm.box(bx - 0.4, cz_, 0.9, (1.0, 1.4, 0.4), "glass_museum")
    for j in range(4):
        x_, z_ = f.at(bx - 0.4, cz_ - 0.45 + j * 0.3)
        m.cylinder((x_, z_, 0.95), 0.1, 0.08, rng.choice(("prod_e", "bread", "prod_b")), 10)
    _obstacle(b, f, bx - 0.2, wall_b + 2.0 + 2.6, 1.2, 4.6)
    FIXTURES["supermarche"].append({"id": "grocery_shelf", "rotation": _use_rotation(f, -1.0, 0.0), "mesh": m,
                                    **_fixture_rect(f, bx - 0.9, wall_b + 2.0, bx + 0.3, cz_ + 0.7)})
    f.box(bx - 0.25, wall_b + 3.9, 2.45, (0.06, 2.4, 0.55), "boutique_wood_dark")
    lettrage_frame = Frame(b, *f.at(bx - 0.29, wall_b + 3.9), f.rot - math.pi / 2)
    lettrage.text(b, lettrage_frame, 0.0, 0.0, 2.75, "BOULANGERIE", 0.18, "led_warm", 0.02)
    lettrage.text(b, lettrage_frame, 0.0, 0.0, 2.5, "PAIN & VIENNOISERIES", 0.1, "sign_white", 0.015)
    # Fruits et légumes (devant, à droite de l'entrée) : cagettes de bois, étiquettes, panneau vert.
    m, fm = fixture_mesh("Supermarche_Fruits_Legumes", f)
    produce = ("prod_a", "prod_b", "prod_c", "prod_f", "fruit_purple", "fruit_brown")
    fx_, fz_ = door1 + 0.6, bz1 - 3.4
    for i in range(2):
        for j in range(2):
            cx, cz = fx_ + 0.75 + i * 1.5, fz_ + j * 1.2
            for s_ in (-1, 1):                                                      # piètement
                fm.rbox(cx + s_ * 0.66, cz, 0.0, (0.06, 1.0, 0.7), "stall_wood", 0.01)
            fm.rbox(cx, cz, 0.62, (1.4, 1.0, 0.04), "stall_wood", 0.01)
            for q in range(2):                                                      # cagettes à lattes
                qx = cx - 0.35 + q * 0.7
                fm.box(qx, cz, 0.66, (0.64, 0.92, 0.02), "stall_wood")
                for s_ in (-1, 1):
                    for l_ in range(3):
                        fm.box(qx, cz + s_ * 0.45, 0.68 + l_ * 0.05, (0.64, 0.02, 0.035), "stall_wood")
                        fm.box(qx + s_ * 0.31, cz, 0.68 + l_ * 0.05, (0.02, 0.92, 0.035), "stall_wood")
                col = rng.choice(produce)
                for n in range(6):
                    x_, z_ = f.at(cx - 0.35 + q * 0.7 + rng.uniform(-0.22, 0.22), cz + rng.uniform(-0.35, 0.35))
                    m.blob((x_, z_, 0.82), 0.09, col)
            x_, z_ = f.at(cx, cz + 0.55)
            m.cylinder((x_, z_, 0.0), 0.015, 1.0, "fence_black", 4)
            fm.box(cx, cz + 0.55, 1.0, (0.3, 0.02, 0.2), "shop_black")
    _obstacle(b, f, fx_ + 1.5, fz_ + 0.6, 3.0, 2.3)
    FIXTURES["supermarche"].append({"id": "grocery_shelf", "rotation": _use_rotation(f, -1.0, 0.0), "mesh": m,
                                    **_fixture_rect(f, fx_, fz_ - 0.5, fx_ + 3.0, fz_ + 1.7)})
    hang_sign(fx_ + 1.5, fz_ + 0.6, "FRUITS|& LÉGUMES", color="super_green", y=2.6)
    # Caisses numérotées (devant, à gauche de l'entrée) : tapis, écran, terminal, présentoir, portillon.
    for k in range(4):
        cx = door0 - 1.2 - k * 2.0
        cz = bz1 - 3.0
        f.rbox(cx, cz, 0.0, (0.8, 2.2, 0.9), "counter_grey", 0.03)
        f.box(cx, cz - 0.2, 0.9, (0.6, 1.7, 0.02), "apt_belt")                    # tapis roulant
        for s_ in (-1, 1):
            f.rbox(cx + s_ * 0.33, cz - 0.2, 0.88, (0.06, 1.72, 0.06), "rack_metal", 0.012)
        x_, z_ = f.at(cx, cz + 0.75)
        kenney.place(b, "furniture-kit", "computerScreen", x_, z_, 0.93, f.rot + math.pi / 2, scale=1.6)   # vers la caissière
        f.box(cx - 0.6, cz + 0.6, 0.0, (0.35, 0.5, 1.2), "shelf_white")          # présentoir de confiseries
        for r_ in range(3):
            _products(f, cx - 0.75, cx - 0.45, cz + 0.6, 0.4 + r_ * 0.3, rng, 0.1, "caisse", -1)
        x_, z_ = f.at(cx + 0.4, cz + 1.3)
        b.cylinder((x_, z_, 0.0), 0.04, 2.3, "rack_metal", 6)
        f.box(cx + 0.4, cz + 1.3, 2.3, (0.4, 0.06, 0.4), "sign_blue")
        lettrage.text(b, f, cx + 0.4, cz + 1.34, 2.38, str(k + 1), 0.24, "sign_white", 0.02)
        f.box(cx + 0.55, cz + 1.25, 0.0, (0.05, 0.05, 0.95), "curb_red")          # portillon
        x_, z_ = f.at(cx + 0.7, cz + 0.55)                                         # place de la caissière (debout, face à l'écran)
        p0_, p1_ = f.at(0.0, 0.0), f.at(-1.0, 0.0)
        AMBIENT.setdefault("spots", {}).setdefault("supermarche", {})["caisse_%d" % (k + 1)] = {
            "x": round(x_, 3), "z": round(z_, 3),
            "yaw": round(math.atan2(p1_[0] - p0_[0], p1_[1] - p0_[1]), 4)}
        _obstacle(b, f, cx - 0.1, cz, 1.2, 2.3)
    # Réfrigérateur à boissons (mur de gauche), plantes, transpalette et cartons.
    f.rbox(wall_l + 0.45, bz1 - 3.0, 0.0, (0.9, 1.2, 2.1), "shelf_white", 0.03)
    f.box(wall_l + 0.12, bz1 - 3.0, 0.2, (0.02, 1.0, 1.7), "fridge_glow")
    f.box(wall_l + 0.92, bz1 - 3.0, 0.18, (0.012, 1.08, 1.78), "glass_clear")      # porte vitrée
    f.rbox(wall_l + 0.94, bz1 - 3.0 + 0.45, 0.8, (0.03, 0.03, 0.6), "rack_metal", 0.01)
    for r_ in range(4):
        _products(Frame(b, *f.at(wall_l + 0.6, bz1 - 3.0), f.rot - math.pi / 2), -0.45, 0.45, 0.0, 0.25 + r_ * 0.42, rng, 0.3,
                  "boissons", -1)
    _obstacle(b, f, wall_l + 0.45, bz1 - 3.0, 1.0, 1.3)
    for lx, lz in ((wall_l + 0.5, bz1 - 1.0), (door0 - 0.4, bz1 - 0.7), (wall_r - 0.5, bz1 - 1.0)):
        x_, z_ = f.at(lx, lz)
        kenney.place(b, "furniture-kit", "pottedPlant", x_, z_, 0.04, f.rot, height=1.3)
        b.obstacle(x_, z_, 0.6, 0.6)
    f.box(wall_r - 2.6, wall_b + 1.7, 0.0, (1.0, 0.8, 0.12), "boutique_wood")      # palette de packs d'eau
    for q in range(3):
        for e in range(2):
            _item(f, "pack", wall_r - 3.0 + e * 0.35, wall_b + 1.45 + q * 0.25, 0.12, 1, rng)
    _obstacle(b, f, wall_r - 2.6, wall_b + 1.7, 1.0, 0.8)
    for k in range(4):                                                            # chariots rangés près de l'entrée
        shopping_cart(b, f, door1 + 0.5 + k * 0.38, bz1 - 0.7, 0.0)
    _obstacle(b, f, door1 + 1.1, bz1 - 0.7, 1.7, 1.0)

    def roof(m):
        rf = Frame(m, 0.0, 0.0, f.rot)
        rf.box(0.0, (bz0 + bz1) / 2, H - 0.2, (bw + 0.3, bd + 0.3, 0.2), "orange_dark")
        rf.box(0.0, (bz0 + bz1) / 2, H, (bw + 0.3, bd + 0.3, 0.05), "asphalt_lot")
    _roof_part("supermarche", "Supermarche_Toit", roof)
    # Murs (bouton des murs) ; les affiches font partie de la façade.
    for key, (mb, _, facing_) in walls.items():
        obj = mb.finish(coll)
        if key == "facade" and posters:
            with bpy.context.temp_override(active_object=obj, selected_editable_objects=[obj, *posters],
                                           selected_objects=[obj, *posters]):
                bpy.ops.object.join()
        GATES.setdefault("supermarche", []).append({"obj": obj, "name": "mur_" + key, "side": "wall", "facing": facing_})
    # Grand portail coulissant (deux battants noirs à barreaux) sur la rue : il s'écarte quand quelqu'un arrive.
    ff.box(0.0, hd, 0.035, (4 * gate_half + 0.4, 0.12, 0.01), "rack_metal")      # rail au sol
    gx, gz = f.at(0.0, hd)
    for s_, name in ((-1, "portail_gauche"), (1, "portail_droit")):
        leaf = MeshBuilder("Super_" + name)
        lf = Frame(leaf, 0.0, 0.0, f.rot)
        c0, c1 = (0.03, gate_half) if s_ > 0 else (-gate_half, -0.03)
        cm = (c0 + c1) / 2
        for y in (0.12, 1.05, 2.05):                                              # traverses
            lf.box(cm, hd - 0.05, y, (c1 - c0, 0.08, 0.08), "fence_black")
        for u in (c0 + 0.04, c1 - 0.04):                                          # montants
            lf.box(u, hd - 0.05, 0.08, (0.08, 0.08, 2.05), "fence_black")
        for k in range(int((c1 - c0) / 0.13)):                                    # barreaux
            lf.box(c0 + 0.1 + k * 0.13, hd - 0.05, 0.12, (0.03, 0.03, 1.95), "fence_black")
        for u in (c0 + 0.4, c1 - 0.4):                                            # roulettes
            x_, z_ = f.at(u, hd - 0.05)
            leaf.cylinder((x_, z_, 0.0), 0.07, 0.08, "rack_metal", 10)
        lf.box(cm, hd - 0.1, 1.2, (0.7, 0.02, 0.3), "sign_blue")                  # plaque « Entrée »
        lettrage.text(leaf, lf, cm, hd - 0.12, 1.26, "ENTRÉE" if s_ > 0 else "PARKING", 0.14, "sign_white", 0.01)
        d0, d1 = f.at(0.0, 0.0), f.at(s_ * (gate_half + 0.1), 0.0)
        GATES["supermarche"].append({"obj": leaf.finish(coll), "name": name, "slide": [round(d1[0] - d0[0], 3), 0.0, round(d1[1] - d0[1], 3)],
                                     "near": (gx + lot["w"] / 2, gz + lot["d"] / 2), "radius": 5.0})
    b.finish(collection)


def _dress(b, f, lx, lz, y, color, h=1.3):
    """Robe (boubou) suspendue ou sur mannequin : buste, jupe évasée."""
    x, z = f.at(lx, lz)
    b.cylinder((x, z, y), 0.32, h * 0.75, color, 10, top_radius=0.18)
    b.cylinder((x, z, y + h * 0.75), 0.18, h * 0.25, color, 10, top_radius=0.14)


def _mannequin(b, f, lx, lz, color):
    x, z = f.at(lx, lz)
    b.cylinder((x, z, 0.0), 0.15, 0.06, "stall_wood", 8)
    b.cylinder((x, z, 0.06), 0.025, 0.4, "stall_wood", 6)
    _dress(b, f, lx, lz, 0.45, color, 1.25)
    b.blob((x, z, 1.85), 0.12, "mannequin")


def _fabric_stack(f, lx, lz, rng):
    """Pile de tissus pliés de toutes les couleurs."""
    y = 0.0
    for _ in range(rng.randint(6, 12)):
        h = rng.uniform(0.05, 0.09)
        f.box(lx, lz, y, (0.6, 0.45, h), rng.choice(("fabric_a", "fabric_b", "fabric_c", "fabric_d", "fabric_e", "fabric_f")))
        y += h


MARKET_STALLS = (
    ("FRUITS & LÉGUMES", "fruits", "awn_blue"), ("BOUCHERIE", "meat", "awn_purple"), ("POISSONNERIE", "fish", "awn_yellow"),
    ("FROMAGERIE", "cheese", "awn_red"), ("BOULANGERIE", "bread", "awn_green"), ("PÂTISSERIE", "cakes", "awn_blue"),
    ("ÉPICERIE FINE", "jars", "awn_red"), ("FLEURS", "flowers", "awn_yellow"), ("PLANTES", "plants", "awn_green"),
    ("ARTISANAT", "pottery", "awn_purple"),
    ("TEXTILE", "fabric", "awn_purple"), ("VÊTEMENTS", "clothes", "awn_yellow"), ("CHAUSSURES", "shoes", "awn_blue"),
    ("ACCESSOIRES", "hats", "awn_red"), ("DÉCORATION", "lamps", "awn_green"), ("LIBRAIRIE", "books", "awn_yellow"),
    ("JOUETS", "toys", "awn_red"), ("BIEN-ÊTRE", "bottles", "awn_purple"), ("PRODUITS LOCAUX", "honey", "awn_blue"),
)


def _stall_goods(b, g, cu, cv, w, side, kind, rng):
    """Marchandises d'un étal (repère g : u le long de l'allée, v en travers ; side : +1 si l'étal est côté +v, comptoir
    tourné vers l'allée) : sur le comptoir (hauteur 0,9) et sur les étagères du fond."""
    front = cv - side * 0.55                                                      # comptoir, côté allée
    back = cv + side * 0.6
    n = max(3, int((w - 0.4) / 0.45))
    us = [cu - (w - 0.6) / 2 + k * (w - 0.6) / (n - 1) for k in range(n)]
    colors = ("prod_a", "prod_b", "prod_c", "prod_f", "fruit_purple", "fruit_brown", "prod_e", "prod_d")
    for k, u in enumerate(us):
        for row, (v, y) in enumerate(((front, 0.92), (back, 0.95), (back, 1.5))):
            if kind == "fruits":
                g.box(u, v, y - 0.1, (0.38, 0.4, 0.14), "stall_wood")
                col = colors[(k + row * 3) % 6]
                for q in range(4):
                    x_, z_ = g.at(u + rng.uniform(-0.12, 0.12), v + rng.uniform(-0.12, 0.12))
                    b.blob((x_, z_, y + 0.06), 0.07, col)
            elif kind == "meat":
                g.box(u, v, y - 0.05, (0.38, 0.4, 0.05), "sign_white")
                for q in range(2):
                    g.box(u - 0.08 + q * 0.16, v, y, (0.13, 0.3, 0.07), rng.choice(("meat_red", "meat_pink")))
            elif kind == "fish":
                g.box(u, v, y - 0.05, (0.4, 0.42, 0.05), "ice_white")
                for q in range(2):
                    x_, z_ = g.at(u, v - 0.1 + q * 0.2)
                    b.blob((x_, z_, y + 0.03), 0.06, "fish_silver", (2.6, 0.6, 0.5))
            elif kind == "cheese":
                x_, z_ = g.at(u, v)
                b.cylinder((x_, z_, y), 0.15, 0.1, rng.choice(("cheese", "cheese_dark")), 14)
                b.cylinder((x_, z_, y + 0.1), 0.12, 0.08, "cheese", 14)
            elif kind == "bread":
                for q in range(2):
                    x_, z_ = g.at(u, v - 0.1 + q * 0.2)
                    b.blob((x_, z_, y + 0.05), 0.07, rng.choice(("bread", "bread_dark")), (2.4, 0.8, 0.7))
            elif kind == "cakes":
                g.box(u, v, y - 0.03, (0.38, 0.38, 0.03), "sign_white")
                x_, z_ = g.at(u, v)
                b.cylinder((x_, z_, y), 0.12, 0.1, rng.choice(("prod_e", "bread", "prod_b", "sign_white")), 12)
            elif kind in ("jars", "honey", "bottles"):
                for q in range(3):
                    x_, z_ = g.at(u - 0.12 + q * 0.12, v)
                    col = {"jars": rng.choice(("prod_f", "prod_a", "prod_c")), "honey": "honey",
                           "bottles": rng.choice(("sign_white", "prod_e", "poster_blue"))}[kind]
                    b.cylinder((x_, z_, y), 0.045, 0.14 if kind != "bottles" else 0.2, col, 8)
            elif kind == "flowers":
                x_, z_ = g.at(u, v)
                b.cylinder((x_, z_, y - 0.05), 0.12, 0.2, "pottery", 10)
                for q in range(5):
                    b.blob((x_ + rng.uniform(-0.1, 0.1), z_ + rng.uniform(-0.1, 0.1), y + 0.25), 0.06,
                           rng.choice(("prod_a", "prod_e", "prod_b", "sign_white", "fruit_purple")))
            elif kind == "plants":
                x_, z_ = g.at(u, v)
                b.cylinder((x_, z_, y - 0.05), 0.12, 0.18, "pottery", 10)
                tropical_at(b, x_, z_, y + 0.12, 0.35, rng, 5)
            elif kind == "pottery":
                x_, z_ = g.at(u, v)
                b.blob((x_, z_, y + 0.12), 0.12, rng.choice(("pottery", "pottery_light", "fabric_c")), (1.0, 1.0, 1.3))
            elif kind == "fabric":
                y_ = y - 0.05
                for q in range(rng.randint(3, 6)):
                    g.box(u, v, y_, (0.4, 0.36, 0.05), rng.choice(("fabric_a", "fabric_b", "fabric_c", "fabric_d", "fabric_e", "fabric_f")))
                    y_ += 0.05
            elif kind == "clothes":
                if row == 0:
                    x_, z_ = g.at(u, v)
                    b.cylinder((x_, z_, y - 0.05), 0.2, 0.6, rng.choice(("fabric_b", "fabric_e", "fabric_f", "fabric_a")), 10, top_radius=0.12)
                else:
                    g.box(u, v, y - 0.4, (0.06, 0.4, 0.75), rng.choice(("fabric_b", "fabric_e", "fabric_f", "fabric_a", "fabric_d")))
            elif kind == "shoes":
                for q in range(2):
                    g.box(u - 0.08 + q * 0.16, v, y - 0.02, (0.12, 0.28, 0.09), rng.choice(("shoe_a", "shoe_b", "fabric_c")))
            elif kind == "hats":
                x_, z_ = g.at(u, v)
                b.cylinder((x_, z_, y - 0.02), 0.17, 0.02, rng.choice(("bread", "fabric_e", "fabric_a")), 12)
                b.cylinder((x_, z_, y), 0.1, 0.1, rng.choice(("bread", "fabric_e", "fabric_a")), 12)
            elif kind == "lamps":
                x_, z_ = g.at(u, v)
                b.cylinder((x_, z_, y - 0.02), 0.06, 0.22, "pottery", 8)
                b.cylinder((x_, z_, y + 0.2), 0.13, 0.15, "lamp", 10, top_radius=0.07)
            elif kind == "books":
                for q in range(4):
                    g.box(u - 0.15 + q * 0.1, v, y - 0.02, (0.06, 0.25, rng.uniform(0.18, 0.28)), rng.choice(BOOKS))
            elif kind == "toys":
                x_, z_ = g.at(u, v)
                if (k + row) % 2:
                    b.blob((x_, z_, y + 0.08), 0.1, rng.choice(("prod_a", "prod_d", "prod_b")))
                else:
                    g.box(u, v, y - 0.02, (0.16, 0.16, 0.16), rng.choice(("prod_a", "prod_c", "prod_b", "prod_e")))


def marche(collection, lot, city):
    """Marché couvert (d'après les images du joueur ; halle refaite le 1er décembre 2026 : charpente bois en arcs, voûte
    vitrée et végétalisée, panneaux solaires) : deux rangées d'étals en bois sous des auvents blancs, chacun avec son
    enseigne (fruits et légumes, boucherie, poissonnerie, fromagerie, boulangerie, pâtisserie, épicerie fine, fleurs,
    plantes, artisanat ; textile, vêtements, chaussures, accessoires, décoration, librairie, jouets, bien-être, produits
    locaux) et ses marchandises ; allée centrale pavée : fontaine entourée de fleurs, ardoise « MARCHÉ », tables de café
    sous parasols, bancs, jardinières, tapis, poubelles, lampadaires ; haies autour. Les stores sont un morceau à part
    (masqué en vue coupée, pour voir les étals)."""
    import bpy

    from .common import MeshBuilder
    b = PlaceBuilder("Marche")
    rng = rng_for(82)
    f, ff, L, Dp = _frame(b, lot, city)
    hl, hd = L / 2 - 0.3, Dp / 2 - 0.3
    FIXTURES["marche"] = []
    if L >= Dp:                                                                   # repère : u le long de l'allée
        g, gg, hu, hv = f, ff, hl, hd
    else:
        g, gg, hu, hv = Frame(b, 0.0, 0.0, f.rot - math.pi / 2), Frame(b.flat, 0.0, 0.0, f.rot - math.pi / 2), hd, hl
    gg.box(0.0, 0.0, 0.03, (2 * hu + 0.4, 2 * hv + 0.4, 0.02), "lawn")
    gg.box(0.0, 0.0, 0.034, (2 * hu - 0.6, 2 * hv - 0.6, 0.02), "market_paving")
    k = -hu + 0.3
    while k < hu - 0.3:
        gg.box(k, 0.0, 0.056, (0.012, 2 * hv - 0.6, 0.002), "market_joint")
        k += 0.5
    for s_ in (-1, 1):                                                            # haies le long des grands côtés
        g.box(0.0, s_ * (hv - 0.05), 0.0, (2 * hu, 0.4, 0.8), "hedge")
        _obstacle(b, g, 0.0, s_ * (hv - 0.05), 2 * hu, 0.5)
    # Étals : deux rangées face à face ; stores (morceau à part).
    w, d = 3.0, 2.2
    per_side = max(1, int((2 * hu - 2.0) / (w + 0.35)))
    gap = (2 * hu - 2.0 - per_side * w) / max(1, per_side - 1)
    awn = MeshBuilder("Marche_Stores")
    ga = Frame(awn, 0.0, 0.0, g.rot)
    idx = 0
    for side in (-1, 1):
        cv = side * (hv - 0.4 - d / 2)
        for k in range(per_side):
            name, kind, color = MARKET_STALLS[idx % len(MARKET_STALLS)]
            idx += 1
            cu = -hu + 1.0 + w / 2 + k * (w + gap)
            m, fm = fixture_mesh("Marche_Etal_%d" % idx, f)
            gm = Frame(m, 0.0, 0.0, g.rot)
            gm.rbox(cu, cv - side * 0.55, 0.0, (w, 0.66, 0.9), "stall_wood", 0.02)   # comptoir
            n_sl = int(w / 0.12)                                                    # façade à lattes verticales
            for q in range(n_sl):
                gm.rbox(cu - w / 2 + (q + 0.5) * w / n_sl, cv - side * 0.89, 0.06, (w / n_sl - 0.012, 0.025, 0.8),
                        "stall_wood_light" if q % 2 else "stall_wood", 0.006)
            gm.rbox(cu, cv - side * 0.55, 0.9, (w + 0.05, 0.75, 0.045), "stall_wood_light", 0.015)
            gm.rbox(cu, cv + side * 0.6, 0.0, (w, 0.6, 0.9), "stall_wood", 0.02)    # étagère du fond
            gm.rbox(cu, cv + side * 0.6, 0.9, (w, 0.6, 0.035), "stall_wood_light", 0.01)
            gm.rbox(cu, cv + side * 0.6, 1.45, (w, 0.6, 0.035), "stall_wood_light", 0.01)
            gm.rbox(cu, cv + side * (d / 2 - 0.03), 0.0, (w, 0.06, 2.3), "stall_wood", 0.01)
            for s1 in (-1, 1):
                gm.cylinder(cu + s1 * (w / 2 - 0.05), cv - side * (d / 2 - 0.05), 0.0, 0.05, 2.5, "stall_wood", 12)
                gm.rbox(cu + s1 * (w / 2 - 0.05), cv, 0.0, (0.08, d, 0.9), "stall_wood", 0.015)
            _stall_goods(m, gm, cu, cv, w, side, kind, rng)
            gm.box(cu, cv - side * (d / 2 - 0.05), 2.25, (w * 0.75, 0.05, 0.42), "paint_black")   # enseigne
            sign = Frame(m, *g.at(cu, cv - side * (d / 2)), g.rot + (0.0 if side < 0 else math.pi))
            lettrage.text(m, sign, 0.0, 0.0, 2.33, name, 0.17 if len(name) < 12 else 0.13, "sign_white", 0.02)
            _obstacle(b, g, cu, cv, w + 0.1, d + 0.1)
            FIXTURES["marche"].append({"id": "market_stall", "rotation": _use_rotation(g, 0.0, -float(side)), "mesh": m,
                                       **_fixture_rect(g, cu - w / 2, cv - d / 2, cu + w / 2, cv + d / 2)})
            # Auvent blanc plat sur cadre gris anthracite, légèrement incliné vers l'allée ; liseré de la couleur de l'étal.
            x_, z_ = g.at(cu, cv - side * 0.15)
            mm = Matrix.Translation(to_blender(x_, z_, 2.72)) @ Matrix.Rotation(g.rot, 4, "Z") \
                @ Matrix.Rotation(side * 0.12, 4, "X") @ Matrix.Diagonal((w + 0.2, d + 0.4, 0.05, 1.0))
            awn._template(_CUBE, mm, "sign_white")
            mm = Matrix.Translation(to_blender(x_, z_, 2.68)) @ Matrix.Rotation(g.rot, 4, "Z") \
                @ Matrix.Rotation(side * 0.12, 4, "X") @ Matrix.Diagonal((w + 0.26, d + 0.46, 0.04, 1.0))
            awn._template(_CUBE, mm, "hall_steel")
            ga.box(cu, cv - side * (d / 2 + 0.22), 2.5, (w + 0.2, 0.03, 0.08), color)
    GATES.setdefault("marche", []).append({"obj": awn.finish(_market_coll()), "name": "stores", "side": "roof"})
    # Allée centrale : fontaine, ardoise, tables de café sous parasols, bancs, jardinières, tapis, poubelles, lampadaires.
    x_, z_ = g.at(0.0, 0.0)
    b.cylinder((x_, z_, 0.0), 1.6, 0.25, "stone_light", 24)
    b.cylinder((x_, z_, 0.25), 1.35, 0.02, "zoo_water", 24)
    b.cylinder((x_, z_, 0.0), 0.3, 1.1, "stone_light", 12)
    b.cylinder((x_, z_, 1.1), 0.55, 0.12, "stone_light", 16)
    for q in range(8):
        a = q * math.tau / 8
        b.blob((x_ + 0.5 * math.cos(a), z_ + 0.5 * math.sin(a), 0.9), 0.07, "pool_foam", (1.0, 1.0, 2.0))
        bush_at(b, x_ + 1.85 * math.cos(a), z_ + 1.85 * math.sin(a), 0.0, 0.34, rng)
        b.blob((x_ + 1.85 * math.cos(a), z_ + 1.85 * math.sin(a), 0.55), 0.12, ("prod_e", "prod_a", "sign_white")[q % 3])
    _obstacle(b, g, 0.0, 0.0, 4.2, 4.2)
    gx = -3.6                                                                     # ardoise « MARCHÉ »
    for s_ in (-1, 1):
        x_, z_ = g.at(gx, s_ * 0.25)
        mm = Matrix.Translation(to_blender(x_, z_, 0.6)) @ Matrix.Rotation(g.rot, 4, "Z") @ Matrix.Rotation(s_ * 0.25, 4, "X") \
            @ Matrix.Diagonal((0.8, 0.05, 1.2, 1.0))
        b._template(_CUBE, mm, "stall_wood")
    sign = Frame(b, *g.at(gx, 0.29), g.rot)
    sign.box(0.0, 0.0, 0.25, (0.65, 0.02, 0.95), "paint_black")
    lettrage.text(b, sign, 0.0, 0.01, 0.9, "MARCHÉ", 0.14, "sign_white", 0.01)
    _obstacle(b, g, gx, 0.0, 0.9, 0.7)
    for u in (-hu * 0.55, hu * 0.45):                                              # tables de café sous parasols
        for du in (-0.9, 0.9):
            x_, z_ = g.at(u + du, 0.0)
            b.cylinder((x_, z_, 0.0), 0.05, 0.72, "stall_wood", 6)
            b.cylinder((x_, z_, 0.72), 0.4, 0.04, "stall_wood_light", 14)
            for a in (0.0, math.pi):
                x2, z2 = g.at(u + du + 0.6 * math.cos(a), 0.6 * math.sin(a) + 0.0)
                b.box((x2, z2, 0.0), (0.4, 0.4, 0.45), "stall_wood", g.rot)
                b.box((x2, z2, 0.45), (0.4, 0.06, 0.45), "stall_wood", g.rot + math.pi / 2)
        _obstacle(b, g, u, 0.0, 3.2, 1.6)
    for u in (-hu * 0.32, hu * 0.25, hu * 0.7):                                    # bancs et jardinières
        for s_ in (-1, 1):
            g.box(u, s_ * 0.9, 0.0, (1.6, 0.45, 0.42), "stall_wood")
            g.box(u + 1.6, s_ * 0.9, 0.0, (0.8, 0.6, 0.45), "stall_wood_light")
            for q in range(3):
                x_, z_ = g.at(u + 1.35 + q * 0.25, s_ * 0.9)
                b.blob((x_, z_, 0.55), 0.14, ("prod_e", "prod_a", "sign_white")[q])
            _obstacle(b, g, u + 0.4, s_ * 0.9, 2.6, 0.7)
    for u in (-hu * 0.75, -hu * 0.1, hu * 0.85):                                    # tapis de couleur
        gg.box(u, 0.6 if u < 0 else -0.6, 0.06, (1.2, 0.8, 0.005), rng.choice(("fabric_b", "fabric_e", "fabric_c")))
        gg.box(u, 0.6 if u < 0 else -0.6, 0.066, (1.0, 0.1, 0.002), "fabric_a")
    _market_hall(b, g, hu, hv, rng)
    for u in (-hu + 0.6, hu - 0.6):                                                 # lampadaires et poubelles
        for s_ in (-1, 1):
            x_, z_ = g.at(u, s_ * (hv - 3.1))
            b.cylinder((x_, z_, 0.0), 0.06, 3.0, "paint_black", 8)
            b.blob((x_, z_, 3.05), 0.16, "lamp")
            b.obstacle(x_, z_, 0.4, 0.4)
        x_, z_ = g.at(u, 0.0)
        b.cylinder((x_, z_, 0.0), 0.25, 0.8, "stall_wood", 10)
        b.obstacle(x_, z_, 0.6, 0.6)
    b.finish(collection)


def _beam(m, p0, p1, w, h, color):
    """Poutre droite entre deux points du jeu (x, z, y) : section w (horizontale) x h, axe le long de p0 -> p1."""
    a, c = to_blender(*p0), to_blender(*p1)
    d = c - a
    length = d.length
    if length < 1e-4:
        return
    x_axis = d.normalized()
    up = Vector((0.0, 0.0, 1.0))
    y_axis = up.cross(x_axis)
    if y_axis.length < 1e-4:
        y_axis = Vector((0.0, 1.0, 0.0))
    y_axis.normalize()
    z_axis = x_axis.cross(y_axis)
    rot = Matrix((x_axis, y_axis, z_axis)).transposed().to_4x4()
    mm = Matrix.Translation((a + c) / 2) @ rot @ Matrix.Diagonal((length, w, h, 1.0))
    m._template(_CUBE, mm, color)


def _market_hall(b, g, hu, hv, rng):
    """Halle couverte du marché (d'après l'image du joueur, 1er décembre 2026) : poteaux d'acier gris sur socles de
    pierre claire le long des grands côtés, arcs en bois lamellé-collé tous les 5 m, voûte surbaissée : bande vitrée au
    faîte, bandes végétalisées et panneaux solaires de part et d'autre, rives en zinc ; sablière et claustra de lames de
    bois sous la rive, pignons à lames de bois au-dessus des entrées. Morceau « toit » (caché en vue coupée)."""
    import plantes
    from .common import MeshBuilder
    hall = MeshBuilder("Marche_Halle")
    gh = Frame(hall, 0.0, 0.0, g.rot)
    eave, vcol = 3.4, hv - 0.2
    A = math.radians(50)
    R = (vcol + 0.5) / math.sin(A)
    rise = R * (1 - math.cos(A))

    def arc(theta, lift=0.0):
        return (R + lift) * math.sin(theta), eave + (R + lift) * math.cos(theta) - R * math.cos(A)

    def P(u, v, y):
        x, z = g.at(u, v)
        return (x, z, y)
    n_bays = max(2, round(2 * hu / 5.0))
    us = [-hu + 0.3 + k * (2 * hu - 0.6) / n_bays for k in range(n_bays + 1)]
    for u in us:                                                                  # poteaux et socles
        for s_ in (-1, 1):
            g.box(u, s_ * vcol, 0.0, (0.5, 0.5, 0.45), "hall_stone")
            g.box(u, s_ * vcol, 0.45, (0.2, 0.2, eave - 0.45), "hall_steel")
            _obstacle(b, g, u, s_ * vcol, 0.55, 0.55)
        steps = 14                                                                # arc en bois lamellé-collé
        for k in range(steps):
            th0, th1 = -A + 2 * A * k / steps, -A + 2 * A * (k + 1) / steps
            v0, y0 = arc(th0, -0.25)
            v1, y1 = arc(th1, -0.25)
            _beam(hall, P(u, v0, y0), P(u, v1, y1), 0.22, 0.34, "hall_wood")
    for s_ in (-1, 1):                                                            # sablière et claustra sous la rive
        gh.box(0.0, s_ * vcol, eave - 0.3, (2 * hu, 0.24, 0.3), "hall_steel")
        for k in range(int(2 * hu / 0.16)):
            gh.box(-hu + 0.08 + k * 0.16, s_ * (vcol + 0.12), eave - 0.85, (0.06, 0.06, 0.55), "hall_wood")
    # Voûte : quartiers le long de u ; vitrage au faîte, bandes vertes et solaires, rives en zinc ; dessous en bois.
    steps = 24
    for k in range(steps):
        th0, th1 = -A + 2 * A * k / steps, -A + 2 * A * (k + 1) / steps
        mid = abs((th0 + th1) / 2)
        color = "glass_light" if mid < 0.22 else "eco_green_roof" if mid < 0.62 else "hall_zinc"
        v0, y0 = arc(th0)
        v1, y1 = arc(th1)
        quad = [P(-hu - 0.3, v0, y0), P(hu + 0.3, v0, y0), P(hu + 0.3, v1, y1), P(-hu - 0.3, v1, y1)]
        hall.face3d(quad, color)
        if color != "glass_light":
            hall.face3d(list(reversed([P(-hu - 0.3, v0, y0 - 0.06), P(hu + 0.3, v0, y0 - 0.06),
                                       P(hu + 0.3, v1, y1 - 0.06), P(-hu - 0.3, v1, y1 - 0.06)])), "hall_wood_light")
        else:
            hall.face3d(list(reversed(quad)), color)
    for k in range(n_bays * 2 + 1):                                               # meneaux du vitrage
        u = -hu - 0.3 + k * (2 * hu + 0.6) / (n_bays * 2)
        for q in range(5):
            th0, th1 = -0.22 + 0.44 * q / 5, -0.22 + 0.44 * (q + 1) / 5
            v0, y0 = arc(th0, 0.02)
            v1, y1 = arc(th1, 0.02)
            _beam(hall, P(u, v0, y0), P(u, v1, y1), 0.05, 0.05, "hall_steel")
    for s_ in (-1, 1):                                                            # rives en zinc
        v, y = arc(s_ * A)
        _beam(hall, P(-hu - 0.3, v, y), P(hu + 0.3, v, y), 0.12, 0.18, "hall_zinc")
    # Toit végétalisé : graminées et fleurs ; panneaux solaires sur une bande (côté +v), posés sur la courbe.
    for _ in range(int(hu * 9)):
        th = rng.choice((-1, 1)) * rng.uniform(0.26, 0.58)
        u = rng.uniform(-hu, hu)
        if th > 0 and -hu * 0.6 < u < hu * 0.1:
            continue
        v, y = arc(th, 0.02)
        x, z = g.at(u, v)
        plantes.tuft(hall, to_blender(x, z, y), rng, rng.uniform(0.2, 0.34), "fleurs" if rng.random() < 0.35 else "herbe", 3)
    for k in range(int(hu * 0.7 / 1.1)):
        u0 = -hu * 0.6 + k * 1.1
        for (ta, tb) in ((0.28, 0.42), (0.44, 0.58)):
            va, ya = arc(ta, 0.08)
            vb, yb = arc(tb, 0.08)
            quad = [P(u0, va, ya), P(u0 + 1.0, va, ya), P(u0 + 1.0, vb, yb), P(u0, vb, yb)]
            hall.face3d(quad, "eco_solar")
            hall.face3d(list(reversed(quad)), "eco_solar")
    # Pignons : lames de bois verticales au-dessus des entrées (entre 2,9 m et la voûte).
    for s_ in (-1, 1):
        u = s_ * (hu + 0.25)
        v = -vcol
        while v < vcol:
            th = math.asin(max(-1.0, min(1.0, v / R)))
            _, ytop = arc(th, -0.1)
            if ytop > 2.95:
                gh.box(u, v, 2.9, (0.05, 0.06, ytop - 2.9), "hall_wood")
            v += 0.14
        gh.box(u, 0.0, 2.8, (0.2, 2 * vcol, 0.12), "hall_steel")
    rise = rise  # (hauteur de la voûte, pour mémoire)
    GATES.setdefault("marche", []).append({"obj": hall.finish(_market_coll()), "name": "halle", "side": "roof"})


def _market_coll():
    coll = bpy.data.collections.get("Lieu_marche_morceaux")
    if coll is None:
        coll = bpy.data.collections.new("Lieu_marche_morceaux")
        bpy.context.scene.collection.children.link(coll)
    return coll


def boutique_vetements(collection, lot, city):
    """Boutique de vêtements : grande vitrine à cadres noirs (montants, sans reflets pour voir dedans), liseré lumineux
    chaud, enseigne lumineuse blanche (sans marque) ; intérieur clair : mannequins en costume, portants de vêtements,
    étagères de chaussures, cabines d'essayage ; marches de pierre sombre ; étage aux bannières blanches."""
    b = PlaceBuilder("Boutique_Vetements")
    rng = rng_for(83)
    FIXTURES["vetements"] = []
    f, ff, L, Dp = _frame(b, lot, city)
    hl, hd = L / 2 - 0.3, Dp / 2 - 0.3
    bw, bd, H = min(L - 4.0, 16.0), min(Dp - 8.0, 14.0), 7.0
    bz1 = hd - 3.0
    bz0 = bz1 - bd
    x0, x1 = -bw / 2, bw / 2
    ff.box(0.0, 0.0, 0.03, (L - 0.2, Dp - 0.2, 0.02), "lawn")
    ff.box(0.0, (bz1 + hd) / 2, 0.035, (L - 0.4, hd - bz1, 0.02), "plaza")
    for k in range(3):                                                            # marches de pierre sombre
        f.box(0.0, bz1 + 0.5 + k * 0.45, 0.0, (bw, 0.45, 0.45 - k * 0.15), "stone_step")
    # Murs (côtés, fond), étage plein à bannières, façade vitrée (montants noirs) au rez-de-chaussée.
    t = 0.3
    f.box(0.0, bz0, 0.0, (bw, t, H), "wall_shop")
    for xx in (x0, x1):
        f.box(xx, (bz0 + bz1) / 2, 0.0, (t, bd, H), "wall_shop")
        _obstacle(b, f, xx, (bz0 + bz1) / 2, 0.5, bd)
    _obstacle(b, f, 0.0, bz0, bw, 0.5)
    f.box(0.0, bz1, 3.6, (bw, t, H - 3.6), "shop_black")
    for k in range(2):                                                            # bannières blanches de l'étage
        f.box(x0 + 2.0 + k * (bw - 4.0) / 3, bz1 + 0.16, 4.2, (1.6, 0.02, 2.2), "sign_white")
    for k in range(int(bw / 2.0) + 1):                                            # montants de la vitrine
        f.box(x0 + k * bw / int(bw / 2.0), bz1, 0.0, (0.1, 0.14, 3.6), "shop_black")
    f.box(0.0, bz1, 3.4, (bw, 0.16, 0.2), "shop_black")
    door = (2.0, 4.2)
    for u0, u1 in ((x0, door[0]), (door[1], x1)):                                 # bas de vitrine (on n'y passe pas)
        f.box((u0 + u1) / 2, bz1, 0.0, (u1 - u0, 0.16, 0.25), "shop_black")
        _obstacle(b, f, (u0 + u1) / 2, bz1, u1 - u0, 0.4)
    # Liseré lumineux et cadres décoratifs autour de l'enseigne ; enseigne lumineuse.
    f.box(0.0, bz1 + 0.2, 3.6, (bw, 0.03, 0.05), "led_warm")
    for xx in (x0 + 0.1, x1 - 0.1):
        f.box(xx, bz1 + 0.2, 0.0, (0.05, 0.03, H), "led_warm")
    sx0 = x1 - 6.5
    f.box(sx0 + 2.5, bz1 + 0.18, 4.0, (5.0, 0.03, 0.05), "led_warm")
    f.box(sx0 + 2.5, bz1 + 0.18, 6.4, (5.0, 0.03, 0.05), "led_warm")
    lettrage.text(b, f, sx0 + 2.5, bz1 + 0.18, 4.9, "MODE", 0.95, "sign_glow", 0.06, 0.16)
    lettrage.text(b, f, sx0 + 2.5, bz1 + 0.18, 4.35, "HOMME - FEMME", 0.3, "sign_glow", 0.04)
    for k, words in enumerate((("NOUVEAUTÉS", "COSTUMES"), ("SOLDES", "-50%"))):    # textes des bannières de l'étage
        for j, w in enumerate(words):
            lettrage.text(b, f, x0 + 2.0 + k * (bw - 4.0) / 3, bz1 + 0.18, 5.6 - j * 0.6, w, 0.16 if len(w) > 7 else 0.3,
                          "shop_black", 0.02)
    # ------------------------------------------------ intérieur (d'après l'image du joueur) : boutique chaleureuse
    from . import kenney
    garments = ("shirt_light", "suit_navy", "fabric_c", "fabric_d", "poster_c", "fabric_e", "fabric_f", "suit_navy",
                "book_red", "book_teal", "book_cream", "book_black")
    wall_b = bz0 + t / 2 + 0.02                         # nu du mur du fond
    wall_l, wall_r = x0 + t / 2 + 0.02, x1 - t / 2 - 0.02
    # Murs crème, sol clair à grandes dalles, plafonniers.
    f.box(0.0, wall_b + 0.01, 0.0, (bw - t, 0.02, 3.6), "boutique_wall")
    for xx, s_ in ((wall_l, 1), (wall_r, -1)):
        f.box(xx + s_ * 0.01, (bz0 + bz1) / 2, 0.0, (0.02, bd - t, 3.6), "boutique_wall")
    ff.box(0.0, (bz0 + bz1) / 2, 0.04, (bw - 0.6, bd - 0.6, 0.02), "boutique_floor")
    for k in range(1, int(bw / 1.0)):
        ff.box(x0 + k, (bz0 + bz1) / 2, 0.061, (0.012, bd - 0.6, 0.002), "boutique_joint")
    for k in range(1, int(bd / 1.0)):
        ff.box(0.0, bz0 + k, 0.061, (bw - 0.6, 0.012, 0.002), "boutique_joint")
    for k in range(4):
        for j in range(3):
            x, z = f.at(x0 + 2.0 + k * (bw - 4.0) / 3, bz0 + 2.0 + j * (bd - 4.0) / 2)
            b.blob((x, z, 3.45), 0.15, "lamp", (1.0, 1.0, 0.25))

    def frame_photo(lx, lz, y, w, h, along=True, face=1):
        """Cadre noir, marie-louise claire et silhouette de mode (photo encadrée au mur)."""
        if along:
            f.box(lx, lz, y, (w, 0.04, h), "shop_black")
            f.box(lx, lz + face * 0.02, y + 0.06, (w - 0.12, 0.01, h - 0.12), "poster_c")
            lettrage.stroke(b, f, lx, y + 0.18, lx, y + h - 0.28, lz + face * 0.03, 0.08, 0.01, "shop_black")
            x, z = f.at(lx, lz + face * 0.03)
            b.blob((x, z, y + h - 0.2), 0.06, "shop_black")
        else:
            f.box(lx, lz, y, (0.04, w, h), "shop_black")
            f.box(lx + face * 0.02, lz, y + 0.06, (0.01, w - 0.12, h - 0.12), "poster_c")

    def rack(name, rx, rz, along=True):
        """Portant noir à vêtements de couleur (élément fixe : Regarder les vêtements)."""
        m, fm = fixture_mesh("Vetements_Portant_" + name, f)
        rot = 0.0 if along else math.pi / 2
        fr = Frame(m, *f.at(rx, rz), f.rot + rot)
        for s in (-0.8, 0.8):
            fr.cylinder(s, 0.0, 0.0, 0.018, 1.55, "shop_black", 10)
            fr.rbox(s, 0.0, 0.0, (0.06, 0.55, 0.035), "shop_black", 0.012)
            for e in (-0.25, 0.25):
                fr.cylinder(s, e, 0.0, 0.025, 0.02, "shop_black", 10)              # patins
        fr.rbox(0.0, 0.0, 1.52, (1.64, 0.035, 0.035), "rack_metal", 0.015)
        for j in range(12):
            c = rng.choice(garments)
            gx = -0.72 + j * 0.13
            fr.rbox(gx, 0.0, 1.4, (0.012, 0.36, 0.02), "rack_metal", 0.005)        # cintre
            fr.rbox(gx, 0.0, 1.42, (0.008, 0.008, 0.1), "rack_metal", 0.003)       # crochet
            long = c in ("suit_navy", "book_black", "fabric_e")
            fr.rbox(gx, 0.0, 0.45 if long else 0.6, (0.06, 0.44, 1.0 if long else 0.82), c, 0.025)
            fr.rbox(gx, 0.0, (1.45 if long else 1.42) - 0.08, (0.07, 0.38, 0.08), c, 0.03)   # épaules
        w, d = (1.8, 0.7) if along else (0.7, 1.8)
        _obstacle(b, f, rx, rz, w, d)
        FIXTURES["vetements"].append({"id": "clothes_rack", "rotation": _use_rotation(f, 0.0, 1.0), "mesh": m,
                                      **_fixture_rect(f, rx - w / 2, rz - d / 2, rx + w / 2, rz + d / 2)})

    def display_table(name, tx, tz):
        """Table de présentation sur tapis : piles de vêtements pliés, bouquet blanc."""
        ff.box(tx, tz, 0.062, (3.0, 2.0, 0.006), "boutique_rug")
        m, fm = fixture_mesh("Vetements_Table_" + name, f)
        fm.rbox(tx, tz, 0.72, (1.8, 0.9, 0.06), "stall_wood", 0.02)
        for s1 in (-0.82, 0.82):
            for s2 in (-0.38, 0.38):
                fm.cylinder(tx + s1, tz + s2, 0.0, 0.022, 0.72, "shop_black", 10)
        fm.rbox(tx, tz, 0.15, (1.7, 0.8, 0.03), "stall_wood", 0.01)
        for i in range(4):
            for j in range(2):
                y = 0.78
                for _ in range(rng.randint(3, 5)):
                    fm.rbox(tx - 0.6 + i * 0.4, tz - 0.2 + j * 0.4, y, (0.32, 0.3, 0.048), rng.choice(garments), 0.015)
                    y += 0.05
        x, z = f.at(tx + 0.1, tz)
        m.cylinder((x, z, 0.78), 0.07, 0.2, "sign_white", 10)
        for k in range(5):
            m.blob((x + 0.06 * math.cos(k * 1.3), z + 0.06 * math.sin(k * 1.3), 1.05), 0.07, "sign_white")
        _obstacle(b, f, tx, tz, 2.0, 1.1)
        FIXTURES["vetements"].append({"id": "clothes_table", "rotation": _use_rotation(f, 0.0, 1.0), "mesh": m,
                                      **_fixture_rect(f, tx - 0.95, tz - 0.5, tx + 0.95, tz + 0.5)})

    # Mur du fond, à gauche : rangements muraux en bois éclairés (vêtements suspendus, piles pliées), plante.
    m, fm = fixture_mesh("Vetements_Rangements", f)
    ux0 = wall_l + 0.6
    for k in range(3):
        cx = ux0 + 0.8 + k * 1.6
        fm.box(cx, wall_b + 0.3, 0.0, (1.6, 0.6, 2.4), "boutique_wood")
        fm.box(cx, wall_b + 0.32, 0.12, (1.44, 0.56, 2.16), "boutique_wood_dark")
        fm.box(cx, wall_b + 0.56, 2.2, (1.44, 0.02, 0.03), "led_warm")
        if k != 1:                                                                  # penderie
            fm.box(cx, wall_b + 0.3, 1.9, (1.4, 0.03, 0.03), "rack_metal")
            for j in range(10):
                c = rng.choice(garments)
                fm.box(cx - 0.62 + j * 0.135, wall_b + 0.3, 1.0, (0.07, 0.42, 0.85), c)
        else:                                                                       # cases de vêtements pliés
            for r_ in range(4):
                fm.box(cx, wall_b + 0.32, 0.12 + r_ * 0.54, (1.44, 0.56, 0.03), "boutique_wood")
                for j in range(3):
                    h = 0.05 * rng.randint(3, 6)
                    fm.box(cx - 0.45 + j * 0.45, wall_b + 0.32, 0.15 + r_ * 0.54, (0.36, 0.4, h), rng.choice(garments))
    x, z = f.at(ux0 + 0.6, wall_b + 0.3)
    kenney.place(m, "furniture-kit", "plantSmall3", x, z, 2.4, f.rot, height=0.45)
    _obstacle(b, f, ux0 + 2.4, wall_b + 0.3, 4.8, 0.7)
    FIXTURES["vetements"].append({"id": "clothes_rack", "rotation": _use_rotation(f, 0.0, 1.0), "mesh": m,
                                  **_fixture_rect(f, ux0, wall_b, ux0 + 4.8, wall_b + 0.9)})
    frame_photo(ux0 + 2.4, wall_b + 0.02, 2.6, 0.6, 0.8)
    # Au centre du fond : panneau de lattes de bois, podium rond, deux mannequins, trois suspensions dorées, plantes.
    px = ux0 + 4.8 + 2.0
    for k in range(int(2.4 / 0.12)):
        f.box(px - 1.2 + k * 0.12, wall_b + 0.05, 0.0, (0.08, 0.08, 3.4), "boutique_wood")
    x, z = f.at(px, wall_b + 1.4)
    b.cylinder((x, z, 0.0), 1.1, 0.2, "poster_c", 32)
    b.cylinder((x, z, 0.2), 1.12, 0.03, "vip_gold", 32)
    for s_, c, dress in ((-0.4, "suit_navy", False), (0.4, "poster_c", True)):    # homme en costume, femme en robe
        mx, mz = f.at(px + s_, wall_b + 1.4)
        b.cylinder((mx, mz, 0.23), 0.05, 0.55, "rack_metal", 6)
        if dress:
            b.cylinder((mx, mz, 0.6), 0.32, 0.9, c, 12, top_radius=0.16)
        else:
            for lg in (-0.08, 0.08):
                lx_, lz_ = f.at(px + s_ + lg, wall_b + 1.4)
                b.cylinder((lx_, lz_, 0.25), 0.07, 0.8, "shop_black", 8)
            b.cylinder((mx, mz, 1.0), 0.2, 0.55, c, 10, top_radius=0.22)
        b.cylinder((mx, mz, 1.5), 0.21, 0.2, c, 10, top_radius=0.12)
        b.blob((mx, mz, 1.82), 0.11, "mannequin")
    _obstacle(b, f, px, wall_b + 1.4, 2.3, 2.3)
    for k in range(3):                                                             # suspensions dorées
        lx_, lz_ = f.at(px - 0.6 + k * 0.6, wall_b + 1.4 + (0.3 if k == 1 else -0.1))
        b.cylinder((lx_, lz_, 2.5 + 0.2 * (k % 2)), 0.01, 1.1, "shop_black", 4)
        b.cylinder((lx_, lz_, 2.3 + 0.2 * (k % 2)), 0.3, 0.2, "vip_gold", 16, top_radius=0.06)
        b.blob((lx_, lz_, 2.32 + 0.2 * (k % 2)), 0.14, "lamp", (1.0, 1.0, 0.4))
    for s_ in (-1, 1):
        x, z = f.at(px + s_ * 1.5, wall_b + 0.9)
        kenney.place(b, "furniture-kit", "pottedPlant", x, z, 0.04, f.rot, height=1.2)
    # Étagères murales de sacs et de chaussures, photo de mode, grande plante.
    sx = px + 2.6
    for r_ in range(4):
        f.box(sx, wall_b + 0.2, 0.6 + r_ * 0.45, (1.8, 0.35, 0.04), "boutique_wood")
        for j in range(4 if r_ < 2 else 3):
            if r_ < 2:
                f.box(sx - 0.6 + j * 0.4, wall_b + 0.25, 0.64 + r_ * 0.45, (0.22, 0.12, 0.1), rng.choice(("shoe_a", "shoe_b", "book_cream")))
            else:
                bx_ = sx - 0.5 + j * 0.5
                f.box(bx_, wall_b + 0.22, 0.64 + r_ * 0.45, (0.3, 0.14, 0.24), rng.choice(("shoe_a", "book_black", "book_cream", "shirt_light")))
                lettrage.stroke(b, f, bx_ - 0.08, 0.88 + r_ * 0.45, bx_ + 0.08, 0.88 + r_ * 0.45, wall_b + 0.2, 0.02, 0.1, "shoe_b")
    frame_photo(sx, wall_b + 0.02, 2.55, 0.6, 0.8)
    x, z = f.at(sx + 1.3, wall_b + 0.5)
    kenney.place(b, "furniture-kit", "pottedPlant", x, z, 0.04, f.rot, height=1.7)
    _obstacle(b, f, sx + 0.3, wall_b + 0.35, 2.8, 0.7)
    # Cabines d'essayage (fond, à droite) : trois cabines, rideaux, appliques ; on s'y change.
    cw_, cd_ = 1.2, 1.6
    cab_x0 = wall_r - 3 * cw_
    m, fm = fixture_mesh("Vetements_Cabines", f)
    fm.box(cab_x0 + 1.5 * cw_, wall_b + cd_ / 2, 2.3, (3 * cw_, cd_, 0.1), "boutique_wall")
    for k in range(4):
        fm.box(cab_x0 + k * cw_, wall_b + cd_ / 2, 0.0, (0.08, cd_, 2.3), "boutique_wall")
    for k in range(3):
        cx = cab_x0 + (k + 0.5) * cw_
        fm.box(cx, wall_b + cd_ - 0.02, 0.05, (cw_ - 0.14, 0.05, 2.15), "fitting_curtain")
        for j in range(5):
            fm.box(cx - 0.45 + j * 0.22, wall_b + cd_ + 0.01, 0.05, (0.05, 0.03, 2.15), "boutique_wood")
        fm.box(cx, wall_b + cd_ + 0.05, 2.38, (0.16, 0.08, 0.1), "lamp")
    _obstacle(b, f, cab_x0 + 1.5 * cw_, wall_b + cd_ / 2, 3 * cw_, cd_)
    FIXTURES["vetements"].append({"id": "fitting_room", "rotation": _use_rotation(f, 0.0, 1.0), "mesh": m,
                                  **_fixture_rect(f, cab_x0, wall_b, wall_r, wall_b + cd_ + 0.1)})
    ff.box(cab_x0 + 1.5 * cw_, wall_b + cd_ + 0.8, 0.063, (3 * cw_ - 0.2, 1.2, 0.006), "boutique_rug")
    # Mur de gauche : miroir en arche, photos encadrées, appliques ; coin fauteuil, guéridon, plante.
    mz = (bz0 + bz1) / 2
    f.box(wall_l + 0.03, mz + 1.2, 0.3, (0.05, 0.9, 2.0), "vip_gold")
    f.box(wall_l + 0.06, mz + 1.2, 0.36, (0.02, 0.78, 1.88), "mirror")
    for k, dz in enumerate((-2.4, -0.4, 2.8)):
        frame_photo(wall_l + 0.02, mz + dz, 1.8, 0.6, 0.8, along=False)
        x, z = f.at(wall_l + 0.08, mz + dz + 0.6)
        b.blob((x, z, 2.2), 0.07, "lamp", (1.0, 1.0, 1.4))
    x, z = f.at(wall_l + 0.75, mz - 1.3)
    kenney.place(b, "furniture-kit", "loungeChair", x, z, 0.04, f.rot + math.pi / 2, scale=1.9)
    x, z = f.at(wall_l + 0.6, mz - 2.3)
    kenney.place(b, "furniture-kit", "sideTable", x, z, 0.04, f.rot, scale=1.8)
    x, z = f.at(wall_l + 0.6, mz - 3.2)
    kenney.place(b, "furniture-kit", "pottedPlant", x, z, 0.04, f.rot, height=1.5)
    _obstacle(b, f, wall_l + 0.7, mz - 2.2, 1.4, 2.8)
    # Portants (deux rangées) et tables de présentation sur tapis.
    for k, (rx, rz) in enumerate(((x0 + 4.5, mz - 1.6), (x0 + 8.2, mz - 1.6), (x0 + 11.9, mz - 1.6),
                                  (x0 + 4.0, bz1 - 3.2), (x0 + 7.6, bz1 - 3.2))):
        rack(str(k), rx, rz)
    display_table("A", x0 + 5.5, mz + 0.9)
    display_table("B", x0 + 9.6, mz + 0.9)
    # À droite : banquette capitonnée, guéridon et bouquet, grand miroir sur pied, plante.
    rx_, rz_ = wall_r - 1.6, mz + 0.4
    ff.box(rx_, rz_, 0.062, (2.6, 1.8, 0.006), "boutique_rug")
    x, z = f.at(rx_, rz_)
    kenney.place(b, "furniture-kit", "benchCushionLow", x, z, 0.04, f.rot, scale=2.0)
    x, z = f.at(rx_ - 1.3, rz_ - 0.4)
    kenney.place(b, "furniture-kit", "sideTable", x, z, 0.04, f.rot, scale=1.6)
    b.blob((x, z, 0.95), 0.12, "sign_white")
    x, z = f.at(wall_r - 0.45, rz_ + 1.3)
    b.box((x, z, 0.0), (0.7, 0.08, 2.0), "vip_gold", f.rot + math.pi / 2)
    b.box((x, z, 0.08), (0.6, 0.1, 1.84), "mirror", f.rot + math.pi / 2)
    _obstacle(b, f, rx_, rz_ + 0.3, 2.8, 2.2)
    # Vitrine à bijoux (verre) et caisse en bois à lattes éclairées, écran, terminal, bouquet ; poteaux à cordon.
    jx, jz = 1.0, bz1 - 2.4
    f.box(jx, jz, 0.0, (0.8, 0.6, 0.8), "boutique_wood_dark")
    f.box(jx, jz, 0.8, (0.8, 0.6, 0.35), "glass_museum")
    for k in range(3):
        x, z = f.at(jx - 0.25 + k * 0.25, jz)
        b.blob((x, z, 0.86), 0.05, "vip_gold", (1.0, 1.0, 0.6))
    _obstacle(b, f, jx, jz, 0.9, 0.7)
    cx_, cz_ = x1 - 2.4, bz1 - 2.2
    f.box(cx_, cz_, 0.0, (2.6, 0.8, 1.05), "boutique_wood")
    for k in range(int(2.6 / 0.1)):
        f.box(cx_ - 1.25 + k * 0.1, cz_ + 0.41, 0.05, (0.05, 0.02, 0.95), "boutique_wood_dark")
    f.box(cx_, cz_ + 0.43, 0.02, (2.6, 0.02, 0.04), "led_warm")
    f.box(cx_, cz_, 1.05, (2.7, 0.9, 0.05), "poster_c")
    x, z = f.at(cx_ + 0.4, cz_ - 0.1)
    kenney.place(b, "furniture-kit", "computerScreen", x, z, 1.1, f.rot, scale=1.7)
    f.box(cx_ - 0.5, cz_, 1.1, (0.2, 0.25, 0.12), "shop_black")
    x, z = f.at(cx_ - 1.0, cz_)
    b.cylinder((x, z, 1.1), 0.06, 0.18, "sign_white", 10)
    for k in range(5):
        b.blob((x + 0.06 * math.cos(k * 1.3), z + 0.06 * math.sin(k * 1.3), 1.36), 0.07, "sign_white")
    _obstacle(b, f, cx_, cz_, 2.8, 1.0)
    for k in range(2):                                                             # poteaux à cordon
        x, z = f.at(cx_ - 2.2 + k * 1.2, cz_ + 1.2)
        b.cylinder((x, z, 0.0), 0.15, 0.03, "shop_black", 12)
        b.cylinder((x, z, 0.0), 0.025, 0.95, "shop_black", 6)
    # Mannequins en vitrine (deux côtés de la porte) et sacs sur socles.
    for k, c in enumerate(("suit_navy", "shirt_light", "suit_navy")):
        mx, mzz = x0 + 1.4 + k * 1.6, bz1 - 1.0
        x, z = f.at(mx, mzz)
        f.box(mx, mzz, 0.0, (0.7, 0.7, 0.2), "sign_white")
        b.cylinder((x, z, 0.2), 0.05, 0.5, "rack_metal", 6)
        b.cylinder((x, z, 0.7), 0.22, 0.85, c, 10, top_radius=0.25)
        b.blob((x, z, 1.75), 0.12, "mannequin")
        _obstacle(b, f, mx, mzz, 0.8, 0.8)
    for k in range(2):
        mx = x0 + 6.0 + k * 1.4
        f.box(mx, bz1 - 0.8, 0.0, (0.6, 0.6, 0.6), "sign_white")
        f.box(mx, bz1 - 0.8, 0.6, (0.36, 0.16, 0.28), rng.choice(("shoe_a", "book_cream")))
        _obstacle(b, f, mx, bz1 - 0.8, 0.7, 0.7)
    x, z = f.at(x1 - 1.0, bz1 - 1.0)
    b.cylinder((x, z, 0.0), 0.3, 0.2, "sign_white", 16)
    kenney.place(b, "furniture-kit", "pottedPlant", x, z, 0.2, f.rot, height=1.3)
    b.obstacle(x, z, 0.7, 0.7)

    def roof(m):
        rf = Frame(m, 0.0, 0.0, f.rot)
        rf.box(0.0, (bz0 + bz1) / 2, 3.6, (bw, bd, 0.2), "wall_shop")          # plancher de l'étage
        rf.box(0.0, (bz0 + bz1) / 2, H - 0.15, (bw + 0.2, bd + 0.2, 0.15), "shop_black")
    _roof_part("vetements", "Vetements_Toit", roof)
    b.finish(collection)


def _bookshelf(b, f, lx, lz, width, height, rng, depth=0.45, face=1, color="lib_wood"):
    """Étagère murale pleine de livres : montants, tablettes, rangées de livres aux dos colorés (hauteurs variées),
    quelques livres posés à plat ; face : +1 si les livres regardent vers +lz."""
    f.rbox(lx, lz - face * 0.02, 0.0, (width - 0.04, depth - 0.04, 0.08), "relief_dark" if "relief_dark" in PALETTE else color, 0.008)   # plinthe en retrait
    for e in (-width / 2 + 0.03, width / 2 - 0.03):
        f.rbox(lx + e, lz, 0.0, (0.05, depth, height), color, 0.01)
    f.box(lx, lz - face * (depth / 2 - 0.02), 0.0, (width, 0.03, height), color)            # fond
    f.rbox(lx, lz + face * 0.01, height, (width + 0.04, depth + 0.02, 0.05), color, 0.015)   # corniche
    shelves = 5
    for k in range(shelves + 1):
        y = 0.08 + k * (height - 0.1) / shelves
        f.rbox(lx, lz, y, (width - 0.06, depth, 0.03), color, 0.006)
        if k == shelves:
            break
        x = lx - width / 2 + 0.07
        room = (height - 0.1) / shelves - 0.05
        while x < lx + width / 2 - 0.1:
            if rng.random() < 0.08:                                           # pile de livres couchés
                for j in range(rng.randint(2, 4)):
                    f.box(x + 0.12, lz + face * 0.03, y + 0.03 + j * 0.045, (0.22, 0.28, 0.04), rng.choice(BOOKS))
                x += 0.27
                continue
            w = rng.uniform(0.03, 0.06)
            h = rng.uniform(0.6, 0.95) * room
            f.box(x + w / 2, lz + face * 0.03, y + 0.03, (w - 0.005, 0.3, h), rng.choice(BOOKS))
            x += w


BOOKS = ("book_red", "book_blue", "book_green", "book_yellow", "book_cream", "book_navy", "book_orange", "book_teal",
         "book_purple", "book_black")


def _book_table(b, f, lx, lz, rng):
    """Table de présentation : piles de livres et de cahiers, présentoir incliné."""
    f.rbox(lx, lz, 0.72, (1.8, 0.9, 0.06), "lib_wood", 0.02)                      # plateau
    f.rbox(lx, lz, 0.12, (1.7, 0.8, 0.03), "lib_wood", 0.01)                      # tablette basse
    for s1 in (-0.84, 0.84):
        for s2 in (-0.39, 0.39):
            f.cylinder(lx + s1, lz + s2, 0.0, 0.025, 0.72, "lib_wood", 12)
    for i in range(4):
        for j in range(2):
            y = 0.78
            for _ in range(rng.randint(2, 6)):
                f.box(lx - 0.66 + i * 0.44, lz - 0.2 + j * 0.4, y, (0.32, 0.26, 0.035), rng.choice(BOOKS))
                y += 0.035


def librairie(collection, lot, city):
    """Librairie-papeterie : bandeau bleu « LIBRAIRIE PAPETERIE » et pastille blanche (livre ouvert, sans marque),
    bandeau jaune « LIVRES - FOURNITURES », trois travées vitrées entre poteaux bleus, affiches de livres et de
    fournitures, porte vitrée au centre, chevalet bleu sur le trottoir carrelé ; étage enduit beige à garde-corps.
    Intérieur : murs couverts d'étagères de livres, tables de présentation, rayon papeterie (cahiers, stylos,
    cartables), comptoir avec ordinateur, coin lecture (fauteuils, tapis, plante). Étage et toit : morceau à part."""
    import bpy

    from .common import MeshBuilder
    from . import kenney
    b = PlaceBuilder("Librairie")
    rng = rng_for(84)
    f, ff, L, Dp = _frame(b, lot, city)
    hl, hd = L / 2 - 0.3, Dp / 2 - 0.3
    coll = bpy.data.collections.new("Lieu_librairie_morceaux")
    bpy.context.scene.collection.children.link(coll)
    GATES["librairie"] = []
    FIXTURES["librairie"] = []
    bw = min(L - 1.0, 12.0)
    zf = hd - 3.2                      # façade (trottoir devant)
    bd = min(zf + hd - 0.6, 13.0)      # aussi profond que la parcelle le permet
    zb = zf - bd
    x0, x1 = -bw / 2, bw / 2
    H1, H = 3.6, 7.0
    wt = 0.22
    # Sol : trottoir carrelé (carreaux beige rosé à joints) devant, cour enherbée derrière.
    ff.box(0.0, 0.0, 0.03, (L - 0.2, Dp - 0.2, 0.02), "lawn")
    ff.box(0.0, (zf + hd) / 2 + 0.1, 0.034, (L - 0.2, hd - zf + 0.2, 0.02), "lib_tile")
    k = zf
    while k < hd:
        ff.box(0.0, k, 0.055, (L - 0.3, 0.02, 0.002), "lib_tile_joint")
        k += 0.4
    k = -hl
    while k < hl:
        ff.box(k, (zf + hd) / 2, 0.055, (0.02, hd - zf, 0.002), "lib_tile_joint")
        k += 0.4
    # ------------------------------------------------ rez-de-chaussée : murs, sol
    f.box(0.0, zb + wt / 2, 0.0, (bw, wt, H1), "lib_wall")
    _obstacle(b, f, 0.0, zb + wt / 2, bw, 0.4)
    for xx in (x0 + wt / 2, x1 - wt / 2):
        f.box(xx, (zb + zf) / 2, 0.0, (wt, bd, H1), "lib_wall")
        _obstacle(b, f, xx, (zb + zf) / 2, 0.4, bd)
    ff.box(0.0, (zb + zf) / 2, 0.038, (bw - 2 * wt, bd - wt, 0.02), "lib_floor")
    for k in range(1, int(bw / 0.6)):                                            # lames du parquet
        ff.box(x0 + k * 0.6, (zb + zf) / 2, 0.059, (0.012, bd - wt, 0.002), "lib_floor_joint")
    # ------------------------------------------------ façade : poteaux bleus, trois travées vitrées, porte au centre
    bay = bw / 3
    door_w = 1.6
    for xx in (x0, x0 + bay, x1 - bay, x1):
        f.box(xx, zf, 0.0, (0.35, 0.4, H1), "lib_blue")
        _obstacle(b, f, xx, zf, 0.5, 0.5)
    f.box(0.0, zf + 0.05, 0.0, (bw, 0.3, 0.2), "lib_blue")                       # soubassement
    for side in (-1, 1):                                                          # vitrines latérales
        cx = side * (bw / 2 - bay / 2)
        f.box(cx, zf - 0.05, 0.2, (bay - 0.35, 0.05, H1 - 1.3), "lib_glass")
        _obstacle(b, f, cx, zf, bay, 0.4)
        # Affiches : livres de toutes les couleurs, cahiers, stylos (comme sur la photo), sans marque.
        f.box(cx, zf, 0.35, (bay - 0.6, 0.03, 1.9), "lib_poster")
        for j in range(9):
            px = cx - (bay - 0.9) / 2 + j * (bay - 0.9) / 8
            h = rng.uniform(0.45, 0.9)
            x_, z_ = f.at(px, zf + 0.02)
            b.box((x_, z_, 0.55), (0.18, 0.02, h), rng.choice(BOOKS), f.rot + rng.uniform(-0.25, 0.25))
        for j in range(6):
            lettrage.stroke(b, f, cx - 0.9 + j * 0.35, 1.55, cx - 0.75 + j * 0.35, 2.05, zf + 0.03, 0.05, 0.015,
                            rng.choice(("book_red", "book_blue", "book_yellow", "book_green")))
        lettrage.text(b, f, cx, zf + 0.03, 1.75 + 0.45, "RENTRÉE" if side < 0 else "LECTURE", 0.18, "lib_blue", 0.015)
    # Porte vitrée (deux battants à part, s'ouvrent vers l'intérieur) et imposte.
    f.box(0.0, zf - 0.05, 2.5, (bay - 0.35, 0.05, H1 - 2.5 - 1.1), "lib_glass")
    for s_, name in ((-1, "porte_gauche"), (1, "porte_droite")):
        leaf = MeshBuilder("Librairie_" + name)
        lf = Frame(leaf, 0.0, 0.0, f.rot)
        hinge_l = s_ * door_w / 2
        mid = hinge_l - s_ * door_w / 4
        lf.box(mid, zf - 0.05, 0.2, (door_w / 2 - 0.04, 0.05, 2.3), "lib_glass")
        for y in (0.2, 2.44):
            lf.box(mid, zf - 0.05, y, (door_w / 2 - 0.04, 0.07, 0.06), "lib_blue")
        lf.box(hinge_l - s_ * 0.04, zf - 0.05, 0.2, (0.06, 0.07, 2.3), "lib_blue")
        lf.box(hinge_l - s_ * (door_w / 2 - 0.12), zf + 0.02, 1.0, (0.04, 0.05, 0.5), "rack_metal")
        gx, gz = f.at(0.0, zf)
        inward = (f.at(0.0, zf - 1.0)[0] - gx, f.at(0.0, zf - 1.0)[1] - gz)
        hinge, swing = _swing_toward(f, hinge_l, zf - 0.05, s_, inward)
        GATES["librairie"].append({"obj": leaf.finish(coll), "name": name, "hinge": hinge, "swing": swing,
                                   "near": (gx + lot["w"] / 2, gz + lot["d"] / 2), "radius": 2.0})
    for side in (-1, 1):                                                          # pans de la travée centrale
        w = (bay - 0.35 - door_w) / 2
        if w > 0.05:
            cx = side * (door_w / 2 + w / 2)
            f.box(cx, zf - 0.05, 0.2, (w, 0.05, 2.3), "lib_glass")
            _obstacle(b, f, cx, zf, w, 0.4)
    # Bandeau rouge du groupe RedBird (« BIBLIOTHÈQUE ROUGE », pastille blanche au livre ouvert), liseré, bandeau jaune.
    f.box(0.0, zf + 0.15, H1 - 1.1, (bw + 0.3, 0.3, 1.1), "deco_red")
    lettrage.text(b, f, -1.2, zf + 0.3, H1 - 0.72, "BIBLIOTHÈQUE ROUGE", 0.42, "sign_white", 0.04, 0.15)
    x_, z_ = f.at(x1 - 1.0, zf + 0.31)
    m = Matrix.Translation(to_blender(x_, z_, H1 - 0.55)) @ Matrix.Rotation(f.rot, 4, "Z") @ Matrix.Rotation(math.pi / 2, 4, "X")
    from .common import _cone
    b._template(_cone(24, 0.42, 0.42, 0.04), m, "sign_white")
    for s_ in (-1, 1):                                                            # livre ouvert stylisé (bleu)
        lettrage.stroke(b, f, x1 - 1.0, H1 - 0.75, x1 - 1.0 + s_ * 0.26, H1 - 0.62, zf + 0.33, 0.05, 0.02, "deco_red")
        lettrage.stroke(b, f, x1 - 1.0 + s_ * 0.26, H1 - 0.62, x1 - 1.0 + s_ * 0.26, H1 - 0.38, zf + 0.33, 0.05, 0.02, "lib_blue")
        lettrage.stroke(b, f, x1 - 1.0, H1 - 0.5, x1 - 1.0 + s_ * 0.26, H1 - 0.38, zf + 0.33, 0.05, 0.02, "lib_blue")
    lettrage.stroke(b, f, x1 - 1.0, H1 - 0.75, x1 - 1.0, H1 - 0.5, zf + 0.33, 0.05, 0.02, "lib_blue")
    f.box(0.0, zf + 0.31, H1 - 1.08, (bw + 0.3, 0.02, 0.05), "sign_white")
    for side in (-1, 1):                                                          # bandeaux jaunes (deux travées)
        cx = side * (bw / 2 - bay / 2)
        f.box(cx, zf + 0.22, H1 - 1.55, (bay - 0.5, 0.04, 0.4), "lib_yellow")
        lettrage.text(b, f, cx, zf + 0.25, H1 - 1.45, "LIVRES - FOURNITURES" if side < 0 else "OUVERT 7J/7", 0.16, "lib_blue", 0.015)
    # Chevalet bleu sur le trottoir (affiches des deux côtés).
    cx_, cz_ = x1 - 1.2, zf + 1.6
    for s_ in (-1, 1):
        x_, z_ = f.at(cx_, cz_ + s_ * 0.18)
        m = Matrix.Translation(to_blender(x_, z_, 0.62)) @ Matrix.Rotation(f.rot, 4, "Z") @ Matrix.Rotation(s_ * 0.28, 4, "X") \
            @ Matrix.Diagonal((0.7, 0.04, 1.25, 1.0))
        b._template(_CUBE, m, "lib_blue")
        x_, z_ = f.at(cx_, cz_ + s_ * 0.21)
        m = Matrix.Translation(to_blender(x_, z_, 0.66)) @ Matrix.Rotation(f.rot, 4, "Z") @ Matrix.Rotation(s_ * 0.28, 4, "X") \
            @ Matrix.Diagonal((0.56, 0.02, 1.0, 1.0))
        b._template(_CUBE, m, "lib_poster")
    _obstacle(b, f, cx_, cz_, 0.9, 0.7)
    # ------------------------------------------------ intérieur
    # Étagères pleines sur les murs (fond et côtés), avec rayons de couleur.
    n_back = int((bw - 1.0) / 1.2)
    m, fm = fixture_mesh("Librairie_Etageres_Fond", f)                         # chaque mur d'étagères : un élément
    for k in range(n_back):
        _bookshelf(m, fm, x0 + 0.6 + 0.6 + k * 1.2, zb + 0.45, 1.15, 2.3, rng)
    _obstacle(b, f, 0.0, zb + 0.45, bw - 0.6, 0.6)
    FIXTURES["librairie"].append({"id": "book_shelf", "rotation": _use_rotation(f, 0.0, 1.0), "mesh": m,
                                  **_fixture_rect(f, x0 + 0.5, zb + 0.15, x1 - 0.5, zb + 1.05)})
    n_side = int((bd - 4.5) / 1.2)
    for side in (-1, 1):
        if n_side < 1:
            break
        sx = side * (bw / 2 - 0.45)
        m, _ = fixture_mesh("Librairie_Etageres_%s" % ("Gauche" if side < 0 else "Droite"), f)
        for k in range(n_side):
            sz = zb + 1.6 + k * 1.2
            fr = Frame(m, *f.at(sx, sz), f.rot - side * math.pi / 2)       # repère tourné : livres vers la salle
            _bookshelf(m, fr, 0.0, 0.0, 1.15, 2.3, rng)
        z0_, z1_ = zb + 1.0, zb + 1.6 + (n_side - 1) * 1.2 + 0.6
        _obstacle(b, f, sx, (z0_ + z1_) / 2, 0.6, z1_ - z0_)
        FIXTURES["librairie"].append({"id": "book_shelf", "rotation": _use_rotation(f, -float(side), 0.0), "mesh": m,
                                      **_fixture_rect(f, sx - 0.45, z0_, sx + 0.45, z1_)})
    # Tables de présentation au centre.
    for k, (tx, tz) in enumerate(((-1.6, zb + 3.2), (1.6, zb + 3.2), (0.0, min(zb + 5.6, zf - 3.0)))):
        m, fm = fixture_mesh("Librairie_Table_%d" % k, f)
        _book_table(m, fm, tx, tz, rng)
        FIXTURES["librairie"].append({"id": "book_table", "rotation": _use_rotation(f, 0.0, 1.0), "mesh": m,
                                      **_fixture_rect(f, tx - 0.95, tz - 0.5, tx + 0.95, tz + 0.5)})
    # Rayon papeterie près de l'entrée : cahiers en éventail, pots de stylos, cartables suspendus.
    px, pz = x0 + 1.4, zf - 1.6
    f.box(px, pz, 0.0, (1.6, 0.7, 1.0), "lib_wood")
    for i in range(6):
        f.box(px - 0.65 + i * 0.26, pz, 1.0, (0.22, 0.32, 0.02 + 0.01 * (i % 3)), rng.choice(BOOKS))
    for i in range(3):
        x_, z_ = f.at(px - 0.5 + i * 0.5, pz + 0.2)
        b.cylinder((x_, z_, 1.0), 0.07, 0.14, "lib_blue", 10)
        for j in range(5):
            b.cylinder((x_ + 0.03 * math.cos(j * 1.3), z_ + 0.03 * math.sin(j * 1.3), 1.1), 0.007, 0.16,
                       rng.choice(("book_red", "book_blue", "book_black", "book_green")), 5)
    for i, c in enumerate(("book_red", "book_blue", "book_purple")):            # cartables accrochés
        f.box(x0 + 0.3, zf - 0.6 - i * 0.5, 1.2, (0.14, 0.42, 0.5), c)
        f.box(x0 + 0.38, zf - 0.6 - i * 0.5, 1.3, (0.03, 0.32, 0.25), "book_black")
    _obstacle(b, f, px, pz, 1.7, 0.8)
    # Comptoir et ordinateur (Kenney), chaise de bureau.
    cx_, cz_ = x1 - 1.6, zf - 1.7
    f.box(cx_, cz_, 0.0, (2.0, 0.7, 1.0), "lib_blue")
    f.box(cx_, cz_, 1.0, (2.1, 0.8, 0.05), "lib_wood")
    x_, z_ = f.at(cx_ + 0.3, cz_ - 0.05)
    kenney.place(b, "furniture-kit", "computerScreen", x_, z_, 1.05, f.rot + math.pi, height=0.42)
    x_, z_ = f.at(cx_ - 0.5, cz_ + 0.1)
    kenney.place(b, "furniture-kit", "books", x_, z_, 1.05, f.rot, height=0.2)
    x_, z_ = f.at(cx_, cz_ - 0.9)
    kenney.place(b, "furniture-kit", "chairDesk", x_, z_, 0.04, f.rot + math.pi, height=0.95)
    _obstacle(b, f, cx_, cz_, 2.2, 0.9)
    # Coin lecture : tapis, deux fauteuils, lampadaire, plante (Kenney).
    rx, rz = x1 - 2.0, zb + 2.3
    x_, z_ = f.at(rx, rz)
    kenney.place(b, "furniture-kit", "rugRound", x_, z_, 0.04, f.rot, scale=2.4)
    for s_ in (-1, 1):
        x_, z_ = f.at(rx + s_ * 0.7, rz)
        kenney.place(b, "furniture-kit", "loungeChair", x_, z_, 0.04, f.rot - s_ * math.pi / 2, height=0.9)   # face à face
    x_, z_ = f.at(rx, rz - 0.8)
    kenney.place(b, "furniture-kit", "lampRoundFloor", x_, z_, 0.04, f.rot, height=1.6)
    for lx, lz in ((x0 + 0.6, zf - 0.5), (x1 - 0.5, zb + 2.1)):
        x_, z_ = f.at(lx, lz)
        kenney.place(b, "furniture-kit", "pottedPlant", x_, z_, 0.04, f.rot, height=1.1)
        b.obstacle(x_, z_, 0.6, 0.6)
    # ------------------------------------------------ étage (enduit beige, fenêtres, garde-corps) et toit : à part
    up = MeshBuilder("Librairie_Etage")
    uf = Frame(up, 0.0, 0.0, f.rot)
    for k in range(3):                                                            # plafonniers
        uf.box(0.0, zb + 2.0 + k * (bd - 4.0) / 2, H1 - 0.1, (2.4, 0.3, 0.05), "lamp")
    uf.box(0.0, (zb + zf) / 2, H1, (bw, bd, 0.2), "lib_wall")                    # plancher
    uf.box(0.0, zb + wt / 2, H1, (bw, wt, H - H1), "lib_upper")
    for xx in (x0 + wt / 2, x1 - wt / 2):
        uf.box(xx, (zb + zf) / 2, H1, (wt, bd, H - H1), "lib_upper")
    for k in range(3):                                                            # façade de l'étage : fenêtres
        cx = x0 + bay / 2 + k * bay
        uf.box(cx, zf - 0.3, H1, (bay, wt, H - H1), "lib_upper")
        uf.box(cx, zf - 0.17, H1 + 0.8, (1.4, 0.03, 1.7), "lib_glass")
        uf.box(cx, zf - 0.15, H1 + 0.8, (0.05, 0.04, 1.7), "sign_white")
        uf.box(cx, zf - 0.15, H1 + 1.6, (1.4, 0.04, 0.05), "sign_white")
    uf.box(0.0, zf + 0.15, H1, (bw + 0.3, 0.5, 0.12), "lib_upper")              # balcon filant
    for k in range(int(bw / 0.15)):
        uf.box(x0 + 0.07 + k * 0.15, zf + 0.36, H1 + 0.12, (0.025, 0.025, 0.9), "rack_metal")
    uf.box(0.0, zf + 0.36, H1 + 1.02, (bw + 0.3, 0.05, 0.05), "rack_metal")
    uf.box(0.0, (zb + zf) / 2, H, (bw + 0.3, bd + 0.3, 0.2), "lib_upper")        # toit-terrasse, acrotère
    GATES["librairie"].append({"obj": up.finish(coll), "name": "etage", "side": "roof"})
    b.finish(collection)


def meubles(collection, lot, city):
    """Magasin de meubles et décoration : bâtiment à étage aux ailes gris anthracite cerclées de bandeaux blancs,
    fenêtres sombres à cadres blancs, grand portique rouge au centre qui dépasse du toit (enseigne « MEUBLES - DÉCO »,
    sans marque), entrée vitrée sous auvent blanc ; cour pavée, clôture à barreaux noirs sur muret, piliers à globes
    lumineux, palmier. Intérieur : showroom de vignettes meublées (objets Kenney, CC0) — salon, salle à manger, cuisine,
    chambre, bureau — et caisse. L'étage et le toit sont un morceau à part (masqué en vue coupée)."""
    import bpy

    from .common import MeshBuilder, _cone
    from . import kenney
    b = PlaceBuilder("Meubles_Deco")
    rng = rng_for(85)
    f, ff, L, Dp = _frame(b, lot, city)
    hl, hd = L / 2 - 0.3, Dp / 2 - 0.3
    coll = bpy.data.collections.new("Lieu_meubles_morceaux")
    bpy.context.scene.collection.children.link(coll)
    GATES["meubles"] = []
    FIXTURES["meubles"] = []
    bw = min(L - 3.0, 18.0)
    zf = hd - 4.0
    bd = min(zf + hd - 0.6, 12.0)
    zb = zf - bd
    x0, x1 = -bw / 2, bw / 2
    H1, H = 3.8, 7.6
    wt = 0.25
    pw = 4.6                                   # largeur du portique rouge
    K = 2.0                                    # échelle des meubles Kenney (kit mobilier : 1 unité = 2 m)

    current = [b]                              # maillage où vont les meubles (celui de la vignette en cours)

    def kplace(name, lx, lz, face="+z", y=0.04, scale=K):
        """Meuble Kenney posé dans le repère tourné vers la rue ; face : côté vers lequel il est tourné."""
        extra = {"+z": 0.0, "-z": math.pi, "+x": math.pi / 2, "-x": -math.pi / 2}[face]
        x_, z_ = f.at(lx, lz)
        return kenney.place(current[0], "furniture-kit", name, x_, z_, y, f.rot + extra, scale=scale)

    def ksize(name, face="+z", scale=K):
        """Emprise (le long de lx, le long de lz) du meuble une fois tourné."""
        dims = kenney.size("furniture-kit", name) * scale
        return (dims.x, dims.y) if face in ("+z", "-z") else (dims.y, dims.x)

    def vignette(name):
        """Commence une vignette : ses meubles vont dans un maillage à part (contour au survol)."""
        m, _ = fixture_mesh("Meubles_" + name, f)
        current[0] = m
        return m

    def display(m, lx0, lz0, lx1, lz1, toward):
        FIXTURES["meubles"].append({"id": "showroom_display", "rotation": _use_rotation(f, *toward), "mesh": m,
                                    **_fixture_rect(f, lx0, lz0, lx1, lz1)})
        current[0] = b
    # ------------------------------------------------ cour : pavés gris clair, pelouse au fond
    # Pavés partout autour du magasin (cour, côtés, arrière), en quinconce.
    ff.box(0.0, 0.0, 0.034, (L - 0.2, Dp - 0.2, 0.02), "deco_paving")
    k = -hd + 0.3
    row = 0
    while k < hd:
        x = -hl + (0.3 if row % 2 else 0.0)
        while x < hl:
            ff.box(x, k, 0.055, (0.58, 0.015, 0.002), "deco_paving_joint")
            ff.box(x + 0.3, k + 0.15, 0.055, (0.015, 0.3, 0.002), "deco_paving_joint")
            x += 0.6
        k += 0.3
        row += 1
    # Clôture sur la rue : muret blanc, barreaux noirs, portail ouvert au centre entre deux piliers à globes.
    gate = 4.0
    for s_ in (-1, 1):
        a0, a1 = s_ * gate / 2, s_ * hl
        c, w = (a0 + a1) / 2, abs(a1 - a0)
        f.box(c, hd, 0.0, (w, 0.3, 0.6), "deco_white")
        for j in range(int(w / 0.14)):
            f.box(min(a0, a1) + 0.07 + j * 0.14, hd, 0.6, (0.03, 0.03, 1.4), "fence_black")
        f.box(c, hd, 1.98, (w, 0.05, 0.05), "fence_black")
        _obstacle(b, f, c, hd, w, 0.5)
        px = s_ * (gate / 2 + 0.25)                                                # piliers et globes
        f.box(px, hd, 0.0, (0.5, 0.5, 2.2), "deco_white")
        x_, z_ = f.at(px, hd)
        b.cylinder((x_, z_, 2.2), 0.12, 0.15, "fence_black", 10)
        b.blob((x_, z_, 2.6), 0.28, "lamp")
    # Clôture sur les côtés et à l'arrière : même muret blanc et barreaux noirs, piliers à globe tous les 3 m.
    for (u0, v0), (u1, v1) in (((-hl, -hd), (hl, -hd)), ((-hl, -hd), (-hl, hd)), ((hl, -hd), (hl, hd))):
        along_u = abs(u1 - u0) > abs(v1 - v0)
        length = abs(u1 - u0) if along_u else abs(v1 - v0)
        cu, cv = (u0 + u1) / 2, (v0 + v1) / 2
        f.box(cu, cv, 0.0, (length, 0.3, 0.6) if along_u else (0.3, length, 0.6), "deco_white")
        _obstacle(b, f, cu, cv, length if along_u else 0.5, 0.5 if along_u else length)
        for j in range(int(length / 0.14)):
            t = (j + 0.5) / int(length / 0.14)
            f.box(u0 + (u1 - u0) * t, v0 + (v1 - v0) * t, 0.6, (0.03, 0.03, 1.4), "fence_black")
        f.box(cu, cv, 1.98, (length, 0.05, 0.05) if along_u else (0.05, length, 0.05), "fence_black")
        n = max(1, int(length / 3.0))
        for q in range(n + 1):
            pu, pv = u0 + (u1 - u0) * q / n, v0 + (v1 - v0) * q / n
            f.box(pu, pv, 0.0, (0.45, 0.45, 2.1), "deco_white")
            x_, z_ = f.at(pu, pv)
            b.blob((x_, z_, 2.35), 0.2, "lamp")
    x_, z_ = f.at(-hl + 1.2, zf + 1.4)
    add_palm(b, x_, z_, 1.15, rng)
    b.obstacle(x_, z_, 0.8, 0.8)
    for lx in (x0 + 2.5, x1 - 2.5):                                               # globes sur poteaux dans la cour
        x_, z_ = f.at(lx, zf + 2.2)
        b.cylinder((x_, z_, 0.0), 0.06, 2.6, "fence_black", 8)
        b.blob((x_, z_, 2.85), 0.25, "lamp")
        b.obstacle(x_, z_, 0.4, 0.4)
    # ------------------------------------------------ rez-de-chaussée : murs, sol du showroom
    f.box(0.0, zb + wt / 2, 0.0, (bw, wt, H1), "deco_grey")
    _obstacle(b, f, 0.0, zb + wt / 2, bw, 0.4)
    for xx in (x0 + wt / 2, x1 - wt / 2):
        f.box(xx, (zb + zf) / 2, 0.0, (wt, bd, H1), "deco_grey")
        _obstacle(b, f, xx, (zb + zf) / 2, 0.4, bd)
    ff.box(0.0, (zb + zf) / 2, 0.036, (bw - 2 * wt, bd - wt, 0.02), "deco_floor")
    for k in range(1, int(bw / 0.8)):                                             # grandes dalles claires
        ff.box(x0 + k * 0.8, (zb + zf) / 2, 0.057, (0.01, bd - wt, 0.002), "deco_floor_joint")
    for k in range(1, int(bd / 0.8)):
        ff.box(0.0, zb + k * 0.8, 0.057, (bw - 2 * wt, 0.01, 0.002), "deco_floor_joint")
    # Façade du rez-de-chaussée : ailes grises à fenêtres, portique rouge et entrée vitrée.
    for s_ in (-1, 1):
        a0, a1 = s_ * pw / 2, s_ * bw / 2
        c, w = (a0 + a1) / 2, abs(a1 - a0)
        f.box(c, zf - wt / 2, 0.0, (w, wt, H1), "deco_grey")
        _obstacle(b, f, c, zf - wt / 2, w, 0.4)
        n = max(1, int(w / 2.2))
        for j in range(n):                                                         # fenêtres à cadre blanc
            wx = min(a0, a1) + (j + 0.5) * w / n
            f.box(wx, zf + 0.01, 0.9, (1.3, 0.04, 2.0), "deco_white")
            f.box(wx, zf + 0.03, 0.98, (1.14, 0.03, 1.84), "deco_glass")
            f.box(wx, zf + 0.05, 0.98, (0.04, 0.02, 1.84), "deco_white")
        f.box(c, zf + 0.02, H1 - 0.25, (w, 0.1, 0.25), "deco_white")              # bandeau d'étage
    # Portique rouge : deux piles, linteau ; entrée vitrée encadrée de blanc, auvent blanc.
    for s_ in (-1, 1):
        f.box(s_ * (pw / 2 - 0.3), zf + 0.1, 0.0, (0.6, 0.6, H1), "deco_red")
        _obstacle(b, f, s_ * (pw / 2 - 0.3), zf + 0.1, 0.7, 0.7)
    door_w = 2.2
    for s_ in (-1, 1):                                                             # vitrages fixes de part et d'autre
        w = (pw - 1.2 - door_w) / 2
        f.box(s_ * (door_w / 2 + w / 2), zf - 0.05, 0.0, (w, 0.06, 2.6), "deco_glass")
        _obstacle(b, f, s_ * (door_w / 2 + w / 2), zf - 0.05, w, 0.3)
    f.box(0.0, zf - 0.05, 2.6, (pw - 1.2, 0.06, H1 - 2.6), "deco_glass")
    for xx in (-(pw / 2 - 0.6), -door_w / 2, door_w / 2, pw / 2 - 0.6):
        f.box(xx, zf - 0.02, 0.0, (0.08, 0.1, H1), "deco_white")
    f.box(0.0, zf - 0.02, 2.6, (pw - 1.2, 0.1, 0.08), "deco_white")
    f.box(0.0, zf + 0.9, 2.75, (pw + 0.4, 1.8, 0.14), "deco_white")               # auvent
    for s_, name in ((-1, "porte_gauche"), (1, "porte_droite")):                   # portes vitrées (à part)
        leaf = MeshBuilder("Meubles_" + name)
        lf = Frame(leaf, 0.0, 0.0, f.rot)
        hinge_l = s_ * door_w / 2
        mid = hinge_l - s_ * door_w / 4
        lf.box(mid, zf - 0.05, 0.0, (door_w / 2 - 0.04, 0.05, 2.55), "deco_glass")
        lf.box(hinge_l - s_ * 0.03, zf - 0.05, 0.0, (0.06, 0.07, 2.55), "deco_white")
        lf.box(hinge_l - s_ * (door_w / 2 - 0.15), zf + 0.02, 0.8, (0.04, 0.06, 1.1), "rack_metal")
        gx, gz = f.at(0.0, zf)
        inward = (f.at(0.0, zf - 1.0)[0] - gx, f.at(0.0, zf - 1.0)[1] - gz)
        hinge, swing = _swing_toward(f, hinge_l, zf - 0.05, s_, inward)
        GATES["meubles"].append({"obj": leaf.finish(coll), "name": name, "hinge": hinge, "swing": swing,
                                 "near": (gx + lot["w"] / 2, gz + lot["d"] / 2), "radius": 2.2})
    # ------------------------------------------------ showroom (meubles Kenney), par vignettes bien séparées
    # Chaque vignette a sa zone ; les meubles du fond sont adossés au mur (pas collés dedans), un passage d'au moins
    # 1,2 m entre deux vignettes et autour de l'allée centrale.
    aisle = 1.3                                        # demi-largeur de l'allée centrale libre depuis l'entrée
    wall_b = zb + wt + 0.05                            # nu intérieur du mur du fond
    wall_l, wall_r = x0 + wt + 0.05, x1 - wt - 0.05    # nus intérieurs des murs latéraux
    # Cuisine d'exposition (mur du fond, au centre) : frigo, évier, tiroirs, cuisinière ; meubles hauts au-dessus.
    m = vignette("Cuisine")
    names = ("kitchenFridgeLarge", "kitchenSink", "kitchenCabinetDrawer", "kitchenStove", "kitchenCabinet")
    total = sum(ksize(n)[0] for n in names)
    kx0 = -total / 2
    kx = kx0
    depth_k = max(ksize(n)[1] for n in names)
    for name in names:
        w_, d_ = ksize(name)
        kplace(name, kx + w_ / 2, wall_b + d_ / 2, "+z")
        if name not in ("kitchenFridgeLarge", "kitchenStove"):
            kplace("kitchenCabinetUpper", kx + w_ / 2, wall_b + ksize("kitchenCabinetUpper")[1] / 2, "+z", y=1.55)
        kx += w_
    _obstacle(b, f, 0.0, wall_b + depth_k / 2, total, depth_k)
    display(m, kx0, wall_b, kx, wall_b + depth_k + 0.1, (0.0, 1.0))
    # Chambre (fond, à droite) : lit double tête au mur, chevets de part et d'autre, lampes, tapis, armoire au mur.
    m = vignette("Chambre")
    bw_, bl_ = ksize("bedDouble")
    nw_, nd_ = ksize("cabinetBedDrawerTable")
    sx = wall_r - 0.5 - nw_ - 0.08 - bw_ / 2                                      # près du mur de droite
    if sx - bw_ / 2 - nw_ - 0.08 < kx + 1.2:                                       # sinon : au milieu de l'espace libre
        sx = (kx + 1.2 + wall_r - 0.3) / 2
    kplace("rugRounded", sx, wall_b + bl_ * 0.65, scale=K * 1.3)
    kplace("bedDouble", sx, wall_b + bl_ / 2, "+z")
    for s_ in (-1, 1):
        nx = sx + s_ * (bw_ / 2 + nw_ / 2 + 0.08)
        kplace("cabinetBedDrawerTable", nx, wall_b + nd_ / 2, "+z")
        kplace("lampRoundTable", nx, wall_b + nd_ / 2, y=0.04 + 0.55)
    aw_, ad_ = ksize("bookcaseClosedDoors", "-x")
    az = wall_b + bl_ + 1.2 + ad_ / 2
    kplace("bookcaseClosedDoors", wall_r - aw_ / 2, az, "-x")
    _obstacle(b, f, sx, wall_b + bl_ / 2, bw_ + 2 * nw_ + 0.2, bl_)
    _obstacle(b, f, wall_r - aw_ / 2, az, aw_, ad_)
    display(m, sx - bw_ / 2 - nw_ - 0.1, wall_b, sx + bw_ / 2 + nw_ + 0.1, wall_b + bl_ + 0.1, (0.0, 1.0))
    # Salle à manger (fond, à gauche) : buffet adossé au mur, table et quatre chaises bien dégagées, tapis.
    m = vignette("Salle_a_manger")
    tw_, td_ = ksize("table")
    cw2, cd2 = ksize("chairCushion")
    sx = wall_l + 0.6 + cd2 + tw_ / 2
    bw2, bd2 = ksize("bookcaseClosedWide")
    kplace("bookcaseClosedWide", sx, wall_b + bd2 / 2, "+z")
    sz = wall_b + bd2 + 1.0 + cd2 + td_ / 2
    kplace("rugSquare", sx, sz, scale=K * 1.3)
    kplace("table", sx, sz)
    for dx, dz, face in ((-(tw_ / 2 + cd2 / 2), 0.0, "+x"), (tw_ / 2 + cd2 / 2, 0.0, "-x"),
                         (0.0, td_ / 2 + cd2 / 2, "-z"), (0.0, -(td_ / 2 + cd2 / 2), "+z")):
        kplace("chairCushion", sx + dx, sz + dz, face)
    _obstacle(b, f, sx, wall_b + bd2 / 2, bw2, bd2)
    _obstacle(b, f, sx, sz, tw_ + 2 * cd2, td_ + 2 * cd2)
    display(m, sx - tw_ / 2 - cd2, sz - td_ / 2 - cd2, sx + tw_ / 2 + cd2, sz + td_ / 2 + cd2, (1.0, 0.0))
    # Salon (devant, à gauche) : tapis, canapé, fauteuil, table basse, meuble télé, lampadaire, plante.
    m = vignette("Salon")
    sx, sz = (wall_l - aisle) / 2 - 0.6, zf - 3.6
    sw_, sd_ = ksize("loungeSofa", "-z")
    kplace("rugRectangle", sx, sz, scale=K * 1.3)
    kplace("loungeSofa", sx, sz + 1.1, "-z")
    kplace("tableCoffee", sx, sz)
    kplace("cabinetTelevision", sx, sz - 1.5, "+z")
    kplace("televisionModern", sx, sz - 1.5, "+z", y=0.04 + 0.5)
    kplace("loungeChair", sx + sw_ / 2 + 0.7, sz, "-x")
    kplace("lampRoundFloor", sx - sw_ / 2 - 0.4, sz + 1.1)
    kplace("pottedPlant", sx - sw_ / 2 - 0.4, sz - 1.5)
    _obstacle(b, f, sx, sz, sw_ + 1.6, 3.4)
    display(m, sx - sw_ / 2 - 0.7, sz - 1.9, sx + sw_ / 2 + 1.1, sz + 1.6, (1.0, 0.0))
    # Bureau (devant, à droite) : bureau, chaise, écran, bibliothèque adossée au mur, plante.
    m = vignette("Bureau")
    sx, sz = wall_r - 2.4, zf - 4.0
    dw_, dd_ = ksize("desk")
    kplace("desk", sx, sz, "+z")
    kplace("computerScreen", sx, sz - 0.15, "+z", y=0.04 + 0.76, scale=K * 0.9)
    kplace("chairDesk", sx, sz + dd_ / 2 + 0.35, "-z")
    ow_, od_ = ksize("bookcaseOpen", "-x")
    kplace("bookcaseOpen", wall_r - ow_ / 2, sz - 0.2, "-x")
    kplace("plantSmall2", sx - dw_ / 2 - 0.35, sz - 0.3)
    _obstacle(b, f, sx, sz, dw_ + 0.4, dd_ + 0.2)
    _obstacle(b, f, wall_r - ow_ / 2, sz - 0.2, ow_, od_)
    display(m, sx - dw_ / 2 - 0.5, sz - dd_ / 2 - 0.1, wall_r, sz + dd_ / 2 + 0.8, (-1.0, 0.0))
    def free_spot(w, d, prefer, m_=0.8):
        """Place libre (repère f) pour un coin de w × d m : hors des meubles déjà posés (emprises et coins exposés,
        avec 0,8 m pour circuler), hors de l'allée centrale, dans le magasin ; la plus proche de prefer."""
        taken = [tuple(o) for o in b.obstacles] + [(r["x0"], r["z0"], r["x1"], r["z1"]) for r in FIXTURES["meubles"]]
        best = None
        lz = wall_b + d / 2 + 0.3
        while lz < zf - d / 2 - 2.4:                                              # (devant : caisse, coin déco)
            lx = wall_l + w / 2 + 0.3
            while lx < wall_r - w / 2 - 0.3:
                if abs(lx) - w / 2 >= aisle + 0.2:
                    pts = [f.at(lx + sx_ * w / 2, lz + sz_ * d / 2) for sx_ in (-1, 1) for sz_ in (-1, 1)]
                    r = (min(p[0] for p in pts), min(p[1] for p in pts), max(p[0] for p in pts), max(p[1] for p in pts))
                    if not any(r[0] - m_ < t[2] and t[0] < r[2] + m_ and r[1] - m_ < t[3] and t[1] < r[3] + m_ for t in taken):
                        dist = (lx - prefer[0]) ** 2 + (lz - prefer[1]) ** 2
                        if best is None or dist < best[0]:
                            best = (dist, lx, lz)
                lx += 0.25
            lz += 0.25
        return (best[1], best[2]) if best else None

    # Salle de bain d'exposition (indépendante) : plancher carrelé, cloison basse portant lavabo et miroir, baignoire,
    # toilettes, tapis, plante.
    spot = free_spot(3.0, 2.4, (wall_r - 3.0, (wall_b + zf) / 2))
    if spot:
        m = vignette("Salle_de_bain")
        bx_, bz_ = spot
        f.box(bx_, bz_, 0.0, (3.0, 2.4, 0.05), "deco_white")                          # plancher carrelé
        for q in range(1, 6):
            f.box(bx_ - 1.5 + q * 0.5, bz_, 0.05, (0.01, 2.4, 0.002), "deco_grey")
        f.box(bx_, bz_ - 1.15, 0.0, (3.0, 0.1, 1.7), "deco_grey")                     # cloison basse (fond)
        # Le long de la cloison, de gauche à droite : baignoire, toilettes, lavabo (et son miroir), 15 cm entre chacun ;
        # la baignoire est réduite si le tout dépasse le plancher.
        sw2, sd2 = ksize("bathroomSink")
        ow3, od3 = ksize("toilet")
        tw_, td_ = ksize("bathtub")
        room = 3.0 - 0.1 - sw2 - ow3 - 0.3
        ts = K * min(1.0, room / tw_)
        tw_, td_ = ksize("bathtub", scale=ts)
        u = bx_ - 1.45
        kplace("bathtub", u + tw_ / 2, bz_ - 1.1 + td_ / 2, "+z", scale=ts)
        u += tw_ + 0.15
        kplace("toilet", u + ow3 / 2, bz_ - 1.1 + od3 / 2, "+z")
        u += ow3 + 0.15
        kplace("bathroomSink", u + sw2 / 2, bz_ - 1.1 + sd2 / 2, "+z")
        kplace("bathroomMirror", u + sw2 / 2, bz_ - 1.09, "+z", y=1.15)
        kplace("rugSquare", bx_ - 1.45 + tw_ / 2, bz_ - 1.1 + td_ + 0.45, scale=K * 0.5)
        kplace("plantSmall1", bx_ + 1.3, bz_ + 0.95)
        _obstacle(b, f, bx_, bz_, 3.0, 2.4)
        display(m, bx_ - 1.5, bz_ - 1.2, bx_ + 1.5, bz_ + 1.2, (0.0, 1.0))
    # Chambre d'enfant d'exposition (indépendante) : tapis rond, lits superposés, lit simple et ours, coffre à jouets.
    # Chambre d'enfant compacte (le magasin est plein) : lits superposés, ours, coffre à jouets, petit tapis.
    bw3, bd3 = ksize("bedBunk")
    kw_, kd_ = bw3 + 0.7, bd3 + 0.3
    spot = free_spot(kw_, kd_, (wall_l + 3.0, (wall_b + zf) / 2), 0.5)
    if spot:
        m = vignette("Chambre_enfant")
        kx_, kz_ = spot
        kplace("rugRectangle", kx_, kz_, scale=K * 0.7)
        kplace("bedBunk", kx_ - 0.3, kz_, "+z")
        kplace("bear", kx_ - 0.3, kz_ - bd3 / 2 + 0.3, "+z", y=0.45, scale=K * 0.6)
        kplace("cardboardBoxOpen", kx_ + bw3 / 2 + 0.05, kz_ + bd3 / 2 - 0.3, scale=K * 0.5)
        _obstacle(b, f, kx_, kz_, kw_, kd_)
        display(m, kx_ - kw_ / 2, kz_ - kd_ / 2, kx_ + kw_ / 2, kz_ + kd_ / 2, (0.0, 1.0))
    else:
        print("[meubles] chambre d'enfant : pas de place libre")
    # Caisse près de l'entrée (à droite) et coin déco (lampes, coussins).
    cx_, cz_ = aisle + 1.6, zf - 1.3
    f.box(cx_, cz_, 0.0, (2.0, 0.7, 1.0), "deco_red")
    f.box(cx_, cz_, 1.0, (2.1, 0.8, 0.05), "deco_white")
    x_, z_ = f.at(cx_ + 0.4, cz_)
    kenney.place(b, "furniture-kit", "laptop", x_, z_, 1.05, f.rot + math.pi, scale=K)
    _obstacle(b, f, cx_, cz_, 2.2, 0.9)
    for k, name in enumerate(("lampSquareFloor", "pottedPlant", "lampRoundFloor")):
        kplace(name, -aisle - 0.6, zf - 1.0 - k * 1.1)
    # Coin déco agrandi : table de vases et de coussins, tapis roulés, grand miroir sur pied, coussins sur un banc.
    m = vignette("Deco")
    dx_, dz_ = -aisle - 2.2, zf - 1.2
    kplace("tableCross", dx_, dz_, scale=K * 0.9)
    for q, name in enumerate(("pillowBlue", "pillow", "pillowBlueLong", "pillowLong")):
        kplace(name, dx_ - 0.45 + q * 0.3, dz_, y=0.75, scale=K * 0.6)
    for q in range(3):                                                             # vases
        x_, z_ = f.at(dx_ - 0.3 + q * 0.3, dz_ - 0.25)
        m.cylinder((x_, z_, 0.76), 0.07, 0.25 + 0.1 * (q % 2), ("deco_red", "deco_white", "deco_grey")[q], 10, top_radius=0.04)
    for q in range(3):                                                             # tapis roulés debout
        x_, z_ = f.at(dx_ - 1.1, dz_ - 0.3 + q * 0.25)
        m.cylinder((x_, z_, 0.0), 0.11, 1.6, ("deco_red", "deco_grey", "deco_white")[q], 10)
    x_, z_ = f.at(dx_ + 1.0, dz_ - 0.2)
    m.box((x_, z_, 0.0), (0.7, 0.05, 1.7), "deco_white", f.rot)                     # grand miroir sur pied
    m.box((x_, z_ + 0.0, 0.1), (0.6, 0.02, 1.5), "deco_glass", f.rot)
    _obstacle(b, f, dx_, dz_, 2.6, 1.0)
    display(m, dx_ - 1.3, dz_ - 0.5, dx_ + 1.3, dz_ + 0.5, (0.0, 1.0))
    # Vendeuses (townies.xml) : place à la caisse ; le showroom, zone où l'autre conseille les clients.
    from .loisirs import AMBIENT
    x_, z_ = f.at(aisle + 1.6, zf - 2.05)
    p0_, p1_ = f.at(0.0, 0.0), f.at(0.0, 1.0)
    AMBIENT.setdefault("spots", {}).setdefault("meubles", {})["caisse"] = {
        "x": round(x_, 3), "z": round(z_, 3), "yaw": round(math.atan2(p1_[0] - p0_[0], p1_[1] - p0_[1]), 4)}
    corners = [f.at(wall_l + 0.3, wall_b + 0.3), f.at(wall_r - 0.3, zf - 0.4)]
    AMBIENT.setdefault("zones", {}).setdefault("meubles", {})["showroom"] = [
        round(min(c[0] for c in corners), 3), round(min(c[1] for c in corners), 3),
        round(max(c[0] for c in corners), 3), round(max(c[1] for c in corners), 3)]
    # Plafonniers (dans le morceau de l'étage) ; enseigne et étage.
    up = MeshBuilder("Meubles_Etage")
    uf = Frame(up, 0.0, 0.0, f.rot)
    for i in range(4):
        for j in range(2):
            uf.box(x0 + bw * (i + 0.5) / 4, zb + bd * (j + 0.5) / 2, H1 - 0.1, (1.6, 0.4, 0.05), "lamp")
    uf.box(0.0, (zb + zf) / 2, H1, (bw, bd, 0.2), "deco_grey")                    # plancher de l'étage
    uf.box(0.0, zb + wt / 2, H1, (bw, wt, H - H1), "deco_grey")
    for xx in (x0 + wt / 2, x1 - wt / 2):
        uf.box(xx, (zb + zf) / 2, H1, (wt, bd, H - H1), "deco_grey")
    for s_ in (-1, 1):                                                             # ailes de l'étage : fenêtres
        a0, a1 = s_ * pw / 2, s_ * bw / 2
        c, w = (a0 + a1) / 2, abs(a1 - a0)
        uf.box(c, zf - wt / 2, H1, (w, wt, H - H1), "deco_grey")
        n = max(1, int(w / 2.2))
        for j in range(n):
            wx = min(a0, a1) + (j + 0.5) * w / n
            uf.box(wx, zf + 0.01, H1 + 0.7, (1.3, 0.04, 2.0), "deco_white")
            uf.box(wx, zf + 0.03, H1 + 0.78, (1.14, 0.03, 1.84), "deco_glass")
            uf.box(wx, zf + 0.05, H1 + 0.78, (0.04, 0.02, 1.84), "deco_white")
        uf.box(c, zf + 0.05, H - 0.5, (w + 0.1, 0.2, 0.5), "deco_white")         # corniche blanche
        uf.box(s_ * (bw / 2 + 0.05), (zb + zf) / 2, H - 0.5, (0.2, bd + 0.2, 0.5), "deco_white")
    uf.box(0.0, zb - 0.05, H - 0.5, (bw + 0.2, 0.2, 0.5), "deco_white")
    uf.box(0.0, (zb + zf) / 2, H, (bw, bd, 0.15), "deco_roof")                     # toit plat
    # Portique rouge à l'étage et au-dessus du toit : enseigne (lettres blanches) ; vitrage central à cadres blancs.
    top = H + 1.8
    for s_ in (-1, 1):
        uf.box(s_ * (pw / 2 - 0.3), zf + 0.1, H1, (0.6, 0.6, top - H1), "deco_red")
    uf.box(0.0, zf + 0.1, H - 0.2, (pw, 0.6, top - H + 0.2), "deco_red")
    uf.box(0.0, zf - 0.05, H1, (pw - 1.2, 0.06, H - 0.2 - H1), "deco_glass")
    for k in range(4):
        uf.box(-(pw - 1.2) / 2 + k * (pw - 1.2) / 3, zf - 0.02, H1, (0.08, 0.1, H - 0.2 - H1), "deco_white")
    for yy in (H1 + 1.3, H1 + 2.6):
        uf.box(0.0, zf - 0.02, yy, (pw - 1.2, 0.1, 0.08), "deco_white")
    lettrage.text(up, uf, 0.0, zf + 0.4, H + 0.75, "MEUBLE", 0.5, "deco_white", 0.05, 0.16)          # groupe RedBird
    lettrage.text(up, uf, 0.0, zf + 0.4, H + 0.1, "ROUGE", 0.38, "deco_white", 0.04, 0.15)
    GATES["meubles"].append({"obj": up.finish(coll), "name": "etage", "side": "roof"})
    b.finish(collection)


STOOL_COLORS = ("paint_orange", "paint_green", "paint_teal", "paint_yellow", "paint_red", "neon_purple")  # comme les fresques


def bar_corail(collection, lot, city):
    """Bar à cocktails « Le Corail » : bâtiment à étage ; rez-de-chaussée enduit crème, vitrine et porte vitrées sous
    deux stores bannes taupe, grand bandeau sombre « LE CORAIL » encadré de deux médaillons (branche de corail
    stylisée) ; à l'étage, terrasse en retrait derrière un garde-corps de verre, sous une pergola de toile sombre
    tendue sur des poutres de bois, spots au plafond, ventilateurs, tables et fauteuils. Intérieur (d'après l'image du
    joueur) : lambris sombre, étagères de bouteilles rétroéclairées sous arches dorées, néon « LE CORAIL », comptoir
    galbé aux bougies et suspensions dorées, grande table haute commune, coins salon entre jardinières éclairées,
    banquette de velours, salon du fond, scène du DJ, banquette ronde. On commande un cocktail au comptoir. L'étage et la pergola sont un morceau à part (masqué en vue coupée)."""
    import bpy

    from .common import MeshBuilder
    from . import kenney
    b = PlaceBuilder("Bar_Corail")
    rng = rng_for(34)
    f, ff, L, Dp = _frame(b, lot, city)
    hl, hd = L / 2 - 0.3, Dp / 2 - 0.3
    coll = bpy.data.collections.new("Lieu_bar-cocktails_morceaux")
    bpy.context.scene.collection.children.link(coll)
    GATES["bar-cocktails"] = []
    FIXTURES["bar-cocktails"] = []
    bw = L - 1.0
    zf = hd - 3.0
    bd = min(zf + hd - 1.0, 13.0)
    zb = zf - bd
    x0, x1 = -bw / 2, bw / 2
    H1, H = 3.8, 7.4
    wt = 0.25
    ff.box(0.0, 0.0, 0.03, (L - 0.2, Dp - 0.2, 0.02), "sand")
    ff.box(0.0, (zf + hd) / 2, 0.034, (L - 0.2, hd - zf, 0.02), "bar_pavement")   # trottoir
    for k in range(int(L / 0.5)):
        ff.box(-L / 2 + 0.25 + k * 0.5, (zf + hd) / 2, 0.055, (0.012, hd - zf, 0.002), "bar_joint")
    # ------------------------------------------------ rez-de-chaussée
    # Mur du fond percé d'une entrée de service (à gauche, au pied de l'escalier) : le taxi peut déposer de ce côté.
    bd0, bd1 = x0 + 0.35, x0 + 1.45
    for u0, u1 in ((x0, bd0), (bd1, x1)):
        f.box((u0 + u1) / 2, zb + wt / 2, 0.0, (u1 - u0, wt, H1), "bar_render")
        _obstacle(b, f, (u0 + u1) / 2, zb + wt / 2, u1 - u0, 0.4)
    f.box((bd0 + bd1) / 2, zb + wt / 2, 2.4, (bd1 - bd0, wt, H1 - 2.4), "bar_render")
    for s_, name in ((1, "porte_service"),):                                       # battant vitré (à part)
        leaf = MeshBuilder("Bar_" + name)
        lf = Frame(leaf, 0.0, 0.0, f.rot)
        lf.box((bd0 + bd1) / 2, zb + wt / 2, 0.0, (bd1 - bd0 - 0.04, 0.05, 2.35), "bar_glass")
        lf.box(bd0 + 0.03, zb + wt / 2, 0.0, (0.06, 0.07, 2.35), "bar_frame")
        lf.box(bd1 - 0.15, zb + wt / 2 - 0.05, 0.9, (0.04, 0.05, 0.5), "steel")
        gx, gz = f.at((bd0 + bd1) / 2, zb)
        inward = (f.at((bd0 + bd1) / 2, zb + 1.0)[0] - gx, f.at((bd0 + bd1) / 2, zb + 1.0)[1] - gz)
        hinge, swing = _swing_toward(f, bd0, zb + wt / 2, -1, inward)
        GATES["bar-cocktails"].append({"obj": leaf.finish(coll), "name": name, "hinge": hinge, "swing": swing,
                                       "near": (gx + lot["w"] / 2, gz + lot["d"] / 2), "radius": 1.8})
    f.box((bd0 + bd1) / 2, zb - 0.1, 2.55, (1.3, 0.05, 0.35), "bar_sign")           # enseigne et applique
    lettrage.text(b, f, (bd0 + bd1) / 2, zb - 0.13, 2.62, "SERVICE", 0.16, "sign_white", 0.015)
    x_, z_ = f.at((bd0 + bd1) / 2, zb - 0.15)
    b.blob((x_, z_, 3.0), 0.09, "lamp", (1.0, 0.6, 1.2))
    for xx in (x0 + wt / 2, x1 - wt / 2):
        f.box(xx, (zb + zf) / 2, 0.0, (wt, bd, H1), "bar_render")
        _obstacle(b, f, xx, (zb + zf) / 2, 0.4, bd)
    ff.box(0.0, (zb + zf) / 2, 0.037, (bw - 2 * wt, bd - wt, 0.02), "bar_floor")
    for k in range(1, int(bw / 0.7)):
        ff.box(x0 + k * 0.7, (zb + zf) / 2, 0.058, (0.01, bd - wt, 0.002), "bar_floor_joint")
    # Façade sur la rue (vitrine, mur au-dessus, stores, bandeau « LE CORAIL ») : morceau à part, masqué en vue coupée
    # (comme les façades des maisons) pour voir dedans ; seul le soubassement reste.
    fb_ = MeshBuilder("Bar_Facade")
    fa = Frame(fb_, 0.0, 0.0, f.rot)
    door_w = 1.8
    dx = bw / 2 - 2.2                                                             # porte à droite (comme sur la photo)
    for u0, u1 in ((x0, dx - door_w / 2), (dx + door_w / 2, x1)):
        f.box((u0 + u1) / 2, zf, 0.0, (u1 - u0, 0.1, 0.5), "bar_render")
        fa.box((u0 + u1) / 2, zf, 0.5, (u1 - u0, 0.06, 2.3), "bar_glass")
        _obstacle(b, f, (u0 + u1) / 2, zf, u1 - u0, 0.4)
        for k in range(int((u1 - u0) / 1.6) + 1):
            fa.box(u0 + k * (u1 - u0) / max(1, int((u1 - u0) / 1.6)), zf + 0.04, 0.5, (0.06, 0.06, 2.3), "bar_frame")
    fa.box(0.0, zf, 2.8, (bw, wt, H1 - 2.8), "bar_render")
    for s_, name in ((-1, "porte_gauche"), (1, "porte_droite")):                   # porte vitrée (à part)
        leaf = MeshBuilder("Bar_" + name)
        lf = Frame(leaf, 0.0, 0.0, f.rot)
        hinge_l = dx + s_ * door_w / 2
        mid = hinge_l - s_ * door_w / 4
        lf.box(mid, zf, 0.0, (door_w / 2 - 0.04, 0.05, 2.75), "bar_glass")
        lf.box(hinge_l - s_ * 0.03, zf, 0.0, (0.06, 0.07, 2.75), "bar_frame")
        lf.box(hinge_l - s_ * (door_w / 2 - 0.12), zf + 0.05, 0.9, (0.04, 0.05, 0.9), "steel")
        gx, gz = f.at(dx, zf)
        inward = (f.at(dx, zf - 1.0)[0] - gx, f.at(dx, zf - 1.0)[1] - gz)
        hinge, swing = _swing_toward(f, hinge_l, zf, s_, inward)
        GATES["bar-cocktails"].append({"obj": leaf.finish(coll), "name": name, "hinge": hinge, "swing": swing,
                                       "near": (gx + lot["w"] / 2, gz + lot["d"] / 2), "radius": 2.0})
    # Deux stores bannes taupe (pente vers la rue), joues et barre de charge.
    for s_ in (-1, 1):
        a0, a1 = (x0 + 0.2, -0.15) if s_ < 0 else (0.15, x1 - 0.2)
        c, w = (a0 + a1) / 2, a1 - a0
        x_, z_ = f.at(c, zf + 0.9)
        m = Matrix.Translation(to_blender(x_, z_, 2.55)) @ Matrix.Rotation(f.rot, 4, "Z") @ Matrix.Rotation(-0.42, 4, "X") \
            @ Matrix.Diagonal((w, 1.95, 0.04, 1.0))
        fb_._template(_CUBE, m, "bar_awning")
        fa.box(c, zf + 1.72, 2.05, (w, 0.08, 0.3), "bar_awning_dark")
    # Bandeau sombre « LE CORAIL » et médaillons ; liseré clair.
    fa.box(0.0, zf + 0.16, H1 - 0.55, (bw - 1.4, 0.12, 0.9), "bar_sign")
    fa.box(0.0, zf + 0.23, H1 - 0.6, (bw - 1.6, 0.01, 0.8), "bar_sign_edge")
    fa.box(0.0, zf + 0.24, H1 - 0.56, (bw - 1.75, 0.012, 0.72), "bar_sign")
    lettrage.text(fb_, fa, 0.0, zf + 0.25, H1 - 0.42, "LE CORAIL", 0.46, "sign_white", 0.03, 0.16)
    for s_ in (-1, 1):                                                            # médaillons : branche de corail
        mx = s_ * (bw / 2 - 1.25)
        x_, z_ = f.at(mx, zf + 0.25)
        mm = Matrix.Translation(to_blender(x_, z_, H1 - 0.1)) @ Matrix.Rotation(f.rot, 4, "Z") @ Matrix.Rotation(math.pi / 2, 4, "X")
        from .common import _cone
        fb_._template(_cone(20, 0.3, 0.3, 0.02), mm, "sign_white")
        fb_._template(_cone(20, 0.25, 0.25, 0.03), mm, "bar_sign")
        for a, ln in ((0.0, 0.2), (0.55, 0.14), (-0.5, 0.13), (1.0, 0.09), (-0.95, 0.08)):
            lettrage.stroke(fb_, fa, mx, H1 - 0.28, mx + math.sin(a) * ln, H1 - 0.28 + math.cos(a) * ln + 0.06, zf + 0.27,
                            0.025, 0.02, "sign_white")
    GATES["bar-cocktails"].append({"obj": fb_.finish(coll), "name": "facade", "side": "roof"})
    # ------------------------------------------------ intérieur (d'après l'image du joueur) : bar lounge feutré
    wall_b = zb + wt / 2 + 0.02
    wall_l, wall_r = x0 + wt / 2 + 0.02, x1 - wt / 2 - 0.02
    f.box((bd1 + x1) / 2, wall_b + 0.01, 0.0, (x1 - bd1 - wt / 2, 0.03, H1), "bar_wall_dark")   # lambris sombre
    for k in range(int((bw - wt) / 0.25)):
        if bd0 - 0.1 < x0 + 0.25 + k * 0.25 < bd1 + 0.1:
            continue                                                                    # (l'entrée de service)
        f.box(x0 + 0.25 + k * 0.25, wall_b + 0.03, 0.0, (0.04, 0.02, H1), "bar_panel")
    def candle(lx, lz, y):
        x_, z_ = f.at(lx, lz)
        b.cylinder((x_, z_, y), 0.05, 0.1, "sign_white", 8)
        b.blob((x_, z_, y + 0.13), 0.035, "bar_led", (1.0, 1.0, 1.5))

    def plant_box(lx, lz, w=1.2):
        f.box(lx, lz, 0.0, (w, 0.5, 0.45), "bar_counter")
        f.box(lx, lz + 0.26, 0.05, (w, 0.01, 0.04), "bar_led")
        for k in range(3):
            x_, z_ = f.at(lx - w / 3 + k * w / 3, lz)
            kenney.place(b, "furniture-kit", "plantSmall2", x_, z_, 0.45, f.rot + k, height=0.7)
        _obstacle(b, f, lx, lz, w + 0.1, 0.6)

    def lounge(lx, lz, color="bar_armchair"):
        """Table ronde basse, quatre fauteuils, bougie, tapis."""
        x_, z_ = f.at(lx, lz)
        kenney.place(b, "furniture-kit", "tableRound", x_, z_, 0.04, f.rot, scale=1.3)
        candle(lx, lz, 0.55)
        tr = kenney.size("furniture-kit", "tableRound").x * 1.3 / 2
        palette_ = ("paint_orange", "paint_green", "paint_teal", "paint_yellow", "paint_red", "neon_purple")
        cols = [palette_[(int(abs(lx) * 7) + q) % len(palette_)] for q in range(4)]          # fauteuils de couleurs
        outer = kenney.around(b, f, "loungeChair", lx, lz, tr, 4, math.pi / 4, scale=1.3, gap=0.2, colors=cols)
        ff.box(lx, lz, 0.062, (2 * outer + 0.3, 2 * outer + 0.1, 0.006), "bar_rug")
        _obstacle(b, f, lx, lz, 2 * outer, 2 * outer)
    # Étagères de bouteilles rétroéclairées sous arches dorées, enseigne au néon (branche de corail), machine à café,
    # cave à vin, plantes, tableaux de cocktails, appliques.
    bx0, bx1 = x0 + 7.5, x0 + 7.5 + min(bw * 0.5, 13.0)
    n_arch = 5
    aw = (bx1 - bx0) / n_arch
    for k in range(n_arch):
        cx = bx0 + (k + 0.5) * aw
        if k == 2:                                                                  # au milieu : néon « LE CORAIL »
            f.box(cx, wall_b + 0.05, 1.2, (aw - 0.3, 0.04, 1.8), "bar_wall_dark")
            for a, ln in ((0.0, 0.5), (0.6, 0.34), (-0.55, 0.32), (1.1, 0.2), (-1.0, 0.2)):
                lettrage.stroke(b, f, cx, 2.2, cx + math.sin(a) * ln, 2.2 + math.cos(a) * ln, wall_b + 0.08, 0.04, 0.02, "bar_neon")
            lettrage.text(b, f, cx, wall_b + 0.08, 1.55, "LE CORAIL", 0.3, "bar_neon", 0.02, 0.12)
            continue
        f.rbox(cx, wall_b + 0.2, 0.0, (aw - 0.2, 0.4, 0.9), "bar_counter", 0.02)
        for q in range(2):                                                          # portes du bas
            f.rbox(cx - (aw - 0.2) / 4 + q * (aw - 0.2) / 2, wall_b + 0.405, 0.1, ((aw - 0.2) / 2 - 0.02, 0.015, 0.75), "bar_counter", 0.008)
        f.rbox(cx, wall_b + 0.21, 0.9, (aw - 0.16, 0.44, 0.04), "bar_top", 0.012)
        for side in (-1, 1):
            f.rbox(cx + side * (aw / 2 - 0.15), wall_b + 0.2, 0.9, (0.12, 0.4, 1.7), "vip_gold", 0.02)
        f.rbox(cx, wall_b + 0.2, 2.6, (aw - 0.2, 0.4, 0.12), "vip_gold", 0.025)
        f.box(cx, wall_b + 0.06, 0.9, (aw - 0.45, 0.02, 1.7), "bar_backlight")
        for r_ in range(3):
            y = 1.05 + r_ * 0.5
            f.rbox(cx, wall_b + 0.22, y, (aw - 0.45, 0.32, 0.03), "bar_top", 0.008)
            for j in range(int((aw - 0.6) / 0.14)):
                x_, z_ = f.at(cx - (aw - 0.6) / 2 + 0.07 + j * 0.14, wall_b + 0.22)
                bouteilles.bottle(b, x_, z_, y + 0.03, bouteilles.BAR_SHELF[(j + r_ * 3 + k) % len(bouteilles.BAR_SHELF)],
                                  1.15, f.rot)
        _obstacle(b, f, cx, wall_b + 0.2, aw, 0.5)
    x_, z_ = f.at(bx1 + 2.0, wall_b + 0.35)                                       # machine à café (après le frigo)
    kenney.place(b, "furniture-kit", "kitchenCoffeeMachine", x_, z_, 0.9, f.rot, scale=2.2)
    f.box(bx1 + 2.0, wall_b + 0.35, 0.0, (1.2, 0.6, 0.9), "bar_counter")
    fx_ = bx1 + 0.8                                                                 # réfrigérateur vitré à boissons
    f.box(fx_, wall_b + 0.36, 0.0, (0.9, 0.7, 1.95), "label_black")
    f.box(fx_, wall_b + 0.4, 0.12, (0.78, 0.6, 1.7), "fridge_inside")
    for r_ in range(5):
        y = 0.18 + r_ * 0.34
        f.box(fx_, wall_b + 0.4, y, (0.76, 0.58, 0.02), "glass_clear")
        for j in range(5):
            x_, z_ = f.at(fx_ - 0.3 + j * 0.15, wall_b + 0.5)
            bouteilles.bottle(b, x_, z_, y + 0.02, bouteilles.FRIDGE[(j + r_ * 2) % len(bouteilles.FRIDGE)], 0.85, f.rot)
    f.box(fx_, wall_b + 0.72, 0.1, (0.86, 0.02, 1.78), "fridge_glass")              # porte vitrée
    f.box(fx_ + 0.36, wall_b + 0.75, 0.8, (0.03, 0.04, 0.5), "cap_silver")           # poignée
    f.box(fx_, wall_b + 0.73, 1.83, (0.86, 0.02, 0.1), "bar_neon")
    _obstacle(b, f, (bx0 + bx1 + 2.6) / 2, wall_b + 0.35, bx1 - bx0 + 2.6, 0.7)
    # Escalier de la terrasse (fond, à gauche) : on monte vers la droite ; marches de bois sur limon sombre, main
    # courante ; le jeu en fait un vrai escalier (bar-cocktails.levels.json) et ouvre la trémie à l'étage.
    st_u0, st_len = x0 + 1.4, 5.0
    st_v0, st_v1 = wall_b + 0.5, wall_b + 1.5            # la case retenue (centre dans la bande) reste hors du mur
    stair = _stair_cells(f, lot, st_u0, st_u0 + st_len, st_v0, st_v1, (1.0, 0.0))
    level_h = H1 + 0.3
    _draw_stair(b, stair, level_h, "bar_wood", "bar_counter", "steel")
    LEVELS["bar-cocktails"] = {"height": round(level_h, 3), "stairs": [stair["json"]], "floors": [], "obstacles": []}
    for k, lx in enumerate((x0 + 1.0, x0 + 2.0, wall_r - 3.5)):                    # tableaux (cocktails, corail)
        f.box(lx, wall_b + 0.04, 1.8, (0.7, 0.03, 0.9), "vip_gold")
        f.box(lx, wall_b + 0.06, 1.86, (0.58, 0.01, 0.78), "poster_c")
        if k < 2:
            lettrage.stroke(b, f, lx - 0.15, 2.4, lx + 0.15, 2.4, wall_b + 0.07, 0.03, 0.01, "bar_coral")
            lettrage.stroke(b, f, lx - 0.15, 2.4, lx, 2.15, wall_b + 0.07, 0.03, 0.01, "bar_coral")
            lettrage.stroke(b, f, lx + 0.15, 2.4, lx, 2.15, wall_b + 0.07, 0.03, 0.01, "bar_coral")
            lettrage.stroke(b, f, lx, 2.15, lx, 1.98, wall_b + 0.07, 0.02, 0.01, "bar_coral")
        else:
            for a, ln in ((0.0, 0.28), (0.6, 0.2), (-0.55, 0.2)):
                lettrage.stroke(b, f, lx, 1.98, lx + math.sin(a) * ln, 1.98 + math.cos(a) * ln, wall_b + 0.07, 0.03, 0.01, "bar_coral")
    for k in range(int(bw / 3.0)):                                                 # appliques
        x_, z_ = f.at(x0 + 1.5 + k * 3.0, wall_b + 0.08)
        b.blob((x_, z_, 2.9), 0.08, "bar_led", (1.0, 0.6, 1.4))
    # Comptoir galbé (bois sombre, plateau, liseré lumineux), bouteilles, bougies, suspensions dorées, tabourets.
    m, fm = fixture_mesh("Bar_Comptoir", f)
    cz_ = wall_b + 1.9
    cx0, cx1 = bx0 - 0.4, bx1
    fm.box((cx0 + cx1) / 2, cz_, 0.0, (cx1 - cx0, 0.7, 1.08), "bar_counter")
    fm.box((cx0 + cx1) / 2, cz_, 1.08, (cx1 - cx0 + 0.1, 0.8, 0.05), "bar_top")
    fm.box((cx0 + cx1) / 2, cz_ + 0.36, 0.08, (cx1 - cx0, 0.02, 0.05), "bar_led")
    for side, xe in ((-1, cx0), (1, cx1)):                                          # bouts arrondis
        x_, z_ = f.at(xe, cz_ - 0.2)
        m.cylinder((x_, z_, 0.0), 0.55, 1.08, "bar_counter", 16)
        m.cylinder((x_, z_, 1.08), 0.6, 0.05, "bar_top", 16)
    for j in range(int((cx1 - cx0) / 0.9)):
        lx = cx0 + 0.45 + j * 0.9
        if j % 2:
            x_, z_ = f.at(lx, cz_)
            bouteilles.bottle(m, x_, z_, 1.13, ("champagne", "gin", "whisky", "liqueur")[j % 4], 1.1, f.rot)
        elif j % 4 == 2:                                                          # seau à champagne
            x_, z_ = f.at(lx, cz_ - 0.15)
            m.cylinder((x_, z_, 1.13), 0.11, 0.22, "silver", 12, top_radius=0.13)
            bouteilles.bottle(m, x_ + 0.02, z_, 1.2, "champagne", 0.9)
        candle(lx + 0.3, cz_ + 0.2, 1.13)
    _obstacle(b, f, (cx0 + cx1) / 2, cz_, cx1 - cx0 + 1.2, 0.9)
    FIXTURES["bar-cocktails"].append({"id": "cocktail_bar", "rotation": _use_rotation(f, 0.0, 1.0), "mesh": m,
                                      **_fixture_rect(f, cx0, cz_ - 0.4, cx1, cz_ + 0.4)})
    for k in range(3):
        lx = cx0 + (k + 0.5) * (cx1 - cx0) / 3
        x_, z_ = f.at(lx, cz_)
        b.cylinder((x_, z_, 2.6), 0.01, 1.2, "shop_black", 4)
        b.cylinder((x_, z_, 2.45), 0.25, 0.15, "vip_gold", 16, top_radius=0.05)
        b.blob((x_, z_, 2.46), 0.12, "lamp", (1.0, 1.0, 0.4))
    # Grande table haute commune (au centre), tabourets des deux côtés, bougies, bouquets.
    tz = cz_ + 2.6                                      # une allée devant le comptoir (on vient y commander)
    tx0, tx1 = x0 + 3.5, x1 - 6.5
    f.rbox((tx0 + tx1) / 2, tz, 1.0, (tx1 - tx0, 0.6, 0.06), "bar_counter", 0.02)
    f.box((tx0 + tx1) / 2, tz, 1.06, (tx1 - tx0 - 0.2, 0.08, 0.005), "vip_gold")
    for k in range(int((tx1 - tx0) / 2.0) + 1):
        f.rbox(tx0 + 0.2 + k * (tx1 - tx0 - 0.4) / int((tx1 - tx0) / 2.0), tz, 0.0, (0.08, 0.4, 1.0), "shop_black", 0.015)
    for k in range(int((tx1 - tx0) / 0.7)):
        lx = tx0 + 0.35 + k * 0.7
        for s_ in (-1,):                                                         # tabourets de couleurs (côté bar)
            x_, z_ = f.at(lx, tz + s_ * 0.6)
            kenney.place(b, "furniture-kit", "stoolBar", x_, z_, 0.04, f.rot, scale=1.9,
                         recolor=STOOL_COLORS[(k * 2 + (s_ > 0)) % len(STOOL_COLORS)])
        if k % 3 == 1:
            candle(lx, tz, 1.06)
        if k % 6 == 4:
            x_, z_ = f.at(lx, tz)
            b.cylinder((x_, z_, 1.06), 0.05, 0.2, "glass_museum", 8)
            b.blob((x_, z_, 1.32), 0.1, "bar_coral")
    _obstacle(b, f, (tx0 + tx1) / 2, tz - 0.25, tx1 - tx0 + 0.2, 1.15)                # table et tabourets
    # Devant : coins salon (fauteuils blancs) entre des jardinières éclairées.
    fz = zf - 1.4
    for k in range(3):
        lounge(x0 + 4.5 + k * 5.0, fz)
        plant_box(x0 + 7.0 + k * 5.0, fz + 0.3)
    # Bout gauche : longue banquette de velours contre le mur et une longue table basse devant, bougies (le joueur ne
    # voulait ni fauteuils ni petites tables ici).
    m_len = bd - 4.2                                    # (laisse le pied de l'escalier libre, au fond)
    mz_ = (zb + zf) / 2 + 0.7
    f.box(wall_l + 0.35, mz_, 0.0, (0.7, m_len, 0.45), "bar_velvet")
    f.box(wall_l + 0.12, mz_, 0.45, (0.25, m_len, 0.6), "bar_velvet")
    _obstacle(b, f, wall_l + 0.35, mz_, 0.8, m_len)
    t_len = m_len - 0.6
    f.box(wall_l + 1.25, mz_, 0.68, (0.7, t_len, 0.06), "bar_counter")               # plateau
    f.box(wall_l + 1.25, mz_, 0.74, (0.04, t_len - 0.2, 0.004), "vip_gold")           # filet doré
    for s_ in (-1, 1):                                                               # pieds
        for e in (-0.25, 0.25):
            f.box(wall_l + 1.25 + e, mz_ + s_ * (t_len / 2 - 0.2), 0.0, (0.06, 0.06, 0.68), "shop_black")
    for k in range(4):
        candle(wall_l + 1.25, mz_ - t_len / 2 + 0.6 + k * (t_len - 1.2) / 3, 0.74)
    _obstacle(b, f, wall_l + 1.25, mz_, 0.8, t_len)
    # Peinture murale lumineuse au-dessus de la banquette : récif de corail, vagues, poissons et soleil au néon sur un
    # fond de nuit, dans un cadre doré.
    mw = Frame(b, *f.at(wall_l + 0.03, mz_), f.rot + math.pi / 2)                      # repère du mur, face à la salle
    mw.box(0.0, 0.0, 1.15, (m_len, 0.03, 2.3), "mural_night")
    for yy in (1.12, 3.43):
        mw.box(0.0, 0.02, yy, (m_len + 0.1, 0.02, 0.05), "vip_gold")
    half = m_len / 2 - 0.2
    for wv, (yv, col) in enumerate(((1.45, "neon_cyan"), (1.75, "neon_blue"), (2.05, "neon_cyan"))):   # vagues
        pts = [(-half + q * 0.4, yv + 0.08 * math.sin(q * 1.3 + wv)) for q in range(int(2 * half / 0.4) + 1)]
        for (u0, v0), (u1, v1) in zip(pts, pts[1:]):
            lettrage.stroke(b, mw, u0, v0, u1, v1, 0.03, 0.035, 0.02, col)
    for q, cu in enumerate([-half + 0.6 + i * (2 * half - 1.2) / 4 for i in range(5)]):  # coraux
        col = ("neon_pink", "neon_orange", "neon_coral", "neon_pink", "neon_orange")[q]
        for a_, ln in ((0.0, 0.9), (0.55, 0.6), (-0.5, 0.65), (1.0, 0.35), (-0.95, 0.4)):
            lettrage.stroke(b, mw, cu, 1.3, cu + math.sin(a_) * ln, 1.3 + math.cos(a_) * ln, 0.03, 0.04, 0.02, col)
    for q in range(6):                                                                 # poissons
        cu, cv = -half + 1.0 + q * (2 * half - 2.0) / 5, 2.6 + 0.25 * ((q * 3) % 3)
        col = ("neon_yellow", "neon_cyan", "neon_pink")[q % 3]
        lettrage.stroke(b, mw, cu - 0.18, cv, cu + 0.12, cv, 0.03, 0.12, 0.02, col)
        lettrage.stroke(b, mw, cu - 0.18, cv, cu - 0.32, cv + 0.08, 0.03, 0.04, 0.02, col)
        lettrage.stroke(b, mw, cu - 0.18, cv, cu - 0.32, cv - 0.08, 0.03, 0.04, 0.02, col)
    for q in range(16):                                                                # soleil
        a_ = q * math.tau / 16
        x2, z2 = mw.at(half - 0.5 + 0.3 * math.cos(a_), 0.04)
        b.blob((x2, z2, 3.0 + 0.3 * math.sin(a_)), 0.05, "neon_yellow")
    # Bout droit : salon du fond (deux canapés, table basse, tapis), scène du DJ (estrade, platines, enceintes, lumières
    # violettes), banquette ronde.
    sx, sz = wall_r - 3.2, wall_b + 1.6
    ff.box(sx, sz, 0.062, (3.4, 2.4, 0.006), "bar_rug")
    for s_ in (-1, 1):
        x_, z_ = f.at(sx + s_ * 0.9, sz - 0.4)
        kenney.place(b, "furniture-kit", "loungeSofa", x_, z_, 0.04, f.rot, scale=1.6)
    x_, z_ = f.at(sx, sz + 0.5)
    kenney.place(b, "furniture-kit", "tableCoffee", x_, z_, 0.04, f.rot, scale=1.6)
    _obstacle(b, f, sx, sz, 3.4, 2.2)
    dx_, dz_ = wall_r - 1.3, (zb + zf) / 2 + 0.6
    x_, z_ = f.at(dx_, dz_)
    b.cylinder((x_, z_, 0.0), 1.3, 0.3, "bar_counter", 24)
    b.cylinder((x_, z_, 0.28), 1.32, 0.03, "bar_neon_purple", 24)
    f.box(dx_ - 0.2, dz_, 0.3, (0.6, 1.4, 0.9), "shop_black")
    f.box(dx_ - 0.5, dz_, 0.4, (0.02, 1.2, 0.5), "bar_neon_purple")
    for s_ in (-0.35, 0.35):
        x2, z2 = f.at(dx_ - 0.2, dz_ + s_)
        b.cylinder((x2, z2, 1.2), 0.17, 0.03, "chair_metal", 16)
    for s_ in (-1, 1):                                                               # enceintes : on y danse (clic)
        sm, sfm = fixture_mesh("Bar_Enceinte_%d" % (s_ + 1), f)
        sfm.box(dx_ + 0.3, dz_ + s_ * 0.95, 0.3, (0.45, 0.45, 1.2), "speaker")
        x2, z2 = f.at(dx_ + 0.06, dz_ + s_ * 0.95)
        sm.blob((x2, z2, 0.75), 0.12, "speaker_cone", (0.4, 1.0, 1.0))
        FIXTURES["bar-cocktails"].append({"id": "club_speaker", "rotation": _use_rotation(f, -1.0, 0.0), "mesh": sm,
                                          **_fixture_rect(f, dx_ - 1.3, dz_ + s_ * 0.95 - 0.22, dx_ + 0.55, dz_ + s_ * 0.95 + 0.22)})
    x2, z2 = f.at(dx_ + 0.45, dz_)                                                   # le DJ, derrière sa cabine
    p0, p1 = f.at(0.0, 0.0), f.at(-1.0, 0.0)
    AMBIENT.setdefault("spots", {}).setdefault("bar-cocktails", {})["dj"] = {
        "x": round(x2, 3), "z": round(z2, 3), "floor": 0.3, "yaw": round(math.atan2(p1[0] - p0[0], p1[1] - p0[1]), 4)}
    f.box(wall_r - 0.05, dz_, 0.4, (0.03, 2.4, 2.6), "bar_neon_purple")
    AMBIENT["bar-cocktails"] = [{"kind": "music", "x": round(x_, 3), "z": round(z_, 3), "y": 1.5, "level": 0}]   # notes animées
    _obstacle(b, f, dx_, dz_, 2.6, 2.6)
    rx_, rz_ = x1 - 4.8, zf - 1.5                                                    # banquette ronde
    x_, z_ = f.at(rx_, rz_)
    b.cylinder((x_, z_, 0.0), 1.1, 0.45, "bar_velvet", 24)
    b.cylinder((x_, z_, 0.45), 1.1, 0.6, "bar_velvet", 24, top_radius=1.05)
    b.cylinder((x_, z_, 0.02), 0.85, 0.5, "bar_floor", 24)
    kenney.place(b, "furniture-kit", "tableRound", x_, z_, 0.04, f.rot, scale=1.3)
    candle(rx_, rz_, 0.55)
    _obstacle(b, f, rx_, rz_, 2.3, 2.3)
    # (Plus de tables hautes ici : elles tombaient derrière le comptoir, à la place de la barmaid.)
    for lx, lz in ((wall_l + 0.5, zf - 0.6), (wall_r - 0.5, zf - 0.6), (x1 - 6.6, zf - 0.6)):
        x_, z_ = f.at(lx, lz)
        kenney.place(b, "furniture-kit", "pottedPlant", x_, z_, 0.04, f.rot, height=1.5)
        b.obstacle(x_, z_, 0.6, 0.6)
    # Jardinière sur le trottoir.
    x_, z_ = f.at(x0 + 1.0, zf + 1.6)
    b.box((x_, z_, 0.0), (1.4, 0.5, 0.5), "bar_render", f.rot)
    for k in range(3):
        px, pz = f.at(x0 + 0.6 + k * 0.4, zf + 1.6)
        bush_at(b, px, pz, 0.48, 0.28, rng)
    b.obstacle(x_, z_, 1.5, 0.6)
    # ------------------------------------------------ étage : terrasse vitrée sous pergola de toile (à part)
    up = MeshBuilder("Bar_Etage")                    # étage : plancher, garde-corps, murs bas, tables, buffet
    uf = Frame(up, 0.0, 0.0, f.rot)
    pg = MeshBuilder("Bar_Pergola")                  # toit : pergola de toile (cachée sauf murs hauts)
    pf = Frame(pg, 0.0, 0.0, f.rot)
    for k in range(4):
        uf.box(x0 + bw * (k + 0.5) / 4, (zb + zf) / 2, H1 - 0.12, (0.5, 0.5, 0.05), "lamp")
    hole_u0, hole_u1 = st_u0 - 0.55, st_u0 + st_len + 0.55                         # plancher percé (trémie), marge
    hole_v1 = wall_b + 2.05                                                         # d'une demi-case (grille du jeu)
    uf.box(0.0, (hole_v1 + zf) / 2, H1, (bw, zf - hole_v1, 0.3), "bar_render")
    uf.box((x0 + hole_u0) / 2, (zb + hole_v1) / 2, H1, (hole_u0 - x0, hole_v1 - zb, 0.3), "bar_render")
    uf.box((hole_u1 + x1) / 2, (zb + hole_v1) / 2, H1, (x1 - hole_u1, hole_v1 - zb, 0.3), "bar_render")
    for k in range(int(st_len / 0.12)):                                           # garde-corps de la trémie
        uf.box(hole_u0 + 0.06 + k * 0.12, hole_v1 + 0.02, H1 + 0.3, (0.025, 0.025, 1.0), "steel")
    uf.box((hole_u0 + hole_u1) / 2 - 0.6, hole_v1 + 0.02, H1 + 1.3, (st_len - 1.2, 0.06, 0.05), "bar_wood")
    uf.box(0.0, zf + 0.05, H1 - 0.1, (bw + 0.2, 0.3, 0.45), "bar_render")         # nez de dalle
    tz1 = zf - 0.3
    uf.box(0.0, tz1, H1 + 0.3, (bw - 0.2, 0.04, 1.05), "bar_glass_rail")          # garde-corps de verre
    uf.box(0.0, tz1, H1 + 1.35, (bw - 0.2, 0.08, 0.05), "steel")
    for k in range(int(bw / 1.5) + 1):
        uf.box(x0 + 0.1 + k * (bw - 0.2) / int(bw / 1.5), tz1, H1 + 0.3, (0.05, 0.08, 1.05), "steel")
    uf.box(0.0, zb + wt / 2, H1 + 0.3, (bw, wt, H - H1 - 0.3), "bar_render")        # mur du fond (salle couverte)
    for xx in (x0 + wt / 2, x1 - wt / 2):
        uf.box(xx, (zb + zf) / 2, H1 + 0.3, (wt, bd, 1.1), "bar_render")
    for k in range(int(bw / 3.0) + 1):                                            # poteaux de bois et poutres
        lx = x0 + 0.2 + k * (bw - 0.4) / int(bw / 3.0)
        uf.box(lx, tz1 - 0.15, H1 + 0.3, (0.18, 0.18, H - H1 - 0.6), "bar_wood")
        pf.box(lx, (zb + tz1) / 2, H - 0.3, (0.14, tz1 - zb, 0.22), "bar_wood")
    pf.box(0.0, tz1 - 0.15, H - 0.45, (bw, 0.2, 0.25), "bar_wood")
    for k in range(int((tz1 - zb) / 1.1)):                                         # toile tendue en lés
        lz = zb + 0.55 + k * 1.1
        pf.box(0.0, lz, H - 0.08 - 0.05 * (k % 2), (bw + 0.3, 1.05, 0.04), "bar_canvas")
    pf.box(0.0, tz1 + 0.4, H - 0.55, (bw + 0.4, 0.04, 0.5), "bar_canvas")           # lambrequin
    for k in range(3):                                                            # spots et ventilateurs
        for j in range(2):
            pf.box(x0 + bw * (k + 0.5) / 3, zb + 2.5 + j * (tz1 - zb - 3.5), H - 0.42, (0.25, 0.25, 0.08), "lamp")
    for k in range(2):
        x_, z_ = f.at(x0 + bw * (k + 1) / 3, (zb + tz1) / 2)
        kenney.place(pg, "furniture-kit", "ceilingFan", x_, z_, H - 0.9, f.rot, scale=2.0)
    # Tables à manger et chaises de la terrasse : meubles du catalogue (le jeu les dessine et on s'y assoit pour manger),
    # posés case par case sur la grille du jeu (voir loisirs.dining_set).
    for tu in (x0 + 4.0, 0.0, x1 - 4.0):
        dining_set(f, lot, "bar-cocktails", tu, (zb + tz1) / 2 + 0.6, level=1)
    # Buffet de la terrasse (mur du fond, à droite de la trémie) : nappe, plats sous cloches, corbeilles de fruits,
    # verres, piles d'assiettes ; c'est un élément fixe de l'étage (Se servir au buffet).
    bu0, bu1 = hole_u1 + 1.2, hole_u1 + 6.2
    bm, bfm = fixture_mesh("Bar_Buffet", f)
    bv = zb + wt + 1.5                                                            # (place du personnel derrière)
    bfm.box((bu0 + bu1) / 2, bv, level_h, (bu1 - bu0, 0.8, 0.82), "sign_white")
    bfm.box((bu0 + bu1) / 2, bv + 0.41, level_h, (bu1 - bu0, 0.02, 0.6), "bar_velvet")
    for k in range(int((bu1 - bu0) / 0.7)):
        u = bu0 + 0.35 + k * 0.7
        x_, z_ = f.at(u, bv)
        if k % 3 == 0:                                                                # plat sous cloche
            bm.cylinder((x_, z_, level_h + 0.82), 0.25, 0.03, "silver", 16)
            bm.blob((x_, z_, level_h + 0.86), 0.22, "silver", (1.0, 1.0, 0.6))
        elif k % 3 == 1:                                                              # corbeille de fruits
            bm.cylinder((x_, z_, level_h + 0.82), 0.22, 0.08, "bar_wood", 12, top_radius=0.26)
            for q in range(6):
                bm.blob((x_ + 0.1 * math.cos(q), z_ + 0.1 * math.sin(q), level_h + 0.96), 0.07,
                        ("prod_a", "prod_b", "prod_c", "prod_f", "fruit_purple", "prod_e")[q])
        else:                                                                         # plateau de petites bouchées
            bm.cylinder((x_, z_, level_h + 0.82), 0.24, 0.02, "sign_white", 16)
            for q in range(7):
                bm.blob((x_ + 0.14 * math.cos(q * 0.9), z_ + 0.14 * math.sin(q * 0.9), level_h + 0.87), 0.04,
                        ("bread", "prod_f", "meat_pink", "cheese")[q % 4])
        bouteilles.bottle(bm, *f.at(u + 0.25, bv + 0.25), level_h + 0.82, ("water", "champagne", "can_orange")[k % 3], 0.9, f.rot)
    bfm.box(bu1 - 0.3, bv - 0.1, level_h + 0.82, (0.3, 0.3, 0.2), "sign_white")         # pile d'assiettes
    FIXTURES["bar-cocktails"].append({"id": "buffet", "level": 1, "rotation": _use_rotation(f, 0.0, 1.0), "mesh": bm,
                                      **_fixture_rect(f, bu0, bv - 0.45, bu1, bv + 0.45)})
    # Étage praticable : toute la terrasse (entre les murs, jusqu'au garde-corps), tables de la terrasse à contourner.
    LEVELS["bar-cocktails"]["floors"].append(list(_fixture_rect(f, x0 + wt, zb + wt, x1 - wt, tz1 - 0.15).values()))
    GATES["bar-cocktails"].append({"obj": up.finish(coll), "name": "etage", "side": "upper"})
    GATES["bar-cocktails"].append({"obj": pg.finish(coll), "name": "pergola", "side": "roof"})
    b.finish(collection)


# Commerces et bar retirés de la ville (décision du joueur, 1er décembre 2026) : le code reste, plus aucun n'est construit.
PLACES = {}
