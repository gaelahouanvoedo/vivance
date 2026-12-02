"""Dessin de contrôle des patrons (tools/blender/couture/patrons.py), à partir des mensurations d'un corps.

  python tools/couture/draw_patterns.py <mesures_<set>.json> <vêtement> <image.png>

Chaque pièce à l'échelle (quadrillage de 10 cm), bords colorés et nommés ; sous les pièces, les coutures et la
longueur de chaque côté (les deux côtés d'une couture doivent être de même longueur, embu de la tête de manche mis à
part).
"""
import json
import math
import os
import sys

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "blender"))
from couture import patrons  # noqa: E402

PX = 900  # pixels par mètre
COLORS = [(214, 69, 65), (52, 120, 196), (60, 160, 90), (200, 140, 30), (140, 80, 180), (40, 160, 170),
          (230, 110, 160), (120, 120, 120), (90, 60, 30)]


def chain_length(pieces, chain):
    total = 0.0
    for piece, edge, _inv in chain:
        total += patrons.length(next(p for p in pieces if p.name == piece).edge(edge))
    return total


def main():
    m = json.load(open(sys.argv[1]))
    pieces, seams = patrons.GARMENTS[sys.argv[2]](m)
    boxes = []
    for p in pieces:
        xs = [x for _n, e in p.edges for x, _y in e]
        ys = [y for _n, e in p.edges for _x, y in e]
        boxes.append((min(xs), min(ys), max(xs), max(ys)))
    margin = 40
    widths = [int((b[2] - b[0]) * PX) + margin for b in boxes]
    height = int(max(b[3] - b[1] for b in boxes) * PX) + 2 * margin
    img = Image.new("RGB", (sum(widths) + margin, height + 40 + 22 * len(seams)), (250, 248, 244))
    d = ImageDraw.Draw(img)
    font = ImageFont.load_default()
    x0 = margin
    for p, b, w in zip(pieces, boxes, widths):
        ox, oy = x0 - b[0] * PX, margin + b[3] * PX

        def to_px(pt):
            return (ox + pt[0] * PX, oy - pt[1] * PX)
        for gx in range(int(b[0] * 10) - 1, int(b[2] * 10) + 2):
            d.line([to_px((gx / 10, b[1])), to_px((gx / 10, b[3]))], fill=(232, 228, 220))
        for gy in range(int(b[1] * 10) - 1, int(b[3] * 10) + 2):
            d.line([to_px((b[0], gy / 10)), to_px((b[2], gy / 10))], fill=(232, 228, 220))
        for k, (name, poly) in enumerate(p.edges):
            color = COLORS[k % len(COLORS)]
            d.line([to_px(q) for q in poly], fill=color, width=3)
            mid = poly[len(poly) // 2]
            d.text(to_px(mid), f"{name} {patrons.length(poly) * 100:.1f}", fill=color, font=font)
        d.text((x0, 8), p.name, fill=(40, 30, 50), font=font)
        x0 += w
    y = height + 10
    for a, b in seams:
        la, lb = chain_length(pieces, a), chain_length(pieces, b)
        names = lambda c: " + ".join(f"{p}.{e}{'(inv)' if i else ''}" for p, e, i in c)
        d.text((margin, y), f"{names(a)}  {la * 100:.1f} cm   <->   {names(b)}  {lb * 100:.1f} cm   (écart "
                            f"{(la - lb) * 100:+.1f})", fill=(40, 30, 50), font=font)
        y += 22
    img.save(sys.argv[3])
    print(sys.argv[3])


if __name__ == "__main__":
    main()
