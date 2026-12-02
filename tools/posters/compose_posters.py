"""Compose les affiches publicitaires (data/tuning/posters.xml) à partir des photos des personnages prises par le jeu
(AfriLife.exe --affiches -> assets/ui/posters/_<id>_perso.png) : fond en dégradé, cercle clair, personnage en pied,
titre et texte en Nunito, pastille de couleur, liseré blanc -> assets/ui/posters/<id>.png.

  python tools/posters/compose_posters.py
"""
import os
import xml.etree.ElementTree as ET

from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "assets", "ui", "posters")
FONT = os.path.join(ROOT, "assets", "fonts", "nunito")


def rgb(hex_):
    return tuple(int(hex_[i:i + 2], 16) for i in (1, 3, 5))


def draw_product(d, kind, x0, y0, w, h, accent):
    """Produit dessiné (affiches de la boutique d'électronique) dans la boîte (x0, y0, w, h) : télé allumée sur pied,
    smartphone à l'écran coloré, ou frigo et lave-linge."""
    dark, light, white = (24, 26, 30), (210, 214, 220), (246, 247, 248)
    if kind == "tv":
        tw, th = w, w * 0.6
        ty = y0 + (h - th) / 2 - 20
        d.rounded_rectangle([x0, ty, x0 + tw, ty + th], radius=10, fill=dark)
        sx0, sy0, sx1, sy1 = x0 + 12, ty + 12, x0 + tw - 12, ty + th - 12
        for i in range(int(sy1 - sy0)):                                            # écran : coucher de soleil sur la mer
            t = i / (sy1 - sy0)
            c = (int(240 - 120 * t), int(150 - 40 * t), int(90 + 110 * t)) if t < 0.6 else (30, int(90 + 40 * t), 150)
            d.line([(sx0, sy0 + i), (sx1, sy0 + i)], fill=c)
        cx, cy = (sx0 + sx1) / 2, sy0 + (sy1 - sy0) * 0.6
        d.ellipse([cx - 40, cy - 40, cx + 40, cy + 40], fill=(255, 214, 120))
        d.rectangle([sx0, cy, sx1, sy1], fill=(32, 92, 150))
        d.polygon([(x0 + tw / 2 - 60, ty + th + 40), (x0 + tw / 2 + 60, ty + th + 40), (x0 + tw / 2 + 20, ty + th),
                   (x0 + tw / 2 - 20, ty + th)], fill=dark)                        # pied
    elif kind == "phone":
        pw, ph = w * 0.42, h * 0.8
        px, py = x0 + (w - pw) / 2, y0 + (h - ph) / 2
        d.rounded_rectangle([px, py, px + pw, py + ph], radius=34, fill=dark)
        d.rounded_rectangle([px + 10, py + 10, px + pw - 10, py + ph - 10], radius=26, fill=accent)
        for k in range(3):                                                         # applications
            for j in range(4):
                ax, ay = px + 26 + k * (pw - 52) / 3, py + 60 + j * 70
                d.rounded_rectangle([ax, ay, ax + (pw - 52) / 3 - 14, ay + 50], radius=12, fill=white)
        d.ellipse([px + pw / 2 - 8, py + 18, px + pw / 2 + 8, py + 34], fill=dark)
    elif kind == "fridge":
        fw, fh = w * 0.42, h * 0.9
        fx, fy = x0, y0 + h - fh
        d.rounded_rectangle([fx, fy, fx + fw, fy + fh], radius=14, fill=light)
        d.line([(fx, fy + fh * 0.35), (fx + fw, fy + fh * 0.35)], fill=(170, 175, 182), width=4)
        for yy in (fy + fh * 0.12, fy + fh * 0.5):
            d.rounded_rectangle([fx + fw - 30, yy, fx + fw - 18, yy + 120], radius=5, fill=(150, 155, 162))
        wx, ww = x0 + fw + 30, w * 0.48
        wy = y0 + h - ww * 1.05
        d.rounded_rectangle([wx, wy, wx + ww, y0 + h], radius=14, fill=white)
        d.rectangle([wx, wy, wx + ww, wy + 50], fill=light)
        cx, cy, r = wx + ww / 2, wy + 50 + (y0 + h - wy - 50) / 2, ww * 0.32
        d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(150, 155, 162))
        d.ellipse([cx - r * 0.78, cy - r * 0.78, cx + r * 0.78, cy + r * 0.78], fill=(90, 140, 190))


