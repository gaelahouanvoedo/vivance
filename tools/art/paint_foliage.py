"""Textures peintes de la végétation (feuillages, palmes, herbes, fleurs, écorces) pour les plantes de la ville et des
maisons (tools/blender/plantes.py). Style du jeu : aplats peints, nervures marquées, couleurs pastel ; transparence
découpée (le moteur dessine les feuillages en « découpe » : alpha net, pas de mélange).

  python tools/art/paint_foliage.py          -> assets/source/plantes/*.png

Planches produites (les cases sont lues par tools/blender/plantes.py : ATLAS) :
  feuillage.png  1024 × 512, 4 × 2 cases de 256 : manguier, neem, filao, flamboyant / jacaranda, haie, bougainvillier,
                 grande feuille tropicale
  herbes.png     1024 × 256, 4 cases : touffe d'herbe, oyat, fleurs des champs, gazon ras
  palme.png      512 × 256 : une palme de cocotier (rachis au milieu, base à gauche)
  ecorce.png     256 × 256 : écorce fibreuse (raccord dans les deux sens)
  stipe.png      256 × 256 : tronc de palmier en anneaux (raccord dans les deux sens)

Tout est tiré d'un hasard à graine fixe : relancer le script redonne exactement les mêmes images.
"""
import colorsys
import math
import os
import random

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(ROOT, "assets", "source", "plantes")
SS = 4          # suréchantillonnage (dessin à 4 fois la taille puis réduction : bords lisses)
CELL = 256


# ------------------------------------------------------------------------------------------------ couleurs
def hsv(h, s, v, a=255):
    r, g, b = colorsys.hsv_to_rgb((h % 360) / 360.0, max(0.0, min(1.0, s)), max(0.0, min(1.0, v)))
    return int(r * 255), int(g * 255), int(b * 255), a


def shade(color, k):
    """Assombrit (k < 1) ou éclaircit (k > 1) une couleur en gardant sa teinte."""
    r, g, b = (c / 255 for c in color[:3])
    h, s, v = colorsys.rgb_to_hsv(r, g, b)
    if k >= 1.0:
        s *= 1.0 - (k - 1.0) * 0.5
    return hsv(h * 360, s, v * k, color[3] if len(color) > 3 else 255)


def leaf_green(rng, depth=1.0, hue=(88, 112), sat=(0.42, 0.6), val=(0.5, 0.74)):
    """Vert de feuille ; depth < 1 pour les feuilles du cœur de la grappe (plus sombres, ombre portée peinte)."""
    return hsv(rng.uniform(*hue), rng.uniform(*sat), rng.uniform(*val) * depth)


# ------------------------------------------------------------------------------------------------ formes
def leaf_polygon(x, y, angle, length, width, tip=0.85, steps=12, droop=0.0):
    """Contour d'une feuille lancéolée : départ du pétiole en (x, y), axe selon angle (radians, 0 = droite, y vers
    le bas comme l'image), largeur maximale vers le premier tiers, pointe effilée. droop : courbure de l'axe."""
    ca, sa = math.cos(angle), math.sin(angle)
    left, right, axis = [], [], []
    for i in range(steps + 1):
        t = i / steps
        bend = droop * t * t * length
        ax, ay = x + ca * t * length - sa * bend, y + sa * t * length + ca * bend
        w = width * (math.sin(math.pi * t) ** 0.75) * (1.0 - 0.25 * t)
        nx, ny = -sa, ca
        left.append((ax + nx * w / 2, ay + ny * w / 2))
        right.append((ax - nx * w / 2, ay - ny * w / 2))
        axis.append((ax, ay))
    return left + right[::-1], axis


