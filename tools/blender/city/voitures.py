"""Voitures réalistes de Lilas-sur-Mer (aucune marque) : berline, citadine, SUV, minibus, pick-up.

Carrosserie d'un seul tenant : sections transversales le long de la voiture (bas de caisse, flanc galbé, épaule,
habitacle qui se resserre vers le toit) reliées en une surface, lissée par subdivision (Catmull-Clark, plis
marqués à l'épaule et au bas de caisse), puis passages de roues découpés (booléen). Les zones (vitres, montants,
phares, feux, calandre, boucliers) sont tracées par des coupes planes exactes (ceinture de caisse, montants A, B,
C parallèles aux pare-brise et lunette) avant d'être colorées ; vitres et optiques encastrées (joint noir).
Joints de portes, de capot et de malle, poignées, rétroviseurs, plaques (sans inscription) : posés sur la surface
par lancer de rayons. Roues : pneu au flanc arrondi, jante à branches, disque de frein.

Repère Blender : l'avant vers +Y (le jeu : -Z), origine au sol au centre, dimensions réelles. Matériaux VEHICULE_*
(shadeVehicle du moteur : vernis, reflets, vitres teintées).

    tools/blender/build_voitures.py   (exporte assets/city/vehicules/<nom>.glb)
"""
import math

import bmesh
import bpy
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

from . import common

# Peintures (métallisées par le moteur) et pièces. Couleurs réalistes, pas la palette pastel de l'interface.
PAINT = {
    "car_white": "#E8E9E7", "car_silver": "#A9AEB4", "car_graphite": "#4A4F56", "car_black": "#16171A",
    "car_navy": "#1E2B45", "car_red": "#8C1A1F", "car_sand": "#B7A687", "car_green": "#2E4C3C", "car_blue": "#2A5A8C",
    "taxi_yellow": "#F0BE2C", "cab_blue": "#B9C7D6",
    "car_pearl": "#EEEDE8", "car_mint": "#A9D7C2", "car_champagne": "#C9B48E", "car_lilac": "#B7A9CC",
}
PARTS = {
    "car_trim": ("#151619", "VEHICULE_pneu"), "car_glass": ("#18212A", "VEHICULE_vitre"),
    "car_headlamp": ("#DCE4EA", "VEHICULE_chrome"), "car_taillamp": ("#951219", "VEHICULE_vitre"),
    "car_indicator": ("#D9861C", "VEHICULE_vitre"), "car_rim": ("#B5B9BF", "VEHICULE_chrome"),
    "car_tyre": ("#1C1C1F", "VEHICULE_pneu"), "car_chrome": ("#D3D6DA", "VEHICULE_chrome"),
    "car_brake": ("#55585C", "VEHICULE_chrome"), "car_plate": ("#EDEDE8", None), "car_sign": ("#FFF3CF", "LAMPE_lumiere"),
    "car_interior": ("#2B2B2E", None),
    # Style moderne : montants et toit en verre noir brillant, bandeaux lumineux, pales sombres des jantes.
    "car_gloss": ("#0E1013", "VEHICULE_chrome"), "car_roofglass": ("#101418", "VEHICULE_vitre"),
    "car_ledbar": ("#F4F7FF", "LAMPE_lumiere"), "car_ledred": ("#C4141E", "LAMPE_lumiere"),
    "car_blade": ("#2A2D31", "VEHICULE_chrome"), "car_seat": ("#3B3936", "MEUBLE_tissu"), "car_dash": ("#232326", None),
    # Robotaxis Cab : lettrage gris anthracite, capteurs en verre noir, anneau lumineux cyan du dôme.
    "cab_text": ("#3A4048", None), "cab_sensor": ("#0D1013", "VEHICULE_vitre"), "cab_light": ("#3CD2DE", "LAMPE_lumiere"),
}
GLASS_ALPHA = 0.62   # vitres teintées foncées (voitures récentes) : on devine l intérieur (sièges, volant)


def register():
    for name, color in PAINT.items():
        common.PALETTE[name] = color
        common.MINERAL[name] = "VEHICULE_carrosserie"
    for name, (color, kind) in PARTS.items():
        common.PALETTE[name] = color
        if kind:
            common.MINERAL[name] = kind
    common.TRANSPARENT["car_glass"] = GLASS_ALPHA


# ---------------------------------------------------------------- silhouettes (u : mètres depuis l'avant)
# top : profil du dessus ; bottom : bas de caisse ; hw : demi-largeur ; ws / rw : pare-brise (base, haut) et lunette
# (haut, base) ; belt : ceinture de caisse à la base du pare-brise et de la lunette ; roof : resserrement du toit ;
# pillars : montants entre vitres latérales ; cpillar : épaisseur du dernier montant ; doors : joints de portes ;
# axles, wheel, tyre : roues ; lamps / tails : (z0, z1, |x|0, |x|1) ; grille : (z0, z1, |x|) ou None.
SEAT_RISE = 0.16   # dessus de l'assise au-dessus du plancher (m)

BERLINE = dict(
    length=4.62, wheel=0.33, tyre=0.225, axles=(0.95, 3.67), arch=0.065,
    top=[(0.0, 0.54), (0.04, 0.70), (0.20, 0.80), (0.60, 0.86), (1.12, 0.93), (1.82, 1.42), (2.95, 1.45),
         (3.62, 1.03), (4.35, 0.99), (4.55, 0.92), (4.62, 0.64)],
    bottom=[(0.0, 0.30), (0.25, 0.25), (0.95, 0.29), (3.8, 0.29), (4.62, 0.33)],
    hw=[(0.0, 0.70), (0.10, 0.84), (0.40, 0.89), (2.3, 0.90), (4.2, 0.885), (4.50, 0.83), (4.62, 0.73)],
    ws=(1.12, 1.82), rw=(2.95, 3.62), belt=(0.93, 1.03), roof=0.76,
    pillars=[(2.31, 2.40)], cpillar=0.24, doors=[1.42, 2.355, 3.24],
    lamps=(0.62, 0.75, 0.48, 0.86), tails=(0.80, 0.93, 0.42, 0.88), grille=(0.50, 0.61, 0.40),
    hood=0.22, trunk=(3.70, 4.47), cladding=False,
)
CITADINE = dict(
    length=3.96, wheel=0.31, tyre=0.205, axles=(0.80, 3.30), arch=0.06,
    top=[(0.0, 0.54), (0.04, 0.70), (0.18, 0.80), (0.55, 0.86), (0.95, 0.93), (1.66, 1.47), (3.40, 1.48),
         (3.86, 1.08), (3.93, 0.98), (3.96, 0.64)],
    bottom=[(0.0, 0.30), (0.22, 0.26), (0.80, 0.29), (3.4, 0.29), (3.96, 0.33)],
    hw=[(0.0, 0.66), (0.10, 0.80), (0.35, 0.85), (2.0, 0.86), (3.6, 0.85), (3.88, 0.80), (3.96, 0.71)],
    ws=(0.95, 1.66), rw=(3.40, 3.86), belt=(0.93, 1.05), roof=0.78,
    pillars=[(2.07, 2.15)], cpillar=0.30, doors=[1.16, 2.11, 2.95],
    lamps=(0.64, 0.77, 0.44, 0.82), tails=(0.84, 1.02, 0.60, 0.84), grille=(0.50, 0.60, 0.36),
    hood=0.20, trunk=(3.88, 3.88), cladding=False,
)
SUV = dict(
    length=4.66, wheel=0.37, tyre=0.25, axles=(0.96, 3.73), arch=0.07,
    top=[(0.0, 0.68), (0.04, 0.88), (0.20, 0.99), (0.70, 1.05), (1.15, 1.11), (1.86, 1.74), (4.22, 1.77),
         (4.56, 1.66), (4.62, 1.14), (4.66, 0.82)],
    bottom=[(0.0, 0.44), (0.25, 0.40), (0.96, 0.42), (3.8, 0.42), (4.66, 0.46)],
    hw=[(0.0, 0.76), (0.12, 0.89), (0.40, 0.925), (2.4, 0.935), (4.4, 0.925), (4.60, 0.87), (4.66, 0.80)],
    ws=(1.15, 1.86), rw=(4.24, 4.58), belt=(1.11, 1.17), roof=0.82,
    pillars=[(2.36, 2.45), (3.56, 3.65)], cpillar=0.10, doors=[1.42, 2.405, 3.46],
    lamps=(0.86, 0.98, 0.52, 0.88), tails=(1.02, 1.20, 0.62, 0.90), grille=(0.64, 0.84, 0.48),
    hood=0.24, trunk=(4.60, 4.60), cladding=True, rails=True,
)
MINIBUS = dict(
    length=5.10, wheel=0.34, tyre=0.215, axles=(0.95, 4.02), arch=0.065,
    top=[(0.0, 0.64), (0.04, 0.86), (0.25, 1.00), (0.55, 1.08), (0.72, 1.12), (1.32, 2.02), (1.48, 2.08),
         (4.95, 2.10), (5.07, 2.02), (5.09, 1.40), (5.10, 0.66)],
    bottom=[(0.0, 0.36), (0.25, 0.33), (0.95, 0.35), (4.6, 0.35), (5.10, 0.38)],
    hw=[(0.0, 0.82), (0.15, 0.93), (0.50, 0.96), (4.9, 0.96), (5.10, 0.92)],
    ws=(0.72, 1.32), rw=(4.99, 5.07), belt=(1.12, 1.15), roof=0.86,
    pillars=[(1.98, 2.06), (2.98, 3.06), (3.96, 4.04)], cpillar=0.10, doors=[1.38, 2.02, 2.10, 3.02],
    lamps=(0.88, 1.01, 0.55, 0.90), tails=(0.72, 1.22, 0.80, 0.93), grille=(0.66, 0.85, 0.50),
    hood=0.12, trunk=(5.04, 5.04), cladding=False,
)
PICKUP = dict(
    length=5.22, wheel=0.38, tyre=0.255, axles=(0.98, 4.12), arch=0.075,
    top=[(0.0, 0.74), (0.04, 0.93), (0.22, 1.05), (0.75, 1.11), (1.20, 1.17), (1.86, 1.81), (3.02, 1.83),
         (3.10, 1.26), (3.16, 1.23), (5.16, 1.23), (5.20, 1.10), (5.22, 0.82)],
    bottom=[(0.0, 0.50), (0.25, 0.46), (0.98, 0.48), (4.6, 0.48), (5.22, 0.52)],
    hw=[(0.0, 0.78), (0.12, 0.91), (0.40, 0.94), (5.0, 0.94), (5.22, 0.91)],
    ws=(1.20, 1.86), rw=(3.02, 3.10), belt=(1.17, 1.21), roof=0.82,
    pillars=[(2.46, 2.55)], cpillar=0.06, doors=[1.47, 2.505, 3.00],
    lamps=(0.94, 1.06, 0.56, 0.90), tails=(0.86, 1.16, 0.84, 0.95), grille=(0.68, 0.92, 0.52),
    hood=0.24, trunk=(5.20, 5.20), cladding=True, bed=(3.22, 5.13, 0.07, 0.82),
)