def compose(p):
    if p.get("kind") == "art":  # modèle d'un tableau du musée (tools/art/paint_artworks.py), pas une affiche
        return
    pid = p.get("id")
    shot = os.path.join(OUT, "_" + pid + "_perso.png")
    if not os.path.exists(shot):
        print("photo absente (lancer AfriLife.exe --affiches) :", pid)
        return
    W, H = (int(v) for v in p.get("size", "760x960").split("x"))
    product = p.get("product")
    c0, c1 = (rgb(c) for c in p.get("bg").split())
    ink, acc = rgb(p.get("ink")), rgb(p.get("accent"))
    img = Image.new("RGB", (W, H))
    d = ImageDraw.Draw(img)
    for y in range(H):
        t = y / H
        d.line([(0, y), (W, y)], fill=tuple(int(c0[i] + (c1[i] - c0[i]) * t) for i in range(3)))
    halo = tuple(min(255, int(v * 0.85 + 60)) for v in c1)
    if product:                                                                     # paysage : personnage à gauche
        d.ellipse([W * 0.02, H * 0.34, W * 0.52, H * 1.1], fill=halo)
        draw_product(d, product, W * 0.53, H * 0.36, W * 0.42, H * 0.56, acc)
    else:
        d.ellipse([W * 0.1, H * 0.38, W * 0.9, H * 1.05], fill=halo)
    perso = Image.open(shot).convert("RGBA")
    box = perso.getbbox()
    if box:
        perso = perso.crop(box)
    scale = (H * (0.6 if product else 0.62)) / perso.height
    perso = perso.resize((max(1, int(perso.width * scale)), max(1, int(perso.height * scale))), Image.LANCZOS)
    shadow = Image.new("RGBA", (W, H), (0, 0, 0, 0))                              # ombre au sol, douce
    pcx = W * 0.27 if product else W / 2                                            # centre du personnage
    ImageDraw.Draw(shadow).ellipse([pcx - perso.width * 0.35, H - 40, pcx + perso.width * 0.35, H - 8], fill=(0, 0, 0, 70))
    img.paste(shadow, (0, 0), shadow)
    img.paste(perso, (int(pcx - perso.width / 2), H - perso.height - 18), perso)
    y = 36
    for k, line in enumerate(p.get("title").split("|")):
        size = 96 if k == 0 else 64
        font = ImageFont.truetype(os.path.join(FONT, "Nunito-900.ttf"), size)
        while d.textlength(line, font=font) > W - 80 and size > 30:
            size -= 4
            font = ImageFont.truetype(os.path.join(FONT, "Nunito-900.ttf"), size)
        w = d.textlength(line, font=font)
        d.text(((W - w) / 2 + 4, y + 5), line, font=font, fill=tuple(int(v * 0.6) for v in c0))
        d.text(((W - w) / 2, y), line, font=font, fill=ink if k == 0 else acc)
        y += int(size * 1.12)
    sub = p.get("sub", "")
    if sub:
        small = ImageFont.truetype(os.path.join(FONT, "Nunito-800.ttf"), 30)
        w = d.textlength(sub, font=small)
        d.rounded_rectangle([(W - w) / 2 - 20, y + 4, (W + w) / 2 + 20, y + 4 + 52], radius=26, fill=acc)
        d.text(((W - w) / 2, y + 12), sub, font=small, fill=(46, 34, 56))
    d.rectangle([0, 0, W - 1, H - 1], outline=(255, 255, 255), width=12)
    img.save(os.path.join(OUT, pid + ".png"))
    print("affiche :", pid)


def main():
    for p in ET.parse(os.path.join(ROOT, "data", "tuning", "posters.xml")).getroot().iter("Poster"):
        compose(p)


if __name__ == "__main__":
    main()
