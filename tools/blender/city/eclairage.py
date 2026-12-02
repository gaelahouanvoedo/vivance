"""Éclairage de la ville : lampadaires des rues, lanternes de la corniche et du port, feu du phare.
Chaque lampe porte une vraie lumière ponctuelle (exportée en KHR_lights_punctual) : le moteur les allume
à la tombée de la nuit (data/tuning/sky.xml, clé « lamps ») et les éteint au matin."""
import math

import bpy

from .common import PORT_Z, PROMENADE, SIDEWALK, MeshBuilder, coast_x, hex_to_linear, lighthouse, resample, \
    seafront_runs, to_blender

STREET_SPACING = 22.0
WARM = "#FFD9A0"


class Lights:
    def __init__(self, collection):
        self.collection = collection
        self.count = 0

    def add(self, kind, position, energy, radius=0.15, color=WARM):
        self.count += 1
        data = bpy.data.lights.new(f"{kind}_{self.count:03d}", "POINT")
        data.energy = energy
        data.color = hex_to_linear(color)[:3]
        data.shadow_soft_size = radius
        obj = bpy.data.objects.new(data.name, data)
        obj.location = to_blender(*position)
        self.collection.objects.link(obj)


def street_lamp(b, x, z, toward, height=5.2):
    """Lampadaire LED contemporain (planche du joueur) : manchon au pied, mât fin effilé gris anthracite, bras droit
    vers la chaussée, tête plate et longue, diffuseur lumineux dessous. Renvoie la position du diffuseur."""
    b.cylinder((x, z, 0.0), 0.13, 1.0, "lamp_post", 16)
    b.cylinder((x, z, 1.0), 0.075, height - 1.0, "lamp_post", 16, top_radius=0.055)
    hx, hz = x + toward[0] * 1.1, z + toward[1] * 1.1
    b.segment_box((x, z), (hx, hz), 0.07, 0.07, "lamp_post", height - 0.07)
    b.segment_box((hx - toward[0] * 0.15, hz - toward[1] * 0.15), (hx + toward[0] * 0.5, hz + toward[1] * 0.5), 0.26,
                  0.07, "lamp_post", height - 0.1)
    b.segment_box((hx - toward[0] * 0.1, hz - toward[1] * 0.1), (hx + toward[0] * 0.45, hz + toward[1] * 0.45), 0.2,
                  0.012, "lamp", height - 0.112)
    return hx + toward[0] * 0.17, hz + toward[1] * 0.17, height - 0.15


def lantern(b, x, z, height=3.6):
    """Lanterne de promenade : fût blanc, globe lumineux. Renvoie la position du globe."""
    b.cylinder((x, z, 0.0), 0.14, 0.3, "white", 8)
    b.cylinder((x, z, 0.0), 0.08, height, "white", 6)
    b.blob((x, z, height + 0.25), 0.3, "lamp")
    b.cylinder((x, z, height + 0.5), 0.2, 0.1, "white", 8, top_radius=0.05)
    return x, z, height + 0.25


def build(collection, city):
    b = MeshBuilder("Eclairage")
    lights = Lights(collection)
    # rues : en quinconce, sur le bord du trottoir, jamais dans un carrefour ni sur une parcelle
    for i, road in enumerate(city.roads):
        for p0, _p1, d, length in road.segments():
            n = (-d[1], d[0])
            t, side = STREET_SPACING / 2, 1
            while t < length:
                off = side * (road.half + SIDEWALK - 0.3)
                q = (p0[0] + d[0] * t + n[0] * off, p0[1] + d[1] * t + n[1] * off)
                if city.inside(q, 0.5) and city.road_clearance(q, skip=i) > 2.0 and city.lot_clearance(q) > 0.1:
                    lights.add("Lampadaire", street_lamp(b, q[0], q[1], (-n[0] * side, -n[1] * side)), 180.0)
                t += STREET_SPACING
                side = -side
    # corniche : lanternes côté terre de la promenade
    for run in seafront_runs(PROMENADE[1]):
        for x, z in resample(run, 18.0)[1:-1]:
            lights.add("Lanterne", lantern(b, x + PROMENADE[1] + 0.4, z), 90.0, 0.25)
    # port : lanternes au bout de la jetée
    px = coast_x(PORT_Z)
    for q in ((px - 26.6, PORT_Z + 1.2), (px - 29.4, PORT_Z - 17.5), (px - 12.0, PORT_Z - 1.2)):
        lights.add("Lanterne", lantern(b, q[0], q[1], 2.8), 70.0, 0.25)
    # phare : un feu puissant (le moteur le fait tourner)
    lx, lz = lighthouse()
    lights.add("Phare", (lx, lz, 10.9), 2500.0, 0.6, "#FFF2D0")
    print(f"[Life Afri] éclairage : {lights.count} lumières")
    b.finish(collection)