def _variant(base, **changes):
    spec = dict(base)
    spec.update(changes)
    return spec


LUXE = _variant(BERLINE, length=5.04,
                top=[(0.0, 0.56), (0.04, 0.72), (0.22, 0.82), (0.70, 0.88), (1.30, 0.95), (2.02, 1.44),
                     (3.25, 1.47), (3.98, 1.05), (4.77, 1.01), (4.97, 0.94), (5.04, 0.66)],
                hw=[(0.0, 0.72), (0.10, 0.86), (0.40, 0.92), (2.5, 0.93), (4.6, 0.915), (4.92, 0.85), (5.04, 0.75)],
                bottom=[(0.0, 0.30), (0.25, 0.25), (1.0, 0.28), (4.2, 0.28), (5.04, 0.33)],
                axles=(1.00, 4.02), wheel=0.345, tyre=0.245, ws=(1.30, 2.02), rw=(3.25, 3.98),
                pillars=[(2.56, 2.66)], doors=[1.62, 2.61, 3.56], trunk=(4.06, 4.88), chrome_grille=True)
ELECTRIQUE = _variant(BERLINE, grille=None, lamps=(0.66, 0.72, 0.40, 0.86))

# Voitures d'AutoRent (la ville est riche ; dessins à nous, aucune marque) : un 4x4 tout-terrain carré à garde au sol
# haute et gros pneus, une sportive basse et large à long capot et lunette fuyante, un roadster décapotable
# (open : habitacle ouvert, pare-brise seul, deux places).
TOUT_TERRAIN = dict(
    length=4.32, wheel=0.41, tyre=0.30, axles=(0.86, 3.30), arch=0.095,
    top=[(0.0, 0.80), (0.03, 1.02), (0.12, 1.10), (0.70, 1.14), (1.02, 1.18), (1.20, 1.86), (4.18, 1.88),
         (4.27, 1.84), (4.32, 1.02)],
    bottom=[(0.0, 0.58), (0.20, 0.52), (0.86, 0.55), (3.40, 0.55), (4.32, 0.60)],
    hw=[(0.0, 0.86), (0.05, 0.93), (0.30, 0.95), (4.10, 0.95), (4.32, 0.91)],
    ws=(1.02, 1.20), rw=(4.20, 4.29), belt=(1.18, 1.20), roof=0.93,
    pillars=[(2.30, 2.38), (3.28, 3.36)], cpillar=0.12, doors=[1.28, 2.34, 3.30],
    lamps=(0.92, 1.04, 0.62, 0.86), tails=(0.98, 1.16, 0.80, 0.92), grille=(0.74, 1.04, 0.56),
    hood=0.24, trunk=(4.30, 4.30), cladding=True, rails=True,
)
SPORTIVE = dict(
    length=4.52, wheel=0.35, tyre=0.24, axles=(1.08, 3.66), arch=0.06,
    top=[(0.0, 0.42), (0.04, 0.57), (0.30, 0.71), (0.90, 0.84), (1.62, 0.90), (2.22, 1.18), (2.80, 1.20),
         (3.90, 0.94), (4.36, 0.90), (4.48, 0.80), (4.52, 0.52)],
    bottom=[(0.0, 0.17), (0.30, 0.13), (1.08, 0.15), (3.70, 0.15), (4.52, 0.22)],
    hw=[(0.0, 0.76), (0.10, 0.92), (0.50, 0.97), (2.30, 0.98), (3.60, 1.00), (4.30, 0.95), (4.52, 0.84)],
    ws=(1.62, 2.22), rw=(2.80, 3.90), belt=(0.90, 0.94), roof=0.72,
    pillars=[(2.90, 2.98)], cpillar=0.30, doors=[1.66, 2.70, 2.71],
    lamps=(0.57, 0.66, 0.58, 0.92), tails=(0.78, 0.87, 0.50, 0.94), grille=(0.26, 0.44, 0.52),
    hood=0.14, trunk=(3.95, 4.40), cladding=False,
)
ROADSTER = _variant(SPORTIVE, length=4.40,
                    top=[(0.0, 0.44), (0.04, 0.58), (0.30, 0.71), (0.90, 0.84), (1.55, 0.90), (1.98, 1.16),
                         (2.05, 1.17), (2.40, 0.94), (4.20, 0.92), (4.36, 0.85), (4.40, 0.56)],
                    hw=[(0.0, 0.74), (0.10, 0.90), (0.50, 0.94), (2.30, 0.95), (3.60, 0.96), (4.20, 0.92), (4.40, 0.82)],
                    axles=(1.02, 3.52), ws=(1.55, 1.98), rw=(2.30, 2.40), belt=(0.90, 0.92), pillars=[],
                    cpillar=0.05, doors=[1.60, 2.55, 2.56], trunk=(2.95, 4.30), open=(1.99, 3.05))

# Robotaxis de l'appli Cab (voitures autonomes, sans chauffeur ni volant ; dessins à nous, aucune marque) : un petit
# deux-places tout en rondeurs (le moins cher), un SUV compact à toit fuyant, un van haut et cubique à porte coulissante.
CAB_MINI = dict(
    length=2.72, wheel=0.29, tyre=0.185, axles=(0.56, 2.18), arch=0.055,
    top=[(0.0, 0.50), (0.05, 0.66), (0.20, 0.78), (0.42, 0.86), (0.70, 1.16), (1.05, 1.47), (1.55, 1.56),
         (2.05, 1.50), (2.42, 1.27), (2.64, 0.96), (2.72, 0.62)],
    bottom=[(0.0, 0.28), (0.20, 0.22), (0.56, 0.24), (2.18, 0.24), (2.72, 0.30)],
    hw=[(0.0, 0.60), (0.12, 0.73), (0.40, 0.80), (1.40, 0.82), (2.40, 0.79), (2.62, 0.72), (2.72, 0.62)],
    ws=(0.52, 1.28), rw=(2.30, 2.62), belt=(0.86, 0.92), roof=0.80,
    pillars=[], cpillar=0.20, doors=[0.74, 1.86],
    lamps=(0.58, 0.70, 0.38, 0.62), tails=(0.80, 0.96, 0.48, 0.74), grille=None,
    hood=0.34, trunk=(2.64, 2.64), cladding=False, driverless=True,
)
CAB_SUV = dict(
    length=4.68, wheel=0.36, tyre=0.24, axles=(0.88, 3.88), arch=0.07,
    top=[(0.0, 0.60), (0.04, 0.80), (0.20, 0.92), (0.60, 0.98), (1.00, 1.04), (1.75, 1.52), (2.60, 1.57),
         (3.50, 1.48), (4.25, 1.20), (4.55, 1.10), (4.64, 0.95), (4.68, 0.70)],
    bottom=[(0.0, 0.40), (0.25, 0.36), (0.88, 0.38), (3.90, 0.38), (4.68, 0.44)],
    hw=[(0.0, 0.74), (0.12, 0.88), (0.40, 0.94), (2.40, 0.955), (4.30, 0.93), (4.60, 0.86), (4.68, 0.78)],
    ws=(1.00, 1.75), rw=(3.55, 4.25), belt=(1.04, 1.12), roof=0.80,
    pillars=[(2.42, 2.50)], cpillar=0.16, doors=[1.30, 2.46, 3.48],
    lamps=(0.80, 0.88, 0.50, 0.88), tails=(1.00, 1.10, 0.45, 0.90), grille=(0.52, 0.74, 0.42),
    hood=0.22, trunk=(4.30, 4.60), cladding=True, driverless=True,
)
CAB_VAN = dict(
    length=4.97, wheel=0.36, tyre=0.23, axles=(0.80, 4.10), arch=0.07,
    top=[(0.0, 0.62), (0.04, 0.86), (0.18, 1.00), (0.40, 1.08), (0.62, 1.16), (1.30, 1.90), (1.50, 1.95),
         (4.80, 1.95), (4.92, 1.88), (4.96, 1.30), (4.97, 0.70)],
    bottom=[(0.0, 0.36), (0.25, 0.32), (0.80, 0.34), (4.40, 0.34), (4.97, 0.38)],
    hw=[(0.0, 0.84), (0.14, 0.95), (0.45, 0.99), (4.80, 0.99), (4.97, 0.94)],
    ws=(0.62, 1.36), rw=(4.86, 4.95), belt=(1.16, 1.18), roof=0.90,
    pillars=[(2.15, 2.25), (3.45, 3.55)], cpillar=0.18, doors=[1.25, 2.20, 3.50],
    lamps=(0.88, 0.95, 0.55, 0.90), tails=(0.80, 1.40, 0.85, 0.95), grille=None,
    hood=0.30, trunk=(4.95, 4.95), cladding=False, driverless=True,
)


