"""Installe dans MPFB les vêtements et coiffures de la communauté MakeHuman retenus pour AfriLife.

Les paquets (zip) sont téléchargés dans %USERPROFILE%/dev/makehuman_packs depuis
https://files.makehumancommunity.org/asset_packs/ ; seuls les contenus listés ici sont extraits
dans %USERPROFILE%/dev/mhassets, et la licence/l'auteur lus dans chaque .mhclo sont reportés
dans CREDITS.md (obligatoire pour les contenus CC-BY).
Usage : python tools/content/install_makehuman_packs.py
"""
import os
import shutil
import sys
import zipfile
from pathlib import Path

PACKS = Path(os.environ["USERPROFILE"]) / "dev" / "makehuman_packs"
# Dossier court (hors des données MPFB du Microsoft Store, dont les chemins dépassent 260 caractères) :
# lu directement par tools/blender/build_cas_assets.py (COMMUNITY_DATA).
MPFB_USER = Path(os.environ["USERPROFILE"]) / "dev" / "mhassets"
CREDITS = Path(__file__).resolve().parents[2] / "CREDITS.md"

# Sélection : vêtements du quotidien, modernes (pas de costumes, science-fiction ni lingerie).
SELECTION = {
    "dress01_cc0.zip": ["toigo_shift_dress", "toigo_halter_dress_knee_length", "toigo_keyhole_neck_dress",
                        "toigo_camisole_dress_with_full_skirt", "toigo_dress_with_tiered_skirt", "toigo_halter_dress_midi"],
    "shirts01_cc0.zip": ["toigo_basic_tucked_t-shirt", "toigo_fisherman_sweater", "toigo_camisole_top",
                         "toigo_keyhole_tank_top", "toigo_turtleneck_halter_top", "elvs_crude_t-shirt_male",
                         "joepal_crude_t-shirt_female", "namuhekam_male_polo_shirt"],
    "pants01_cc0.zip": ["cortu_cargo_pants", "cortu_jeans_shorts", "toigo_harem_pants", "toigo_wool_pants"],
    "skirts01_cc0.zip": ["toigo_long_full_skirt", "toigo_tiered_skirt", "toigo_tiered_mini_skirt", "frankyaye_mini_skirt_01"],
    "suits01_cc0.zip": ["toigo_female_suit", "toigo_male_suit_3", "toigo_male_suit_tie_and_jacket"],
    "shoes01_cc0.zip": ["toigo_ankle_boots_female", "toigo_ankle_boots_male", "toigo_ballet_flats", "toigo_flats",
                        "toigo_mj_cloth_shoes"],
    "hats01_cc0.zip": ["aethelraed_unraed_cloche_hat", "jujube_newsboy_cap"],
    "hair01_cc0.zip": ["toigo_blunt_bob", "toigo_blunt_bob_with_bangs", "toigo_curled_under_bob", "toigo_inverted_bob",
                       "elvs_double_mh_braid", "elvs_french_braid_variation", "elvs_reverse_french_braid_bun",
                       "cortu_short_messy_hair", "littleright_bobcut_hair", "rehmanpolanski_hair_bun_brown",
                       "culturalibre_hair_01", "culturalibre_hair_02", "culturalibre_hair_05", "culturalibre_hair_06",
                       "o4saken_long01", "faydaen_hair_1"],
    "pants02_ccby.zip": ["punkduck_female_tight_jeans", "punkduck_male_classic_jeans", "elvs_jeans_straight_leg",
                         "elvs_male_trouser", "mindfront_female_trousers_1", "mindfront_male_trousers_1"],
    "pants03_ccby.zip": ["elvs_male_trouser_short_1", "punkduck_female_short_jeans"],
    "shirts02_ccby.zip": ["elvs_hooded_sweat_jacket1", "elvs_male_shirt_untucked_bd1", "ews_striped_shirt",
                          "mindfront_cardigan_long_open_front", "mindfront_knitted_sweater_01", "punkduck_lace_up_blouse",
                          "punkduck_off-shoulder_long-sleeve_top"],
    "shirts03_ccby.zip": ["punkduck_v_neck_top", "punkduck_retro_top", "elvs_male_tankshirt1", "mindfront_tank_top_01",
                          "elvs_ruffle_sleeve_peasant_blouse_1"],
    "skirts02_cc-by.zip": ["elvs_pencil_skirt", "elvs_gored_midi_skirt", "punkduck_jeans_skirt"],
    "dress02_cc-by.zip": ["elvs_simple_60s_dress", "elvs_simple_fashion_dress_1", "elvs_simple_fashion_dress_2",
                          "elvs_halter_dress_long"],
    "shoes02_ccby.zip": ["punkduck_comfortable_sneakers", "culturalibre_sneakers", "mindfront_shoes_oxford_female",
                         "mindfront_shoes_oxford_male", "dressupdoc_sandals1", "elvs_male_flip_flop_sandals1"],
    "shoes03_ccby.zip": ["punkduck_winter_boots", "punkduck_female_half-boots"],
    "hats03_cc-by.zip": ["elvs_slouchy_beanie1", "mindfront_knitted_hat_01", "elvs_male_flat_cap1", "mindfront_fishing_hat_01"],
    "hair02_ccby.zip": ["elvs_micky_afro", "elvs_braided_rows", "elvs_wavy_bob", "elvs_inverted_curly_bob",
                        "elvs_short_side_do", "elvs_braid_bun", "elvs_maxwell_hair", "elvs_hazel_hair"],
    "hair03_ccby.zip": ["o4saken_curly01", "punkduck_alpha7_curly", "punkduck_alpha7_long"],
    # Bijoux et lunettes du quotidien (pas de déguisement ni d'accessoire connoté : ni collier d'esclave ou à pointes,
    # ni couronne, médaille, motifs de fête, gemmes de héros, « mode amérindienne », lunettes de déguisement ou 3D).
    # Construits par tools/blender/build_jewelry.py.
    "jewelry01_cc0.zip": ["ews_hoop_earrings", "toigo_pearl_earrings", "toigo_pearl_necklace", "punkduck_lace-choker",
                          "toigo_wedding_ring", "toigo_diamond_ring_and_wedding_band", "joachip_ring_1",
                          "wolgade_diamond_ring_01", "ews_septum_ring"],
    "jewelry02_cc-by.zip": ["elvs_double_hoops", "elvs_twisty_hoops1", "punkduck_pearl-chain_earrings",
                            "elvs_chunky_chain~heart_necklace", "punkduck_twisted_pearl_necklace",
                            "culturalibre_leather_bracelet", "culturalibre_cl_spiral_bracelets", "elvs_bangle_bracelet1",
                            "elvs_bracelet_pearls-l1", "elvs_multi_bangle_bracelet1", "punkduck_bracelet_infinity_love",
                            "elvs_pearl_anklet_1", "elvs_braided_anklet1", "elvs_circle_chain_anklet1"],
    "glasses01_cc0.zip": ["frankyaye_glasses_library_male", "kwnet_at_optical_glasses", "spamrakuen_sagerfrogs_glasses_01",
                          "spamrakuen_sagerfrogs_glasses_02", "spamrakuen_sagerfrogs_glasses_03",
                          "spamrakuen_sagerfrogs_glasses_04", "spamrakuen_tbm_glasses_frames_01",
                          "toigo_round_glasses_leopard"],
    # Barbes et moustaches (rangées en « vêtements » par MakeHuman) : les fichiers qui se déclarent AGPL3 sont écartés
    # par licence() ; la moustache de Dalí est un déguisement. Construites par tools/blender/build_jewelry.py (zone beard).
    "bodyparts05_cc0.zip": ["culturalibre_faun_beard", "rehmanpolanski_beard_viking", "rehmanpolanski_moustache_viking"],
    "bodyparts06_cc-by.zip": ["elvs_scruffy_beard1"],
    # Ajoutés le 27 novembre 2026 (paquets envoyés par le joueur), construits par tools/blender/build_community_clothes.py.
    "dress01_cc0.zip#2": ["toigo_bodice_dress_with_lace_ruffle_skirt", "toigo_halter_dress_with_fluted_skirt",
                          "toigo_strapless_ruffle_top_dress", "toigo_cut_out_dress", "aethelraed_flapper_dress",
                          "mindfront_kimono"],
    "dress02_cc-by.zip#2": ["elvs_fringe_off_shoulder_dress", "elvs_fringe_hippy_dress", "elvs_fringe_leather_dress",
                            "elvs_halter_dress_knee_length", "elvs_halter_dress_tiered", "elvs_halter_dress_mini",
                            "elvs_double_handkerchief_halter_dress", "elvs_frilled_party_dress", "elvs_crochet_baby_doll",
                            "elvs_fashion_stylized_qipoa", "elvs_sarong_cover_up",
                            *[f"elvs_goddess_dress{i}" for i in range(1, 9)]],
    "dress03_cc-by.zip": [*[f"mindfront_f_dress_{i:02d}" for i in range(1, 12)], "punkduck_middle_length_qipao",
                          "punkduck_evening_gown", "punkduck_black_cocktail_dress", "punkduck_tube_dress",
                          "punkduck_figure_skating_dress", "mindfront_ballet_dress_the_swan", "punkduck_medieval_dress",
                          "punkduck_winter_coat"],
    "pants02_ccby.zip#2": ["mindfront_male_trousers_2", "elvs_jeans_bootcut", "elvs_male_trouser_with_chain",
                           "elvs_disco_pants_single_ruffles", "elvs_disco_pants_double_ruffles", "elvs_disco_pants_skinny",
                           "elvs_gored_elephant_pants"],
    # jewelry02 : écartés comme déguisements ou connotés (couronne, médaille, sucre d'orge, collier à pointes, collier
    # « amérindien », gemme enchantée, bijoux de visage).
    "jewelry02_cc-by.zip#2": ["elvs_interlocking_rings_anklet1", "elvs_chunky_chain_anklet", "elvs_f_earring_array1_l",
                              "elvs_goth_statement_necklace1", "elvs_stars_belly_circlet", "elvs_heart_belly_jewel",
                              "elvs_navel_ring_heartfob", "wojackowl_belly_piercing"],
    "pants03_ccby.zip#2": ["elvs_male_trouser_short_2", "elvs_retro_girly_shorts1", "mindfront_male_swimming_trunks_01",
                           "mindfront_male_swimming_trunks_02", "mindfront_male_swimming_trunks_03", "elvs_male_swim_shorts1"],
    "shirts02_ccby.zip#2": ["mindfront_knitted_sweater_02", "janexx_old_female_sweater", "elvs_male_boho_top1",
                            "elvs_male_shirt_tie_tucked1", "mindfront_lusekofta"],
    "shirts03_ccby.zip#2": ["punkduck_tube_top", "punkduck_spaghetti_strap_tank_top", "punkduck_sleeveless_crop_top",
                            "punkduck_high_neck_crop_top", "punkduck_sleeveless_shirt", "elvs_disco_top2",
                            "elvs_disco_top_1_butterfly", "elvs_ladies_tank1", "elvs_lara_tank1", "elvs_male_muscle_shirt1",
                            "elvs_male_athletic_tank1", "elvs_male_logo_tshirt1", "drednicolson_asymmetric_tunic_and_sash",
                            "drednicolson_short-tail_camo_tee"],
    "skirts01_cc0.zip#2": ["toigo_skirt_with_lace_ruffle"],
    "skirts02_cc-by.zip#2": ["punkduck_retro_polka_dot_skirt", "elvs_disco_mini_skirt", "elvs_asymmetrical_skirt",
                             "mtknife_low_mini_skirt", "punkduck_black_mini_skirt", "mtknife_pleated_mini_skirt",
                             "elvs_pleated_plaid_mini_skirt"],
    "shoes02_ccby.zip#2": ["punkduck_running_shoes_01", "elvs_zombie_killer_sneakers", "punkduck_kill_bill_shoes",
                           "punkduck_tennis_shoes", "punkduck_cycling_shoes", "mindfront_shoes_monk_strap_male",
                           "mindfront_shoes_monk_strap_female", "elvs_flatshoe_bow1", "elvs_flatshoe_gemmed1",
                           "elvs_flatshoe_pointy1", "elvs_flatshoe_buckle_1", "elvs_flatshoe_plain1", "elvs_caesar_sandals1"],
    "suits01_cc0.zip#2": ["toigo_suit_with_jacket_and_bowtie", "toigo_female_double-breasted_suit", "toigo_female_suit_2",
                          "toigo_male_double-breasted_suit", "toigo_suit_with_dinner_jacket"],
    # Maillots de bain et tenues de sport (la lingerie reste écartée).
    "underwear02_cc0.zip": ["mindfront_bikini_01", "punkduck_bikini02_bra", "punkduck_bikini02_slip",
                            "punkduck_bandeau_bikini_bra", "punkduck_bandeau_bikini_slip", "punkduck_brazilian_bikini_bra",
                            "punkduck_brazilian_bikini_slip", "punkduck_frill_bikini_top", "punkduck_frill_bikini_bottom",
                            "punkduck_sport_bra", "punkduck_sport_briefs", "elvs_crude_bootyshorts"],
    "underwear03_cc-by.zip": ["mindfront_f_one-piece_swimsuit_01", "punkduck_one_piece_bikini01",
                              "elvs_vintage_swimwear1_50s_strapless", "elvs_all_tied_up_bikini", "elvs_bandeau_swimwear_top_1",
                              "elvs_swimwear_micro_shorts", "punkduck_halterneck_romper"],
    "suits03_cc-by.zip": ["mindfront_m_suit_01"],
    "suits04_cc-by.zip": ["culturalibre_male_sport_suit"],
    "glasses01_cc0.zip#2": ["culturalibre_doc_ock_glasses"],
    "hair01_cc0.zip#2": ["toigo_curled_under_bob_with_bangs", "toigo_inverted_bob_with_bangs", "cortu_straight_bangs",
                         "cortu_shaggy_green_hair", "cortu_strawberry_cloud_hair"],
    "hair02_ccby.zip#2": ["elvs_daisy_hair", "elvs_lady_hippy_hair", "elvs_island_princess_hair", "elvs_short_daisy_hair",
                          "elvs_50s_updo", "elvs_adrienne_hair", "elvs_lara_hair", "elvs_keylth_hair",
                          "elvs_ashley_may_hair", "elvs_grump_hair", "elvs_that_80s_babe_hair", "elvs_katherine_hair"],
    "hair03_ccby.zip#2": ["o4saken_chinesebob01", "culturalibre_hair_13", "culturalibre_hair_14", "culturalibre_hair_17",
                          "culturalibre_hair_18"],
}
# Variantes de matière d'un vêtement (paquet de matières) : « vêtement/variante » -> clothes/<vêtement>/<variante>/.
MATERIALS = {
    "clothes_materials01_cc0.zip": ["toigo_suit_with_jacket_and_bowtie/toigo_suit_with_jacket_and_bowtie_blue_and_gold",
                                    "toigo_suit_with_jacket_and_bowtie/toigo_suit_with_jacket_and_bowtie_blue_and_red",
                                    "toigo_suit_with_jacket_and_bowtie/toigo_suit_with_jacket_and_bowtie_brown",
                                    "mindfront_m_suit_01/toigo_m_suit_01_gold_tie",
                                    "mindfront_m_suit_01/toigo_m_suit_01_purple_tie",
                                    "mindfront_m_suit_01/toigo_m_suit_01_red_tie_with_black_shirt",
                                    "culturalibre_male_sport_suit/culturalibre_male_sport_suit_red",
                                    "culturalibre_male_sport_suit/culturalibre_male_sport_suit_comic"],
}


