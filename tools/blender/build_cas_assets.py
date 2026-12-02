"""Pipeline AfriLife : génère tous les contenus du créateur de personnage (CAS).

À exécuter DANS Blender, avec l'extension MPFB installée :
  - via le serveur MCP Blender, ou
  - Blender > onglet Scripting > Ouvrir ce fichier > Exécuter le script.

Produit, pour chaque « jeu de corps » (BODY_SETS) :
  assets/cas/<set>/body.glb           corps seul ; attribut _BODYVERT = numéro de sommet du corps de base
  assets/cas/<set>/<cat>_<nom>.glb    tenues complètes, hauts, bas, chaussures, chapeaux, coiffures, sourcils
  assets/cas/hide/<cat>_<nom>.json    sommets du corps cachés par ce vêtement (le moteur ne les dessine pas)
  assets/cas/<set>/eyes.glb, lashes.glb
Tous partagent le même squelette, la même animation « Idle » et les mêmes formes
(morph targets) : weight_down / weight_up / muscle_down / muscle_up.
Plus : assets/cas/thumbs/*.png, assets/cas/skins/*.png, assets/cas/eyes/*.png
et le catalogue data/tuning/cas_catalog.xml.
"""
import json
import math
import os
import shutil
import sys
import xml.etree.ElementTree as ET
from importlib import import_module

import bpy
import numpy as np

PROJECT = r"c:\Users\GaelAHOUANVOEDO\Desktop\Github\sims-africa"
OUT = os.path.join(PROJECT, "assets", "cas")
CATALOG = os.path.join(PROJECT, "data", "tuning", "cas_catalog.xml")
SHORT_DATA = r"C:\Users\GaelAHOUANVOEDO\mpfbdata"  # jonction : contourne la limite de 260 caractères
# Vêtements et coiffures de la communauté MakeHuman (CC0 / CC-BY, voir CREDITS.md),
# installés par tools/content/install_makehuman_packs.py.
COMMUNITY_DATA = os.path.join(os.environ["USERPROFILE"], "dev", "mhassets")

MPFB = "bl_ext.blender_org.mpfb"
HumanService = import_module(MPFB + ".services.humanservice").HumanService
LocationService = import_module(MPFB + ".services.locationservice").LocationService
TargetService = import_module(MPFB + ".services.targetservice").TargetService

# Âge MakeHuman : 0 = 1 an, 0.1875 = 11 ans, 0.5 = 25 ans, 1 = 90 ans (interpolation linéaire par tranche).
# skin_age : famille de textures de peau MPFB adaptée (young / middleage / old).
AGES = {
    "baby": (0.0, "young"),
    "child": (0.13, "young"),
    "teen": (0.28, "young"),
    "young_adult": (0.43, "young"),
    "adult": (0.62, "middleage"),
    "elder": (0.86, "old"),
}
BODY_SETS = {
    f"{sex.lower()}_{age}": {"gender": 0.0 if sex == "F" else 1.0, "age": value, "sex": sex, "age_group": age,
                            "skin_age": skin_age}
    for sex in ("F", "M") for age, (value, skin_age) in AGES.items()
}
BASE_MACRO = {"muscle": 0.5, "weight": 0.5, "proportions": 0.5, "height": 0.5,
              "cupsize": 0.5, "firmness": 0.5,
              "race": {"asian": 0.34, "caucasian": 0.33, "african": 0.33}}
MORPHS = {
    "weight_down": {"weight": 0.0}, "weight_up": {"weight": 1.0},
    "muscle_down": {"muscle": 0.0}, "muscle_up": {"muscle": 1.0},
}

# Formes du corps sculptées (ados et plus âgés) : poitrine / pectoraux, fermeté (femmes), fessier, hanches,
# musculation localisée. Même nom de forme pour les deux sexes, réalisation propre à chacun.
# (Ajoutées aux modèles existants sans tout régénérer : build_body_shapes.py puis tools/cas/add_body_shapes.py.)
BODY_SHAPE_AGES = ("teen", "young_adult", "adult", "elder")


def muscle_targets(direction, sex):
    """Musculation localisée (en plus de la macro « muscle ») : bras, épaules, avant-bras, cuisses, mollets, dos,
    abdominaux ; pectoraux pour les hommes (chez les femmes, la poitrine a son propre curseur)."""
    parts = []
    for side in ("l", "r"):
        parts += [f"arms/{side}-upperarm-muscle-{direction}", f"arms/{side}-upperarm-shoulder-muscle-{direction}",
                  f"arms/{side}-lowerarm-muscle-{direction}", f"legs/{side}-upperleg-muscle-{direction}",
                  f"legs/{side}-lowerleg-muscle-{direction}"]
    parts.append(f"torso/torso-muscle-dorsi-{direction}")
    if direction == "incr":  # abdominaux dessinés ; à l'inverse, la cible ferait un ventre rond (pas un manque de muscle)
        parts.append("stomach/stomach-tone-incr")
    if sex == "M":
        parts.append(f"torso/torso-muscle-pectoral-{direction}")
    return parts