def draw_leaf(d, x, y, angle, length, width, color, droop=0.0, vein=True, veins=0):
    """Feuille peinte : aplat, moitié éclairée plus claire, nervure centrale (et nervures secondaires)."""
    poly, axis = leaf_polygon(x, y, angle, length, width, droop=droop)
    d.polygon(poly, fill=color)
    half = len(poly) // 2
    light = poly[:half] + axis[::-1]          # côté gauche plus clair (lumière venue d'en haut à gauche)
    d.polygon(light, fill=shade(color, 1.12))
    if vein:
        d.line(axis[:-1], fill=shade(color, 0.72), width=max(1, int(width * 0.08)))
    for k in range(veins):
        t = 0.18 + 0.68 * k / max(1, veins - 1)
        i = int(t * (len(axis) - 1))
        ax, ay = axis[i]
        w = width * (math.sin(math.pi * t) ** 0.75) * 0.45
        for side in (1, -1):
            a = angle + side * 1.0
            d.line([(ax, ay), (ax + math.cos(a) * w, ay + math.sin(a) * w)], fill=shade(color, 0.8),
                   width=max(1, int(width * 0.04)))


def draw_twig(d, points, width, color):
    for (x0, y0), (x1, y1) in zip(points, points[1:]):
        d.line([(x0, y0), (x1, y1)], fill=color, width=max(1, int(width)))
        r = width / 2
        d.ellipse([x1 - r, y1 - r, x1 + r, y1 + r], fill=color)


def twig_path(rng, x, y, angle, length, steps=6, wander=0.18):
    pts = [(x, y)]
    for _ in range(steps):
        angle += rng.uniform(-wander, wander)
        x += math.cos(angle) * length / steps
        y += math.sin(angle) * length / steps
        pts.append((x, y))
    return pts, angle


def blossom(d, x, y, r, color, petals=5, rng=None):
    """Fleur à pétales ronds et cœur jaune."""
    rot = rng.uniform(0, math.tau) if rng else 0.0
    for k in range(petals):
        a = rot + k * math.tau / petals
        px, py = x + math.cos(a) * r * 0.55, y + math.sin(a) * r * 0.55
        d.ellipse([px - r * 0.55, py - r * 0.55, px + r * 0.55, py + r * 0.55], fill=color)
        d.ellipse([px - r * 0.3, py - r * 0.3, px + r * 0.2, py + r * 0.2], fill=shade(color, 1.1))
    d.ellipse([x - r * 0.25, y - r * 0.25, x + r * 0.25, y + r * 0.25], fill=(246, 214, 110, 255))


# ------------------------------------------------------------------------------------------------ planche
class OffsetDraw:
    """Crayon décalé : le peintre dessine dans son carré, la toile a une marge tout autour (rien n'est coupé)."""

    def __init__(self, draw, ox, oy):
        self.draw, self.ox, self.oy = draw, ox, oy

    def _pts(self, pts):
        return [(x + self.ox, y + self.oy) for x, y in pts]

    def polygon(self, pts, **kw):
        self.draw.polygon(self._pts(pts), **kw)

    def line(self, pts, **kw):
        self.draw.line(self._pts(pts), **kw)

    def ellipse(self, box, **kw):
        x0, y0, x1, y1 = box
        self.draw.ellipse([x0 + self.ox, y0 + self.oy, x1 + self.ox, y1 + self.oy], **kw)


