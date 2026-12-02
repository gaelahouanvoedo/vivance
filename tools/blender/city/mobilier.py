"""Mobilier des maisons : un modèle par meuble du catalogue (data/tuning/build_catalog.xml), exporté dans
assets/furniture/<id>.glb. Lancement : tools/blender/build_furniture.py.

Repère local du meuble : origine au centre de son emprise, au sol ; emprise w × d mètres (cases du catalogue) ;
l'ARRIÈRE du meuble est du côté -Z (contre le mur), l'avant vers +Z. Le moteur tourne le meuble par quarts de tour.
Style Paralives : volumes doux et arrondis, couleurs pastel unies (le moteur ajoute l'ombrage et les contours)."""
import math
import random

from .common import FLOWERS, PALETTE
from .vehicules import register_palette

register_palette(PALETTE)  # couleurs pastel des véhicules (ciel, menthe...) réutilisées

PALETTE.update({
    "fabric_white": "#FFFDF8", "screen": "#3D3550", "glass_light": "#D7ECF5", "metal": "#C9C6CF", "dark": "#5E5468",
    "mirror": "#CFE6F2", "porcelain": "#FBFAF7", "basin": "#E4EEF3", "burner": "#4A4152", "cushion": "#FFF3E6",
})
MARGIN = 0.06  # jeu entre le meuble et le bord de ses cases


# Matière de la couleur du catalogue, par meuble (le moteur détaille bois, tissu et laque : shaders/surface.glsl).
ROLE = {"bed_single": "tissu", "bed_double": "tissu", "sofa": "tissu", "armchair": "tissu", "office_chair": "tissu",
        "floor_lamp": "abatjour",
        "coffee_table": "bois", "bookshelf": "bois", "desk": "bois", "dining_table": "bois", "chair": "bois"}


def col(hex_value, role="peint"):
    """Couleur du catalogue -> matériau (créé à la demande) ; role : bois, tissu ou peint (laque)."""
    key = f"c_{hex_value.lstrip('#').lower()}_{role}"
    PALETTE[key] = hex_value
    return key


def legs(b, w, d, height, color="wood_dark", inset=0.08, radius=0.035, back=None):
    hx, hz = w / 2 - inset, d / 2 - inset
    for x in (-hx, hx):
        for z in (-hz if back is None else back, hz):
            b.cylinder((x, z, 0.0), radius, height, color, 8)


def soft_box(b, x, z, y, w, d, h, color, round_top=True):
    """Coussin / matelas : pavé aux arêtes adoucies (pavé + dessus bombé)."""
    b.box((x, z, y), (w, d, h * 0.75), color)
    if round_top:
        b.blob((x, z, y + h * 0.72), 0.5, color, (w * 0.98, d * 0.98, h * 0.55))


# ---------------------------------------------------------------- chambre
def bed(b, W, D, color, pillows):
    w, d = W - 2 * MARGIN, D - 2 * MARGIN
    back = -d / 2
    b.box((0, 0, 0.12), (w, d, 0.2), "wood")                     # cadre
    legs(b, w, d, 0.12)
    soft_box(b, 0, 0.03, 0.32, w - 0.08, d - 0.1, 0.2, "fabric_white")  # matelas
    soft_box(b, 0, d * 0.16, 0.5, w - 0.04, d * 0.62, 0.07, color)  # couverture côté pieds
    b.box((0, d * 0.16 + d * 0.31 - 0.02, 0.3), (w - 0.04, 0.04, 0.27), color)  # retombée
    for i in range(pillows):
        px = 0 if pillows == 1 else (i - 0.5) * w / 2
        soft_box(b, px, back + 0.3, 0.52, min(0.62, w / pillows - 0.12), 0.34, 0.12, "cushion")
    b.box((0, back + 0.04, 0.0), (w + 0.04, 0.08, 0.85), "wood")  # tête de lit
    b.blob((0, back + 0.04, 0.85), 0.5, "wood", (w + 0.04, 0.08, 0.18))
    soft_box(b, 0, back + 0.1, 0.45, w - 0.2, 0.06, 0.32, color, round_top=False)  # panneau capitonné


