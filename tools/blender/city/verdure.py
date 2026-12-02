"""Verdure de la ville : arbres d'alignement, haies des jardins, massifs fleuris, buissons, touffes d'herbe,
prairies fleuries dans les clairières de la forêt et oyats sur le sable.
Tout est placé à partir du plan de la ville : jamais sur une parcelle, une route ou un trottoir."""
import plantes

from .common import (CITY_WEST, PROMENADE, SIDEWALK, MeshBuilder, Spacing, coast_x, resample, rng_for, seafront_runs,
                     to_blender)

GARDEN_KINDS = ("home", "land")
MAX_FREE_TREES = 50   # arbres semés dans les espaces libres (le reste : massifs, buissons, herbes)


def add_street_tree(b, x, z, rng):
    """Arbre d'alignement dans sa jardinière ronde en béton clair, fleurs au pied : neem ou manguier taillé, parfois un
    jacaranda ou un flamboyant en fleurs."""
    b.cylinder((x, z, 0.0), 0.72, 0.4, "urb_concrete", 24)  # jardinière
    b.cylinder((x, z, 0.4), 0.64, 0.02, "soil", 24)
    for k in range(5):
        a = k * 1.2566 + rng.uniform(-0.3, 0.3)
        plantes.tuft(b, to_blender(x + 0.42 * __import__("math").cos(a), z + 0.42 * __import__("math").sin(a), 0.41), rng,
                     rng.uniform(0.28, 0.4), "fleurs", 2)
    r = rng.random()
    species = "jacaranda" if r < 0.1 else "flamboyant" if r < 0.18 else "rue"
    lo, hi = plantes.SPECIES[species]["height"]
    plantes.tree(b, to_blender(x, z, 0.41), rng, species, rng.uniform(lo, hi) * (0.8 if species != "rue" else 1.0))


def add_flower_bed(b, x, z, rng):
    """Massif fleuri : terre, bougainvillier au centre, fleurs des champs autour."""
    b.cylinder((x, z, 0.0), 1.0, 0.14, "soil", 14)
    plantes.flower_bed(b, to_blender(x, z, 0.12), rng, 0.85)


def add_bush(b, x, z, rng):
    plantes.bush(b, to_blender(x, z), rng, rng.uniform(0.5, 0.75), ("haie", "haie_b"), rng.uniform(0.7, 0.9))


def add_tuft(b, x, z, rng, color="grass", height=0.45):
    """Touffe d'herbe ; color « dune » : oyats du sable."""
    plantes.tuft(b, to_blender(x, z), rng, height * rng.uniform(0.85, 1.15), "oyat" if color == "dune" else
                 rng.choice(("herbe", "herbe_b")))


def add_wildflower(b, x, z, rng):
    plantes.tuft(b, to_blender(x, z), rng, rng.uniform(0.3, 0.42), "fleurs", 2)


def street_trees(b, city, rng, spacing):
    count = 0
    for i, road in enumerate(city.roads):
        for p0, _p1, d, length in road.segments():
            n = (-d[1], d[0])
            offset = road.half + SIDEWALK + 0.9
            t = 6.0
            while t < length:
                for side in (1, -1):
                    q = (p0[0] + d[0] * t + n[0] * offset * side, p0[1] + d[1] * t + n[1] * offset * side)
                    if (city.inside(q, 1.0) and city.lot_clearance(q) >= 0.7
                            and city.road_clearance(q) >= SIDEWALK + 0.6 and spacing.take(q[0], q[1], 1.6)):
                        add_street_tree(b, q[0], q[1], rng)
                        count += 1
                t += 16.0   # un arbre d'alignement tous les 16 m
    return count


