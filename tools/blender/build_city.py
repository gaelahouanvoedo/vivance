"""Ville de Life Afri (Lilas-sur-Mer) : décors modélisés dans Blender, exportés en glTF pour le moteur C++.

À exécuter DANS Blender : onglet Scripting > Ouvrir ce fichier > Exécuter le script (▶).
Chaque ensemble est une collection séparée, exportée dans son propre fichier (jamais la ville en un seul bloc) :

  assets/city/littoral.glb        mer, eau peu profonde, écume, plage, promenade, phare, port
  assets/city/arbres.glb          palmiers de la corniche, forêt autour de la ville
  assets/city/verdure.glb         arbres d'alignement, haies, massifs fleuris, buissons, herbes, clairières, oyats
  assets/city/routes.glb          chaussées, trottoirs, bordures, marquage, passages piétons
  assets/city/roches.glb          pointe rocheuse, enrochement du port, galets, blocs moussus
  assets/city/eclairage.glb       lampadaires, lanternes, feu du phare (+ lumières ponctuelles)
  assets/city/bateaux_port.glb    bateaux amarrés au port
  assets/city/vehicules/*.glb     voitures, taxi, bus, camionnette, scooter, voilier, bateau de pêche, vedette
  assets/city/faune/*.glb         mouette, moineau, papillons (squelette + animation de vol)
  assets/city/lieux/*.glb         la plage, le parc et sa statue, le terrain de foot, le terrain de basket
                                  (repère local de la parcelle : le moteur les pose sur leur parcelle)

Le plan (parcelles, routes) vient de data/tuning/neighborhoods.xml : modifier le plan puis relancer ce script
remet tous les décors en accord. Les bâtiments jouables restent gérés par le moteur (mode construction).
Le soleil, la lune et le cycle jour / nuit sont gérés par le moteur (data/tuning/sky.xml).

Style : couleurs unies de notre palette pastel ; le moteur ajoute l'ombrage illustré et les contours fins
(même rendu que les personnages). Végétation (arbres ramifiés, palmiers, haies, herbes) : tools/blender/plantes.py,
textures peintes par tools/art/paint_foliage.py (à lancer avant ce script si les textures changent). SECTIONS ci-dessous permet de ne reconstruire qu'une partie.
"""
import importlib
import json
import os
import sys

import bpy

TOOLS = r"c:\Users\GaelAHOUANVOEDO\Desktop\Github\sims-africa\tools\blender"
if TOOLS not in sys.path:
    sys.path.insert(0, TOOLS)

MODULES = ("common", "littoral", "arbres", "verdure", "routes", "roches", "eclairage", "vehicules", "taxi", "car_scolaire", "faune", "mobilier", "lieux", "batiments", "restaurants")
importlib.reload(importlib.import_module("plantes"))  # végétation partagée (tools/blender/plantes.py)
for _name in MODULES:  # relance dans la même session Blender : on recharge le code modifié
    importlib.reload(importlib.import_module("city." + _name))
# Les autres modules de la ville déjà chargés (loisirs, commerces, kenney...) ajoutent leurs couleurs à la palette de
# common au chargement : common vient d'être rechargé (palette neuve), on les recharge aussi, sinon leurs couleurs
# manquent (KeyError « pool_foam » quand build_lieux.py importe puis recharge ce fichier).
for _name in sorted(n for n in sys.modules if n.startswith("city.") and n[len("city."):] not in MODULES):
    importlib.reload(sys.modules[_name])

from city import arbres, car_scolaire, common, eclairage, faune, lieux, littoral, roches, routes, taxi, vehicules, verdure  # noqa: E402

SECTIONS = ("littoral", "arbres", "verdure", "routes", "roches", "eclairage", "vehicules", "faune", "lieux")
STATIC_SETS = (  # (section, collection, module, fichier, lumières exportées)
    ("littoral", "Littoral", littoral, "littoral.glb", False),
    ("arbres", "Arbres", arbres, "arbres.glb", False),
    ("verdure", "Verdure", verdure, "verdure.glb", False),
    ("routes", "Routes", routes, "routes.glb", False),
    ("roches", "Roches", roches, "roches.glb", False),
    ("eclairage", "Eclairage", eclairage, "eclairage.glb", True),
)