class Sheet:
    """Image RGBA dessinée en suréchantillonnage ; chaque case a son propre calque (cases indépendantes)."""

    def __init__(self, cols, rows, cell=CELL):
        self.cols, self.rows, self.cell = cols, rows, cell
        self.image = Image.new("RGBA", (cols * cell, rows * cell), (0, 0, 0, 0))

    def paint(self, col, row, painter, seed, anchor="bottom"):
        """Dessine une case. Le peintre travaille dans un carré de côté s (base des rameaux en bas au milieu) mais
        peut déborder : le dessin est ensuite recadré pour tenir entier dans la case, base en bas au milieu
        (anchor="bottom" : la plante part du bas de la carte) ou centré (anchor="center" : haies, massifs)."""
        size = self.cell * SS
        pad = size // 2
        layer = Image.new("RGBA", (size + 2 * pad, size + 2 * pad), (0, 0, 0, 0))
        painter(OffsetDraw(ImageDraw.Draw(layer), pad, pad), random.Random(seed), size)
        alpha = np.asarray(layer)[..., 3]
        ys, xs = np.nonzero(alpha > 8)
        margin = size * 0.01
        if anchor == "bottom":
            bx, by = pad + size * 0.5, pad + size
            half = max(bx - xs.min(), xs.max() - bx) + margin
            k = min(size * 0.5 / half, size / (by - ys.min() + margin), 1.0)
            box = (bx - size * 0.5 / k, by - size / k, bx + size * 0.5 / k, by)
        else:
            cx, cy = pad + size * 0.5, pad + size * 0.5
            half = max(cx - xs.min(), xs.max() - cx, cy - ys.min(), ys.max() - cy) + margin
            k = min(size * 0.5 / half, 1.0)
            box = (cx - size * 0.5 / k, cy - size * 0.5 / k, cx + size * 0.5 / k, cy + size * 0.5 / k)
        layer = layer.resize((self.cell, self.cell), Image.LANCZOS, box=box)
        self.image.alpha_composite(layer, (col * self.cell, row * self.cell))

    def save(self, name):
        os.makedirs(OUT, exist_ok=True)
        bleed(self.image).save(os.path.join(OUT, name), optimize=True)
        print("[Life Afri] texture :", os.path.join(OUT, name))


def bleed(image):
    """Couleurs prolongées sous les zones transparentes (sinon un liseré sombre apparaît au filtrage et dans les
    mipmaps) ; l'alpha est durci (découpe nette)."""
    rgba = np.asarray(image).astype(np.float32) / 255.0
    rgb, a = rgba[..., :3], rgba[..., 3:4]
    filled = rgb.copy()
    known = (a > 0.02).astype(np.float32)
    acc_rgb, acc_w = rgb * known, known.copy()
    for radius in (2, 4, 8, 16, 32, 64):
        blur_rgb = np.stack([np.asarray(Image.fromarray((acc_rgb[..., c] * 255).astype(np.uint8)).filter(
            ImageFilter.BoxBlur(radius))).astype(np.float32) / 255.0 for c in range(3)], axis=-1)
        blur_w = np.asarray(Image.fromarray((acc_w[..., 0] * 255).astype(np.uint8)).filter(
            ImageFilter.BoxBlur(radius))).astype(np.float32)[..., None] / 255.0
        fill = blur_rgb / np.maximum(blur_w, 1e-4)
        missing = (known < 0.5) & (blur_w > 1e-3)
        filled = np.where(missing, fill, filled)
        known = np.maximum(known, missing.astype(np.float32))
        acc_rgb, acc_w = filled * known, known
    # Bord adouci de la découpe conservé dans l'alpha (le moteur coupe à 0,5) ; couleur pleine dessous.
    out = np.concatenate([np.where(a > 0.02, rgb, filled), a], axis=-1)
    return Image.fromarray((np.clip(out, 0, 1) * 255).astype(np.uint8), "RGBA")


# ------------------------------------------------------------------------------------------------ feuillages
def p_mango(d, rng, s):
    """Manguier : grandes feuilles allongées, vert profond, en bouquets au bout de rameaux."""
    bark = (110, 82, 58, 255)
    tips = []
    for k in range(4):
        pts, a = twig_path(rng, s * 0.5, s * 0.98, -math.pi / 2 + (k - 1.5) * 0.42, s * rng.uniform(0.42, 0.56))
        draw_twig(d, pts, s * 0.012, bark)
        tips.append((pts, a))
    leaves = []
    for pts, a in tips:
        for i in range(2, len(pts)):
            for _ in range(3):
                x, y = pts[i]
                ang = a + rng.uniform(-1.3, 1.3)
                leaves.append((i / len(pts), x, y, ang))
        x, y = pts[-1]
        for k in range(7):  # rosette terminale
            leaves.append((1.0, x, y, a + (k - 3) * 0.45 + rng.uniform(-0.15, 0.15)))
    leaves.sort(key=lambda l: l[0])
    for depth, x, y, ang in leaves:
        L = s * rng.uniform(0.2, 0.28)
        draw_leaf(d, x, y, ang, L, L * rng.uniform(0.26, 0.32), leaf_green(rng, 0.72 + 0.3 * depth, (92, 108), (0.5, 0.64)),
                  droop=rng.uniform(-0.12, 0.12), veins=3)


