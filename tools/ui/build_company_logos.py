"""Logos des entreprises cotées (appli Bourse, onglet Entreprises de Fortunes) : une marque dessinée par entreprise de
data/tuning/stocks.xml, en vectoriel (suréchantillonné 4x puis réduit), sur un carré arrondi à la couleur de
l'entreprise. Cab et Dlivr reprennent le logo de leur appli.

  resto-plage     Restaurant de la Plage : soleil sur deux vagues.
  resto-jardin    Le Jardin : feuille et sa nervure.
  resto-terrasse  La Terrasse : parasol de terrasse.
  bar-cocktails   Le Corail : verre à cocktail et sa rondelle.
  boite-de-nuit   L'Orbite : planète et son anneau.
  supermarche     Supermarché de Lilas : panier à anses.
  marche          Marché de Lilas : auvent rayé d'étal.
  vetements       Boutique de vêtements : cintre.
  redbird         RedBird Group (Bibliothèque Rouge, Meuble Rouge, Électro Rouge) : oiseau rouge stylisé.
  gym             Salle de gym : haltère.

    python tools/ui/build_company_logos.py   ->  assets/ui/companies/<id>.png
"""
import math
import os
import shutil
import sys

from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from build_app_logos import ROOT, SS, gradient, rounded, shine  # noqa: E402

OUT = os.path.join(ROOT, "assets", "ui", "companies")
APPS = os.path.join(ROOT, "assets", "ui", "apps")
WHITE = (255, 255, 255, 255)


def hexrgb(h):
    h = h.lstrip("#")
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


def shade(rgb, k):
    return tuple(max(0, min(255, int(c * k))) for c in rgb)


def base(color, size):
    return shine(gradient(size, shade(color, 1.12), shade(color, 0.78)))


def wave(draw, s, y, amp, width, fill, x0=0.22, x1=0.78):
    pts = [(s * (x0 + (x1 - x0) * i / 40), y + math.sin(i / 40 * math.pi * 4) * amp) for i in range(41)]
    draw.line(pts, fill=fill, width=int(width), joint="curve")


def resto_plage(d, s, c):
    r = s * 0.15
    cx, cy = s * 0.5, s * 0.48
    for k in range(9):
        a = math.pi + (k + 0.5) * math.pi / 9
        d.line((cx + math.cos(a) * r * 1.3, cy + math.sin(a) * r * 1.3, cx + math.cos(a) * r * 1.9, cy + math.sin(a) * r * 1.9),
               fill=WHITE, width=int(s * 0.03))
    d.pieslice((cx - r, cy - r, cx + r, cy + r), 180, 360, fill=WHITE)
    wave(d, s, s * 0.58, s * 0.025, s * 0.04, WHITE)
    wave(d, s, s * 0.68, s * 0.025, s * 0.04, WHITE, 0.28, 0.72)


def resto_jardin(d, s, c):
    pts = []
    for i in range(41):                                    # feuille en amande, pointe en haut à droite
        t = i / 40 * math.pi
        pts.append((math.sin(t) * 0.17, -math.cos(t) * 0.3))
    pts += [(-x, y) for x, y in reversed(pts)]
    a = math.radians(35)
    rot = [(s * (0.5 + x * math.cos(a) - y * math.sin(a)), s * (0.52 + x * math.sin(a) + y * math.cos(a))) for x, y in pts]
    d.polygon(rot, fill=WHITE)
    top = (s * (0.5 + 0.3 * math.sin(a)), s * (0.52 - 0.3 * math.cos(a)))
    bot = (s * (0.5 - 0.42 * math.sin(a)), s * (0.52 + 0.42 * math.cos(a)))
    d.line((top, bot), fill=shade(c, 0.8) + (255,), width=int(s * 0.025))


def resto_terrasse(d, s, c):
    cx = s * 0.5
    d.pieslice((s * 0.2, s * 0.2, s * 0.8, s * 0.62), 180, 360, fill=WHITE)
    for k in range(1, 4):                                  # festons sous la toile
        x = s * (0.2 + 0.15 * k)
        d.line((cx, s * 0.21, x, s * 0.41), fill=shade(c, 0.85) + (255,), width=int(s * 0.015))
    d.line((cx, s * 0.41, cx, s * 0.78), fill=WHITE, width=int(s * 0.035))
    d.line((s * 0.38, s * 0.78, s * 0.62, s * 0.78), fill=WHITE, width=int(s * 0.035))


def bar_cocktails(d, s, c):
    d.polygon([(s * 0.26, s * 0.3), (s * 0.74, s * 0.3), (s * 0.5, s * 0.56)], fill=WHITE)
    d.line((s * 0.5, s * 0.55, s * 0.5, s * 0.74), fill=WHITE, width=int(s * 0.035))
    d.line((s * 0.38, s * 0.75, s * 0.62, s * 0.75), fill=WHITE, width=int(s * 0.035))
    r = s * 0.07                                           # rondelle sur le bord
    d.ellipse((s * 0.68 - r, s * 0.3 - r, s * 0.68 + r, s * 0.3 + r), outline=WHITE, width=int(s * 0.025))
    d.line((s * 0.4, s * 0.2, s * 0.52, s * 0.44), fill=WHITE, width=int(s * 0.02))   # paille


def boite_de_nuit(d, s, c):
    r = s * 0.17
    cx, cy = s * 0.5, s * 0.5
    d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=WHITE)
    ring = Image.new("L", (s, s), 0)
    ImageDraw.Draw(ring).ellipse((s * 0.14, s * 0.41, s * 0.86, s * 0.59), outline=255, width=int(s * 0.035))
    ring = ring.rotate(-18, center=(cx, cy))
    d._image.paste(Image.new("RGBA", (s, s), WHITE), (0, 0), ring)
    d.ellipse((cx + s * 0.25, cy - s * 0.25, cx + s * 0.29, cy - s * 0.21), fill=WHITE)   # petite lune


