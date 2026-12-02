"""Logos des applis de marque du téléphone, dessinés en vectoriel (suréchantillonnés 4x puis réduits, sans police ni image
externe) :

  kazi.png         Jobly, le réseau professionnel (appli Emploi ; fichier de l'ancien nom Kazi) : « j étoile », j blanc
                   dont le point est une étoile dorée, carré arrondi bleu.
  ecole.png / college.png (et -mark)  appli École (crayon, orange) et appli Collège (pile de livres, bleu).
  universite.png   appli Université : toque blanche et pompon doré, carré arrondi bordeaux.
  (blason de l'Université Atlantique de Lilas-sur-Mer : livre ouvert doré, soleil levant sur deux vagues)
  universite-crest.png  le blason seul sur fond transparent (en-têtes, bannières).
  hazina.png       Monéo, la banque de Lilas-sur-Mer (appli Banque ; fichier de l'ancien nom Hazina) : « deux pièces »,
                   grande pièce blanche et petite pièce dorée devant, carré arrondi émeraude ; SVG de référence
                   assets/ui/branding/moneo.svg.
  hazina-mark.png  les deux pièces dorées seules sur fond transparent (en-tête, carte bancaire).
  sahani.png       Dlivr, la livraison de repas et de courses (fichier de l'ancien nom Sahani) : « D rapide », D blanc
                   traversé de trois traits de vitesse, orange.
  biashara.png     Biashara, la gestion de son entreprise (« affaires » en swahili) : barres et flèche dorée, bleu nuit.
  utajiri.png      Fortunes, le classement des fortunes : diamant taillé doré, facettes découpées, carré arrondi noir.
  vitalis.png      Vitalis, l'appli Santé (entreprise de santé de la ville) : feuille blanche dont la nervure est le pouls, vert d'eau.
  crushy.png       Crushy, l'appli de rencontres : deux cœurs qui se chevauchent, rose corail.
  logeo.png        Logéo, l'appli Immobilier : maison blanche et clé dorée, bleu.

    python tools/ui/build_app_logos.py
"""
import math
import os

from PIL import Image, ImageDraw, ImageFilter

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(ROOT, "assets", "ui", "apps")
SS = 4


def gradient(size, top, bottom):
    img = Image.new("RGBA", (size, size))
    px = img.load()
    for y in range(size):
        for x in range(size):
            t = min(1.0, max(0.0, (0.75 * y + 0.25 * x) / size))
            px[x, y] = tuple(int(top[i] + (bottom[i] - top[i]) * t) for i in range(3)) + (255,)
    return img


def rounded(img, radius):
    size = img.size[0]
    m = Image.new("L", (size, size), 0)
    ImageDraw.Draw(m).rounded_rectangle((0, 0, size - 1, size - 1), radius, fill=255)
    out = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    out.paste(img, (0, 0), m)
    return out


def shine(img):
    size = img.size[0]
    s = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    ImageDraw.Draw(s).ellipse((-size * 0.3, -size * 0.75, size * 1.3, size * 0.38), fill=(255, 255, 255, 30))
    return Image.alpha_composite(img, s.filter(ImageFilter.GaussianBlur(size * 0.03)))


def soft_shadow(img, draw_fn, offset, color):
    size = img.size[0]
    sh = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    draw_fn(ImageDraw.Draw(sh), offset, color)
    return Image.alpha_composite(img, sh.filter(ImageFilter.GaussianBlur(size * 0.022)))


# ------------------------------------------------------------------ Marques dessinées dans un repère 256 x 256
class Mark:
    """Masque L d'une marque : coordonnées du repère 256, mise à l'échelle et centrage dans une image de `size` px.
    Les formes s'ajoutent (encre 255) ou se découpent (`cut=True`, vrais trous)."""

    def __init__(self, size, scale, dx=0.0, dy=0.0):
        self.size, self.k = size, scale * size / 256
        self.ox = (size - 256 * self.k) / 2 + dx * self.k
        self.oy = (size - 256 * self.k) / 2 + dy * self.k
        self.mask = Image.new("L", (size, size), 0)
        self.d = ImageDraw.Draw(self.mask)

    def p(self, x, y):
        return (self.ox + x * self.k, self.oy + y * self.k)

    def disc(self, x, y, r, cut=False):
        (x0, y0), (x1, y1) = self.p(x - r, y - r), self.p(x + r, y + r)
        self.d.ellipse((x0, y0, x1, y1), fill=0 if cut else 255)

    def poly(self, pts, cut=False):
        self.d.polygon([self.p(x, y) for x, y in pts], fill=0 if cut else 255)

    def rrect(self, x, y, w, h, r, cut=False):
        (x0, y0), (x1, y1) = self.p(x, y), self.p(x + w, y + h)
        self.d.rounded_rectangle((x0, y0, x1, y1), r * self.k, fill=0 if cut else 255)

    def stroke(self, pts, w, cut=False):
        """Trait épais à bouts et jonctions ronds le long d'une suite de points."""
        q = [self.p(x, y) for x, y in pts]
        width = max(1, int(round(w * self.k)))
        for p0, p1 in zip(q, q[1:]):
            self.d.line((p0, p1), fill=0 if cut else 255, width=width)
        for x, y in pts:                                              # jonctions et bouts ronds
            self.disc(x, y, w / 2, cut)

    def ring_arc(self, cx, cy, r, w, a0, a1, cut=False):
        ro = r + w / 2
        (x0, y0), (x1, y1) = self.p(cx - ro, cy - ro), self.p(cx + ro, cy + ro)
        self.d.arc((x0, y0, x1, y1), a0, a1, fill=0 if cut else 255, width=max(1, int(round(w * self.k))))