def p_neem(d, rng, s):
    """Neem / arbre d'alignement : rameaux pennés, petites folioles dentelées, vert clair."""
    bark = (120, 92, 66, 255)
    for k in range(5):
        pts, a = twig_path(rng, s * 0.5, s * 0.97, -math.pi / 2 + (k - 2) * 0.36, s * rng.uniform(0.5, 0.62), 7, 0.12)
        draw_twig(d, pts, s * 0.008, bark)
        for i in range(1, len(pts)):
            x, y = pts[i]
            depth = i / len(pts)
            for side in (1, -1):
                ang = a + side * rng.uniform(0.7, 1.1)
                L = s * rng.uniform(0.1, 0.14) * (1.1 - 0.4 * depth)
                draw_leaf(d, x, y, ang, L, L * 0.34, leaf_green(rng, 0.78 + 0.28 * depth, (84, 104), (0.42, 0.56), (0.58, 0.8)),
                          droop=0.15 * side, veins=0)
        x, y = pts[-1]
        draw_leaf(d, x, y, a, s * 0.1, s * 0.035, leaf_green(rng, 1.0, (84, 100)), veins=0)


def p_filao(d, rng, s):
    """Filao (casuarina, arbre des côtes) : rameaux fins et retombants comme des aiguilles."""
    for k in range(70):
        x = s * rng.uniform(0.12, 0.88)
        y = s * rng.uniform(0.06, 0.4)
        length = s * rng.uniform(0.35, 0.6)
        col = leaf_green(rng, rng.uniform(0.7, 1.0), (96, 120), (0.38, 0.5), (0.45, 0.66))
        pts = []
        sway = rng.uniform(-0.25, 0.25)
        for i in range(10):
            t = i / 9
            pts.append((x + sway * t * t * length + math.sin(t * 3 + k) * s * 0.01, y + t * length))
        d.line(pts, fill=col, width=max(2, int(s * 0.007)))
        for i in range(1, 9, 2):  # petites articulations plus claires
            px, py = pts[i]
            d.line([(px, py), (px + s * 0.012, py + s * 0.02)], fill=shade(col, 1.15), width=max(1, int(s * 0.004)))


def _feathery(d, rng, s, flowers, flower_colors, petals=5, hue=(84, 104)):
    """Feuillage finement composé (flamboyant, jacaranda) avec bouquets de fleurs au-dessus."""
    bark = (110, 84, 60, 255)
    branches = []
    for k in range(5):
        pts, a = twig_path(rng, s * 0.5, s * 0.98, -math.pi / 2 + (k - 2) * 0.4, s * rng.uniform(0.45, 0.6), 6, 0.15)
        draw_twig(d, pts, s * 0.009, bark)
        branches.append((pts, a))
    for pts, a in branches:
        for i in range(1, len(pts)):
            x, y = pts[i]
            for side in (1, -1):
                ang = a + side * rng.uniform(0.8, 1.3)
                rx, ry = x + math.cos(ang) * s * 0.06, y + math.sin(ang) * s * 0.06
                d.line([(x, y), (rx, ry)], fill=shade(leaf_green(rng), 0.8), width=max(1, int(s * 0.004)))
                for j in range(6):
                    t = (j + 1) / 7
                    lx, ly = x + (rx - x) * t, y + (ry - y) * t
                    for side2 in (1, -1):
                        draw_leaf(d, lx, ly, ang + side2 * 1.2, s * 0.035, s * 0.014, leaf_green(rng, 0.8 + 0.2 * t, hue),
                                  vein=False)
    for _ in range(flowers):
        pts, _a = rng.choice(branches)
        x, y = pts[rng.randint(2, len(pts) - 1)]
        x += rng.uniform(-s * 0.06, s * 0.06)
        y += rng.uniform(-s * 0.06, s * 0.03)
        for _ in range(rng.randint(3, 6)):
            blossom(d, x + rng.uniform(-s * 0.04, s * 0.04), y + rng.uniform(-s * 0.04, s * 0.04), s * rng.uniform(0.022, 0.032),
                    rng.choice(flower_colors), petals, rng)


