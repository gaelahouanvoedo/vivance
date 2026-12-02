"""Tenues taillées : vêtements du créateur confectionnés par nous, d'après une photo du joueur.

À exécuter dans Blender : blender -b --factory-startup --python tools/blender/build_tailored.py [-- <dossier du journal> [<id> ...] [set=m_adult]]
Contrôle sur un vrai personnage, avec le rendu du jeu : AfriLife.exe --essayage <fichier.xml> (-> build/essayage).

Principe (comme un tailleur qui retouche un patron) : on part d'un vêtement de base déjà ajusté à toutes les
morphologies (vêtement MakeHuman exporté par build_cas_assets.py, assets/cas/<set>/<cat>_<base>.glb), puis :
  1. on retire ce qui ne va pas (cravate, boutons de devant…) ;
  2. on repeint le tissu (couleur et trame de la photo, chemise blanche) ;
  3. on ajoute de vraies pièces en volume, dessinées de face sur le gabarit adulte (revers, pan croisé, ceinture et
     boucle, rabats, pochette…) : chaque contour est projeté sur le relief du vêtement (carte de profondeur lissée),
     décollé de quelques millimètres et fermé par des chants ; chaque sommet ajouté reprend, au point le plus proche du
     tissu, les poids des os et les formes du corps (corpulence, musculature…) : la pièce suit toutes les
     morphologies et toutes les animations, comme le vêtement de base ;
  4. on ajoute les revers du pantalon et les poignets mousquetaires (bande du vêtement dédoublée, décollée, fermée) ;
  5. retouches de forme : col rabattu retiré (on garde le pied de col : col officier), poches aplanies (surface
     tendue entre les bords, comme une membrane), col montant ajouté (anneau autour du cou) ;
  6. contrôle des trous : chaque point de la peau que le vêtement de base couvre (vu de l'extérieur, sous cinq angles)
     doit rester couvert ; sinon la tenue n'est pas livrée (le journal dit où sont les trous).
Le gabarit est mis à l'échelle de chaque jeu de corps d'après ses os (cou, bassin, épaules).
Sorties : assets/cas/<set>/<cat>_<id>.glb, assets/cas/hide/<cat>_<id>.json (peau cachée : celle du vêtement de base),
assets/cas/thumbs/<cat>_<id>.png et l'entrée du catalogue data/tuning/cas_catalog.xml.
"""
import json
import math
import os
import shutil
import sys
import xml.etree.ElementTree as ET

import bmesh
import bpy
import numpy as np
from mathutils import Vector, geometry
from mathutils.bvhtree import BVHTree

PROJECT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(PROJECT, "assets", "cas")
CATALOG = os.path.join(PROJECT, "data", "tuning", "cas_catalog.xml")
AGES = ["baby", "child", "teen", "young_adult", "adult", "elder"]
REF = {"neck": 1.478, "pelvis": 0.924, "shoulder": 0.184}   # gabarit : os du jeu m_adult (m)
HOLE_TOLERANCE = 3   # points de peau découverts tolérés (bruit des rayons rasants), au-delà : tenue refusée

# Zones réservées de la texture (u0, v0, u1, v1 ; v vers le haut) : pièces blanches et métal.
UV_WHITE = (0.915, 0.40, 0.985, 0.45)
UV_METAL = (0.915, 0.30, 0.985, 0.36)
UV_SHADOW = (0.915, 0.20, 0.985, 0.26)   # chants des pièces de tissu : tissu dans l'ombre (le bord se lit)
UV_BUTTON = (0.915, 0.12, 0.985, 0.18)
UV_ACCENT = (0.915, 0.02, 0.985, 0.10)   # seconde matière (satin des revers, galons…)
UV_GOLD = (0.915, 0.46, 0.985, 0.50)


# ------------------------------------------------------------------------------------------- les tenues
# Coordonnées de face sur le gabarit adulte : x vers la gauche du personnage (sa droite à l'écran), z vers le haut.
# Chaque contour est une suite de chaînes ("courbe" lissée ou "ligne"), la fin d'une chaîne = début de la suivante.

def _mirror(chains):
    return [(kind, [(-x, z) for x, z in pts]) for kind, pts in chains]


def _rect(x0, z0, x1, z1):
    return [("ligne", [(x0, z0), (x1, z0), (x1, z1), (x0, z1), (x0, z0)])]


def _taper(x_full, x_end, high, low):
    """Épaisseur qui diminue vers x_end (le pan se fond dans le tissu, sans marche visible)."""
    def f(x, _z):
        t = min(1.0, max(0.0, (x_end - x) / max(1e-6, x_end - x_full)))
        return low + (high - low) * t
    return f


# Revers en pointe (« peak lapel ») du côté gauche du personnage, au-dessus du pan croisé.
LAPEL_TOP = [
    ("courbe", [(-0.012, 1.285), (0.018, 1.355), (0.046, 1.425), (0.062, 1.468)]),   # ligne de cassure
    ("ligne", [(0.062, 1.468), (0.094, 1.422), (0.160, 1.452)]),                       # cran, puis la pointe
    ("courbe", [(0.160, 1.452), (0.146, 1.404), (0.122, 1.360), (0.082, 1.318), (0.030, 1.292), (-0.012, 1.285)]),
]
# Revers de l'autre côté (sous le pan) : même dessin en miroir, qui s'arrête au croisement.
LAPEL_UNDER = [
    ("courbe", [(-0.012, 1.285), (-0.030, 1.355), (-0.050, 1.425), (-0.062, 1.468)]),
    ("ligne", [(-0.062, 1.468), (-0.094, 1.422), (-0.160, 1.452)]),
    ("courbe", [(-0.160, 1.452), (-0.146, 1.404), (-0.122, 1.360), (-0.082, 1.318), (-0.040, 1.292), (-0.012, 1.285)]),
]
# Pan croisé : du croisement des revers, il descend en biais jusqu'à la ceinture puis tombe droit jusqu'à l'ourlet.
WRAP_EDGE = [(-0.012, 1.285), (-0.040, 1.200), (-0.062, 1.118), (-0.066, 1.000), (-0.062, 0.880), (-0.058, 0.700)]
WRAP_RIGHT = 0.140