def garden_hedges(b, city, spacing, rng):
    """Haies basses autour des jardins, sauf côté rue (le jardin de devant reste ouvert)."""
    count = 0
    for lot in city.lots:
        # Maison modélisée d'après photos (tools/blender/maisons/) : ses propres murs de clôture, pas de haie.
        if lot["kind"] not in GARDEN_KINDS or lot.get("house_model"):
            continue
        x, z, hw, hd = lot["x"], lot["z"], lot["w"] / 2, lot["d"] / 2
        sides = {  # (début, fin, normale vers l'extérieur)
            "nord": ((x - hw, z - hd), (x + hw, z - hd), (0.0, -1.0)),
            "sud": ((x - hw, z + hd), (x + hw, z + hd), (0.0, 1.0)),
            "ouest": ((x - hw, z - hd), (x - hw, z + hd), (-1.0, 0.0)),
            "est": ((x + hw, z - hd), (x + hw, z + hd), (1.0, 0.0)),
        }
        front = min(sides, key=lambda k: city.road_clearance(
            ((sides[k][0][0] + sides[k][1][0]) / 2 + sides[k][2][0] * 2, (sides[k][0][1] + sides[k][1][1]) / 2 + sides[k][2][1] * 2)))
        for name, (a, c, n) in sides.items():
            if name == front:
                continue
            for p in resample([a, c], 1.0)[1:-1]:
                q = (p[0] + n[0] * 0.45, p[1] + n[1] * 0.45)
                if city.road_clearance(q) < SIDEWALK + 0.2 or not city.inside(q) or not spacing.take(q[0], q[1], 0.42):
                    continue
                along = (abs(n[1]), abs(n[0]))  # le long du côté
                a = to_blender(q[0] - along[0] * 0.54, q[1] - along[1] * 0.54)
                c = to_blender(q[0] + along[0] * 0.54, q[1] + along[1] * 0.54)
                plantes.hedge(b, a, c, 0.95, 0.7, rng)
                count += 1
    return count


def city_planting(b, city, rng, spacing, budget=500):
    """Massifs, buissons, petits arbres et herbes dans les espaces libres entre parcelles et routes."""
    placed, trees = 0, 0
    for _ in range(budget * 8):
        if placed >= budget:
            break
        q = (rng.uniform(-city.half[0], city.half[0]), rng.uniform(-city.half[1], city.half[1]))
        if not city.inside(q, 1.0):
            continue
        room = min(city.lot_clearance(q), city.road_clearance(q) - SIDEWALK)
        if room < 0.6:
            continue
        if room >= 3.0 and rng.random() < 0.35 and trees < MAX_FREE_TREES:   # arbres : lourds, en nombre limité
            if spacing.take(q[0], q[1], 2.2):
                add_street_tree(b, q[0], q[1], rng)
                placed += 1
                trees += 1
        elif room >= 1.4:
            if spacing.take(q[0], q[1], 1.2):
                add_bush(b, q[0], q[1], rng)   # plus de massifs de terre ronds (retirés à la demande du joueur)
                placed += 1
        elif spacing.take(q[0], q[1], 0.4):
            add_tuft(b, q[0], q[1], rng)
            placed += 1
    return placed


def meadows(b, city, rng, patches=140):
    """Clairières fleuries dans la forêt : le décor lointain n'est pas uniforme."""
    for _ in range(patches * 4):
        if patches <= 0:
            break
        c = city.random_forest_point(rng)
        if not city.in_forest(c, 4.0) or c[0] < coast_x(c[1]) + 16.0 or city.road_clearance(c) < 4.0:
            continue
        for _ in range(rng.randint(8, 14)):
            p = (c[0] + rng.uniform(-4, 4), c[1] + rng.uniform(-4, 4))
            (add_wildflower if rng.random() < 0.55 else add_tuft)(b, p[0], p[1], rng)
        patches -= 1


def dune_grass(b, rng):
    """Oyats sur le sable, entre la promenade et la ville."""
    for run in seafront_runs(PROMENADE[1] + 2.0):
        for x, z in resample(run, 2.5):
            room = CITY_WEST - (x + PROMENADE[1]) - 0.5
            if room > 0.8 and rng.random() < 0.6:
                add_tuft(b, x + PROMENADE[1] + rng.uniform(0.6, room), z + rng.uniform(-1, 1), rng, "dune", 0.55)


def build(collection, city):
    b = MeshBuilder("Verdure")
    rng = rng_for(2)
    spacing = Spacing()
    trees = street_trees(b, city, rng, spacing)
    hedges = garden_hedges(b, city, spacing, rng)
    planted = city_planting(b, city, rng, spacing)
    meadows(b, city, rng)
    dune_grass(b, rng)
    print(f"[Life Afri] verdure : {trees} arbres d'alignement, {hedges} m de haies, {planted} massifs et buissons")
    b.finish(collection)