def quad(p0, p1, p2, n=32):
    """Points d'une courbe de Bézier quadratique (p0 exclu)."""
    return [((1 - t) ** 2 * p0[0] + 2 * (1 - t) * t * p1[0] + t * t * p2[0],
             (1 - t) ** 2 * p0[1] + 2 * (1 - t) * t * p1[1] + t * t * p2[1]) for t in (i / n for i in range(1, n + 1))]


def star_points(cx, cy, r, inner=0.45):
    return [(cx + (r if i % 2 == 0 else r * inner) * math.cos(math.radians(-90 + i * 36)),
             cy + (r if i % 2 == 0 else r * inner) * math.sin(math.radians(-90 + i * 36))) for i in range(10)]


def paint(img, mask, color):
    return Image.composite(Image.new("RGBA", img.size, tuple(color) + (255,)), img, mask)

def rrect_points(x, y, w, h, r, n=8):
    """Contour d'un rectangle arrondi (pour le faire tourner)."""
    pts = []
    for cx, cy, a0 in ((x + w - r, y + r, -90), (x + w - r, y + h - r, 0), (x + r, y + h - r, 90), (x + r, y + r, 180)):
        pts += [(cx + r * math.cos(math.radians(a0 + 90 * i / n)), cy + r * math.sin(math.radians(a0 + 90 * i / n)))
                for i in range(n + 1)]
    return pts


def rotated(pts, deg, cx=128, cy=128):
    a = math.radians(deg)
    c, s_ = math.cos(a), math.sin(a)
    return [(cx + (x - cx) * c - (y - cy) * s_, cy + (x - cx) * s_ + (y - cy) * c) for x, y in pts]


def cubic(p0, p1, p2, p3, n=32):
    """Points d'une courbe de Bézier cubique (p0 exclu)."""
    out = []
    for i in range(1, n + 1):
        t = i / n
        u = 1 - t
        out.append((u ** 3 * p0[0] + 3 * u * u * t * p1[0] + 3 * u * t * t * p2[0] + t ** 3 * p3[0],
                    u ** 3 * p0[1] + 3 * u * u * t * p1[1] + 3 * u * t * t * p2[1] + t ** 3 * p3[1]))
    return out



# ------------------------------------------------------------------ Kazi
KAZI_TOP = (58, 140, 232)
KAZI_BOTTOM = (22, 76, 160)


JOBLY_STAR = (255, 212, 92)


def jobly_marks(size, scale):
    """Jobly « j étoile » (choix du joueur, 26 novembre 2026) : un j dont le point est une étoile, le talent repéré.
    Renvoie (j blanc, étoile dorée)."""
    j = Mark(size, scale, dx=8, dy=-8)
    j.stroke([(140, 116), (140, 178)] + quad((140, 178), (140, 214), (96, 210)), 38)
    st = Mark(size, scale, dx=8, dy=-8)
    pts = star_points(140, 64, 32)
    st.poly(pts)
    st.stroke(pts + [pts[0]], 6)                                  # pointes adoucies
    return j.mask, st.mask


def kazi(px=256):
    """Icône de Jobly (fichier kazi.png gardé) : j blanc, étoile dorée, carré arrondi bleu."""
    size = px * SS
    img = shine(gradient(size, KAZI_TOP, KAZI_BOTTOM))
    j, st = jobly_marks(size, 0.78)
    img = paint(paint(img, j, (255, 255, 255)), st, JOBLY_STAR)
    return rounded(img, int(size * 0.225)).resize((px, px), Image.LANCZOS)


# ------------------------------------------------------------------ Université Atlantique
BORDEAUX = (122, 36, 51)
BORDEAUX_DARK = (86, 22, 36)
GOLD = (226, 184, 90)
GOLD_LIGHT = (246, 216, 140)


def shield(cx, top, w, h):
    """Contour d'écu : haut droit aux coins arrondis, flancs droits puis pointe en ogive."""
    pts = []
    r = w * 0.08
    for i in range(9):                                                     # coin haut gauche
        a = math.pi + i * (math.pi / 2) / 8
        pts.append((cx - w / 2 + r + r * math.cos(a), top + r + r * math.sin(a)))
    for i in range(9):                                                     # coin haut droit
        a = 1.5 * math.pi + i * (math.pi / 2) / 8
        pts.append((cx + w / 2 - r + r * math.cos(a), top + r + r * math.sin(a)))
    side = top + h * 0.5
    for i in range(25):                                                    # flanc droit jusqu'à la pointe
        t = i / 24
        x = cx + w / 2 * math.cos(t * math.pi / 2) ** 0.9
        y = side + (top + h - side) * math.sin(t * math.pi / 2)
        pts.append((x, y))
    for i in range(1, 25):
        t = 1 - i / 24
        x = cx - w / 2 * math.cos(t * math.pi / 2) ** 0.9
        y = side + (top + h - side) * math.sin(t * math.pi / 2)
        pts.append((x, y))
    return pts