def body_shapes(sex):
    """Forme -> (réglages macro, cibles MPFB)."""
    shapes = {
        "buttocks_down": ({}, ["buttocks/buttocks-volume-decr"]),
        "buttocks_up": ({}, ["buttocks/buttocks-volume-incr"]),
        "hips_down": ({}, ["hip/hip-scale-horiz-decr"]),
        "hips_up": ({}, ["hip/hip-scale-horiz-incr"]),
        "muscle_tone_down": ({}, muscle_targets("decr", sex)),
        "muscle_tone_up": ({}, muscle_targets("incr", sex)),
    }
    if sex == "F":
        shapes["breast_down"] = ({"cupsize": 0.0}, [])
        shapes["breast_up"] = ({"cupsize": 1.0}, [])
        shapes["breast_firmness_down"] = ({"firmness": 0.0}, [])
        shapes["breast_firmness_up"] = ({"firmness": 1.0}, [])
    else:
        shapes["breast_down"] = ({}, ["torso/torso-muscle-pectoral-decr"])
        shapes["breast_up"] = ({}, ["torso/torso-muscle-pectoral-incr"])
    return shapes


# Curseurs sculptés du catalogue : (id, libellé, sexe, forme) ; forme « breast » partagée (poitrine / pectoraux).
BODY_SLIDERS = [
    ("muscle_tone", "Musculation", "", "muscle_tone"),
    ("breast", "Poitrine", "F", "breast"),
    ("breast_firmness", "Fermeté de la poitrine", "F", "breast_firmness"),
    ("pecs", "Pectoraux", "M", "breast"),
    ("buttocks", "Fessier", "", "buttocks"),
    ("hips", "Hanches", "", "hips"),
]

# Curseurs du visage : (id, libellé, cibles « moins », cibles « plus ») — fichiers MPFB targets/*.target.gz.
# Chaque curseur produit deux formes exportées : <id>_down et <id>_up.
FACE_SLIDERS = [
    ("nose_width", "Largeur du nez", ["nose/nose-scale-horiz-decr"], ["nose/nose-scale-horiz-incr"]),
    ("nose_length", "Longueur du nez", ["nose/nose-scale-vert-decr"], ["nose/nose-scale-vert-incr"]),
    ("nose_bridge", "Arête du nez", ["nose/nose-hump-decr"], ["nose/nose-hump-incr"]),
    ("nostrils", "Narines", ["nose/nose-flaring-decr"], ["nose/nose-flaring-incr"]),
    ("cheekbones", "Pommettes", ["cheek/l-cheek-bones-decr", "cheek/r-cheek-bones-decr"],
     ["cheek/l-cheek-bones-incr", "cheek/r-cheek-bones-incr"]),
    ("cheeks", "Joues", ["cheek/l-cheek-volume-decr", "cheek/r-cheek-volume-decr"],
     ["cheek/l-cheek-volume-incr", "cheek/r-cheek-volume-incr"]),
    ("jaw", "Mâchoire", ["chin/chin-bones-decr"], ["chin/chin-bones-incr"]),
    ("chin_width", "Largeur du menton", ["chin/chin-width-decr"], ["chin/chin-width-incr"]),
    ("chin_height", "Hauteur du menton", ["chin/chin-height-decr"], ["chin/chin-height-incr"]),
    ("lips", "Lèvres", ["mouth/mouth-lowerlip-volume-decr"], ["mouth/mouth-lowerlip-volume-incr"]),
    ("mouth_width", "Largeur de la bouche", ["mouth/mouth-scale-horiz-decr"], ["mouth/mouth-scale-horiz-incr"]),
    ("eye_size", "Taille des yeux", ["eyes/l-eye-scale-decr", "eyes/r-eye-scale-decr"],
     ["eyes/l-eye-scale-incr", "eyes/r-eye-scale-incr"]),
    ("eye_spacing", "Écart des yeux", ["eyes/l-eye-trans-in", "eyes/r-eye-trans-in"],
     ["eyes/l-eye-trans-out", "eyes/r-eye-trans-out"]),
    ("brow_height", "Hauteur des sourcils", ["eyebrows/eyebrows-trans-down"], ["eyebrows/eyebrows-trans-up"]),
    ("face_round", "Rondeur du visage", ["head/head-fat-decr"], ["head/head-fat-incr"]),
    ("head_width", "Largeur de la tête", ["head/head-scale-horiz-decr"], ["head/head-scale-horiz-incr"]),
]
# Contenus qui suivent la forme du visage (les tenues et chaussures ne bougent pas).
FACE_CATEGORIES = {"hair", "hat", "brows", "eyes", "lashes"}

# Expressions du visage animées par le moteur (CharacterAssembly : clignements, émotion dominante, parole) :
# mélanges d'unités d'expression MakeHuman (targets/expression/units/african/<unité>, dosage 0 à 1). Mesurées et
# greffées sans tout régénérer : build_body_shapes.py -- expressions, puis tools/cas/add_body_shapes.py.
# Les globes oculaires (eyes) ne les suivent pas (ils seraient écrasés quand les paupières se ferment).
EXPRESSION_UNITS = "expression/units/african/"
EXPRESSIONS = {
    "expr_blink": [("eye-left-closure", 1.0), ("eye-right-closure", 1.0)],
    "expr_smile": [("mouth-corner-puller", 1.0), ("eye-left-slit", 0.35), ("eye-right-slit", 0.35)],
    "expr_sad": [("mouth-depression", 0.8), ("eyebrows-left-inner-up", 1.0), ("eyebrows-right-inner-up", 1.0)],
    "expr_angry": [("eyebrows-left-down", 1.0), ("eyebrows-right-down", 1.0), ("mouth-compression", 0.7),
                   ("nose-compression", 0.4)],
    "expr_surprise": [("eyebrows-left-up", 1.0), ("eyebrows-right-up", 1.0), ("eye-left-opened-up", 0.8),
                      ("eye-right-opened-up", 0.8), ("mouth-open", 0.45)],
    "expr_mouth_open": [("mouth-open", 1.0)],
}
EXPRESSION_CATEGORIES = FACE_CATEGORIES - {"eyes"}

