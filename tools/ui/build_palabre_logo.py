"""Logo de Palabre, le réseau social du jeu : le « p bulle » (choix du joueur, 26 novembre 2026). Un p minuscule dont la
panse est une bulle de discussion et dont le jambage se termine en pointe de bulle, courbée vers la gauche. Blanc sur un
carré arrondi en dégradé corail. Une seule géométrie (repère 256 x 256) sert au SVG de référence et aux PNG
(suréchantillonnés 4x puis réduits) : aucune police ni image externe.

    python tools/ui/build_palabre_logo.py

Sorties :
  assets/ui/apps/palabre.png        icône d'appli 256 px (carré arrondi, dégradé, p blanc)
  assets/ui/apps/palabre-mark.png   le p seul, blanc sur transparent, 128 px (sur fond corail)
  assets/ui/branding/palabre.svg    dessin de référence (noir, contre-forme en vrai trou)
"""
import os

from PIL import Image, ImageDraw, ImageFilter

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(ROOT, "assets", "ui", "apps")
BRAND = os.path.join(ROOT, "assets", "ui", "branding")
SS = 4  # suréchantillonnage

TOP = (255, 154, 98)      # haut du dégradé (abricot)
BOTTOM = (226, 86, 72)    # bas du dégradé (corail profond)

# ---------------------------------------------------------------- géométrie (repère 256, centrée optiquement)
DX, DY = -12, -10                     # recentrage : boîte englobante 68..212 x 40..230 -> centre un peu au-dessus
BOWL = (140 + DX, 112 + DY, 72)       # panse : centre, rayon
COUNTER = (140 + DX, 112 + DY, 26)    # contre-forme (trou)
STEM_X0, STEM_X1 = 68 + DX, 106 + DX  # jambage, tangent à gauche de la panse


def _quad(p0, p1, p2, n=24):
    return [((1 - t) ** 2 * p0[0] + 2 * (1 - t) * t * p1[0] + t * t * p2[0],
             (1 - t) ** 2 * p0[1] + 2 * (1 - t) * t * p1[1] + t * t * p2[1]) for t in (i / n for i in range(1, n + 1))]


def stem_points():
    """Jambage : descend droit puis se termine en pointe de bulle courbée vers la gauche."""
    y0 = BOWL[1]
    pts = [(STEM_X0, y0), (STEM_X1, y0), (STEM_X1, 188 + DY)]
    pts += _quad((STEM_X1, 188 + DY), (STEM_X1, 216 + DY), (STEM_X0 - 4, 230 + DY))
    pts += _quad((STEM_X0 - 4, 230 + DY), (STEM_X0, 214 + DY), (STEM_X0, 194 + DY))
    return pts


def svg():
    bx, by, br = BOWL
    cx, cy, cr = COUNTER
    circle = lambda x, y, r: f"M {x - r} {y} A {r} {r} 0 1 0 {x + r} {y} A {r} {r} 0 1 0 {x - r} {y} Z"
    y0 = BOWL[1]
    stem = (f"M {STEM_X0} {y0} H {STEM_X1} V {188 + DY} Q {STEM_X1} {216 + DY} {STEM_X0 - 4} {230 + DY} "
            f"Q {STEM_X0} {214 + DY} {STEM_X0} {194 + DY} Z")
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 256 256" width="256" height="256">\n'
            "  <title>Palabre</title>\n"
            f'  <path d="{circle(bx, by, br)} {circle(cx, cy, cr)}" fill="#000" fill-rule="evenodd"/>\n'
            f'  <path d="{stem}" fill="#000"/>\n'
            "</svg>\n")


def draw_mark(size, scale, offset=(0.0, 0.0)):
    """Masque L du p (255 = encre) dans une image de `size` px ; `scale` px par unité du repère 256."""
    m = Image.new("L", (size, size), 0)
    d = ImageDraw.Draw(m)
    ox, oy = offset
    tr = lambda x, y: (ox + x * scale, oy + y * scale)
    bx, by, br = BOWL
    d.ellipse((*tr(bx - br, by - br), *tr(bx + br, by + br)), fill=255)
    d.polygon([tr(x, y) for x, y in stem_points()], fill=255)
    cx, cy, cr = COUNTER
    d.ellipse((*tr(cx - cr, cy - cr), *tr(cx + cr, cy + cr)), fill=0)
    return m


def gradient(size):
    img = Image.new("RGBA", (size, size))
    px = img.load()
    for y in range(size):
        for x in range(size):
            t = min(1.0, max(0.0, (0.75 * y + 0.25 * x) / size))   # diagonale douce
            px[x, y] = tuple(int(TOP[i] + (BOTTOM[i] - TOP[i]) * t) for i in range(3)) + (255,)
    return img


def rounded_mask(size, radius):
    m = Image.new("L", (size, size), 0)
    ImageDraw.Draw(m).rounded_rectangle((0, 0, size - 1, size - 1), radius, fill=255)
    return m


def icon(px=256):
    size = px * SS
    img = gradient(size)
    shine = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    ImageDraw.Draw(shine).ellipse((-size * 0.3, -size * 0.75, size * 1.3, size * 0.38), fill=(255, 255, 255, 30))
    img = Image.alpha_composite(img, shine.filter(ImageFilter.GaussianBlur(size * 0.03)))
    # le p occupe ~62 % de l'icône, centré
    k = 0.62 * size / 256
    off = ((size - 256 * k) / 2, (size - 256 * k) / 2)
    ink = draw_mark(size, k, off)
    white = Image.new("RGBA", (size, size), (255, 255, 255, 255))
    img = Image.composite(white, img, ink)
    out = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    out.paste(img, (0, 0), rounded_mask(size, int(size * 0.225)))
    return out.resize((px, px), Image.LANCZOS)


def mark(px=128):
    """Le p seul, blanc, contre-forme transparente : se pose sur le bandeau corail de l'appli."""
    size = px * SS
    k = 0.86 * size / 256
    off = ((size - 256 * k) / 2, (size - 256 * k) / 2)
    img = Image.new("RGBA", (size, size), (255, 255, 255, 0))
    img.putalpha(draw_mark(size, k, off))
    return img.resize((px, px), Image.LANCZOS)


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    os.makedirs(BRAND, exist_ok=True)
    icon().save(os.path.join(OUT, "palabre.png"))
    mark().save(os.path.join(OUT, "palabre-mark.png"))
    with open(os.path.join(BRAND, "palabre.svg"), "w", encoding="utf-8") as f:
        f.write(svg())
    print("[Palabre] logo ->", OUT)
