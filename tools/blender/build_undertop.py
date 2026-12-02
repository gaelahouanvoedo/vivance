"""Haut en bandeau des femmes (sous-vêtement du haut), porté seulement dans l'aperçu « Voir la peau » du créateur
(onglet Tatouages) : on voit le dos, les bras, le ventre et le haut de la poitrine sans montrer les seins.

À exécuter dans Blender : blender -b --factory-startup --python tools/blender/build_undertop.py [-- <dossier des aperçus>]
(après tout changement des corps : il reprend leurs formes, comme les maillots).

Même méthode que les maillots (build_swimwear.py) : la pièce est découpée dans le corps lui-même, juste décollée de la
peau ; elle garde le squelette, les poids, les formes (poitrine, corpulence...) et l'animation.
  -> assets/cas/f_<âge>/undertop_bandeau.glb ; sommets du corps cachés : assets/cas/hide/undertop_bandeau.json.
Pas au catalogue : le moteur la met d'office dans l'aperçu (CharacterAssembly::setUndressed, emplacement « undertop »).
"""
import json
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_swimwear as sw  # noqa: E402

AGES = ["teen", "young_adult", "adult", "elder"]  # âges qui peuvent porter des tatouages
sw.PIECES = {"F": ("undertop", "bandeau", "Bandeau", (0.93, 0.89, 0.84))}  # écru, comme la culotte
sw.OFFSET = 0.0035


def bandeau_region(body, rig, sex):
    """Bande autour de la poitrine : du dessous des seins au-dessus de leur pointe, sur le torse seulement."""
    dom = sw.dominant_groups(body)
    world = body.matrix_world
    points = np.array([tuple(world @ v.co) for v in body.data.vertices])
    zs = points[:, 2]
    height = zs.max() - zs.min()
    s = height / 1.75
    torso = np.array([("spine" in bone or "breast" in bone or "clavicle" in bone) for bone, _w in dom])
    arm = sw.bone_z(rig, "upperarm", "l") or sw.bone_z(rig, "upperarm")
    pelvis = sw.bone_z(rig, "pelvis")
    # Pointe de la poitrine : le point du torse le plus en avant (-Y dans Blender) entre le bassin et les épaules.
    chest = torso & (zs > pelvis + 0.15 * s) & (zs < arm)
    apex = zs[chest][np.argmin(points[chest, 1])]
    low = apex - 0.085 * s
    top = min(apex + 0.075 * s, arm - 0.03 * s)
    return torso & (zs >= low) & (zs <= top)


sw.select_region = bandeau_region


def main():
    preview = sys.argv[sys.argv.index("--") + 1] if "--" in sys.argv and len(sys.argv) > sys.argv.index("--") + 1 else None
    if preview:
        os.makedirs(preview, exist_ok=True)
    hidden_all = None
    for age in AGES:
        result = sw.build_piece(f"f_{age}", "F", preview)
        if not result:
            continue
        _cat, _name, hidden = result
        hidden_all = set(hidden) if hidden_all is None else hidden_all & set(hidden)
    os.makedirs(os.path.join(sw.OUT, "hide"), exist_ok=True)
    with open(os.path.join(sw.OUT, "hide", "undertop_bandeau.json"), "w", encoding="utf-8") as f:
        json.dump({"vertices": sorted(hidden_all or [])}, f)
    print("[bandeau] terminé")


if __name__ == "__main__":
    main()
