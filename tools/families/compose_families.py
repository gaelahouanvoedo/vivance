"""Une image par famille de Lilas-sur-Mer : sa maison (aperçu Blender) et ses membres tels qu'ils sont dans le jeu.

1. AfriLife.exe --portraits-familles  -> build/familles/<uid>.png (chaque habitant de data/tuning/families.xml, en pied).
2. Aperçus des maisons : tools/blender/maisons/<maison>.py -- <dossier> (fichiers <prefixe>_trois_quarts.png...).
3. python tools/families/compose_families.py <dossier des aperçus>  -> build/familles/planches/<famille>.png + index.html.
"""
import html
import os
import sys
import xml.etree.ElementTree as ET

from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
PORTRAITS = os.path.join(ROOT, "build", "familles")
OUT = os.path.join(PORTRAITS, "planches")
FONT = os.path.join(ROOT, "assets", "fonts", "nunito")
# Parcelle (neighborhoods.xml) -> préfixe des aperçus de la maison.
HOUSES = {"lilas": "brique", "pivoine": "rose", "citron": "jaune", "saules": "moderne", "glycine": "bordeaux",
          "duplex-droite": "duplex", "belvedere": "immeuble", "bel-air": "bel_air", "tamarins": "tamarins",
          "jasmin": "villa_jasmin", "orchidee": "villa_orchidee", "hibiscus": "villa_hibiscus",
          "frangipanier": "villa_frangipanier", "bougainvillier": "villa_bougainvillier", "mimosa": "villa_mimosa",
          "corail": "villa_corail"}
AGES = {"baby": 0.55, "child": 0.75, "teen": 0.93, "young_adult": 1.0, "adult": 1.0, "elder": 0.97}
AGE_FR = {"baby": "bébé", "child": "enfant", "teen": "ado", "young_adult": "jeune adulte", "adult": "adulte", "elder": "senior"}


def house_image(previews, home):
    prefix = HOUSES.get(home)
    for view in ("trois_quarts", "face", "jardin", "rue"):
        path = os.path.join(previews, f"{prefix}_{view}.png")
        if prefix and os.path.exists(path):
            return Image.open(path).convert("RGB")
    return Image.new("RGB", (1200, 900), "#BFDFA4")


def lot_names():
    tree = ET.parse(os.path.join(ROOT, "data", "tuning", "neighborhoods.xml"))
    return {l.get("id"): l.get("name") for l in tree.getroot().iter("Lot")}


def main(previews):
    os.makedirs(OUT, exist_ok=True)
    names = lot_names()
    title_font = ImageFont.truetype(os.path.join(FONT, "Nunito-900.ttf"), 54)
    sub_font = ImageFont.truetype(os.path.join(FONT, "Nunito-700.ttf"), 28)
    tag_font = ImageFont.truetype(os.path.join(FONT, "Nunito-700.ttf"), 22)
    tree = ET.parse(os.path.join(ROOT, "data", "tuning", "families.xml"))
    cards = []
    for fam in tree.getroot().iter("Family"):
        W, H = 1600, 1000
        canvas = Image.new("RGB", (W, H), "#F8F1E9")
        house = house_image(previews, fam.get("home"))
        scale = max(W / house.width, (H - 120) / house.height)
        house = house.resize((int(house.width * scale), int(house.height * scale)))
        canvas.paste(house, ((W - house.width) // 2, 120 - (house.height - (H - 120)) // 2))
        people = list(fam.iter("Person"))
        # Les membres, côte à côte devant la maison, à l'échelle de leur âge.
        figs = []
        for p in people:
            path = os.path.join(PORTRAITS, p.get("uid") + ".png")
            if not os.path.exists(path):
                continue
            img = Image.open(path).convert("RGBA")
            img = img.crop(img.getbbox())
            h = int(620 * AGES.get(p.get("age"), 1.0))
            img = img.resize((max(1, int(img.width * h / img.height)), h))
            figs.append((p, img))
        total = sum(img.width for _, img in figs) + 40 * max(0, len(figs) - 1)
        x = (W - total) // 2
        draw = ImageDraw.Draw(canvas)
        for p, img in figs:
            y = H - 70 - img.height
            shadow = Image.new("RGBA", (img.width, 24), (0, 0, 0, 0))
            ImageDraw.Draw(shadow).ellipse((img.width * 0.15, 0, img.width * 0.85, 24), fill=(40, 30, 50, 90))
            canvas.paste(shadow, (x, H - 82), shadow)
            canvas.paste(img, (x, y), img)
            label = f"{p.get('first')} · {AGE_FR.get(p.get('age'), '')}"
            tw = draw.textlength(label, font=tag_font)
            cx = x + img.width // 2
            draw.rounded_rectangle((cx - tw / 2 - 14, H - 58, cx + tw / 2 + 14, H - 22), 18, fill="#FFFFFF")
            draw.text((cx - tw / 2, H - 56), label, font=tag_font, fill="#392C43")
            x += img.width + 40
        draw.rectangle((0, 0, W, 120), fill="#F8F1E9")
        family_name = fam.get("name")
        title = f"Les {family_name}" if len(people) > 1 else f"{people[0].get('first')} {family_name}"
        draw.text((48, 18), title, font=title_font, fill="#392C43")
        home = names.get(fam.get("home"), fam.get("home"))
        draw.text((50, 82), home, font=sub_font, fill="#A77BC4")
        file = os.path.join(OUT, fam.get("id") + ".png")
        canvas.save(file)
        cards.append((title, home, fam.get("id") + ".png"))
        print("famille", fam.get("id"))
    with open(os.path.join(OUT, "index.html"), "w", encoding="utf-8") as f:
        f.write("<!doctype html><meta charset='utf-8'><title>Familles de Lilas-sur-Mer</title>"
                "<style>body{background:#F8F1E9;color:#392C43;font-family:Nunito,sans-serif;margin:24px}"
                "h1{font-weight:900}img{width:100%;max-width:1200px;border-radius:18px;display:block;margin:0 0 28px}"
                "</style><h1>Les familles de Lilas-sur-Mer</h1>")
        for title, home, src in cards:
            f.write(f"<img src='{html.escape(src)}' alt='{html.escape(title)} — {html.escape(home)}'>")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "build", "apercus_maisons"))
