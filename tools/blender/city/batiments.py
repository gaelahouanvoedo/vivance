"""Bâtiments des lieux de la ville : un générateur commun (façades, fenêtres, entrée côté rue, vitrine, auvent,
enseigne, toit à deux pans ou plat) d'après les <Building> du plan (data/tuning/neighborhoods.xml), puis les abords
propres à chaque lieu (terrasses de restaurant...). Repère LOCAL de la parcelle, comme lieux.py.

Les dimensions, étages, couleurs et type de toit viennent du plan : le moteur s'en sert aussi pour bloquer le passage
autour des bâtiments en visite. Style Paralives : pastel, moulures douces, détails lisibles vus de haut."""
import math

from .common import PALETTE, distance_to_polyline
from .mobilier import col
from .vehicules import Frame

PALETTE.update({"glass_light": "#D7ECF5", "white": "#F8F6F2", "metal": "#C9C6CF", "dark": "#5E5468",
                "lamp": "#FFE7B8", "wood": "#B9835A", "wood_dark": "#946746", "hedge": "#5F9B55", "bush": "#6FA75E",
                "soil": "#9A7A5E", "path": "#EDE4D6", "stone_light": "#EDE7DE", "linen": "#FFFDF8"})
FLOOR_H = 3.0


def shade(hex_value, factor):
    """Couleur plus foncée (factor < 1) ou plus claire (> 1) : soubassements, encadrements."""
    v = hex_value.lstrip("#")
    rgb = [int(v[i:i + 2], 16) for i in (0, 2, 4)]
    if factor < 1:
        rgb = [int(c * factor) for c in rgb]
    else:
        rgb = [int(c + (255 - c) * (factor - 1)) for c in rgb]
    return col("#" + "".join(f"{max(0, min(255, c)):02X}" for c in rgb))


def street_side(city, lot):
    """Côté de la parcelle tourné vers la route la plus proche : (dx, dz) unitaire (axe X ou Z)."""
    best, side = 1e9, (0.0, 1.0)
    for d in ((0.0, 1.0), (0.0, -1.0), (1.0, 0.0), (-1.0, 0.0)):
        p = (lot["x"] + d[0] * (lot["w"] / 2 + 2.0), lot["z"] + d[1] * (lot["d"] / 2 + 2.0))
        dist = min(distance_to_polyline(p, r.points) - r.half for r in city.roads)
        if dist < best:
            best, side = dist, d
    return side


def facing(direction):
    """Rotation d'un Frame dont l'axe local +Z pointe dans direction (dx, dz)."""
    return math.atan2(direction[0], direction[1])


def window(f, lx, y, width=1.1, height=1.3, shutters=None):
    """Fenêtre sur une façade (repère Frame : x le long du mur, z vers l'extérieur)."""
    f.box(lx, 0.03, y - 0.06, (width + 0.16, 0.08, 0.08), "white")              # appui
    f.box(lx, 0.02, y, (width, 0.04, height), "glass_light")
    for dx in (-width / 2, width / 2):
        f.box(lx + dx, 0.03, y, (0.07, 0.06, height), "white")
    f.box(lx, 0.03, y + height, (width + 0.1, 0.06, 0.07), "white")
    f.box(lx, 0.035, y, (0.04, 0.05, height), "white")                          # meneau
    if shutters:
        for dx in (-1, 1):
            f.box(lx + dx * (width / 2 + 0.28), 0.03, y, (0.5, 0.04, height), shutters)