def crib(b, W, D, color):
    w, d = 0.62, 0.95
    b.box((0, 0, 0.3), (w, d, 0.08), "wood")
    soft_box(b, 0, 0, 0.38, w - 0.06, d - 0.06, 0.1, "fabric_white")
    soft_box(b, 0, 0.1, 0.46, w - 0.08, d * 0.55, 0.05, color)
    for x in (-w / 2, w / 2):
        for z in (-d / 2, d / 2):
            b.box((x, z, 0.0), (0.05, 0.05, 0.95), "white")
    for z in (-d / 2, d / 2):  # barreaux des petits côtés
        b.box((0, z, 0.88), (w, 0.04, 0.05), "white")
        for i in range(1, 5):
            b.box((-w / 2 + w * i / 5, z, 0.38), (0.025, 0.025, 0.52), "white")
    for x in (-w / 2, w / 2):  # barreaux des longs côtés
        b.box((x, 0, 0.88), (0.04, d, 0.05), "white")
        for i in range(1, 8):
            b.box((x, -d / 2 + d * i / 8, 0.38), (0.025, 0.025, 0.52), "white")
    b.blob((0.12, 0.25, 0.56), 0.08, "flower_yellow")  # doudou


def nightstand(b, W, D, color):
    w, d = 0.5, 0.42
    z0 = -D / 2 + MARGIN + d / 2
    b.box((0, z0, 0.08), (w, d, 0.48), "wood")
    legs(b, w, d, 0.08, inset=0.04, back=z0 - d / 2 + 0.04)
    b.box((0, z0 + d / 2, 0.36), (w - 0.06, 0.02, 0.16), color)  # tiroir
    b.blob((0, z0 + d / 2 + 0.02, 0.44), 0.02, "metal")
    b.cylinder((0.08, z0, 0.56), 0.06, 0.04, "dark", 10)  # lampe de chevet
    b.cylinder((0.08, z0, 0.6), 0.015, 0.2, "dark", 6)
    b.cylinder((0.08, z0, 0.78), 0.12, 0.16, "lamp", 12, top_radius=0.08)
    b.box((-0.12, z0 + 0.02, 0.56), (0.16, 0.12, 0.04), "flower_pink", 0.2)  # livre
    b.box((-0.13, z0 + 0.03, 0.6), (0.14, 0.1, 0.03), "car_sky", 0.35)        # second livre
    b.cylinder((-0.16, z0 - 0.1, 0.56), 0.03, 0.1, "glass_light", 10)         # verre d'eau
    b.box((0.08, z0 + 0.12, 0.56), (0.08, 0.04, 0.06), "dark", 0.3)           # réveil


def wardrobe(b, W, D, color):
    w, d, h = W - 0.3, 0.58, 2.05
    z0 = -D / 2 + MARGIN + d / 2
    b.box((0, z0, 0.06), (w, d, h - 0.1), color)
    b.box((0, z0, 0.0), (w - 0.06, d - 0.04, 0.08), "wood_dark")   # socle
    b.box((0, z0, h - 0.04), (w + 0.06, d + 0.04, 0.06), "white")  # corniche
    front = z0 + d / 2
    b.box((0, front, 0.12), (0.015, 0.02, h - 0.22), "dark")       # séparation des portes
    for s in (-1, 1):
        b.box((s * 0.07, front + 0.02, 0.95), (0.025, 0.03, 0.28), "metal")
        b.box((s * w / 4, front + 0.005, 0.25), (w / 2 - 0.16, 0.01, h - 0.5), "white")  # panneaux moulurés
        b.box((s * w / 4, front + 0.012, 0.3), (w / 2 - 0.24, 0.01, h - 0.6), color)


def dresser(b, W, D, color):
    w, d, h = 0.86, 0.48, 0.84
    z0 = -D / 2 + MARGIN + d / 2
    b.box((0, z0, 0.1), (w, d, h - 0.1), "wood")
    legs(b, w, d, 0.1, inset=0.05, back=z0 - d / 2 + 0.05)
    for i in range(3):
        y = 0.14 + i * 0.235
        b.box((0, z0 + d / 2, y), (w - 0.06, 0.02, 0.2), color)
        b.blob((0, z0 + d / 2 + 0.02, y + 0.1), 0.025, "metal")
    b.cylinder((0.25, z0, h), 0.07, 0.18, "flower_lavender", 10, top_radius=0.05)  # vase
    b.blob((0.25, z0, h + 0.26), 0.09, "flower_pink")
    b.box((-0.2, z0 - 0.08, h), (0.2, 0.02, 0.26), "wood_dark", 0.15)          # cadre photo
    b.box((-0.2, z0 - 0.07, h + 0.04), (0.16, 0.005, 0.18), "car_sky", 0.15)
    b.box((0.0, z0 + 0.06, h), (0.14, 0.1, 0.07), "flower_coral")              # boîte à bijoux
    b.box((0.0, z0 + 0.06, h + 0.07), (0.15, 0.11, 0.015), "wood")


