"""Animaux du zoo de Lilas-sur-Mer : lion et lionne, crocodile, flamant et perroquet, singe, girafe, zèbre, éléphant,
hippopotame, rhinocéros, autruche, guépard, gazelle. Modelés en volumes doux (ellipsoïdes et segments orientés) aux proportions réelles, couleurs naturelles ;
statiques pour l'instant (poses variées par individu).

Chaque animal est décrit dans son propre repère : avant = +f, côté gauche = +s, hauteur = h (mètres), puis posé à
(x, z) du jeu avec un cap (yaw, radians, 0 = vers +X) et une échelle."""
import math

from mathutils import Matrix, Vector

from .common import PALETTE, _sphere, to_blender

PALETTE.update({
    "lion_fur": "#C99A58", "lion_light": "#E2C08A", "lion_mane": "#7A4A26", "nose_dark": "#2E2420",
    "croc": "#4F5A38", "croc_dark": "#3A4329", "croc_belly": "#B7B08A",
    "flamingo": "#EF8FA6", "flamingo_dark": "#D86A86", "beak_dark": "#2A2426", "leg_pink": "#E98AA0",
    "parrot_red": "#D63A32", "parrot_blue": "#2F6FC0", "parrot_yellow": "#F2C230", "parrot_green": "#3E9A4E",
    "monkey": "#6E5440", "monkey_face": "#C9A585", "monkey_dark": "#4A382B",
    "giraffe": "#D9A35A", "giraffe_spot": "#7A4A22", "giraffe_light": "#F1DDB2", "hoof": "#3A302A",
    "zebra": "#F2F0EA", "zebra_stripe": "#222226", "elephant": "#8E8A86", "elephant_dark": "#77736F", "tusk": "#F1EBDC",
    "hippo": "#7F6E73", "hippo_pink": "#C99AA0", "eye_dark": "#1A1A1C",
    "rhino": "#8F8B85", "rhino_dark": "#6E6A65", "horn": "#D9D0BE",
    "ostrich": "#2A2628", "ostrich_white": "#F2EFE8", "ostrich_skin": "#C9A08A",
    "cheetah": "#E0B060", "cheetah_light": "#F4E2BC", "gazelle": "#B9783E", "gazelle_light": "#F3E8D6",
})


class Animal:
    """Repère d'un animal : origine au sol, cap yaw, échelle s ; pièces en coordonnées (avant, gauche, hauteur)."""

    def __init__(self, b, x, z, yaw, s=1.0):
        self.b, self.x, self.z, self.yaw, self.s = b, x, z, yaw, s

    def pt(self, f, sd, h):
        c, n = math.cos(self.yaw), math.sin(self.yaw)
        gx = self.x + self.s * (f * c - sd * n)
        gz = self.z + self.s * (f * n + sd * c)
        return Vector(to_blender(gx, gz, h * self.s))

    def ell(self, f, sd, h, rf, rs, rh, color, pitch=0.0, roll=0.0, turn=0.0):
        """Ellipsoïde : demi-axes rf (vers l'avant), rs (de côté), rh (en hauteur) ; pitch > 0 : avant relevé."""
        m = Matrix.Translation(self.pt(f, sd, h)) @ Matrix.Rotation(-(self.yaw + turn), 4, "Z") \
            @ Matrix.Rotation(-pitch, 4, "Y") @ Matrix.Rotation(roll, 4, "X") \
            @ Matrix.Diagonal((rf * self.s, rs * self.s, rh * self.s, 1.0))
        self.b._template(_sphere(), m, color)

    def seg(self, p0, p1, r0, r1, color, segments=8):
        """Segment arrondi (membre, cou, queue) entre deux points du repère de l'animal."""
        a, b_ = self.pt(*p0), self.pt(*p1)
        d = b_ - a
        length = d.length
        if length < 1e-4:
            return
        rot = Vector((0.0, 0.0, 1.0)).rotation_difference(d.normalized()).to_matrix().to_4x4()
        m = Matrix.Translation((a + b_) / 2) @ rot
        self.b.cone(m, segments, r0 * self.s, r1 * self.s, length, color)
        self.b._template(_sphere(), Matrix.Translation(b_) @ Matrix.Diagonal((r1 * self.s,) * 3 + (1.0,)), color)

    def leg(self, f, sd, top, r, color, foot=None, bend=0.0):
        """Patte : de la hanche (hauteur top) au sol, genou légèrement plié vers l'arrière (bend)."""
        knee = (f - bend, sd, top * 0.5)
        self.seg((f, sd, top), knee, r, r * 0.8, color)
        self.seg(knee, (f, sd, 0.04), r * 0.8, r * 0.65, color)
        if foot:
            self.ell(f + 0.03, sd, 0.04, r * 1.1, r * 0.9, 0.05, foot)


