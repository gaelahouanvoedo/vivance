"""Curseurs de souris d'AfriLife : python tools/ui/build_cursors.py

Dessine le jeu de curseurs du jeu (à la place des curseurs du système) dans le style de l'interface :
forme pleine en dégradé violet (accent #A77BC4), liseré crème, fin contour prune (#392C43) qui la détache de
n'importe quel fond (interface claire comme scène 3D), ombre portée douce.

Formes : la flèche, la main ouverte et la main qui pointe viennent de la police d'icônes Phosphor (cohérentes avec
les pictogrammes de l'interface) ; la barre de texte, le viseur, l'interdiction et les flèches de redimensionnement
sont tracées ici.

Sorties :
  assets/ui/cursors/<nom>_<taille>.png   32 px (échelle 100 %), 48 et 64 px (écrans à 150 % et 200 %)
  data/ui/cursors.xml                    fichier, point actif (hot spot) mesuré sur la forme, noms CSS servis
"""
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont
from scipy import ndimage

ROOT = os.path.normpath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "assets", "ui", "cursors")
XML = os.path.join(ROOT, "data", "ui", "cursors.xml")
FONT = os.path.join(ROOT, "assets", "fonts", "icons", "phosphor-fill.ttf")

BASE = 24              # taille du curseur à l'échelle 100 % (px), proche de la flèche de Windows
SIZES = (24, 36, 48)   # 100 %, 150 %, 200 %
DESIGN = 32            # grille de dessin des formes (coordonnées ci-dessous), mise à l'échelle de BASE
SS = 8                 # suréchantillonnage du dessin (bords lisses une fois réduits)

PLUM = (57, 44, 67)
CREAM = (255, 252, 248)
VIOLET_TOP = (198, 160, 224)
VIOLET_LOW = (138, 95, 174)
CORAL_TOP = (240, 150, 150)
CORAL_LOW = (201, 84, 92)

# Épaisseurs à l'échelle 100 % (px) : liseré crème, contour prune, ombre.
RING = 1.5
EDGE = 0.9
SHADOW_DY = 1.1
SHADOW_BLUR = 1.0