# Voitures récentes d'après les images du joueur (1er décembre 2026 : ville riche, électriques, aucune marque) : berline
# fastback basse à long pavillon fuyant, citadine haute et courte à porte-à-faux minimes, SUV coupé. Grandes roues,
# vitrage et toit noirs, bandeaux lumineux (style moderne : modern, roof_black).
EV_BERLINE = dict(
    length=4.86, wheel=0.355, tyre=0.245, axles=(0.98, 3.92), arch=0.06,
    top=[(0.0, 0.50), (0.04, 0.60), (0.12, 0.68), (0.30, 0.75), (0.80, 0.83), (1.25, 0.89), (1.95, 1.36),
         (2.60, 1.43), (3.30, 1.37), (4.20, 1.05), (4.62, 1.00), (4.78, 0.94), (4.86, 0.70)],
    bottom=[(0.0, 0.27), (0.30, 0.21), (0.98, 0.23), (3.90, 0.23), (4.86, 0.31)],
    hw=[(0.0, 0.74), (0.12, 0.88), (0.45, 0.94), (2.4, 0.955), (4.3, 0.94), (4.70, 0.88), (4.86, 0.78)],
    ws=(1.25, 1.95), rw=(3.30, 4.20), belt=(0.90, 1.01), roof=0.74,
    pillars=[(2.56, 2.63)], cpillar=0.10, doors=[1.56, 2.595, 3.58],
    lamps=(0.70, 0.74, 0.40, 0.88), tails=(0.94, 0.99, 0.40, 0.90), grille=(0.30, 0.42, 0.50),
    hood=0.20, trunk=(4.30, 4.62), cladding=False,
)
EV_CITADINE = dict(
    length=3.96, wheel=0.335, tyre=0.215, axles=(0.68, 3.30), arch=0.055,
    top=[(0.0, 0.54), (0.04, 0.66), (0.12, 0.76), (0.30, 0.85), (0.60, 0.92), (0.85, 0.98), (1.55, 1.52),
         (3.20, 1.56), (3.62, 1.46), (3.88, 1.10), (3.94, 0.98), (3.96, 0.70)],
    bottom=[(0.0, 0.29), (0.20, 0.24), (0.68, 0.26), (3.30, 0.26), (3.96, 0.32)],
    hw=[(0.0, 0.72), (0.12, 0.84), (0.40, 0.88), (2.0, 0.89), (3.6, 0.88), (3.88, 0.84), (3.96, 0.76)],
    ws=(0.85, 1.55), rw=(3.62, 3.90), belt=(0.98, 1.06), roof=0.82,
    pillars=[(2.05, 2.12)], cpillar=0.16, doors=[1.06, 2.085, 3.08],
    lamps=(0.78, 0.82, 0.38, 0.84), tails=(1.03, 1.08, 0.40, 0.86), grille=(0.32, 0.44, 0.42),
    hood=0.18, trunk=(3.90, 3.90), cladding=False,
)
EV_SUV = dict(
    length=4.80, wheel=0.385, tyre=0.255, axles=(0.95, 3.85), arch=0.065,
    top=[(0.0, 0.68), (0.04, 0.80), (0.12, 0.90), (0.30, 0.97), (0.80, 1.03), (1.20, 1.08), (1.90, 1.62),
         (2.70, 1.67), (3.60, 1.57), (4.35, 1.26), (4.62, 1.19), (4.74, 1.12), (4.80, 0.84)],
    bottom=[(0.0, 0.43), (0.30, 0.37), (0.95, 0.39), (3.90, 0.39), (4.80, 0.45)],
    hw=[(0.0, 0.78), (0.12, 0.90), (0.45, 0.955), (2.4, 0.965), (4.4, 0.95), (4.70, 0.89), (4.80, 0.80)],
    ws=(1.20, 1.90), rw=(3.60, 4.35), belt=(1.08, 1.16), roof=0.78,
    pillars=[(2.46, 2.54)], cpillar=0.10, doors=[1.50, 2.50, 3.52],
    lamps=(0.94, 0.98, 0.50, 0.90), tails=(1.17, 1.22, 0.45, 0.92), grille=(0.48, 0.64, 0.50),
    hood=0.22, trunk=(4.40, 4.66), cladding=True, sill=0.10,
)
EV_LUXE = _variant(EV_BERLINE, length=5.10,
                   top=[(0.0, 0.54), (0.05, 0.68), (0.30, 0.78), (0.90, 0.86), (1.40, 0.92), (2.10, 1.40), (2.85, 1.46),
                        (3.55, 1.40), (4.45, 1.05), (4.95, 1.00), (5.10, 0.74)],
                   axles=(1.02, 4.12), wheel=0.37, tyre=0.255, ws=(1.40, 2.10), rw=(3.55, 4.45),
                   pillars=[(2.70, 2.78)], doors=[1.72, 2.74, 3.78], trunk=(4.55, 4.88))


# ---------------------------------------------------------------- outils
def interp(points, u):
    if u <= points[0][0]:
        return points[0][1]
    for (u0, z0), (u1, z1) in zip(points, points[1:]):
        if u <= u1:
            return z0 + (z1 - z0) * ((u - u0) / (u1 - u0) if u1 > u0 else 0.0)
    return points[-1][1]


def smoothstep(t):
    t = min(1.0, max(0.0, t))
    return t * t * (3.0 - 2.0 * t)


def lerp(a, b, t):
    return a + (b - a) * t


class Car:
    """Une voiture en construction : un bmesh, ses matériaux (indices dans une liste commune)."""

    def __init__(self, spec, paint):
        self.spec, self.paint = spec, paint
        self.materials = []
        self.seats = []  # places assises (x, y, z) : avant gauche (conducteur), avant droit, puis banquettes
        self.L = spec["length"]

    def slot(self, name):
        if name not in self.materials:
            self.materials.append(name)
        return self.materials.index(name)

    def y(self, u):
        return self.L / 2.0 - u

    def u(self, y):
        return self.L / 2.0 - y

    def belt(self, u):
        s = self.spec
        (z0, z1), u0, u1 = s["belt"], s["ws"][0], s["rw"][1]
        return lerp(z0, z1, min(1.0, max(0.0, (u - u0) / (u1 - u0))))


# ---------------------------------------------------------------- carrosserie
def _section(car, u):
    s = car.spec
    zt, zb, w = interp(s["top"], u), interp(s["bottom"], u), interp(s["hw"], u)
    zbl = car.belt(u)
    g = smoothstep((zt - zbl) / 0.22)                 # 0 : capot / malle ; 1 : habitacle
    zs = min(zbl, zt - 0.03)
    rr = s["roof"]
    half = [
        (0.0, zb),
        (0.82 * w, zb),
        (0.97 * w, zb + 0.08),
        (w, zb + 0.5 * (zs - zb)),
        (0.99 * w, zs - 0.04),
        (0.965 * w, zs),
        (lerp(0.86 * w, lerp(0.965 * w, rr * w, 0.85), g), zt - lerp(0.05 if s.get("modern", True) else 0.012, 0.07, g)),
        (lerp(0.45 * w, 0.80 * rr * w, g), zt),
        (0.0, zt),
    ]
    right = [(x, z) for x, z in half]
    left = [(-x, z) for x, z in reversed(half[1:-1])]
    return right + left                               # 16 points, bas au centre, puis côté droit, haut, côté gauche