COSTUME_CROISE_VERT = {
    "id": "costume_croise_vert",
    "category": "outfit",
    "label": "Costume croisé vert",
    "base": "toigo_male_suit_3",
    "sexes": ("M",),
    "fabric": (18, 104, 70),          # vert bouteille de la photo (sRGB)
    "shirt": (240, 240, 236),
    "remove": ("tie", "front_buttons", "pocket_square"),
    "keep_uv": [(0.59, 0.88, 0.75, 0.97)],   # boutons des manches
    "cuffs": {"height": 0.045, "offset": 0.004},
    "pieces": [
        # Pan croisé, fondu dans le tissu côté droit (sous le revers et vers la poche).
        {"name": "pan", "outline": [("courbe", WRAP_EDGE), ("ourlet", (-0.058, WRAP_RIGHT)),
                                    ("ligne", [(WRAP_RIGHT, 0.700), (WRAP_RIGHT, 1.330), (0.060, 1.312), (-0.012, 1.285)])],
         "offset": _taper(0.08, WRAP_RIGHT, 0.0032, 0.0010), "uv": "fabric",
         "walls": lambda x, z: x < 0.10 and z < 1.29},
        {"name": "revers_dessous", "outline": LAPEL_UNDER, "offset": 0.0060, "uv": "fabric", "walls": True},
        {"name": "revers_dessus", "outline": LAPEL_TOP, "offset": 0.0085, "uv": "fabric", "walls": True},
        # Ceinture du côté droit, patte qui passe dans la boucle, boucle en métal (quatre barres).
        {"name": "ceinture", "outline": _rect(-0.172, 1.096, -0.056, 1.130), "offset": 0.0042, "uv": "fabric",
         "walls": True},
        {"name": "patte", "outline": [("ligne", [(-0.052, 1.101), (-0.100, 1.101), (-0.110, 1.1125), (-0.100, 1.124),
                                                 (-0.052, 1.124), (-0.052, 1.101)])],
         "offset": 0.0066, "uv": "fabric", "walls": True, "step": 0.002},
        {"step": 0.0015, "name": "boucle_g", "outline": _rect(-0.099, 1.086, -0.095, 1.140), "offset": 0.0085, "uv": "metal", "walls": True},
        {"step": 0.0015, "name": "boucle_d", "outline": _rect(-0.081, 1.086, -0.077, 1.140), "offset": 0.0085, "uv": "metal", "walls": True},
        {"step": 0.0015, "name": "boucle_h", "outline": _rect(-0.099, 1.136, -0.077, 1.140), "offset": 0.0086, "uv": "metal", "walls": True},
        {"step": 0.0015, "name": "boucle_b", "outline": _rect(-0.099, 1.086, -0.077, 1.090), "offset": 0.0086, "uv": "metal", "walls": True},
        # Poches à rabat.
        {"step": 0.0025, "name": "rabat_droit", "outline": [("ligne", [(-0.196, 0.992), (-0.076, 0.992), (-0.078, 0.950), (-0.194, 0.948),
                                                       (-0.196, 0.992)])],
         "offset": 0.0060, "uv": "fabric", "walls": True},
        {"step": 0.0025, "name": "rabat_gauche", "outline": [("ligne", [(0.036, 0.992), (0.176, 0.992), (0.174, 0.948), (0.038, 0.950),
                                                        (0.036, 0.992)])],
         "offset": 0.0060, "uv": "fabric", "walls": True},
        # Poche poitrine passepoilée et pochette blanche.
        {"name": "pochette", "outline": [("ligne", [(0.086, 1.238), (0.152, 1.244), (0.152, 1.258), (0.140, 1.276),
                                                    (0.124, 1.262), (0.108, 1.280), (0.092, 1.262), (0.086, 1.252),
                                                    (0.086, 1.238)])],
         "offset": 0.0050, "uv": "white", "walls": True, "step": 0.002},
        {"name": "passepoil", "outline": [("ligne", [(0.072, 1.231), (0.166, 1.239), (0.166, 1.252), (0.072, 1.244),
                                                     (0.072, 1.231)])],
         "offset": 0.0064, "uv": "fabric", "walls": True, "step": 0.002},
    ],
}

def _circle(cx, cz, r, n=20):
    pts = [(cx + r * math.cos(2 * math.pi * k / n), cz + r * math.sin(2 * math.pi * k / n)) for k in range(n)]
    return [("ligne", pts + [pts[0]])]


# Chemise noire à col officier (pied de col seul), patte de boutonnage cachée, un bouton au col, poignets mousquetaires
# évasés, pans arrondis (ceux de la chemise de base).
CHEMISE_COL_OFFICIER_NOIRE = {
    "id": "chemise_col_officier_noire",
    "category": "top",
    "label": "Chemise col officier noire",
    "base": "elvs_male_shirt_untucked_bd1",
    "sexes": ("M",),
    "fabric": (27, 27, 30),           # noir satiné (sRGB)
    "shirt": (240, 240, 236),
    "button": (40, 40, 44),
    "remove": ("small_islands",),     # tous les boutons (la patte les cache)
    "collar": {"zone": (-0.20, 1.37, 0.20, 1.62)},
    "flatten": [(-0.135, 1.195, -0.040, 1.305), (0.020, 1.195, 0.115, 1.305)],   # poches poitrine retirées
    "sleeve_cuffs": {"length": 0.085, "offset": 0.0035, "flare": 0.0240},
    "pieces": [
        {"name": "patte", "outline": [("ligne", [(0.013, 1.428), (-0.017, 1.428), (-0.017, 0.700)]),
                                      ("ourlet", (-0.017, 0.013)),
                                      ("ligne", [(0.013, 0.700), (0.013, 1.428)])],
         "offset": 0.0022, "uv": "fabric", "walls": True, "step": 0.003},
        {"name": "bouton_col", "outline": _circle(-0.002, 1.418, 0.0055), "offset": 0.0045, "uv": "button",
         "walls": True, "step": 0.0015},
    ],
}

SUIT3_UV = {   # îlots de toigo_male_suit_3 (u0, v0, u1, v1 de la moyenne de leurs UV)
    "tie_knot": (0.88, 0.92, 0.92, 0.96),
    "tie_body": (0.87, 0.80, 0.92, 0.86),
    "lapels": (0.46, 0.53, 0.50, 0.57),
    "upper_collar": (0.48, 0.65, 0.52, 0.70),
    "breast_pocket": (0.32, 0.85, 0.34, 0.87),
    "flaps": (0.28, 0.89, 0.38, 0.92),
    "pocket_square": (0.85, 0.54, 0.87, 0.56),
}

# Costume col officier (col Mao) gris très clair : col montant, devant droit fermé par six boutons argentés, poches
# basses à rabat, poche poitrine passepoilée ; pantalon assorti.
NEHRU_DEVANT_TOP = [(-0.175, 1.452), (-0.120, 1.476), (-0.060, 1.458), (0.0, 1.440), (0.060, 1.458), (0.120, 1.476),
                    (0.175, 1.452)]
COSTUME_COL_OFFICIER_CLAIR = {
    "id": "costume_col_officier_clair",
    "category": "outfit",
    "label": "Costume col officier clair",
    "base": "toigo_male_suit_3",
    "sexes": ("M",),
    "fabric": (214, 214, 208),
    "shirt": (240, 240, 236),
    "remove": ("front_buttons", "pocket_square"),
    "remove_uv": [SUIT3_UV[k] for k in ("tie_knot", "tie_body", "upper_collar")],
    "keep_uv": [(0.59, 0.88, 0.75, 0.97)],
    "relief_radius": 0.06,   # le devant passe par-dessus l'ancienne encolure en V
    "stand_collar": {"front": 1.442, "back": 1.478, "height": 0.036, "open_bottom": 4.0, "open_top": 12.0,
                     "lean": 0.22, "thickness": 0.0035, "clearance": 0.002},
    "pieces": [
        {"name": "devant", "outline": [("courbe", NEHRU_DEVANT_TOP), ("ligne", [(0.175, 1.452), (0.175, 0.700)]),
                                       ("ourlet", (0.175, -0.175)), ("ligne", [(-0.175, 0.700), (-0.175, 1.452)])],
         "offset": lambda x, z: 0.0010 + 0.0022 * min(1.0, max(0.0, (0.175 - abs(x)) / 0.05)), "uv": "fabric",
         "walls": lambda x, z: z < 1.0 and abs(x) < 0.12},
        {"name": "pan", "outline": [("ligne", [(0.008, 1.436), (0.008, 0.700)]), ("ourlet", (0.008, 0.100)),
                                    ("ligne", [(0.100, 0.700), (0.100, 1.460), (0.050, 1.448), (0.008, 1.436)])],
         "offset": lambda x, z: 0.0046 - 0.0014 * min(1.0, max(0.0, (x - 0.03) / 0.07)), "uv": "fabric",
         "walls": lambda x, z: x < 0.02 or z < 1.0},
    ] + [{"name": f"bouton_{k}", "outline": _circle(0.024, 1.405 - 0.068 * k, 0.0068), "offset": 0.0078,
          "uv": "metal", "walls": True, "step": 0.0015} for k in range(6)] + [
        {"step": 0.0025, "name": "rabat_droit", "outline": [("ligne", [(-0.182, 0.992), (-0.076, 0.992), (-0.078, 0.950),
                                                                      (-0.180, 0.948), (-0.182, 0.992)])],
         "offset": 0.0060, "uv": "fabric", "walls": True},
        {"step": 0.0025, "name": "rabat_gauche", "outline": [("ligne", [(0.036, 0.992), (0.164, 0.992), (0.162, 0.948),
                                                                       (0.038, 0.950), (0.036, 0.992)])],
         "offset": 0.0062, "uv": "fabric", "walls": True},
        {"name": "passepoil", "outline": _rect(0.028, 1.258, 0.137, 1.292), "offset": 0.0068, "uv": "fabric",
         "walls": True, "step": 0.002},
    ],
}