def p_flamboyant(d, rng, s):
    _feathery(d, rng, s, 22, [(226, 92, 64, 255), (240, 120, 70, 255), (214, 70, 58, 255), (246, 150, 84, 255)])


def p_jacaranda(d, rng, s):
    _feathery(d, rng, s, 28, [(170, 130, 210, 255), (190, 155, 225, 255), (150, 112, 196, 255)], petals=4, hue=(90, 110))


def p_hedge(d, rng, s):
    """Haie / buisson taillé : petites feuilles serrées, masse presque pleine aux bords dentelés."""
    cx, cy, R = s * 0.5, s * 0.5, s * 0.47
    d.ellipse([cx - R * 0.8, cy - R * 0.8, cx + R * 0.8, cy + R * 0.8], fill=leaf_green(rng, 0.55, (92, 108), (0.5, 0.6)))
    for k in range(520):
        r = R * math.sqrt(rng.random())
        a = rng.uniform(0, math.tau)
        x, y = cx + math.cos(a) * r, cy + math.sin(a) * r
        depth = 0.62 + 0.42 * (1 - r / R) * 0.3 + 0.38 * (1 - (y / s))
        L = s * rng.uniform(0.07, 0.1)
        draw_leaf(d, x, y, a + rng.uniform(-0.6, 0.6), L, L * 0.5, leaf_green(rng, min(1.05, depth), (90, 110), (0.44, 0.58)),
                  vein=rng.random() < 0.5)


def p_bougainvillea(d, rng, s):
    """Bougainvillier / massif fleuri : feuillage serré constellé de bractées roses et magenta."""
    p_hedge(d, rng, s)
    cx, cy, R = s * 0.5, s * 0.5, s * 0.44
    colors = [(226, 102, 168, 255), (240, 140, 190, 255), (206, 80, 150, 255), (246, 170, 200, 255)]
    for _ in range(46):
        r = R * math.sqrt(rng.random())
        a = rng.uniform(0, math.tau)
        x, y = cx + math.cos(a) * r, cy + math.sin(a) * r
        col = rng.choice(colors)
        for k in range(3):  # trois bractées en triangle
            b = a + k * math.tau / 3 + rng.uniform(-0.2, 0.2)
            draw_leaf(d, x, y, b, s * 0.045, s * 0.04, col, vein=False)
        d.ellipse([x - s * 0.006, y - s * 0.006, x + s * 0.006, y + s * 0.006], fill=(250, 236, 200, 255))


def p_tropical(d, rng, s):
    """Grande feuille tropicale (bananier, arbre du voyageur, philodendron) : limbe large, nervures parallèles."""
    color = (96, 160, 82, 255)
    x, y = s * 0.5, s * 0.99
    poly, axis = leaf_polygon(x, y, -math.pi / 2, s * 0.96, s * 0.5, droop=0.04)
    d.polygon(poly, fill=color)
    half = len(poly) // 2
    d.polygon(poly[:half] + axis[::-1], fill=shade(color, 1.14))
    for i in range(2, len(axis) - 1):
        ax, ay = axis[i]
        t = i / (len(axis) - 1)
        w = s * 0.5 * (math.sin(math.pi * t) ** 0.75) * (1.0 - 0.25 * t) * 0.5
        for side in (1, -1):
            d.line([(ax, ay), (ax + side * w * 0.97, ay - w * 0.35)], fill=shade(color, 0.86), width=max(1, int(s * 0.004)))
    # déchirures naturelles du limbe (bananier)
    for _ in range(5):
        i = rng.randint(3, len(axis) - 3)
        ax, ay = axis[i]
        side = rng.choice((1, -1))
        d.line([(ax + side * s * 0.06, ay), (ax + side * s * 0.3, ay - s * 0.1)], fill=(0, 0, 0, 0), width=max(2, int(s * 0.006)))
    d.line(axis, fill=(186, 200, 120, 255), width=max(2, int(s * 0.014)))