def crest_into(img, cx, top, w, h):
    draw = ImageDraw.Draw(img)
    draw.polygon(shield(cx, top, w, h), fill=GOLD + (255,))                       # liseré doré
    inner = shield(cx, top + w * 0.045, w * 0.9, h - w * 0.075)
    draw.polygon(inner, fill=BORDEAUX + (255,))
    # Soleil levant (demi-disque et rayons) au-dessus de l'horizon
    hz = top + h * 0.47
    sr = w * 0.15
    for k in range(9):
        a = math.pi + (k + 0.5) * math.pi / 9
        x0, y0 = cx + math.cos(a) * sr * 1.25, hz + math.sin(a) * sr * 1.25
        x1, y1 = cx + math.cos(a) * sr * 1.85, hz + math.sin(a) * sr * 1.85
        draw.line((x0, y0, x1, y1), fill=GOLD_LIGHT + (255,), width=int(w * 0.03))
    draw.pieslice((cx - sr, hz - sr, cx + sr, hz + sr), 180, 360, fill=GOLD_LIGHT + (255,))
    # Deux vagues (l'océan)
    for j, yy in enumerate((hz + w * 0.035, hz + w * 0.1)):
        pts = []
        for i in range(41):
            t = i / 40
            x = cx - w * 0.33 + t * w * 0.66
            pts.append((x, yy + math.sin(t * math.pi * 4) * w * 0.018))
        draw.line(pts, fill=(GOLD if j else GOLD_LIGHT) + (255,), width=int(w * 0.026), joint="curve")
    # Livre ouvert
    by = top + h * 0.64
    bw, bh = w * 0.27, w * 0.17
    for sx in (-1, 1):
        page = [(cx, by + bh * 0.12), (cx + sx * bw, by - bh * 0.12), (cx + sx * bw, by + bh * 0.82), (cx, by + bh)]
        draw.polygon(page, fill=GOLD + (255,))
        for k in range(3):                                                         # lignes de texte
            yk = by + bh * (0.25 + 0.2 * k)
            draw.line((cx + sx * bw * 0.18, yk + bh * 0.02, cx + sx * bw * 0.8, yk - bh * 0.08), fill=BORDEAUX_DARK + (255,), width=int(w * 0.014))
    draw.line((cx, by + bh * 0.1, cx, by + bh), fill=BORDEAUX_DARK + (255,), width=int(w * 0.016))
    return img


UNI_TOP = (154, 47, 69)
UNI_BOTTOM = (110, 26, 44)
UNI_GOLD = (242, 201, 106)


def universite(px=256):
    """Icône de l'appli Université : « toque » (choix du joueur, 27 novembre 2026), toque blanche des diplômés et pompon
    doré sur carré arrondi bordeaux. Le blason (crest) reste celui des en-têtes."""
    size = px * SS
    img = shine(gradient(size, UNI_TOP, UNI_BOTTOM))
    cap = Mark(size, 0.78, dy=8)
    cap.poly([(128, 48), (220, 92), (128, 136), (36, 92)])
    cap.poly([(72, 120), (72, 168)] + cubic((72, 168), (96, 192), (160, 192), (184, 168)) + [(184, 120), (128, 148)])
    tassel = Mark(size, 0.78, dy=8)
    tassel.stroke([(196, 104), (196, 160)], 8)
    tassel.disc(196, 168, 12)
    img = paint(paint(img, cap.mask, (255, 255, 255)), tassel.mask, UNI_GOLD)
    return rounded(img, int(size * 0.225)).resize((px, px), Image.LANCZOS)


def crest(px=160):
    size = px * SS
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    w, h = size * 0.8, size * 0.96
    crest_into(img, size * 0.5, size * 0.02, w, h)
    return img.resize((px, px), Image.LANCZOS)


# ------------------------------------------------------------------ École et Collège de Lilas-sur-Mer
ECOLE_TOP = (250, 186, 80)
ECOLE_BOTTOM = (214, 118, 26)
COLLEGE_TOP = (76, 140, 226)
COLLEGE_BOTTOM = (34, 82, 160)


ECOLE_BROWN = (122, 58, 16)
COLLEGE_GOLD = (255, 212, 92)


def ecole_marks(size, scale):
    """École « crayon » (choix du joueur, 27 novembre 2026) : un crayon taillé en diagonale. Renvoie (bois, gomme et mine)."""
    body, accent = Mark(size, scale), Mark(size, scale)
    body.poly(rotated([(108, 60), (148, 60), (148, 176), (108, 176)], 45))
    body.poly(rotated([(108, 176), (148, 176), (128, 214)], 45))
    accent.poly(rotated(rrect_points(108, 36, 40, 28, 9), 45))
    accent.poly(rotated([(121, 200), (135, 200), (128, 214)], 45))
    return body.mask, accent.mask


def college_marks(size, scale):
    """Collège « livres » (choix du joueur, 27 novembre 2026) : une pile de manuels, le dernier en or, la tranche
    marquée d'une ligne. Renvoie (livres blancs, livre doré)."""
    books, gold = Mark(size, scale, dy=-14), Mark(size, scale, dy=-14)
    books.rrect(48, 168, 156, 36, 8)
    books.rrect(64, 124, 140, 36, 8)
    books.rrect(60, 178, 132, 6, 3, cut=True)
    books.rrect(76, 134, 116, 6, 3, cut=True)
    gold.rrect(56, 80, 144, 36, 8)
    gold.rrect(68, 90, 120, 6, 3, cut=True)
    return books.mask, gold.mask


def _school_icon(px, plain, top, bottom, marks, accent):
    """Icône sur dégradé, ou (plain) la marque seule pour l'en-tête : dessin couleur du fond, accent gardé."""
    size = px * SS
    ink, acc = marks(size, 0.86 if plain else 0.78)
    if plain:
        img = paint(paint(Image.new("RGBA", (size, size), (0, 0, 0, 0)), ink, bottom), acc, accent)
        alpha = Image.composite(Image.new("L", (size, size), 255), Image.new("L", (size, size), 0),
                                Image.composite(Image.new("L", (size, size), 255), ink, acc))
        img.putalpha(alpha)
        return img.resize((px, px), Image.LANCZOS)
    img = paint(paint(shine(gradient(size, top, bottom)), ink, (255, 255, 255)), acc, accent)
    return rounded(img, int(size * 0.225)).resize((px, px), Image.LANCZOS)


def ecole(px=256, plain=False):
    """École de Lilas-sur-Mer : crayon blanc, gomme et mine brunes, orange du car scolaire ; plain : la marque seule."""
    return _school_icon(px, plain, ECOLE_TOP, ECOLE_BOTTOM, ecole_marks, ECOLE_BROWN)


def college(px=256, plain=False):
    """Collège de Lilas-sur-Mer : pile de livres blancs, le dernier doré, bleu ; plain : la marque seule."""
    return _school_icon(px, plain, COLLEGE_TOP, COLLEGE_BOTTOM, college_marks, COLLEGE_GOLD)


