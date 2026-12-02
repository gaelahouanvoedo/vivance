"""Couleurs d'yeux en plus de celles de MakeHuman (noir, noisette, ambre) ajoutées au catalogue du créateur.

    python tools/cas/add_eye_colors.py
    -> <Eye id=...> dans data/tuning/cas_catalog.xml
À relancer après tools/blender/build_cas_assets.py (qui réécrit le catalogue), puis tools/blender/build_eyes.py (yeux
réalistes) et tools/art/paint_eyes.py, qui peint toutes les couleurs d'iris.
"""
import os
import re


ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
CATALOG = os.path.join(ROOT, "data", "tuning", "cas_catalog.xml")
# id : couleur moyenne de l'iris (sRGB, gardée pour mémoire), pastille de l'interface.
COLORS = {
    "black": ((26, 19, 17), "#1C1513"),
    "hazel": ((112, 92, 46), "#6E5B2F"),
    "amber": ((150, 96, 34), "#8F5D22"),
}


def main():
    xml = open(CATALOG, encoding="utf-8").read()
    for eye, (target, swatch) in COLORS.items():
        entry = f'<Eye id="{eye}" swatch="{swatch}" texture="cas/eyes/{eye}.png" />'
        if f'<Eye id="{eye}"' in xml:
            xml = re.sub(rf'<Eye id="{eye}"[^>]*/>', entry, xml)
        else:
            last = list(re.finditer(r'<Eye id="[^"]+"[^>]*/>', xml))[-1]
            indent = xml[xml.rfind("\n", 0, last.start()) + 1:last.start()]
            xml = xml[:last.end()] + "\n" + indent + entry + xml[last.end():]
        print("[yeux]", eye)
    open(CATALOG, "w", encoding="utf-8", newline="").write(xml)


if __name__ == "__main__":
    main()