def header(text):
    """Champs de l'en-tête d'un .mhclo : « # author x », « # license x », « name x », « tag x »."""
    fields = {"tags": []}
    for line in text.splitlines():
        parts = line.lstrip("# ").split(None, 1)
        if len(parts) != 2:
            continue
        key, value = parts[0].lower().rstrip(":"), parts[1].strip()   # « # author: x » comme « # author x »
        if key == "tag":
            fields["tags"].append(value.lower())
        elif key in ("author", "license", "name"):
            fields.setdefault(key, value)
        elif key in ("verts", "obj_file"):
            break
    return fields


def licence(declared, pack):
    """Licence retenue : celle du fichier si elle est CC0 / CC-BY, sinon celle du paquet si le fichier n'en dit rien.
    Une mention contradictoire (ex. AGPL3 dans le fichier d'un paquet CC0) écarte le contenu par prudence."""
    text = "-".join(declared.upper().replace("_", "-").split())   # « CC  BY » (deux espaces) comme « CC-BY »
    if "CC0" in text or "CC-0" in text:
        return "CC0"
    if "CC-BY" in text or "CCBY" in text:   # « CCBY » sans tiret (drednicolson)
        return "CC-BY 4.0" if "4.0" in text else "CC-BY 3.0" if "3.0" in text else "CC-BY"
    if declared:
        return None
    return "CC0" if "cc0" in pack else "CC-BY"


