"""Ajoute le symbole de la monnaie du jeu, l'ance (₳, U+20B3), aux polices Nunito de l'interface : le « A » de chaque
graisse, traversé de deux barres horizontales (un peu plus larges que la lettre), comme un symbole monétaire.

    python tools/ui/add_currency_glyph.py
"""
import glob
import os

from fontTools.pens.recordingPen import DecomposingRecordingPen
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.ttLib import TTFont

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
CODE = 0x20B3
NAME = "uni20B3"


def signed_area(points):
    return sum(x0 * y1 - x1 * y0 for (x0, y0), (x1, y1) in zip(points, points[1:] + points[:1])) / 2


def add_glyph(path):
    font = TTFont(path)
    cmap = font.getBestCmap()
    base = cmap[ord("A")]
    glyphs = font.getGlyphSet()
    rec = DecomposingRecordingPen(glyphs)
    glyphs[base].draw(rec)
    glyf = font["glyf"]
    a = glyf[base]
    a.recalcBounds(glyf)
    width = font["hmtx"][base][0]
    x_min, x_max, y_max = a.xMin, a.xMax, a.yMax
    # Sens des contours du A (TrueType : extérieur dans le sens des aiguilles d'une montre) : les barres suivent le même.
    first = [pt for op, args in rec.value if op in ("moveTo", "lineTo", "qCurveTo", "curveTo") for pt in args][:20]
    clockwise = signed_area(first) < 0 if len(first) >= 3 else True
    stem = round(y_max * 0.085)                  # épaisseur d'une barre
    over = round((x_max - x_min) * 0.07)         # dépasse un peu de chaque côté
    pen = TTGlyphPen(glyphs)
    rec.replay(pen)
    for centre in (0.36, 0.56):
        y0 = round(y_max * centre - stem / 2)
        y1 = y0 + stem
        rect = [(x_min - over, y0), (x_max + over, y0), (x_max + over, y1), (x_min - over, y1)]
        if clockwise:
            rect = rect[::-1]
        pen.moveTo(rect[0])
        for p in rect[1:]:
            pen.lineTo(p)
        pen.closePath()
    glyph = pen.glyph()
    if NAME not in font.getGlyphOrder():
        font.setGlyphOrder(font.getGlyphOrder() + [NAME])
    glyf[NAME] = glyph
    glyph.recalcBounds(glyf)
    font["hmtx"][NAME] = (width + over, glyph.xMin)
    for table in font["cmap"].tables:
        if table.isUnicode():
            table.cmap[CODE] = NAME
    font["maxp"].numGlyphs = len(font.getGlyphOrder())
    font.save(path)
    return True


if __name__ == "__main__":
    for path in sorted(glob.glob(os.path.join(ROOT, "assets", "fonts", "nunito", "Nunito-*.ttf"))):
        add_glyph(path)
        print("[police] ₳ ajouté :", os.path.basename(path))