def building(b, shape, front, kind="shop", sign=None, awning=None):
    """Bâtiment du plan (repère local de la parcelle). front : côté rue (dx, dz). Renvoie (centre, demi-tailles,
    hauteur) pour placer les abords."""
    w, d, floors = shape["w"], shape["d"], shape["floors"]
    ox, oz = shape["ox"], shape["oz"]
    h = floors * FLOOR_H
    wall, roof = shape["wall"], shape["roof"]
    wall_c, roof_c = col(wall), col(roof)
    b.box((ox, oz, 0.0), (w, d, h), wall_c)
    # Volume plein (pas encore d'intérieur) : toute son emprise bloque le passage, marche d'entrée comprise.
    if hasattr(b, "obstacles"):
        b.obstacle(ox, oz, w + 0.12, d + 0.12)
    b.box((ox, oz, 0.0), (w + 0.12, d + 0.12, 0.35), shade(wall, 0.82))         # soubassement
    for f_ in range(1, floors):
        b.box((ox, oz, f_ * FLOOR_H - 0.08), (w + 0.08, d + 0.08, 0.14), "white")  # bandeaux d'étage
    # Façades : fenêtres à chaque étage, entrée et vitrine côté rue.
    for n in ((0.0, 1.0), (0.0, -1.0), (1.0, 0.0), (-1.0, 0.0)):
        length = w if n[0] == 0.0 else d
        depth = d if n[0] == 0.0 else w
        f = Frame(b, ox + n[0] * depth / 2, oz + n[1] * depth / 2, facing(n))
        is_front = n == front
        count = max(1, int(length // 2.4))
        for fl in range(floors):
            for k in range(count):
                lx = -length / 2 + length * (k + 0.5) / count
                if is_front and fl == 0:
                    continue
                window(f, lx, fl * FLOOR_H + 0.95, shutters=shade(roof, 1.25) if kind == "restaurant" and fl == 0 else None)
        if is_front:
            # Rez-de-chaussée : grandes vitrines de part et d'autre de la porte vitrée.
            for side in (-1, 1):
                span = length / 2 - 1.1
                if span > 0.8:
                    cx = side * (0.9 + span / 2)
                    f.box(cx, 0.02, 0.45, (span - 0.3, 0.04, 2.0), "glass_light")
                    f.box(cx, 0.04, 0.4, (span - 0.2, 0.08, 0.08), "white")
                    f.box(cx, 0.04, 2.45, (span - 0.2, 0.08, 0.08), "white")
                    for k in range(int(span // 1.4) + 1):
                        f.box(cx - (span - 0.3) / 2 + k * 1.4, 0.04, 0.45, (0.06, 0.06, 2.0), "white")
            f.box(0.0, 0.02, 0.0, (1.4, 0.04, 2.35), "glass_light")               # porte vitrée double
            f.box(0.0, 0.05, 0.0, (0.06, 0.06, 2.35), "white")
            f.box(0.0, 0.05, 2.35, (1.6, 0.1, 0.12), "white")
            f.box(0.0, 0.5, -0.04, (2.2, 1.0, 0.04), "stone_light")                # marche d'entrée
            if awning:  # auvent rayé au-dessus de l'entrée et des vitrines
                stripes = 9
                for k in range(stripes):
                    lx = -length / 2 + 0.3 + (length - 0.6) * (k + 0.5) / stripes
                    color = col(awning) if k % 2 == 0 else "linen"
                    f.box(lx, 0.6, 2.75, ((length - 0.6) / stripes, 1.2, 0.08), color)
                    f.box(lx, 1.18, 2.55, ((length - 0.6) / stripes, 0.04, 0.24), color)  # lambrequin
            if sign:  # enseigne au-dessus de l'entrée
                f.box(0.0, 0.05, 2.95 if floors == 1 else FLOOR_H - 0.55, (min(4.0, length * 0.5), 0.1, 0.5), col(sign))
                f.box(0.0, 0.11, 3.05 if floors == 1 else FLOOR_H - 0.45, (min(3.4, length * 0.42), 0.02, 0.3), "linen")
    # Toit
    if shape["roof_type"] == "flat":
        b.box((ox, oz, h), (w + 0.1, d + 0.1, 0.12), shade(wall, 0.9))
        for (sx, sz, lx, lz) in ((0, 1, w, 0.25), (0, -1, w, 0.25), (1, 0, 0.25, d), (-1, 0, 0.25, d)):
            b.box((ox + sx * (w / 2 - 0.12), oz + sz * (d / 2 - 0.12), h), (lx + 0.1, lz, 0.55), roof_c)  # acrotère
    else:
        ridge = min(w, d) * 0.38
        along_x = w >= d
        over = 0.35
        L = (w if along_x else d) + 2 * over
        half = (d if along_x else w) / 2 + over
        rot = 0.0 if along_x else math.pi / 2
        f = Frame(b, ox, oz, rot)
        for s in (-1, 1):  # deux pans (dessus et dessous visibles)
            pts = [(-L / 2, s * half, h - 0.05), (L / 2, s * half, h - 0.05), (L / 2, 0.0, h + ridge), (-L / 2, 0.0, h + ridge)]
            world = [f.at(px, pz) + (py,) for px, pz, py in pts]
            b.face3d(world, roof_c)
            b.face3d(world[::-1], roof_c)
        for s in (-1, 1):  # pignons
            gx = s * (L / 2 - over)
            tri = [f.at(gx, -half + over) + (h,), f.at(gx, half - over) + (h,), f.at(gx, 0.0) + (h + ridge * (1 - over / half),)]
            b.face3d(tri, wall_c)
            b.face3d(tri[::-1], wall_c)
        b.box((ox, oz, h + ridge - 0.06), ((L if along_x else 0.22), (0.22 if along_x else L), 0.14), shade(roof, 0.8))  # faîtage
    return (ox, oz), (w / 2, d / 2), h


# ---------------------------------------------------------------- mobilier d'extérieur
def bistro_table(b, x, z, rng, cloth="linen", chairs=4, parasol=None, round_=True, y=0.0):
    """Table de terrasse et ses chaises (cloth, parasol : couleurs de la palette ; y : sol, ex. toit-terrasse)."""
    if y < 1.0 and hasattr(b, "obstacles"):  # au sol ou sur une estrade (pas sur un toit-terrasse)
        b.obstacle(x, z, 1.9, 1.9)  # table et chaises : on les contourne
    if round_:
        b.cylinder((x, z, y), 0.06, 0.72, "dark", 6)
        b.cylinder((x, z, y + 0.72), 0.42, 0.04, cloth, 14)
    else:
        b.box((x, z, y + 0.72), (0.9, 0.9, 0.04), cloth)
        for dx in (-0.38, 0.38):
            for dz in (-0.38, 0.38):
                b.box((x + dx, z + dz, y), (0.05, 0.05, 0.72), "dark")
    b.cylinder((x, z, y + 0.76), 0.05, 0.12, "glass_light", 8)          # carafe
    for k in range(chairs):
        a = k / chairs * math.tau + rng.uniform(-0.15, 0.15)
        f = Frame(b, x + 0.72 * math.sin(a), z + 0.72 * math.cos(a), a + math.pi)
        f.box(0, 0, y + 0.44, (0.42, 0.42, 0.05), "wood")
        for lx in (-0.17, 0.17):
            f.box(lx, 0.17, y, (0.04, 0.04, 0.44), "wood_dark")
            f.box(lx, -0.17, y, (0.04, 0.04, 0.9), "wood_dark")
        f.box(0, -0.19, y + 0.62, (0.42, 0.04, 0.28), "wood")
    if parasol:
        b.cylinder((x, z, y + 0.76), 0.03, 1.7, "white", 6)
        b.cylinder((x, z, y + 2.3), 1.35, 0.4, parasol, 10, top_radius=0.1)


def planter(b, x, z, size=0.8, flowers=None, y=0.0):
    if y < 1.0 and hasattr(b, "obstacles"):
        b.obstacle(x, z, size, size)
    b.box((x, z, y), (size, size, 0.55), "wood")
    from .arbres import bush_at
    bush_at(b, x, z, y + 0.5, size * 0.55, None, ("haie", "haie_b", "bougainvillier") if flowers else ("haie", "haie_b"))
    if flowers:
        for k in range(4):
            a = k * math.tau / 4
            b.blob((x + 0.22 * size * math.cos(a), z + 0.22 * size * math.sin(a), y + 1.0), 0.09, col(flowers))


def string_lights(b, p0, p1, height=2.6, count=8, y=0.0):
    """Guirlande lumineuse entre deux poteaux (les ampoules brillent la nuit)."""
    for p in (p0, p1):
        b.cylinder((p[0], p[1], y), 0.05, height + 0.1, "dark", 6)
    for k in range(count + 1):
        t = k / count
        x = p0[0] + (p1[0] - p0[0]) * t
        z = p0[1] + (p1[1] - p0[1]) * t
        sag = 0.25 * math.sin(math.pi * t)
        b.blob((x, z, y + height - sag), 0.06, "lamp")
    b.segment_box(p0, p1, 0.015, 0.015, "dark", y + height - 0.12)


def menu_board(b, x, z, rot, color):
    f = Frame(b, x, z, rot)
    f.box(0, 0.12, 0.0, (0.55, 0.04, 1.0), "wood", 0.0)
    f.box(0, -0.12, 0.0, (0.55, 0.04, 1.0), "wood", 0.0)
    f.box(0, 0.15, 0.2, (0.45, 0.01, 0.65), "dark")
    f.box(0, 0.16, 0.65, (0.32, 0.01, 0.05), col(color))


def zone(front, center, half, lot, margin=0.6):
    """Bande libre entre la façade côté rue et le bord de la parcelle : (centre, longueur, profondeur)."""
    ox, oz = center
    if front[0] == 0.0:
        face = oz + front[1] * half[1]
        edge = front[1] * (lot["d"] / 2 - margin)
        depth = abs(edge - face)
        return (ox, (face + edge) / 2), lot["w"] - 2 * margin, depth
    face = ox + front[0] * half[0]
    edge = front[0] * (lot["w"] / 2 - margin)
    depth = abs(edge - face)
    return ((face + edge) / 2, oz), lot["d"] - 2 * margin, depth