# ---------------------------------------------------------------- salon
def sofa(b, W, D, color, seats):
    w, d = W - 2 * MARGIN, 0.92
    z0 = -D / 2 + MARGIN + d / 2
    b.box((0, z0, 0.1), (w, d, 0.3), color)                         # base
    legs(b, w, d, 0.1, "wood_dark", inset=0.08, back=z0 - d / 2 + 0.08)
    arm = 0.18
    for s in (-1, 1):                                               # accoudoirs arrondis
        b.box((s * (w / 2 - arm / 2), z0, 0.1), (arm, d, 0.5), color)
        b.blob((s * (w / 2 - arm / 2), z0, 0.6), 0.5, color, (arm, d, 0.1))
    seat_w = (w - 2 * arm) / seats
    for i in range(seats):                                          # coussins d'assise et de dossier
        x = -w / 2 + arm + seat_w * (i + 0.5)
        soft_box(b, x, z0 + 0.08, 0.4, seat_w - 0.03, d - 0.3, 0.14, color)
        soft_box(b, x, z0 - d / 2 + 0.16, 0.42, seat_w - 0.04, 0.24, 0.46, color)
    b.blob((-w / 2 + arm + 0.22, z0 - 0.05, 0.68), 0.16, "cushion", (1.0, 0.5, 1.0))  # coussin déco
    # Plaid jeté sur l'accoudoir.
    b.box((w / 2 - arm / 2, z0 + 0.05, 0.6), (arm + 0.04, 0.5, 0.03), "flower_lavender")
    b.box((w / 2 - arm / 2 + arm / 2 + 0.015, z0 + 0.05, 0.3), (0.03, 0.5, 0.32), "flower_lavender")
    if seats > 1:
        b.blob((w / 2 - arm - 0.22, z0 - 0.05, 0.68), 0.16, "flower_yellow", (1.0, 0.5, 1.0))


def coffee_table(b, W, D, color):
    w, d = min(1.2, W - 0.4), 0.6
    b.box((0, 0, 0.36), (w, d, 0.06), color)
    b.box((0, 0, 0.1), (w - 0.1, d - 0.1, 0.03), color)            # tablette du bas
    legs(b, w, d, 0.36, "wood_dark", inset=0.05)
    b.cylinder((-0.3, 0, 0.42), 0.06, 0.14, "flower_lavender", 10, top_radius=0.045)
    b.box((0.25, 0.05, 0.42), (0.24, 0.17, 0.04), "flower_coral", 0.3)  # livres
    b.box((0.27, 0.04, 0.46), (0.22, 0.15, 0.03), "car_sky", 0.1)
    b.box((0.0, -0.12, 0.42), (0.3, 0.2, 0.015), "wood")                       # plateau
    for x in (-0.07, 0.07):                                                     # tasses
        b.cylinder((x, -0.12, 0.435), 0.035, 0.07, "porcelain", 10)
        b.cylinder((x, -0.12, 0.5), 0.028, 0.004, "wood_dark", 10)
    b.box((0.1, 0.18, 0.42), (0.05, 0.16, 0.02), "dark", 0.4)                  # télécommande


def tv_stand(b, W, D, color):
    w, d = W - 0.3, 0.42
    z0 = -D / 2 + MARGIN + d / 2
    b.box((0, z0, 0.1), (w, d, 0.42), color)
    legs(b, w, d, 0.1, "wood_dark", inset=0.06, back=z0 - d / 2 + 0.06)
    for s in (-1, 1):
        b.box((s * w / 4, z0 + d / 2, 0.16), (w / 2 - 0.06, 0.02, 0.3), "wood")
    b.box((0, z0 - 0.04, 0.52), (0.3, 0.16, 0.03), "dark")             # pied de l'écran
    b.box((0, z0 - 0.04, 0.55), (0.06, 0.04, 0.12), "dark")
    b.box((0, z0 - 0.04, 0.64), (1.25, 0.05, 0.72), "dark")             # écran
    b.box((0, z0 - 0.01, 0.67), (1.18, 0.01, 0.66), "screen")
    b.box((0.55, z0 + 0.06, 0.52), (0.14, 0.1, 0.05), "white")           # console
    b.cylinder((-w / 2 + 0.14, z0, 0.52), 0.08, 0.14, "flower_coral", 12, top_radius=0.1)  # plante en pot
    import plantes
    from mathutils import Vector
    plantes.tropical_clump(b, Vector((-w / 2 + 0.14, -z0, 0.66)), random.Random(11), 0.35, 5)
    b.box((-w / 2 + 0.42, z0 + 0.02, 0.52), (0.2, 0.15, 0.05), "flower_yellow", 0.1)  # pile de livres
    b.box((-w / 2 + 0.42, z0 + 0.02, 0.57), (0.18, 0.13, 0.04), "car_mint", 0.25)