SUITS = [COSTUME_CROISE_VERT, CHEMISE_COL_OFFICIER_NOIRE, COSTUME_COL_OFFICIER_CLAIR]


# ------------------------------------------------------------------------------------------- géométrie 2D

def catmull_rom(points, samples=10):
    pts = [Vector(p) for p in points]
    if len(pts) < 3:
        return pts
    ext = [pts[0] * 2 - pts[1]] + pts + [pts[-1] * 2 - pts[-2]]
    out = []
    for i in range(1, len(ext) - 2):
        p0, p1, p2, p3 = ext[i - 1], ext[i], ext[i + 1], ext[i + 2]
        for k in range(samples):
            t = k / samples
            out.append(0.5 * (2 * p1 + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t
                              + (3 * p1 - p0 - 3 * p2 + p3) * t * t * t))
    out.append(pts[-1])
    return out


def resample(points, step, closed=True):
    pts = list(points) + ([points[0]] if closed else [])
    out = [Vector(pts[0])]
    carry = 0.0
    for a, b in zip(pts, pts[1:]):
        a, b = Vector(a), Vector(b)
        seg = (b - a).length
        d = step - carry
        while d < seg:
            out.append(a.lerp(b, d / seg))
            d += step
        carry = seg - (d - step)
    if closed and (out[-1] - out[0]).length < step * 0.5:
        out.pop()
    return out


def inside(poly, px, pz):
    """Test pair-impair, vectorisé (px, pz : tableaux)."""
    res = np.zeros(px.shape, dtype=bool)
    n = len(poly)
    for i in range(n):
        x1, z1 = poly[i]
        x2, z2 = poly[(i + 1) % n]
        cross = ((z1 > pz) != (z2 > pz)) & (px < (x2 - x1) * (pz - z1) / ((z2 - z1) + 1e-12) + x1)
        res ^= cross
    return res


# ------------------------------------------------------------------------------------------- relief du vêtement

def box_blur(a, r, axis):
    pad = [(0, 0)] * a.ndim
    pad[axis] = (r + 1, r)
    c = np.cumsum(np.pad(a, pad, mode="edge"), axis=axis)
    n = a.shape[axis]
    hi = np.take(c, np.arange(2 * r + 1, 2 * r + 1 + n), axis=axis)
    lo = np.take(c, np.arange(0, n), axis=axis)
    return (hi - lo) / (2 * r + 1)


def extreme_filter(a, r, fn):
    out = a
    for axis in (0, 1):
        pad = [(0, 0), (0, 0)]
        pad[axis] = (r, r)
        p = np.pad(out, pad, mode="edge")
        n = out.shape[axis]
        acc = np.take(p, np.arange(0, n), axis=axis)
        for s in range(1, 2 * r + 1):
            acc = fn(acc, np.take(p, np.arange(s, s + n), axis=axis))
        out = acc
    return out


class Relief:
    """Carte de profondeur du devant du vêtement (vue de face, rayons vers +y), creux comblés puis lissée."""

    def __init__(self, bvh, x0=-0.26, x1=0.26, z0=0.62, z1=1.58, step=0.002, radius=0.022):
        self.x0, self.z0, self.step = x0, z0, step
        self.nx = int(round((x1 - x0) / step)) + 1
        self.nz = int(round((z1 - z0) / step)) + 1
        raw = np.full((self.nz, self.nx), np.nan)
        direction = Vector((0.0, 1.0, 0.0))
        for j in range(self.nz):
            z = z0 + j * step
            for i in range(self.nx):
                hit = bvh.ray_cast(Vector((x0 + i * step, -2.0, z)), direction, 4.0)[0]
                if hit is not None:
                    raw[j, i] = hit.y
        self.raw = raw
        self.bvh = bvh
        valid = ~np.isnan(raw)
        f = np.where(valid, -raw, 0.0)
        known = valid.copy()
        for _ in range(120):   # prolonge le relief hors du vêtement (bords propres pour les filtres)
            if known.all():
                break
            s = np.zeros_like(f)
            c = np.zeros_like(f)
            for dj, di in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                k = np.roll(known, (dj, di), (0, 1))
                s += np.where(k, np.roll(f, (dj, di), (0, 1)), 0.0)
                c += k
            grow = ~known & (c > 0)
            f[grow] = s[grow] / c[grow]
            known |= grow
        radius = int(round(radius / step))   # comble les creux plus étroits que 2 × radius (marches, poches, encolure…)
        f = extreme_filter(extreme_filter(f, radius, np.maximum), radius, np.minimum)
        for _ in range(3):
            f = box_blur(box_blur(f, 4, 0), 4, 1)
        self.smooth = -f

    def _ij(self, x, z):
        return (z - self.z0) / self.step, (x - self.x0) / self.step

    def depth(self, x, z):
        fj, fi = self._ij(x, z)
        j0 = int(min(max(math.floor(fj), 0), self.nz - 2))
        i0 = int(min(max(math.floor(fi), 0), self.nx - 2))
        tj = min(max(fj - j0, 0.0), 1.0)
        ti = min(max(fi - i0, 0.0), 1.0)
        a = self.smooth
        return ((a[j0, i0] * (1 - ti) + a[j0, i0 + 1] * ti) * (1 - tj)
                + (a[j0 + 1, i0] * (1 - ti) + a[j0 + 1, i0 + 1] * ti) * tj)

    def covered(self, x, z):
        fj, fi = self._ij(x, z)
        j = int(round(min(max(fj, 0), self.nz - 1)))
        i = int(round(min(max(fi, 0), self.nx - 1)))
        return not np.isnan(self.raw[max(0, j - 1):j + 2, max(0, i - 1):i + 2]).all()

    def hem(self, x, below=1.10):
        """Bas du vêtement à cette abscisse (point couvert le plus bas, sous la taille)."""
        i = int(round(min(max((x - self.x0) / self.step, 0), self.nx - 1)))
        top = int((below - self.z0) / self.step)
        col = ~np.isnan(self.raw[:top, i])
        if not col.any():
            return below
        # Plus haut point non couvert sous la taille : l'ourlet est juste au-dessus.
        holes = np.nonzero(~col)[0]
        return self.z0 + ((holes.max() + 1) if holes.size else 0) * self.step


# ------------------------------------------------------------------------------------------- liaison au tissu

class Binder:
    """Point le plus proche du tissu : poids des os et formes du corps interpolés (barycentriques)."""

    def __init__(self, tris, bvh, deform, shapes):
        self.tris, self.bvh, self.deform, self.shapes = tris, bvh, deform, shapes

    def bind(self, p):
        loc, _n, index, _d = self.bvh.find_nearest(p)
        a, b, c = self.tris[index]
        w = barycentric(loc, a.co, b.co, c.co)
        return list(zip((a, b, c), w))

    def new_vert(self, bm, co, binding):
        v = bm.verts.new(co)
        acc = {}
        for src, w in binding:
            for g, wt in src[self.deform].items():
                acc[g] = acc.get(g, 0.0) + w * wt
        best = sorted(acc.items(), key=lambda kv: -kv[1])[:4]
        total = sum(wt for _g, wt in best) or 1.0
        dv = v[self.deform]
        for g, wt in best:
            dv[g] = wt / total
        for sl in self.shapes:
            delta = Vector((0.0, 0.0, 0.0))
            for src, w in binding:
                delta += (Vector(src[sl]) - src.co) * w
            v[sl] = co + delta
        return v

    def copy_vert(self, bm, src, move):
        """Sommet copié d'un autre (mêmes poids, mêmes formes), déplacé de move dans toutes les formes."""
        v = bm.verts.new(src.co + move, src)
        for sl in self.shapes:
            v[sl] = Vector(src[sl]) + move
        return v


