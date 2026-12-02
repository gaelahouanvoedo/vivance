"""Ameublement des maisons de Vivance selon leur standing, la fortune et le goût de ceux qui y vivent.

  python tools/houses/ameublement.py          # remeuble data/houses/*.json (sans toucher aux murs ni aux places)
  (appelé aussi par plan_tools.Plan.write : un plan régénéré garde son style)

Chaque meuble posé par un plan (`put`) garde sa place, son orientation et son emprise ; seul le modèle change : le
meuble de base (rôle, gardé dans « role ») est remplacé par celui du style de la maison, avec son coloris (« v »).
Un style = un modèle et un coloris par rôle, pris dans les gammes (tools/blender/gammes.py), de même emprise que le
meuble de base. Les rôles absents d'un style (table de chevet, plante, bassin) gardent le meuble de base.
"""
import glob
import json
import os
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))

# style -> rôle (meuble de base) -> (modèle de la gamme, coloris)
STYLES = {
    # Petits logements loués, budget serré : l'essentiel, simple et propre.
    "economique": {
        "bed_double": ("bed_double_metal", None), "bed_single": ("bed_single_futon", None),
        "wardrobe": ("wardrobe_penderie", "blanc"), "dresser": ("dresser_basique", "blanc"),
        "sofa": ("sofa_scandinave", "chene_lin"), "armchair": ("armchair_scandinave", "chene"),
        "tv_stand": ("tv_basique", None), "coffee_table": ("coffee_pin", "blanc"), "dining_table": ("table_pin", "chene"),
        "chair": ("chair_ecole", "metal_hetre"), "desk": ("pc_etudiant", "blanc"), "office_chair": ("office_chair_basique", "lin_gris"),
        "bookshelf": ("bookshelf_cubes", "blanc"), "floor_lamp": ("floor_lamp_simple", "blanc"),
        "toilet": ("toilet_eco", "blanc"), "bathroom_sink": ("sink_colonne", "blanc_chrome"), "shower": ("shower_rideau", "rideau_blanc"),
        "bathtub": ("bath_encastree", "blanc_chrome"), "fridge": ("fridge_top", "blanc"), "stove": ("stove_compacte", "blanc"),
        "kitchen_counter": ("counter_basique", "blanc"), "kitchen_sink": ("sink_kitchen_basique", "blanc"),
    },
    # Clair et chaleureux : chêne, lin, lignes simples (familles, jeunes couples).
    "scandinave": {
        "bed_double": ("bed_double_scandinave", None), "bed_single": ("bed_single_scandinave", None),
        "wardrobe": ("wardrobe_miroir", "chene"), "dresser": ("dresser_scandinave", "chene"),
        "sofa": ("sofa_scandinave", "chene_lin"), "armchair": ("armchair_scandinave", "lin_moutarde"),
        "tv_stand": ("tv_scandinave", None), "coffee_table": ("coffee_scandinave", "chene"), "dining_table": ("table_scandinave", "chene"),
        "chair": ("chair_scandinave", "chene"), "desk": ("pc_scandinave", "chene"), "office_chair": ("office_chair_bois", "chene"),
        "bookshelf": ("bookshelf_scandinave", "chene"), "floor_lamp": ("floor_lamp_trepied", "chene"),
        "toilet": ("toilet_compact", "blanc_chene"), "bathroom_sink": ("sink_bois", "chene_chrome"), "shower": ("shower_basique", "blanc_chrome"),
        "bathtub": ("bath_encastree", "blanc_chene"), "fridge": ("fridge_inox", "blanc"), "stove": ("stove_classique", "blanc"),
        "kitchen_counter": ("counter_scandinave", "blanc_chene"), "kitchen_sink": ("sink_kitchen_scandinave", "blanc_chene"),
    },
    # Tropical et décontracté : rotin, cannage, lin, bois clair (villas colorées, gens qui reçoivent).
    "boheme": {
        "bed_double": ("bed_double_rotin", None), "bed_single": ("bed_single_cabane", None),
        "wardrobe": ("wardrobe_miroir", "chene"), "dresser": ("dresser_rotin", "chene"),
        "sofa": ("sofa_lin", "lin_sable"), "armchair": ("armchair_rotin", "osier_naturel"),
        "tv_stand": ("tv_rotin", None), "coffee_table": ("coffee_rotin", "osier_naturel"), "dining_table": ("table_ferme", "chene"),
        "chair": ("chair_cannage", "chene_cannage"), "desk": ("pc_secretaire", "merisier"), "office_chair": ("office_chair_bois", "chene"),
        "bookshelf": ("bookshelf_echelle", "chene"), "floor_lamp": ("floor_lamp_rotin", "osier_naturel"),
        "toilet": ("toilet_bois", "blanc_chene"), "bathroom_sink": ("sink_rotin", "chene_chrome"), "shower": ("shower_zellige", "zellige_vert"),
        "bathtub": ("bath_carrelee", "zellige_vert"), "fridge": ("fridge_retro", "menthe"), "stove": ("stove_retro", "menthe"),
        "kitchen_counter": ("counter_cannee", "chene"), "kitchen_sink": ("sink_kitchen_cannee", "chene"),
    },
    # Maison de famille à la campagne : bois patiné, crème et sauge, timbre d'office.
    "campagne": {
        "bed_double": ("bed_double_coffre", None), "bed_single": ("bed_single_cabane", None),
        "wardrobe": ("wardrobe_ancienne", "blanc_laiton"), "dresser": ("dresser_chiffonnier", "sauge"),
        "sofa": ("sofa_lin", "lin_ecru"), "armchair": ("armchair_oreilles", "lin_gris"),
        "tv_stand": ("tv_vintage", None), "coffee_table": ("coffee_malle", "chene_noir_pied"), "dining_table": ("table_ferme", "chene"),
        "chair": ("chair_paille", "chene_paille"), "desk": ("pc_secretaire", "blanc"), "office_chair": ("office_chair_banquier", "chene"),
        "bookshelf": ("bookshelf_vitree", "blanc_laiton"), "floor_lamp": ("floor_lamp_trepied", "lin_sauge_laiton"),
        "toilet": ("toilet_retro", "chene_laiton"), "bathroom_sink": ("sink_retro", "blanc_laiton"), "shower": ("shower_laiton", "laiton_brosse"),
        "bathtub": ("bath_pattes", "pieds_laiton"), "fridge": ("fridge_retro", "creme"), "stove": ("stove_double", "creme"),
        "kitchen_counter": ("counter_campagne", "sauge_chene"), "kitchen_sink": ("sink_kitchen_campagne", "sauge_chene"),
    },
    # Noir, acier, béton : les gens de la nuit (club, musique).
    "industriel": {
        "bed_double": ("bed_double_metal", None), "bed_single": ("bed_single_metal", None),
        "wardrobe": ("wardrobe_vitree", "noir_chene"), "dresser": ("dresser_industrielle", "noir_mat"),
        "sofa": ("sofa_cuir", "cuir_cognac"), "armchair": ("armchair_cantilever", "chrome_noir"),
        "tv_stand": ("tv_industriel", None), "coffee_table": ("coffee_industrielle", "noir_noyer"), "dining_table": ("table_industrielle", "noir_noyer"),
        "chair": ("chair_atelier", "noir_mat"), "desk": ("pc_double", "noir_noyer"), "office_chair": ("office_chair_maille", "noir_mat"),
        "bookshelf": ("bookshelf_industrielle", "noir_noyer"), "floor_lamp": ("floor_lamp_projecteur", "noir_mat"),
        "toilet": ("toilet_noir", "noir_mat"), "bathroom_sink": ("sink_beton", "beton"), "shower": ("shower_verriere", "noir_mat"),
        "bathtub": ("bath_noire", "noir_mat"), "fridge": ("fridge_noir", "noir_mat_inox"), "stove": ("stove_inox", "noir_mat_inox"),
        "kitchen_counter": ("counter_beton", "beton_noir"), "kitchen_sink": ("sink_kitchen_beton", "beton_noir"),
    },
    # Contemporain soigné : laque, verre, bouclette, sans poignées (jeunes entrepreneurs).
    "moderne": {
        "bed_double": ("bed_double_bouclette", None), "bed_single": ("bed_single_plateforme", None),
        "wardrobe": ("wardrobe_laque", "blanc"), "dresser": ("dresser_scandinave", "blanc_chene"),
        "sofa": ("sofa_modulable", "bouclette_ecru"), "armchair": ("armchair_cocon", "bouclette_ecru"),
        "tv_stand": ("tv_flottant", None), "coffee_table": ("coffee_laque", "blanc_laque"), "dining_table": ("table_verre", "verre_chrome"),
        "chair": ("chair_coque", "coque_blanche"), "desk": ("pc_tout_en_un", "blanc"), "office_chair": ("office_chair_ergonomique", "blanc"),
        "bookshelf": ("bookshelf_arche", "blanc"), "floor_lamp": ("floor_lamp_arc", "marbre_chrome_dome"),
        "toilet": ("toilet_suspendu", "blanc_chrome"), "bathroom_sink": ("sink_suspendu", "blanc_brillant"), "shower": ("shower_italienne", "gris_carreau"),
        "bathtub": ("bath_moderne", "blanc_chrome"), "fridge": ("fridge_noir", "blanc"), "stove": ("stove_design", "blanc"),
        "kitchen_counter": ("counter_laque", "blanc_quartz"), "kitchen_sink": ("sink_kitchen_laque", "blanc_quartz"),
    },
    # Le jeune patron de la tech : moderne, écrans, poste de jeu.
    "tech": {
        "bed_double": ("bed_double_plateforme", None), "bed_single": ("bed_single_plateforme", None),
        "wardrobe": ("wardrobe_laque", "noir_mat"), "dresser": ("dresser_industrielle", "noir_mat"),
        "sofa": ("sofa_cuir", "cuir_noir"), "armchair": ("armchair_lounge", "noyer_noir"),
        "tv_stand": ("tv_cinema", None), "coffee_table": ("coffee_laque", "laque_noire"), "dining_table": ("table_marbre", "pierre_grise"),
        "chair": ("chair_cuir", "chrome_noir"), "desk": ("pc_gamer", "rgb_cyan"), "office_chair": ("office_chair_jeu", "rgb_cyan"),
        "bookshelf": ("bookshelf_arche", "bleu_nuit"), "floor_lamp": ("floor_lamp_globe", "fumee_noir"),
        "toilet": ("toilet_lavant", "noir_mat"), "bathroom_sink": ("sink_noir", "noir_chrome"), "shower": ("shower_pluie", "marbre_noir_or"),
        "bathtub": ("bath_noire", "noir_chrome"), "fridge": ("fridge_americain", "noir_mat"), "stove": ("stove_pro", "noir_mat_inox"),
        "kitchen_counter": ("counter_laque", "noir_quartz"), "kitchen_sink": ("sink_kitchen_laque", "noir_quartz"),
    },
    # Bourgeoisie classique : merisier, velours, chesterfield, laiton (banquiers, notables).
    "classique": {
        "bed_double": ("bed_double_capitonne", None), "bed_single": ("bed_single_capitonne", None),
        "wardrobe": ("wardrobe_ancienne", "merisier"), "dresser": ("dresser_chiffonnier", "merisier"),
        "sofa": ("sofa_chesterfield", "cuir_cognac"), "armchair": ("armchair_bergere", "noyer_velours"),
        "tv_stand": ("tv_cannele", None), "coffee_table": ("coffee_malle", "noyer_laiton"), "dining_table": ("table_ferme", "merisier"),
        "chair": ("chair_velours", "velours_vert"), "desk": ("pc_direction", "noyer_cuir_vert"), "office_chair": ("office_chair_banquier", "noyer_fume"),
        "bookshelf": ("bookshelf_vitree", "merisier"), "floor_lamp": ("floor_lamp_luxe", "lin_sable_noir"),
        "toilet": ("toilet_retro", "chrome_noyer"), "bathroom_sink": ("sink_marbre", "marbre_laiton"), "shower": ("shower_laiton", "laiton_brosse"),
        "bathtub": ("bath_pattes", "pieds_laiton"), "fridge": ("fridge_encastre", "noyer_anthracite"), "stove": ("stove_piano", "vert_laiton"),
        "kitchen_counter": ("counter_shaker", "vert_anglais"), "kitchen_sink": ("sink_kitchen_shaker", "vert_anglais"),
    },
    # Grand luxe contemporain : marbre, travertin, cuir, laiton, tout le confort (les plus grandes fortunes).
    "luxe": {
        "bed_double": ("bed_double_cuir", None), "bed_single": ("bed_single_bouclette", None),
        "wardrobe": ("wardrobe_vitree", "laiton"), "dresser": ("dresser_chiffonnier", "blanc"),
        "sofa": ("sofa_courbe", "bouclette_ecru"), "armchair": ("armchair_lounge", "chene_cognac"),
        "tv_stand": ("tv_marbre", None), "coffee_table": ("coffee_travertin", "pierre_beige"), "dining_table": ("table_marbre", "pierre_blanche"),
        "chair": ("chair_velours", "velours_rose"), "desk": ("pc_creatif", "blanc"), "office_chair": ("office_chair_luxe", "cuir_cognac"),
        "bookshelf": ("bookshelf_vitree", "blanc_laiton"), "floor_lamp": ("floor_lamp_arc", "marbre_laiton_dome"),
        "toilet": ("toilet_luxe", "marbre_laiton"), "bathroom_sink": ("sink_luxe", "noyer_laiton"), "shower": ("shower_pluie", "marbre_laiton"),
        "bathtub": ("bath_marbre", "marbre_laiton"), "fridge": ("fridge_french", "inox"), "stove": ("stove_piano", "creme_laiton"),
        "kitchen_counter": ("counter_luxe", "noyer_marbre"), "kitchen_sink": ("sink_kitchen_luxe", "noyer_marbre"),
    },
    # Le manoir du maire : le classique au plus haut (baldaquin, dressing, fourneau, bibliothèque à l'anglaise).
    "prestige": {
        "bed_double": ("bed_double_baldaquin", None), "bed_single": ("bed_single_baldaquin", None),
        "wardrobe": ("wardrobe_ancienne", "merisier"), "dresser": ("dresser_chiffonnier", "merisier"),
        "sofa": ("sofa_chesterfield", "velours_vert"), "armchair": ("armchair_club", "cuir_cognac"),
        "tv_stand": ("tv_cannele", None), "coffee_table": ("coffee_travertin", "pierre_blanche"), "dining_table": ("table_marbre", "pierre_verte"),
        "chair": ("chair_velours", "velours_vert"), "desk": ("pc_direction", "noyer_cuir_vert"), "office_chair": ("office_chair_direction", "cuir_cognac"),
        "bookshelf": ("bookshelf_vitree", "noyer_fume"), "floor_lamp": ("floor_lamp_luxe", "lin_sauge_laiton"),
        "toilet": ("toilet_luxe", "marbre_laiton"), "bathroom_sink": ("sink_marbre", "marbre_laiton"), "shower": ("shower_hammam", "marbre_laiton"),
        "bathtub": ("bath_cuivre", "cuivre_blanc"), "fridge": ("fridge_encastre", "noyer_anthracite"), "stove": ("stove_fonte", "vert_foret"),
        "kitchen_counter": ("counter_shaker", "vert_anglais"), "kitchen_sink": ("sink_kitchen_shaker", "vert_anglais"),
    },
}