# ------------------------------------------------------------------------------------------------ herbes
def _blades(d, rng, s, count, height, colors, spread=0.42, width=0.022, curl=0.3):
    base_x = s * 0.5
    for k in range(count):
        x0 = base_x + rng.uniform(-s * 0.12, s * 0.12)
        ang = -math.pi / 2 + rng.uniform(-spread, spread)
        h = s * height * rng.uniform(0.55, 1.0)
        w = s * width * rng.uniform(0.7, 1.2)
        bend = rng.uniform(-curl, curl)
        left, right = [], []
        for i in range(9):
            t = i / 8
            a = ang + bend * t
            px = x0 + math.cos(ang) * h * t + math.cos(a) * h * 0.1 * t * t
            py = s * 0.995 + math.sin(ang) * h * t
            hw = w * (1 - t) ** 0.8 / 2
            left.append((px - hw, py))
            right.append((px + hw, py))
        col = rng.choice(colors)
        d.polygon(left + right[::-1], fill=col)
        d.line([((l[0] + r[0]) / 2, l[1]) for l, r in zip(left[:6], right[:6])], fill=shade(col, 1.15), width=1)


def p_grass(d, rng, s):
    _blades(d, rng, s, 60, 0.95, [leaf_green(rng, 1.0, (80, 100), (0.4, 0.55), (0.55, 0.78)) for _ in range(6)])


def p_dune(d, rng, s):
    _blades(d, rng, s, 46, 0.98, [hsv(rng.uniform(52, 72), rng.uniform(0.25, 0.4), rng.uniform(0.62, 0.8)) for _ in range(5)],
            spread=0.5, width=0.014, curl=0.5)


def p_wildflowers(d, rng, s):
    _blades(d, rng, s, 26, 0.6, [leaf_green(rng, 1.0, (84, 100)) for _ in range(4)])
    colors = [(242, 167, 195, 255), (246, 215, 118, 255), (255, 248, 238, 255), (195, 163, 222, 255), (244, 165, 140, 255)]
    for k in range(9):
        x = s * rng.uniform(0.2, 0.8)
        top = s * rng.uniform(0.1, 0.45)
        d.line([(s * 0.5 + (x - s * 0.5) * 0.3, s), (x, top)], fill=(104, 150, 80, 255), width=max(2, int(s * 0.006)))
        blossom(d, x, top, s * rng.uniform(0.04, 0.06), rng.choice(colors), rng.choice((5, 6)), rng)


def p_lawn(d, rng, s):
    """Gazon ras : rangée de brins sur toute la largeur (cartes posées au ras du sol)."""
    for k in range(140):
        x0 = s * rng.uniform(0.02, 0.98)
        h = s * rng.uniform(0.35, 0.9)
        w = s * rng.uniform(0.012, 0.022)
        lean = rng.uniform(-0.2, 0.2)
        col = leaf_green(rng, 1.0, (82, 100), (0.42, 0.56), (0.5, 0.72))
        d.polygon([(x0 - w, s), (x0 + w, s), (x0 + lean * h, s - h)], fill=col)


# ------------------------------------------------------------------------------------------------ palme
def paint_palm(seed=7):
    """Palme de cocotier : rachis horizontal (base à gauche), folioles fines inclinées vers la pointe des deux côtés."""
    w, h = 512 * SS, 256 * SS
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    rng = random.Random(seed)
    cy = h * 0.5
    n = 58
    for side in (-1, 1):
        for k in range(n):
            t = 0.06 + 0.92 * k / n
            x = w * t
            length = h * 0.48 * (math.sin(math.pi * min(1.0, t * 1.15)) ** 0.6) * rng.uniform(0.88, 1.0)
            ang = side * (math.pi / 2 - 0.75) + rng.uniform(-0.06, 0.06)  # vers la pointe et vers le bord
            col = leaf_green(rng, 0.9 + 0.12 * (1 - t), (84, 104), (0.42, 0.58), (0.5, 0.72))
            draw_leaf(d, x, cy, ang, length, h * 0.035, col, droop=side * 0.08, vein=True)
    d.line([(0, cy), (w, cy)], fill=(170, 176, 104, 255), width=int(h * 0.022))
    img = img.resize((512, 256), Image.LANCZOS)
    os.makedirs(OUT, exist_ok=True)
    bleed(img).save(os.path.join(OUT, "palme.png"), optimize=True)
    print("[Life Afri] texture :", os.path.join(OUT, "palme.png"))


