"""Tableaux du musée : œuvres originales peintes par programme (aucune copie d'œuvre existante).

Chaque tableau est d'abord composé en aplats (formes, dégradés), puis repeint à la façon d'une huile : des milliers de
coups de pinceau courts, orientés et légèrement décalés, qui reprennent la couleur du dessous ; enfin un grain de toile.
Le portrait part de la photo d'une habitante prise par le jeu (AfriLife.exe --affiches, poster « art_portrait »).

  python tools/art/paint_artworks.py     -> assets/art/<id>.png
"""
import math
import os
import random

from PIL import Image, ImageDraw, ImageFilter

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "assets", "art")
POSTERS = os.path.join(ROOT, "assets", "ui", "posters")


def rgb(h):
    return tuple(int(h[i:i + 2], 16) for i in (1, 3, 5))


def mix(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))


def gradient(w, h, top, bottom):
    img = Image.new("RGB", (w, h))
    d = ImageDraw.Draw(img)
    for y in range(h):
        d.line([(0, y), (w, y)], fill=mix(top, bottom, y / max(1, h - 1)))
    return img


def paint_over(src, seed, strokes=26000, length=(6, 18), width=(3, 7), jitter=14, angle=None):
    """Repeint l'image en coups de pinceau : couleur prise dessous (un peu variée), direction suivant les contours
    (ou angle imposé), longueur et épaisseur au hasard ; les petits coups à la fin gardent les détails."""
    rng = random.Random(seed)
    w, h = src.size
    out = src.filter(ImageFilter.GaussianBlur(2))
    d = ImageDraw.Draw(out)
    gray = src.convert("L").filter(ImageFilter.GaussianBlur(3))
    px, gp = src.load(), gray.load()
    for n in range(strokes):
        fine = n > strokes * 0.7
        x, y = rng.randrange(w), rng.randrange(h)
        c = px[x, y]
        c = tuple(max(0, min(255, v + rng.randint(-jitter, jitter))) for v in c)
        if angle is None:
            gx = gp[min(w - 1, x + 2), y] - gp[max(0, x - 2), y]
            gy = gp[x, min(h - 1, y + 2)] - gp[x, max(0, y - 2)]
            a = math.atan2(gy, gx) + math.pi / 2 + rng.uniform(-0.3, 0.3)       # le long des contours
        else:
            a = angle + rng.uniform(-0.35, 0.35)
        ln = rng.uniform(*length) * (0.5 if fine else 1.0)
        wd = max(1, int(rng.uniform(*width) * (0.5 if fine else 1.0)))
        dx, dy = math.cos(a) * ln / 2, math.sin(a) * ln / 2
        d.line([(x - dx, y - dy), (x + dx, y + dy)], fill=c, width=wd)
    return out


def canvas(img, seed):
    """Grain de toile (trame fine) et léger vernis."""
    rng = random.Random(seed)
    w, h = img.size
    tex = Image.new("L", (w, h))
    tp = tex.load()
    for y in range(h):
        for x in range(w):
            tp[x, y] = 128 + ((x % 4 == 0) - (y % 4 == 0)) * 10 + rng.randint(-8, 8)
    tex = tex.filter(ImageFilter.GaussianBlur(0.6))
    out = Image.new("RGB", (w, h))
    op, ip, tp = out.load(), img.load(), tex.load()
    for y in range(h):
        for x in range(w):
            k = (tp[x, y] - 128) / 255
            op[x, y] = tuple(max(0, min(255, int(v * (1 + k * 0.5)))) for v in ip[x, y])
    return out