def bookshelf(b, W, D, color):
    w, d, h = 0.84, 0.32, 1.85
    z0 = -D / 2 + MARGIN + d / 2
    b.box((0, z0 - d / 2 + 0.01, 0.0), (w, 0.02, h), "wood")            # fond
    for s in (-1, 1):
        b.box((s * (w / 2 - 0.02), z0, 0.0), (0.04, d, h), color)
    rng = random.Random(5)
    for level in range(5):
        y = 0.04 + level * 0.44
        b.box((0, z0, y), (w, d, 0.03), color)
        if level == 4:
            break
        x = -w / 2 + 0.06
        while x < w / 2 - 0.12:
            t = rng.uniform(0.03, 0.06)
            hb = rng.uniform(0.22, 0.32)
            b.box((x + t / 2, z0 + 0.02, y + 0.03), (t, d - 0.08, hb), rng.choice(FLOWERS + ("car_sky", "car_mint")))
            x += t + 0.005
            if rng.random() < 0.12:
                x += 0.08
    b.box((0, z0, h - 0.03), (w + 0.03, d + 0.02, 0.04), color)
    # Objets de décoration : un vase et une boîte sur le dessus, une figurine sur une étagère.
    b.cylinder((-0.22, z0, h + 0.01), 0.06, 0.2, "flower_lavender", 10, top_radius=0.04)
    b.box((0.2, z0, h + 0.01), (0.18, 0.14, 0.1), "wood_dark")
    b.blob((0.3, z0 + 0.02, 0.04 + 3 * 0.44 + 0.1), 0.06, "porcelain", (0.7, 0.7, 1.3))


def floor_lamp(b, W, D, color):
    b.cylinder((0, 0, 0.0), 0.16, 0.04, "dark", 14)
    b.cylinder((0, 0, 0.04), 0.018, 1.4, "dark", 6)
    b.cylinder((0, 0, 1.36), 0.24, 0.32, color, 14, top_radius=0.16)
    b.cylinder((0, 0, 1.38), 0.15, 0.04, "lamp", 12)


def plant(b, W, D, color):
    b.cylinder((0, 0, 0.0), 0.16, 0.36, color, 14, top_radius=0.2)
    b.cylinder((0, 0, 0.34), 0.18, 0.03, "soil", 14)
    import plantes
    from mathutils import Vector
    plantes.tropical_clump(b, Vector((0.0, 0.0, 0.36)), random.Random(7), 0.8, 8)


# ---------------------------------------------------------------- cuisine
def counter_body(b, W, D, color, z0, d):
    w = W - 0.04
    b.box((0, z0, 0.08), (w - 0.04, d - 0.06, 0.78), color)
    b.box((0, z0 - 0.03, 0.0), (w - 0.1, d - 0.14, 0.08), "dark")       # plinthe
    b.box((0, z0 + 0.01, 0.86), (w, d + 0.02, 0.05), "porcelain")         # plan de travail
    b.box((0, z0 - d / 2 + 0.01, 0.91), (w, 0.02, 0.4), "glass_light")    # crédence
    return w


