"""Ajoute au créateur des vêtements et coiffures de la communauté MakeHuman, sans tout régénérer.

À exécuter dans Blender :
  blender -b --factory-startup --python tools/blender/build_community_clothes.py -- <dossier du journal> [id ...]
Contenus installés par tools/content/install_makehuman_packs.py dans %USERPROFILE%/dev/mhassets (clothes/, hair/ ;
variantes de matière : clothes/<vêtement>/<variante>/).

build_cas_assets.py refait tout le créateur (corps compris) et effacerait ce qui a été greffé depuis (formes du corps,
expressions, yeux refaits, accessoires). Ici, chaque contenu est ajusté directement sur nos corps exportés, avec la
règle de MakeHuman (build_jewelry.fit : trois sommets du corps de base + décalage ; os et formes par la même règle) :
il suit la morphologie, les expressions et les animations comme les autres.
Sorties : assets/cas/<set>/<catégorie>_<id>.glb, peau cachée assets/cas/hide/<catégorie>_<id>.json (vêtements),
vignettes assets/cas/thumbs/<catégorie>_<id>.png, entrées du catalogue data/tuning/cas_catalog.xml.
Après les coiffures : python tools/cas/add_hair_volume.py (couches de volume) ; styles dans data/tuning/hair_styles.xml.
"""
import json
import os
import shutil
import sys
import xml.etree.ElementTree as ET

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_jewelry as fitting  # noqa: E402

PROJECT = fitting.PROJECT
OUT = fitting.OUT
CATALOG = fitting.CATALOG
MHASSETS = os.path.join(os.environ["USERPROFILE"], "dev", "mhassets")
AGES = fitting.AGES
CLOTHING = {"outfit", "top", "bottom", "shoes", "hat"}
SWIM = {"mindfront_f_one-piece_swimsuit_01", "punkduck_one_piece_bikini01", "elvs_vintage_swimwear1_50s_strapless", "mindfront_bikini_01", "elvs_all_tied_up_bikini", "punkduck_bikini02_bra", "punkduck_bikini02_slip", "punkduck_bandeau_bikini_bra", "punkduck_bandeau_bikini_slip", "punkduck_brazilian_bikini_bra", "punkduck_brazilian_bikini_slip", "punkduck_frill_bikini_top", "punkduck_frill_bikini_bottom", "elvs_bandeau_swimwear_top_1", "elvs_swimwear_micro_shorts",
        "mindfront_male_swimming_trunks_01", "mindfront_male_swimming_trunks_02", "mindfront_male_swimming_trunks_03",
        "elvs_male_swim_shorts1"}