def barycentric(p, a, b, c):
    v0, v1, v2 = b - a, c - a, p - a
    d00, d01, d11 = v0.dot(v0), v0.dot(v1), v1.dot(v1)
    d20, d21 = v2.dot(v0), v2.dot(v1)
    den = d00 * d11 - d01 * d01
    if abs(den) < 1e-14:
        return (1.0, 0.0, 0.0)
    v = (d11 * d20 - d01 * d21) / den
    w = (d00 * d21 - d01 * d20) / den
    u = 1.0 - v - w
    ws = [max(0.0, u), max(0.0, v), max(0.0, w)]
    s = sum(ws) or 1.0
    return tuple(x / s for x in ws)


# ------------------------------------------------------------------------------------------- pièces

def uv_function(kind, region="front"):
    if kind == "fabric":
        if region == "back":   # sur les pièces du dos de la veste (le pantalon peut être d'une autre couleur)
            return lambda x, z: (0.62 + (x + 0.22) * 0.5, 0.035 + (z - 0.62) * 0.43)
        return lambda x, z: (0.05 + (x + 0.22) * 0.5, 0.05 + (z - 0.62) * 0.5)
    rect = {"white": UV_WHITE, "metal": UV_METAL, "shadow": UV_SHADOW, "button": UV_BUTTON, "accent": UV_ACCENT,
            "gold": UV_GOLD}[kind]
    cu, cv = (rect[0] + rect[2]) / 2, (rect[1] + rect[3]) / 2
    su, sv = (rect[2] - rect[0]) * 0.45, (rect[3] - rect[1]) * 0.45
    return lambda x, z: (cu + max(-1, min(1, (x % 0.04) / 0.02 - 1)) * su, cv + max(-1, min(1, (z % 0.04) / 0.02 - 1)) * sv)


def outline_points(piece, fit, relief, step):
    pts = []
    trim_next = False

    def below_hem(p):
        return p.y < relief.hem(p.x) + 0.003

    for kind, data in piece["outline"]:
        if kind == "ourlet":   # le long du bas du vêtement, de x0 à x1, juste au-dessus de l'ourlet
            x0, x1 = data
            fx0, fx1 = fit(x0, 1.0)[0], fit(x1, 1.0)[0]
            n = max(2, int(abs(fx1 - fx0) / step))
            chain = [Vector((fx0 + (fx1 - fx0) * k / n, relief.hem(fx0 + (fx1 - fx0) * k / n) + 0.003)) for k in range(n + 1)]
        else:
            fitted = [fit(x, z) for x, z in data]
            if kind == "courbe":
                chain = catmull_rom(fitted)
            else:
                chain = [Vector(p) for p in fitted]
        if kind == "ourlet":   # ce qui descendait sous l'ourlet, avant et après, est coupé
            while pts and below_hem(pts[-1]):
                pts.pop()
            trim_next = True
        elif trim_next:
            while chain and below_hem(chain[0]):
                chain = chain[1:]
            trim_next = False
        if pts and chain and (pts[-1] - chain[0]).length < 1e-4:
            chain = chain[1:]
        pts += chain
    if (pts[-1] - pts[0]).length < 1e-4:
        pts.pop()
    return resample(pts, step)


def add_piece(bm, piece, fit, unfit, relief, binder, uv_layer, region="front"):
    step = piece.get("step", 0.004)
    poly = outline_points(piece, fit, relief, step)
    nb = len(poly)
    xs = np.array([p.x for p in poly])
    zs = np.array([p.y for p in poly])
    gx, gz = np.meshgrid(np.arange(xs.min(), xs.max(), step), np.arange(zs.min(), zs.max(), step))
    gx, gz = gx.ravel(), gz.ravel()
    keep = inside([(p.x, p.y) for p in poly], gx, gz)
    gx, gz = gx[keep], gz[keep]
    if gx.size:
        d = np.min((gx[:, None] - xs[None, :]) ** 2 + (gz[:, None] - zs[None, :]) ** 2, axis=1)
        far = d > (0.6 * step) ** 2
        gx, gz = gx[far], gz[far]
    coords = [Vector((p.x, p.y)) for p in poly] + [Vector((x, z)) for x, z in zip(gx, gz)]
    out_verts, _edges, faces, _ov, _oe, _of = geometry.delaunay_2d_cdt(coords, [], [list(range(nb))], 1, 1e-7, True)
    if callable(piece["offset"]):   # épaisseur dessinée sur le gabarit
        offset = lambda x, z: piece["offset"](*unfit(x, z))
    else:
        offset = lambda _x, _z, o=piece["offset"]: o
    uvf = uv_function(piece["uv"], region)
    wall_uv = uv_function("shadow" if piece["uv"] in ("fabric", "accent") else piece["uv"], region)
    verts = []
    for p in out_verts:
        x, z = p.x, p.y
        if not relief.covered(x, z):
            verts.append(None)
            continue
        off = offset(x, z)
        surface = relief.depth(x, z)
        co = Vector((x, surface - off, z))
        inward = Vector((0.0, 1.0, 0.0))
        anchor = Vector((x, surface, z))
        # Là où le tissu tourne vers le côté, la carte de profondeur (vue de face) est trop grossière : la pièce suit
        # la vraie surface, décollée le long de sa normale (sinon le vêtement perce la pièce en escalier).
        hit, normal, _i, _d = relief.bvh.ray_cast(Vector((x, -2.0, z)), Vector((0.0, 1.0, 0.0)), 4.0)
        if hit is not None:
            if normal.y > 0:
                normal = -normal
            w = min(1.0, max(0.0, (0.85 - (-normal.y)) / 0.25))
            if w > 0:
                exact = hit + normal * max(off, 0.0015)
                co = co.lerp(exact, w)
                inward = inward.lerp(-normal, w).normalized()
                anchor = anchor.lerp(hit, w)
        verts.append((binder.new_vert(bm, co, binder.bind(anchor)), x, z, off, inward))
    made = []
    for f in faces:
        if any(verts[i] is None for i in f):
            continue
        vs = [verts[i][0] for i in f]
        n = geometry.normal([v.co for v in vs])
        if n.y > 0:   # face tournée vers l'avant (-y)
            f = list(reversed(f))
            vs.reverse()
        try:
            face = bm.faces.new(vs)
        except ValueError:
            continue
        face.smooth = True
        for loop, i in zip(face.loops, f):
            loop[uv_layer].uv = uvf(verts[i][1], verts[i][2])
        made.append(face)
    info = {v[0]: v for v in verts if v is not None}
    # Chants : chaque arête du bord descend jusque sous la surface du vêtement.
    walls = piece["walls"]
    made_set = set(made)
    edges = {e for f in made for e in f.edges if sum(1 for lf in e.link_faces if lf in made_set) == 1}
    lower = {}

    def under(v):
        if v not in lower:
            _v, _x, _z, off, inward = info[v]
            lower[v] = binder.copy_vert(bm, v, inward * (off + 0.0025))
        return lower[v]

    for e in edges:
        mid = (e.verts[0].co + e.verts[1].co) / 2
        if walls is not True and not walls(*unfit(mid.x, mid.z)):
            continue
        face = next(lf for lf in e.link_faces if lf in made_set)
        loop = next(lp for lp in face.loops if lp.edge == e)
        a, b = loop.vert, loop.link_loop_next.vert
        ua, ub = Vector(wall_uv(info[a][1], info[a][2])), Vector(wall_uv(info[b][1], info[b][2]))
        try:
            wall = bm.faces.new([b, a, under(a), under(b)])
        except ValueError:
            continue
        wall.smooth = True
        for lp, uv in zip(wall.loops, (ub, ua, ua + Vector((0, 0.003)), ub + Vector((0, 0.003)))):
            lp[uv_layer].uv = uv
    return len(made)