# ---------------------------------------------------------------- les œuvres
def ville_crepuscule(w=900, h=600):
    """« Lilas-sur-Mer au crépuscule » : ciel orange et violet, soleil bas sur la mer, la ville blanche en terrasses
    sur la colline, ses fenêtres allumées, deux pirogues colorées sur l'eau, palmiers en silhouette."""
    rng = random.Random(11)
    img = gradient(w, h, rgb("#5B3D8A"), rgb("#F4A259"))
    d = ImageDraw.Draw(img)
    d.ellipse([w * 0.62, h * 0.38, w * 0.74, h * 0.56], fill=rgb("#FFD27A"))                   # soleil
    sea_y = int(h * 0.52)
    sea = gradient(w, h - sea_y, rgb("#E58A55"), rgb("#2E4A7A"))
    img.paste(sea, (0, sea_y))
    for k in range(18):                                                                       # reflet du soleil
        y = sea_y + 6 + k * 9
        half = 50 - k * 2.5
        d.line([(w * 0.68 - half, y), (w * 0.68 + half, y)], fill=rgb("#FFC46B"), width=3)
    d.polygon([(0, sea_y + 20), (w * 0.15, sea_y - 90), (w * 0.38, sea_y - 130), (w * 0.55, sea_y - 40),
               (w * 0.6, sea_y + 10), (0, sea_y + 60)], fill=rgb("#7E5A7E"))                  # colline
    for row in range(6):                                                                      # maisons en terrasses
        for k in range(12 - row):
            x = 10 + k * 40 + row * 18 + rng.randint(-6, 6)
            y = sea_y + 30 - row * 28 - rng.randint(0, 8)
            if x > w * 0.56:
                continue
            hw, hh = rng.randint(24, 34), rng.randint(20, 30)
            col = rng.choice(("#F3EBDD", "#F6D8C4", "#E9E1F0", "#F2E2B8"))
            d.rectangle([x, y - hh, x + hw, y], fill=rgb(col))
            d.rectangle([x, y - hh - 3, x + hw, y - hh], fill=rgb("#C98A6A"))
            if rng.random() < 0.7:
                d.rectangle([x + 6, y - hh + 8, x + 12, y - hh + 15], fill=rgb("#FFE08A"))
    for px_, col in ((w * 0.3, "#D9534F"), (w * 0.46, "#2E8B57")):                            # pirogues
        y = sea_y + 70 + (20 if col == "#2E8B57" else 0)
        d.polygon([(px_ - 60, y), (px_ + 60, y), (px_ + 45, y + 14), (px_ - 45, y + 14)], fill=rgb(col))
        d.line([(px_ - 50, y + 4), (px_ + 50, y + 4)], fill=rgb("#F2C230"), width=4)
    for px_, lean in ((w * 0.86, -40), (w * 0.95, -20)):                                     # palmiers en silhouette
        base, top = (px_, h - 10), (px_ + lean, h * 0.34)
        for t in range(20):                                                                   # tronc courbe, effilé
            u0, u1 = t / 20, (t + 1) / 20
            p0 = (base[0] + lean * u0 * u0, base[1] + (top[1] - base[1]) * u0)
            p1 = (base[0] + lean * u1 * u1, base[1] + (top[1] - base[1]) * u1)
            d.line([p0, p1], fill=rgb("#2B1E2E"), width=int(14 - 7 * u0))
        for k in range(9):                                                                    # palmes : arcs feuillus
            ang = -math.pi / 2 + (k - 4) * 0.42
            pts = []
            for q in range(12):
                v = q / 11
                reach = 110 * v
                droop = 60 * v * v
                pts.append((top[0] + reach * math.cos(ang + math.pi / 2 * (1 if k > 4 else -1) * 0.0) * (1 if k >= 4 else 1),
                            top[1] + reach * math.sin(ang) * 0.5 + droop))
            for q in range(1, len(pts)):
                x0_, y0_ = pts[q - 1]
                x1_, y1_ = pts[q]
                d.line([(x0_, y0_), (x1_, y1_)], fill=rgb("#2B1E2E"), width=5)
                if q % 2 == 0:                                                                # folioles
                    nx, ny = -(y1_ - y0_), x1_ - x0_
                    ln = math.hypot(nx, ny) or 1
                    for s_ in (-1, 1):
                        d.line([(x1_, y1_), (x1_ + s_ * nx / ln * 16, y1_ + s_ * ny / ln * 16 + 10)], fill=rgb("#2B1E2E"), width=3)
    return canvas(paint_over(img, 21), 1)