def supermarche(d, s, c):
    d.polygon([(s * 0.22, s * 0.42), (s * 0.78, s * 0.42), (s * 0.7, s * 0.76), (s * 0.3, s * 0.76)], fill=WHITE)
    d.arc((s * 0.32, s * 0.2, s * 0.68, s * 0.62), 180, 360, fill=WHITE, width=int(s * 0.035))
    for k in range(1, 4):
        x = s * (0.3 + 0.1 * k)
        d.line((x, s * 0.5, x, s * 0.68), fill=shade(c, 0.85) + (255,), width=int(s * 0.025))


def marche(d, s, c):
    n = 5
    w = s * 0.56 / n
    for k in range(n):
        x = s * 0.22 + k * w
        fill = WHITE if k % 2 == 0 else shade(c, 0.7) + (255,)
        d.rectangle((x, s * 0.3, x + w, s * 0.48), fill=fill)
        d.pieslice((x, s * 0.4, x + w, s * 0.56), 0, 180, fill=fill)
    d.line((s * 0.26, s * 0.5, s * 0.26, s * 0.76), fill=WHITE, width=int(s * 0.035))
    d.line((s * 0.74, s * 0.5, s * 0.74, s * 0.76), fill=WHITE, width=int(s * 0.035))
    d.rectangle((s * 0.22, s * 0.62, s * 0.78, s * 0.67), fill=WHITE)


def vetements(d, s, c):
    w = int(s * 0.035)
    d.arc((s * 0.43, s * 0.2, s * 0.57, s * 0.34), 180, 90, fill=WHITE, width=w)            # crochet
    d.line((s * 0.5, s * 0.34, s * 0.5, s * 0.4), fill=WHITE, width=w)
    d.line((s * 0.5, s * 0.4, s * 0.2, s * 0.66), fill=WHITE, width=w)
    d.line((s * 0.5, s * 0.4, s * 0.8, s * 0.66), fill=WHITE, width=w)
    d.line((s * 0.2, s * 0.66, s * 0.8, s * 0.66), fill=WHITE, width=w)


def redbird(d, s, c):
    # Oiseau en vol stylisé : corps en goutte, aile relevée, queue fourchue, bec ; œil dans la couleur du fond.
    body = [(s * 0.24, s * 0.62), (s * 0.4, s * 0.5), (s * 0.62, s * 0.46), (s * 0.74, s * 0.4), (s * 0.8, s * 0.43),
            (s * 0.74, s * 0.52), (s * 0.6, s * 0.62), (s * 0.42, s * 0.68)]
    d.polygon(body, fill=WHITE)
    d.polygon([(s * 0.4, s * 0.52), (s * 0.5, s * 0.22), (s * 0.62, s * 0.48)], fill=WHITE)          # aile
    d.polygon([(s * 0.24, s * 0.62), (s * 0.12, s * 0.56), (s * 0.2, s * 0.66), (s * 0.12, s * 0.74), (s * 0.3, s * 0.66)],
              fill=WHITE)                                                                            # queue
    d.polygon([(s * 0.8, s * 0.42), (s * 0.88, s * 0.44), (s * 0.79, s * 0.46)], fill=(255, 196, 64, 255))   # bec
    r = s * 0.018
    d.ellipse((s * 0.74 - r, s * 0.43 - r, s * 0.74 + r, s * 0.43 + r), fill=shade(c, 0.6) + (255,))


def gym(d, s, c):
    d.rectangle((s * 0.3, s * 0.47, s * 0.7, s * 0.53), fill=WHITE)
    for sx in (-1, 1):
        for k, (w, h) in enumerate(((0.06, 0.34), (0.05, 0.24))):
            x = s * (0.5 + sx * (0.2 + 0.065 * k))
            d.rounded_rectangle((x - s * w / 2, s * (0.5 - h / 2), x + s * w / 2, s * (0.5 + h / 2)), s * 0.015, fill=WHITE)


DRAW = {"resto-plage": resto_plage, "resto-jardin": resto_jardin, "resto-terrasse": resto_terrasse,
        "bar-cocktails": bar_cocktails, "boite-de-nuit": boite_de_nuit, "supermarche": supermarche, "marche": marche,
        "vetements": vetements, "redbird": redbird, "gym": gym}
FROM_APP = {"cab": "tukki.png", "dlivr": "sahani.png"}


def companies():
    import xml.etree.ElementTree as ET
    root = ET.parse(os.path.join(ROOT, "data", "tuning", "stocks.xml")).getroot()
    return [(c.get("id"), c.get("color")) for c in root.iter("Company")]


def logo(cid, color, px=128):
    size = px * SS
    rgb = hexrgb(color)
    img = base(rgb, size)
    DRAW[cid](ImageDraw.Draw(img), size, rgb)
    return rounded(img, int(size * 0.24)).resize((px, px), Image.LANCZOS)


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    for cid, color in companies():
        if cid in FROM_APP:
            Image.open(os.path.join(APPS, FROM_APP[cid])).convert("RGBA").resize((128, 128), Image.LANCZOS).save(os.path.join(OUT, cid + ".png"))
        elif cid in DRAW:
            logo(cid, color).save(os.path.join(OUT, cid + ".png"))
        else:
            raise SystemExit(f"[logos] pas de dessin pour l'entreprise {cid} (tools/ui/build_company_logos.py)")
    print("[logos des entreprises] ->", OUT)