def add_band(bm, band, binder, uv_layer, offset_of):
    """Bande du vêtement dédoublée : copie décollée le long des normales (épaisseur offset_of(sommet), qui peut
    s'évaser), fermée par des chants sur tout son bord. Poids et formes repris des sommets copiés."""
    if not band:
        return 0
    bm.normal_update()
    normals = {v: Vector(v.normal) for f in band for v in f.verts}
    offsets = {v: offset_of(v) for v in normals}
    copies = {v: binder.copy_vert(bm, v, n * offsets[v]) for v, n in normals.items()}
    new_faces = []
    for f in band:
        nf = bm.faces.new([copies[v] for v in f.verts])
        nf.smooth = True
        for lp, src in zip(nf.loops, f.loops):
            lp[uv_layer].uv = src[uv_layer].uv
        nf.material_index = f.material_index
        new_faces.append(nf)
    band_set = set(new_faces)
    inv = {c: o for o, c in copies.items()}
    for nf in new_faces:
        for loop in nf.loops:
            if sum(1 for lf in loop.edge.link_faces if lf in band_set) != 1:
                continue
            a, b = loop.vert, loop.link_loop_next.vert
            a2 = binder.copy_vert(bm, a, -normals[inv[a]] * (offsets[inv[a]] + 0.0015))
            b2 = binder.copy_vert(bm, b, -normals[inv[b]] * (offsets[inv[b]] + 0.0015))
            wall = bm.faces.new([b, a, a2, b2])
            wall.smooth = True
            for lp, uv in zip(wall.loops, (loop.link_loop_next[uv_layer].uv, loop[uv_layer].uv, loop[uv_layer].uv,
                                           loop.link_loop_next[uv_layer].uv)):
                lp[uv_layer].uv = uv
    return len(new_faces)


