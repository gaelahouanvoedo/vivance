"""Formes générées par le code : anneaux et murs (3D), rectangles arrondis (interface)."""
import math

from panda3d.core import (Geom, GeomNode, GeomTriangles, GeomVertexData, GeomVertexFormat,
                          GeomVertexWriter, NodePath)


def rgba(rgb, a=1.0):
    return (rgb[0] / 255, rgb[1] / 255, rgb[2] / 255, a)


def _lerp(a, b, k):
    return tuple(a[i] + (b[i] - a[i]) * k for i in range(4))


def _node(name, vdata, tris) -> NodePath:
    geom = Geom(vdata)
    geom.addPrimitive(tris)
    node = GeomNode(name)
    node.addGeom(geom)
    np = NodePath(node)
    np.setTwoSided(True)
    return np


def _grid(name, rows, segments, point, normal):
    """Bandes concentriques : rows = [(paramètre, couleur), ...] ; point(param, angle) -> xyz."""
    vdata = GeomVertexData(name, GeomVertexFormat.getV3n3c4(), Geom.UHStatic)
    vw, nw, cw = (GeomVertexWriter(vdata, c) for c in ("vertex", "normal", "color"))
    for i in range(segments + 1):
        angle = 2 * math.pi * i / segments
        for param, color in rows:
            vw.addData3(*point(param, angle))
            nw.addData3(*normal(angle))
            cw.addData4(*color)
    tris = GeomTriangles(Geom.UHStatic)
    n = len(rows)
    for i in range(segments):
        for r in range(n - 1):
            a, b = i * n + r, i * n + r + 1
            tris.addVertices(a, b, b + n)
            tris.addVertices(a, b + n, a + n)
    return _node(name, vdata, tris)


def ring(r_in, r_out, color_in, color_out=None, segments=128, name="ring"):
    """Anneau plat (disque si r_in = 0) dans le plan XY."""
    return _grid(name, [(r_in, color_in), (r_out, color_out or color_in)], segments,
                 lambda r, a: (r * math.cos(a), r * math.sin(a), 0), lambda a: (0, 0, 1))


def wall(radius, stops, segments=128, name="wall"):
    """Mur cylindrique ; stops = [(hauteur, couleur), ...] pour un dégradé vertical."""
    return _grid(name, stops, segments,
                 lambda z, a: (radius * math.cos(a), radius * math.sin(a), z),
                 lambda a: (-math.cos(a), -math.sin(a), 0))


def rounded_rect(w, h, radius, color_top, color_bottom=None, corners=(1, 1, 1, 1), name="rect"):
    """Rectangle arrondi pour l'interface (plan XZ, coin haut-gauche en 0,0).

    corners = (haut-gauche, haut-droit, bas-droit, bas-gauche) : 1 = arrondi, 0 = droit.
    """
    color_bottom = color_bottom or color_top
    radius = min(radius, w / 2, h / 2)
    tl, tr, br, bl = (radius * c for c in corners)
    outline = []
    for cx, cz, r, start in ((w - tr, -tr, tr, 0), (tl, -tl, tl, 90),
                             (bl, -h + bl, bl, 180), (w - br, -h + br, br, 270)):
        steps = 8 if r else 1
        for s in range(steps + 1):
            a = math.radians(start + 90 * s / steps)
            outline.append((cx + r * math.cos(a), cz + r * math.sin(a)))

    vdata = GeomVertexData(name, GeomVertexFormat.getV3c4(), Geom.UHStatic)
    vw, cw = GeomVertexWriter(vdata, "vertex"), GeomVertexWriter(vdata, "color")
    for x, z in [(w / 2, -h / 2)] + outline:
        vw.addData3(x, 0, z)
        cw.addData4(*_lerp(color_top, color_bottom, -z / h))
    tris = GeomTriangles(Geom.UHStatic)
    n = len(outline)
    for i in range(n):
        tris.addVertices(0, 1 + i, 1 + (i + 1) % n)
    return _node(name, vdata, tris)