def kitchen_counter(b, W, D, color):
    d = 0.62
    z0 = -D / 2 + MARGIN + d / 2 - 0.02
    w = counter_body(b, W, D, color, z0, d)
    b.box((0, z0 + d / 2 - 0.02, 0.62), (w - 0.08, 0.02, 0.005), "dark")  # tiroir / porte
    b.box((0, z0 + d / 2 - 0.01, 0.7), (0.16, 0.03, 0.025), "metal")
    b.box((0, z0 + d / 2 - 0.01, 0.42), (0.025, 0.03, 0.14), "metal")
    b.box((-0.2, z0 - 0.05, 0.91), (0.32, 0.22, 0.02), "wood")           # planche à découper
    b.blob((0.2, z0 - 0.05, 0.96), 0.06, "flower_coral")                 # fruits
    b.blob((0.26, z0 - 0.02, 0.95), 0.05, "flower_yellow")
    for i, c in enumerate(("glass_light", "glass_light", "glass_light")):  # bocaux (riz, mil, épices)
        x = -w / 2 + 0.12 + i * 0.13
        b.cylinder((x, z0 - d / 2 + 0.1, 0.91), 0.05, 0.16 - 0.03 * i, c, 12)
        b.cylinder((x, z0 - d / 2 + 0.1, 1.07 - 0.03 * i), 0.052, 0.025, ("wood", "flower_coral", "car_sky")[i], 12)
        b.cylinder((x, z0 - d / 2 + 0.1, 0.915), 0.045, 0.09 - 0.02 * i, ("white", "flower_yellow", "flower_coral")[i], 12)
    b.cylinder((w / 2 - 0.14, z0 - d / 2 + 0.12, 0.91), 0.05, 0.14, "porcelain", 12)   # pot à ustensiles
    for k in range(3):
        b.cylinder((w / 2 - 0.15 + k * 0.015, z0 - d / 2 + 0.12, 1.0), 0.008, 0.14, ("wood", "metal", "wood_dark")[k], 6)
    b.cylinder((w / 2 - 0.32, z0 - 0.02, 0.91), 0.08, 0.16, "metal", 14, top_radius=0.06)  # bouilloire
    b.cylinder((w / 2 - 0.32, z0 - 0.02, 1.07), 0.03, 0.03, "dark", 10)


def kitchen_sink(b, W, D, color):
    d = 0.62
    z0 = -D / 2 + MARGIN + d / 2 - 0.02
    w = counter_body(b, W, D, color, z0, d)
    b.box((0, z0 + 0.02, 0.87), (w * 0.55, d * 0.6, 0.05), "basin")      # cuve
    b.box((0, z0 + 0.02, 0.88), (w * 0.5, d * 0.52, 0.05), "metal")
    b.cylinder((0, z0 - d / 2 + 0.08, 0.91), 0.025, 0.28, "metal", 8)    # robinet
    b.segment_box((0, z0 - d / 2 + 0.08), (0, z0 - d / 2 + 0.26), 0.035, 0.035, "metal", 1.15)
    rx = w / 2 - 0.2                                                      # égouttoir et assiettes
    b.box((rx, z0, 0.91), (0.32, 0.26, 0.02), "metal")
    for k in range(4):
        b.box((rx - 0.1 + k * 0.06, z0, 0.93), (0.012, 0.22, 0.2), "porcelain")
    b.cylinder((-w / 2 + 0.12, z0 - d / 2 + 0.1, 0.91), 0.03, 0.16, "car_mint", 10)  # savon à vaisselle
    b.box((-w / 2 + 0.24, z0 - d / 2 + 0.1, 0.91), (0.1, 0.06, 0.03), "flower_yellow")  # éponge
    for s in (-1, 1):
        b.box((s * w / 4, z0 + d / 2 - 0.01, 0.42), (0.025, 0.03, 0.14), "metal")


def stove(b, W, D, color):
    w, d = 0.72, 0.62
    z0 = -D / 2 + MARGIN + d / 2 - 0.02
    b.box((0, z0, 0.0), (w, d, 0.9), color)
    b.box((0, z0 + d / 2, 0.12), (w - 0.1, 0.02, 0.5), "screen")          # porte du four
    b.box((0, z0 + d / 2 + 0.02, 0.58), (w - 0.2, 0.03, 0.025), "metal")
    for i in range(4):                                                     # boutons
        b.cylinder((-0.24 + i * 0.16, z0 + d / 2 + 0.01, 0.75), 0.025, 0.04, "dark", 8)
    for x in (-0.17, 0.17):                                                # feux
        for z in (-0.13, 0.13):
            b.cylinder((x, z0 + z, 0.9), 0.1, 0.015, "burner", 14)
            b.cylinder((x, z0 + z, 0.915), 0.05, 0.01, "dark", 10)
    b.cylinder((0.17, z0 + 0.13, 0.925), 0.12, 0.16, "flower_coral", 14)  # marmite
    b.cylinder((0.17, z0 + 0.13, 1.085), 0.12, 0.02, "dark", 14)
    b.box((0, z0 - d / 2 + 0.03, 0.9), (w, 0.06, 0.2), color)              # dosseret