# (catégorie, id, sexes, âge minimum, libellé, vêtement de base d'une variante de matière ou None)
ITEMS = [
    # --- robes (dress01, dress02, dress03)
    ("outfit", "toigo_bodice_dress_with_lace_ruffle_skirt", "F", "teen", "Robe à jupon de dentelle", None),
    ("outfit", "toigo_halter_dress_with_fluted_skirt", "F", "teen", "Robe dos nu évasée", None),
    ("outfit", "toigo_strapless_ruffle_top_dress", "F", "teen", "Robe bustier à volants", None),
    ("outfit", "toigo_cut_out_dress", "F", "young_adult", "Robe ajourée", None),
    ("outfit", "aethelraed_flapper_dress", "F", "teen", "Robe charleston", None),
    ("outfit", "mindfront_kimono", "F", "teen", "Kimono", None),
    ("outfit", "elvs_fringe_off_shoulder_dress", "F", "teen", "Robe à franges épaules nues", None),
    ("outfit", "elvs_fringe_hippy_dress", "F", "teen", "Robe bohème à franges", None),
    ("outfit", "elvs_fringe_leather_dress", "F", "young_adult", "Robe en cuir à franges", None),
    ("outfit", "elvs_halter_dress_knee_length", "F", "teen", "Robe dos nu genou", None),
    ("outfit", "elvs_halter_dress_tiered", "F", "teen", "Robe dos nu à étages", None),
    ("outfit", "elvs_halter_dress_mini", "F", "young_adult", "Robe dos nu courte", None),
    ("outfit", "elvs_double_handkerchief_halter_dress", "F", "teen", "Robe mouchoir", None),
    ("outfit", "elvs_frilled_party_dress", "F", "child", "Robe de fête à volants", None),
    ("outfit", "elvs_crochet_baby_doll", "F", "teen", "Robe babydoll au crochet", None),
    ("outfit", "elvs_fashion_stylized_qipoa", "F", "teen", "Robe à col mao", None),
    ("outfit", "elvs_sarong_cover_up", "F", "teen", "Paréo", None),
    *[("outfit", f"elvs_goddess_dress{i}", "F", "young_adult", f"Robe drapée {i}", None) for i in range(1, 9)],
    *[("outfit", f"mindfront_f_dress_{i:02d}", "F", "teen", f"Robe {i}", None) for i in range(1, 12)],
    ("outfit", "punkduck_middle_length_qipao", "F", "teen", "Robe à col mao mi-longue", None),
    ("outfit", "punkduck_evening_gown", "F", "young_adult", "Robe du soir", None),
    ("outfit", "punkduck_black_cocktail_dress", "F", "young_adult", "Robe de cocktail noire", None),
    ("outfit", "punkduck_tube_dress", "F", "teen", "Robe tube", None),
    ("outfit", "punkduck_figure_skating_dress", "F", "child", "Robe de patinage", None),
    ("outfit", "mindfront_ballet_dress_the_swan", "F", "child", "Tutu de danse", None),
    ("outfit", "punkduck_medieval_dress", "F", "teen", "Robe médiévale", None),
    ("outfit", "punkduck_winter_coat", "F", "teen", "Manteau d'hiver", None),
    # --- pantalons (pants02)
    ("bottom", "mindfront_male_trousers_2", "M", "child", "Pantalon droit", None),
    ("bottom", "elvs_jeans_bootcut", "FM", "teen", "Jean bootcut", None),
    ("bottom", "elvs_male_trouser_with_chain", "M", "teen", "Pantalon à chaîne", None),
    ("bottom", "elvs_disco_pants_single_ruffles", "F", "teen", "Pantalon disco à volant", None),
    ("bottom", "elvs_disco_pants_double_ruffles", "F", "teen", "Pantalon disco à deux volants", None),
    ("bottom", "elvs_disco_pants_skinny", "F", "teen", "Pantalon disco slim", None),
    ("bottom", "elvs_gored_elephant_pants", "F", "teen", "Pantalon pattes d'éléphant", None),
    # --- shorts et maillots (pants03 ; maillots : SWIM, hors garde-robe, data/tuning/outfits.xml occasion swim)
    ("bottom", "elvs_male_trouser_short_2", "M", "child", "Short de ville", None),
    ("bottom", "elvs_retro_girly_shorts1", "F", "child", "Short rétro à nœud", None),
    ("bottom", "mindfront_male_swimming_trunks_01", "M", "child", "Short de bain uni", None),
    ("bottom", "mindfront_male_swimming_trunks_02", "M", "child", "Short de bain à bandes", None),
    ("bottom", "mindfront_male_swimming_trunks_03", "M", "child", "Short de bain imprimé", None),
    ("bottom", "elvs_male_swim_shorts1", "M", "teen", "Short de surf", None),
    # --- hauts (shirts02, shirts03 ; punkduck_deathnote_t-shirt : marque d'un manga, écarté)
    ("top", "mindfront_knitted_sweater_02", "FM", "child", "Pull torsadé", None),
    ("top", "janexx_old_female_sweater", "F", "adult", "Pull ample", None),
    ("top", "elvs_male_boho_top1", "M", "teen", "Chemise bohème", None),
    ("top", "elvs_male_shirt_tie_tucked1", "M", "teen", "Chemise et cravate", None),
    ("top", "mindfront_lusekofta", "F", "child", "Gilet jacquard", None),
    ("top", "punkduck_tube_top", "F", "young_adult", "Bandeau", None),
    ("top", "punkduck_spaghetti_strap_tank_top", "F", "teen", "Caraco fines bretelles", None),
    ("top", "punkduck_sleeveless_crop_top", "F", "teen", "Haut court sans manches", None),
    ("top", "punkduck_high_neck_crop_top", "F", "teen", "Haut court col montant", None),
    ("top", "punkduck_sleeveless_shirt", "F", "teen", "Chemisier sans manches", None),
    ("top", "elvs_disco_top2", "F", "young_adult", "Haut disco", None),
    ("top", "elvs_disco_top_1_butterfly", "F", "young_adult", "Haut disco papillon", None),
    ("top", "elvs_ladies_tank1", "F", "child", "Débardeur", None),
    ("top", "elvs_lara_tank1", "F", "teen", "Débardeur de sport", None),
    ("top", "elvs_male_muscle_shirt1", "M", "teen", "Débardeur échancré", None),
    ("top", "elvs_male_athletic_tank1", "M", "child", "Maillot de sport", None),
    ("top", "elvs_male_logo_tshirt1", "M", "child", "Tee-shirt à motif", None),
    ("top", "drednicolson_asymmetric_tunic_and_sash", "F", "teen", "Tunique asymétrique", None),
    ("top", "drednicolson_short-tail_camo_tee", "F", "teen", "Tee-shirt camouflage", None),
    # --- jupes (skirts01, skirts02 ; écartées : jupe d'un personnage de jeu vidéo, jupe « amérindienne »)
    ("bottom", "toigo_skirt_with_lace_ruffle", "F", "child", "Jupe à volant de dentelle", None),
    ("bottom", "punkduck_retro_polka_dot_skirt", "F", "child", "Jupe rétro à pois", None),
    ("bottom", "elvs_disco_mini_skirt", "F", "young_adult", "Mini-jupe disco", None),
    ("bottom", "elvs_asymmetrical_skirt", "F", "teen", "Jupe asymétrique", None),
    ("bottom", "mtknife_low_mini_skirt", "F", "young_adult", "Mini-jupe taille basse", None),
    ("bottom", "punkduck_black_mini_skirt", "F", "teen", "Mini-jupe noire", None),
    ("bottom", "mtknife_pleated_mini_skirt", "F", "teen", "Mini-jupe plissée", None),
    ("bottom", "elvs_pleated_plaid_mini_skirt", "F", "child", "Jupe plissée écossaise", None),
    # --- chaussures (shoes02 ; écartés : chaussons de lutin)
    ("shoes", "punkduck_running_shoes_01", "FM", "child", "Chaussures de course", None),
    ("shoes", "elvs_zombie_killer_sneakers", "FM", "teen", "Baskets montantes", None),
    ("shoes", "punkduck_kill_bill_shoes", "FM", "teen", "Baskets jaunes", None),
    ("shoes", "punkduck_tennis_shoes", "FM", "child", "Chaussures de tennis", None),
    ("shoes", "punkduck_cycling_shoes", "FM", "teen", "Chaussures de vélo", None),
    ("shoes", "mindfront_shoes_monk_strap_male", "M", "teen", "Chaussures à boucle", None),
    ("shoes", "mindfront_shoes_monk_strap_female", "F", "teen", "Chaussures à boucle", None),
    ("shoes", "elvs_flatshoe_bow1", "F", "child", "Ballerines à nœud", None),
    ("shoes", "elvs_flatshoe_gemmed1", "F", "teen", "Ballerines à strass", None),
    ("shoes", "elvs_flatshoe_pointy1", "F", "teen", "Ballerines pointues", None),
    ("shoes", "elvs_flatshoe_buckle_1", "F", "child", "Ballerines à boucle", None),
    ("shoes", "elvs_flatshoe_plain1", "F", "child", "Ballerines unies", None),
    ("shoes", "elvs_caesar_sandals1", "F", "teen", "Sandales à lanières", None),
    # --- maillots de bain femme (underwear02, underwear03 ; lingerie écartée : règle du catalogue)
    ("outfit", "mindfront_f_one-piece_swimsuit_01", "F", "child", "Maillot une pièce uni", None),
    ("outfit", "punkduck_one_piece_bikini01", "F", "teen", "Maillot une pièce échancré", None),
    ("outfit", "elvs_vintage_swimwear1_50s_strapless", "F", "teen", "Maillot rétro bustier", None),
    ("outfit", "mindfront_bikini_01", "F", "teen", "Bikini", None),
    ("outfit", "elvs_all_tied_up_bikini", "F", "young_adult", "Bikini noué", None),
    ("top", "punkduck_bikini02_bra", "F", "teen", "Haut de bikini", None),
    ("bottom", "punkduck_bikini02_slip", "F", "teen", "Bas de bikini", None),
    ("top", "punkduck_bandeau_bikini_bra", "F", "teen", "Haut de bikini bandeau", None),
    ("bottom", "punkduck_bandeau_bikini_slip", "F", "teen", "Bas de bikini bandeau", None),
    ("top", "punkduck_brazilian_bikini_bra", "F", "young_adult", "Haut de bikini brésilien", None),
    ("bottom", "punkduck_brazilian_bikini_slip", "F", "young_adult", "Bas de bikini brésilien", None),
    ("top", "punkduck_frill_bikini_top", "F", "child", "Haut de bikini à volants", None),
    ("bottom", "punkduck_frill_bikini_bottom", "F", "child", "Bas de bikini à volants", None),
    ("top", "elvs_bandeau_swimwear_top_1", "F", "teen", "Haut de maillot froncé", None),
    ("bottom", "elvs_swimwear_micro_shorts", "F", "teen", "Shorty de bain", None),
    # --- sport et été (underwear02, underwear03)
    ("top", "punkduck_sport_bra", "F", "teen", "Brassière de sport", None),
    ("bottom", "punkduck_sport_briefs", "F", "teen", "Shorty de sport", None),
    ("bottom", "elvs_crude_bootyshorts", "F", "teen", "Mini-short", None),
    ("outfit", "punkduck_halterneck_romper", "F", "teen", "Combishort dos nu", None),
    # --- costumes (suits01)
    ("outfit", "toigo_female_double-breasted_suit", "F", "young_adult", "Tailleur croisé", None),
    ("outfit", "toigo_female_suit_2", "F", "young_adult", "Tailleur pantalon", None),
    ("outfit", "toigo_male_double-breasted_suit", "M", "young_adult", "Costume croisé", None),
    ("outfit", "toigo_suit_with_dinner_jacket", "M", "young_adult", "Smoking", None),
    # --- costumes et variantes de matière (suits01, suits03, suits04, clothes_materials01)
    ("outfit", "toigo_suit_with_jacket_and_bowtie", "M", "teen", "Costume nœud papillon", None),
    ("outfit", "toigo_suit_with_jacket_and_bowtie_blue_and_gold", "M", "teen", "Costume nœud papillon bleu et or",
     "toigo_suit_with_jacket_and_bowtie"),
    ("outfit", "toigo_suit_with_jacket_and_bowtie_blue_and_red", "M", "teen", "Costume nœud papillon bleu et rouge",
     "toigo_suit_with_jacket_and_bowtie"),
    ("outfit", "toigo_suit_with_jacket_and_bowtie_brown", "M", "teen", "Costume nœud papillon brun",
     "toigo_suit_with_jacket_and_bowtie"),
    ("outfit", "mindfront_m_suit_01", "M", "teen", "Costume moderne", None),
    ("outfit", "toigo_m_suit_01_gold_tie", "M", "teen", "Costume cravate dorée", "mindfront_m_suit_01"),
    ("outfit", "toigo_m_suit_01_purple_tie", "M", "teen", "Costume cravate violette", "mindfront_m_suit_01"),
    ("outfit", "toigo_m_suit_01_red_tie_with_black_shirt", "M", "teen", "Costume chemise noire", "mindfront_m_suit_01"),
    ("outfit", "culturalibre_male_sport_suit", "M", "child", "Survêtement", None),
    ("outfit", "culturalibre_male_sport_suit_red", "M", "child", "Survêtement rouge", "culturalibre_male_sport_suit"),
    ("outfit", "culturalibre_male_sport_suit_comic", "M", "child", "Survêtement imprimé", "culturalibre_male_sport_suit"),
    # --- coiffures (hair01, hair02)
    ("hair", "toigo_curled_under_bob_with_bangs", "F", "child", "Carré bouclé frange", None),
    ("hair", "toigo_inverted_bob_with_bangs", "F", "teen", "Carré plongeant frange", None),
    ("hair", "cortu_straight_bangs", "F", "child", "Longs à frange", None),
    ("hair", "cortu_shaggy_green_hair", "FM", "teen", "Dégradé effilé", None),
    ("hair", "cortu_strawberry_cloud_hair", "F", "child", "Couettes bouffantes", None),
    ("hair", "elvs_daisy_hair", "F", "child", "Longs raides", None),
    ("hair", "elvs_lady_hippy_hair", "F", "teen", "Longs avec bandeau", None),
    ("hair", "elvs_island_princess_hair", "F", "child", "Très longs", None),
    ("hair", "elvs_short_daisy_hair", "F", "child", "Mi-longs raides", None),
    ("hair", "elvs_50s_updo", "F", "young_adult", "Chignon rétro", None),
    ("hair", "elvs_adrienne_hair", "F", "teen", "Longs raie de côté", None),
    ("hair", "elvs_lara_hair", "F", "teen", "Natte", None),
    ("hair", "elvs_keylth_hair", "M", "teen", "Mi-longs décoiffés", None),
    ("hair", "elvs_ashley_may_hair", "F", "teen", "Courts dégradés", None),
    ("hair", "elvs_grump_hair", "M", "adult", "Mèche rabattue", None),
    ("hair", "elvs_that_80s_babe_hair", "M", "teen", "Longs années 80", None),
    ("hair", "elvs_katherine_hair", "F", "teen", "Courts asymétriques", None),
    # --- coiffures (hair03 ; culturalibre_hair_11 / 12 : perruques de manga, écartées)
    ("hair", "o4saken_chinesebob01", "F", "child", "Carré à frange droite", None),
    ("hair", "culturalibre_hair_13", "F", "child", "Queue haute effilée", None),
    ("hair", "culturalibre_hair_14", "FM", "child", "Courts arrondis", None),
    ("hair", "culturalibre_hair_17", "F", "teen", "Longs en vagues", None),
    ("hair", "culturalibre_hair_18", "F", "child", "Longs à frange droite", None),
]