# plan (data/houses/<nom>.json) -> style, d'après le prix, la famille qui y vit et l'architecture
HOUSES = {
    "villa_brique": "prestige",        # Manoir des Lilas (25 000 ₳/mois) : le maire, Édouard Beaumanoir
    "villa_frangipanier": "luxe",      # 6 000 ₳ : Patrick et Sophie Garnier (Cab, Dlivr)
    "villa_piscine": "luxe",           # Villa Azur, 5 500 ₳, contemporaine avec piscine
    "villa_orchidee": "tech",          # 5 600 ₳ : Nathan Roussel (Blink, Jobly)
    "villa_jasmin": "classique",       # 4 600 ₳ : les Valmont, banquiers (Monéo, Bourse)
    "villa_bordeaux": "classique",     # Villa Glycine, 5 000 ₳ : les Dorval, famille de trois générations
    "villa_hibiscus": "moderne",       # 4 200 ₳, toit-terrasse : Chloé et Yanis Fabre (Palabre, Crushy)
    "villa_mimosa": "campagne",        # 4 000 ₳, tuiles et véranda : les Girard
    "villa_bougainvillier": "boheme",  # 3 800 ₳ : Isabelle et Thomas Leclerc (artisan)
    "villa_rose": "boheme",            # Villa Pivoine, 3 200 ₳, rose à arcades : les Marinier, restaurateurs
    "villa_jaune": "scandinave",       # Villa Citron, 3 800 ₳ : les Bonvivant, cinq à la maison
    "villa_moderne": "industriel",     # Villa des Saules, 2 500 ₳ : Max Lenoir (boîte de nuit) et Inès, DJ
    "villa_blanche": "scandinave",     # Villa Lavande, 3 000 ₳
    "maison_portail": "scandinave",    # Villa du Verger, 2 300 ₳
    "villa_corail": "boheme",          # 2 100 ₳, plain-pied rouge à pergola
    "maison_bordeaux": "campagne",     # Villa Menthe, 2 000 ₳
    "duplex_gauche": "economique",     # Duplex Crème, 1 500 ₳
    "duplex_droite": "economique",
    "bel_air": "economique",           # appartements loués 1 200 ₳
    "tamarins": "economique",          # 750 ₳
    "immeuble": "economique",          # Résidence du Belvédère, 900 ₳
    "cour_mosaique": "economique",     # mini-studios (hors carte)
}