def add_stand_collar(bm, spec, neck, head, fz, bvh, binder, uv_layer):
    """Col montant (col officier, col Mao) : anneau autour du cou, juste à l'extérieur de tout ce qui est déjà là
    (rayons tirés depuis l'axe du cou), plus bas devant que derrière, légèrement rentré en haut, ouvert devant (coins
    arrondis), avec une épaisseur (face intérieure, tranche du haut, bouts)."""
    axis = (head - neck).normalized()

    def center(z):
        return neck + axis * ((z - neck.z) / axis.z)

    front, back = fz(spec["front"]), fz(spec["back"])
    height, drop = spec["height"], 0.015
    n_phi, rows = 96, 8

    def base_h(phi):
        return back - (back - front) * (1 + math.cos(phi)) / 2

    def ray_dir(phi):
        return Vector((math.sin(phi), -math.cos(phi), 0.0))

    radii = []
    for i in range(n_phi):
        phi = 2 * math.pi * i / n_phi
        z = base_h(phi) + 0.006
        o, d = center(z), ray_dir(phi)
        last, start = None, o
        for _ in range(12):
            hit = bvh.ray_cast(start, d, 0.25)[0]
            if hit is None:
                break
            last, start = hit, hit + d * 0.0005
        radii.append((last - o).length if last is not None else None)
    known = [r for r in radii if r is not None]
    fallback = sorted(known)[len(known) // 2] if known else 0.07
    radii = [r if r is not None else fallback for r in radii]
    for _ in range(3):
        radii = [(radii[i - 1] + 2 * radii[i] + radii[(i + 1) % n_phi]) / 4 for i in range(n_phi)]

    def radius(phi):
        t = (phi % (2 * math.pi)) / (2 * math.pi) * n_phi
        i = int(t) % n_phi
        f = t - int(t)
        return radii[i] * (1 - f) + radii[(i + 1) % n_phi] * f + spec.get("clearance", 0.003)

    cols = n_phi + 1
    outer, inner = [], []
    uvf = uv_function("fabric", spec.get("region", "front"))
    for j in range(rows + 1):
        t = j / rows
        opening = math.radians(spec["open_bottom"] + (spec["open_top"] - spec["open_bottom"]) * t * t)
        o_row, i_row = [], []
        for i in range(cols):
            phi = opening + (2 * math.pi - 2 * opening) * i / (cols - 1)
            z = base_h(phi) - drop + (height + drop) * t
            d = ray_dir(phi)
            r = radius(phi) - spec.get("lean", 0.10) * max(0.0, z - base_h(phi))
            c = center(z)
            po, pi_ = c + d * r, c + d * (r - spec.get("thickness", 0.003))
            o_row.append((binder.new_vert(bm, po, binder.bind(po)), phi, z))
            i_row.append((binder.new_vert(bm, pi_, binder.bind(pi_)), phi, z))
        outer.append(o_row)
        inner.append(i_row)

    def face(vs, hint, uvs):
        try:
            f = bm.faces.new(vs)
        except ValueError:
            return
        f.normal_update()
        if f.normal.dot(hint) < 0:
            f.normal_flip()
        f.smooth = True
        by_vert = dict(zip(vs, uvs))
        for lp in f.loops:
            lp[uv_layer].uv = by_vert[lp.vert]

    def uv_of(entry):
        _v, phi, z = entry
        return Vector(uvf((phi - math.pi) * 0.08, z))

    for j in range(rows):
        for i in range(cols - 1):
            q = [outer[j][i], outer[j][i + 1], outer[j + 1][i + 1], outer[j + 1][i]]
            face([e[0] for e in q], ray_dir((q[0][1] + q[1][1]) / 2), [uv_of(e) for e in q])
            q = [inner[j][i], inner[j][i + 1], inner[j + 1][i + 1], inner[j + 1][i]]
            face([e[0] for e in q], -ray_dir((q[0][1] + q[1][1]) / 2), [uv_of(e) for e in q])
    for i in range(cols - 1):   # tranche du haut
        q = [outer[rows][i], outer[rows][i + 1], inner[rows][i + 1], inner[rows][i]]
        face([e[0] for e in q], axis, [uv_of(e) for e in q])
    for i, sign in ((0, -1.0), (cols - 1, 1.0)):   # bouts, devant
        for j in range(rows):
            phi = outer[j][i][1]
            q = [outer[j][i], outer[j + 1][i], inner[j + 1][i], inner[j][i]]
            face([e[0] for e in q], Vector((math.cos(phi), math.sin(phi), 0.0)) * sign, [uv_of(e) for e in q])
    return rows * (cols - 1) * 2 + (cols - 1) + 2 * rows


def trouser_cuffs(trouser_faces, height):
    """Bas de chaque jambe, sur height au-dessus de l'ourlet."""
    hems = {}
    for f in trouser_faces:
        for v in f.verts:
            hems[v.co.x > 0] = min(hems.get(v.co.x > 0, 9.0), v.co.z)
    return [f for f in trouser_faces if all(v.co.z < hems[v.co.x > 0] + height for v in f.verts)]


def sleeve_cuffs(faces, wrist, elbow, length, offset, flare):
    """Bout d'une manche (au-delà du coude, sur length depuis le poignet) et épaisseur évasée vers la main."""
    sign = 1.0 if wrist.x > 0 else -1.0
    axis = (elbow - wrist).normalized()
    sleeve = [f for f in faces if all(sign * v.co.x > abs(elbow.x) * 0.9 for v in f.verts)]
    if not sleeve:
        return [], None
    end = min((v.co - wrist).dot(axis) for f in sleeve for v in f.verts)
    band = [f for f in sleeve if all((v.co - wrist).dot(axis) < end + length for v in f.verts)]

    def offset_of(v):
        t = min(1.0, max(0.0, ((v.co - wrist).dot(axis) - end) / length))
        return offset + flare * (1.0 - t) ** 1.5
    return band, offset_of


def collar_fall(main_faces, zone, reach=0.05):
    """Col rabattu : sommets de la zone dont l'intérieur (vers le corps) retombe sur la chemise à moins de reach
    (le rabat et ses pointes sont posés sur le tissu ; le pied de col, lui, n'a que le cou derrière)."""
    tris, owners = [], []
    for f in main_faces:
        for k in range(1, len(f.verts) - 1):
            tris.append((f.verts[0].co.copy(), f.verts[k].co.copy(), f.verts[k + 1].co.copy()))
            owners.append(f)
    flat = [c for t in tris for c in t]
    bvh = BVHTree.FromPolygons(flat, [[3 * i, 3 * i + 1, 3 * i + 2] for i in range(len(tris))])
    marked = set()
    for v in {v for f in main_faces for v in f.verts if zone(v.co)}:
        n = v.normal
        if n.length < 0.5:
            continue
        hit = bvh.ray_cast(v.co - n * 0.0015, -n, reach)
        if hit[0] is not None and owners[hit[2]] not in v.link_faces:
            marked.add(v)
    return [f for f in main_faces if 2 * sum(v in marked for v in f.verts) >= len(f.verts)]


def flatten(verts, inside, shapes, body_bvh, gap=0.004, iterations=400):
    """Aplanit une zone (poches) : surface tendue entre les sommets du bord (membrane), jamais à moins de gap de la
    peau (la membrane couperait la poitrine) ; formes déplacées d'autant."""
    region = [v for v in verts if inside(v.co)]
    rs = set(region)
    pos = {v: v.co.copy() for v in rs}
    for v in region:
        for e in v.link_edges:
            o = e.other_vert(v)
            pos.setdefault(o, o.co.copy())
    nbrs = {v: [e.other_vert(v) for e in v.link_edges] for v in region}
    for _ in range(iterations):
        pos.update({v: sum((pos[n] for n in nbrs[v]), Vector()) / len(nbrs[v]) for v in region if nbrs[v]})
    for v in region:
        loc, normal, _i, _d = body_bvh.find_nearest(pos[v])
        if loc is not None and (pos[v] - loc).dot(normal) < gap:
            pos[v] = loc + normal * gap
        move = pos[v] - v.co
        v.co = pos[v]
        for sl in shapes:
            v[sl] = Vector(v[sl]) + move
    return len(region)


# ------------------------------------------------------------------------------------------- tissu

def uv_mask(faces, uv_layer, w, h):
    """Pixels de la texture couverts par ces faces (triangles UV pleins)."""
    mask = np.zeros((h, w), dtype=bool)
    for f in faces:
        uv = [Vector((lp[uv_layer].uv.x * w, lp[uv_layer].uv.y * h)) for lp in f.loops]
        for k in range(1, len(uv) - 1):
            a, b, c = uv[0], uv[k], uv[k + 1]
            x0, x1 = int(max(0, min(a.x, b.x, c.x) - 1)), int(min(w - 1, max(a.x, b.x, c.x) + 1))
            y0, y1 = int(max(0, min(a.y, b.y, c.y) - 1)), int(min(h - 1, max(a.y, b.y, c.y) + 1))
            if x1 < x0 or y1 < y0:
                continue
            ys, xs = np.mgrid[y0:y1 + 1, x0:x1 + 1]
            px, py = xs + 0.5, ys + 0.5
            d = (b.y - c.y) * (a.x - c.x) + (c.x - b.x) * (a.y - c.y)
            if abs(d) < 1e-9:
                continue
            l1 = ((b.y - c.y) * (px - c.x) + (c.x - b.x) * (py - c.y)) / d
            l2 = ((c.y - a.y) * (px - c.x) + (a.x - c.x) * (py - c.y)) / d
            inside_ = (l1 >= -0.02) & (l2 >= -0.02) & (1 - l1 - l2 >= -0.02)
            mask[y0:y1 + 1, x0:x1 + 1] |= inside_
    return mask


def repaint(image, suit, trousers_mask=None):
    w, h = image.size
    px = np.empty(w * h * 4, dtype=np.float32)
    image.pixels.foreach_get(px)
    px = px.reshape(h, w, 4)
    rgb = px[..., :3]
    lum = rgb.mean(axis=2)
    sat = (rgb.max(axis=2) - rgb.min(axis=2)) / (rgb.max(axis=2) + 1e-6)
    vv, uu = np.meshgrid((np.arange(h) + 0.5) / h, (np.arange(w) + 0.5) / w, indexing="ij")
    shirt = (lum > 0.55) & (sat < 0.4)
    red = rgb[..., 0] > rgb[..., 2] + 0.15
    kept = np.zeros_like(shirt)
    for u0, v0, u1, v1 in suit.get("keep_uv", ()):   # zones de la texture d'origine gardées telles quelles
        kept |= (uu > u0) & (uu < u1) & (vv > v0) & (vv < v1)
    fabric = ~(shirt | red | kept)
    rng = np.random.default_rng(7)
    # Trame de laine : sergé fin (diagonales de 4 px) + chiné doux à grande échelle + grain.
    yy, xx = np.mgrid[0:h, 0:w]
    twill = ((xx + yy) % 4 < 2).astype(np.float32) * 0.035 - 0.0175
    mottle = rng.standard_normal((h, w)).astype(np.float32)
    for _ in range(2):
        mottle = box_blur(box_blur(mottle, 12, 0), 12, 1)
    mottle = mottle / (np.abs(mottle).max() + 1e-6) * 0.05
    grain = rng.standard_normal((h, w)).astype(np.float32) * 0.018
    base = np.array(suit["fabric"], dtype=np.float32) / 255.0
    shade = 1.0 + twill + mottle + grain
    out = rgb.copy()
    out[fabric] = (base[None, None, :] * shade[..., None])[fabric]
    if trousers_mask is not None and suit.get("trousers_fabric"):   # pantalon d'une autre couleur
        tm = fabric & trousers_mask
        tb = np.array(suit["trousers_fabric"], dtype=np.float32) / 255.0
        out[tm] = (tb[None, None, :] * shade[..., None])[tm]
    white = np.array(suit["shirt"], dtype=np.float32) / 255.0
    ref = np.median(lum[shirt]) if shirt.any() else 1.0
    out[shirt] = np.clip(white[None, :] * np.clip(lum[shirt] / ref, 0.82, 1.05)[:, None], 0, 1)
    button = np.array(suit.get("button", (46, 46, 50)), dtype=np.float32) / 255.0
    accent = np.array(suit.get("accent", suit["fabric"]), dtype=np.float32) / 255.0
    gold = np.array((196, 152, 74), dtype=np.float32) / 255.0
    for rect, color in ((UV_WHITE, white), (UV_METAL, None), (UV_SHADOW, base * 0.42), (UV_BUTTON, button),
                        (UV_ACCENT, accent), (UV_GOLD, gold)):
        m = (uu >= rect[0]) & (uu <= rect[2]) & (vv >= rect[1]) & (vv <= rect[3])
        if color is None:   # métal brossé argenté (dégradé + reflets)
            t = (vv[m] - rect[1]) / (rect[3] - rect[1])
            g = 0.55 + 0.35 * np.abs(np.sin(t * 6.0)) + rng.standard_normal(t.shape) * 0.02
            out[m] = np.stack([g * 0.95, g * 0.96, g], axis=1)
        else:
            out[m] = color
    px[..., :3] = np.clip(out, 0, 1)
    px[..., 3] = 1.0
    new = bpy.data.images.new(image.name + "_taille", w, h, alpha=False)
    new.pixels.foreach_set(px.ravel())
    new.pack()
    return new


# ------------------------------------------------------------------------------------------- contrôle des trous

def mesh_bvh(mesh):
    return BVHTree.FromPolygons([v.co.copy() for v in mesh.vertices], [list(p.vertices) for p in mesh.polygons])


def covered_points(body, bvh, reach=0.30):
    """Sommets de la peau cachés par le vêtement : la peau est visée depuis l'extérieur (normale et quatre directions
    inclinées de 35°) et chaque rayon doit rencontrer le vêtement avant elle."""
    out = set()
    for v in body.data.vertices:
        n = Vector(v.normal)
        if n.length < 0.5:
            continue
        t1 = n.orthogonal().normalized()
        t2 = n.cross(t1)
        ok = True
        for d in (n, (n + t1 * 0.7).normalized(), (n - t1 * 0.7).normalized(), (n + t2 * 0.7).normalized(),
                  (n - t2 * 0.7).normalized()):
            origin = v.co + d * reach
            if bvh.ray_cast(origin, -d, reach - 0.0005)[0] is None:
                ok = False
                break
        if ok:
            out.add(v.index)
    return out


def load_body(set_id):
    before = set(bpy.context.scene.objects)
    bpy.ops.import_scene.gltf(filepath=os.path.join(OUT, set_id, "body.glb"))
    new = [o for o in bpy.context.scene.objects if o not in before]
    body = next(o for o in new if o.type == "MESH" and o.vertex_groups)
    for o in new:
        o.hide_render = True
    return body, new


def holes(body, base_bvh, garment):
    """Points de peau couverts par le vêtement de base et découverts par la tenue (regroupés par zones de 5 cm)."""
    lost = covered_points(body, base_bvh) - covered_points(body, mesh_bvh(garment.data))
    zones = {}
    for i in lost:
        c = body.data.vertices[i].co
        key = (round(c.x / 0.05) * 0.05, round(c.z / 0.05) * 0.05)
        zones[key] = zones.get(key, 0) + 1
    return len(lost), sorted(zones.items(), key=lambda kv: -kv[1])


# ------------------------------------------------------------------------------------------- un jeu de corps

def islands(bm):
    seen, groups = set(), []
    for f in bm.faces:
        if f in seen:
            continue
        stack, group = [f], []
        seen.add(f)
        while stack:
            g = stack.pop()
            group.append(g)
            for e in g.edges:
                for n in e.link_faces:
                    if n not in seen:
                        seen.add(n)
                        stack.append(n)
        groups.append(group)
    return groups


def island_info(group, uv_layer):
    cos = np.array([v.co[:] for f in group for v in f.verts])
    uvs = np.array([lp[uv_layer].uv[:] for f in group for lp in f.loops])
    return {"min": cos.min(axis=0), "max": cos.max(axis=0), "mean": cos.mean(axis=0), "uv": uvs.mean(axis=0)}


def build(suit, set_id, report=print):  # noqa: C901 (étapes à la suite, commentées)
    src = os.path.join(OUT, set_id, f"{suit['category']}_{suit['base']}.glb")
    if not os.path.exists(src):
        return False
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=src)
    rig = next(o for o in bpy.context.scene.objects if o.type == "ARMATURE")
    garment = next(o for o in bpy.context.scene.objects if o.type == "MESH" and o.vertex_groups)
    if any(abs(garment.matrix_world[i][j] - (1.0 if i == j else 0.0)) > 1e-4 for i in range(4) for j in range(4)):
        raise RuntimeError(f"{set_id} : repère du vêtement inattendu")

    def bone(*keys):
        for b in rig.data.bones:
            if all(k in b.name.lower() for k in keys):
                return rig.matrix_world @ b.head_local
        raise RuntimeError(f"os introuvable : {keys}")

    neck, pelvis, shoulder = bone("neck").z, bone("pelvis").z, bone("upperarm", "_l").x
    remove = suit.get("remove", ())
    kz = (neck - pelvis) / (REF["neck"] - REF["pelvis"])
    kx = shoulder / REF["shoulder"]

    def fit(x, z):
        return (x * kx, pelvis + (z - REF["pelvis"]) * kz)

    def unfit(x, z):
        return (x / kx, REF["pelvis"] + (z - pelvis) / kz)

    base_bvh = mesh_bvh(garment.data)   # vêtement de base, pour le contrôle des trous
    body, body_objects = load_body(set_id)
    body_bvh = mesh_bvh(body.data)
    bm = bmesh.new()
    bm.from_mesh(garment.data)
    uv_layer = bm.loops.layers.uv.active
    deform = bm.verts.layers.deform.active
    shapes = list(bm.verts.layers.shape.values())
    groups = islands(bm)
    trousers, removed, jacket = [], [], []
    for g in groups:
        info = island_info(g, uv_layer)
        size = (info["max"] - info["min"]).max()
        if info["min"][2] < pelvis * 0.4:
            trousers += g
        elif any(u0 < info["uv"][0] < u1 and v0 < info["uv"][1] < v1 for u0, v0, u1, v1 in suit.get("remove_uv", ())):
            removed += g
        elif "small_islands" in remove and size < 0.035:   # boutons
            removed += g
        elif "tie" in remove and info["uv"][0] > 0.84 and info["uv"][1] > 0.72:
            removed += g
        elif ("pocket_square" in remove and size < 0.12 and info["mean"][0] > 0
              and 0.83 < info["uv"][0] < 0.90 and 0.50 < info["uv"][1] < 0.60):
            removed += g
        elif ("front_buttons" in remove and size < 0.035 and abs(info["mean"][0]) < 0.08 * kx
              and pelvis < info["mean"][2] < pelvis + 0.40 * kz and info["mean"][1] < -0.05):
            removed += g
        else:
            jacket += g
    notes = []
    if suit.get("collar"):   # col officier : le rabat du col est retiré, le pied de col reste
        x0, z0, x1, z1 = suit["collar"]["zone"]
        (fx0, fz0), (fx1, fz1) = fit(x0, z0), fit(x1, z1)
        bm.normal_update()
        fall = set(collar_fall(jacket, lambda c: fx0 < c.x < fx1 and fz0 < c.z < fz1))
        removed += list(fall)
        jacket = [f for f in jacket if f not in fall]
        notes.append(f"col rabattu {len(fall)} faces")
    for x0, z0, x1, z1 in suit.get("flatten", ()):
        (fx0, fz0), (fx1, fz1) = fit(x0, z0), fit(x1, z1)
        n = flatten({v for f in jacket for v in f.verts}, lambda c: fx0 < c.x < fx1 and fz0 < c.z < fz1 and c.y < -0.03,
                    shapes, body_bvh)
        notes.append(f"{n} sommets aplanis")
    bm.verts.ensure_lookup_table()
    jacket_set = set(jacket)
    tris = [t for t in bm.calc_loop_triangles() if t[0].face in jacket_set]
    tri_verts = [(t[0].vert, t[1].vert, t[2].vert) for t in tris]
    bvh = BVHTree.FromPolygons([v.co.copy() for v in bm.verts], [[a.index, b.index, c.index] for a, b, c in tri_verts])
    relief = Relief(bvh, radius=suit.get("relief_radius", 0.022))
    binder = Binder(tri_verts, bvh, deform, shapes)
    added = 0
    for piece in suit["pieces"]:
        added += add_piece(bm, piece, fit, unfit, relief, binder, uv_layer, suit.get("fabric_uv", "front"))
    if suit.get("stand_collar"):
        added += add_stand_collar(bm, suit["stand_collar"], bone("neck"), bone("head"), lambda z: fit(0.0, z)[1], bvh,
                                  binder, uv_layer)
    cuffs = 0
    if suit.get("cuffs"):
        c = suit["cuffs"]
        cuffs += add_band(bm, trouser_cuffs(trousers, c["height"] * kz), binder, uv_layer, lambda _v: c["offset"])
    if suit.get("sleeve_cuffs"):
        c = suit["sleeve_cuffs"]
        for side in ("_l", "_r"):
            band, offset_of = sleeve_cuffs(jacket, bone("hand", side), bone("lowerarm", side), c["length"] * kz,
                                           c["offset"], c["flare"])
            cuffs += add_band(bm, band, binder, uv_layer, offset_of)
    trouser_ids = set()   # faces du pantalon (indices après nettoyage, pour la peinture)
    for f in trousers:
        f.tag = True
    bmesh.ops.delete(bm, geom=list(set(removed)), context="FACES")
    loose = [v for v in bm.verts if not v.link_faces]
    bmesh.ops.delete(bm, geom=loose, context="VERTS")
    bm.faces.index_update()
    trouser_ids = {f.index for f in bm.faces if f.tag}
    bm.to_mesh(garment.data)
    bm.free()
    garment.data.update()
    try:
        garment.data.set_sharp_from_angle(angle=math.radians(50))
    except AttributeError:
        pass
    # Tissu repeint (une seule texture de couleur pour tout le vêtement, pièces ajoutées comprises).
    mat = garment.data.materials[0]
    images = [n for n in mat.node_tree.nodes if n.type == "TEX_IMAGE"]
    node = next((n for n in images if any(l.to_socket.name == "Base Color" for l in n.outputs["Color"].links)),
                next(n for n in images if not any(k in n.image.name.lower() for k in ("norm", "spec", "rough"))))
    trousers_mask = None
    if suit.get("trousers_fabric") and trousers:
        bm2 = bmesh.new()
        bm2.from_mesh(garment.data)
        uv2 = bm2.loops.layers.uv.active
        low = [f for f in bm2.faces if f.calc_center_median().z < pelvis * 0.4 or f.index in trouser_ids]
        trousers_mask = uv_mask(low, uv2, *node.image.size)
        bm2.free()
    node.image = repaint(node.image, suit, trousers_mask)
    name = f"{suit['category']}_{suit['id']}"
    garment.name = name
    lost, zones = holes(body, base_bvh, garment)
    for o in body_objects:
        bpy.data.objects.remove(o, do_unlink=True)
    if lost > HOLE_TOLERANCE:
        where = ", ".join(f"x {x:+.2f} z {z:.2f} ({n})" for (x, z), n in zones[:8])
        report(f"[taille] {set_id} : {name} REFUSÉ, {lost} points de peau à découvert : {where}")
        return False
    out = os.path.join(OUT, set_id, f"{name}.glb")
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    garment.select_set(True)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", use_selection=True, export_apply=False,
                              export_animations=True, export_skins=True, export_morph=True, export_morph_normal=False,
                              export_attributes=False, export_yup=True, export_image_format="JPEG")
    report(f"[taille] {set_id} : {name} ({added} faces ajoutées, {cuffs} pour les revers / poignets, "
           f"aucun trou ({lost} point(s) de peau à la limite), {len(set(removed))} retirées, {len(garment.data.vertices)} sommets{''.join(', ' + n for n in notes)})")
    if set_id == f"{suit['sexes'][0].lower()}_adult":
        render_thumb(garment, thumb_path(suit))
    return True