# ---------------------------------------------------------------- félins
def lion(b, x, z, yaw, s=1.0):
    """Lion debout : corps musclé, poitrail, crinière sombre et ample, museau clair, queue à houppe."""
    a = Animal(b, x, z, yaw, s)
    a.ell(0.0, 0, 0.95, 0.85, 0.36, 0.38, "lion_fur")
    a.ell(0.5, 0, 0.98, 0.42, 0.36, 0.44, "lion_fur")
    a.ell(-0.55, 0, 0.92, 0.4, 0.34, 0.36, "lion_fur")
    for sd in (0.17, -0.17):
        a.leg(0.55, sd, 0.85, 0.1, "lion_fur", foot="lion_light", bend=-0.04)
        a.leg(-0.62, sd, 0.85, 0.11, "lion_fur", foot="lion_light", bend=0.08)
    a.ell(0.92, 0, 1.28, 0.36, 0.42, 0.46, "lion_mane")                      # crinière
    a.ell(0.72, 0, 1.12, 0.3, 0.36, 0.42, "lion_mane")
    a.ell(1.12, 0, 1.3, 0.26, 0.22, 0.24, "lion_fur")                         # tête
    a.ell(1.33, 0, 1.2, 0.14, 0.13, 0.11, "lion_light")                       # museau
    a.ell(1.45, 0, 1.24, 0.04, 0.05, 0.035, "nose_dark")
    for sd in (0.1, -0.1):
        a.ell(1.3, sd, 1.36, 0.025, 0.025, 0.02, "eye_dark")
        a.ell(1.0, sd * 1.8, 1.55, 0.05, 0.06, 0.07, "lion_fur")             # oreilles
    a.seg((-0.85, 0, 1.0), (-1.2, 0, 0.7), 0.05, 0.035, "lion_fur")
    a.seg((-1.2, 0, 0.7), (-1.4, 0, 0.45), 0.035, 0.03, "lion_fur")
    a.ell(-1.45, 0, 0.4, 0.08, 0.07, 0.09, "lion_mane")                       # houppe


def lioness(b, x, z, yaw, s=1.0):
    """Lionne couchée, tête levée : corps long et bas, pattes avant allongées."""
    a = Animal(b, x, z, yaw, s)
    a.ell(0.0, 0, 0.36, 0.85, 0.36, 0.3, "lion_fur")
    a.ell(-0.5, 0.05, 0.32, 0.42, 0.38, 0.3, "lion_fur")
    for sd in (0.16, -0.16):
        a.seg((0.55, sd, 0.18), (1.15, sd, 0.08), 0.08, 0.07, "lion_fur")
        a.ell(1.2, sd, 0.06, 0.1, 0.08, 0.05, "lion_light")
    a.ell(-0.6, 0.3, 0.2, 0.35, 0.12, 0.14, "lion_fur")                      # patte arrière repliée
    a.seg((0.5, 0, 0.45), (0.8, 0, 0.72), 0.17, 0.14, "lion_fur")            # cou
    a.ell(0.92, 0, 0.8, 0.22, 0.18, 0.18, "lion_fur")
    a.ell(1.08, 0, 0.73, 0.12, 0.11, 0.09, "lion_light")
    a.ell(1.19, 0, 0.76, 0.035, 0.045, 0.03, "nose_dark")
    for sd in (0.09, -0.09):
        a.ell(1.06, sd, 0.85, 0.02, 0.02, 0.018, "eye_dark")
        a.ell(0.84, sd * 1.6, 0.97, 0.04, 0.05, 0.06, "lion_fur")
    a.seg((-0.85, 0, 0.3), (-1.5, 0.35, 0.06), 0.045, 0.03, "lion_fur")
    a.ell(-1.55, 0.37, 0.07, 0.07, 0.06, 0.06, "lion_mane")