# ------------------------------------------------------------------ Blink (néobanque) et Store
BLINK_INK = (14, 14, 18)
BLINK_LIME = (198, 255, 61)


def blink(px=256, plain=False):
    """Blink, la néobanque : « b éclair », un b minuscule lime dont la panse est traversée d'un éclair noir, carré
    noir ; plain : la marque seule (en-tête)."""
    size = px * SS
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0)) if plain else shine(gradient(size, (34, 34, 42), BLINK_INK))
    d = ImageDraw.Draw(img)
    lime = BLINK_LIME + (255,)
    stem = size * 0.11
    x0, top, bottom = size * 0.3, size * 0.2, size * 0.78
    d.rounded_rectangle((x0, top, x0 + stem, bottom), stem / 2, fill=lime)                     # fût
    r = size * 0.2
    cx, cy = x0 + stem / 2 + r * 0.75, bottom - r
    d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=lime)                                     # panse
    hole = (0, 0, 0, 0) if plain else BLINK_INK + (255,)
    bolt = [(cx + r * 0.15, cy - r * 0.62), (cx - r * 0.32, cy + r * 0.08), (cx - r * 0.02, cy + r * 0.08),
            (cx - r * 0.18, cy + r * 0.62), (cx + r * 0.34, cy - r * 0.12), (cx + r * 0.04, cy - r * 0.12)]
    if plain:
        m = Image.new("L", (size, size), 0)
        ImageDraw.Draw(m).polygon(bolt, fill=255)
        img.putalpha(Image.composite(Image.new("L", (size, size), 0), img.getchannel("A"), m))
        return img.resize((px, px), Image.LANCZOS)
    d.polygon(bolt, fill=hole)
    return rounded(img, int(size * 0.225)).resize((px, px), Image.LANCZOS)


def store(px=256):
    """Store du téléphone : sac de courses blanc à anses, triangle « lecture » en dégradé, carré bleu vers vert."""
    size = px * SS
    img = shine(gradient(size, (64, 140, 255), (40, 200, 150)))
    d = ImageDraw.Draw(img)
    d.rounded_rectangle((size * 0.24, size * 0.34, size * 0.76, size * 0.8), size * 0.06, fill=(255, 255, 255, 255))
    d.arc((size * 0.36, size * 0.18, size * 0.64, size * 0.5), 180, 360, fill=(255, 255, 255, 255), width=int(size * 0.045))
    cx, cy, t = size * 0.51, size * 0.57, size * 0.11
    d.polygon([(cx - t * 0.7, cy - t), (cx - t * 0.7, cy + t), (cx + t, cy)], fill=(48, 170, 200, 255))
    return rounded(img, int(size * 0.225)).resize((px, px), Image.LANCZOS)


# ------------------------------------------------------------------ AutoRent (voitures)
def autorent(px=256):
    """AutoRent, le showroom de voitures : « A route », un A ambre dont l'intérieur est une route qui file vers
    l'horizon (traits blancs au milieu), carré noir."""
    size = px * SS
    img = shine(gradient(size, (40, 42, 50), (12, 13, 17)))
    d = ImageDraw.Draw(img)
    amber = (245, 184, 61, 255)
    apex, base_y = (size * 0.5, size * 0.2), size * 0.8
    w = size * 0.075
    for sx in (-1, 1):   # jambages
        foot = (size * (0.5 + sx * 0.3), base_y)
        d.line((apex, foot), fill=amber, width=int(w * 2))
        d.ellipse((foot[0] - w, foot[1] - w, foot[0] + w, foot[1] + w), fill=amber)
    d.ellipse((apex[0] - w, apex[1] - w, apex[0] + w, apex[1] + w), fill=amber)
    for k, (y0, y1) in enumerate(((0.44, 0.5), (0.56, 0.64), (0.7, 0.8))):   # pointillés de la route, de plus en plus larges
        t = 0.012 + 0.008 * k
        d.polygon([(size * (0.5 - t), size * y0), (size * (0.5 + t), size * y0), (size * (0.5 + t * 1.4), size * y1),
                   (size * (0.5 - t * 1.4), size * y1)], fill=(255, 255, 255, 255))
    return rounded(img, int(size * 0.225)).resize((px, px), Image.LANCZOS)


# ------------------------------------------------------------------ eGov et Nomad
def egov(px=256):
    """eGov, le portail des démarches : édifice public blanc (fronton, trois colonnes, socle) et coche verte, sur un
    carré bleu institutionnel."""
    size = px * SS
    img = shine(gradient(size, (24, 104, 178), (9, 62, 112)))
    d = ImageDraw.Draw(img)
    white = (255, 255, 255, 255)
    d.polygon([(size * 0.2, size * 0.36), (size * 0.5, size * 0.18), (size * 0.8, size * 0.36)], fill=white)       # fronton
    d.rectangle((size * 0.22, size * 0.38, size * 0.78, size * 0.42), fill=white)
    for k in range(3):                                                                                           # colonnes
        x = size * (0.29 + 0.21 * k)
        d.rectangle((x - size * 0.035, size * 0.44, x + size * 0.035, size * 0.68), fill=white)
    d.rectangle((size * 0.18, size * 0.7, size * 0.82, size * 0.76), fill=white)                                   # socle
    cx, cy, r = size * 0.74, size * 0.74, size * 0.13
    d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=(46, 160, 100, 255))
    d.line([(cx - r * 0.45, cy), (cx - r * 0.1, cy + r * 0.38), (cx + r * 0.5, cy - r * 0.38)], fill=white, width=int(size * 0.035), joint="curve")
    return rounded(img, int(size * 0.225)).resize((px, px), Image.LANCZOS)