def source_of(cat, item_id, base):
    """(dossier du maillage, matière .mhmat ou None, dossier de la vignette)."""
    kind = "hair" if cat == "hair" else "clothes"
    if base:
        variant = os.path.join(MHASSETS, "clothes", base, item_id)
        return os.path.join(MHASSETS, "clothes", base), fitting.find_file(variant, ".mhmat"), variant
    folder = os.path.join(MHASSETS, kind, item_id)
    return folder, None, folder


def update_catalog(built):
    tree = ET.parse(CATALOG)
    root = tree.getroot()
    labels = {i: (cat, label, sexes) for cat, i, sexes, _a, label, _b in ITEMS}
    for item_id, (sexes, ages) in built.items():
        cat, label, _s = labels[item_id]
        node = next((c for c in root.findall("Category") if c.get("id") == cat), None)
        if node is None:
            node = ET.SubElement(root, "Category", id=cat)
        item = next((i for i in node.findall("Item") if i.get("id") == item_id), None)
        if item is None:
            item = ET.SubElement(node, "Item", id=item_id)
        item.set("label", label)
        item.set("sex", "".join(sorted(sexes)))
        item.set("ages", " ".join(a for a in AGES if a in ages))
        item.set("thumb", f"cas/thumbs/{cat}_{item_id}.png")
        if item_id in SWIM:
            item.set("occasion", "swim")
    ET.indent(root)
    tree.write(CATALOG, encoding="utf-8", xml_declaration=True)