# ---------------------------------------------------------------- reptiles
def crocodile(b, x, z, yaw, s=1.0, curl=0.25):
    """Crocodile : corps bas et large, longue queue qui s'effile (légère courbe), museau long, rangées d'écailles."""
    a = Animal(b, x, z, yaw, s)
    a.ell(0.0, 0, 0.2, 0.95, 0.36, 0.17, "croc")
    a.ell(0.0, 0, 0.12, 0.85, 0.32, 0.1, "croc_belly")
    pts = [(-0.8 - k * 0.32, curl * (k / 6) ** 2 * 2.0, 0.17 - k * 0.018) for k in range(7)]
    for k in range(6):
        a.seg(pts[k], pts[k + 1], 0.16 - k * 0.022, 0.14 - k * 0.022, "croc")
        a.ell(pts[k][0], pts[k][1], pts[k][2] + 0.12 - k * 0.012, 0.06, 0.03, 0.04, "croc_dark")
    a.ell(0.95, 0, 0.2, 0.32, 0.22, 0.12, "croc")                              # tête
    a.ell(1.35, 0, 0.17, 0.32, 0.12, 0.07, "croc")                             # museau
    a.ell(1.35, 0, 0.13, 0.31, 0.115, 0.04, "croc_belly")
    for sd in (0.1, -0.1):
        a.ell(1.0, sd, 0.32, 0.05, 0.045, 0.04, "croc_dark")                   # yeux saillants
        a.ell(1.02, sd, 0.34, 0.02, 0.02, 0.02, "eye_dark")
    for k in range(7):                                                         # écailles dorsales
        for sd in (0.08, -0.08):
            a.ell(0.6 - k * 0.2, sd, 0.36, 0.06, 0.03, 0.04, "croc_dark")
    for f, sd in ((0.55, 0.3), (0.55, -0.3), (-0.55, 0.32), (-0.55, -0.32)):   # pattes écartées
        a.seg((f, sd * 0.6, 0.15), (f + 0.08, sd * 1.25, 0.04), 0.07, 0.05, "croc")
        a.ell(f + 0.12, sd * 1.3, 0.03, 0.09, 0.07, 0.025, "croc_dark")


# ---------------------------------------------------------------- oiseaux
def flamingo(b, x, z, yaw, s=1.0, one_leg=False):
    """Flamant rose : corps ovale, long cou en S, bec courbé noir et rose, pattes fines (parfois sur une seule)."""
    a = Animal(b, x, z, yaw, s)
    a.ell(0.0, 0, 0.95, 0.24, 0.13, 0.14, "flamingo", pitch=-0.15)
    a.ell(-0.22, 0, 0.98, 0.12, 0.1, 0.07, "flamingo_dark", pitch=-0.3)       # queue
    neck = [(0.18, 0, 1.0), (0.28, 0, 1.2), (0.2, 0, 1.4), (0.26, 0, 1.58)]
    for p, q in zip(neck, neck[1:]):
        a.seg(p, q, 0.035, 0.03, "flamingo")
    a.ell(0.3, 0, 1.6, 0.06, 0.045, 0.05, "flamingo")
    a.seg((0.34, 0, 1.6), (0.43, 0, 1.53), 0.025, 0.012, "beak_dark")
    a.seg((0.03, 0.05, 0.85), (0.03, 0.05, 0.03), 0.012, 0.012, "leg_pink", 6)
    if one_leg:
        a.seg((0.03, -0.05, 0.85), (0.0, -0.05, 0.62), 0.012, 0.012, "leg_pink", 6)
        a.seg((0.0, -0.05, 0.62), (0.05, -0.05, 0.78), 0.012, 0.012, "leg_pink", 6)
    else:
        a.seg((0.03, -0.05, 0.85), (0.03, -0.05, 0.03), 0.012, 0.012, "leg_pink", 6)


