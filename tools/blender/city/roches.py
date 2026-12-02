"""Roches et pierres : pointe rocheuse du phare, enrochement du port, blocs moussus dans la forêt,
galets sur la plage, bordure de pierres le long de la promenade."""
from .common import PORT_Z, PROMENADE, MeshBuilder, coast_x, resample, rng_for, seafront_runs


def build(collection, city):
    b = MeshBuilder("Roches")
    rng = rng_for(3)
    # pointe rocheuse au sud (autour du phare), gros blocs et pierres plus petites
    for _ in range(40):
        z = rng.uniform(55, 98)
        r = rng.uniform(0.9, 2.6)
        b.rock((coast_x(z) - rng.uniform(-3.0, 6.0), z, r * 0.3), r, "rock" if rng.random() < 0.6 else "rock_dark", rng)
    for _ in range(70):
        z = rng.uniform(52, 102)
        b.rock((coast_x(z) + rng.uniform(-2.0, 9.0), z, 0.05), rng.uniform(0.25, 0.6), "stone", rng)
    # enrochement de la crique du port (protège la jetée)
    for _ in range(34):
        z = rng.uniform(PORT_Z - 18, PORT_Z + 12)
        r = rng.uniform(0.7, 1.4)
        b.rock((coast_x(z) + rng.uniform(-1.5, 1.0), z, r * 0.2), r, rng.choice(("rock", "rock_dark")), rng)
    # bordure de pierres côté mer de la promenade
    for run in seafront_runs(6.0):
        for x, z in resample(run, 1.3):
            b.rock((x + PROMENADE[0] - 0.35, z, 0.0), rng.uniform(0.28, 0.4), "stone", rng, (1.2, 1.0, 0.6))
    # galets épars sur le sable humide
    for _ in range(220):
        z = rng.uniform(-240, 240)
        b.rock((coast_x(z) + rng.uniform(0.3, 2.4), z, 0.0), rng.uniform(0.08, 0.22), "pebble", rng, (1.2, 1.0, 0.5))
    # blocs dans la forêt, parfois en petits groupes, parfois coiffés de mousse
    placed = 0
    for _ in range(1200):
        if placed >= 150:
            break
        p = city.random_forest_point(rng)
        if not city.in_forest(p, 3.0) or p[0] < coast_x(p[1]) + 16.0 or city.road_clearance(p) < 3.0:
            continue
        for k in range(rng.choice((1, 1, 2, 3))):
            r = rng.uniform(0.6, 1.8) / (1 + k * 0.5)
            q = (p[0] + rng.uniform(-1.8, 1.8) * k, p[1] + rng.uniform(-1.8, 1.8) * k)
            # blocs de la forêt : un sur trois coiffé de mousse (dessinée par le moteur sur le dessus de la pierre)
            b.rock((q[0], q[1], r * 0.25), r, "rock_moss" if rng.random() < 0.35 else rng.choice(("rock", "stone")), rng)
        placed += 1
    print(f"[Life Afri] roches : {placed} groupes de blocs dans la forêt")
    b.finish(collection)
