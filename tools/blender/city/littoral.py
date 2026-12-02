"""Littoral : mer, eau peu profonde, écume, plage, promenade de la corniche, phare et port.
Les rochers sont dans roches.py, les lampadaires dans eclairage.py, les bateaux amarrés dans vehicules.py."""
import math

from .common import (CITY_WEST, COAST, PORT_Z, PROMENADE, SEA_FAR, MeshBuilder, coast_x, lighthouse,
                     offset_coast, resample, seafront_runs)


def build(collection, city):
    b = MeshBuilder("Littoral")
    coast = resample(COAST, 4.0)
    # mer : de la côte jusqu'à l'horizon, eau turquoise près du bord, liseré d'écume
    b.quad_strip([(SEA_FAR, z) for _x, z in coast], coast, 0.03, "sea")
    b.quad_strip(offset_coast(-7.0), coast, 0.034, "shallow")
    b.quad_strip(offset_coast(-0.9), coast, 0.038, "foam")
    # sable : bande humide au bord de l'eau, puis sable sec jusqu'au sol de la ville
    b.quad_strip(coast, offset_coast(2.5), 0.026, "sand_wet")
    dry = [(max(CITY_WEST, x + 2.5), z) for x, z in coast]
    b.quad_strip(offset_coast(2.5), dry, 0.025, "sand")
    b.quad_strip(dry, [(CITY_WEST, z) for _x, z in coast], 0.025, "sand")
    # promenade de la corniche, là où la bande entre la mer et la ville est assez large
    for run in seafront_runs(PROMENADE[1]):
        b.quad_strip([(x + PROMENADE[0], z) for x, z in run], [(x + PROMENADE[1], z) for x, z in run], 0.032, "path")

    # phare sur la pointe sud (sa lumière tournante est dans eclairage.py)
    lx, lz = lighthouse()
    b.cylinder((lx, lz, 0.0), 3.2, 0.8, "rock_dark", 12)
    b.cylinder((lx, lz, 0.8), 1.6, 9.0, "white", 12, top_radius=1.25)
    for h in (2.6, 6.0):  # bandes lavande
        b.cylinder((lx, lz, h), 1.62 - (h - 0.8) * 0.04, 1.2, "lavender", 12)
    b.cylinder((lx, lz, 9.8), 1.5, 0.4, "white", 12)
    b.cylinder((lx, lz, 10.2), 1.0, 1.4, "lamp", 10)
    b.cylinder((lx, lz, 11.6), 1.3, 0.8, "lavender", 10, top_radius=0.1)

    # port dans la crique du nord : jetée en L sur pilotis, petit ponton
    px = coast_x(PORT_Z)
    b.box((px - 14.0, PORT_Z, 0.0), (30.0, 3.2, 0.7), "wood")
    b.box((px - 28.0, PORT_Z - 9.0, 0.0), (3.2, 18.0, 0.7), "wood")
    b.box((px - 8.0, PORT_Z + 7.0, 0.0), (2.0, 10.0, 0.5), "wood", math.pi / 2)
    for i in range(8):
        for side in (1.9, -1.9):
            b.cylinder((px - 2.0 - i * 3.8, PORT_Z + side, -0.6), 0.22, 1.8, "wood_dark", 6)
    for i in range(5):  # bittes d'amarrage
        b.cylinder((px - 4.0 - i * 5.5, PORT_Z + 1.3, 0.7), 0.18, 0.45, "wood_dark", 6)
    b.finish(collection)


def moorings():
    """Places des bateaux amarrés au port : (x, z, rotation en radians)."""
    px = coast_x(PORT_Z)
    return [(px - 9.0, PORT_Z + 5.0, 0.0), (px - 18.0, PORT_Z + 5.5, 0.0), (px - 24.0, PORT_Z - 14.0, math.pi / 2),
            (px - 32.0, PORT_Z - 6.0, math.pi / 2)]