def parrot(b, x, z, h, yaw, colors=("parrot_red", "parrot_blue", "parrot_yellow"), s=1.0):
    """Perroquet posé (sur un perchoir, à la hauteur h) : corps dressé, longue queue, bec crochu clair."""
    a = Animal(b, x, z, yaw, s)
    body, wing, tail = colors
    a.ell(0.0, 0, h + 0.15, 0.08, 0.07, 0.15, body)
    for sd in (0.065, -0.065):
        a.ell(-0.01, sd, h + 0.14, 0.06, 0.02, 0.12, wing)
    a.seg((-0.03, 0, h + 0.03), (-0.1, 0, h - 0.3), 0.035, 0.015, tail)
    a.ell(0.02, 0, h + 0.33, 0.07, 0.06, 0.065, body)
    a.ell(0.09, 0, h + 0.32, 0.035, 0.025, 0.04, "giraffe_light")
    for sd in (0.04, -0.04):
        a.ell(0.06, sd, h + 0.36, 0.012, 0.01, 0.012, "eye_dark")


# ---------------------------------------------------------------- singes
def monkey(b, x, z, yaw, s=1.0, h=0.0, pose=0):
    """Singe assis (sur le sol ou une branche à la hauteur h) : dos voûté, visage clair, bras longs, queue en crosse."""
    a = Animal(b, x, z, yaw, s)
    a.ell(0.0, 0, h + 0.34, 0.17, 0.16, 0.25, "monkey", pitch=0.2)
    a.ell(0.06, 0, h + 0.66, 0.13, 0.13, 0.13, "monkey")
    a.ell(0.16, 0, h + 0.63, 0.06, 0.09, 0.08, "monkey_face")
    for sd in (0.04, -0.04):
        a.ell(0.21, sd, h + 0.67, 0.015, 0.015, 0.015, "eye_dark")
        a.ell(0.03, sd * 3.2, h + 0.7, 0.03, 0.04, 0.045, "monkey_face")      # oreilles
    for sd in (0.13, -0.13):                                                     # cuisses repliées, pieds
        a.seg((0.0, sd, h + 0.15), (0.22, sd, h + 0.22), 0.07, 0.05, "monkey")
        a.seg((0.22, sd, h + 0.22), (0.2, sd, h + 0.03), 0.05, 0.04, "monkey")
    if pose == 1:                                                                # bras levé (il se gratte la tête)
        a.seg((0.05, 0.15, h + 0.5), (0.2, 0.2, h + 0.7), 0.04, 0.035, "monkey")
        a.seg((0.2, 0.2, h + 0.7), (0.1, 0.12, h + 0.82), 0.035, 0.03, "monkey")
        a.seg((0.05, -0.15, h + 0.5), (0.2, -0.12, h + 0.18), 0.04, 0.035, "monkey")
    else:
        for sd in (0.15, -0.15):
            a.seg((0.05, sd, h + 0.5), (0.2, sd, h + 0.25), 0.04, 0.035, "monkey")
            a.seg((0.2, sd, h + 0.25), (0.25, sd * 0.6, h + 0.06), 0.035, 0.03, "monkey")
    tail = [(-0.15, 0, h + 0.12), (-0.4, 0, h + 0.05), (-0.62, 0.05, h + 0.2), (-0.58, 0.1, h + 0.38)]
    for p, q in zip(tail, tail[1:]):
        a.seg(p, q, 0.025, 0.02, "monkey_dark")