def nomad(px=256):
    """Nomad, l'immobilier : un N blanc sous un toit doré (on change de maison comme on voyage), carré turquoise."""
    size = px * SS
    img = shine(gradient(size, (42, 170, 160), (20, 110, 120)))
    d = ImageDraw.Draw(img)
    white = (255, 255, 255, 255)
    w = int(size * 0.085)
    x0, x1, top, bottom = size * 0.3, size * 0.7, size * 0.42, size * 0.78
    d.line([(x0, bottom), (x0, top), (x1, bottom), (x1, top)], fill=white, width=w, joint="curve")
    d.line([(x0 - size * 0.1, top - size * 0.02), (size * 0.5, top - size * 0.17), (x1 + size * 0.1, top - size * 0.02)], fill=(250, 210, 90, 255),
           width=int(size * 0.06), joint="curve")                                                                   # toit doré au-dessus du N
    return rounded(img, int(size * 0.225)).resize((px, px), Image.LANCZOS)


# ------------------------------------------------------------------ Hazina (banque)
HAZINA_TOP = (28, 150, 104)
HAZINA_BOTTOM = (8, 82, 58)
HAZINA_GOLD = (232, 190, 96)
HAZINA_GOLD_LIGHT = (250, 224, 150)


# Monéo « deux pièces » (choix du joueur, 26 novembre 2026) : une petite pièce dorée posée devant une grande, séparées
# par un jour (vrai trou) : l'argent qui grandit. Repère 256 x 256, centré optiquement.
MONEO_BIG = (147, 112, 70)      # grande pièce : centre, rayon
MONEO_SMALL = (87, 166, 48)     # petite pièce, devant
MONEO_GAP = 12                  # jour entre les deux pièces


def moneo_masks(size, scale):
    """Masques L (grande pièce découpée du jour, petite pièce) ; `scale` px par unité du repère 256, centré."""
    off = (size - 256 * scale) / 2
    tr = lambda v: off + v * scale
    def disc(cx, cy, r):
        m = Image.new("L", (size, size), 0)
        ImageDraw.Draw(m).ellipse((tr(cx - r), tr(cy - r), tr(cx + r), tr(cy + r)), fill=255)
        return m
    bx, by, br = MONEO_BIG
    sx, sy, sr = MONEO_SMALL
    big = disc(bx, by, br)
    big.paste(0, (0, 0), disc(sx, sy, sr + MONEO_GAP))
    return big, disc(sx, sy, sr)


def moneo_svg():
    bx, by, br = MONEO_BIG
    sx, sy, sr = MONEO_SMALL
    c = lambda x, y, r: f"M {x - r} {y} A {r} {r} 0 1 0 {x + r} {y} A {r} {r} 0 1 0 {x - r} {y} Z"
    g = sr + MONEO_GAP
    lines = ["<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 256 256' width='256' height='256'>",
             "  <title>Monéo</title>",
             f"  <clipPath id='jour'><path d='M 0 0 H 256 V 256 H 0 Z {c(sx, sy, g)}' clip-rule='evenodd'/></clipPath>",
             f"  <path d='{c(bx, by, br)}' fill='#000' clip-path='url(#jour)'/>",
             f"  <path d='{c(sx, sy, sr)}' fill='#000'/>",
             "</svg>"]
    return chr(10).join(lines) + chr(10)


def hazina(px=256):
    """Icône de Monéo (fichier hazina.png gardé) : pièces blanche et dorée sur carré arrondi émeraude."""
    size = px * SS
    img = shine(gradient(size, HAZINA_TOP, HAZINA_BOTTOM))
    big, small = moneo_masks(size, 0.66 * size / 256)
    img = Image.composite(Image.new("RGBA", (size, size), (255, 255, 255, 255)), img, big)
    img = Image.composite(Image.new("RGBA", (size, size), HAZINA_GOLD + (255,)), img, small)
    return rounded(img, int(size * 0.225)).resize((px, px), Image.LANCZOS)


def hazina_mark(px=128):
    """Les deux pièces seules, dorées sur transparent (en-tête, carte bancaire)."""
    size = px * SS
    big, small = moneo_masks(size, 0.92 * size / 256)
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    img = Image.composite(Image.new("RGBA", (size, size), HAZINA_GOLD_LIGHT + (255,)), img, big)
    img = Image.composite(Image.new("RGBA", (size, size), HAZINA_GOLD + (255,)), img, small)
    return img.resize((px, px), Image.LANCZOS)


# ------------------------------------------------------------------ Tukki (courses en VTC)
TUKKI_BG_TOP = (40, 42, 48)
TUKKI_BG_BOTTOM = (18, 19, 23)
TUKKI_YELLOW = (255, 198, 41)


# Cab « C route » (choix du joueur, 26 novembre 2026) : le C de Cab est une route jaune, sa ligne médiane en
# pointillés découpée en vrais trous. Repère 256 x 256 : arc de rayon 68, largeur 48, ouvert à droite.
CAB_ROAD = (128, 128, 68, 48, 45, 315)        # centre, rayon, largeur, angles de début et de fin (sens horaire)
CAB_DASH = (6, 16, 12, 52, 308)               # largeur, tiret, espace (le long de l'arc), angles des pointillés


def cab_dashes():
    """Angles (début, fin) de chaque tiret de la ligne médiane."""
    _, _, r, _, _, _ = CAB_ROAD
    _, dash, gap, a0, a1 = CAB_DASH
    deg = 180.0 / (math.pi * r)
    out, a = [], a0
    while a < a1:
        out.append((a, min(a1, a + dash * deg)))
        a += (dash + gap) * deg
    return out