def fridge(b, W, D, color):
    w, d, h = 0.72, 0.68, 1.82
    z0 = -D / 2 + MARGIN + d / 2 - 0.02
    b.box((0, z0, 0.04), (w, d, h - 0.04), color)
    b.blob((0, z0, h), 0.5, color, (w, d, 0.06))
    b.box((0, z0, 0.0), (w - 0.06, d - 0.06, 0.05), "dark")
    front = z0 + d / 2
    b.box((0, front + 0.005, 1.15), (w - 0.02, 0.01, 0.015), "dark")       # séparation des portes
    for y0, length in ((1.3, 0.35), (0.6, 0.45)):
        b.box((w / 2 - 0.08, front + 0.03, y0), (0.03, 0.03, length), "metal")
    b.box((-0.12, front + 0.006, 1.45), (0.12, 0.01, 0.09), "flower_yellow", 0.1)  # magnets et dessin
    b.box((0.02, front + 0.006, 1.5), (0.1, 0.01, 0.13), "flower_pink", -0.08)


def dining_table(b, W, D, color):
    w, d = W - 0.4, D - 0.2
    b.box((0, 0, 0.72), (w, d, 0.05), color)
    legs(b, w, d, 0.72, color, inset=0.07, radius=0.04)
    b.box((0, 0, 0.77), (w * 0.55, 0.32, 0.005), "fabric_white")          # chemin de table
    b.cylinder((0, 0, 0.775), 0.08, 0.06, "porcelain", 12)                 # coupe de fruits
    for i, c in enumerate(("flower_coral", "flower_yellow", "leaf_b")):
        b.blob((-0.04 + i * 0.04, 0.0 + (i % 2) * 0.03, 0.86), 0.045, c)
    for s in (-1, 1):                                                       # sets de table
        b.box((s * w * 0.3, d * 0.28, 0.77), (0.38, 0.28, 0.004), "flower_lavender")
        b.box((s * w * 0.3, -d * 0.28, 0.77), (0.38, 0.28, 0.004), "flower_lavender")
    b.cylinder((w * 0.18, -0.05, 0.775), 0.05, 0.2, "glass_light", 12, top_radius=0.035)  # carafe d'eau


def chair(b, W, D, color):
    s = 0.44
    b.box((0, 0.04, 0.44), (s, s, 0.05), "wood")
    soft_box(b, 0, 0.04, 0.49, s - 0.04, s - 0.04, 0.05, color)
    for x in (-s / 2 + 0.03, s / 2 - 0.03):
        for z in (-s / 2 + 0.07, s / 2 + 0.01):
            b.cylinder((x, z, 0.0), 0.02, 0.44, "wood", 6)
    for x in (-s / 2 + 0.03, s / 2 - 0.03):                                 # dossier vers l'arrière (-Z)
        b.box((x, -s / 2 + 0.07, 0.44), (0.035, 0.035, 0.46), "wood")
    b.box((0, -s / 2 + 0.07, 0.72), (s - 0.04, 0.03, 0.16), "wood")


# ---------------------------------------------------------------- salle de bain
def toilet(b, W, D, color):
    z0 = -D / 2 + MARGIN
    b.box((0, z0 + 0.12, 0.38), (0.44, 0.2, 0.42), "porcelain")             # réservoir
    b.box((0, z0 + 0.12, 0.8), (0.46, 0.22, 0.03), color)
    b.cylinder((0, z0 + 0.42, 0.0), 0.15, 0.3, "porcelain", 14, top_radius=0.19)  # pied
    b.blob((0, z0 + 0.45, 0.36), 0.5, "porcelain", (0.4, 0.5, 0.14))        # cuvette
    b.blob((0, z0 + 0.45, 0.44), 0.5, color, (0.38, 0.47, 0.04))            # abattant
    b.box((0.16, z0 + 0.12, 0.72), (0.05, 0.02, 0.02), "metal")