AGE_ORDER = list(AGES)  # baby, child, teen, young_adult, adult, elder

# Contenus du créateur : (catégorie, nom MPFB, sexes, âge minimum, libellé).
#   sexes : "F" femme, "M" homme, "FM" mixte (proposé aux deux).
#   outfit = tenue complète (robe, costume…), top = haut, bottom = bas.
# Âge minimum : un costume ou des talons n'existent pas pour un bébé.
ITEMS = [
    # --- tenues complètes (MPFB)
    ("outfit", "female_casualsuit01", "F", "baby", "Jean & tee-shirt"),
    ("outfit", "female_casualsuit02", "F", "baby", "Short & tee-shirt"),
    ("outfit", "female_elegantsuit01", "F", "teen", "Chemise & jupe"),
    ("outfit", "female_sportsuit01", "F", "baby", "Tenue de sport"),
    ("outfit", "male_casualsuit01", "M", "baby", "Décontracté I"),
    ("outfit", "male_casualsuit02", "M", "baby", "Décontracté II"),
    ("outfit", "male_casualsuit03", "M", "baby", "Décontracté III"),
    ("outfit", "male_casualsuit04", "M", "baby", "Décontracté IV"),
    ("outfit", "male_casualsuit05", "M", "baby", "Décontracté V"),
    ("outfit", "male_casualsuit06", "M", "baby", "Décontracté VI"),
    ("outfit", "male_elegantsuit01", "M", "teen", "Costume"),
    ("outfit", "male_worksuit01", "M", "young_adult", "Tenue de travail"),
    # --- tenues complètes (communauté)
    ("outfit", "toigo_shift_dress", "F", "child", "Robe droite"),
    ("outfit", "toigo_halter_dress_knee_length", "F", "teen", "Robe dos nu"),
    ("outfit", "toigo_keyhole_neck_dress", "F", "teen", "Robe col goutte"),
    ("outfit", "toigo_camisole_dress_with_full_skirt", "F", "child", "Robe à bretelles"),
    ("outfit", "toigo_dress_with_tiered_skirt", "F", "child", "Robe à volants"),
    ("outfit", "toigo_halter_dress_midi", "F", "teen", "Robe midi"),
    ("outfit", "elvs_simple_60s_dress", "F", "child", "Robe années 60"),
    ("outfit", "elvs_simple_fashion_dress_1", "F", "teen", "Robe simple"),
    ("outfit", "elvs_simple_fashion_dress_2", "F", "teen", "Robe fluide"),
    ("outfit", "elvs_halter_dress_long", "F", "teen", "Robe longue"),
    ("outfit", "toigo_female_suit", "F", "young_adult", "Tailleur"),
    ("outfit", "toigo_male_suit_3", "M", "young_adult", "Costume trois pièces"),
    ("outfit", "toigo_male_suit_tie_and_jacket", "M", "teen", "Costume cravate"),
    # --- hauts
    ("top", "toigo_basic_tucked_t-shirt", "FM", "child", "Tee-shirt rentré"),
    ("top", "toigo_fisherman_sweater", "FM", "child", "Pull marin"),
    ("top", "toigo_camisole_top", "F", "teen", "Caraco"),
    ("top", "toigo_keyhole_tank_top", "F", "teen", "Débardeur échancré"),
    ("top", "toigo_turtleneck_halter_top", "F", "young_adult", "Col roulé dos nu"),
    ("top", "elvs_crude_t-shirt_male", "M", "baby", "Tee-shirt"),
    ("top", "joepal_crude_t-shirt_female", "F", "baby", "Tee-shirt"),
    ("top", "namuhekam_male_polo_shirt", "M", "child", "Polo"),
    ("top", "elvs_hooded_sweat_jacket1", "FM", "child", "Sweat à capuche"),
    ("top", "elvs_male_shirt_untucked_bd1", "M", "teen", "Chemise"),
    ("top", "mindfront_cardigan_long_open_front", "F", "teen", "Long cardigan"),
    ("top", "mindfront_knitted_sweater_01", "FM", "baby", "Pull en maille"),
    ("top", "punkduck_lace_up_blouse", "F", "teen", "Blouse lacée"),
    ("top", "punkduck_off-shoulder_long-sleeve_top", "F", "young_adult", "Haut épaules nues"),
    ("top", "punkduck_v_neck_top", "F", "teen", "Haut col V"),
    ("top", "punkduck_retro_top", "F", "child", "Haut rétro"),
    ("top", "elvs_male_tankshirt1", "M", "child", "Débardeur"),
    ("top", "mindfront_tank_top_01", "FM", "child", "Débardeur côtelé"),
    ("top", "elvs_ruffle_sleeve_peasant_blouse_1", "F", "child", "Blouse bohème"),
    # --- bas
    ("bottom", "cortu_cargo_pants", "FM", "child", "Pantalon cargo"),
    ("bottom", "cortu_jeans_shorts", "FM", "baby", "Short en jean"),
    ("bottom", "toigo_harem_pants", "F", "child", "Sarouel"),
    ("bottom", "toigo_wool_pants", "FM", "baby", "Pantalon en laine"),
    ("bottom", "toigo_long_full_skirt", "F", "child", "Jupe longue"),
    ("bottom", "toigo_tiered_skirt", "F", "child", "Jupe à volants"),
    ("bottom", "toigo_tiered_mini_skirt", "F", "teen", "Mini-jupe à volants"),
    ("bottom", "punkduck_female_tight_jeans", "F", "child", "Jean slim"),
    ("bottom", "punkduck_male_classic_jeans", "M", "child", "Jean classique"),
    ("bottom", "elvs_jeans_straight_leg", "FM", "child", "Jean droit"),
    ("bottom", "elvs_male_trouser", "M", "teen", "Pantalon de ville"),
    ("bottom", "mindfront_female_trousers_1", "F", "teen", "Pantalon"),
    ("bottom", "mindfront_male_trousers_1", "M", "child", "Pantalon chino"),
    ("bottom", "elvs_male_trouser_short_1", "M", "baby", "Bermuda"),
    ("bottom", "punkduck_female_short_jeans", "F", "baby", "Short"),
    ("bottom", "elvs_pencil_skirt", "F", "young_adult", "Jupe crayon"),
    ("bottom", "elvs_gored_midi_skirt", "F", "teen", "Jupe midi"),
    ("bottom", "punkduck_jeans_skirt", "F", "child", "Jupe en jean"),
    # --- chaussures
    *[("shoes", f"shoes0{i}", "FM", "baby", f"Chaussures {i}") for i in range(1, 7)],
    ("shoes", "toigo_ankle_boots_female", "F", "teen", "Bottines"),
    ("shoes", "toigo_ankle_boots_male", "M", "teen", "Bottines"),
    ("shoes", "toigo_ballet_flats", "F", "baby", "Ballerines"),
    ("shoes", "toigo_flats", "F", "child", "Chaussures plates"),
    ("shoes", "toigo_mj_cloth_shoes", "FM", "baby", "Babies en toile"),
    ("shoes", "punkduck_comfortable_sneakers", "FM", "baby", "Baskets confort"),
    ("shoes", "culturalibre_sneakers", "FM", "child", "Baskets"),
    ("shoes", "mindfront_shoes_oxford_female", "F", "teen", "Richelieus"),
    ("shoes", "mindfront_shoes_oxford_male", "M", "teen", "Richelieus"),
    ("shoes", "elvs_male_flip_flop_sandals1", "M", "child", "Tongs"),
    ("shoes", "punkduck_winter_boots", "FM", "child", "Bottes d'hiver"),
    ("shoes", "punkduck_female_half-boots", "F", "young_adult", "Demi-bottes"),
    # --- chapeaux
    ("hat", "fedora01", "FM", "teen", "Fedora"),
    ("hat", "fedora_cocked", "FM", "teen", "Fedora incliné"),
    ("hat", "aethelraed_unraed_cloche_hat", "F", "teen", "Chapeau cloche"),
    ("hat", "elvs_slouchy_beanie1", "FM", "child", "Bonnet ample"),
    ("hat", "mindfront_knitted_hat_01", "FM", "baby", "Bonnet tricoté"),
    ("hat", "elvs_male_flat_cap1", "M", "teen", "Casquette plate"),
    ("hat", "mindfront_fishing_hat_01", "FM", "baby", "Bob"),
    # --- coiffures : F = femme, M = homme, FM = mixte
    ("hair", "afro01", "FM", "baby", "Afro"),
    ("hair", "bob01", "F", "baby", "Carré"),
    ("hair", "bob02", "F", "baby", "Carré lisse"),
    ("hair", "braid01", "F", "child", "Tresse"),
    ("hair", "long01", "F", "child", "Longs"),
    ("hair", "ponytail01", "F", "child", "Queue-de-cheval"),
    ("hair", "short01", "FM", "baby", "Courts I"),
    ("hair", "short02", "M", "baby", "Courts II"),
    ("hair", "short03", "M", "baby", "Courts III"),
    ("hair", "short04", "M", "baby", "Courts IV"),
    ("hair", "toigo_blunt_bob", "F", "child", "Carré net"),
    ("hair", "toigo_blunt_bob_with_bangs", "F", "child", "Carré frange"),
    ("hair", "toigo_curled_under_bob", "F", "child", "Carré bouclé"),
    ("hair", "toigo_inverted_bob", "F", "teen", "Carré plongeant"),
    ("hair", "elvs_reverse_french_braid_bun", "F", "child", "Chignon tressé"),
    ("hair", "cortu_short_messy_hair", "FM", "child", "Courts décoiffés"),
    ("hair", "culturalibre_hair_05", "F", "child", "Mi-longs"),
    ("hair", "culturalibre_hair_06", "FM", "child", "Courts dégradés"),
    ("hair", "o4saken_long01", "F", "child", "Longs lisses"),
    ("hair", "faydaen_hair_1", "FM", "teen", "Mèches"),
    ("hair", "elvs_micky_afro", "FM", "baby", "Afro bouclé"),
    ("hair", "elvs_braided_rows", "FM", "child", "Tresses plaquées"),
    ("hair", "elvs_wavy_bob", "F", "child", "Carré ondulé"),
    ("hair", "elvs_inverted_curly_bob", "F", "child", "Carré frisé"),
    ("hair", "elvs_short_side_do", "M", "child", "Raie sur le côté"),
    ("hair", "elvs_braid_bun", "F", "child", "Chignon natté"),
    ("hair", "elvs_maxwell_hair", "M", "baby", "Courts texturés"),
    ("hair", "elvs_hazel_hair", "F", "teen", "Longs ondulés"),
    ("hair", "o4saken_curly01", "FM", "baby", "Boucles"),
    # --- sourcils
    *[("brows", f"eyebrow{i:03d}", "FM", "baby", f"Sourcils {i}") for i in range(1, 13)],
]
# catégorie -> (dossier MPFB, type d'asset MPFB) ; par défaut : vêtements
CATEGORY_SOURCES = {"hair": ("hair", "Hair"), "brows": ("eyebrows", "Eyebrows")}
CATEGORIES = sorted({cat for cat, *_ in ITEMS})
CLOTHING = {"outfit", "top", "bottom", "shoes", "hat"}  # vêtements qui cachent une partie du corps
FIXED = {"eyes": ("eyes", "low-poly", "Eyes"), "lashes": ("eyelashes", "eyelashes01", "Eyelashes")}
LABELS = {name: label for _cat, name, _sex, _age, label in ITEMS}