# Emplacement d'une autre taille que le meuble de base (petite table basse d'une case…) : modèle de rechange, simple ou
# de luxe selon le style.
RICH = {"classique", "luxe", "prestige", "tech"}
ALTERNATES = {
    ("coffee_table", 1, 1): (("coffee_gigogne", "noir_chene"), ("coffee_marbre", "pierre_blanche")),
    ("dining_table", 1, 1): (("table_cuisine", "blanc_chrome"), ("table_bistrot", "marbre_fonte")),
    ("dining_table", 2, 2): (("table_ronde", "blanc"), ("table_ronde", "pierre_blanche")),
    ("dining_table", 3, 1): (("table_banquet", "chene"), ("table_banquet", "noyer_fume")),
    ("sofa", 2, 1): (("sofa_compact", "lin_gris"), ("sofa_velours", "velours_vert")),
    ("wardrobe", 1, 1): (("wardrobe_basique", "blanc"), ("wardrobe_rotin", "chene")),
    ("wardrobe", 3, 1): (("wardrobe_luxe", "chene"), ("wardrobe_luxe", "noyer_laiton")),
    ("dresser", 2, 1): (("dresser_large", "blanc"), ("dresser_galbee", "merisier")),
    ("bookshelf", 2, 1): (("bookshelf_basse", "chene"), ("bookshelf_anglaise", "noyer_laiton")),
}


