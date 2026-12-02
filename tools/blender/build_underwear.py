"""Sous-vêtements de tous les personnages : un caleçon (hommes, garçons) ou une culotte (femmes, filles), portés sous
les vêtements par tout le monde (sauf en maillot de bain). Assis en jupe ou en robe, on ne voit plus la peau entre
les jambes.

À exécuter dans Blender : blender -b --factory-startup --python tools/blender/build_underwear.py [-- <dossier des aperçus>]

Même méthode que les maillots (build_swimwear.py) : la pièce est découpée dans le corps lui-même (zone choisie d'après
les os et la hauteur), à peine décollée de la peau ; elle garde le squelette, les poids, les formes et l'animation.
  -> assets/cas/<set>/underwear_briefs.glb ; sommets du corps cachés : assets/cas/hide/underwear_briefs.json.
Pas au catalogue du créateur : le jeu la met d'office (CharacterAssembly, emplacement « underwear »).
"""
import json
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_swimwear as sw  # noqa: E402

AGES = ["baby", "child", "teen", "young_adult", "adult", "elder"]
sw.PIECES = {
    "F": ("underwear", "briefs", "Culotte", (0.93, 0.89, 0.84)),     # écru
    "M": ("underwear", "briefs", "Caleçon", (0.20, 0.21, 0.26)),     # gris anthracite
}
sw.OFFSET = 0.0032


def briefs_heights(body, rig, sex):
    """Hauteurs (m) de la taille et du bas de la pièce. Culotte : de la taille (sous le nombril) au haut des cuisses ;
    caleçon : un peu plus bas sur les cuisses (boxer court)."""
    world = body.matrix_world
    zs = np.array([(world @ v.co).z for v in body.data.vertices])
    hip = sw.bone_z(rig, "thigh", "l") or sw.bone_z(rig, "thigh")
    pelvis = sw.bone_z(rig, "pelvis")
    s = (max(zs) - min(zs)) / 1.75
    top = pelvis + (0.03 if sex == "F" else 0.045) * s
    low = hip - (0.07 if sex == "F" else 0.14) * s
    return zs, s, top, low


def briefs_region(body, rig, sex):
    """Zone large (bassin et cuisses, un peu au-delà des hauteurs voulues), tranchée ensuite net par briefs_cuts."""
    zs, s, top, low = briefs_heights(body, rig, sex)
    margin = 0.06 * s
    dom = sw.dominant_groups(body)
    keep = np.zeros(len(zs), dtype=bool)
    for i, (bone, _w) in enumerate(dom):
        z = zs[i]
        torso = "pelvis" in bone or "spine_01" in bone or "spine_02" in bone
        thigh = "thigh" in bone
        keep[i] = (torso and z <= top + margin) or (thigh and low - margin <= z <= top + margin)
    return keep


def briefs_cuts(body, rig, sex):
    """Ourlet droit à la taille (on garde le dessous) et en bas des jambes (on garde le dessus)."""
    _zs, _s, top, low = briefs_heights(body, rig, sex)
    return [(top, True), (low, False)]


sw.select_region = briefs_region
sw.CUTS = briefs_cuts


def main():
    preview = sys.argv[sys.argv.index("--") + 1] if "--" in sys.argv and len(sys.argv) > sys.argv.index("--") + 1 else None
    if preview:
        os.makedirs(preview, exist_ok=True)
    hidden_all = None
    for sex in ("F", "M"):
        for age in AGES:
            result = sw.build_piece(f"{sex.lower()}_{age}", sex, preview)
            if not result:
                continue
            _cat, _name, hidden = result
            # Même maillage de base pour tous : on ne cache que ce que toutes les pièces couvrent.
            hidden_all = set(hidden) if hidden_all is None else hidden_all & set(hidden)
    os.makedirs(os.path.join(sw.OUT, "hide"), exist_ok=True)
    with open(os.path.join(sw.OUT, "hide", "underwear_briefs.json"), "w", encoding="utf-8") as f:
        json.dump({"vertices": sorted(hidden_all or [])}, f)
    print("[sous-vêtements] terminé")


if __name__ == "__main__":
    main()