# ---------------------------------------------------------------- grands herbivores
def giraffe(b, x, z, yaw, s=1.0, neck_bend=0.0):
    """Girafe : corps incliné vers l'arrière, longues pattes, long cou, tête aux ossicônes, robe à taches brunes."""
    a = Animal(b, x, z, yaw, s)
    a.ell(0.0, 0, 1.85, 0.85, 0.38, 0.42, "giraffe", pitch=0.12)
    for sd in (0.17, -0.17):
        a.leg(0.6, sd, 1.75, 0.07, "giraffe", foot="hoof", bend=-0.03)
        a.leg(-0.65, sd, 1.6, 0.075, "giraffe", foot="hoof", bend=0.06)
    neck0, neck1 = (0.65, 0, 2.15), (1.1 + neck_bend, 0, 3.75)
    a.seg(neck0, neck1, 0.17, 0.09, "giraffe")
    a.ell(1.22 + neck_bend, 0, 3.85, 0.3, 0.11, 0.12, "giraffe", pitch=-0.35)
    a.ell(1.45 + neck_bend, 0, 3.74, 0.12, 0.08, 0.08, "giraffe_light")
    for sd in (0.05, -0.05):
        a.seg((1.08 + neck_bend, sd, 3.95), (1.06 + neck_bend, sd, 4.12), 0.02, 0.02, "giraffe_spot", 6)
        a.ell(1.25 + neck_bend, sd * 2.0, 3.9, 0.02, 0.02, 0.02, "eye_dark")
        a.ell(1.05 + neck_bend, sd * 3.0, 3.95, 0.05, 0.03, 0.025, "giraffe")
    for k in range(7):                                                            # crinière courte
        t = k / 6
        p = (neck0[0] + (neck1[0] - neck0[0]) * t - 0.05, 0, neck0[2] + (neck1[2] - neck0[2]) * t + 0.08)
        a.ell(*p, 0.05, 0.02, 0.05, "giraffe_spot")
    import random
    rng = random.Random(int(x * 13 + z * 7))
    for _ in range(22):                                                           # taches des flancs
        f, h = rng.uniform(-0.7, 0.7), rng.uniform(1.65, 2.05)
        w = math.sqrt(max(0.05, 1 - (f / 0.85) ** 2 - ((h - 1.85) / 0.42) ** 2))
        for side in (1, -1):
            a.ell(f, side * 0.38 * w, h, 0.1, 0.02, 0.08, "giraffe_spot")
    for _ in range(8):                                                            # taches du dos
        a.ell(rng.uniform(-0.6, 0.6), rng.uniform(-0.15, 0.15), 2.26, 0.09, 0.08, 0.015, "giraffe_spot")
    for k in range(6):                                                            # taches du cou
        t = (k + 0.5) / 6
        p = (neck0[0] + (neck1[0] - neck0[0]) * t, 0, neck0[2] + (neck1[2] - neck0[2]) * t)
        for sd in (0.13 - 0.06 * t, -(0.13 - 0.06 * t)):
            a.ell(p[0], sd, p[2], 0.07, 0.015, 0.07, "giraffe_spot")
    a.seg((-0.85, 0, 2.0), (-1.0, 0, 1.25), 0.025, 0.02, "giraffe")
    a.ell(-1.02, 0, 1.18, 0.04, 0.04, 0.08, "giraffe_spot")


def zebra(b, x, z, yaw, s=1.0, grazing=False):
    """Zèbre : corps compact, rayures noires (anneaux sur le corps, les pattes et le cou), crinière dressée."""
    a = Animal(b, x, z, yaw, s)
    a.ell(0.0, 0, 1.05, 0.72, 0.3, 0.33, "zebra")
    for sd in (0.14, -0.14):
        a.leg(0.5, sd, 0.95, 0.065, "zebra", foot="hoof", bend=-0.03)
        a.leg(-0.52, sd, 0.95, 0.07, "zebra", foot="hoof", bend=0.06)
        for k in range(4):                                                         # rayures des pattes
            for f in (0.5, -0.52):
                a.ell(f, sd, 0.2 + k * 0.17, 0.075, 0.075, 0.02, "zebra_stripe")
    for k in range(11):                                                            # rayures du corps
        f = -0.62 + k * 0.125
        w = math.sqrt(max(0.0, 1 - (f / 0.72) ** 2))
        a.ell(f, 0, 1.05, 0.03, 0.305 * w + 0.004, 0.335 * w + 0.004, "zebra_stripe", pitch=0.25 if k % 2 else -0.2)
    head_h = 0.55 if grazing else 1.55
    head_f = 1.05 if grazing else 0.95
    a.seg((0.55, 0, 1.2), (head_f - 0.1, 0, head_h + 0.05), 0.15, 0.1, "zebra")
    a.ell(head_f + 0.1, 0, head_h, 0.25, 0.1, 0.11, "zebra", pitch=-1.0 if grazing else -0.6)
    for k in range(4):
        t = (k + 0.5) / 4
        a.ell(0.55 + (head_f - 0.65) * t, 0, 1.2 + (head_h - 1.15) * t, 0.025, 0.14, 0.13, "zebra_stripe")
    a.seg((0.5, 0, 1.38), (head_f - 0.05, 0, head_h + 0.18), 0.04, 0.035, "zebra_stripe")   # crinière
    a.seg((-0.7, 0, 1.15), (-0.85, 0, 0.6), 0.03, 0.02, "zebra")
    a.ell(-0.87, 0, 0.55, 0.04, 0.04, 0.08, "zebra_stripe")