def _stations(car):
    keys = sorted({0.0, car.L} | {u for u, _ in car.spec["top"]} | set(car.spec["ws"]) | set(car.spec["rw"]))
    out = []
    for a, b in zip(keys, keys[1:]):
        n = max(1, math.ceil((b - a) / 0.12))
        for i in range(n):
            out.append(a + (b - a) * i / n)
    out.append(car.L)
    cleaned = [out[0]]
    for u in out[1:]:
        if u - cleaned[-1] > 0.025:
            cleaned.append(u)
    cleaned[-1] = car.L
    return cleaned


def _loft(car):
    """Surface fermée : une boucle de 16 points par station, bouchons aux deux bouts ; plis marqués."""
    bm = bmesh.new()
    try:
        crease = bm.edges.layers.float.get("crease_edge") or bm.edges.layers.float.new("crease_edge")
    except (AttributeError, TypeError):
        crease = None
    rings = []
    for u in _stations(car):
        ring = [bm.verts.new((x, car.y(u), z)) for x, z in _section(car, u)]
        rings.append(ring)
    n = len(rings[0])
    paint = car.slot(car.paint)
    for a, b in zip(rings, rings[1:]):
        for i in range(n):
            j = (i + 1) % n
            f = bm.faces.new((a[i], a[j], b[j], b[i]))
            f.material_index = paint
    for ring, flip in ((rings[0], True), (rings[-1], False)):
        f = bm.faces.new(ring[::-1] if flip else ring)
        f.material_index = paint
    bm.edges.ensure_lookup_table()
    if crease is not None:
        for ring_a, ring_b in zip(rings, rings[1:]):
            for idx, value in ((1, 0.8), (15, 0.8), (5, 0.45), (11, 0.45)):   # bas de caisse, épaule
                e = bm.edges.get((ring_a[idx], ring_b[idx]))
                if e:
                    e[crease] = value
        for ring in (rings[0], rings[-1]):
            for i in range(n):
                e = bm.edges.get((ring[i], ring[(i + 1) % n]))
                if e:
                    e[crease] = 0.35
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return bm


def _cylinder_x(radius, length, segments=48):
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=segments, radius1=radius, radius2=radius, depth=length,
                          matrix=Matrix.Rotation(math.pi / 2, 4, "Y"))
    return bm


def _evaluated_body(car, collection):
    """Lissage (subdivision) puis passages de roues et benne découpés : maillage final de la caisse."""
    s = car.spec
    mesh = bpy.data.meshes.new("_caisse")
    _loft(car).to_mesh(mesh)
    body = bpy.data.objects.new("_caisse", mesh)
    collection.objects.link(body)
    sub = body.modifiers.new("lisse", "SUBSURF")
    sub.levels = sub.render_levels = 2
    cutters = []
    for u in s["axles"]:
        cm = bpy.data.meshes.new("_arche")
        _cylinder_x(s["wheel"] + s["arch"], 3.0).to_mesh(cm)
        cutter = bpy.data.objects.new("_arche", cm)
        cutter.location = (0.0, car.y(u), s["wheel"])
        cutters.append(cutter)
    if "bed" in s:
        u0, u1, wall, floor = s["bed"]
        cm = bpy.data.meshes.new("_benne")
        bm = bmesh.new()
        hw = interp(s["hw"], (u0 + u1) / 2) - wall
        bmesh.ops.create_cube(bm, size=1.0)
        bmesh.ops.scale(bm, vec=(2 * hw, u1 - u0, 2.0), verts=bm.verts)
        bm.to_mesh(cm)
        cutter = bpy.data.objects.new("_benne", cm)
        cutter.location = (0.0, car.y((u0 + u1) / 2), floor + 1.0)
        cutters.append(cutter)
    for cutter in cutters:
        collection.objects.link(cutter)
        cutter.hide_render = True
        mod = body.modifiers.new("coupe", "BOOLEAN")
        mod.operation = "DIFFERENCE"
        mod.solver = "EXACT"
        mod.object = cutter
    dg = bpy.context.evaluated_depsgraph_get()
    result = bpy.data.meshes.new_from_object(body.evaluated_get(dg))
    for obj in [body] + cutters:
        data = obj.data
        bpy.data.objects.remove(obj, do_unlink=True)
        bpy.data.meshes.remove(data)
    bm = bmesh.new()
    bm.from_mesh(result)
    bpy.data.meshes.remove(result)
    return bm


def _cut(bm, co, no):
    geom = list(bm.verts) + list(bm.edges) + list(bm.faces)
    bmesh.ops.bisect_plane(bm, geom=geom, dist=0.0005, plane_co=Vector(co), plane_no=Vector(no).normalized())