# ------------------------------------------------------------------------------------------- images

def thumb_path(suit):
    return os.path.join(OUT, "thumbs", f"{suit['category']}_{suit['id']}.png")


def _studio(resolution, transparent):
    """Vignette : couleurs de la texture, éclairage de studio, sans reflets (comme les vignettes MakeHuman)."""
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.light = "STUDIO"
    scene.display.shading.color_type = "TEXTURE"
    scene.display.shading.show_specular_highlight = False
    scene.display.shading.show_cavity = True
    scene.display.shading.cavity_type = "WORLD"
    scene.render.resolution_x, scene.render.resolution_y = resolution
    scene.render.film_transparent = transparent
    try:
        scene.view_settings.view_transform = "Standard"
    except TypeError:
        pass
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    scene.collection.objects.link(cam)
    scene.camera = cam
    return scene, cam


def _aim(cam, target, distance, yaw_deg, height):
    yaw = math.radians(yaw_deg)
    cam.location = Vector((math.sin(yaw) * distance, -math.cos(yaw) * distance, height))
    cam.rotation_euler = (Vector(target) - cam.location).to_track_quat("-Z", "Y").to_euler()


def render_thumb(garment, path):
    for o in bpy.context.scene.objects:
        o.hide_render = o.type == "MESH" and o is not garment
    scene, cam = _studio((256, 256), True)
    lo = np.array([min((garment.matrix_world @ v.co)[i] for v in garment.data.vertices) for i in range(3)])
    hi = np.array([max((garment.matrix_world @ v.co)[i] for v in garment.data.vertices) for i in range(3)])
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = float((hi - lo)[[0, 2]].max()) * 1.08
    _aim(cam, (lo + hi) / 2, 4.0, 0, (lo[2] + hi[2]) / 2)
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