# ---------------------------------------------------------------- utilitaires MPFB
def patch_long_paths():
    long = LocationService._mpfb_data
    if not os.path.isdir(SHORT_DATA) or long == SHORT_DATA:
        return
    LocationService._mpfb_data = SHORT_DATA
    for name, mod in list(sys.modules.items()):
        if name.startswith(MPFB) and mod is not None:
            for key, value in list(vars(mod).items()):
                if isinstance(value, str) and long in value:
                    setattr(mod, key, value.replace(long, SHORT_DATA))


def user_data(*parts):
    return os.path.join(LocationService.get_user_data(), *parts)


def clear_scene():
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
    for coll in (bpy.data.meshes, bpy.data.armatures, bpy.data.actions, bpy.data.materials, bpy.data.images):
        for block in list(coll):
            if block.users == 0:
                coll.remove(block)


def select_only(*objs, active=None):
    bpy.ops.object.mode_set(mode="OBJECT") if bpy.context.object and bpy.context.object.mode != "OBJECT" else None
    for o in bpy.context.view_layer.objects:
        o.select_set(False)
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = active or objs[0]


def make_human(cfg, overrides=None):
    macro = dict(BASE_MACRO, gender=cfg["gender"], age=cfg["age"])
    macro.update(overrides or {})
    human = HumanService.create_human(macro_detail_dict=macro)
    select_only(human)
    bpy.ops.mpfb.bake_shapekeys()  # fige la forme : le maillage devient la référence
    return human


