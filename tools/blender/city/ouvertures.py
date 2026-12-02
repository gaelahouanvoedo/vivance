"""Portes et fenêtres des maisons : un modèle par entrée <Opening> du catalogue (data/tuning/build_catalog.xml).

Repère local d'une ouverture : le mur suit l'axe X (de -0,5 à +0,5 m : une case), son épaisseur est centrée sur
Z = 0, le sol est à Y = 0. Ouverture de porte : 0 -> 2,1 m ; fenêtre : allège à 0,9 m, haut à 2,1 m (comme les
murs dessinés par le moteur). Le battant d'une porte est un modèle à part (<id>_battant.glb), son origine sur la
charnière : il s'étend vers +X ; le moteur le fait pivoter quand un personnage passe.
Style Paralives : moulures douces, couleurs pastel unies (le moteur ajoute l'ombrage et les contours)."""
from .common import PALETTE
from .mobilier import col

PALETTE.update({"glass_light": "#D7ECF5", "metal": "#C9C6CF", "gold": "#F6D776", "white": "#F8F6F2",
                "wood_dark": "#946746"})
WALL = 0.15            # épaisseur des murs du moteur
DOOR_H = 2.1
SILL, TOP = 0.9, 2.1
LEAF_W = 0.84


def casing(b, x0, x1, y0, y1, color, depth=WALL + 0.04, width=0.07, bottom=True):
    """Chambranle : montants et linteau qui dépassent légèrement des deux faces du mur."""
    b.box((x0 - width / 2, 0.0, y0), (width, depth, y1 - y0), color)
    b.box((x1 + width / 2, 0.0, y0), (width, depth, y1 - y0), color)
    b.box(((x0 + x1) / 2, 0.0, y1), (x1 - x0 + 2 * width, depth, width), color)
    if bottom:
        b.box(((x0 + x1) / 2, 0.0, y0 - width), (x1 - x0 + 2 * width, depth, width), color)


# ---------------------------------------------------------------- portes (cadre + battant)
def door_frame(b, color):
    casing(b, -0.45, 0.45, 0.0, DOOR_H, "white", bottom=False)
    b.box((0.0, 0.0, 0.0), (0.9, WALL, 0.02), "wood_dark")  # seuil


def door_leaf(b, style, color):
    t = 0.045
    if style == "door_glass":
        b.box((LEAF_W / 2, 0.0, 0.0), (LEAF_W, t, 0.1), "white")
        b.box((LEAF_W / 2, 0.0, DOOR_H - 0.12), (LEAF_W, t, 0.1), "white")
        b.box((0.05, 0.0, 0.1), (0.1, t, DOOR_H - 0.22), "white")
        b.box((LEAF_W - 0.05, 0.0, 0.1), (0.1, t, DOOR_H - 0.22), "white")
        b.box((LEAF_W / 2, 0.0, 0.1), (LEAF_W - 0.2, 0.012, DOOR_H - 0.22), "glass_light")
        b.box((LEAF_W / 2, 0.0, 1.0), (LEAF_W - 0.2, t, 0.05), "white")  # traverse
        knob = "metal"
    else:
        leaf = col(color)
        b.box((LEAF_W / 2, 0.0, 0.0), (LEAF_W, t, DOOR_H - 0.02), leaf)
        trim = "white" if style == "door_lavender" else "wood_dark"
        for y0, h in ((0.15, 0.75), (1.05, 0.85)):  # panneaux moulurés sur les deux faces
            for side in (-1, 1):
                b.box((LEAF_W / 2, side * (t / 2 + 0.004), y0), (LEAF_W - 0.22, 0.008, h), trim)
                b.box((LEAF_W / 2, side * (t / 2 + 0.008), y0 + 0.04), (LEAF_W - 0.3, 0.008, h - 0.08), leaf)
        knob = "gold" if style == "door_lavender" else "metal"
    for side in (-1, 1):  # poignées des deux côtés
        b.blob((LEAF_W - 0.08, side * 0.06, 1.0), 0.035, knob)


# ---------------------------------------------------------------- fenêtres
def window(b, style, color):
    casing(b, -0.46, 0.46, SILL, TOP, "white")
    for side in (-1, 1):  # appuis
        b.box((0.0, side * (WALL / 2 + 0.04), SILL - 0.1), (1.0, 0.1, 0.05), "white")
    b.box((0.0, 0.0, SILL), (0.92, 0.012, TOP - SILL), "glass_light")
    frame = "white"
    b.box((0.0, 0.0, SILL), (0.05, 0.05, TOP - SILL), frame)            # meneau
    if style == "window_grid":
        b.box((-0.23, 0.0, SILL), (0.025, 0.04, TOP - SILL), frame)
        b.box((0.23, 0.0, SILL), (0.025, 0.04, TOP - SILL), frame)
        for y in (SILL + 0.4, SILL + 0.8):
            b.box((0.0, 0.0, y), (0.92, 0.04, 0.025), frame)
    else:
        b.box((0.0, 0.0, SILL + 0.78), (0.92, 0.04, 0.035), frame)         # imposte
    if style == "window_shutters":
        shutter = col(color)
        for sx in (-1, 1):  # volets ouverts contre la façade (côté +Z)
            x = sx * 0.74
            b.box((x, WALL / 2 + 0.03, SILL), (0.46, 0.035, TOP - SILL), shutter)
            for k in range(6):
                b.box((x, WALL / 2 + 0.052, SILL + 0.12 + k * 0.19), (0.4, 0.012, 0.05), "white")


RECIPES_DOOR = {"door_wood", "door_lavender", "door_glass"}
RECIPES_WINDOW = {"window_simple", "window_shutters", "window_grid"}