def collection(name, parent=None):
    """Collection vidée (relancer le script remplace les décors au lieu de les empiler)."""
    coll = bpy.data.collections.get(name)
    if coll is None:
        coll = bpy.data.collections.new(name)
        (parent or bpy.context.scene.collection).children.link(coll)
    coll.hide_viewport = False
    for obj in list(coll.objects):
        data = obj.data
        bpy.data.objects.remove(obj, do_unlink=True)
        if data is not None and data.users == 0:
            for store in (bpy.data.meshes, bpy.data.lights, bpy.data.armatures):
                if store.get(data.name) == data:
                    store.remove(data)
                    break
    return coll


def export(objects, relative, lights=False, animated=False):
    if bpy.context.object and bpy.context.object.mode != "OBJECT":
        bpy.ops.object.mode_set(mode="OBJECT")
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    path = os.path.join(common.OUT, relative)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_yup=True,
                              export_apply=not animated, export_animations=animated, export_skins=animated,
                              export_morph=False, export_lights=lights)
    print("[Life Afri] exporté :", path)


def main(sections=SECTIONS):
    vehicules.register_palette(common.PALETTE)
    city = common.City()
    root = collection("LifeAfri_City")
    for section, name, module, filename, lights in STATIC_SETS:
        if section in sections:
            coll = collection(name, root)
            module.build(coll, city)
            export(list(coll.objects), filename, lights=lights)
    if "vehicules" in sections:
        port = collection("Bateaux_Port", root)
        vehicules.moored_boats(port, littoral.moorings())
        export(list(port.objects), "bateaux_port.glb")
        library = collection("Vehicules", root)
        # Les voitures modernes (taxi, camionnette, voiture_*) viennent de build_voitures.py (city/voitures.MODELS) :
        # ne jamais les écraser par les anciennes versions en boîtes de vehicules.py ni par city/taxi.py.
        from city import voitures
        for name, recipe in {**vehicules.ROAD, **vehicules.SEA}.items():
            if name in voitures.MODELS:
                continue
            export(vehicules.model(library, name, recipe), os.path.join("vehicules", name + ".glb"))
        export(car_scolaire.build(library), os.path.join("vehicules", "car_scolaire.glb"))  # city/car_scolaire.py
        library.hide_viewport = True  # bibliothèque de modèles, tous à l'origine : masquée dans la vue
    if "faune" in sections:
        fauna = collection("Faune", root)
        for name, make in faune.SPECIES.items():
            export(make(fauna), os.path.join("faune", name + ".glb"), animated=True)
        fauna.hide_viewport = True
    if "lieux" in sections:  # lieux détaillés, en coordonnées locales de leur parcelle
        # « -- lots=ecole,electronique » en ligne de commande : seulement ces lieux (les autres gardent leur export).
        only = next((a[5:].split(",") for a in sys.argv[sys.argv.index("--") + 1:] if a.startswith("lots=")), None) if "--" in sys.argv else None
        for lot_id, make in lieux.all_places().items():
            if only and lot_id not in only:
                continue
            coll = collection("Lieu_" + lot_id, root)
            from city import kenney
            kenney.PROPS = []   # meubles du catalogue notés à part (même logique que les maisons)
            make(coll, city.lot(lot_id), city)
            props, kenney.PROPS = kenney.PROPS, None
            with open(os.path.join(common.OUT, "lieux", lot_id + ".furniture.json"), "w", encoding="utf-8") as out:
                json.dump({"props": props}, out, indent=1)
            export(list(coll.objects), os.path.join("lieux", lot_id + ".glb"), lights=True)
            # Emprises des objets solides (repère local de la parcelle) : le moteur bloque le passage dessus.
            obstacles = [list(r) for obj in coll.objects if "obstacles" in obj for r in obj["obstacles"]]
            with open(os.path.join(common.OUT, "lieux", lot_id + ".obstacles.json"), "w", encoding="utf-8") as out:
                json.dump({"rects": obstacles}, out)
            # Battants de portail (exportés à part, fermés) : le jeu les fait pivoter quand quelqu'un arrive.
            from city import loisirs
            gates = loisirs.GATES.get(lot_id, [])
            parts_file = os.path.join(common.OUT, "lieux", lot_id + ".parts.json")
            if gates:
                parts = []
                for g in gates:
                    name = f"{lot_id}_{g['name']}.glb"
                    export([g["obj"]], os.path.join("lieux", name))
                    part = {"file": name, "side": g.get("side", "decor"), "level": 0}
                    if "hinge" in g:  # gond : repère local de la parcelle (centre) ; ouverture : depuis son coin (cases)
                        part.update({"hinge": [round(g["hinge"][0], 3), round(g["hinge"][1], 3)], "swing": round(g["swing"], 4),
                                     "near": [round(g["near"][0], 3), round(g["near"][1], 3)], "radius": g["radius"]})
                    if "slide" in g:  # portail coulissant : déplacement ouvert (monde, m) ; s'ouvre à l'approche
                        part.update({"slide": g["slide"], "near": [round(g["near"][0], 3), round(g["near"][1], 3)], "radius": g["radius"]})
                    if "facing" in g:  # mur d'un lieu : sa face extérieure (axes du jeu) pour la vue coupée
                        part["facing"] = list(g["facing"])
                    if "roam" in g:  # animal qui se promène : zone (repère local centré, m), position et cap d'origine
                        part.update({"roam": g["roam"], "home": g["home"], "yaw": g["yaw"], "speed": g["speed"]})
                    if "pulse" in g:  # eau qui jaillit : point fixe (repère local centré, y en hauteur), amplitudes, rythme
                        part.update({"pulse": [round(v, 3) for v in g["pulse"]], "amp": list(g["amp"]),
                                     "period": g["period"], "phase": round(g["phase"], 3)})
                    parts.append(part)
                with open(parts_file, "w", encoding="utf-8") as out:
                    json.dump({"parts": parts}, out, indent=1)
            elif os.path.exists(parts_file):
                os.remove(parts_file)
            # Éléments fixes du lieu (bassins...) : le jeu les pose comme meubles qui proposent leurs actions.
            fixtures = loisirs.FIXTURES.get(lot_id, [])
            # Modèle à part de chaque élément fixe (contour au survol dans le jeu).
            fx_coll = None
            for n_fx, fx in enumerate(fixtures):
                mesh = fx.pop("mesh", None)
                if mesh is None or not mesh.verts:
                    continue
                if fx_coll is None:
                    fx_coll = collection("Lieu_" + lot_id + "_elements", root)
                name = f"{lot_id}_fx{n_fx}.glb"
                export([mesh.finish(fx_coll)], os.path.join("lieux", name))
                fx["model"] = name
            ambient_file = os.path.join(common.OUT, "lieux", lot_id + ".ambient.json")    # musique (notes animées)
            spots = loisirs.AMBIENT.get("spots", {}).get(lot_id)
            zones = loisirs.AMBIENT.get("zones", {}).get(lot_id)  # zones nommées (promenade d'un habitant)
            if lot_id in loisirs.AMBIENT or spots or zones:
                with open(ambient_file, "w", encoding="utf-8") as out:
                    json.dump({"sources": loisirs.AMBIENT.get(lot_id, []), "spots": spots or {}, "zones": zones or {}}, out,
                              indent=1)
            elif os.path.exists(ambient_file):
                os.remove(ambient_file)
            levels_file = os.path.join(common.OUT, "lieux", lot_id + ".levels.json")      # étage praticable
            if lot_id in loisirs.LEVELS:
                with open(levels_file, "w", encoding="utf-8") as out:
                    json.dump(loisirs.LEVELS[lot_id], out, indent=1)
            elif os.path.exists(levels_file):
                os.remove(levels_file)
            fixtures_file = os.path.join(common.OUT, "lieux", lot_id + ".fixtures.json")
            if fixtures:
                with open(fixtures_file, "w", encoding="utf-8") as out:
                    json.dump({"fixtures": fixtures}, out, indent=1)
            elif os.path.exists(fixtures_file):
                os.remove(fixtures_file)
    print("[Life Afri] ville terminée")


if __name__ == "__main__":
    # « -- sections=routes,verdure » en ligne de commande : seulement ces ensembles.
    _only = next((a[9:].split(",") for a in sys.argv[sys.argv.index("--") + 1:] if a.startswith("sections=")), None) \
        if "--" in sys.argv else None
    main(sections=tuple(_only) if _only else SECTIONS)