def glyph_mask(code, n, box, nudge=(0, 0)):
    """Masque d'un pictogramme Phosphor, mis à l'échelle pour tenir dans box (x0, y0, x1, y1) du canevas n x n."""
    font = ImageFont.truetype(FONT, n)
    probe = Image.new("L", (n * 2, n * 2), 0)
    ImageDraw.Draw(probe).text((n // 2, n // 2), chr(code), font=font, fill=255)
    tight = probe.crop(probe.getbbox())
    x0, y0, x1, y1 = box
    scale = min((x1 - x0) / tight.width, (y1 - y0) / tight.height)
    tight = tight.resize((max(1, round(tight.width * scale)), max(1, round(tight.height * scale))), Image.LANCZOS)
    mask = Image.new("L", (n, n), 0)
    mask.paste(tight, (x0 + nudge[0], y0 + nudge[1]))
    return mask


def drawn_mask(n, painter):
    mask = Image.new("L", (n, n), 0)
    painter(ImageDraw.Draw(mask), n)
    return mask


def ibeam(d, n):
    u = n / DESIGN
    cx = n / 2
    w = 1.6 * u
    d.rounded_rectangle((cx - w, 6 * u, cx + w, 26 * u), radius=w, fill=255)
    for y in (6 * u, 26 * u):  # empattements arrondis
        d.rounded_rectangle((cx - 5 * u, y - w, cx + 5 * u, y + w), radius=w, fill=255)


def crosshair(d, n):
    u = n / DESIGN
    c = n / 2
    w = 1.5 * u
    d.ellipse((c - 8 * u, c - 8 * u, c + 8 * u, c + 8 * u), outline=255, width=round(2.4 * u))
    for a, b in ((4 * u, 11 * u), (21 * u, 28 * u)):
        d.rounded_rectangle((c - w, a, c + w, b), radius=w, fill=255)
        d.rounded_rectangle((a, c - w, b, c + w), radius=w, fill=255)
    d.ellipse((c - 1.8 * u, c - 1.8 * u, c + 1.8 * u, c + 1.8 * u), fill=255)


def prohibit(d, n):
    u = n / DESIGN
    c = n / 2
    r = 11 * u
    d.ellipse((c - r, c - r, c + r, c + r), outline=255, width=round(3.6 * u))
    k = r * 0.68
    d.line((c - k, c + k, c + k, c - k), fill=255, width=round(3.6 * u))


def resize_diag(d, n):
    u = n / DESIGN
    a, b = 7 * u, 25 * u
    d.line((a + 3 * u, a + 3 * u, b - 3 * u, b - 3 * u), fill=255, width=round(3.2 * u))
    h = 7 * u
    d.polygon([(a, a), (a + h, a), (a, a + h)], fill=255)
    d.polygon([(b, b), (b - h, b), (b, b - h)], fill=255)


def move_arrows(d, n):
    u = n / DESIGN
    c = n / 2
    w = 1.6 * u
    d.rounded_rectangle((c - w, 7 * u, c + w, 25 * u), radius=w, fill=255)
    d.rounded_rectangle((7 * u, c - w, 25 * u, c + w), radius=w, fill=255)
    h = 5 * u
    for (tx, ty), (dx, dy) in (((c, 3 * u), (0, 1)), ((c, 29 * u), (0, -1)), ((3 * u, c), (1, 0)), ((29 * u, c), (-1, 0))):
        px, py = -dy, dx
        d.polygon([(tx, ty), (tx + dx * h + px * h, ty + dy * h + py * h), (tx + dx * h - px * h, ty + dy * h - py * h)], fill=255)


def dilate(mask, radius):
    """Dilatation ronde (distance euclidienne), en pixels du canevas."""
    inside = np.asarray(mask) > 127
    dist = ndimage.distance_transform_edt(~inside)
    soft = np.clip(radius + 0.5 - dist, 0.0, 1.0)  # bord légèrement adouci
    return Image.fromarray((np.maximum(soft, np.asarray(mask) / 255.0) * 255).astype(np.uint8), "L")


def gradient(n, top, low, mask):
    """Dégradé vertical limité au masque (de la hauteur de la forme seulement)."""
    box = mask.getbbox() or (0, 0, n, n)
    y = np.clip((np.arange(n) - box[1]) / max(1, box[3] - box[1]), 0.0, 1.0)[:, None]
    rgb = np.empty((n, n, 3), np.float32)
    for k in range(3):
        rgb[:, :, k] = top[k] + (low[k] - top[k]) * y
    img = Image.fromarray(rgb.astype(np.uint8), "RGB").convert("RGBA")
    img.putalpha(mask)
    return img


def solid(n, color, mask, alpha=1.0):
    img = Image.new("RGBA", (n, n), color + (0,))
    img.putalpha(mask.point(lambda v: round(v * alpha)))
    return img


def styled(shape, size, colors):
    """Forme -> curseur stylé à la taille voulue (dessiné en size * SS puis réduit)."""
    n = size * SS
    px = n / BASE  # un pixel « 100 % » dans le canevas (épaisseurs)
    mask = shape(n)
    ring = dilate(mask, RING * px)
    edge = dilate(mask, (RING + EDGE) * px)
    shadow = edge.filter(ImageFilter.GaussianBlur(SHADOW_BLUR * px))
    out = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    shifted = Image.new("L", (n, n), 0)
    shifted.paste(shadow, (round(0.4 * px), round(SHADOW_DY * px)))
    out.alpha_composite(solid(n, PLUM, shifted, 0.38))
    out.alpha_composite(solid(n, PLUM, edge, 0.9))
    out.alpha_composite(solid(n, CREAM, ring))
    out.alpha_composite(gradient(n, colors[0], colors[1], mask))
    return out.resize((size, size), Image.LANCZOS), mask


# Marge commune : place pour le liseré, le contour et l'ombre.
M = 3


def arrow(n):
    u = n / DESIGN
    return glyph_mask(0xE1DC, n, (round(M * u), round(M * u), round((DESIGN - 4) * u), round((DESIGN - 3) * u)))


def hand(code):
    def shape(n):
        u = n / DESIGN
        return glyph_mask(code, n, (round(M * u), round((M - 0.5) * u), round((DESIGN - M) * u), round((DESIGN - M) * u)))
    return shape


def drawn(painter):
    return lambda n: drawn_mask(n, painter)


def top_tip(mask):
    """Point actif d'une forme pointue : son pixel le plus haut (puis le plus à gauche)."""
    a = np.asarray(mask) > 127
    ys, xs = np.nonzero(a)
    y = ys.min()
    row = xs[ys == y]
    return float(row.min() + row.max()) / 2.0, float(y)


def top_left_tip(mask):
    a = np.asarray(mask) > 127
    ys, xs = np.nonzero(a)
    k = np.argmin(xs + ys)
    return float(xs[k]), float(ys[k])


def centre(mask):
    return mask.width / 2.0, mask.height / 2.0


# nom, forme, couleurs, point actif, noms CSS (propriété cursor des feuilles .rcss) servis par ce curseur
CURSORS = [
    ("arrow", arrow, (VIOLET_TOP, VIOLET_LOW), top_left_tip, ["default", "arrow", "auto"]),
    ("pointer", hand(0xE29A), (VIOLET_TOP, VIOLET_LOW), top_tip, ["pointer", "hand"]),
    ("grab", hand(0xE298), (VIOLET_TOP, VIOLET_LOW), centre, ["grab", "grabbing", "move"]),
    ("move", drawn(move_arrows), (VIOLET_TOP, VIOLET_LOW), centre, ["all-scroll"]),
    ("text", drawn(ibeam), (VIOLET_TOP, VIOLET_LOW), centre, ["text"]),
    ("cross", drawn(crosshair), (VIOLET_TOP, VIOLET_LOW), centre, ["crosshair", "cross"]),
    ("resize", drawn(resize_diag), (VIOLET_TOP, VIOLET_LOW), centre, ["resize", "nwse-resize"]),
    ("unavailable", drawn(prohibit), (CORAL_TOP, CORAL_LOW), centre, ["not-allowed", "unavailable", "no-drop"]),
]


def main():
    os.makedirs(OUT, exist_ok=True)
    lines = [
        '<?xml version="1.0" encoding="utf-8"?>',
        "<!--",
        "  Curseurs de souris du jeu (généré par tools/ui/build_cursors.py : ne pas modifier à la main).",
        "  file : images assets/ui/cursors/<file>_<taille>.png ; sizes : tailles fournies (la première : échelle 100 %,",
        "  les autres servent aux écrans à 150 % / 200 %) ; hot_x / hot_y : point actif à l'échelle 100 % (px) ;",
        "  names : valeurs de la propriété CSS « cursor » servies par ce curseur.",
        "-->",
        f'<Cursors base="{BASE}" fallback="arrow">',
    ]
    for name, shape, colors, hot, names in CURSORS:
        for size in SIZES:
            img, mask = styled(shape, size, colors)
            img.save(os.path.join(OUT, f"{name}_{size}.png"))
            if size == BASE:
                hx, hy = hot(mask)
                hx, hy = hx / SS, hy / SS
        lines.append(f'  <Cursor id="{name}" file="{name}" sizes="{" ".join(map(str, SIZES))}" '
                     f'hot_x="{hx:.1f}" hot_y="{hy:.1f}" names="{" ".join(names)}"/>')
    lines.append("</Cursors>")
    with open(XML, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print(f"{len(CURSORS)} curseurs -> {OUT}")


if __name__ == "__main__":
    main()