def _zones(car, bm):
    """Coupes planes exactes puis couleur de chaque face : vitres, montants, optiques, calandre, plastiques."""
    s, L = car.spec, car.L
    roof_z = max(v.co.z for v in bm.verts)
    glass_top = roof_z - 0.065
    (b0, b1), (ws0, ws1), (rw0, rw1) = s["belt"], s["ws"], s["rw"]
    slope = (b1 - b0) / (rw1 - ws0)
    # Ceinture de caisse (droite inclinée) et haut des vitres.
    _cut(bm, (0, car.y(ws0), b0), (0, slope, 1))
    _cut(bm, (0, 0, glass_top), (0, 0, 1))
    # Montant A (parallèle au pare-brise, 7 cm derrière) et montant arrière (parallèle à la lunette).
    a_off, c_off = 0.07, s["cpillar"]
    for (ua, za), (ub, zb) in ((((ws0 + a_off), b0), ((ws1 + a_off), roof_z)), (((rw1 - c_off), b1), ((rw0 - c_off), roof_z))):
        p, q = Vector((0, car.y(ua), za)), Vector((0, car.y(ub), zb))
        d = q - p
        _cut(bm, p, (0, d.z, -d.y))
    for u0, u1 in s["pillars"]:
        _cut(bm, (0, car.y(u0), 0), (0, 1, 0))
        _cut(bm, (0, car.y(u1), 0), (0, 1, 0))
    # Bords latéraux du pare-brise et de la lunette (montants vus de face).
    def glass_half(u, z):
        w = interp(s["hw"], u)
        t = min(1.0, max(0.0, (z - car.belt(u)) / max(0.05, roof_z - car.belt(u))))
        return lerp(0.95 * w, s["roof"] * w * 0.92, t) - 0.075
    for u_mid in ((ws0 + ws1) / 2, (rw0 + rw1) / 2):
        zl, zh = car.belt(u_mid), roof_z
        xl, xh = glass_half(u_mid, zl), glass_half(u_mid, zh)
        for side in (-1, 1):
            p, q = Vector((side * xl, 0, zl)), Vector((side * xh, 0, zh))
            d = q - p
            _cut(bm, p, (d.z, 0, -d.x))
    # Optiques et calandre.
    for z0, z1, x0, x1 in (s["lamps"], s["tails"]):
        for z in (z0, z1):
            _cut(bm, (0, 0, z), (0, 0, 1))
        for x in (x0, x1, -x0, -x1):
            _cut(bm, (x, 0, 0), (1, 0, 0))
    if s["grille"]:
        z0, z1, gx = s["grille"]
        for z in (z0, z1):
            _cut(bm, (0, 0, z), (0, 0, 1))
        for x in (gx, -gx):
            _cut(bm, (x, 0, 0), (1, 0, 0))
    lip_front = interp(s["bottom"], 0.15) + 0.07
    lip_rear = interp(s["bottom"], L - 0.15) + 0.09
    clad = interp(s["bottom"], L / 2) + 0.13
    for z in {lip_front, lip_rear, clad}:
        _cut(bm, (0, 0, z), (0, 0, 1))

    modern = s.get("modern", True)
    sill = interp(s["bottom"], L / 2) + s.get("sill", 0.07)
    if modern:
        _cut(bm, (0, 0, sill), (0, 0, 1))                         # bas de caisse noir fin : une coupe plane de plus
        for u_edge in (ws0, rw1):                                  # début du pare-brise, bas de la lunette : bords nets
            _cut(bm, (0, car.y(u_edge), 0), (0, 1, 0))
    m = {k: car.slot(k) for k in ("car_glass", "car_trim", "car_headlamp", "car_taillamp")}
    paint = car.slot(car.paint)
    gloss, roofglass = car.slot("car_gloss"), car.slot("car_roofglass")
    R, arch = s["wheel"], s["wheel"] + s["arch"]
    bm.normal_update()
    for f in bm.faces:
        c, n = f.calc_center_median(), f.normal
        u = car.u(c.y)
        zb = interp(s["bottom"], u)
        f.material_index = paint
        f.smooth = True
        near_axle = min(math.hypot(c.y - car.y(a), c.z - R) for a in s["axles"])
        if near_axle < arch + 0.012 and abs(n.x) < 0.6:
            f.material_index = m["car_trim"]                       # fond des passages de roues
            continue
        if n.z < -0.55:
            f.material_index = m["car_trim"]                       # dessous de caisse
            continue
        if "bed" in s and s["bed"][0] < u < s["bed"][1] and c.z < roof_z and abs(c.x) < interp(s["hw"], u) - s["bed"][2] + 0.01 \
                and c.z < interp(s["top"], u) - 0.01:
            f.material_index = m["car_trim"]                       # intérieur de la benne
            continue
        belt = car.belt(u)
        if modern:
            # Vitrage d'un seul tenant au-dessus de la ceinture : vitres teintées, montants en noir brillant, toit en
            # verre noir ; seules limites : des coupes planes (ceinture, montants, haut des vitres), donc des bords nets.
            if ws0 <= u <= rw1 and c.z > belt + 0.004:
                if c.z >= glass_top:
                    f.material_index = roofglass if s.get("roof_black", True) else paint
                    continue
                t = (c.z - b0) / max(0.05, roof_z - b0)
                a_limit = ws0 + a_off + (ws1 - ws0) * t
                t1 = (c.z - b1) / max(0.05, roof_z - b1)
                c_limit = rw1 - c_off - (rw1 - rw0) * t1
                if abs(n.x) > 0.45 and (any(p0 <= u <= p1 for p0, p1 in s["pillars"]) or not a_limit < u < c_limit):
                    f.material_index = gloss
                else:
                    f.material_index = m["car_glass"]
                continue
            if s["grille"] and u < 0.4 and n.y > 0.45:
                gz0, gz1, gx = s["grille"]
                if gz0 < c.z < gz1 and abs(c.x) < gx:
                    f.material_index = m["car_trim"]                   # prise d'air basse
                    continue
            if (u < 0.4 and n.y > 0.3 and c.z < lip_front) or (u > L - 0.4 and n.y < -0.3 and c.z < lip_rear):
                f.material_index = m["car_trim"]
                continue
            if c.z < sill and abs(n.x) > 0.3:
                f.material_index = m["car_trim"]                       # bas de caisse noir
                continue
            if s["cladding"] and c.z < clad and abs(n.x) > 0.3:
                f.material_index = m["car_trim"]
            continue
        if ws0 - 0.01 <= u <= rw1 + 0.01 and belt + 0.004 < c.z < glass_top:
            t = (c.z - b0) / max(0.05, roof_z - b0)
            a_limit = ws0 + a_off + (ws1 - ws0) * t
            t1 = (c.z - b1) / max(0.05, roof_z - b1)
            c_limit = rw1 - c_off - (rw1 - rw0) * t1
            if abs(n.x) > 0.45:                                    # flancs : vitres latérales et montants
                if any(p0 <= u <= p1 for p0, p1 in s["pillars"]):
                    f.material_index = m["car_trim"]
                elif a_limit < u < c_limit:
                    f.material_index = m["car_glass"]
                continue
            if abs(c.x) < glass_half(u, c.z) + 0.002:              # pare-brise, lunette
                f.material_index = m["car_glass"]
            continue
        z0, z1, x0, x1 = s["lamps"]
        if u < 0.5 and n.y > 0.2 and z0 < c.z < z1 and x0 < abs(c.x) < x1:
            f.material_index = m["car_headlamp"]
            continue
        z0, z1, x0, x1 = s["tails"]
        if u > L - 0.5 and n.y < -0.2 and z0 < c.z < z1 and x0 < abs(c.x) < x1:
            f.material_index = m["car_taillamp"]
            continue
        if s["grille"] and u < 0.4 and n.y > 0.45:
            gz0, gz1, gx = s["grille"]
            if gz0 < c.z < gz1 and abs(c.x) < gx:
                f.material_index = car.slot("car_chrome") if s.get("chrome_grille") else m["car_trim"]
                continue
        if (u < 0.4 and n.y > 0.3 and c.z < lip_front) or (u > L - 0.4 and n.y < -0.3 and c.z < lip_rear):
            f.material_index = m["car_trim"]                       # lèvre avant, diffuseur arrière
            continue
        if s["cladding"] and c.z < clad and abs(n.x) > 0.3:
            f.material_index = m["car_trim"]                       # protections de SUV / pick-up
    # Vitres et optiques encastrées dans un joint noir ; arêtes vives entre les matières.
    for name, thick, depth in (("car_glass", 0.012, -0.007), ("car_headlamp", 0.008, -0.006), ("car_taillamp", 0.008, -0.005)):
        if modern:
            break                                                  # vitrage affleurant : pas de joint creusé (il fait
                                                                   # des pointes sur les petites faces des coupes)
        faces = [f for f in bm.faces if f.material_index == m[name]]
        if faces:
            res = bmesh.ops.inset_region(bm, faces=faces, thickness=thick, depth=depth, use_even_offset=True)
            for f in res["faces"]:
                f.material_index = m["car_trim"]
                f.smooth = True
    for e in bm.edges:
        if len(e.link_faces) == 2 and e.link_faces[0].material_index != e.link_faces[1].material_index:
            e.smooth = False


# ---------------------------------------------------------------- habitacle (vu au travers des vitres)
def _lining(car, bm):
    """Doublure intérieure : chaque face opaque de la caisse recopiée 1 cm vers l'intérieur, retournée (on ne voit pas
    à travers la voiture), sombre."""
    lining = car.slot("car_interior")
    glass = car.slot("car_glass")
    source = [f for f in bm.faces if f.material_index != glass]
    for f in source:
        vs = [bm.verts.new(l.vert.co - l.vert.normal * 0.012) for l in reversed(f.loops)]
        try:
            g = bm.faces.new(vs)
        except ValueError:
            continue
        g.material_index = lining
        g.smooth = True


def _cabin(car, bm):
    """Sièges (assise, dossier, appui-tête), banquettes, tableau de bord, volant à gauche (on roule à droite)."""
    s = car.spec
    seat, dash, trim = car.slot("car_seat"), car.slot("car_dash"), car.slot("car_trim")
    X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))
    floor = max(interp(s["bottom"], u) for u in s["axles"]) + 0.06
    belt = car.belt(s["doors"][1])
    hw = interp(s["hw"], s["doors"][1])
    # Rangées : avant juste derrière le pare-brise, puis une rangée par vitre latérale suivante.
    rows = [s["doors"][1] - 0.30]
    for p0, _ in s["pillars"]:
        u = p0 + 0.62
        if u < s["rw"][1] - s["cpillar"] - 0.25 and u - rows[-1] > 0.6 and ("bed" not in s or u < s["bed"][0] - 0.3):
            rows.append(u)
    for i, u in enumerate(rows):
        seats = (-0.36, 0.36) if i == 0 else (0.0,)
        width = 0.48 if i == 0 else 2 * hw - 0.32
        for sx in seats:
            y = car.y(u)
            top = belt - 0.04
            # Places assises (repères « seat_<n> » exportés : le jeu y assoit chauffeur et passagers) : dessus de
            # l'assise ; avant : conducteur (gauche) puis passager ; banquettes : deux places.
            # Assise basse comme dans une vraie voiture (dessus à SEAT_RISE du plancher, vers 0,5 m du sol) : la tête
            # d'un adulte assis reste sous le pavillon.
            for px in ((sx,) if i == 0 else (-0.40, 0.40)):
                car.seats.append((px, y + 0.06, floor + SEAT_RISE))
            _box(bm, seat, Vector((sx, y, floor + SEAT_RISE - 0.06)), X, Y, Z, (width, 0.50, 0.12), 0.03)    # assise
            back = Matrix.Rotation(math.radians(-14), 3, "X")
            _box(bm, seat, Vector((sx, y - 0.27, (floor + SEAT_RISE + top + 0.18) / 2)), X, back @ Y, back @ Z,
                 (width, 0.11, top + 0.18 - floor - SEAT_RISE), 0.03)                                          # dossier
            for hx in ((sx,) if i == 0 else (-0.45, 0.0, 0.45)):
                head = top + 0.27 if s.get("open") else min(top + 0.27, interp(s["top"], u) - 0.14)   # sous le pavillon
                _box(bm, seat, Vector((hx, y - 0.32, head)), X, Y, Z, (0.24, 0.09, 0.17), 0.03)              # appui-tête
    # Tableau de bord sous le pare-brise, console centrale.
    u0 = s["ws"][0] + 0.08
    _box(bm, dash, Vector((0, car.y(u0 + 0.22), car.belt(u0) - 0.07)), X, Y, Z, (2 * interp(s["hw"], u0) - 0.18, 0.44, 0.22), 0.04)
    _box(bm, dash, Vector((0, car.y(rows[0] + 0.05), floor + 0.25)), X, Y, Z, (0.18, 0.55, 0.22), 0.03)
    if s.get("driverless"):   # voiture autonome : ni volant ni colonne de direction
        return
    # Volant (couronne et branche) devant le siège du conducteur.
    c = Vector((-0.36, car.y(u0 + 0.52), car.belt(u0) + 0.02))
    tilt = Matrix.Rotation(math.radians(62), 3, "X")
    ring = []
    for k in range(20):
        a = 2 * math.pi * k / 20
        ring.append(c + tilt @ Vector((0.18 * math.cos(a), 0.0, 0.18 * math.sin(a))))
    for a, b in zip(ring, ring[1:] + ring[:1]):
        d = b - a
        _box(bm, trim, (a + b) / 2, d, tilt @ Y, d.cross(tilt @ Y), (d.length + 0.004, 0.03, 0.03))
    _box(bm, trim, c, X, tilt @ Y, tilt @ Z, (0.30, 0.03, 0.05))
    _box(bm, dash, c + tilt @ Vector((0, 0.12, 0)), X, tilt @ Y, tilt @ Z, (0.07, 0.24, 0.07))


