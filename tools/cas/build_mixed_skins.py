"""Peaux métisses du créateur : mélange, à parts égales, des textures africaine et caucasienne de MakeHuman (même
dépliage UV), pour chaque tranche d'âge et chaque sexe -> assets/cas/skins/<age>_mixed_<sexe>.png.
Teinte moyenne (swatch) imprimée pour data/tuning/cas_catalog.xml.
Lancer depuis la racine du dépôt : python tools/cas/build_mixed_skins.py"""
from PIL import Image

SKINS = "assets/cas/skins/"
for age in ("young", "middleage", "old"):
    for sex in ("female", "male"):
        a = Image.open(f"{SKINS}{age}_african_{sex}.png").convert("RGB")
        c = Image.open(f"{SKINS}{age}_caucasian_{sex}.png").convert("RGB").resize(a.size)
        mixed = Image.blend(a, c, 0.5)
        mixed.save(f"{SKINS}{age}_mixed_{sex}.png", optimize=True)
        r, g, b = mixed.resize((1, 1), Image.Resampling.LANCZOS).getpixel((0, 0))
        print(f"{age}_mixed_{sex}", f"#{r:02X}{g:02X}{b:02X}")