# ------------------------------------------------------------------------------------------- catalogue

def update_catalog(suit, ages):
    tree = ET.parse(CATALOG)
    root = tree.getroot()
    node = next((c for c in root.findall("Category") if c.get("id") == suit["category"]), None)
    if node is None:
        node = ET.SubElement(root, "Category", id=suit["category"])
    item = next((i for i in node.findall("Item") if i.get("id") == suit["id"]), None)
    if item is None:
        items = list(node)
        after = next((k for k, i in enumerate(items) if i.get("id") == suit["base"]), len(items) - 1)
        item = ET.Element("Item", id=suit["id"])
        node.insert(after + 1, item)
    item.set("label", suit["label"])
    item.set("sex", "".join(suit["sexes"]))
    item.set("ages", " ".join(a for a in AGES if a in ages))
    item.set("thumb", f"cas/thumbs/{suit['category']}_{suit['id']}.png")
    ET.indent(root)
    tree.write(CATALOG, encoding="utf-8", xml_declaration=True)


def main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    log_dir = args[0] if args else None   # dossier du journal (blender -b ne transmet pas toujours la console)
    log = open(os.path.join(log_dir, "journal.txt"), "w", encoding="utf-8") if log_dir else None

    def report(msg):
        print(msg)
        if log:
            log.write(msg + "\n")
            log.flush()

    only = {a for a in args[1:] if not a.startswith("set=")}   # identifiants à refaire (toutes les tenues sinon)
    sets = {a[4:] for a in args[1:] if a.startswith("set=")}     # essais : un seul jeu de corps (catalogue inchangé)
    for suit in SUITS:
        if only and suit["id"] not in only:
            continue
        ages = []
        for sex in suit["sexes"]:
            for age in AGES:
                if sets and f"{sex.lower()}_{age}" not in sets:
                    continue
                if build(suit, f"{sex.lower()}_{age}", report):
                    ages.append(age)
        if not ages:
            report(f"[taille] {suit['id']} : aucun vêtement de base {suit['base']}")
            continue
        if sets:
            continue
        hide = os.path.join(OUT, "hide", f"{suit['category']}_{suit['base']}.json")
        if os.path.exists(hide):
            shutil.copy(hide, os.path.join(OUT, "hide", f"{suit['category']}_{suit['id']}.json"))
        update_catalog(suit, ages)
        report(f"[taille] {suit['id']} : {', '.join(ages)}")


if __name__ == "__main__":
    try:
        main()
    except Exception:
        import traceback
        traceback.print_exc()
        if "--" in sys.argv and len(sys.argv) > sys.argv.index("--") + 1:
            with open(os.path.join(sys.argv[sys.argv.index("--") + 1], "journal.txt"), "a", encoding="utf-8") as f:
                f.write(traceback.format_exc())
        raise