# ---------------------------------------------------------------- pièces posées sur la caisse
class Surface:
    """Lancer de rayons sur la caisse finie : pose les joints, poignées, rétroviseurs, plaques."""

    def __init__(self, bm):
        self.tree = BVHTree.FromBMesh(bm)

    def hit(self, origin, direction):
        loc, normal, _, _ = self.tree.ray_cast(Vector(origin), Vector(direction).normalized(), 10.0)
        return (loc, normal) if loc is not None else (None, None)


def _box(bm, mat, center, xa, ya, za, size, bevel=0.0):
    """Pavé orienté (axes xa, ya, za) de dimensions size, centré en center."""
    r = bmesh.ops.create_cube(bm, size=1.0)
    verts = r["verts"]
    m = Matrix((xa.normalized().to_4d(), ya.normalized().to_4d(), za.normalized().to_4d(), (0, 0, 0, 1))).transposed()
    m.translation = Vector(center)
    bmesh.ops.scale(bm, vec=size, verts=verts)
    bmesh.ops.transform(bm, matrix=m, verts=verts)
    faces = list({f for v in verts for f in v.link_faces})
    if bevel > 0:
        edges = list({e for v in verts for e in v.link_edges})
        res = bmesh.ops.bevel(bm, geom=edges, offset=bevel, segments=2, affect="EDGES", profile=0.5)
        faces += res.get("faces", [])
        faces = list({f for f in faces if f.is_valid})
    for f in faces:
        f.material_index = mat
        f.smooth = bevel > 0
    return faces


def _strip(bm, mat, points, width, lift=0.0015):
    """Bande posée sur la surface (joint de porte, liseré) : liste de (point, normale)."""
    pts = [(p + n * lift, n) for p, n in points if p is not None]
    for (p0, n0), (p1, n1) in zip(pts, pts[1:]):
        d = p1 - p0
        if d.length < 1e-4:
            continue
        s0 = d.cross(n0).normalized() * (width / 2)
        s1 = d.cross(n1).normalized() * (width / 2)
        vs = [bm.verts.new(v) for v in (p0 - s0, p0 + s0, p1 + s1, p1 - s1)]
        f = bm.faces.new(vs)
        f.material_index = mat
        if f.normal.dot(n0) < 0:
            f.normal_flip()


def _details(car, bm, surf):
    s = car.spec
    trim, chrome = car.slot("car_trim"), car.slot("car_chrome")
    paint = car.slot(car.paint)
    # Joints de portes (du bas de caisse à la ceinture), des deux côtés.
    for u in s["doors"]:
        for side in (-1, 1):
            zb, belt = interp(s["bottom"], u), car.belt(u)
            pts = [surf.hit((side * 3.0, car.y(u), lerp(zb + 0.05, belt - 0.01, i / 14)), (-side, 0, 0)) for i in range(15)]
            pts = [(p, n) for p, n in pts if p is not None and abs(n.x) > 0.5]
            _strip(bm, trim, pts, 0.005)
    # Bas des portes (joint horizontal) et poignées.
    d = s["doors"]
    for side in (-1, 1):
        for i, (u0, u1) in enumerate(zip(d, d[1:])):
            if u1 - u0 < 0.3:
                continue
            zb = interp(s["bottom"], (u0 + u1) / 2)
            pts = [surf.hit((side * 3.0, car.y(lerp(u0, u1, k / 10)), zb + 0.06), (-side, 0, 0)) for k in range(11)]
            _strip(bm, trim, [(p, n) for p, n in pts if p is not None and abs(n.x) > 0.5], 0.005)
            uh = u1 - 0.18
            p, n = surf.hit((side * 3.0, car.y(uh), car.belt(uh) - 0.09), (-side, 0, 0))
            if p is not None and s.get("modern", True):                 # poignée affleurante : un liseré
                _box(bm, trim, p + n * 0.002, Vector((0, 1, 0)), n.cross(Vector((0, 1, 0))), n, (0.13, 0.022, 0.003))
                _box(bm, paint, p + n * 0.004, Vector((0, 1, 0)), n.cross(Vector((0, 1, 0))), n, (0.12, 0.014, 0.003))
            elif p is not None:
                _box(bm, chrome if s.get("chrome_grille") else paint, p + n * 0.012, Vector((0, 1, 0)), n.cross(Vector((0, 1, 0))), n,
                     (0.15, 0.028, 0.022), 0.006)
    # Capot et malle : joints transversaux vus du dessus.
    lines = [s["hood"]] + [u for u in s["trunk"] if u < car.L - 0.1]
    for u in dict.fromkeys(lines):
        w = interp(s["hw"], u)
        pts = [surf.hit((lerp(-0.82 * w, 0.82 * w, i / 16), car.y(u), 3.0), (0, 0, -1)) for i in range(17)]
        _strip(bm, trim, [(p, n) for p, n in pts if p is not None and n.z > 0.3], 0.005)
    # Rétroviseurs : coque peinte sur un pied, miroir noir.
    u = s["ws"][0] + 0.16
    for side in (-1, 1):
        p, n = surf.hit((side * 3.0, car.y(u), car.belt(u) + 0.03), (-side, 0, 0))
        if p is None:
            continue
        out = Vector((side, 0, 0))
        _box(bm, trim, p + out * 0.05, out, Vector((0, 1, 0)), Vector((0, 0, 1)), (0.10, 0.06, 0.03))
        _box(bm, paint, p + out * 0.14 + Vector((0, 0, 0.06)), out, Vector((0, 1, 0)), Vector((0, 0, 1)), (0.16, 0.07, 0.11), 0.02)
        _box(bm, trim, p + out * 0.15 + Vector((0, -0.036, 0.06)), out, Vector((0, 1, 0)), Vector((0, 0, 1)), (0.13, 0.004, 0.085))
    # Plaques (blanches, sans inscription) devant et derrière.
    rear_plate = interp(s["bottom"], car.L - 0.1) + 0.2 if s.get("modern", True) else s["tails"][0] - 0.16
    for front, z in ((True, interp(s["bottom"], 0.1) + 0.17), (False, rear_plate)):
        origin = (0.0, car.L if front else -car.L, z)
        p, n = surf.hit(origin, (0, -1 if front else 1, 0))
        if p is not None:
            _box(bm, car.slot("car_plate"), p + n * 0.006, Vector((1, 0, 0)), n.cross(Vector((1, 0, 0))), n, (0.50, 0.11, 0.008))
    if s.get("modern", True):
        _light_bars(car, bm, surf)
    # Barres de toit (SUV).
    if s.get("rails"):
        roof_z = max(v.co.z for v in bm.verts)
        for side in (-1, 1):
            u0, u1 = s["ws"][1] + 0.15, s["rw"][0] - 0.12
            x = side * (interp(s["hw"], (u0 + u1) / 2) * s["roof"] * 0.78)
            p0, _ = surf.hit((x, car.y(u0), 3.0), (0, 0, -1))
            p1, _ = surf.hit((x, car.y(u1), 3.0), (0, 0, -1))
            if p0 is None or p1 is None:
                continue
            mid, d = (p0 + p1) / 2, p1 - p0
            _box(bm, trim, mid + Vector((0, 0, 0.055)), d, Vector((1, 0, 0)), Vector((0, 0, 1)), (d.length, 0.035, 0.03), 0.008)
            for q in (p0, p1):
                _box(bm, trim, q + Vector((0, 0, 0.03)), d, Vector((1, 0, 0)), Vector((0, 0, 1)), (0.08, 0.04, 0.06), 0.008)
    return roof_hit(car, surf)


