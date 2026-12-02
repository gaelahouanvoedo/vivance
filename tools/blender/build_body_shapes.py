"""Formes du corps du créateur ajoutées après coup : poitrine, fermeté de la poitrine, fessier, hanches, musculation.

Étape 1 / 2 (DANS Blender, avec MPFB) : mesure les déformations du corps et de chaque contenu ajusté dessus.
  blender -b --python tools/blender/build_body_shapes.py [-- <set> ... only=<forme> ...]
  blender -b --python tools/blender/build_body_shapes.py -- expressions   (expressions du visage, tous les âges)
  (Blender du Microsoft Store : lancer par blender-launcher.exe ; sortie dans build/cas_shapes/log.txt)
Étape 2 / 2 (Python) : python tools/cas/add_body_shapes.py   greffe ces formes dans les .glb du créateur.
Puis : les maillots et sous-vêtements, découpés dans les corps, sont refaits par build_swimwear.py et
build_underwear.py (ils reprennent toutes les formes du corps).

Pourquoi en deux temps : régénérer tout le créateur (build_cas_assets.py) effacerait les contenus ajoutés après
coup (variantes de couleur, peaux métisses, entrées du catalogue). Ici, chaque forme est mesurée exactement comme
celles de build_cas_assets.py (même humain de base, mêmes vêtements ajustés par MPFB sur le corps déformé), puis
ajoutée aux modèles existants sans toucher au reste.

Sortie : build/cas_shapes/<set>.npz : pour « body » et chaque contenu « cat:nom », positions de base (repère
Blender) et, par forme, les positions déformées. Corps : sommets d'aide MakeHuman déjà retirés (comme à l'export).
"""
import os
import sys
import traceback

import bpy  # noqa: F401  (exécuté dans Blender)
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_cas_assets as cas  # noqa: E402

OUT = os.path.join(cas.PROJECT, "build", "cas_shapes")

AGES = cas.BODY_SHAPE_AGES  # pas de poitrine ni de musculation sculptée pour les bébés et les enfants
shapes_for = cas.body_shapes


def helper_vertices(human):
    """Sommets d'aide MakeHuman (retirés à l'export du corps)."""
    masks = [m for m in human.modifiers if m.type == "MASK" and not m.name.startswith("Delete.")]
    return cas.mask_vertices(human, masks[0]) if masks else []


def capture(cfg, overrides, targets, items):
    """targets : cibles MPFB, chacune « nom » (dosage 1) ou (« nom », dosage)."""
    cas.clear_scene()
    human = cas.make_human(cfg, overrides)
    if targets:
        for target in targets:
            target, weight = (target, 1.0) if isinstance(target, str) else target
            path = os.path.join(cas.LocationService.get_mpfb_data("targets"), target + ".target.gz")
            if not os.path.exists(path):
                raise FileNotFoundError(path)
            cas.TargetService.load_target(human, path, weight=weight, name=os.path.basename(target))
        cas.select_only(human)
        bpy.ops.mpfb.bake_shapekeys()
    body = cas.coords(human).reshape(-1, 3)
    helpers = helper_vertices(human)
    state = {"body": np.delete(body, helpers, axis=0) if helpers else body}
    for key, _cat, folder, name, typ in items:
        state[key] = cas.coords(cas.add_asset(human, folder, name, typ)).reshape(-1, 3)
    return state


def expression_shapes(_sex):
    """Expressions du visage (build_cas_assets.EXPRESSIONS) : forme -> (aucun réglage macro, unités dosées)."""
    return {name: ({}, [(cas.EXPRESSION_UNITS + unit, w) for unit, w in units]) for name, units in cas.EXPRESSIONS.items()}


def build(set_id, only=(), expressions=False):
    """only : formes à refaire (les autres sont reprises de la mesure précédente). expressions : mesurer les
    expressions du visage (corps et contenus du visage seulement) et les ajouter à la mesure existante."""
    cfg = cas.BODY_SETS[set_id]
    items = cas.items_for(cfg)
    path = os.path.join(OUT, f"{set_id}.npz")
    if expressions:
        items = [it for it in items if it[1] in cas.EXPRESSION_CATEGORIES]
        arrays = dict(np.load(path)) if os.path.exists(path) else {}
        base = {name.split("|", 1)[1]: arrays[name] for name in arrays if name.startswith("base|")}
        if "body" not in base or any(key not in base for key, *_ in items):
            print(f"[formes] {set_id} : base du visage ({len(items)} contenus)", flush=True)
            for key, value in capture(cfg, {}, [], items).items():
                base[key] = value
                arrays[f"base|{key}"] = value
        for shape, (overrides, targets) in expression_shapes(cfg["sex"]).items():
            if only and shape not in only:
                continue
            print(f"[formes] {set_id} : {shape}", flush=True)
            for key, value in capture(cfg, overrides, targets, items).items():
                if value.shape == base[key].shape:
                    arrays[f"{shape}|{key}"] = value
        os.makedirs(OUT, exist_ok=True)
        np.savez_compressed(path, **arrays)
        return
    if only and os.path.exists(path):
        previous = np.load(path)
        arrays = {name: previous[name] for name in previous.files}
        base = {name.split("|", 1)[1]: arrays[name] for name in arrays if name.startswith("base|")}
    else:
        print(f"[formes] {set_id} : base ({len(items)} contenus)", flush=True)
        base = capture(cfg, {}, [], items)
        arrays = {f"base|{key}": value for key, value in base.items()}
    for shape, (overrides, targets) in shapes_for(cfg["sex"]).items():
        if only and shape not in only:
            continue
        print(f"[formes] {set_id} : {shape}", flush=True)
        state = capture(cfg, overrides, targets, items)
        for key, value in state.items():
            if value.shape == base[key].shape:
                arrays[f"{shape}|{key}"] = value
    os.makedirs(OUT, exist_ok=True)
    np.savez_compressed(path, **arrays)


def main():
    cas.patch_long_paths()
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    only = tuple(a[len("only="):] for a in args if a.startswith("only="))  # only=muscle_tone_down : cette forme
    expressions = "expressions" in args  # expressions du visage : tous les âges, bébés compris
    wanted = [a for a in args if "=" not in a and a != "expressions"]
    sets = [s for s, cfg in cas.BODY_SETS.items()
            if (expressions or cfg["age_group"] in AGES) and (not wanted or s in wanted)]
    for set_id in sets:
        try:
            build(set_id, only, expressions)
        except Exception:  # noqa: BLE001 - on continue avec les autres corps, l'erreur est dans le journal
            print(f"[formes] ÉCHEC {set_id}\n{traceback.format_exc()}", flush=True)
    print("[formes] terminé", flush=True)


if __name__ == "__main__":
    log = os.path.join(OUT, "log.txt")
    os.makedirs(OUT, exist_ok=True)
    with open(log, "w", encoding="utf-8", buffering=1) as stream:
        sys.stdout = stream
        sys.stderr = stream
        main()