def cab_mask(size, scale):
    """Masque L de la route (255 = encre), pointillés découpés ; `scale` px par unité du repère, centré."""
    off = (size - 256 * scale) / 2
    tr = lambda v: off + v * scale
    cx, cy, r, w, a0, a1 = CAB_ROAD
    m = Image.new("L", (size, size), 0)
    d = ImageDraw.Draw(m)
    ro = r + w / 2
    d.arc((tr(cx - ro), tr(cy - ro), tr(cx + ro), tr(cy + ro)), a0, a1, fill=255, width=int(round(w * scale)))
    for ang in (a0, a1):                                                             # bouts arrondis
        ex, ey = cx + r * math.cos(math.radians(ang)), cy + r * math.sin(math.radians(ang))
        d.ellipse((tr(ex - w / 2), tr(ey - w / 2), tr(ex + w / 2), tr(ey + w / 2)), fill=255)
    dw = CAB_DASH[0]
    rd = r + dw / 2
    for s0, s1 in cab_dashes():
        d.arc((tr(cx - rd), tr(cy - rd), tr(cx + rd), tr(cy + rd)), s0, s1, fill=0, width=max(1, int(round(dw * scale))))
    return m


def cab_svg():
    cx, cy, r, w, a0, a1 = CAB_ROAD
    p = lambda ang, rr: (cx + rr * math.cos(math.radians(ang)), cy + rr * math.sin(math.radians(ang)))
    (x0, y0), (x1, y1) = p(a0, r), p(a1, r)
    road = f"M {x0:.2f} {y0:.2f} A {r} {r} 0 1 1 {x1:.2f} {y1:.2f}"
    dashes = []
    for s0, s1 in cab_dashes():
        (u0, v0), (u1, v1) = p(s0, r), p(s1, r)
        dashes.append(f"M {u0:.2f} {v0:.2f} A {r} {r} 0 0 1 {u1:.2f} {v1:.2f}")
    lines = ["<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 256 256' width='256' height='256'>",
             "  <title>Cab</title>",
             "  <mask id='ligne'><rect width='256' height='256' fill='#fff'/>"
             f"<path d='{' '.join(dashes)}' fill='none' stroke='#000' stroke-width='{CAB_DASH[0]}'/></mask>",
             f"  <path d='{road}' fill='none' stroke='#000' stroke-width='{w}' stroke-linecap='round' mask='url(#ligne)'/>",
             "</svg>"]
    return chr(10).join(lines) + chr(10)


def tukki(px=256):
    """Icône de Cab (fichier tukki.png gardé) : le C route jaune sur carré arrondi noir."""
    size = px * SS
    img = shine(gradient(size, TUKKI_BG_TOP, TUKKI_BG_BOTTOM))
    img = Image.composite(Image.new("RGBA", (size, size), TUKKI_YELLOW + (255,)), img, cab_mask(size, 0.78 * size / 256))
    return rounded(img, int(size * 0.225)).resize((px, px), Image.LANCZOS)


# ------------------------------------------------------------------ Sahani (livraison de repas et de courses)
SAHANI_TOP = (255, 128, 64)
SAHANI_BOTTOM = (214, 56, 30)


def dlivr_mark(size, scale):
    """Dlivr « D rapide » (choix du joueur, 26 novembre 2026) : un D plein traversé de trois traits de vitesse
    (vrais trous) qui l'ouvrent par la gauche."""
    m = Mark(size, scale, dx=-15)
    m.poly([(76, 54), (136, 54)] + [(136 + 74 * math.sin(math.radians(t)), 128 - 74 * math.cos(math.radians(t)))
                                     for t in range(0, 181, 3)] + [(136, 202), (76, 202)])
    for y, w in ((92, 40), (123, 52), (154, 40)):
        m.rrect(60, y, w + 10, 10, 5, cut=True)
    return m.mask


def sahani(px=256):
    """Icône de Dlivr (fichier sahani.png gardé) : D blanc rayé de vitesse, carré arrondi orange."""
    size = px * SS
    img = shine(gradient(size, SAHANI_TOP, SAHANI_BOTTOM))
    img = paint(img, dlivr_mark(size, 0.78), (255, 255, 255))
    return rounded(img, int(size * 0.225)).resize((px, px), Image.LANCZOS)


# ------------------------------------------------------------------ Biashara (gestion d'entreprise)
BIASHARA_TOP = (44, 70, 170)
BIASHARA_BOTTOM = (16, 30, 92)
BIASHARA_GOLD = (240, 190, 80)


def biashara(px=256):
    """Biashara (« affaires » en swahili) : trois barres montantes blanches et une flèche dorée, carré arrondi bleu nuit."""
    size = px * SS
    img = shine(gradient(size, BIASHARA_TOP, BIASHARA_BOTTOM))
    base = size * 0.76
    bars = [(0.24, 0.20), (0.43, 0.32), (0.62, 0.46)]
    img = soft_shadow(img, lambda d, o, c: [d.rounded_rectangle((size * x, base - size * h + o, size * (x + 0.14), base + o), size * 0.025, fill=c)
                                          for x, h in bars], size * 0.025, (0, 0, 40, 110))
    draw = ImageDraw.Draw(img)
    for x, h in bars:
        draw.rounded_rectangle((size * x, base - size * h, size * (x + 0.14), base), size * 0.025, fill=(255, 255, 255, 255))
    # Flèche dorée qui monte au-dessus des barres.
    pts = [(size * 0.2, size * 0.5), (size * 0.42, size * 0.36), (size * 0.56, size * 0.42), (size * 0.76, size * 0.22)]
    draw.line(pts, fill=BIASHARA_GOLD + (255,), width=int(size * 0.045), joint="curve")
    tip = (size * 0.84, size * 0.15)
    draw.polygon([tip, (tip[0] - size * 0.15, tip[1] + size * 0.02), (tip[0] - size * 0.02, tip[1] + size * 0.15)], fill=BIASHARA_GOLD + (255,))
    return rounded(img, int(size * 0.225)).resize((px, px), Image.LANCZOS)


# ------------------------------------------------------------------ Utajiri
UTAJIRI_TOP = (34, 34, 38)
UTAJIRI_BOTTOM = (8, 8, 10)
UTAJIRI_GOLD = (214, 171, 82)