def _light_bars(car, bm, surf):
    """Bandeaux lumineux d'une voiture moderne : fin bandeau blanc sur toute la largeur de l'avant (à la hauteur des
    phares), crocs verticaux aux coins du bouclier, bandeau rouge sur toute la largeur de l'arrière ; posés sur la
    carrosserie par lancer de rayons (aucune découpe)."""
    s = car.spec
    led, red = car.slot("car_ledbar"), car.slot("car_ledred")
    for front, (z0, z1, _, _), mat, width in ((True, s["lamps"], led, 0.03), (False, s["tails"], red, 0.04)):
        w = interp(s["hw"], 0.3 if front else car.L - 0.3)
        edge = interp(s["top"], 0.04 if front else car.L - 0.04)
        z1 = min(z1, edge - 0.05)
        z0 = min(z0, z1 - 0.04)
        pts = []
        for i in range(25):
            x = lerp(-0.9 * w, 0.9 * w, i / 24)
            p, n = surf.hit((x, car.L if front else -car.L, z1), (0, -1 if front else 1, 0))
            if p is not None and abs(n.y) > 0.05:
                pts.append((p, n))
        _strip(bm, car.slot("car_gloss"), pts, width * 2.2, 0.002)          # bande noire brillante
        _strip(bm, mat, pts, width * 0.6, 0.004)                             # filet lumineux
        if front:
            for side in (-1, 1):                                       # crocs verticaux aux coins
                x = side * 0.84 * w
                vp = [surf.hit((x, car.L, lerp(z0 - 0.28, z0 - 0.04, k / 6)), (0, -1, 0)) for k in range(7)]
                vp = [(p, n) for p, n in vp if p is not None and n.y > 0.05]
                _strip(bm, car.slot("car_gloss"), vp, 0.04, 0.002)
                _strip(bm, mat, vp, 0.014, 0.004)


def roof_hit(car, surf):
    u = (car.spec["ws"][1] + car.spec["rw"][0]) / 2
    return surf.hit((0.0, car.y(u), 3.0), (0, 0, -1))


# ---------------------------------------------------------------- roues
def _lathe(bm, mat, profile, center, side, segments=36, smooth=True):
    """Révolution autour de l'axe X d'un profil [(rayon, décalage vers l'extérieur)]."""
    rings = []
    for r, dx in profile:
        ring = []
        for i in range(segments):
            a = 2 * math.pi * i / segments
            ring.append(bm.verts.new((center.x + side * dx, center.y + r * math.cos(a), center.z + r * math.sin(a))))
        rings.append(ring)
    for a, b in zip(rings, rings[1:]):
        for i in range(segments):
            j = (i + 1) % segments
            f = bm.faces.new((a[i], a[j], b[j], b[i]) if side > 0 else (a[i], b[i], b[j], a[j]))
            f.material_index = mat
            f.smooth = smooth
    return rings


def _disc(bm, mat, center, side, dx, radius, segments=36):
    vs = [bm.verts.new((center.x + side * dx, center.y + radius * math.cos(2 * math.pi * i / segments),
                        center.z + radius * math.sin(2 * math.pi * i / segments))) for i in range(segments)]
    f = bm.faces.new(vs if side > 0 else vs[::-1])
    f.material_index = mat
    return f


def _wheels(car, bm):
    s = car.spec
    R, W = s["wheel"], s["tyre"]
    tyre, rim, brake, trim = (car.slot(k) for k in ("car_tyre", "car_rim", "car_brake", "car_trim"))
    ri = R * 0.66                                                    # rayon de la jante
    for u in s["axles"]:
        track = interp(s["hw"], u) - 0.045 - W / 2
        for side in (-1, 1):
            c = Vector((side * track, car.y(u), R))
            # Pneu : bande de roulement, épaules arrondies, flancs bombés jusqu'au talon.
            prof = [(ri, -W / 2), (ri + 0.025, -W / 2 - 0.004), (R - 0.045, -W / 2 - 0.008), (R - 0.012, -W / 2 + 0.006),
                    (R, -W / 2 + 0.03), (R, W / 2 - 0.03), (R - 0.012, W / 2 - 0.006), (R - 0.045, W / 2 + 0.008),
                    (ri + 0.025, W / 2 + 0.004), (ri, W / 2)]
            _lathe(bm, tyre, prof, c, side, 40)
            # Jante : rebord, fond sombre, disque de frein, 5 branches doubles, moyeu.
            _lathe(bm, rim, [(ri + 0.004, W / 2 - 0.002), (ri - 0.012, W / 2 + 0.004), (ri - 0.026, W / 2 - 0.006),
                             (ri - 0.03, W / 2 - 0.04)], c, side, 40)
            _disc(bm, trim, c, side, W / 2 - 0.07, ri - 0.025, 32)
            _lathe(bm, brake, [(ri - 0.05, W / 2 - 0.065), (0.06, W / 2 - 0.065)], c, side, 28)
            out = Vector((side, 0, 0))
            if s.get("modern", True):
                # Jante aérodynamique : disque argent presque plein, cinq pales sombres en spirale, cache-moyeu.
                _disc(bm, rim, c, side, W / 2 - 0.012, ri - 0.03, 40)
                blade = car.slot("car_blade")
                x = c.x + side * (W / 2 - 0.004)
                for k in range(5):
                    a0 = 2 * math.pi * k / 5
                    steps = 8
                    left, right = [], []
                    for q in range(steps + 1):                             # ruban en spirale, effilé vers le bord
                        f_ = q / steps
                        r = lerp(0.07, ri - 0.035, f_)
                        a = a0 + 0.55 * f_ * f_
                        half = lerp(0.30, 0.16, f_) * 2 * math.pi / 5 * 0.5
                        for lst, da in ((left, -half), (right, half)):
                            lst.append(bm.verts.new((x, c.y + r * math.cos(a + da), c.z + r * math.sin(a + da))))
                    for q in range(steps):
                        quad = (left[q], left[q + 1], right[q + 1], right[q])
                        fb = bm.faces.new(quad if side > 0 else quad[::-1])
                        fb.material_index = blade
                        fb.smooth = False
                _lathe(bm, rim, [(0.06, W / 2 - 0.012), (0.05, W / 2 + 0.004), (0.0, W / 2 + 0.008)], c, side, 24)
                continue
            for k in range(5):
                for off in (-0.13, 0.13):
                    a = 2 * math.pi * k / 5 + off
                    radial = Vector((0, math.cos(a), math.sin(a)))
                    tang = out.cross(radial)
                    mid = c + out * (W / 2 - 0.025) + radial * ((0.055 + ri - 0.025) / 2)
                    _box(bm, rim, mid, radial, tang, out, ((ri - 0.025) - 0.055, 0.026, 0.03), 0.004)
            _lathe(bm, rim, [(0.075, W / 2 - 0.04), (0.075, W / 2 - 0.008), (0.05, W / 2), (0.0, W / 2 + 0.004)], c, side, 24)


# ---------------------------------------------------------------- livrées
def _taxi(car, bm, surf, roof):
    """Lumineux sur le toit et bande à damier noir et blanc le long des portes."""
    p, n = roof
    if p is not None:
        _box(bm, car.slot("car_trim"), p + Vector((0, 0, 0.025)), Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)),
             (0.48, 0.20, 0.05), 0.01)
        _box(bm, car.slot("car_sign"), p + Vector((0, 0, 0.10)), Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)),
             (0.44, 0.16, 0.11), 0.02)
    s = car.spec
    white, black = car.slot("car_plate"), car.slot("car_trim")
    u0, u1 = s["doors"][0] + 0.04, s["doors"][-1] - 0.04
    n_sq = int((u1 - u0) / 0.07)
    for side in (-1, 1):
        for row in range(2):
            for k in range(n_sq):
                ua, ub = lerp(u0, u1, k / n_sq), lerp(u0, u1, (k + 1) / n_sq)
                z = interp(s["bottom"], ua) + 0.30 + row * 0.035
                pts = [surf.hit((side * 3.0, car.y(uu), z + 0.0175), (-side, 0, 0)) for uu in (ua, ub)]
                pts = [(q, nn) for q, nn in pts if q is not None and abs(nn.x) > 0.5]
                _strip(bm, white if (k + row) % 2 else black, pts, 0.035, 0.002)


def _cyl_z(bm, mat, center, radius, height, segments=36, top=None):
    """Cylindre vertical fermé (tronc de cône si top) posé sur center."""
    top = radius if top is None else top
    lo = [bm.verts.new((center.x + radius * math.cos(2 * math.pi * i / segments), center.y + radius * math.sin(2 * math.pi * i / segments),
                        center.z)) for i in range(segments)]
    hi = [bm.verts.new((center.x + top * math.cos(2 * math.pi * i / segments), center.y + top * math.sin(2 * math.pi * i / segments),
                        center.z + height)) for i in range(segments)]
    for i in range(segments):
        j = (i + 1) % segments
        f = bm.faces.new((lo[i], lo[j], hi[j], hi[i]))
        f.material_index, f.smooth = mat, True
    for ring, flip in ((lo, True), (hi, False)):
        f = bm.faces.new(ring[::-1] if flip else ring)
        f.material_index = mat


# Lettres en bâtons (unité : hauteur 1) : segments (x0, y0, x1, y1).
_LETTERS = {
    "C": [(0.62, 1, 0, 1), (0, 1, 0, 0), (0, 0, 0.62, 0)],
    "A": [(0, 0, 0.31, 1), (0.31, 1, 0.62, 0), (0.14, 0.42, 0.48, 0.42)],
    "B": [(0, 0, 0, 1), (0, 1, 0.50, 1), (0.50, 1, 0.50, 0.52), (0, 0.52, 0.60, 0.52), (0.60, 0.52, 0.60, 0), (0.60, 0, 0, 0)],
}