def elephant(b, x, z, yaw, s=1.0, trunk_up=False):
    """Éléphant : corps massif, pattes en colonnes, grandes oreilles, trompe annelée, défenses, petite queue."""
    a = Animal(b, x, z, yaw, s)
    a.ell(0.0, 0, 1.75, 1.25, 0.78, 0.85, "elephant")
    a.ell(-0.6, 0, 1.75, 0.7, 0.72, 0.78, "elephant")
    for f, sd in ((0.75, 0.42), (0.75, -0.42), (-0.85, 0.42), (-0.85, -0.42)):
        a.seg((f, sd, 1.3), (f, sd, 0.08), 0.26, 0.24, "elephant", 12)
        a.ell(f + 0.04, sd, 0.06, 0.26, 0.25, 0.07, "elephant_dark")
    a.ell(1.25, 0, 2.05, 0.55, 0.5, 0.55, "elephant")                              # tête
    for sd in (1, -1):
        a.ell(1.05, sd * 0.58, 2.0, 0.08, 0.5, 0.6, "elephant_dark", roll=sd * 0.2, turn=sd * 0.35)   # oreilles
        a.ell(1.6, sd * 0.32, 2.25, 0.03, 0.03, 0.03, "eye_dark")
        a.seg((1.6, sd * 0.2, 1.65), (2.0, sd * 0.25, 1.35), 0.06, 0.04, "tusk")   # défenses
    if trunk_up:
        trunk = [(1.75, 0, 1.85), (2.05, 0, 1.6), (2.25, 0, 1.75), (2.3, 0, 2.1)]
    else:
        trunk = [(1.75, 0, 1.85), (1.95, 0, 1.3), (2.0, 0, 0.75), (2.05, 0, 0.35)]
    for k, (p, q) in enumerate(zip(trunk, trunk[1:])):
        a.seg(p, q, 0.17 - k * 0.04, 0.13 - k * 0.04, "elephant")
    a.seg((-1.3, 0, 1.9), (-1.45, 0, 1.2), 0.04, 0.03, "elephant")


def hippo(b, x, z, yaw, s=1.0, submerged=0.0):
    """Hippopotame : corps en tonneau, tête large et museau carré, petites oreilles (submerged : enfoncé dans l'eau)."""
    a = Animal(b, x, z, yaw, s)
    d = submerged
    a.ell(0.0, 0, 0.85 - d, 1.15, 0.6, 0.6, "hippo")
    for f, sd in ((0.6, 0.35), (0.6, -0.35), (-0.65, 0.35), (-0.65, -0.35)):
        a.seg((f, sd, 0.6 - d), (f, sd, 0.05 - d), 0.18, 0.17, "hippo", 10)
    a.ell(1.15, 0, 0.95 - d, 0.4, 0.42, 0.38, "hippo")
    a.ell(1.5, 0, 0.82 - d, 0.3, 0.38, 0.28, "hippo")
    a.ell(1.72, 0, 0.75 - d, 0.1, 0.32, 0.15, "hippo_pink")
    for sd in (0.18, -0.18):
        a.ell(1.25, sd, 1.28 - d, 0.07, 0.06, 0.06, "hippo")
        a.ell(1.3, sd, 1.3 - d, 0.025, 0.025, 0.025, "eye_dark")
        a.ell(1.05, sd * 1.3, 1.32 - d, 0.04, 0.05, 0.06, "hippo")
        a.ell(1.78, sd * 0.6, 0.88 - d, 0.03, 0.03, 0.02, "eye_dark")


