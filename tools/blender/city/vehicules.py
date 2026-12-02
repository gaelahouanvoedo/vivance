"""Véhicules et bateaux : un modèle par fichier (assets/city/vehicules/<nom>.glb) pour que le moteur les fasse
circuler (voitures et bus sur les routes, bateaux qui tanguent au large), plus les bateaux amarrés au port.
Orientation : le véhicule avance vers -Z du jeu ; origine au sol, au centre."""
import math

from mathutils import Matrix

from .common import MeshBuilder, to_blender

PALETTE_EXTRA = {
    "car_coral": "#F2A7A1", "car_sky": "#9CC3E6", "car_mint": "#A9DCC4", "car_lavender": "#C9B3E6",
    "car_cream": "#F4E6C8", "taxi": "#F4BF45", "taxi_black": "#3B3442", "chrome": "#D8D5DD", "amber": "#F2A65A", "bus": "#8FB8DE", "van": "#F8F6F2", "glass": "#BFD9EA",
    "tyre": "#4A4152", "taillight": "#E77A7A", "sail": "#FFFDF8", "hull_blue": "#7FA8CF",
}


class Frame:
    """Repère local d'un véhicule (position et cap) : les pièces sont décrites en coordonnées locales."""

    def __init__(self, b, x=0.0, z=0.0, rot=0.0):
        self.b, self.x, self.z, self.rot = b, x, z, rot

    def at(self, lx, lz):
        bx = lx * math.cos(self.rot) + lz * math.sin(self.rot)
        by = lx * math.sin(self.rot) - lz * math.cos(self.rot)
        return self.x + bx, self.z - by

    def box(self, lx, lz, y, size, color, rot=0.0):
        x, z = self.at(lx, lz)
        self.b.box((x, z, y), size, color, self.rot + rot)

    def rbox(self, lx, lz, y, size, color, bevel=0.015, rot=0.0):
        """Pavé aux arêtes arrondies (MeshBuilder.rbox) dans ce repère."""
        x, z = self.at(lx, lz)
        self.b.rbox((x, z, y), size, color, self.rot + rot, bevel)

    def cylinder(self, lx, lz, y, radius, height, color, segments=8, top=None):
        x, z = self.at(lx, lz)
        self.b.cylinder((x, z, y), radius, height, color, segments, top)

    def blob(self, lx, lz, y, radius, color):
        x, z = self.at(lx, lz)
        self.b.blob((x, z, y), radius, color)

    def wheel(self, lx, lz, radius, width, color="tyre"):
        x, z = self.at(lx, lz)
        m = Matrix.Translation(to_blender(x, z, radius)) @ Matrix.Rotation(self.rot, 4, "Z") @ \
            Matrix.Rotation(math.pi / 2, 4, "Y")
        self.b.cone(m, 12, radius, radius, width, color)

    def sail(self, lz0, lz1, y0, y1, color="sail"):
        """Voile triangulaire verticale dans l'axe du bateau (deux faces : visible des deux côtés)."""
        pts = [self.at(0.0, lz0) + (y0,), self.at(0.0, lz1) + (y0,), self.at(0.0, lz0) + (y1,)]
        for order in (pts, pts[::-1]):
            self.b.face3d(order, color)


# ---------------------------------------------------------------- route
def car(f, color, taxi=False):
    f.box(0, 0, 0.28, (1.8, 4.1, 0.62), color)
    f.box(0, 0.25, 0.9, (1.56, 2.2, 0.55), "glass")
    f.box(0, 0.25, 1.45, (1.66, 2.3, 0.1), color)
    for lx in (-0.6, 0.6):
        f.box(lx, -2.04, 0.5, (0.36, 0.06, 0.14), "lamp")
        f.box(lx, 2.04, 0.5, (0.36, 0.06, 0.14), "taillight")
    for lx in (-0.82, 0.82):
        for lz in (-1.3, 1.3):
            f.wheel(lx, lz, 0.34, 0.26)
    if taxi:
        f.box(0, 0.25, 1.55, (0.7, 0.3, 0.22), "white")


