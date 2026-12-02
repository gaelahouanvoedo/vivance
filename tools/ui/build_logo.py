"""Logo de Vivance (assets/ui/branding/) : le mot en Nunito Black sous un toit de maison aux traits arrondis, comme
l'ancien logo ; logo.png blanc (fonds sombres), logo-dark.png prune #392C43 (fonds clairs).

    python tools/ui/build_logo.py
"""
import os
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(ROOT, "assets", "ui", "branding")
FONT = os.path.join(ROOT, "assets", "fonts", "nunito", "Nunito-900.ttf")
SS = 4


def logo(color):
    size = 260 * SS
    font = ImageFont.truetype(FONT, size)
    word = "Vivance"
    left, top, right, bottom = font.getbbox(word)
    w, h = right - left, bottom - top
    stroke = int(size * 0.13)                     # épaisseur du toit, proche de celle des lettres
    roof_h = int(h * 0.62)
    pad = stroke
    width, height = w + pad * 2, h + roof_h + stroke * 2 + pad
    img = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    # Toit : deux pans arrondis au-dessus du « i » et du « a » (au centre du mot), comme l'ancien logo.
    cx = width / 2
    apex = (cx, pad + stroke / 2)
    span = w * 0.27
    eave_y = pad + roof_h
    apex = (cx, pad + stroke)
    ends = ((cx - span, eave_y), (cx + span, eave_y))
    d.line([ends[0], apex, ends[1]], fill=color, width=stroke, joint="curve")  # faîte arrondi
    for end in ends:
        d.ellipse((end[0] - stroke / 2, end[1] - stroke / 2, end[0] + stroke / 2, end[1] + stroke / 2), fill=color)
    d.text((pad - left, eave_y + stroke * 0.9 - top), word, font=font, fill=color)
    img = img.crop(img.getbbox())
    return img.resize((img.width // SS, img.height // SS), Image.LANCZOS)


if __name__ == "__main__":
    logo((255, 255, 255, 255)).save(os.path.join(OUT, "logo.png"))
    dark = logo((57, 44, 67, 255))
    dark.save(os.path.join(OUT, "logo-dark.png"))
    print("[logo] Vivance", dark.size)