def main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    log_dir = args[0] if args else os.path.join(PROJECT, "build", "vetements")
    os.makedirs(log_dir, exist_ok=True)
    log = open(os.path.join(log_dir, "journal_vetements.txt"), "w", encoding="utf-8")

    def report(msg):
        print(msg)
        log.write(msg + "\n")
        log.flush()

    only = set(args[1:])
    built = {}
    os.makedirs(os.path.join(OUT, "thumbs"), exist_ok=True)
    os.makedirs(os.path.join(OUT, "hide"), exist_ok=True)
    for cat, item_id, sexes, min_age, _label, base in ITEMS:
        if only and item_id not in only:
            continue
        folder, mhmat, thumb_folder = source_of(cat, item_id, base)
        if not os.path.isdir(folder) or (base and not mhmat):
            report(f"[vêtements] {item_id} : pas installé ({folder})")
            continue
        hidden = None
        for sex in sexes:
            for age in AGES[AGES.index(min_age):]:
                result = fitting.fit(folder, f"{sex.lower()}_{age}", f"{cat}_{item_id}", report, mhmat_path=mhmat,
                                     hide=cat in CLOTHING)
                if result is not None:
                    s, a = built.setdefault(item_id, (set(), set()))
                    s.add(sex)
                    a.add(age)
                    hidden = result
        if item_id not in built:
            continue
        if cat in CLOTHING:  # même maillage de base pour tous les corps : une seule liste
            with open(os.path.join(OUT, "hide", f"{cat}_{item_id}.json"), "w", encoding="utf-8") as f:
                json.dump({"vertices": hidden or []}, f)
        thumb = fitting.find_file(thumb_folder, ".thumb")
        if thumb:
            shutil.copy(thumb, os.path.join(OUT, "thumbs", f"{cat}_{item_id}.png"))
        else:
            report(f"[vêtements] {item_id} : pas de vignette")
    update_catalog(built)
    report(f"[vêtements] {len(built)} contenus au catalogue")


if __name__ == "__main__":
    try:
        main()
    except Exception:
        import traceback
        traceback.print_exc()
        raise