def bathroom_sink(b, W, D, color):
    z0 = -D / 2 + MARGIN
    b.cylinder((0, z0 + 0.22, 0.0), 0.09, 0.7, "porcelain", 12, top_radius=0.12)  # colonne
    b.blob((0, z0 + 0.26, 0.78), 0.5, "porcelain", (0.56, 0.44, 0.16))       # vasque
    b.blob((0, z0 + 0.28, 0.84), 0.5, "basin", (0.42, 0.3, 0.04))
    b.cylinder((0, z0 + 0.08, 0.82), 0.02, 0.16, "metal", 8)
    b.segment_box((0, z0 + 0.08), (0, z0 + 0.18), 0.03, 0.03, "metal", 0.96)
    b.box((0, z0 + 0.015, 1.05), (0.56, 0.03, 0.72), "white")                # miroir et son cadre
    b.box((0, z0 + 0.032, 1.09), (0.5, 0.01, 0.64), "mirror")
    b.box((0, z0 + 0.06, 1.0), (0.4, 0.1, 0.02), "porcelain")                 # tablette
    b.cylinder((-0.12, z0 + 0.07, 1.02), 0.025, 0.1, "flower_pink", 8)        # gobelet et brosses
    b.cylinder((0.1, z0 + 0.07, 1.02), 0.03, 0.12, "car_mint", 8)
    b.box((0.2, z0 + 0.3, 0.84), (0.08, 0.05, 0.03), "flower_coral")             # savon
    b.box((-0.32, z0 + 0.2, 0.6), (0.03, 0.26, 0.4), "car_sky")                  # serviette suspendue


def shower(b, W, D, color):
    w = W - 2 * MARGIN - 0.04
    b.box((0, 0, 0.0), (w, w, 0.1), "porcelain")                               # receveur
    b.box((0, 0, 0.1), (w - 0.1, w - 0.1, 0.005), color)
    b.cylinder((0, 0, 0.1), 0.04, 0.006, "metal", 10)                           # bonde
    for x in (-w / 2, w / 2):                                                   # parois vitrées (côtés)
        b.box((x, 0, 0.1), (0.02, w, 1.9), "glass_light")
    b.box((w / 4, w / 2, 0.1), (w / 2, 0.02, 1.9), "glass_light")               # porte à moitié ouverte
    for x in (-w / 2, w / 2):
        b.box((x, w / 2, 0.1), (0.04, 0.04, 1.9), "metal")
    b.box((0, -w / 2 + 0.02, 0.1), (w, 0.03, 2.0), "white")                     # paroi du fond carrelée
    b.cylinder((0, -w / 2 + 0.06, 0.9), 0.015, 1.1, "metal", 6)                 # colonne de douche
    b.segment_box((0, -w / 2 + 0.06), (0, -w / 2 + 0.3), 0.03, 0.03, "metal", 2.0)
    b.cylinder((0, -w / 2 + 0.3, 1.95), 0.11, 0.03, "metal", 14)
    b.box((0.2, -w / 2 + 0.06, 1.0), (0.12, 0.06, 0.08), "metal")


def bathtub(b, W, D, color):
    w, d = W - 0.2, D - 2 * MARGIN
    b.box((0, 0, 0.0), (w, d, 0.5), "porcelain")
    b.blob((0, 0, 0.5), 0.5, "porcelain", (w, d, 0.08))
    b.box((0, 0.02, 0.36), (w - 0.18, d - 0.2, 0.2), "basin")                  # intérieur
    b.box((0, 0.02, 0.4), (w - 0.24, d - 0.26, 0.16), color)                  # eau
    b.box((0, d / 2 - 0.01, 0.05), (w - 0.1, 0.02, 0.38), color)               # tablier coloré
    b.cylinder((w / 2 - 0.16, -d / 2 + 0.08, 0.5), 0.025, 0.2, "metal", 8)     # robinet
    b.segment_box((w / 2 - 0.16, -d / 2 + 0.08), (w / 2 - 0.16, -d / 2 + 0.24), 0.035, 0.035, "metal", 0.68)
    soft_box(b, -w / 2 + 0.2, 0.02, 0.5, 0.26, 0.42, 0.08, "cushion")          # appui-tête
    b.blob((0.3, 0.1, 0.6), 0.07, "flower_yellow")                             # canard
    soft_box(b, w / 2 - 0.25, d / 2 - 0.12, 0.5, 0.36, 0.2, 0.06, "car_sky", round_top=False)  # serviette pliée
    for k, c in enumerate(("flower_pink", "car_mint", "white")):              # flacons
        b.cylinder((-w / 2 + 0.12 + k * 0.08, -d / 2 + 0.1, 0.55), 0.03, 0.14 - 0.02 * k, c, 10)