def _catalog():
    sys.path.insert(0, os.path.join(ROOT, "tools", "blender"))
    import gammes
    return gammes.catalog()


_CAT = None


def apply(name, plan):
    """Remeuble un plan (dict au format de data/houses) selon le style de la maison `name` ; renvoie le nombre de
    meubles changés. Sans style connu : rien ne change."""
    global _CAT
    style = STYLES.get(HOUSES.get(name, ""))
    if not style:
        return 0
    if _CAT is None:
        _CAT = _catalog()
    changed = 0
    for f in plan.get("furniture", []):
        role = f.get("role", f["id"])
        pick = style.get(role)
        if not pick:
            continue
        item, variant = pick
        size = (f.get("w", 1), f.get("d", 1))
        if (_CAT[item]["w"], _CAT[item]["d"]) != size and (role, *size) in ALTERNATES:
            item, variant = ALTERNATES[(role, *size)][1 if HOUSES[name] in RICH else 0]
        entry = _CAT.get(item)
        if entry is None:
            raise SystemExit(f"{name} : {item} n'existe pas dans les gammes")
        if (entry["w"], entry["d"]) != (f.get("w", 1), f.get("d", 1)):
            raise SystemExit(f"{name} : {item} ({entry['w']}×{entry['d']}) ne tient pas à la place de {role} "
                             f"({f.get('w', 1)}×{f.get('d', 1)})")
        variants = [v[0] for v in entry["variants"]]
        if variant is None:
            variant = variants[0]
        if variant not in variants:
            raise SystemExit(f"{name} : coloris {variant} inconnu pour {item} ({', '.join(variants)})")
        f["role"] = role
        f["id"] = item
        f["v"] = variant
        changed += 1
    return changed


def main():
    for path in sorted(glob.glob(os.path.join(ROOT, "data", "houses", "*.json"))):
        name = os.path.splitext(os.path.basename(path))[0]
        plan = json.load(open(path, encoding="utf-8"))
        n = apply(name, plan)
        if n:
            with open(path, "w", encoding="utf-8") as out:
                json.dump(plan, out, ensure_ascii=False, indent=1)
        print(f"{name:22s} {HOUSES.get(name, '-'):11s} {n} meubles")


if __name__ == "__main__":
    main()