# ------------------------------------------------------------------------------------------------ écorces
def periodic_noise(rng, size, scales):
    """Bruit lisse qui se raccorde sur les bords (somme d'ondes entières)."""
    y, x = np.mgrid[0:size, 0:size] / size
    out = np.zeros((size, size), np.float32)
    for fx, fy, amp in scales:
        for _ in range(4):
            px, py = rng.uniform(0, math.tau), rng.uniform(0, math.tau)
            kx, ky = rng.randint(1, fx), rng.randint(0, fy)
            out += amp * np.sin(math.tau * (kx * x + ky * y) + px) * np.cos(math.tau * ky * y + py)
    return out


def paint_bark(seed=11):
    """Écorce : fibres verticales, fissures sombres, reflets clairs (teintée par le matériau)."""
    rng = random.Random(seed)
    size = 256
    fibres = periodic_noise(rng, size, [(24, 1, 1.0), (48, 2, 0.6), (8, 1, 0.8)])
    blotch = periodic_noise(rng, size, [(3, 3, 1.0), (6, 6, 0.5)])
    v = 0.62 + 0.12 * np.tanh(fibres) + 0.06 * blotch
    cracks = np.clip((np.abs(np.sin(fibres * 2.2)) < 0.12).astype(np.float32), 0, 1)
    v = v - cracks * 0.22
    base = np.array([168, 128, 96], np.float32) / 255
    rgb = np.clip(base[None, None, :] * v[..., None] * 1.35, 0, 1)
    Image.fromarray((rgb * 255).astype(np.uint8), "RGB").save(os.path.join(OUT, "ecorce.png"), optimize=True)
    print("[Life Afri] texture :", os.path.join(OUT, "ecorce.png"))


def paint_stipe(seed=13):
    """Stipe de palmier : anneaux (cicatrices des palmes tombées) tous les quarts de la case, grain vertical."""
    rng = random.Random(seed)
    size = 256
    y, x = np.mgrid[0:size, 0:size] / size
    rings = np.abs(np.sin(math.pi * 4 * (y + 0.02 * np.sin(math.tau * x))))
    grain = periodic_noise(rng, size, [(32, 1, 0.5), (12, 1, 0.5)])
    v = 0.72 + 0.1 * np.tanh(grain) - 0.28 * (rings < 0.18)
    v = v + 0.08 * (rings > 0.85)
    base = np.array([176, 150, 120], np.float32) / 255
    rgb = np.clip(base[None, None, :] * v[..., None] * 1.3, 0, 1)
    Image.fromarray((rgb * 255).astype(np.uint8), "RGB").save(os.path.join(OUT, "stipe.png"), optimize=True)
    print("[Life Afri] texture :", os.path.join(OUT, "stipe.png"))


def main():
    foliage = Sheet(4, 2)
    for i, painter in enumerate((p_mango, p_neem, p_filao, p_flamboyant, p_jacaranda, p_hedge, p_bougainvillea, p_tropical)):
        foliage.paint(i % 4, i // 4, painter, 100 + i, "center" if painter in (p_hedge, p_bougainvillea, p_filao) else "bottom")
    foliage.save("feuillage.png")
    grass = Sheet(4, 1)
    for i, painter in enumerate((p_grass, p_dune, p_wildflowers, p_lawn)):
        grass.paint(i, 0, painter, 200 + i)
    grass.save("herbes.png")
    paint_palm()
    paint_bark()
    paint_stipe()


if __name__ == "__main__":
    main()