def asset_file(folder, name, extension):
    """Fichier d'un contenu : données MPFB, sinon contenus de la communauté (COMMUNITY_DATA)."""
    for base in (user_data(), COMMUNITY_DATA):
        path = os.path.join(base, folder, name, name + extension)
        if os.path.exists(path):
            return path
    raise FileNotFoundError(f"{folder}/{name}{extension} introuvable (lancer tools/content/install_makehuman_packs.py)")


def add_asset(human, folder, name, asset_type):
    before = set(bpy.data.objects)
    HumanService.add_mhclo_asset(asset_file(folder, name, ".mhclo"), human,
                                 asset_type=asset_type, subdiv_levels=0)
    new = [o for o in bpy.data.objects if o not in before and o.type == "MESH"]
    return new[0]


def coords(obj):
    arr = np.empty(len(obj.data.vertices) * 3, dtype=np.float32)
    obj.data.vertices.foreach_get("co", arr)
    return arr


def items_for(cfg):
    """[(clé unique, catégorie, dossier, nom, type)] pour un jeu de corps (sexe et âge)."""
    result = []
    age = AGE_ORDER.index(cfg["age_group"])
    for cat, name, sexes, min_age, _label in ITEMS:
        if cfg["sex"] in sexes and age >= AGE_ORDER.index(min_age):
            folder, typ = CATEGORY_SOURCES.get(cat, ("clothes", "Clothes"))
            result.append((f"{cat}:{name}", cat, folder, name, typ))
    for key, (folder, name, typ) in FIXED.items():
        result.append((key, key, folder, name, typ))
    return result


# ---------------------------------------------------------------- formes (morph targets)
def capture_state(cfg, overrides, items, targets=()):
    clear_scene()
    human = make_human(cfg, overrides)
    if targets:
        for target in targets:
            path = os.path.join(LocationService.get_mpfb_data("targets"), target + ".target.gz")
            TargetService.load_target(human, path, weight=1.0, name=os.path.basename(target))
        select_only(human)
        bpy.ops.mpfb.bake_shapekeys()
    state = {"body": coords(human)}
    for key, _cat, folder, name, typ in items:
        state[key] = coords(add_asset(human, folder, name, typ))
    return state


