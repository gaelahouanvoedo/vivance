"""Arbres : palmiers de la corniche et forêt autour de la ville (le monde continue, jamais de vide)."""
import random

import plantes
from mathutils import Vector

from .common import PROMENADE, MeshBuilder, coast_x, resample, rng_for, seafront_runs, to_blender

FOREST_COUNT = 1700


def add_tree(b, x, z, scale, rng, kind=None, lod=1.0):
    """Arbre (coordonnées du jeu x, z) : manguier ou neem (feuillus), jacaranda en fleurs, filao près des côtes ;
    kind (0..1) choisit l'espèce comme avant (< 0.12 fleuri, < 0.45 feuillu, sinon filao). lod < 1 : forêt lointaine."""
    kind = rng.random() if kind is None else kind
    if kind < 0.12:
        species = "jacaranda"
    elif kind < 0.45:
        species = rng.choice(("manguier", "neem"))
    else:
        species = rng.choice(("filao", "neem", "manguier")) if lod < 1.0 else rng.choice(("manguier", "neem", "flamboyant"))
    lo, hi = plantes.SPECIES[species]["height"]
    plantes.tree(b, to_blender(x, z), rng, species, rng.uniform(lo, hi) * scale / 1.2, lod)


def add_palm(b, x, z, scale, rng, base=0.0, lean=None):
    """Cocotier (coordonnées du jeu) ; base : hauteur du pied (bac sur un toit) ; lean : décalage du sommet vers l'est
    en mètres (au hasard sinon)."""
    height = 6.2 * scale
    lean_v = None if lean is None else Vector((lean * 2.0 / max(height, 0.5), 0.0, 0.0))
    plantes.palm(b, to_blender(x, z, base), rng, height, lean_v, "cocotier")


def _rng(rng, x, z):
    return rng if rng is not None else random.Random(int(x * 131 + z * 71) & 0xFFFFFF)


def bush_at(b, x, z, y=0.0, radius=0.5, rng=None, leaves=("haie", "haie_b"), squash=0.85):
    """Buisson (coordonnées du jeu, y : hauteur du pied, terre d'un bac par exemple)."""
    plantes.bush(b, to_blender(x, z, y), _rng(rng, x, z), radius, leaves, squash)


def tropical_at(b, x, z, y=0.0, size=0.8, rng=None, count=6):
    """Plante tropicale en touffe (bac, pot, massif)."""
    plantes.tropical_clump(b, to_blender(x, z, y), _rng(rng, x, z), size, count)


def hedge_at(b, p0, p1, height=1.0, width=0.8, rng=None, y=0.0):
    """Haie taillée du point p0 au point p1 (coordonnées du jeu x, z)."""
    plantes.hedge(b, to_blender(p0[0], p0[1]), to_blender(p1[0], p1[1]), height, width, _rng(rng, p0[0], p0[1]), base=y)


def build(collection, city):
    b = MeshBuilder("Arbres")
    rng = rng_for(1)
    # palmiers le long de la promenade de la corniche (côté terre)
    for run in seafront_runs(PROMENADE[1] + 3.5):
        for x, z in resample(run, 14.0):
            add_palm(b, x + PROMENADE[1] + 2.2, z + rng.uniform(-2, 2), rng.uniform(0.85, 1.1), rng)
    # forêt : hors de la ville, jamais sur la mer, la plage ou une route prolongée
    placed = 0
    for _ in range(FOREST_COUNT * 6):
        if placed >= FOREST_COUNT:
            break
        p = city.random_forest_point(rng)
        if not city.in_forest(p) or p[0] < coast_x(p[1]) + 14.0 or city.road_clearance(p) < 2.5:
            continue
        add_tree(b, p[0], p[1], rng.uniform(0.9, 1.4), rng, lod=0.4)
        placed += 1
    print(f"[Life Afri] arbres : {placed} dans la forêt")
    b.finish(collection)