def _lettering(car, bm, surf, word, u_start, z, side, height):
    """Mot en relief posé sur le flanc (side ±1) ou à l'arrière (side 0) : lettres espacées, gris anthracite."""
    mat = car.slot("cab_text")
    stroke = height * 0.16
    advance = height * 0.62 + height * 0.55
    for k, ch in enumerate(word):
        if side:
            read = -1.0 if side < 0 else 1.0          # sens de lecture vu de dehors : vers l'arrière à gauche, l'avant à droite
            u = u_start - read * (k * advance + 0.31 * height)
            p, n = surf.hit((side * 3.0, car.y(u), z + height / 2), (-side, 0, 0))
            along = Vector((0, read, 0))
        else:
            x = -((len(word) - 1) * advance) / 2 + k * advance
            p, n = surf.hit((x, -car.L, z + height / 2), (0, 1, 0))
            along = Vector((1, 0, 0))          # vu de derrière, on lit vers +X
        if p is None:
            continue
        along = (along - n * along.dot(n)).normalized()
        up = n.cross(along).normalized()
        if up.z < 0:
            up = -up
        for x0, y0, x1, y1 in _LETTERS[ch]:
            a = p + along * ((x0 - 0.31) * height) + up * ((y0 - 0.5) * height) + n * 0.004
            b = p + along * ((x1 - 0.31) * height) + up * ((y1 - 0.5) * height) + n * 0.004
            d = b - a
            if d.length < 1e-5:
                continue
            _box(bm, mat, (a + b) / 2, d, n.cross(d), n, (d.length + stroke, stroke, 0.004))


def _robotaxi(car, bm, surf, roof):
    """Voiture autonome Cab : dôme de capteurs sur le toit (lidar, anneau lumineux cyan, caméras aux coins), capteurs
    sur les ailes avant et au pare-chocs, lettrage « C A B » sur les portes avant et à l'arrière."""
    s = car.spec
    trim, sensor, light = car.slot("car_trim"), car.slot("cab_sensor"), car.slot("cab_light")
    X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))
    p, _ = roof
    if p is not None:
        base = p + Vector((0, 0, 0.005))
        _box(bm, trim, base + Vector((0, 0, 0.03)), X, Y, Z, (0.62, 0.70, 0.06), 0.025)          # embase noire
        _cyl_z(bm, car.slot(car.paint), base + Vector((0, 0, 0.06)), 0.27, 0.07, 40, 0.25)       # carter peint
        _cyl_z(bm, light, base + Vector((0, 0, 0.13)), 0.205, 0.022, 40)                          # anneau lumineux
        _cyl_z(bm, sensor, base + Vector((0, 0, 0.152)), 0.19, 0.17, 40, 0.175)                   # lidar (verre noir)
        _cyl_z(bm, trim, base + Vector((0, 0, 0.322)), 0.15, 0.035, 32, 0.12)                     # chapeau
        for sx in (-1, 1):                                                                          # caméras aux coins
            for sy in (-1, 1):
                c = base + Vector((sx * 0.29, sy * 0.33, 0.07))
                _box(bm, trim, c, X, Y, Z, (0.11, 0.11, 0.07), 0.015)
                _box(bm, sensor, c + Vector((sx * 0.057, sy * 0.02, 0.0)), X, Y, Z, (0.008, 0.06, 0.04), 0.004)
    # Capteurs latéraux sur les ailes avant, au pied du pare-brise.
    u = max(0.25, s["ws"][0] - 0.12)
    for side in (-1, 1):
        q, n = surf.hit((side * 3.0, car.y(u), car.belt(u) + 0.02), (-side, 0, 0))
        if q is None:
            continue
        out = Vector((side, 0, 0))
        _box(bm, trim, q + out * 0.05, out, Y, Z, (0.10, 0.12, 0.10), 0.02)
        _box(bm, sensor, q + out * 0.10 + Vector((0, 0.03, 0)), out, Y, Z, (0.01, 0.06, 0.06), 0.004)
    # Capteur au milieu du pare-chocs avant (palet noir).
    q, n = surf.hit((0.0, car.L, interp(s["bottom"], 0.05) + 0.16), (0, -1, 0))
    if q is not None:
        _box(bm, trim, q + n * 0.02, X, n.cross(X), n, (0.16, 0.10, 0.04), 0.012)
        _box(bm, sensor, q + n * 0.042, X, n.cross(X), n, (0.10, 0.06, 0.006), 0.004)
    # « C A B » : sur la porte avant de chaque côté, et à l'arrière au-dessus des feux.
    d0, d1 = s["doors"][0], s["doors"][1]
    h = 0.075 if car.L < 3.5 else 0.09
    word_len = 2 * (h * 1.17) + h * 0.62
    for side in (-1, 1):
        u_mid = (d0 + d1) / 2
        u_start = u_mid + (word_len / 2 if side < 0 else -word_len / 2)
        _lettering(car, bm, surf, "CAB", u_start, interp(s["bottom"], u_mid) + 0.24, side, h)
    _lettering(car, bm, surf, "CAB", 0.0, s["tails"][0] - 0.06 - h * 0.8, 0, h * 0.8)   # sous les feux (jamais sur la vitre)


# ---------------------------------------------------------------- construction
def _open_top(car, bm):
    """Décapotable : retire tout ce qui dépasse la ceinture entre le haut du pare-brise et l'arrière de l'habitacle
    (open = (u0, u1)) ; le pare-brise et son cadre restent, les sièges et le tableau de bord se voient du dessus."""
    u0, u1 = car.spec["open"]
    doomed = []
    for f in bm.faces:
        c = f.calc_center_median()
        u = car.u(c.y)
        if u0 <= u <= u1 and c.z > car.belt(u) + 0.012 and abs(c.x) < 0.97 * interp(car.spec["hw"], u):
            doomed.append(f)
    bmesh.ops.delete(bm, geom=doomed, context="FACES")


def build(collection, name, spec, paint, taxi=False):
    car = Car(spec, paint)
    bm = _evaluated_body(car, collection)
    _zones(car, bm)
    if spec.get("open"):
        _open_top(car, bm)
    surf = Surface(bm)
    bm.normal_update()
    _lining(car, bm)
    _cabin(car, bm)
    roof = _details(car, bm, surf)
    if taxi == "cab":
        _robotaxi(car, bm, surf, roof)
    elif taxi:
        _taxi(car, bm, surf, roof)
    _wheels(car, bm)
    lining = car.slot("car_interior")
    bmesh.ops.recalc_face_normals(bm, faces=[f for f in bm.faces if f.material_index != lining])  # doublure : vers l'intérieur
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    for m in car.materials:
        mesh.materials.append(common.material(m))
    try:
        mesh.set_sharp_from_angle(angle=math.radians(50))
    except AttributeError:
        pass
    obj = bpy.data.objects.new(name, mesh)
    collection.objects.link(obj)
    out = [obj]
    for n, (x, y, z) in enumerate(car.seats):  # repères vides : places assises (game/src/CityLife.cpp)
        seat = bpy.data.objects.new(f"seat_{n}", None)
        seat.empty_display_type = "PLAIN_AXES"
        seat.empty_display_size = 0.15
        seat.location = (x, y, z)
        collection.objects.link(seat)
        out.append(seat)
    return out


# Voitures du jeu : trafic et courses (assets/city/vehicules/<nom>.glb, noms gardés), voitures à acheter (appli
# Voitures, household.xml Cars : voiture_<id>).
MODELS = {
    "taxi": (EV_BERLINE, "taxi_yellow", True),
    "voiture_lavande": (EV_BERLINE, "car_black", False),    # Cab Confort (ancienne gamme)
    "voiture_ciel": (EV_BERLINE, "car_silver", False),
    "voiture_corail": (EV_CITADINE, "car_red", False),
    "voiture_creme": (EV_CITADINE, "car_sand", False),
    "voiture_menthe": (EV_SUV, "car_pearl", False),
    "camionnette": (MINIBUS, "car_white", False),            # Van
    "voiture_lilas": (EV_CITADINE, "car_mint", False),
    "voiture_baobab": (EV_SUV, "car_green", False),
    "voiture_sahel": (PICKUP, "car_sand", False),
    "voiture_soleil": (EV_BERLINE, "car_pearl", False),
    "voiture_savane": (EV_SUV, "car_graphite", False),
    "voiture_kora": (EV_LUXE, "car_champagne", False),
    # AutoRent : voitures de la ville riche.
    "voiture_atlas": (TOUT_TERRAIN, "car_sand", False),
    "voiture_mistral": (SPORTIVE, "car_red", False),
    "voiture_riviera": (ROADSTER, "car_navy", False),
    # Robotaxis de l'appli Cab (transport.xml), tous jaunes : Mini (le moins cher), Confort (SUV), Van.
    "cab_mini": (CAB_MINI, "taxi_yellow", "cab"),
    "cab_suv": (CAB_SUV, "taxi_yellow", "cab"),
    "cab_van": (CAB_VAN, "taxi_yellow", "cab"),
}
