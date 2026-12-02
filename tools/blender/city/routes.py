"""Routes : chaussées, trottoirs avec bordures, marquage central, lignes de rive (plus de pistes
cyclables : retirées à la demande du joueur, 1er décembre 2026), passages piétons aux carrefours.
Lu depuis le plan de la ville (neighborhoods.xml) : changer une route dans le plan, relancer, c'est à jour.
Hors de la ville, les routes continuent dans la forêt sans trottoirs (routes de campagne)."""
from .common import SIDEWALK, MeshBuilder

ROAD_Y = 0.02       # dessus de la chaussée
KERB_HEIGHT = 0.14  # trottoir légèrement surélevé
DASH = (3.0, 6.0)   # tiret du marquage central : longueur, pas
CROSSWALK = 2.4     # profondeur d'un passage piéton


def _point(p0, d, n, t, offset):
    return p0[0] + d[0] * t + n[0] * offset, p0[1] + d[1] * t + n[1] * offset


def _intervals(samples, step):
    """Regroupe les abscisses valides consécutives en tronçons [début, fin]."""
    runs, start, last = [], None, None
    for t, ok in samples:
        if ok and start is None:
            start = t
        if ok:
            last = t
        if not ok and start is not None:
            runs.append((start - step / 2, last + step / 2))
            start = None
    if start is not None:
        runs.append((start - step / 2, last + step / 2))
    return runs


def build(collection, city):
    b = MeshBuilder("Routes")
    crossings = city.crossings()
    for i, road in enumerate(city.roads):
        near = [(p, city.roads[j if i == k else k].half) for p, k, j in crossings if i in (k, j)]
        for p0, p1, d, length in road.segments():
            n = (-d[1], d[0])
            # chaussée (prolongée d'une demi-largeur : les virages et les raccords en T sont couverts)
            b.segment_box((p0[0] - d[0] * road.half, p0[1] - d[1] * road.half),
                          (p1[0] + d[0] * road.half, p1[1] + d[1] * road.half), road.half * 2, ROAD_Y, "asphalt")
            # trottoirs des deux côtés, interrompus aux carrefours, seulement en ville
            step = 0.5
            for side in (1, -1):
                offset = side * (road.half + SIDEWALK / 2)
                samples = []
                t = 0.0
                while t <= length:
                    q = _point(p0, d, n, t, offset)
                    samples.append((t, city.inside(q) and city.road_clearance(q, skip=i) > 0.0
                                    and city.lot_clearance(q) > -0.2))
                    t += step
                for a, c in _intervals(samples, step):
                    b.segment_box(_point(p0, d, n, a, offset), _point(p0, d, n, c, offset), SIDEWALK, KERB_HEIGHT,
                                  "sidewalk")
                    kerb = side * (road.half + 0.08)
                    b.segment_box(_point(p0, d, n, a, kerb), _point(p0, d, n, c, kerb), 0.16, KERB_HEIGHT + 0.01,
                                  "kerb")
            # marquage central en tirets, coupé avant les carrefours
            t = 0.0
            while t + DASH[0] <= length:
                c = _point(p0, d, n, t + DASH[0] / 2, 0.0)
                if all(((c[0] - p[0]) ** 2 + (c[1] - p[1]) ** 2) ** 0.5 > half + SIDEWALK + CROSSWALK + 2.0
                       for p, half in near):
                    b.segment_box(_point(p0, d, n, t, 0.0), _point(p0, d, n, t + DASH[0], 0.0), 0.15, 0.01,
                                  "marking", ROAD_Y)
                t += DASH[1]
            # lignes de rive (plus de piste cyclable : retirée à la demande du joueur)
            for side in (1, -1):
                lane = False
                t = 0.0
                while t + 2.0 <= length:
                    c = _point(p0, d, n, t + 1.0, 0.0)
                    clear = all(((c[0] - p[0]) ** 2 + (c[1] - p[1]) ** 2) ** 0.5 > half + SIDEWALK + 0.5 for p, half in near)
                    if clear and city.inside(c):
                        if lane:
                            b.segment_box(_point(p0, d, n, t, side * (road.half - 0.72)),
                                          _point(p0, d, n, t + 2.0, side * (road.half - 0.72)), 1.25, 0.008, "bike_lane",
                                          ROAD_Y)
                            b.segment_box(_point(p0, d, n, t, side * (road.half - 1.4)),
                                          _point(p0, d, n, t + 2.0, side * (road.half - 1.4)), 0.12, 0.011, "marking",
                                          ROAD_Y)
                        else:
                            b.segment_box(_point(p0, d, n, t, side * (road.half - 0.25)),
                                          _point(p0, d, n, t + 2.0, side * (road.half - 0.25)), 0.1, 0.011, "marking",
                                          ROAD_Y)
                    t += 2.0
                if lane:
                    t = 12.0
                    while t < length - 6.0:
                        c = _point(p0, d, n, t, side * (road.half - 0.72))
                        if city.inside(c) and all(((c[0] - p[0]) ** 2 + (c[1] - p[1]) ** 2) ** 0.5 > half + SIDEWALK + 2.0
                                                  for p, half in near):
                            for du in (-0.32, 0.32):                       # roues
                                w = _point(p0, d, n, t + du, side * (road.half - 0.72))
                                b.cylinder((w[0], w[1], ROAD_Y + 0.008), 0.2, 0.004, "marking", 16)
                                b.cylinder((w[0], w[1], ROAD_Y + 0.0115), 0.15, 0.003, "bike_lane", 16)
                            for (ua, va), (ub, vb) in (((-0.32, 0.0), (0.0, 0.0)), ((0.0, 0.0), (0.32, 0.0)),
                                                       ((-0.1, -0.22), (0.18, -0.22)), ((0.0, 0.0), (-0.1, -0.22))):
                                b.segment_box(_point(p0, d, n, t + ua, side * (road.half - 0.72) + va * side),
                                              _point(p0, d, n, t + ub, side * (road.half - 0.72) + vb * side), 0.05,
                                              0.013, "marking", ROAD_Y)
                        t += 25.0
            # passages piétons de part et d'autre de chaque carrefour
            for p, half in near:
                along = (p[0] - p0[0]) * d[0] + (p[1] - p0[1]) * d[1]
                for direction in (1, -1):
                    t = along + direction * (half + SIDEWALK + CROSSWALK / 2 + 0.3)
                    if not 0.0 <= t <= length:
                        continue
                    center = _point(p0, d, n, t, 0.0)
                    if not city.inside(center) or city.road_clearance(center, skip=i) < 0.0:
                        continue
                    stripes = int((road.half * 2 - 0.6) / 1.0)
                    for k in range(stripes):
                        off = -road.half + 0.55 + k * 1.0 + 0.25
                        b.segment_box(_point(p0, d, n, t - CROSSWALK / 2, off), _point(p0, d, n, t + CROSSWALK / 2, off),
                                      0.5, 0.01, "marking", ROAD_Y)
    print(f"[Life Afri] routes : {len(city.roads)} routes, {len(crossings)} carrefours")
    b.finish(collection)