def rhino(b, x, z, yaw, s=1.0):
    """Rhinocéros blanc : corps lourd en tonneau, bosse du garrot, tête basse et longue, deux cornes, plis de peau."""
    a = Animal(b, x, z, yaw, s)
    a.ell(0.0, 0, 1.0, 1.15, 0.55, 0.6, "rhino")
    a.ell(0.55, 0, 1.3, 0.4, 0.4, 0.35, "rhino")                                   # bosse
    for f, sd in ((0.6, 0.3), (0.6, -0.3), (-0.65, 0.3), (-0.65, -0.3)):
        a.seg((f, sd, 0.75), (f, sd, 0.06), 0.15, 0.14, "rhino", 10)
        a.ell(f + 0.03, sd, 0.05, 0.16, 0.15, 0.05, "rhino_dark")
    for k in range(3):                                                             # plis de peau
        a.ell(0.35 - k * 0.55, 0, 1.0, 0.03, 0.56, 0.61, "rhino_dark")
    a.seg((0.95, 0, 1.15), (1.45, 0, 0.75), 0.3, 0.22, "rhino")                    # tête basse
    a.ell(1.6, 0, 0.66, 0.2, 0.2, 0.17, "rhino")
    a.seg((1.68, 0, 0.82), (1.85, 0, 1.25), 0.09, 0.015, "horn")                   # grande corne
    a.seg((1.4, 0, 0.98), (1.48, 0, 1.15), 0.06, 0.01, "horn")
    for sd in (0.16, -0.16):
        a.ell(1.3, sd, 0.95, 0.025, 0.025, 0.025, "eye_dark")
        a.seg((1.05, sd * 0.9, 1.3), (1.0, sd * 1.2, 1.48), 0.05, 0.03, "rhino")  # oreilles
    a.seg((-1.1, 0, 1.15), (-1.25, 0, 0.75), 0.04, 0.03, "rhino")


def ostrich(b, x, z, yaw, s=1.0, female=False):
    """Autruche : gros corps de plumes (noir et blanc chez le mâle, gris-brun chez la femelle), long cou nu, petite
    tête, longues pattes fortes."""
    a = Animal(b, x, z, yaw, s)
    body = "rhino" if female else "ostrich"
    a.ell(0.0, 0, 1.25, 0.45, 0.32, 0.32, body, pitch=-0.1)
    a.ell(-0.42, 0, 1.3, 0.2, 0.26, 0.18, "ostrich_white" if not female else "rhino_dark", pitch=-0.4)   # queue
    for sd in (0.3, -0.3):
        a.ell(-0.05, sd, 1.28, 0.32, 0.05, 0.2, "ostrich_white" if not female else body)              # ailes
    a.seg((0.32, 0, 1.4), (0.42, 0, 2.15), 0.07, 0.045, "ostrich_skin")
    a.ell(0.47, 0, 2.2, 0.09, 0.07, 0.07, "ostrich_skin")
    a.seg((0.54, 0, 2.18), (0.64, 0, 2.16), 0.03, 0.015, "horn")
    for sd in (0.05, -0.05):
        a.ell(0.5, sd, 2.24, 0.02, 0.02, 0.02, "eye_dark")
    for sd in (0.12, -0.12):
        a.seg((0.02, sd, 1.05), (-0.08, sd, 0.6), 0.08, 0.05, "ostrich_skin")
        a.seg((-0.08, sd, 0.6), (0.02, sd, 0.05), 0.04, 0.035, "ostrich_skin")
        a.ell(0.1, sd, 0.04, 0.12, 0.05, 0.04, "ostrich_skin")