def bus(f):
    f.box(0, 0, 0.35, (2.5, 10.5, 2.6), "bus")
    f.box(0, 0, 1.55, (2.54, 9.6, 0.95), "glass")
    f.box(0, -5.27, 1.0, (2.1, 0.05, 1.5), "glass")
    f.box(0, 0, 2.95, (2.3, 9.8, 0.12), "white")
    for lx in (-0.8, 0.8):
        f.box(lx, -5.26, 0.55, (0.4, 0.06, 0.16), "lamp")
    for lx in (-1.2, 1.2):
        for lz in (-3.6, 3.2, 4.3):
            f.wheel(lx, lz, 0.5, 0.32)


def van(f):
    f.box(0, 0.4, 0.3, (1.95, 3.9, 1.9), "van")
    f.box(0, -2.1, 0.3, (1.9, 1.3, 1.1), "van")
    f.box(0, -1.6, 1.35, (1.8, 0.7, 0.62), "glass", 0.0)
    f.box(0, 0.4, 1.0, (1.99, 2.8, 0.25), "lavender")  # bandeau décoratif
    for lx in (-0.88, 0.88):
        for lz in (-1.9, 1.6):
            f.wheel(lx, lz, 0.36, 0.26)


def scooter(f, color="car_mint"):
    f.wheel(0, -0.62, 0.24, 0.1)
    f.wheel(0, 0.62, 0.24, 0.1)
    f.box(0, 0.1, 0.25, (0.36, 1.2, 0.3), color)
    f.box(0, 0.25, 0.6, (0.32, 0.6, 0.12), "tyre")              # selle
    f.box(0, -0.6, 0.25, (0.3, 0.12, 0.75), color)               # tablier
    f.box(0, -0.62, 1.0, (0.62, 0.06, 0.06), "tyre")            # guidon
    f.box(0, -0.66, 0.85, (0.16, 0.06, 0.1), "lamp")


# ---------------------------------------------------------------- mer
def _hull(f, length, width, height, color, deck="white"):
    f.box(0, 0.35, 0.0, (width, length - 0.7, height), color)
    f.box(0, -(length / 2) + 0.7, 0.0, (width * 0.71, width * 0.71, height), color, math.pi / 4)  # étrave
    f.box(0, 0.3, height, (width - 0.25, length - 1.1, 0.08), deck)


def sailboat(f):
    _hull(f, 7.0, 2.2, 0.9, "white", "wood")
    f.cylinder(0, -0.6, 0.95, 0.08, 8.0, "wood_dark", 6)
    f.sail(-0.5, 2.6, 1.6, 8.6)
    f.sail(-0.8, -3.2, 1.2, 7.8)
    f.box(0, 1.3, 0.98, (1.2, 1.6, 0.45), "white")


def fishing_boat(f):
    _hull(f, 6.4, 2.2, 0.85, "hull_blue")
    f.box(0, 0.9, 0.93, (1.4, 1.5, 1.1), "white")
    f.box(0, 0.9, 2.03, (1.6, 1.7, 0.1), "boat_a")
    f.cylinder(0, -1.4, 0.93, 0.07, 3.2, "wood_dark", 6)


def speedboat(f):
    _hull(f, 5.6, 2.0, 0.7, "boat_c")
    f.box(0, -0.4, 0.78, (1.7, 0.08, 0.5), "glass", 0.0)
    f.box(0, 0.6, 0.78, (1.3, 1.2, 0.4), "white")


ROAD = {
    "voiture_corail": lambda f: car(f, "car_coral"), "voiture_ciel": lambda f: car(f, "car_sky"),
    "voiture_menthe": lambda f: car(f, "car_mint"), "voiture_lavande": lambda f: car(f, "car_lavender"),
    "voiture_creme": lambda f: car(f, "car_cream"),
    "bus": bus, "camionnette": van, "scooter": scooter,
}
SEA = {"voilier": sailboat, "bateau_peche": fishing_boat, "vedette": speedboat}
MOORED = (fishing_boat, sailboat, speedboat, fishing_boat)


def register_palette(palette):
    palette.update(PALETTE_EXTRA)


def model(collection, name, recipe):
    b = MeshBuilder(name)
    recipe(Frame(b))
    return [b.finish(collection)]


def moored_boats(collection, moorings):
    b = MeshBuilder("Bateaux_Port")
    for (x, z, rot), recipe in zip(moorings, MOORED):
        recipe(Frame(b, x, z, rot))
    b.finish(collection)