def portrait(w=600, h=780):
    """« Portrait de femme » : une habitante de la ville (photo prise par le jeu), en buste, sur un fond
    vert profond, repeinte à l'huile."""
    shot = os.path.join(POSTERS, "_art_portrait_perso.png")
    img = gradient(w, h, rgb("#1F4D3A"), rgb("#0F2A22"))
    d = ImageDraw.Draw(img)
    d.ellipse([w * 0.1, h * 0.1, w * 0.9, h * 0.8], fill=rgb("#2A6A4E"))                       # halo de fond
    img = img.filter(ImageFilter.GaussianBlur(40))
    if os.path.exists(shot):
        p = Image.open(shot).convert("RGBA")
        box = p.getbbox()
        if box:
            p = p.crop(box)
        bust = p.crop((0, 0, p.width, int(p.height * 0.42)))                                   # tête et épaules
        scale = w * 0.95 / bust.width
        bust = bust.resize((int(bust.width * scale), int(bust.height * scale)), Image.LANCZOS)
        img.paste(bust, ((w - bust.width) // 2, h - bust.height), bust)
    else:
        print("photo absente (AfriLife.exe --affiches) : portrait sans personnage")
    return canvas(paint_over(img, 33, strokes=30000, length=(4, 12), width=(2, 5), jitter=10), 3)


def nature_morte(w=760, h=600):
    """« Corbeille de mangues » : nappe indigo, corbeille tressée, mangues, citrons verts, une cruche d'argile,
    lumière chaude de côté."""
    img = gradient(w, h, rgb("#6E4B3A"), rgb("#3B2A24"))
    d = ImageDraw.Draw(img)
    d.rectangle([0, h * 0.62, w, h], fill=rgb("#2F3F7A"))                                      # nappe indigo
    for k in range(9):
        d.line([(k * w / 8, h * 0.62), (k * w / 8 - 40, h)], fill=rgb("#3D4F92"), width=6)
    d.polygon([(w * 0.6, h * 0.66), (w * 0.62, h * 0.3), (w * 0.7, h * 0.22), (w * 0.78, h * 0.3), (w * 0.8, h * 0.66)],
              fill=rgb("#B5653C"))                                                             # cruche
    d.ellipse([w * 0.66, h * 0.18, w * 0.74, h * 0.25], fill=rgb("#8E4A2C"))
    d.line([(w * 0.63, h * 0.35), (w * 0.64, h * 0.6)], fill=rgb("#E08D5C"), width=8)          # reflet
    d.ellipse([w * 0.12, h * 0.48, w * 0.58, h * 0.76], fill=rgb("#C8A46A"))                   # corbeille
    for k in range(10):
        y = h * 0.52 + k * 0.022 * h
        d.arc([w * 0.13, y - 30, w * 0.57, y + 30], 0, 180, fill=rgb("#9C7A4A"), width=3)
    for (cx, cy, r, col, hi) in ((0.22, 0.5, 0.07, "#F2A23A", "#F9D272"), (0.33, 0.46, 0.075, "#E8803A", "#F7C266"),
                                 (0.45, 0.5, 0.07, "#F4B03C", "#FBE08A"), (0.28, 0.4, 0.065, "#D9692E", "#F5A55A"),
                                 (0.4, 0.4, 0.06, "#7FB23C", "#B9DA6A")):
        x0, y0 = cx * w, cy * h
        d.ellipse([x0 - r * w, y0 - r * w * 0.8, x0 + r * w, y0 + r * w * 0.8], fill=rgb(col))
        d.ellipse([x0 - r * w * 0.4, y0 - r * w * 0.6, x0, y0 - r * w * 0.1], fill=rgb(hi))   # lumière
    for (cx, cy) in ((0.62, 0.74), (0.7, 0.78)):                                               # citrons verts
        d.ellipse([cx * w - 26, cy * h - 20, cx * w + 26, cy * h + 20], fill=rgb("#6FAE3E"))
    return canvas(paint_over(img, 45), 5)


def abstrait(w=640, h=800):
    """« Rythmes » : grands cercles et bandes qui se croisent, ocre, bleu nuit, turquoise, rose, sur fond crème —
    une composition abstraite, matière épaisse."""
    img = Image.new("RGB", (w, h), rgb("#EFE3CC"))
    d = ImageDraw.Draw(img)
    d.rectangle([0, h * 0.58, w, h * 0.72], fill=rgb("#1E2A4A"))
    d.ellipse([w * 0.08, h * 0.12, w * 0.72, h * 0.6], fill=rgb("#D98C3A"))
    d.ellipse([w * 0.4, h * 0.36, w * 0.95, h * 0.84], fill=rgb("#2BA39B"))
    d.ellipse([w * 0.5, h * 0.46, w * 0.85, h * 0.74], fill=rgb("#EFE3CC"))
    d.rectangle([w * 0.2, h * 0.05, w * 0.27, h * 0.95], fill=rgb("#C94A6A"))
    for k in range(6):
        d.line([(w * 0.05, h * (0.78 + k * 0.03)), (w * 0.6, h * (0.76 + k * 0.03))], fill=rgb("#1E2A4A"), width=6)
    d.ellipse([w * 0.12, h * 0.68, w * 0.3, h * 0.82], fill=rgb("#F2C230"))
    return canvas(paint_over(img, 57, strokes=22000, length=(10, 26), width=(4, 9), jitter=18), 7)


WORKS = {"ville_crepuscule": ville_crepuscule, "portrait_femme": portrait, "corbeille_mangues": nature_morte,
         "rythmes": abstrait}


def main():
    os.makedirs(OUT, exist_ok=True)
    for name, make in WORKS.items():
        make().save(os.path.join(OUT, name + ".png"))
        print("tableau :", name)


if __name__ == "__main__":
    main()
