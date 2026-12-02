"""Uniformes de l'école et du collège (occasion « school » de data/tuning/outfits.xml).

    python tools/cas/make_uniforms.py

Chaque pièce d'uniforme est une variante d'un vêtement existant du créateur, teinte dans toutes les tranches d'âge
(assets/cas/<sexe>_<âge>/<catégorie>_<id>.glb), avec sa liste de peau cachée (assets/cas/hide) et sa vignette.
Les tissus de ces vêtements sont gris : on ne remplace pas une teinte (tools/cas/recolor_outfit.py) mais on teinte
tout le tissu en gardant sa trame (luminosité relative de chaque pixel autour de la luminosité moyenne).
Les pièces sont ajoutées au catalogue (data/tuning/cas_catalog.xml) avec occasion="school" : hors de la garde-robe,
mises par le mode vie pour aller en classe. Chemise bleu ciel, bas bleu marine : uniforme scolaire classique.
"""
import glob
import os
import shutil
import sys
import xml.etree.ElementTree as ET

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import recolor_outfit  # noqa: E402

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
CAS = os.path.join(ROOT, "assets", "cas")
CATALOG = os.path.join(ROOT, "data", "tuning", "cas_catalog.xml")

# (catégorie, vêtement d'origine, identifiant de l'uniforme, libellé, couleur)
UNIFORMS = [
    ("top", "toigo_basic_tucked_t-shirt", "uniform_shirt", "Chemise d'uniforme", (168, 200, 232)),   # bleu ciel
    ("bottom", "punkduck_jeans_skirt", "uniform_skirt", "Jupe d'uniforme", (44, 58, 92)),           # bleu marine
    ("bottom", "toigo_wool_pants", "uniform_trousers", "Pantalon d'uniforme", (44, 58, 92)),
]


def tint(img, color):
    """Teint tout le tissu : couleur cible x (luminosité du pixel / luminosité moyenne), bornée."""
    img = img.convert("RGBA")
    px = img.load()
    lum = []
    for y in range(img.height):
        for x in range(img.width):
            r, g, b, a = px[x, y]
            if a > 8:
                lum.append(0.299 * r + 0.587 * g + 0.114 * b)
    mean = max(1.0, sum(lum) / max(1, len(lum)))
    for y in range(img.height):
        for x in range(img.width):
            r, g, b, a = px[x, y]
            k = min(1.45, max(0.45, (0.299 * r + 0.587 * g + 0.114 * b) / mean))
            px[x, y] = tuple(min(255, int(c * k)) for c in color) + (a,)
    return img


def main():
    tree = ET.parse(CATALOG)
    root = tree.getroot()
    for category, source, new, label, color in UNIFORMS:
        # Le module de recoloration appelle recolor(image, *args) : ici, la teinte du tissu entier.
        recolor_outfit.recolor = lambda img, *args, c=color: tint(img, c)
        made = 0
        for src in glob.glob(os.path.join(CAS, "*", f"{category}_{source}.glb")):
            recolor_outfit.glb_recolor(src, os.path.join(os.path.dirname(src), f"{category}_{new}.glb"), ())
            made += 1
        hide = os.path.join(CAS, "hide", f"{category}_{source}.json")
        if os.path.exists(hide):
            shutil.copy(hide, os.path.join(CAS, "hide", f"{category}_{new}.json"))
        thumb = os.path.join(CAS, "thumbs", f"{category}_{source}.png")
        if os.path.exists(thumb):
            tint(Image.open(thumb), color).save(os.path.join(CAS, "thumbs", f"{category}_{new}.png"))
        # Catalogue : mêmes sexes et âges que l'original, hors garde-robe (occasion="school").
        node = next(c for c in root.findall("Category") if c.get("id") == category)
        original = next(i for i in node.findall("Item") if i.get("id") == source)
        for old in [i for i in node.findall("Item") if i.get("id") == new]:
            node.remove(old)
        ET.SubElement(node, "Item", id=new, label=label, sex=original.get("sex"), ages=original.get("ages"),
                      thumb=f"cas/thumbs/{category}_{new}.png", occasion="school")
        print(f"[uniformes] {category}_{new} : {made} modèles")
    ET.indent(root)
    tree.write(CATALOG, encoding="utf-8", xml_declaration=True)


if __name__ == "__main__":
    main()