def write_section(section):
    """Remplace seulement la section MakeHuman de CREDITS.md (les autres crédits du fichier restent)."""
    text = CREDITS.read_text(encoding="utf-8") if CREDITS.exists() else "# Crédits\n"
    lines = text.splitlines()
    start = next((i for i, l in enumerate(lines) if l.startswith("## ") and "communauté MakeHuman" in l), None)
    if start is None:
        lines += [""] + section
    else:
        end = next((i for i in range(start + 1, len(lines)) if lines[i].startswith("## ")), len(lines))
        lines = lines[:start] + section + ([""] if end < len(lines) else []) + lines[end:]
    CREDITS.write_text("\n".join(lines) + "\n", encoding="utf-8")


def main():
    rows, missing, rejected = [], [], []
    for key, names in SELECTION.items():
        pack = key.split("#")[0]
        with zipfile.ZipFile(PACKS / pack) as z:
            entries = z.namelist()
            for name in names:
                prefix = next((p for p in (f"clothes/{name}/", f"hair/{name}/") if any(e.startswith(p) for e in entries)), None)
                if prefix is None:
                    missing.append(f"{pack}:{name}")
                    continue
                mhclo = next((e for e in entries if e.startswith(prefix) and e.endswith(".mhclo")), None)
                info = header(z.read(mhclo).decode("utf-8", "replace")) if mhclo else {}
                kept = licence(info.get("license", ""), pack)
                target_dir = MPFB_USER / prefix
                if kept is None:
                    rejected.append(f"{name} ({info.get('license')})")
                    if target_dir.exists():
                        shutil.rmtree(target_dir)
                    continue
                for entry in entries:
                    if entry.startswith(prefix) and not entry.endswith("/"):
                        target = MPFB_USER / entry
                        target.parent.mkdir(parents=True, exist_ok=True)
                        target.write_bytes(z.read(entry))
                rows.append((prefix.split("/")[0], name, info.get("author", "?"), kept, pack))
    for pack, paths in MATERIALS.items():
        with zipfile.ZipFile(PACKS / pack) as z:
            entries = z.namelist()
            for path in paths:
                prefix = f"clothes/{path}/"
                files = [e for e in entries if e.startswith(prefix) and not e.endswith("/")]
                if not files:
                    missing.append(f"{pack}:{path}")
                    continue
                mhmat = next((e for e in files if e.endswith(".mhmat")), None)
                info = header(z.read(mhmat).decode("utf-8", "replace")) if mhmat else {}
                kept = licence(info.get("license", ""), pack)
                if kept is None:
                    rejected.append(f"{path} ({info.get('license')})")
                    continue
                for entry in files:
                    target = MPFB_USER / entry
                    target.parent.mkdir(parents=True, exist_ok=True)
                    target.write_bytes(z.read(entry))
                variant = path.split("/")[-1]
                # Le .mhmat ne nomme pas l'auteur : celui de la page du paquet (préfixe de la variante).
                author = info.get("author") or {"toigo": "Margaret Toigo", "culturalibre": "culturalibre"}.get(
                    variant.split("_")[0], "?")
                rows.append(("material", variant, author, kept, pack))
    section = ["## Vêtements, coiffures, barbes, bijoux et lunettes — communauté MakeHuman", "",
               "Source : https://static.makehumancommunity.org/assets/assetpacks.html",
               "Licences : CC0 (domaine public) ou CC-BY (attribution ci-dessous obligatoire).", "",
               "| Contenu | Type | Auteur | Licence | Paquet |", "|---|---|---|---|---|"]
    section += [f"| {n} | {t} | {a} | {l} | {p} |" for t, n, a, l, p in sorted(rows, key=lambda r: (r[0], r[1]))]
    write_section(section)
    print(f"{len(rows)} contenus installés dans {MPFB_USER}")
    if rejected:
        print(f"{len(rejected)} écartés (licence contradictoire) :", ", ".join(rejected))
    if missing:
        print("INTROUVABLES :", ", ".join(missing))
        sys.exit(1)


if __name__ == "__main__":
    main()