def capture_face_state(cfg, targets, items):
    """Visage déformé par des cibles MPFB ; seuls le corps et les contenus du visage sont refaits."""
    clear_scene()
    human = make_human(cfg)
    for target in targets:
        path = os.path.join(LocationService.get_mpfb_data("targets"), target + ".target.gz")
        TargetService.load_target(human, path, weight=1.0, name=os.path.basename(target))
    select_only(human)
    bpy.ops.mpfb.bake_shapekeys()
    state = {"body": coords(human)}
    for key, cat, folder, name, typ in items:
        if cat in FACE_CATEGORIES:
            state[key] = coords(add_asset(human, folder, name, typ))
    return state


def add_shape_keys(obj, key, states):
    if obj.data.shape_keys is None:
        obj.shape_key_add(name="Basis", from_mix=False)
    for morph, state in states.items():
        if key not in state:
            continue  # ce contenu ne suit pas cette forme (ex. une tenue pour un curseur du visage)
        data = state[key]
        if len(data) != len(obj.data.vertices) * 3:
            print(f"[AfriLife] forme {morph} ignorée pour {obj.name} (topologie différente)")
            continue
        sk = obj.shape_key_add(name=morph, from_mix=False)
        sk.data.foreach_set("co", data)


# ---------------------------------------------------------------- squelette & animation
def add_idle(rig):
    r = math.radians
    pb = rig.pose.bones
    rig.animation_data_create()
    action = bpy.data.actions.new("Idle")
    rig.animation_data.action = action
    for frame in (1, 31, 61, 91, 121):
        ph = 2 * math.pi * (frame - 1) / 120
        s, c = math.sin(ph), math.cos(ph)
        pose = {
            "upperarm_l": (r(-20 + 2 * s), r(30), r(-35 - 1.5 * c)),
            "upperarm_r": (r(-20 - 2 * s), r(-30), r(35 + 1.5 * c)),
            "lowerarm_l": (r(-8), 0, 0), "lowerarm_r": (r(-8), 0, 0),
            "spine_02": (r(1.5 * s), 0, 0), "spine_03": (r(1.0 * s), 0, 0),
            "neck_01": (0, r(2 * c), 0), "head": (r(-1 * s), r(4 * c), r(1.5 * s)),
            "pelvis": (0, 0, r(1.2 * c)),
        }
        for bone, rot in pose.items():
            pb[bone].rotation_mode = "XYZ"
            pb[bone].rotation_euler = rot
            pb[bone].keyframe_insert("rotation_euler", frame=frame)
    scene = bpy.context.scene
    scene.render.fps, scene.frame_start, scene.frame_end = 30, 1, 120
    scene.frame_set(1)


# ---------------------------------------------------------------- géométrie du corps
def delete_vertices(obj, indices):
    if not indices:
        return
    select_only(obj)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="DESELECT")
    bpy.ops.object.mode_set(mode="OBJECT")
    for i in indices:
        obj.data.vertices[i].select = True
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.delete(type="VERT")  # en mode édition : les formes sont conservées
    bpy.ops.object.mode_set(mode="OBJECT")


def mask_vertices(obj, mask):
    """Indices des sommets qu'un modificateur Mask fait disparaître."""
    group = obj.vertex_groups.get(mask.vertex_group)
    if group is None:
        return []
    in_group = {v.index for v in obj.data.vertices
                for g in v.groups if g.group == group.index and g.weight > 0.5}
    if mask.invert_vertex_group:
        return sorted(in_group)
    return [v.index for v in obj.data.vertices if v.index not in in_group]


def export_glb(path, rig, meshes, attributes=False):
    select_only(rig, *meshes, active=rig)
    bpy.ops.export_scene.gltf(
        filepath=path, export_format="GLB", use_selection=True, export_apply=False,
        export_animations=True, export_skins=True, export_morph=True, export_morph_normal=False,
        export_attributes=attributes, export_yup=True, export_image_format="JPEG")