def cheetah(b, x, z, yaw, s=1.0):
    """Guépard : corps svelte, tête ronde, longues pattes fines, queue longue annelée, robe tachetée."""
    import random
    a = Animal(b, x, z, yaw, s)
    a.ell(0.0, 0, 0.72, 0.62, 0.2, 0.22, "cheetah")
    a.ell(0.0, 0, 0.64, 0.55, 0.17, 0.14, "cheetah_light")
    for sd in (0.1, -0.1):
        a.leg(0.45, sd, 0.68, 0.05, "cheetah", foot="cheetah_light", bend=-0.03)
        a.leg(-0.45, sd, 0.7, 0.06, "cheetah", foot="cheetah_light", bend=0.06)
    a.seg((0.5, 0, 0.8), (0.72, 0, 0.92), 0.1, 0.08, "cheetah")
    a.ell(0.82, 0, 0.94, 0.14, 0.12, 0.11, "cheetah")
    a.ell(0.94, 0, 0.9, 0.06, 0.07, 0.05, "cheetah_light")
    a.ell(0.99, 0, 0.91, 0.02, 0.025, 0.02, "nose_dark")
    for sd in (0.05, -0.05):
        a.ell(0.92, sd, 0.98, 0.018, 0.018, 0.016, "eye_dark")
        a.seg((0.93, sd * 1.3, 0.96), (0.97, sd * 1.4, 0.88), 0.008, 0.006, "nose_dark", 5)   # larmes noires
        a.ell(0.76, sd * 1.8, 1.04, 0.03, 0.035, 0.035, "cheetah")
    tail = [(-0.6, 0, 0.74), (-0.95, 0, 0.5), (-1.2, 0.05, 0.3), (-1.32, 0.12, 0.32)]
    for k, (p, q) in enumerate(zip(tail, tail[1:])):
        a.seg(p, q, 0.035, 0.03, "cheetah" if k < 2 else "nose_dark")
    rng = random.Random(int(x * 11 + z * 5))
    for _ in range(40):
        f, h = rng.uniform(-0.55, 0.55), rng.uniform(0.6, 0.9)
        w = math.sqrt(max(0.05, 1 - (f / 0.62) ** 2 - ((h - 0.72) / 0.22) ** 2))
        a.ell(f, rng.choice((1, -1)) * 0.2 * w, h, 0.025, 0.01, 0.025, "nose_dark")


def gazelle(b, x, z, yaw, s=1.0, grazing=False):
    """Gazelle : corps fin fauve au ventre blanc, bande sombre sur le flanc, pattes très fines, cornes annelées."""
    a = Animal(b, x, z, yaw, s)
    a.ell(0.0, 0, 0.72, 0.5, 0.17, 0.19, "gazelle")
    a.ell(0.0, 0, 0.64, 0.45, 0.15, 0.12, "gazelle_light")
    for sd in (0.172, -0.172):
        a.ell(0.0, sd, 0.68, 0.4, 0.008, 0.03, "nose_dark")                       # bande du flanc
    for sd in (0.08, -0.08):
        a.leg(0.38, sd, 0.66, 0.03, "gazelle", foot="hoof", bend=-0.02)
        a.leg(-0.38, sd, 0.68, 0.035, "gazelle", foot="hoof", bend=0.05)
    hh, hf = (0.35, 0.75) if grazing else (1.15, 0.62)
    a.seg((0.38, 0, 0.82), (hf - 0.05, 0, hh), 0.07, 0.05, "gazelle")
    a.ell(hf + 0.06, 0, hh, 0.13, 0.06, 0.07, "gazelle", pitch=-1.0 if grazing else -0.4)
    for sd in (0.03, -0.03):
        a.seg((hf, sd, hh + 0.05), (hf - 0.12, sd * 1.5, hh + 0.3), 0.015, 0.008, "nose_dark", 5)
        a.ell(hf + 0.08, sd * 1.8, hh + 0.03, 0.015, 0.015, 0.015, "eye_dark")
        a.ell(hf - 0.04, sd * 2.6, hh + 0.08, 0.025, 0.04, 0.05, "gazelle")
    a.seg((-0.48, 0, 0.78), (-0.56, 0, 0.6), 0.02, 0.015, "nose_dark")
