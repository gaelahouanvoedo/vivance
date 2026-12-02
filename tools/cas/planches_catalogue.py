"""Planches du catalogue du créateur (phase 3 du plan « un beau jeu qui marche » : tri des coiffures et des vêtements).

Chaque coiffure, haut, bas, tenue, paire de chaussures et chapeau est porté par un personnage neutre (femme et / ou
homme selon l'article), photographié avec le rendu du jeu, puis rangé sur des planches numérotées avec son identifiant
et son nom : le joueur choisit ce qui reste dans le jeu.

  python tools/cas/planches_catalogue.py xml        -> build/catalogue/essais.xml
  python tools/cas/planches_catalogue.py xml manquants   (seulement les articles sans photo : reprise)
  AfriLife.exe --essayage build/catalogue/essais.xml  -> build/essayage/cat_*.png
  python tools/cas/planches_catalogue.py planches   -> build/catalogue/<catégorie>_<sexe>_<page>.png
"""
import os
import re
import sys
import xml.etree.ElementTree as ET

from PIL import Image, ImageDraw, ImageFont

PROJECT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
CATALOG = os.path.join(PROJECT, "data", "tuning", "cas_catalog.xml")
OUT = os.path.join(PROJECT, "build", "catalogue")
PHOTOS = os.path.join(PROJECT, "build", "essayage")
CATEGORIES = ["hair", "top", "bottom", "outfit", "shoes", "hat"]
# Personnage neutre de chaque sexe et tenue de base (l'article essayé remplace sa pièce).
PEOPLE = {
    "F": {"skin": "young_african_female", "hair": "court_naturel", "top": "toigo_basic_tucked_t-shirt",
          "bottom": "toigo_wool_pants"},
    "M": {"skin": "young_caucasian_male", "hair": "court_naturel", "top": "toigo_basic_tucked_t-shirt",
          "bottom": "toigo_wool_pants"},
}
PER_PAGE = 12
TILE = (300, 420)


def items():
    root = ET.parse(CATALOG).getroot()
    out = []
    for cat in root.iter("Category"):
        if cat.get("id") not in CATEGORIES:
            continue
        for it in cat.iter("Item"):
            if "young_adult" not in it.get("ages", ""):
                continue
            for sex in it.get("sex", "FM"):
                if sex in PEOPLE:
                    out.append((cat.get("id"), sex, it.get("id"), it.get("label", "")))
    return out


def essai_id(cat, sex, item):
    return "cat_" + cat + "_" + sex + "_" + re.sub(r"[^a-z0-9_]", "_", item.lower())


def write_xml(missing_only=False):
    """missing_only : seulement les articles sans photo (reprise après un arrêt du rendu)."""
    os.makedirs(OUT, exist_ok=True)
    lines = ['<?xml version="1.0" encoding="utf-8"?>', "<Essayage>"]
    for cat, sex, item, _ in items():
        if missing_only and os.path.exists(os.path.join(PHOTOS, essai_id(cat, sex, item) + ".png")):
            continue
        p = dict(PEOPLE[sex])
        if cat == "outfit":
            p.pop("top")
            p.pop("bottom")
        p[cat] = item
        views = "pied visage" if cat in ("hair", "hat") else "pied"
        attrs = " ".join(f'{k}="{v}"' for k, v in p.items())
        lines.append(f'  <Essai id="{essai_id(cat, sex, item)}" sex="{sex}" age="young_adult" eyes="brown" vues="{views}" {attrs} />')
    lines.append("</Essayage>")
    open(os.path.join(OUT, "essais.xml"), "w", encoding="utf-8").write("\n".join(lines) + "\n")
    print(f"[planches] {len(lines) - 3} essais -> build/catalogue/essais.xml")


def font(size):
    for name in ("Nunito-Bold.ttf", "arialbd.ttf", "arial.ttf"):
        for folder in (os.path.join(PROJECT, "assets", "ui", "fonts"), r"C:\Windows\Fonts"):
            path = os.path.join(folder, name)
            if os.path.exists(path):
                return ImageFont.truetype(path, size)
    return ImageFont.load_default()


def tile(cat, sex, item, label, number):
    base = essai_id(cat, sex, item)
    face = os.path.join(PHOTOS, base + "_visage.png")
    full = os.path.join(PHOTOS, base + ".png")
    img = Image.new("RGB", TILE, (248, 241, 233))
    src = face if cat in ("hair", "hat") and os.path.exists(face) else full
    if os.path.exists(src):
        photo = Image.open(src).convert("RGBA")
        photo.thumbnail((TILE[0], TILE[1] - 60))
        bg = Image.new("RGBA", photo.size, (248, 241, 233, 255))
        bg.alpha_composite(photo)
        img.paste(bg.convert("RGB"), ((TILE[0] - photo.size[0]) // 2, 0))
    d = ImageDraw.Draw(img)
    d.rectangle([0, TILE[1] - 60, TILE[0], TILE[1]], fill=(57, 44, 67))
    d.text((8, TILE[1] - 56), f"{number}. {label}", font=font(20), fill=(255, 255, 255))
    d.text((8, TILE[1] - 28), item[:34], font=font(14), fill=(220, 205, 235))
    return img


def write_sheets():
    groups = {}
    for cat, sex, item, label in items():
        groups.setdefault((cat, sex), []).append((item, label))
    os.makedirs(OUT, exist_ok=True)
    for (cat, sex), entries in groups.items():
        for page in range(0, len(entries), PER_PAGE):
            chunk = entries[page:page + PER_PAGE]
            cols = 6
            rows = (len(chunk) + cols - 1) // cols
            sheet = Image.new("RGB", (cols * TILE[0], rows * TILE[1]), (230, 222, 214))
            for k, (item, label) in enumerate(chunk):
                sheet.paste(tile(cat, sex, item, label, page + k + 1), ((k % cols) * TILE[0], (k // cols) * TILE[1]))
            name = f"{cat}_{'femme' if sex == 'F' else 'homme'}_{page // PER_PAGE + 1}.png"
            sheet.save(os.path.join(OUT, name))
            print("[planches]", name)


if __name__ == "__main__":
    if sys.argv[1:] == ["xml"]:
        write_xml()
    elif sys.argv[1:] == ["xml", "manquants"]:
        write_xml(missing_only=True)
    elif sys.argv[1:] == ["planches"]:
        write_sheets()
    else:
        print(__doc__)