FORTUNES_GOLD = (232, 190, 96)
FORTUNES_STONE = [(74, 76), (182, 76), (216, 118), (128, 218), (40, 118)]          # repère 256
FORTUNES_FACETS = [[(40, 118), (216, 118)],                                         # rondiste
                   [(100, 76), (86, 118), (128, 214), (170, 118), (156, 76)],        # facettes du pavillon
                   [(86, 118), (128, 76), (170, 118)]]                              # facettes de la couronne


def utajiri(px=256):
    """Fortunes (fichier utajiri.png gardé) : « diamant » (choix du joueur, 27 novembre 2026), diamant taillé doré, ses
    facettes découpées en vrais trous, sur carré arrondi noir."""
    size = px * SS
    img = shine(gradient(size, UTAJIRI_TOP, UTAJIRI_BOTTOM))
    m = Mark(size, 0.78, dy=-19)
    m.poly(FORTUNES_STONE)
    for f in FORTUNES_FACETS:
        m.stroke(f, 6, cut=True)
    img = paint(img, m.mask, FORTUNES_GOLD)
    return rounded(img, int(size * 0.225)).resize((px, px), Image.LANCZOS)


# ------------------------------------------------------------------ Aprentoo (e-learning)
APRENTOO_TOP = (52, 200, 160)
APRENTOO_BOTTOM = (22, 140, 150)
APRENTOO_ORANGE = (255, 184, 64)


def aprentoo(px=256, plain=False):
    """Aprentoo, cours en ligne : bouton lecture blanc (une leçon vidéo) coiffé d'une toque de diplômé orange, sur un
    carré arrondi vert d'eau ; plain : la marque seule sur transparent (en-tête de l'appli)."""
    size = px * SS
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0)) if plain else shine(gradient(size, APRENTOO_TOP, APRENTOO_BOTTOM))
    draw = ImageDraw.Draw(img)
    cx, cy, r = size * 0.5, size * 0.56, size * 0.25
    disc = (255, 255, 255, 255) if not plain else APRENTOO_TOP + (255,)
    draw.ellipse((cx - r, cy - r, cx + r, cy + r), fill=disc)
    tri = APRENTOO_BOTTOM + (255,) if not plain else (255, 255, 255, 255)
    draw.polygon([(cx - r * 0.32, cy - r * 0.45), (cx - r * 0.32, cy + r * 0.45), (cx + r * 0.5, cy)], fill=tri)
    # Toque : losange (plateau) posé sur le haut du disque, calotte dessous, gland qui pend.
    tx, ty = cx + r * 0.25, cy - r * 0.95
    w, h = size * 0.24, size * 0.085
    draw.polygon([(tx - w, ty), (tx, ty - h), (tx + w, ty), (tx, ty + h)], fill=APRENTOO_ORANGE + (255,))
    draw.rectangle((tx - w * 0.5, ty + h * 0.2, tx + w * 0.5, ty + h * 1.15), fill=(230, 150, 40, 255))
    draw.line((tx + w * 0.62, ty + h * 0.1, tx + w * 0.62, ty + h * 1.9), fill=APRENTOO_ORANGE + (255,), width=int(size * 0.014))
    draw.ellipse((tx + w * 0.62 - size * 0.018, ty + h * 1.9 - size * 0.018, tx + w * 0.62 + size * 0.018, ty + h * 1.9 + size * 0.018),
                 fill=APRENTOO_ORANGE + (255,))
    if plain:
        return img.resize((px, px), Image.LANCZOS)
    return rounded(img, int(size * 0.225)).resize((px, px), Image.LANCZOS)


# ------------------------------------------------------------------ Vitalis, Crushy, Logéo
def heart(draw, cx, cy, w, fill):
    """Cœur : deux disques et un triangle arrondi vers le bas."""
    r = w * 0.27
    draw.ellipse((cx - w * 0.5, cy - r * 1.6, cx - w * 0.5 + 2 * r, cy + r * 0.4), fill=fill)
    draw.ellipse((cx + w * 0.5 - 2 * r, cy - r * 1.6, cx + w * 0.5, cy + r * 0.4), fill=fill)
    draw.polygon([(cx - w * 0.49, cy - r * 0.35), (cx + w * 0.49, cy - r * 0.35), (cx, cy + w * 0.55)], fill=fill)


def arc_points(cx, cy, r, a0, a1, n=40):
    """Points d'un arc de cercle (degrés, sens de l'image)."""
    return [(cx + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)), cy + r * math.sin(math.radians(a0 + (a1 - a0) * i / n)))
            for i in range(n + 1)]


def leaf_points(cx, cy, h, w):
    """Feuille (amande verticale) de hauteur h et de largeur w : deux arcs de cercle."""
    r = (h * h / 4 + w * w / 4) / w
    a = math.degrees(math.asin((h / 2) / r))
    return arc_points(cx + r - w / 2, cy, r, 180 - a, 180 + a) + arc_points(cx - r + w / 2, cy, r, -a, a)


def vitalis(px=256):
    """Vitalis (santé) : « feuille pouls » (choix du joueur, 27 novembre 2026, tour 5 piste C), feuille blanche dont la
    nervure découpée est le tracé du pouls (la santé au naturel), carré arrondi vert d'eau."""
    size = px * SS
    img = shine(gradient(size, (64, 200, 170), (20, 132, 120)))
    m = Mark(size, 0.84)
    m.poly(leaf_points(128, 128, 200, 120))
    m.stroke([(128, 44), (128, 104), (112, 128), (146, 152), (128, 170), (128, 212)], 12, cut=True)
    img = paint(img, m.mask, (255, 255, 255))
    return rounded(img, int(size * 0.225)).resize((px, px), Image.LANCZOS)