# ---------------------------------------------------------------- construction d'un jeu de corps
def build_set(set_id, cfg):
    items = items_for(cfg)
    print(f"[AfriLife] {set_id} : capture des formes ({len(items)} contenus)")
    states = {m: capture_state(cfg, ov, items) for m, ov in MORPHS.items()}
    if cfg["age_group"] in BODY_SHAPE_AGES:
        for shape, (overrides, targets) in body_shapes(cfg["sex"]).items():
            print(f"[AfriLife] {set_id} : corps — {shape}")
            states[shape] = capture_state(cfg, overrides, items, targets)
    for slider_id, _label, down, up in FACE_SLIDERS:
        print(f"[AfriLife] {set_id} : visage — {slider_id}")
        states[f"{slider_id}_down"] = capture_face_state(cfg, down, items)
        states[f"{slider_id}_up"] = capture_face_state(cfg, up, items)

    clear_scene()
    human = make_human(cfg)
    skin_id = f"{cfg['skin_age']}_african_{'female' if cfg['sex'] == 'F' else 'male'}"
    HumanService.set_character_skin(user_data("skins", skin_id, skin_id + ".mhmat"), human, skin_type="GAMEENGINE")
    rig = HumanService.add_builtin_rig(human, "game_engine", import_weights=True)
    add_idle(rig)
    objs = {key: add_asset(human, folder, name, typ) for key, _c, folder, name, typ in items}
    add_shape_keys(human, "body", states)
    for key, obj in objs.items():
        add_shape_keys(obj, key, states)

    masks = {m.name: m for m in human.modifiers if m.type == "MASK"}
    helpers = next((m for n, m in masks.items() if not n.startswith("Delete.")), None)
    if helpers:
        delete_vertices(human, mask_vertices(human, helpers))
    outfit_masks = {n[len("Delete."):]: mask_vertices(human, m) for n, m in masks.items() if n.startswith("Delete.")}
    for m in list(human.modifiers):
        if m.type == "MASK":
            human.modifiers.remove(m)

    folder = os.path.join(OUT, set_id)
    os.makedirs(folder, exist_ok=True)
    for stale in os.listdir(folder):  # anciens fichiers (tenues avec corps intégré, contenus retirés)
        if stale.endswith(".glb"):
            os.remove(os.path.join(folder, stale))
    # Corps seul, chaque sommet étiqueté par son numéro : le moteur cache les zones couvertes par les
    # vêtements portés (listes identiques pour toutes les morphologies : même maillage de base).
    tag = human.data.attributes.new("_BODYVERT", "FLOAT", "POINT")
    tag.data.foreach_set("value", np.arange(len(human.data.vertices), dtype=np.float32))
    export_glb(os.path.join(folder, "body.glb"), rig, [human], attributes=True)
    hide_folder = os.path.join(OUT, "hide")
    os.makedirs(hide_folder, exist_ok=True)
    for key, obj in objs.items():
        cat, name = key.split(":")[0], key.split(":")[-1]
        export_glb(os.path.join(folder, f"{key.replace(':', '_')}.glb"), rig, [obj])
        if cat in CLOTHING:
            with open(os.path.join(hide_folder, f"{cat}_{name}.json"), "w", encoding="utf-8") as f:
                json.dump({"vertices": sorted(outfit_masks.get(name, []))}, f)
    return items


# ---------------------------------------------------------------- textures & vignettes
def average_color(path, center_only=False):
    img = bpy.data.images.load(path, check_existing=True)
    px = np.empty(len(img.pixels), dtype=np.float32)
    img.pixels.foreach_get(px)
    px = px.reshape(img.size[1], img.size[0], 4)
    if center_only:
        h, w = px.shape[:2]
        px = px[int(h * 0.4):int(h * 0.6), int(w * 0.4):int(w * 0.6)]
    flat = px.reshape(-1, 4)
    flat = flat[flat[:, 3] > 0.5]
    rgb = flat[:, :3].mean(axis=0) if len(flat) else np.array([0.5, 0.5, 0.5])
    bpy.data.images.remove(img)
    return "#" + "".join(f"{int(max(0, min(1, c)) * 255):02X}" for c in rgb)


def iris_color(path):
    """Couleur de l'iris : moyenne des pixels les plus saturés (le blanc de l'œil et la pupille sont exclus).
    Iris gris (peu saturé) : moyenne des tons moyens."""
    img = bpy.data.images.load(path, check_existing=True)
    px = np.empty(len(img.pixels), dtype=np.float32)
    img.pixels.foreach_get(px)
    bpy.data.images.remove(img)
    px = px.reshape(-1, 4)
    rgb = px[px[:, 3] > 0.5][:, :3]
    hi, lo = rgb.max(axis=1), rgb.min(axis=1)
    sat = (hi - lo) / np.maximum(hi, 1e-4)
    keep = (hi > 0.12) & (hi < 0.97)
    rgb, sat = rgb[keep], sat[keep]
    if not len(rgb):
        return "#808080"
    threshold = np.quantile(sat, 0.9)
    chosen = rgb[sat >= threshold]
    if threshold < 0.12:
        mean = rgb.mean(axis=1)
        chosen = rgb[(mean > 0.25) & (mean < 0.75)]
    return "#" + "".join(f"{int(round(float(c) * 255)):02X}" for c in chosen.mean(axis=0))


def export_skins():
    os.makedirs(os.path.join(OUT, "skins"), exist_ok=True)
    skins = []
    for skin_id in sorted(os.listdir(user_data("skins"))):
        if "toon" in skin_id or "special" in skin_id:
            continue
        folder = user_data("skins", skin_id)
        pngs = [f for f in os.listdir(folder) if f.endswith(".png")]
        if not pngs:
            continue
        dst = os.path.join(OUT, "skins", skin_id + ".png")
        shutil.copy(os.path.join(folder, pngs[0]), dst)
        sex = "M" if skin_id.endswith("male") and not skin_id.endswith("female") else "F"
        age = skin_id.split("_")[0]  # young / middleage / old
        skins.append({"id": skin_id, "sex": sex, "age": age, "swatch": average_color(dst)})
    return skins