# ---------------------------------------------------------------- bureau
def desk(b, W, D, color):
    w, d = W - 0.3, 0.66
    z0 = -D / 2 + MARGIN + d / 2
    b.box((0, z0, 0.72), (w, d, 0.04), color)
    b.box((w / 2 - 0.22, z0, 0.0), (0.4, d - 0.06, 0.72), "white")              # caisson à tiroirs
    for i in range(3):
        b.box((w / 2 - 0.22, z0 + d / 2 - 0.02, 0.06 + i * 0.22), (0.36, 0.02, 0.18), "flower_lavender")
    for x in (-w / 2 + 0.05,):
        for z in (-d / 2 + 0.05, d / 2 - 0.05):
            b.cylinder((x, z0 + z, 0.0), 0.025, 0.72, "dark", 6)
    b.box((-0.1, z0 + 0.08, 0.76), (0.34, 0.24, 0.015), "metal")                 # ordinateur portable
    f_back = z0 - 0.04
    b.segment_box((-0.27, f_back), (0.07, f_back), 0.012, 0.22, "metal", 0.775)
    b.segment_box((-0.26, f_back + 0.008), (0.06, f_back + 0.008), 0.004, 0.19, "screen", 0.79)
    b.cylinder((-w / 2 + 0.2, z0 - 0.15, 0.76), 0.07, 0.02, "dark", 10)         # lampe de bureau
    b.cylinder((-w / 2 + 0.2, z0 - 0.15, 0.78), 0.012, 0.32, "dark", 6)
    b.cylinder((-w / 2 + 0.2, z0 - 0.08, 1.04), 0.09, 0.12, "flower_yellow", 10, top_radius=0.05)
    b.box((0.25, z0 + 0.1, 0.76), (0.2, 0.14, 0.05), "flower_coral", -0.2)       # cahiers
    b.cylinder((0.12, z0 - 0.2, 0.76), 0.04, 0.09, "porcelain", 10)             # tasse
    b.cylinder((0.3, z0 - 0.22, 0.76), 0.035, 0.1, "car_sky", 10)               # pot à crayons
    for k in range(3):
        b.cylinder((0.29 + k * 0.012, z0 - 0.22, 0.84), 0.005, 0.08, ("flower_yellow", "flower_coral", "dark")[k], 6)


def office_chair(b, W, D, color):
    for i in range(5):                                                          # piétement étoile à roulettes
        a = i / 5 * math.tau
        b.segment_box((0, 0), (0.28 * math.cos(a), 0.28 * math.sin(a)), 0.04, 0.04, "dark", 0.06)
        b.blob((0.28 * math.cos(a), 0.28 * math.sin(a), 0.04), 0.035, "dark")
    b.cylinder((0, 0, 0.08), 0.03, 0.36, "metal", 8)
    soft_box(b, 0, 0.02, 0.44, 0.46, 0.44, 0.08, color)
    b.box((0, -0.2, 0.5), (0.04, 0.04, 0.2), "dark")
    soft_box(b, 0, -0.22, 0.62, 0.42, 0.07, 0.4, color)
    for s in (-1, 1):
        b.box((s * 0.25, 0.02, 0.52), (0.03, 0.26, 0.03), "dark")
        b.box((s * 0.25, 0.02, 0.62), (0.06, 0.24, 0.025), "dark")


# Recette de chaque meuble du catalogue (id -> fonction(b, W, D, couleur)).
RECIPES = {
    "bed_single": lambda b, W, D, c: bed(b, W, D, c, 1),
    "bed_double": lambda b, W, D, c: bed(b, W, D, c, 2),
    "crib": crib, "nightstand": nightstand, "wardrobe": wardrobe, "dresser": dresser,
    "sofa": lambda b, W, D, c: sofa(b, W, D, c, max(1, round(W))),
    "armchair": lambda b, W, D, c: sofa(b, W, D, c, 1),
    "coffee_table": coffee_table, "tv_stand": tv_stand, "bookshelf": bookshelf, "floor_lamp": floor_lamp,
    "plant": plant, "kitchen_counter": kitchen_counter, "kitchen_sink": kitchen_sink, "stove": stove, "fridge": fridge,
    "dining_table": dining_table, "chair": chair, "toilet": toilet, "bathroom_sink": bathroom_sink, "shower": shower,
    "bathtub": bathtub, "desk": desk, "office_chair": office_chair,
}