def crushy(px=256):
    """Crushy (rencontres) : deux cœurs qui se chevauchent, blanc et rose pâle, dégradé corail."""
    size = px * SS
    img = shine(gradient(size, (255, 128, 150), (226, 64, 110)))
    draw = ImageDraw.Draw(img)
    heart(draw, size * 0.42, size * 0.5, size * 0.42, (255, 214, 226, 255))
    heart(draw, size * 0.58, size * 0.47, size * 0.44, (255, 255, 255, 255))
    return rounded(img, int(size * 0.225)).resize((px, px), Image.LANCZOS)


def logeo(px=256):
    """Logéo (immobilier) : maison blanche à toit pointu et clé dorée devant la porte, dégradé bleu."""
    size = px * SS
    img = shine(gradient(size, (76, 150, 232), (30, 88, 180)))
    draw = ImageDraw.Draw(img)
    white = (255, 255, 255, 255)
    draw.polygon([(size * 0.5, size * 0.2), (size * 0.8, size * 0.47), (size * 0.2, size * 0.47)], fill=white)
    draw.rectangle((size * 0.28, size * 0.44, size * 0.72, size * 0.76), fill=white)
    gold = (242, 192, 76, 255)
    draw.ellipse((size * 0.4, size * 0.5, size * 0.54, size * 0.64), fill=gold)
    draw.ellipse((size * 0.445, size * 0.545, size * 0.495, size * 0.595), fill=white)
    draw.rectangle((size * 0.52, size * 0.555, size * 0.68, size * 0.585), fill=gold)
    draw.rectangle((size * 0.62, size * 0.585, size * 0.645, size * 0.63), fill=gold)
    return rounded(img, int(size * 0.225)).resize((px, px), Image.LANCZOS)


# ------------------------------------------------------------------ Agora (journal de la ville)
def agora(px=256):
    """Agora, le journal de Lilas-sur-Mer : une page de journal blanche, légèrement inclinée, bandeau de titre corail,
    une photo et des colonnes de texte, sur un carré bleu encre."""
    size = px * SS
    img = shine(gradient(size, (44, 62, 92), (20, 30, 48)))
    page = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    d = ImageDraw.Draw(page)
    white, ink, coral = (255, 255, 255, 255), (54, 66, 88, 255), (239, 108, 88, 255)
    x0, y0, x1, y1 = size * 0.22, size * 0.2, size * 0.78, size * 0.8
    d.rounded_rectangle((x0, y0, x1, y1), size * 0.035, fill=white)
    d.rounded_rectangle((x0 + size * 0.05, y0 + size * 0.05, x1 - size * 0.05, y0 + size * 0.15), size * 0.02, fill=coral)  # titre
    d.rounded_rectangle((x0 + size * 0.05, y0 + size * 0.2, x0 + size * 0.27, y0 + size * 0.37), size * 0.015, fill=(150, 176, 214, 255))  # photo
    for k in range(4):   # lignes à côté de la photo
        y = y0 + size * (0.21 + 0.045 * k)
        d.rounded_rectangle((x0 + size * 0.31, y, x1 - size * 0.05, y + size * 0.022), size * 0.011, fill=ink)
    for col in range(2):  # deux colonnes en bas
        cx0 = x0 + size * (0.05 + 0.245 * col)
        for k in range(4):
            y = y0 + size * (0.42 + 0.045 * k)
            d.rounded_rectangle((cx0, y, cx0 + size * 0.2, y + size * 0.022), size * 0.011, fill=ink)
    page = page.rotate(-6, resample=Image.BICUBIC, center=(size / 2, size / 2))
    img.alpha_composite(page)
    return rounded(img, int(size * 0.225)).resize((px, px), Image.LANCZOS)


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    tukki().save(os.path.join(OUT, "tukki.png"))
    with open(os.path.join(ROOT, "assets", "ui", "branding", "cab.svg"), "w", encoding="utf-8") as f:
        f.write(cab_svg())
    kazi().save(os.path.join(OUT, "kazi.png"))
    universite().save(os.path.join(OUT, "universite.png"))
    crest().save(os.path.join(OUT, "universite-crest.png"))
    egov().save(os.path.join(OUT, "egov.png"))
    agora().save(os.path.join(OUT, "agora.png"))
    nomad().save(os.path.join(OUT, "nomad.png"))
    autorent().save(os.path.join(OUT, "autorent.png"))
    blink().save(os.path.join(OUT, "blink.png"))
    blink(160, plain=True).save(os.path.join(OUT, "blink-mark.png"))
    store().save(os.path.join(OUT, "store.png"))
    ecole().save(os.path.join(OUT, "ecole.png"))
    ecole(160, plain=True).save(os.path.join(OUT, "ecole-mark.png"))
    college().save(os.path.join(OUT, "college.png"))
    college(160, plain=True).save(os.path.join(OUT, "college-mark.png"))
    hazina().save(os.path.join(OUT, "hazina.png"))
    hazina_mark().save(os.path.join(OUT, "hazina-mark.png"))
    os.makedirs(os.path.join(ROOT, "assets", "ui", "branding"), exist_ok=True)
    with open(os.path.join(ROOT, "assets", "ui", "branding", "moneo.svg"), "w", encoding="utf-8") as f:
        f.write(moneo_svg())
    sahani().save(os.path.join(OUT, "sahani.png"))
    biashara().save(os.path.join(OUT, "biashara.png"))
    utajiri().save(os.path.join(OUT, "utajiri.png"))
    aprentoo().save(os.path.join(OUT, "aprentoo.png"))
    aprentoo(160, plain=True).save(os.path.join(OUT, "aprentoo-mark.png"))
    vitalis().save(os.path.join(OUT, "vitalis.png"))
    crushy().save(os.path.join(OUT, "crushy.png"))
    logeo().save(os.path.join(OUT, "logeo.png"))
    print("[logos] ->", OUT)