def export_eye_colors():
    os.makedirs(os.path.join(OUT, "eyes"), exist_ok=True)
    folder = user_data("eyes", "materials")
    colors = []
    for f in sorted(os.listdir(folder)):
        if f.endswith("_eye.png"):
            eye_id = f[:-len("_eye.png")]
            dst = os.path.join(OUT, "eyes", eye_id + ".png")
            shutil.copy(os.path.join(folder, f), dst)
            colors.append({"id": eye_id, "swatch": iris_color(dst)})
    return colors


def export_thumbs(sets_items):
    os.makedirs(os.path.join(OUT, "thumbs"), exist_ok=True)
    done = set()
    for items in sets_items.values():
        for _key, cat, folder, name, _typ in items:
            try:
                src = asset_file(folder, name, ".thumb")
            except FileNotFoundError:
                continue
            if cat in CATEGORIES and name not in done:
                shutil.copy(src, os.path.join(OUT, "thumbs", f"{cat}_{name}.png"))
                done.add(name)


# ---------------------------------------------------------------- catalogue XML
def measure_height_cm(set_id):
    """Hauteur (cm) du corps exporté : sommet des positions de body.glb (en-tête glTF)."""
    import glob, json, struct
    files = sorted(glob.glob(os.path.join(OUT, set_id, "body.glb")))
    if not files:
        return None
    data = open(files[0], "rb").read()
    header = json.loads(data[20:20 + struct.unpack("<I", data[12:16])[0]])
    tops = [a["max"][1] for a in header["accessors"] if a.get("type") == "VEC3" and "max" in a]
    return round(max(tops) * 100.0, 1) if tops else None


def write_catalog(sets_items, skins, eyes):
    root = ET.Element("CasCatalog")
    for set_id, cfg in BODY_SETS.items():
        node = ET.SubElement(root, "BodySet", id=set_id, sex=cfg["sex"], age=cfg["age_group"], folder=f"cas/{set_id}")
        height = measure_height_cm(set_id)
        if height:
            node.set("height_cm", str(height))  # taille de base, bornée par data/tuning/body_heights.xml
    for cat in CATEGORIES:
        node = ET.SubElement(root, "Category", id=cat)
        seen = {}  # nom -> (sexes, tranches d'âge) où le contenu a été généré
        for set_id, items in sets_items.items():
            for _key, c, _f, name, _t in items:
                if c == cat:
                    sexes, ages = seen.setdefault(name, (set(), set()))
                    sexes.add(BODY_SETS[set_id]["sex"])
                    ages.add(BODY_SETS[set_id]["age_group"])
        for name, (sexes, ages) in seen.items():
            ET.SubElement(node, "Item", id=name, label=LABELS.get(name, name.replace("_", " ").title()),
                          sex="".join(sorted(sexes)), ages=" ".join(a for a in AGE_ORDER if a in ages),
                          thumb=f"cas/thumbs/{cat}_{name}.png")
    skins_node = ET.SubElement(root, "Skins")
    for s in skins:
        ET.SubElement(skins_node, "Skin", id=s["id"], sex=s["sex"], age=s["age"], swatch=s["swatch"],
                      texture=f"cas/skins/{s['id']}.png")
    eyes_node = ET.SubElement(root, "EyeColors")
    for e in eyes:
        ET.SubElement(eyes_node, "Eye", id=e["id"], swatch=e["swatch"], texture=f"cas/eyes/{e['id']}.png")
    morphs = ET.SubElement(root, "Sliders")
    ET.SubElement(morphs, "Slider", id="weight", group="body", label="Corpulence", down="weight_down", up="weight_up")
    ET.SubElement(morphs, "Slider", id="muscle", group="body", label="Musculature", down="muscle_down", up="muscle_up")
    ET.SubElement(morphs, "Slider", id="muscle_tone", group="body", label="Musculation", down="muscle_tone_down",
                  up="muscle_tone_up", ages=" ".join(BODY_SHAPE_AGES))
    ET.SubElement(morphs, "Slider", id="height", group="body", label="Taille", scale_min="0.92", scale_max="1.08")
    for slider_id, label, sex, shape in BODY_SLIDERS[1:]:
        attrs = {"id": slider_id, "group": "body", "label": label}
        if sex:
            attrs["sex"] = sex
        attrs.update(down=f"{shape}_down", up=f"{shape}_up", ages=" ".join(BODY_SHAPE_AGES))
        ET.SubElement(morphs, "Slider", **attrs)
    for slider_id, label, _down, _up in FACE_SLIDERS:
        ET.SubElement(morphs, "Slider", id=slider_id, group="face", label=label,
                      down=f"{slider_id}_down", up=f"{slider_id}_up")
    ET.indent(root)
    ET.ElementTree(root).write(CATALOG, encoding="utf-8", xml_declaration=True)


def main(only_sets=None):
    patch_long_paths()
    sets_items = {}
    for set_id, cfg in BODY_SETS.items():
        if only_sets and set_id not in only_sets:
            sets_items[set_id] = items_for(cfg)  # déjà générés : le catalogue reste complet
            continue
        sets_items[set_id] = build_set(set_id, cfg)
    export_thumbs(sets_items)
    write_catalog(sets_items, export_skins(), export_eye_colors())
    # Maillots de bain : découpés dans les corps qu'on vient d'exporter (et remis au catalogue, occasion="swim").
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import_module("build_swimwear").main()
    print("[AfriLife] contenus du CAS générés dans", OUT)


if __name__ == "__main__":
    main()
